---@meta

--- @brief Editor declarations for native skeletal animation preparation tools.
--- @note This file is not a runtime module and must not enter package.path.
error("fyuu.animation: editor declarations loaded; register the native module instead")

--- @brief One explicit local transform, using model units and an xyzw unit quaternion.
---@class FyuuAnimationTRS
---@field position number[] Exactly three finite float32-compatible values.
---@field rotation number[] Exactly four finite values; squared unit-length error at most 0.001.
---@field scale number[] Exactly three finite float32-compatible values.

--- @brief An ordered joint description; this annotation denotes a plain table.
---@class FyuuAnimationJoint
---@field name string UTF-8 text without NUL; empty and repeated names are allowed.
---@field parent integer -1 or an earlier zero-based joint index.
---@field rest_pose FyuuAnimationTRS Complete bind-local transform.
---@field inverse_bind_matrix number[] Exactly 16 finite row-major affine matrix elements.

--- @brief Packed skeleton values with no methods or native ownership.
---@class FyuuAnimationSkeletonData
---@field joint_count integer Between 1 and 1024.
---@field names string[] Input-order joint names.
---@field parents string Little-endian int32, joint_count * 4 bytes.
---@field rest_pose string Little-endian float32 TRS records, joint_count * 40 bytes.
---@field inverse_bind_matrices string Little-endian row-major float32 matrices, joint_count * 64 bytes.

--- @brief A complete local transform at one strictly ordered time.
---@class FyuuAnimationKey
---@field time number Seconds in the clip range, still strictly ordered after float32 conversion.
---@field position number[] Three local position values.
---@field rotation number[] Four unit-quaternion values in x,y,z,w order.
---@field scale number[] Three local scale values.

--- @brief Validated packed raw keys; this is not an ozz archive or native Clip object.
---@class FyuuAnimationClipData
---@field joint_count integer Number of tracks, between 1 and 1024.
---@field duration number Positive float32 duration in seconds.
---@field key_offsets string joint_count + 1 little-endian uint32 prefix offsets, measured in key records.
---@field keys string Packed 44-byte records: time, position xyz, rotation xyzw, scale xyz.

--- @brief Exactly four source-vertex joint indices and weights.
---@class FyuuAnimationInfluence
---@field joints integer[] Four zero-based indices, each less than joint_count.
---@field weights number[] Four nonnegative float32-compatible weights with sum error at most 0.001.

local animation = {}

--- @brief Validates and packs a parent-before-child skeleton without reordering joints.
--- @throws Lua error for invalid hierarchy, TRS, matrices or allocation failure.
---@param joints FyuuAnimationJoint[] Nonempty joint list with at most 1024 items.
---@return FyuuAnimationSkeletonData skeleton_data Plain packed skeleton data.
function animation.PrepareSkeleton(joints) end

--- @brief Validates and packs complete local TRS keys without resampling or compression.
--- @throws Lua error for invalid key times, values, counts or allocation failure.
---@param duration number Positive finite float32-compatible seconds.
---@param tracks FyuuAnimationKey[][] One key list per joint; empty tracks sample identity.
---@return FyuuAnimationClipData clip_data Plain packed track data.
function animation.PrepareClip(duration, tracks) end

--- @brief Validates four joint influences per vertex and packs the two independent streams.
--- @throws Lua error for invalid indices, weights, counts or allocation failure.
---@param joint_count integer Skeleton joint count, between 1 and 1024.
---@param influences FyuuAnimationInfluence[] Nonempty source-vertex influence list.
---@return string joint_indices Four little-endian uint32 indices per vertex.
---@return string joint_weights Four little-endian float32 weights per vertex.
function animation.PrepareSkinning(joint_count, influences) end

return animation
