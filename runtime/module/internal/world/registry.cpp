module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <atomic>
#include <mutex>

#include <shared_mutex>
#include <unordered_map>

#include <filesystem>

#include <span>

#endif
#include <entt/entity/registry.hpp>
module fyuu_engine:world_registry;
import :geometry_catalog;
import :world_registration;
import :physics;
import :physics_runtime;
import :updates;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	static std::shared_mutex s_registry_ids_mutex;
	static std::unordered_map<std::uint64_t, Registry*> s_registry_ids;
	static std::atomic_uint64_t s_next_registry_id{1};

	/** @brief Stores the EnTT entities owned exclusively by one World.
	 * @note Placement handles and deferred work retain only the registry ID and resolve it while active.
	 * Its EnTT context owns the World subsystems and is populated before registration.
	 */
	struct Registry {
		std::uint64_t id = 0;
		std::atomic_size_t generation{0};
		std::atomic_uint64_t next_camera_id{1};
		std::atomic_uint64_t next_placement_id{1};
		std::mutex placement_mutex; ///< Protects placement lifetime, generation and access.
		entt::basic_registry<WorldEntity> entities;
		static_assert(std::atomic_size_t::is_always_lock_free);
		static_assert(std::atomic_uint64_t::is_always_lock_free);

		/** @brief Allocates an identity before publication; zero and the overflow sentinel are reserved. */
		static std::uint64_t AllocateID(std::atomic_uint64_t& counter) {
			auto value = counter.load(std::memory_order_relaxed);
			do {
				if (value == std::numeric_limits<std::uint64_t>::max()) {
					throw std::overflow_error{"World placement IDs exhausted"};
				}
			} while (!counter.compare_exchange_weak(value, value + 1, std::memory_order_relaxed));
			return value;
		}

		/** @brief Creates one component in pool storage and rolls back if initialization fails. */
		template <class Component, class Callable> WorldEntity Create(Callable const& Initialize) {
			std::lock_guard lock{placement_mutex};
			auto const entity = entities.create();
			try {
				auto& component = entities.emplace<Component>(entity);
				component.identity.entity = entity;
				component.identity.generation = generation.load(std::memory_order_acquire);
				Initialize(component);
				return entity;
			} catch (...) {
				entities.destroy(entity);
				throw;
			}
		}

		/** @brief Registers this World-owned registry and assigns its non-reused identity. */
		std::uint64_t Register() {
			auto next_id = s_next_registry_id.load(std::memory_order_relaxed);
			do {
				if (next_id == std::numeric_limits<std::uint64_t>::max()) {
					throw std::overflow_error{"World registry IDs exhausted"};
				}
			} while (!s_next_registry_id.compare_exchange_weak(
			    next_id, next_id + 1, std::memory_order_relaxed
			));
			std::unique_lock lock{s_registry_ids_mutex};
			id = next_id;
			s_registry_ids.emplace(id, this);
			return id;
		}

		/** @brief Publishes a static mesh with optional terrain data in one entity transaction. */
		WorldEntity CreateStatic(
		    Geometry const& geometry,
		    Transform const& transform,
		    TerrainPlacement* terrain = nullptr
		) {
			auto& catalog = entities.ctx().get<GeometryCatalog>();
			auto const source = AcquireGeometry(catalog, &geometry);
			return Create<StaticPlacement>([&](StaticPlacement& placement) {
				placement.identity.id = AllocateID(next_placement_id);
				placement.transform.store(transform, std::memory_order_relaxed);
				placement.geometry = source;
				if (terrain) {
					entities.emplace<TerrainPlacement>(
					    placement.identity.entity,
					    std::move(*terrain)
					);
				}
			});
		}

		/** @brief Removes one entity while excluding pool traversal. */
		void Remove(WorldEntity entity) noexcept {
			std::lock_guard lock{placement_mutex};
			entities.destroy(entity);
		}
		/** @brief Resolves a stable catalog entry.
		 * @note The caller must keep the Registry alive while using the entry. Published entries
		 * remain at stable addresses until the Registry is destroyed.
		 */
		GeometryEntry* FindGeometry(std::uint64_t entity) noexcept {
			auto* catalog = entities.ctx().find<GeometryCatalog>();
			if (!catalog) {
				return nullptr;
			}
			std::lock_guard lock{catalog->mutex};
			return catalog->entries.contains(entity) ? &catalog->entries.get(entity) : nullptr;
		}
		/** @brief Invalidates placements and bodies before the World destroys its storage. */
		void Invalidate() noexcept {
			generation.store(std::numeric_limits<std::size_t>::max(), std::memory_order_release);
			if (auto* physics = entities.ctx().find<WorldPhysics>()) {
				physics->Clear();
			}
		}

		/** @brief Reports whether a component belongs to the current World generation. */
		bool IsCurrent(PlacementIdentity const& identity) const noexcept {
			return identity.generation == generation.load(std::memory_order_acquire);
		}

		/** @brief Traverses stored components while holding the registry lock.
		 * @note The callback returns false to end traversal and must leave ECS structure unchanged.
		 */
		template <class... Components, class Callable> void Visit(Callable const& Operation) {
			std::lock_guard<std::mutex> lock{placement_mutex};
			auto view = std::as_const(entities).view<Components...>();
			for (auto entity : view) {
				if (!Operation(&view.template get<Components>(entity)...)) {
					break;
				}
			}
		}
	};
	struct RegistryAccess {
		std::shared_lock<std::shared_mutex> lock;
		Registry* registry;
		explicit operator bool() const noexcept {
			return registry != nullptr;
		}
		Registry* operator->() const noexcept {
			return registry;
		}
	};

	/** @brief Removes a registry identity before its World-owned storage is destroyed. */
	void UnregisterRegistry(std::uint64_t id) noexcept {
		std::unique_lock lock{s_registry_ids_mutex};
		s_registry_ids.erase(id);
	}

	/** @brief Holds a read lock while resolving a live World-owned registry identity. */
	RegistryAccess LockRegistry(std::uint64_t id) noexcept {
		std::shared_lock lock{s_registry_ids_mutex};
		auto const found = s_registry_ids.find(id);
		return {std::move(lock), found == s_registry_ids.end() ? nullptr : found->second};
	}

	/** @brief Resolves a placement and runs Operation while its World and component are pinned.
	 * @note With Required set to false, Operation receives null pointers when the placement is inactive.
	 * The callback must not reenter placement access or retain the borrowed pointers.
	 * @throws std::logic_error If a required placement is missing or inactive.
	 */
	template <class Component, bool Required = true, class Callable>
	auto WithPlacement(std::uint64_t registry_id, std::uint64_t entity, Callable const& Operation) {
		using Result = decltype(Operation(static_cast<Registry*>(nullptr), static_cast<Component*>(nullptr)));
		static_assert(!std::is_pointer_v<Result> && !std::is_reference_v<Result>);
		auto registry = LockRegistry(registry_id);
		if (registry) {
			std::lock_guard lock{registry->placement_mutex};
			auto* component = registry->entities.template try_get<Component>(
			    static_cast<WorldEntity>(entity)
			);
			if (component && registry->IsCurrent(component->identity)) {
				return Operation(registry.registry, component);
			}
		}
		if constexpr (Required) {
			throw std::logic_error{"Placement is empty or inactive"};
		} else {
			return Operation(nullptr, static_cast<Component*>(nullptr));
		}
	}

	/** @brief Creates World-owned ECS storage and initializes its context before publication.
	 * @note The caller serializes access to the owning World's Registry pointer.
	 */
	inline void AcquireRegistry(
	    std::unique_ptr<Registry>& head,
	    std::span<float const, 3> gravity,
	    UpdateWorker& updates,
	    std::filesystem::path const* record_directory
	) {
		if (head) {
			return;
		}
		auto candidate = std::make_unique<Registry>();
		auto& context = candidate->entities.ctx();
		context.emplace<GeometryCatalog>().record_directory = record_directory;
		if (updates.Enabled(Subsystem::Physics)) {
			context.emplace<WorldPhysics>(WorldPhysics::Create(updates, gravity));
		}
		candidate->Register();
		head = std::move(candidate);
	}

} // namespace fyuu_engine::world
