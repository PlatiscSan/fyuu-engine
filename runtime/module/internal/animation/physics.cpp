module;
#include <memory>

#include <cstdint>

#include <span>
module fyuu_engine:animation_physics;
import :animation;

namespace fyuu_engine {
    /** @brief Owns native Jolt resources behind the actual MSVC C1116 std-IFC boundary.
     * @note Jolt's complete types cannot cross that IFC. One native allocation per enabled rig is required to keep them private without internal headers.
     */
    class AnimationPhysics {
        class Native;
        std::unique_ptr<Native> m_native;
    public:
        AnimationPhysics(std::span<AnimationRigidBody const> bodies, std::span<AnimationRigidJoint const> joints,
            std::span<Transform const> rest, std::span<std::int32_t const> parents, Vector3 const& gravity);
        ~AnimationPhysics();
        void Stop() noexcept;
        void Update(std::span<Transform> pose, std::span<std::int32_t const> parents, float seconds, bool reset);
    };
}
