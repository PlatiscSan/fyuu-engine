module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstdint>

#include <array>
#include <map>
#include <unordered_map>

#include <atomic>
#include <mutex>

#include <variant>

#include <ranges>

#endif
#include <boost/scope/unique_resource.hpp>
#include <spdlog/fwd.h>
module fyuu_engine:render_cache;
import :render_submission;
import :renderer;
import :log;
import :world_registry;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Dispatches one selection alternative to its RHI ranking strategy. */
	struct DeviceSelector {
		fyuu_rhi::PhysicalDevices& devices;

		fyuu_rhi::PhysicalDevice const* operator()(
		    fyuu_engine::DeviceSelectionPolicy policy
		) const {
			switch (policy) {
				case fyuu_engine::DeviceSelectionPolicy::PreferPerformance:
					return &devices.BestPerformance();
				case fyuu_engine::DeviceSelectionPolicy::PreferIntegrated:
					return &devices.PreferIntegrated();
				case fyuu_engine::DeviceSelectionPolicy::MostDedicatedMemory:
					return &devices.MostDedicatedMemory();
				case fyuu_engine::DeviceSelectionPolicy::MostFeatures:
					return &devices.MostFeatures();
				default:
					throw std::invalid_argument{"Invalid device selection policy"};
			}
		}

		fyuu_rhi::PhysicalDevice const* operator()(
		    fyuu_engine::VendorPreference const& preference
		) const {
			return &devices.PreferVendor(preference.vendor_id);
		}

		fyuu_rhi::PhysicalDevice const* operator()(
		    fyuu_engine::CapabilityRequirement const& requirement
		) const {
			return &devices.BestPerformanceWith(requirement.required);
		}
	};
	/** @brief Applies the requested selection alternative to the backend's adapters. */
	fyuu_rhi::PhysicalDevice SelectPhysicalDevice(
	    fyuu_rhi::Instance& instance,
	    fyuu_engine::DeviceSelection const& selection
	) {
		auto devices = instance.EnumeratePhysicalDevices();
		if (devices.empty()) {
			throw std::runtime_error{"The requested backend exposes no physical device"};
		}
		auto const* selected = std::visit(DeviceSelector{devices}, selection);
		auto const index = static_cast<std::size_t>(selected - devices.data());
		return std::move(devices[index]);
	}
} // namespace

namespace fyuu_engine::rendering {
	/** @brief Stores one geometry ID and GPU binding until the serialized cache pump evicts it. */
	struct CachedMeshGroup {
		CachedMaterial* material; ///< Borrowed until material eviction removes this group.
		fyuu_rhi::PipelineResourceGroup group;
	};
	/** @brief Owns one immutable GPU geometry and the source identity that prevents metadata-address reuse. */
	struct CachedGeometry {
		GeometryID source;
		bool dynamic = false;
		DrawRange range{};
		std::size_t index_offset = 0;
		fyuu_rhi::Resource buffer;
		fyuu_rhi::Resource dynamic_source;
		fyuu_rhi::Resource skinning_source;
		std::size_t skinning_bytes = 0;
		std::uint64_t animation_id = 0;
		bool ready = false;
		/** @brief Requested GPU buffer bytes and last serialized submission using this entry. */
		std::size_t bytes = 0;
		std::size_t last_use = 0;
		std::size_t dynamic_vertices = 0;
		std::size_t dynamic_indices = 0;
		fyuu_rhi::Resource mesh_layout;
		bool mesh_layout_ready = false;
		std::vector<CachedMeshGroup> mesh_groups;
	};
	/** @brief Owns device, geometry buffers and a non-blocking queue for exclusive RHI graph ownership.
	 * @note This owner must remain stable across Renderer moves and while a completion resumes caller code.
	 * One allocation per Renderer owns actual GPU resources and pending work, not a callback-address wrapper.
	 * Cache entries and consumer links are accessed only by the submission pump; producers only push pending nodes.
	 */
	class GeometryCache {
	public:
		std::size_t m_renderer_id;
		log::RHISink m_rhi_sink; ///< Stable per-Renderer target; destroyed after every RHI object below.
		fyuu_rhi::Instance m_instance;
		fyuu_rhi::PhysicalDevice m_physical_device;
		fyuu_rhi::LogicalDevice m_device;
		fyuu_rhi::PhysicalDevice::Capabilities m_capabilities;
		std::map<GeometryID, CachedGeometry> m_entries;
		MaterialCache m_materials;
		TextureCache m_textures;
		std::atomic<Completion*> m_pending{nullptr};
		std::atomic<Completion*> m_completed{nullptr};
		std::atomic_size_t m_requests{0};
		Completion* m_ready = nullptr;
		bool m_busy = false;
		/** @brief Lazily created normal pipeline, returned by the active graph before the next submission. */
		fyuu_rhi::Pipeline m_normal_pipeline;
		fyuu_rhi::Pipeline m_shadow_pipeline;
		/** @brief Shadow attachments return from the active graph before the next submission. */
		fyuu_rhi::Resource m_shadow_color, m_shadow_depth;
		fyuu_rhi::View m_shadow_color_view, m_shadow_depth_view;
		fyuu_rhi::Sampler m_shadow_sampler;
		Matrix4 m_shadow_transform{};
		/** @brief Borrowed identities are invalidated before their owning cache entries are erased. */
		std::vector<std::pair<std::pair<std::uint64_t, std::uint64_t>, Matrix4>> m_shadow_casters;
		bool m_shadow_ready = false;
		std::array<fyuu_rhi::Pipeline, 2> m_dynamic_pipeline;
		/** @brief Retention budget excludes in-flight temporary resources and backend allocation overhead. */
		std::size_t m_budget;
		std::size_t m_submission = 0;
		/** @brief Removes material bindings before erasing their cached material. */
		MaterialCache::iterator EraseMaterial(MaterialCache::iterator material);
		/** @brief Invalidates a cached shadow map before its caster identity can be reused. */
		void RetireShadowCaster(
		    std::pair<std::uint64_t, std::uint64_t> const& geometry
		) noexcept;
		/** @brief Reclaims unused geometry and materials, then enforces the cache budget. */
		void PruneGeometry();
		/** @brief Removes the next queued render while the cache pump owns queue state. */
		Completion* Pop() noexcept;
		/** @brief Serializes cache ownership with requests and advances queued graph work. */
		void Pump() noexcept;
		static_assert(std::atomic<Completion*>::is_always_lock_free);
		static_assert(std::atomic_size_t::is_always_lock_free);
		GeometryCache(
		    std::shared_ptr<spdlog::sinks::sink> const& rhi_output,
		    std::size_t runtime_id,
		    std::size_t renderer_id,
		    fyuu_rhi::Backend backend,
		    fyuu_rhi::InstanceDescriptor const& descriptor,
		    DeviceSelection const& selection,
		    std::size_t budget
		) : m_renderer_id{renderer_id}, m_rhi_sink{runtime_id, renderer_id, rhi_output}, m_instance{backend, [&] {
			    auto configured = descriptor;
			    configured.sink = &m_rhi_sink;
			    return configured;
		    }()}, m_physical_device{SelectPhysicalDevice(m_instance, selection)}, m_device{[&] {
			    auto logical = m_physical_device.CreateLogicalDevice();
			    if (!logical) {
				    throw std::runtime_error{"RHI returned an empty logical device"};
			    }
			    return logical;
		    }()}, m_capabilities{m_physical_device.GetCapabilities()}, m_budget{budget} {
		}

	};

	MaterialCache::iterator GeometryCache::EraseMaterial(MaterialCache::iterator material) {
		for (auto& [entry, geometry] : m_entries) {
			std::erase_if(geometry.mesh_groups, [&](auto const& group) {
				return group.material == &material->second;
			});
		}
		return m_materials.erase(material);
	}

	void GeometryCache::RetireShadowCaster(
	    std::pair<std::uint64_t, std::uint64_t> const& geometry
	) noexcept {
		if (std::ranges::any_of(m_shadow_casters, [geometry](auto const& caster) {
			    return caster.first == geometry;
		    })) {
			m_shadow_ready = false;
			m_shadow_casters.clear();
		}
	}

	void GeometryCache::PruneGeometry() {
		for (auto it = m_materials.begin(); it != m_materials.end();) {
			if (!it->second.ready || it->second.last_use != m_submission) {
				it = EraseMaterial(it);
			} else {
				++it;
			}
		}
		auto EraseGeometry = [&](auto it) {
			RetireShadowCaster(it->second.source);
			return m_entries.erase(it);
		};
		for (auto it = m_entries.begin(); it != m_entries.end();) {
			if (!it->second.ready || (!it->second.dynamic && it->second.last_use != m_submission)) {
				it = EraseGeometry(it);
				continue;
			}
			if (it->second.dynamic) {
				auto registry = world::LockRegistry(it->first.first);
				if (!registry) {
					it = EraseGeometry(it);
					continue;
				}
				std::lock_guard lock{registry->placement_mutex};
				auto const placements = std::as_const(registry->entities).view<world::DynamicPlacement>();
				if (std::ranges::none_of(placements, [&](auto entity) {
					    auto const& placement = placements.template get<world::DynamicPlacement>(entity);
					    return registry->IsCurrent(placement.identity) &&
					        placement.geometry == it->first.second;
				    })) {
					it = EraseGeometry(it);
					continue;
				}
			}
			++it;
		}
		for (;;) {
			auto available = m_budget;
			bool exceeded = false;
			auto oldest = m_entries.end();
			auto oldest_material = m_materials.end();
			for (auto it = m_materials.begin(); it != m_materials.end(); ++it) {
				if (oldest_material == m_materials.end() ||
				    it->second.last_use < oldest_material->second.last_use) {
					oldest_material = it;
				}
			}
			for (auto it = m_textures.begin(); it != m_textures.end();) {
				if (auto texture = it->second.lock()) {
					auto bytes = texture->source.pixels.size();
					if (bytes > available) {
						exceeded = true;
					} else {
						available -= bytes;
					}
					++it;
				} else {
					it = m_textures.erase(it);
				}
			}
			for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
				if (it->second.dynamic) {
					continue;
				}
				if (oldest == m_entries.end() || it->second.last_use < oldest->second.last_use) {
					oldest = it;
				}
				if (it->second.bytes > available) {
					exceeded = true;
				} else {
					available -= it->second.bytes;
				}
			}
			if (!exceeded) {
				break;
			}
			if (oldest_material != m_materials.end() &&
			    (oldest == m_entries.end() ||
			     oldest_material->second.last_use <= oldest->second.last_use)) {
				EraseMaterial(oldest_material);
			} else {
				EraseGeometry(oldest);
			}
		}
	}
} // namespace fyuu_engine::rendering
