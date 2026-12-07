---@meta

--- @brief Editor declarations for the native fyuu.model module; all result classes describe plain tables.
--- @note This file is not a runtime module and must not enter package.path.
error("fyuu.model: editor declarations loaded; register the native module instead")

---@alias FyuuModelFormat "gltf2"|"glb2"
---@alias FyuuModelAlphaMode "OPAQUE"|"MASK"|"BLEND"
---@alias FyuuModelMagFilter 9728|9729
---@alias FyuuModelMinFilter 9728|9729|9984|9985|9986|9987
---@alias FyuuModelWrapMode 33071|33648|10497

--- @brief Separate tightly packed model-space streams; no methods or native ownership.
---@class FyuuModelGeometry
---@field vertex_count integer Positive number of vertices.
---@field model_positions string Required little-endian float32 xyz; vertex_count * 12 bytes.
---@field model_normals? string Little-endian float32 xyz; vertex_count * 12 bytes.
---@field uv? string UV0, little-endian float32 uv; vertex_count * 8 bytes.
---@field colors? string Linear RGBA, little-endian float32; vertex_count * 16 bytes.
---@field model_tangents? string Little-endian float32 xyz; vertex_count * 12 bytes; present with signs.
---@field bitangent_signs? string Little-endian float32 w; vertex_count * 4 bytes; present with tangents.
---@field indices? string Little-endian uint32 zero-based TriangleList; nil means non-indexed triangles.

--- @brief A local source matrix with its storage converted to Runtime's row-major convention.
---@class FyuuModelMatrixTransform
---@field kind "matrix"
---@field matrix number[] Exactly 16 finite row-major elements, applied to column vectors.

--- @brief Preserved source TRS, with glTF's defaults supplied for absent fields.
---@class FyuuModelTRSTransform
---@field kind "trs"
---@field translation number[] Exactly 3 finite values; default {0,0,0}.
---@field rotation number[] Exactly 4 values of a unit quaternion in x,y,z,w order; default {0,0,0,1}.
---@field scale number[] Exactly 3 finite values; default {1,1,1}.

---@alias FyuuModelTransform FyuuModelMatrixTransform|FyuuModelTRSTransform

--- @brief An original scene, without choosing or flattening its roots.
---@class FyuuModelScene
---@field name? string
---@field nodes integer[] One-based references into model_data.nodes; empty list is allowed.

--- @brief A hierarchy entry referring to other tables by one-based integer indices only.
---@class FyuuModelNode
---@field name? string
---@field mesh? integer One-based reference into model_data.meshes.
---@field children integer[] One-based references into model_data.nodes.
---@field transform FyuuModelTransform Matrix or TRS branch; transforms are not baked into vertices.

--- @brief A TriangleList primitive retaining its independent material assignment.
---@class FyuuModelPrimitive
---@field geometry FyuuModelGeometry
---@field material? integer One-based reference into model_data.materials; nil means the glTF default material.

--- @brief Ordered primitives; reused node instances keep a reference to this mesh index.
---@class FyuuModelMesh
---@field name? string
---@field primitives FyuuModelPrimitive[] Nonempty source-order list.

--- @brief A material use of a texture; texcoord is a semantic set number, not a Lua array index.
---@class FyuuModelTextureInfo
---@field texture integer One-based reference into model_data.textures.
---@field texcoord 0 Only TEXCOORD_0 is supported.

--- @brief Tangent-space normal texture information.
---@class FyuuModelNormalTextureInfo: FyuuModelTextureInfo
---@field scale number Default 1.

--- @brief Red-channel occlusion texture information.
---@class FyuuModelOcclusionTextureInfo: FyuuModelTextureInfo
---@field strength number Default 1.

--- @brief Source metallic-roughness semantics, without generating a shader or native material.
---@class FyuuModelMetallicRoughness
---@field base_color_factor number[] Exactly 4 linear RGBA values; default {1,1,1,1}.
---@field metallic_factor number Default 1.
---@field roughness_factor number Default 1.
---@field base_color_texture? FyuuModelTextureInfo sRGB RGB and linear alpha.
---@field metallic_roughness_texture? FyuuModelTextureInfo Linear G roughness and B metallic.

--- @brief Complete supported core material fields, with explicit glTF defaults.
---@class FyuuModelMaterial
---@field name? string
---@field pbr_metallic_roughness FyuuModelMetallicRoughness
---@field normal_texture? FyuuModelNormalTextureInfo Linear data.
---@field occlusion_texture? FyuuModelOcclusionTextureInfo Linear data.
---@field emissive_texture? FyuuModelTextureInfo sRGB RGB.
---@field emissive_factor number[] Exactly 3 linear values; default {0,0,0}.
---@field alpha_mode FyuuModelAlphaMode Default OPAQUE; BLEND is not changed into MASK.
---@field alpha_cutoff number Default 0.5; retained even when the alpha mode does not use it.
---@field double_sided boolean Default false.

--- @brief A source image reference and optional explicit sampler reference.
---@class FyuuModelTexture
---@field name? string
---@field image integer One-based reference into model_data.images.
---@field sampler? integer One-based reference into model_data.samplers; no default entry is appended.

--- @brief Encoded image bytes, not decoded pixels, an Image object or a texture descriptor.
---@class FyuuModelImage
---@field name? string
---@field mime_type "image/png"|"image/jpeg"
---@field encoded_bytes string Complete encoded file bytes; use fyuu.image.Decode separately when appropriate.

--- @brief Source filtering and wrapping; absent filters remain unspecified.
---@class FyuuModelSampler
---@field name? string
---@field mag_filter? FyuuModelMagFilter No implicit filtering policy when absent.
---@field min_filter? FyuuModelMinFilter No implicit filtering policy when absent.
---@field wrap_s FyuuModelWrapMode Default 10497, REPEAT.
---@field wrap_t FyuuModelWrapMode Default 10497, REPEAT.

--- @brief Source asset metadata; this is a plain table, not a registered resource identity.
---@class FyuuModelAssetInfo
---@field version "2.0"
---@field min_version? "2.0"
---@field generator? string
---@field copyright? string

--- @brief A supported static glTF scene decoded entirely into native Lua values.
--- @note All lists are dense and one-based; binary vertex indices stay zero-based.
---@class FyuuModelData
---@field format FyuuModelFormat
---@field asset FyuuModelAssetInfo
---@field default_scene? integer One-based scenes reference; nil when the source has no default scene.
---@field scenes FyuuModelScene[]
---@field nodes FyuuModelNode[]
---@field meshes FyuuModelMesh[]
---@field materials FyuuModelMaterial[]
---@field textures FyuuModelTexture[]
---@field images FyuuModelImage[]
---@field samplers FyuuModelSampler[]
---@field metadata table<string,string> Source JSON Pointer to raw JSON value text: all extras and buffer/bufferView/accessor names.

local model = {}

--- @brief Decodes supported static glTF 2.0 JSON or GLB 2 bytes into ordinary tables and binary strings.
--- @note ReadExternalFile is synchronous, cannot yield, is never retained and must return exactly one byte string.
--- @note Its UTF-8 relative path has been URI-decoded once; the caller resolves it relative to the main file and reads through fyuu.source.
--- @note Skins, animation, morphs, cameras, unsupported attributes/extensions and non-triangle modes cause failure.
--- @throws Lua error for invalid or unsupported input, external-read failure, invalid references or allocation failure.
---@param encoded_model_bytes string Complete nonempty encoded model bytes, not a path.
---@param format FyuuModelFormat Exact explicit format; no automatic detection.
---@param ReadExternalFile fun(file_reference: string): string Invocation-only callback; parent path segments may be present.
---@return FyuuModelData model_data No functions, userdata, metatables, native handles or cyclic table references.
function model.Decode(encoded_model_bytes, format, ReadExternalFile) end

return model
