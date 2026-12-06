module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <string>

#include <cstdint>

#include <array>

#include <optional>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:physical_device;
import plastic;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :logical_device;

export namespace fyuu_rhi {

	/** @brief Move-only handle describing one adapter exposed by an Instance. */
	class PhysicalDevice {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct PhysicalDeviceImplementation, 96u>;

	private:
		ImplementationStorage m_impl;

	public:
		/// Backend-independent adapter information; unavailable numeric fields are empty.
		struct Info {
			std::string name;
			std::optional<std::uint32_t> vendor_id;
			std::optional<std::uint32_t> device_id;
			std::optional<std::size_t> dedicated_memory;
			enum class Type : std::uint8_t {
				Unknown,
				DiscreteGPU,
				IntegratedGPU,
				CPU,
				Virtual
			} type;
		};

		/** @brief Optional shader stages exposed by this adapter through its RHI backend. */
		struct Capabilities {
			bool mesh_shader = false;
			bool task_shader = false;
			bool ray_tracing_pipeline = false;
			bool acceleration_structure = false;
		};

		/** @brief Per-workgroup shader limits; memory sizes are in bytes. */
		struct ShaderWorkGroupLimits {
			std::uint32_t max_invocations = 0u;
			std::array<std::uint32_t, 3> max_size{};
			/** @brief Empty when only a combined memory budget is exposed. */
			std::optional<std::uint32_t> max_shared_memory_size;
		};

		/** @brief Task-stage limits, including its output payload. */
		struct TaskShaderLimits {
			ShaderWorkGroupLimits work_group;
			std::optional<std::uint32_t> max_payload_size;
			std::optional<std::uint32_t> max_payload_and_shared_memory_size;
		};

		/** @brief Mesh-stage limits; optional memory budgets reflect backend accounting. */
		struct MeshShaderLimits {
			ShaderWorkGroupLimits work_group;
			std::uint32_t max_output_vertices = 0u;
			std::uint32_t max_output_primitives = 0u;
			std::optional<std::uint32_t> max_output_memory_size;
			std::optional<std::uint32_t> max_payload_and_shared_memory_size;
			std::optional<std::uint32_t> max_payload_and_output_memory_size;
			std::optional<TaskShaderLimits> task;
		};

		PhysicalDevice() noexcept;

		PhysicalDevice(ImplementationStorage&& impl) noexcept;

		PhysicalDevice(PhysicalDevice const&) = delete;
		PhysicalDevice& operator=(PhysicalDevice const&) = delete;
		PhysicalDevice(PhysicalDevice&& other) noexcept;
		PhysicalDevice& operator=(PhysicalDevice&& other) noexcept;
		~PhysicalDevice() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/// Queries the adapter name, class, identifiers, and dedicated-memory size.
		Info GetInfo() const;

		/// Queries optional backend capabilities. An empty device reports no capabilities.
		Capabilities GetCapabilities() const;

		/** @brief Queries Mesh/Task limits; empty for an empty device or unsupported Mesh stage.
		 * @note Memory sizes are bytes. Empty fields are not separately exposed by the backend.
		 * All applicable individual and combined budgets must be satisfied together.
		 */
		std::optional<MeshShaderLimits> GetMeshShaderLimits() const;

		/// Creates a logical device from this adapter.
		LogicalDevice CreateLogicalDevice() const;
	};

} // namespace fyuu_rhi
