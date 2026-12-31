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
	 * @brief Owns one rendering backend for the caller's lifetime.
	 *
	 * Construct it with the backend and the parameters the instance should keep, then
	 * enumerate adapters. Do not combine objects obtained from different instances.
	 * @note Enumerated adapters remain valid when the instance is moved or destroyed.
	 * \~chinese
	 * @brief 在调用方使用期间持有一个渲染后端。
	 * 使用后端和要保留的参数构造实例，再枚举适配器。配合使用的对象必须来自同一实例。
	 * @note 移动或销毁实例后，已枚举的适配器仍然有效。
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
			 * @brief Creates a logical device from this adapter.
			 * @param sinks Borrowed log sinks. On WebGPU, keep them alive until unbound or
			 * until the last device reference, including those held by resources, is released.
			 * \~chinese
			 * @brief 从此适配器创建逻辑设备。
			 * @param sinks 借用的日志接收器。使用 WebGPU 时，须保持接收器有效，直到解除绑定
			 * 或释放最后一份设备引用（包括资源持有的引用）。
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
		 * @brief Replaces the borrowed instance sinks. Pass an empty list to unbind them.
		 * @note By design, destroying or overwriting an Instance leaves its sinks bound because
		 * logical device errors can still produce instance diagnostics. Call RebindSinks({})
		 * before releasing the Instance or keep the sinks alive until the backend instance is destroyed.
		 * @note On failure the previous list remains bound. Do not rebind from a sink callback.
		 * \~chinese
		 * @brief 替换借用的实例级日志接收器。传入空列表解除绑定。
		 * @note 按原设计，销毁或覆盖 Instance 时保留绑定，因为逻辑设备出错时仍可能产生实例级日志。
		 * 上层应在释放 Instance 前调用 RebindSinks({}) 解绑，或保持接收器有效直到后端实例销毁。
		 * @note 失败时原列表保持有效。不得在接收器回调中重新绑定。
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
