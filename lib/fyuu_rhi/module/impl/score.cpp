module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <cstdint>
#include <tuple>
#include <type_traits>

#include <optional>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :instance;
import :physical_device;

namespace {

	using Type = fyuu_rhi::PhysicalDevice::Info::Type;

	std::size_t PhysicalDeviceTypeScore(Type type) noexcept {
		switch (type) {
			case Type::DiscreteGPU:
				return 4u;
			case Type::IntegratedGPU:
				return 3u;
			case Type::CPU:
				return 2u;
			case Type::Virtual:
				return 1u;
			default:
				return 0u;
		}
	}

	/** @brief Counts the optional capabilities this adapter exposes through its backend. */
	std::size_t PhysicalDeviceCapabilityScore(
	    fyuu_rhi::PhysicalDevice::Capabilities const& capabilities
	) noexcept {
		std::size_t score = 0u;
		if (capabilities.mesh_shader) {
			++score;
		}
		if (capabilities.task_shader) {
			++score;
		}
		if (capabilities.ray_tracing_pipeline) {
			++score;
		}
		if (capabilities.acceleration_structure) {
			++score;
		}
		return score;
	}

	/** @brief Whether every requested capability is reported by the adapter. */
	bool HasCapabilities(
	    fyuu_rhi::PhysicalDevice::Capabilities const& reported,
	    fyuu_rhi::PhysicalDevice::Capabilities const& required
	) noexcept {
		return (!required.mesh_shader || reported.mesh_shader) &&
		    (!required.task_shader || reported.task_shader) &&
		    (!required.ray_tracing_pipeline || reported.ray_tracing_pipeline) &&
		    (!required.acceleration_structure || reported.acceleration_structure);
	}

	/** @brief Ranking shared by the strategies that order adapters by device type and memory. */
	struct PerformanceRank {
		auto operator()(fyuu_rhi::PhysicalDevice const& device) const {
			auto info = device.GetInfo();
			return std::pair{
			    PhysicalDeviceTypeScore(info.type),
			    info.dedicated_memory.value_or(0u)
			};
		}
	};

	/** @brief Eligibility filter that accepts every adapter, used by the unfiltered strategies. */
	struct AlwaysEligible {
		bool operator()(fyuu_rhi::PhysicalDevice const&) const noexcept {
			return true;
		}
	};

	/**
	 * @brief Ranks every eligible candidate once and keeps the first adapter on exact ties.
	 * @param IsEligibleDevice Skipped candidates are never ranked.
	 * @return The selected adapter, or nullptr when no candidate is eligible.
	 */
	template <class Rank, class IsEligible>
	fyuu_rhi::PhysicalDevice const* FindBest(
	    fyuu_rhi::PhysicalDevices const& devices,
	    Rank RankDevice,
	    IsEligible IsEligibleDevice
	) {
		fyuu_rhi::PhysicalDevice const* best = nullptr;
		std::optional<std::invoke_result_t<Rank&, fyuu_rhi::PhysicalDevice const&>> best_rank;
		for (auto const& device : devices) {
			if (!IsEligibleDevice(device)) {
				continue;
			}
			auto rank = RankDevice(device);
			if (!best_rank || rank > *best_rank) {
				best = &device;
				best_rank = std::move(rank);
			}
		}
		return best;
	}

	/** @brief FindBest() reporting both failure modes as std::invalid_argument. */
	template <class Rank, class IsEligible = AlwaysEligible>
	fyuu_rhi::PhysicalDevice const& SelectBest(
	    fyuu_rhi::PhysicalDevices const& devices,
	    Rank RankDevice,
	    IsEligible IsEligibleDevice = {},
	    char const* no_eligible = "No physical device in this enumeration is eligible"
	) {
		if (devices.empty()) {
			throw std::invalid_argument(
			    "Cannot select a physical device from an empty enumeration"
			);
		}
		auto const* best = FindBest(devices, RankDevice, IsEligibleDevice);
		if (!best) {
			throw std::invalid_argument(no_eligible);
		}
		return *best;
	}
} // namespace

namespace fyuu_rhi {

	PhysicalDevice const& PhysicalDevices::BestPerformance() const {
		return SelectBest(*this, PerformanceRank{});
	}

	PhysicalDevice const& PhysicalDevices::PreferIntegrated() const {
		return SelectBest(*this, [](PhysicalDevice const& device) {
			auto info = device.GetInfo();
			auto const score =
			    info.type == Type::IntegratedGPU ? 5u : PhysicalDeviceTypeScore(info.type);
			return std::pair{score, info.dedicated_memory.value_or(0u)};
		});
	}

	PhysicalDevice const& PhysicalDevices::MostDedicatedMemory() const {
		return SelectBest(*this, [](PhysicalDevice const& device) {
			auto info = device.GetInfo();
			return std::pair{info.dedicated_memory, PhysicalDeviceTypeScore(info.type)};
		});
	}

	PhysicalDevice const& PhysicalDevices::MostFeatures() const {
		return SelectBest(*this, [](PhysicalDevice const& device) {
			auto info = device.GetInfo();
			auto const capabilities = device.GetCapabilities();
			return std::tuple{
			    PhysicalDeviceCapabilityScore(capabilities),
			    PhysicalDeviceTypeScore(info.type),
			    info.dedicated_memory
			};
		});
	}

	PhysicalDevice const& PhysicalDevices::BestPerformanceWith(
	    PhysicalDevice::Capabilities const& required
	) const {
		return SelectBest(
		    *this,
		    PerformanceRank{},
		    [&required](PhysicalDevice const& device) {
			    return HasCapabilities(device.GetCapabilities(), required);
		    },
		    "No physical device in this enumeration reports the required capabilities"
		);
	}

	PhysicalDevice const& PhysicalDevices::PreferVendor(std::uint32_t vendor_id) const {
		auto const* preferred =
		    FindBest(*this, PerformanceRank{}, [vendor_id](PhysicalDevice const& device) {
			    return device.GetInfo().vendor_id == vendor_id;
		    });
		if (preferred) {
			return *preferred;
		}
		return SelectBest(*this, PerformanceRank{});
	}

} // namespace fyuu_rhi
