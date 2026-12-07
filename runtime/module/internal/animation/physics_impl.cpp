module;
#include <memory>
#include <stdexcept>

#include <vector>

#include <algorithm>

#include <cmath>

#include <cstdint>

#include <span>
#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>
module fyuu_engine;
import :animation_physics;
import :animation;

namespace {
    JPH::Vec3 Vector(fyuu_engine::Vector3 const& v) { return {v[0], v[1], v[2]}; }
    JPH::Mat44 Matrix(fyuu_engine::Transform const& t) {
        return JPH::Mat44::sRotationTranslation({t.rotation[0], t.rotation[1], t.rotation[2], t.rotation[3]}, Vector(t.position));
    }
}
namespace fyuu_engine {
    /** @brief Owns an isolated rig collision world on the shared update thread; no public object address escapes. */
    class AnimationPhysics::Native {
        /** @brief Owner-local callback types keep their inline storage reachable across internal module imports. */
        class BroadPhase final : public JPH::BroadPhaseLayerInterface {
        public:
            JPH::uint GetNumBroadPhaseLayers() const override { return 1; }
            JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer) const override { return JPH::BroadPhaseLayer{0}; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
            char const* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "Rig"; }
#endif
        };
        class BroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
        public:
            bool ShouldCollide(JPH::ObjectLayer, JPH::BroadPhaseLayer) const override { return true; }
        };
        class PairFilter final : public JPH::ObjectLayerPairFilter {
        public:
            bool ShouldCollide(JPH::ObjectLayer, JPH::ObjectLayer) const override { return true; }
        };
        BroadPhase m_broad;
        BroadFilter m_broad_filter;
        PairFilter m_pair_filter;
        JPH::PhysicsSystem m_system;
        JPH::TempAllocatorMalloc m_allocator;
        JPH::JobSystemSingleThreaded m_jobs{JPH::cMaxPhysicsJobs};
        std::span<AnimationRigidBody const> m_descriptors; ///< Borrowed from the immutable clip, which outlives this member.
        JPH::Ref<JPH::GroupFilterTable> m_filter;
        std::vector<JPH::Mat44> m_globals, m_offsets;
        std::vector<JPH::BodyID> m_bodies;
        std::vector<JPH::Ref<JPH::SixDOFConstraint>> m_constraints;
        std::vector<std::int32_t> m_drivers;

        void Globals(std::span<Transform const> pose, std::span<std::int32_t const> parents) {
            for (std::size_t joint = 0; joint < pose.size(); ++joint) {
                auto local = Matrix(pose[joint]); m_globals[joint] = parents[joint] < 0 ? local : m_globals[parents[joint]] * local;
            }
        }
    public:
        Native(std::span<AnimationRigidBody const> bodies, std::span<AnimationRigidJoint const> joints,
            std::span<Transform const> rest, std::span<std::int32_t const> parents, Vector3 const& gravity) :
            m_descriptors{bodies}, m_filter{new JPH::GroupFilterTable(static_cast<JPH::uint>(bodies.size()))}, m_globals(rest.size()),
            m_offsets{[&]() {
                Globals(rest, parents);
                std::vector<JPH::Mat44> offsets; offsets.reserve(bodies.size());
                for (auto const& body : bodies) { offsets.push_back(body.joint < 0 ? Matrix(body.bind) : m_globals[body.joint].InversedRotationTranslation() * Matrix(body.bind)); }
                return offsets;
            }()},
            m_bodies{[&]() {
                auto count = static_cast<JPH::uint>(bodies.size());
                m_system.Init(std::max(64u, count), 0, std::max(1024u, count * 32), std::max(1024u, count * 16), m_broad, m_broad_filter, m_pair_filter);
                m_system.SetGravity(Vector(gravity));
                for (JPH::uint a = 0; a < count; ++a) {
                    for (JPH::uint b = a + 1; b < count; ++b) {
                        if ((bodies[a].mask & (1u << bodies[b].group)) == 0 || (bodies[b].mask & (1u << bodies[a].group)) == 0) { m_filter->DisableCollision(a, b); }
                    }
                }
                std::vector<JPH::BodyID> ids; ids.reserve(count); auto& interface = m_system.GetBodyInterfaceNoLock();
                for (auto const& body : bodies) {
                    JPH::ShapeRefC shape;
                    switch (body.shape) {
                        case AnimationRigidShape::Sphere: shape = new JPH::SphereShape(body.size[0]); break;
                        case AnimationRigidShape::Box: shape = new JPH::BoxShape(Vector(body.size), std::min({.05f, body.size[0] * .1f, body.size[1] * .1f, body.size[2] * .1f})); break;
                        case AnimationRigidShape::Capsule: shape = new JPH::CapsuleShape(body.size[1] * .5f, body.size[0]); break;
                    }
                    auto motion = body.motion == AnimationRigidMotion::FollowBone ? (body.joint < 0 ? JPH::EMotionType::Static : JPH::EMotionType::Kinematic) : body.mass == 0 ? JPH::EMotionType::Static : JPH::EMotionType::Dynamic;
                    JPH::BodyCreationSettings settings{shape, JPH::RVec3{body.bind.position[0], body.bind.position[1], body.bind.position[2]},
                        {body.bind.rotation[0], body.bind.rotation[1], body.bind.rotation[2], body.bind.rotation[3]}, motion, 0};
                    settings.mLinearDamping = body.linear_damping; settings.mAngularDamping = body.angular_damping;
                    settings.mRestitution = body.restitution; settings.mFriction = body.friction;
                    settings.mCollisionGroup = JPH::CollisionGroup{m_filter, 0, static_cast<JPH::uint>(ids.size())};
                    if (motion == JPH::EMotionType::Dynamic) { settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia; settings.mMassPropertiesOverride.mMass = body.mass; }
                    auto id = interface.CreateAndAddBody(settings, JPH::EActivation::Activate);
                    if (id.IsInvalid()) { throw std::runtime_error{"Jolt could not create a rig body"}; }
                    ids.push_back(id);
                }
                return ids;
            }()},
            m_constraints{[&]() {
                std::vector<JPH::Ref<JPH::SixDOFConstraint>> constraints; constraints.reserve(joints.size());
                for (auto const& joint : joints) {
                    JPH::SixDOFConstraintSettings settings; auto frame = Matrix(joint.frame);
                    settings.mPosition1 = settings.mPosition2 = JPH::RVec3{frame.GetTranslation()};
                    settings.mAxisX1 = settings.mAxisX2 = frame.GetAxisX(); settings.mAxisY1 = settings.mAxisY2 = frame.GetAxisY();
                    settings.mSwingType = JPH::ESwingType::Pyramid;
                    for (unsigned axis = 0; axis < 3; ++axis) {
                        auto linear_axis = static_cast<JPH::SixDOFConstraintSettings::EAxis>(axis); auto angular_axis = static_cast<JPH::SixDOFConstraintSettings::EAxis>(axis + 3);
                        if (joint.translation_min[axis] > joint.translation_max[axis]) { settings.MakeFreeAxis(linear_axis); }
                        else { settings.SetLimitedAxis(linear_axis, joint.translation_min[axis], joint.translation_max[axis]); }
                        if (joint.rotation_min[axis] > joint.rotation_max[axis]) { settings.MakeFreeAxis(angular_axis); }
                        else { settings.SetLimitedAxis(angular_axis, joint.rotation_min[axis], joint.rotation_max[axis]); }
                        settings.mMotorSettings[axis].mSpringSettings = {JPH::ESpringMode::StiffnessAndDamping, joint.linear_spring[axis], 0};
                        settings.mMotorSettings[axis + 3].mSpringSettings = {JPH::ESpringMode::StiffnessAndDamping, joint.angular_spring[axis], 0};
                    }
                    auto const& lock = m_system.GetBodyLockInterfaceNoLock();
                    auto* first = lock.TryGetBody(m_bodies[joint.first]); auto* second = lock.TryGetBody(m_bodies[joint.second]);
                    JPH::Ref<JPH::SixDOFConstraint> constraint = new JPH::SixDOFConstraint(*first, *second, settings);
                    for (unsigned axis = 0; axis < 6; ++axis) {
                        auto stiffness = axis < 3 ? joint.linear_spring[axis] : joint.angular_spring[axis - 3];
                        if (stiffness > 0) { constraint->SetMotorState(static_cast<JPH::SixDOFConstraintSettings::EAxis>(axis), JPH::EMotorState::Position); }
                    }
                    m_system.AddConstraint(constraint); constraints.push_back(std::move(constraint));
                }
                return constraints;
            }()},
            m_drivers{[&]() {
                std::vector<std::int32_t> drivers(rest.size(), -1);
                for (std::size_t body = 0; body < bodies.size(); ++body) { if (bodies[body].joint >= 0 && bodies[body].motion != AnimationRigidMotion::FollowBone) { drivers[bodies[body].joint] = static_cast<std::int32_t>(body); } }
                return drivers;
            }()} {}
        ~Native() { Stop(); }
        /** @brief Retires model bodies before Runtime unregisters Jolt types; repeated retirement is harmless. */
        void Stop() noexcept {
            for (auto const& constraint : m_constraints) { m_system.RemoveConstraint(constraint); }
            m_constraints.clear(); auto& interface = m_system.GetBodyInterfaceNoLock();
            for (auto body : m_bodies) { interface.RemoveBody(body); interface.DestroyBody(body); }
            m_bodies.clear();
        }
        /** @brief Synchronizes kinematic anchors, advances Jolt, and writes dynamic bone locals in hierarchy order. */
        void Update(std::span<Transform> pose, std::span<std::int32_t const> parents, float seconds, bool reset) {
            Globals(pose, parents); auto& interface = m_system.GetBodyInterfaceNoLock();
            for (std::size_t body = 0; body < m_bodies.size(); ++body) {
                auto const& source = m_descriptors[body]; auto target = source.joint < 0 ? Matrix(source.bind) : m_globals[source.joint] * m_offsets[body];
                JPH::RVec3 position{target.GetTranslation()}; auto rotation = target.GetQuaternion();
                if (reset) {
                    interface.SetPositionAndRotation(m_bodies[body], position, rotation, JPH::EActivation::Activate);
                    if (source.motion != AnimationRigidMotion::FollowBone && source.mass > 0) { interface.SetLinearAndAngularVelocity(m_bodies[body], JPH::Vec3::sZero(), JPH::Vec3::sZero()); }
                } else if (source.motion == AnimationRigidMotion::FollowBone && source.joint >= 0) { interface.MoveKinematic(m_bodies[body], position, rotation, seconds); }
                else if (source.motion == AnimationRigidMotion::RotationOnly && source.mass > 0) { interface.SetPosition(m_bodies[body], position, JPH::EActivation::Activate); interface.SetLinearVelocity(m_bodies[body], JPH::Vec3::sZero()); }
            }
            if (reset) { for (auto const& constraint : m_constraints) { constraint->ResetWarmStart(); } return; }
            if (seconds <= 0) { return; }
            auto error = m_system.Update(seconds, std::clamp(static_cast<int>(std::ceil(seconds * 120)), 1, 8), &m_allocator, &m_jobs);
            if (error != JPH::EPhysicsUpdateError::None) { throw std::runtime_error{"Jolt rig simulation capacity was exceeded"}; }
            for (std::size_t joint = 0; joint < pose.size(); ++joint) {
                auto const body = m_drivers[joint]; auto& local = pose[joint]; auto const parent = parents[joint];
                if (body >= 0) {
                    JPH::RVec3 position; JPH::Quat rotation; interface.GetPositionAndRotation(m_bodies[body], position, rotation);
                    auto global = JPH::Mat44::sRotationTranslation(rotation, {static_cast<float>(position.GetX()), static_cast<float>(position.GetY()), static_cast<float>(position.GetZ())}) * m_offsets[body].InversedRotationTranslation();
                    auto relative = parent < 0 ? global : m_globals[parent].InversedRotationTranslation() * global;
                    auto q = relative.GetQuaternion().Normalized(); local.rotation = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
                    if (m_descriptors[body].motion == AnimationRigidMotion::Dynamic) { auto p = relative.GetTranslation(); local.position = {p.GetX(), p.GetY(), p.GetZ()}; }
                }
                auto matrix = Matrix(local); m_globals[joint] = parent < 0 ? matrix : m_globals[parent] * matrix;
            }
        }
    };
    AnimationPhysics::AnimationPhysics(std::span<AnimationRigidBody const> bodies, std::span<AnimationRigidJoint const> joints,
        std::span<Transform const> rest, std::span<std::int32_t const> parents, Vector3 const& gravity) :
        m_native{std::make_unique<Native>(bodies, joints, rest, parents, gravity)} {}
    AnimationPhysics::~AnimationPhysics() = default;
    void AnimationPhysics::Stop() noexcept { m_native->Stop(); }
    void AnimationPhysics::Update(std::span<Transform> pose, std::span<std::int32_t const> parents, float seconds, bool reset) { m_native->Update(pose, parents, seconds, reset); }

}
