#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <array>

#include <span>
#endif
#include "fyuu_physics.h"
#include "fyuu_animation.h"
#include "fyuu_error.hpp"
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;

/** @brief The C ABI handle directly owns one native engine instance. */
typedef struct Fyuu_Runtime {
	fyuu_engine::Runtime value;
} Fyuu_Runtime;
extern Fyuu_Runtime* fyuu_active_runtime;
namespace {
	/** @brief Resolves the single instance owned by the C ABI facade. */
	fyuu_engine::Runtime& ActiveRuntime() {
		if (!fyuu_active_runtime) {
			throw std::invalid_argument{"No active engine instance"};
		}
		return fyuu_active_runtime->value;
	}
} // namespace

/** @brief Actual opaque C owners contain their native RAII values inline. */
typedef struct Fyuu_RigidBody {
	fyuu_engine::RigidBody value;
} Fyuu_RigidBody;
typedef struct Fyuu_AnimationClip {
	fyuu_engine::AnimationClip value;
} Fyuu_AnimationClip;
typedef struct Fyuu_AnimationPlayer {
	fyuu_engine::AnimationPlayer value;
} Fyuu_AnimationPlayer;
typedef struct Fyuu_AnimationPose {
	std::vector<fyuu_engine::Transform> value;
} Fyuu_AnimationPose;
typedef struct Fyuu_AnimationBinding {
	fyuu_engine::AnimationBinding value;
} Fyuu_AnimationBinding;
typedef struct Fyuu_GeometrySkinning {
	std::shared_ptr<fyuu_engine::GeometrySkinning const> value;
} Fyuu_GeometrySkinning;

namespace {
	/** @brief Converts the C TRS layout at the ABI boundary. */
	fyuu_engine::Transform Transform(Fyuu_Transform const* value) {
		return {
		    {value->position[0], value->position[1], value->position[2]},
		    {value->rotation[0], value->rotation[1], value->rotation[2], value->rotation[3]},
		    {value->scale[0], value->scale[1], value->scale[2]}
		};
	}
	/** @brief Copies a native TRS into the public C layout. */
	Fyuu_Transform Transform(fyuu_engine::Transform const& value) {
		return {
		    {value.position[0], value.position[1], value.position[2]},
		    {value.rotation[0], value.rotation[1], value.rotation[2], value.rotation[3]},
		    {value.scale[0], value.scale[1], value.scale[2]}
		};
	}
} // namespace

LIB_API Fyuu_Result LIB_CALL
Fyuu_RigidBodyDestroy(Fyuu_RigidBody* body, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_RigidBody> owner{body};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodyGetTransform(
    Fyuu_RigidBody const* body,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!body || !output) {
			throw std::invalid_argument{"Physics body or transform output is null"};
		}
		*output = Transform(body->value.GetTransform());
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodySetTransform(
    Fyuu_RigidBody* body,
    Fyuu_Transform const* transform,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!body || !transform) {
			throw std::invalid_argument{"Physics body or transform is null"};
		}
		body->value.SetTransform(Transform(transform));
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodyGetLinearVelocity(
    Fyuu_RigidBody const* body,
    float (*output)[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!body || !output) {
			throw std::invalid_argument{"Physics body or velocity output is null"};
		}
		auto value = body->value.GetLinearVelocity();
		std::ranges::copy(value, *output);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodySetLinearVelocity(
    Fyuu_RigidBody* body,
    float const (*velocity)[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!body || !velocity) {
			throw std::invalid_argument{"Physics body or velocity is null"};
		}
		body->value.SetLinearVelocity(std::span<float const, 3>{*velocity});
		return FYUU_RESULT_SUCCESS;
	});
}

LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationClipCreate(
    Fyuu_AnimationClipDescriptor const* descriptor,
    Fyuu_AnimationClip** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!descriptor || !output || (!descriptor->tracks && descriptor->count)) {
			throw std::invalid_argument{"Animation clip arguments are null"};
		}
		std::vector<std::vector<fyuu_engine::AnimationKeyframe>> keys(descriptor->count);
		std::vector<fyuu_engine::AnimationTrack> tracks(descriptor->count);
		for (size_t track = 0; track < descriptor->count; ++track) {
			auto const& source = descriptor->tracks[track];
			if (!source.keys && source.count) {
				throw std::invalid_argument{"Animation keys are null"};
			}
			keys[track].reserve(source.count);
			for (size_t index = 0; index < source.count; ++index) {
				keys[track].push_back(
				    {source.keys[index].time, Transform(&source.keys[index].transform)}
				);
			}
			tracks[track].keys = keys[track];
		}
		std::vector<fyuu_engine::Matrix4> inverse_bind;
		if (descriptor->inverse_bind_matrices) {
			inverse_bind.resize(descriptor->count);
			for (size_t joint = 0; joint < descriptor->count; ++joint) {
				std::ranges::copy(
				    descriptor->inverse_bind_matrices[joint],
				    inverse_bind[joint].begin()
				);
			}
		}
		auto parents = descriptor->parents ? std::span{descriptor->parents, descriptor->count} :
		                                     std::span<int32_t const>{};
		std::vector<fyuu_engine::Transform> rest;
		std::vector<fyuu_engine::AnimationJointConstraint> constraints;
		if (descriptor->rest_pose) {
			rest.reserve(descriptor->count);
			for (size_t joint = 0; joint < descriptor->count; ++joint) {
				rest.push_back(Transform(&descriptor->rest_pose[joint]));
			}
		}
		if (descriptor->constraints) {
			constraints.resize(descriptor->count);
			for (size_t joint = 0; joint < descriptor->count; ++joint) {
				auto const& source = descriptor->constraints[joint];
				auto& value = constraints[joint];
				if ((!source.links && source.link_count) || source.link_count > 256) {
					throw std::invalid_argument{"Invalid IK link storage"};
				}
				value.order = source.order;
				value.append_parent = source.append_parent;
				value.append_ratio = source.append_ratio;
				value.append_rotation = source.append_rotation;
				value.append_translation = source.append_translation;
				value.append_local = source.append_local;
				value.after_physics = source.after_physics;
				value.fixed_axis =
				    {source.fixed_axis[0], source.fixed_axis[1], source.fixed_axis[2]};
				value.ik_target = source.ik_target;
				value.iterations = source.iterations;
				value.angle_limit = source.angle_limit;
				for (size_t index = 0; index < source.link_count; ++index) {
					auto const& link = source.links[index];
					value.links.push_back(
					    {link.joint,
						 link.limited,
						 {link.minimum[0], link.minimum[1], link.minimum[2]},
						 {link.maximum[0], link.maximum[1], link.maximum[2]}}
					);
				}
			}
		}
		if ((!descriptor->properties && descriptor->property_count) ||
		    (!descriptor->morphs && descriptor->morph_count) ||
		    (!descriptor->rigid_bodies && descriptor->rigid_body_count) ||
		    (!descriptor->rigid_joints && descriptor->rigid_joint_count) ||
		    descriptor->property_count > 16384 || descriptor->morph_count > 4096 ||
		    descriptor->rigid_body_count > 8192 || descriptor->rigid_joint_count > 8192) {
			throw std::invalid_argument{"Invalid animation deformation arrays"};
		}
		std::vector<std::vector<fyuu_engine::AnimationScalarKey>> property_keys(
		    descriptor->property_count
		);
		std::vector<fyuu_engine::AnimationPropertyTrack> properties(descriptor->property_count);
		for (size_t track = 0; track < descriptor->property_count; ++track) {
			auto const& source = descriptor->properties[track];
			if ((!source.keys && source.count) || source.count > 1'000'000) {
				throw std::invalid_argument{"Invalid animation property keys"};
			}
			for (size_t key = 0; key < source.count; ++key) {
				property_keys[track].push_back({source.keys[key].time, source.keys[key].value});
			}
			properties[track] = {
			    static_cast<fyuu_engine::AnimationProperty>(source.property),
			    source.target,
			    property_keys[track]
			};
		}
		std::vector<fyuu_engine::AnimationMorph> morphs(descriptor->morph_count);
		for (size_t morph = 0; morph < descriptor->morph_count; ++morph) {
			auto const& source = descriptor->morphs[morph];
			auto& value = morphs[morph];
			if ((!source.name.str && source.name.len) || (!source.bones && source.bone_count) ||
			    (!source.groups && source.group_count) || source.bone_count > 1'000'000 ||
			    source.group_count > 4096) {
				throw std::invalid_argument{"Invalid morph storage"};
			}
			if (source.name.len) {
				value.name.assign(source.name.str, source.name.len);
			}
			value.type = static_cast<fyuu_engine::AnimationMorphType>(source.type);
			for (size_t index = 0; index < source.bone_count; ++index) {
				auto const& bone = source.bones[index];
				value.bones.push_back(
				    {bone.joint,
					 {bone.position[0], bone.position[1], bone.position[2]},
					 {bone.rotation[0], bone.rotation[1], bone.rotation[2], bone.rotation[3]}}
				);
			}
			for (size_t index = 0; index < source.group_count; ++index) {
				value.groups.push_back({source.groups[index].morph, source.groups[index].weight});
			}
		}
		std::vector<fyuu_engine::AnimationRigidBody> bodies(descriptor->rigid_body_count);
		for (size_t index = 0; index < bodies.size(); ++index) {
			auto const& source = descriptor->rigid_bodies[index];
			auto& body = bodies[index];
			body.joint = source.joint;
			body.group = source.group;
			body.mask = source.mask;
			body.shape = static_cast<fyuu_engine::AnimationRigidShape>(source.shape);
			body.motion = static_cast<fyuu_engine::AnimationRigidMotion>(source.motion);
			body.size = {source.size[0], source.size[1], source.size[2]};
			body.bind = Transform(&source.bind);
			body.mass = source.mass;
			body.linear_damping = source.linear_damping;
			body.angular_damping = source.angular_damping;
			body.restitution = source.restitution;
			body.friction = source.friction;
		}
		std::vector<fyuu_engine::AnimationRigidJoint> joints(descriptor->rigid_joint_count);
		for (size_t index = 0; index < joints.size(); ++index) {
			auto const& source = descriptor->rigid_joints[index];
			auto& joint = joints[index];
			joint.first = source.first;
			joint.second = source.second;
			joint.frame = Transform(&source.frame);
			std::ranges::copy(source.translation_min, joint.translation_min.begin());
			std::ranges::copy(source.translation_max, joint.translation_max.begin());
			std::ranges::copy(source.rotation_min, joint.rotation_min.begin());
			std::ranges::copy(source.rotation_max, joint.rotation_max.begin());
			std::ranges::copy(source.linear_spring, joint.linear_spring.begin());
			std::ranges::copy(source.angular_spring, joint.angular_spring.begin());
		}
		fyuu_engine::AnimationClipDescriptor native{
		    descriptor->duration,
		    tracks,
		    parents,
		    inverse_bind,
		    rest,
		    constraints,
		    properties,
		    morphs,
		    bodies,
		    joints
		};
		if (descriptor->gravity) {
			std::ranges::copy(*descriptor->gravity, native.gravity.begin());
		}
		*output = new Fyuu_AnimationClip{fyuu_engine::AnimationClip{native}};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationClipDestroy(Fyuu_AnimationClip* clip, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_AnimationClip> owner{clip};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerCreate(
    Fyuu_AnimationClip const* clip,
    Fyuu_AnimationPlaybackOptions const* options,
    Fyuu_AnimationPlayer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!clip || !output) {
			throw std::invalid_argument{"Animation clip or player output is null"};
		}
		fyuu_engine::AnimationPlaybackOptions native;
		if (options) {
			native = {options->speed, options->loop, options->playing, options->physics};
		}
		*output = new Fyuu_AnimationPlayer{
		    ActiveRuntime().CreateAnimationPlayer(clip->value, native)
		};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerDestroy(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_AnimationPlayer> owner{player};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerPlay(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player) {
			throw std::invalid_argument{"Animation player is null"};
		}
		player->value.Play();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPlayerPause(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player) {
			throw std::invalid_argument{"Animation player is null"};
		}
		player->value.Pause();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSetSpeed(
    Fyuu_AnimationPlayer* player,
    float speed,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player) {
			throw std::invalid_argument{"Animation player is null"};
		}
		player->value.SetSpeed(speed);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSeek(
    Fyuu_AnimationPlayer* player,
    float seconds,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player) {
			throw std::invalid_argument{"Animation player is null"};
		}
		player->value.Seek(seconds);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetTime(
    Fyuu_AnimationPlayer const* player,
    float* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player || !output) {
			throw std::invalid_argument{"Animation player or time output is null"};
		}
		*output = player->value.GetTime();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerSetPoseOverride(
    Fyuu_AnimationPlayer* player,
    uint32_t joint,
    Fyuu_Transform const* transform,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player || !transform) {
			throw std::invalid_argument{"Animation player and override transform are required"};
		}
		player->value.SetPoseOverride(joint, ::Transform(transform));
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerClearPoseOverride(
    Fyuu_AnimationPlayer* player,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player) {
			throw std::invalid_argument{"Animation player is required"};
		}
		player->value.ClearPoseOverride();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetPose(
    Fyuu_AnimationPlayer const* player,
    Fyuu_AnimationPose** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player || !output) {
			throw std::invalid_argument{"Animation player or pose output is null"};
		}
		*output = new Fyuu_AnimationPose{player->value.GetPose()};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPlayerGetMorphWeight(
    Fyuu_AnimationPlayer const* player,
    uint32_t morph,
    float* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!player || !output) {
			throw std::invalid_argument{"Morph weight output is null"};
		}
		*output = player->value.GetMorphWeight(morph);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseGetCount(
    Fyuu_AnimationPose const* pose,
    size_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!pose || !output) {
			throw std::invalid_argument{"Animation pose or count output is null"};
		}
		*output = pose->value.size();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseCopyJoints(
    Fyuu_AnimationPose const* pose,
    Fyuu_Transform* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!pose || (!output && count) || count != pose->value.size()) {
			throw std::invalid_argument{"Pose output count must match its joint count"};
		}
		for (size_t joint = 0; joint < count; ++joint) {
			output[joint] = ::Transform(pose->value[joint]);
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationPoseGetJoint(
    Fyuu_AnimationPose const* pose,
    size_t index,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!pose || !output) {
			throw std::invalid_argument{"Animation pose or transform output is null"};
		}
		*output = Transform(pose->value.at(index));
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationPoseDestroy(Fyuu_AnimationPose* pose, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_AnimationPose> owner{pose};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationBindingCreate(
    Fyuu_AnimationPlayer const* player,
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player || !skinning || !output) {
			throw std::invalid_argument{"Animation binding arguments are null"};
		}
		*output = new Fyuu_AnimationBinding{
		    fyuu_engine::AnimationBinding{player->value, skinning->value}
		};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_AnimationBindingDestroy(Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_AnimationBinding> owner{binding};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationBindingGetPlayer(
    Fyuu_AnimationBinding const* binding,
    Fyuu_AnimationPlayer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!binding || !output) {
			throw std::invalid_argument{"Binding or playback output is null"};
		}
		*output = new Fyuu_AnimationPlayer{binding->value.GetPlayer()};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_AnimationTransformBindingCreate(
    Fyuu_AnimationPlayer const* player,
    uint32_t track,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!player || !output) {
			throw std::invalid_argument{"Transform binding player or output is null"};
		}
		*output = new Fyuu_AnimationBinding{fyuu_engine::AnimationBinding{player->value, track}};
		return FYUU_RESULT_SUCCESS;
	});
}

LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetCounts(
    Fyuu_GeometrySkinning const* skinning,
    size_t* joints,
    size_t* vertices,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || !joints || !vertices) {
			throw std::invalid_argument{"Skinning/count output is null"};
		}
		*joints = skinning->value->joints.size();
		*vertices = skinning->value->influences.size();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetJoint(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_StringView* name,
    int32_t* parent,
    Fyuu_Transform* rest,
    float* inverse_bind,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || !name || !parent || !rest || !inverse_bind) {
			throw std::invalid_argument{"Joint output is null"};
		}
		auto const& joint = skinning->value->joints.at(index);
		*name = {joint.name.data(), joint.name.size()};
		*parent = joint.parent;
		for (size_t axis = 0; axis < 3; ++axis) {
			rest->position[axis] = joint.rest.position[axis];
			rest->scale[axis] = joint.rest.scale[axis];
		}
		for (size_t axis = 0; axis < 4; ++axis) {
			rest->rotation[axis] = joint.rest.rotation[axis];
		}
		for (size_t component = 0; component < 16; ++component) {
			inverse_bind[component] = joint.inverse_bind[component];
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetConstraint(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_AnimationJointConstraint* output,
    Fyuu_AnimationIKLink* links,
    size_t capacity,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || !output || (capacity != 0 && !links)) {
			throw std::invalid_argument{"Constraint output is null"};
		}
		auto const& value = skinning->value->joints.at(index).constraint;
		if (capacity != 0 && capacity != value.links.size()) {
			throw std::invalid_argument{"IK link capacity must match the constraint"};
		}
		*output = {
		    value.order,
		    value.append_parent,
		    value.append_ratio,
		    value.append_rotation,
		    value.append_translation,
		    value.append_local,
		    value.after_physics,
		    {value.fixed_axis[0], value.fixed_axis[1], value.fixed_axis[2]},
		    value.ik_target,
		    value.iterations,
		    value.angle_limit,
		    capacity != 0 ? links : nullptr,
		    value.links.size()
		};
		for (size_t link = 0; link < capacity; ++link) {
			auto const& source = value.links[link];
			links[link] = {
			    source.joint,
			    source.limited,
			    {source.minimum[0], source.minimum[1], source.minimum[2]},
			    {source.maximum[0], source.maximum[1], source.maximum[2]}
			};
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetDeformationCounts(
    Fyuu_GeometrySkinning const* skinning,
    size_t* morphs,
    size_t* vertices,
    size_t* bodies,
    size_t* joints,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || !morphs || !vertices || !bodies || !joints) {
			throw std::invalid_argument{"Deformation count output is null"};
		}
		*morphs = skinning->value->morphs.size();
		*vertices = skinning->value->morph_vertices.size();
		*bodies = skinning->value->rigid_bodies.size();
		*joints = skinning->value->rigid_joints.size();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningGetMorph(
    Fyuu_GeometrySkinning const* skinning,
    size_t index,
    Fyuu_AnimationMorph* output,
    Fyuu_AnimationMorphBone* bones,
    size_t bone_capacity,
    Fyuu_AnimationMorphGroup* groups,
    size_t group_capacity,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || !output || (bone_capacity && !bones) || (group_capacity && !groups)) {
			throw std::invalid_argument{"Morph output is null"};
		}
		auto const& morph = skinning->value->morphs.at(index);
		if ((bone_capacity && bone_capacity != morph.bones.size()) ||
		    (group_capacity && group_capacity != morph.groups.size())) {
			throw std::invalid_argument{"Morph capacities must match offsets"};
		}
		*output = {
		    {morph.name.data(), morph.name.size()},
		    static_cast<Fyuu_AnimationMorphType>(morph.type),
		    bone_capacity ? bones : nullptr,
		    morph.bones.size(),
		    group_capacity ? groups : nullptr,
		    morph.groups.size()
		};
		for (size_t bone = 0; bone < bone_capacity; ++bone) {
			auto const& value = morph.bones[bone];
			bones[bone] = {
			    value.joint,
			    {value.position[0], value.position[1], value.position[2]},
			    {value.rotation[0], value.rotation[1], value.rotation[2], value.rotation[3]}
			};
		}
		for (size_t group = 0; group < group_capacity; ++group) {
			groups[group] = {morph.groups[group].morph, morph.groups[group].weight};
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyMorphVertices(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationMorphVertex* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || (!output && count) || count != skinning->value->morph_vertices.size()) {
			throw std::invalid_argument{"Morph vertex output count must match"};
		}
		for (size_t index = 0; index < count; ++index) {
			auto const& value = skinning->value->morph_vertices[index];
			output[index] = {
			    value.morph,
			    value.vertex,
			    {value.position[0], value.position[1], value.position[2]},
			    {value.uv[0], value.uv[1]}
			};
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyRigidBodies(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationRigidBody* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || (!output && count) || count != skinning->value->rigid_bodies.size()) {
			throw std::invalid_argument{"Rigid body output count must match"};
		}
		for (size_t index = 0; index < count; ++index) {
			auto const& body = skinning->value->rigid_bodies[index];
			output[index] = {
			    body.joint,
			    body.group,
			    body.mask,
			    static_cast<uint32_t>(body.shape),
			    static_cast<uint32_t>(body.motion),
			    {body.size[0], body.size[1], body.size[2]},
			    Transform(body.bind),
			    body.mass,
			    body.linear_damping,
			    body.angular_damping,
			    body.restitution,
			    body.friction
			};
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyRigidJoints(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_AnimationRigidJoint* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || (!output && count) || count != skinning->value->rigid_joints.size()) {
			throw std::invalid_argument{"Rigid joint output count must match"};
		}
		for (size_t index = 0; index < count; ++index) {
			auto const& value = skinning->value->rigid_joints[index];
			auto& target = output[index];
			target.first = value.first;
			target.second = value.second;
			target.frame = Transform(value.frame);
			std::ranges::copy(value.translation_min, target.translation_min);
			std::ranges::copy(value.translation_max, target.translation_max);
			std::ranges::copy(value.rotation_min, target.rotation_min);
			std::ranges::copy(value.rotation_max, target.rotation_max);
			std::ranges::copy(value.linear_spring, target.linear_spring);
			std::ranges::copy(value.angular_spring, target.angular_spring);
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_GeometrySkinningCopyInfluences(
    Fyuu_GeometrySkinning const* skinning,
    Fyuu_SkinningInfluence* output,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!skinning || !output || count != skinning->value->influences.size()) {
			throw std::invalid_argument{"Skinning output must match vertex count"};
		}
		for (size_t vertex = 0; vertex < count; ++vertex) {
			for (size_t slot = 0; slot < 4; ++slot) {
				output[vertex].joints[slot] = skinning->value->influences[vertex].joints[slot];
				output[vertex].weights[slot] = skinning->value->influences[vertex].weights[slot];
			}
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_GeometrySkinningDestroy(Fyuu_GeometrySkinning* skinning, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_GeometrySkinning> owner{skinning};
		return FYUU_RESULT_SUCCESS;
	});
}
