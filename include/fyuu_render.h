#pragma once
/** @file fyuu_render.h
 * \~english
 * @brief Renderer ownership, device selection and backend queries.
 * \~chinese
 * @brief 渲染器所有权、设备选择和后端查询。
 * \~
 */
#include "api_macro.h"
#include "fyuu_types.h"

#if defined(__cplusplus)
extern "C" {
#endif

/**
 * \~english
 * @brief Opaque renderer owning one logical device and its rendering resources.
 * \~chinese
 * @brief 拥有一个逻辑设备及其渲染资源的不透明渲染器。
 * \~
 */
typedef struct Fyuu_Renderer Fyuu_Renderer;

/**
 * \~english
 * @brief Physical-device selection strategy within the requested rendering backend.
 * \~chinese
 * @brief 在所请求的渲染后端内选择物理设备的策略。
 * \~
 */
typedef enum Fyuu_DeviceSelectionPolicy {
	FYUU_DEVICE_SELECTION_PREFER_PERFORMANCE = 0,      /**<
	 * \~english
	 * Device type, then memory.
	 * \~chinese
	 * 先比较设备类型，再比较显存。
	 * \~
	 */
	FYUU_DEVICE_SELECTION_PREFER_INTEGRATED = 1,       /**<
	 * \~english
	 * Integrated GPU, then performance.
	 * \~chinese
	 * 优先集成 GPU，然后比较性能。
	 * \~
	 */
	FYUU_DEVICE_SELECTION_MOST_DEDICATED_MEMORY = 2,   /**<
	 * \~english
	 * Largest memory, then device type.
	 * \~chinese
	 * 优先最大显存，再比较设备类型。
	 * \~
	 */
	FYUU_DEVICE_SELECTION_MOST_FEATURES = 3,           /**<
	 * \~english
	 * Most optional capabilities.
	 * \~chinese
	 * 优先可选能力最多的设备。
	 * \~
	 */
	FYUU_DEVICE_SELECTION_PREFER_VENDOR = 4,           /**<
	 * \~english
	 * Vendor preference, then performance.
	 * \~chinese
	 * 优先选定厂商，再比较性能。
	 * \~
	 */
	FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES = 5     /**<
	 * \~english
	 * Fastest adapter covering all requirements.
	 * \~chinese
	 * 满足全部要求且速度最快的适配器。
	 * \~
	 */
} Fyuu_DeviceSelectionPolicy;

/**
 * \~english
 * @brief Optional shader stages an adapter may expose through its RHI backend.
 * \~chinese
 * @brief 适配器可通过 RHI 后端提供的可选着色阶段。
 * \~
 */
typedef struct Fyuu_DeviceCapabilities {
	bool mesh_shader;
	bool task_shader;
	bool ray_tracing_pipeline;
	bool acceleration_structure;
} Fyuu_DeviceCapabilities;

/**
 * \~english
 * @brief Physical-device selection; only the union member named by policy is read.
 * @note Initialize policy and only the union member it selects.
 * \~chinese
 * @brief 物理设备选择配置。仅读取 policy 所选的联合体成员。
 * @note 初始化 policy 及其选中的联合体成员。
 * \~
 */
typedef struct Fyuu_DeviceSelection {
	Fyuu_DeviceSelectionPolicy policy;
	union {
		uint32_t vendor_id;               /**<
		 * \~english
		 * FYUU_DEVICE_SELECTION_PREFER_VENDOR.
		 * \~chinese
		 * FYUU_DEVICE_SELECTION_PREFER_VENDOR。
		 * \~
		 */
		Fyuu_DeviceCapabilities required; /**<
		 * \~english
		 * FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES.
		 * \~chinese
		 * FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES。
		 * \~
		 */
	};
} Fyuu_DeviceSelection;

/**
 * \~english
 * @brief Queries whether the engine build includes a rendering backend.
 * @param backend Backend to query. FYUU_RENDER_BACKEND_DEFAULT tests for any included backend.
 * @param output Receives the answer on success; unchanged on failure.
 * @param error Optional caller-owned UTF-8 diagnostic buffer.
 * @note This query requires no Runtime and creates no renderer or device. Driver and device support
 * are determined by Fyuu_RendererCreate.
 * \~chinese
 * @brief 查询本引擎构建是否包含指定渲染后端。
 * @param backend 要查询的后端。FYUU_RENDER_BACKEND_DEFAULT 检查是否包含任一后端。
 * @param output 成功时接收结果，失败时保持原值。
 * @param error 调用方拥有的可选 UTF-8 诊断缓冲区。
 * @note 查询不需要 Runtime，不创建渲染器或设备。驱动和设备支持由 Fyuu_RendererCreate 检查。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderBackendIsBuiltIn(
    Fyuu_RenderBackend backend,
    bool* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;

/**
 * \~english
 * @brief Creates an independent renderer inside the active engine instance.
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
 * \~chinese
 * @brief 在当前活动的引擎实例内创建独立渲染器。
 * @param backend 请求的后端，或 FYUU_RENDER_BACKEND_DEFAULT。
 * @param selection 物理设备选择。不得为空，仅在调用期间借用。
 * @param output 成功时接管渲染器，失败时保持原值。
 * @param error 调用方拥有的可选 UTF-8 诊断缓冲区。
 * @note 创建失败时不会产生渲染器，可以重试。在 Fyuu_DestroyRuntime 前销毁渲染器。此函数仅创建设备，输出和呈现表面由调用方另行创建。
 * 默认方式选择 RHI 平台偏好顺序中的第一个后端。请求指定后端时，只尝试该后端。
 * @warning 创建和销毁须与进程初始化、关闭及其他渲染器生命周期调用串行，并遵守所选后端的线程亲和性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererCreate(
    Fyuu_RenderBackend backend,
    Fyuu_DeviceSelection const* selection,
    Fyuu_Renderer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;

/**
 * \~english
 * @brief Destroys a renderer; null is accepted.
 * @note Release all dependent resources and stop concurrent operations before destruction.
 * Pending renderer work must complete before its device resources are destroyed.
 * \~chinese
 * @brief 销毁渲染器。接受空指针。
 * @note 销毁前释放所有依赖资源并停止并发操作。待处理的渲染工作须在释放设备资源前完成。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_RendererDestroy(Fyuu_Renderer* renderer, Fyuu_ErrorBuffer* error) NOEXCEPT;

/**
 * \~english
 * @brief Reports the concrete backend of a live renderer.
 * @param renderer Renderer to query.
 * @param output Receives the backend only on success.
 * @param error Optional caller-owned diagnostic buffer for the query.
 * \~chinese
 * @brief 返回活动渲染器使用的具体后端。
 * @param renderer 要查询的渲染器。
 * @param output 仅在成功时接收后端值。
 * @param error 调用方拥有的可选诊断缓冲区。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererGetBackend(
    Fyuu_Renderer const* renderer,
    Fyuu_RenderBackend* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;

/**
 * \~english
 * @brief Opaque RAII owner of a Renderer output registration.
 * \~chinese
 * @brief 管理 Renderer 输出登记的不透明 RAII 所有者。
 * \~
 */
typedef struct Fyuu_RenderOutput Fyuu_RenderOutput;
typedef struct Fyuu_RenderOperation Fyuu_RenderOperation;
/**
 * \~english
 * @brief Receives the completed render and caller context.
 * @note May run before the start call returns or on a native worker. Never throw across this boundary.
 * The callback receives ownership of the operation and may retrieve its result and destroy it immediately; retain readback storage until notification.
 * \~chinese
 * @brief 接收渲染完成结果和调用方上下文。
 * @note 可能在启动调用返回前运行，也可能在原生工作线程上运行。异常不得越过此边界。回调接管该操作，可立即取回结果并销毁它。回读存储须保持有效至通知。
 * \~
 */
typedef void (LIB_CALL *Fyuu_RenderCallback)(Fyuu_RenderOperation* operation, void* user_data) NOEXCEPT;
/**
 * \~english
 * @brief Fixed output dimensions and optional borrowed platform window; null window renders offscreen.
 * \~chinese
 * @brief 固定的输出尺寸和可选的借用平台窗口。窗口为空时采用离屏渲染。
 * \~
 */
typedef struct Fyuu_RenderOutputDescriptor {
    uint32_t width;
    uint32_t height;
    Fyuu_SurfaceTarget const* window;
    float clear[4];
    /**
     * \~english
     * @brief RGBA8 Unorm or sRGB attachment format; sRGB outputs are encoded for display.
     * \~chinese
     * @brief RGBA8 Unorm 或 sRGB 附件格式。sRGB 输出按显示需要进行编码。
     * \~
     */
    Fyuu_TextureFormat color_format;
} Fyuu_RenderOutputDescriptor;
/**
 * \~english
 * @brief Selects one active World camera, output and pixel viewport.
 * \~chinese
 * @brief 选择一个活动 World 相机、输出及像素视口。
 * \~
 */
typedef struct Fyuu_RenderView {
    uint64_t camera_id;
    Fyuu_RenderOutput const* output;
    float x, y, width, height;
    /**
     * \~english
     * @brief Optional exact-sized, tightly packed RGBA8 final-output buffer; exclusively borrowed until completion notification.
     * \~chinese
     * @brief 可选的尺寸精确、紧密排列的 RGBA8 最终输出缓冲区，独占借用至完成通知。
     * \~
     */
    uint8_t* readback;
    size_t readback_size;
} Fyuu_RenderView;
/**
 * \~english
 * @brief Completed view and distinct output counts.
 * \~chinese
 * @brief 已渲染视图和不同输出的数量。
 * \~
 */
typedef struct Fyuu_RenderResult {
    size_t rendered_views;
    size_t rendered_outputs;
} Fyuu_RenderResult;
/**
 * \~english
 * @brief Creates an output guard; the native window must outlive output retirement and active rendering.
 * @note Descriptor storage is borrowed only until return. Window buffering is currently fixed at three.
 * \~chinese
 * @brief 创建输出守卫。原生窗口须保持有效，直到输出回收且在途渲染结束。
 * @note 仅在调用返回前借用描述符存储。窗口固定使用三缓冲。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererCreateOutput(
    Fyuu_Renderer* renderer, Fyuu_RenderOutputDescriptor const* descriptor,
    Fyuu_RenderOutput** output, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Retires an output; active native submissions retain its resources. Null is accepted.
 * \~chinese
 * @brief 回收输出。在途的原生提交保留所需资源。接受空指针。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderOutputDestroy(Fyuu_RenderOutput* output, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Captures ordered views and submits rendering without blocking for GPU completion.
 * @note World input and view handles must remain stable until return. Readback memory must remain exclusively writable until notification.
 * Completion is required and may arrive before return. Starting failure delivers no operation or callback.
 * The completion callback receives sole ownership of the operation and may retrieve its result and destroy it immediately.
 * \~chinese
 * @brief 采集有序视图并提交渲染，调用方无需阻塞等待 GPU。
 * @note World 输入和视图句柄须保持稳定至调用返回。回读内存须保持独占可写至通知。须提供完成回调，完成可能早于调用返回。启动失败时不会交付操作或调用回调。完成回调取得操作的唯一所有权，可立即取回结果并销毁它。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererRender(
    Fyuu_Renderer* renderer, Fyuu_World const* world, Fyuu_RenderView const* views,
    size_t count, Fyuu_RenderCallback Complete, void* user_data,
Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Retrieves completed view/output counts once and rethrows execution failures through C diagnostics.
 * \~chinese
 * @brief 一次性取出已完成的视图和输出计数，通过 C 诊断传递执行失败。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderOperationGetResult(Fyuu_RenderOperation* operation, Fyuu_RenderResult* output, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Destroys a completed render operation; null is accepted.
 * \~chinese
 * @brief 销毁已完成的渲染操作。接受空指针。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderOperationDestroy(Fyuu_RenderOperation* operation, Fyuu_ErrorBuffer* error) NOEXCEPT;

#if defined(__cplusplus)
} // extern "C"
#endif
