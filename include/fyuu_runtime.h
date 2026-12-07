#pragma once
/** @file fyuu_runtime.h
 * \~english
 * @brief Runtime instance initialization and subsystem configuration.
 * \~chinese
 * @brief Runtime 实例初始化和子系统配置。
 * \~
 */
#include "api_macro.h"
#include "fyuu_types.h"

#if defined(__cplusplus)
extern "C" {
#endif

/**
 * \~english
 * @brief Initializes the header of a Fyuu_LogOptions aggregate.
 * \~chinese
 * @brief 初始化 Fyuu_LogOptions 聚合体的头部。
 * \~
 */
#define FYUU_LOG_OPTIONS_HEADER_INIT(Next)                                                         \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_LOG, Next)

/**
 * \~english
 * @brief Initializes the header of a Fyuu_ScriptOptions aggregate.
 * \~chinese
 * @brief 初始化 Fyuu_ScriptOptions 聚合体的头部。
 * \~
 */
#define FYUU_SCRIPT_OPTIONS_HEADER_INIT(Next)                                                      \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_SCRIPT, Next)

/**
 * \~english
 * @brief Initializes the header of a Fyuu_PhysicsOptions aggregate.
 * \~chinese
 * @brief 初始化 Fyuu_PhysicsOptions 聚合体的头部。
 * \~
 */
#define FYUU_PHYSICS_OPTIONS_HEADER_INIT(Next)                                                     \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_PHYSICS, Next)

/**
 * \~english
 * @brief Initializes the header of a Fyuu_AnimationOptions aggregate.
 * \~chinese
 * @brief 初始化 Fyuu_AnimationOptions 聚合体的头部。
 * \~
 */
#define FYUU_ANIMATION_OPTIONS_HEADER_INIT(Next)                                                   \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_ANIMATION, Next)

/**
 * \~english
 * @brief Subsystem initialization bits, combined in Fyuu_RuntimeDescriptor::subsystems.
 * \~chinese
 * @brief 在 Fyuu_RuntimeDescriptor::subsystems 中组合的子系统初始化位。
 * \~
 */
typedef enum Fyuu_Subsystem {
	FYUU_SUBSYSTEM_LOG = 1u << 0,       /**<
	 * \~english
	 * Logging.
	 * \~chinese
	 * 日志。
	 * \~
	 */
	FYUU_SUBSYSTEM_PHYSICS = 1u << 1,   /**<
	 * \~english
	 * Physics.
	 * \~chinese
	 * 物理仿真。
	 * \~
	 */
	FYUU_SUBSYSTEM_ANIMATION = 1u << 2, /**<
	 * \~english
	 * Animation.
	 * \~chinese
	 * 动画。
	 * \~
	 */
	FYUU_SUBSYSTEM_SCRIPT = 1u << 3,    /**<
	 * \~english
	 * Scripting.
	 * \~chinese
	 * 脚本。
	 * \~
	 */
	FYUU_SUBSYSTEM_ASSET = 1u << 4,     /**<
	 * \~english
	 * Assets, with scripting enabled as a dependency.
	 * \~chinese
	 * 资源系统，同时启用依赖的脚本系统。
	 * \~
	 */
} Fyuu_Subsystem;

/**
 * \~english
 * @brief Language bits for the optional Script subsystem.
 * \~chinese
 * @brief 可选 Script 子系统的语言选择位。
 * \~
 */
typedef enum Fyuu_ScriptLanguage {
	FYUU_SCRIPT_LANGUAGE_LUA = 1u << 0,         /**<
	 * \~english
	 * Lua.
	 * \~chinese
	 * Lua。
	 * \~
	 */
	FYUU_SCRIPT_LANGUAGE_ANGELSCRIPT = 1u << 1 /**<
	 * \~english
	 * AngelScript.
	 * \~chinese
	 * AngelScript。
	 * \~
	 */
} Fyuu_ScriptLanguage;

/**
 * \~english
 * @brief Log severity, ordered from least to most severe.
 * \~chinese
 * @brief 按从低到高排列的日志严重级别。
 * \~
 */
typedef enum Fyuu_LogLevel {
	FYUU_LOG_LEVEL_TRACE = 0,   /**<
	 * \~english
	 * Fine-grained execution tracing.
	 * \~chinese
	 * 细粒度的执行跟踪。
	 * \~
	 */
	FYUU_LOG_LEVEL_DEBUG = 1,   /**<
	 * \~english
	 * Diagnostic details used during development.
	 * \~chinese
	 * 开发期间使用的诊断细节。
	 * \~
	 */
	FYUU_LOG_LEVEL_INFO = 2,    /**<
	 * \~english
	 * Normal operational information.
	 * \~chinese
	 * 正常运行信息。
	 * \~
	 */
	FYUU_LOG_LEVEL_WARNING = 3, /**<
	 * \~english
	 * Recoverable or unexpected conditions.
	 * \~chinese
	 * 可恢复或意外的情况。
	 * \~
	 */
	FYUU_LOG_LEVEL_ERROR = 4,   /**<
	 * \~english
	 * An operation failed.
	 * \~chinese
	 * 操作失败。
	 * \~
	 */
	FYUU_LOG_LEVEL_FATAL = 5    /**<
	 * \~english
	 * A failure prevents continued operation.
	 * \~chinese
	 * 导致无法继续运行的故障。
	 * \~
	 */
} Fyuu_LogLevel;

/**
 * \~english
 * @brief Log sources, independent of subsystem enable bits and configuration types.
 * \~chinese
 * @brief 日志来源，与子系统启用位和配置类型无关。
 * \~
 */
typedef enum Fyuu_LogSource {
	FYUU_LOG_SOURCE_LOG = 0,     /**<
	 * \~english
	 * Log implementation.
	 * \~chinese
	 * 日志实现。
	 * \~
	 */
	FYUU_LOG_SOURCE_RUNTIME = 1, /**<
	 * \~english
	 * Runtime core.
	 * \~chinese
	 * Runtime 核心。
	 * \~
	 */
	FYUU_LOG_SOURCE_RHI = 2,     /**<
	 * \~english
	 * Rendering hardware interface.
	 * \~chinese
	 * 渲染硬件接口。
	 * \~
	 */
} Fyuu_LogSource;

/**
 * \~english
 * @brief Output configuration for one log source.
 * \~chinese
 * @brief 单个日志来源的输出配置。
 * \~
 */
typedef struct Fyuu_LogChannelOptions {
	Fyuu_LogSource source; /**<
	 * \~english
	 * Selects an internally fixed channel name.
	 * \~chinese
	 * 选择内部固定的通道名。
	 * \~
	 */
	Fyuu_StringView path;  /**<
	 * \~english
	 * Nonempty UTF-8 file path; must not contain newlines.
	 * \~chinese
	 * 非空的 UTF-8 文件路径，不得含换行符。
	 * \~
	 */
	Fyuu_LogLevel minimum; /**<
	 * \~english
	 * Minimum severity to write to file or console.
	 * \~chinese
	 * 写入文件或控制台的最低严重级别。
	 * \~
	 */
	size_t file_bytes;     /**<
	 * \~english
	 * Maximum file size in bytes before rotation.
	 * \~chinese
	 * 触发轮转的最大文件字节数。
	 * \~
	 */
	size_t backups;        /**<
	 * \~english
	 * Maximum number of rotated files to retain.
	 * \~chinese
	 * 保留的轮转文件数上限。
	 * \~
	 */
	bool console;          /**<
	 * \~english
	 * Whether to write to the console in addition to the file.
	 * \~chinese
	 * 是否同时写入控制台。
	 * \~
	 */
} Fyuu_LogChannelOptions;

/**
 * \~english
 * @brief Logging configuration; initialize its prefix with FYUU_LOG_OPTIONS_HEADER_INIT.
 * @note Applied only when FYUU_SUBSYSTEM_LOG is enabled. Each channel selects
 * one source; duplicate sources are rejected. An empty array creates no channels.
 * \~chinese
 * @brief 日志配置，使用 FYUU_LOG_OPTIONS_HEADER_INIT 初始化其前缀。
 * @note 仅在启用 FYUU_SUBSYSTEM_LOG 时应用。每个通道选择一个来源，来源不可重复。空数组不创建通道。
 * \~
 */
typedef struct Fyuu_LogOptions {
	FYUU_CONFIGURATION_HEADER
	Fyuu_LogChannelOptions const*
	    channels; /**<
	     * \~english
	     * Borrowed channel array; null only when channel_count is zero.
	     * \~chinese
	     * 借用的通道数组。仅在 channel_count 为零时可为空。
	     * \~
	     */
	size_t
	    channel_count; /**<
	     * \~english
	     * Number of channel entries, borrowed until initialization completes.
	     * \~chinese
	     * 通道条目数。条目借用至初始化完成。
	     * \~
	     */
} Fyuu_LogOptions;

/**
 * \~english
 * @brief Selects script languages and Lua module search paths.
 * @note Initialize its prefix with FYUU_SCRIPT_OPTIONS_HEADER_INIT. Settings apply when either
 * FYUU_SUBSYSTEM_SCRIPT or FYUU_SUBSYSTEM_ASSET is enabled. Without this node, enabled scripting
 * selects Lua. A provided node must select at least one supported language. Lua path fields
 * are read only when languages includes LUA. Zero len represents an empty path and preserves the
 * corresponding Lua default, whether str is null or nonnull. Null str with nonzero len is invalid.
 * Nonempty UTF-8 paths are copied into owning filesystem paths during configuration conversion.
 * Lua path fields are ignored when LUA is not selected. Strings are borrowed until Runtime
 * construction completes and need not be null terminated.
 * \~chinese
 * @brief 选择脚本语言和 Lua 模块搜索路径。
 * @note 使用 FYUU_SCRIPT_OPTIONS_HEADER_INIT 初始化前缀。启用 FYUU_SUBSYSTEM_SCRIPT 或 FYUU_SUBSYSTEM_ASSET 时应用。
 * 省略节点时，已启用的脚本系统使用 Lua。提供节点时至少选择一种受支持的语言。仅在 languages 包含 LUA 时读取 Lua 路径。len 为零表示空路径，保留相应 Lua 默认值，
 * 此时 str 可空也可非空。非零 len 要求 str 非空。转换配置时，将非空 UTF-8 路径复制到拥有存储的文件系统路径对象中。未选择 LUA 时忽略 Lua 路径字段。
 * 字符串借用至 Runtime 构造完成，无需以空字符结尾。
 * \~
 */
typedef struct Fyuu_ScriptOptions {
	FYUU_CONFIGURATION_HEADER
	uint32_t languages; /**<
	 * \~english
	 * Nonzero OR of supported Fyuu_ScriptLanguage bits.
	 * \~chinese
	 * 由受支持的 Fyuu_ScriptLanguage 位按位或组合，结果须非零。
	 * \~
	 */
	Fyuu_StringView lua_module_search_path;        /**<
	 * \~english
	 * UTF-8 Lua package.path; empty preserves its default.
	 * \~chinese
	 * UTF-8 的 Lua package.path。空值保留默认值。
	 * \~
	 */
	Fyuu_StringView lua_native_module_search_path; /**<
	 * \~english
	 * UTF-8 Lua package.cpath; empty preserves its default.
	 * \~chinese
	 * UTF-8 的 Lua package.cpath。空值保留默认值。
	 * \~
	 */
} Fyuu_ScriptOptions;

/**
 * \~english
 * @brief Configures the fixed physics step on the shared Runtime update thread.
 * @note Initialize with FYUU_PHYSICS_OPTIONS_HEADER_INIT. The node does not enable the subsystem.
 * Set update_frequency to 60 for the default rate, or another finite value in [1, 1000].
 * \~chinese
 * @brief 配置共享 Runtime 更新线程的固定物理步长。
 * @note 使用 FYUU_PHYSICS_OPTIONS_HEADER_INIT 初始化，并单独启用物理子系统。update_frequency 为 60 时使用默认频率，
 * 也可使用 [1, 1000] 内的其他有限值。
 * \~
 */
typedef struct Fyuu_PhysicsOptions {
	FYUU_CONFIGURATION_HEADER
	float update_frequency;
} Fyuu_PhysicsOptions;

/**
 * \~english
 * @brief Configures fixed animation sampling on the shared Runtime update thread.
 * @note Initialize with FYUU_ANIMATION_OPTIONS_HEADER_INIT. The node does not enable the subsystem.
 * Set update_frequency to 60 for the default rate, or another finite value in [1, 1000].
 * \~chinese
 * @brief 配置共享 Runtime 更新线程上的固定步长动画采样。
 * @note 使用 FYUU_ANIMATION_OPTIONS_HEADER_INIT 初始化，并单独启用动画子系统。update_frequency 为 60 时使用默认频率，
 * 也可使用 [1, 1000] 内的其他有限值。
 * \~
 */
typedef struct Fyuu_AnimationOptions {
	FYUU_CONFIGURATION_HEADER
	float update_frequency;
} Fyuu_AnimationOptions;

/**
 * \~english
 * @brief Configuration for one engine instance.
 * @note Initializes the core RHI context after optional logging. Configuration pointers and channel paths
 * are borrowed during this call; the logger copies the required settings and path.
 * \~chinese
 * @brief 单个引擎实例的配置。
 * @note 核心 RHI 上下文在可选日志系统之后初始化。此调用期间借用配置指针和通道路径，日志系统复制所需的设置和路径。
 * \~
 */
typedef struct Fyuu_RuntimeDescriptor {
	Fyuu_StringView
	    application_name; /**<
	     * \~english
	     * Nonempty UTF-8 frontend name used for engine caches and diagnostics.
	     * \~chinese
	     * 供引擎缓存和诊断使用的非空 UTF-8 应用名称。
	     * \~
	     */
	Fyuu_Version application_version; /**<
	 * \~english
	 * Frontend version reported to the backend.
	 * \~chinese
	 * 报告给后端的应用版本。
	 * \~
	 */
#if defined(__ANDROID__)
	Fyuu_StringView
	    cache_root; /**<
	     * \~english
	     * Required absolute UTF-8 application cache directory; borrowed only during initialization.
	     * \~chinese
	     * 必需的绝对 UTF-8 应用缓存目录，仅在初始化期间借用。
	     * \~
	     */
#endif                   // defined(__ANDROID__)
	uint32_t subsystems; /**<
	 * \~english
	 * OR of Fyuu_Subsystem bits; zero requests no optional subsystems.
	 * \~chinese
	 * 以按位或组合 Fyuu_Subsystem 位。零表示不启用可选子系统。
	 * \~
	 */
	void const* next;    /**<
	 * \~english
	 * Optional subsystem configuration; null for default settings.
	 * \~chinese
	 * 可选子系统配置。空指针选择默认设置。
	 * \~
	 */
} Fyuu_RuntimeDescriptor;

/**
 * \~english
 * @brief Opaque engine instance created by Fyuu_CreateRuntime.
 * \~chinese
 * @brief 由 Fyuu_CreateRuntime 创建的不透明引擎实例。
 * \~
 */
typedef struct Fyuu_Runtime Fyuu_Runtime;

/**
 * \~english
 * @brief Constructs and registers the active C engine instance.
 * @param descriptor Configuration borrowed during initialization. Keep application_name bytes valid
 * for the lifetime of the instance.
 * @param output Receives the new instance on success.
 * @param error Optional caller-owned UTF-8 diagnostic buffer.
 * @note Select optional subsystems using descriptor->subsystems. Asset automatically enables Script,
 * which uses Lua when no script configuration is supplied.
 * Does not create a renderer device; the caller owns its event loop.
 * Every successful call must be paired with Fyuu_DestroyRuntime.
 * \~chinese
 * @brief 构造并登记当前活动的 C 引擎实例。
 * @param descriptor 初始化期间借用的配置。application_name 的字节须在实例存活期间保持有效。
 * @param output 成功时接收新实例。
 * @param error 调用方拥有的可选 UTF-8 诊断缓冲区。
 * @note 使用 descriptor->subsystems 选择可选子系统。Asset 自动启用 Script。未提供脚本配置时使用 Lua。渲染设备由调用方另行创建，事件循环由调用方管理。
 * 每次成功创建须配对调用 Fyuu_DestroyRuntime。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_CreateRuntime(
	Fyuu_RuntimeDescriptor const* descriptor,
	Fyuu_Runtime** output,
	Fyuu_ErrorBuffer* error
) NOEXCEPT;

/**
 * \~english
 * @brief Destroys one engine instance and retires its subsystems in reverse initialization order.
 * @param runtime Instance returned by Fyuu_CreateRuntime; null is rejected.
 * @param error Optional caller-owned UTF-8 diagnostic buffer.
 * @warning Destroy renderers, worlds and animation players borrowed from this instance first.
 * Call before unloading the library, never from a worker callback.
 * \~chinese
 * @brief 销毁一个引擎实例，并按初始化的逆序停止其子系统。
 * @param runtime Fyuu_CreateRuntime 返回的实例。拒绝空值。
 * @param error 调用方拥有的可选 UTF-8 诊断缓冲区。
 * @warning 先销毁从此实例借用服务的渲染器、场景和动画播放器。在卸载库之前调用，禁止在工作线程回调中调用。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_DestroyRuntime(
	Fyuu_Runtime* runtime,
	Fyuu_ErrorBuffer* error
) NOEXCEPT;

#if defined(__cplusplus)
} // extern "C"
#endif
