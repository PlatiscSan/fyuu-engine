module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <cstdint>

#include <vector>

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

	/** @brief Owns the adapters returned by an enumeration, with inline storage for OpenGL's single adapter. */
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

		/** @brief Selects an adapter by device type, then by dedicated memory.
		 * @return A reference to the selected device in this enumeration.
		 * @throws std::invalid_argument If the enumeration is empty.
		 */
		PhysicalDevice const& BestPerformance() const;

		/** @brief Prefers integrated GPUs, then applies the performance ranking.
		 * @throws std::invalid_argument If the enumeration is empty.
		 */
		PhysicalDevice const& PreferIntegrated() const;

		/** @brief Prefers the largest reported dedicated memory size, then device type.
		 * @throws std::invalid_argument If the enumeration is empty.
		 */
		PhysicalDevice const& MostDedicatedMemory() const;

		/** @brief Prefers the adapter that reports the most optional capabilities.
		 *
		 * Mesh shader, task shader, ray tracing pipeline, and acceleration structure
		 * capabilities are counted equally. Ties are broken by device type, then by
		 * dedicated memory; an exact tie keeps the first adapter in this enumeration.
		 * @throws std::invalid_argument If the enumeration is empty.
		 */
		PhysicalDevice const& MostFeatures() const;

		/** @brief Selects the fastest adapter that reports every entry in @p required.
		 *
		 * Applies the BestPerformance() ranking to the adapters whose capabilities cover
		 * every requested flag.
		 * @throws std::invalid_argument If the enumeration is empty or no adapter reports
		 * every required capability.
		 */
		PhysicalDevice const& BestPerformanceWith(
		    PhysicalDevice::Capabilities const& required
		) const;

		/** @brief Prefers an adapter that reports @p vendor_id, then applies the performance ranking.
		 *
		 * Adapters that cannot report a vendor ID never match. When no adapter reports the
		 * requested vendor the result equals BestPerformance() instead of failing.
		 * @throws std::invalid_argument If the enumeration is empty.
		 */
		PhysicalDevice const& PreferVendor(std::uint32_t vendor_id) const;
	};

	/** @brief Creation parameters carried by one RHI instance. */
	struct InstanceDescriptor {
		std::string_view application_name;
		Version application_version{};
		std::string_view engine_name;
		Version engine_version{};
		/// Explicit cache root; an empty path selects the platform default location.
		std::filesystem::path cache_root;
		log::Sink* sink = nullptr;
	};

	/** @brief Inline storage reserved for one backend's owned instance state. */
	inline constexpr std::size_t InstanceStateSize = 768u;

	/**
	 * @brief Owns one rendering backend for the caller's lifetime.
	 *
	 * Construct it with the backend and the parameters the instance should keep, then
	 * enumerate adapters. Do not combine objects obtained from different instances.
	 * @note Moving an instance keeps its diagnostics registered; derive devices only
	 * after the instance reached its final address.
	 */
	class Instance {
	private:
		plastic::FastPimpl<struct InstanceImplementation, 768u> m_impl;

	public:
		/** @brief Creates the backend instance and binds its cache root and diagnostics.
		 * @param backend A value returned by EnumerateBackends().
		 * @param descriptor Names, versions, cache root and Sink retained by this instance.
		 * @note OpenGL shares one process-wide native root; other backends create their own.
		 */
		Instance(Backend backend, InstanceDescriptor const& descriptor);
		Instance(Instance const&) = delete;
		Instance& operator=(Instance const&) = delete;
		Instance(Instance&& other) noexcept;
		Instance& operator=(Instance&& other) noexcept;
		~Instance();

		explicit operator bool() const noexcept;

		/// Enumerates physical adapters exposed by this backend.
		PhysicalDevices EnumeratePhysicalDevices() const;

		/** @brief Replaces the diagnostic Sink; null disables diagnostics.
		 * @param sink Borrowed and must remain alive while installed.
		 * @note Rebinding is safe while other threads log. The previous Sink must remain
		 * alive until no callback can still be using it.
		 */
		void RebindSink(log::Sink* sink) noexcept;
	};

	/// Returns the backends compiled into the current FyuuRHI build.
	std::span<Backend const> EnumerateBackends() noexcept;

} // namespace fyuu_rhi
