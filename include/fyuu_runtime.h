#pragma once
/** @file fyuu_runtime.h
 * @brief Runtime instance initialization and subsystem configuration.
 */
#include "api_macro.h"
#include "fyuu_types.h"

#if defined(__cplusplus)
extern "C" {
#endif

/** @brief Initializes the header of a Fyuu_LogOptions aggregate. */
#define FYUU_LOG_OPTIONS_HEADER_INIT(Next)                                                         \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_LOG, Next)

/** @brief Initializes the header of a Fyuu_ScriptOptions aggregate. */
#define FYUU_SCRIPT_OPTIONS_HEADER_INIT(Next)                                                      \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_SCRIPT, Next)

/** @brief Initializes the header of a Fyuu_PhysicsOptions aggregate. */
#define FYUU_PHYSICS_OPTIONS_HEADER_INIT(Next)                                                     \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_PHYSICS, Next)

/** @brief Initializes the header of a Fyuu_AnimationOptions aggregate. */
#define FYUU_ANIMATION_OPTIONS_HEADER_INIT(Next)                                                   \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_ANIMATION, Next)

/** @brief Subsystem initialization bits, combined in Fyuu_RuntimeDescriptor::subsystems. */
typedef enum Fyuu_Subsystem {
	FYUU_SUBSYSTEM_LOG = 1u << 0,       /**< Logging. */
	FYUU_SUBSYSTEM_PHYSICS = 1u << 1,   /**< Physics. */
	FYUU_SUBSYSTEM_ANIMATION = 1u << 2, /**< Animation. */
	FYUU_SUBSYSTEM_SCRIPT = 1u << 3,    /**< Scripting. */
	FYUU_SUBSYSTEM_ASSET = 1u << 4,     /**< Assets, with scripting enabled as a dependency. */
} Fyuu_Subsystem;

/** @brief Language bits for the optional Script subsystem. */
typedef enum Fyuu_ScriptLanguage {
	FYUU_SCRIPT_LANGUAGE_LUA = 1u << 0,         /**< Lua. */
	FYUU_SCRIPT_LANGUAGE_ANGELSCRIPT = 1u << 1 /**< AngelScript. */
} Fyuu_ScriptLanguage;

/** @brief Log severity, ordered from least to most severe. */
typedef enum Fyuu_LogLevel {
	FYUU_LOG_LEVEL_TRACE = 0,   /**< Fine-grained execution tracing. */
	FYUU_LOG_LEVEL_DEBUG = 1,   /**< Diagnostic details used during development. */
	FYUU_LOG_LEVEL_INFO = 2,    /**< Normal operational information. */
	FYUU_LOG_LEVEL_WARNING = 3, /**< Recoverable or unexpected conditions. */
	FYUU_LOG_LEVEL_ERROR = 4,   /**< An operation failed. */
	FYUU_LOG_LEVEL_FATAL = 5    /**< A failure prevents continued operation. */
} Fyuu_LogLevel;

/** @brief Log sources, independent of subsystem enable bits and configuration types. */
typedef enum Fyuu_LogSource {
	FYUU_LOG_SOURCE_LOG = 0,     /**< Log implementation. */
	FYUU_LOG_SOURCE_RUNTIME = 1, /**< Runtime core. */
	FYUU_LOG_SOURCE_RHI = 2,     /**< Rendering hardware interface. */
} Fyuu_LogSource;

/** @brief Output configuration for one log source. */
typedef struct Fyuu_LogChannelOptions {
	Fyuu_LogSource source; /**< Selects an internally fixed channel name. */
	Fyuu_StringView path;  /**< Nonempty UTF-8 file path; must not contain newlines. */
	Fyuu_LogLevel minimum; /**< Minimum severity to write to file or console. */
	size_t file_bytes;     /**< Maximum file size in bytes before rotation. */
	size_t backups;        /**< Maximum number of rotated files to retain. */
	bool console;          /**< Whether to write to the console in addition to the file. */
} Fyuu_LogChannelOptions;

/** @brief Logging configuration; initialize its prefix with FYUU_LOG_OPTIONS_HEADER_INIT.
 * @note Applied only when FYUU_SUBSYSTEM_LOG is enabled. Each channel selects
 * one source; duplicate sources are rejected. An empty array creates no channels.
 */
typedef struct Fyuu_LogOptions {
	FYUU_CONFIGURATION_HEADER
	Fyuu_LogChannelOptions const*
	    channels; /**< Borrowed channel array; null only when channel_count is zero. */
	size_t
	    channel_count; /**< Number of channel entries, borrowed until initialization completes. */
} Fyuu_LogOptions;

/** @brief Selects script languages and Lua module search paths.
 * @note Initialize its prefix with FYUU_SCRIPT_OPTIONS_HEADER_INIT. Settings apply when either
 * FYUU_SUBSYSTEM_SCRIPT or FYUU_SUBSYSTEM_ASSET is enabled. Without this node, enabled scripting
 * selects Lua. A provided node must select at least one supported language. Lua path fields
 * are read only when languages includes LUA. Zero len represents an empty path and preserves the
 * corresponding Lua default, whether str is null or nonnull. Null str with nonzero len is invalid.
 * Nonempty UTF-8 paths are copied into owning filesystem paths during configuration conversion.
 * Lua path fields are ignored when LUA is not selected. Strings are borrowed until Runtime
 * construction completes and need not be null terminated.
 */
typedef struct Fyuu_ScriptOptions {
	FYUU_CONFIGURATION_HEADER
	uint32_t languages; /**< Nonzero OR of supported Fyuu_ScriptLanguage bits. */
	Fyuu_StringView lua_module_search_path;        /**< UTF-8 Lua package.path; empty preserves its default. */
	Fyuu_StringView lua_native_module_search_path; /**< UTF-8 Lua package.cpath; empty preserves its default. */
} Fyuu_ScriptOptions;

/** @brief Configures the fixed physics step on the shared Runtime update thread.
 * @note Initialize with FYUU_PHYSICS_OPTIONS_HEADER_INIT. The node does not enable the subsystem.
 * Set update_frequency to 60 for the default rate, or another finite value in [1, 1000].
 */
typedef struct Fyuu_PhysicsOptions {
	FYUU_CONFIGURATION_HEADER
	float update_frequency;
} Fyuu_PhysicsOptions;

/** @brief Configures fixed animation sampling on the shared Runtime update thread.
 * @note Initialize with FYUU_ANIMATION_OPTIONS_HEADER_INIT. The node does not enable the subsystem.
 * Set update_frequency to 60 for the default rate, or another finite value in [1, 1000].
 */
typedef struct Fyuu_AnimationOptions {
	FYUU_CONFIGURATION_HEADER
	float update_frequency;
} Fyuu_AnimationOptions;

/** @brief Configuration for one engine instance; construction copies all string data.
 * @note Initializes the core RHI context after optional logging. Configuration pointers and channel paths
 * are borrowed during this call; the logger copies the required settings and path.
 */
typedef struct Fyuu_RuntimeDescriptor {
	Fyuu_StringView
	    application_name; /**< Nonempty UTF-8 frontend name used for engine caches and diagnostics. */
	Fyuu_Version application_version; /**< Frontend version reported to the backend. */
#if defined(__ANDROID__)
	Fyuu_StringView
	    cache_root; /**< Required absolute UTF-8 application cache directory; borrowed only during initialization. */
#endif                   // defined(__ANDROID__)
	uint32_t subsystems; /**< OR of Fyuu_Subsystem bits; zero requests no optional subsystems. */
	void const* next;    /**< Optional subsystem configuration; null for default settings. */
} Fyuu_RuntimeDescriptor;

/** @brief Opaque engine instance created by Fyuu_CreateRuntime. */
typedef struct Fyuu_Runtime Fyuu_Runtime;

/** @brief Constructs and registers the active C engine instance.
 * @param descriptor Configuration borrowed during initialization. Keep application_name bytes valid
 * for the lifetime of the instance.
 * @param output Receives the new instance on success.
 * @param error Optional caller-owned UTF-8 diagnostic buffer.
 * @note Select optional subsystems using descriptor->subsystems. Asset automatically enables Script,
 * which uses Lua when no script configuration is supplied.
 * Does not create a renderer device; the caller owns its event loop.
 * Every successful call must be paired with Fyuu_DestroyRuntime.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_CreateRuntime(
	Fyuu_RuntimeDescriptor const* descriptor,
	Fyuu_Runtime** output,
	Fyuu_ErrorBuffer* error
) NOEXCEPT;

/** @brief Destroys one engine instance and retires its subsystems in reverse initialization order.
 * @param runtime Instance returned by Fyuu_CreateRuntime; null is rejected.
 * @param error Optional caller-owned UTF-8 diagnostic buffer.
 * @warning Destroy renderers, worlds and animation players borrowed from this instance first.
 * Call before unloading the library, never from a worker callback.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_DestroyRuntime(
	Fyuu_Runtime* runtime,
	Fyuu_ErrorBuffer* error
) NOEXCEPT;

#if defined(__cplusplus)
} // extern "C"
#endif
