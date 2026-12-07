module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <optional>

#include <span>
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
module fyuu_engine:physics_runtime;
import :physics;
import :configuration;
import :updates;
#if defined(__cpp_lib_modules)
import std;
#endif
namespace fyuu_engine {
    /** @brief Collision simulation owned by the World's EnTT registry context. */
    class WorldPhysics {
        class Data;
        std::shared_ptr<Data> m_data;
		/** @brief Takes ownership of simulation data prepared by Create. */
		WorldPhysics(std::shared_ptr<Data>&& data) noexcept;
        /** @brief Lets only body creation reserve and roll back capacity while retaining the native world's lifetime.
         * @note Public world controls cannot atomically pair admission with a queued body and its borrowed generation counters.
         */
        friend RigidBody CreateRigidBody(WorldPhysics& simulation, RigidBodyDescriptor const& descriptor);
    public:
		/** @brief Validates, registers and returns a prepared collision world. */
		static WorldPhysics Create(UpdateWorker& updates, std::span<float const, 3> gravity);
        WorldPhysics(WorldPhysics const&) = delete;
        WorldPhysics& operator=(WorldPhysics const&) = delete;
        WorldPhysics(WorldPhysics&&) noexcept;
        WorldPhysics& operator=(WorldPhysics&&) noexcept;
        ~WorldPhysics();
        void Clear() noexcept;
        void SetGravity(std::span<float const, 3> gravity);
    };
    /** @brief Owns the Jolt factory of one Runtime instance. */
    class PhysicsDomain {
    private:
        std::optional<JPH::Factory> m_factory;

    public:
        /** @brief Acquires the Jolt factory and registers native physics types when Physics is selected. */
        explicit PhysicsDomain(Subsystem enabled);
        PhysicsDomain(PhysicsDomain const&) = delete;
        PhysicsDomain& operator=(PhysicsDomain const&) = delete;
        /** @brief Releases native type registration after every admitted world has stopped. */
        ~PhysicsDomain();
    };
}
