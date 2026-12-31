module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <cmath>

#include <cstdint>
#include <type_traits>

#include <atomic>

#include <optional>
#include <variant>

#include <string_view>

#include <source_location>

#include <span>

#include <bit>

#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#endif // defined(__APPLE__)

module fyuu_rhi;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :resource;
import :resource_validation;
import :resource_dispatching;
import :logical_device_dispatching;
import :metal_shared_handle;
import :metal_logical_device;
import :metal_resource;

namespace {
	using Bits = fyuu_rhi::ResourceFlagBits;

	struct Reject {
		fyuu_rhi::metal::LogicalDevice const& device;

		[[noreturn]] void operator()(
		    char const* message,
		    std::source_location const& location = std::source_location::current()
		) const {
			device.WriteLog(fyuu_rhi::log::Level::Error, message, location);
			throw std::invalid_argument(message);
		}
	};

	/** @brief Standalone Metal allocations cannot select heap placement or aliasing. */
	void CheckAllocation(fyuu_rhi::ResourceFlags const& flags, Reject const& Fail) {
		if (flags.Contains(Bits::AllocationAtUpperAddress) ||
		    flags.Contains(Bits::AllocationAliasAllowed) ||
		    flags.Contains(Bits::UndedicatedAllocation) ||
		    flags.Contains(Bits::AllocationWithinBudget) ||
		    flags.Contains(Bits::MinOffsetAllocation) || flags.Contains(Bits::BestFitAllocation) ||
		    flags.Contains(Bits::FirstFitAllocation)) {
			Fail("Metal standalone resources do not support heap allocation policies");
		}
	}

	using fyuu_rhi::metal::Format;

	[[nodiscard]] Format SelectFormat(
	    fyuu_rhi::ResourceFlags const& flags,
	    Reject const& Fail,
	    std::optional<Format> untyped = {}
	) {
		return fyuu_rhi::SelectTextureFormat(flags, fyuu_rhi::metal::s_formats, Fail, untyped);
	}

	[[nodiscard]] std::size_t SampleCount(fyuu_rhi::ResourceFlags const& flags) {
		std::size_t count = 1;
		for (
		    auto bit :
		    {Bits::Sample1,
			 Bits::Sample2,
			 Bits::Sample4,
			 Bits::Sample8,
			 Bits::Sample16,
			 Bits::Sample32,
			 Bits::Sample64}
		) {
			if (flags.Contains(bit)) {
				return count;
			}
			count *= 2;
		}
		return 1;
	}

	[[nodiscard]] MTL::SamplerAddressMode Address(fyuu_rhi::AddressMode mode, Reject const& Fail) {
		using Mode = fyuu_rhi::AddressMode;
		switch (mode) {
			case Mode::Unknown:
			case Mode::ClampToEdge:
				return MTL::SamplerAddressModeClampToEdge;
			case Mode::Repeat:
				return MTL::SamplerAddressModeRepeat;
			case Mode::MirroredRepeat:
				return MTL::SamplerAddressModeMirrorRepeat;
			default:
				Fail("Invalid Metal sampler address mode");
		}
	}

	[[nodiscard]] MTL::SamplerMinMagFilter Filter(fyuu_rhi::FilterMode mode, Reject const& Fail) {
		using Mode = fyuu_rhi::FilterMode;
		switch (mode) {
			case Mode::Unknown:
			case Mode::Linear:
				return MTL::SamplerMinMagFilterLinear;
			case Mode::Nearest:
				return MTL::SamplerMinMagFilterNearest;
			default:
				Fail("Invalid Metal sampler filter");
		}
	}

	[[nodiscard]] MTL::SamplerMipFilter MipFilter(
	    fyuu_rhi::MipmapFilterMode mode,
	    Reject const& Fail
	) {
		using Mode = fyuu_rhi::MipmapFilterMode;
		switch (mode) {
			case Mode::Unknown:
			case Mode::Linear:
				return MTL::SamplerMipFilterLinear;
			case Mode::Nearest:
				return MTL::SamplerMipFilterNearest;
			default:
				Fail("Invalid Metal sampler mip filter");
		}
	}

	[[nodiscard]] MTL::CompareFunction Compare(
	    fyuu_rhi::CompareFunction function,
	    Reject const& Fail
	) {
		using Function = fyuu_rhi::CompareFunction;
		switch (function) {
			case Function::Unknown:
			case Function::Never:
				return MTL::CompareFunctionNever;
			case Function::Less:
				return MTL::CompareFunctionLess;
			case Function::Equal:
				return MTL::CompareFunctionEqual;
			case Function::LessEqual:
				return MTL::CompareFunctionLessEqual;
			case Function::Greater:
				return MTL::CompareFunctionGreater;
			case Function::NotEqual:
				return MTL::CompareFunctionNotEqual;
			case Function::GreaterEqual:
				return MTL::CompareFunctionGreaterEqual;
			case Function::Always:
				return MTL::CompareFunctionAlways;
			default:
				Fail("Invalid Metal sampler comparison");
		}
	}
} // namespace

namespace fyuu_rhi::metal {
	LogicalDevice Buffer::GetLogicalDevice() const noexcept {
		return GetHeader().device;
	}

	ResourceFlags Buffer::GetFlags() const noexcept {
		return GetHeader().flags;
	}

	void Buffer::EndMap(void* context, ResourceDataRange, bool) noexcept {
		static_cast<BufferHeader*>(context)->mapped.store(false, std::memory_order_release);
	}

	ResourceMapping Buffer::BeginMap(ResourceDataRange range) {
		auto& header = GetHeader();
		Reject const Fail{header.device};
		bool const writable = header.flags.Contains(Bits::HostVisible);
		if (!writable && !header.flags.Contains(Bits::DeviceReadback)) {
			Fail("Metal mapping requires a HostVisible or DeviceReadback buffer");
		}
		auto const length = (*this)->length();
		if (range.offset >= length || range.size > length - range.offset) {
			Fail("Metal mapping exceeds the buffer");
		}
		if (!range.size) {
			range.size = length - range.offset;
		}
		if (range.offset % fyuu_rhi::Resource::MapOffsetAlignment ||
		    range.size % fyuu_rhi::Resource::MapSizeAlignment) {
			Fail("Invalid Metal buffer mapping alignment");
		}
		auto* data = static_cast<std::byte*>((*this)->contents());
		if (!data) {
			header.device.LogAndThrow(nullptr, "MTL::Buffer::contents");
		}
		if (header.mapped.exchange(true, std::memory_order_acquire)) {
			throw std::logic_error("Metal buffer already mapped");
		}
		return {&header, {data + range.offset, range.size}, range.offset, writable, EndMap};
	}

	LogicalDevice Texture::GetLogicalDevice() const noexcept {
		return GetHeader().device;
	}

	ResourceFlags Texture::GetFlags() const noexcept {
		return GetHeader().flags;
	}

	TextureClearValue Texture::GetClearValue() const noexcept {
		return GetHeader().clear_value;
	}
} // namespace fyuu_rhi::metal

namespace fyuu_rhi {
	metal::Resource CreateBuffer<metal::LogicalDevice>::operator()(
	    std::size_t size,
	    ResourceFlags const& flags
	) const {
		Reject const Fail{logical_device};
		ValidateAllocationFlags(flags, Fail);
		CheckAllocation(flags, Fail);
		auto const device = logical_device.GetDevice();
		if (!size || size > device->maxBufferLength()) {
			Fail("Metal buffer size is zero or exceeds maxBufferLength");
		}
		if (flags.Contains(Bits::AccelerationStructure) ||
		    flags.Contains(Bits::AccelerationStructureInput)) {
			Fail("Metal acceleration structure buffers are unavailable");
		}
		bool const shared =
		    flags.Contains(Bits::HostVisible) || flags.Contains(Bits::DeviceReadback);
		auto buffer = NS::TransferPtr(device->newBuffer(
		    size,
		    shared ? MTL::ResourceStorageModeShared : MTL::ResourceStorageModePrivate
		));
		if (!buffer) {
			logical_device.LogAndThrow(nullptr, "MTL::Device::newBuffer");
		}
		return metal::Buffer{std::move(buffer), metal::NoChild{}, logical_device, flags};
	}

	ResourceMapping MapResource<metal::Resource>::operator()(ResourceDataRange range) const {
		return std::visit(
		    [range]<class Native>(Native& source) -> ResourceMapping {
			    if constexpr (std::is_same_v<Native, metal::Buffer>) {
				    return source.BeginMap(range);
			    } else {
				    throw std::invalid_argument("Copy a Metal texture to a buffer before mapping");
			    }
		    },
		    resource
		);
	}

	metal::Resource CreateTexture<metal::LogicalDevice>::operator()(
	    std::size_t width,
	    std::size_t height,
	    std::size_t depth_or_layers,
	    std::size_t mip_levels,
	    ResourceFlags const& flags,
	    TextureClearValue const& clear_value
	) const {
		Reject const Fail{logical_device};
		ValidateTextureFlags(flags, Fail);
		CheckAllocation(flags, Fail);
		if (flags.Contains(Bits::HostVisible) || flags.Contains(Bits::DeviceReadback)) {
			Fail("Metal textures require a separate staging buffer for CPU access");
		}
		bool const one = flags.Contains(Bits::Texture1D);
		bool const three = flags.Contains(Bits::Texture3D);
		auto const depth = three ? depth_or_layers : 1u;
		auto const layers = three ? 1u : depth_or_layers;
		if (!width || !height || !depth_or_layers || !mip_levels ||
		    mip_levels > std::bit_width(std::max({width, height, depth})) ||
		    (one && (height != 1 || mip_levels != 1)) || layers > 2048 ||
		    std::max({width, height, depth}) > (three ? 2048u : 16384u)) {
			Fail("Invalid Metal texture extent, layer count or mip count");
		}
		bool const cube =
		    flags.Contains(Bits::TextureViewCube) || flags.Contains(Bits::TextureViewCubeArray);
		if (cube && (one || three || width != height || layers % 6)) {
			Fail("Metal cube textures require groups of six square 2D faces");
		}
		auto const device = logical_device.GetDevice();
		auto const format = SelectFormat(flags, Fail).native;
		bool const depth_format = flags.Contains(Bits::D16Unorm) ||
		    flags.Contains(Bits::D24UnormS8Uint) || flags.Contains(Bits::D32Float) ||
		    flags.Contains(Bits::D32FloatS8X24Uint);
		bool const compressed =
		    format >= MTL::PixelFormatBC1_RGBA && format <= MTL::PixelFormatBC7_RGBAUnorm_sRGB;
		bool const transient = flags.Contains(Bits::TransientAttachment);
		bool const render = flags.Contains(Bits::RenderAttachment) || transient;
		bool const storage = flags.Contains(Bits::StorageBinding);
		bool const sampled = flags.Contains(Bits::TextureBinding);
		bool const copy = flags.Contains(Bits::CopySRC) || flags.Contains(Bits::CopyDST);
		if (flags.Contains(Bits::StorageAttachment) || !(render || storage || sampled || copy)) {
			Fail("Metal requires copy, sampling, shader storage or render attachment usage");
		}
		if (transient &&
		    (copy || sampled || storage || one || three || layers != 1 || mip_levels != 1)) {
			Fail("Metal transient attachments require one attachment-only 2D subresource");
		}
		if (depth_format && (one || three || storage)) {
			Fail("Metal depth formats require 2D textures without shader writes");
		}
		if (flags.Contains(Bits::D24UnormS8Uint) &&
		    !device->isDepth24Stencil8PixelFormatSupported()) {
			Fail("Metal device does not support Depth24Unorm_Stencil8");
		}
		if (compressed &&
		    (one || three || render || storage || !device->supportsBCTextureCompression())) {
			Fail("BC requires a Metal device supporting compressed 2D copy or sampling textures");
		}
		if (storage && (flags.Contains(Bits::R8G8B8A8Srgb) || flags.Contains(Bits::B8G8R8A8Srgb))) {
			Fail("Metal shader writes require a linear texture format");
		}
		auto const samples = SampleCount(flags);
		if (samples > 1 &&
		    (one || three || cube || layers != 1 || mip_levels != 1 || storage || !render ||
		     !device->supportsTextureSampleCount(samples))) {
			Fail("Unsupported Metal multisample attachment configuration");
		}
		auto clear = clear_value;
		if (!render) {
			if (!std::holds_alternative<std::monostate>(clear)) {
				Fail("Only Metal render attachments accept clear values");
			}
		} else if (depth_format) {
			if (std::holds_alternative<std::monostate>(clear)) {
				clear = DepthStencilClearValue{};
			}
			auto const* value = std::get_if<DepthStencilClearValue>(&clear);
			if (!value || !std::isfinite(value->depth) || value->depth < 0 || value->depth > 1 ||
			    value->stencil > 255) {
				Fail("Invalid Metal depth/stencil clear value");
			}
		} else {
			if (std::holds_alternative<std::monostate>(clear)) {
				clear = ColorClearValue{};
			}
			auto const* value = std::get_if<ColorClearValue>(&clear);
			if (!value || !std::isfinite(value->red) || !std::isfinite(value->green) ||
			    !std::isfinite(value->blue) || !std::isfinite(value->alpha)) {
				Fail("Invalid Metal color clear value");
			}
		}
		MTL::TextureType type = layers > 1 ? MTL::TextureType2DArray : MTL::TextureType2D;
		if (one) {
			type = layers > 1 ? MTL::TextureType1DArray : MTL::TextureType1D;
		} else if (three) {
			type = MTL::TextureType3D;
		} else if (samples > 1) {
			type = MTL::TextureType2DMultisample;
		} else if (cube) {
			type = layers > 6 ? MTL::TextureTypeCubeArray : MTL::TextureTypeCube;
		}
		MTL::TextureUsage usage = MTL::TextureUsageUnknown;
		if (sampled || storage) {
			usage |= MTL::TextureUsageShaderRead;
		}
		if (storage) {
			usage |= MTL::TextureUsageShaderWrite;
		}
		if (render) {
			usage |= MTL::TextureUsageRenderTarget;
		}
		if (flags.Contains(Bits::D24UnormS8Uint) || flags.Contains(Bits::D32FloatS8X24Uint)) {
			usage |= MTL::TextureUsagePixelFormatView;
		}
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		auto descriptor = NS::TransferPtr(MTL::TextureDescriptor::alloc()->init());
		if (!descriptor) {
			logical_device.LogAndThrow(nullptr, "MTL::TextureDescriptor::init");
		}
		descriptor->setTextureType(type);
		descriptor->setPixelFormat(format);
		descriptor->setWidth(width);
		descriptor->setHeight(height);
		descriptor->setDepth(depth);
		descriptor->setArrayLength(cube ? layers / 6 : layers);
		descriptor->setMipmapLevelCount(mip_levels);
		descriptor->setSampleCount(samples);
		descriptor->setStorageMode(MTL::StorageModePrivate);
		descriptor->setUsage(usage);
		auto texture = NS::TransferPtr(device->newTexture(descriptor.get()));
		if (!texture) {
			logical_device.LogAndThrow(nullptr, "MTL::Device::newTexture");
		}
		return metal::Texture{
		    std::move(texture),
		    metal::NoChild{},
		    logical_device,
		    flags,
		    std::move(clear)
		};
	}

	metal::Sampler CreateSampler<metal::LogicalDevice>::operator()(
	    SamplerDescriptor const& descriptor
	) const {
		Reject const Fail{logical_device};
		ValidateSamplerDescriptor(descriptor, Fail);
		auto const min_filter = Filter(descriptor.min_filter, Fail);
		auto const mag_filter = Filter(descriptor.mag_filter, Fail);
		auto const mip_filter = MipFilter(descriptor.mipmap_filter, Fail);
		if (descriptor.max_anisotropy > 16 ||
		    (descriptor.max_anisotropy > 1 &&
		     (min_filter != MTL::SamplerMinMagFilterLinear ||
		      mag_filter != MTL::SamplerMinMagFilterLinear ||
		      mip_filter != MTL::SamplerMipFilterLinear))) {
			Fail("Metal anisotropy requires linear filtering and a maximum of 16");
		}
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		auto native = NS::TransferPtr(MTL::SamplerDescriptor::alloc()->init());
		if (!native) {
			logical_device.LogAndThrow(nullptr, "MTL::SamplerDescriptor::init");
		}
		native->setSAddressMode(Address(descriptor.address_mode_u, Fail));
		native->setTAddressMode(Address(descriptor.address_mode_v, Fail));
		native->setRAddressMode(Address(descriptor.address_mode_w, Fail));
		native->setSupportArgumentBuffers(true);
		native->setMinFilter(min_filter);
		native->setMagFilter(mag_filter);
		native->setMipFilter(mip_filter);
		native->setCompareFunction(Compare(descriptor.compare_function, Fail));
		native->setMaxAnisotropy(descriptor.max_anisotropy);
		native->setLodMinClamp(descriptor.min_lod);
		native->setLodMaxClamp(descriptor.max_lod);
		auto sampler = NS::TransferPtr(logical_device.GetDevice()->newSamplerState(native.get()));
		if (!sampler) {
			logical_device.LogAndThrow(nullptr, "MTL::Device::newSamplerState");
		}
		return metal::Sampler{std::move(sampler), metal::NoChild{}, logical_device};
	}

	metal::View CreateBufferView<metal::Resource>::operator()(
	    std::size_t offset,
	    std::size_t range,
	    ResourceFlags const& flags
	) const {
		auto const source = std::visit(
		    []<class Native>(Native const& value) -> metal::Buffer {
			    if constexpr (std::is_same_v<Native, metal::Buffer>) {
				    return value;
			    } else {
				    throw std::invalid_argument("A Metal buffer view requires a buffer");
			    }
		    },
		    resource
		);
		auto owner = source.GetLogicalDevice();
		Reject const Fail{owner};
		auto const length = source->length();
		if (!range || offset > length || range > length - offset) {
			Fail("Metal buffer view exceeds the buffer");
		}
		auto const available = source.GetFlags();
		bool const uniform = available.Contains(Bits::UniformBuffer);
		bool const storage = available.Contains(Bits::StorageBuffer);
		auto const format = SelectFormat(flags, Fail, Format{MTL::PixelFormatInvalid, 0});
		bool const typed = format.native != MTL::PixelFormatInvalid;
		bool const read =
		    flags.Contains(Bits::UniformTexelBuffer) || flags.Contains(Bits::TextureBinding);
		bool const write = flags.Contains(Bits::StorageTexelBuffer) ||
		    ((flags.Contains(Bits::StorageBinding) || (typed && !read)) &&
			 available.Contains(Bits::StorageTexelBuffer));
		if ((read && !available.Contains(Bits::UniformTexelBuffer)) ||
		    (write && !available.Contains(Bits::StorageTexelBuffer)) ||
		    (flags.Contains(Bits::UniformBuffer) && !uniform) ||
		    (flags.Contains(Bits::StorageBuffer) && !storage) ||
		    (flags.Contains(Bits::StorageBinding) && !write && !storage) ||
		    flags.Contains(Bits::RenderAttachment) || flags.Contains(Bits::TransientAttachment) ||
		    flags.Contains(Bits::StorageAttachment)) {
			Fail("Metal buffer view usage is incompatible with the buffer");
		}
		if (typed && !write && !available.Contains(Bits::UniformTexelBuffer)) {
			Fail("A typed Metal view requires a texture buffer");
		}
		if (!typed && !read && !write) {
			if (!uniform && !storage) {
				Fail("A Metal byte range view requires a uniform or storage buffer");
			}
			bool const want_uniform = flags.Contains(Bits::UniformBuffer);
			bool const want_storage =
			    flags.Contains(Bits::StorageBuffer) || flags.Contains(Bits::StorageBinding);
			using View = metal::BufferView;
			return View{metal::BufferViewHeader{
			    source,
			    offset,
			    range,
			    static_cast<std::uint8_t>(
			        (want_uniform || (!want_storage && uniform) ? metal::BufferViewHeader::Uniform :
					                                              0) |
			        (want_storage || (!want_uniform && storage) ? metal::BufferViewHeader::Storage :
					                                              0)
			    )
			}};
		}
		if (!format.texel_bytes || range % format.texel_bytes || offset % format.texel_bytes) {
			Fail("Metal texture buffers require a supported format and whole texels");
		}
		auto const device = owner.GetDevice();
		auto const alignment = device->minimumTextureBufferAlignmentForPixelFormat(format.native);
		if (!alignment || offset % alignment) {
			Fail("Metal texture buffer offset violates device alignment");
		}
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		MTL::TextureUsage usage = MTL::TextureUsageShaderRead;
		if (write) {
			usage |= MTL::TextureUsageShaderWrite;
		}
		auto const* descriptor = MTL::TextureDescriptor::textureBufferDescriptor(
		    format.native,
		    range / format.texel_bytes,
		    source->resourceOptions(),
		    usage
		);
		if (!descriptor) {
			owner.LogAndThrow(nullptr, "MTL::TextureDescriptor::textureBufferDescriptor");
		}
		auto texels = NS::TransferPtr(source->newTexture(descriptor, offset, range));
		if (!texels) {
			owner.LogAndThrow(nullptr, "MTL::Buffer::newTexture");
		}
		using View = metal::TextureView;
		return View{
		    std::move(texels),
		    metal::NoChild{},
		    std::move(owner),
		    static_cast<std::uint8_t>(
		        (read || !write ? View::Sampled : 0) | (write ? View::Storage : 0)
		    )
		};
	}

	metal::View CreateTextureView<metal::Resource>::operator()(
	    std::size_t base_mip,
	    std::size_t mip_count,
	    std::size_t base_layer,
	    std::size_t layer_count,
	    ResourceFlags const& flags
	) const {
		auto const source = std::visit(
		    []<class Native>(Native const& value) -> metal::Texture {
			    if constexpr (std::is_same_v<Native, metal::Texture>) {
				    return value;
			    } else {
				    throw std::invalid_argument("A Metal texture view requires a texture");
			    }
		    },
		    resource
		);
		auto owner = source.GetLogicalDevice();
		Reject const Fail{owner};
		auto const available = source.GetFlags();
		auto const source_type = source->textureType();
		bool const cube_source =
		    source_type == MTL::TextureTypeCube || source_type == MTL::TextureTypeCubeArray;
		auto const layers = source->arrayLength() * (cube_source ? 6u : 1u);
		auto const mips = source->mipmapLevelCount();
		if (!mip_count || base_mip >= mips || mip_count > mips - base_mip || !layer_count ||
		    base_layer >= layers || layer_count > layers - base_layer) {
			Fail("Metal texture view exceeds the source mip or layer range");
		}
		for (
		    auto usage :
		    {Bits::TextureBinding,
			 Bits::StorageBinding,
			 Bits::RenderAttachment,
			 Bits::TransientAttachment,
			 Bits::StorageAttachment}
		) {
			if (flags.Contains(usage) && !available.Contains(usage)) {
				Fail("Metal texture view usage is incompatible with its source");
			}
		}
		if (flags.HasMultipleInRange(Bits::TextureView1D, Bits::TextureView3D) ||
		    flags.HasMultipleInRange(
		        Bits::TextureViewAspectAll,
		        Bits::TextureViewAspectPlane2Only
		    ) ||
		    flags.Contains(Bits::TextureViewAspectPlane0Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane1Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane2Only)) {
			Fail("Invalid Metal texture view dimension or aspect");
		}
		auto format = SelectFormat(flags, Fail).native;
		if (format != source->pixelFormat()) {
			Fail("Metal texture views require the source format");
		}
		if (flags.Contains(Bits::TextureViewAspectStencilOnly)) {
			if (format == MTL::PixelFormatDepth24Unorm_Stencil8) {
				format = MTL::PixelFormatX24_Stencil8;
			} else if (format == MTL::PixelFormatDepth32Float_Stencil8) {
				format = MTL::PixelFormatX32_Stencil8;
			} else {
				Fail("Metal stencil view requires a stencil aspect");
			}
		}
		if (flags.Contains(Bits::TextureViewAspectDepthOnly) &&
		    !(available.Contains(Bits::D16Unorm) || available.Contains(Bits::D32Float) ||
		      available.Contains(Bits::D24UnormS8Uint) ||
		      available.Contains(Bits::D32FloatS8X24Uint))) {
			Fail("Metal depth view requires a depth aspect");
		}
		bool const one = available.Contains(Bits::Texture1D);
		bool const three = available.Contains(Bits::Texture3D);
		bool const ms = source->sampleCount() > 1;
		bool const cube = flags.Contains(Bits::TextureViewCube);
		bool const cubes = flags.Contains(Bits::TextureViewCubeArray);
		bool const two = flags.Contains(Bits::TextureView2D);
		bool const array = flags.Contains(Bits::TextureView2DArray);
		if ((flags.Contains(Bits::TextureView1D) && (!one || layer_count != 1)) ||
		    (flags.Contains(Bits::TextureView3D) && !three) ||
		    ((two || array || cube || cubes) && (one || three)) || (two && layer_count != 1) ||
		    (ms && (array || cube || cubes))) {
			Fail("Metal texture view dimension is incompatible with its source");
		}
		MTL::TextureType type = source_type;
		if (cube || cubes) {
			if (source->width() != source->height() || base_layer % 6 || layer_count % 6 ||
			    (cube && layer_count != 6)) {
				Fail("Metal cube views require aligned groups of six square faces");
			}
			type = cube ? MTL::TextureTypeCube : MTL::TextureTypeCubeArray;
		} else if (one) {
			type = layer_count == 1 ? MTL::TextureType1D : MTL::TextureType1DArray;
		} else if (!three && !ms) {
			type = array || layer_count > 1 ? MTL::TextureType2DArray : MTL::TextureType2D;
		}
		auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
		auto view = NS::TransferPtr(source->newTextureView(
		    format,
		    type,
		    NS::Range{base_mip, mip_count},
		    NS::Range{base_layer, layer_count}
		));
		if (!view) {
			owner.LogAndThrow(nullptr, "MTL::Texture::newTextureView");
		}
		bool const inherit = !flags.Contains(Bits::TextureBinding) &&
		    !flags.Contains(Bits::StorageBinding) && !flags.Contains(Bits::RenderAttachment) &&
		    !flags.Contains(Bits::TransientAttachment);
		auto const& usages = inherit ? available : flags;
		using View = metal::TextureView;
		return View{
		    std::move(view),
		    metal::NoChild{},
		    std::move(owner),
		    static_cast<std::uint8_t>(
		        (usages.Contains(Bits::TextureBinding) ? View::Sampled : 0) |
		        (usages.Contains(Bits::StorageBinding) ? View::Storage : 0) |
		        (usages.Contains(Bits::RenderAttachment) ||
				         usages.Contains(Bits::TransientAttachment) ?
				     View::Attachment :
				     0) |
		        (flags.Contains(Bits::TextureViewAspectDepthOnly) ? View::DepthOnly : 0)
		    )
		};
	}
} // namespace fyuu_rhi
#endif // defined(__APPLE__)
