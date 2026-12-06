module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <vector>
#include <string>

#include <algorithm>
#include <iterator>

#include <cstdint>

#include <mutex>

#include <optional>
#include <string_view>

#include <ranges>
#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)
#include <slang.h>

module fyuu_rhi:webgpu_logical_device;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :logical_device_dispatch;
import :command_scheduler_factory;
import :memory_pressure;
import :pipeline;
import :pipeline_factory;
import :resource_factory;
import :sampler;
import :sampler_factory;
import :slang;
import :webgpu_data;
import :webgpu_utility;
import :webgpu_bc;

namespace {

	using namespace fyuu_rhi;
	using namespace fyuu_rhi::pipeline;

	constexpr std::string_view s_wgsl_immediate = "\nvar<immediate>";
	constexpr std::string_view s_wgsl_whitespace = " \t\r\n";

	/** @brief Reads the type identifier after a Slang WGSL declaration's colon. */
	std::string_view WgslTypeName(std::string_view declaration) {
		auto const start = declaration.find_first_not_of(s_wgsl_whitespace);
		if (start == std::string_view::npos) {
			return {};
		}
		declaration.remove_prefix(start);
		return declaration.substr(0u, declaration.find_first_of(" \t\r\n<,;}"));
	}

	/** @brief Checks for arrays in the emitted type, including Slang's matrix storage structures. */
	bool SupportsImmediateType(std::string_view source, std::string_view type) {
		if (type.empty() || type == "array") {
			return false;
		}
		auto const declaration = std::format("struct {}", type);
		for (auto position = source.find(declaration); position != std::string_view::npos;
		     position = source.find(declaration, position + declaration.size())) {
			auto body = source.substr(position + declaration.size());
			auto const open = body.find_first_not_of(s_wgsl_whitespace);
			if (open == std::string_view::npos || body[open] != '{') {
				continue;
			}
			body.remove_prefix(open + 1u);
			body = body.substr(0u, body.find('}'));
			for (auto colon = body.find(':'); colon != std::string_view::npos;
			     colon = body.find(':', colon + 1u)) {
				if (!SupportsImmediateType(source, WgslTypeName(body.substr(colon + 1u)))) {
					return false;
				}
			}
			break;
		}
		return true;
	}

	/** @brief Uses native immediates only for a single compatible range within the device limit. */
	bool UseNativeImmediates(
	    webgpu::LogicalDevice const* device,
	    shader::SlangProgram const& program
	) {
		auto const& ranges = program.GetInterface().push_constants;
		if (ranges.size() != 1u || !device->instance.HasWGSLLanguageFeature(
		        wgpu::WGSLLanguageFeatureName::ImmediateAddressSpace
		    )) {
			return false;
		}
		auto const& range = ranges.front();
		wgpu::Limits limits;
		if (device->impl.GetLimits(&limits) != wgpu::Status::Success || range.offset != 0u ||
		    range.size % 4u != 0u || range.size > limits.maxImmediateSize) {
			return false;
		}
		return std::ranges::all_of(program.GetEntryPoints(), [](auto const& entry) {
			std::string_view const source{
			    reinterpret_cast<char const*>(entry.code.data()), entry.code.size()
			};
			auto const position = source.find(s_wgsl_immediate);
			if (position == std::string_view::npos) {
				return true;
			}
			auto const tail = source.substr(position + s_wgsl_immediate.size());
			auto const colon = tail.find(':');
			return colon < tail.find(';') &&
			    SupportsImmediateType(source, WgslTypeName(tail.substr(colon + 1u))) &&
			    !tail.contains(s_wgsl_immediate);
		});
	}

	std::vector<webgpu::Pipeline::ConstantRange> MakeConstantRanges(
	    shader::SlangProgram const& program
	) {
		std::vector<webgpu::Pipeline::ConstantRange> result;
		result.reserve(program.GetInterface().push_constants.size());
		std::ranges::transform(
		    program.GetInterface().push_constants,
		    std::back_inserter(result),
		    [index = std::uint32_t{0u}](auto const& range) mutable {
			    return webgpu::Pipeline::ConstantRange{
			        .abi_slot = range.abi_slot,
			        .abi_space = range.abi_space,
			        .offset = range.offset,
			        .size = range.size,
			        .binding = index++
			    };
		    }
		);
		return result;
	}

	/** @brief Binds Slang pipeline constants as uniforms when native immediates are incompatible. */
	std::string ShaderSource(
	    shader::SlangCompiledEntryPoint const& entry,
	    bool native_immediates,
	    std::uint32_t constant_group
	) {
		std::string result(reinterpret_cast<char const*>(entry.code.data()), entry.code.size());
		if (native_immediates) {
			return result;
		}

		constexpr std::string_view requirement = "requires immediate_address_space;";
		if (auto const position = result.find(requirement); position != std::string::npos) {
			result.erase(position, requirement.size());
		}
		/// The uniform binding matches the range index used by MakeConstantRanges.
		std::size_t position = 0u;
		std::uint32_t binding = 0u;
		while ((position = result.find(s_wgsl_immediate, position)) != std::string::npos) {
			auto const destination =
			    std::format("\n@group({}) @binding({})\nvar<uniform>", constant_group, binding++);
			result.replace(position, s_wgsl_immediate.size(), destination);
			position += destination.size();
		}
		return result;
	}

	wgpu::CompareFunction MapCompareOperation(CompareOperation operation) noexcept {
		switch (operation) {
			case CompareOperation::Never:
				return wgpu::CompareFunction::Never;
			case CompareOperation::Less:
				return wgpu::CompareFunction::Less;
			case CompareOperation::Equal:
				return wgpu::CompareFunction::Equal;
			case CompareOperation::LessEqual:
				return wgpu::CompareFunction::LessEqual;
			case CompareOperation::Greater:
				return wgpu::CompareFunction::Greater;
			case CompareOperation::NotEqual:
				return wgpu::CompareFunction::NotEqual;
			case CompareOperation::GreaterEqual:
				return wgpu::CompareFunction::GreaterEqual;
			case CompareOperation::Always:
				return wgpu::CompareFunction::Always;
			default:
				return wgpu::CompareFunction::Always;
		}
	}

	wgpu::StencilOperation MapStencilOperation(pipeline::StencilOperation operation) noexcept {
		switch (operation) {
			case pipeline::StencilOperation::Keep:
				return wgpu::StencilOperation::Keep;
			case pipeline::StencilOperation::Zero:
				return wgpu::StencilOperation::Zero;
			case pipeline::StencilOperation::Replace:
				return wgpu::StencilOperation::Replace;
			case pipeline::StencilOperation::Invert:
				return wgpu::StencilOperation::Invert;
			case pipeline::StencilOperation::IncrementClamp:
				return wgpu::StencilOperation::IncrementClamp;
			case pipeline::StencilOperation::DecrementClamp:
				return wgpu::StencilOperation::DecrementClamp;
			case pipeline::StencilOperation::IncrementWrap:
				return wgpu::StencilOperation::IncrementWrap;
			case pipeline::StencilOperation::DecrementWrap:
				return wgpu::StencilOperation::DecrementWrap;
			default:
				return wgpu::StencilOperation::Keep;
		}
	}

	wgpu::StencilFaceState MapStencilFace(StencilFaceState const& state) noexcept {
		return {
		    .compare = MapCompareOperation(state.compare),
		    .failOp = MapStencilOperation(state.fail_operation),
		    .depthFailOp = MapStencilOperation(state.depth_fail_operation),
		    .passOp = MapStencilOperation(state.pass_operation)
		};
	}

	wgpu::BlendFactor MapBlendFactor(pipeline::BlendFactor factor) noexcept {
		switch (factor) {
			case pipeline::BlendFactor::Zero:
				return wgpu::BlendFactor::Zero;
			case pipeline::BlendFactor::One:
				return wgpu::BlendFactor::One;
			case pipeline::BlendFactor::SourceColor:
				return wgpu::BlendFactor::Src;
			case pipeline::BlendFactor::OneMinusSourceColor:
				return wgpu::BlendFactor::OneMinusSrc;
			case pipeline::BlendFactor::SourceAlpha:
				return wgpu::BlendFactor::SrcAlpha;
			case pipeline::BlendFactor::OneMinusSourceAlpha:
				return wgpu::BlendFactor::OneMinusSrcAlpha;
			case pipeline::BlendFactor::DestinationColor:
				return wgpu::BlendFactor::Dst;
			case pipeline::BlendFactor::OneMinusDestinationColor:
				return wgpu::BlendFactor::OneMinusDst;
			case pipeline::BlendFactor::DestinationAlpha:
				return wgpu::BlendFactor::DstAlpha;
			case pipeline::BlendFactor::OneMinusDestinationAlpha:
				return wgpu::BlendFactor::OneMinusDstAlpha;
			case pipeline::BlendFactor::SourceAlphaSaturated:
				return wgpu::BlendFactor::SrcAlphaSaturated;
			case pipeline::BlendFactor::Constant:
				return wgpu::BlendFactor::Constant;
			case pipeline::BlendFactor::OneMinusConstant:
				return wgpu::BlendFactor::OneMinusConstant;
			default:
				return wgpu::BlendFactor::One;
		}
	}

	wgpu::BlendOperation MapBlendOperation(pipeline::BlendOperation operation) noexcept {
		switch (operation) {
			case pipeline::BlendOperation::Add:
				return wgpu::BlendOperation::Add;
			case pipeline::BlendOperation::Subtract:
				return wgpu::BlendOperation::Subtract;
			case pipeline::BlendOperation::ReverseSubtract:
				return wgpu::BlendOperation::ReverseSubtract;
			case pipeline::BlendOperation::Min:
				return wgpu::BlendOperation::Min;
			case pipeline::BlendOperation::Max:
				return wgpu::BlendOperation::Max;
			default:
				return wgpu::BlendOperation::Add;
		}
	}

	wgpu::VertexFormat MapVertexFormat(ResourceFlagBits format) {
		switch (format) {
			case ResourceFlagBits::R8Uint:
				return wgpu::VertexFormat::Uint8;
			case ResourceFlagBits::R8Sint:
				return wgpu::VertexFormat::Sint8;
			case ResourceFlagBits::R8G8Uint:
				return wgpu::VertexFormat::Uint8x2;
			case ResourceFlagBits::R8G8Sint:
				return wgpu::VertexFormat::Sint8x2;
			case ResourceFlagBits::R8G8B8A8Unorm:
				return wgpu::VertexFormat::Unorm8x4;
			case ResourceFlagBits::R8G8B8A8Snorm:
				return wgpu::VertexFormat::Snorm8x4;
			case ResourceFlagBits::R8G8B8A8Uint:
				return wgpu::VertexFormat::Uint8x4;
			case ResourceFlagBits::R8G8B8A8Sint:
				return wgpu::VertexFormat::Sint8x4;
			case ResourceFlagBits::R16G16Uint:
				return wgpu::VertexFormat::Uint16x2;
			case ResourceFlagBits::R16G16Sint:
				return wgpu::VertexFormat::Sint16x2;
			case ResourceFlagBits::R16G16Float:
				return wgpu::VertexFormat::Float16x2;
			case ResourceFlagBits::R16G16B16A16Uint:
				return wgpu::VertexFormat::Uint16x4;
			case ResourceFlagBits::R16G16B16A16Sint:
				return wgpu::VertexFormat::Sint16x4;
			case ResourceFlagBits::R16G16B16A16Float:
				return wgpu::VertexFormat::Float16x4;
			case ResourceFlagBits::R32Uint:
				return wgpu::VertexFormat::Uint32;
			case ResourceFlagBits::R32Sint:
				return wgpu::VertexFormat::Sint32;
			case ResourceFlagBits::R32Float:
				return wgpu::VertexFormat::Float32;
			case ResourceFlagBits::R32G32Uint:
				return wgpu::VertexFormat::Uint32x2;
			case ResourceFlagBits::R32G32Sint:
				return wgpu::VertexFormat::Sint32x2;
			case ResourceFlagBits::R32G32Float:
				return wgpu::VertexFormat::Float32x2;
			case ResourceFlagBits::R32G32B32Float:
				return wgpu::VertexFormat::Float32x3;
			case ResourceFlagBits::R32G32B32A32Uint:
				return wgpu::VertexFormat::Uint32x4;
			case ResourceFlagBits::R32G32B32A32Sint:
				return wgpu::VertexFormat::Sint32x4;
			case ResourceFlagBits::R32G32B32A32Float:
				return wgpu::VertexFormat::Float32x4;
			default:
				throw std::invalid_argument("Unsupported WebGPU vertex format");
		}
	}

	wgpu::PrimitiveTopology MapPrimitiveTopology(pipeline::PrimitiveTopology topology) noexcept {
		switch (topology) {
			case pipeline::PrimitiveTopology::PointList:
				return wgpu::PrimitiveTopology::PointList;
			case pipeline::PrimitiveTopology::LineList:
				return wgpu::PrimitiveTopology::LineList;
			case pipeline::PrimitiveTopology::LineStrip:
				return wgpu::PrimitiveTopology::LineStrip;
			case pipeline::PrimitiveTopology::TriangleList:
				return wgpu::PrimitiveTopology::TriangleList;
			case pipeline::PrimitiveTopology::TriangleStrip:
				return wgpu::PrimitiveTopology::TriangleStrip;
			default:
				return wgpu::PrimitiveTopology::TriangleList;
		}
	}

	wgpu::IndexFormat MapIndexFormat(std::optional<pipeline::IndexFormat> format) noexcept {
		if (!format) {
			return wgpu::IndexFormat::Undefined;
		}
		if (*format == pipeline::IndexFormat::Uint16) {
			return wgpu::IndexFormat::Uint16;
		}
		return wgpu::IndexFormat::Uint32;
	}

	wgpu::VertexStepMode MapVertexStepMode(VertexInputRate input_rate) noexcept {
		if (input_rate == VertexInputRate::Vertex) {
			return wgpu::VertexStepMode::Vertex;
		}
		return wgpu::VertexStepMode::Instance;
	}

	wgpu::FrontFace MapFrontFace(pipeline::FrontFace front_face) noexcept {
		if (front_face == pipeline::FrontFace::CounterClockwise) {
			return wgpu::FrontFace::CCW;
		}
		return wgpu::FrontFace::CW;
	}

	wgpu::CullMode MapCullMode(pipeline::CullMode cull_mode) noexcept {
		if (cull_mode == pipeline::CullMode::Front) {
			return wgpu::CullMode::Front;
		}
		if (cull_mode == pipeline::CullMode::Back) {
			return wgpu::CullMode::Back;
		}
		return wgpu::CullMode::None;
	}

	std::uint32_t BindGroupCount(pipeline::SlangPipelineInterface const& interface) noexcept {
		std::uint32_t result = 0u;
		std::ranges::for_each(interface.bindings, [&](auto const& binding) {
			result = (std::max)(result, binding.space + 1u);
		});
		return result;
	}

} // namespace

namespace fyuu_rhi {

	template <> struct CreateBuffer<webgpu::LogicalDevice> {
		webgpu::LogicalDevice* logical_device;

		Resource operator()(std::size_t size_in_bytes, ResourceFlags const& flags) const {
			auto api_lock = logical_device->errors->LockApi();
			auto usage = webgpu::BufferUsage(flags);
			// Created unmapped, including the host-visible upload buffers a WriteBuffer targets.
			// The scheduler's pre-map pass owns mapping those and releasing them before the
			// queue is asked to execute work that references them; a buffer created mapped
			// stays mapped, and Dawn rejects a submit that names a mapped buffer ("used in
			// submit while mapped") - which is what an upload through a staging buffer is.
			wgpu::BufferDescriptor descriptor{nullptr, {}, usage, size_in_bytes, false};
			return MakeResource(
			    webgpu::Resource{
			        logical_device->impl.CreateBuffer(&descriptor),
			        logical_device->errors
			    },
			    size_in_bytes,
			    flags
			);
		}
	};

	template <> struct CreateTexture<webgpu::LogicalDevice> {
		webgpu::LogicalDevice* logical_device;

		Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const {
			auto default_clear_value = ResolveTextureClearValue(flags, clear_value);
			auto api_lock = logical_device->errors->LockApi();
			wgpu::TextureDescriptor descriptor{
			    nullptr,
			    {},
			    webgpu::TextureUsage(flags),
			    webgpu::TextureDimension(flags),
			    {static_cast<std::uint32_t>(width),
				 static_cast<std::uint32_t>(height),
				 static_cast<std::uint32_t>(depth_or_array_layers)},
			    webgpu::ResourceFormat(flags),
			    static_cast<std::uint32_t>(mip_levels),
			    webgpu::SampleCount(flags),
			    0,
			    nullptr
			};
			auto compressed_format = descriptor.format;
			bool compressed = webgpu::BCBlockBytes(compressed_format) != 0u;
			if (compressed) {
				wgpu::Limits limits;
				if (logical_device->impl.GetLimits(&limits) != wgpu::Status::Success) {
					throw std::runtime_error("Failed to query WebGPU BC texture limits");
				}
				std::uint32_t mip_limit = 0u;
				for (auto extent = (std::max)(width, height); extent != 0u; extent >>= 1u) {
					++mip_limit;
				}
				if (width == 0u || height == 0u || depth_or_array_layers == 0u ||
				    mip_levels == 0u || mip_levels > mip_limit ||
				    width > limits.maxTextureDimension2D || height > limits.maxTextureDimension2D ||
				    depth_or_array_layers > limits.maxTextureArrayLayers) {
					throw std::invalid_argument("Invalid BC texture extent or mip count");
				}
				bool software =
				    !logical_device->impl.HasFeature(wgpu::FeatureName::TextureCompressionBC);
				auto kind = webgpu::SoftwareBCKind(compressed_format);
				bool decoded = software || width % 4u != 0u || height % 4u != 0u;
				std::uint32_t vendor_id = 0u;
				if (decoded && kind <= 7u) {
					/// @brief Query once for the decoder and sampling representation decisions made below.
					wgpu::AdapterInfo adapter_info;
					if (logical_device->impl.GetAdapterInfo(&adapter_info) != wgpu::Status::Success) {
						throw std::runtime_error("Failed to query the WebGPU BC decoding profile");
					}
					vendor_id = adapter_info.vendorID;
				}
				if (software && kind == 0u) {
					throw std::invalid_argument(
					    "This WebGPU software BC decoder is not implemented"
					);
				}
				if (software && kind <= 7u) {
					/// @brief Do not substitute another vendor's interpolation profile for an unknown decoder.
					if (vendor_id != 0x10deu && vendor_id != 0x8086u && vendor_id != 0x1002u) {
						throw std::invalid_argument(
						    "Exact software BC1-BC5 interpolation is not implemented for this "
							"adapter"
						);
					}
				}
				if (descriptor.dimension != wgpu::TextureDimension::e2D ||
				    descriptor.sampleCount != 1u ||
				    (descriptor.usage &
				     (wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::StorageBinding |
				      wgpu::TextureUsage::TransientAttachment))) {
					throw std::invalid_argument(
					    "BC textures require single-sampled 2D sampled storage"
					);
				}
				/// @brief Odd extents and absent native BC support use decoded
				/// storage; other aligned textures retain native compressed sampling.
				if (decoded) {
					descriptor.format = webgpu::BCDecodedFormat(compressed_format);
					if (kind >= 4u && kind <= 7u) {
						if (vendor_id == 0x8086u) {
							/// @brief Match Intel BC4/BC5's channel count as well as normalized precision.
							switch (compressed_format) {
								case wgpu::TextureFormat::BC4RUnorm:
									descriptor.format = wgpu::TextureFormat::R16Unorm;
									break;
								case wgpu::TextureFormat::BC4RSnorm:
									descriptor.format = wgpu::TextureFormat::R16Snorm;
									break;
								case wgpu::TextureFormat::BC5RGUnorm:
									descriptor.format = wgpu::TextureFormat::RG16Unorm;
									break;
								default:
									descriptor.format = wgpu::TextureFormat::RG16Snorm;
									break;
							}
						}
						if (vendor_id == 0x1002u) {
							/** @brief Preserve AMD's normalized14 float32 values, including rounding exceptions.
							 * @note Neither half-float nor normalized16 can represent every decoded value.
							 * Filtering must remain available without changing the user's sampler semantics.
							 */
							if (!logical_device->impl.HasFeature(
							        wgpu::FeatureName::Float32Filterable
							    )) {
								throw std::invalid_argument(
								    "Exact AMD BC4/BC5 decoded sampling requires Float32Filterable"
								);
							}
							descriptor.format = wgpu::TextureFormat::RGBA32Float;
						}
					}
					if ((descriptor.format == wgpu::TextureFormat::RGBA16Unorm ||
					     descriptor.format == wgpu::TextureFormat::RGBA16Snorm ||
					     descriptor.format == wgpu::TextureFormat::R16Unorm ||
					     descriptor.format == wgpu::TextureFormat::R16Snorm ||
					     descriptor.format == wgpu::TextureFormat::RG16Unorm ||
					     descriptor.format == wgpu::TextureFormat::RG16Snorm) &&
					    !logical_device->impl.HasFeature(wgpu::FeatureName::TextureFormatsTier1)) {
						throw std::invalid_argument(
						    "Exact BC4/BC5 decoded sampling requires TextureFormatsTier1"
						);
					}
					descriptor.usage |= wgpu::TextureUsage::RenderAttachment;
				}
				descriptor.usage |= wgpu::TextureUsage::CopySrc | wgpu::TextureUsage::CopyDst;
			}
			auto texture = logical_device->impl.CreateTexture(&descriptor);
			auto bc = compressed ?
			    webgpu::CreateBCStorage(logical_device->impl, texture, compressed_format) :
			    webgpu::Resource::BCStorage{};
			return MakeResource(
			    webgpu::Resource{std::move(texture), logical_device->errors, std::move(bc)},
			    ResourceTextureExtent{
			        .width = static_cast<std::uint32_t>(width),
			        .height = static_cast<std::uint32_t>(height),
			        .depth_or_array_layers = static_cast<std::uint32_t>(depth_or_array_layers),
			        .mip_levels = static_cast<std::uint32_t>(mip_levels)
			    },
			    flags,
			    default_clear_value
			);
		}
	};

	template <> struct CreateSampler<webgpu::LogicalDevice> {
		webgpu::LogicalDevice* logical_device;

		Sampler operator()(SamplerDescriptor const& descriptor) const {
			auto api_lock = logical_device->errors->LockApi();
			wgpu::SamplerDescriptor native_descriptor = {
			    .addressModeU = webgpu::SamplerAddressMode(descriptor.address_mode_u),
			    .addressModeV = webgpu::SamplerAddressMode(descriptor.address_mode_v),
			    .addressModeW = webgpu::SamplerAddressMode(descriptor.address_mode_w),
			    .magFilter = webgpu::Filter(descriptor.mag_filter),
			    .minFilter = webgpu::Filter(descriptor.min_filter),
			    .mipmapFilter = webgpu::MipmapFilter(descriptor.mipmap_filter),
			    .lodMinClamp = descriptor.min_lod,
			    .lodMaxClamp = descriptor.max_lod,
			    .compare = webgpu::ComparisonFunction(descriptor.compare_function),
			    .maxAnisotropy = descriptor.max_anisotropy
			};
			return MakeSampler(
			    webgpu::Sampler{logical_device->impl.CreateSampler(&native_descriptor)}
			);
		}
	};

	template <> struct CreateGraphicsPipeline<webgpu::LogicalDevice> {
		webgpu::LogicalDevice* logical_device;

		Pipeline operator()(pipeline::GraphicsPipelineDescriptor const& descriptor) const {
			slang::TargetDesc target{.format = SLANG_WGSL};
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    "webgpu-wgsl"
			);
			auto api_lock = logical_device->errors->LockApi();
			bool has_pipeline_constants = !program.GetInterface().push_constants.empty();
			bool native_immediates = UseNativeImmediates(logical_device, program);
			auto constant_group = BindGroupCount(program.GetInterface());
			auto constant_ranges = MakeConstantRanges(program);

			std::vector<wgpu::ShaderModule> modules;
			modules.reserve(program.GetEntryPoints().size());
			wgpu::ShaderModule vertex_module;
			wgpu::ShaderModule fragment_module;
			wgpu::StringView vertex_entry;
			wgpu::StringView fragment_entry;
			std::ranges::for_each(program.GetEntryPoints(), [&](auto const& entry) {
				if (entry.stage != pipeline::Stage::Vertex &&
				    entry.stage != pipeline::Stage::Fragment) {
					throw std::invalid_argument(
					    "WebGPU graphics pipelines support only vertex and fragment stages"
					);
				}
				auto source_code = ShaderSource(entry, native_immediates, constant_group);
				wgpu::ShaderSourceWGSL source(
				    wgpu::ShaderSourceWGSL::Init{nullptr, {source_code.data(), source_code.size()}}
				);
				wgpu::ShaderModuleDescriptor module_descriptor{.nextInChain = &source};
				auto module = logical_device->impl.CreateShaderModule(&module_descriptor);
				modules.emplace_back(module);
				if (entry.stage == pipeline::Stage::Vertex) {
					if (vertex_module) {
						throw std::invalid_argument(
						    "A WebGPU graphics pipeline cannot contain duplicate vertex stages"
						);
					}
					vertex_module = module;
					vertex_entry = {entry.name.data(), entry.name.size()};
				} else {
					if (fragment_module) {
						throw std::invalid_argument(
						    "A WebGPU graphics pipeline cannot contain duplicate fragment stages"
						);
					}
					fragment_module = module;
					fragment_entry = {entry.name.data(), entry.name.size()};
				}
			});
			if (!vertex_module) {
				throw std::invalid_argument(
				    "A WebGPU graphics pipeline requires one vertex entry point"
				);
			}

			wgpu::Limits limits;
			if (logical_device->impl.GetLimits(&limits) != wgpu::Status::Success) {
				throw std::runtime_error("Failed to query WebGPU vertex buffer limits");
			}
			std::size_t buffer_count = 0u;
			for (auto const& buffer : descriptor.vertex.buffers) {
				if (buffer.slot >= limits.maxVertexBuffers) {
					throw std::out_of_range("WebGPU vertex buffer slot exceeds the device limit");
				}
				buffer_count = std::max(buffer_count, static_cast<std::size_t>(buffer.slot) + 1u);
			}
			/** @brief Keep empty native entries for gaps so creation and binding use the same explicit slots. */
			std::vector<std::vector<wgpu::VertexAttribute>> attributes(buffer_count);
			std::vector<wgpu::VertexBufferLayout> buffers(buffer_count);
			for (auto const& buffer : descriptor.vertex.buffers) {
				if (buffers[buffer.slot].stepMode != wgpu::VertexStepMode::Undefined) {
					throw std::invalid_argument("Duplicate WebGPU vertex buffer slot");
				}
				auto& buffer_attributes = attributes[buffer.slot];
				std::ranges::transform(
				    descriptor.vertex.attributes |
				        std::views::filter([slot = buffer.slot](auto const& attribute) {
					        return attribute.slot == slot;
				        }),
				    std::back_inserter(buffer_attributes),
				    [](auto const& attribute) {
					    return wgpu::VertexAttribute{
					        .format = MapVertexFormat(attribute.format),
					        .offset = attribute.offset,
					        .shaderLocation = attribute.location
					    };
				    }
				);
				buffers[buffer.slot] = wgpu::VertexBufferLayout{
				    .stepMode = MapVertexStepMode(buffer.input_rate),
				    .arrayStride = buffer.stride,
				    .attributeCount = buffer_attributes.size(),
				    .attributes = buffer_attributes.data()
				};
			}

			wgpu::VertexState vertex{
			    .module = vertex_module,
			    .entryPoint = vertex_entry,
			    .bufferCount = buffers.size(),
			    .buffers = buffers.data()
			};
			wgpu::PrimitiveState primitive{
			    .topology = MapPrimitiveTopology(descriptor.primitive.topology),
			    .stripIndexFormat = MapIndexFormat(descriptor.primitive.strip_index_format),
			    .frontFace = MapFrontFace(descriptor.rasterization.front_face),
			    .cullMode = MapCullMode(descriptor.rasterization.cull_mode)
			};

			std::optional<wgpu::DepthStencilState> depth_stencil;
			if (descriptor.depth_stencil) {
				auto depth_write_enabled = wgpu::OptionalBool::False;
				if (descriptor.depth_stencil->depth_write_enabled) {
					depth_write_enabled = wgpu::OptionalBool::True;
				}
				auto depth_compare = wgpu::CompareFunction::Always;
				if (descriptor.depth_stencil->depth_test_enabled) {
					depth_compare = MapCompareOperation(descriptor.depth_stencil->depth_compare);
				}
				depth_stencil = wgpu::DepthStencilState{
				    .format =
				        webgpu::ResourceFormat(ResourceFlags(descriptor.depth_stencil->format)),
				    .depthWriteEnabled = depth_write_enabled,
				    .depthCompare = depth_compare,
				    .stencilFront = MapStencilFace(descriptor.depth_stencil->stencil_front),
				    .stencilBack = MapStencilFace(descriptor.depth_stencil->stencil_back),
				    .stencilReadMask = descriptor.depth_stencil->stencil_read_mask,
				    .stencilWriteMask = descriptor.depth_stencil->stencil_write_mask,
				    .depthBias = descriptor.rasterization.depth_bias.constant,
				    .depthBiasSlopeScale = descriptor.rasterization.depth_bias.slope_scale,
				    .depthBiasClamp = descriptor.rasterization.depth_bias.clamp
				};
			}

			std::vector<wgpu::BlendState> blends;
			std::vector<wgpu::ColorTargetState> color_targets;
			blends.reserve(descriptor.color_targets.size());
			color_targets.reserve(descriptor.color_targets.size());
			std::ranges::for_each(descriptor.color_targets, [&](auto const& target_state) {
				wgpu::BlendState* blend = nullptr;
				if (target_state.blend) {
					blends.emplace_back(
					    wgpu::BlendState{
					        .color =
					            {.operation =
								     MapBlendOperation(target_state.blend->color.operation),
								 .srcFactor =
								     MapBlendFactor(target_state.blend->color.source_factor),
								 .dstFactor =
								     MapBlendFactor(target_state.blend->color.destination_factor)},
					        .alpha = {
					            .operation = MapBlendOperation(target_state.blend->alpha.operation),
					            .srcFactor =
					                MapBlendFactor(target_state.blend->alpha.source_factor),
					            .dstFactor =
					                MapBlendFactor(target_state.blend->alpha.destination_factor)
					        }
					    }
					);
					blend = &blends.back();
				}
				color_targets.emplace_back(
				    wgpu::ColorTargetState{
				        .format = webgpu::ResourceFormat(ResourceFlags(target_state.format)),
				        .blend = blend,
				        .writeMask = static_cast<wgpu::ColorWriteMask>(
				            static_cast<std::uint8_t>(target_state.write_mask)
				        )
				    }
				);
			});

			std::optional<wgpu::FragmentState> fragment;
			if (fragment_module) {
				fragment = wgpu::FragmentState{
				    .module = fragment_module,
				    .entryPoint = fragment_entry,
				    .targetCount = color_targets.size(),
				    .targets = color_targets.data()
				};
			}
			wgpu::RenderPipelineDescriptor pipeline_descriptor{
			    .layout = nullptr,
			    .vertex = vertex,
			    .primitive = primitive,
			    .depthStencil = depth_stencil ? &*depth_stencil : nullptr,
			    .multisample =
			        {.count =
					     webgpu::SampleCount(ResourceFlags(descriptor.multisample.sample_count)),
					 .mask = descriptor.multisample.mask,
					 .alphaToCoverageEnabled = descriptor.multisample.alpha_to_coverage_enabled},
			    .fragment = fragment ? &*fragment : nullptr
			};

			auto native_pipeline = logical_device->impl.CreateRenderPipeline(&pipeline_descriptor);
			std::vector<wgpu::BindGroupLayout> bind_group_layouts;
			auto bind_group_count = BindGroupCount(program.GetInterface()) +
			    (has_pipeline_constants && !native_immediates ? 1u : 0u);
			bind_group_layouts.reserve(bind_group_count);
			std::ranges::transform(
			    std::views::iota(0u, bind_group_count),
			    std::back_inserter(bind_group_layouts),
			    [&](std::uint32_t index) {
				    bool const used = std::ranges::any_of(
				        program.GetInterface().webgpu_active_bindings,
				        [index](auto const& binding) {
					        return binding.first == index;
				        }
				    );
				    if (used ||
					    (has_pipeline_constants && !native_immediates && index == constant_group)) {
					    return native_pipeline.GetBindGroupLayout(index);
				    }
				    return wgpu::BindGroupLayout{};
			    }
			);
			return MakePipeline(
			    webgpu::Pipeline{
			        logical_device->errors,
			        logical_device->impl,
			        std::move(bind_group_layouts),
			        pipeline::MakePipelineBindingMetadata(program.GetInterface()),
			        program.GetInterface().webgpu_active_bindings,
			        std::move(constant_ranges),
			        constant_group,
			        native_immediates,
			        std::move(native_pipeline)
			    }
			);
		}
	};

	template <> struct CreateComputePipeline<webgpu::LogicalDevice> {
		webgpu::LogicalDevice* logical_device;

		Pipeline operator()(pipeline::ComputePipelineDescriptor const& descriptor) const {
			slang::TargetDesc target{.format = SLANG_WGSL};
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    "webgpu-wgsl"
			);
			auto api_lock = logical_device->errors->LockApi();
			bool has_pipeline_constants = !program.GetInterface().push_constants.empty();
			bool native_immediates = UseNativeImmediates(logical_device, program);
			auto constant_group = BindGroupCount(program.GetInterface());
			auto constant_ranges = MakeConstantRanges(program);
			if (program.GetEntryPoints().size() != 1u ||
			    program.GetEntryPoints().front().stage != pipeline::Stage::Compute) {
				throw std::invalid_argument(
				    "A WebGPU compute pipeline requires exactly one compute entry point"
				);
			}

			auto const& entry = program.GetEntryPoints().front();
			auto source_code = ShaderSource(entry, native_immediates, constant_group);
			wgpu::ShaderSourceWGSL source(
			    wgpu::ShaderSourceWGSL::Init{nullptr, {source_code.data(), source_code.size()}}
			);
			wgpu::ShaderModuleDescriptor module_descriptor{.nextInChain = &source};
			auto module = logical_device->impl.CreateShaderModule(&module_descriptor);
			wgpu::ComputePipelineDescriptor pipeline_descriptor{
			    .compute = {.module = module, .entryPoint = {entry.name.data(), entry.name.size()}}
			};
			auto native_pipeline = logical_device->impl.CreateComputePipeline(&pipeline_descriptor);
			std::vector<wgpu::BindGroupLayout> bind_group_layouts;
			auto bind_group_count = BindGroupCount(program.GetInterface()) +
			    (has_pipeline_constants && !native_immediates ? 1u : 0u);
			bind_group_layouts.reserve(bind_group_count);
			std::ranges::transform(
			    std::views::iota(0u, bind_group_count),
			    std::back_inserter(bind_group_layouts),
			    [&](std::uint32_t index) {
				    bool const used = std::ranges::any_of(
				        program.GetInterface().webgpu_active_bindings,
				        [index](auto const& binding) {
					        return binding.first == index;
				        }
				    );
				    if (used ||
					    (has_pipeline_constants && !native_immediates && index == constant_group)) {
					    return native_pipeline.GetBindGroupLayout(index);
				    }
				    return wgpu::BindGroupLayout{};
			    }
			);
			return MakePipeline(
			    webgpu::Pipeline{
			        logical_device->errors,
			        logical_device->impl,
			        std::move(bind_group_layouts),
			        pipeline::MakePipelineBindingMetadata(program.GetInterface()),
			        program.GetInterface().webgpu_active_bindings,
			        std::move(constant_ranges),
			        constant_group,
			        native_immediates,
			        std::move(native_pipeline)
			    }
			);
		}
	};

	template <> struct CreateScheduler<webgpu::LogicalDevice> {
		webgpu::LogicalDevice* logical_device;

		execution::CommandScheduler operator()() const {
			auto constant_page = [this]() {
				auto api_lock = logical_device->errors->LockApi();
				wgpu::BufferDescriptor descriptor{
				    .usage = wgpu::BufferUsage::Uniform | wgpu::BufferUsage::CopyDst,
				    .size = webgpu::CommandSchedulerContext::s_constant_page_size
				};
				return logical_device->impl.CreateBuffer(&descriptor);
			}();
			return execution::MakeCommandScheduler(
			    webgpu::CommandSchedulerContext{
			        logical_device->instance,
			        logical_device->adapter,
			        logical_device->impl,
			        logical_device->errors,
			        std::move(constant_page)
			    }
			);
		}
	};

} // namespace fyuu_rhi
