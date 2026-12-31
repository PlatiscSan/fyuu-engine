module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <string>

#include <cstdint>

#include <array>

#include <optional>

#include <string_view>

#include <filesystem>

#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:instance;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import plastic;
import :core;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :storage_layout;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi {
	/**
	 * \~english
	 * @brief Creation parameters carried by one RHI instance.
	 * \~chinese
	 * @brief RHI 实例的创建参数。
	 * \~
	 */
	export struct InstanceDescriptor {
		std::string_view application_name;
		Version application_version{};
		std::string_view engine_name;
		Version engine_version{};
		/**
		 * \~english
		 * Explicit cache root; an empty path selects the platform default location.
		 * \~chinese
		 * 显式缓存根目录。空路径使用平台默认位置。
		 * \~
		 */
		std::filesystem::path cache_root;
		std::span<log::Sink* const> sinks;
	};
} // namespace fyuu_rhi

namespace fyuu_rhi::details {
	/**
	 * \~english
	 * Backend-independent adapter information; unavailable numeric fields are empty.
	 * \~chinese
	 * 与后端无关的适配器信息。无法查询的数值字段为空。
	 * \~
	 */
	struct PhysicalDeviceInfo {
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
	struct PhysicalDeviceCapabilities {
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
		bool exclusive_fullscreen = false;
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
} // namespace fyuu_rhi::details

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	export class LogicalDevice;

	namespace details {
		struct Instance;
		struct PhysicalDevice;
	} // namespace details

	/**
	 * \~english
	 * @brief Lists the GPUs available through the backend you choose.
	 * Use EnumeratePhysicalDevices() to find a GPU. Each result keeps the backend
	 * alive even if you move or release the instance.
	 * \~chinese
	 * @brief 通过选定的后端查找可用的 GPU。
	 * 调用 EnumeratePhysicalDevices() 获取设备列表。每个设备都会保留对后端的引用，
	 * 因此移动或销毁实例后，仍然可以使用这些设备。
	 * \~
	 */
	export class Instance {
	private:
		plastic::FastPimpl<
		    details::Instance,
		    details::s_instance_storage_size,
		    details::s_instance_storage_alignment>
		    m_impl;

	public:
		/**
		 * \~english
		 * @brief Move-only handle describing one adapter exposed by an Instance.
		 * \~chinese
		 * @brief 描述 Instance 所提供适配器的仅可移动句柄。
		 * \~
		 */
		class PhysicalDevice {
		private:
			plastic::FastPimpl<
			    details::PhysicalDevice,
			    details::s_physical_device_storage_size,
			    details::s_physical_device_storage_alignment>
			    m_impl;

		public:
			explicit PhysicalDevice(details::PhysicalDevice&& native) noexcept;

			using Info = details::PhysicalDeviceInfo;
			using Capabilities = details::PhysicalDeviceCapabilities;
			using ShaderWorkGroupLimits = details::ShaderWorkGroupLimits;
			using TaskShaderLimits = details::TaskShaderLimits;
			using MeshShaderLimits = details::MeshShaderLimits;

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
			 * @brief Reports how much work and memory mesh and task shaders can use.
			 * An empty device or a device without mesh shaders returns no result.
			 * @note Memory sizes are in bytes. Compare each reported limit with the corresponding
			 * allocation, then check the total against any shared budget. A blank field means
			 * the backend gives no separate figure for that item.
			 * \~chinese
			 * @brief 查询网格和任务着色器可用的工作组规模和内存大小。
			 * 设备为空或不支持网格着色器时，返回空值。
			 * @note 内存以字节为单位。先检查每一项用量，再看总量是否超过共享额度。
			 * 某项留空表示后端没有单独报告这个数值。
			 * \~
			 */
			std::optional<MeshShaderLimits> GetMeshShaderLimits() const;

			/**
			 * \~english
			 * @brief Creates a device for submitting work to this GPU.
			 * @param sinks Application log sinks that receive device messages. Resources can
			 * keep the device alive, so unbind the sinks before closing them early.
			 * \~chinese
			 * @brief 创建逻辑设备，用它向这块 GPU 提交工作。
			 * @param sinks 用来接收设备日志的应用对象。资源可能继续持有设备，
			 * 如果要提前关闭接收器，可以先解除绑定。
			 * \~
			 */
			LogicalDevice CreateLogicalDevice(std::span<log::Sink* const> sinks = {}) const;
		};

		/**
		 * \~english
		 * @brief Ordering for physical devices returned by enumeration.
		 * \~chinese
		 * @brief 枚举所得物理设备的排序规则。
		 * \~
		 */
		enum class PhysicalDeviceOrder {
			Native,              ///< Backend enumeration order.
			BestPerformance,     ///< Device type, then dedicated memory.
			PreferIntegrated,    ///< Integrated GPUs first, then performance.
			MostDedicatedMemory, ///< Reported dedicated memory, then device type.
			MostFeatures         ///< Optional shader capability count, then performance.
		};

		/**
		 * \~english
		 * @brief Creates the backend instance and binds its cache root and diagnostics.
		 * @param backend A value returned by EnumerateBackends().
		 * @param descriptor Names, versions, cache root and borrowed diagnostic sinks.
		 * \~chinese
		 * @brief 创建后端实例，并设置缓存根目录和诊断接收器。
		 * @param backend EnumerateBackends() 返回的后端之一。
		 * @param descriptor 名称、版本、缓存根目录和借用的日志接收器。
		 * \~
		 */
		Instance(Backend backend, InstanceDescriptor const& descriptor);
		Instance(Instance const&) = delete;
		Instance& operator=(Instance const&) = delete;
		Instance(Instance&& other) noexcept;
		Instance& operator=(Instance&& other) noexcept;
		~Instance() noexcept;

		explicit operator bool() const noexcept;

		/**
		 * \~english
		 * @brief Enumerates and orders the physical adapters exposed by this backend.
		 * @param order Ranking used after the vendor preference. Ties keep backend order.
		 * @param required Only adapters reporting every requested capability are returned.
		 * @param preferred_vendor Adapters reporting this vendor ID come first when specified.
		 * @return The ordered adapters. Empty when no adapter meets the requirements.
		 * \~chinese
		 * @brief 枚举并排序当前后端提供的物理适配器。
		 * @param order 厂商优先级之后采用的排序规则。分数相同时保留后端顺序。
		 * @param required 仅返回报告全部所需能力的适配器。
		 * @param preferred_vendor 指定时，优先排列报告该厂商 ID 的适配器。
		 * @return 排序后的适配器列表。没有符合要求的适配器时返回空列表。
		 * \~
		 */
		[[nodiscard]] std::vector<PhysicalDevice> EnumeratePhysicalDevices(
		    PhysicalDeviceOrder order = PhysicalDeviceOrder::Native,
		    std::optional<PhysicalDevice::Capabilities> const& required = std::nullopt,
		    std::optional<std::uint32_t> preferred_vendor = std::nullopt
		) &;

		/**
		 * \~english
		 * @brief Chooses where the instance sends log messages.
		 * Devices can still report errors after you release the instance handle.
		 * To close a sink early, call RebindSinks({}) while you still have the handle.
		 * @note Call this outside Write(). If the change fails, the previous sinks stay active.
		 * \~chinese
		 * @brief 指定实例把日志发给哪些接收器。
		 * 释放实例句柄后，设备仍可能报告错误。要提前关闭接收器，可以在释放句柄前
		 * 调用 RebindSinks({}) 解除绑定。
		 * @note 在 Write() 回调之外更换接收器。更换失败时，原来的接收器会继续工作。
		 * \~
		 */
		void RebindSinks(std::span<log::Sink* const> sinks);
	};

	/**
	 * \~english
	 * Returns the backends compiled into the current FyuuRHI build.
	 * \~chinese
	 * 返回当前 FyuuRHI 构建包含的后端。
	 * \~
	 */
	export std::span<Backend const> EnumerateBackends() noexcept;

} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
