/** @file runtime.cppm
 * @brief Engine instance and factories for worlds, renderers, animation players, and asset packages.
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
	/** @brief Owns engine services and initializes the optional subsystems selected by RuntimeDescriptor.
	 * @details The application owns the objects returned by the factories and manages its own windows,
	 * event loop, and frame submissions.
	 * @note Keep the Runtime alive while using its worlds, animation players, and asset packages.
	 */
	class Runtime {
	private:
		/** @brief Owns subsystem resources in fixed inline storage. */
		plastic::FastPimpl<struct RuntimeImplementation, 4096u> m_state;

	public:
		/** @brief Initializes the instance and its selected optional subsystems.
		 * @param descriptor Application identity, subsystem selection, and configuration overrides.
		 * @note Asset enables Script, which defaults to Lua when ScriptOptions is omitted.
		 * @throws std::invalid_argument If the descriptor or its configuration chain is invalid.
		 * @throws std::runtime_error If a selected subsystem cannot be initialized.
		 */
		explicit Runtime(RuntimeDescriptor const& descriptor);

		Runtime(Runtime const&) = delete;
		Runtime& operator=(Runtime const&) = delete;

		/** @brief Shuts down this instance's subsystems and releases its shared services. */
		~Runtime();
		/** @brief Creates an empty scene backed by this Runtime's shared services.
		 * @param gravity Acceleration along the three world axes for rigid-body simulation.
		 * @param environment Initial scene lighting environment.
		 * @param chunk_size Edge length of a world chunk in world units.
		 * @return The new World, owned by the caller.
		 * @throws std::invalid_argument If gravity or environment values are invalid or the chunk size is out of range.
		 */
		[[nodiscard]] World CreateWorld(
		    std::span<float const, 3> gravity = Vector3{0, 0, -9.81f},
		    Environment const& environment = Environment{},
		    float chunk_size = 32.0f
		);
		/** @brief Creates a renderer with an independent graphics device.
		 * @param backend RHI backend, or fyuu_rhi::Backend::Unknown to select the first available backend.
		 * @param selection Policy or requirements for choosing the physical device.
		 * @param geometry_cache_budget GPU geometry cache budget in bytes.
		 * @return The new Renderer, owned by the caller.
		 * @throws std::invalid_argument If the specified backend is unavailable in this build.
		 * @throws std::runtime_error If no rendering backend is available.
		 */
		[[nodiscard]] Renderer CreateRenderer(
		    fyuu_rhi::Backend backend = fyuu_rhi::Backend::Unknown,
		    DeviceSelection selection = {},
		    std::size_t geometry_cache_budget = 256u * 1024u * 1024u
		);
		/** @brief Creates animation playback sampled on this Runtime's fixed-step worker.
		 * @param clip Animation to sample.
		 * @param options Initial playback settings.
		 * @return An AnimationPlayer that controls the registered playback.
		 * @throws std::logic_error If the Animation subsystem is disabled.
		 * @throws std::invalid_argument If the clip is empty or the playback speed is nonfinite.
		 */
		[[nodiscard]] AnimationPlayer CreateAnimationPlayer(
		    AnimationClip const& clip,
		    AnimationPlaybackOptions const& options = {}
		);
		/** @brief Opens an existing asset package or creates one at a new path.
		 * @param path Path to the package ZIP file.
		 * @return An AssetPackage that owns the open package registration.
		 * @note Destroy the package before destroying its Runtime.
		 * @throws std::logic_error If Asset or a backend needed by the package is disabled.
		 */
		[[nodiscard]] AssetPackage CreateAssetPackage(std::filesystem::path const& path);
		/** @brief Loads a scene from the binary archive produced by World::Serialize().
		 * @param bytes Contents of the World archive.
		 * @param read_editor_data Copies the archive's editor data into the result when true.
		 * @return A WorldInstance owning the World and its loaded placements.
		 * @note Animated archives require the Animation subsystem.
		 * @throws std::invalid_argument If the archive format is unsupported or the archive is invalid.
		 */
		[[nodiscard]] WorldInstance DeserializeWorld(
		    std::span<std::byte const> bytes,
		    bool read_editor_data = false
		);
	};
} // namespace fyuu_engine
