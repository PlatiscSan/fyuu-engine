module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <string>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <atomic>

#include <variant>

#include <string_view>

#include <source_location>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <slang.h>
#include <slang-com-ptr.h>
#endif // defined(__APPLE__)

module fyuu_rhi;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :resource;
import :pipeline;
import :resource_validation;
import :pipeline_validation;
import :pipeline_dispatching;
import :logical_device_dispatching;
import :cache_lru;
import :slang_session;
import :slang_compiler;
import :metal_instance;
import :metal_shared_handle;
import :metal_logical_device;
import :metal_resource;
import :metal_pipeline;

namespace {
	namespace metal = fyuu_rhi::metal;
	namespace shader = fyuu_rhi::shader;
	namespace pipe = fyuu_rhi::pipeline;
	using Bits = fyuu_rhi::ResourceFlagBits;

	struct RejectPipeline {
		metal::LogicalDevice const& device;

		[[noreturn]] void operator()(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const {
			device.WriteLog(fyuu_rhi::log::Level::Error, message, location);
			throw std::invalid_argument(std::string(message));
		}
	};

	/** @brief Slang may rename an entry point to avoid a reserved MSL identifier. */
	[[nodiscard]] NS::SharedPtr<MTL::Function> LoadFunction(
	    metal::LogicalDevice const& device,
	    slang::IBlob* code
	) {
		auto source = NS::String::string(
		    static_cast<char const*>(code->getBufferPointer()),
		    NS::UTF8StringEncoding
		);
		if (!source) {
			device.LogAndThrow(nullptr, "Decode Metal shader source");
		}
		NS::Error* error = nullptr;
		auto library = NS::TransferPtr(device.GetDevice()->newLibrary(source, nullptr, &error));
		if (!library) {
			device.LogAndThrow(error, "MTL::Device::newLibrary");
		}
		auto* names = library->functionNames();
		if (!names || names->count() != 1) {
			RejectPipeline{device}("Expected one function per Metal entry point");
		}
		auto function = NS::TransferPtr(library->newFunction(names->object<NS::String>(0)));
		if (!function) {
			device.LogAndThrow(nullptr, "MTL::Library::newFunction");
		}
		return function;
	}

	struct CompiledProgram {
		metal::Layout layout;
		std::vector<NS::SharedPtr<MTL::Function>> functions;
		MTL::Size threads{};
	};

	[[nodiscard]] CompiledProgram CompileProgram(
	    metal::LogicalDevice const& device,
	    shader::Program const& program
	) {
		shader::Compiler compiler{
		    program,
		    [&](fyuu_rhi::log::Level level, std::string_view message) {
			    device.WriteLog(level, message);
		    }
		};
		slang::TargetDesc const targets[]{{.format = SLANG_METAL}};
		auto session = compiler.CreateSession(targets);
		auto linked = compiler.LinkProgram(session.get());
		auto* layout = compiler.Layout(linked.get(), 0);
		/// @brief Native addresses can be reused while another thread still has a cached query.
		static std::atomic_uint64_t s_next_id{1};
		CompiledProgram result{
		    .layout = {
		        device,
		        shader::CompiledModules::Capture(session.get(), program, targets[0].profile),
		        s_next_id.fetch_add(1, std::memory_order_relaxed)
		    }
		};
		for (std::size_t i = 0; i < program.entry_points.size(); ++i) {
			auto const& expected = program.entry_points[i];
			auto* entry = layout->getEntryPointByIndex(static_cast<SlangUInt>(i));
			if (!entry || entry->getStage() != shader::ShaderStage(expected.stage)) {
				compiler.Reject(std::format("Slang stage mismatch: {}", expected.name));
			}
			if (expected.stage == pipe::Stage::Compute) {
				SlangUInt size[3]{};
				entry->getComputeThreadGroupSize(3, size);
				if (!size[0] || !size[1] || !size[2]) {
					compiler.Reject("Metal compute requires fixed nonzero thread group dimensions");
				}
				result.threads = MTL::Size{size[0], size[1], size[2]};
			}
			Slang::ComPtr<slang::IBlob> code, diagnostics;
			auto const status = linked->getEntryPointCode(
			    static_cast<SlangInt>(i),
			    0,
			    code.writeRef(),
			    diagnostics.writeRef()
			);
			compiler.Check(diagnostics.get(), status, expected.name);
			if (!code || !code->getBufferSize()) {
				compiler.Reject("Slang produced empty Metal source");
			}
			result.functions.push_back(LoadFunction(device, code.get()));
		}
		return result;
	}

	/** @brief Recreate the paired logical and native layouts on the calling Slang thread. */
	[[nodiscard]] shader::CompiledModules::Layouts ReflectBindings(metal::Layout const& layout) {
		(void)fyuu_rhi::GetThreadSlangSession();
		static thread_local fyuu_rhi::cache::
		    QueryCache<std::uint64_t, shader::CompiledModules::Layouts, 8>
		        s_layouts;
		return s_layouts.GetOrCreate(layout.id, [&] {
			return layout.modules.GetLayouts(SLANG_METAL);
		});
	}

	[[nodiscard]] MTL::VertexFormat VertexFormat(Bits format, RejectPipeline const& Fail) {
		switch (format) {
			case Bits::R8Unorm:
				return MTL::VertexFormatUCharNormalized;
			case Bits::R8Snorm:
				return MTL::VertexFormatCharNormalized;
			case Bits::R8Uint:
				return MTL::VertexFormatUChar;
			case Bits::R8Sint:
				return MTL::VertexFormatChar;
			case Bits::R8G8Unorm:
				return MTL::VertexFormatUChar2Normalized;
			case Bits::R8G8Snorm:
				return MTL::VertexFormatChar2Normalized;
			case Bits::R8G8Uint:
				return MTL::VertexFormatUChar2;
			case Bits::R8G8Sint:
				return MTL::VertexFormatChar2;
			case Bits::R8G8B8A8Unorm:
				return MTL::VertexFormatUChar4Normalized;
			case Bits::R8G8B8A8Snorm:
				return MTL::VertexFormatChar4Normalized;
			case Bits::R8G8B8A8Uint:
				return MTL::VertexFormatUChar4;
			case Bits::R8G8B8A8Sint:
				return MTL::VertexFormatChar4;
			case Bits::R16Unorm:
				return MTL::VertexFormatUShortNormalized;
			case Bits::R16Snorm:
				return MTL::VertexFormatShortNormalized;
			case Bits::R16Uint:
				return MTL::VertexFormatUShort;
			case Bits::R16Sint:
				return MTL::VertexFormatShort;
			case Bits::R16Float:
				return MTL::VertexFormatHalf;
			case Bits::R16G16Unorm:
				return MTL::VertexFormatUShort2Normalized;
			case Bits::R16G16Snorm:
				return MTL::VertexFormatShort2Normalized;
			case Bits::R16G16Uint:
				return MTL::VertexFormatUShort2;
			case Bits::R16G16Sint:
				return MTL::VertexFormatShort2;
			case Bits::R16G16Float:
				return MTL::VertexFormatHalf2;
			case Bits::R16G16B16A16Unorm:
				return MTL::VertexFormatUShort4Normalized;
			case Bits::R16G16B16A16Snorm:
				return MTL::VertexFormatShort4Normalized;
			case Bits::R16G16B16A16Uint:
				return MTL::VertexFormatUShort4;
			case Bits::R16G16B16A16Sint:
				return MTL::VertexFormatShort4;
			case Bits::R16G16B16A16Float:
				return MTL::VertexFormatHalf4;
			case Bits::R32Uint:
				return MTL::VertexFormatUInt;
			case Bits::R32Sint:
				return MTL::VertexFormatInt;
			case Bits::R32Float:
				return MTL::VertexFormatFloat;
			case Bits::R32G32Uint:
				return MTL::VertexFormatUInt2;
			case Bits::R32G32Sint:
				return MTL::VertexFormatInt2;
			case Bits::R32G32Float:
				return MTL::VertexFormatFloat2;
			case Bits::R32G32B32A32Uint:
				return MTL::VertexFormatUInt4;
			case Bits::R32G32B32A32Sint:
				return MTL::VertexFormatInt4;
			case Bits::R32G32B32A32Float:
				return MTL::VertexFormatFloat4;
			case Bits::R32G32B32Float:
				return MTL::VertexFormatFloat3;
			default:
				Fail("Unsupported Metal vertex attribute format");
		}
	}
	[[nodiscard]] MTL::BlendFactor BlendFactor(
	    pipe::BlendFactor value,
	    RejectPipeline const& Fail,
	    bool alpha
	) {
		switch (value) {
			case pipe::BlendFactor::Zero:
				return MTL::BlendFactorZero;
			case pipe::BlendFactor::One:
				return MTL::BlendFactorOne;
			case pipe::BlendFactor::SourceColor:
				return MTL::BlendFactorSourceColor;
			case pipe::BlendFactor::OneMinusSourceColor:
				return MTL::BlendFactorOneMinusSourceColor;
			case pipe::BlendFactor::SourceAlpha:
				return MTL::BlendFactorSourceAlpha;
			case pipe::BlendFactor::OneMinusSourceAlpha:
				return MTL::BlendFactorOneMinusSourceAlpha;
			case pipe::BlendFactor::DestinationColor:
				return MTL::BlendFactorDestinationColor;
			case pipe::BlendFactor::OneMinusDestinationColor:
				return MTL::BlendFactorOneMinusDestinationColor;
			case pipe::BlendFactor::DestinationAlpha:
				return MTL::BlendFactorDestinationAlpha;
			case pipe::BlendFactor::OneMinusDestinationAlpha:
				return MTL::BlendFactorOneMinusDestinationAlpha;
			case pipe::BlendFactor::SourceAlphaSaturated:
				return MTL::BlendFactorSourceAlphaSaturated;
			case pipe::BlendFactor::Constant:
				return alpha ? MTL::BlendFactorBlendAlpha : MTL::BlendFactorBlendColor;
			case pipe::BlendFactor::OneMinusConstant:
				return alpha ? MTL::BlendFactorOneMinusBlendAlpha :
				               MTL::BlendFactorOneMinusBlendColor;
			default:
				Fail("Invalid Metal BlendFactor");
		}
	}

	[[nodiscard]] MTL::BlendOperation BlendOperation(
	    pipe::BlendOperation value,
	    RejectPipeline const& Fail
	) {
		switch (value) {
			case pipe::BlendOperation::Add:
				return MTL::BlendOperationAdd;
			case pipe::BlendOperation::Subtract:
				return MTL::BlendOperationSubtract;
			case pipe::BlendOperation::ReverseSubtract:
				return MTL::BlendOperationReverseSubtract;
			case pipe::BlendOperation::Min:
				return MTL::BlendOperationMin;
			case pipe::BlendOperation::Max:
				return MTL::BlendOperationMax;
			default:
				Fail("Invalid Metal BlendOperation");
		}
	}

	[[nodiscard]] MTL::CompareFunction Compare(
	    pipe::CompareOperation value,
	    RejectPipeline const& Fail
	) {
		switch (value) {
			case pipe::CompareOperation::Never:
				return MTL::CompareFunctionNever;
			case pipe::CompareOperation::Less:
				return MTL::CompareFunctionLess;
			case pipe::CompareOperation::Equal:
				return MTL::CompareFunctionEqual;
			case pipe::CompareOperation::LessEqual:
				return MTL::CompareFunctionLessEqual;
			case pipe::CompareOperation::Greater:
				return MTL::CompareFunctionGreater;
			case pipe::CompareOperation::NotEqual:
				return MTL::CompareFunctionNotEqual;
			case pipe::CompareOperation::GreaterEqual:
				return MTL::CompareFunctionGreaterEqual;
			case pipe::CompareOperation::Always:
				return MTL::CompareFunctionAlways;
			default:
				Fail("Invalid Metal CompareOperation");
		}
	}

	[[nodiscard]] MTL::StencilOperation Stencil(
	    pipe::StencilOperation value,
	    RejectPipeline const& Fail
	) {
		switch (value) {
			case pipe::StencilOperation::Keep:
				return MTL::StencilOperationKeep;
			case pipe::StencilOperation::Zero:
				return MTL::StencilOperationZero;
			case pipe::StencilOperation::Replace:
				return MTL::StencilOperationReplace;
			case pipe::StencilOperation::Invert:
				return MTL::StencilOperationInvert;
			case pipe::StencilOperation::IncrementClamp:
				return MTL::StencilOperationIncrementClamp;
			case pipe::StencilOperation::DecrementClamp:
				return MTL::StencilOperationDecrementClamp;
			case pipe::StencilOperation::IncrementWrap:
				return MTL::StencilOperationIncrementWrap;
			case pipe::StencilOperation::DecrementWrap:
				return MTL::StencilOperationDecrementWrap;
			default:
				Fail("Invalid Metal StencilOperation");
		}
	}

	[[nodiscard]] MTL::PrimitiveType Topology(
	    pipe::PrimitiveTopology value,
	    RejectPipeline const& Fail
	) {
		switch (value) {
			case pipe::PrimitiveTopology::PointList:
				return MTL::PrimitiveTypePoint;
			case pipe::PrimitiveTopology::LineList:
				return MTL::PrimitiveTypeLine;
			case pipe::PrimitiveTopology::LineStrip:
				return MTL::PrimitiveTypeLineStrip;
			case pipe::PrimitiveTopology::TriangleList:
				return MTL::PrimitiveTypeTriangle;
			case pipe::PrimitiveTopology::TriangleStrip:
				return MTL::PrimitiveTypeTriangleStrip;
			default:
				Fail("Invalid Metal PrimitiveTopology");
		}
	}

	[[nodiscard]] MTL::ColorWriteMask WriteMask(pipe::ColorWriteMask mask) {
		using Mask = pipe::ColorWriteMask;
		MTL::ColorWriteMask result = MTL::ColorWriteMaskNone;
		if ((mask & Mask::Red) != Mask::None) {
			result |= MTL::ColorWriteMaskRed;
		}
		if ((mask & Mask::Green) != Mask::None) {
			result |= MTL::ColorWriteMaskGreen;
		}
		if ((mask & Mask::Blue) != Mask::None) {
			result |= MTL::ColorWriteMaskBlue;
		}
		if ((mask & Mask::Alpha) != Mask::None) {
			result |= MTL::ColorWriteMaskAlpha;
		}
		return result;
	}

	[[nodiscard]] NS::SharedPtr<MTL::DepthStencilState> CreateDepthStencilState(
	    metal::LogicalDevice const& device,
	    pipe::DepthStencilState const& state
	) {
		RejectPipeline const Fail{device};
		auto descriptor = NS::TransferPtr(MTL::DepthStencilDescriptor::alloc()->init());
		descriptor->setDepthCompareFunction(
		    state.depth_test_enabled ? Compare(state.depth_compare, Fail) :
		                               MTL::CompareFunctionAlways
		);
		descriptor->setDepthWriteEnabled(state.depth_write_enabled);
		if (state.stencil_enabled) {
			for (auto const* face : {&state.stencil_front, &state.stencil_back}) {
				auto native = NS::TransferPtr(MTL::StencilDescriptor::alloc()->init());
				native->setStencilCompareFunction(Compare(face->compare, Fail));
				native->setStencilFailureOperation(Stencil(face->fail_operation, Fail));
				native->setDepthFailureOperation(Stencil(face->depth_fail_operation, Fail));
				native->setDepthStencilPassOperation(Stencil(face->pass_operation, Fail));
				native->setReadMask(state.stencil_read_mask);
				native->setWriteMask(state.stencil_write_mask);
				if (face == &state.stencil_front) {
					descriptor->setFrontFaceStencil(native.get());
				} else {
					descriptor->setBackFaceStencil(native.get());
				}
			}
		}
		auto result = NS::TransferPtr(device.GetDevice()->newDepthStencilState(descriptor.get()));
		if (!result) {
			device.LogAndThrow(nullptr, "MTL::Device::newDepthStencilState");
		}
		return result;
	}

	void Bind(
	    metal::ResourceGroupBuilder& builder,
	    std::string_view path,
	    std::uint32_t element,
	    metal::Value&& value
	) {
		auto device = std::visit(
		    [](auto const& state) {
			    return state.GetLayout().device;
		    },
		    builder.pipeline
		);
		RejectPipeline const Fail{device};
		if (path.empty() || path.front() == '.' || path.back() == '.' || path.contains("..") ||
		    path.contains('\0')) {
			Fail("Invalid Metal resource binding path");
		}
		auto* queue = device.Get().get();
		std::visit(
		    [&]<class T>(T const& item) {
			    if constexpr (std::is_same_v<T, metal::BufferView>) {
				    if (!item.header.buffer ||
					    item.header.buffer.GetLogicalDevice().Get().get() != queue) {
					    Fail("Metal buffer belongs to another device");
				    }
			    } else if constexpr (std::is_same_v<T, metal::TextureView>) {
				    if (!item || item.GetLogicalDevice().Get().get() != queue) {
					    Fail("Metal texture belongs to another device");
				    }
			    } else if constexpr (std::is_same_v<T, metal::Sampler>) {
				    if (!item || item->device() != queue->device()) {
					    Fail("Metal sampler belongs to another device");
				    }
			    } else {
				    if (!item.texture || item.texture.GetLogicalDevice().Get().get() != queue ||
					    !item.sampler || item.sampler->device() != queue->device()) {
					    Fail("Metal combined binding belongs to another device");
				    }
			    }
		    },
		    value
		);
		for (auto& binding : builder.bindings) {
			if (binding.path == path && binding.element == element) {
				binding.value = std::move(value);
				return;
			}
		}
		builder.bindings.push_back({std::string(path), std::move(value), element});
	}

	void ValidateBinding(
	    metal::Value const& value,
	    fyuu_rhi::ResourceFlags const& flags,
	    bool texels,
	    RejectPipeline const& Fail
	) {
		bool const sampler = flags.Contains(Bits::SamplerBinding);
		bool const sampled = flags.Contains(Bits::TextureBinding);
		bool const storage = flags.Contains(Bits::StorageBinding);
		bool const buffer = flags.Contains(Bits::StorageBuffer) && !texels;
		auto const valid = std::visit(
		    [&]<class T>(T const& item) -> bool {
			    if constexpr (std::is_same_v<T, metal::BufferView>) {
				    return (flags.Contains(Bits::UniformBuffer) &&
					        (item.header.usage & metal::BufferViewHeader::Uniform)) ||
				        (buffer && (item.header.usage & metal::BufferViewHeader::Storage));
			    } else if constexpr (std::is_same_v<T, metal::Sampler>) {
				    return sampler && !sampled;
			    } else if constexpr (std::is_same_v<T, metal::Combined>) {
				    return sampler && sampled &&
				        (item.texture.GetUsage() & metal::TextureView::Sampled) &&
				        item.texture->textureType() != MTL::TextureTypeTextureBuffer;
			    } else {
				    return !buffer && !sampler &&
				        texels == (item->textureType() == MTL::TextureTypeTextureBuffer) &&
				        ((storage && (item.GetUsage() & T::Storage)) ||
						 (sampled && (item.GetUsage() & T::Sampled)));
			    }
		    },
		    value
		);
		if (!valid) {
			Fail("Metal binding does not match the reflected resource type or usage");
		}
	}
} // namespace

namespace fyuu_rhi::metal {
	ConstantRange GetConstantRange(Layout const& layout, std::uint32_t slot) {
		auto layouts = ReflectBindings(layout);
		using Category = slang::ParameterCategory;
		std::uint32_t index = 0;
		for (unsigned i = 0; i < layouts.layout->getParameterCount(); ++i) {
			auto* variable = layouts.layout->getParameterByIndex(i);
			if (!shader::HasCategory(variable, Category::PushConstantBuffer) || index++ != slot) {
				continue;
			}
			auto* native = layouts.native->getParameterByIndex(i);
			auto* type = native->getTypeLayout();
			auto* block = type->getElementTypeLayout();
			return {
			    native->getBindingIndex(),
			    shader::CheckedUint32(
			        (block ? block : type)->getSize(Category::Uniform),
			        "Metal constant size"
			    )
			};
		}
		throw std::out_of_range("Invalid Metal pipeline constant slot");
	}
} // namespace fyuu_rhi::metal

namespace fyuu_rhi {
	metal::Pipeline CreateComputePipeline<metal::LogicalDevice>::operator()(
	    pipeline::ComputePipelineDescriptor const& descriptor
	) const {
		RejectPipeline const Fail{logical_device};
		ValidateComputePipeline(descriptor, Fail);
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		auto program = CompileProgram(logical_device, descriptor.program);
		NS::Error* error = nullptr;
		auto state = NS::TransferPtr(logical_device.GetDevice()->newComputePipelineState(
		    program.functions.front().get(),
		    &error
		));
		if (!state) {
			logical_device.LogAndThrow(error, "MTL::Device::newComputePipelineState");
		}
		auto const threads = program.threads;
		if (threads.width >
		    state->maxTotalThreadsPerThreadgroup() / threads.height / threads.depth) {
			Fail("Compute thread group exceeds the Metal pipeline limit");
		}
		return metal::ComputePipeline{
		    std::move(state),
		    metal::NoChild{},
		    metal::ComputeLayout{std::move(program.layout), threads}
		};
	}

	metal::Pipeline CreateGraphicsPipeline<metal::LogicalDevice>::operator()(
	    pipeline::GraphicsPipelineDescriptor const& descriptor
	) const {
		RejectPipeline const Fail{logical_device};
		auto const stages = ValidateGraphicsPipeline(descriptor, Fail);
		if (!stages.vertex || stages.geometry || stages.hull || stages.domain) {
			Fail("Metal graphics requires a vertex stage and an optional fragment stage");
		}
		if (descriptor.color_targets.size() > 8 || descriptor.multisample.mask != 0xffffffffu) {
			Fail("Unsupported Metal color target count or sample mask");
		}
		auto const bit = descriptor.multisample.sample_count;
		if (bit < Bits::Sample1 || bit > Bits::Sample64) {
			Fail("Invalid Metal sample count");
		}
		auto const samples =
		    1u << (static_cast<unsigned>(bit) - static_cast<unsigned>(Bits::Sample1));
		if (!logical_device.GetDevice()->supportsTextureSampleCount(samples)) {
			Fail("Unsupported Metal sample count");
		}
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		auto native = NS::TransferPtr(MTL::RenderPipelineDescriptor::alloc()->init());
		auto const primitive = Topology(descriptor.primitive.topology, Fail);
		if (descriptor.primitive.strip_index_format && primitive != MTL::PrimitiveTypeLineStrip &&
		    primitive != MTL::PrimitiveTypeTriangleStrip) {
			Fail("Strip index format requires a strip topology");
		}
		native->setInputPrimitiveTopology(
		    primitive == MTL::PrimitiveTypePoint ? MTL::PrimitiveTopologyClassPoint :
		        (primitive == MTL::PrimitiveTypeLine || primitive == MTL::PrimitiveTypeLineStrip) ?
		                                           MTL::PrimitiveTopologyClassLine :
		                                           MTL::PrimitiveTopologyClassTriangle
		);
		native->setRasterSampleCount(samples);
		native->setAlphaToCoverageEnabled(descriptor.multisample.alpha_to_coverage_enabled);
		if (!descriptor.vertex.attributes.empty() || !descriptor.vertex.buffers.empty()) {
			auto vertex = NS::TransferPtr(MTL::VertexDescriptor::alloc()->init());
			std::uint32_t slots = 0, locations = 0;
			/// @brief Vertex streams descend from slot 30 so shader buffers can grow from slot zero.
			for (auto const& buffer : descriptor.vertex.buffers) {
				if (buffer.slot >= 31 || !buffer.stride || (slots & (1u << buffer.slot))) {
					Fail("Invalid Metal vertex buffer layout");
				}
				slots |= 1u << buffer.slot;
				auto* layout = vertex->layouts()->object(30 - buffer.slot);
				layout->setStride(buffer.stride);
				layout->setStepFunction(
				    buffer.input_rate == pipeline::VertexInputRate::Instance ?
				        MTL::VertexStepFunctionPerInstance :
				        MTL::VertexStepFunctionPerVertex
				);
				layout->setStepRate(1);
			}
			for (auto const& attribute : descriptor.vertex.attributes) {
				if (attribute.location >= 31 || attribute.slot >= 31 ||
				    !(slots & (1u << attribute.slot)) || (locations & (1u << attribute.location))) {
					Fail("Invalid Metal vertex attribute location or slot");
				}
				locations |= 1u << attribute.location;
				auto* item = vertex->attributes()->object(attribute.location);
				item->setBufferIndex(30 - attribute.slot);
				item->setOffset(attribute.offset);
				item->setFormat(VertexFormat(attribute.format, Fail));
			}
			native->setVertexDescriptor(vertex.get());
		}
		for (std::size_t i = 0; i < descriptor.color_targets.size(); ++i) {
			auto const& target = descriptor.color_targets[i];
			auto* item = native->colorAttachments()->object(i);
			item->setPixelFormat(
			    SelectTextureFormat(ResourceFlags{target.format}, metal::s_formats, Fail).native
			);
			item->setWriteMask(WriteMask(target.write_mask));
			if (target.blend) {
				auto const& color = target.blend->color;
				auto const& alpha = target.blend->alpha;
				item->setBlendingEnabled(true);
				item->setSourceRGBBlendFactor(BlendFactor(color.source_factor, Fail, false));
				item->setDestinationRGBBlendFactor(
				    BlendFactor(color.destination_factor, Fail, false)
				);
				item->setRgbBlendOperation(BlendOperation(color.operation, Fail));
				item->setSourceAlphaBlendFactor(BlendFactor(alpha.source_factor, Fail, true));
				item->setDestinationAlphaBlendFactor(
				    BlendFactor(alpha.destination_factor, Fail, true)
				);
				item->setAlphaBlendOperation(BlendOperation(alpha.operation, Fail));
			}
		}
		if (descriptor.depth_stencil) {
			auto const& depth = *descriptor.depth_stencil;
			auto const format =
			    SelectTextureFormat(ResourceFlags{depth.format}, metal::s_formats, Fail).native;
			bool const stencil =
			    depth.format == Bits::D24UnormS8Uint || depth.format == Bits::D32FloatS8X24Uint;
			if (!stencil &&
			    (depth.stencil_enabled ||
			     (depth.format != Bits::D16Unorm && depth.format != Bits::D32Float))) {
				Fail("Incompatible Metal depth or stencil format");
			}
			native->setDepthAttachmentPixelFormat(format);
			if (stencil) {
				native->setStencilAttachmentPixelFormat(format);
			}
		}
		auto program = CompileProgram(logical_device, descriptor.program);
		native->setVertexFunction(program.functions[*stages.vertex].get());
		if (stages.fragment) {
			native->setFragmentFunction(program.functions[*stages.fragment].get());
		}
		NS::Error* error = nullptr;
		auto state = NS::TransferPtr(
		    logical_device.GetDevice()->newRenderPipelineState(native.get(), &error)
		);
		if (!state) {
			logical_device.LogAndThrow(error, "MTL::Device::newRenderPipelineState");
		}
		return metal::RenderPipeline{
		    std::move(state),
		    descriptor.depth_stencil ?
		        CreateDepthStencilState(logical_device, *descriptor.depth_stencil) :
		        NS::SharedPtr<MTL::DepthStencilState>{},
		    metal::RenderLayout{std::move(program.layout), descriptor.rasterization, primitive}
		};
	}

	std::vector<pipeline::GlobalVariableMetadata> GetGlobalVariables<
	    metal::Pipeline>::operator()() const {
		return std::visit(
		    [](auto const& state) {
			    auto layouts = ReflectBindings(state.GetLayout());
			    auto* scope = layouts.layout->getGlobalParamsTypeLayout();
			    using Kind = slang::TypeReflection::Kind;
			    if (scope->getKind() == Kind::ConstantBuffer ||
				    scope->getKind() == Kind::ParameterBlock) {
				    scope = scope->getElementTypeLayout();
			    }
			    return shader::ReflectFields(scope);
		    },
		    pipeline
		);
	}

	metal::ResourceGroupBuilder CreateResourceGroupBuilder<metal::Pipeline>::operator()(
	    std::string_view name
	) const {
		if (name.empty()) {
			throw std::invalid_argument("Metal resource group name cannot be empty");
		}
		return {.pipeline = pipeline, .name = std::string(name)};
	}

	void BindBuffer<metal::ResourceGroupBuilder, metal::Resource>::operator()(
	    std::string_view path,
	    metal::Resource const& buffer,
	    std::size_t offset,
	    std::size_t size,
	    std::uint32_t array_element
	) const {
		std::visit(
		    [&]<class T>(T const& source) {
			    if constexpr (std::is_same_v<T, metal::Buffer>) {
				    auto const owner = source.GetLogicalDevice();
				    RejectPipeline const Fail{owner};
				    auto const capacity = source->length();
				    if (!size || offset >= capacity ||
					    (size != pipeline::PipelineWholeBuffer && size > capacity - offset)) {
					    Fail("Invalid Metal buffer binding range");
				    }
				    auto const flags = source.GetFlags();
				    using View = metal::BufferView;
				    auto const usage =
				        (flags.Contains(Bits::UniformBuffer) ? metal::BufferViewHeader::Uniform :
						                                       0) |
				        (flags.Contains(Bits::StorageBuffer) ? metal::BufferViewHeader::Storage :
						                                       0);
				    if (!usage) {
					    Fail("Metal binding requires a uniform or storage buffer");
				    }
				    Bind(
				        builder,
				        path,
				        array_element,
				        View{metal::BufferViewHeader{
				            source,
				            offset,
				            size == pipeline::PipelineWholeBuffer ? capacity - offset : size,
				            static_cast<std::uint8_t>(usage)
				        }}
				    );
			    } else {
				    throw std::invalid_argument("Metal buffer binding requires a buffer");
			    }
		    },
		    buffer
		);
	}

	void BindView<metal::ResourceGroupBuilder, metal::View>::operator()(
	    std::string_view path,
	    metal::View const& view,
	    std::uint32_t array_element
	) const {
		std::visit(
		    [&](auto const& item) {
			    Bind(builder, path, array_element, item);
		    },
		    view
		);
	}

	void BindSampler<metal::ResourceGroupBuilder, metal::Sampler>::operator()(
	    std::string_view path,
	    metal::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		Bind(builder, path, array_element, sampler);
	}

	void BindCombined<metal::ResourceGroupBuilder, metal::View, metal::Sampler>::operator()(
	    std::string_view path,
	    metal::View const& view,
	    metal::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		std::visit(
		    [&]<class T>(T const& item) {
			    if constexpr (std::is_same_v<T, metal::TextureView>) {
				    Bind(builder, path, array_element, metal::Combined{item, sampler});
			    } else {
				    throw std::invalid_argument("Metal combined binding requires a texture");
			    }
		    },
		    view
		);
	}

	metal::ResourceGroup BuildResourceGroup<metal::ResourceGroupBuilder>::operator()() const {
		using Category = slang::ParameterCategory;
		using Binding = metal::ResourceGroupBuilder::Binding;
		auto const& layout = std::visit(
		    [](auto const& state) -> metal::Layout const& {
			    return state.GetLayout();
		    },
		    builder.pipeline
		);
		RejectPipeline const Fail{layout.device};
		auto layouts = ReflectBindings(layout);
		std::vector<metal::ResourceGroup::Binding> bindings;
		bindings.reserve(builder.bindings.size());
		std::ranges::sort(builder.bindings, {}, &Binding::path);
		std::vector<std::string_view> matched;
		shader::VisitBindings(
		    layouts.layout,
		    layouts.native,
		    [&](shader::DescriptorBinding const& descriptor, shader::BindingLocation const& field) {
			    std::string path;
			    for (auto const* part = &field; part; part = part->parent) {
				    if (part != &field && part->block && !part->parent) {
					    break;
				    }
				    auto* variable = part->block && !part->parent ? part->block : part->variable;
				    auto const* name = variable->getName();
				    if (!name || !*name) {
					    Fail("Missing Slang binding name");
				    }
				    path = path.empty() ? std::string(name) : std::format("{}.{}", name, path);
			    }
			    auto const range =
			        std::ranges::equal_range(builder.bindings, path, {}, &Binding::path);
			    if (range.empty()) {
				    return;
			    }
			    if (std::ranges::contains(matched, path)) {
				    Fail(std::format("Ambiguous Metal binding '{}'", path));
			    }
			    matched.push_back(range.front().path);
			    if (range.size() != descriptor.count) {
				    Fail(std::format("Incomplete Metal binding array '{}'", path));
			    }
			    auto* type = field.variable->getTypeLayout();
			    bool const texels = (type->unwrapArray()->getResourceShape() &
				                     SLANG_RESOURCE_BASE_SHAPE_MASK) == SLANG_TEXTURE_BUFFER;
			    bool const combined = descriptor.flags.Contains(Bits::TextureBinding) &&
			        descriptor.flags.Contains(Bits::SamplerBinding);
			    constexpr auto direct = std::numeric_limits<std::uint32_t>::max();
			    auto const category =
			        combined ? Category::ShaderResource : field.variable->getCategory();
			    auto const slot =
			        field.block ? field.block->getBindingIndex() : field.Offset(category);
			    auto const sampler_slot =
			        combined && !field.block ? field.Offset(Category::SamplerState) : direct;
			    std::size_t base = 0, stride = 0;
			    std::uint32_t argument_size = 0;
			    if (field.block && field.parent) {
				    /// @brief Default Metal reflection counts argument IDs. Tier 2 reports byte offsets.
				    for (auto const* part = &field; part->parent; part = part->parent) {
					    auto* parent = layouts.native->getTypeLayout(
					        part->parent->variable->getTypeLayout()->getType(),
					        slang::LayoutRules::MetalArgumentBufferTier2
					    );
					    auto const index =
					        parent ? parent->findFieldIndexByName(part->variable->getName()) : -1;
					    if (index < 0) {
						    Fail("Missing Metal argument buffer field");
					    }
					    auto* member = parent->getFieldByIndex(static_cast<unsigned>(index));
					    if (!part->parent->parent) {
						    argument_size = shader::CheckedUint32(
						        parent->getSize(Category::Uniform),
						        "Metal argument buffer size"
						    );
					    }
					    base += shader::CheckedUint32(
					        member->getOffset(Category::Uniform),
					        "Metal argument offset"
					    );
					    if (part == &field && type->isArray()) {
						    stride = shader::CheckedUint32(
						        member->getTypeLayout()->getElementStride(
						            SLANG_PARAMETER_CATEGORY_UNIFORM
						        ),
						        "Metal argument stride"
						    );
					    }
				    }
			    }
			    std::ranges::sort(range, {}, &Binding::element);
			    for (auto const& entry : range) {
				    if (entry.element >= descriptor.count) {
					    Fail("Metal binding index exceeds the reflected array size");
				    }
				    ValidateBinding(entry.value, descriptor.flags, texels, Fail);
				    auto const offset = field.block && field.parent ?
				        shader::CheckedUint32(
				            base + stride * entry.element,
				            "Metal argument offset"
				        ) :
				        direct;
				    bindings.push_back(
				        {entry.value,
						 field.block ? slot : slot + entry.element,
						 offset,
						 sampler_slot == direct ? direct : sampler_slot + entry.element,
						 argument_size}
				    );
			    }
		    }
		);
		if (bindings.size() != builder.bindings.size()) {
			Fail("Unknown Metal resource binding path");
		}
		builder.bindings.clear();
		return {std::move(builder.pipeline), std::move(bindings), std::move(builder.name)};
	}

	std::string_view GetResourceGroupName<metal::ResourceGroup>::operator()() const noexcept {
		return group.name;
	}
} // namespace fyuu_rhi
#endif // defined(__APPLE__)
