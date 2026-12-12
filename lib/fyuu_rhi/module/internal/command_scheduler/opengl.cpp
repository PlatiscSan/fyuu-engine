module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <deque>
#include <vector>

#include <algorithm>
#include <iterator>

#include <string>

#include <cstdint>
#include <type_traits>

#include <array>
#include <unordered_map>

#include <chrono>

#include <atomic>
#include <condition_variable>
#include <mutex>

#include <optional>
#include <variant>

#include <concepts>
#include <ranges>
#include <span>

#include <format>

#include <stop_token>
#elif defined(__linux__) && defined(__clang__)
#include <variant>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__)
#include <glad/glad.h>
#if defined(_WIN32)
#include <Windows.h>
#include <boost/scope/defer.hpp>
#include <glad/glad_wgl.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <boost/scope/scope_fail.hpp>
#include <boost/scope/unique_resource.hpp>
#include <glad/glad_egl.h>
#include <glad/glad_glx.h>
#include <xf86drmMode.h>
#undef Always
#undef None
#elif defined(__ANDROID__)
#include <glad/glad_egl.h>
#endif
#endif

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_command_scheduler;
#if !defined(__EMSCRIPTEN__)
import :native_operations;
import :memory_pressure;
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :command_scheduler_dispatch;
import :command_scheduler_factory;
import :completion_token_factory;
import :execution;
import :logical_device_dispatch;
import :log;
import :pipeline_factory;
import :pipeline_resource_group_factory;
import :resource_factory;
import :sampler_factory;
import :view_factory;
import :opengl_data;

namespace {

	using namespace fyuu_rhi;
	using namespace fyuu_rhi::pipeline;
	using namespace fyuu_rhi::execution;
	using Submission = opengl::Submission;

	/// Vertex attribute storage class: float/normalized use glVertexArrayAttribFormat,
	/// integer formats must use glVertexArrayAttribIFormat or the shader reads garbage.
	enum class AttributeClass : std::uint8_t { Float, Normalized, Integer };

	/// Maps a vertex attribute format to (size, type, class).
	void AttributeFormat(
	    ResourceFlagBits format,
	    GLint& size,
	    GLenum& type,
	    AttributeClass& attribute_class
	) {
		switch (format) {
			case ResourceFlagBits::R32Float:
				size = 1;
				type = GL_FLOAT;
				attribute_class = AttributeClass::Float;
				return;
			case ResourceFlagBits::R32G32Float:
				size = 2;
				type = GL_FLOAT;
				attribute_class = AttributeClass::Float;
				return;
			case ResourceFlagBits::R32G32B32Float:
				size = 3;
				type = GL_FLOAT;
				attribute_class = AttributeClass::Float;
				return;
			case ResourceFlagBits::R32G32B32A32Float:
				size = 4;
				type = GL_FLOAT;
				attribute_class = AttributeClass::Float;
				return;
			case ResourceFlagBits::R16Float:
				size = 1;
				type = GL_HALF_FLOAT;
				attribute_class = AttributeClass::Float;
				return;
			case ResourceFlagBits::R16G16Float:
				size = 2;
				type = GL_HALF_FLOAT;
				attribute_class = AttributeClass::Float;
				return;
			case ResourceFlagBits::R16G16B16A16Float:
				size = 4;
				type = GL_HALF_FLOAT;
				attribute_class = AttributeClass::Float;
				return;
			case ResourceFlagBits::R11G11B10Float:
				size = 3;
				type = GL_UNSIGNED_INT_10F_11F_11F_REV;
				attribute_class = AttributeClass::Float;
				return;

			case ResourceFlagBits::R8Unorm:
				size = 1;
				type = GL_UNSIGNED_BYTE;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R8G8Unorm:
				size = 2;
				type = GL_UNSIGNED_BYTE;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R8G8B8A8Unorm:
				size = 4;
				type = GL_UNSIGNED_BYTE;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R8G8B8A8Srgb:
				size = 4;
				type = GL_UNSIGNED_BYTE;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R8Snorm:
				size = 1;
				type = GL_BYTE;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R8G8Snorm:
				size = 2;
				type = GL_BYTE;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R8G8B8A8Snorm:
				size = 4;
				type = GL_BYTE;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R16Unorm:
				size = 1;
				type = GL_UNSIGNED_SHORT;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R16G16Unorm:
				size = 2;
				type = GL_UNSIGNED_SHORT;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R16G16B16A16Unorm:
				size = 4;
				type = GL_UNSIGNED_SHORT;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R16Snorm:
				size = 1;
				type = GL_SHORT;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R16G16Snorm:
				size = 2;
				type = GL_SHORT;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R16G16B16A16Snorm:
				size = 4;
				type = GL_SHORT;
				attribute_class = AttributeClass::Normalized;
				return;
			case ResourceFlagBits::R10G10B10A2Unorm:
				size = 4;
				type = GL_UNSIGNED_INT_2_10_10_10_REV;
				attribute_class = AttributeClass::Normalized;
				return;

			case ResourceFlagBits::R8Uint:
				size = 1;
				type = GL_UNSIGNED_BYTE;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R8G8Uint:
				size = 2;
				type = GL_UNSIGNED_BYTE;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R8G8B8A8Uint:
				size = 4;
				type = GL_UNSIGNED_BYTE;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R8Sint:
				size = 1;
				type = GL_BYTE;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R8G8Sint:
				size = 2;
				type = GL_BYTE;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R8G8B8A8Sint:
				size = 4;
				type = GL_BYTE;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R16Uint:
				size = 1;
				type = GL_UNSIGNED_SHORT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R16G16Uint:
				size = 2;
				type = GL_UNSIGNED_SHORT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R16G16B16A16Uint:
				size = 4;
				type = GL_UNSIGNED_SHORT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R16Sint:
				size = 1;
				type = GL_SHORT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R16G16Sint:
				size = 2;
				type = GL_SHORT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R16G16B16A16Sint:
				size = 4;
				type = GL_SHORT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R32Uint:
				size = 1;
				type = GL_UNSIGNED_INT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R32G32Uint:
				size = 2;
				type = GL_UNSIGNED_INT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R32G32B32A32Uint:
				size = 4;
				type = GL_UNSIGNED_INT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R32Sint:
				size = 1;
				type = GL_INT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R32G32Sint:
				size = 2;
				type = GL_INT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R32G32B32A32Sint:
				size = 4;
				type = GL_INT;
				attribute_class = AttributeClass::Integer;
				return;
			case ResourceFlagBits::R10G10B10A2Uint:
				size = 4;
				type = GL_UNSIGNED_INT_2_10_10_10_REV;
				attribute_class = AttributeClass::Integer;
				return;
			default:
				throw std::invalid_argument("OpenGL vertex attribute format is unsupported");
		}
	}

	GLenum PrimitiveMode(PrimitiveTopology topology) noexcept {
		switch (topology) {
			case PrimitiveTopology::PointList:
				return GL_POINTS;
			case PrimitiveTopology::LineList:
				return GL_LINES;
			case PrimitiveTopology::LineStrip:
				return GL_LINE_STRIP;
			case PrimitiveTopology::TriangleStrip:
				return GL_TRIANGLE_STRIP;
			case PrimitiveTopology::TriangleList:
				return GL_TRIANGLES;
		}
		return GL_TRIANGLES;
	}

	GLenum NativeCompareOp(CompareOperation value) noexcept {
		switch (value) {
			case CompareOperation::Never:
				return GL_NEVER;
			case CompareOperation::Less:
				return GL_LESS;
			case CompareOperation::Equal:
				return GL_EQUAL;
			case CompareOperation::LessEqual:
				return GL_LEQUAL;
			case CompareOperation::Greater:
				return GL_GREATER;
			case CompareOperation::NotEqual:
				return GL_NOTEQUAL;
			case CompareOperation::GreaterEqual:
				return GL_GEQUAL;
			case CompareOperation::Always:
				return GL_ALWAYS;
		}
		return GL_ALWAYS;
	}

	GLenum NativeBlendFactor(BlendFactor value) noexcept {
		switch (value) {
			case BlendFactor::Zero:
				return GL_ZERO;
			case BlendFactor::One:
				return GL_ONE;
			case BlendFactor::SourceColor:
				return GL_SRC_COLOR;
			case BlendFactor::OneMinusSourceColor:
				return GL_ONE_MINUS_SRC_COLOR;
			case BlendFactor::SourceAlpha:
				return GL_SRC_ALPHA;
			case BlendFactor::OneMinusSourceAlpha:
				return GL_ONE_MINUS_SRC_ALPHA;
			case BlendFactor::DestinationColor:
				return GL_DST_COLOR;
			case BlendFactor::OneMinusDestinationColor:
				return GL_ONE_MINUS_DST_COLOR;
			case BlendFactor::DestinationAlpha:
				return GL_DST_ALPHA;
			case BlendFactor::OneMinusDestinationAlpha:
				return GL_ONE_MINUS_DST_ALPHA;
			case BlendFactor::SourceAlphaSaturated:
				return GL_SRC_ALPHA_SATURATE;
			case BlendFactor::Constant:
				return GL_CONSTANT_COLOR;
			case BlendFactor::OneMinusConstant:
				return GL_ONE_MINUS_CONSTANT_COLOR;
		}
		return GL_ONE;
	}

	GLenum NativeBlendOperation(BlendOperation value) noexcept {
		switch (value) {
			case BlendOperation::Add:
				return GL_FUNC_ADD;
			case BlendOperation::Subtract:
				return GL_FUNC_SUBTRACT;
			case BlendOperation::ReverseSubtract:
				return GL_FUNC_REVERSE_SUBTRACT;
			case BlendOperation::Min:
				return GL_MIN;
			case BlendOperation::Max:
				return GL_MAX;
		}
		return GL_FUNC_ADD;
	}

	/// True for internal formats carrying a stencil component.
	bool HasStencil(GLenum internal_format) noexcept {
		return internal_format == GL_DEPTH24_STENCIL8 || internal_format == GL_DEPTH32F_STENCIL8;
	}

	/// External (format, type) pair for pixel-transfer copies. Returns false for
	/// compressed formats, which are rejected by the copy path.
	bool ExternalFormat(GLenum internal_format, GLenum& format, GLenum& type) noexcept {
		switch (internal_format) {
			case GL_R8:
				format = GL_RED;
				type = GL_UNSIGNED_BYTE;
				return true;
			case GL_RG8:
				format = GL_RG;
				type = GL_UNSIGNED_BYTE;
				return true;
			case GL_RGBA8:
				format = GL_RGBA;
				type = GL_UNSIGNED_BYTE;
				return true;
			case GL_SRGB8_ALPHA8:
				format = GL_RGBA;
				type = GL_UNSIGNED_BYTE;
				return true;
			case GL_R8UI:
				format = GL_RED_INTEGER;
				type = GL_UNSIGNED_BYTE;
				return true;
			case GL_RG8UI:
				format = GL_RG_INTEGER;
				type = GL_UNSIGNED_BYTE;
				return true;
			case GL_RGBA8UI:
				format = GL_RGBA_INTEGER;
				type = GL_UNSIGNED_BYTE;
				return true;
			case GL_R8I:
				format = GL_RED_INTEGER;
				type = GL_BYTE;
				return true;
			case GL_RG8I:
				format = GL_RG_INTEGER;
				type = GL_BYTE;
				return true;
			case GL_RGBA8I:
				format = GL_RGBA_INTEGER;
				type = GL_BYTE;
				return true;
			case GL_R16:
				format = GL_RED;
				type = GL_UNSIGNED_SHORT;
				return true;
			case GL_RG16:
				format = GL_RG;
				type = GL_UNSIGNED_SHORT;
				return true;
			case GL_RGBA16:
				format = GL_RGBA;
				type = GL_UNSIGNED_SHORT;
				return true;
			case GL_R16UI:
				format = GL_RED_INTEGER;
				type = GL_UNSIGNED_SHORT;
				return true;
			case GL_RG16UI:
				format = GL_RG_INTEGER;
				type = GL_UNSIGNED_SHORT;
				return true;
			case GL_RGBA16UI:
				format = GL_RGBA_INTEGER;
				type = GL_UNSIGNED_SHORT;
				return true;
			case GL_R16I:
				format = GL_RED_INTEGER;
				type = GL_SHORT;
				return true;
			case GL_RG16I:
				format = GL_RG_INTEGER;
				type = GL_SHORT;
				return true;
			case GL_RGBA16I:
				format = GL_RGBA_INTEGER;
				type = GL_SHORT;
				return true;
			case GL_R16F:
				format = GL_RED;
				type = GL_HALF_FLOAT;
				return true;
			case GL_RG16F:
				format = GL_RG;
				type = GL_HALF_FLOAT;
				return true;
			case GL_RGBA16F:
				format = GL_RGBA;
				type = GL_HALF_FLOAT;
				return true;
			case GL_R32UI:
				format = GL_RED_INTEGER;
				type = GL_UNSIGNED_INT;
				return true;
			case GL_RG32UI:
				format = GL_RG_INTEGER;
				type = GL_UNSIGNED_INT;
				return true;
			case GL_RGBA32UI:
				format = GL_RGBA_INTEGER;
				type = GL_UNSIGNED_INT;
				return true;
			case GL_R32I:
				format = GL_RED_INTEGER;
				type = GL_INT;
				return true;
			case GL_RG32I:
				format = GL_RG_INTEGER;
				type = GL_INT;
				return true;
			case GL_RGBA32I:
				format = GL_RGBA_INTEGER;
				type = GL_INT;
				return true;
			case GL_R32F:
				format = GL_RED;
				type = GL_FLOAT;
				return true;
			case GL_RG32F:
				format = GL_RG;
				type = GL_FLOAT;
				return true;
			case GL_RGBA32F:
				format = GL_RGBA;
				type = GL_FLOAT;
				return true;
			case GL_DEPTH_COMPONENT16:
				format = GL_DEPTH_COMPONENT;
				type = GL_UNSIGNED_SHORT;
				return true;
			case GL_DEPTH_COMPONENT32F:
				format = GL_DEPTH_COMPONENT;
				type = GL_FLOAT;
				return true;
			default:
				return false;
		}
	}

	/// Byte size of one texel for uncompressed internal formats (0 if unknown).
	GLsizei TexelBytes(GLenum internal_format) noexcept {
		switch (internal_format) {
			case GL_R8:
			case GL_R8UI:
			case GL_R8I:
				return 1;
			case GL_RG8:
			case GL_RG8UI:
			case GL_RG8I:
			case GL_R16:
			case GL_R16UI:
			case GL_R16I:
			case GL_R16F:
			case GL_DEPTH_COMPONENT16:
				return 2;
			case GL_RGBA8:
			case GL_RGBA8UI:
			case GL_RGBA8I:
			case GL_SRGB8_ALPHA8:
			case GL_RG16:
			case GL_RG16UI:
			case GL_RG16I:
			case GL_RG16F:
			case GL_R32UI:
			case GL_R32I:
			case GL_R32F:
			case GL_DEPTH_COMPONENT32F:
				return 4;
			case GL_RGBA16:
			case GL_RGBA16UI:
			case GL_RGBA16I:
			case GL_RGBA16F:
			case GL_RG32UI:
			case GL_RG32I:
			case GL_RG32F:
				return 8;
			case GL_RGBA32UI:
			case GL_RGBA32I:
			case GL_RGBA32F:
				return 16;
			default:
				return 0;
		}
	}

	/// Bytes per 4x4 block for compressed internal formats (0 if not compressed).
	GLsizei CompressedBlockBytes(GLenum internal_format) noexcept {
		switch (internal_format) {
			case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
			case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT:
			case GL_COMPRESSED_RED_RGTC1:
			case GL_COMPRESSED_SIGNED_RED_RGTC1:
				return 8;
			case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
			case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT:
			case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
			case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT:
			case GL_COMPRESSED_RG_RGTC2:
			case GL_COMPRESSED_SIGNED_RG_RGTC2:
			case GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT:
			case GL_COMPRESSED_RGB_BPTC_SIGNED_FLOAT:
			case GL_COMPRESSED_RGBA_BPTC_UNORM:
			case GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM:
				return 16;
			default:
				return 0;
		}
	}

	/// glMemoryBarrier mask for a resource that was just written with `usage`.
	GLbitfield BarrierMask(ResourceUsage usage) noexcept {
		GLbitfield mask = 0u;
		if (HasUsage(usage, ResourceUsage::Storage)) {
			mask |= GL_SHADER_STORAGE_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT;
		}
		if (HasUsage(usage, ResourceUsage::ColorAttachment) ||
		    HasUsage(usage, ResourceUsage::DepthStencilAttachment)) {
			mask |= GL_FRAMEBUFFER_BARRIER_BIT;
		}
		if (HasUsage(usage, ResourceUsage::CopyDestination)) {
			mask |= GL_BUFFER_UPDATE_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT |
			    GL_PIXEL_BUFFER_BARRIER_BIT;
		}
		if (HasUsage(usage, ResourceUsage::Uniform)) {
			mask |= GL_UNIFORM_BARRIER_BIT;
		}
		if (mask == 0u) {
			mask = GL_ALL_BARRIER_BITS;
		}
		return mask;
	}

	GLenum BufferTarget(ResourceFlags flags) {
		if (flags.Contains(ResourceFlagBits::StorageBuffer)) {
			return GL_SHADER_STORAGE_BUFFER;
		}
		return GL_UNIFORM_BUFFER;
	}

	/// Human-readable name of a command record, for error diagnostics.
	char const* CommandName(CommandRecord const& command) {
		return std::visit(
		    [](auto const& value) -> char const* {
			    using T = std::remove_cvref_t<decltype(value)>;
			    if constexpr (std::same_as<T, BeginRendering>) {
				    return "BeginRendering";
			    } else if constexpr (std::same_as<T, EndRendering>) {
				    return "EndRendering";
			    } else if constexpr (std::same_as<T, BindPipeline>) {
				    return "BindPipeline";
			    } else if constexpr (std::same_as<T, BindResourceGroup>) {
				    return "BindResourceGroup";
			    } else if constexpr (std::same_as<T, SetPipelineConstants>) {
				    return "SetPipelineConstants";
			    } else if constexpr (std::same_as<T, BindVertexBuffer>) {
				    return "BindVertexBuffer";
			    } else if constexpr (std::same_as<T, BindIndexBuffer>) {
				    return "BindIndexBuffer";
			    } else if constexpr (std::same_as<T, Viewport>) {
				    return "Viewport";
			    } else if constexpr (std::same_as<T, Scissor>) {
				    return "Scissor";
			    } else if constexpr (std::same_as<T, Draw>) {
				    return "Draw";
			    } else if constexpr (std::same_as<T, DrawIndexed>) {
				    return "DrawIndexed";
			    } else if constexpr (std::same_as<T, DrawMeshTasks>) {
				    return "DrawMeshTasks";
			    } else if constexpr (std::same_as<T, Dispatch>) {
				    return "Dispatch";
			    } else if constexpr (std::same_as<T, CopyBuffer>) {
				    return "CopyBuffer";
			    } else if constexpr (std::same_as<T, CopyBufferToTexture>) {
				    return "CopyBufferToTexture";
			    } else if constexpr (std::same_as<T, CopyTextureToBuffer>) {
				    return "CopyTextureToBuffer";
			    } else if constexpr (std::same_as<T, CopyTexture>) {
				    return "CopyTexture";
			    } else if constexpr (std::same_as<T, Present>) {
				    return "Present";
			    } else {
				    return "Unknown";
			    }
		    },
		    command
		);
	}

	/// The scheduler's own GL contexts, created on the GL thread's stack in Run()
	/// and destroyed there at shutdown. They are never stored in shared scheduler data:
	/// these handles are context-affine and only ever touched by the GL thread.
	struct SchedulerContextHandles {
#if defined(_WIN32)
		HWND window = nullptr;
		HDC device_context = nullptr;
		HGLRC context = nullptr;
#elif defined(__ANDROID__)
		EGLContext context = EGL_NO_CONTEXT;
#elif defined(__linux__)
		GLXContext glx_context = nullptr;
		std::optional<opengl::EGLThreadContext> egl_context;
#endif
	};

	/// Creates and binds the scheduler's own context, sharing with the instance's
	/// anchor context. The instance context is never rebound on the scheduler thread.
	void CreateSchedulerContext(
	    opengl::CommandSchedulerContext* scheduler,
	    SchedulerContextHandles& handles
	) {
#if defined(_WIN32)
		auto const* instance = scheduler->m_instance;
		handles.window = CreateWindowEx(
		    0u,
		    TEXT("FyuuRHI.OpenGL.Instance"),
		    TEXT("FyuuRHI OpenGL Scheduler"),
		    WS_OVERLAPPEDWINDOW,
		    CW_USEDEFAULT,
		    CW_USEDEFAULT,
		    1,
		    1,
		    nullptr,
		    nullptr,
		    GetModuleHandle(nullptr),
		    nullptr
		);
		if (!handles.window) {
			throw std::runtime_error("OpenGL: failed to create the scheduler window");
		}
		handles.device_context = GetDC(handles.window);
		if (!handles.device_context) {
			DestroyWindow(handles.window);
			handles.window = nullptr;
			throw std::runtime_error("OpenGL: failed to acquire the scheduler device context");
		}
		auto const pixel_format = GetPixelFormat(instance->device_context.get());
		PIXELFORMATDESCRIPTOR pixel_format_description{};
		if (pixel_format == 0 ||
		    DescribePixelFormat(
		        instance->device_context.get(),
		        pixel_format,
		        sizeof(pixel_format_description),
		        &pixel_format_description
		    ) == 0 ||
		    !SetPixelFormat(handles.device_context, pixel_format, &pixel_format_description)) {
			ReleaseDC(handles.window, handles.device_context);
			DestroyWindow(handles.window);
			handles.device_context = nullptr;
			handles.window = nullptr;
			throw std::runtime_error("OpenGL: failed to configure the scheduler pixel format");
		}
		int const context_attributes[]{
		    WGL_CONTEXT_MAJOR_VERSION_ARB,
		    4,
		    WGL_CONTEXT_MINOR_VERSION_ARB,
		    static_cast<int>(instance->context_minor),
		    WGL_CONTEXT_PROFILE_MASK_ARB,
		    WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
#if !defined(NDEBUG)
		    WGL_CONTEXT_FLAGS_ARB,
		    WGL_CONTEXT_DEBUG_BIT_ARB,
#endif // !defined(NDEBUG)
		    0
		};
		handles.context = wglCreateContextAttribsARB(
		    handles.device_context,
		    instance->context.get(),
		    context_attributes
		);
		if (!handles.context) {
			ReleaseDC(handles.window, handles.device_context);
			DestroyWindow(handles.window);
			handles.device_context = nullptr;
			handles.window = nullptr;
			throw std::runtime_error("OpenGL: wglCreateContextAttribsARB failed for scheduler");
		}
		if (!wglMakeCurrent(handles.device_context, handles.context)) {
			wglDeleteContext(handles.context);
			ReleaseDC(handles.window, handles.device_context);
			DestroyWindow(handles.window);
			handles.context = nullptr;
			handles.device_context = nullptr;
			handles.window = nullptr;
			throw std::runtime_error("OpenGL: wglMakeCurrent failed for scheduler context");
		}
#elif defined(__ANDROID__)
		auto const* instance = scheduler->m_instance;
		handles.context = eglCreateContext(
		    instance.display.get(),
		    instance.config,
		    instance.context.get(),
		    nullptr
		);
		if (handles.context == EGL_NO_CONTEXT) {
			throw std::runtime_error("OpenGL: eglCreateContext failed for scheduler");
		}
		if (!eglMakeCurrent(
		        instance.display.get(),
		        instance.surface.get(),
		        instance.surface.get(),
		        handles.context
		    )) {
			eglDestroyContext(instance.display.get(), handles.context);
			handles.context = EGL_NO_CONTEXT;
			throw std::runtime_error("OpenGL: eglMakeCurrent failed for scheduler context");
		}
#elif defined(__linux__)
		if (auto glx_reference = opengl::AsGLX(scheduler->m_instance)) {
			auto const& glx = *glx_reference;
			constexpr int attributes[] =
			    {GLX_CONTEXT_MAJOR_VERSION_ARB, 4, GLX_CONTEXT_MINOR_VERSION_ARB, 3, 0};
			handles.glx_context = glXCreateContextAttribsARB(
			    glx.display.get(),
			    glx.config,
			    glx.context.get(),
			    GL_TRUE,
			    attributes
			);
			if (!handles.glx_context) {
				throw std::runtime_error("OpenGL: glXCreateContextAttribsARB failed for scheduler");
			}
			if (!glXMakeCurrent(glx.display.get(), glx.drawable.get(), handles.glx_context)) {
				glXDestroyContext(glx.display.get(), handles.glx_context);
				handles.glx_context = nullptr;
				throw std::runtime_error("OpenGL: glXMakeCurrent failed for scheduler context");
			}
		} else {
			auto const* egl = opengl::AsEGL(scheduler->m_instance);
			auto& context = handles.egl_context.emplace(opengl::CreateEGLThreadContext(egl));
			if (!eglMakeCurrent(
			        egl->display.get(), context.surface.get(), context.surface.get(), context.context.get()
			    )) {
				opengl::ThrowEGL("eglMakeCurrent for the OpenGL scheduler");
			}
		}
#endif
	}

	/// Binds the scheduler context back on the instance's main drawable. This is
	/// the restore point after Present switched the context to a target window.
	void MakeCurrentScheduler(
	    opengl::CommandSchedulerContext* scheduler,
	    SchedulerContextHandles const& handles
	) {
#if defined(_WIN32)
		if (!wglMakeCurrent(handles.device_context, handles.context)) {
			throw std::runtime_error("OpenGL: wglMakeCurrent failed restoring scheduler context");
		}
#elif defined(__ANDROID__)
		auto const* instance = scheduler->m_instance;
		if (!eglMakeCurrent(
		        instance.display.get(),
		        instance.surface.get(),
		        instance.surface.get(),
		        handles.context
		    )) {
			throw std::runtime_error("OpenGL: eglMakeCurrent failed restoring scheduler context");
		}
#elif defined(__linux__)
		if (auto glx_reference = opengl::AsGLX(scheduler->m_instance)) {
			auto const& glx = *glx_reference;
			if (!glXMakeCurrent(glx.display.get(), glx.drawable.get(), handles.glx_context)) {
				throw std::runtime_error(
				    "OpenGL: glXMakeCurrent failed restoring scheduler context"
				);
			}
		} else {
			auto const& egl = *opengl::AsEGL(scheduler->m_instance);
			auto const& context = *handles.egl_context;
			if (!eglMakeCurrent(
			        egl.display.get(), context.surface.get(), context.surface.get(), context.context.get()
			    )) {
				opengl::ThrowEGL("eglMakeCurrent restoring the OpenGL scheduler context");
			}
		}
#endif
	}

	/// Destroys the scheduler context on the GL thread at shutdown.
	void DestroySchedulerContext(
	    opengl::CommandSchedulerContext* scheduler,
	    SchedulerContextHandles& handles
	) {
#if defined(_WIN32)
		if (handles.context) {
			wglMakeCurrent(nullptr, nullptr);
			wglDeleteContext(handles.context);
			handles.context = nullptr;
		}
		if (handles.device_context) {
			ReleaseDC(handles.window, handles.device_context);
			handles.device_context = nullptr;
		}
		if (handles.window) {
			DestroyWindow(handles.window);
			handles.window = nullptr;
		}
#elif defined(__ANDROID__)
		auto const* instance = scheduler->m_instance;
		if (handles.context != EGL_NO_CONTEXT) {
			eglMakeCurrent(instance.display.get(), EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
			eglDestroyContext(instance.display.get(), handles.context);
			handles.context = EGL_NO_CONTEXT;
		}
#elif defined(__linux__)
		if (auto glx_reference = opengl::AsGLX(scheduler->m_instance)) {
			auto const& glx = *glx_reference;
			if (handles.glx_context) {
				glXMakeCurrent(glx.display.get(), GLXDrawable{}, nullptr);
				glXDestroyContext(glx.display.get(), handles.glx_context);
				handles.glx_context = nullptr;
			}
		}
#endif
	}

	using PresentTarget = opengl::CommandSchedulerContext::PresentTarget;

	void SetSwapInterval(opengl::GLInstance const* instance, PresentTarget const& target, bool vertical_sync) {
		(void)instance;
		(void)target;
		(void)vertical_sync;
#if defined(_WIN32)
		using SwapIntervalProc = BOOL(APIENTRY*)(int);
		auto swap_interval =
		    reinterpret_cast<SwapIntervalProc>(wglGetProcAddress("wglSwapIntervalEXT"));
		if (swap_interval) {
			swap_interval(vertical_sync ? 1 : 0);
		}
#elif defined(__ANDROID__) || defined(__linux__)
#if defined(__ANDROID__)
		auto const& egl = *static_cast<opengl::EGL const*>(instance);
#else
		auto egl_reference = opengl::AsEGL(instance);
		if (!egl_reference) {
			return;
		}
		auto const& egl = *egl_reference;
		auto const layer = target.egl_drawable->get().layer;
		if (layer != EGL_NO_OUTPUT_LAYER_EXT) {
			if (!eglOutputLayerAttribEXT(egl.display.get(), layer, EGL_SWAP_INTERVAL_EXT, vertical_sync ? 1 : 0)) {
				opengl::ThrowEGL("eglOutputLayerAttribEXT(EGL_SWAP_INTERVAL_EXT)");
			}
			return;
		}
#endif
		eglSwapInterval(egl.display.get(), vertical_sync ? 1 : 0);
#endif
	}

	/// Restores the render context's drawable on scope exit. Present switches the
	/// context to a target window's HDC/surface; without this guard an exception
	/// between the switch and the restore would leave the context on the wrong
	/// drawable, corrupting every later submission and glGetError on this thread.
	struct ContextRestore {
		opengl::CommandSchedulerContext* scheduler;
		SchedulerContextHandles const& handles;
		~ContextRestore() noexcept {
			try {
				MakeCurrentScheduler(scheduler, handles);
			} catch (...) {
				// Context switch failures are surfaced through the token error path.
			}
		}
	};

#if defined(__linux__) && !defined(__ANDROID__)
	opengl::ManagedEGLPresentationDrawable CreateDrmDrawable(
	    opengl::EGL const* egl,
	    DrmPlatformHandle const& target,
	    std::optional<FullScreenResolution> resolution
	) {
		std::unique_ptr<drmModeCrtc, decltype(&drmModeFreeCrtc)> crtc{
		    drmModeGetCrtc(egl->drm_file->get(), target.crtc_id), drmModeFreeCrtc
		};
		if (!crtc || !crtc->mode_valid) {
			throw std::invalid_argument("EGL direct display requires an active DRM CRTC mode");
		}
		FullScreenResolution const size{crtc->mode.hdisplay, crtc->mode.vdisplay};
		if (resolution && *resolution != size) {
			throw std::invalid_argument("The requested EGL fullscreen resolution must match the active DRM mode");
		}

		auto const display = egl->display.get();
		EGLAttrib const filter[]{EGL_DRM_CRTC_EXT, static_cast<EGLAttrib>(target.crtc_id), EGL_NONE};
		EGLOutputLayerEXT layer = EGL_NO_OUTPUT_LAYER_EXT;
		EGLint layer_count = 0;
		if (!eglGetOutputLayersEXT(display, filter, &layer, 1, &layer_count)) {
			opengl::ThrowEGL("eglGetOutputLayersEXT");
		}
		if (layer_count == 0 || layer == EGL_NO_OUTPUT_LAYER_EXT) {
			throw std::runtime_error("The DRM CRTC does not expose an EGL output layer");
		}
		EGLAttrib interval = 0;
		if (!eglQueryOutputLayerAttribEXT(display, layer, EGL_SWAP_INTERVAL_EXT, &interval)) {
			opengl::ThrowEGL("eglQueryOutputLayerAttribEXT(EGL_SWAP_INTERVAL_EXT)");
		}
		auto const stream = eglCreateStreamKHR(display, nullptr);
		if (stream == EGL_NO_STREAM_KHR) {
			opengl::ThrowEGL("eglCreateStreamKHR");
		}
		boost::scope::scope_fail DestroyStream{[display, stream] { (void)eglDestroyStreamKHR(display, stream); }};
		if (!eglStreamConsumerOutputEXT(display, stream, layer)) {
			opengl::ThrowEGL("eglStreamConsumerOutputEXT");
		}
		EGLint const attributes[]{EGL_WIDTH, crtc->mode.hdisplay, EGL_HEIGHT, crtc->mode.vdisplay, EGL_NONE};
		auto const surface = eglCreateStreamProducerSurfaceKHR(display, egl->config, stream, attributes);
		if (surface == EGL_NO_SURFACE) {
			opengl::ThrowEGL("eglCreateStreamProducerSurfaceKHR");
		}
		return opengl::ManagedEGLPresentationDrawable{
		    opengl::EGLPresentationDrawable{surface, stream, layer, interval},
		    opengl::EGLPresentationDrawableDeleter{display}
		};
	}
#endif // defined(__linux__) && !defined(__ANDROID__)

	/// Finds or creates the presentable drawable for a platform handle. A GL context
	/// can be made current on any drawable sharing its pixel format, so the render
	/// context is reused and each window only needs its own HDC/surface.
	PresentTarget& AcquirePresentTarget(
	    opengl::CommandSchedulerContext* scheduler,
	    PlatformHandle const& handle,
	    std::optional<FullScreenResolution> resolution
	) {
		(void)resolution;
		auto found = std::ranges::find(scheduler->m_present_targets, handle, &PresentTarget::handle);
		if (found != scheduler->m_present_targets.end()) {
			std::rotate(found, found + 1u, scheduler->m_present_targets.end());
			return scheduler->m_present_targets.back();
		}
		PresentTarget target;
		target.handle = handle;
#if defined(_WIN32)
		auto const* instance = scheduler->m_instance;
		if (!handle || !IsWindow(handle)) {
			throw std::invalid_argument("OpenGL presentation target must be a live HWND");
		}
		target.device_context = GetDC(handle);
		if (!target.device_context) {
			throw std::runtime_error("OpenGL present: GetDC failed for the target window");
		}
		/** @brief Keep the uncached HDC scoped through validation and cache insertion. */
		auto ReleaseUncachedDC = [&]() noexcept {
			if (target.device_context) {
				(void)ReleaseDC(handle, target.device_context);
			}
		};
		boost::scope::defer_guard cleanup(ReleaseUncachedDC);
		/** @brief WGL requires matching formats; an existing window format is immutable. */
		int pixel_format = GetPixelFormat(instance->device_context.get());
		if (!pixel_format) {
			throw std::runtime_error("OpenGL present: the instance has no pixel format");
		}
		int existing_format = GetPixelFormat(target.device_context);
		if (existing_format && existing_format != pixel_format) {
			throw std::invalid_argument(
			    std::format(
			        "OpenGL present: window pixel format {} is incompatible with context format "
					"{}; a new native window is required",
			        existing_format,
			        pixel_format
			    )
			);
		}
		if (!existing_format) {
			PIXELFORMATDESCRIPTOR descriptor{};
			descriptor.nSize = sizeof(descriptor);
			if (!DescribePixelFormat(
			        instance->device_context.get(),
			        pixel_format,
			        sizeof(descriptor),
			        &descriptor
			    )) {
				throw std::runtime_error(
				    std::format("OpenGL present: DescribePixelFormat failed ({})", GetLastError())
				);
			}
			if (!SetPixelFormat(target.device_context, pixel_format, &descriptor)) {
				throw std::runtime_error(
				    std::format("OpenGL present: SetPixelFormat failed ({})", GetLastError())
				);
			}
		}
#elif defined(__ANDROID__)
		auto const* instance = scheduler->m_instance;
		target.surface =
		    eglCreateWindowSurface(instance.display.get(), instance.config, handle, nullptr);
		if (target.surface == EGL_NO_SURFACE) {
			throw std::runtime_error("OpenGL present: eglCreateWindowSurface failed");
		}
#elif defined(__linux__)
		if (auto const* egl = opengl::AsEGL(scheduler->m_instance)) {
			if (auto const* drm = std::get_if<DrmPlatformHandle>(&handle)) {
				target.egl_drawable.emplace(CreateDrmDrawable(egl, *drm, resolution));
			} else {
				auto const& wayland = std::get<WaylandPlatformHandle>(handle);
				auto const display = egl->display.get();
				auto const surface = eglCreateWindowSurface(
				    display, egl->config, reinterpret_cast<EGLNativeWindowType>(wayland.surface), nullptr
				);
				if (surface == EGL_NO_SURFACE) {
					opengl::ThrowEGL("eglCreateWindowSurface");
				}
				target.egl_drawable.emplace(
				    opengl::EGLPresentationDrawable{surface}, opengl::EGLPresentationDrawableDeleter{display}
				);
			}
		}
		// GLX presents directly on the X11 window drawable; nothing to create.
#endif
		scheduler->m_present_targets.emplace_back(std::move(target));
#if defined(_WIN32)
		target.device_context = nullptr;
#endif // defined(_WIN32)
		return scheduler->m_present_targets.back();
	}

	void MakeCurrentTarget(
	    opengl::CommandSchedulerContext* scheduler,
	    PresentTarget const& target,
	    SchedulerContextHandles const& handles
	) {
#if defined(_WIN32)
		if (!wglMakeCurrent(target.device_context, handles.context)) {
			throw std::runtime_error("OpenGL present: wglMakeCurrent on target failed");
		}
#elif defined(__ANDROID__)
		auto const* instance = scheduler->m_instance;
		if (!eglMakeCurrent(
		        instance.display.get(),
		        target.surface,
		        target.surface,
		        handles.context
		    )) {
			throw std::runtime_error("OpenGL present: eglMakeCurrent on target failed");
		}
#elif defined(__linux__)
		if (auto glx_reference = opengl::AsGLX(scheduler->m_instance)) {
			auto const& glx = *glx_reference;
			auto const& x11 = std::get<X11PlatformHandle>(target.handle);
			if (!glXMakeCurrent(glx.display.get(), x11.window, handles.glx_context)) {
				throw std::runtime_error("OpenGL present: glXMakeCurrent on target failed");
			}
		} else {
			auto const& egl = *opengl::AsEGL(scheduler->m_instance);
			auto const surface = target.egl_drawable->get().surface;
			if (!eglMakeCurrent(
			        egl.display.get(), surface, surface, handles.egl_context->context.get()
			    )) {
				opengl::ThrowEGL("eglMakeCurrent for the OpenGL presentation target");
			}
		}
#endif
	}

	void SwapTarget(opengl::GLInstance const* instance, PresentTarget const& target) {
#if defined(_WIN32)
		::SwapBuffers(target.device_context);
#elif defined(__ANDROID__)
		auto const& egl = *static_cast<opengl::EGL const*>(instance);
		eglSwapBuffers(egl.display.get(), target.surface);
#elif defined(__linux__)
		if (auto glx_reference = opengl::AsGLX(instance)) {
			auto const& glx = *glx_reference;
			auto const& x11 = std::get<X11PlatformHandle>(target.handle);
			glXSwapBuffers(glx.display.get(), x11.window);
		} else {
			auto const& egl = *opengl::AsEGL(instance);
			if (!eglSwapBuffers(egl.display.get(), target.egl_drawable->get().surface)) {
				opengl::ThrowEGL("eglSwapBuffers");
			}
		}
#endif
	}

	std::pair<GLsizei, GLsizei> TargetFramebufferSize(
	    opengl::GLInstance const* instance,
	    PresentTarget const& target
	) {
#if defined(_WIN32)
		RECT rect{};
		GetClientRect(target.handle, &rect);
		return {rect.right - rect.left, rect.bottom - rect.top};
#elif defined(__ANDROID__)
		auto const& egl = *static_cast<opengl::EGL const*>(instance);
		EGLint width = 0;
		EGLint height = 0;
		eglQuerySurface(egl.display.get(), target.surface, EGL_WIDTH, &width);
		eglQuerySurface(egl.display.get(), target.surface, EGL_HEIGHT, &height);
		return {width, height};
#elif defined(__linux__)
		if (auto glx_reference = opengl::AsGLX(instance)) {
			auto const& glx = *glx_reference;
			auto const& x11 = std::get<X11PlatformHandle>(target.handle);
			unsigned int width = 0;
			unsigned int height = 0;
			glXQueryDrawable(glx.display.get(), x11.window, GLX_WIDTH, &width);
			glXQueryDrawable(glx.display.get(), x11.window, GLX_HEIGHT, &height);
			return {static_cast<GLsizei>(width), static_cast<GLsizei>(height)};
		}
		auto const& egl = *opengl::AsEGL(instance);
		auto const surface = target.egl_drawable->get().surface;
		EGLint width = 0;
		EGLint height = 0;
		if (!eglQuerySurface(egl.display.get(), surface, EGL_WIDTH, &width) ||
		    !eglQuerySurface(egl.display.get(), surface, EGL_HEIGHT, &height)) {
			opengl::ThrowEGL("eglQuerySurface");
		}
		return {width, height};
#endif
	}

#if defined(_WIN32) || defined(__ANDROID__)
	/** @brief Releases an idle drawable while the scheduler's own drawable is current. */
	void DestroyPresentTarget(
	    opengl::CommandSchedulerContext* scheduler,
	    PresentTarget const* target
	) noexcept {
#if defined(_WIN32)
		if (target->device_context) {
			(void)ReleaseDC(target->handle, target->device_context);
		}
#elif defined(__ANDROID__)
		if (target->surface != EGL_NO_SURFACE) {
			eglDestroySurface(
			    static_cast<opengl::EGL const*>(scheduler->m_instance)->display.get(),
			    target->surface
			);
		}
#endif // platform
	}
#endif // defined(_WIN32) || defined(__ANDROID__)

	/** @brief Trims least-recently-used targets only after all submitted work has retired. */
	void TrimPresentTargets(opengl::CommandSchedulerContext* scheduler) {
		if (!scheduler->m_pending.empty()) {
			return;
		}
		auto limit = fyuu_rhi::details::WorkingSetRetentionLimit(scheduler->m_present_target_demand);
		while (scheduler->m_present_targets.size() > limit) {
#if defined(_WIN32) || defined(__ANDROID__)
			DestroyPresentTarget(scheduler, &scheduler->m_present_targets.front());
#endif
			scheduler->m_present_targets.erase(scheduler->m_present_targets.begin());
		}
	}

	void DestroySchedulerObjects(opengl::CommandSchedulerContext* scheduler) noexcept {
		for (auto const& vertex_array : scheduler->m_vertex_arrays) {
			glDeleteVertexArrays(1u, &vertex_array.impl);
		}
		scheduler->m_vertex_arrays.clear();
		if (scheduler->m_present_read_framebuffer != 0u) {
			glDeleteFramebuffers(1u, &scheduler->m_present_read_framebuffer);
			scheduler->m_present_read_framebuffer = 0u;
		}
#if defined(_WIN32) || defined(__ANDROID__)
		std::ranges::for_each(scheduler->m_present_targets, [scheduler](auto const& target) {
			DestroyPresentTarget(scheduler, &target);
		});
#endif
		scheduler->m_present_targets.clear();
	}

} // namespace

namespace fyuu_rhi::opengl {

	using namespace fyuu_rhi::execution;
	using namespace fyuu_rhi::pipeline;
	using Submission = opengl::Submission;

	/// Publishes a terminal state and wakes anyone waiting on it.
	///
	/// `complete` is stored while holding the state's mutex, and the notification follows the
	/// release, so a waiter that has already tested the flag but not yet blocked cannot miss
	/// the wake-up. A lock-free store here would let it sleep until its next timeout.
	void PublishCompletion(std::shared_ptr<CompletionState> const& state, bool stopped) {
		{
			std::unique_lock lock(state->mutex);
			if (stopped) {
				state->stopped.store(true, std::memory_order_release);
			}
			state->complete.store(true, std::memory_order_release);
		}
		state->condition.notify_all();
	}

	void opengl::CommandSchedulerContext::ReapSignaled() {
		while (!m_pending.empty()) {
			PendingSync current;
			if (glClientWaitSync(m_pending.front().sync, 0u, 0u) == GL_TIMEOUT_EXPIRED) {
				return;
			}
			current = std::move(m_pending.front());
			m_pending.pop_front();
			PublishCompletion(current.state, false);
			glDeleteSync(current.sync);
		}
	}

	void opengl::CommandSchedulerContext::DrainPendingOnShutdown() {
		for (auto& pending_sync : m_pending) {
			// These fences were never observed as signaled, so the work is being abandoned
			// rather than finished. Reporting success would hand the receiver resources that
			// may still be in flight; cancellation is the accurate terminal state.
			PublishCompletion(pending_sync.state, true);
			glDeleteSync(pending_sync.sync);
		}
		m_pending.clear();
	}

	/// Replays one submission against the current GL context. GL is immediate mode,
	/// so "recording" is executing; the front-end plan is the command stream itself.
	struct Replayer {
		Submission const& submission;
		opengl::CommandSchedulerContext* scheduler;
		opengl::GLInstance const* instance;
		SchedulerContextHandles const& handles;

		Submission::PipelineSnapshot const* pipeline = nullptr;
		GLuint vao = 0u;
		GLuint framebuffer = 0u;
		IndexType index_type = IndexType::Uint16;
		/// @brief Logical buffer bindings survive pipeline/VAO switches within this submission.
		std::vector<BindVertexBuffer> vertex_bindings;
		std::optional<BindIndexBuffer> index_binding;
		/** @brief Context-invariant UBO/SSBO alignments queried lazily once per replay.
		 * @note Zero denotes an unqueried limit. This stack-local cache preserves
		 * validation for every binding without repeating driver queries per draw.
		 */
		std::array<GLint, 2u> buffer_alignments{};
		bool rendering = false;
		ClipSpace clip_space = ClipSpace::YUp;
		/// Color attachments of the active render pass, for MSAA resolve at EndRendering.
		std::vector<ColorAttachment> active_colors;

		struct ConstantState {
			opengl::Pipeline::ConstantRange const* range;
			GLuint buffer;
			std::vector<std::byte> data;
		};

		std::vector<ConstantState> constants;

		~Replayer() {
			std::vector<GLuint> buffers;
			buffers.reserve(constants.size());
			std::ranges::transform(
			    constants,
			    std::back_inserter(buffers),
			    [](auto const& constant) {
				    return constant.buffer;
			    }
			);
			if (!buffers.empty()) {
				glDeleteBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
			}
		}

		Submission::ResourceSnapshot const& ResourceAt(std::size_t index) const {
			return submission.resources.at(index);
		}

		Submission::ViewSnapshot const& ViewAt(std::size_t index) const {
			return submission.views.at(index);
		}

		void ApplyFrontFace() const {
			if (!pipeline || pipeline->compute) {
				return;
			}
			bool counter_clockwise =
			    pipeline->rasterization.front_face == FrontFace::CounterClockwise;
			// Clip control already compensates polygon area for GL_UPPER_LEFT.
			// An extra reversal here selects the opposite faces, including the
			// expanded outline shells instead of the model's textured surface.
			glFrontFace(counter_clockwise ? GL_CCW : GL_CW);
		}

		void ApplyClipSpace(ClipSpace value) {
			clip_space = value;
			if (clip_space == ClipSpace::YUp) {
				glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
			} else {
				glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
			}
			ApplyFrontFace();
		}

		void ApplyConstant(ConstantState const& constant) const {
			glBindBuffer(constant.range->target, constant.buffer);
			glBufferData(
			    constant.range->target,
			    static_cast<GLsizeiptr>(constant.data.size()),
			    constant.data.data(),
			    GL_DYNAMIC_DRAW
			);
			glBindBufferBase(constant.range->target, constant.range->unit, constant.buffer);
		}

		/// Binds the pipeline's program, rasterization and depth state, and ensures
		/// a VAO exists for its vertex layout.
		void BindPipelineState(Submission::PipelineSnapshot const& value) {
			/** @brief Reuse unchanged pipeline state within this replay only.
			 * @note Vertex/index commands apply their bindings immediately, and clear
			 * operations restore write masks. A different pipeline still replaces all
			 * raster, depth, stencil and vertex-layout state. EndRendering invalidates
			 * the replay's VAO, so a subsequent graphics pass must bind it again.
			 */
			if (pipeline == &value && (value.compute || vao != 0u)) {
				return;
			}
			glUseProgram(value.impl);
			pipeline = &value;
			// GL binding units are global state and two pipelines can assign the same unit to
			// different ranges, so a pipeline switch must re-establish the incoming
			// pipeline's constant ranges.
			std::ranges::for_each(constants, [&](auto const& constant) {
				if (std::ranges::find_if(value.constant_ranges, [&](auto const& range) {
					    return &range == constant.range;
				    }) != value.constant_ranges.end()) {
					ApplyConstant(constant);
				}
			});

			if (value.compute) {
				return;
			}

			// Rasterization state.
			if (value.rasterization.cull_mode == CullMode::None) {
				glDisable(GL_CULL_FACE);
			} else {
				glEnable(GL_CULL_FACE);
				glCullFace(value.rasterization.cull_mode == CullMode::Front ? GL_FRONT : GL_BACK);
			}
			ApplyFrontFace();

			// Polygon offset is context state, not program state. Replace it on every
			// graphics bind so an outline/shadow pipeline cannot bias later geometry.
			auto const& bias = value.rasterization.depth_bias;
			if (bias.constant != 0 || bias.slope_scale != 0.0f) {
				glEnable(GL_POLYGON_OFFSET_FILL);
				if (GLAD_GL_VERSION_4_6 || GLAD_GL_ARB_polygon_offset_clamp) {
					glPolygonOffsetClamp(
					    bias.slope_scale,
					    static_cast<GLfloat>(bias.constant),
					    bias.clamp
					);
				} else if (GLAD_GL_EXT_polygon_offset_clamp) {
					glPolygonOffsetClampEXT(
					    bias.slope_scale,
					    static_cast<GLfloat>(bias.constant),
					    bias.clamp
					);
				} else if (bias.clamp == 0.0f) {
					glPolygonOffset(bias.slope_scale, static_cast<GLfloat>(bias.constant));
				} else {
					throw std::runtime_error("OpenGL depth bias clamping is not supported");
				}
			} else {
				glDisable(GL_POLYGON_OFFSET_FILL);
			}

			// Depth state.
			if (value.depth_stencil && value.depth_stencil->depth_test_enabled) {
				glEnable(GL_DEPTH_TEST);
				glDepthFunc(NativeCompareOp(value.depth_stencil->depth_compare));
			} else {
				glDisable(GL_DEPTH_TEST);
			}
			glDepthMask(
			    value.depth_stencil ?
			        (value.depth_stencil->depth_write_enabled ? GL_TRUE : GL_FALSE) :
			        GL_FALSE
			);

			// Every graphics bind replaces both faces, including disabling a previous
			// pipeline's stencil test. The RHI uses a fixed stencil reference of zero.
			if (value.depth_stencil && value.depth_stencil->stencil_enabled) {
				glEnable(GL_STENCIL_TEST);
				auto const& state = *value.depth_stencil;
				auto apply_face = [&](GLenum face, StencilFaceState const& stencil) {
					auto operation = [](StencilOperation op) -> GLenum {
						switch (op) {
							case StencilOperation::Keep:
								return GL_KEEP;
							case StencilOperation::Zero:
								return GL_ZERO;
							case StencilOperation::Replace:
								return GL_REPLACE;
							case StencilOperation::Invert:
								return GL_INVERT;
							case StencilOperation::IncrementClamp:
								return GL_INCR;
							case StencilOperation::DecrementClamp:
								return GL_DECR;
							case StencilOperation::IncrementWrap:
								return GL_INCR_WRAP;
							case StencilOperation::DecrementWrap:
								return GL_DECR_WRAP;
						}
						return GL_KEEP;
					};
					glStencilFuncSeparate(
					    face,
					    NativeCompareOp(stencil.compare),
					    0,
					    state.stencil_read_mask
					);
					glStencilMaskSeparate(face, state.stencil_write_mask);
					glStencilOpSeparate(
					    face,
					    operation(stencil.fail_operation),
					    operation(stencil.depth_fail_operation),
					    operation(stencil.pass_operation)
					);
				};
				apply_face(GL_FRONT, state.stencil_front);
				apply_face(GL_BACK, state.stencil_back);
			} else {
				glDisable(GL_STENCIL_TEST);
			}

			// Blend state (fixed-function blending).
			if (value.blend) {
				glEnable(GL_BLEND);
				glBlendFuncSeparate(
				    NativeBlendFactor(value.blend->color.source_factor),
				    NativeBlendFactor(value.blend->color.destination_factor),
				    NativeBlendFactor(value.blend->alpha.source_factor),
				    NativeBlendFactor(value.blend->alpha.destination_factor)
				);
				glBlendEquationSeparate(
				    NativeBlendOperation(value.blend->color.operation),
				    NativeBlendOperation(value.blend->alpha.operation)
				);
			} else {
				glDisable(GL_BLEND);
			}
			glColorMask(
			    (value.write_mask & ColorWriteMask::Red) != ColorWriteMask::None ? GL_TRUE :
			                                                                       GL_FALSE,
			    (value.write_mask & ColorWriteMask::Green) != ColorWriteMask::None ? GL_TRUE :
			                                                                         GL_FALSE,
			    (value.write_mask & ColorWriteMask::Blue) != ColorWriteMask::None ? GL_TRUE :
			                                                                        GL_FALSE,
			    (value.write_mask & ColorWriteMask::Alpha) != ColorWriteMask::None ? GL_TRUE :
			                                                                         GL_FALSE
			);

			/** @brief Compare the full layout so program reuse cannot select stale attributes.
			 * @note Buffer handles/offsets are command state, not part of the layout key.
			 */
			auto found =
			    std::ranges::find_if(scheduler->m_vertex_arrays, [&value](auto const& entry) {
				    return std::ranges::equal(
				               entry.buffers,
				               value.vertex_buffers,
				               [](auto const& left, auto const& right) {
					               return left.slot == right.slot && left.stride == right.stride &&
					                   left.input_rate == right.input_rate;
				               }
				           ) &&
				        std::ranges::equal(
				               entry.attributes,
				               value.vertex_attributes,
				               [](auto const& left, auto const& right) {
					               return left.location == right.location &&
					                   left.slot == right.slot && left.offset == right.offset &&
					                   left.format == right.format;
				               }
				        );
			    });
			if (found == scheduler->m_vertex_arrays.end()) {
				/** @brief Bound idle VAO retention by current graph demand and host pressure. */
				auto limit = (std::max)(std::size_t{1u},
				                        fyuu_rhi::details::WorkingSetRetentionLimit(
				                            submission.pipelines.size()
				                        ));
				while (scheduler->m_vertex_arrays.size() >= limit) {
					auto retired = scheduler->m_vertex_arrays.front().impl;
					glDeleteVertexArrays(1u, &retired);
					scheduler->m_vertex_arrays.erase(scheduler->m_vertex_arrays.begin());
				}
				GLuint created = 0u;
				glCreateVertexArrays(1u, &created);
				try {
					for (auto const& attribute : value.vertex_attributes) {
						GLint size = 0;
						GLenum type = 0u;
						AttributeClass attribute_class = AttributeClass::Float;
						AttributeFormat(attribute.format, size, type, attribute_class);
						glEnableVertexArrayAttrib(created, attribute.location);
						if (attribute_class == AttributeClass::Integer) {
							glVertexArrayAttribIFormat(
							    created,
							    attribute.location,
							    size,
							    type,
							    static_cast<GLuint>(attribute.offset)
							);
						} else {
							glVertexArrayAttribFormat(
							    created,
							    attribute.location,
							    size,
							    type,
							    attribute_class == AttributeClass::Normalized ? GL_TRUE : GL_FALSE,
							    static_cast<GLuint>(attribute.offset)
							);
						}
						glVertexArrayAttribBinding(created, attribute.location, attribute.slot);
					}
					for (auto const& buffer : value.vertex_buffers) {
						glVertexArrayBindingDivisor(
						    created,
						    buffer.slot,
						    buffer.input_rate == VertexInputRate::Instance ? 1u : 0u
						);
					}
					scheduler->m_vertex_arrays.push_back(
					    {std::vector<pipeline::VertexBufferLayout>(
					         value.vertex_buffers.begin(),
					         value.vertex_buffers.end()
					     ),
						 std::vector<pipeline::VertexAttribute>(
					         value.vertex_attributes.begin(),
					         value.vertex_attributes.end()
					     ),
						 created}
					);
				} catch (...) {
					glDeleteVertexArrays(1u, &created);
					throw;
				}
				found = std::prev(scheduler->m_vertex_arrays.end());
			}
			vao = found->impl;
			glBindVertexArray(vao);
			/// @brief A cached VAO may contain another draw's buffers; replace every active binding.
			for (auto const& layout : value.vertex_buffers) {
				auto binding =
				    std::ranges::find(vertex_bindings, layout.slot, &BindVertexBuffer::slot);
				if (binding == vertex_bindings.end()) {
					glVertexArrayVertexBuffer(vao, layout.slot, 0u, 0, 0);
				} else {
					ApplyVertexBinding(*binding);
				}
			}
			glVertexArrayElementBuffer(
			    vao,
			    index_binding ? ResourceAt(index_binding->resource).impl : 0u
			);
		}

		/// Attaches a texture view to the current framebuffer. Layered targets use
		/// glFramebufferTexture (all layers); 2D targets use glFramebufferTexture2D.
		void Attach(Submission::ViewSnapshot const& view, GLenum attachment_point) {
			if (view.target == GL_TEXTURE_2D || view.target == GL_TEXTURE_2D_MULTISAMPLE ||
			    view.target == GL_TEXTURE_RECTANGLE) {
				glFramebufferTexture2D(GL_FRAMEBUFFER, attachment_point, view.target, view.impl, 0);
			} else {
				glFramebufferTexture(GL_FRAMEBUFFER, attachment_point, view.impl, 0);
			}
		}

		void operator()(BeginRendering const& value) {
			/// @brief Resolve texture defaults before native attachment load operations are selected.
			if (UsesDefaultClear(value)) {
				auto resolved = value;
				ResolveAttachmentClears(
				    resolved,
				    [this](std::size_t index) -> fyuu_rhi::TextureClearValue const& {
					    return ResourceAt(index).default_clear_value;
				    }
				);
				(*this)(resolved);
				return;
			}
			if (rendering) {
				throw std::logic_error("OpenGL BeginRendering cannot be nested");
			}
			ApplyClipSpace(ClipSpace::YUp);
			/** @brief Match native sRGB attachment semantics for clears, blending and draws.
			 * OpenGL applies conversion per attachment only when its encoding is sRGB;
			 * linear and integer attachments remain unchanged, including mixed MRTs.
			 */
			glEnable(GL_FRAMEBUFFER_SRGB);
			if (!value.colors.empty() || value.depth_stencil) {
				glGenFramebuffers(1u, &framebuffer);
				glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
				std::vector<GLenum> draw_buffers;
				draw_buffers.reserve(value.colors.size());
				for (std::size_t index = 0u; index < value.colors.size(); ++index) {
					auto const& attachment = value.colors[index];
					Attach(
					    ViewAt(attachment.view),
					    GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(index)
					);
					draw_buffers.emplace_back(GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(index));
				}
				if (!draw_buffers.empty()) {
					glDrawBuffers(static_cast<GLsizei>(draw_buffers.size()), draw_buffers.data());
				} else {
					// Depth-only rendering: no color writes.
					GLenum none = GL_NONE;
					glDrawBuffers(1u, &none);
				}
			} else {
				glBindFramebuffer(GL_FRAMEBUFFER, 0u);
				framebuffer = 0u;
			}
			if (value.depth_stencil) {
				auto const& view = ViewAt(value.depth_stencil->view);
				// A combined depth-stencil image attaches to the combined point;
				// depth-only formats attach to the depth point.
				auto point =
				    HasStencil(view.format) ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
				Attach(view, point);
			}

			glViewport(
			    value.area.x,
			    value.area.y,
			    static_cast<GLsizei>(value.area.width),
			    static_cast<GLsizei>(value.area.height)
			);
			glScissor(
			    value.area.x,
			    value.area.y,
			    static_cast<GLsizei>(value.area.width),
			    static_cast<GLsizei>(value.area.height)
			);
			// Unlike D3D12/Vulkan, scissor testing is opt-in; clears and draws rely on it.
			glEnable(GL_SCISSOR_TEST);

			// Discard precedes clear: glInvalidateFramebuffer drops the whole buffer,
			// so clearing first would let a discard wipe a fresh clear (D3D12 lesson).
			if (value.colors.empty() == false || value.depth_stencil) {
				std::vector<GLenum> attachments;
				for (std::size_t index = 0u; index < value.colors.size(); ++index) {
					if (value.colors[index].load == LoadOperation::Discard) {
						attachments.emplace_back(GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(index));
					}
				}
				if (value.depth_stencil &&
				    (value.depth_stencil->depth_load == LoadOperation::Discard ||
				     value.depth_stencil->stencil_load == LoadOperation::Discard)) {
					attachments.emplace_back(GL_DEPTH_STENCIL_ATTACHMENT);
				}
				if (!attachments.empty()) {
					glInvalidateFramebuffer(
					    GL_FRAMEBUFFER,
					    static_cast<GLsizei>(attachments.size()),
					    attachments.data()
					);
				}
			}
			// Attachment load operations must ignore the previous draw's write masks.
			// Restore them afterwards so a pipeline retained across passes is unchanged.
			GLboolean color_mask[4];
			GLboolean depth_mask;
			GLint stencil_front_mask;
			GLint stencil_back_mask;
			glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);
			glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
			glGetIntegerv(GL_STENCIL_WRITEMASK, &stencil_front_mask);
			glGetIntegerv(GL_STENCIL_BACK_WRITEMASK, &stencil_back_mask);
			glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			glDepthMask(GL_TRUE);
			glStencilMask(~GLuint{0});
			// Per-attachment clears via glClearBuffer* (respects the scissor set above).
			for (std::size_t index = 0u; index < value.colors.size(); ++index) {
				auto const& attachment = value.colors[index];
				if (attachment.load == LoadOperation::Clear) {
					GLfloat rgba[4] = {
					    attachment.clear.red,
					    attachment.clear.green,
					    attachment.clear.blue,
					    attachment.clear.alpha
					};
					glClearBufferfv(GL_COLOR, static_cast<GLint>(index), rgba);
				}
			}
			if (value.depth_stencil) {
				auto const& attachment = *value.depth_stencil;
				bool depth_clear = attachment.depth_load == LoadOperation::Clear;
				bool stencil_clear = attachment.stencil_load == LoadOperation::Clear;
				if (depth_clear && stencil_clear) {
					glClearBufferfi(
					    GL_DEPTH_STENCIL,
					    0,
					    attachment.clear_depth,
					    static_cast<GLint>(attachment.clear_stencil)
					);
				} else if (depth_clear) {
					glClearBufferfv(GL_DEPTH, 0, &attachment.clear_depth);
				} else if (stencil_clear) {
					glClearBufferiv(
					    GL_STENCIL,
					    0,
					    reinterpret_cast<GLint const*>(&attachment.clear_stencil)
					);
				}
			}
			glColorMask(color_mask[0], color_mask[1], color_mask[2], color_mask[3]);
			glDepthMask(depth_mask);
			glStencilMaskSeparate(GL_FRONT, static_cast<GLuint>(stencil_front_mask));
			glStencilMaskSeparate(GL_BACK, static_cast<GLuint>(stencil_back_mask));
			rendering = true;
			active_colors = value.colors;
		}

		void operator()(EndRendering const&) {
			if (!rendering) {
				throw std::logic_error("OpenGL EndRendering without BeginRendering");
			}
			rendering = false;
			// Resolve MSAA color attachments before tearing down the render FBO.
			for (std::size_t index = 0u; index < active_colors.size(); ++index) {
				auto const& attachment = active_colors[index];
				if (!attachment.resolve_resource || !attachment.resolve_view) {
					continue;
				}
				auto const& source = ResourceAt(attachment.resource);
				auto const& resolve_view = ViewAt(*attachment.resolve_view);
				GLuint resolve_framebuffer = 0u;
				glGenFramebuffers(1u, &resolve_framebuffer);
				glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
				glReadBuffer(GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(index));
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_framebuffer);
				glFramebufferTexture2D(
				    GL_DRAW_FRAMEBUFFER,
				    GL_COLOR_ATTACHMENT0,
				    resolve_view.target,
				    resolve_view.impl,
				    0
				);
				// glBlitFramebuffer is one of the few fragment operations that is
				// still affected by the scissor test, so a resolve must not inherit
				// the render pass's scissor rectangle.
				glDisable(GL_SCISSOR_TEST);
				glBlitFramebuffer(
				    0,
				    0,
				    static_cast<GLint>(source.width),
				    static_cast<GLint>(source.height),
				    0,
				    0,
				    static_cast<GLint>(source.width),
				    static_cast<GLint>(source.height),
				    GL_COLOR_BUFFER_BIT,
				    GL_NEAREST
				);
				glDeleteFramebuffers(1u, &resolve_framebuffer);
			}
			active_colors.clear();
			glBindFramebuffer(GL_FRAMEBUFFER, 0u);
			if (framebuffer != 0u) {
				glDeleteFramebuffers(1u, &framebuffer);
				framebuffer = 0u;
			}
			vao = 0u;
		}

		void operator()(BindPipeline const& value) {
			BindPipelineState(submission.pipelines.at(value.pipeline));
		}

		void operator()(BindResourceGroup const& value) {
			if (!pipeline) {
				throw std::logic_error("OpenGL resource group requires a bound pipeline");
			}
			// Contract: the generated GLSL and this scheduler both resolve a logical
			// (space, slot) through the pipeline's binding-unit table, so
			// `layout(binding = unit)` and the uniform/texture/image/sampler indices
			// below are the same number. GL numbers all of those in one namespace, so
			// the unit is unique across kinds and spaces, not per kind.
			auto const& group = submission.groups.at(value.group);
			if (group.space != value.space) {
				throw std::invalid_argument("OpenGL resource group space mismatch");
			}
			auto dynamic_count = std::ranges::count_if(group.bindings, [](auto const& binding) {
				return binding.dynamic_buffer;
			});
			if (!value.additional_buffer_offsets.empty() &&
			    value.additional_buffer_offsets.size() != static_cast<std::size_t>(dynamic_count)) {
				throw std::invalid_argument(
				    "OpenGL dynamic-offset count does not match the resource group"
				);
			}
			std::size_t dynamic_index = 0u;
			for (auto const& binding : group.bindings) {
				GLenum unit = BindingUnitOf(pipeline->binding_units, group.space, binding.slot) +
				    binding.array_element;
				if (binding.buffer != 0u) {
					auto target = GL_UNIFORM_BUFFER;
					for (auto const& metadata : pipeline->bindings) {
						if (metadata.space == group.space && metadata.slot == binding.slot) {
							target = BufferTarget(metadata.flags);
							break;
						}
					}
					auto dynamic_offset = value.additional_buffer_offsets.empty() ?
					    0u :
					    value.additional_buffer_offsets[dynamic_index];
					++dynamic_index;
					if (dynamic_offset > binding.buffer_capacity - binding.buffer_offset ||
					    binding.buffer_size >
					        binding.buffer_capacity - binding.buffer_offset - dynamic_offset) {
						throw std::out_of_range(
						    "OpenGL dynamic buffer offset exceeds the bound buffer"
						);
					}
					auto alignment_index = target == GL_UNIFORM_BUFFER ? 0u : 1u;
					if (buffer_alignments[alignment_index] == 0) {
						glGetIntegerv(
						    target == GL_UNIFORM_BUFFER ? GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT :
						                                  GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT,
						    &buffer_alignments[alignment_index]
						);
					}
					auto final_offset = binding.buffer_offset + dynamic_offset;
					if (final_offset %
					        static_cast<std::size_t>(buffer_alignments[alignment_index]) !=
					    0u) {
						throw std::invalid_argument(
						    "OpenGL dynamic buffer offset does not satisfy alignment"
						);
					}
					glBindBufferRange(
					    target,
					    unit,
					    binding.buffer,
					    static_cast<GLintptr>(final_offset),
					    static_cast<GLsizeiptr>(binding.buffer_size)
					);
					continue;
				}
				if (binding.view == 0u) {
					if (binding.sampler != 0u) {
						glBindSampler(unit, binding.sampler);
					}
					continue;
				}
				// Distinguish a storage image from a sampled texture through the
				// pipeline's reflected binding flags for this space and slot.
				bool storage = false;
				for (auto const& metadata : pipeline->bindings) {
					if (metadata.space == group.space && metadata.slot == binding.slot) {
						storage = metadata.flags.Contains(ResourceFlagBits::StorageBinding);
						break;
					}
				}
				if (storage) {
					glBindImageTexture(
					    unit,
					    binding.view,
					    0,
					    GL_TRUE,
					    0,
					    GL_READ_WRITE,
					    binding.view_format
					);
				} else {
					glActiveTexture(GL_TEXTURE0 + unit);
					glBindTexture(binding.view_target, binding.view);
					/** @brief Dummy combinations use isolated units with no inherited sampler state. */
					for (auto const& extra : pipeline->binding_units) {
						if (extra.samplerless && extra.space == group.space && extra.slot == binding.slot) {
							auto const fetch_unit = extra.unit + binding.array_element;
							glActiveTexture(GL_TEXTURE0 + fetch_unit);
							glBindTexture(binding.view_target, binding.view);
							glBindSampler(fetch_unit, 0u);
						}
					}
				}
				if (binding.sampler != 0u) {
					glBindSampler(unit, binding.sampler);
				}
			}
		}

		void operator()(SetPipelineConstants const& value) {
			if (!pipeline) {
				throw std::logic_error("OpenGL pipeline constants require a bound pipeline");
			}
			// Resolved against the pipeline bound earlier in this command list, not the one
			// bound at draw time: SetPipelineConstants must follow its BindPipeline.
			auto range =
			    std::ranges::find_if(pipeline->constant_ranges, [&](auto const& candidate) {
				    return candidate.abi_slot == value.slot && candidate.abi_space == value.space;
			    });
			if (range == pipeline->constant_ranges.end()) {
				throw std::invalid_argument(
				    "OpenGL pipeline has no matching pipeline-constant range"
				);
			}
			if (value.offset > range->size || value.data.size() > range->size - value.offset) {
				throw std::out_of_range(
				    "OpenGL pipeline-constant write exceeds its reflected range"
				);
			}
			auto state = std::ranges::find_if(constants, [range](auto const& candidate) {
				return candidate.range == &*range;
			});
			if (state == constants.end()) {
				GLuint buffer = 0u;
				glGenBuffers(1u, &buffer);
				state = constants.emplace(
				    constants.end(),
				    ConstantState{&*range, buffer, std::vector<std::byte>(range->size)}
				);
			}
			std::ranges::copy(value.data, state->data.begin() + value.offset);
			ApplyConstant(*state);
		}

		/// @brief Apply an already validated logical binding to the currently selected VAO.
		void ApplyVertexBinding(BindVertexBuffer const& value) const {
			auto const& resource = ResourceAt(value.resource);
			glVertexArrayVertexBuffer(
			    vao,
			    value.slot,
			    resource.impl,
			    static_cast<GLintptr>(value.offset),
			    static_cast<GLsizei>(value.stride)
			);
		}

		void operator()(BindVertexBuffer const& value) {
			if (!pipeline || vao == 0u) {
				throw std::logic_error("OpenGL vertex buffer requires a bound graphics pipeline");
			}
			auto binding = std::ranges::find(vertex_bindings, value.slot, &BindVertexBuffer::slot);
			if (binding == vertex_bindings.end()) {
				vertex_bindings.push_back(value);
			} else {
				*binding = value;
			}
			ApplyVertexBinding(value);
		}

		void operator()(BindIndexBuffer const& value) {
			if (!pipeline || vao == 0u) {
				throw std::logic_error("OpenGL index buffer requires a bound graphics pipeline");
			}
			auto const& resource = ResourceAt(value.resource);
			glVertexArrayElementBuffer(vao, resource.impl);
			index_binding = value;
			index_type = value.type;
		}

		void operator()(Viewport const& value) {
			ApplyClipSpace(value.clip_space);
			glViewport(
			    static_cast<GLint>(value.x),
			    static_cast<GLint>(value.y),
			    static_cast<GLsizei>(value.width),
			    static_cast<GLsizei>(value.height)
			);
			glDepthRange(value.minimum_depth, value.maximum_depth);
		}

		void operator()(Scissor const& value) {
			glScissor(
			    value.x,
			    value.y,
			    static_cast<GLsizei>(value.width),
			    static_cast<GLsizei>(value.height)
			);
			glEnable(GL_SCISSOR_TEST);
		}

		void operator()(Draw const& value) {
			if (!pipeline) {
				throw std::logic_error("OpenGL draw requires a bound pipeline");
			}
			if (pipeline->mesh_limits.total) {
				throw std::invalid_argument("A mesh pipeline requires DrawMeshTasks");
			}
			glDrawArrays(
			    PrimitiveMode(pipeline->primitive.topology),
			    static_cast<GLint>(value.first_vertex),
			    static_cast<GLsizei>(value.vertex_count)
			);
		}

		void operator()(DrawIndexed const& value) {
			if (!pipeline) {
				throw std::logic_error("OpenGL indexed draw requires a bound pipeline");
			}
			if (pipeline->mesh_limits.total) {
				throw std::invalid_argument("A mesh pipeline requires DrawMeshTasks");
			}
			if (!index_binding) {
				throw std::logic_error("OpenGL indexed draw requires a bound index buffer");
			}
			/// @brief Preserve the bound byte offset as well as first_index across VAO switches.
			auto native_index_type =
			    index_type == IndexType::Uint16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
			auto native_index_size = index_type == IndexType::Uint16 ? 2u : 4u;
			auto index_offset = index_binding->offset +
			    static_cast<std::size_t>(value.first_index) * native_index_size;
			glDrawElementsInstancedBaseVertexBaseInstance(
			    PrimitiveMode(pipeline->primitive.topology),
			    static_cast<GLsizei>(value.index_count),
			    native_index_type,
			    reinterpret_cast<void const*>(static_cast<std::uintptr_t>(index_offset)),
			    static_cast<GLsizei>(value.instance_count),
			    static_cast<GLint>(value.vertex_offset),
			    static_cast<GLuint>(value.first_instance)
			);
		}

		void operator()(DrawMeshTasks const& value) {
			if (!pipeline || !pipeline->mesh_limits.total) {
				throw std::invalid_argument("DrawMeshTasks requires a bound OpenGL mesh pipeline");
			}
			auto const& limits = pipeline->mesh_limits;
			auto const xy = std::uint64_t{value.group_count_x} * value.group_count_y;
			if (value.group_count_x > limits.group_count[0] ||
			    value.group_count_y > limits.group_count[1] ||
			    value.group_count_z > limits.group_count[2] ||
			    (value.group_count_z != 0u && xy > limits.total / value.group_count_z)) {
				throw std::out_of_range("DrawMeshTasks exceeds the OpenGL workgroup limits");
			}
			if (!GLAD_GL_EXT_mesh_shader || !glDrawMeshTasksEXT) {
				throw std::runtime_error(
				    "DrawMeshTasks requires GL_EXT_mesh_shader on the current OpenGL context"
				);
			}
			glDrawMeshTasksEXT(value.group_count_x, value.group_count_y, value.group_count_z);
		}

		void operator()(BuildAccelerationStructure const&) {
			throw std::runtime_error("Acceleration structures are unsupported by this backend");
		}

		void operator()(TraceRays const&) {
			throw std::runtime_error("TraceRays is unsupported by this backend");
		}

		void operator()(Dispatch const& value) {
			glDispatchCompute(value.group_count_x, value.group_count_y, value.group_count_z);
		}

		void operator()(CopyBuffer const& value) {
			auto const& source = ResourceAt(value.source);
			auto const& destination = ResourceAt(value.destination);
			// glCopyNamedBufferSubData (GL 4.5 DSA) takes object names directly;
			// glCopyBufferSubData instead takes buffer targets, not names.
			glCopyNamedBufferSubData(
			    source.impl,
			    destination.impl,
			    static_cast<GLintptr>(value.source_offset),
			    static_cast<GLintptr>(value.destination_offset),
			    static_cast<GLsizeiptr>(value.size)
			);
		}
		void operator()(WriteBuffer const& value) {
			auto const& resource = ResourceAt(value.resource);
			if (resource.type != Submission::ResourceSnapshot::Type::Buffer) {
				throw std::invalid_argument("OpenGL write requires a buffer resource");
			}
			if (value.offset > resource.size || value.data.size() > resource.size - value.offset) {
				throw std::out_of_range("OpenGL write exceeds the buffer size");
			}
			// Cross-check the actual allocation: the snapshot size must match the
			// real GL buffer, otherwise glNamedBufferSubData overflows.
			GLint64 actual_size = 0;
			glGetNamedBufferParameteri64v(resource.impl, GL_BUFFER_SIZE, &actual_size);
			if (value.offset + value.data.size() > static_cast<std::size_t>(actual_size)) {
				throw std::runtime_error(
				    std::format(
				        "OpenGL write of {} bytes at offset {} exceeds actual buffer size {} "
						"(reported {})",
				        value.data.size(),
				        value.offset,
				        actual_size,
				        resource.size
				    )
				);
			}
			glNamedBufferSubData(
			    resource.impl,
			    static_cast<GLintptr>(value.offset),
			    static_cast<GLsizeiptr>(value.data.size()),
			    value.data.data()
			);
		}

		void operator()(CopyBufferToTexture const& value) {
			auto const& source = ResourceAt(value.source);
			auto const& destination = ResourceAt(value.destination);
			auto const& region = value.destination_region;
			bool is_3d = destination.target == GL_TEXTURE_3D;
			auto z_offset = static_cast<GLint>(is_3d ? region.offset_z : region.base_array_layer);
			auto depth = static_cast<GLsizei>(is_3d ? region.depth : region.array_layer_count);

			GLsizei block_bytes = CompressedBlockBytes(destination.format);
			// glTextureSubImage3D / glCompressedTexSubImage3D are only valid for 3D,
			// 2D-array and cube textures; a plain 2D texture must use the 2D variant.
			bool is_2d = destination.target == GL_TEXTURE_2D;
			if (block_bytes != 0) {
				// Compressed path: 4x4 blocks, tightly packed source required.
				GLsizei blocks_wide = static_cast<GLsizei>((region.width + 3u) / 4u);
				GLsizei blocks_high = static_cast<GLsizei>((region.height + 3u) / 4u);
				auto tight_pitch = static_cast<std::size_t>(blocks_wide) * block_bytes;
				if (value.source_layout.bytes_per_row != 0u &&
				    value.source_layout.bytes_per_row != tight_pitch) {
					throw std::invalid_argument(
					    "OpenGL compressed upload requires a tightly packed source"
					);
				}
				auto image_size = static_cast<GLsizei>(
				    tight_pitch * blocks_high * static_cast<std::size_t>(depth)
				);
				auto source_offset = reinterpret_cast<void const*>(
				    static_cast<std::uintptr_t>(value.source_layout.offset)
				);
				glBindBuffer(GL_PIXEL_UNPACK_BUFFER, source.impl);
				if (is_2d) {
					glCompressedTextureSubImage2D(
					    destination.impl,
					    static_cast<GLint>(region.mip_level),
					    static_cast<GLint>(region.offset_x),
					    static_cast<GLint>(region.offset_y),
					    static_cast<GLsizei>(region.width),
					    static_cast<GLsizei>(region.height),
					    destination.format,
					    image_size,
					    source_offset
					);
				} else {
					glCompressedTextureSubImage3D(
					    destination.impl,
					    static_cast<GLint>(region.mip_level),
					    static_cast<GLint>(region.offset_x),
					    static_cast<GLint>(region.offset_y),
					    z_offset,
					    static_cast<GLsizei>(region.width),
					    static_cast<GLsizei>(region.height),
					    depth,
					    destination.format,
					    image_size,
					    source_offset
					);
				}
				glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0u);
				return;
			}

			GLenum format;
			GLenum type;
			if (!ExternalFormat(destination.format, format, type)) {
				throw std::invalid_argument(
				    "OpenGL buffer-to-texture copy: unsupported texture format"
				);
			}
			GLsizei texel = TexelBytes(destination.format);
			if (texel == 0 ||
			    value.source_layout.bytes_per_row % static_cast<std::size_t>(texel) != 0u) {
				throw std::invalid_argument(
				    "OpenGL buffer-to-texture copy: row pitch is not texel aligned"
				);
			}
			// Pixel-transfer copies respect the source row pitch via UNPACK state.
			glBindBuffer(GL_PIXEL_UNPACK_BUFFER, source.impl);
			if (value.source_layout.bytes_per_row != 0u) {
				glPixelStorei(
				    GL_UNPACK_ROW_LENGTH,
				    static_cast<GLint>(value.source_layout.bytes_per_row / texel)
				);
			}
			if (value.source_layout.rows_per_image != 0u) {
				glPixelStorei(
				    GL_UNPACK_IMAGE_HEIGHT,
				    static_cast<GLint>(value.source_layout.rows_per_image)
				);
			}
			auto source_offset = reinterpret_cast<void const*>(
			    static_cast<std::uintptr_t>(value.source_layout.offset)
			);
			if (is_2d) {
				glTextureSubImage2D(
				    destination.impl,
				    static_cast<GLint>(region.mip_level),
				    static_cast<GLint>(region.offset_x),
				    static_cast<GLint>(region.offset_y),
				    static_cast<GLsizei>(region.width),
				    static_cast<GLsizei>(region.height),
				    format,
				    type,
				    source_offset
				);
			} else {
				glTextureSubImage3D(
				    destination.impl,
				    static_cast<GLint>(region.mip_level),
				    static_cast<GLint>(region.offset_x),
				    static_cast<GLint>(region.offset_y),
				    z_offset,
				    static_cast<GLsizei>(region.width),
				    static_cast<GLsizei>(region.height),
				    depth,
				    format,
				    type,
				    source_offset
				);
			}
			glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
			glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, 0);
			glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0u);
		}

		void operator()(CopyTextureToBuffer const& value) {
			auto const& source = ResourceAt(value.source);
			auto const& destination = ResourceAt(value.destination);
			auto const& region = value.source_region;
			bool is_3d = source.target == GL_TEXTURE_3D;
			auto z_offset = static_cast<GLint>(is_3d ? region.offset_z : region.base_array_layer);
			auto depth = static_cast<GLsizei>(is_3d ? region.depth : region.array_layer_count);

			GLsizei block_bytes = CompressedBlockBytes(source.format);
			if (block_bytes != 0) {
				// Compressed readback: tightly packed destination required.
				GLsizei blocks_wide = static_cast<GLsizei>((region.width + 3u) / 4u);
				auto tight_pitch = static_cast<std::size_t>(blocks_wide) * block_bytes;
				if (value.destination_layout.bytes_per_row != 0u &&
				    value.destination_layout.bytes_per_row != tight_pitch) {
					throw std::invalid_argument(
					    "OpenGL compressed readback requires a tightly packed destination"
					);
				}
				glBindBuffer(GL_PIXEL_PACK_BUFFER, destination.impl);
				glGetCompressedTextureSubImage(
				    source.impl,
				    static_cast<GLint>(region.mip_level),
				    static_cast<GLint>(region.offset_x),
				    static_cast<GLint>(region.offset_y),
				    z_offset,
				    static_cast<GLsizei>(region.width),
				    static_cast<GLsizei>(region.height),
				    depth,
				    static_cast<GLsizei>(destination.size - value.destination_layout.offset),
				    reinterpret_cast<void*>(
				        static_cast<std::uintptr_t>(value.destination_layout.offset)
				    )
				);
				glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
				return;
			}

			GLenum format;
			GLenum type;
			if (!ExternalFormat(source.format, format, type)) {
				throw std::invalid_argument(
				    "OpenGL texture-to-buffer copy: unsupported texture format"
				);
			}
			GLsizei texel = TexelBytes(source.format);
			if (texel == 0 ||
			    value.destination_layout.bytes_per_row % static_cast<std::size_t>(texel) != 0u) {
				throw std::invalid_argument(
				    "OpenGL texture-to-buffer copy: row pitch is not texel aligned"
				);
			}
			glBindBuffer(GL_PIXEL_PACK_BUFFER, destination.impl);
			if (value.destination_layout.bytes_per_row != 0u) {
				glPixelStorei(
				    GL_PACK_ROW_LENGTH,
				    static_cast<GLint>(value.destination_layout.bytes_per_row / texel)
				);
			}
			if (value.destination_layout.rows_per_image != 0u) {
				glPixelStorei(
				    GL_PACK_IMAGE_HEIGHT,
				    static_cast<GLint>(value.destination_layout.rows_per_image)
				);
			}
			glGetTextureSubImage(
			    source.impl,
			    static_cast<GLint>(region.mip_level),
			    static_cast<GLint>(region.offset_x),
			    static_cast<GLint>(region.offset_y),
			    static_cast<GLint>(is_3d ? region.offset_z : region.base_array_layer),
			    static_cast<GLsizei>(region.width),
			    static_cast<GLsizei>(region.height),
			    static_cast<GLsizei>(is_3d ? region.depth : region.array_layer_count),
			    format,
			    type,
			    static_cast<GLsizei>(destination.size - value.destination_layout.offset),
			    reinterpret_cast<void*>(
			        static_cast<std::uintptr_t>(value.destination_layout.offset)
			    )
			);
			glPixelStorei(GL_PACK_ROW_LENGTH, 0);
			glPixelStorei(GL_PACK_IMAGE_HEIGHT, 0);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
		}

		void operator()(CopyTexture const& value) {
			auto const& source = ResourceAt(value.source);
			auto const& destination = ResourceAt(value.destination);
			auto const& source_region = value.source_region;
			bool source_3d = source.target == GL_TEXTURE_3D;
			bool dest_3d = destination.target == GL_TEXTURE_3D;
			glCopyImageSubData(
			    source.impl,
			    source.target,
			    static_cast<GLint>(source_region.mip_level),
			    static_cast<GLint>(source_region.offset_x),
			    static_cast<GLint>(source_region.offset_y),
			    static_cast<GLint>(
			        source_3d ? source_region.offset_z : source_region.base_array_layer
			    ),
			    destination.impl,
			    destination.target,
			    static_cast<GLint>(value.destination_region.mip_level),
			    static_cast<GLint>(value.destination_region.offset_x),
			    static_cast<GLint>(value.destination_region.offset_y),
			    static_cast<GLint>(
			        dest_3d ? value.destination_region.offset_z :
			                  value.destination_region.base_array_layer
			    ),
			    static_cast<GLsizei>(source_region.width),
			    static_cast<GLsizei>(source_region.height),
			    static_cast<GLsizei>(
			        source_3d ? source_region.depth : source_region.array_layer_count
			    )
			);
		}

		void operator()(Present const& value) {
			auto const& source = ResourceAt(value.source);
			if (value.target >= submission.presentation_targets.size()) {
				throw std::invalid_argument("OpenGL present target index is out of range");
			}
			auto& target = AcquirePresentTarget(
			    scheduler, submission.presentation_targets[value.target], value.fullscreen_resolution
			);
#if defined(__linux__) && !defined(__ANDROID__)
			boost::scope::scope_fail DropFailedDrmTarget{[&] {
				if (std::holds_alternative<DrmPlatformHandle>(target.handle)) {
					scheduler->m_present_targets.pop_back();
				}
			}};
#endif
			// Present on the target window's own drawable, then restore the render
			// context. FBOs/textures stay valid across drawables of one context.
			// The guard restores the render drawable even if blit/swap throws.
			MakeCurrentTarget(scheduler, target, handles);
			ContextRestore restore{scheduler, handles};
			auto [width, height] = TargetFramebufferSize(instance, target);
			if (value.fullscreen_resolution &&
			    *value.fullscreen_resolution != FullScreenResolution{
			        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}) {
				throw std::invalid_argument("The requested EGL fullscreen resolution must match the active DRM mode");
			}
			// One read framebuffer is reused for the lifetime of the context instead of a
			// create/destroy pair per present. The GL thread is the only thread that touches it.
			if (scheduler->m_present_read_framebuffer == 0u) {
				glGenFramebuffers(1u, &scheduler->m_present_read_framebuffer);
			}
			glBindFramebuffer(GL_READ_FRAMEBUFFER, scheduler->m_present_read_framebuffer);
			glFramebufferTexture2D(
			    GL_READ_FRAMEBUFFER,
			    GL_COLOR_ATTACHMENT0,
			    source.target,
			    source.impl,
			    0
			);
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);
			glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
			// The scissor test clips the destination of glBlitFramebuffer. The
			// render pass left scissor testing enabled with the render target's
			// rectangle (or an ImGui clip rect) as the last value, so presenting
			// through it would leave the rest of the window showing stale back
			// buffer content - flashing and broken output on resize. Disable it
			// so the full window is refreshed.
			glDisable(GL_SCISSOR_TEST);
			/** @brief Filter sRGB sources in linear space only when the drawable can re-encode them.
			 * @note Other format pairs preserve stored color values, matching native presentation copies.
			 */
			GLint source_encoding = GL_LINEAR;
			GLint target_encoding = GL_LINEAR;
			glGetFramebufferAttachmentParameteriv(
			    GL_READ_FRAMEBUFFER,
			    GL_COLOR_ATTACHMENT0,
			    GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING,
			    &source_encoding
			);
			glGetFramebufferAttachmentParameteriv(
			    GL_DRAW_FRAMEBUFFER,
			    GL_BACK_LEFT,
			    GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING,
			    &target_encoding
			);
			if (source_encoding == GL_SRGB && target_encoding == GL_SRGB) {
				glEnable(GL_FRAMEBUFFER_SRGB);
			} else {
				glDisable(GL_FRAMEBUFFER_SRGB);
			}
			glBlitFramebuffer(
			    0,
			    0,
			    static_cast<GLint>(source.width),
			    static_cast<GLint>(source.height),
			    0,
			    height,
			    width,
			    0,
			    GL_COLOR_BUFFER_BIT,
			    GL_LINEAR
			);
			glBindFramebuffer(GL_FRAMEBUFFER, 0u);
			SetSwapInterval(instance, target, value.vertical_sync);
			// Wait for the blit before presenting: the blit runs on this window context and
			// SwapBuffers presents whatever is in the back buffer, so swapping an incomplete
			// blit would flash partial frames. GL also does not order commands across contexts
			// in a share group, so this stall both fixes the present and keeps the next frame's
			// clear from racing the texture read.
			//
			// A fence scoped to this command stream rather than glFinish(): the ordered stream
			// makes the wait cover the same commands, but a fence does not force the driver to
			// drain work belonging to other contexts in the share group.
			GLsync present_sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
			if (present_sync) {
				glClientWaitSync(present_sync, GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
				glDeleteSync(present_sync);
			}
			SwapTarget(instance, target);
			// ContextRestore re-establishes the render drawable on scope exit.
		}
	};

	void opengl::CommandSchedulerContext::Run(std::stop_token stop) {
		std::deque<Submission> local_submissions;
		std::mutex local_mutex;
		std::condition_variable local_condition;
		// Synchronize stop notification with the predicate-to-sleep transition.
		// A bare notify after request_stop can be lost by an indefinite idle wait.
		std::stop_callback wake_on_stop(stop, [&]() {
			std::unique_lock lock(local_mutex);
			local_condition.notify_one();
		});
		m_submission_mutex.store(&local_mutex, std::memory_order_relaxed);
		m_submission_condition.store(&local_condition, std::memory_order_relaxed);
		m_submissions.store(&local_submissions, std::memory_order_release);
		m_submission_mutex.notify_all();

		// The GL context lives on this thread's stack: it is created here, bound
		// and used only by the GL thread, and destroyed here at shutdown. Storing
		// it on the scheduler context would invite cross-thread access.
		SchedulerContextHandles handles;
		// Each scheduler owns its own context sharing with the instance's anchor.
		// The main render context is never bound on this thread. Failure must not
		// terminate the thread: capture it and let ExecuteCommands surface it.
		try {
			CreateSchedulerContext(this, handles);
		} catch (...) {
			m_fatal_error = std::current_exception();
			DrainPendingOnShutdown();
			m_submissions.store(nullptr, std::memory_order_release);
			m_submission_condition.store(nullptr, std::memory_order_release);
			m_submission_mutex.store(nullptr, std::memory_order_release);
			// Wake CreateScheduler's wait: "ready" means the context attempt finished,
			// success or failure (the failure is reported through fatal_error). A
			// plain store does not wake atomic::wait; notify is required.
			m_context_ready.store(true, std::memory_order_release);
			m_context_ready.notify_all();
			return;
		}
		m_context_ready.store(true, std::memory_order_release);
		m_context_ready.notify_all();

		while (!stop.stop_requested()) {
			// RHI wrappers are released by the completion driver, which owns no GL
			// context. Reclaim their native names here while this context is current.
			CollectRetiredObjects();
			ReapSignaled();
			TrimPresentTargets(this);
			Submission current;
			{
				std::unique_lock<std::mutex> lock(local_mutex);
				// Never delay already queued work. Only fences require periodic polls;
				// an idle scheduler sleeps until a submission or the stop callback.
				if (local_submissions.empty()) {
					auto ready = [&]() {
						return !local_submissions.empty() || stop.stop_requested();
					};
					if (m_pending.empty()) {
						local_condition.wait(lock, ready);
					}
				}
				if (stop.stop_requested()) {
					break;
				}
				if (local_submissions.empty()) {
					// Active GPU work: release the submission mutex before immediately
					// checking fences again. No sleep/yield or blocking GPU wait; queued
					// submissions and stop are checked on every iteration.
					continue;
				}
				current = std::move(local_submissions.front());
				local_submissions.pop_front();
			}

			try {
				m_present_target_demand = current.presentation_targets.size();
				// Error state is context-local. Drain only stale scheduler-context
				// errors before replay so later checks identify the offending command.
				while (glGetError() != GL_NO_ERROR) {
				}
				// Object namespaces are shared between contexts, but command ordering
				// is not. Wait for storage allocation recorded by the creator context
				// before querying or using any newly created resource.
				for (auto const& resource : current.resources) {
					if (resource.creation_sync) {
						glWaitSync(resource.creation_sync, 0u, GL_TIMEOUT_IGNORED);
					}
				}
				Replayer replayer{current, this, m_instance, handles};
				for (auto const& batch : current.plan.batches) {
					for (auto const& node : batch.nodes) {
						// GL executes in order on one context, so only memory
						// visibility needs a barrier. Emit one merged barrier for
						// writes that this node's reads depend on.
						GLbitfield barrier_mask = 0u;
						for (auto const& barrier : batch.barriers) {
							if (barrier.destination_node == node.id) {
								barrier_mask |= BarrierMask(barrier.source_usage);
							}
						}
						for (auto const& barrier : batch.release_barriers) {
							if (barrier.destination_node == node.id) {
								barrier_mask |= BarrierMask(barrier.source_usage);
							}
						}
						if (barrier_mask != 0u) {
							glMemoryBarrier(barrier_mask);
						}
						for (auto const& command : node.commands) {
							std::visit(replayer, command);
							// Report the offending command so GL errors are debuggable.
							if (GLenum command_error = glGetError(); command_error != GL_NO_ERROR) {
								throw std::runtime_error(
								    std::format(
								        "OpenGL error 0x{:X} after command {}",
								        command_error,
								        CommandName(command)
								    )
								);
							}
						}
					}
				}
				// GL errors are drained per command above, which also names the culprit.
			} catch (...) {
				if (current.state) {
					std::unique_lock<std::mutex> state_lock(current.state->mutex);
					current.state->error = std::current_exception();
					std::string message = "unknown";
					try {
						std::rethrow_exception(current.state->error);
					} catch (std::exception const& e) {
						message = e.what();
					} catch (...) {
					}
					this->m_log->Warning(std::format("OpenGL replay recorded an error: {}", message));
				}
			}
			// Re-assert the scheduler context after every submission: Present switches
			// the drawable, and any partial failure must not leak that state into
			// the next submission or the glGetError drain above.
			MakeCurrentScheduler(this, handles);
			if (current.state) {
				GLsync sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
				/** @brief Submit this fence before zero-timeout polling on offscreen work.
				 * @note Unlike Present, offscreen submissions have no SwapBuffers flush.
				 * This does not wait for completion or block on a GPU fence.
				 */
				glFlush();
				m_pending.push_back({sync, std::move(current.state)});
			}
		}

		DrainPendingOnShutdown();
		CollectRetiredObjects();
		DestroySchedulerObjects(this);
		DestroySchedulerContext(this, handles);
	}

	CommandSchedulerContext::CommandSchedulerContext(CommandSchedulerContext&& other) noexcept :
	    m_instance(other.m_instance), m_log(other.m_log), m_thread([this](std::stop_token stop_token) {
		    Run(stop_token);
	    }) {
		m_context_ready.wait(false, std::memory_order_acquire);
	}

	CommandSchedulerContext::~CommandSchedulerContext() noexcept {
		m_thread.request_stop();
	}

} // namespace fyuu_rhi::opengl

namespace fyuu_rhi::execution {

	/** @brief Validates objects and executes their complete opengl command graph. */
	CompletionToken ExecuteCommands(
	    opengl::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
	) {
		auto const& plan = bindings.plan;
		auto const presentation_targets = bindings.presentation_targets;
		auto const resources = bindings.resources;
		auto const views = bindings.views;
		auto const samplers = bindings.samplers;
		auto const pipelines = bindings.pipelines;
		auto const resource_groups = bindings.resource_groups;
		auto const stop_token = bindings.stop_token;
		if (resources.size() != plan.bindings.resource_count ||
		    views.size() != plan.bindings.view_count ||
		    samplers.size() != plan.bindings.sampler_count ||
		    pipelines.size() != plan.bindings.pipeline_count ||
		    resource_groups.size() != plan.bindings.resource_group_count) {
			throw std::invalid_argument("OpenGL execution binding count mismatch");
		}
		for (std::size_t index = 0u; index < plan.batches.size(); ++index) {
			if (plan.batches[index].id != index) {
				throw std::invalid_argument(
				    "OpenGL execution batch IDs must match storage indices"
				);
			}
			for (auto dependency : plan.batches[index].dependencies) {
				if (dependency >= index) {
					throw std::invalid_argument(
					    "OpenGL execution batches are not topologically ordered"
					);
				}
			}
		}
		std::vector<PlatformHandle> active_targets;
		for (auto const& batch : plan.batches) {
			for (auto const& node : batch.nodes) {
				for (auto const& command : node.commands) {
					auto present = std::get_if<Present>(&command);
					if (!present) {
						continue;
					}
					if (present->target >= presentation_targets.size() ||
					    present->source >= resources.size()) {
						throw std::invalid_argument("OpenGL presentation binding is invalid");
					}
					auto target = presentation_targets[present->target];
#if defined(__linux__) && !defined(__ANDROID__)
					auto const* drm = std::get_if<DrmPlatformHandle>(&target);
					auto const* egl = opengl::AsEGL(context->m_instance);
					bool const direct_display = egl && egl->drm_file.has_value();
					if (direct_display && (!drm || drm->crtc_id == 0u ||
					                       present->mode != PresentationMode::FullScreen)) {
						throw std::invalid_argument("EGL direct display requires FullScreen and a DRM CRTC target");
					}
					if (!direct_display && (drm || present->mode == PresentationMode::FullScreen)) {
						throw std::invalid_argument("OpenGL exclusive fullscreen requires an EGL DRM instance");
					}
#else
					if (present->mode == PresentationMode::FullScreen) {
						throw std::invalid_argument("OpenGL presentation does not support exclusive fullscreen");
					}
#endif
					if (std::ranges::find(active_targets, target) != active_targets.end()) {
						throw std::invalid_argument(
						    "OpenGL execution cannot present one target more than once"
						);
					}
					active_targets.emplace_back(target);
				}
			}
		}

		auto state = std::make_shared<opengl::CompletionState>();
		opengl::Submission submission;
		submission.plan = plan;
		submission.presentation_targets.assign(
		    presentation_targets.begin(),
		    presentation_targets.end()
		);
		submission.state = state;
		submission.resources.reserve(resources.size());
		for (auto const& resource : resources) {
			if (!resource.m_impl) {
				throw std::invalid_argument("An OpenGL execution resource is empty");
			}
			auto native = std::get_if<opengl::Resource>(&resource.m_impl->native);
			if (!native) {
				throw std::invalid_argument("OpenGL execution received a foreign resource");
			}
			auto extent = std::get_if<ResourceTextureExtent>(&resource.m_impl->size_or_extent);
			submission.resources.emplace_back(
			    opengl::Submission::ResourceSnapshot{
			        .impl = native->impl->get(),
			        .creation_sync = native->creation_sync.get(),
			        .target = native->target,
			        .format = native->format,
			        .size =
			            extent ? 0u : std::get<std::size_t>(resource.m_impl->size_or_extent),
			        .width = extent ? extent->width : 0u,
			        .height = extent ? extent->height : 0u,
			        .type = extent ? opengl::Submission::ResourceSnapshot::Type::Texture :
			                         opengl::Submission::ResourceSnapshot::Type::Buffer,
			        .default_clear_value = native->default_clear_value
			    }
			);
		}
		submission.views.reserve(views.size());
		for (auto const& view : views) {
			if (!view.m_impl) {
				throw std::invalid_argument("An OpenGL execution view is empty");
			}
			auto native = std::get_if<opengl::View>(&view.m_impl->native);
			if (!native) {
				throw std::invalid_argument("OpenGL execution received a foreign view");
			}
			submission.views.emplace_back(
			    opengl::Submission::ViewSnapshot{
			        .impl = native->impl->get(),
			        .target = native->target,
			        .format = native->format,
			        .texture = !static_cast<bool>(native->buffer_range)
			    }
			);
		}
		submission.samplers.reserve(samplers.size());
		for (auto const& sampler : samplers) {
			if (!sampler.m_impl) {
				throw std::invalid_argument("An OpenGL execution sampler is empty");
			}
			auto native = std::get_if<opengl::Sampler>(&sampler.m_impl->native);
			if (!native) {
				throw std::invalid_argument("OpenGL execution received a foreign sampler");
			}
			submission.samplers.emplace_back(native->impl->get());
		}
		std::size_t buffer_count = 0u, attribute_count = 0u, binding_count = 0u;
		std::size_t unit_count = 0u, constant_count = 0u;
		std::ranges::for_each(pipelines, [&](auto const& pipeline) {
			if (!pipeline.m_impl) {
				throw std::invalid_argument("An OpenGL execution pipeline is empty");
			}
			auto native = std::get_if<opengl::Pipeline>(&pipeline.m_impl->native);
			if (!native) {
				throw std::invalid_argument("OpenGL execution received a foreign pipeline");
			}
			buffer_count += native->vertex_buffers.size();
			attribute_count += native->vertex_attributes.size();
			binding_count += native->bindings.size();
			unit_count += native->binding_units.size();
			constant_count += native->constant_ranges.size();
		});
		submission.vertex_buffers.reserve(buffer_count);
		submission.vertex_attributes.reserve(attribute_count);
		submission.bindings.reserve(binding_count);
		submission.binding_units.reserve(unit_count);
		submission.constant_ranges.reserve(constant_count);
		auto CopySnapshot =
		    []<class Value>(std::vector<Value> const& source, std::vector<Value>& storage) {
			    auto offset = storage.size();
			    std::ranges::copy(source, std::back_inserter(storage));
			    return std::span<Value const>(storage).subspan(offset, source.size());
		    };
		submission.pipelines.reserve(pipelines.size());
		for (auto const& pipeline : pipelines) {
			if (!pipeline.m_impl) {
				throw std::invalid_argument("An OpenGL execution pipeline is empty");
			}
			auto native = std::get_if<opengl::Pipeline>(&pipeline.m_impl->native);
			if (!native) {
				throw std::invalid_argument("OpenGL execution received a foreign pipeline");
			}
			submission.pipelines.emplace_back(
			    opengl::Submission::PipelineSnapshot{
			        .impl = native->impl.get(),
			        .compute = native->compute,
			        .vertex_buffers =
			            CopySnapshot(native->vertex_buffers, submission.vertex_buffers),
			        .vertex_attributes =
			            CopySnapshot(native->vertex_attributes, submission.vertex_attributes),
			        .primitive = native->primitive,
			        .rasterization = native->rasterization,
			        .depth_stencil = native->depth_stencil,
			        .blend = native->color_targets.empty() ?
			            std::optional<pipeline::BlendState>{} :
			            native->color_targets.front().blend,
			        .write_mask = native->color_targets.empty() ?
			            pipeline::ColorWriteMask::All :
			            native->color_targets.front().write_mask,
			        .bindings = CopySnapshot(native->bindings, submission.bindings),
			        .binding_units =
			            CopySnapshot(native->binding_units, submission.binding_units),
			        .constant_ranges =
			            CopySnapshot(native->constant_ranges, submission.constant_ranges),
			        .mesh_limits = native->mesh_limits
			    }
			);
		}
		submission.groups.reserve(resource_groups.size());
		for (auto const& resource_group : resource_groups) {
			if (!resource_group.m_impl) {
				throw std::invalid_argument("An OpenGL execution resource group is empty");
			}
			auto native =
			    std::get_if<opengl::PipelineResourceGroup>(&resource_group.m_impl->native);
			if (!native) {
				throw std::invalid_argument(
				    "OpenGL execution received a foreign resource group"
				);
			}
			opengl::Submission::GroupSnapshot snapshot;
			snapshot.space = native->space;
			snapshot.bindings.reserve(native->bindings.size());
			for (auto const& binding : native->bindings) {
				snapshot.bindings.emplace_back(
				    opengl::Submission::GroupBindingSnapshot{
				        .slot = binding.slot,
				        .array_element = binding.array_element,
				        .buffer = binding.buffer ? binding.buffer->get() : 0u,
				        .buffer_offset = binding.buffer_offset,
				        .buffer_size = binding.buffer_size,
				        .buffer_capacity = binding.buffer_capacity,
				        .dynamic_buffer = binding.dynamic_buffer,
				        .view = binding.view ? binding.view->get() : 0u,
				        .view_target = binding.view_target,
				        .view_format = binding.view_format,
				        .sampler = binding.sampler ? binding.sampler->get() : 0u
				    }
				);
			}
			submission.groups.emplace_back(std::move(snapshot));
		}
		if (stop_token.stop_requested()) {
			PublishCompletion(state, true);
			return MakeCompletionToken(opengl::CompletionToken{std::move(state)});
		}
		if (context->m_fatal_error) {
			std::rethrow_exception(context->m_fatal_error);
		}
		if (!context->m_context_ready.load(std::memory_order_acquire)) {
			throw std::runtime_error("OpenGL scheduler context is not ready");
		}
		auto queue = context->m_submissions.load(std::memory_order_acquire);
		auto queue_mutex = context->m_submission_mutex.load(std::memory_order_acquire);
		auto queue_condition = context->m_submission_condition.load(std::memory_order_acquire);
		if (!queue || !queue_mutex || !queue_condition) {
			throw std::runtime_error("OpenGL scheduler thread is unavailable");
		}
		{
			std::unique_lock<std::mutex> lock(*queue_mutex);
			queue->emplace_back(std::move(submission));
		}
		queue_condition->notify_one();
		return MakeCompletionToken(opengl::CompletionToken{std::move(state)});

	}

} // namespace fyuu_rhi::execution
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
