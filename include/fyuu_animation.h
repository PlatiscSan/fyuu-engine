#pragma once
#include "fyuu_world.h"
#if defined(__cplusplus)
extern "C" {
#endif
typedef struct Fyuu_AnimationClip Fyuu_AnimationClip;
typedef struct Fyuu_AnimationPlayer Fyuu_AnimationPlayer;
typedef struct Fyuu_AnimationPose Fyuu_AnimationPose;
typedef struct Fyuu_AnimationBinding Fyuu_AnimationBinding;
typedef struct Fyuu_GeometrySkinning Fyuu_GeometrySkinning;
/** @brief Shares the immutable skin resource independently of playback; output is null when no skin is bound. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetSkinning(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_GeometrySkinning** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies the placement's retained binding; output is null when no transform animation is attached. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetTransformAnimation(
    Fyuu_PlacedStaticGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies the placement's retained binding; output is null when no transform animation is attached. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetTransformAnimation(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies the placement's retained binding; output is null when no transform animation is attached. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetTransformAnimation(
    Fyuu_PlacedCamera const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies the placement's retained binding; output is null when no transform animation is attached. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetTransformAnimation(
    Fyuu_PlacedLight const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies restored skeletal playback; output is null for an unanimated mesh. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetAnimation(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Returns a control owner of existing shared playback without creating another clock. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationBindingGetPlayer(
    Fyuu_AnimationBinding const* binding,
    Fyuu_AnimationPlayer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads the completed native placement TRS, including background animation. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetTransform(
    Fyuu_PlacedStaticGeometry const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads the completed native placement TRS, including background animation. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetTransform(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads the completed native placement TRS, including background animation. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetTransform(
    Fyuu_PlacedCamera const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads the completed native placement TRS, including background animation. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetTransform(
    Fyuu_PlacedLight const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Retains native background transform playback; null binding detaches while preserving the sampled pose. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetTransformAnimation(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Retains native background transform playback; null binding detaches while preserving the sampled pose. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetTransformAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Retains native background transform playback; null binding detaches while preserving the sampled pose. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetTransformAnimation(
    Fyuu_PlacedCamera* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Retains native background transform playback; null binding detaches while preserving the sampled pose. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetTransformAnimation(
    Fyuu_PlacedLight* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Four zero-based joint indices and normalized nonnegative weights per source vertex. */
typedef struct Fyuu_SkinningInfluence {
	uint32_t joints[4];
	float weights[4];
} Fyuu_SkinningInfluence;
/** @brief A strictly ordered joint-local TRS key; time is in seconds. */
typedef struct Fyuu_AnimationKeyframe {
	float time;
	Fyuu_Transform transform;
} Fyuu_AnimationKeyframe;
/** @brief Keys borrowed only during clip construction. Empty tracks sample identity. */
typedef struct Fyuu_AnimationTrack {
	Fyuu_AnimationKeyframe const* keys;
	size_t count;
} Fyuu_AnimationTrack;
/** @brief Joint-local CCD limits use XYZ Euler angles in radians. */
typedef struct Fyuu_AnimationIKLink {
	uint32_t joint;
	bool limited;
	float minimum[3];
	float maximum[3];
} Fyuu_AnimationIKLink;
/** @brief Imported deformation order, append source, fixed axis and optional CCD chain; links are borrowed during clip creation. */
typedef struct Fyuu_AnimationJointConstraint {
	int32_t order, append_parent;
	float append_ratio;
	bool append_rotation, append_translation, append_local, after_physics;
	float fixed_axis[3];
	int32_t ik_target;
	uint32_t iterations;
	float angle_limit;
	Fyuu_AnimationIKLink const* links;
	size_t link_count;
} Fyuu_AnimationJointConstraint;
typedef enum Fyuu_AnimationProperty {
	FYUU_ANIMATION_MORPH_WEIGHT,
	FYUU_ANIMATION_IK_ENABLED,
	FYUU_ANIMATION_VISIBLE
} Fyuu_AnimationProperty;
typedef struct Fyuu_AnimationScalarKey {
	float time, value;
} Fyuu_AnimationScalarKey;
typedef struct Fyuu_AnimationPropertyTrack {
	Fyuu_AnimationProperty property;
	uint32_t target;
	Fyuu_AnimationScalarKey const* keys;
	size_t count;
} Fyuu_AnimationPropertyTrack;
typedef struct Fyuu_AnimationMorphBone {
	uint32_t joint;
	float position[3];
	float rotation[4];
} Fyuu_AnimationMorphBone;
typedef struct Fyuu_AnimationMorphGroup {
	uint32_t morph;
	float weight;
} Fyuu_AnimationMorphGroup;
typedef struct Fyuu_AnimationMorphVertex {
	uint32_t morph, vertex;
	float position[3];
	float uv[2];
} Fyuu_AnimationMorphVertex;
typedef enum Fyuu_AnimationMorphType {
	FYUU_MORPH_GROUP,
	FYUU_MORPH_VERTEX,
	FYUU_MORPH_BONE,
	FYUU_MORPH_UV,
	FYUU_MORPH_MATERIAL,
	FYUU_MORPH_UNSUPPORTED
} Fyuu_AnimationMorphType;
/** @brief Named morph arrays are copied during clip creation; skinning queries borrow only the immutable name. */
typedef struct Fyuu_AnimationMorph {
	Fyuu_StringView name;
	Fyuu_AnimationMorphType type;
	Fyuu_AnimationMorphBone const* bones;
	size_t bone_count;
	Fyuu_AnimationMorphGroup const* groups;
	size_t group_count;
} Fyuu_AnimationMorph;
typedef struct Fyuu_AnimationRigidBody {
	int32_t joint;
	uint32_t group, mask, shape, motion;
	float size[3];
	Fyuu_Transform bind;
	float mass, linear_damping, angular_damping, restitution, friction;
} Fyuu_AnimationRigidBody;
typedef struct Fyuu_AnimationRigidJoint {
	uint32_t first, second;
	Fyuu_Transform frame;
	float translation_min[3], translation_max[3], rotation_min[3], rotation_max[3],
	    linear_spring[3], angular_spring[3];
} Fyuu_AnimationRigidJoint;
/** @brief Optional parents and inverse binds each contain count entries; null selects independent roots and identity binds. */
typedef struct Fyuu_AnimationClipDescriptor {
	float duration;
	Fyuu_AnimationTrack const* tracks;
	size_t count;
	int32_t const* parents;
	float const (*inverse_bind_matrices)[16];
	Fyuu_Transform const* rest_pose;
	Fyuu_AnimationJointConstraint const* constraints;
	Fyuu_AnimationPropertyTrack const* properties;
	size_t property_count;
	Fyuu_AnimationMorph const* morphs;
	size_t morph_count;
	Fyuu_AnimationRigidBody const* rigid_bodies;
	size_t rigid_body_count;
	Fyuu_AnimationRigidJoint const* rigid_joints;
	size_t rigid_joint_count;
	float const (
	    *gravity
	)[3]; /**< Null selects MMD gravity (0,-98,0); explicit values use the rig's model units. */
} Fyuu_AnimationClipDescriptor;
typedef struct Fyuu_AnimationPlaybackOptions {
	float speed;
	bool loop;
	bool playing;
	bool physics;
} Fyuu_AnimationPlaybackOptions;
/** @brief Compresses copied keys with ozz; no source buffer is retained. Requires the Animation subsystem. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationClipCreate(
    Fyuu_AnimationClipDescriptor const* descriptor,
    Fyuu_AnimationClip** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases a clip; active players retain its compressed tracks. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationClipDestroy(Fyuu_AnimationClip* clip, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Starts automatic sampling on the active engine instance; null options select speed 1, looping and playing. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerCreate(
    Fyuu_AnimationClip const* clip,
    Fyuu_AnimationPlaybackOptions const* options,
    Fyuu_AnimationPlayer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Retires a player safely after in-progress worker sampling. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerDestroy(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Enables playback for subsequent fixed updates. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerPlay(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Pauses playback for subsequent fixed updates. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerPause(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Changes finite signed playback speed. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSetSpeed(
    Fyuu_AnimationPlayer* player,
    float speed,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Requests a sample time within the clip duration. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSeek(
    Fyuu_AnimationPlayer* player,
    float seconds,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads the most recently sampled time. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetTime(
    Fyuu_AnimationPlayer const* player,
    float* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads one resolved morph weight from the latest sample. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetMorphWeight(
    Fyuu_AnimationPlayer const* player,
    uint32_t morph,
    float* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies one coherent pose into an independent C owner. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetPose(
    Fyuu_AnimationPlayer const* player,
    Fyuu_AnimationPose** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Publishes one temporary joint-local override without rebuilding a clip; serialize writes with clear operations. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSetPoseOverride(
    Fyuu_AnimationPlayer* player,
    uint32_t joint,
    Fyuu_Transform const* transform,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Restores normal sampling on the next animation update. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerClearPoseOverride(
    Fyuu_AnimationPlayer* player,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Reads a pose's joint count. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseGetCount(
    Fyuu_AnimationPose const* pose,
    size_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies one zero-based joint-local transform. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseGetJoint(
    Fyuu_AnimationPose const* pose,
    size_t index,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies the whole coherent pose into exactly count transforms with one ABI call. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseCopyJoints(
    Fyuu_AnimationPose const* pose,
    Fyuu_Transform* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases the independent pose snapshot. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPoseDestroy(Fyuu_AnimationPose* pose, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Copies source-vertex weights and retains playback independently of the player handle. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationBindingCreate(
    Fyuu_AnimationPlayer const* player,
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases this binding owner; bound placements retain the same definition. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationBindingDestroy(Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Retains one track as absolute placement TRS; no skin weights or host update callback are required. */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationTransformBindingCreate(
    Fyuu_AnimationPlayer const* player,
    uint32_t track,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Selects GPU skinning for a dynamic placement; weights must cover its full vertex capacity. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Restores undeformed dynamic source vertices on the next render. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Returns counts for sizing editor storage. */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetCounts(
    Fyuu_GeometrySkinning const* skinning,
    size_t* joints,
    size_t* vertices,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies one joint; name is borrowed until skinning is destroyed, inverse_bind receives sixteen row-major floats. */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetJoint(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_StringView* name,
    int32_t* parent,
    Fyuu_Transform* rest,
    float* inverse_bind,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies one joint constraint; capacity zero queries link_count, otherwise links must have exactly that capacity. The output never borrows native pointers. */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetConstraint(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_AnimationJointConstraint* output,
    Fyuu_AnimationIKLink* links,
    size_t capacity,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Queries immutable deformation counts without copying vertex payloads. */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetDeformationCounts(
    Fyuu_GeometrySkinning const* skinning,
    size_t* morphs,
    size_t* vertices,
    size_t* bodies,
    size_t* joints,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Queries a morph with zero capacities, then copies its bone/group offsets into exact caller-owned arrays. */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetMorph(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_AnimationMorph* output,
    Fyuu_AnimationMorphBone* bones,
    size_t bone_capacity,
    Fyuu_AnimationMorphGroup* groups,
    size_t group_capacity,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyMorphVertices(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationMorphVertex* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyRigidBodies(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationRigidBody* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyRigidJoints(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationRigidJoint* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Copies all weights into exactly vertex-count caller entries. */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyInfluences(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_SkinningInfluence* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases this immutable skinning owner. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_GeometrySkinningDestroy(Fyuu_GeometrySkinning* skinning, Fyuu_ErrorBuffer* error) NOEXCEPT;

#if defined(__cplusplus)
} // extern "C"
#endif
