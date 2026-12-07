#pragma once
/** @file fyuu_world.h
 * \~english
 * @brief C ABI for World ownership, inline native placements.
 * \~chinese
 * @brief World 所有权及内联原生放置对象的 C ABI。
 * \~
 */
#include "api_macro.h"
#include "fyuu_types.h"
#if defined(__cplusplus)
extern "C" {
#endif
/**
 * \~english
 * @brief Immutable generic material copied by placements and queued draws.
 * \~chinese
 * @brief 不可变通用材质，由放置对象和排队的绘制复制保留。
 * \~
 */
typedef struct Fyuu_Material Fyuu_Material;
/**
 * \~english
 * @brief Returns the persistent identity used by serialized placement references.
 * \~chinese
 * @brief 返回序列化放置引用使用的持久标识。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetID(
    Fyuu_PlacedStaticGeometry const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Returns the persistent identity used by serialized placement references.
 * \~chinese
 * @brief 返回序列化放置引用使用的持久标识。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetID(
    Fyuu_PlacedDynamicGeometry const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Returns the persistent identity used by serialized placement references.
 * \~chinese
 * @brief 返回序列化放置引用使用的持久标识。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetID(
    Fyuu_PlacedLight const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Owns serialized World bytes independently of the source World.
 * \~chinese
 * @brief 持有序列化后的 World 字节，生命周期独立于原 World。
 * \~
 */
typedef struct Fyuu_WorldData Fyuu_WorldData;
typedef struct Fyuu_WorldSerialization Fyuu_WorldSerialization;
/**
 * \~english
 * @brief Receives the completed World serialization and caller context.
 * @note May run before the start call returns or on a native worker. Never throw across this boundary.
 * The callback receives ownership of the operation and may retrieve its result and destroy it immediately; retain borrowed inputs until notification.
 * \~chinese
 * @brief 接收 World 序列化完成结果及调用方上下文。
 * @note 可能在启动调用返回之前运行，也可能在原生工作线程上运行。异常不得越过此边界。回调接管操作对象，可立即取回结果并销毁它。借用的输入须保持有效直至通知。
 * \~
 */
typedef void(LIB_CALL* Fyuu_WorldSerializationCallback)(
    Fyuu_WorldSerialization* operation,
    void* user_data
) NOEXCEPT;
/**
 * \~english
 * @brief Starts asynchronous serialization of the World and its retained animation playback.
 * @note Keep the World and its placements alive, unmoved and unmodified until notification.
 * Background animation sampling may continue; serialize player control changes with this operation.
 * @param world World to serialize.
 * @param editor_data Optional application data copied before the call returns.
 * @param editor_size Size of editor_data in bytes. A zero size permits a null pointer.
 * @param Complete Required callback that receives ownership of the completed operation on successful start.
 * @param user_data Caller context passed to Complete.
 * @param error Optional caller-owned diagnostic buffer for startup errors.
 * \~chinese
 * @brief 启动 World 及其保留动画播放的异步序列化。
 * @note 直至收到通知，World 及放置对象须保持存活且不移动、不修改。后台动画可以继续采样。播放器控制修改须和此操作串行。
 * @param world 要序列化的 World。
 * @param editor_data 可选应用数据，在调用返回前复制。
 * @param editor_size editor_data 的字节数。为零时允许空指针。
 * @param Complete 启动成功时接管已完成操作的必需回调。
 * @param user_data 传给 Complete 的调用方上下文。
 * @param error 用于报告启动错误的可选调用方诊断缓冲区。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerialize(
    Fyuu_World const* world,
    uint8_t const* editor_data,
    size_t editor_size,
    Fyuu_WorldSerializationCallback Complete,
    void* user_data,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Transfers the completed serialized bytes once; borrowed source ownership ends before notification.
 * \~chinese
 * @brief 一次性转移已序列化的字节。对源对象的借用在通知前结束。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerializationGetResult(
    Fyuu_WorldSerialization* operation,
    Fyuu_WorldData** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Destroys a completed serialization; null is accepted.
 * \~chinese
 * @brief 销毁已完成的序列化操作。接受空指针。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerializationDestroy(
    Fyuu_WorldSerialization* operation,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Borrows immutable bytes until Fyuu_WorldDataDestroy; outputs are unchanged on failure.
 * \~chinese
 * @brief 借用不可变字节，直到 Fyuu_WorldDataDestroy。失败时输出保持原值。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDataGetBytes(
    Fyuu_WorldData const* data,
    uint8_t const** bytes,
    size_t* size,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases serialized bytes; null is accepted.
 * \~chinese
 * @brief 释放序列化字节。接受空指针。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldDataDestroy(Fyuu_WorldData* data, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Loads a World archive into the active Runtime.
 * @param bytes Archive data borrowed until the call returns.
 * @param size Number of archive bytes.
 * @param read_editor_data Retains the application data for Fyuu_WorldTakeEditorData when true.
 * @param output Receives ownership of the loaded World and its placements on success.
 * @param error Optional caller-owned diagnostic buffer for loading errors.
 * \~chinese
 * @brief 将 World 归档载入当前活动的 Runtime。
 * @param bytes 借用至调用返回的归档数据。
 * @param size 归档的字节数。
 * @param read_editor_data 为 true 时保留应用数据供 Fyuu_WorldTakeEditorData 获取。
 * @param output 成功时接管已载入的 World 和放置对象。
 * @param error 用于报告加载错误的可选调用方诊断缓冲区。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDeserialize(
    uint8_t const* bytes,
    size_t size,
    bool read_editor_data,
    Fyuu_World** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Transfers opt-in editor bytes to an independent data owner; output is null when the chunk is empty or already taken.
 * \~chinese
 * @brief 将已选择读取的编辑器字节移交给独立的数据所有者。数据块为空或已被取走时，输出为空。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldTakeEditorData(
    Fyuu_World* world,
    Fyuu_WorldData** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Source mip payloads copied during construction; RGBA8_UNORM, RGBA8_SRGB, RGBA16_FLOAT and RGBA32_FLOAT are supported.
 * \~chinese
 * @brief 构建时复制的源 mip 数据，支持 RGBA8_UNORM、RGBA8_SRGB、RGBA16_FLOAT 和 RGBA32_FLOAT。
 * \~
 */
typedef struct Fyuu_TextureDescriptor {
	uint32_t width, height;
	Fyuu_TextureFormat format;
	uint8_t const* pixels;
	size_t pixel_size;
	uint32_t mip_levels; /**<
	 * \~english
	 * Positive mip count; tightly packed levels follow base-to-smallest order.
	 * \~chinese
	 * 正的 mip 层数。各层从基本层到最小层紧密排列。
	 * \~
	 */
} Fyuu_TextureDescriptor;
/**
 * \~english
 * @brief Selects the active indirect illumination representation.
 * \~chinese
 * @brief 选择当前间接照明的表示方式。
 * \~
 */
typedef enum Fyuu_EnvironmentKind {
    FYUU_ENVIRONMENT_HEMISPHERE = 0,
    FYUU_ENVIRONMENT_IMAGE = 1
} Fyuu_EnvironmentKind;
/**
 * \~english
 * @brief Linear RGB radiance from world +Z and -Z.
 * \~chinese
 * @brief 世界空间 +Z 和 -Z 方向的线性 RGB 辐亮度。
 * \~
 */
typedef struct Fyuu_HemisphereEnvironment {
    float sky_radiance[3];
    float ground_radiance[3];
} Fyuu_HemisphereEnvironment;
/**
 * \~english
 * @brief Borrowed 2:1 equirectangular image, intensity and rotation about +Z in radians.
 * \~chinese
 * @brief 借用的宽高比 2:1 等距柱状投影图像、强度以及绕 +Z 轴的弧度旋转。
 * \~
 */
typedef struct Fyuu_ImageEnvironment {
    Fyuu_TextureDescriptor radiance;
    float intensity;
    float rotation;
} Fyuu_ImageEnvironment;
/**
 * \~english
 * @brief Tagged indirect lighting configuration; only the selected union member is accessed.
 * \~chinese
 * @brief 带标签的间接光照配置，只访问选中的联合体成员。
 * \~
 */
typedef struct Fyuu_Environment {
    Fyuu_EnvironmentKind kind;
    union {
        Fyuu_HemisphereEnvironment hemisphere;
        Fyuu_ImageEnvironment image;
    };
} Fyuu_Environment;
/**
 * \~english
 * @brief Finite gravity, owned environment configuration and one positive square chunk edge.
 * \~chinese
 * @brief 有限的重力、拥有的环境配置和一个正的正方形分块边长。
 * \~
 */
typedef struct Fyuu_WorldDescriptor {
	float gravity[3];
	Fyuu_Environment environment;
	/**
	 * \~english
	 * @brief Finite positive square edge in world units; a chunk origin is its square's world-space center.
	 * @note In world XY, an edge of 2 gives neighboring origins (0,0) and (2,0),
	 * with square bounds [-1,1]x[-1,1] and [1,3]x[-1,1]. Z does not participate in this horizontal partition.
	 * \~chinese
	 * @brief 有限正值的正方形边长，以世界空间单位表示。分块原点为正方形的世界空间中心。
	 * @note 世界 XY 平面中的分块边长为 2 时，相邻原点可为 (0,0) 和 (2,0)，分块范围分别为 [-1,1]×[-1,1] 和 [1,3]×[-1,1]。Z 不参与水平分区。
	 * \~
	 */
	float chunk_size;
} Fyuu_WorldDescriptor;
/**
 * \~english
 * @brief Primitive connectivity of the expanded input vertices.
 * \~chinese
 * @brief 已展开输入顶点的图元连接方式。
 * \~
 */
typedef enum Fyuu_GeometryTopology {
	FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_LIST = 0,
	FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_STRIP = 1,
	FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_FAN = 2
} Fyuu_GeometryTopology;
#define FYUU_GEOMETRY_UV_HEADER_INIT(Next)                                                         \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_GEOMETRY_UV, Next)
#define FYUU_GEOMETRY_COLORS_HEADER_INIT(Next)                                                     \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_GEOMETRY_COLORS, Next)
#define FYUU_GEOMETRY_TANGENTS_HEADER_INIT(Next)                                                   \
	FYUU_CONFIGURATION_HEADER_INIT(FYUU_CONFIGURATION_GEOMETRY_TANGENTS, Next)
/**
 * \~english
 * @brief Optional UV stream; one value per vertex.
 * \~chinese
 * @brief 可选 UV 数据流，每个顶点一个值。
 * \~
 */
typedef struct Fyuu_GeometryUV {
	FYUU_CONFIGURATION_HEADER float const (*uv)[2];
} Fyuu_GeometryUV;
/**
 * \~english
 * @brief Optional linear RGBA stream; one value per vertex.
 * \~chinese
 * @brief 可选线性 RGBA 数据流，每个顶点一个值。
 * \~
 */
typedef struct Fyuu_GeometryColors {
	FYUU_CONFIGURATION_HEADER float const (*colors)[4];
} Fyuu_GeometryColors;
/**
 * \~english
 * @brief Optional unit tangents with a corresponding +1 or -1 handedness per vertex.
 * \~chinese
 * @brief 可选单位切线，以及每个顶点的 +1 或 -1 手性符号。
 * \~
 */
typedef struct Fyuu_GeometryTangents {
	FYUU_CONFIGURATION_HEADER float const (*model_tangents)[3];
	float const* bitangent_signs;
} Fyuu_GeometryTangents;
/**
 * \~english
 * @brief Borrowed geometry; native storage copies or shares exact immutable content during creation.
 * \~chinese
 * @brief 借用的几何。创建时原生存储会复制或共享完全相同的不可变数据。
 * \~
 */
typedef struct Fyuu_Geometry {
	float const (*model_positions)[3];
	float const (*model_normals)[3];
	size_t vertex_count;
	Fyuu_GeometryTopology topology;
	void const* next;
} Fyuu_Geometry;
/**
 * \~english
 * @brief Dynamic stream selector; each element has the corresponding Geometry attribute width.
 * \~chinese
 * @brief 动态数据流选择。每个元素的分量数与对应几何属性相同。
 * \~
 */
typedef enum Fyuu_GeometryAttribute {
	FYUU_GEOMETRY_ATTRIBUTE_POSITION = 0,
	FYUU_GEOMETRY_ATTRIBUTE_NORMAL = 1,
	FYUU_GEOMETRY_ATTRIBUTE_UV = 2,
	FYUU_GEOMETRY_ATTRIBUTE_COLOR = 3,
	FYUU_GEOMETRY_ATTRIBUTE_TANGENT = 4,
	FYUU_GEOMETRY_ATTRIBUTE_BITANGENT_SIGN = 5
} Fyuu_GeometryAttribute;
/**
 * \~english
 * @brief Borrowed initial streams and optional indices; capacities remain fixed for this placement.
 * \~chinese
 * @brief 借用初始数据流及可选索引。此放置对象的容量保持固定。
 * \~
 */
typedef struct Fyuu_DynamicGeometryDescriptor {
	Fyuu_Geometry geometry;
	uint32_t const* indices;
	size_t index_count;
	size_t vertex_capacity;
	size_t index_capacity;
} Fyuu_DynamicGeometryDescriptor;
/**
 * \~english
 * @brief World translation, unit quaternion and local-axis scale.
 * \~chinese
 * @brief 世界空间平移、单位四元数及局部轴缩放。
 * \~
 */
typedef struct Fyuu_Transform {
	float position[3];
	float rotation[4];
	float scale[3];
} Fyuu_Transform;
/**
 * \~english
 * @brief Transfers one deserialized placement into a caller-owned typed handle.
 * @note kind is 0 when exhausted, 1 static geometry, 2 dynamic geometry, 3 camera, 4 light.
 * Only the matching handle is non-null. Destroy it using its ordinary placement removal function.
 * Stop other accesses to this World until extraction finishes. Snapshot fields describe the transferred placement.
 * \~chinese
 * @brief 将一个反序列化得到的放置对象移交给调用方的类型化句柄。
 * @note 取完时 kind 为 0。1 为静态几何，2 为动态几何，3 为相机，4 为光源。只有对应句柄非空。使用对应的移除函数销毁该句柄。提取结束前须停止对此 World 的其他访问。快照字段描述移交的放置对象。
 * \~
 */
typedef struct Fyuu_LoadedPlacement {
	uint32_t kind;
	Fyuu_PlacedStaticGeometry* object;
	Fyuu_PlacedDynamicGeometry* dynamic_object;
	Fyuu_PlacedCamera* camera;
	Fyuu_PlacedLight* light;
	Fyuu_Transform transform;
	Fyuu_Camera camera_data;
	Fyuu_LightSource light_data;
	bool visible;
	bool active;
} Fyuu_LoadedPlacement;
/**
 * \~english
 * @brief Takes the next placement restored by Deserialize, or returns kind zero when exhausted.
 * \~chinese
 * @brief 取出 Deserialize 恢复的下一个放置对象，取完时返回 kind 为零。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldTakeLoadedPlacement(
    Fyuu_World* world,
    Fyuu_LoadedPlacement* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Creates one World inside the active engine instance.
 * \~chinese
 * @brief 在当前活动的引擎实例中创建一个 World。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldCreate(
    Fyuu_WorldDescriptor const* descriptor,
    Fyuu_World** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Destroys the World and invalidates surviving placements; null is accepted. Stop concurrent operations first.
 * @note Placement handles remain caller-owned and must still be destroyed through their removal functions.
 * \~chinese
 * @brief 销毁 World 并使仍存在的放置对象失效。接受空指针。调用前停止并发操作。
 * @note 放置句柄仍由调用方持有，须通过对应的移除函数销毁。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDestroy(Fyuu_World* world, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Reads or updates finite environment values.
 * \~chinese
 * @brief 读取或更新有限的环境参数。
 * \~
 */
/**
 * \~english
 * @brief Reads the immutable square chunk edge supplied at creation.
 * \~chinese
 * @brief 读取创建时提供的不可变正方形分块边长。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldGetChunkSize(Fyuu_World const* world, float* size, Fyuu_ErrorBuffer* error) NOEXCEPT;
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldGetGravity(Fyuu_World const* world, float gravity[3], Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Borrows environment image pixels until environment replacement, World movement or destruction.
 * @note Stop concurrent environment modifications until the returned borrowed data is no longer used.
 * \~chinese
 * @brief 借用环境图像的像素，直到环境被替换或 World 移动、销毁。
 * @note 借用数据停止使用之前，停止并发修改环境。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldGetEnvironment(
    Fyuu_World const* world,
    Fyuu_Environment* environment,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads or updates finite environment values.
 * \~chinese
 * @brief 读取或更新有限的环境参数。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldSetGravity(Fyuu_World* world, float const gravity[3], Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Validates and copies the environment, including image pixels; failure preserves the previous value.
 * @note Stop concurrent environment reads, rendering and serialization until return.
 * \~chinese
 * @brief 校验并复制环境及图像像素。失败时保留旧值。
 * @note 返回前停止并发环境读取、渲染和序列化。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSetEnvironment(
    Fyuu_World* world,
    Fyuu_Environment const* environment,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Invalidates placements atomically; their inline data and geometry remain owned until removal.
 * \~chinese
 * @brief 以原子方式使放置对象失效，其内联数据和几何保留到移除时。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldClear(Fyuu_World* world, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Creates a C-owned inline camera; separate placement operations may run concurrently.
 * \~chinese
 * @brief 创建由 C 句柄持有的内联相机。不同放置对象可并发操作。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceCamera(
    Fyuu_World* world,
    Fyuu_PlacedCamera** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Creates a C-owned inline light; separate placement operations may run concurrently.
 * \~chinese
 * @brief 创建由 C 句柄持有的内联光源。不同放置对象可并发操作。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceLight(
    Fyuu_World* world,
    float const position[4],
    float const rotation[4],
    Fyuu_LightSource const* light,
    Fyuu_PlacedLight** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Creates a C-owned renderable with inline attributes and retained immutable geometry.
 * \~chinese
 * @brief 创建由 C 句柄持有的可渲染对象，内联存储属性并保留不可变几何。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceStaticGeometry(
    Fyuu_World* world,
    Fyuu_Geometry const* geometry,
    Fyuu_Transform const* transform,
    Fyuu_PlacedStaticGeometry** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Creates a dynamic placement with GPU-owned contents and transient CPU uploads.
 * \~chinese
 * @brief 创建动态放置对象，GPU 持有内容，CPU 上仅暂存上传数据。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceDynamicGeometry(
    Fyuu_World* world,
    Fyuu_DynamicGeometryDescriptor const* descriptor,
    Fyuu_Transform const* transform,
    Fyuu_PlacedDynamicGeometry** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first.
 * \~chinese
 * @brief 移除并销毁此放置对象。接受空指针。先结束对该句柄的一切访问。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveCamera(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Activates this camera independently of other cameras in its World.
 * \~chinese
 * @brief 单独激活此相机。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedCameraActivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Deactivates this camera without affecting other cameras. Invalidated handles are accepted.
 * \~chinese
 * @brief 停用此相机，其他相机的状态保持原样。接受已失效的句柄。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedCameraDeactivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Reports whether the camera is activated and belongs to the current World generation.
 * \~chinese
 * @brief 返回相机是否已激活且属于当前 World 代次。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraIsActive(
    Fyuu_PlacedCamera const* camera,
    bool* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Returns the World-assigned runtime identifier, or zero for an invalidated camera.
 * \~chinese
 * @brief 返回 World 分配的运行时标识。相机失效时返回零。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetID(
    Fyuu_PlacedCamera const* camera,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetPosition(
    Fyuu_PlacedCamera* camera,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetRotation(
    Fyuu_PlacedCamera* camera,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetProjection(
    Fyuu_PlacedCamera* camera,
    Fyuu_Camera const* projection,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first.
 * \~chinese
 * @brief 移除并销毁此放置对象。接受空指针。先结束对该句柄的一切访问。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveLight(Fyuu_PlacedLight* light, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetPosition(
    Fyuu_PlacedLight* light,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetRotation(
    Fyuu_PlacedLight* light,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetLight(
    Fyuu_PlacedLight* light,
    Fyuu_LightSource const* source,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedLightSetEnabled(Fyuu_PlacedLight* light, bool enabled, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first.
 * \~chinese
 * @brief 移除并销毁此放置对象。接受空指针。先结束对该句柄的一切访问。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveStaticGeometry(Fyuu_PlacedStaticGeometry* object, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Copies the active object position as an affine point.
 * \~chinese
 * @brief 将活动对象位置复制为仿射点。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetPosition(
    Fyuu_PlacedStaticGeometry const* object,
    float position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetPosition(
    Fyuu_PlacedStaticGeometry* object,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetRotation(
    Fyuu_PlacedStaticGeometry* object,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetScale(
    Fyuu_PlacedStaticGeometry* object,
    float const scale[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetVisible(
    Fyuu_PlacedStaticGeometry* object,
    bool visible,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Replaces complete geometry and its serialization source, preserving capacities, placement identity and bindings.
 * @note Stop render admission and geometry updates until return. Failure leaves the placement unchanged.
 * \~chinese
 * @brief 替换完整几何及其序列化源，保留容量、放置标识和绑定。
 * @note 返回前停止渲染提交准备和几何更新。失败时保留原放置对象。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_DynamicGeometryDescriptor const* descriptor,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Restores immutable creation geometry and releases its Renderer association; transform/material/registration remain.
 * @note Discards pending and GPU-only edits. Stop render admission and geometry updates until return.
 * \~chinese
 * @brief 恢复不可变的创建几何并解除 Renderer 关联，保留变换、材质和登记。
 * @note 丢弃待上传及仅在 GPU 上的修改。返回前停止渲染提交准备和几何更新。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryRestoreInitialGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first.
 * \~chinese
 * @brief 移除并销毁此放置对象。接受空指针。先结束对该句柄的一切访问。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldRemoveDynamicGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies the active object position as an affine point.
 * \~chinese
 * @brief 将活动对象位置复制为仿射点。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetPosition(
    Fyuu_PlacedDynamicGeometry const* object,
    float position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetPosition(
    Fyuu_PlacedDynamicGeometry* object,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetRotation(
    Fyuu_PlacedDynamicGeometry* object,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetScale(
    Fyuu_PlacedDynamicGeometry* object,
    float const scale[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Validates and updates the active placement attribute.
 * \~chinese
 * @brief 校验并更新活动放置对象的属性。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetVisible(
    Fyuu_PlacedDynamicGeometry* object,
    bool visible,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies changed complete elements before returning; first_vertex is an element offset.
 * @note Stop updates before Render reads this placement. CPU bytes retire after upload; no full CPU mirror is kept.
 * \~chinese
 * @brief 返回前复制更改后的完整元素。first_vertex 为元素偏移。
 * @note 在 Render 读取此放置对象之前停止更新。上传后释放 CPU 端字节，无需保留完整的 CPU 副本。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryUpdateVertices(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_GeometryAttribute attribute,
    void const* data,
    size_t byte_count,
    size_t first_vertex,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies changed indices before returning.
 * \~chinese
 * @brief 返回前复制已修改的索引。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryUpdateIndices(
    Fyuu_PlacedDynamicGeometry* object,
    uint32_t const* indices,
    size_t count,
    size_t first_index,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Selects initialized vertices; triangles referencing inactive vertices are omitted.
 * \~chinese
 * @brief 选择已初始化的顶点，跳过引用非活动顶点的三角形。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetVertexCount(
    Fyuu_PlacedDynamicGeometry* object,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Selects initialized indices within capacity.
 * \~chinese
 * @brief 在容量范围内选择已初始化的索引。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetIndexCount(
    Fyuu_PlacedDynamicGeometry* object,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Binds a material; serialize with accesses to this placement and Render admission.
 * \~chinese
 * @brief 绑定材质。与访问此放置对象和 Render 提交准备串行。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetMaterial(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_Material const* material,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Restores the default material; submitted work retains its previous binding.
 * \~chinese
 * @brief 恢复默认材质。已提交的工作保留原有绑定。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryClearMaterial(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Binds a material; serialize with accesses to this placement and Render admission.
 * \~chinese
 * @brief 绑定材质。与访问此放置对象和 Render 提交准备串行。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetMaterial(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_Material const* material,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Restores the default material; submitted work retains its previous binding.
 * \~chinese
 * @brief 恢复默认材质。已提交的工作保留原有绑定。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearMaterial(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
#if defined(__cplusplus)
} // extern "C"
#endif
