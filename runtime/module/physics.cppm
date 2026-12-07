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
    /**
     * \~english
     * @brief Validates a rigid-body descriptor, reserves world capacity and queues native creation as one operation.
     * \~chinese
     * @brief 在一次操作中校验刚体描述符、预留场景容量并将原生刚体创建加入队列。
     * \~
     */
    RigidBody CreateRigidBody(WorldPhysics& simulation, RigidBodyDescriptor const& descriptor);
}
export namespace fyuu_engine {
    struct PhysicsSphere { float radius = 0.5f; }; /**<
     * \~english
     * Sphere dimensions in metres.
     * \~chinese
     * 球体尺寸，单位为米。
     * \~
     */
    struct PhysicsBox { Vector3 half_extent{0.5f, 0.5f, 0.5f}; }; /**<
     * \~english
     * Box half extents in metres.
     * \~chinese
     * 盒体各轴半长，单位为米。
     * \~
     */
    struct PhysicsCapsule { float radius = 0.5f; float half_height = 0.5f; }; /**<
     * \~english
     * Capsule along local +Z; half height excludes the hemispheres.
     * \~chinese
     * 沿局部 +Z 轴的胶囊体，半高不含两端的半球。
     * \~
     */
    /**
     * \~english
     * @brief Static triangle collider in body-local coordinates; counter-clockwise winding faces outward.
     * \~chinese
     * @brief 使用刚体局部坐标的静态三角形碰撞体，逆时针绕序的一面朝外。
     * \~
     */
    struct PhysicsMesh {
        std::vector<Vector3> positions;
        std::vector<std::uint32_t> indices; /**<
         * \~english
         * Three indices per triangle; copied during body creation.
         * \~chinese
         * 每个三角形三个索引，在创建刚体时复制。
         * \~
         */
    };
    enum class PhysicsMotion { Static, Kinematic, Dynamic };
    /**
     * \~english
     * @brief Initial rigid-body shape, world pose and material. Scale is baked into the supplied shape dimensions.
     * \~chinese
     * @brief 刚体的初始形状、世界位姿和材质。缩放已计入所提供的形状尺寸。
     * \~
     */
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
    /**
     * \~english
     * @brief Shared rigid-body identity. The fixed-step thread creates, updates and removes native bodies.
     * @note Separate bodies may be accessed concurrently. Serialize mutations of the same body and finish accesses before moving it.
     * Reads return the latest completed step; setters become visible on a later step. World destruction or Runtime shutdown invalidates it.
     * \~chinese
     * @brief 共享的刚体标识。固定步长线程创建、更新和移除原生刚体。
     * @note 可并发访问不同刚体。对同一刚体的修改须串行，并在移动前结束访问。读取返回最近完成的仿真步，写入在后续步中生效。销毁 World 或关闭 Runtime 会使句柄失效。
     * \~
     */
    class RigidBody {
        std::shared_ptr<RigidBodyData> m_data;
        /**
         * \~english
         * @brief Grants only the validated body factory permission to publish admitted body ownership.
         * @note Ordinary body controls cannot reserve collision-world capacity or enqueue native creation while preserving rollback.
         * \~chinese
         * @brief 仅授权通过校验的刚体工厂发布已接纳刚体的所有权。
         * @note 普通刚体控制无法在保留回滚能力的前提下同时预留碰撞场景容量并排队创建原生刚体。
         * \~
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
        /**
         * \~english
         * @brief Reports whether this handle holds a body binding. Body operations validate its World generation.
         * \~chinese
         * @brief 返回此句柄是否持有刚体绑定。刚体操作会校验其 World 代次。
         * \~
         */
        explicit operator bool() const noexcept;
        Transform GetTransform() const;
        Vector3 GetLinearVelocity() const;
        void SetTransform(Transform const& transform);
        void SetPosition(std::span<float const, 3> position);
        void SetRotation(std::span<float const, 4> rotation);
        void SetLinearVelocity(std::span<float const, 3> velocity);
    };
}
