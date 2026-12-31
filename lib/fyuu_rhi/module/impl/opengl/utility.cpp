module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <string_view>
#endif // !defined(__cpp_lib_modules)
#include <glad/gl.h>
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :opengl_utility;

namespace fyuu_rhi::opengl {
	std::string_view GetGLErrorName(GLenum result) noexcept {
		switch (result) {
			case GL_NO_ERROR:
				return "GL_NO_ERROR";
			case GL_INVALID_ENUM:
				return "GL_INVALID_ENUM";
			case GL_INVALID_VALUE:
				return "GL_INVALID_VALUE";
			case GL_INVALID_OPERATION:
				return "GL_INVALID_OPERATION";
			case GL_STACK_OVERFLOW:
				return "GL_STACK_OVERFLOW";
			case GL_STACK_UNDERFLOW:
				return "GL_STACK_UNDERFLOW";
			case GL_OUT_OF_MEMORY:
				return "GL_OUT_OF_MEMORY";
			case GL_INVALID_FRAMEBUFFER_OPERATION:
				return "GL_INVALID_FRAMEBUFFER_OPERATION";
			case GL_CONTEXT_LOST:
				return "GL_CONTEXT_LOST";
			default:
				return "Unknown OpenGL error";
		}
	}

	MeshShaderExtension SelectMeshShaderExtension(GladGLContext const& gl) noexcept {
		if (!gl.GetIntegerv || !gl.GetIntegeri_v || (!gl.VERSION_4_5 && !gl.ES_VERSION_3_2)) {
			return MeshShaderExtension::Unavailable;
		}
		if (gl.EXT_mesh_shader && gl.DrawMeshTasksEXT) {
			return MeshShaderExtension::EXT;
		}
		if (gl.NV_mesh_shader && gl.DrawMeshTasksNV && gl.GetUniformLocation && gl.Uniform3ui) {
			return MeshShaderExtension::NV;
		}
		return MeshShaderExtension::Unavailable;
	}
} // namespace fyuu_rhi::opengl
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
