module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <cstdint>

#include <vector>

#if defined(__linux__) && !defined(__ANDROID__)
#include <optional>
#endif
#include <variant>

#include <string_view>

#include <filesystem>

#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(__ANDROID__)
#include <android/native_window.h>
#endif // defined(__ANDROID__)
export module fyuu_rhi:instance;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import plastic;
import :physical_device;

export namespace fyuu_rhi {

	/**
	 * \~english
	 * @brief Owns the adapters returned by an enumeration, with inline storage for OpenGL's single adapter.
	 * \~chinese
	 * @brief 持有枚举得到的适配器。OpenGL 的单个适配器使用内联存储。
	 * \~
	 */
	class PhysicalDevices {
		std::variant<std::monostate, PhysicalDevice, std::vector<PhysicalDevice>> m_devices;

	public:
		PhysicalDevices() noexcept = default;
		explicit PhysicalDevices(PhysicalDevice&& device) noexcept : m_devices(std::move(device)) {
		}
		explicit PhysicalDevices(std::vector<PhysicalDevice>&& devices) noexcept :
		    m_devices(std::move(devices)) {
		}

		auto* data(this auto& self) noexcept {
			auto* single = std::get_if<PhysicalDevice>(&self.m_devices);
			if (auto* devices = std::get_if<std::vector<PhysicalDevice>>(&self.m_devices)) {
				return devices->data();
			}
			return single;
		}

		std::size_t size() const noexcept {
			if (auto const* devices = std::get_if<std::vector<PhysicalDevice>>(&m_devices)) {
				return devices->size();
			}
			return std::holds_alternative<PhysicalDevice>(m_devices) ? 1u : 0u;
		}

		bool empty() const noexcept {
			return size() == 0u;
		}
		auto* begin(this auto& self) noexcept {
			return self.data();
		}
		auto* end(this auto& self) noexcept {
			auto* first = self.data();
			auto const count = self.size();
			return count == 0u ? first : first + count;
		}
		auto& operator[](this auto& self, std::size_t index) noexcept {
			return self.data()[index];
		}
		auto& front(this auto& self) noexcept {
			return self[0u];
		}

		/**
		 * \~english
		 * @brief Selects an adapter by device type, then by dedicated memory.
		 * @return A reference to the selected device in this enumeration.
		 * @throws std::invalid_argument If the enumeration is empty.
		 * \~chinese
		 * @brief 先按设备类型、再按专用显存大小选择适配器。
		 * @return 此次枚举中选中的设备引用。
		 * @throws std::invalid_argument 枚举结果为空。
		 * \~
		 */
		PhysicalDevice const& BestPerformance() const;

		/**
		 * \~english
		 * @brief Prefers integrated GPUs, then applies the performance ranking.
		 * @throws std::invalid_argument If the enumeration is empty.
		 * \~chinese
		 * @brief 优先选择集成 GPU，再按性能排序。
		 * @throws std::invalid_argument 枚举结果为空。
		 * \~
		 */
		PhysicalDevice const& PreferIntegrated() const;

		/**
		 * \~english
		 * @brief Prefers the largest reported dedicated memory size, then device type.
		 * @throws std::invalid_argument If the enumeration is empty.
		 * \~chinese
		 * @brief 优先选择报告的专用显存最大的适配器，再按设备类型排序。
		 * @throws std::invalid_argument 枚举结果为空。
		 * \~
		 */
		PhysicalDevice const& MostDedicatedMemory() const;

		/**
		 * \~english
		 * @brief Prefers the adapter that reports the most optional capabilities.
		 *
		 * Mesh shader, task shader, ray tracing pipeline, and acceleration structure
		 * capabilities are counted equally. Ties are broken by device type, then by
		 * dedicated memory; an exact tie keeps the first adapter in this enumeration.
		 * @throws std::invalid_argument If the enumeration is empty.
		 * \~chinese
		 * @brief 优先选择报告可选能力最多的适配器。
		 * 网格着色器、任务着色器、光线追踪管线和加速结构按等权计数。计数相同时，依次比较设备类型和专用显存。以上各项均相同时，保留枚举中的第一个适配器。
		 * @throws std::invalid_argument 枚举结果为空。
		 * \~
		 */
		PhysicalDevice const& MostFeatures() const;

		/**
		 * \~english
		 * @brief Selects the fastest adapter that reports every entry in @p required.
		 *
		 * Applies the BestPerformance() ranking to the adapters whose capabilities cover
		 * every requested flag.
		 * @throws std::invalid_argument If the enumeration is empty or no adapter reports
		 * every required capability.
		 * \~chinese
		 * @brief 在支持 @p required 内所有能力的适配器中选择性能最高的设备。
		 * 对满足全部能力要求的适配器使用 BestPerformance() 的排序规则。
		 * @throws std::invalid_argument 枚举结果为空，或所有适配器均缺少至少一项能力。
		 * \~
		 */
		PhysicalDevice const& BestPerformanceWith(
		    PhysicalDevice::Capabilities const& required
		) const;

		/**
		 * \~english
		 * @brief Prefers an adapter that reports @p vendor_id, then applies the performance ranking.
		 *
		 * Adapters that cannot report a vendor ID never match. When no adapter reports the
		 * requested vendor the result equals BestPerformance() instead of failing.
		 * @throws std::invalid_argument If the enumeration is empty.
		 * \~chinese
		 * @brief 优先选择报告的厂商 ID 为 @p vendor_id 的适配器，再按性能排序。
		 * 无法报告厂商 ID 的适配器无法匹配。找不到匹配项时返回 BestPerformance() 的结果。
		 * @throws std::invalid_argument 枚举结果为空。
		 * \~
		 */
		PhysicalDevice const& PreferVendor(std::uint32_t vendor_id) const;
	};

	/**
	 * \~english
	 * @brief Creation parameters carried by one RHI instance.
	 * \~chinese
	 * @brief RHI 实例的创建参数。
	 * \~
	 */
	struct InstanceDescriptor {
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
		log::Sink* sink = nullptr;
#if defined(__linux__) && !defined(__ANDROID__)
		/** @brief Selects EGL direct display for OpenGL using a DRM master file descriptor.
		 * The instance duplicates the descriptor and retains it for its lifetime. The host
		 * configures the output mode before presenting and retains DRM master permissions.
		 */
		std::optional<int> egl_drm_master_fd = std::nullopt;
#endif
	};

	/**
	 * \~english
	 * @brief Inline storage reserved for one backend's owned instance state.
	 * \~chinese
	 * @brief 为一个后端实例的自身状态预留的内联存储。
	 * \~
	 */
	inline constexpr std::size_t InstanceStateSize = 768u;

	/**
	 * \~english
	 * @brief Owns one rendering backend for the caller's lifetime.
	 *
	 * Construct it with the backend and the parameters the instance should keep, then
	 * enumerate adapters. Do not combine objects obtained from different instances.
	 * @note Moving an instance keeps its diagnostics registered; derive devices only
	 * after the instance reached its final address.
	 * \~chinese
	 * @brief 在调用方使用期间持有一个渲染后端。
	 * 使用后端和要保留的参数构造实例，再枚举适配器。配合使用的对象必须来自同一实例。
	 * @note 移动实例会保留诊断注册。实例到达最终地址后才可从中创建设备。
	 * \~
	 */
	class Instance {
	private:
		plastic::FastPimpl<struct InstanceImplementation, 768u> m_impl;

	public:
		/**
		 * \~english
		 * @brief Creates the backend instance and binds its cache root and diagnostics.
		 * @param backend A value returned by EnumerateBackends().
		 * @param descriptor Names, versions, cache root and Sink retained by this instance.
		 * @note OpenGL shares one process-wide native root; other backends create their own.
		 * \~chinese
		 * @brief 创建后端实例，并设置缓存根目录和诊断接收器。
		 * @param backend EnumerateBackends() 返回的后端之一。
		 * @param descriptor 实例保留的名称、版本、缓存根目录和 Sink。
		 * @note OpenGL 使用进程内共享的原生根对象，其他后端各自创建。
		 * \~
		 */
		Instance(Backend backend, InstanceDescriptor const& descriptor);
		Instance(Instance const&) = delete;
		Instance& operator=(Instance const&) = delete;
		Instance(Instance&& other) noexcept;
		Instance& operator=(Instance&& other) noexcept;
		~Instance();

		explicit operator bool() const noexcept;

		/**
		 * \~english
		 * Enumerates physical adapters exposed by this backend.
		 * \~chinese
		 * 枚举当前后端提供的物理适配器。
		 * \~
		 */
		PhysicalDevices EnumeratePhysicalDevices() const;

		/**
		 * \~english
		 * @brief Replaces the diagnostic Sink; null disables diagnostics.
		 * @param sink Borrowed and must remain alive while installed.
		 * @note Rebinding is safe while other threads log. The previous Sink must remain
		 * alive until no callback can still be using it.
		 * \~chinese
		 * @brief 替换诊断 Sink。传空指针关闭诊断。
		 * @param sink 借用的接收器，在安装期间须保持有效。
		 * @note 其他线程记录日志时仍可更换接收器。旧接收器须保留到所有可能访问它的回调结束。
		 * \~
		 */
		void RebindSink(log::Sink* sink) noexcept;
	};

	/**
	 * \~english
	 * Returns the backends compiled into the current FyuuRHI build.
	 * \~chinese
	 * 返回当前 FyuuRHI 构建包含的后端。
	 * \~
	 */
	std::span<Backend const> EnumerateBackends() noexcept;

} // namespace fyuu_rhi
