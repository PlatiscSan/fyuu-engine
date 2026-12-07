#pragma once
#include "fyuu_world.h"
#include <float.h>

#if defined(__cplusplus)
extern "C" {
#endif
/**
 * \~english
 * @brief Owns immutable texture source pixels; GPU resources belong to each Renderer.
 * \~chinese
 * @brief 持有不可变的纹理源像素。GPU 资源归各 Renderer 所有。
 * \~
 */
typedef struct Fyuu_Texture Fyuu_Texture;
/**
 * \~english
 * @brief Texture wrapping independent of the rendering backend.
 * \~chinese
 * @brief 与渲染后端无关的纹理寻址方式。
 * \~
 */
typedef enum Fyuu_AddressMode {
	FYUU_ADDRESS_REPEAT,
	FYUU_ADDRESS_CLAMP_TO_EDGE,
	FYUU_ADDRESS_MIRRORED_REPEAT
} Fyuu_AddressMode;
/**
 * \~english
 * @brief Texture filtering independent of the rendering backend.
 * \~chinese
 * @brief 与渲染后端无关的纹理过滤方式。
 * \~
 */
typedef enum Fyuu_FilterMode { FYUU_FILTER_LINEAR, FYUU_FILTER_NEAREST } Fyuu_FilterMode;
/**
 * \~english
 * @brief Explicit color-texture sampling parameters; anisotropy must be at least one.
 * \~chinese
 * @brief 显式颜色纹理采样参数。各向异性至少为一。
 * \~
 */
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
/**
 * \~english
 * @brief Binds one texture and its sampler to reflected resource slots.
 * \~chinese
 * @brief 将一个纹理及其采样器绑定到反射得到的资源槽位。
 * \~
 */
typedef struct Fyuu_MaterialTextureBinding {
	Fyuu_Texture const* texture;
	uint32_t space, texture_slot, sampler_slot, array_element;
	bool combined; /**<
	 * \~english
	 * Combined declaration at texture_slot; sampler_slot is unused.
	 * \~chinese
	 * 在 texture_slot 上声明组合纹理采样器。sampler_slot 不使用。
	 * \~
	 */
	Fyuu_SamplerDescriptor sampler;
} Fyuu_MaterialTextureBinding;
/**
 * \~english
 * @brief Explicit raster culling for a generic material.
 * \~chinese
 * @brief 通用材质的显式光栅化剔除方式。
 * \~
 */
typedef enum Fyuu_CullMode { FYUU_CULL_NONE, FYUU_CULL_FRONT, FYUU_CULL_BACK } Fyuu_CullMode;
/**
 * \~english
 * @brief Selects exactly one geometry-processing pipeline.
 * \~chinese
 * @brief 选择恰好一种几何处理管线。
 * \~
 */
typedef enum Fyuu_MaterialStageKind {
	FYUU_MATERIAL_VERTEX,
	FYUU_MATERIAL_MESH
} Fyuu_MaterialStageKind;
/**
 * \~english
 * @brief Traditional Vertex entry.
 * \~chinese
 * @brief 传统 Vertex 入口。
 * \~
 */
typedef struct Fyuu_MaterialVertexStage {
	Fyuu_StringView entry;
} Fyuu_MaterialVertexStage;
/**
 * \~english
 * @brief Mesh entry, optional Task entry and positive triangles per X workgroup.
 * \~chinese
 * @brief Mesh 入口、可选 Task 入口，以及每个 X 工作组的正三角形数。
 * \~
 */
typedef struct Fyuu_MaterialMeshStage {
	Fyuu_StringView entry, task_entry;
	uint32_t triangles_per_group;
} Fyuu_MaterialMeshStage;
/**
 * \~english
 * @brief Active member is selected by Fyuu_MaterialDescriptor::stage_kind.
 * \~chinese
 * @brief 活动成员由 Fyuu_MaterialDescriptor::stage_kind 选择。
 * \~
 */
typedef union Fyuu_MaterialGeometryStage {
	Fyuu_MaterialVertexStage vertex;
	Fyuu_MaterialMeshStage mesh;
} Fyuu_MaterialGeometryStage;
/**
 * \~english
 * @brief Generic Slang material copied before creation returns.
 * @note Vertex locations follow attributes in declaration order, starting at zero. Position is required; attributes must be unique.
 * Shader constants are row-major float4x4 model_view_projection followed by float4 model_rows[3].
 * Mesh resource layout and extended constants follow the C++ MaterialDescriptor contract; space 1 is reserved.
 * Texture source pixels and material definitions remain independent of caller handles.
 * \~chinese
 * @brief 创建返回前复制的通用 Slang 材质。
 * @note 顶点位置按属性声明顺序从零开始。Position 必填，属性不得重复。着色器常量为行主序 float4x4 model_view_projection，
 * 随后为 float4 model_rows[3]。网格资源布局和后续常量遵循 C++ MaterialDescriptor 的约定，其中空间 1 为保留空间。
 * 纹理源像素和材质定义的生命周期独立于调用方句柄。
 * \~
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
/**
 * \~english
 * @brief Copies one immutable source image.
 * \~chinese
 * @brief 复制一份不可变源图像。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_TextureCreate(
    Fyuu_TextureDescriptor const* descriptor,
    Fyuu_Texture** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases a source handle; bound materials retain their pixels. Null is accepted.
 * \~chinese
 * @brief 释放源图像句柄。已绑定材质保留像素数据。接受空指针。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_TextureDestroy(Fyuu_Texture* texture, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Copies and validates a generic material, retaining its texture sources.
 * \~chinese
 * @brief 复制和校验通用材质，并保留其纹理源。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_MaterialCreate(
    Fyuu_MaterialDescriptor const* descriptor,
    Fyuu_Material** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases a handle; placements and queued draws retain their selected material. Null is accepted.
 * \~chinese
 * @brief 释放句柄。放置对象和排队的绘制保留其选定的材质。接受空指针。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_MaterialDestroy(Fyuu_Material* material, Fyuu_ErrorBuffer* error) NOEXCEPT;
#if defined(__cplusplus)
} // extern "C"
#endif
