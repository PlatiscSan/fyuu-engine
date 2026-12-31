module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <stdexcept>
#include <utility>

#include <cstdint>

#include <optional>
#if defined(__linux__) && !defined(__ANDROID__)
#include <variant>
#endif

#include <string_view>
#endif // !defined(__cpp_lib_modules)
#include <boost/scope/defer.hpp>
#include <glad/gl.h>
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi:opengl_utility;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :opengl_shared_handle;
import :opengl_instance;
import :opengl_logical_device;

namespace fyuu_rhi::opengl {
	/** @brief Returns the symbolic name of a glGetError result. */
	[[nodiscard]] std::string_view GetGLErrorName(GLenum result) noexcept;

	enum class MeshShaderExtension : std::uint8_t { Unavailable, EXT, NV };

	/** @brief Selects the shader dialect and draw entry point of the current context together. */
	[[nodiscard]] MeshShaderExtension SelectMeshShaderExtension(GladGLContext const& gl) noexcept;

	/** @brief Restores the previous binding on the active texture unit when the scope ends. */
	[[nodiscard]] auto BindTexture(GladGLContext const& gl, GLenum target, GLuint texture) {
		GLenum binding{};
		switch (target) {
			case GL_TEXTURE_1D:
				binding = GL_TEXTURE_BINDING_1D;
				break;
			case GL_TEXTURE_1D_ARRAY:
				binding = GL_TEXTURE_BINDING_1D_ARRAY;
				break;
			case GL_TEXTURE_2D:
				binding = GL_TEXTURE_BINDING_2D;
				break;
			case GL_TEXTURE_2D_ARRAY:
				binding = GL_TEXTURE_BINDING_2D_ARRAY;
				break;
			case GL_TEXTURE_3D:
				binding = GL_TEXTURE_BINDING_3D;
				break;
			case GL_TEXTURE_2D_MULTISAMPLE:
				binding = GL_TEXTURE_BINDING_2D_MULTISAMPLE;
				break;
			case GL_TEXTURE_2D_MULTISAMPLE_ARRAY:
				binding = GL_TEXTURE_BINDING_2D_MULTISAMPLE_ARRAY;
				break;
			case GL_TEXTURE_BUFFER:
				binding = GL_TEXTURE_BINDING_BUFFER;
				break;
			case GL_TEXTURE_CUBE_MAP:
				binding = GL_TEXTURE_BINDING_CUBE_MAP;
				break;
			case GL_TEXTURE_CUBE_MAP_ARRAY:
				binding = GL_TEXTURE_BINDING_CUBE_MAP_ARRAY;
				break;
			default:
				throw std::logic_error("Invalid OpenGL texture binding target");
		}
		GLint previous{};
		gl.GetIntegerv(binding, &previous);
		gl.BindTexture(target, texture);
		return boost::scope::defer_guard{[&gl, target, previous]() noexcept {
			gl.BindTexture(target, static_cast<GLuint>(previous));
		}};
	}

	/** @brief Keep the result alive while the prior context is restored. */
	[[nodiscard]] auto WithDeviceCurrent(LogicalDevice const& context, auto const& Invoke) {
		auto const device = context.GetDevice();
		auto const& gl = device.GetDispatcher();
		std::optional<decltype(Invoke(gl))> result;
		device.WithCurrent([&] {
			result.emplace(Invoke(gl));
		});
		return std::move(result).value();
	}

	/** @brief Delete a GL name with the owning context current on this thread. */
	template <auto Entry>
	void DestroyObject(LogicalDevice const& logical_device, auto name) noexcept {
		if (!name) {
			return;
		}
		auto const Destroy = [name](auto const& context) noexcept {
			if (context.Get() == DummyHandle::Empty) {
				return;
			}
			auto const device = context.GetDevice();
			if (!device) {
				return;
			}
			auto const Delete = device.GetDispatcher().*Entry;
			if (!Delete) {
				device.WriteLog(log::Level::Error, "Missing OpenGL object deletion entry point");
				return;
			}
			try {
				device.WithCurrent([Delete, name] {
					if constexpr (requires { Delete(name); }) {
						Delete(name);
					} else {
						Delete(1, &name);
					}
				});
			} catch (std::exception const& error) {
				device.WriteLog(log::Level::Error, error.what());
			}
		};
#if defined(_WIN32) || defined(__ANDROID__)
		Destroy(logical_device);
#else
		std::visit(Destroy, logical_device.native);
#endif
	}
} // namespace fyuu_rhi::opengl
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
