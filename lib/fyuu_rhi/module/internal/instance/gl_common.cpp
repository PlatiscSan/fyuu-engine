module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)

#include <stdexcept>

#include <string_view>

#include <source_location>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__)
#include <glad/glad.h>
#endif // !defined(__APPLE__)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_instance_common;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :log;

namespace {

	void GLAPIENTRY DebugMessenger(
		GLenum source,
		GLenum type,
		GLuint id,
		GLenum severity,
		GLsizei length,
		GLchar const* text,
		void const* user_param
	) noexcept {
		auto* slot = static_cast<fyuu_rhi::log::Logger const*>(user_param);
		try {
			auto message = std::format(
				"OpenGL [source=0x{:X}, type=0x{:X}, id={}, severity=0x{:X}]: {}",
				source,
				type,
				id,
				severity,
				text ? std::string_view(text, static_cast<std::size_t>(length)) :
					std::string_view{}
			);
			auto const level = severity == GL_DEBUG_SEVERITY_HIGH ?
			    fyuu_rhi::log::Level::Error :
			    severity == GL_DEBUG_SEVERITY_MEDIUM ?
			    fyuu_rhi::log::Level::Warning :
			    severity == GL_DEBUG_SEVERITY_LOW ? fyuu_rhi::log::Level::Info :
			                                        fyuu_rhi::log::Level::Debug;
			if (slot) {
				slot->Write(level, message, std::source_location::current());
			}
		}
		catch (...) {
			if (slot) {
				slot->Error("Failed to format an OpenGL debug message");
			}
		}
	}

} // namespace

namespace fyuu_rhi::opengl {

	/** @brief Loads the OpenGL entry points once per process. */
	void InitializeOpenGL() {
		if (!gladLoadGL()) {
			throw std::runtime_error("Failed to load OpenGL functions");
		}
	}

	/** @brief Routes this context's debug output to the slot native callbacks receive. */
	void AttachDebugOutput(void* user_data) {
#if !defined(NDEBUG)
		if (GLAD_GL_KHR_debug || GLAD_GL_VERSION_4_3) {
			glEnable(GL_DEBUG_OUTPUT);
			glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
			glDebugMessageCallback(DebugMessenger, user_data);
		}
#else
		(void)user_data;
#endif // !defined(NDEBUG)
	}

} // namespace fyuu_rhi::opengl
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
