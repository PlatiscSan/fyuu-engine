#pragma once
#include "fyuu_world.h"
#include <float.h>

#if defined(__cplusplus)
extern "C" {
#endif
/** @brief Owns immutable texture source pixels; GPU resources belong to each Renderer. */
typedef struct Fyuu_Texture Fyuu_Texture;
/** @brief Texture wrapping independent of the rendering backend. */
typedef enum Fyuu_AddressMode {
	FYUU_ADDRESS_REPEAT,
	FYUU_ADDRESS_CLAMP_TO_EDGE,
	FYUU_ADDRESS_MIRRORED_REPEAT
} Fyuu_AddressMode;
/** @brief Texture filtering independent of the rendering backend. */
typedef enum Fyuu_FilterMode { FYUU_FILTER_LINEAR, FYUU_FILTER_NEAREST } Fyuu_FilterMode;
/** @brief Explicit color-texture sampling parameters; anisotropy must be at least one. */
typedef struct Fyuu_SamplerDescriptor {
	Fyuu_AddressMode address_u, address_v, address_w;
	Fyuu_FilterMode mag_filter, min_filter, mipmap_filter;
	uint8_t max_anisotropy;
	float min_lod, max_lod;
} Fyuu_SamplerDescriptor;
#define FYUU_SAMPLER_DESCRIPTOR_INIT                                                               \
	{FYUU_ADDRESS_REPEAT,                                                                          \
	 FYUU_ADDRESS_REPEAT,                                                                          \
	 FYUU_ADDRESS_REPEAT,                                                                          \
	 FYUU_FILTER_LINEAR,                                                                           \
	 FYUU_FILTER_LINEAR,                                                                           \
	 FYUU_FILTER_LINEAR,                                                                          \
	 1,                                                                                            \
	 0,                                                                                            \
	 FLT_MAX}
/** @brief Binds one texture and its sampler to reflected resource slots. */
typedef struct Fyuu_MaterialTextureBinding {
	Fyuu_Texture const* texture;
	uint32_t space, texture_slot, sampler_slot, array_element;
	bool combined; /**< Combined declaration at texture_slot; sampler_slot is unused. */
	Fyuu_SamplerDescriptor sampler;
} Fyuu_MaterialTextureBinding;
/** @brief Explicit raster culling for a generic material. */
typedef enum Fyuu_CullMode { FYUU_CULL_NONE, FYUU_CULL_FRONT, FYUU_CULL_BACK } Fyuu_CullMode;
/** @brief Selects exactly one geometry-processing pipeline. */
typedef enum Fyuu_MaterialStageKind {
	FYUU_MATERIAL_VERTEX,
	FYUU_MATERIAL_MESH
} Fyuu_MaterialStageKind;
/** @brief Traditional Vertex entry. */
typedef struct Fyuu_MaterialVertexStage {
	Fyuu_StringView entry;
} Fyuu_MaterialVertexStage;
/** @brief Mesh entry, optional Task entry and positive triangles per X workgroup. */
typedef struct Fyuu_MaterialMeshStage {
	Fyuu_StringView entry, task_entry;
	uint32_t triangles_per_group;
} Fyuu_MaterialMeshStage;
/** @brief Active member is selected by Fyuu_MaterialDescriptor::stage_kind. */
typedef union Fyuu_MaterialGeometryStage {
	Fyuu_MaterialVertexStage vertex;
	Fyuu_MaterialMeshStage mesh;
} Fyuu_MaterialGeometryStage;
/** @brief Generic Slang material copied before creation returns.
 * @note Vertex locations follow attributes in declaration order, starting at zero. Position is required; attributes must be unique.
 * Shader constants are row-major float4x4 model_view_projection followed by float4 model_rows[3].
 * Mesh resource layout and extended constants follow the C++ MaterialDescriptor contract; space 1 is reserved.
 * Texture source pixels and material definitions remain independent of caller handles.
 */
typedef struct Fyuu_MaterialDescriptor {
	Fyuu_StringView shader_source, fragment_entry;
	Fyuu_GeometryAttribute const* attributes;
	size_t attribute_count;
	Fyuu_MaterialTextureBinding const* textures;
	size_t texture_count;
	Fyuu_CullMode cull_mode;
	Fyuu_MaterialStageKind stage_kind;
	Fyuu_MaterialGeometryStage geometry_stage;
} Fyuu_MaterialDescriptor;
/** @brief Copies one immutable source image. */
LIB_API Fyuu_Result LIB_CALL Fyuu_TextureCreate(
    Fyuu_TextureDescriptor const* descriptor,
    Fyuu_Texture** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases a source handle; bound materials retain their pixels. Null is accepted. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_TextureDestroy(Fyuu_Texture* texture, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Copies and validates a generic material, retaining its texture sources. */
LIB_API Fyuu_Result LIB_CALL Fyuu_MaterialCreate(
    Fyuu_MaterialDescriptor const* descriptor,
    Fyuu_Material** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases a handle; placements and queued draws retain their selected material. Null is accepted. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_MaterialDestroy(Fyuu_Material* material, Fyuu_ErrorBuffer* error) NOEXCEPT;
#if defined(__cplusplus)
} // extern "C"
#endif
