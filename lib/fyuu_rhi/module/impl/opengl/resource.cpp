module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <algorithm>
#include <functional>

#include <string>

#include <cmath>

#include <type_traits>

#include <array>

#include <variant>

#include <string_view>

#include <source_location>

#include <bit>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <boost/scope/scope_fail.hpp>
#include <glad/gl.h>
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :opengl_shared_handle;
import :core;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :resource_validation;
import :opengl_instance;
import :opengl_logical_device;

import :opengl_resource;
import :opengl_utility;

namespace fyuu_rhi::opengl {
	void ResourceHeader::InternalDestroy(ResourceHeader const& header, GLuint resource) noexcept {
		if (std::holds_alternative<std::size_t>(header.metadata)) {
			DestroyObject<&GladGLContext::DeleteBuffers>(header.logical_device, resource);
		} else {
			DestroyObject<&GladGLContext::DeleteTextures>(header.logical_device, resource);
		}
	}

	void ViewHeader::InternalDestroy(ViewHeader const& header, GLuint view) noexcept {
		DestroyObject<&GladGLContext::DeleteTextures>(header.logical_device, view);
	}

	void SamplerHeader::InternalDestroy(SamplerHeader const& header, GLuint sampler) noexcept {
		DestroyObject<&GladGLContext::DeleteSamplers>(header.logical_device, sampler);
	}

	LogicalDevice Resource::GetLogicalDevice() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty OpenGL resource");
		}
		return GetHeader().logical_device;
	}

	ResourceFlags Resource::GetFlags() const {
		if (!Get()) {
			throw std::logic_error("Cannot query flags on an empty OpenGL object");
		}
		return GetHeader().flags;
	}

	GLenum Resource::GetTarget() const {
		if (!Get()) {
			throw std::logic_error("Cannot query an empty OpenGL resource");
		}
		return GetHeader().target;
	}

	std::variant<std::size_t, TextureClearValue> const& Resource::GetMetadata() const {
		if (!Get()) {
			throw std::logic_error("Cannot query metadata on an empty OpenGL resource");
		}
		return GetHeader().metadata;
	}

	LogicalDevice View::GetLogicalDevice() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty OpenGL view");
		}
		return GetHeader().logical_device;
	}

	ResourceFlags View::GetFlags() const {
		if (!Get()) {
			throw std::logic_error("Cannot query flags on an empty OpenGL object");
		}
		return GetHeader().flags;
	}

	GLenum View::GetTarget() const {
		if (!Get()) {
			throw std::logic_error("Cannot query the target of an empty OpenGL view");
		}
		return GetHeader().target;
	}

	LogicalDevice Sampler::GetLogicalDevice() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty OpenGL sampler");
		}
		return GetHeader().logical_device;
	}
} // namespace fyuu_rhi::opengl

namespace {
	/** @brief Selects one sized internal texture format for immutable storage. */
	[[nodiscard]] GLenum TextureFormat(fyuu_rhi::ResourceFlags const& flags, auto const& Reject) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		static constexpr std::array s_formats{
		    std::pair{Bits::R8Unorm, GL_R8},
		    std::pair{Bits::R8Snorm, GL_R8_SNORM},
		    std::pair{Bits::R8Uint, GL_R8UI},
		    std::pair{Bits::R8Sint, GL_R8I},
		    std::pair{Bits::R8G8Unorm, GL_RG8},
		    std::pair{Bits::R8G8Snorm, GL_RG8_SNORM},
		    std::pair{Bits::R8G8Uint, GL_RG8UI},
		    std::pair{Bits::R8G8Sint, GL_RG8I},
		    std::pair{Bits::R8G8B8A8Unorm, GL_RGBA8},
		    std::pair{Bits::R8G8B8A8Snorm, GL_RGBA8_SNORM},
		    std::pair{Bits::R8G8B8A8Uint, GL_RGBA8UI},
		    std::pair{Bits::R8G8B8A8Sint, GL_RGBA8I},
		    std::pair{Bits::R8G8B8A8Srgb, GL_SRGB8_ALPHA8},
		    std::pair{Bits::B8G8R8A8Srgb, GL_SRGB8_ALPHA8},
		    std::pair{Bits::R16Unorm, GL_R16},
		    std::pair{Bits::R16Snorm, GL_R16_SNORM},
		    std::pair{Bits::R16Uint, GL_R16UI},
		    std::pair{Bits::R16Sint, GL_R16I},
		    std::pair{Bits::R16Float, GL_R16F},
		    std::pair{Bits::R16G16Unorm, GL_RG16},
		    std::pair{Bits::R16G16Snorm, GL_RG16_SNORM},
		    std::pair{Bits::R16G16Uint, GL_RG16UI},
		    std::pair{Bits::R16G16Sint, GL_RG16I},
		    std::pair{Bits::R16G16Float, GL_RG16F},
		    std::pair{Bits::R16G16B16A16Unorm, GL_RGBA16},
		    std::pair{Bits::R16G16B16A16Snorm, GL_RGBA16_SNORM},
		    std::pair{Bits::R16G16B16A16Uint, GL_RGBA16UI},
		    std::pair{Bits::R16G16B16A16Sint, GL_RGBA16I},
		    std::pair{Bits::R16G16B16A16Float, GL_RGBA16F},
		    std::pair{Bits::R32Uint, GL_R32UI},
		    std::pair{Bits::R32Sint, GL_R32I},
		    std::pair{Bits::R32Float, GL_R32F},
		    std::pair{Bits::R32G32Uint, GL_RG32UI},
		    std::pair{Bits::R32G32Sint, GL_RG32I},
		    std::pair{Bits::R32G32Float, GL_RG32F},
		    std::pair{Bits::R32G32B32A32Uint, GL_RGBA32UI},
		    std::pair{Bits::R32G32B32A32Sint, GL_RGBA32I},
		    std::pair{Bits::R32G32B32A32Float, GL_RGBA32F},
		    std::pair{Bits::R10G10B10A2Unorm, GL_RGB10_A2},
		    std::pair{Bits::R10G10B10A2Uint, GL_RGB10_A2UI},
		    std::pair{Bits::R11G11B10Float, GL_R11F_G11F_B10F},
		    std::pair{Bits::R9G9B9E5SharedExp, GL_RGB9_E5},
		    std::pair{Bits::D16Unorm, GL_DEPTH_COMPONENT16},
		    std::pair{Bits::D24UnormS8Uint, GL_DEPTH24_STENCIL8},
		    std::pair{Bits::D32Float, GL_DEPTH_COMPONENT32F},
		    std::pair{Bits::D32FloatS8X24Uint, GL_DEPTH32F_STENCIL8},
		    std::pair{Bits::Bc1Unorm, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT},
		    std::pair{Bits::Bc1UnormSrgb, GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT},
		    std::pair{Bits::Bc2Unorm, GL_COMPRESSED_RGBA_S3TC_DXT3_EXT},
		    std::pair{Bits::Bc2UnormSrgb, GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT},
		    std::pair{Bits::Bc3Unorm, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT},
		    std::pair{Bits::Bc3UnormSrgb, GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT},
		    std::pair{Bits::Bc4Unorm, GL_COMPRESSED_RED_RGTC1},
		    std::pair{Bits::Bc4Snorm, GL_COMPRESSED_SIGNED_RED_RGTC1},
		    std::pair{Bits::Bc5Unorm, GL_COMPRESSED_RG_RGTC2},
		    std::pair{Bits::Bc5Snorm, GL_COMPRESSED_SIGNED_RG_RGTC2},
		    std::pair{Bits::Bc6HUfloat, GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT},
		    std::pair{Bits::Bc6HSfloat, GL_COMPRESSED_RGB_BPTC_SIGNED_FLOAT},
		    std::pair{Bits::Bc7Unorm, GL_COMPRESSED_RGBA_BPTC_UNORM},
		    std::pair{Bits::Bc7UnormSrgb, GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM}
		};
		return fyuu_rhi::SelectTextureFormat(flags, s_formats, Reject);
	}

	[[nodiscard]] GLsizei SampleCount(fyuu_rhi::ResourceFlags const& flags) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		static constexpr std::array s_samples{
		    std::pair{Bits::Sample2, 2},
		    std::pair{Bits::Sample4, 4},
		    std::pair{Bits::Sample8, 8},
		    std::pair{Bits::Sample16, 16},
		    std::pair{Bits::Sample32, 32},
		    std::pair{Bits::Sample64, 64}
		};
		for (auto const& [flag, count] : s_samples) {
			if (flags.Contains(flag)) {
				return count;
			}
		}
		return 1;
	}

	/** @brief Uses the same storage target for creation and whole-view comparisons. */
	[[nodiscard]] GLenum TextureTarget(
	    fyuu_rhi::ResourceFlags const& flags,
	    bool array,
	    GLsizei samples
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		if (flags.Contains(Bits::Texture1D)) {
			return array ? GL_TEXTURE_1D_ARRAY : GL_TEXTURE_1D;
		}
		if (flags.Contains(Bits::Texture3D)) {
			return GL_TEXTURE_3D;
		}
		if (samples > 1) {
			return array ? GL_TEXTURE_2D_MULTISAMPLE_ARRAY : GL_TEXTURE_2D_MULTISAMPLE;
		}
		return array ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
	}

	/** @brief Translates a sampler address mode to OpenGL. */
	[[nodiscard]] GLenum SamplerAddressMode(fyuu_rhi::AddressMode mode) noexcept {
		switch (mode) {
			case fyuu_rhi::AddressMode::ClampToEdge:
				return GL_CLAMP_TO_EDGE;
			case fyuu_rhi::AddressMode::Repeat:
				return GL_REPEAT;
			case fyuu_rhi::AddressMode::MirroredRepeat:
				return GL_MIRRORED_REPEAT;
			default:
				return GL_CLAMP_TO_EDGE;
		}
	}

	/** @brief Translates a sampler filtering mode to OpenGL. */
	[[nodiscard]] GLenum SamplerFilter(fyuu_rhi::FilterMode mode) noexcept {
		switch (mode) {
			case fyuu_rhi::FilterMode::Nearest:
				return GL_NEAREST;
			case fyuu_rhi::FilterMode::Linear:
				return GL_LINEAR;
			default:
				return GL_NEAREST;
		}
	}

	/** @brief Translates a sampler comparison function to OpenGL. */
	[[nodiscard]] GLenum SamplerComparisonFunction(fyuu_rhi::CompareFunction function) noexcept {
		switch (function) {
			case fyuu_rhi::CompareFunction::Never:
				return GL_NEVER;
			case fyuu_rhi::CompareFunction::Less:
				return GL_LESS;
			case fyuu_rhi::CompareFunction::Equal:
				return GL_EQUAL;
			case fyuu_rhi::CompareFunction::LessEqual:
				return GL_LEQUAL;
			case fyuu_rhi::CompareFunction::Greater:
				return GL_GREATER;
			case fyuu_rhi::CompareFunction::NotEqual:
				return GL_NOTEQUAL;
			case fyuu_rhi::CompareFunction::GreaterEqual:
				return GL_GEQUAL;
			case fyuu_rhi::CompareFunction::Always:
				return GL_ALWAYS;
			default:
				return GL_NONE;
		}
	}

	/** @brief Logs invalid view parameters on the owning device. */
	struct RejectView {
		fyuu_rhi::opengl::LogicalDevice const& device;

		[[noreturn]] void operator()(
		    char const* message,
		    std::source_location const& location = std::source_location::current()
		) const {
			device.GetDevice().WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format("OpenGL view validation failed: {}", message),
			    location
			);
			throw std::invalid_argument(message);
		}
	};

	/** @brief Reports native failures separately from parameter validation. */
	void CheckViewError(fyuu_rhi::opengl::LogicalDevice const& device, std::string_view operation) {
		auto const error = device.GetDevice().GetDispatcher().GetError();
		if (error != GL_NO_ERROR) {
			device.GetDevice().LogAndThrow(error, operation);
		}
	}

	/** @brief Create the view in the source resource's OpenGL context. */
	[[nodiscard]] fyuu_rhi::opengl::View CreateView(
	    fyuu_rhi::opengl::Resource const& resource,
	    auto const& Create
	) {
		auto const device = resource.GetLogicalDevice();
		return fyuu_rhi::opengl::WithDeviceCurrent(device, [&](auto const& gl) {
			if (!gl.GetError || !gl.DeleteTextures || !gl.GetIntegerv) {
				constexpr auto message = "OpenGL texture operations are unavailable";
				std::runtime_error const failure(message);
				device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			CheckViewError(device, "OpenGL state before view creation");
			auto Initialize = [&](GLuint name,
			                      GLenum target,
			                      fyuu_rhi::ResourceFlags const& flags,
			                      auto const& Configure) {
				boost::scope::scope_fail rollback{[&]() noexcept {
					if (name) {
						gl.DeleteTextures(1, &name);
					}
				}};
				CheckViewError(device, "OpenGL view name creation");
				if (!name) {
					constexpr auto message = "OpenGL returned an empty view name";
					std::runtime_error const failure(message);
					device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
					throw failure;
				}
				Configure(name);
				CheckViewError(device, "OpenGL view creation");
				return fyuu_rhi::opengl::View{name, device, flags, target};
			};
			return Create(Initialize);
		});
	}

	/** @brief Returns the byte width only for formats permitted by texture buffers. */
	[[nodiscard]] std::size_t TexelBytes(GLenum format, RejectView const& Reject) {
		switch (format) {
			case GL_R8:
			case GL_R8I:
			case GL_R8UI:
				return 1;
#if !defined(__ANDROID__)
			case GL_R16:
#endif
			case GL_R16F:
			case GL_R16I:
			case GL_R16UI:
			case GL_RG8:
			case GL_RG8I:
			case GL_RG8UI:
				return 2;
#if !defined(__ANDROID__)
			case GL_RG16:
#endif
			case GL_RG16F:
			case GL_RG16I:
			case GL_RG16UI:
			case GL_R32F:
			case GL_R32I:
			case GL_R32UI:
			case GL_RGBA8:
			case GL_RGBA8I:
			case GL_RGBA8UI:
				return 4;
#if !defined(__ANDROID__)
			case GL_RGBA16:
#endif
			case GL_RGBA16F:
			case GL_RGBA16I:
			case GL_RGBA16UI:
			case GL_RG32F:
			case GL_RG32I:
			case GL_RG32UI:
				return 8;
			case GL_RGBA32F:
			case GL_RGBA32I:
			case GL_RGBA32UI:
				return 16;
			default:
				Reject("The format cannot be used for an OpenGL texture buffer");
		}
	}

	/** @brief Selects the OpenGL view target from the requested view flags. */
	[[nodiscard]] GLenum ViewTarget(
	    fyuu_rhi::ResourceFlags const& flags,
	    std::size_t first_layer,
	    std::size_t layers,
	    RejectView const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		bool const cube = flags.Contains(Bits::TextureViewCube);
		bool const cubes = flags.Contains(Bits::TextureViewCubeArray);
		bool const array = flags.Contains(Bits::TextureView2DArray);
		if (flags.HasMultipleInRange(Bits::TextureView1D, Bits::TextureView3D)) {
			Reject("An OpenGL texture view cannot specify multiple dimensions");
		}
		if (flags.Contains(Bits::TextureView3D)) {
			if (first_layer || layers != 1) {
				Reject("An OpenGL 3D view selects layer zero and covers the full mip depth");
			}
			return GL_TEXTURE_3D;
		}
		if (flags.Contains(Bits::TextureView1D)) {
			return layers == 1 ? GL_TEXTURE_1D : GL_TEXTURE_1D_ARRAY;
		}
		if (flags.Contains(Bits::TextureView2D) && layers != 1) {
			Reject("An OpenGL 2D view selects one layer");
		}
		if (cube || cubes) {
			if (layers % 6 || (cube && layers != 6)) {
				Reject("An OpenGL cube view requires complete groups of six faces");
			}
			return cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_CUBE_MAP_ARRAY;
		}
		return array || layers > 1 ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
	}

	/** @brief Stencil sampling needs an independent texture parameter on a depth/stencil view. */
	[[nodiscard]] bool StencilView(
	    GLenum format,
	    fyuu_rhi::ResourceFlags const& flags,
	    RejectView const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		bool const combined = format == GL_DEPTH24_STENCIL8 || format == GL_DEPTH32F_STENCIL8;
		bool const stencil = flags.Contains(Bits::TextureViewAspectStencilOnly);
		if (flags.HasMultipleInRange(
		        Bits::TextureViewAspectAll,
		        Bits::TextureViewAspectPlane2Only
		    ) ||
		    flags.Contains(Bits::TextureViewAspectPlane0Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane1Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane2Only) || (stencil && !combined) ||
		    (flags.Contains(Bits::TextureViewAspectDepthOnly) && !combined &&
		     format != GL_DEPTH_COMPONENT16 && format != GL_DEPTH_COMPONENT32F)) {
			Reject("The requested aspect is invalid for the OpenGL texture");
		}
		return stencil;
	}
} // namespace

namespace fyuu_rhi {
	opengl::Resource CreateBuffer<opengl::LogicalDevice>::operator()(
	    std::size_t size_in_bytes,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		auto Reject = [this, size_in_bytes](
		                  char const* message,
		                  std::source_location const& location = std::source_location::current()
		              ) {
			logical_device.GetDevice().WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format(
			        "OpenGL buffer validation failed ({} bytes): {}",
			        size_in_bytes,
			        message
			    ),
			    location
			);
			throw std::invalid_argument(message);
		};
		if (!size_in_bytes || !std::in_range<GLsizeiptr>(size_in_bytes)) {
			Reject("OpenGL buffer size must be a positive GLsizeiptr");
		}
		if (flags.Contains(Bits::AccelerationStructure) ||
		    flags.Contains(Bits::AccelerationStructureInput)) {
			Reject("OpenGL does not support acceleration structure buffers");
		}
		ValidateAllocationFlags(flags, Reject);
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			Reject("OpenGL cannot select the allocation address of a buffer");
		}

		GLbitfield storage{};
		if (flags.Contains(Bits::HostVisible)) {
			storage = GL_MAP_WRITE_BIT | GL_DYNAMIC_STORAGE_BIT;
		} else if (flags.Contains(Bits::DeviceReadback)) {
			storage = GL_MAP_READ_BIT;
		}
		return opengl::WithDeviceCurrent(logical_device, [&](auto const& gl) {
			auto CheckBufferError = [&](std::string_view operation,
			                            std::source_location const& location =
			                                std::source_location::current()) {
				auto const error = gl.GetError();
				if (error != GL_NO_ERROR) {
					logical_device.GetDevice().LogAndThrow(
					    error,
					    std::format(
					        "OpenGL buffer creation ({} bytes): {}",
					        size_in_bytes,
					        operation
					    ),
					    location
					);
				}
			};
			auto const& operations = gl.buffer;
			if (!operations.Create) {
				auto const message = "OpenGL buffer objects are unavailable on this device";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "OpenGL buffer creation failed ({} bytes): {}",
				        size_in_bytes,
				        message
				    )
				);
				throw std::runtime_error(message);
			}
			CheckBufferError("OpenGL state before buffer creation");
			GLuint name{};
			boost::scope::scope_fail rollback{[&]() noexcept {
				if (name && gl.DeleteBuffers) {
					gl.DeleteBuffers(1, &name);
				}
			}};
			name = operations.Create(gl, static_cast<GLsizeiptr>(size_in_bytes), storage);
			CheckBufferError("OpenGL buffer creation");
			if (!name) {
				auto const message = "OpenGL returned an empty buffer name";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "OpenGL buffer creation failed ({} bytes): {}",
				        size_in_bytes,
				        message
				    )
				);
				throw std::runtime_error(message);
			}
			return opengl::Resource{name, logical_device, flags, size_in_bytes, 0u};
		});
	}

	opengl::Resource CreateTexture<opengl::LogicalDevice>::operator()(
	    std::size_t width,
	    std::size_t height,
	    std::size_t depth_or_array_layers,
	    std::size_t mip_levels,
	    ResourceFlags const& flags,
	    TextureClearValue const& clear_value
	) const {
		using Bits = ResourceFlagBits;
		auto Reject = [&](char const* message,
		                  std::source_location const& location = std::source_location::current()) {
			logical_device.GetDevice().WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format(
			        "OpenGL texture validation failed ({}x{}x{}, {} mip levels): {}",
			        width,
			        height,
			        depth_or_array_layers,
			        mip_levels,
			        message
			    ),
			    location
			);
			throw std::invalid_argument(message);
		};
		if (!width || !height || !depth_or_array_layers || !mip_levels) {
			Reject("OpenGL texture dimensions and mip count must be positive");
		}
		if (!std::in_range<GLsizei>(
		        std::max({width, height, depth_or_array_layers, mip_levels})
		    )) {
			Reject("OpenGL texture dimensions and mip count must fit in GLsizei");
		}
		ValidateTextureFlags(flags, Reject);
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			Reject("OpenGL cannot select the allocation address of a texture");
		}

		auto const samples = SampleCount(flags);
		if (samples > 1 && (!flags.Contains(Bits::Texture2D) || mip_levels != 1)) {
			Reject("OpenGL multisampling requires a 2D texture with one mip level");
		}
		if (flags.Contains(Bits::Texture1D)) {
#if defined(__ANDROID__)
			Reject("OpenGL ES does not support 1D textures");
#else
			if (height != 1) {
				Reject("An OpenGL 1D texture requires a height of one");
			}
#endif // defined(__ANDROID__)
		}
		auto const target = TextureTarget(flags, depth_or_array_layers > 1, samples);
		auto const depth = target == GL_TEXTURE_3D ? depth_or_array_layers : 1u;
		if (mip_levels > std::bit_width(std::max({width, height, depth}))) {
			Reject("OpenGL mip count exceeds the texture extent");
		}
		if (flags.Contains(Bits::TextureViewCube) ||
		    flags.Contains(Bits::TextureViewCubeArray)) {
			if (target != GL_TEXTURE_2D_ARRAY || width != height || depth_or_array_layers < 6) {
				Reject("An OpenGL cube view requires at least six square 2D layers");
			}
		}

		auto const format = TextureFormat(flags, Reject);
		bool const depth_stencil = format == GL_DEPTH_COMPONENT16 ||
		    format == GL_DEPTH24_STENCIL8 || format == GL_DEPTH_COMPONENT32F ||
		    format == GL_DEPTH32F_STENCIL8;
		TextureClearValue attachment_clear;
		if (flags.Contains(Bits::RenderAttachment) ||
		    flags.Contains(Bits::TransientAttachment)) {
			std::visit(
			    [&]<class Clear>(Clear const& value) {
				    if constexpr (std::is_same_v<Clear, std::monostate>) {
					    if (depth_stencil) {
						    attachment_clear = DepthStencilClearValue{};
					    } else {
						    attachment_clear = ColorClearValue{};
					    }
				    } else if constexpr (std::is_same_v<Clear, ColorClearValue>) {
					    if (depth_stencil || !std::isfinite(value.red) ||
						    !std::isfinite(value.green) || !std::isfinite(value.blue) ||
						    !std::isfinite(value.alpha)) {
						    Reject("Invalid color attachment clear default");
					    }
					    attachment_clear = value;
				    } else {
					    if (!depth_stencil || !std::isfinite(value.depth) ||
						    value.depth < 0.0f || value.depth > 1.0f || value.stencil > 255u) {
						    Reject("Invalid depth/stencil attachment clear default");
					    }
					    attachment_clear = value;
				    }
			    },
			    clear_value
			);
		} else if (!std::holds_alternative<std::monostate>(clear_value)) {
			Reject("A clear default requires an attachment texture");
		}

		return opengl::WithDeviceCurrent(logical_device, [&](auto const& gl) {
			auto CheckError = [&](std::string_view operation,
			                      std::source_location const& location =
			                          std::source_location::current()) {
				auto const error = gl.GetError();
				if (error != GL_NO_ERROR) {
					logical_device.GetDevice().LogAndThrow(
					    error,
					    std::format(
					        "OpenGL texture creation ({}x{}x{}, {} mip levels, {} "
					        "samples, target 0x{:04X}, format 0x{:04X}): {}",
					        width,
					        height,
					        depth_or_array_layers,
					        mip_levels,
					        samples,
					        target,
					        format,
					        operation
					    ),
					    location
					);
				}
			};
			auto const& operations = gl.texture;
			if (!operations.Create || !operations.AllocateStorage) {
				auto const message = "OpenGL texture objects are unavailable on this device";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "OpenGL texture creation failed ({}x{}x{}, {} mip levels, {} samples, "
				        "target 0x{:04X}, format 0x{:04X}): {}",
				        width,
				        height,
				        depth_or_array_layers,
				        mip_levels,
				        samples,
				        target,
				        format,
				        message
				    )
				);
				throw std::runtime_error(message);
			}
			CheckError("OpenGL state before texture creation");
			GLuint name{};
			boost::scope::scope_fail rollback{[&]() noexcept {
				if (name && gl.DeleteTextures) {
					gl.DeleteTextures(1, &name);
				}
			}};
			name = operations.Create(gl, target);
			CheckError("OpenGL texture creation");
			if (!name) {
				auto const message = "OpenGL returned an empty texture name";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "OpenGL texture creation failed ({}x{}x{}, {} mip levels, {} samples, "
				        "target 0x{:04X}, format 0x{:04X}): {}",
				        width,
				        height,
				        depth_or_array_layers,
				        mip_levels,
				        samples,
				        target,
				        format,
				        message
				    )
				);
				throw std::runtime_error(message);
			}
			GLint const actual_samples = operations.AllocateStorage(
			    gl,
			    name,
			    target,
			    format,
			    static_cast<GLsizei>(width),
			    static_cast<GLsizei>(height),
			    static_cast<GLsizei>(depth_or_array_layers),
			    static_cast<GLsizei>(mip_levels),
			    samples
			);
			CheckError("OpenGL texture storage allocation");
			if (!actual_samples) {
				auto const message = "OpenGL texture storage is unavailable for this target";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "OpenGL texture creation failed ({}x{}x{}, {} mip levels, {} samples, "
				        "target 0x{:04X}, format 0x{:04X}): {}",
				        width,
				        height,
				        depth_or_array_layers,
				        mip_levels,
				        samples,
				        target,
				        format,
				        message
				    )
				);
				throw std::runtime_error(message);
			}
			if (samples > 1 && actual_samples != samples) {
				auto const message = std::format(
				    "OpenGL allocated {} samples instead of the requested {}",
				    actual_samples,
				    samples
				);
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "OpenGL texture creation failed ({}x{}x{}, {} mip levels, {} samples, "
				        "target 0x{:04X}, format 0x{:04X}): {}",
				        width,
				        height,
				        depth_or_array_layers,
				        mip_levels,
				        samples,
				        target,
				        format,
				        message
				    )
				);
				throw std::runtime_error(message);
			}
			return opengl::Resource{name, logical_device, flags, std::move(attachment_clear), target};
		});
	}

	opengl::Sampler CreateSampler<opengl::LogicalDevice>::operator()(SamplerDescriptor const& descriptor) const {
		auto Reject = [&](char const* message,
		                  std::source_location const& location = std::source_location::current()) {
			logical_device.GetDevice().WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format(
			        "OpenGL sampler validation failed (LOD [{}, {}], anisotropy {}): {}",
			        descriptor.min_lod,
			        descriptor.max_lod,
			        descriptor.max_anisotropy,
			        message
			    ),
			    location
			);
			throw std::invalid_argument(message);
		};
		ValidateSamplerDescriptor(descriptor, Reject);

		return opengl::WithDeviceCurrent(logical_device, [&](auto const& gl) {
			auto CheckError = [&](std::string_view operation,
			                      std::source_location const& location =
			                          std::source_location::current()) {
				auto const error = gl.GetError();
				if (error != GL_NO_ERROR) {
					logical_device.GetDevice().LogAndThrow(
					    error,
					    std::format("OpenGL sampler creation: {}", operation),
					    location
					);
				}
			};
			if (!gl.GetError) {
				auto const message = "glGetError is unavailable on this device";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format("OpenGL sampler creation failed: {}", message)
				);
				throw std::runtime_error(message);
			}
			auto const& operations = gl.sampler;
			if (!operations.Create) {
				auto const message = "OpenGL sampler objects are unavailable on this device";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format("OpenGL sampler creation failed: {}", message)
				);
				throw std::runtime_error(message);
			}
			CheckError("OpenGL state before sampler creation");

			GLuint name{};
			boost::scope::scope_fail rollback{[&name, &gl]() noexcept {
				if (name && gl.DeleteSamplers) {
					gl.DeleteSamplers(1, &name);
				}
			}};
			name = operations.Create(gl);
			CheckError("OpenGL sampler creation");
			if (!name) {
				auto const message = "OpenGL returned an empty sampler name";
				logical_device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format("OpenGL sampler creation failed: {}", message)
				);
				throw std::runtime_error(message);
			}

			GLenum min_filter = SamplerFilter(descriptor.min_filter);
			if (descriptor.max_lod > descriptor.min_lod) {
				switch (descriptor.min_filter) {
					case fyuu_rhi::FilterMode::Nearest:
						min_filter =
						    descriptor.mipmap_filter == fyuu_rhi::MipmapFilterMode::Nearest ?
						    GL_NEAREST_MIPMAP_NEAREST :
						    GL_NEAREST_MIPMAP_LINEAR;
						break;
					case fyuu_rhi::FilterMode::Linear:
						min_filter =
						    descriptor.mipmap_filter == fyuu_rhi::MipmapFilterMode::Nearest ?
						    GL_LINEAR_MIPMAP_NEAREST :
						    GL_LINEAR_MIPMAP_LINEAR;
						break;
					default:
						min_filter = GL_LINEAR_MIPMAP_LINEAR;
						break;
				}
			}
			gl.SamplerParameteri(
			    name,
			    GL_TEXTURE_WRAP_S,
			    static_cast<GLint>(SamplerAddressMode(descriptor.address_mode_u))
			);
			gl.SamplerParameteri(
			    name,
			    GL_TEXTURE_WRAP_T,
			    static_cast<GLint>(SamplerAddressMode(descriptor.address_mode_v))
			);
			gl.SamplerParameteri(
			    name,
			    GL_TEXTURE_WRAP_R,
			    static_cast<GLint>(SamplerAddressMode(descriptor.address_mode_w))
			);
			gl.SamplerParameteri(
			    name,
			    GL_TEXTURE_MAG_FILTER,
			    static_cast<GLint>(SamplerFilter(descriptor.mag_filter))
			);
			gl.SamplerParameteri(name, GL_TEXTURE_MIN_FILTER, static_cast<GLint>(min_filter));
			CheckError("glSamplerParameteri for filtering and addressing");

			if (descriptor.max_anisotropy > 1u) {
				operations.SetAnisotropy(
				    gl,
				    name,
				    static_cast<GLfloat>(descriptor.max_anisotropy)
				);
				CheckError("glSamplerParameterf(GL_TEXTURE_MAX_ANISOTROPY)");
			}

			GLenum const compare_function =
			    SamplerComparisonFunction(descriptor.compare_function);
			if (compare_function != GL_NONE) {
				gl.SamplerParameteri(name, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
				gl.SamplerParameteri(
				    name,
				    GL_TEXTURE_COMPARE_FUNC,
				    static_cast<GLint>(compare_function)
				);
			} else {
				gl.SamplerParameteri(name, GL_TEXTURE_COMPARE_MODE, GL_NONE);
			}
			CheckError("glSamplerParameteri for comparison");

			gl.SamplerParameterf(name, GL_TEXTURE_MIN_LOD, descriptor.min_lod);
			gl.SamplerParameterf(name, GL_TEXTURE_MAX_LOD, descriptor.max_lod);
			std::array<GLfloat, 4> const border_color{0.0f, 0.0f, 0.0f, 0.0f};
			gl.SamplerParameterfv(name, GL_TEXTURE_BORDER_COLOR, border_color.data());
			CheckError("glSamplerParameter for LOD and border color");
			return opengl::Sampler{name, logical_device};
		});
	}

	opengl::View CreateBufferView<opengl::Resource>::operator()(
	    std::size_t offset,
	    std::size_t range,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		return CreateView(
		    resource,
		    [&](auto const& Initialize) {
			    auto const source = resource.Get();
			    auto const device = resource.GetLogicalDevice();
			    auto const& gl = device.GetDevice().GetDispatcher();
			    RejectView const Reject{device};
			    auto const& texture = gl.texture;
			    bool const uniform = flags.Contains(Bits::UniformTexelBuffer) ||
			        flags.Contains(Bits::TextureBinding);
			    bool const storage = flags.Contains(Bits::StorageTexelBuffer) ||
			        flags.Contains(Bits::StorageBinding);
			    if ((!uniform && !storage) || flags.Contains(Bits::RenderAttachment)) {
				    Reject("The OpenGL buffer does not support the requested texel usage");
			    }
			    auto const format = TextureFormat(flags, Reject);
			    auto const stride = TexelBytes(format, Reject);
#if defined(__ANDROID__)
			    constexpr PFNGLTEXTUREBUFFERRANGEPROC TextureBufferRange = nullptr;
			    auto const TexBufferRange = gl.ES_VERSION_3_2 ? gl.TexBufferRange :
			        gl.OES_texture_buffer                     ? gl.TexBufferRangeOES :
			        gl.EXT_texture_buffer                     ? gl.TexBufferRangeEXT :
			                                                    nullptr;
			    constexpr PFNGLTEXBUFFERPROC TexBuffer = nullptr;
#else
			    auto const TextureBufferRange = (gl.VERSION_4_5 || gl.ARB_direct_state_access) ?
			        gl.TextureBufferRange :
			        nullptr;
			    auto const TexBufferRange = (gl.VERSION_4_3 || gl.ARB_texture_buffer_range) ?
			        gl.TexBufferRange :
			        nullptr;
			    auto const TexBuffer = gl.VERSION_3_1 ? gl.TexBuffer :
			        gl.ARB_texture_buffer_object      ? gl.TexBufferARB :
			                                            nullptr;
#endif
			    bool const ranged = TextureBufferRange || TexBufferRange;
			    if (!texture.Create || (!ranged && !TexBuffer)) {
				    constexpr auto message = "OpenGL texture buffers are unavailable";
				    std::runtime_error const failure(message);
				    device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				    throw failure;
			    }
			    if (!ranged && offset) {
				    constexpr auto message = "OpenGL texture buffer ranges are unavailable";
				    std::runtime_error const failure(message);
				    device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				    throw failure;
			    }
			    GLint limit{};
			    GLint alignment = 1;
			    gl.GetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &limit);
			    if (offset) {
				    gl.GetIntegerv(GL_TEXTURE_BUFFER_OFFSET_ALIGNMENT, &alignment);
			    }
			    CheckViewError(device, "OpenGL texture buffer limits");
			    if (alignment <= 0 || offset % static_cast<std::size_t>(alignment) ||
				    range % stride || limit <= 0 ||
				    range / stride > static_cast<std::size_t>(limit)) {
				    Reject(
				        "The OpenGL buffer view violates offset alignment, texel size or "
				        "element count limits"
				    );
			    }
			    auto const first = static_cast<GLintptr>(offset);
			    auto const bytes = static_cast<GLsizeiptr>(range);
			    auto view_flags = flags;
			    view_flags.Remove(Bits::TextureBinding);
			    view_flags.Remove(Bits::StorageBinding);
			    view_flags.Remove(Bits::UniformTexelBuffer);
			    view_flags.Remove(Bits::StorageTexelBuffer);
			    if (uniform && resource.GetFlags().Contains(Bits::UniformTexelBuffer)) {
				    view_flags.Add(Bits::UniformTexelBuffer);
			    }
			    if (storage && resource.GetFlags().Contains(Bits::StorageTexelBuffer)) {
				    view_flags.Add(Bits::StorageTexelBuffer);
			    }
			    auto const view = texture.Create(gl, GL_TEXTURE_BUFFER);
			    return Initialize(view, GL_TEXTURE_BUFFER, view_flags, [&](GLuint name) {
				    if (TextureBufferRange) {
					    TextureBufferRange(name, format, source, first, bytes);
					    return;
				    }
				    auto const binding = opengl::BindTexture(gl, GL_TEXTURE_BUFFER, name);
				    if (TexBufferRange) {
					    TexBufferRange(GL_TEXTURE_BUFFER, format, source, first, bytes);
				    } else {
					    TexBuffer(GL_TEXTURE_BUFFER, format, source);
				    }
			    });
		    }
		);
	}

	opengl::View CreateTextureView<opengl::Resource>::operator()(
	    std::size_t base_mip_lvl,
	    std::size_t mip_lvl_cnt,
	    std::size_t base_arr_layer,
	    std::size_t arr_layer_cnt,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		/// @brief A format-only view inherits texture usage. Explicit roles narrow it.
		bool const inherit = !flags.Contains(Bits::TextureBinding) &&
		    !flags.Contains(Bits::StorageBinding) && !flags.Contains(Bits::RenderAttachment) &&
		    !flags.Contains(Bits::TransientAttachment) &&
		    !flags.Contains(Bits::StorageAttachment);
		auto view_flags = flags;
		view_flags.Remove(Bits::UniformTexelBuffer);
		view_flags.Remove(Bits::StorageTexelBuffer);
		for (auto role : std::array{Bits::TextureBinding, Bits::StorageBinding}) {
			if (resource.GetFlags().Contains(role) && (inherit || flags.Contains(role))) {
				view_flags.Add(role);
			} else {
				view_flags.Remove(role);
			}
		}
		return CreateView(
		    resource,
		    [&](auto const& Initialize) {
			    auto const source = resource.Get();
			    auto const device = resource.GetLogicalDevice();
			    auto const& gl = device.GetDevice().GetDispatcher();
			    RejectView const Reject{device};
#if defined(__ANDROID__)
			    auto const TextureView = gl.OES_texture_view ? gl.TextureViewOES :
			        gl.EXT_texture_view                      ? gl.TextureViewEXT :
			                                                   nullptr;
#else
			    auto const TextureView =
			        (gl.VERSION_4_3 || gl.ARB_texture_view) ? gl.TextureView : nullptr;
#endif
			    auto const format = TextureFormat(flags, Reject);
			    auto const target = ViewTarget(flags, base_arr_layer, arr_layer_cnt, Reject);
			    if (target == GL_TEXTURE_2D || target == GL_TEXTURE_2D_ARRAY) {
				    view_flags.Add(
				        target == GL_TEXTURE_2D ? Bits::TextureView2D : Bits::TextureView2DArray
				    );
			    }
			    auto const stencil = StencilView(format, flags, Reject);
			    if (!TextureView || !gl.GenTextures) {
				    constexpr auto message = "OpenGL texture views are unavailable";
				    std::runtime_error const failure(message);
				    device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				    throw failure;
			    }
			    /// @brief glTextureView requires an unused name from glGenTextures.
			    GLuint view{};
			    gl.GenTextures(1, &view);
			    return Initialize(view, target, view_flags, [&](GLuint name) {
				    TextureView(
				        name,
				        target,
				        source,
				        format,
				        static_cast<GLuint>(base_mip_lvl),
				        static_cast<GLuint>(mip_lvl_cnt),
				        static_cast<GLuint>(base_arr_layer),
				        static_cast<GLuint>(arr_layer_cnt)
				    );
				    if (stencil) {
					    CheckViewError(device, "glTextureView");
					    auto const binding = opengl::BindTexture(gl, target, name);
					    gl.TexParameteri(
					        target,
					        GL_DEPTH_STENCIL_TEXTURE_MODE,
					        GL_STENCIL_INDEX
					    );
				    }
			    });
		    }
		);
	}
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
