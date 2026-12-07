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
	/**
	 * \~english
	 * @brief Owns entity component storage and retained geometry metadata.
	 * @note Creating/removing separate placements, attribute updates and Clear may run concurrently.
	 * Finish World and placement operations before moving or destroying the World. Destroying or
	 * replacing it unregisters the registry ID and invalidates its placements.
	 * \~chinese
	 * @brief 持有实体组件存储和保留的几何元数据。
	 * @note 不同放置对象的创建、移除、属性更新可与 Clear 并发执行。移动或销毁 World 前结束 World 和放置对象操作。销毁或替换 World 会注销注册表 ID，使其放置对象失效。
	 * \~
	 */
	class World {
	private:
		std::atomic<Vector3> m_gravity;
		Environment m_environment;
		mutable std::mutex
		    m_registry_mutex; /**<
		     * \~english
		     * Serializes Registry access with World moves and destruction.
		     * \~chinese
		     * 将 Registry 的访问与 World 的移动和析构串行化。
		     * \~
		     */
		std::unique_ptr<world::Registry> m_registry; /**<
		 * \~english
		 * Sole owner of this World's Registry.
		 * \~chinese
		 * 此 World 的 Registry 的唯一所有者。
		 * \~
		 */
		/**
		 * \~english
		 * @brief Immutable square chunk edge in world units; each origin denotes the square's world-space center.
		 * \~chinese
		 * @brief 不可变的正方形分块边长，以世界空间单位表示。各原点表示该正方形的世界空间中心。
		 * \~
		 */
		float m_chunk_size;
		/**
		 * \~english
		 * @brief Borrowed update worker owned by the constructing Runtime.
		 * \~chinese
		 * @brief 借用由创建此 World 的 Runtime 持有的更新线程。
		 * \~
		 */
		UpdateWorker* m_updates = nullptr;
		std::filesystem::path const* m_record_directory = nullptr; /**<
		 * \~english
		 * Borrows the Runtime's geometry cache path.
		 * \~chinese
		 * 借用 Runtime 的几何缓存路径。
		 * \~
		 */
		/**
		 * \~english
		 * @brief Tests whether this World still owns its state.
		 * \~chinese
		 * @brief 检查此 World 是否仍持有其状态。
		 * \~
		 */
		bool IsValid() const noexcept;
		/**
		 * \~english
		 * @brief Creates and initializes the Registry; the caller must hold m_registry_mutex.
		 * \~chinese
		 * @brief 创建并初始化 Registry。调用方须持有 m_registry_mutex。
		 * \~
		 */
		void EnsureRegistryLocked();
		/**
		 * \~english
		 * @brief Invokes Function with the nullable Registry while holding m_registry_mutex.
		 * @param Function Operation to execute with the borrowed Registry pointer.
		 * @return The operation result.
		 * @note The result cannot be a pointer or reference; do not retain the callback's Registry pointer.
		 * \~chinese
		 * @brief 持有 m_registry_mutex 时，使用可空 Registry 指针调用 Function。
		 * @param Function 使用借用的 Registry 指针执行的操作。
		 * @return 操作结果。
		 * @note 结果不得是指针或引用。回调结束后不得保留 Registry 指针。
		 * \~
		 */
		template <class Callable> auto WithRegistry(Callable const& Function) const {
			using Result = decltype(Function(m_registry.get()));
			static_assert(!std::is_pointer_v<Result> && !std::is_reference_v<Result>);
			std::lock_guard lock{m_registry_mutex};
			return Function(m_registry.get());
		}
		/**
		 * \~english
		 * @brief Ensures the Registry exists, then invokes Function while holding m_registry_mutex.
		 * @param Function Operation to execute with the borrowed Registry pointer.
		 * @return The operation result.
		 * @throws std::logic_error If this World has no Runtime update worker.
		 * @note The result cannot be a pointer or reference; do not retain the callback's Registry pointer.
		 * \~chinese
		 * @brief 确保 Registry 存在，然后在持有 m_registry_mutex 时调用 Function。
		 * @param Function 使用借用的 Registry 指针执行的操作。
		 * @return 操作结果。
		 * @throws std::logic_error 此 World 没有 Runtime 更新线程。
		 * @note 结果不得是指针或引用。回调结束后不得保留 Registry 指针。
		 * \~
		 */
		template <class Callable> auto WithRegistryOrCreate(Callable const& Function) {
			using Result = decltype(Function(m_registry.get()));
			static_assert(!std::is_pointer_v<Result> && !std::is_reference_v<Result>);
			std::lock_guard lock{m_registry_mutex};
			EnsureRegistryLocked();
			return Function(m_registry.get());
		}

	public:
		/**
		 * \~english
		 * @brief Reads a registered camera for render admission; inactive cameras have no render input.
		 * \~chinese
		 * @brief 读取已登记的相机以准备提交。非活动相机没有渲染输入。
		 * \~
		 */
		std::optional<Camera> ReadRenderCamera(std::uint64_t camera_id) const;
		/**
		 * \~english
		 * @brief Captures validated, retained draw input and consumes pending dynamic uploads transactionally.
		 * @note Exclude placement moves, destruction and rebinding until return. The snapshot borrows no placement.
		 * \~chinese
		 * @brief 获取已校验并保留的绘制输入，并以事务方式接管待处理的动态上传。
		 * @note 返回前禁止移动、销毁或重新绑定放置对象。快照不借用放置对象。
		 * \~
		 */
		world::RenderSnapshot CaptureRenderSnapshot(RendererID renderer_id) const;
		/**
		 * \~english
		 * @brief Encodes a complete current-format archive while World and placement mutations are stopped.
		 * \~chinese
		 * @brief 停止修改 World 和放置对象期间，编码一份当前格式的完整归档。
		 * \~
		 */
		std::vector<std::byte> SerializeBytes(std::span<std::byte const> editor_data) const;
		/**
		 * \~english
		 * @brief Initializes a World with services from its Runtime.
		 * @param updates Runtime update worker, borrowed for the lifetime of the World.
		 * @param record_directory Runtime cache path, borrowed for the lifetime of the World.
		 * @param gravity Initial acceleration along the three world axes.
		 * @param environment Initial scene lighting environment.
		 * @param chunk_size Finite positive edge length of each square chunk in world units.
		 * \~chinese
		 * @brief 使用所属 Runtime 的服务初始化 World。
		 * @param updates Runtime 更新线程，在 World 存活期间借用。
		 * @param record_directory Runtime 缓存路径，在 World 存活期间借用。
		 * @param gravity 各世界坐标轴的初始加速度。
		 * @param environment 初始场景照明环境。
		 * @param chunk_size 每个正方形分块的边长，以世界空间单位表示，须为有限正数。
		 * \~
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
		/**
		 * \~english
		 * @brief Reports whether this World still owns its state after movement.
		 * \~chinese
		 * @brief 返回移动后此 World 是否仍持有其状态。
		 * \~
		 */
		explicit operator bool() const noexcept;

		/**
		 * \~english
		 * @brief Returns the creation-time square chunk edge in world units.
		 * @note A chunk origin is the square's center expressed directly in world coordinates.
		 * In world XY, an edge of 2 gives neighboring origins (0,0), (2,0), (4,0).
		 * Their respective square bounds are [-1,1]x[-1,1], [1,3]x[-1,1], [3,5]x[-1,1].
		 * Origins themselves are the lookup coordinates; Z is ignored for this horizontal partition.
		 * \~chinese
		 * @brief 返回创建时指定的正方形分块边长，单位为世界空间单位。
		 * @note 分块原点是用世界坐标直接表示的正方形中心。在世界 XY 平面上，边长 2 的相邻原点包括 (0,0)、(2,0)、(4,0)，
		 * 边界分别为 [-1,1]×[-1,1]、[1,3]×[-1,1]、[3,5]×[-1,1]。水平分区以原点作为查找坐标，忽略 Z。
		 * \~
		 */
		float GetChunkSize() const;
		Vector3 GetGravity() const;
		/**
		 * \~english
		 * @brief Borrows environment data until replacement, movement or destruction.
		 * @note Serialize environment access and replacement with rendering, serialization and World movement.
		 * \~chinese
		 * @brief 借用环境数据，直到替换、移动或销毁。
		 * @note 环境访问和替换须与渲染、序列化和移动 World 串行。
		 * \~
		 */
		Environment const& GetEnvironment() const;
		void SetGravity(std::span<float const, 3> gravity);
		/**
		 * \~english
		 * @brief Validates and copies the environment; failure preserves the previous value.
		 * @note Stop concurrent environment reads, rendering and serialization until return.
		 * \~chinese
		 * @brief 校验并复制环境。失败时保留原值。
		 * @note 返回前停止并发读取环境、渲染和序列化。
		 * \~
		 */
		void SetEnvironment(Environment const& environment);
		/**
		 * \~english
		 * @brief Atomically invalidates placements; geometry entries remain until World destruction.
		 * \~chinese
		 * @brief 使放置对象以原子方式失效，几何记录保留到 World 销毁。
		 * \~
		 */
		void Clear();
		/**
		 * \~english
		 * @brief Creates a body in this World's collision simulation; requires the Physics subsystem.
		 * @note Body handles survive World moves and become inactive on Clear. They retain the physics state they use.
		 * \~chinese
		 * @brief 在此 World 的碰撞仿真中创建刚体，需要启用 Physics 子系统。
		 * @note 刚体句柄可跨 World 移动使用，Clear 后失效。句柄会保留其使用的物理状态。
		 * \~
		 */
		RigidBody CreateRigidBody(RigidBodyDescriptor const& descriptor);
		/**
		 * \~english
		 * @brief Prepares asynchronous serialization of environment, geometry, materials, textures, placements and retained animation playback.
		 * @note Stop World and placement mutations and material rebinding until the external co_await completes.
		 * @note Dynamic geometry exports its immutable creation source and capacities, never a snapshot of current GPU deformation.
		 * Clips, players and bindings are deduplicated. Playback may keep sampling; serialize player control changes with this operation.
		 * @param editor_data Optional opaque editor source, copied into the operation before return.
		 * \~chinese
		 * @brief 准备异步序列化环境、几何、材质、纹理、放置对象和保留的动画播放。
		 * @note 在外部 co_await 完成前停止修改 World、放置对象和材质绑定。
		 * @note 动态几何导出不可变的创建源和容量，无需读取当前 GPU 变形。片段、播放器和绑定会去重。播放仍可采样，播放器控制修改须与此操作串行。
		 * @param editor_data 可选的不透明编辑器数据，在返回前复制到操作对象。
		 * \~
		 */
		WorldSerialization Serialize(std::span<std::byte const> editor_data = {}) const;
		/**
		 * \~english
		 * @brief Validates current-format bytes and constructs placement owners with shared background animation playback.
		 * @note Animated archives require the Animation subsystem; optional Physics enables stored rig simulation.
		 * Playback resumes only after validation. Rig physics starts from the saved animation time, with reset velocities.
		 * @param updates Runtime update worker borrowed by the loaded World.
		 * @param record_directory Runtime cache path borrowed by the loaded World.
		 * @param bytes Contents of the World archive.
		 * @param read_editor_data Copies the archive's editor data into the result when true.
		 * @return The loaded World and its placement owners.
		 * \~chinese
		 * @brief 校验当前格式的字节数据，并构造共享后台动画播放的放置对象所有者。
		 * @note 含动画的归档需要 Animation 子系统。可选的 Physics 子系统启用已保存的骨架仿真。通过校验后才恢复播放。骨架仿真从保存的动画时间开始，速度会重置。
		 * @param updates 载入的 World 借用的 Runtime 更新线程。
		 * @param record_directory 载入的 World 借用的 Runtime 缓存路径。
		 * @param bytes World 归档内容。
		 * @param read_editor_data 为 true 时将归档的编辑器数据复制到结果。
		 * @return 载入的 World 和持有其放置对象的句柄。
		 * \~
		 */
		static WorldInstance Deserialize(
		    UpdateWorker& updates,
		    std::filesystem::path const& record_directory,
		    std::span<std::byte const> bytes,
		    bool read_editor_data = false
		);
		/**
		 * \~english
		 * @brief Places geometry with a reusable rendering source in the World.
		 * @param geometry Model-space vertex streams borrowed during this call.
		 * @param transform Initial world-space pose and local-axis scale.
		 * @return The owner of the geometry's placement registration.
		 * \~chinese
		 * @brief 将具有可复用渲染源的几何放置在 World 中。
		 * @param geometry 调用期间借用的模型空间顶点流。
		 * @param transform 初始世界空间位姿和局部轴缩放。
		 * @return 持有几何放置登记记录的对象。
		 * \~
		 */
		PlacedStaticGeometry PlaceStaticGeometry(
		    Geometry const& geometry,
		    Transform const& transform = {}
		);
		/**
		 * \~english
		 * @brief Creates independently mutable geometry and verifies a disk-backed immutable creation source.
		 * @note Per-frame updates only change GPU contents and pending uploads, never the saved creation source.
		 * @throws std::runtime_error If initial source storage or verification fails.
		 * \~chinese
		 * @brief 创建可独立修改的几何，并校验保存在磁盘上的不可变创建源。
		 * @note 逐帧更新只改变 GPU 内容及待上传数据，创建源保持原样。
		 * @throws std::runtime_error 初始源保存或校验失败。
		 * \~
		 */
		PlacedDynamicGeometry PlaceDynamicGeometry(
		    DynamicGeometryDescriptor const& descriptor,
		    Transform const& transform = {}
		);
		PlacedCamera PlaceCamera(Camera const& camera = {});
		/**
		 * \~english
		 * @brief Places control-point terrain at a square's world-space center.
		 * \~chinese
		 * @brief 在正方形的世界空间中心放置控制点地形。
		 * \~
		 */
		PlacedTerrain PlaceTerrain(std::span<float const, 2> center, Terrain const& terrain);
		/**
		 * \~english
		 * @brief Generates continuous, seeded terrain and places its internally interpolated mesh.
		 * \~chinese
		 * @brief 使用种子生成连续地形，并放置经内部插值的网格。
		 * \~
		 */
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
	/**
	 * \~english
	 * @brief Single-use lazy serialization task executed on TBB when externally awaited.
	 * @note Keep the World, placements, awaiting coroutine and this operation alive and unmoved until completion.
	 * Stop mutations until completion. Continuations resume on the TBB worker; discarding an unawaited task does no work.
	 * Finish outstanding tasks before Runtime shutdown. No Renderer is required.
	 * \~chinese
	 * @brief 由外部等待时在 TBB 上执行一次的惰性序列化任务。
	 * @note 完成前须保持 World、放置对象、等待中的协程和此操作存活且不移动。期间停止修改。续体在 TBB 工作线程上恢复。丢弃未等待的任务不会执行工作。关闭 Runtime 前完成所有任务。
	 * 序列化无需 Renderer。
	 * \~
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
		/**
		 * \~english
		 * @brief Only the World serialization factory may bind this lazy task to a borrowed World;
		 * direct construction would bypass admission through the owning World API.
		 * \~chinese
		 * @brief 仅允许 World 的序列化工厂将惰性任务绑定到借用的 World，确保任务通过该 World 的入口接纳。
		 * \~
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
	/**
	 * \~english
	 * @brief Owns one entity with fixed-center terrain and a renderable mesh.
	 * @note Finish accesses before moving or destroying this object. SetTerrain and material changes require stable render input.
	 * \~chinese
	 * @brief 持有一个包含固定中心地形和可渲染网格的实体。
	 * @note 在移动或销毁此对象前结束访问。SetTerrain 和材质变更要求渲染输入保持稳定。
	 * \~
	 */
	class PlacedTerrain {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/**
		 * \~english
		 * @brief The authoring factory validates the World square and establishes both mesh and terrain ownership;
		 * changing an existing terrain cannot create its registration.
		 * \~chinese
		 * @brief 地形创建工厂校验 World 的正方形区域，并建立网格和地形的所有权。编辑现有地形无法建立登记。
		 * \~
		 */
		friend PlacedTerrain World::PlaceTerrain(
		    std::span<float const, 2> center,
		    Terrain const& terrain
		);
		/**
		 * \~english
		 * @brief The generation factory transfers its generated control points into the same validated placement;
		 * no public mutation may bind an unregistered terrain to a World.
		 * \~chinese
		 * @brief 生成工厂将生成的控制点移入同一经过校验的放置对象。公开修改接口只能操作已在 World 中登记的地形。
		 * \~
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
		/**
		 * \~english
		 * @brief Consumes generated authoring data without allocating a duplicate control-point copy.
		 * \~chinese
		 * @brief 接管生成的编辑数据，无需额外复制控制点。
		 * \~
		 */
		PlacedTerrain(
		    World* world,
		    std::uint64_t registry_id,
		    std::span<float const, 2> center,
		    Terrain&& terrain
		);
		/**
		 * \~english
		 * @brief Adopts the mesh entity after its terrain component has been restored.
		 * \~chinese
		 * @brief 在恢复网格实体的地形组件后接管该实体。
		 * \~
		 */
		PlacedTerrain(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/**
		 * \~english
		 * @brief Retires the entity and both of its components.
		 * \~chinese
		 * @brief 回收实体及其两个组件。
		 * \~
		 */
		void Unregister() noexcept;

	public:
		PlacedTerrain() noexcept;
		/**
		 * \~english
		 * @brief Restores authoring data around exactly one validated archived mesh and transfers its owner.
		 * \~chinese
		 * @brief 在唯一且经过校验的归档网格上恢复编辑数据，并转移所有权。
		 * \~
		 */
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
		/**
		 * \~english
		 * @brief Returns the persistent placement identity, or zero after retirement.
		 * \~chinese
		 * @brief 返回持久放置标识，回收后返回零。
		 * \~
		 */
		std::uint64_t GetID() const noexcept;
		/**
		 * \~english
		 * @brief Returns the fixed world-space XY center.
		 * \~chinese
		 * @brief 返回固定的世界空间 XY 中心。
		 * \~
		 */
		std::array<float, 2> GetCenter() const;
		/**
		 * \~english
		 * @brief Copies the current terrain authoring data.
		 * \~chinese
		 * @brief 复制当前地形编辑数据。
		 * \~
		 */
		Terrain GetTerrain() const;
		/**
		 * \~english
		 * @brief Rebuilds the mesh transactionally, preserving identity, center, visibility and material.
		 * \~chinese
		 * @brief 以事务方式重建网格，保留标识、中心、可见性和材质。
		 * \~
		 */
		void SetTerrain(Terrain const& terrain);
		/**
		 * \~english
		 * @brief Updates visibility without replacing the terrain source.
		 * \~chinese
		 * @brief 更新可见性，保留原地形源。
		 * \~
		 */
		void SetVisible(bool value);
		/**
		 * \~english
		 * @brief Reports visibility; inactive placements are invisible.
		 * \~chinese
		 * @brief 返回可见性，非活动放置对象视为不可见。
		 * \~
		 */
		bool IsVisible() const noexcept;
		/**
		 * \~english
		 * @brief Sets the material for future submissions, reusing compatible texture storage.
		 * \~chinese
		 * @brief 为后续提交设置材质，复用兼容的纹理存储。
		 * \~
		 */
		void SetMaterial(MaterialDescriptor const& material);
		/**
		 * \~english
		 * @brief Restores the default renderer material.
		 * \~chinese
		 * @brief 恢复默认渲染材质。
		 * \~
		 */
		void ClearMaterial();
		/**
		 * \~english
		 * @brief Copies the retained material; an empty value denotes the default material.
		 * \~chinese
		 * @brief 复制保留的材质。空值表示使用默认材质。
		 * \~
		 */
		MaterialDescriptor GetMaterial() const;
	};
	/**
	 * \~english
	 * @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 * \~chinese
	 * @brief 持有 World 组件存储中的一个实体。
	 * @note 不同对象的创建、移动和移除可并发执行。移动 World 可与移动或更新放置对象并发。移动或移除此对象前须结束对它的访问。销毁 World 会使剩余放置对象失效。
	 * \~
	 */
	class PlacedStaticGeometry {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/**
		 * \~english
		 * @brief Only the owning World's placement factory may attach geometry to its live registry;
		 * ordinary setters cannot establish registration and geometry ownership atomically.
		 * \~chinese
		 * @brief 仅允许所属 World 的放置工厂将几何绑定到活动注册表。普通设置接口无法以原子方式建立登记和几何所有权。
		 * \~
		 */
		friend PlacedStaticGeometry World::PlaceStaticGeometry(
		    Geometry const& geometry,
		    Transform const& transform
		);
		/**
		 * \~english
		 * @brief Lets the archive attach validated terrain to this mesh and transfer its sole entity owner.
		 * \~chinese
		 * @brief 允许归档在此网格上绑定已校验的地形，并转移唯一的实体所有权。
		 * \~
		 */
		friend PlacedTerrain PlacedTerrain::ReadArchive(
		    World*,
		    world::ArchiveReader&,
		    world::ArchiveContext&,
		    std::vector<PlacedStaticGeometry>&
		);
		/**
		 * \~english
		 * @brief Adopts a placement component already created by the World factory.
		 * \~chinese
		 * @brief 接管 World 工厂已创建的放置组件。
		 * \~
		 */
		PlacedStaticGeometry(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/**
		 * \~english
		 * @brief Releases this object's registration and resources during destruction or ownership transfer.
		 * \~chinese
		 * @brief 在析构或转移所有权时释放此对象的登记记录和资源。
		 * \~
		 */
		void Unregister() noexcept;

	public:
		PlacedStaticGeometry() noexcept;
		/**
		 * \~english
		 * @brief Restores validated current-format state and persistent identity through the World's placement factory.
		 * \~chinese
		 * @brief 通过 World 的放置工厂恢复已校验的当前格式状态和持久标识。
		 * \~
		 */
		static PlacedStaticGeometry ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/**
		 * \~english
		 * @brief Validates and replaces immutable geometry, preserving identity, transform, material and bindings.
		 * @note Serialize replacement with render admission and accesses to this placement.
		 * \~chinese
		 * @brief 校验并替换不可变几何，保留标识、变换、材质和绑定。
		 * @note 替换须与渲染提交准备以及对此放置对象的访问串行。
		 * \~
		 */
		void SetGeometry(Geometry const& geometry);
		/**
		 * \~english
		 * @brief Returns this placement's persistent World identity, or zero when inactive.
		 * \~chinese
		 * @brief 返回此放置对象的持久 World 标识，非活动时返回零。
		 * \~
		 */
		std::uint64_t GetID() const noexcept;
		/**
		 * \~english
		 * @brief Copies the retained transform binding; an empty value means no background motion.
		 * \~chinese
		 * @brief 复制保留的变换绑定。空值表示没有后台运动。
		 * \~
		 */
		AnimationBinding GetTransformAnimation() const;
		/**
		 * \~english
		 * @brief Retains background placement playback; pass an empty binding to keep the last sampled transform.
		 * \~chinese
		 * @brief 保留后台放置动画播放。传入空绑定时保留最后采样的变换。
		 * \~
		 */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedStaticGeometry(PlacedStaticGeometry const&) = delete;
		PlacedStaticGeometry& operator=(PlacedStaticGeometry const&) = delete;
		/**
		 * \~english
		 * @brief Transfers entity ownership without relocating its component.
		 * \~chinese
		 * @brief 转移实体所有权，组件保持原存储位置。
		 * \~
		 */
		PlacedStaticGeometry(PlacedStaticGeometry&& other) noexcept;
		PlacedStaticGeometry& operator=(PlacedStaticGeometry&& other) noexcept;
		~PlacedStaticGeometry() noexcept;
		/**
		 * \~english
		 * @brief Reads the active placement position.
		 * \~chinese
		 * @brief 读取活动放置对象的位置。
		 * \~
		 */
		Vector3 GetPosition() const;
		/**
		 * \~english
		 * @brief Reads the completed physics pose when bound, preserving visual scale.
		 * \~chinese
		 * @brief 已绑定刚体时读取最近完成的物理位姿，保留显示缩放。
		 * \~
		 */
		Transform GetTransform() const;
		/**
		 * \~english
		 * @brief Creates and selects a body at this placement's pose; shape dimensions ignore visual scale.
		 * @note Serialize binding changes with Render admission and World::Clear.
		 * \~chinese
		 * @brief 在放置对象的位姿处创建并选定刚体，碰撞形状尺寸忽略显示缩放。
		 * @note 绑定修改须与 Render 提交准备及 World::Clear 串行。
		 * \~
		 */
		RigidBody CreateRigidBody(RigidBodyDescriptor const& descriptor);
		/**
		 * \~english
		 * @brief Keeps the completed pose and releases this placement's body binding.
		 * \~chinese
		 * @brief 保留最近完成的位姿，释放此放置对象的刚体绑定。
		 * \~
		 */
		void ClearRigidBody();
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetPosition(std::span<float const, 3> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetRotation(std::span<float const, 4> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetScale(std::span<float const, 3> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetVisible(bool value);
		/**
		 * \~english
		 * @brief Reads the placement visibility flag.
		 * \~chinese
		 * @brief 读取放置对象的可见性标志。
		 * \~
		 */
		bool IsVisible() const noexcept;
		/**
		 * \~english
		 * @brief Sets the material for future submissions, reusing compatible texture storage.
		 * @note Serialize with Render admission and accesses to this placement.
		 * \~chinese
		 * @brief 为后续提交设置材质，复用兼容的纹理存储。
		 * @note 须与 Render 提交准备及对此放置对象的访问串行。
		 * \~
		 */
		void SetMaterial(MaterialDescriptor const& material);
		/**
		 * \~english
		 * @brief Restores the default renderer material; already submitted draws retain their material.
		 * \~chinese
		 * @brief 恢复默认渲染材质。已提交的绘制保留原材质。
		 * \~
		 */
		void ClearMaterial();
		/**
		 * \~english
		 * @brief Copies the bound material identity; an empty value denotes the default renderer material.
		 * \~chinese
		 * @brief 复制已绑定的材质标识。空值表示使用默认渲染材质。
		 * \~
		 */
		MaterialDescriptor GetMaterial() const;
	};
	/**
	 * \~english
	 * @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 * \~chinese
	 * @brief 持有 World 组件存储中的一个实体。
	 * @note 不同对象的创建、移动和移除可并发执行。移动 World 可与移动或更新放置对象并发。移动或移除此对象前须结束对它的访问。销毁 World 会使剩余放置对象失效。
	 * \~
	 */
	class PlacedDynamicGeometry {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/**
		 * \~english
		 * @brief Only the owning World's placement factory may create fixed-capacity source storage and registration;
		 * geometry updates require an already registered, live placement.
		 * \~chinese
		 * @brief 仅允许所属 World 的放置工厂创建固定容量的源存储并登记。几何更新需要已登记且活动的放置对象。
		 * \~
		 */
		friend PlacedDynamicGeometry World::PlaceDynamicGeometry(
		    DynamicGeometryDescriptor const& descriptor,
		    Transform const& transform
		);
		PlacedDynamicGeometry(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/**
		 * \~english
		 * @brief Releases this object's registration and resources during destruction or ownership transfer.
		 * \~chinese
		 * @brief 在析构或转移所有权时释放此对象的登记记录和资源。
		 * \~
		 */
		void Unregister() noexcept;

	public:
		PlacedDynamicGeometry() noexcept;
		/**
		 * \~english
		 * @brief Restores validated current-format state and persistent identity through the World's placement factory.
		 * \~chinese
		 * @brief 通过 World 的放置工厂恢复已校验的当前格式状态和持久标识。
		 * \~
		 */
		static PlacedDynamicGeometry ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/**
		 * \~english
		 * @brief Returns this placement's persistent World identity, or zero when inactive.
		 * \~chinese
		 * @brief 返回此放置对象的持久 World 标识，非活动时返回零。
		 * \~
		 */
		std::uint64_t GetID() const noexcept;
		/**
		 * \~english
		 * @brief Copies the retained transform binding; an empty value means no background motion.
		 * \~chinese
		 * @brief 复制保留的变换绑定。空值表示没有后台运动。
		 * \~
		 */
		AnimationBinding GetTransformAnimation() const;
		/**
		 * \~english
		 * @brief Retains background placement playback independently of skeletal deformation.
		 * \~chinese
		 * @brief 独立于骨骼变形，保留后台放置动画播放。
		 * \~
		 */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedDynamicGeometry(PlacedDynamicGeometry const&) = delete;
		PlacedDynamicGeometry& operator=(PlacedDynamicGeometry const&) = delete;
		/**
		 * \~english
		 * @brief Transfers entity ownership without relocating its component.
		 * \~chinese
		 * @brief 转移实体所有权，组件保持原存储位置。
		 * \~
		 */
		PlacedDynamicGeometry(PlacedDynamicGeometry&& other) noexcept;
		PlacedDynamicGeometry& operator=(PlacedDynamicGeometry&& other) noexcept;
		~PlacedDynamicGeometry() noexcept;
		/**
		 * \~english
		 * @brief Reads the active placement position.
		 * \~chinese
		 * @brief 读取活动放置对象的位置。
		 * \~
		 */
		Vector3 GetPosition() const;
		/**
		 * \~english
		 * @brief Reads the completed physics pose when bound, preserving visual scale.
		 * \~chinese
		 * @brief 已绑定刚体时读取最近完成的物理位姿，保留显示缩放。
		 * \~
		 */
		Transform GetTransform() const;
		/**
		 * \~english
		 * @brief Creates and selects a body at this placement's pose in the World's collision world.
		 * @note Serialize binding changes with Render admission and World::Clear.
		 * \~chinese
		 * @brief 在 World 的碰撞仿真中，按此放置对象的位姿创建并选定刚体。
		 * @note 绑定修改须与 Render 提交准备及 World::Clear 串行。
		 * \~
		 */
		RigidBody CreateRigidBody(RigidBodyDescriptor const& descriptor);
		/**
		 * \~english
		 * @brief Keeps the completed pose and releases this placement's body binding.
		 * \~chinese
		 * @brief 保留最近完成的位姿，释放此放置对象的刚体绑定。
		 * \~
		 */
		void ClearRigidBody();
		/**
		 * \~english
		 * @brief Binds weights for every vertex-capacity slot. Serialize binding changes with Render admission.
		 * \~chinese
		 * @brief 为顶点容量中的每个槽位绑定权重。绑定修改须与 Render 提交准备串行。
		 * \~
		 */
		void SetAnimation(AnimationBinding const& binding);
		/**
		 * \~english
		 * @brief Restores undeformed source vertices on the next Render.
		 * \~chinese
		 * @brief 在下次 Render 时恢复未变形的源顶点。
		 * \~
		 */
		void ClearAnimation();
		/**
		 * \~english
		 * @brief Copies the retained skeletal binding, allowing control of restored playback.
		 * \~chinese
		 * @brief 复制保留的骨骼绑定，以便控制恢复的播放。
		 * \~
		 */
		AnimationBinding GetAnimation() const;
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetPosition(std::span<float const, 3> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetRotation(std::span<float const, 4> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetScale(std::span<float const, 3> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetVisible(bool value);
		/**
		 * \~english
		 * @brief Reads the placement visibility flag.
		 * \~chinese
		 * @brief 读取放置对象的可见性标志。
		 * \~
		 */
		bool IsVisible() const noexcept;
		/**
		 * \~english
		 * @brief Sets the material for future submissions, reusing compatible texture storage.
		 * @note Serialize with Render admission and accesses to this placement.
		 * \~chinese
		 * @brief 为后续提交设置材质，复用兼容的纹理存储。
		 * @note 须与 Render 提交准备及对此放置对象的访问串行。
		 * \~
		 */
		void SetMaterial(MaterialDescriptor const& material);
		/**
		 * \~english
		 * @brief Restores the default renderer material; already submitted draws retain their material.
		 * \~chinese
		 * @brief 恢复默认渲染材质。已提交的绘制保留原材质。
		 * \~
		 */
		void ClearMaterial();
		/**
		 * \~english
		 * @brief Copies the bound material identity; an empty value denotes the default renderer material.
		 * \~chinese
		 * @brief 复制已绑定的材质标识。空值表示使用默认渲染材质。
		 * \~
		 */
		MaterialDescriptor GetMaterial() const;
		/**
		 * \~english
		 * @brief Copies complete attribute elements before return; the next Render observes this version.
		 * @note Serialize updates and Render admission for this object; GPU executions may remain in flight. Render transfers pending uploads into its ordered submission.
		 * The first Renderer owns GPU contents; call RestoreInitialGeometry() before using another Renderer to reload the creation source.
		 * @throws std::invalid_argument If the attribute is absent, its bytes are incomplete or values are invalid.
		 * @throws std::out_of_range If the update exceeds vertex capacity.
		 * \~chinese
		 * @brief 返回前复制完整的属性元素，下次 Render 使用此版本。
		 * @note 此对象的更新与 Render 提交准备须串行，GPU 执行可以保持在途。Render 将待上传数据转移到有序提交。首个 Renderer 持有 GPU 内容，
		 * 改用其他 Renderer 前须调用 RestoreInitialGeometry() 重新载入创建源。
		 * @throws std::invalid_argument 属性缺失、字节数据不完整或数值无效。
		 * @throws std::out_of_range 更新超过顶点容量。
		 * \~
		 */
		void UpdateVertices(
		    GeometryAttribute attribute,
		    std::span<std::byte const> data,
		    std::size_t first_vertex = 0
		);
		/**
		 * \~english
		 * @brief Copies indices within fixed capacity; all indices must address active vertices.
		 * \~chinese
		 * @brief 在固定容量范围内复制索引，所有索引必须指向活动顶点。
		 * \~
		 */
		void UpdateIndices(std::span<std::uint32_t const> indices, std::size_t first_index = 0);
		/**
		 * \~english
		 * @brief Selects active vertices within the fixed capacity; triangles referencing inactive vertices are omitted on the GPU.
		 * \~chinese
		 * @brief 在固定容量范围内选择活动顶点，GPU 会跳过引用非活动顶点的三角形。
		 * \~
		 */
		void SetVertexCount(std::size_t count);
		/**
		 * \~english
		 * @brief Recreates geometry from its immutable creation source, releasing its previous Renderer association.
		 * @note Restores initial streams, indices and capacities; pending and GPU-only edits are discarded.
		 * Transform, material, visibility and placement registration are preserved. Stop render admission and updates until return.
		 * \~chinese
		 * @brief 从不可变创建源重建几何，并解除与旧 Renderer 的关联。
		 * @note 恢复初始流、索引和容量，丢弃待上传和仅在 GPU 上的修改。保留变换、材质、可见性和放置登记。返回前停止渲染提交准备和更新。
		 * \~
		 */
		void RestoreInitialGeometry();
		/**
		 * \~english
		 * @brief Replaces complete geometry and its immutable serialization source within the existing capacities.
		 * @note Preserves placement identity, transform, material and bindings. Stop render admission and updates until return.
		 * Previous submissions retain their resources. Failure leaves this placement unchanged.
		 * @throws std::invalid_argument If capacities differ or the geometry is invalid.
		 * \~chinese
		 * @brief 在现有容量内替换完整几何及其不可变序列化源。
		 * @note 保留放置标识、变换、材质和绑定。返回前停止渲染提交准备和更新。此前已提交的操作保留其资源。失败时保留此放置对象原状。
		 * @throws std::invalid_argument 容量不同或几何无效。
		 * \~
		 */
		void SetGeometry(DynamicGeometryDescriptor const& descriptor);
		/**
		 * \~english
		 * @brief Selects initialized indices within the fixed index capacity.
		 * \~chinese
		 * @brief 在固定索引容量范围内选择已初始化的索引。
		 * \~
		 */
		void SetIndexCount(std::size_t count);
	};
	/**
	 * \~english
	 * @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 * \~chinese
	 * @brief 持有 World 组件存储中的一个实体。
	 * @note 不同对象的创建、移动和移除可并发执行。移动 World 可与移动或更新放置对象并发。移动或移除此对象前须结束对它的访问。销毁 World 会使剩余放置对象失效。
	 * \~
	 */
	class PlacedCamera {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/**
		 * \~english
		 * @brief Only the World camera factory may allocate a camera identity and registration together;
		 * camera edits cannot establish World membership.
		 * \~chinese
		 * @brief 仅允许 World 的相机工厂同时分配相机标识并登记。相机编辑只能操作已属于 World 的相机。
		 * \~
		 */
		friend PlacedCamera World::PlaceCamera(Camera const& camera);
		/**
		 * \~english
		 * @brief Adopts a camera component already created by the World factory.
		 * \~chinese
		 * @brief 接管 World 工厂已创建的相机组件。
		 * \~
		 */
		PlacedCamera(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/**
		 * \~english
		 * @brief Releases this object's registration and resources during destruction or ownership transfer.
		 * \~chinese
		 * @brief 在析构或转移所有权时释放此对象的登记记录和资源。
		 * \~
		 */
		void Unregister() noexcept;

	public:
		PlacedCamera() noexcept;
		/**
		 * \~english
		 * @brief Restores validated current-format state and persistent identity through the World's placement factory.
		 * \~chinese
		 * @brief 通过 World 的放置工厂恢复已校验的当前格式状态和持久标识。
		 * \~
		 */
		static PlacedCamera ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/**
		 * \~english
		 * @brief Copies the retained transform binding; an empty value means no background motion.
		 * \~chinese
		 * @brief 复制保留的变换绑定。空值表示没有后台运动。
		 * \~
		 */
		AnimationBinding GetTransformAnimation() const;
		/**
		 * \~english
		 * @brief Animates camera position and rotation; projection remains authored separately.
		 * \~chinese
		 * @brief 为相机位置和旋转播放动画，投影仍单独编辑。
		 * \~
		 */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedCamera(PlacedCamera const&) = delete;
		PlacedCamera& operator=(PlacedCamera const&) = delete;
		/**
		 * \~english
		 * @brief Transfers entity ownership without relocating its component.
		 * \~chinese
		 * @brief 转移实体所有权，组件保持原存储位置。
		 * \~
		 */
		PlacedCamera(PlacedCamera&& other) noexcept;
		PlacedCamera& operator=(PlacedCamera&& other) noexcept;
		~PlacedCamera() noexcept;
		/**
		 * \~english
		 * @brief Activates this camera independently of other cameras in its World.
		 * \~chinese
		 * @brief 单独激活此相机。
		 * \~
		 */
		void Activate();
		/**
		 * \~english
		 * @brief Deactivates this camera without affecting other cameras.
		 * \~chinese
		 * @brief 停用此相机，其他相机的状态保持原样。
		 * \~
		 */
		void Deactivate() noexcept;
		/**
		 * \~english
		 * @brief Reports whether this camera is activated and belongs to the current World generation.
		 * \~chinese
		 * @brief 返回此相机是否已激活且属于当前 World 代次。
		 * \~
		 */
		[[nodiscard]] bool IsActive() const noexcept;
		/**
		 * \~english
		 * @brief Returns the World-assigned runtime ID; zero denotes an empty or invalidated camera.
		 * \~chinese
		 * @brief 返回 World 分配的运行时 ID。零表示相机为空或已失效。
		 * \~
		 */
		[[nodiscard]] std::uint64_t GetID() const noexcept;
		/**
		 * \~english
		 * @brief Reads the active placement position.
		 * \~chinese
		 * @brief 读取活动放置对象的位置。
		 * \~
		 */
		Vector3 GetPosition() const;
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetPosition(std::span<float const, 3> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetRotation(std::span<float const, 4> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetProjection(CameraProjection const& projection);
		/**
		 * \~english
		 * @brief Copies camera pose and projection for inspection.
		 * \~chinese
		 * @brief 复制相机位姿和投影供查询。
		 * \~
		 */
		Camera GetCamera() const;
	};
	/**
	 * \~english
	 * @brief Owns one entity in the World's component storage.
	 * @note Separate objects may be created, moved and removed concurrently. World movement may overlap placement moves and updates.
	 * Finish accesses to this object before moving or removing it. World destruction invalidates surviving placements.
	 * \~chinese
	 * @brief 持有 World 组件存储中的一个实体。
	 * @note 不同对象的创建、移动和移除可并发执行。移动 World 可与移动或更新放置对象并发。移动或移除此对象前须结束对它的访问。销毁 World 会使剩余放置对象失效。
	 * \~
	 */
	class PlacedLight {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entity = 0;
		bool m_has_component = false;
		/**
		 * \~english
		 * @brief Only the World light factory may allocate a placement identity and registration together;
		 * light setters operate only after membership has been established.
		 * \~chinese
		 * @brief 仅允许 World 的光源工厂同时分配放置标识并登记。光源修改要求已有登记。
		 * \~
		 */
		friend PlacedLight World::PlaceLight(
		    LightSource const& source,
		    std::span<float const, 3> position,
		    std::span<float const, 4> rotation
		);
		PlacedLight(std::uint64_t registry_id, std::uint64_t entity) noexcept;
		/**
		 * \~english
		 * @brief Releases this object's registration and resources during destruction or ownership transfer.
		 * \~chinese
		 * @brief 在析构或转移所有权时释放此对象的登记记录和资源。
		 * \~
		 */
		void Unregister() noexcept;

	public:
		PlacedLight() noexcept;
		/**
		 * \~english
		 * @brief Restores validated current-format state and persistent identity through the World's placement factory.
		 * \~chinese
		 * @brief 通过 World 的放置工厂恢复已校验的当前格式状态和持久标识。
		 * \~
		 */
		static PlacedLight ReadArchive(
		    World* world,
		    world::ArchiveReader& reader,
		    world::ArchiveContext& archive
		);
		/**
		 * \~english
		 * @brief Returns this placement's persistent World identity, or zero when inactive.
		 * \~chinese
		 * @brief 返回此放置对象的持久 World 标识，非活动时返回零。
		 * \~
		 */
		std::uint64_t GetID() const noexcept;
		/**
		 * \~english
		 * @brief Reads one coherent animated light pose; scale is always one.
		 * \~chinese
		 * @brief 读取同一次动画采样的光源位姿，缩放恒为一。
		 * \~
		 */
		Transform GetTransform() const;
		/**
		 * \~english
		 * @brief Copies the retained transform binding; an empty value means no background motion.
		 * \~chinese
		 * @brief 复制保留的变换绑定。空值表示没有后台运动。
		 * \~
		 */
		AnimationBinding GetTransformAnimation() const;
		/**
		 * \~english
		 * @brief Animates light position and rotation; emission remains authored separately.
		 * \~chinese
		 * @brief 为光源位置和旋转播放动画，发光参数仍单独编辑。
		 * \~
		 */
		void SetTransformAnimation(AnimationBinding const& binding);
		PlacedLight(PlacedLight const&) = delete;
		PlacedLight& operator=(PlacedLight const&) = delete;
		/**
		 * \~english
		 * @brief Transfers entity ownership without relocating its component.
		 * \~chinese
		 * @brief 转移实体所有权，组件保持原存储位置。
		 * \~
		 */
		PlacedLight(PlacedLight&& other) noexcept;
		PlacedLight& operator=(PlacedLight&& other) noexcept;
		~PlacedLight() noexcept;
		/**
		 * \~english
		 * @brief Reads the active placement position.
		 * \~chinese
		 * @brief 读取活动放置对象的位置。
		 * \~
		 */
		Vector3 GetPosition() const;
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetPosition(std::span<float const, 3> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetRotation(std::span<float const, 4> value);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetLight(LightSource const& source);
		/**
		 * \~english
		 * @brief Validates and updates the active placement attribute.
		 * \~chinese
		 * @brief 校验并更新活动放置对象的属性。
		 * \~
		 */
		void SetEnabled(bool value);
		/**
		 * \~english
		 * @brief Copies light orientation for inspection.
		 * \~chinese
		 * @brief 复制光源朝向供查询。
		 * \~
		 */
		Quaternion GetRotation() const;
		/**
		 * \~english
		 * @brief Copies light emission parameters for inspection.
		 * \~chinese
		 * @brief 复制光源发光参数供查询。
		 * \~
		 */
		LightSource GetLight() const;
		/**
		 * \~english
		 * @brief Reads the light enable flag.
		 * \~chinese
		 * @brief 读取光源启用标志。
		 * \~
		 */
		bool IsEnabled() const noexcept;
	};

	/**
	 * \~english
	 * @brief Owns a loaded World and its placement handles; placements retire before their World.
	 * @note Keep this owner alive while rendering. Its movable World and placements use stable registration metadata.
	 * \~chinese
	 * @brief 持有已载入的 World 及其放置句柄。放置对象先于所属 World 回收。
	 * @note 渲染期间须保持此所有者存活。可移动的 World 和放置对象使用地址稳定的登记元数据。
	 * \~
	 */
	struct WorldInstance {
		World world;
		std::vector<PlacedStaticGeometry> objects;
		std::vector<PlacedCamera> cameras;
		std::vector<PlacedLight> lights;
		/**
		 * \~english
		 * @brief Loaded mutable placements retain their own initial source and GPU-update behavior.
		 * \~chinese
		 * @brief 载入的可变放置对象保留各自的初始源和 GPU 更新行为。
		 * \~
		 */
		std::vector<PlacedDynamicGeometry> dynamic_objects;
		/**
		 * \~english
		 * @brief Opaque editor source, copied only when explicitly requested; the game path skips it.
		 * \~chinese
		 * @brief 不透明的编辑器数据，仅在显式请求时复制。游戏载入流程会跳过此数据。
		 * \~
		 */
		std::vector<std::byte> editor_data;
		std::vector<PlacedTerrain>
		    terrains; /**<
		     * \~english
		     * Loaded terrain owners retain their editable control points.
		     * \~chinese
		     * 载入的地形所有者保留可编辑的控制点。
		     * \~
		     */
	};
} // namespace fyuu_engine
