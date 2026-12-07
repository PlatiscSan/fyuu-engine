/** @file configuration.cppm
 * @brief Runtime instance descriptors and optional subsystem configuration.
 */
module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <cstdint>

#include <string_view>

#include <filesystem>

#include <span>
#endif
export module fyuu_engine:configuration;
#if defined(__cpp_lib_modules)
import std;
#endif

export namespace fyuu_engine {
	/** @brief Standard filesystem path types used by engine configuration. */
	namespace fs = std::filesystem;

	/** @brief Selects optional subsystems independently of their configuration nodes. */
	enum class Subsystem : std::uint32_t {
		None = 0,
		Log = 1u << 0,
		Physics = 1u << 1,
		Animation = 1u << 2,
		Script = 1u << 3,
		Asset = 1u << 4 ///< Enables the Script subsystem as a dependency.
	};

	/** @brief Combines subsystem selections. */
	[[nodiscard]] constexpr Subsystem operator|(Subsystem left, Subsystem right) noexcept {
		return static_cast<Subsystem>(
		    static_cast<std::uint32_t>(left) | static_cast<std::uint32_t>(right)
		);
	}

	/** @brief Returns subsystem selections shared by both masks. */
	[[nodiscard]] constexpr Subsystem operator&(Subsystem left, Subsystem right) noexcept {
		return static_cast<Subsystem>(
		    static_cast<std::uint32_t>(left) & static_cast<std::uint32_t>(right)
		);
	}

	/** @brief Identifies the concrete configuration node. */
	enum class ConfigurationType { Log, Physics, Animation, Script };

	/** @brief Borrows a typed configuration chain without virtual dispatch or ownership. */
	struct Configuration {
		ConfigurationType const type;
		Configuration const* next;
	};

	/** @brief Identifies an application release. */
	struct ApplicationVersion {
		std::uint8_t variant = 0;
		std::uint8_t major = 0;
		std::uint8_t minor = 1;
		std::uint8_t patch = 0;
	};

	/** @brief Orders log messages from tracing through fatal failures. */
	enum class LogLevel { Trace, Debug, Info, Warning, Error, Fatal };

	/** @brief Selects an engine-owned logging channel. */
	enum class LogSource { Log, Runtime, RHI };

	/** @brief Configures bounded file rotation and optional console output for one channel. */
	struct LogChannelOptions {
		LogSource source = LogSource::Runtime;
		std::filesystem::path path;
		LogLevel minimum = LogLevel::Info;
		std::size_t file_bytes = 10u * 1024u * 1024u;
		std::size_t backups = 3u;
		bool console = true;
	};

	/** @brief Borrows channel settings until initialization returns. */
	struct LogOptions final : Configuration {
		std::span<LogChannelOptions const> channels;
	};

	/** @brief Configures the fixed physics step; settings are copied during initialization. */
	struct PhysicsOptions final : Configuration {
		float update_frequency = 60; ///< Fixed steps per second, in the range [1, 1000].
	};

	/** @brief Configures fixed animation sampling on the shared simulation thread.
	 * @note A node does not enable the subsystem; select Subsystem::Animation separately.
	 */
	struct AnimationOptions final : Configuration {
		float update_frequency = 60; ///< Samples per second, in the range [1, 1000].
	};

	/** @brief Selects backends for the optional Script subsystem. */
	enum class ScriptLanguage : std::uint32_t {
		None = 0,
		Lua = 1u << 0,
		AngelScript = 1u << 1
	};

	/** @brief Combines scripting backend selections. */
	[[nodiscard]] constexpr ScriptLanguage operator|(ScriptLanguage left, ScriptLanguage right) noexcept {
		return static_cast<ScriptLanguage>(
		    static_cast<std::uint32_t>(left) | static_cast<std::uint32_t>(right)
		);
	}

	/** @brief Returns scripting backends shared by both masks. */
	[[nodiscard]] constexpr ScriptLanguage operator&(ScriptLanguage left, ScriptLanguage right) noexcept {
		return static_cast<ScriptLanguage>(
		    static_cast<std::uint32_t>(left) & static_cast<std::uint32_t>(right)
		);
	}

	/** @brief Configures scripting backends and Lua module search templates.
	 * @note Applies when Script is selected directly or enabled by Asset. Script defaults
	 * to Lua and requires at least one backend.
	 * Search paths own their native representation and are encoded into Lua-owned UTF-8 strings during initialization.
	 */
	struct ScriptOptions final : Configuration {
		ScriptLanguage languages = ScriptLanguage::Lua; ///< Backends initialized during Runtime construction.
		/// @brief Supplies package.path search templates; an empty path preserves Lua defaults.
		fs::path lua_module_search_path;
		/// @brief Supplies package.cpath search templates; an empty path preserves Lua defaults.
		fs::path lua_native_module_search_path;
	};

	/** @brief Identifies the application and configures one Runtime instance.
	 * @note Keep application_name valid for the lifetime of the Runtime. The configuration chain
	 * is used during construction.
	 */
	struct RuntimeDescriptor {
		Subsystem subsystems = Subsystem::None; ///< Optional subsystems to initialize.
		std::string_view application_name = "DemoGame"; ///< Application name reported to the RHI.
		ApplicationVersion application_version; ///< Application version reported to the RHI.
		Configuration const* next =
		    nullptr; ///< Borrowed overrides; missing nodes select subsystem defaults.
#if defined(__ANDROID__)
		std::filesystem::path
		    cache_root; ///< Required absolute application cache directory; copied during initialization.
#endif
	};

} // namespace fyuu_engine
