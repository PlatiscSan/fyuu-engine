module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <string>

#include <cmath>

#include <cstdint>
#include <type_traits>

#include <array>

#include <variant>

#include <string_view>

#include <source_location>

#include <bit>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :resource_validation;
import :webgpu_shared_handle;
import :webgpu_instance;
import :webgpu_logical_device;
import :webgpu_resource;
import :webgpu_utility;

namespace fyuu_rhi::webgpu {
	[[nodiscard]] LogicalDevice Resource::GetLogicalDevice() const noexcept {
		return GetHeader().device;
	}

	decltype(ResourceHeader::additional_data) Resource::GetAdditionalData() const {
		return GetHeader().additional_data;
	}

	[[nodiscard]] LogicalDevice View::GetLogicalDevice() const noexcept {
		return GetHeader();
	}

	[[nodiscard]] LogicalDevice Sampler::GetLogicalDevice() const noexcept {
		return GetHeader();
	}
} // namespace fyuu_rhi::webgpu

namespace {
	/** @brief Selects native or decoded sampling and lays out the original BC mip chain. */
	[[nodiscard]] wgpu::BufferDescriptor PrepareBCStorage(
	    wgpu::TextureDescriptor& texture,
	    fyuu_rhi::webgpu::TextureFormat const& format,
	    auto const& Reject,
	    fyuu_rhi::webgpu::LogicalDevice const& owner,
	    auto const& DescribeFailure
	) {
		return owner.WithDevice([&](wgpu::Device const& device) {
			using Feature = wgpu::FeatureName;
			using Format = wgpu::TextureFormat;
			using Usage = wgpu::TextureUsage;
			auto const& size = texture.size;
			wgpu::Limits limits;
			auto const limits_status = device.GetLimits(&limits);
			if (limits_status != wgpu::Status::Success) {
				owner.LogAndThrow(limits_status, DescribeFailure("Device::GetLimits"));
			}
			if (size.width > limits.maxTextureDimension2D ||
			    size.height > limits.maxTextureDimension2D ||
			    size.depthOrArrayLayers > limits.maxTextureArrayLayers) {
				Reject("BC texture dimensions exceed WebGPU device limits");
			}

			bool const software = !device.HasFeature(Feature::TextureCompressionBC);
			texture.usage |= Usage::CopySrc | Usage::CopyDst;
			if (software || size.width % 4u || size.height % 4u) {
				texture.format = format.decoded;
				texture.usage |= Usage::RenderAttachment;
				bool const bc4_or_bc5 =
				    format.decoded == Format::RGBA16Unorm || format.decoded == Format::RGBA16Snorm;
				bool const bc6_or_bc7 = format.native == Format::BC6HRGBUfloat ||
				    format.native == Format::BC6HRGBFloat || format.native == Format::BC7RGBAUnorm ||
				    format.native == Format::BC7RGBAUnormSrgb;
				if (bc4_or_bc5 || (software && !bc6_or_bc7)) {
					wgpu::AdapterInfo adapter;
					auto const adapter_status = device.GetAdapterInfo(&adapter);
					if (adapter_status != wgpu::Status::Success) {
						owner.LogAndThrow(adapter_status, DescribeFailure("Device::GetAdapterInfo"));
					}
					constexpr auto nvidia = 0x10deu;
					constexpr auto intel = 0x8086u;
					constexpr auto amd = 0x1002u;
					if (software && adapter.vendorID != nvidia && adapter.vendorID != intel &&
					    adapter.vendorID != amd) {
						Reject("Exact software BC1-BC5 interpolation is unavailable for this adapter");
					}
					/** @brief Match each adapter's sampled channel count and interpolation precision. */
					if (bc4_or_bc5 && adapter.vendorID == amd) {
						if (!device.HasFeature(Feature::Float32Filterable)) {
							Reject("Exact AMD BC4/BC5 decoded sampling requires Float32Filterable");
						}
						texture.format = Format::RGBA32Float;
					} else if (bc4_or_bc5) {
						if (!device.HasFeature(Feature::TextureFormatsTier1)) {
							Reject("Exact BC4/BC5 decoded sampling requires TextureFormatsTier1");
						}
						if (adapter.vendorID == intel) {
							bool const unorm = format.decoded == Format::RGBA16Unorm;
							if (format.native == Format::BC4RUnorm ||
							    format.native == Format::BC4RSnorm) {
								texture.format = unorm ? Format::R16Unorm : Format::R16Snorm;
							} else {
								texture.format = unorm ? Format::RG16Unorm : Format::RG16Snorm;
							}
						}
					}
				}
			}

			std::uint64_t byte_count = 0;
			/** @brief Block rows use 256-byte pitch and each mip starts on a 512-byte boundary. */
			for (std::uint32_t level = 0; level < texture.mipLevelCount; ++level) {
				std::uint64_t const width = std::max(size.width >> level, 1u);
				std::uint64_t const height = std::max(size.height >> level, 1u);
				auto const row_bytes = (width + 3u) / 4u * format.block_bytes;
				auto const pitch = (row_bytes + 255u) / 256u * 256u;
				auto const slice = pitch * ((height + 3u) / 4u);
				if (software && slice > limits.maxStorageBufferBindingSize) {
					constexpr auto message = "A BC slice exceeds the WebGPU storage binding limit";
					owner.WriteLog(fyuu_rhi::log::Level::Error, DescribeFailure(message));
					throw std::length_error(message);
				}
				auto const offset = (byte_count + 511u) / 512u * 512u;
				if (offset > limits.maxBufferSize ||
				    slice > (limits.maxBufferSize - offset) / size.depthOrArrayLayers) {
					constexpr auto message = "BC block storage exceeds the WebGPU buffer size limit";
					owner.WriteLog(fyuu_rhi::log::Level::Error, DescribeFailure(message));
					throw std::length_error(message);
				}
				byte_count = offset + slice * size.depthOrArrayLayers;
			}
			return wgpu::BufferDescriptor{
			    .usage = wgpu::BufferUsage::CopySrc | wgpu::BufferUsage::CopyDst |
			        (software ? wgpu::BufferUsage::Storage : wgpu::BufferUsage::None),
			    .size = byte_count
			};
		});
	}

	/** @brief Unspecified address modes clamp to the edge. */
	[[nodiscard]] wgpu::AddressMode SamplerAddressMode(fyuu_rhi::AddressMode mode) noexcept {
		switch (mode) {
			case fyuu_rhi::AddressMode::Repeat:
				return wgpu::AddressMode::Repeat;
			case fyuu_rhi::AddressMode::MirroredRepeat:
				return wgpu::AddressMode::MirrorRepeat;
			default:
				return wgpu::AddressMode::ClampToEdge;
		}
	}

	/** @brief Unspecified minification and magnification filters use linear sampling. */
	[[nodiscard]] wgpu::FilterMode SamplerFilter(fyuu_rhi::FilterMode mode) noexcept {
		return mode == fyuu_rhi::FilterMode::Nearest ? wgpu::FilterMode::Nearest :
		                                               wgpu::FilterMode::Linear;
	}
} // namespace

namespace fyuu_rhi {
	[[nodiscard]] webgpu::Resource CreateBuffer<webgpu::LogicalDevice>::operator()(
	    std::size_t size_in_bytes,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		using Usage = wgpu::BufferUsage;
		auto LogValidationError = [this, size_in_bytes](
		                              std::string_view message,
		                              std::source_location const& location =
		                                  std::source_location::current()
		                          ) {
			logical_device.WriteLog(
			    log::Level::Error,
			    location,
			    "WebGPU buffer validation failed ({} bytes): {}",
			    size_in_bytes,
			    message
			);
		};
		auto Reject = [&LogValidationError](
		                  char const* message,
		                  std::source_location const& location = std::source_location::current()
		              ) {
			LogValidationError(message, location);
			throw std::invalid_argument(message);
		};
		if (size_in_bytes == 0) {
			Reject("WebGPU buffer size must be positive");
		}
		if (flags.Contains(Bits::AccelerationStructure) ||
		    flags.Contains(Bits::AccelerationStructureInput)) {
			Reject("WebGPU does not support acceleration structure buffers");
		}
		ValidateAllocationFlags(flags, Reject);
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			Reject("WebGPU cannot select the allocation address of a buffer");
		}

		auto usages = Usage::None;
		auto AddUsage = [&](Bits flag, Usage usage) {
			if (flags.Contains(flag)) {
				usages |= usage;
			}
		};
		AddUsage(Bits::CopySRC, Usage::CopySrc);
		AddUsage(Bits::CopyDST, Usage::CopyDst);
		AddUsage(Bits::UniformBuffer, Usage::Uniform);
		AddUsage(Bits::StorageBuffer, Usage::Storage);
		AddUsage(Bits::IndexBuffer, Usage::Index);
		AddUsage(Bits::VertexBuffer, Usage::Vertex);
		AddUsage(Bits::IndirectBuffer, Usage::Indirect);
		if (flags.Contains(Bits::UniformTexelBuffer) || flags.Contains(Bits::StorageTexelBuffer)) {
#if defined(__EMSCRIPTEN__)
			Reject("Browser WebGPU does not support texel buffers");
#else
			usages |= Usage::TexelBuffer;
			AddUsage(Bits::StorageTexelBuffer, Usage::Storage);
#endif // defined(__EMSCRIPTEN__)
		}

		if (flags.Contains(Bits::HostVisible)) {
			if (usages != Usage::None && usages != Usage::CopySrc) {
				Reject("WebGPU HostVisible buffers support only CopySRC usage");
			}
			usages |= Usage::CopyDst;
		} else if (flags.Contains(Bits::DeviceReadback)) {
			if (usages != Usage::None && usages != Usage::CopyDst) {
				Reject("WebGPU DeviceReadback buffers support only CopyDST usage");
			}
			usages |= Usage::MapRead;
		} else {
			/** @brief Queue writes require CopyDst on GPU buffers. */
			usages |= Usage::CopyDst;
		}
		wgpu::BufferDescriptor const descriptor{.usage = usages, .size = size_in_bytes};

		auto DescribeFailure = [&](std::string_view message) {
			return std::format(
			    "{} ({} bytes requested, descriptor size {} bytes)",
			    message,
			    size_in_bytes,
			    descriptor.size
			);
		};
		auto handle = CreateWithErrorScopes(
		    logical_device,
		    [&](wgpu::Device const& device) {
			    return device.CreateBuffer(&descriptor);
		    },
		    "Device::CreateBuffer",
		    DescribeFailure
		);
		return webgpu::Resource{std::move(handle), {.device = logical_device}};
	}

	[[nodiscard]] webgpu::Resource CreateTexture<webgpu::LogicalDevice>::operator()(
	    std::size_t width,
	    std::size_t height,
	    std::size_t depth_or_array_layers,
	    std::size_t mip_levels,
	    ResourceFlags const& flags,
	    TextureClearValue const& clear_value
	) const {
		using Bits = ResourceFlagBits;
		using Dimension = wgpu::TextureDimension;
		using Format = wgpu::TextureFormat;
		using Usage = wgpu::TextureUsage;
		auto Reject = [&](char const* message,
		                  std::source_location const& location = std::source_location::current()) {
			logical_device.WriteLog(
			    log::Level::Error,
			    location,
			    "WebGPU texture validation failed ({}x{}x{}, {} mip levels): {}",
			    width,
			    height,
			    depth_or_array_layers,
			    mip_levels,
			    message
			);
			throw std::invalid_argument(message);
		};
		if (!width || !height || !depth_or_array_layers || !mip_levels) {
			Reject("WebGPU texture dimensions and mip count must be positive");
		}
		if (!std::in_range<std::uint32_t>(
		        std::max({width, height, depth_or_array_layers, mip_levels})
		    )) {
			Reject("WebGPU texture dimensions and mip count must fit in uint32_t");
		}
		ValidateTextureFlags(flags, Reject);
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			Reject("WebGPU cannot select the allocation address of a texture");
		}

		auto const dimension = flags.Contains(Bits::Texture1D) ? Dimension::e1D :
		    flags.Contains(Bits::Texture2D)                    ? Dimension::e2D :
		                                                         Dimension::e3D;
		if (dimension == Dimension::e1D &&
		    (height != 1 || depth_or_array_layers != 1 || mip_levels != 1)) {
			Reject("A WebGPU 1D texture requires height one, one layer and one mip level");
		}
		auto const depth = dimension == Dimension::e3D ? depth_or_array_layers : 1u;
		if (mip_levels > std::bit_width(std::max({width, height, depth}))) {
			Reject("WebGPU mip count exceeds the texture extent");
		}
		if (flags.Contains(Bits::Sample2) || flags.Contains(Bits::Sample8) ||
		    flags.Contains(Bits::Sample16) || flags.Contains(Bits::Sample32) ||
		    flags.Contains(Bits::Sample64)) {
			Reject("WebGPU textures support a single sample count of 1 or 4");
		}
		if (flags.Contains(Bits::TextureViewCube) || flags.Contains(Bits::TextureViewCubeArray)) {
			if (dimension != Dimension::e2D || width != height || depth_or_array_layers < 6) {
				Reject("A WebGPU cube view requires at least six square 2D layers");
			}
		}

		auto const format = webgpu::WebGPUTextureFormat(flags, Reject);
		auto usages = Usage::None;
		bool const depth_stencil = format.native == Format::Depth16Unorm ||
		    format.native == Format::Depth24PlusStencil8 || format.native == Format::Depth32Float ||
		    format.native == Format::Depth32FloatStencil8;
		if (depth_stencil && dimension != Dimension::e2D) {
			Reject("WebGPU depth/stencil textures must be 2D");
		}

		auto AddUsage = [&](Bits flag, Usage usage) {
			if (flags.Contains(flag)) {
				usages |= usage;
			}
		};
		AddUsage(Bits::CopySRC, Usage::CopySrc);
		AddUsage(Bits::CopyDST, Usage::CopyDst);
		AddUsage(Bits::TextureBinding, Usage::TextureBinding);
		AddUsage(Bits::StorageBinding, Usage::StorageBinding);
		bool const transient = flags.Contains(Bits::TransientAttachment);
		bool const attachment = transient || flags.Contains(Bits::RenderAttachment);
		bool const single_layer_2d =
		    dimension == Dimension::e2D && depth_or_array_layers == 1 && mip_levels == 1;
		if (transient) {
			if (!single_layer_2d || usages != Usage::None) {
				Reject(
				    "WebGPU transient attachments require one 2D layer, one mip and "
				    "attachment-only usage"
				);
			}
			usages |= Usage::TransientAttachment;
		}
		if (attachment) {
			if (dimension == Dimension::e1D) {
				Reject("WebGPU 1D textures cannot be render attachments");
			}
			usages |= Usage::RenderAttachment;
		}
		if (flags.Contains(Bits::StorageAttachment)) {
#if defined(__EMSCRIPTEN__)
			Reject("Browser WebGPU does not support storage attachments");
#else
			usages |= Usage::StorageAttachment;
#endif // defined(__EMSCRIPTEN__)
		}
		if (usages == Usage::None) {
			Reject("A WebGPU texture requires at least one texture usage");
		}
		wgpu::TextureDescriptor descriptor{
		    .usage = usages,
		    .dimension = dimension,
		    .size =
		        {static_cast<std::uint32_t>(width),
				 static_cast<std::uint32_t>(height),
				 static_cast<std::uint32_t>(depth_or_array_layers)},
		    .format = format.native,
		    .mipLevelCount = static_cast<std::uint32_t>(mip_levels),
		    .sampleCount = flags.Contains(Bits::Sample4) ? 4u : 1u
		};
		bool const storage =
		    flags.Contains(Bits::StorageBinding) || flags.Contains(Bits::StorageAttachment);
		if (descriptor.sampleCount > 1 && (!single_layer_2d || !attachment || storage)) {
			Reject(
			    "WebGPU multisampling requires one 2D render attachment layer, one mip and no "
			    "storage usage"
			);
		}
		if (format.block_bytes &&
		    (descriptor.dimension != Dimension::e2D || attachment || storage)) {
			Reject("WebGPU BC textures require single-sampled 2D copy or sampling usage");
		}

		webgpu::ResourceHeader header{.device = logical_device};
		if (attachment) {
			std::visit(
			    [&]<class Clear>(Clear const& value) {
				    if constexpr (std::is_same_v<Clear, std::monostate>) {
					    if (depth_stencil) {
						    header.additional_data = DepthStencilClearValue{};
					    } else {
						    header.additional_data = ColorClearValue{};
					    }
				    } else if constexpr (std::is_same_v<Clear, ColorClearValue>) {
					    if (depth_stencil || !std::isfinite(value.red) ||
						    !std::isfinite(value.green) || !std::isfinite(value.blue) ||
						    !std::isfinite(value.alpha)) {
						    Reject("Invalid color attachment clear default");
					    }
					    header.additional_data = value;
				    } else {
					    if (!depth_stencil || !std::isfinite(value.depth) || value.depth < 0.0f ||
						    value.depth > 1.0f || value.stencil > 255u) {
						    Reject("Invalid depth/stencil attachment clear default");
					    }
					    header.additional_data = value;
				    }
			    },
			    clear_value
			);
		} else if (!std::holds_alternative<std::monostate>(clear_value)) {
			Reject("A clear default requires an attachment texture");
		}

		auto DescribeFailure = [&](std::string_view message) {
			return std::format(
			    "WebGPU texture ({}x{}x{}, {} mip levels, {} samples, format "
			    "{}): {}",
			    width,
			    height,
			    depth_or_array_layers,
			    mip_levels,
			    descriptor.sampleCount,
			    static_cast<std::uint32_t>(format.native),
			    message
			);
		};
		if (format.block_bytes) {
			auto const blocks = PrepareBCStorage(
			    descriptor, format, Reject, logical_device, DescribeFailure
			);
			header.additional_data = CreateWithErrorScopes(
			    logical_device,
			    [&](wgpu::Device const& device) {
				    return device.CreateBuffer(&blocks);
			    },
			    "Device::CreateBuffer",
			    DescribeFailure
			);
		}
		auto handle = CreateWithErrorScopes(
		    logical_device,
		    [&](wgpu::Device const& device) {
			    return device.CreateTexture(&descriptor);
		    },
		    "Device::CreateTexture",
		    DescribeFailure
		);
		return webgpu::Resource{std::move(handle), std::move(header)};
	}

	[[nodiscard]] webgpu::Sampler CreateSampler<webgpu::LogicalDevice>::operator()(
	    SamplerDescriptor const& descriptor
	) const {
		auto DescribeFailure = [&](std::string_view message) {
			return std::format(
			    "WebGPU sampler (LOD [{}, {}], anisotropy {}): {}",
			    descriptor.min_lod,
			    descriptor.max_lod,
			    descriptor.max_anisotropy,
			    message
			);
		};
		auto Reject = [&](char const* message,
		                  std::source_location const& location = std::source_location::current()) {
			logical_device.WriteLog(log::Level::Error, DescribeFailure(message), location);
			throw std::invalid_argument(message);
		};
		ValidateSamplerDescriptor(descriptor, Reject);

		wgpu::SamplerDescriptor const native{
		    .addressModeU = SamplerAddressMode(descriptor.address_mode_u),
		    .addressModeV = SamplerAddressMode(descriptor.address_mode_v),
		    .addressModeW = SamplerAddressMode(descriptor.address_mode_w),
		    .magFilter = SamplerFilter(descriptor.mag_filter),
		    .minFilter = SamplerFilter(descriptor.min_filter),
		    .mipmapFilter = descriptor.mipmap_filter == MipmapFilterMode::Nearest ?
		        wgpu::MipmapFilterMode::Nearest :
		        wgpu::MipmapFilterMode::Linear,
		    .lodMinClamp = descriptor.min_lod,
		    .lodMaxClamp = descriptor.max_lod,
		    .compare = webgpu::ComparisonFunction(descriptor.compare_function),
		    .maxAnisotropy = descriptor.max_anisotropy
		};
		if (native.maxAnisotropy > 1u &&
		    (native.magFilter != wgpu::FilterMode::Linear ||
		     native.minFilter != wgpu::FilterMode::Linear ||
		     native.mipmapFilter != wgpu::MipmapFilterMode::Linear)) {
			Reject("WebGPU anisotropy requires linear min, mag and mipmap filters");
		}
		auto handle = CreateWithErrorScopes(
		    logical_device,
		    [&](wgpu::Device const& device) {
			    return device.CreateSampler(&native);
		    },
		    "Device::CreateSampler",
		    DescribeFailure
		);
		return webgpu::Sampler{std::move(handle), webgpu::LogicalDevice{logical_device}};
	}
} // namespace fyuu_rhi

namespace {
	/** @brief Report RHI view errors through the device that created the resource. */
	struct RejectView {
		fyuu_rhi::webgpu::LogicalDevice device;

		[[noreturn]] void operator()(
		    char const* message,
		    std::source_location const& location = std::source_location::current()
		) const {
			device.WriteLog(fyuu_rhi::log::Level::Error, message, location);
			throw std::invalid_argument(message);
		}
	};

	/** @brief Choose a dimension from the requested subrange when no view type is specified. */
	[[nodiscard]] wgpu::TextureViewDimension ViewDimension(
	    wgpu::TextureDimension dimension,
	    fyuu_rhi::ResourceFlags const& flags,
	    std::size_t layers,
	    RejectView const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		using Dimension = wgpu::TextureViewDimension;
		if (flags.HasMultipleInRange(Bits::TextureView1D, Bits::TextureView3D)) {
			Reject("A WebGPU texture view cannot specify multiple dimensions");
		}
		if (flags.Contains(Bits::TextureViewCube)) {
			return Dimension::Cube;
		}
		if (flags.Contains(Bits::TextureViewCubeArray)) {
			return Dimension::CubeArray;
		}
		if (flags.Contains(Bits::TextureView2DArray)) {
			return Dimension::e2DArray;
		}
		if (flags.Contains(Bits::TextureView2D)) {
			return Dimension::e2D;
		}
		if (flags.Contains(Bits::TextureView1D)) {
			return Dimension::e1D;
		}
		if (flags.Contains(Bits::TextureView3D)) {
			return Dimension::e3D;
		}
		if (dimension == wgpu::TextureDimension::e2D) {
			return layers == 1 ? Dimension::e2D : Dimension::e2DArray;
		}
		return wgpu::TextureViewDimension::Undefined;
	}

	[[nodiscard]] wgpu::TextureAspect ViewAspect(
	    fyuu_rhi::ResourceFlags const& flags,
	    RejectView const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		if (flags.HasMultipleInRange(
		        Bits::TextureViewAspectAll,
		        Bits::TextureViewAspectPlane2Only
		    )) {
			Reject("A WebGPU texture view cannot specify multiple aspects");
		}
		if (flags.Contains(Bits::TextureViewAspectPlane0Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane1Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane2Only)) {
			Reject("WebGPU plane views require a multi-planar texture");
		}
		if (flags.Contains(Bits::TextureViewAspectDepthOnly)) {
			return wgpu::TextureAspect::DepthOnly;
		}
		if (flags.Contains(Bits::TextureViewAspectStencilOnly)) {
			return wgpu::TextureAspect::StencilOnly;
		}
		return wgpu::TextureAspect::All;
	}
} // namespace

namespace fyuu_rhi {
	[[nodiscard]] webgpu::View CreateBufferView<webgpu::Resource>::operator()(
	    std::size_t offset,
	    std::size_t range,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		auto const logical_device = resource.GetLogicalDevice();
		RejectView const Reject{logical_device};
		auto const* source = std::get_if<wgpu::Buffer>(&resource.Get());
		if (!source || !*source) {
			Reject("A WebGPU buffer view requires a buffer");
		}
		auto const buffer_size = static_cast<std::size_t>(source->GetSize());
		if (!range || offset > buffer_size || range > buffer_size - offset) {
			Reject("The WebGPU buffer view exceeds the buffer size");
		}
		auto const usage = source->GetUsage();
		auto HasUsage = [usage](wgpu::BufferUsage flag) {
			return (static_cast<std::uint64_t>(usage) & static_cast<std::uint64_t>(flag)) != 0u;
		};
		bool const uniform = HasUsage(wgpu::BufferUsage::Uniform);
		bool const storage = HasUsage(wgpu::BufferUsage::Storage);
#if defined(__EMSCRIPTEN__)
		constexpr bool texel = false;
#else
		bool const texel = HasUsage(wgpu::BufferUsage::TexelBuffer);
#endif // defined(__EMSCRIPTEN__)
		bool const wants_texel = flags.Contains(Bits::UniformTexelBuffer) ||
		    flags.Contains(Bits::StorageTexelBuffer) || flags.Contains(Bits::TextureBinding) ||
		    (flags.Contains(Bits::StorageBinding) && texel);
		if ((flags.Contains(Bits::UniformBuffer) && !uniform) ||
		    (!storage &&
		     (flags.Contains(Bits::StorageBuffer) || flags.Contains(Bits::StorageTexelBuffer) ||
		      flags.Contains(Bits::StorageBinding))) ||
		    flags.Contains(Bits::RenderAttachment)) {
			Reject("The WebGPU buffer does not support the requested view usage");
		}
		if (wants_texel) {
#if defined(__EMSCRIPTEN__)
			Reject("Browser WebGPU does not support texel buffers");
#else
			if (!texel) {
				Reject("The WebGPU buffer does not support texel views");
			}
			wgpu::TexelBufferViewDescriptor const descriptor{
			    .format = webgpu::WebGPUTextureFormat(flags, Reject).native,
			    .offset = offset,
			    .size = range
			};
			auto handle = CreateWithErrorScopes(
			    logical_device,
			    [&](wgpu::Device const&) {
				    return source->CreateTexelView(&descriptor);
			    },
			    "Buffer::CreateTexelView"
			);
			return webgpu::View{std::move(handle), webgpu::LogicalDevice{logical_device}};
#endif // defined(__EMSCRIPTEN__)
		}
		if (!uniform && !storage) {
			Reject("A WebGPU buffer view requires uniform, storage or texel usage");
		}
		return webgpu::View{
		    webgpu::BufferView{*source, offset, range},
		    webgpu::LogicalDevice{logical_device}
		};
	}

	[[nodiscard]] webgpu::View CreateTextureView<webgpu::Resource>::operator()(
	    std::size_t base_mip_lvl,
	    std::size_t mip_lvl_cnt,
	    std::size_t base_arr_layer,
	    std::size_t arr_layer_cnt,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		auto const logical_device = resource.GetLogicalDevice();
		RejectView const Reject{logical_device};
		auto const* source = std::get_if<wgpu::Texture>(&resource.Get());
		if (!source || !*source) {
			Reject("A WebGPU texture view requires a texture");
		}
		auto const mip_levels = static_cast<std::size_t>(source->GetMipLevelCount());
		auto const layers = static_cast<std::size_t>(source->GetDepthOrArrayLayers());
		if (base_mip_lvl >= mip_levels || mip_lvl_cnt > mip_levels - base_mip_lvl ||
		    base_arr_layer >= layers || arr_layer_cnt > layers - base_arr_layer) {
			Reject("The WebGPU texture view exceeds the texture extent");
		}
		using Usage = wgpu::TextureUsage;
		auto const available = source->GetUsage();
		auto usage = Usage::None;
		auto AddUsage = [&](Bits flag, Usage role) {
			if (flags.Contains(flag)) {
				if (!(available & role)) {
					Reject("The WebGPU texture does not support the requested view usage");
				}
				usage |= role;
			}
		};
		AddUsage(Bits::TextureBinding, Usage::TextureBinding);
		AddUsage(Bits::StorageBinding, Usage::StorageBinding);
		AddUsage(Bits::RenderAttachment, Usage::RenderAttachment);
		if (flags.Contains(Bits::TransientAttachment)) {
			AddUsage(Bits::TransientAttachment, Usage::TransientAttachment);
			usage |= Usage::RenderAttachment;
		}
#if defined(__EMSCRIPTEN__)
		if (flags.Contains(Bits::StorageAttachment)) {
			Reject("Browser WebGPU does not support storage attachments");
		}
#else
		AddUsage(Bits::StorageAttachment, Usage::StorageAttachment);
#endif // defined(__EMSCRIPTEN__)
		if (webgpu::WebGPUTextureFormat(flags, Reject).native != source->GetFormat()) {
			Reject("The view format does not match the WebGPU texture");
		}
		/** @brief Leave the native format unset so WebGPU resolves depth/stencil aspects
		 * and uses the actual sampling format of decoded BC textures. */
		wgpu::TextureViewDescriptor const descriptor{
		    .dimension = ViewDimension(source->GetDimension(), flags, arr_layer_cnt, Reject),
		    .baseMipLevel = static_cast<std::uint32_t>(base_mip_lvl),
		    .mipLevelCount = static_cast<std::uint32_t>(mip_lvl_cnt),
		    .baseArrayLayer = static_cast<std::uint32_t>(base_arr_layer),
		    .arrayLayerCount = static_cast<std::uint32_t>(arr_layer_cnt),
		    .aspect = ViewAspect(flags, Reject),
		    .usage = usage
		};
		auto handle = CreateWithErrorScopes(
		    logical_device,
		    [&](wgpu::Device const&) {
			    return source->CreateView(&descriptor);
		    },
		    "Texture::CreateView"
		);
		return webgpu::View{
		    webgpu::TextureView{std::move(handle), usage == Usage::None ? available : usage},
		    webgpu::LogicalDevice{logical_device}
		};
	}
} // namespace fyuu_rhi
