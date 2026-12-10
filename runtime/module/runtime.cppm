/** @file runtime.cppm
 * \~english
 * @brief Engine instance and factories for worlds, renderers, animation players, and asset packages.
 * \~chinese
 * @brief 引擎实例，以及创建场景、渲染器、动画播放器和资源包的接口。
 * \~
 */
module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <filesystem>

#include <span>
#endif
export module fyuu_engine:runtime;
import :configuration;
import :animation_types;
import :environment;
import :render_types;
import :renderer;
import plastic;
#if defined(__cpp_lib_modules)
import std;
#endif
export namespace fyuu_engine {
	class World;
	struct WorldInstance;
	class AnimationClip;
	class AnimationPlayer;
	class AssetPackage;
} // namespace fyuu_engine
export namespace fyuu_engine {
	/**
	 * \~english
	 * @brief Owns engine services and initializes the optional subsystems selected by RuntimeDescriptor.
	 * @details The application owns the objects returned by the factories and manages its own windows,
	 * event loop, and frame submissions.
	 * @note Keep the Runtime alive while using its worlds, animation players, and asset packages.
	 * \~chinese
	 * @brief 持有引擎服务，并初始化 RuntimeDescriptor 选定的可选子系统。
	 * @details 应用持有工厂返回的对象，自行管理窗口、事件循环和帧提交。
	 * @note 使用场景、动画播放器和资源包时，须保持其 Runtime 存活。
	 * \~
	 */
	class Runtime {
	private:
		/**
		 * \~english
		 * @brief Owns subsystem resources in fixed inline storage.
		 * \~chinese
		 * @brief 在固定大小的内联存储中持有子系统资源。
		 * \~
		 */
		plastic::FastPimpl<struct RuntimeImplementation, 4096u> m_state;

	public:
		/**
		 * \~english
		 * @brief Initializes the instance and its selected optional subsystems.
		 * @param descriptor Application identity, subsystem selection, and configuration overrides.
		 * @note Asset enables Script, which defaults to Lua when ScriptOptions is omitted.
		 * @throws std::invalid_argument If the descriptor or its configuration chain is invalid.
		 * @throws std::runtime_error If a selected subsystem cannot be initialized.
		 * \~chinese
		 * @brief 初始化实例及其选定的可选子系统。
		 * @param descriptor 应用标识、子系统选择和配置覆盖项。
		 * @note Asset 会启用 Script。省略 ScriptOptions 时，Script 使用 Lua。
		 * @throws std::invalid_argument 描述符或其配置链无效。
		 * @throws std::runtime_error 无法初始化选定的子系统。
		 * \~
		 */
		explicit Runtime(RuntimeDescriptor const& descriptor);

		Runtime(Runtime const&) = delete;
		Runtime& operator=(Runtime const&) = delete;

		/**
		 * \~english
		 * @brief Shuts down this instance's subsystems and releases its shared services.
		 * \~chinese
		 * @brief 停止此实例的子系统，并释放共享服务。
		 * \~
		 */
		~Runtime();
		/**
		 * \~english
		 * @brief Creates an empty scene backed by this Runtime's shared services.
		 * @param gravity Acceleration along the three world axes for rigid-body simulation.
		 * @param environment Initial scene lighting environment.
		 * @param chunk_size Edge length of a world chunk in world units.
		 * @return The new World, owned by the caller.
		 * @throws std::invalid_argument If gravity or environment values are invalid or the chunk size is out of range.
		 * \~chinese
		 * @brief 创建使用此 Runtime 共享服务的空场景。
		 * @param gravity 刚体仿真在三个世界坐标轴上的重力加速度。
		 * @param environment 场景的初始照明环境。
		 * @param chunk_size 场景分块的边长，以世界空间单位表示。
		 * @return 归调用方持有的新 World。
		 * @throws std::invalid_argument 重力或环境参数无效，或分块尺寸超出范围。
		 * \~
		 */
		[[nodiscard]] World CreateWorld(
		    std::span<float const, 3> gravity = Vector3{0, 0, -9.81f},
		    Environment const& environment = Environment{},
		    float chunk_size = 32.0f
		);
		/**
		 * \~english
		 * @brief Creates a renderer with an independent graphics device.
		 * @param backend Graphics backend, or RenderBackend::Unknown to select the first available backend.
		 * @param selection Policy or requirements for choosing the physical device.
		 * @param geometry_cache_budget GPU geometry cache budget in bytes.
		 * @return The new Renderer, owned by the caller.
		 * @throws std::invalid_argument If the specified backend is unavailable in this build.
		 * @throws std::runtime_error If no rendering backend is available.
		 * \~chinese
		 * @brief 创建拥有独立图形设备的渲染器。
		 * @param backend 图形后端。使用 RenderBackend::Unknown 时选择第一个可用后端。
		 * @param selection 选择物理设备的策略或要求。
		 * @param geometry_cache_budget GPU 几何缓存预算，以字节为单位。
		 * @return 归调用方持有的新 Renderer。
		 * @throws std::invalid_argument 当前构建不提供指定后端。
		 * @throws std::runtime_error 没有可用的渲染后端。
		 * \~
		 */
		[[nodiscard]] Renderer CreateRenderer(
		    RenderBackend backend = RenderBackend::Unknown,
		    DeviceSelection selection = {},
		    std::size_t geometry_cache_budget = 256u * 1024u * 1024u
		);
		/**
		 * \~english
		 * @brief Creates animation playback sampled on this Runtime's fixed-step worker.
		 * @param clip Animation to sample.
		 * @param options Initial playback settings.
		 * @return An AnimationPlayer that controls the registered playback.
		 * @throws std::logic_error If the Animation subsystem is disabled.
		 * @throws std::invalid_argument If the clip is empty or the playback speed is nonfinite.
		 * \~chinese
		 * @brief 创建由此 Runtime 的固定步长更新线程采样的动画播放。
		 * @param clip 要采样的动画。
		 * @param options 初始播放设置。
		 * @return 控制已注册播放的 AnimationPlayer。
		 * @throws std::logic_error Animation 子系统未启用。
		 * @throws std::invalid_argument 动画片段为空，或播放速度不是有限值。
		 * \~
		 */
		[[nodiscard]] AnimationPlayer CreateAnimationPlayer(
		    AnimationClip const& clip,
		    AnimationPlaybackOptions const& options = {}
		);
		/**
		 * \~english
		 * @brief Opens an existing asset package or creates one at a new path.
		 * @param path Path to the package ZIP file.
		 * @return An AssetPackage that owns the open package registration.
		 * @note Destroy the package before destroying its Runtime.
		 * @throws std::logic_error If Asset or a backend needed by the package is disabled.
		 * \~chinese
		 * @brief 打开已有资源包，或在新路径创建资源包。
		 * @param path 资源包 ZIP 文件的路径。
		 * @return 持有已打开资源包注册状态的 AssetPackage。
		 * @note 先销毁资源包，再销毁其 Runtime。
		 * @throws std::logic_error Asset 或资源包需要的后端未启用。
		 * \~
		 */
		[[nodiscard]] AssetPackage CreateAssetPackage(std::filesystem::path const& path);
		/**
		 * \~english
		 * @brief Loads a scene from the binary archive produced by World::Serialize().
		 * @param bytes Contents of the World archive.
		 * @param read_editor_data Copies the archive's editor data into the result when true.
		 * @return A WorldInstance owning the World and its loaded placements.
		 * @note Animated archives require the Animation subsystem.
		 * @throws std::invalid_argument If the archive format is unsupported or the archive is invalid.
		 * \~chinese
		 * @brief 从 World::Serialize() 生成的二进制归档载入场景。
		 * @param bytes World 归档的内容。
		 * @param read_editor_data 为 true 时，将归档中的编辑器数据复制到结果。
		 * @return 持有场景及其加载所得放置对象的 WorldInstance。
		 * @note 含动画的归档需要 Animation 子系统。
		 * @throws std::invalid_argument 归档格式不受支持，或数据无效。
		 * \~
		 */
		[[nodiscard]] WorldInstance DeserializeWorld(
		    std::span<std::byte const> bytes,
		    bool read_editor_data = false
		);
	};
} // namespace fyuu_engine
