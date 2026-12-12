module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <stdexcept>

#include <vector>

#include <algorithm>

#include <cstdint>

#include <optional>
#include <variant>
#include <string_view>

#include <ranges>
#endif // !defined(__cpp_lib_modules)
#include <frozen/map.h>
#if defined(_WIN32)
#include <Windows.h>
#include <glad/glad.h>
#include <glad/glad_wgl.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <glad/glad.h>
#include <glad/glad_egl.h>
#include <glad/glad_glx.h>
#include <X11/Xlib.h>
#elif defined(__ANDROID__)
#include <glad/glad.h>
#include <glad/glad_egl.h>
#endif // defined(_WIN32)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_physical_device;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :logical_device_factory;
import :opengl_data;
import :physical_device_dispatch;
import :memory_pressure;
import :physical_device_factory;
import :physical_device;
#endif // !defined(__APPLE__)

namespace {
	char const* GetRendererName() {
		char const* renderer = reinterpret_cast<char const*>(glGetString(GL_RENDERER));
		return renderer ? renderer : "OpenGL renderer";
	}

	std::optional<std::uint32_t> GetVendorID() {
		auto native_vendor = reinterpret_cast<char const*>(glGetString(GL_VENDOR));
		if (!native_vendor) {
			return std::nullopt;
		}
		static constexpr frozen::map<std::string_view, std::uint32_t, 6u> vendor_ids{
		    {"AMD", 0x1002u},
		    {"ARM", 0x13B5u},
		    {"ATI", 0x1002u},
		    {"Intel", 0x8086u},
		    {"NVIDIA", 0x10DEu},
		    {"Qualcomm", 0x5143u}
		};
		std::string_view vendor(native_vendor);
		auto result = std::ranges::find_if(vendor_ids, [vendor](auto const& entry) {
			return vendor.contains(entry.first);
		});
		if (result != vendor_ids.end()) {
			return result->second;
		}
		return std::nullopt;
	}
} // namespace

namespace fyuu_rhi {
	template <> struct GetPhysicalDeviceInfo<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const* native;
		PhysicalDevice::Info operator()() {
			return {
			    .name = GetRendererName(),
			    .vendor_id = GetVendorID(),
			    .device_id = std::nullopt,
			    .dedicated_memory = std::nullopt,
			    .type = PhysicalDevice::Info::Type::Unknown
			};
		}
	};

	template <> struct GetPhysicalDeviceCapabilities<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const* physical_device;

		PhysicalDevice::Capabilities operator()() const {
			bool const mesh = GLAD_GL_VERSION_4_5 && GLAD_GL_EXT_mesh_shader && glDrawMeshTasksEXT;
			return {
			    .mesh_shader = mesh,
			    .task_shader = mesh,
			    .ray_tracing_pipeline = false,
			    .acceleration_structure = false,
#if defined(__linux__) && !defined(__ANDROID__)
			    .full_screen = [&] {
				    auto const* egl = opengl::AsEGL(physical_device->instance);
				    return egl && egl->drm_file.has_value();
			    }()
#endif
			};
		}
	};

	template <> struct GetPhysicalDeviceMeshShaderLimits<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const* physical_device;

		std::optional<PhysicalDevice::MeshShaderLimits> operator()() const {
			if (!GetPhysicalDeviceCapabilities<opengl::PhysicalDevice>{physical_device}()
			         .mesh_shader) {
				return std::nullopt;
			}
			auto Query = [](GLenum name) {
				GLint value = 0;
				glGetIntegerv(name, &value);
				return static_cast<std::uint32_t>(value);
			};
			auto WorkGroup = [&](bool task) {
				PhysicalDevice::ShaderWorkGroupLimits result;
				result.max_invocations = Query(
				    task ? GL_MAX_TASK_WORK_GROUP_INVOCATIONS_EXT :
				           GL_MAX_MESH_WORK_GROUP_INVOCATIONS_EXT
				);
				for (GLuint axis = 0; axis < 3u; ++axis) {
					GLint value = 0;
					glGetIntegeri_v(
					    task ? GL_MAX_TASK_WORK_GROUP_SIZE_EXT : GL_MAX_MESH_WORK_GROUP_SIZE_EXT,
					    axis,
					    &value
					);
					result.max_size[axis] = static_cast<std::uint32_t>(value);
				}
				result.max_shared_memory_size = Query(
				    task ? GL_MAX_TASK_SHARED_MEMORY_SIZE_EXT : GL_MAX_MESH_SHARED_MEMORY_SIZE_EXT
				);
				return result;
			};
			PhysicalDevice::MeshShaderLimits result;
			result.work_group = WorkGroup(false);
			result.max_output_vertices = Query(GL_MAX_MESH_OUTPUT_VERTICES_EXT);
			result.max_output_primitives = Query(GL_MAX_MESH_OUTPUT_PRIMITIVES_EXT);
			result.max_output_memory_size = Query(GL_MAX_MESH_OUTPUT_MEMORY_SIZE_EXT);
			result.max_payload_and_shared_memory_size =
			    Query(GL_MAX_MESH_PAYLOAD_AND_SHARED_MEMORY_SIZE_EXT);
			result.max_payload_and_output_memory_size =
			    Query(GL_MAX_MESH_PAYLOAD_AND_OUTPUT_MEMORY_SIZE_EXT);
			PhysicalDevice::TaskShaderLimits task;
			task.work_group = WorkGroup(true);
			task.max_payload_size = Query(GL_MAX_TASK_PAYLOAD_SIZE_EXT);
			task.max_payload_and_shared_memory_size =
			    Query(GL_MAX_TASK_PAYLOAD_AND_SHARED_MEMORY_SIZE_EXT);
			result.task = task;
			return result;
		}
	};

	template <> struct CreateLogicalDevice<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const* physical_device;

		LogicalDevice operator()() const {
			// The window + GL context already live on the backend instance; the
			// logical device just carries a reference to it for the execution path.
			return MakeLogicalDevice(
			    opengl::LogicalDevice{physical_device->log, physical_device->cache, physical_device->instance}
			);
		}
	};
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__)
