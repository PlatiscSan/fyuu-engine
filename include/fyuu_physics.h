#pragma once
#include "fyuu_world.h"
#if defined(__cplusplus)
extern "C" {
#endif
typedef struct Fyuu_RigidBody Fyuu_RigidBody;
/**
 * \~english
 * @brief Creates a body in the supplied World, copying settings and a unit-scale pose; null transform selects identity. Native creation runs on the update thread.
 * \~chinese
 * @brief 在所给 World 中创建刚体，并复制配置及单位缩放的位姿。空 transform 使用恒等变换。在更新线程上创建原生刚体。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldCreateRigidBody(
    Fyuu_World* world,
    Fyuu_RigidBodyDescriptor const* descriptor,
    Fyuu_Transform const* transform,
    Fyuu_RigidBody** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Releases one body owner; native removal occurs on the update thread.
 * \~chinese
 * @brief 释放一个刚体所有者。在更新线程上移除原生刚体。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL
Fyuu_RigidBodyDestroy(Fyuu_RigidBody* body, Fyuu_ErrorBuffer* error) NOEXCEPT;
/**
 * \~english
 * @brief Returns the most recently completed body transform.
 * \~chinese
 * @brief 返回最近完成的刚体变换。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodyGetTransform(
    Fyuu_RigidBody const* body,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Requests a unit-scale world-space transform for the next physics step.
 * \~chinese
 * @brief 请求在下一物理步应用单位缩放的世界空间变换。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodySetTransform(
    Fyuu_RigidBody* body,
    Fyuu_Transform const* transform,
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Returns three components of the most recently completed linear velocity.
 * \~chinese
 * @brief 返回最近完成的线速度的三个分量。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodyGetLinearVelocity(
    Fyuu_RigidBody const* body,
    float (*output)[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Requests linear velocity for a nonstatic body on the next physics step.
 * \~chinese
 * @brief 请求在下一物理步为非静态刚体应用线速度。
 * \~
 */
LIB_API Fyuu_Result LIB_CALL Fyuu_RigidBodySetLinearVelocity(
    Fyuu_RigidBody* body,
    float const (*velocity)[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT;
/**
 * \~english
 * @brief Creates and selects a rigid body in the placement's World; initial pose comes from the placement.
 * \~chinese
 * @brief 在放置对象的 World 中创建并选定刚体，初始位姿取自放置对象。
 * \~
 */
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
/**
 * \~english
 * @brief Keeps the completed pose and releases the placement's body binding.
 * \~chinese
 * @brief 保留最近完成的位姿，释放放置对象的刚体绑定。
 * \~
 */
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
