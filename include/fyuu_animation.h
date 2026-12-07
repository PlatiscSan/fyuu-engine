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
/**
 * \~english
 * @brief Shares the immutable skin resource independently of playback; output is null when no skin is bound.
 * \~chinese
 * @brief 独立于播放共享不可变蒙皮资源。未绑定蒙皮时，输出为空。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetSkinning(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_GeometrySkinning** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies the placement's retained binding; output is null when no transform animation is attached.
 * \~chinese
 * @brief 复制放置对象保留的绑定。未附加变换动画时，输出为空。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetTransformAnimation(
    Fyuu_PlacedStaticGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies the placement's retained binding; output is null when no transform animation is attached.
 * \~chinese
 * @brief 复制放置对象保留的绑定。未附加变换动画时，输出为空。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetTransformAnimation(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies the placement's retained binding; output is null when no transform animation is attached.
 * \~chinese
 * @brief 复制放置对象保留的绑定。未附加变换动画时，输出为空。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetTransformAnimation(
    Fyuu_PlacedCamera const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies the placement's retained binding; output is null when no transform animation is attached.
 * \~chinese
 * @brief 复制放置对象保留的绑定。未附加变换动画时，输出为空。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetTransformAnimation(
    Fyuu_PlacedLight const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies restored skeletal playback; output is null for an unanimated mesh.
 * \~chinese
 * @brief 复制恢复的骨骼播放。网格没有动画时，输出为空。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetAnimation(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Returns a control owner of existing shared playback without creating another clock.
 * \~chinese
 * @brief 返回现有共享播放的控制所有者，沿用同一播放时钟。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationBindingGetPlayer(
    Fyuu_AnimationBinding const* binding,
    Fyuu_AnimationPlayer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads the completed native placement TRS, including background animation.
 * \~chinese
 * @brief 读取最近完成的原生放置平移、旋转和缩放，包括后台动画。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetTransform(
    Fyuu_PlacedStaticGeometry const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads the completed native placement TRS, including background animation.
 * \~chinese
 * @brief 读取最近完成的原生放置平移、旋转和缩放，包括后台动画。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetTransform(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads the completed native placement TRS, including background animation.
 * \~chinese
 * @brief 读取最近完成的原生放置平移、旋转和缩放，包括后台动画。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetTransform(
    Fyuu_PlacedCamera const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads the completed native placement TRS, including background animation.
 * \~chinese
 * @brief 读取最近完成的原生放置平移、旋转和缩放，包括后台动画。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetTransform(
    Fyuu_PlacedLight const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Retains native background transform playback; null binding detaches while preserving the sampled pose.
 * \~chinese
 * @brief 保留原生后台变换播放。传入空绑定会解除绑定，并保留已采样位姿。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetTransformAnimation(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Retains native background transform playback; null binding detaches while preserving the sampled pose.
 * \~chinese
 * @brief 保留原生后台变换播放。传入空绑定会解除绑定，并保留已采样位姿。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetTransformAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Retains native background transform playback; null binding detaches while preserving the sampled pose.
 * \~chinese
 * @brief 保留原生后台变换播放。传入空绑定会解除绑定，并保留已采样位姿。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetTransformAnimation(
    Fyuu_PlacedCamera* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Retains native background transform playback; null binding detaches while preserving the sampled pose.
 * \~chinese
 * @brief 保留原生后台变换播放。传入空绑定会解除绑定，并保留已采样位姿。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetTransformAnimation(
    Fyuu_PlacedLight* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Four zero-based joint indices and normalized nonnegative weights per source vertex.
 * \~chinese
 * @brief 每个源顶点有四个从零编号的关节索引和相应的非负归一化权重。
 * \~
 */
typedef struct Fyuu_SkinningInfluence {
	uint32_t joints[4];
	float weights[4];
} Fyuu_SkinningInfluence;
/**
 * \~english
 * @brief A strictly ordered joint-local TRS key; time is in seconds.
 * \~chinese
 * @brief 严格排序的关节局部平移、旋转和缩放关键帧，时间单位为秒。
 * \~
 */
typedef struct Fyuu_AnimationKeyframe {
	float time;
	Fyuu_Transform transform;
} Fyuu_AnimationKeyframe;
/**
 * \~english
 * @brief Keys borrowed only during clip construction. Empty tracks sample identity.
 * \~chinese
 * @brief 仅在构建动画片段期间借用关键帧。空轨道采样为恒等变换。
 * \~
 */
typedef struct Fyuu_AnimationTrack {
	Fyuu_AnimationKeyframe const* keys;
	size_t count;
} Fyuu_AnimationTrack;
/**
 * \~english
 * @brief Joint-local CCD limits use XYZ Euler angles in radians.
 * \~chinese
 * @brief 关节局部 CCD 限制使用弧度制 XYZ 欧拉角。
 * \~
 */
typedef struct Fyuu_AnimationIKLink {
	uint32_t joint;
	bool limited;
	float minimum[3];
	float maximum[3];
} Fyuu_AnimationIKLink;
/**
 * \~english
 * @brief Imported deformation order, append source, fixed axis and optional CCD chain; links are borrowed during clip creation.
 * \~chinese
 * @brief 导入的变形顺序、附加变换源、固定轴和可选 CCD 链。仅在创建片段期间借用链节。
 * \~
 */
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
/**
 * \~english
 * @brief Named morph arrays are copied during clip creation; skinning queries borrow only the immutable name.
 * \~chinese
 * @brief 创建片段时复制命名的变形数组。蒙皮查询只借用不可变名称。
 * \~
 */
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
/**
 * \~english
 * @brief Optional parents and inverse binds each contain count entries; null selects independent roots and identity binds.
 * \~chinese
 * @brief 可选的父关节和逆绑定数组各包含 count 项。传入空指针时，所有关节视为独立根节点，逆绑定使用恒等矩阵。
 * \~
 */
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
	)[3]; /**<
	 * \~english
	 * Null selects MMD gravity (0,-98,0); explicit values use the rig's model units.
	 * \~chinese
	 * 空指针选择 MMD 重力 (0,-98,0)。显式值使用骨架的模型单位。
	 * \~
	 */
} Fyuu_AnimationClipDescriptor;
typedef struct Fyuu_AnimationPlaybackOptions {
	float speed;
	bool loop;
	bool playing;
	bool physics;
} Fyuu_AnimationPlaybackOptions;
/**
 * \~english
 * @brief Compresses copied keys with ozz; no source buffer is retained. Requires the Animation subsystem.
 * \~chinese
 * @brief 使用 ozz 压缩复制的关键帧，无需保留源缓冲区。需要启用 Animation 子系统。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationClipCreate(
    Fyuu_AnimationClipDescriptor const* descriptor,
    Fyuu_AnimationClip** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases a clip; active players retain its compressed tracks.
 * \~chinese
 * @brief 释放动画片段。活动播放器继续持有压缩轨道。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationClipDestroy(Fyuu_AnimationClip* clip, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Starts automatic sampling on the active engine instance; null options select speed 1, looping and playing.
 * \~chinese
 * @brief 在当前活动引擎实例上开始自动采样。options 为空时，以速度 1 开始循环播放。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerCreate(
    Fyuu_AnimationClip const* clip,
    Fyuu_AnimationPlaybackOptions const* options,
    Fyuu_AnimationPlayer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Retires a player safely after in-progress worker sampling.
 * \~chinese
 * @brief 等待已开始的后台采样结束后安全地回收播放器。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerDestroy(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Enables playback for subsequent fixed updates.
 * \~chinese
 * @brief 在后续固定步长更新中启用播放。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerPlay(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Pauses playback for subsequent fixed updates.
 * \~chinese
 * @brief 在后续固定步长更新中暂停播放。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerPause(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Changes finite signed playback speed.
 * \~chinese
 * @brief 修改有符号的有限播放速度。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSetSpeed(
    Fyuu_AnimationPlayer* player,
    float speed,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Requests a sample time within the clip duration.
 * \~chinese
 * @brief 请求在动画片段时长范围内的采样时间。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSeek(
    Fyuu_AnimationPlayer* player,
    float seconds,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads the most recently sampled time.
 * \~chinese
 * @brief 读取最近采样的时间。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetTime(
    Fyuu_AnimationPlayer const* player,
    float* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads one resolved morph weight from the latest sample.
 * \~chinese
 * @brief 从最近一次采样读取一个解析后的变形权重。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetMorphWeight(
    Fyuu_AnimationPlayer const* player,
    uint32_t morph,
    float* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies one coherent pose into an independent C owner.
 * \~chinese
 * @brief 将一次完整采样的姿势复制到独立的 C 所有者中。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetPose(
    Fyuu_AnimationPlayer const* player,
    Fyuu_AnimationPose** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Publishes one temporary joint-local override without rebuilding a clip; serialize writes with clear operations.
 * \~chinese
 * @brief 发布一个临时关节局部变换覆盖，无需重建片段。写入须与清除覆盖串行。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSetPoseOverride(
    Fyuu_AnimationPlayer* player,
    uint32_t joint,
    Fyuu_Transform const* transform,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Restores normal sampling on the next animation update.
 * \~chinese
 * @brief 在下一次动画更新中恢复正常采样。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerClearPoseOverride(
    Fyuu_AnimationPlayer* player,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Reads a pose's joint count.
 * \~chinese
 * @brief 读取姿势的关节数。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseGetCount(
    Fyuu_AnimationPose const* pose,
    size_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies one zero-based joint-local transform.
 * \~chinese
 * @brief 复制一个从零编号的关节局部变换。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseGetJoint(
    Fyuu_AnimationPose const* pose,
    size_t index,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies the whole coherent pose into exactly count transforms with one ABI call.
 * \~chinese
 * @brief 通过一次 ABI 调用将同一采样的完整姿势复制到恰好 count 项变换中。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseCopyJoints(
    Fyuu_AnimationPose const* pose,
    Fyuu_Transform* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases the independent pose snapshot.
 * \~chinese
 * @brief 释放独立的姿势快照。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPoseDestroy(Fyuu_AnimationPose* pose, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Copies source-vertex weights and retains playback independently of the player handle.
 * \~chinese
 * @brief 复制源顶点权重，并独立于播放器句柄保留播放。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationBindingCreate(
    Fyuu_AnimationPlayer const* player,
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases this binding owner; bound placements retain the same definition.
 * \~chinese
 * @brief 释放此绑定所有者。已绑定的放置对象仍保留同一个定义。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationBindingDestroy(Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Retains one track as absolute placement TRS; no skin weights or host update callback are required.
 * \~chinese
 * @brief 将一条轨道保留为绝对放置平移、旋转和缩放，无需蒙皮权重或宿主更新回调。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationTransformBindingCreate(
    Fyuu_AnimationPlayer const* player,
    uint32_t track,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Selects GPU skinning for a dynamic placement; weights must cover its full vertex capacity.
 * \~chinese
 * @brief 为动态放置对象启用 GPU 蒙皮。权重须覆盖其全部顶点容量。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Restores undeformed dynamic source vertices on the next render.
 * \~chinese
 * @brief 在下一次渲染时恢复动态几何未变形的源顶点。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Returns counts for sizing editor storage.
 * \~chinese
 * @brief 返回用于确定编辑器存储大小的计数。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetCounts(
    Fyuu_GeometrySkinning const* skinning,
    size_t* joints,
    size_t* vertices,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies one joint; name is borrowed until skinning is destroyed, inverse_bind receives sixteen row-major floats.
 * \~chinese
 * @brief 复制一个关节。name 借用至蒙皮对象被销毁，inverse_bind 接收十六个行主序浮点数。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetJoint(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_StringView* name,
    int32_t* parent,
    Fyuu_Transform* rest,
    float* inverse_bind,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Copies one joint constraint; capacity zero queries link_count, otherwise links must have exactly that capacity. The output never borrows native pointers.
 * \~chinese
 * @brief 复制一个关节约束。capacity 为零时查询 link_count，否则 links 的容量必须恰好等于 link_count。输出不借用原生指针。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetConstraint(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_AnimationJointConstraint* output,
    Fyuu_AnimationIKLink* links,
    size_t capacity,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Queries immutable deformation counts without copying vertex payloads.
 * \~chinese
 * @brief 查询不可变的变形数据计数，无需复制顶点数据。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetDeformationCounts(
    Fyuu_GeometrySkinning const* skinning,
    size_t* morphs,
    size_t* vertices,
    size_t* bodies,
    size_t* joints,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Queries a morph with zero capacities, then copies its bone/group offsets into exact caller-owned arrays.
 * \~chinese
 * @brief 使用零容量查询一项变形，再将其骨骼和组合偏移复制到尺寸精确的调用方数组。
 * \~
 */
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
/**
 * \~english
 * @brief Copies all weights into exactly vertex-count caller entries.
 * \~chinese
 * @brief 将全部权重复制到调用方恰好包含顶点数个条目的数组。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyInfluences(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_SkinningInfluence* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases this immutable skinning owner.
 * \~chinese
 * @brief 释放此不可变蒙皮数据的所有者。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_GeometrySkinningDestroy(Fyuu_GeometrySkinning* skinning, Fyuu_ErrorBuffer* error) NOEXCEPT;

#if defined(__cplusplus)
} // extern "C"
#endif
