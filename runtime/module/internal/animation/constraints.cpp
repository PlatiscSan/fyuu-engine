module;
#include <algorithm>

#include <cmath>

#include <cstdint>

#include <span>
#include <ozz/base/maths/quaternion.h>
module fyuu_engine:animation_constraints;
import :animation;

namespace {
    /** @brief Converts engine XYZW storage to the existing ozz scalar quaternion implementation. */
    ozz::math::Quaternion Rotation(fyuu_engine::Quaternion const& value) { return {value[0], value[1], value[2], value[3]}; }
    fyuu_engine::Quaternion Rotation(ozz::math::Quaternion const& value) { return {value.x, value.y, value.z, value.w}; }
    ozz::math::Float3 Vector(fyuu_engine::Vector3 const& value) { return {value[0], value[1], value[2]}; }
    /** @brief Scales the shortest quaternion angle without discarding small append rotations. */
    ozz::math::Quaternion Weighted(ozz::math::Quaternion q, float ratio) {
        q = ozz::math::Normalize(q);
        if (q.w < 0) { q = -q; }
        auto const length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
        if (length < 1e-10f) { return ozz::math::Quaternion::identity(); }
        auto const angle = std::atan2(length, q.w) * ratio;
        auto const scale = std::sin(angle) / length;
        return {q.x * scale, q.y * scale, q.z * scale, std::cos(angle)};
    }
    /** @brief Builds parent-before-child globals into preallocated worker scratch. */
    void Globals(std::span<fyuu_engine::Transform const> pose, std::span<std::int32_t const> parents, std::span<fyuu_engine::Transform> globals, std::span<std::uint32_t const> traversal) {
        for (auto joint : traversal) {
            globals[joint] = pose[joint];
            if (parents[joint] < 0) { continue; }
            auto const& parent = globals[parents[joint]]; auto& value = globals[joint];
            auto const translated = ozz::math::TransformVector(Rotation(parent.rotation), Vector({value.position[0] * parent.scale[0], value.position[1] * parent.scale[1], value.position[2] * parent.scale[2]}));
            value.position = {parent.position[0] + translated.x, parent.position[1] + translated.y, parent.position[2] + translated.z};
            value.rotation = Rotation(ozz::math::Normalize(Rotation(parent.rotation) * Rotation(value.rotation)));
            for (std::size_t axis = 0; axis < 3; ++axis) { value.scale[axis] *= parent.scale[axis]; }
        }
    }
    /** @brief Enforces XYZ Euler link limits; this order differs from ozz's yaw/pitch/roll helper. */
    ozz::math::Quaternion Limit(ozz::math::Quaternion const& q, fyuu_engine::AnimationIKLink const& link) {
        float angles[] = {
            std::atan2(2 * (q.w * q.x + q.y * q.z), 1 - 2 * (q.x * q.x + q.y * q.y)),
            std::asin(std::clamp(2 * (q.w * q.y - q.z * q.x), -1.f, 1.f)),
            std::atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z))};
        for (std::size_t axis = 0; axis < 3; ++axis) { angles[axis] = std::clamp(angles[axis], link.minimum[axis], link.maximum[axis]); }
        return ozz::math::Quaternion::FromAxisAngle({0, 0, 1}, angles[2]) *
            ozz::math::Quaternion::FromAxisAngle({0, 1, 0}, angles[1]) * ozz::math::Quaternion::FromAxisAngle({1, 0, 0}, angles[0]);
    }
}
namespace fyuu_engine {
    /** @brief Applies resolved bone morphs to the sampled local pose before append deformation and IK. */
    void ApplyAnimationMorphs(std::span<Transform> pose, std::span<AnimationMorph const> morphs, std::span<float const> weights) {
        for (std::size_t morph = 0; morph < morphs.size(); ++morph) {
            auto const weight = weights[morph];
            if (weight == 0) { continue; }
            for (auto const& bone : morphs[morph].bones) {
                auto& value = pose[bone.joint];
                for (std::size_t axis = 0; axis < 3; ++axis) { value.position[axis] += bone.position[axis] * weight; }
                value.rotation = Rotation(ozz::math::Normalize(Rotation(value.rotation) * Weighted(Rotation(bone.rotation), weight)));
            }
        }
    }
    /** @brief Evaluates append deformation and limited CCD in model-defined order without per-step allocation. */
    void SolveAnimationConstraints(std::span<Transform> pose, std::span<Transform const> rest,
        std::span<std::int32_t const> parents, std::span<AnimationJointConstraint const> constraints,
        std::span<std::uint32_t const> order, std::span<Transform> globals, std::span<std::uint32_t const> traversal,
        std::span<std::uint32_t const> begin, std::span<std::uint32_t const> end, std::span<Transform const> base, std::span<Transform> append, std::span<unsigned char const> ik_enabled, bool after_physics) {
        if (!after_physics) { std::ranges::fill(append, Transform{}); }
        Globals(pose, parents, globals, traversal);
        auto Refresh = [&](std::uint32_t root) { Globals(pose, parents, globals, traversal.subspan(begin[root], end[root] - begin[root])); };
        for (auto joint : order) {
            auto const& constraint = constraints[joint]; auto& local = pose[joint];
            if (constraint.after_physics != after_physics) { continue; }
            if (constraint.append_parent >= 0) {
                auto const source = static_cast<std::size_t>(constraint.append_parent);
                if (constraint.append_rotation) {
                    auto const animated = ozz::math::Conjugate(Rotation(rest[source].rotation)) * Rotation(base[source].rotation);
                    auto delta = !constraint.append_local && constraints[source].append_parent >= 0 ? Rotation(append[source].rotation) : animated;
                    /** @brief IK contributes independently from the source's animated and appended rotation. */
                    auto const before_ik = Rotation(base[source].rotation) * Rotation(append[source].rotation);
                    auto const ik = Rotation(pose[source].rotation) * ozz::math::Conjugate(before_ik);
                    delta = ik * delta;
                    auto const contribution = Weighted(delta, constraint.append_ratio);
                    append[joint].rotation = Rotation(contribution);
                    local.rotation = Rotation(ozz::math::Normalize(Rotation(local.rotation) * contribution));
                }
                if (constraint.append_translation) {
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        auto const delta = !constraint.append_local && constraints[source].append_parent >= 0 ? append[source].position[axis] : base[source].position[axis] - rest[source].position[axis];
                        append[joint].position[axis] = delta * constraint.append_ratio; local.position[axis] += append[joint].position[axis];
                    }
                }
            }
            auto const fixed = Vector(constraint.fixed_axis);
            if (ozz::math::LengthSqr(fixed) > 1e-10f) {
                auto const axis = ozz::math::Normalize(fixed); auto q = Rotation(local.rotation);
                auto const projected = ozz::math::Dot(ozz::math::Float3{q.x, q.y, q.z}, axis);
                q = ozz::math::NormalizeSafe({axis.x * projected, axis.y * projected, axis.z * projected, q.w}, ozz::math::Quaternion::identity());
                local.rotation = Rotation(q);
            }
            Refresh(joint);
            if (constraint.ik_target < 0 || !ik_enabled[joint]) { continue; }
            auto const target = Vector(globals[joint].position);
            auto const effector = static_cast<std::size_t>(constraint.ik_target);
            unsigned stalled = 0;
            for (std::uint32_t iteration = 0; iteration < constraint.iterations; ++iteration) {
                auto const previous_error = ozz::math::LengthSqr(Vector(globals[effector].position) - target);
                if (previous_error < 1e-8f) { break; }
                for (auto const& link : constraint.links) {
                    auto const& global = globals[link.joint]; auto const inverse = ozz::math::Conjugate(Rotation(global.rotation));
                    auto from = ozz::math::TransformVector(inverse, Vector(globals[effector].position) - Vector(global.position));
                    auto to = ozz::math::TransformVector(inverse, target - Vector(global.position));
                    if (ozz::math::LengthSqr(from) < 1e-12f || ozz::math::LengthSqr(to) < 1e-12f) { continue; }
                    from = ozz::math::Normalize(from); to = ozz::math::Normalize(to);
                    auto const cosine = std::clamp(ozz::math::Dot(from, to), -1.f, 1.f);
                    auto const angle = std::min(std::acos(cosine), constraint.angle_limit);
                    if (angle < 1e-6f) { continue; }
                    auto axis = ozz::math::Cross(from, to);
                    if (ozz::math::LengthSqr(axis) < 1e-12f) { axis = ozz::math::Cross(from, std::abs(from.x) < .9f ? ozz::math::Float3{1, 0, 0} : ozz::math::Float3{0, 1, 0}); }
                    auto rotation = Rotation(pose[link.joint].rotation) * ozz::math::Quaternion::FromAxisAngle(ozz::math::Normalize(axis), angle);
                    if (link.limited) { rotation = Limit(rotation, link); }
                    pose[link.joint].rotation = Rotation(ozz::math::Normalize(rotation));
                    Refresh(link.joint);
                }
                auto const next_error = ozz::math::LengthSqr(Vector(globals[effector].position) - target);
                stalled = next_error >= previous_error - 1e-9f ? stalled + 1 : 0;
                if (stalled >= 4) { break; }
            }
        }
    }
}
