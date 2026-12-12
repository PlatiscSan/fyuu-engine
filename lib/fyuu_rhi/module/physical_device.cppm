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

	/**
	 * \~english
	 * @brief Move-only handle describing one adapter exposed by an Instance.
	 * \~chinese
	 * @brief 描述 Instance 所提供适配器的仅可移动句柄。
	 * \~
	 */
	class PhysicalDevice {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct PhysicalDeviceImplementation, 96u>;

	private:
		ImplementationStorage m_impl;

	public:
		/**
		 * \~english
		 * Backend-independent adapter information; unavailable numeric fields are empty.
		 * \~chinese
		 * 与后端无关的适配器信息。无法查询的数值字段为空。
		 * \~
		 */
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

		/**
		 * \~english
		 * @brief Optional capabilities exposed by this adapter through its RHI backend.
		 * \~chinese
		 * @brief 适配器通过其 RHI 后端提供的可选能力。
		 * \~
		 */
		struct Capabilities {
			bool mesh_shader = false;
			bool task_shader = false;
			bool ray_tracing_pipeline = false;
			bool acceleration_structure = false;
			/**
			 * \~english
			 * @brief Supports exclusive fullscreen presentation on a compatible target.
			 * \~chinese
			 * @brief 支持向兼容目标独占全屏呈现。
			 * \~
			 */
			bool full_screen = false;
		};

		/**
		 * \~english
		 * @brief Per-workgroup shader limits; memory sizes are in bytes.
		 * \~chinese
		 * @brief 单个着色器工作组的限制。内存大小以字节为单位。
		 * \~
		 */
		struct ShaderWorkGroupLimits {
			std::uint32_t max_invocations = 0u;
			std::array<std::uint32_t, 3> max_size{};
			/**
			 * \~english
			 * @brief Empty when only a combined memory budget is exposed.
			 * \~chinese
			 * @brief 后端仅提供合计内存预算时，此字段为空。
			 * \~
			 */
			std::optional<std::uint32_t> max_shared_memory_size;
		};

		/**
		 * \~english
		 * @brief Task-stage limits, including its output payload.
		 * \~chinese
		 * @brief 任务着色阶段的限制，包括其输出载荷。
		 * \~
		 */
		struct TaskShaderLimits {
			ShaderWorkGroupLimits work_group;
			std::optional<std::uint32_t> max_payload_size;
			std::optional<std::uint32_t> max_payload_and_shared_memory_size;
		};

		/**
		 * \~english
		 * @brief Mesh-stage limits; optional memory budgets reflect backend accounting.
		 * \~chinese
		 * @brief 网格着色阶段的限制。可选内存预算取决于后端的统计方式。
		 * \~
		 */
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

		/**
		 * \~english
		 * Queries the adapter name, class, identifiers, and dedicated-memory size.
		 * \~chinese
		 * 查询适配器的名称、类型、标识符和专用显存大小。
		 * \~
		 */
		Info GetInfo() const;

		/**
		 * \~english
		 * Queries optional backend capabilities. An empty device reports no capabilities.
		 * \~chinese
		 * 查询后端的可选能力。空设备返回空的能力集合。
		 * \~
		 */
		Capabilities GetCapabilities() const;

		/**
		 * \~english
		 * @brief Queries Mesh/Task limits; empty for an empty device or unsupported Mesh stage.
		 * @note Memory sizes are bytes. Empty fields are not separately exposed by the backend.
		 * All applicable individual and combined budgets must be satisfied together.
		 * \~chinese
		 * @brief 查询网格和任务着色阶段的限制。设备为空或后端不支持网格着色阶段时返回空值。
		 * @note 内存大小以字节为单位。空字段表示后端未单独报告相应限制。所有适用的单项和合计预算须同时满足。
		 * \~
		 */
		std::optional<MeshShaderLimits> GetMeshShaderLimits() const;

		/**
		 * \~english
		 * Creates a logical device from this adapter.
		 * \~chinese
		 * 从此适配器创建逻辑设备。
		 * \~
		 */
		LogicalDevice CreateLogicalDevice() const;
	};

} // namespace fyuu_rhi
