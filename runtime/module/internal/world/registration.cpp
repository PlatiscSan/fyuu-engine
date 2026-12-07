module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <cstdint>

#include <atomic>
#endif
#include <entt/entity/entity.hpp>
module fyuu_engine:world_registration;
import :geometry_catalog;
import :world_types;
import :materials;
import :physics;
import :animation;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	struct ArchiveContext;
	class ArchiveWriter;

	/** @brief Uses a 32-bit entity index and a 32-bit recycling version. */
	enum class WorldEntity : std::uint64_t {};

	/** @brief Identifies a placement independently of the reusable EnTT entity number.
	 * @note Pool pages are small so a World pays for storage only as each placement type is used.
	 * EnTT requires the spelling `page_size` to customize a component's page size.
	 */
	struct PlacementIdentity {
		static constexpr std::size_t page_size = 16;
		static constexpr bool in_place_delete =
		    true; ///< EnTT keeps live component addresses stable.
		WorldEntity entity = static_cast<WorldEntity>(entt::null);
		std::size_t generation = 0;
		std::uint64_t id = 0;
	};

	/** @brief Instance state stored directly in the static geometry component pool. */
	struct StaticPlacement {
		static constexpr auto page_size = PlacementIdentity::page_size;
		static constexpr auto in_place_delete = PlacementIdentity::in_place_delete;
		PlacementIdentity identity;
		std::atomic<Transform> transform{};
		std::atomic_bool visible{true};
		GeometryEntity geometry = static_cast<GeometryEntity>(entt::null);
		MaterialDescriptor material{};
		std::size_t material_hash = 0;
		RigidBody rigid_body;
		AnimationBinding motion;
		/** @brief Adds this placement's retained resources to a World archive. */
		void CollectArchiveResources(Registry* registry, ArchiveContext& archive) const;
		/** @brief Encodes this placement's current state. */
		void WriteArchive(ArchiveWriter& writer, ArchiveContext& archive) const;
		/** @brief Resolves this placement's playback or rigid-body transform. */
		Transform ReadTransform() const {
			if (motion) {
				return motion.ReadTransform();
			}
			auto value = transform.load(std::memory_order_acquire);
			if (rigid_body) {
				auto const pose = rigid_body.GetTransform();
				value.position = pose.position;
				value.rotation = pose.rotation;
			}
			return value;
		}
	};

	/** @brief Instance state and deformation binding for dynamic geometry. */
	struct DynamicPlacement {
		static constexpr auto page_size = PlacementIdentity::page_size;
		static constexpr auto in_place_delete = PlacementIdentity::in_place_delete;
		PlacementIdentity identity;
		std::atomic<Transform> transform{};
		std::atomic_bool visible{true};
		GeometryEntity geometry = static_cast<GeometryEntity>(entt::null);
		MaterialDescriptor material{};
		std::size_t material_hash = 0;
		RigidBody rigid_body;
		AnimationBinding animation;
		AnimationBinding motion;
		/** @brief Adds this placement's retained resources to a World archive. */
		void CollectArchiveResources(ArchiveContext& archive) const;
		/** @brief Encodes this placement's current state. */
		void WriteArchive(Registry* registry, ArchiveWriter& writer, ArchiveContext& archive) const;
		/** @brief Resolves this placement's playback or rigid-body transform. */
		Transform ReadTransform() const {
			if (motion) {
				return motion.ReadTransform();
			}
			auto value = transform.load(std::memory_order_acquire);
			if (rigid_body) {
				auto const pose = rigid_body.GetTransform();
				value.position = pose.position;
				value.rotation = pose.rotation;
			}
			return value;
		}
	};

	/** @brief Authored camera state and optional motion binding. */
	struct CameraPlacement {
		static constexpr auto page_size = PlacementIdentity::page_size;
		static constexpr auto in_place_delete = PlacementIdentity::in_place_delete;
		PlacementIdentity identity;
		std::atomic<Vector3> position{};
		std::atomic<Quaternion> rotation{Quaternion{0, 0, 0, 1}};
		std::atomic<CameraProjection> projection{};
		std::atomic_bool active{false};
		AnimationBinding motion;
		/** @brief Encodes this placement's current state. */
		void WriteArchive(ArchiveWriter& writer, ArchiveContext& archive) const;
		/** @brief Resolves camera playback while preserving its authored projection. */
		Camera ReadCamera() const {
			if (motion) {
				auto const transform = motion.ReadTransform();
				return {transform.position, transform.rotation, projection.load()};
			}
			return {position.load(), rotation.load(), projection.load()};
		}
	};

	/** @brief Authored light state and optional motion binding. */
	struct LightPlacement {
		static constexpr auto page_size = PlacementIdentity::page_size;
		static constexpr auto in_place_delete = PlacementIdentity::in_place_delete;
		PlacementIdentity identity;
		std::atomic<Vector3> position{};
		std::atomic<Quaternion> rotation{Quaternion{0, 0, 0, 1}};
		std::atomic<LightSource> source{};
		std::atomic_bool enabled{true};
		AnimationBinding motion;
		/** @brief Encodes this placement's current state. */
		void WriteArchive(ArchiveWriter& writer, ArchiveContext& archive) const;
		/** @brief Resolves this light's authored or animated orientation. */
		Quaternion ReadRotation() const {
			return motion ? motion.ReadTransform().rotation : rotation.load();
		}
	};

	/** @brief Editable terrain data associated with the persistent ID of its static mesh. */
	struct TerrainPlacement {
		static constexpr auto page_size = PlacementIdentity::page_size;
		static constexpr auto in_place_delete = PlacementIdentity::in_place_delete;
		Terrain terrain;
		float size = 0;
		/** @brief Encodes the terrain mesh ID and authored terrain data. */
		void WriteArchive(std::uint64_t mesh_id, ArchiveWriter& writer) const;
	};

} // namespace fyuu_engine::world
