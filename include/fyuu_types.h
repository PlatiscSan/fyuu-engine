#pragma once
/** @file fyuu_types.h
 * @brief Shared C interface types, configuration tags, and diagnostic results.
 */
#include "api_macro.h"

#if defined(__cplusplus)
#include <cstdbool>
#include <cstddef>
#include <cstdint>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif // defined(__cplusplus)

/** @brief Concrete configuration and data-extension layouts; independent of subsystem enable bits. */
typedef enum Fyuu_ConfigurationType {
	FYUU_CONFIGURATION_LOG = 1,               /**< Fyuu_LogOptions. */
	FYUU_CONFIGURATION_GEOMETRY_UV = 2,       /**< Fyuu_GeometryUV. */
	FYUU_CONFIGURATION_GEOMETRY_COLORS = 3,   /**< Fyuu_GeometryColors. */
	FYUU_CONFIGURATION_GEOMETRY_TANGENTS = 4, /**< Fyuu_GeometryTangents. */
	FYUU_CONFIGURATION_PHYSICS = 6,           /**< Fyuu_PhysicsOptions. */
	FYUU_CONFIGURATION_ANIMATION = 7,         /**< Fyuu_AnimationOptions. */
	FYUU_CONFIGURATION_SCRIPT = 8            /**< Fyuu_ScriptOptions. */
} Fyuu_ConfigurationType;

/** @brief Shared chain prefix; callers provide a valid structure matching type. */
#define FYUU_CONFIGURATION_HEADER                                                                  \
	Fyuu_ConfigurationType type; /**< Identifies the concrete configuration layout. */             \
	void const* next;            /**< Next chained structure, or null to terminate the chain. */

/** @brief Aggregate initializer for the two FYUU_CONFIGURATION_HEADER fields.
 * @param Type Fyuu_ConfigurationType identifying the concrete structure.
 * @param Next Borrowed pointer to the next configuration, or null.
 * @note Use inside an aggregate initializer, followed by the payload fields.
 */
#define FYUU_CONFIGURATION_HEADER_INIT(Type, Next) (Type), (Next)

/**
 * @brief A UTF-8 string view.
 *
 * The character sequence is not required to be null terminated. Its owner and
 * lifetime are defined by the API that supplies the view.
 */
typedef struct Fyuu_StringView {
	char const* str; /**< First UTF-8 code unit, or null when @ref len is zero. */
	size_t len;      /**< Length in bytes, excluding any null terminator. */
} Fyuu_StringView;

/** @brief Caller-owned UTF-8 diagnostic output buffer. */
typedef struct Fyuu_ErrorBuffer {
	char* data;      /**< Writable storage; may be null only when capacity is zero. */
	size_t capacity; /**< Capacity in bytes, including the terminating null. */
	size_t length;   /**< Output: full message length in bytes, excluding null. */
} Fyuu_ErrorBuffer;

/** @brief A four-component application or engine version. */
typedef struct Fyuu_Version {
	uint8_t variant; /**< Release variant defined by the producer. */
	uint8_t major;   /**< Major version. */
	uint8_t minor;   /**< Minor version. */
	uint8_t patch;   /**< Patch version. */
} Fyuu_Version;

/**
 * @brief Result codes returned by the engine C API.
 *
 * Published numeric values are stable across language bindings.
 */
typedef enum Fyuu_Result {
	FYUU_RESULT_SUCCESS = 0,          /**< The operation completed successfully. */
	FYUU_RESULT_INVALID_ARGUMENT = 1, /**< std::invalid_argument or explicit argument validation. */
	FYUU_RESULT_LOGIC_ERROR = 2, /**< std::logic_error or an explicitly invalid operation state. */
	FYUU_RESULT_BAD_ALLOC = 5,   /**< std::bad_alloc, including std::bad_array_new_length. */
	FYUU_RESULT_RUNTIME_ERROR = 9,    /**< std::runtime_error. */
	FYUU_RESULT_OUT_OF_RANGE = 10,    /**< std::out_of_range. */
	FYUU_RESULT_LENGTH_ERROR = 11,    /**< std::length_error. */
	FYUU_RESULT_DOMAIN_ERROR = 12,    /**< std::domain_error. */
	FYUU_RESULT_OVERFLOW_ERROR = 13,  /**< std::overflow_error. */
	FYUU_RESULT_UNDERFLOW_ERROR = 14, /**< std::underflow_error. */
	FYUU_RESULT_RANGE_ERROR = 15,     /**< std::range_error. */
	FYUU_RESULT_SYSTEM_ERROR = 16,    /**< std::system_error, including std::ios_base::failure. */
	FYUU_RESULT_EXCEPTION = 17,       /**< Another std::exception not classified above. */
	FYUU_RESULT_UNKNOWN_ERROR = 255   /**< A non-standard or otherwise unknown failure. */
} Fyuu_Result;

/** @brief Rigid-body motion independent of render visibility. */
typedef enum Fyuu_PhysicsMotion {
	FYUU_PHYSICS_STATIC = 0,    /**< Immovable collision geometry. */
	FYUU_PHYSICS_KINEMATIC = 1, /**< Host-driven motion, unaffected by forces. */
	FYUU_PHYSICS_DYNAMIC = 2    /**< Motion integrated by physics. */
} Fyuu_PhysicsMotion;

/** @brief Explicit primitive collider; render meshes are not inferred as colliders. */
typedef enum Fyuu_ColliderType {
	FYUU_COLLIDER_BOX = 0,    /**< Positive half extents. */
	FYUU_COLLIDER_SPHERE = 1, /**< Positive radius. */
	FYUU_COLLIDER_CAPSULE = 2 /**< Local +Z axis, radius and half cylinder height. */
} Fyuu_ColliderType;

/** @brief Primitive dimensions in metres, independent of visual scale. */
typedef struct Fyuu_Collider {
	Fyuu_ColliderType type; /**< Active union member. */
	union {
		float box_half_extents[3]; /**< Local-axis half extents. */
		float sphere_radius;       /**< Sphere radius. */
		struct {
			float radius;      /**< Capsule radius. */
			float half_height; /**< Half cylinder height, excluding caps; may be zero. */
		} capsule;             /**< Capsule dimensions. */
	};
} Fyuu_Collider;

/** @brief Explicit rigid-body configuration; initial pose is supplied separately. */
typedef struct Fyuu_RigidBodyDescriptor {
	Fyuu_PhysicsMotion motion; /**< Static, kinematic or dynamic. */
	Fyuu_Collider collider;    /**< Collider centred on the rigid-body origin. */
	float mass;                /**< Positive dynamic mass in kilograms; ignored otherwise. */
	float friction;            /**< Nonnegative friction coefficient. */
	float restitution;         /**< Restitution in [0,1]. */
	float gravity_factor;      /**< Finite multiplier of World gravity. */
	bool
	    lock_rotation; /**< Restricts simulation to translation, preserving the initial rotation. */
} Fyuu_RigidBodyDescriptor;

/** @brief Graphics backend used by Runtime. */
typedef enum Fyuu_RenderBackend {
	FYUU_RENDER_BACKEND_DEFAULT = 0, /**< Select the platform default. */
	FYUU_RENDER_BACKEND_D3D12 = 1,   /**< Direct3D 12. */
	FYUU_RENDER_BACKEND_VULKAN = 2,  /**< Vulkan. */
	FYUU_RENDER_BACKEND_OPENGL = 3,  /**< OpenGL. */
	FYUU_RENDER_BACKEND_WEBGPU = 4,  /**< WebGPU. */
	FYUU_RENDER_BACKEND_METAL = 5    /**< Metal. */
} Fyuu_RenderBackend;

/** @brief Runtime-created collection of object and camera placements. */
typedef struct Fyuu_World Fyuu_World;
/** @brief Owned static geometry placement handle. */
typedef struct Fyuu_PlacedStaticGeometry Fyuu_PlacedStaticGeometry;
typedef struct Fyuu_PlacedDynamicGeometry Fyuu_PlacedDynamicGeometry;
/** @brief Owned right-handed camera placement, +X right, +Y down, +Z forward. */
typedef struct Fyuu_PlacedCamera Fyuu_PlacedCamera;
/** @brief Opaque externally owned World light placement. */
typedef struct Fyuu_PlacedLight Fyuu_PlacedLight;

/** @brief Light emission model; direction is local +Z in the right-handed world. */
typedef enum Fyuu_LightType {
	FYUU_LIGHT_DIRECTIONAL = 0,
	FYUU_LIGHT_POINT = 1,
	FYUU_LIGHT_SPOT = 2
} Fyuu_LightType;
/** @brief Light parameters; color is finite nonnegative linear RGB.
 * @note Directional intensity is illuminance in lux; point/spot intensity is candela.
 * Point/spot range is finite and positive. Spot angles are radians, 0 <= inner <= outer < pi/2.
 * Fields irrelevant to the selected type are ignored and canonicalized to zero.
 */
typedef struct Fyuu_LightSource {
	Fyuu_LightType type;
	float color[3];
	float intensity;
	float range;
	float inner_angle;
	float outer_angle;
} Fyuu_LightSource;

/** @brief Projection model represented by Fyuu_Camera. */
typedef enum Fyuu_ProjectionType {
	FYUU_PROJECTION_PERSPECTIVE = 0,
	FYUU_PROJECTION_ORTHOGRAPHIC = 1
} Fyuu_ProjectionType;

/** @brief Camera transform and projection expressed without backend-specific types. */
typedef struct Fyuu_Camera {
	float position[3];                /**< World-space position. */
	float rotation[4];                /**< Quaternion ordered x, y, z, w. */
	Fyuu_ProjectionType projection;   /**< Active projection model. */
	float vertical_field_of_view;     /**< Perspective vertical field of view in radians. */
	float orthographic_vertical_size; /**< Orthographic vertical extent. */
	float near_plane;                 /**< Positive near clipping distance. */
	float far_plane;                  /**< Far clipping distance greater than near_plane. */
} Fyuu_Camera;

/** @brief Native surface system of a borrowed presentation target. */
typedef enum Fyuu_SurfaceSystem {
	FYUU_SURFACE_WIN32 = 0,
	FYUU_SURFACE_X11 = 1,
	FYUU_SURFACE_WAYLAND = 2,
	FYUU_SURFACE_ANDROID = 3,
	FYUU_SURFACE_METAL = 4
} Fyuu_SurfaceSystem;

/** @brief Borrowed native window or platform surface.
 * Runtime presents to the full client area. To target a parent-window region,
 * supply a native child window occupying that region.
 * The window and display must outlive attached GPU work and the Runtime.
 * RHI owns cached swapchains for the process lifetime; detaching stops future
 * presentation but does not destroy the RHI cached swapchain.
 */
typedef struct Fyuu_SurfaceTarget {
	Fyuu_SurfaceSystem system;
	uintptr_t surface;     /**< HWND, X11 Window, wl_surface, ANativeWindow or CAMetalLayer. */
	uintptr_t display;     /**< X11/Wayland display; zero for other systems. */
	uint32_t buffer_count; /**< Swapchain buffering, at least two. */
	bool vertical_sync;
} Fyuu_SurfaceTarget;

/**
 * @brief Pixel format produced by Runtime.
 *
 * Describes the format of a rendering resource.
 */
typedef enum Fyuu_PixelFormat {
	FYUU_PIXEL_FORMAT_R8G8B8A8_UNORM = 0,
	FYUU_PIXEL_FORMAT_R8G8B8A8_SRGB = 1,
	FYUU_PIXEL_FORMAT_B8G8R8A8_SRGB = 2,
	FYUU_PIXEL_FORMAT_R16G16B16A16_FLOAT = 3
} Fyuu_PixelFormat;

/** @brief Floating-point vertex attribute independent of any asset field names. */
typedef struct Fyuu_RenderVertexAttribute {
	uint32_t location;
	uint32_t offset;
	uint32_t components; /**< One to four 32-bit floating-point components. */
} Fyuu_RenderVertexAttribute;
/** @brief Explicit sampled-image format; never inferred from a source filename. */
typedef enum Fyuu_TextureFormat {
	FYUU_TEXTURE_RGBA8_UNORM,
	FYUU_TEXTURE_RGBA8_SRGB,
	FYUU_TEXTURE_BGRA8_SRGB,
	FYUU_TEXTURE_RGBA16_FLOAT,
	FYUU_TEXTURE_BC1_UNORM,
	FYUU_TEXTURE_BC1_SRGB,
	FYUU_TEXTURE_BC3_UNORM,
	FYUU_TEXTURE_BC3_SRGB,
	FYUU_TEXTURE_BC5_UNORM,
	FYUU_TEXTURE_RGBA32_FLOAT
} Fyuu_TextureFormat;
/** @brief Tightly packed mip range within an explicit texture payload. */
typedef struct Fyuu_RenderMip {
	uint32_t width;
	uint32_t height;
	size_t offset;
	size_t size;
} Fyuu_RenderMip;
/** @brief One explicit group-zero texture/sampler binding; borrowed only during decoding. */
typedef struct Fyuu_RenderTexture {
	uint32_t width;
	uint32_t height;
	Fyuu_TextureFormat format;
	uint8_t const* pixels;
	size_t pixel_size;
	Fyuu_RenderMip const* mips;
	size_t mip_count;
	uint32_t texture_slot;
	uint32_t sampler_slot;
	bool nearest;
} Fyuu_RenderTexture;
/** @brief Explicit hierarchy node; name is an optional non-unique label, matrices are row-major affine transforms. */
typedef struct Fyuu_RenderSkeletonNode {
	Fyuu_StringView name;
	int64_t parent; /**< -1 for a root; otherwise an index in the submitted node table. */
	float local_bind[16];
} Fyuu_RenderSkeletonNode;
/** @brief Mesh-local joint mapping into the submitted hierarchy. */
typedef struct Fyuu_RenderJoint {
	uint32_t node;
	float inverse_bind[16];
} Fyuu_RenderJoint;
/** @brief Explicit linear-blend deformation; all streams are borrowed during Decode.
 * @note Joint indices are mesh-local. Streams have vertex_count * influences entries.
 * Position and normal are float3 fields at the supplied byte offsets; UINT32_MAX disables normals.
 * A zero-influence skin applies the node transform rigidly.
 */
typedef struct Fyuu_RenderSkin {
	uint32_t node; /**< UINT32_MAX uses identity for rigid/zero-weight vertices. */
	uint32_t position_offset;
	uint32_t normal_offset;
	uint32_t influences;
	uint32_t const* joint_indices;
	float const* weights;
	size_t entry_count;
	Fyuu_RenderJoint const* joints;
	size_t joint_count;
} Fyuu_RenderSkin;
/** @brief Complete geometry and shader description for one triangle-list draw. */
typedef struct Fyuu_RenderPrimitive {
	uint8_t const* vertices;
	size_t vertex_size;
	uint32_t stride;
	Fyuu_RenderVertexAttribute const* attributes;
	size_t attribute_count;
	uint8_t const* indices;
	size_t index_size;
	bool indices_u16;
	Fyuu_StringView shader_source;
	Fyuu_StringView vertex_entry;
	Fyuu_StringView fragment_entry;
	bool world_lights; /**< Opts into Runtime's documented dynamic-light uniform/buffer ABI. */
	Fyuu_RenderTexture const* textures;
	size_t texture_count;
	Fyuu_RenderSkin const* skin; /**< Optional explicit deformation contract. */
} Fyuu_RenderPrimitive;
/** @brief Typed drawing description; ownership and submission interfaces are not yet defined. */
typedef struct Fyuu_RenderData {
	Fyuu_RenderPrimitive const* primitives;
	size_t primitive_count;
	Fyuu_RenderSkeletonNode const* nodes;
	size_t node_count;
} Fyuu_RenderData;
