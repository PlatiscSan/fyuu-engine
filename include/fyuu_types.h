#pragma once
/** @file fyuu_types.h
 * \~english
 * @brief Shared C interface types, configuration tags, and diagnostic results.
 * \~chinese
 * @brief C 接口共用的类型、配置标签和诊断结果。
 * \~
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

/**
 * \~english
 * @brief Concrete configuration and data-extension layouts; independent of subsystem enable bits.
 * \~chinese
 * @brief 具体配置和数据扩展布局，与子系统启用位无关。
 * \~
 */
typedef enum Fyuu_ConfigurationType {
	FYUU_CONFIGURATION_LOG = 1,               /**<
	 * \~english
	 * Fyuu_LogOptions.
	 * \~chinese
	 * Fyuu_LogOptions。
	 * \~
	 */
	FYUU_CONFIGURATION_GEOMETRY_UV = 2,       /**<
	 * \~english
	 * Fyuu_GeometryUV.
	 * \~chinese
	 * Fyuu_GeometryUV。
	 * \~
	 */
	FYUU_CONFIGURATION_GEOMETRY_COLORS = 3,   /**<
	 * \~english
	 * Fyuu_GeometryColors.
	 * \~chinese
	 * Fyuu_GeometryColors。
	 * \~
	 */
	FYUU_CONFIGURATION_GEOMETRY_TANGENTS = 4, /**<
	 * \~english
	 * Fyuu_GeometryTangents.
	 * \~chinese
	 * Fyuu_GeometryTangents。
	 * \~
	 */
	FYUU_CONFIGURATION_PHYSICS = 6,           /**<
	 * \~english
	 * Fyuu_PhysicsOptions.
	 * \~chinese
	 * Fyuu_PhysicsOptions。
	 * \~
	 */
	FYUU_CONFIGURATION_ANIMATION = 7,         /**<
	 * \~english
	 * Fyuu_AnimationOptions.
	 * \~chinese
	 * Fyuu_AnimationOptions。
	 * \~
	 */
	FYUU_CONFIGURATION_SCRIPT = 8            /**<
	 * \~english
	 * Fyuu_ScriptOptions.
	 * \~chinese
	 * Fyuu_ScriptOptions。
	 * \~
	 */
} Fyuu_ConfigurationType;

/**
 * \~english
 * @brief Shared chain prefix; callers provide a valid structure matching type.
 * \~chinese
 * @brief 配置链共用的前缀。调用方须提供与 type 匹配的有效结构。
 * \~
 */
#define FYUU_CONFIGURATION_HEADER                                                                  \
	Fyuu_ConfigurationType type; /**<
	 * \~english
	 * Identifies the concrete configuration layout.
	 * \~chinese
	 * 标识具体的配置布局。
	 * \~
	 */             \
	void const* next;            /**<
	 * \~english
	 * Next chained structure, or null to terminate the chain.
	 * \~chinese
	 * 配置链的下一个结构。空指针表示末尾。
	 * \~
	 */

/**
 * \~english
 * @brief Aggregate initializer for the two FYUU_CONFIGURATION_HEADER fields.
 * @param Type Fyuu_ConfigurationType identifying the concrete structure.
 * @param Next Borrowed pointer to the next configuration, or null.
 * @note Use inside an aggregate initializer, followed by the payload fields.
 * \~chinese
 * @brief 两个 FYUU_CONFIGURATION_HEADER 字段的聚合初始化器。
 * @param Type 标识具体结构的 Fyuu_ConfigurationType。
 * @param Next 借用的下一项配置指针，可为空。
 * @note 用于聚合初始化器内，其后填写该结构的数据字段。
 * \~
 */
#define FYUU_CONFIGURATION_HEADER_INIT(Type, Next) (Type), (Next)

/**
 * \~english
 * @brief A UTF-8 string view.
 *
 * The character sequence is not required to be null terminated. Its owner and
 * lifetime are defined by the API that supplies the view.
 * \~chinese
 * @brief UTF-8 字符串视图。
 * 字符序列无需以空字符结尾。所有权和生命周期由提供视图的 API 定义。
 * \~
 */
typedef struct Fyuu_StringView {
	char const* str; /**<
	 * \~english
	 * First UTF-8 code unit, or null when @ref len is zero.
	 * \~chinese
	 * 首个 UTF-8 码元。@ref len 为零时可为空。
	 * \~
	 */
	size_t len;      /**<
	 * \~english
	 * Length in bytes, excluding any null terminator.
	 * \~chinese
	 * 字节长度，终止空字符不计入长度。
	 * \~
	 */
} Fyuu_StringView;

/**
 * \~english
 * @brief Caller-owned UTF-8 diagnostic output buffer.
 * \~chinese
 * @brief 调用方拥有的 UTF-8 诊断输出缓冲区。
 * \~
 */
typedef struct Fyuu_ErrorBuffer {
	char* data;      /**<
	 * \~english
	 * Writable storage; may be null only when capacity is zero.
	 * \~chinese
	 * 可写入的存储。仅在 capacity 为零时可为空。
	 * \~
	 */
	size_t capacity; /**<
	 * \~english
	 * Capacity in bytes, including the terminating null.
	 * \~chinese
	 * 容量，以字节为单位，包含终止空字符。
	 * \~
	 */
	size_t length;   /**<
	 * \~english
	 * Output: full message length in bytes, excluding null.
	 * \~chinese
	 * 输出完整消息的字节长度，终止空字符不计入长度。
	 * \~
	 */
} Fyuu_ErrorBuffer;

/**
 * \~english
 * @brief A four-component application or engine version.
 * \~chinese
 * @brief 应用或引擎的四段式版本号。
 * \~
 */
typedef struct Fyuu_Version {
	uint8_t variant; /**<
	 * \~english
	 * Release variant defined by the producer.
	 * \~chinese
	 * 由发布方定义的发布变体。
	 * \~
	 */
	uint8_t major;   /**<
	 * \~english
	 * Major version.
	 * \~chinese
	 * 主版本号。
	 * \~
	 */
	uint8_t minor;   /**<
	 * \~english
	 * Minor version.
	 * \~chinese
	 * 次版本号。
	 * \~
	 */
	uint8_t patch;   /**<
	 * \~english
	 * Patch version.
	 * \~chinese
	 * 修订号。
	 * \~
	 */
} Fyuu_Version;

/**
 * \~english
 * @brief Result codes returned by the engine C API.
 *
 * Published numeric values are stable across language bindings.
 * \~chinese
 * @brief 引擎 C API 返回的结果码。
 * 公开数值在各语言绑定间保持稳定。
 * \~
 */
typedef enum Fyuu_Result {
	FYUU_RESULT_SUCCESS = 0,          /**<
	 * \~english
	 * The operation completed successfully.
	 * \~chinese
	 * 操作成功完成。
	 * \~
	 */
	FYUU_RESULT_INVALID_ARGUMENT = 1, /**<
	 * \~english
	 * std::invalid_argument or explicit argument validation.
	 * \~chinese
	 * std::invalid_argument 或显式参数校验失败。
	 * \~
	 */
	FYUU_RESULT_LOGIC_ERROR = 2, /**<
	 * \~english
	 * std::logic_error or an explicitly invalid operation state.
	 * \~chinese
	 * std::logic_error 或操作状态无效。
	 * \~
	 */
	FYUU_RESULT_BAD_ALLOC = 5,   /**<
	 * \~english
	 * std::bad_alloc, including std::bad_array_new_length.
	 * \~chinese
	 * std::bad_alloc，包括 std::bad_array_new_length。
	 * \~
	 */
	FYUU_RESULT_RUNTIME_ERROR = 9,    /**<
	 * \~english
	 * std::runtime_error.
	 * \~chinese
	 * std::runtime_error。
	 * \~
	 */
	FYUU_RESULT_OUT_OF_RANGE = 10,    /**<
	 * \~english
	 * std::out_of_range.
	 * \~chinese
	 * std::out_of_range。
	 * \~
	 */
	FYUU_RESULT_LENGTH_ERROR = 11,    /**<
	 * \~english
	 * std::length_error.
	 * \~chinese
	 * std::length_error。
	 * \~
	 */
	FYUU_RESULT_DOMAIN_ERROR = 12,    /**<
	 * \~english
	 * std::domain_error.
	 * \~chinese
	 * std::domain_error。
	 * \~
	 */
	FYUU_RESULT_OVERFLOW_ERROR = 13,  /**<
	 * \~english
	 * std::overflow_error.
	 * \~chinese
	 * std::overflow_error。
	 * \~
	 */
	FYUU_RESULT_UNDERFLOW_ERROR = 14, /**<
	 * \~english
	 * std::underflow_error.
	 * \~chinese
	 * std::underflow_error。
	 * \~
	 */
	FYUU_RESULT_RANGE_ERROR = 15,     /**<
	 * \~english
	 * std::range_error.
	 * \~chinese
	 * std::range_error。
	 * \~
	 */
	FYUU_RESULT_SYSTEM_ERROR = 16,    /**<
	 * \~english
	 * std::system_error, including std::ios_base::failure.
	 * \~chinese
	 * std::system_error，包括 std::ios_base::failure。
	 * \~
	 */
	FYUU_RESULT_EXCEPTION = 17,       /**<
	 * \~english
	 * Another std::exception not classified above.
	 * \~chinese
	 * 上述结果码未单独涵盖的其他 std::exception。
	 * \~
	 */
	FYUU_RESULT_UNKNOWN_ERROR = 255   /**<
	 * \~english
	 * A non-standard or otherwise unknown failure.
	 * \~chinese
	 * 非标准异常或其他未知错误。
	 * \~
	 */
} Fyuu_Result;

/**
 * \~english
 * @brief Rigid-body motion independent of render visibility.
 * \~chinese
 * @brief 刚体的运动类型，与渲染可见性无关。
 * \~
 */
typedef enum Fyuu_PhysicsMotion {
	FYUU_PHYSICS_STATIC = 0,    /**<
	 * \~english
	 * Immovable collision geometry.
	 * \~chinese
	 * 位置固定的碰撞几何。
	 * \~
	 */
	FYUU_PHYSICS_KINEMATIC = 1, /**<
	 * \~english
	 * Host-driven motion, unaffected by forces.
	 * \~chinese
	 * 应用驱动的运动，不受外力影响。
	 * \~
	 */
	FYUU_PHYSICS_DYNAMIC = 2    /**<
	 * \~english
	 * Motion integrated by physics.
	 * \~chinese
	 * 由物理仿真积分的运动。
	 * \~
	 */
} Fyuu_PhysicsMotion;

/**
 * \~english
 * @brief Explicit primitive collider; render meshes are not inferred as colliders.
 * \~chinese
 * @brief 显式指定的基本碰撞体。渲染网格不自动用作碰撞体。
 * \~
 */
typedef enum Fyuu_ColliderType {
	FYUU_COLLIDER_BOX = 0,    /**<
	 * \~english
	 * Positive half extents.
	 * \~chinese
	 * 各轴半长，须为正值。
	 * \~
	 */
	FYUU_COLLIDER_SPHERE = 1, /**<
	 * \~english
	 * Positive radius.
	 * \~chinese
	 * 半径，须为正值。
	 * \~
	 */
	FYUU_COLLIDER_CAPSULE = 2 /**<
	 * \~english
	 * Local +Z axis, radius and half cylinder height.
	 * \~chinese
	 * 沿局部 +Z 轴定义，使用半径和圆柱段半高。
	 * \~
	 */
} Fyuu_ColliderType;

/**
 * \~english
 * @brief Primitive dimensions in metres, independent of visual scale.
 * \~chinese
 * @brief 基本碰撞体的尺寸，单位为米，与显示缩放无关。
 * \~
 */
typedef struct Fyuu_Collider {
	Fyuu_ColliderType type; /**<
	 * \~english
	 * Active union member.
	 * \~chinese
	 * 联合体的活动成员。
	 * \~
	 */
	union {
		float box_half_extents[3]; /**<
		 * \~english
		 * Local-axis half extents.
		 * \~chinese
		 * 各局部轴的半长。
		 * \~
		 */
		float sphere_radius;       /**<
		 * \~english
		 * Sphere radius.
		 * \~chinese
		 * 球体半径。
		 * \~
		 */
		struct {
			float radius;      /**<
			 * \~english
			 * Capsule radius.
			 * \~chinese
			 * 胶囊体半径。
			 * \~
			 */
			float half_height; /**<
			 * \~english
			 * Half cylinder height, excluding caps; may be zero.
			 * \~chinese
			 * 圆柱段半高，不含两端的半球，可为零。
			 * \~
			 */
		} capsule;             /**<
		 * \~english
		 * Capsule dimensions.
		 * \~chinese
		 * 胶囊体尺寸。
		 * \~
		 */
	};
} Fyuu_Collider;

/**
 * \~english
 * @brief Explicit rigid-body configuration; initial pose is supplied separately.
 * \~chinese
 * @brief 显式刚体配置，初始位姿单独提供。
 * \~
 */
typedef struct Fyuu_RigidBodyDescriptor {
	Fyuu_PhysicsMotion motion; /**<
	 * \~english
	 * Static, kinematic or dynamic.
	 * \~chinese
	 * 静态、运动学或动态。
	 * \~
	 */
	Fyuu_Collider collider;    /**<
	 * \~english
	 * Collider centred on the rigid-body origin.
	 * \~chinese
	 * 以刚体原点为中心的碰撞体。
	 * \~
	 */
	float mass;                /**<
	 * \~english
	 * Positive dynamic mass in kilograms; ignored otherwise.
	 * \~chinese
	 * 动态刚体的正质量，单位为千克。其他类型忽略此字段。
	 * \~
	 */
	float friction;            /**<
	 * \~english
	 * Nonnegative friction coefficient.
	 * \~chinese
	 * 非负的摩擦系数。
	 * \~
	 */
	float restitution;         /**<
	 * \~english
	 * Restitution in [0,1].
	 * \~chinese
	 * [0, 1] 内的恢复系数。
	 * \~
	 */
	float gravity_factor;      /**<
	 * \~english
	 * Finite multiplier of World gravity.
	 * \~chinese
	 * World 重力的有限倍率。
	 * \~
	 */
	bool
	    lock_rotation; /**<
	     * \~english
	     * Restricts simulation to translation, preserving the initial rotation.
	     * \~chinese
	     * 只仿真平移，保留初始旋转。
	     * \~
	     */
} Fyuu_RigidBodyDescriptor;

/**
 * \~english
 * @brief Graphics backend used by Runtime.
 * \~chinese
 * @brief Runtime 使用的图形后端。
 * \~
 */
typedef enum Fyuu_RenderBackend {
	FYUU_RENDER_BACKEND_DEFAULT = 0, /**<
	 * \~english
	 * Select the platform default.
	 * \~chinese
	 * 选择平台默认后端。
	 * \~
	 */
	FYUU_RENDER_BACKEND_D3D12 = 1,   /**<
	 * \~english
	 * Direct3D 12.
	 * \~chinese
	 * Direct3D 12。
	 * \~
	 */
	FYUU_RENDER_BACKEND_VULKAN = 2,  /**<
	 * \~english
	 * Vulkan.
	 * \~chinese
	 * Vulkan。
	 * \~
	 */
	FYUU_RENDER_BACKEND_OPENGL = 3,  /**<
	 * \~english
	 * OpenGL.
	 * \~chinese
	 * OpenGL。
	 * \~
	 */
	FYUU_RENDER_BACKEND_WEBGPU = 4,  /**<
	 * \~english
	 * WebGPU.
	 * \~chinese
	 * WebGPU。
	 * \~
	 */
	FYUU_RENDER_BACKEND_METAL = 5    /**<
	 * \~english
	 * Metal.
	 * \~chinese
	 * Metal。
	 * \~
	 */
} Fyuu_RenderBackend;

/**
 * \~english
 * @brief Runtime-created collection of object and camera placements.
 * \~chinese
 * @brief 由 Runtime 创建的对象和相机放置集合。
 * \~
 */
typedef struct Fyuu_World Fyuu_World;
/**
 * \~english
 * @brief Owned static geometry placement handle.
 * \~chinese
 * @brief 拥有的静态几何放置句柄。
 * \~
 */
typedef struct Fyuu_PlacedStaticGeometry Fyuu_PlacedStaticGeometry;
typedef struct Fyuu_PlacedDynamicGeometry Fyuu_PlacedDynamicGeometry;
/**
 * \~english
 * @brief Owned right-handed camera placement, +X right, +Y down, +Z forward.
 * \~chinese
 * @brief 拥有的右手坐标系相机放置句柄，+X 向右、+Y 向下、+Z 向前。
 * \~
 */
typedef struct Fyuu_PlacedCamera Fyuu_PlacedCamera;
/**
 * \~english
 * @brief Opaque externally owned World light placement.
 * \~chinese
 * @brief 外部持有的不透明 World 光源放置对象。
 * \~
 */
typedef struct Fyuu_PlacedLight Fyuu_PlacedLight;

/**
 * \~english
 * @brief Light emission model; direction is local +Z in the right-handed world.
 * \~chinese
 * @brief 光源发光模型。在右手世界坐标系中，方向为局部 +Z。
 * \~
 */
typedef enum Fyuu_LightType {
	FYUU_LIGHT_DIRECTIONAL = 0,
	FYUU_LIGHT_POINT = 1,
	FYUU_LIGHT_SPOT = 2
} Fyuu_LightType;
/**
 * \~english
 * @brief Light parameters; color is finite nonnegative linear RGB.
 * @note Directional intensity is illuminance in lux; point/spot intensity is candela.
 * Point/spot range is finite and positive. Spot angles are radians, 0 <= inner <= outer < pi/2.
 * Fields irrelevant to the selected type are ignored and canonicalized to zero.
 * \~chinese
 * @brief 光源参数，颜色为有限且非负的线性 RGB。
 * @note 方向光的强度为照度，以勒克斯为单位。点光源和聚光灯的强度以坎德拉为单位，其范围须为有限正值。聚光灯角度以弧度为单位，满足 0 ≤ inner ≤ outer < π/2。所选类型无用的字段会被忽略并归零。
 * \~
 */
typedef struct Fyuu_LightSource {
	Fyuu_LightType type;
	float color[3];
	float intensity;
	float range;
	float inner_angle;
	float outer_angle;
} Fyuu_LightSource;

/**
 * \~english
 * @brief Projection model represented by Fyuu_Camera.
 * \~chinese
 * @brief Fyuu_Camera 表示的投影模型。
 * \~
 */
typedef enum Fyuu_ProjectionType {
	FYUU_PROJECTION_PERSPECTIVE = 0,
	FYUU_PROJECTION_ORTHOGRAPHIC = 1
} Fyuu_ProjectionType;

/**
 * \~english
 * @brief Camera transform and projection expressed without backend-specific types.
 * \~chinese
 * @brief 独立于后端类型的相机变换和投影。
 * \~
 */
typedef struct Fyuu_Camera {
	float position[3];                /**<
	 * \~english
	 * World-space position.
	 * \~chinese
	 * 世界空间位置。
	 * \~
	 */
	float rotation[4];                /**<
	 * \~english
	 * Quaternion ordered x, y, z, w.
	 * \~chinese
	 * 按 x、y、z、w 排列的四元数。
	 * \~
	 */
	Fyuu_ProjectionType projection;   /**<
	 * \~english
	 * Active projection model.
	 * \~chinese
	 * 当前投影模型。
	 * \~
	 */
	float vertical_field_of_view;     /**<
	 * \~english
	 * Perspective vertical field of view in radians.
	 * \~chinese
	 * 以弧度表示的透视垂直视场角。
	 * \~
	 */
	float orthographic_vertical_size; /**<
	 * \~english
	 * Orthographic vertical extent.
	 * \~chinese
	 * 正交投影的垂直范围。
	 * \~
	 */
	float near_plane;                 /**<
	 * \~english
	 * Positive near clipping distance.
	 * \~chinese
	 * 正的近裁剪距离。
	 * \~
	 */
	float far_plane;                  /**<
	 * \~english
	 * Far clipping distance greater than near_plane.
	 * \~chinese
	 * 大于 near_plane 的远裁剪距离。
	 * \~
	 */
} Fyuu_Camera;

/**
 * \~english
 * @brief Native surface system of a borrowed presentation target.
 * \~chinese
 * @brief 借用的呈现目标所属的原生表面系统。
 * \~
 */
typedef enum Fyuu_SurfaceSystem {
	FYUU_SURFACE_WIN32 = 0,
	FYUU_SURFACE_X11 = 1,
	FYUU_SURFACE_WAYLAND = 2,
	FYUU_SURFACE_ANDROID = 3,
	FYUU_SURFACE_METAL = 4
} Fyuu_SurfaceSystem;

/**
 * \~english
 * @brief Borrowed native window or platform surface.
 * Runtime presents to the full client area. To target a parent-window region,
 * supply a native child window occupying that region.
 * The window and display must outlive attached GPU work and the Runtime.
 * RHI owns cached swapchains for the process lifetime; detaching stops future
 * presentation but does not destroy the RHI cached swapchain.
 * \~chinese
 * @brief 借用的原生窗口或平台表面。Runtime 呈现到整个客户区。如果只向父窗口的部分区域呈现，请使用占据该区域的原生子窗口。
 * 窗口和显示连接的生命周期须覆盖相关 GPU 工作及 Runtime。RHI 在进程存活期间持有缓存的交换链。分离后停止后续呈现，交换链仍由 RHI 缓存。
 * \~
 */
typedef struct Fyuu_SurfaceTarget {
	Fyuu_SurfaceSystem system;
	uintptr_t surface;     /**<
	 * \~english
	 * HWND, X11 Window, wl_surface, ANativeWindow or CAMetalLayer.
	 * \~chinese
	 * HWND、X11 Window、wl_surface、ANativeWindow 或 CAMetalLayer。
	 * \~
	 */
	uintptr_t display;     /**<
	 * \~english
	 * X11/Wayland display; zero for other systems.
	 * \~chinese
	 * X11 或 Wayland 显示连接，其他系统填零。
	 * \~
	 */
	uint32_t buffer_count; /**<
	 * \~english
	 * Swapchain buffering, at least two.
	 * \~chinese
	 * 交换链缓冲数，最少为二。
	 * \~
	 */
	bool vertical_sync;
} Fyuu_SurfaceTarget;

/**
 * \~english
 * @brief Pixel format produced by Runtime.
 *
 * Describes the format of a rendering resource.
 * \~chinese
 * @brief Runtime 输出的像素格式。
 * 描述渲染资源的格式。
 * \~
 */
typedef enum Fyuu_PixelFormat {
	FYUU_PIXEL_FORMAT_R8G8B8A8_UNORM = 0,
	FYUU_PIXEL_FORMAT_R8G8B8A8_SRGB = 1,
	FYUU_PIXEL_FORMAT_B8G8R8A8_SRGB = 2,
	FYUU_PIXEL_FORMAT_R16G16B16A16_FLOAT = 3
} Fyuu_PixelFormat;

/**
 * \~english
 * @brief Floating-point vertex attribute independent of any asset field names.
 * \~chinese
 * @brief 独立于资源字段名称的浮点顶点属性。
 * \~
 */
typedef struct Fyuu_RenderVertexAttribute {
	uint32_t location;
	uint32_t offset;
	uint32_t components; /**<
	 * \~english
	 * One to four 32-bit floating-point components.
	 * \~chinese
	 * 一至四个 32 位浮点分量。
	 * \~
	 */
} Fyuu_RenderVertexAttribute;
/**
 * \~english
 * @brief Explicit sampled-image format; never inferred from a source filename.
 * \~chinese
 * @brief 显式采样图像格式，由调用方指定。
 * \~
 */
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
/**
 * \~english
 * @brief Tightly packed mip range within an explicit texture payload.
 * \~chinese
 * @brief 显式纹理数据中紧密排列的 mip 范围。
 * \~
 */
typedef struct Fyuu_RenderMip {
	uint32_t width;
	uint32_t height;
	size_t offset;
	size_t size;
} Fyuu_RenderMip;
/**
 * \~english
 * @brief One explicit group-zero texture/sampler binding; borrowed only during decoding.
 * \~chinese
 * @brief 一个显式组零纹理采样器绑定，仅在解码时借用。
 * \~
 */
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
/**
 * \~english
 * @brief Explicit hierarchy node; name is an optional non-unique label, matrices are row-major affine transforms.
 * \~chinese
 * @brief 显式层级节点，name 是可选且可重复的标签，矩阵为行主序仿射变换。
 * \~
 */
typedef struct Fyuu_RenderSkeletonNode {
	Fyuu_StringView name;
	int64_t parent; /**<
	 * \~english
	 * -1 for a root; otherwise an index in the submitted node table.
	 * \~chinese
	 * 根节点填 -1，否则填写提交的节点表中的索引。
	 * \~
	 */
	float local_bind[16];
} Fyuu_RenderSkeletonNode;
/**
 * \~english
 * @brief Mesh-local joint mapping into the submitted hierarchy.
 * \~chinese
 * @brief 从网格局部关节映射到提交的层级。
 * \~
 */
typedef struct Fyuu_RenderJoint {
	uint32_t node;
	float inverse_bind[16];
} Fyuu_RenderJoint;
/**
 * \~english
 * @brief Explicit linear-blend deformation; all streams are borrowed during Decode.
 * @note Joint indices are mesh-local. Streams have vertex_count * influences entries.
 * Position and normal are float3 fields at the supplied byte offsets; UINT32_MAX disables normals.
 * A zero-influence skin applies the node transform rigidly.
 * \~chinese
 * @brief 显式线性混合变形。所有数据流仅在 Decode 期间借用。
 * @note 关节索引使用网格局部编号。各流包含 vertex_count * influences 项。位置和法线是位于指定字节偏移的 float3 字段，UINT32_MAX 表示禁用法线。
 * 影响数为零时对蒙皮刚性应用节点变换。
 * \~
 */
typedef struct Fyuu_RenderSkin {
	uint32_t node; /**<
	 * \~english
	 * UINT32_MAX uses identity for rigid/zero-weight vertices.
	 * \~chinese
	 * 刚性或零权重顶点使用 UINT32_MAX 时采用恒等变换。
	 * \~
	 */
	uint32_t position_offset;
	uint32_t normal_offset;
	uint32_t influences;
	uint32_t const* joint_indices;
	float const* weights;
	size_t entry_count;
	Fyuu_RenderJoint const* joints;
	size_t joint_count;
} Fyuu_RenderSkin;
/**
 * \~english
 * @brief Complete geometry and shader description for one triangle-list draw.
 * \~chinese
 * @brief 一次三角形列表绘制的完整几何和着色器描述。
 * \~
 */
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
	bool world_lights; /**<
	 * \~english
	 * Opts into Runtime's documented dynamic-light uniform/buffer ABI.
	 * \~chinese
	 * 启用 Runtime 文档定义的动态灯光 uniform 与缓冲区 ABI。
	 * \~
	 */
	Fyuu_RenderTexture const* textures;
	size_t texture_count;
	Fyuu_RenderSkin const* skin; /**<
	 * \~english
	 * Optional explicit deformation contract.
	 * \~chinese
	 * 可选的显式变形约定。
	 * \~
	 */
} Fyuu_RenderPrimitive;
/**
 * \~english
 * @brief Typed drawing description; ownership and submission interfaces are not yet defined.
 * \~chinese
 * @brief 类型化绘制描述，所有权和提交接口尚未定义。
 * \~
 */
typedef struct Fyuu_RenderData {
	Fyuu_RenderPrimitive const* primitives;
	size_t primitive_count;
	Fyuu_RenderSkeletonNode const* nodes;
	size_t node_count;
} Fyuu_RenderData;
