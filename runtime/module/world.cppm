module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <mutex>

#include <vector>

#include <cstdint>

#include <type_traits>

#include <array>

#include <atomic>

#include <optional>

#include <variant>

#include <filesystem>

#include <span>

#include <coroutine>
#endif
export module fyuu_engine:world;
export import :world_types;
export import :environment;
export import :materials;
export import :physics;
export import :animation;
import :renderer;
#if defined(__cpp_lib_modules)
import std;
#endif
namespace fyuu_engine::world {
	struct Registry;
	struct StaticPlacement;
	struct DynamicPlacement;
	struct CameraPlacement;
	struct LightPlacement;
	class ArchiveReader;
	class ArchiveWriter;
	struct ArchiveContext;
	struct RenderSnapshot;
} // namespace fyuu_engine::world

namespace fyuu_engine::rendering {
	class GeometryCache;
} // namespace fyuu_engine::rendering

export namespace fyuu_engine {
	class Runtime;
	class UpdateWorker;
	class WorldSerialization;
	class PlacedStaticGeometry;
	class PlacedTerrain;
	class PlacedDynamicGeometry;
	class PlacedCamera;
	class PlacedLight;
	struct WorldInstance;
	/** @brief Owns entity component storage and retained geometry metadata.
	 * @note Creating/removing separate placements, attribute updates and Clear may run concurrently.
	 * Finish World and placement operations before moving or destroying the World. Destroying or
	 * replacing it unregisters the registry ID and invalidates its placements.
	 */
	class World {
	private:
		std::atomic<Vector3> m_gravity;
		Environment m_environment;
		mutable std::mutex
		    m_registry_mutex; ///< Serializes Registry access with World moves and destruction.
		std::unique_ptr<world::Registry> m_registry; ///< Sole owner of this World's Registry.
		/** @brief Immutable square chunk edge in world units; each origin denotes the square's world-space center. */
		float m_chunk_size;
		/** @brief Borrowed update worker owned by the constructing Runtime. */
		UpdateWorker* m_updates = nullptr;
		std::filesystem::path const* m_record_directory = nullptr; ///< Borrows the Runtime's geometry cache path.
		/** @brief Tests whether this World still owns its state. */
		bool IsValid() const noexcept;
		/** @brief Creates and initializes the Registry; the caller must hold m_registry_mutex. */
		void EnsureRegistryLocked();
		/** @brief Invokes Function with the nullable Registry while holding m_registry_mutex.
		 * @param Function Operation to execute with the borrowed Registry pointer.
		 * @return The operation result.
		 * @note The result cannot be a pointer or reference; do not retain the callback's Registry pointer.
		 */
		template <class Callable> auto WithRegistry(Callable const& Function) const {
			using Result = decltype(Function(m_registry.get()));
			static_assert(!std::is_pointer_v<Result> && !std::is_reference_v<Result>);
			std::lock_guard lock{m_registry_mutex};
			return Function(m_registry.get());
		}
		/** @brief Ensures the Registry exists, then invokes Function while holding m_registry_mutex.
		 * @param Function Operation to execute with the borrowed Registry pointer.
		 * @return The operation result.
		 * @throws std::logic_error If this World has no Runtime update worker.
		 * @note The result cannot be a pointer or reference; do not retain the callback's Registry pointer.
		 */
		template <class Callable> auto WithRegistryOrCreate(Callable const& Function) {
			using Result = decltype(Function(m_registry.get()));
			static_assert(!std::is_pointer_v<Result> && !std::is_reference_v<Result>);
			std::lock_guard lock{m_registry_mutex};
			EnsureRegistryLocked();
			return Function(m_registry.get());
		}

	public:
		/** @brief Reads a registered camera for render admission; inactive cameras have no render input. */
		std::optional<Camera> ReadRenderCamera(std::uint64_t camera_id) const;
		/** @brief Captures validated, retained draw input and consumes pending dynamic uploads transactionally.
		 * @note Exclude placement moves, destruction and rebinding until return. The snapshot borrows no placement.
		 */
		world::RenderSnapshot CaptureRenderSnapshot(RendererID renderer_id) const;
		/** @brief Encodes a complete current-format archive while World and placement mutations are stopped. */
		std::vector<std::byte> SerializeBytes(std::span<std::byte const> editor_data) const;
		/** @brief Initializes a World with services from its Runtime.
		 * @param updates Runtime update worker, borrowed for the lifetime of the World.
		 * @param record_directory Runtime cache path, borrowed for the lifetime of the World.
		 * @param gravity Initial acceleration along the three world axes.
		 * @param environment Initial scene lighting environment.
		 * @param chunk_size Finite positive edge length of each square chunk in world units.
		 */
		explicit World(
		    UpdateWorker& updates,
		    std::filesystem::path const& record_directory,
		    std::span<float const, 3> gravity = Vector3{0, 0, -9.81f},
		    Environment const& environment = Environment{},
		    float chunk_size = 32.0f
		);
		World(World const&) = delete;
		World& operator=(World const&) = delete;
		World(World&& other) noexcept;
		World& operator=(World&& other) noexcept;
		~World() noexcept;
		/** @brief Reports whether this World still owns its state after movement. */
		explicit operator bool() const noexcept;

		/** @brief Returns the creation-time square chunk edge in world units.
         * @note A chunk origin is the square's center expressed directly in world coordinates.
         * In world XY, an edge of 2 gives neighboring origins (0,0), (2,0), (4,0).
         * Their respective square bounds are [-1,1]x[-1,1], [1,3]x[-1,1], [3,5]x[-1,1].
         * Origins themselves are the lookup coordinates; Z is ignored for this horizontal partition.
         */
		float GetChunkSize() const;
		Vector3 GetGravity() const;
		/** @brief Borrows environment data until replacement, movement or destruction.
		 * @note Serialize environment access and replacement with rendering, serialization and World movement.
		 */
		Environment const& GetEnvironment() const;
		void SetGravity(std::span<float const, 3> gravity);
		/** @brief Validates and copies the environment; failure preserves the previous value.
		 * @note Stop concurrent environment reads, rendering and serialization until return.
		 */
		void SetEnvironment(Environment const& environment);
		/** @brief Atomically invalidates placements; geometry entries remain until World destruction. */
		void Clear();
		/** @brief Creates a body in this World's collision simulation; requires the Physics subsystem.
         * @note Body handles survive World moves and become inactive on Clear. They retain the physics state they use.
         */
		RigidBody CreateRigidBody(RigidBodyDescriptor const& descriptor);
		/** @brief Prepares asynchronous serialization of environment, geometry, materials, textures, placements and retained animation playback.
		 * @note Stop World and placement mutations and material rebinding until the external co_await completes.
		 * @note Dynamic geometry exports its immutable creation source and capacities, never a snapshot of current GPU deformation.
		 * Clips, players and bindings are deduplicated. Playback may keep sampling; serialize player control changes with this operation.
		 * @param editor_data Optional opaque editor source, copied into the operation before return.
		 */
		WorldSerialization Serialize(std::span<std::byte const> editor_data = {}) const;
		/** @brief Validates current-format bytes and constructs placement owners with shared background animation playback.
		 * @note Animated archives require the Animation subsystem; optional Physics enables stored rig simulation.
		 * Playback resumes only after validation. Rig physics starts from the saved animation time, with reset velocities.
		 * @param updates Runtime update worker borrowed by the loaded World.
		 * @param record_directory Runtime cache path borrowed by the loaded World.
		 * @param bytes Contents of the World archive.
		 * @param read_editor_data Copies the archive's editor data into the result when true.
		 * @return The loaded World and its placement owners.
		 */
		static WorldInstance Deserialize(
		    UpdateWorker& updates,
		    std::filesystem::path const& record_directory,
		    std::span<std::byte const> bytes,
		    bool read_editor_data = false
		);
		/** @brief Places geometry with a reusable rendering source in the World.
		 * @param geometry Model-space vertex streams borrowed during this call.
		 * @param transform Initial world-space pose and local-axis scale.
		 * @return The owner of the geometry's placement registration.
		 */
		PlacedStaticGeometry PlaceStaticGeometry(
		    Geometry const& geometry,
		    Transform const& transform = {}
		);
		/** @brief Creates independently mutable geometry and verifies a disk-backed immutable creation source.
		 * @note Per-frame updates only change GPU contents and pending uploads, never the saved creation source.
		 * @throws std::runtime_error If initial source storage or verification fails.
		 */
		PlacedDynamicGeometry PlaceDynamicGeometry(
		    DynamicGeometryDescriptor const& descriptor,
		    Transform const& transform = {}
		);
		PlacedCamera PlaceCamera(Camera const& camera = {});
		/** @brief Places control-point terrain at a square's world-space center. */
		PlacedTerrain PlaceTerrain(std::span<float const, 2> center, Terrain const& terrain);
		/** @brief Generates continuous, seeded terrain and places its internally interpolated mesh. */
		PlacedTerrain PlaceTerrain(
		    std::span<float const, 2> center,
		    TerrainGenerationOptions const& options
		);
		PlacedLight PlaceLight(
		    LightSource const& source,
		    std::span<float const, 3> position = Vector3{},
		    std::span<float const, 4> rotation = Quaternion{0, 0, 0, 1}
		);
	};
	/** @brief Single-use lazy serialization task executed on TBB when externally awaited.
	 * @note Keep the World, placements, awaiting coroutine and this operation alive and unmoved until completion.
	 * Stop mutations until completion. Continuations resume on the TBB worker; discarding an unawaited task does no work.
	 * Finish outstanding tasks before Runtime shutdown. No Renderer is required.
	 */
	class WorldSerialization {
	private:
		World const* m_world;
		std::vector<std::byte> m_editor_data;
		std::vector<std::byte> m_result;
		std::exception_ptr m_error;
		bool m_started = false;
		bool m_completed = false;
		bool m_consumed = false;
		/** @brief Only the World serialization factory may bind this lazy task to a borrowed World;
		 * direct construction would bypass admission through the owning World API.
		 */
		friend WorldSerialization World::Serialize(std::span<std::byte const> editor_data) const;
		explicit WorldSerialization(World const* world, std::span<std::byte const> editor_data);

	public:
		WorldSerialization(WorldSerialization const&) = delete;
		WorldSerialization& operator=(WorldSerialization const&) = delete;
		WorldSerialization(WorldSerialization&& other);
		WorldSerialization& operator=(WorldSerialization&& other) = delete;
		bool await_ready() const noexcept;
		void await_suspend(std::coroutine_handle<> Continuation);
		std::vector<std::byte> await_resume();
	};
	/** @brief Owns one entity with fixed-center terrain and a renderable mesh.
	 * @note Finish accesses before moving or destroying this object. SetTerrain and material changes require stable render input.
	 */
	class PlacedTerrain {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/** @brief The authoring factory validates the World square and establishes both mesh and terrain ownership;
		 * changing an existing terrain cannot create its registration.
		 */
		friend PlacedTerrain World::PlaceTerrain(
		    std::span<float const, 2> center,
		    Terrain const& terrain
		);
		/** @brief The generation factory transfers its generated control points into the same validated placement;
		 * no public mutation may bind an unregistered terrain to a World.
		 */
		friend PlacedTerrain World::PlaceTerrain(
		    std::span<float const, 2> center,
		    TerrainGenerationOptions const& options
		);
		PlacedTerrain(
		    World* world,
		    std::uint64_t registry_id,
		    std::span<float const, 2> center,
		    Terrain const& terrain
		);
		/** @brief Consumes generated authoring data without allocating a duplicate control-point copy. */
		PlacedTerrain(
		    World* world,
		    std::uint64_t registry_id,
		    std::span<float const, 2> center,
		    Terrain&& terrain
		);
		/** @brief Adopts the mesh entity after its terrain component has been restored. */
		PlacedTerrain(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/** @brief Retires the entity and both of its components. */
		void Unregister() noexcept;

	public:
		PlacedTerrain() noexcept;
		/** @brief Restores authoring data around exactly one validated archived mesh and transfers its owner. */
		static PlacedTerrain ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive,
		    std::vector<PlacedStaticGeometry>& objects
		);
		PlacedTerrain(PlacedTerrain const&) = delete;
		PlacedTerrain& operator=(PlacedTerrain const&) = delete;
		PlacedTerrain(PlacedTerrain&& other) noexcept;
		PlacedTerrain& operator=(PlacedTerrain&& other) noexcept;
		~PlacedTerrain() noexcept;
		/** @brief Returns the persistent placement identity, or zero after retirement. */
		std::uint64_t GetID() const noexcept;
		/** @brief Returns the fixed world-space XY center. */
		std::array<float, 2> GetCenter() const;
		/** @brief Copies the current terrain authoring data. */
		Terrain GetTerrain() const;
		/** @brief Rebuilds the mesh transactionally, preserving identity, center, visibility and material. */
		void SetTerrain(Terrain const& terrain);
		/** @brief Updates visibility without replacing the terrain source. */
		void SetVisible(bool value);
		/** @brief Reports visibility; inactive placements are invisible. */
		bool IsVisible() const noexcept;
		/** @brief Sets the material for future submissions, reusing compatible texture storage. */
		void SetMaterial(MaterialDescriptor const& material);
		/** @brief Restores the default renderer material. */
		void ClearMaterial();
		/** @brief Copies the retained material; an empty value denotes the default material. */
		MaterialDescriptor GetMaterial() const;
	};
	/** @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 */
	class PlacedStaticGeometry {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/** @brief Only the owning World's placement factory may attach geometry to its live registry;
		 * ordinary setters cannot establish registration and geometry ownership atomically.
		 */
		friend PlacedStaticGeometry World::PlaceStaticGeometry(
		    Geometry const& geometry,
		    Transform const& transform
		);
		/** @brief Lets the archive attach validated terrain to this mesh and transfer its sole entity owner. */
		friend PlacedTerrain PlacedTerrain::ReadArchive(
		    World*,
		    world::ArchiveReader&,
		    world::ArchiveContext&,
		    std::vector<PlacedStaticGeometry>&
		);
		/** @brief Adopts a placement component already created by the World factory. */
		PlacedStaticGeometry(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/** @brief Releases this object's registration and resources during destruction or ownership transfer. */
		void Unregister() noexcept;

	public:
		PlacedStaticGeometry() noexcept;
		/** @brief Restores validated current-format state and persistent identity through the World's placement factory. */
		static PlacedStaticGeometry ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/** @brief Validates and replaces immutable geometry, preserving identity, transform, material and bindings.
		 * @note Serialize replacement with render admission and accesses to this placement.
		 */
		void SetGeometry(Geometry const& geometry);
		/** @brief Returns this placement's persistent World identity, or zero when inactive. */
		std::uint64_t GetID() const noexcept;
		/** @brief Copies the retained transform binding; an empty value means no background motion. */
		AnimationBinding GetTransformAnimation() const;
		/** @brief Retains background placement playback; pass an empty binding to keep the last sampled transform. */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedStaticGeometry(PlacedStaticGeometry const&) = delete;
		PlacedStaticGeometry& operator=(PlacedStaticGeometry const&) = delete;
		/** @brief Transfers entity ownership without relocating its component. */
		PlacedStaticGeometry(PlacedStaticGeometry&& other) noexcept;
		PlacedStaticGeometry& operator=(PlacedStaticGeometry&& other) noexcept;
		~PlacedStaticGeometry() noexcept;
		/** @brief Reads the active placement position. */
		Vector3 GetPosition() const;
		/** @brief Reads the completed physics pose when bound, preserving visual scale. */
		Transform GetTransform() const;
		/** @brief Creates and selects a body at this placement's pose; shape dimensions ignore visual scale.
		 * @note Serialize binding changes with Render admission and World::Clear.
		 */
		RigidBody CreateRigidBody(RigidBodyDescriptor const& descriptor);
		/** @brief Keeps the completed pose and releases this placement's body binding. */
		void ClearRigidBody();
		/** @brief Validates and updates the active placement attribute. */
		void SetPosition(std::span<float const, 3> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetRotation(std::span<float const, 4> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetScale(std::span<float const, 3> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetVisible(bool value);
		/** @brief Reads the placement visibility flag. */
		bool IsVisible() const noexcept;
		/** @brief Sets the material for future submissions, reusing compatible texture storage.
		 * @note Serialize with Render admission and accesses to this placement.
		 */
		void SetMaterial(MaterialDescriptor const& material);
		/** @brief Restores the default renderer material; already submitted draws retain their material. */
		void ClearMaterial();
		/** @brief Copies the bound material identity; an empty value denotes the default renderer material. */
		MaterialDescriptor GetMaterial() const;
	};
	/** @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 */
	class PlacedDynamicGeometry {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/** @brief Only the owning World's placement factory may create fixed-capacity source storage and registration;
		 * geometry updates require an already registered, live placement.
		 */
		friend PlacedDynamicGeometry World::PlaceDynamicGeometry(
		    DynamicGeometryDescriptor const& descriptor,
		    Transform const& transform
		);
		PlacedDynamicGeometry(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/** @brief Releases this object's registration and resources during destruction or ownership transfer. */
		void Unregister() noexcept;

	public:
		PlacedDynamicGeometry() noexcept;
		/** @brief Restores validated current-format state and persistent identity through the World's placement factory. */
		static PlacedDynamicGeometry ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/** @brief Returns this placement's persistent World identity, or zero when inactive. */
		std::uint64_t GetID() const noexcept;
		/** @brief Copies the retained transform binding; an empty value means no background motion. */
		AnimationBinding GetTransformAnimation() const;
		/** @brief Retains background placement playback independently of skeletal deformation. */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedDynamicGeometry(PlacedDynamicGeometry const&) = delete;
		PlacedDynamicGeometry& operator=(PlacedDynamicGeometry const&) = delete;
		/** @brief Transfers entity ownership without relocating its component. */
		PlacedDynamicGeometry(PlacedDynamicGeometry&& other) noexcept;
		PlacedDynamicGeometry& operator=(PlacedDynamicGeometry&& other) noexcept;
		~PlacedDynamicGeometry() noexcept;
		/** @brief Reads the active placement position. */
		Vector3 GetPosition() const;
		/** @brief Reads the completed physics pose when bound, preserving visual scale. */
		Transform GetTransform() const;
		/** @brief Creates and selects a body at this placement's pose in the World's collision world.
		 * @note Serialize binding changes with Render admission and World::Clear.
		 */
		RigidBody CreateRigidBody(RigidBodyDescriptor const& descriptor);
		/** @brief Keeps the completed pose and releases this placement's body binding. */
		void ClearRigidBody();
		/** @brief Binds weights for every vertex-capacity slot. Serialize binding changes with Render admission. */
		void SetAnimation(AnimationBinding const& binding);
		/** @brief Restores undeformed source vertices on the next Render. */
		void ClearAnimation();
		/** @brief Copies the retained skeletal binding, allowing control of restored playback. */
		AnimationBinding GetAnimation() const;
		/** @brief Validates and updates the active placement attribute. */
		void SetPosition(std::span<float const, 3> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetRotation(std::span<float const, 4> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetScale(std::span<float const, 3> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetVisible(bool value);
		/** @brief Reads the placement visibility flag. */
		bool IsVisible() const noexcept;
		/** @brief Sets the material for future submissions, reusing compatible texture storage.
		 * @note Serialize with Render admission and accesses to this placement.
		 */
		void SetMaterial(MaterialDescriptor const& material);
		/** @brief Restores the default renderer material; already submitted draws retain their material. */
		void ClearMaterial();
		/** @brief Copies the bound material identity; an empty value denotes the default renderer material. */
		MaterialDescriptor GetMaterial() const;
		/** @brief Copies complete attribute elements before return; the next Render observes this version.
		 * @note Serialize updates and Render admission for this object; GPU executions may remain in flight. Render transfers pending uploads into its ordered submission.
		 * The first Renderer owns GPU contents; call RestoreInitialGeometry() before using another Renderer to reload the creation source.
		 * @throws std::invalid_argument If the attribute is absent, its bytes are incomplete or values are invalid.
		 * @throws std::out_of_range If the update exceeds vertex capacity.
		 */
		void UpdateVertices(
		    GeometryAttribute attribute,
		    std::span<std::byte const> data,
		    std::size_t first_vertex = 0
		);
		/** @brief Copies indices within fixed capacity; all indices must address active vertices. */
		void UpdateIndices(std::span<std::uint32_t const> indices, std::size_t first_index = 0);
		/** @brief Selects active vertices within the fixed capacity; triangles referencing inactive vertices are omitted on the GPU. */
		void SetVertexCount(std::size_t count);
		/** @brief Recreates geometry from its immutable creation source, releasing its previous Renderer association.
		 * @note Restores initial streams, indices and capacities; pending and GPU-only edits are discarded.
		 * Transform, material, visibility and placement registration are preserved. Stop render admission and updates until return.
		 */
		void RestoreInitialGeometry();
		/** @brief Replaces complete geometry and its immutable serialization source within the existing capacities.
         * @note Preserves placement identity, transform, material and bindings. Stop render admission and updates until return.
         * Previous submissions retain their resources. Failure leaves this placement unchanged.
         * @throws std::invalid_argument If capacities differ or the geometry is invalid.
         */
		void SetGeometry(DynamicGeometryDescriptor const& descriptor);
		/** @brief Selects initialized indices within the fixed index capacity. */
		void SetIndexCount(std::size_t count);
	};
	/** @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 */
	class PlacedCamera {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/** @brief Only the World camera factory may allocate a camera identity and registration together;
		 * camera edits cannot establish World membership.
		 */
		friend PlacedCamera World::PlaceCamera(Camera const& camera);
		/** @brief Adopts a camera component already created by the World factory. */
		PlacedCamera(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/** @brief Releases this object's registration and resources during destruction or ownership transfer. */
		void Unregister() noexcept;

	public:
		PlacedCamera() noexcept;
		/** @brief Restores validated current-format state and persistent identity through the World's placement factory. */
		static PlacedCamera ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/** @brief Copies the retained transform binding; an empty value means no background motion. */
		AnimationBinding GetTransformAnimation() const;
		/** @brief Animates camera position and rotation; projection remains authored separately. */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedCamera(PlacedCamera const&) = delete;
		PlacedCamera& operator=(PlacedCamera const&) = delete;
		/** @brief Transfers entity ownership without relocating its component. */
		PlacedCamera(PlacedCamera&& other) noexcept;
		PlacedCamera& operator=(PlacedCamera&& other) noexcept;
		~PlacedCamera() noexcept;
		/** @brief Activates this camera independently of other cameras in its World. */
		void Activate();
		/** @brief Deactivates this camera without affecting other cameras. */
		void Deactivate() noexcept;
		/** @brief Reports whether this camera is activated and belongs to the current World generation. */
		[[nodiscard]] bool IsActive() const noexcept;
		/** @brief Returns the World-assigned runtime ID; zero denotes an empty or invalidated camera. */
		[[nodiscard]] std::uint64_t GetID() const noexcept;
		/** @brief Reads the active placement position. */
		Vector3 GetPosition() const;
		/** @brief Validates and updates the active placement attribute. */
		void SetPosition(std::span<float const, 3> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetRotation(std::span<float const, 4> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetProjection(CameraProjection const& projection);
		/** @brief Copies camera pose and projection for inspection. */
		Camera GetCamera() const;
	};
	/** @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 */
	class PlacedLight {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/** @brief Only the World light factory may allocate a placement identity and registration together;
		 * light setters operate only after membership has been established.
		 */
		friend PlacedLight World::PlaceLight(
		    LightSource const& source,
		    std::span<float const, 3> position,
		    std::span<float const, 4> rotation
		);
		PlacedLight(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/** @brief Releases this object's registration and resources during destruction or ownership transfer. */
		void Unregister() noexcept;

	public:
		PlacedLight() noexcept;
		/** @brief Restores validated current-format state and persistent identity through the World's placement factory. */
		static PlacedLight ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/** @brief Returns this placement's persistent World identity, or zero when inactive. */
		std::uint64_t GetID() const noexcept;
		/** @brief Reads one coherent animated light pose; scale is always one. */
		Transform GetTransform() const;
		/** @brief Copies the retained transform binding; an empty value means no background motion. */
		AnimationBinding GetTransformAnimation() const;
		/** @brief Animates light position and rotation; emission remains authored separately. */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedLight(PlacedLight const&) = delete;
		PlacedLight& operator=(PlacedLight const&) = delete;
		/** @brief Transfers entity ownership without relocating its component. */
		PlacedLight(PlacedLight&& other) noexcept;
		PlacedLight& operator=(PlacedLight&& other) noexcept;
		~PlacedLight() noexcept;
		/** @brief Reads the active placement position. */
		Vector3 GetPosition() const;
		/** @brief Validates and updates the active placement attribute. */
		void SetPosition(std::span<float const, 3> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetRotation(std::span<float const, 4> value);
		/** @brief Validates and updates the active placement attribute. */
		void SetLight(LightSource const& source);
		/** @brief Validates and updates the active placement attribute. */
		void SetEnabled(bool value);
		/** @brief Copies light orientation for inspection. */
		Quaternion GetRotation() const;
		/** @brief Copies light emission parameters for inspection. */
		LightSource GetLight() const;
		/** @brief Reads the light enable flag. */
		bool IsEnabled() const noexcept;
	};

	/** @brief Owns a loaded World and its placement handles; placements retire before their World.
	 * @note Keep this owner alive while rendering. Its movable World and placements use stable registration metadata.
	 */
	struct WorldInstance {
		World world;
		std::vector<PlacedStaticGeometry> objects;
		std::vector<PlacedCamera> cameras;
		std::vector<PlacedLight> lights;
		/** @brief Loaded mutable placements retain their own initial source and GPU-update behavior. */
		std::vector<PlacedDynamicGeometry> dynamic_objects;
		/** @brief Opaque editor source, copied only when explicitly requested; the game path skips it. */
		std::vector<std::byte> editor_data;
		std::vector<PlacedTerrain>
		    terrains; ///< Loaded terrain owners retain their editable control points.
	};
} // namespace fyuu_engine
