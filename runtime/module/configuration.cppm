/** @file configuration.cppm
 * \~english
 * @brief Runtime instance descriptors and optional subsystem configuration.
 * \~chinese
 * @brief Runtime 实例描述符和可选子系统的配置。
 * \~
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
	/**
	 * \~english
	 * @brief Standard filesystem path types used by engine configuration.
	 * \~chinese
	 * @brief 引擎配置使用的标准文件系统路径类型。
	 * \~
	 */
	namespace fs = std::filesystem;

	/**
	 * \~english
	 * @brief Selects optional subsystems independently of their configuration nodes.
	 * \~chinese
	 * @brief 独立于配置节点选择可选子系统。
	 * \~
	 */
	enum class Subsystem : std::uint32_t {
		None = 0,
		Log = 1u << 0,
		Physics = 1u << 1,
		Animation = 1u << 2,
		Script = 1u << 3,
		Asset = 1u << 4 /**<
		 * \~english
		 * Enables the Script subsystem as a dependency.
		 * \~chinese
		 * 同时启用依赖的 Script 子系统。
		 * \~
		 */
	};

	/**
	 * \~english
	 * @brief Combines subsystem selections.
	 * \~chinese
	 * @brief 合并两个子系统选择。
	 * \~
	 */
	[[nodiscard]] constexpr Subsystem operator|(Subsystem left, Subsystem right) noexcept {
		return static_cast<Subsystem>(
		    static_cast<std::uint32_t>(left) | static_cast<std::uint32_t>(right)
		);
	}

	/**
	 * \~english
	 * @brief Returns subsystem selections shared by both masks.
	 * \~chinese
	 * @brief 返回两个掩码共同选定的子系统。
	 * \~
	 */
	[[nodiscard]] constexpr Subsystem operator&(Subsystem left, Subsystem right) noexcept {
		return static_cast<Subsystem>(
		    static_cast<std::uint32_t>(left) & static_cast<std::uint32_t>(right)
		);
	}

	/**
	 * \~english
	 * @brief Identifies the concrete configuration node.
	 * \~chinese
	 * @brief 标识配置节点的具体类型。
	 * \~
	 */
	enum class ConfigurationType { Log, Physics, Animation, Script };

	/**
	 * \~english
	 * @brief Borrows a typed configuration chain without virtual dispatch or ownership.
	 * \~chinese
	 * @brief 以类型化方式借用配置链，无需虚函数派发或接管所有权。
	 * \~
	 */
	struct Configuration {
		ConfigurationType const type;
		Configuration const* next;
	};

	/**
	 * \~english
	 * @brief Identifies an application release.
	 * \~chinese
	 * @brief 标识应用的发布版本。
	 * \~
	 */
	struct ApplicationVersion {
		std::uint8_t variant = 0;
		std::uint8_t major = 0;
		std::uint8_t minor = 1;
		std::uint8_t patch = 0;
	};

	/**
	 * \~english
	 * @brief Orders log messages from tracing through fatal failures.
	 * \~chinese
	 * @brief 按从跟踪到致命错误的顺序排列日志严重级别。
	 * \~
	 */
	enum class LogLevel { Trace, Debug, Info, Warning, Error, Fatal };

	/**
	 * \~english
	 * @brief Selects an engine-owned logging channel.
	 * \~chinese
	 * @brief 选择由引擎持有的日志通道。
	 * \~
	 */
	enum class LogSource { Log, Runtime, RHI };

	/**
	 * \~english
	 * @brief Configures bounded file rotation and optional console output for one channel.
	 * \~chinese
	 * @brief 配置单个通道的有界文件轮转和可选控制台输出。
	 * \~
	 */
	struct LogChannelOptions {
		LogSource source = LogSource::Runtime;
		std::filesystem::path path;
		LogLevel minimum = LogLevel::Info;
		std::size_t file_bytes = 10u * 1024u * 1024u;
		std::size_t backups = 3u;
		bool console = true;
	};

	/**
	 * \~english
	 * @brief Borrows channel settings until initialization returns.
	 * \~chinese
	 * @brief 在初始化返回前借用通道配置。
	 * \~
	 */
	struct LogOptions final : Configuration {
		std::span<LogChannelOptions const> channels;
	};

	/**
	 * \~english
	 * @brief Configures the fixed physics step; settings are copied during initialization.
	 * \~chinese
	 * @brief 配置物理仿真的固定步长。初始化期间复制配置。
	 * \~
	 */
	struct PhysicsOptions final : Configuration {
		float update_frequency = 60; /**<
		 * \~english
		 * Fixed steps per second, in the range [1, 1000].
		 * \~chinese
		 * 每秒固定步数，范围为 [1, 1000]。
		 * \~
		 */
	};

	/**
	 * \~english
	 * @brief Configures fixed animation sampling on the shared simulation thread.
	 * @note A node does not enable the subsystem; select Subsystem::Animation separately.
	 * \~chinese
	 * @brief 配置共享仿真线程上的固定步长动画采样。
	 * @note 还需使用 Subsystem::Animation 启用该子系统。
	 * \~
	 */
	struct AnimationOptions final : Configuration {
		float update_frequency = 60; /**<
		 * \~english
		 * Samples per second, in the range [1, 1000].
		 * \~chinese
		 * 每秒采样次数，范围为 [1, 1000]。
		 * \~
		 */
	};

	/**
	 * \~english
	 * @brief Selects backends for the optional Script subsystem.
	 * \~chinese
	 * @brief 为可选 Script 子系统选择后端。
	 * \~
	 */
	enum class ScriptLanguage : std::uint32_t {
		None = 0,
		Lua = 1u << 0,
		AngelScript = 1u << 1
	};

	/**
	 * \~english
	 * @brief Combines scripting backend selections.
	 * \~chinese
	 * @brief 合并两个脚本后端选择。
	 * \~
	 */
	[[nodiscard]] constexpr ScriptLanguage operator|(ScriptLanguage left, ScriptLanguage right) noexcept {
		return static_cast<ScriptLanguage>(
		    static_cast<std::uint32_t>(left) | static_cast<std::uint32_t>(right)
		);
	}

	/**
	 * \~english
	 * @brief Returns scripting backends shared by both masks.
	 * \~chinese
	 * @brief 返回两个掩码共同选中的脚本后端。
	 * \~
	 */
	[[nodiscard]] constexpr ScriptLanguage operator&(ScriptLanguage left, ScriptLanguage right) noexcept {
		return static_cast<ScriptLanguage>(
		    static_cast<std::uint32_t>(left) & static_cast<std::uint32_t>(right)
		);
	}

	/**
	 * \~english
	 * @brief Configures scripting backends and Lua module search templates.
	 * @note Applies when Script is selected directly or enabled by Asset. Script defaults
	 * to Lua and requires at least one backend.
	 * Search paths own their native representation and are encoded into Lua-owned UTF-8 strings during initialization.
	 * \~chinese
	 * @brief 配置脚本后端和 Lua 模块搜索模板。
	 * @note 直接启用 Script 或随 Asset 启用 Script 时生效。Script 默认使用 Lua，且至少需要一个后端。搜索路径持有原生表示，初始化时编码为 Lua 持有的 UTF-8 字符串。
	 * \~
	 */
	struct ScriptOptions final : Configuration {
		ScriptLanguage languages = ScriptLanguage::Lua; /**<
		 * \~english
		 * Backends initialized during Runtime construction.
		 * \~chinese
		 * 构建 Runtime 时初始化的后端。
		 * \~
		 */
		/**
		 * \~english
		 * @brief Supplies package.path search templates; an empty path preserves Lua defaults.
		 * \~chinese
		 * @brief 指定 package.path 的搜索模板。空路径保留 Lua 默认设置。
		 * \~
		 */
		fs::path lua_module_search_path;
		/**
		 * \~english
		 * @brief Supplies package.cpath search templates; an empty path preserves Lua defaults.
		 * \~chinese
		 * @brief 指定 package.cpath 的搜索模板。空路径保留 Lua 默认设置。
		 * \~
		 */
		fs::path lua_native_module_search_path;
	};

	/**
	 * \~english
	 * @brief Identifies the application and configures one Runtime instance.
	 * @note Keep application_name valid for the lifetime of the Runtime. The configuration chain
	 * is used during construction.
	 * \~chinese
	 * @brief 标识应用并配置一个 Runtime 实例。
	 * @note application_name 须在 Runtime 存活期间保持有效。配置链仅在构造期间使用。
	 * \~
	 */
	struct RuntimeDescriptor {
		Subsystem subsystems = Subsystem::None; /**<
		 * \~english
		 * Optional subsystems to initialize.
		 * \~chinese
		 * 要初始化的可选子系统。
		 * \~
		 */
		std::string_view application_name = "DemoGame"; /**<
		 * \~english
		 * Application name reported to the RHI.
		 * \~chinese
		 * 报告给 RHI 的应用名称。
		 * \~
		 */
		ApplicationVersion application_version; /**<
		 * \~english
		 * Application version reported to the RHI.
		 * \~chinese
		 * 报告给 RHI 的应用版本。
		 * \~
		 */
		Configuration const* next =
		    nullptr; /**<
		     * \~english
		     * Borrowed overrides; missing nodes select subsystem defaults.
		     * \~chinese
		     * 借用的覆盖配置，缺失的节点使用子系统默认值。
		     * \~
		     */
#if defined(__ANDROID__)
		std::filesystem::path
		    cache_root; /**<
		     * \~english
		     * Required absolute application cache directory; copied during initialization.
		     * \~chinese
		     * 必需的绝对应用缓存目录，在初始化期间复制。
		     * \~
		     */
#endif
	};

} // namespace fyuu_engine
