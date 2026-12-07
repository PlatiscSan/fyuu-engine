#pragma once
/** @file fyuu_world.h
 * @brief C ABI for World ownership, inline native placements.
 */
#include "api_macro.h"
#include "fyuu_types.h"
#if defined(__cplusplus)
extern "C" {
#endif
/** @brief Immutable generic material copied by placements and queued draws. */
typedef struct Fyuu_Material Fyuu_Material;
/** @brief Returns the persistent identity used by serialized placement references. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetID(
    Fyuu_PlacedStaticGeometry const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Returns the persistent identity used by serialized placement references. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetID(
    Fyuu_PlacedDynamicGeometry const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Returns the persistent identity used by serialized placement references. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetID(
    Fyuu_PlacedLight const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Owns serialized World bytes independently of the source World. */
typedef struct Fyuu_WorldData Fyuu_WorldData;
typedef struct Fyuu_WorldSerialization Fyuu_WorldSerialization;
/** @brief Receives the completed World serialization and caller context.
 * @note May run before the start call returns or on a native worker. Never throw across this boundary.
 * The callback receives ownership of the operation and may retrieve its result and destroy it immediately; retain borrowed inputs until notification.
 */
typedef void(LIB_CALL* Fyuu_WorldSerializationCallback)(
    Fyuu_WorldSerialization* operation,
    void* user_data
) NOEXCEPT;
/** @brief Starts asynchronous serialization of the World and its retained animation playback.
 * @note Keep the World and its placements alive, unmoved and unmodified until notification.
 * Background animation sampling may continue; serialize player control changes with this operation.
 * @param world World to serialize.
 * @param editor_data Optional application data copied before the call returns.
 * @param editor_size Size of editor_data in bytes. A zero size permits a null pointer.
 * @param Complete Required callback that receives ownership of the completed operation on successful start.
 * @param user_data Caller context passed to Complete.
 * @param error Optional caller-owned diagnostic buffer for startup errors.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerialize(
    Fyuu_World const* world,
    uint8_t const* editor_data,
    size_t editor_size,
    Fyuu_WorldSerializationCallback Complete,
    void* user_data,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Transfers the completed serialized bytes once; borrowed source ownership ends before notification. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerializationGetResult(
    Fyuu_WorldSerialization* operation,
    Fyuu_WorldData** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Destroys a completed serialization; null is accepted. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerializationDestroy(
    Fyuu_WorldSerialization* operation,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Borrows immutable bytes until Fyuu_WorldDataDestroy; outputs are unchanged on failure. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDataGetBytes(
    Fyuu_WorldData const* data,
    uint8_t const** bytes,
    size_t* size,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases serialized bytes; null is accepted. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldDataDestroy(Fyuu_WorldData* data, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Loads a World archive into the active Runtime.
 * @param bytes Archive data borrowed until the call returns.
 * @param size Number of archive bytes.
 * @param read_editor_data Retains the application data for Fyuu_WorldTakeEditorData when true.
 * @param output Receives ownership of the loaded World and its placements on success.
 * @param error Optional caller-owned diagnostic buffer for loading errors.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDeserialize(
    uint8_t const* bytes,
    size_t size,
    bool read_editor_data,
    Fyuu_World** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Transfers opt-in editor bytes to an independent data owner; output is null when the chunk is empty or already taken. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldTakeEditorData(
    Fyuu_World* world,
    Fyuu_WorldData** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Source mip payloads copied during construction; RGBA8_UNORM, RGBA8_SRGB, RGBA16_FLOAT and RGBA32_FLOAT are supported. */
typedef struct Fyuu_TextureDescriptor {
	uint32_t width, height;
	Fyuu_TextureFormat format;
	uint8_t const* pixels;
	size_t pixel_size;
	uint32_t mip_levels; ///< Positive mip count; tightly packed levels follow base-to-smallest order.
} Fyuu_TextureDescriptor;
/** @brief Selects the active indirect illumination representation. */
typedef enum Fyuu_EnvironmentKind {
    FYUU_ENVIRONMENT_HEMISPHERE = 0,
    FYUU_ENVIRONMENT_IMAGE = 1
} Fyuu_EnvironmentKind;
/** @brief Linear RGB radiance from world +Z and -Z. */
typedef struct Fyuu_HemisphereEnvironment {
    float sky_radiance[3];
    float ground_radiance[3];
} Fyuu_HemisphereEnvironment;
/** @brief Borrowed 2:1 equirectangular image, intensity and rotation about +Z in radians. */
typedef struct Fyuu_ImageEnvironment {
    Fyuu_TextureDescriptor radiance;
    float intensity;
    float rotation;
} Fyuu_ImageEnvironment;
/** @brief Tagged indirect lighting configuration; only the selected union member is accessed. */
typedef struct Fyuu_Environment {
    Fyuu_EnvironmentKind kind;
    union {
        Fyuu_HemisphereEnvironment hemisphere;
        Fyuu_ImageEnvironment image;
    };
} Fyuu_Environment;
/** @brief Finite gravity, owned environment configuration and one positive square chunk edge. */
typedef struct Fyuu_WorldDescriptor {
	float gravity[3];
	Fyuu_Environment environment;
	/** @brief Finite positive square edge in world units; a chunk origin is its square's world-space center.
     * @note In world XY, an edge of 2 gives neighboring origins (0,0) and (2,0),
     * with square bounds [-1,1]x[-1,1] and [1,3]x[-1,1]. Z does not participate in this horizontal partition.
     */
	float chunk_size;
} Fyuu_WorldDescriptor;
/** @brief Primitive connectivity of the expanded input vertices. */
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
/** @brief Optional UV stream; one value per vertex. */
typedef struct Fyuu_GeometryUV {
	FYUU_CONFIGURATION_HEADER float const (*uv)[2];
} Fyuu_GeometryUV;
/** @brief Optional linear RGBA stream; one value per vertex. */
typedef struct Fyuu_GeometryColors {
	FYUU_CONFIGURATION_HEADER float const (*colors)[4];
} Fyuu_GeometryColors;
/** @brief Optional unit tangents with a corresponding +1 or -1 handedness per vertex. */
typedef struct Fyuu_GeometryTangents {
	FYUU_CONFIGURATION_HEADER float const (*model_tangents)[3];
	float const* bitangent_signs;
} Fyuu_GeometryTangents;
/** @brief Borrowed geometry; native storage copies or shares exact immutable content during creation. */
typedef struct Fyuu_Geometry {
	float const (*model_positions)[3];
	float const (*model_normals)[3];
	size_t vertex_count;
	Fyuu_GeometryTopology topology;
	void const* next;
} Fyuu_Geometry;
/** @brief Dynamic stream selector; each element has the corresponding Geometry attribute width. */
typedef enum Fyuu_GeometryAttribute {
	FYUU_GEOMETRY_ATTRIBUTE_POSITION = 0,
	FYUU_GEOMETRY_ATTRIBUTE_NORMAL = 1,
	FYUU_GEOMETRY_ATTRIBUTE_UV = 2,
	FYUU_GEOMETRY_ATTRIBUTE_COLOR = 3,
	FYUU_GEOMETRY_ATTRIBUTE_TANGENT = 4,
	FYUU_GEOMETRY_ATTRIBUTE_BITANGENT_SIGN = 5
} Fyuu_GeometryAttribute;
/** @brief Borrowed initial streams and optional indices; capacities remain fixed for this placement. */
typedef struct Fyuu_DynamicGeometryDescriptor {
	Fyuu_Geometry geometry;
	uint32_t const* indices;
	size_t index_count;
	size_t vertex_capacity;
	size_t index_capacity;
} Fyuu_DynamicGeometryDescriptor;
/** @brief World translation, unit quaternion and local-axis scale. */
typedef struct Fyuu_Transform {
	float position[3];
	float rotation[4];
	float scale[3];
} Fyuu_Transform;
/** @brief Transfers one deserialized placement into a caller-owned typed handle.
 * @note kind is 0 when exhausted, 1 static geometry, 2 dynamic geometry, 3 camera, 4 light.
 * Only the matching handle is non-null. Destroy it using its ordinary placement removal function.
 * Stop other accesses to this World until extraction finishes. Snapshot fields describe the transferred placement.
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
/** @brief Takes the next placement restored by Deserialize, or returns kind zero when exhausted. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldTakeLoadedPlacement(
    Fyuu_World* world,
    Fyuu_LoadedPlacement* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Creates one World inside the active engine instance. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldCreate(
    Fyuu_WorldDescriptor const* descriptor,
    Fyuu_World** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Destroys the World and invalidates surviving placements; null is accepted. Stop concurrent operations first.
 * @note Placement handles remain caller-owned and must still be destroyed through their removal functions. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDestroy(Fyuu_World* world, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Reads or updates finite environment values. */
/** @brief Reads the immutable square chunk edge supplied at creation. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldGetChunkSize(Fyuu_World const* world, float* size, Fyuu_ErrorBuffer* error) NOEXCEPT;
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldGetGravity(Fyuu_World const* world, float gravity[3], Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Borrows environment image pixels until environment replacement, World movement or destruction.
 * @note Stop concurrent environment modifications until the returned borrowed data is no longer used. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldGetEnvironment(
    Fyuu_World const* world,
    Fyuu_Environment* environment,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads or updates finite environment values. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldSetGravity(Fyuu_World* world, float const gravity[3], Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Validates and copies the environment, including image pixels; failure preserves the previous value.
 * @note Stop concurrent environment reads, rendering and serialization until return. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSetEnvironment(
    Fyuu_World* world,
    Fyuu_Environment const* environment,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Invalidates placements atomically; their inline data and geometry remain owned until removal. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldClear(Fyuu_World* world, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Creates a C-owned inline camera; separate placement operations may run concurrently. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceCamera(
    Fyuu_World* world,
    Fyuu_PlacedCamera** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Creates a C-owned inline light; separate placement operations may run concurrently. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceLight(
    Fyuu_World* world,
    float const position[4],
    float const rotation[4],
    Fyuu_LightSource const* light,
    Fyuu_PlacedLight** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Creates a C-owned renderable with inline attributes and retained immutable geometry. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceStaticGeometry(
    Fyuu_World* world,
    Fyuu_Geometry const* geometry,
    Fyuu_Transform const* transform,
    Fyuu_PlacedStaticGeometry** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Creates a dynamic placement with GPU-owned contents and transient CPU uploads. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceDynamicGeometry(
    Fyuu_World* world,
    Fyuu_DynamicGeometryDescriptor const* descriptor,
    Fyuu_Transform const* transform,
    Fyuu_PlacedDynamicGeometry** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveCamera(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Activates this camera independently of other cameras in its World. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedCameraActivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Deactivates this camera without affecting other cameras. Invalidated handles are accepted. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedCameraDeactivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Reports whether the camera is activated and belongs to the current World generation. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraIsActive(
    Fyuu_PlacedCamera const* camera,
    bool* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Returns the World-assigned runtime identifier, or zero for an invalidated camera. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetID(
    Fyuu_PlacedCamera const* camera,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetPosition(
    Fyuu_PlacedCamera* camera,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetRotation(
    Fyuu_PlacedCamera* camera,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetProjection(
    Fyuu_PlacedCamera* camera,
    Fyuu_Camera const* projection,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveLight(Fyuu_PlacedLight* light, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetPosition(
    Fyuu_PlacedLight* light,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetRotation(
    Fyuu_PlacedLight* light,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetLight(
    Fyuu_PlacedLight* light,
    Fyuu_LightSource const* source,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedLightSetEnabled(Fyuu_PlacedLight* light, bool enabled, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveStaticGeometry(Fyuu_PlacedStaticGeometry* object, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Copies the active object position as an affine point. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetPosition(
    Fyuu_PlacedStaticGeometry const* object,
    float position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetPosition(
    Fyuu_PlacedStaticGeometry* object,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetRotation(
    Fyuu_PlacedStaticGeometry* object,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetScale(
    Fyuu_PlacedStaticGeometry* object,
    float const scale[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetVisible(
    Fyuu_PlacedStaticGeometry* object,
    bool visible,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Replaces complete geometry and its serialization source, preserving capacities, placement identity and bindings.
 * @note Stop render admission and geometry updates until return. Failure leaves the placement unchanged.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_DynamicGeometryDescriptor const* descriptor,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Restores immutable creation geometry and releases its Renderer association; transform/material/registration remain.
 * @note Discards pending and GPU-only edits. Stop render admission and geometry updates until return.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryRestoreInitialGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldRemoveDynamicGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies the active object position as an affine point. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetPosition(
    Fyuu_PlacedDynamicGeometry const* object,
    float position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetPosition(
    Fyuu_PlacedDynamicGeometry* object,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetRotation(
    Fyuu_PlacedDynamicGeometry* object,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetScale(
    Fyuu_PlacedDynamicGeometry* object,
    float const scale[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetVisible(
    Fyuu_PlacedDynamicGeometry* object,
    bool visible,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies changed complete elements before returning; first_vertex is an element offset.
 * @note Stop updates before Render reads this placement. CPU bytes retire after upload; no full CPU mirror is kept.
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryUpdateVertices(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_GeometryAttribute attribute,
    void const* data,
    size_t byte_count,
    size_t first_vertex,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies changed indices before returning. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryUpdateIndices(
    Fyuu_PlacedDynamicGeometry* object,
    uint32_t const* indices,
    size_t count,
    size_t first_index,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Selects initialized vertices; triangles referencing inactive vertices are omitted. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetVertexCount(
    Fyuu_PlacedDynamicGeometry* object,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Selects initialized indices within capacity. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetIndexCount(
    Fyuu_PlacedDynamicGeometry* object,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Binds a material; serialize with accesses to this placement and Render admission. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetMaterial(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_Material const* material,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Restores the default material; submitted work retains its previous binding. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryClearMaterial(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Binds a material; serialize with accesses to this placement and Render admission. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetMaterial(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_Material const* material,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Restores the default material; submitted work retains its previous binding. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearMaterial(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
#if defined(__cplusplus)
} // extern "C"
#endif
