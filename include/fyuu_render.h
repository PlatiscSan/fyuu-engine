#pragma once
/** @file fyuu_render.h
 * @brief Renderer ownership, device selection and backend queries.
 */
#include "api_macro.h"
#include "fyuu_types.h"

#if defined(__cplusplus)
extern "C" {
#endif

/** @brief Opaque renderer owning one logical device and its rendering resources. */
typedef struct Fyuu_Renderer Fyuu_Renderer;

/** @brief Physical-device selection strategy within the requested rendering backend. */
typedef enum Fyuu_DeviceSelectionPolicy {
	FYUU_DEVICE_SELECTION_PREFER_PERFORMANCE = 0,      /**< Device type, then memory. */
	FYUU_DEVICE_SELECTION_PREFER_INTEGRATED = 1,       /**< Integrated GPU, then performance. */
	FYUU_DEVICE_SELECTION_MOST_DEDICATED_MEMORY = 2,   /**< Largest memory, then device type. */
	FYUU_DEVICE_SELECTION_MOST_FEATURES = 3,           /**< Most optional capabilities. */
	FYUU_DEVICE_SELECTION_PREFER_VENDOR = 4,           /**< Vendor preference, then performance. */
	FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES = 5     /**< Fastest adapter covering all requirements. */
} Fyuu_DeviceSelectionPolicy;

/** @brief Optional shader stages an adapter may expose through its RHI backend. */
typedef struct Fyuu_DeviceCapabilities {
	bool mesh_shader;
	bool task_shader;
	bool ray_tracing_pipeline;
	bool acceleration_structure;
} Fyuu_DeviceCapabilities;

/** @brief Physical-device selection; only the union member named by policy is read.
 * @note Initialize policy and only the union member it selects.
 */
typedef struct Fyuu_DeviceSelection {
	Fyuu_DeviceSelectionPolicy policy;
	union {
		uint32_t vendor_id;               /**< FYUU_DEVICE_SELECTION_PREFER_VENDOR. */
		Fyuu_DeviceCapabilities required; /**< FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES. */
	};
} Fyuu_DeviceSelection;

/** @brief Creates an independent renderer inside the active engine instance.
 * @param backend Requested backend, or FYUU_RENDER_BACKEND_DEFAULT.
 * @param selection Physical-device selection; must not be null and is borrowed only for this call.
 * @param output Receives the owned renderer on success; unchanged on failure.
 * @param error Optional caller-owned UTF-8 diagnostic buffer.
 * @note Failure creates no renderer and does not prevent retrying.
 * Destroy the renderer before Fyuu_DestroyRuntime. No surface or output is created.
 * Default backend selection picks the first backend in RHI's platform-specific preference order.
 * An explicit backend never silently falls back to another backend.
 * @warning Serialize creation and destruction with process initialization, shutdown,
 * and other renderer lifecycle calls. Respect the selected backend's thread affinity.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererCreate(
    Fyuu_RenderBackend backend,
    Fyuu_DeviceSelection const* selection,
    Fyuu_Renderer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;

/** @brief Destroys a renderer; null is accepted.
 * @note Release all dependent resources and stop concurrent operations before destruction.
 * Pending renderer work must complete before its device resources are destroyed.
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_RendererDestroy(Fyuu_Renderer* renderer, Fyuu_ErrorBuffer* error) NOEXCEPT;

/** @brief Reports the concrete backend of a live renderer.
 * @param renderer Renderer to query.
 * @param output Receives the backend only on success.
 * @param error Optional caller-owned diagnostic buffer for the query.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererGetBackend(
    Fyuu_Renderer const* renderer,
    Fyuu_RenderBackend* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;

/** @brief Opaque RAII owner of a Renderer output registration. */
typedef struct Fyuu_RenderOutput Fyuu_RenderOutput;
typedef struct Fyuu_RenderOperation Fyuu_RenderOperation;
/** @brief Receives the completed render and caller context.
 * @note May run before the start call returns or on a native worker. Never throw across this boundary.
 * The callback receives ownership of the operation and may retrieve its result and destroy it immediately; retain readback storage until notification.
 */
typedef void (LIB_CALL *Fyuu_RenderCallback)(Fyuu_RenderOperation* operation, void* user_data) NOEXCEPT;
/** @brief Fixed output dimensions and optional borrowed platform window; null window renders offscreen. */
typedef struct Fyuu_RenderOutputDescriptor {
    uint32_t width;
    uint32_t height;
    Fyuu_SurfaceTarget const* window;
    float clear[4];
    /** @brief RGBA8 Unorm or sRGB attachment format; sRGB outputs are encoded for display. */
    Fyuu_TextureFormat color_format;
} Fyuu_RenderOutputDescriptor;
/** @brief Selects one active World camera, output and pixel viewport. */
typedef struct Fyuu_RenderView {
    uint64_t camera_id;
    Fyuu_RenderOutput const* output;
    float x, y, width, height;
    /** @brief Optional exact-sized, tightly packed RGBA8 final-output buffer; exclusively borrowed until completion notification. */
    uint8_t* readback;
    size_t readback_size;
} Fyuu_RenderView;
/** @brief Completed view and distinct output counts. */
typedef struct Fyuu_RenderResult {
    size_t rendered_views;
    size_t rendered_outputs;
} Fyuu_RenderResult;
/** @brief Creates an output guard; the native window must outlive output retirement and active rendering.
 * @note Descriptor storage is borrowed only until return. Window buffering is currently fixed at three.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererCreateOutput(
    Fyuu_Renderer* renderer, Fyuu_RenderOutputDescriptor const* descriptor,
    Fyuu_RenderOutput** output, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Retires an output; active native submissions retain its resources. Null is accepted. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderOutputDestroy(Fyuu_RenderOutput* output, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Captures ordered views and submits rendering without blocking for GPU completion.
 * @note World input and view handles must remain stable until return. Readback memory must remain exclusively writable until notification.
 * Completion is required and may arrive before return. Starting failure delivers no operation or callback.
 * The completion callback receives sole ownership of the operation and may retrieve its result and destroy it immediately.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererRender(
    Fyuu_Renderer* renderer, Fyuu_World const* world, Fyuu_RenderView const* views,
    size_t count, Fyuu_RenderCallback Complete, void* user_data,
Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Retrieves completed view/output counts once and rethrows execution failures through C diagnostics. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderOperationGetResult(Fyuu_RenderOperation* operation, Fyuu_RenderResult* output, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Destroys a completed render operation; null is accepted. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderOperationDestroy(Fyuu_RenderOperation* operation, Fyuu_ErrorBuffer* error) NOEXCEPT;

#if defined(__cplusplus)
} // extern "C"
#endif
