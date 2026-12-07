#pragma once
#include "fyuu_world.h"
#if defined(__cplusplus)
extern "C" {
#endif
typedef struct Fyuu_RigidBody Fyuu_RigidBody;
/** @brief Creates a body in the supplied World, copying settings and a unit-scale pose; null transform selects identity. Native creation runs on the update thread. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldCreateRigidBody(
    Fyuu_World* world,
    Fyuu_RigidBodyDescriptor const* descriptor,
    Fyuu_Transform const* transform,
    Fyuu_RigidBody** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Releases one body owner; native removal occurs on the update thread. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_RigidBodyDestroy(Fyuu_RigidBody* body, Fyuu_ErrorBuffer* error) NOEXCEPT;
/** @brief Returns the most recently completed body transform. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodyGetTransform(
    Fyuu_RigidBody const* body,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Requests a unit-scale world-space transform for the next physics step. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodySetTransform(
    Fyuu_RigidBody* body,
    Fyuu_Transform const* transform,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Returns three components of the most recently completed linear velocity. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodyGetLinearVelocity(
    Fyuu_RigidBody const* body,
    float (*output)[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Requests linear velocity for a nonstatic body on the next physics step. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodySetLinearVelocity(
    Fyuu_RigidBody* body,
    float const (*velocity)[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Creates and selects a rigid body in the placement's World; initial pose comes from the placement. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryCreateRigidBody(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_RigidBodyDescriptor const* descriptor,
    Fyuu_RigidBody** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryCreateRigidBody(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_RigidBodyDescriptor const* descriptor,
    Fyuu_RigidBody** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/** @brief Keeps the completed pose and releases the placement's body binding. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryClearRigidBody(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearRigidBody(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
#if defined(__cplusplus)
} // extern "C"
#endif
