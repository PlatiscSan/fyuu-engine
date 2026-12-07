module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>

#include <vector>

#include <cstdint>

#include <variant>

#include <span>
#endif
export module fyuu_engine:physics;
export import :world_types;
#if defined(__cpp_lib_modules)
import std;
#endif
export namespace fyuu_engine {
    class RigidBody;
    struct RigidBodyDescriptor;
}
namespace fyuu_engine {
    class WorldPhysics;
    struct RigidBodyData;
    /** @brief Validates a rigid-body descriptor, reserves world capacity and queues native creation as one operation. */
    RigidBody CreateRigidBody(WorldPhysics& simulation, RigidBodyDescriptor const& descriptor);
}
export namespace fyuu_engine {
    struct PhysicsSphere { float radius = 0.5f; }; ///< Sphere dimensions in metres.
    struct PhysicsBox { Vector3 half_extent{0.5f, 0.5f, 0.5f}; }; ///< Box half extents in metres.
    struct PhysicsCapsule { float radius = 0.5f; float half_height = 0.5f; }; ///< Capsule along local +Z; half height excludes the hemispheres.
    /** @brief Static triangle collider in body-local coordinates; counter-clockwise winding faces outward. */
    struct PhysicsMesh {
        std::vector<Vector3> positions;
        std::vector<std::uint32_t> indices; ///< Three indices per triangle; copied during body creation.
    };
    enum class PhysicsMotion { Static, Kinematic, Dynamic };
    /** @brief Initial rigid-body shape, world pose and material. Scale is baked into the supplied shape dimensions. */
    struct RigidBodyDescriptor {
        std::variant<PhysicsSphere, PhysicsBox, PhysicsCapsule, PhysicsMesh> shape;
        PhysicsMotion motion = PhysicsMotion::Dynamic;
        Vector3 position{};
        Quaternion rotation{0, 0, 0, 1};
        Vector3 linear_velocity{};
        float friction = 0.2f;
        float restitution = 0;
        float mass = 1;
        float gravity_factor = 1;
        bool lock_rotation = false;
    };
    /** @brief Shared rigid-body identity. The fixed-step thread creates, updates and removes native bodies.
     * @note Separate bodies may be accessed concurrently. Serialize mutations of the same body and finish accesses before moving it.
     * Reads return the latest completed step; setters become visible on a later step. World destruction or Runtime shutdown invalidates it.
     */
    class RigidBody {
        std::shared_ptr<RigidBodyData> m_data;
        /** @brief Grants only the validated body factory permission to publish admitted body ownership.
         * @note Ordinary body controls cannot reserve collision-world capacity or enqueue native creation while preserving rollback.
         */
        friend RigidBody CreateRigidBody(WorldPhysics& simulation, RigidBodyDescriptor const& descriptor);
        explicit RigidBody(std::shared_ptr<RigidBodyData>&& data) noexcept;
    public:
        RigidBody() noexcept;
        RigidBody(RigidBody const&);
        RigidBody& operator=(RigidBody const&);
        RigidBody(RigidBody&&) noexcept;
        RigidBody& operator=(RigidBody&&) noexcept;
        ~RigidBody();
        /** @brief Reports whether this handle holds a body binding. Body operations validate its World generation. */
        explicit operator bool() const noexcept;
        Transform GetTransform() const;
        Vector3 GetLinearVelocity() const;
        void SetTransform(Transform const& transform);
        void SetPosition(std::span<float const, 3> position);
        void SetRotation(std::span<float const, 4> rotation);
        void SetLinearVelocity(std::span<float const, 3> velocity);
    };
}
