using System;
using System.CodeDom.Compiler;
using System.Diagnostics;
using System.Diagnostics.CodeAnalysis;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

[assembly: GeneratedCode("ClangSharp", "23.1.5.0")]

namespace FyuuStudio.Interop;

internal enum Fyuu_ConfigurationType
{
	FYUU_CONFIGURATION_LOG = 1,
	FYUU_CONFIGURATION_GEOMETRY_UV = 2,
	FYUU_CONFIGURATION_GEOMETRY_COLORS = 3,
	FYUU_CONFIGURATION_GEOMETRY_TANGENTS = 4,
	FYUU_CONFIGURATION_PHYSICS = 6,
	FYUU_CONFIGURATION_ANIMATION = 7,
	FYUU_CONFIGURATION_SCRIPT = 8,
}

internal unsafe partial struct Fyuu_StringView
{
	[NativeTypeName("const char *")]
	public sbyte* str;

	[NativeTypeName("size_t")]
	public nuint len;
}

internal unsafe partial struct Fyuu_ErrorBuffer
{
	[NativeTypeName("char *")]
	public sbyte* data;

	[NativeTypeName("size_t")]
	public nuint capacity;

	[NativeTypeName("size_t")]
	public nuint length;
}

internal partial struct Fyuu_Version
{
	[NativeTypeName("uint8_t")]
	public byte variant;

	[NativeTypeName("uint8_t")]
	public byte major;

	[NativeTypeName("uint8_t")]
	public byte minor;

	[NativeTypeName("uint8_t")]
	public byte patch;
}

internal enum Fyuu_Result
{
	FYUU_RESULT_SUCCESS = 0,
	FYUU_RESULT_INVALID_ARGUMENT = 1,
	FYUU_RESULT_LOGIC_ERROR = 2,
	FYUU_RESULT_BAD_ALLOC = 5,
	FYUU_RESULT_RUNTIME_ERROR = 9,
	FYUU_RESULT_OUT_OF_RANGE = 10,
	FYUU_RESULT_LENGTH_ERROR = 11,
	FYUU_RESULT_DOMAIN_ERROR = 12,
	FYUU_RESULT_OVERFLOW_ERROR = 13,
	FYUU_RESULT_UNDERFLOW_ERROR = 14,
	FYUU_RESULT_RANGE_ERROR = 15,
	FYUU_RESULT_SYSTEM_ERROR = 16,
	FYUU_RESULT_EXCEPTION = 17,
	FYUU_RESULT_UNKNOWN_ERROR = 255,
}

internal enum Fyuu_PhysicsMotion
{
	FYUU_PHYSICS_STATIC = 0,
	FYUU_PHYSICS_KINEMATIC = 1,
	FYUU_PHYSICS_DYNAMIC = 2,
}

internal enum Fyuu_ColliderType
{
	FYUU_COLLIDER_BOX = 0,
	FYUU_COLLIDER_SPHERE = 1,
	FYUU_COLLIDER_CAPSULE = 2,
}

internal partial struct Fyuu_Collider
{
	public Fyuu_ColliderType type;

	[NativeTypeName("__AnonymousRecord_fyuu_types_L403_C2")]
	public _Anonymous_e__Union Anonymous;

	[UnscopedRef]
	internal Span<float> box_half_extents
	{
		get
		{
			return Anonymous.box_half_extents;
		}
	}

	[UnscopedRef]
	internal ref float sphere_radius
	{
		get
		{
			return ref Anonymous.sphere_radius;
		}
	}

	[UnscopedRef]
	internal ref _Anonymous_e__Union._capsule_e__Struct capsule
	{
		get
		{
			return ref Anonymous.capsule;
		}
	}

	[StructLayout(LayoutKind.Explicit)]
	internal partial struct _Anonymous_e__Union
	{
		[FieldOffset(0)]
		[NativeTypeName("float[3]")]
		public _box_half_extents_e__FixedBuffer box_half_extents;

		[FieldOffset(0)]
		public float sphere_radius;

		[FieldOffset(0)]
		[NativeTypeName("__AnonymousRecord_fyuu_types_L418_C3")]
		public _capsule_e__Struct capsule;

		internal partial struct _capsule_e__Struct
		{
			public float radius;

			public float half_height;
		}

		[InlineArray(3)]
		public partial struct _box_half_extents_e__FixedBuffer
		{
			public float e0;
		}
	}
}

internal partial struct Fyuu_RigidBodyDescriptor
{
	public Fyuu_PhysicsMotion motion;

	public Fyuu_Collider collider;

	public float mass;

	public float friction;

	public float restitution;

	public float gravity_factor;

	[NativeTypeName("_Bool")]
	public byte lock_rotation;
}

internal enum Fyuu_RenderBackend
{
	FYUU_RENDER_BACKEND_DEFAULT = 0,
	FYUU_RENDER_BACKEND_D3D12 = 1,
	FYUU_RENDER_BACKEND_VULKAN = 2,
	FYUU_RENDER_BACKEND_OPENGL = 3,
	FYUU_RENDER_BACKEND_WEBGPU = 4,
	FYUU_RENDER_BACKEND_METAL = 5,
}

internal partial struct Fyuu_World
{
}

internal partial struct Fyuu_PlacedStaticGeometry
{
}

internal partial struct Fyuu_PlacedDynamicGeometry
{
}

internal partial struct Fyuu_PlacedCamera
{
}

internal partial struct Fyuu_PlacedLight
{
}

internal enum Fyuu_LightType
{
	FYUU_LIGHT_DIRECTIONAL = 0,
	FYUU_LIGHT_POINT = 1,
	FYUU_LIGHT_SPOT = 2,
}

internal partial struct Fyuu_LightSource
{
	public Fyuu_LightType type;

	[NativeTypeName("float[3]")]
	public _color_e__FixedBuffer color;

	public float intensity;

	public float range;

	public float inner_angle;

	public float outer_angle;

	[InlineArray(3)]
	public partial struct _color_e__FixedBuffer
	{
		public float e0;
	}
}

internal enum Fyuu_ProjectionType
{
	FYUU_PROJECTION_PERSPECTIVE = 0,
	FYUU_PROJECTION_ORTHOGRAPHIC = 1,
}

internal partial struct Fyuu_Camera
{
	[NativeTypeName("float[3]")]
	public _position_e__FixedBuffer position;

	[NativeTypeName("float[4]")]
	public _rotation_e__FixedBuffer rotation;

	public Fyuu_ProjectionType projection;

	public float vertical_field_of_view;

	public float orthographic_vertical_size;

	public float near_plane;

	public float far_plane;

	[InlineArray(3)]
	public partial struct _position_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(4)]
	public partial struct _rotation_e__FixedBuffer
	{
		public float e0;
	}
}

internal enum Fyuu_SurfaceSystem
{
	FYUU_SURFACE_WIN32 = 0,
	FYUU_SURFACE_X11 = 1,
	FYUU_SURFACE_WAYLAND = 2,
	FYUU_SURFACE_ANDROID = 3,
	FYUU_SURFACE_METAL = 4,
}

internal partial struct Fyuu_SurfaceTarget
{
	public Fyuu_SurfaceSystem system;

	[NativeTypeName("uintptr_t")]
	public nuint surface;

	[NativeTypeName("uintptr_t")]
	public nuint display;

	[NativeTypeName("uint32_t")]
	public uint buffer_count;

	[NativeTypeName("_Bool")]
	public byte vertical_sync;
}

internal enum Fyuu_PixelFormat
{
	FYUU_PIXEL_FORMAT_R8G8B8A8_UNORM = 0,
	FYUU_PIXEL_FORMAT_R8G8B8A8_SRGB = 1,
	FYUU_PIXEL_FORMAT_B8G8R8A8_SRGB = 2,
	FYUU_PIXEL_FORMAT_R16G16B16A16_FLOAT = 3,
}

internal partial struct Fyuu_RenderVertexAttribute
{
	[NativeTypeName("uint32_t")]
	public uint location;

	[NativeTypeName("uint32_t")]
	public uint offset;

	[NativeTypeName("uint32_t")]
	public uint components;
}

internal enum Fyuu_TextureFormat
{
	FYUU_TEXTURE_RGBA8_UNORM,
	FYUU_TEXTURE_RGBA8_SRGB,
	FYUU_TEXTURE_BGRA8_SRGB,
	FYUU_TEXTURE_RGBA16_FLOAT,
	FYUU_TEXTURE_BC1_UNORM,
	FYUU_TEXTURE_BC1_SRGB,
	FYUU_TEXTURE_BC3_UNORM,
	FYUU_TEXTURE_BC3_SRGB,
	FYUU_TEXTURE_BC5_UNORM,
	FYUU_TEXTURE_RGBA32_FLOAT,
}

internal partial struct Fyuu_RenderMip
{
	[NativeTypeName("uint32_t")]
	public uint width;

	[NativeTypeName("uint32_t")]
	public uint height;

	[NativeTypeName("size_t")]
	public nuint offset;

	[NativeTypeName("size_t")]
	public nuint size;
}

internal unsafe partial struct Fyuu_RenderTexture
{
	[NativeTypeName("uint32_t")]
	public uint width;

	[NativeTypeName("uint32_t")]
	public uint height;

	public Fyuu_TextureFormat format;

	[NativeTypeName("const uint8_t *")]
	public byte* pixels;

	[NativeTypeName("size_t")]
	public nuint pixel_size;

	[NativeTypeName("const Fyuu_RenderMip *")]
	public Fyuu_RenderMip* mips;

	[NativeTypeName("size_t")]
	public nuint mip_count;

	[NativeTypeName("uint32_t")]
	public uint texture_slot;

	[NativeTypeName("uint32_t")]
	public uint sampler_slot;

	[NativeTypeName("_Bool")]
	public byte nearest;
}

internal partial struct Fyuu_RenderSkeletonNode
{
	public Fyuu_StringView name;

	[NativeTypeName("int64_t")]
	public long parent;

	[NativeTypeName("float[16]")]
	public _local_bind_e__FixedBuffer local_bind;

	[InlineArray(16)]
	public partial struct _local_bind_e__FixedBuffer
	{
		public float e0;
	}
}

internal partial struct Fyuu_RenderJoint
{
	[NativeTypeName("uint32_t")]
	public uint node;

	[NativeTypeName("float[16]")]
	public _inverse_bind_e__FixedBuffer inverse_bind;

	[InlineArray(16)]
	public partial struct _inverse_bind_e__FixedBuffer
	{
		public float e0;
	}
}

internal unsafe partial struct Fyuu_RenderSkin
{
	[NativeTypeName("uint32_t")]
	public uint node;

	[NativeTypeName("uint32_t")]
	public uint position_offset;

	[NativeTypeName("uint32_t")]
	public uint normal_offset;

	[NativeTypeName("uint32_t")]
	public uint influences;

	[NativeTypeName("const uint32_t *")]
	public uint* joint_indices;

	[NativeTypeName("const float *")]
	public float* weights;

	[NativeTypeName("size_t")]
	public nuint entry_count;

	[NativeTypeName("const Fyuu_RenderJoint *")]
	public Fyuu_RenderJoint* joints;

	[NativeTypeName("size_t")]
	public nuint joint_count;
}

internal unsafe partial struct Fyuu_RenderPrimitive
{
	[NativeTypeName("const uint8_t *")]
	public byte* vertices;

	[NativeTypeName("size_t")]
	public nuint vertex_size;

	[NativeTypeName("uint32_t")]
	public uint stride;

	[NativeTypeName("const Fyuu_RenderVertexAttribute *")]
	public Fyuu_RenderVertexAttribute* attributes;

	[NativeTypeName("size_t")]
	public nuint attribute_count;

	[NativeTypeName("const uint8_t *")]
	public byte* indices;

	[NativeTypeName("size_t")]
	public nuint index_size;

	[NativeTypeName("_Bool")]
	public byte indices_u16;

	public Fyuu_StringView shader_source;

	public Fyuu_StringView vertex_entry;

	public Fyuu_StringView fragment_entry;

	[NativeTypeName("_Bool")]
	public byte world_lights;

	[NativeTypeName("const Fyuu_RenderTexture *")]
	public Fyuu_RenderTexture* textures;

	[NativeTypeName("size_t")]
	public nuint texture_count;

	[NativeTypeName("const Fyuu_RenderSkin *")]
	public Fyuu_RenderSkin* skin;
}

internal unsafe partial struct Fyuu_RenderData
{
	[NativeTypeName("const Fyuu_RenderPrimitive *")]
	public Fyuu_RenderPrimitive* primitives;

	[NativeTypeName("size_t")]
	public nuint primitive_count;

	[NativeTypeName("const Fyuu_RenderSkeletonNode *")]
	public Fyuu_RenderSkeletonNode* nodes;

	[NativeTypeName("size_t")]
	public nuint node_count;
}

internal enum Fyuu_Subsystem
{
	FYUU_SUBSYSTEM_LOG = ((int)(1U << 0)),
	FYUU_SUBSYSTEM_PHYSICS = ((int)(1U << 1)),
	FYUU_SUBSYSTEM_ANIMATION = ((int)(1U << 2)),
	FYUU_SUBSYSTEM_SCRIPT = ((int)(1U << 3)),
	FYUU_SUBSYSTEM_ASSET = ((int)(1U << 4)),
}

internal enum Fyuu_ScriptLanguage
{
	FYUU_SCRIPT_LANGUAGE_LUA = ((int)(1U << 0)),
	FYUU_SCRIPT_LANGUAGE_ANGELSCRIPT = ((int)(1U << 1)),
}

internal enum Fyuu_LogLevel
{
	FYUU_LOG_LEVEL_TRACE = 0,
	FYUU_LOG_LEVEL_DEBUG = 1,
	FYUU_LOG_LEVEL_INFO = 2,
	FYUU_LOG_LEVEL_WARNING = 3,
	FYUU_LOG_LEVEL_ERROR = 4,
	FYUU_LOG_LEVEL_FATAL = 5,
}

internal enum Fyuu_LogSource
{
	FYUU_LOG_SOURCE_LOG = 0,
	FYUU_LOG_SOURCE_RUNTIME = 1,
	FYUU_LOG_SOURCE_RHI = 2,
}

internal partial struct Fyuu_LogChannelOptions
{
	public Fyuu_LogSource source;

	public Fyuu_StringView path;

	public Fyuu_LogLevel minimum;

	[NativeTypeName("size_t")]
	public nuint file_bytes;

	[NativeTypeName("size_t")]
	public nuint backups;

	[NativeTypeName("_Bool")]
	public byte console;
}

internal unsafe partial struct Fyuu_LogOptions
{
	public Fyuu_ConfigurationType type;

	[NativeTypeName("const void *")]
	public void* next;

	[NativeTypeName("const Fyuu_LogChannelOptions *")]
	public Fyuu_LogChannelOptions* channels;

	[NativeTypeName("size_t")]
	public nuint channel_count;
}

internal unsafe partial struct Fyuu_ScriptOptions
{
	public Fyuu_ConfigurationType type;

	[NativeTypeName("const void *")]
	public void* next;

	[NativeTypeName("uint32_t")]
	public uint languages;

	public Fyuu_StringView lua_module_search_path;

	public Fyuu_StringView lua_native_module_search_path;
}

internal unsafe partial struct Fyuu_PhysicsOptions
{
	public Fyuu_ConfigurationType type;

	[NativeTypeName("const void *")]
	public void* next;

	public float update_frequency;
}

internal unsafe partial struct Fyuu_AnimationOptions
{
	public Fyuu_ConfigurationType type;

	[NativeTypeName("const void *")]
	public void* next;

	public float update_frequency;
}

internal unsafe partial struct Fyuu_RuntimeDescriptor
{
	public Fyuu_StringView application_name;

	public Fyuu_Version application_version;

	[NativeTypeName("uint32_t")]
	public uint subsystems;

	[NativeTypeName("const void *")]
	public void* next;
}

internal partial struct Fyuu_Runtime
{
}

internal partial struct Fyuu_Renderer
{
}

internal enum Fyuu_DeviceSelectionPolicy
{
	FYUU_DEVICE_SELECTION_PREFER_PERFORMANCE = 0,
	FYUU_DEVICE_SELECTION_PREFER_INTEGRATED = 1,
	FYUU_DEVICE_SELECTION_MOST_DEDICATED_MEMORY = 2,
	FYUU_DEVICE_SELECTION_MOST_FEATURES = 3,
	FYUU_DEVICE_SELECTION_PREFER_VENDOR = 4,
	FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES = 5,
}

internal partial struct Fyuu_DeviceCapabilities
{
	[NativeTypeName("_Bool")]
	public byte mesh_shader;

	[NativeTypeName("_Bool")]
	public byte task_shader;

	[NativeTypeName("_Bool")]
	public byte ray_tracing_pipeline;

	[NativeTypeName("_Bool")]
	public byte acceleration_structure;
}

internal partial struct Fyuu_DeviceSelection
{
	public Fyuu_DeviceSelectionPolicy policy;

	[NativeTypeName("__AnonymousRecord_fyuu_render_L102_C2")]
	public _Anonymous_e__Union Anonymous;

	[UnscopedRef]
	internal ref uint vendor_id
	{
		get
		{
			return ref Anonymous.vendor_id;
		}
	}

	[UnscopedRef]
	internal ref Fyuu_DeviceCapabilities required
	{
		get
		{
			return ref Anonymous.required;
		}
	}

	[StructLayout(LayoutKind.Explicit)]
	internal partial struct _Anonymous_e__Union
	{
		[FieldOffset(0)]
		[NativeTypeName("uint32_t")]
		public uint vendor_id;

		[FieldOffset(0)]
		public Fyuu_DeviceCapabilities required;
	}
}

internal partial struct Fyuu_RenderOutput
{
}

internal partial struct Fyuu_RenderOperation
{
}

internal unsafe partial struct Fyuu_RenderOutputDescriptor
{
	[NativeTypeName("uint32_t")]
	public uint width;

	[NativeTypeName("uint32_t")]
	public uint height;

	[NativeTypeName("const Fyuu_SurfaceTarget *")]
	public Fyuu_SurfaceTarget* window;

	[NativeTypeName("float[4]")]
	public _clear_e__FixedBuffer clear;

	public Fyuu_TextureFormat color_format;

	[InlineArray(4)]
	public partial struct _clear_e__FixedBuffer
	{
		public float e0;
	}
}

internal unsafe partial struct Fyuu_RenderView
{
	[NativeTypeName("uint64_t")]
	public ulong camera_id;

	[NativeTypeName("const Fyuu_RenderOutput *")]
	public Fyuu_RenderOutput* output;

	public float x;

	public float y;

	public float width;

	public float height;

	[NativeTypeName("uint8_t *")]
	public byte* readback;

	[NativeTypeName("size_t")]
	public nuint readback_size;
}

internal partial struct Fyuu_RenderResult
{
	[NativeTypeName("size_t")]
	public nuint rendered_views;

	[NativeTypeName("size_t")]
	public nuint rendered_outputs;
}

internal partial struct Fyuu_Material
{
}

internal partial struct Fyuu_WorldData
{
}

internal partial struct Fyuu_WorldSerialization
{
}

internal unsafe partial struct Fyuu_TextureDescriptor
{
	[NativeTypeName("uint32_t")]
	public uint width;

	[NativeTypeName("uint32_t")]
	public uint height;

	public Fyuu_TextureFormat format;

	[NativeTypeName("const uint8_t *")]
	public byte* pixels;

	[NativeTypeName("size_t")]
	public nuint pixel_size;

	[NativeTypeName("uint32_t")]
	public uint mip_levels;
}

internal enum Fyuu_EnvironmentKind
{
	FYUU_ENVIRONMENT_HEMISPHERE = 0,
	FYUU_ENVIRONMENT_IMAGE = 1,
}

internal partial struct Fyuu_HemisphereEnvironment
{
	[NativeTypeName("float[3]")]
	public _sky_radiance_e__FixedBuffer sky_radiance;

	[NativeTypeName("float[3]")]
	public _ground_radiance_e__FixedBuffer ground_radiance;

	[InlineArray(3)]
	public partial struct _sky_radiance_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _ground_radiance_e__FixedBuffer
	{
		public float e0;
	}
}

internal partial struct Fyuu_ImageEnvironment
{
	public Fyuu_TextureDescriptor radiance;

	public float intensity;

	public float rotation;
}

internal partial struct Fyuu_Environment
{
	public Fyuu_EnvironmentKind kind;

	[NativeTypeName("__AnonymousRecord_fyuu_world_L255_C5")]
	public _Anonymous_e__Union Anonymous;

	[UnscopedRef]
	internal ref Fyuu_HemisphereEnvironment hemisphere
	{
		get
		{
			return ref Anonymous.hemisphere;
		}
	}

	[UnscopedRef]
	internal ref Fyuu_ImageEnvironment image
	{
		get
		{
			return ref Anonymous.image;
		}
	}

	[StructLayout(LayoutKind.Explicit)]
	internal partial struct _Anonymous_e__Union
	{
		[FieldOffset(0)]
		public Fyuu_HemisphereEnvironment hemisphere;

		[FieldOffset(0)]
		public Fyuu_ImageEnvironment image;
	}
}

internal partial struct Fyuu_WorldDescriptor
{
	[NativeTypeName("float[3]")]
	public _gravity_e__FixedBuffer gravity;

	public Fyuu_Environment environment;

	public float chunk_size;

	[InlineArray(3)]
	public partial struct _gravity_e__FixedBuffer
	{
		public float e0;
	}
}

internal enum Fyuu_GeometryTopology
{
	FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_LIST = 0,
	FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_STRIP = 1,
	FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_FAN = 2,
}

internal unsafe partial struct Fyuu_GeometryUV
{
	public Fyuu_ConfigurationType type;

	[NativeTypeName("const void *")]
	public void* next;

	[NativeTypeName("const float (*)[2]")]
	public float* uv;
}

internal unsafe partial struct Fyuu_GeometryColors
{
	public Fyuu_ConfigurationType type;

	[NativeTypeName("const void *")]
	public void* next;

	[NativeTypeName("const float (*)[4]")]
	public float* colors;
}

internal unsafe partial struct Fyuu_GeometryTangents
{
	public Fyuu_ConfigurationType type;

	[NativeTypeName("const void *")]
	public void* next;

	[NativeTypeName("const float (*)[3]")]
	public float* model_tangents;

	[NativeTypeName("const float *")]
	public float* bitangent_signs;
}

internal unsafe partial struct Fyuu_Geometry
{
	[NativeTypeName("const float (*)[3]")]
	public float* model_positions;

	[NativeTypeName("const float (*)[3]")]
	public float* model_normals;

	[NativeTypeName("size_t")]
	public nuint vertex_count;

	public Fyuu_GeometryTopology topology;

	[NativeTypeName("const void *")]
	public void* next;
}

internal enum Fyuu_GeometryAttribute
{
	FYUU_GEOMETRY_ATTRIBUTE_POSITION = 0,
	FYUU_GEOMETRY_ATTRIBUTE_NORMAL = 1,
	FYUU_GEOMETRY_ATTRIBUTE_UV = 2,
	FYUU_GEOMETRY_ATTRIBUTE_COLOR = 3,
	FYUU_GEOMETRY_ATTRIBUTE_TANGENT = 4,
	FYUU_GEOMETRY_ATTRIBUTE_BITANGENT_SIGN = 5,
}

internal unsafe partial struct Fyuu_DynamicGeometryDescriptor
{
	public Fyuu_Geometry geometry;

	[NativeTypeName("const uint32_t *")]
	public uint* indices;

	[NativeTypeName("size_t")]
	public nuint index_count;

	[NativeTypeName("size_t")]
	public nuint vertex_capacity;

	[NativeTypeName("size_t")]
	public nuint index_capacity;
}

internal partial struct Fyuu_Transform
{
	[NativeTypeName("float[3]")]
	public _position_e__FixedBuffer position;

	[NativeTypeName("float[4]")]
	public _rotation_e__FixedBuffer rotation;

	[NativeTypeName("float[3]")]
	public _scale_e__FixedBuffer scale;

	[InlineArray(3)]
	public partial struct _position_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(4)]
	public partial struct _rotation_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _scale_e__FixedBuffer
	{
		public float e0;
	}
}

internal unsafe partial struct Fyuu_LoadedPlacement
{
	[NativeTypeName("uint32_t")]
	public uint kind;

	public Fyuu_PlacedStaticGeometry* @object;

	public Fyuu_PlacedDynamicGeometry* dynamic_object;

	public Fyuu_PlacedCamera* camera;

	public Fyuu_PlacedLight* light;

	public Fyuu_Transform transform;

	public Fyuu_Camera camera_data;

	public Fyuu_LightSource light_data;

	[NativeTypeName("_Bool")]
	public byte visible;

	[NativeTypeName("_Bool")]
	public byte active;
}

internal partial struct Fyuu_Texture
{
}

internal enum Fyuu_AddressMode
{
	FYUU_ADDRESS_REPEAT,
	FYUU_ADDRESS_CLAMP_TO_EDGE,
	FYUU_ADDRESS_MIRRORED_REPEAT,
}

internal enum Fyuu_FilterMode
{
	FYUU_FILTER_LINEAR,
	FYUU_FILTER_NEAREST,
}

internal partial struct Fyuu_SamplerDescriptor
{
	public Fyuu_AddressMode address_u;

	public Fyuu_AddressMode address_v;

	public Fyuu_AddressMode address_w;

	public Fyuu_FilterMode mag_filter;

	public Fyuu_FilterMode min_filter;

	public Fyuu_FilterMode mipmap_filter;

	[NativeTypeName("uint8_t")]
	public byte max_anisotropy;

	public float min_lod;

	public float max_lod;
}

internal unsafe partial struct Fyuu_MaterialTextureBinding
{
	[NativeTypeName("const Fyuu_Texture *")]
	public Fyuu_Texture* texture;

	[NativeTypeName("uint32_t")]
	public uint space;

	[NativeTypeName("uint32_t")]
	public uint texture_slot;

	[NativeTypeName("uint32_t")]
	public uint sampler_slot;

	[NativeTypeName("uint32_t")]
	public uint array_element;

	[NativeTypeName("_Bool")]
	public byte combined;

	public Fyuu_SamplerDescriptor sampler;
}

internal enum Fyuu_CullMode
{
	FYUU_CULL_NONE,
	FYUU_CULL_FRONT,
	FYUU_CULL_BACK,
}

internal enum Fyuu_MaterialStageKind
{
	FYUU_MATERIAL_VERTEX,
	FYUU_MATERIAL_MESH,
}

internal partial struct Fyuu_MaterialVertexStage
{
	public Fyuu_StringView entry;
}

internal partial struct Fyuu_MaterialMeshStage
{
	public Fyuu_StringView entry;

	public Fyuu_StringView task_entry;

	[NativeTypeName("uint32_t")]
	public uint triangles_per_group;
}

[StructLayout(LayoutKind.Explicit)]
internal partial struct Fyuu_MaterialGeometryStage
{
	[FieldOffset(0)]
	public Fyuu_MaterialVertexStage vertex;

	[FieldOffset(0)]
	public Fyuu_MaterialMeshStage mesh;
}

internal unsafe partial struct Fyuu_MaterialDescriptor
{
	public Fyuu_StringView shader_source;

	public Fyuu_StringView fragment_entry;

	[NativeTypeName("const Fyuu_GeometryAttribute *")]
	public Fyuu_GeometryAttribute* attributes;

	[NativeTypeName("size_t")]
	public nuint attribute_count;

	[NativeTypeName("const Fyuu_MaterialTextureBinding *")]
	public Fyuu_MaterialTextureBinding* textures;

	[NativeTypeName("size_t")]
	public nuint texture_count;

	public Fyuu_CullMode cull_mode;

	public Fyuu_MaterialStageKind stage_kind;

	public Fyuu_MaterialGeometryStage geometry_stage;
}

internal partial struct Fyuu_RigidBody
{
}

internal partial struct Fyuu_AnimationClip
{
}

internal partial struct Fyuu_AnimationPlayer
{
}

internal partial struct Fyuu_AnimationPose
{
}

internal partial struct Fyuu_AnimationBinding
{
}

internal partial struct Fyuu_GeometrySkinning
{
}

internal partial struct Fyuu_SkinningInfluence
{
	[NativeTypeName("uint32_t[4]")]
	public _joints_e__FixedBuffer joints;

	[NativeTypeName("float[4]")]
	public _weights_e__FixedBuffer weights;

	[InlineArray(4)]
	public partial struct _joints_e__FixedBuffer
	{
		public uint e0;
	}

	[InlineArray(4)]
	public partial struct _weights_e__FixedBuffer
	{
		public float e0;
	}
}

internal partial struct Fyuu_AnimationKeyframe
{
	public float time;

	public Fyuu_Transform transform;
}

internal unsafe partial struct Fyuu_AnimationTrack
{
	[NativeTypeName("const Fyuu_AnimationKeyframe *")]
	public Fyuu_AnimationKeyframe* keys;

	[NativeTypeName("size_t")]
	public nuint count;
}

internal partial struct Fyuu_AnimationIKLink
{
	[NativeTypeName("uint32_t")]
	public uint joint;

	[NativeTypeName("_Bool")]
	public byte limited;

	[NativeTypeName("float[3]")]
	public _minimum_e__FixedBuffer minimum;

	[NativeTypeName("float[3]")]
	public _maximum_e__FixedBuffer maximum;

	[InlineArray(3)]
	public partial struct _minimum_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _maximum_e__FixedBuffer
	{
		public float e0;
	}
}

internal unsafe partial struct Fyuu_AnimationJointConstraint
{
	[NativeTypeName("int32_t")]
	public int order;

	[NativeTypeName("int32_t")]
	public int append_parent;

	public float append_ratio;

	[NativeTypeName("_Bool")]
	public byte append_rotation;

	[NativeTypeName("_Bool")]
	public byte append_translation;

	[NativeTypeName("_Bool")]
	public byte append_local;

	[NativeTypeName("_Bool")]
	public byte after_physics;

	[NativeTypeName("float[3]")]
	public _fixed_axis_e__FixedBuffer fixed_axis;

	[NativeTypeName("int32_t")]
	public int ik_target;

	[NativeTypeName("uint32_t")]
	public uint iterations;

	public float angle_limit;

	[NativeTypeName("const Fyuu_AnimationIKLink *")]
	public Fyuu_AnimationIKLink* links;

	[NativeTypeName("size_t")]
	public nuint link_count;

	[InlineArray(3)]
	public partial struct _fixed_axis_e__FixedBuffer
	{
		public float e0;
	}
}

internal enum Fyuu_AnimationProperty
{
	FYUU_ANIMATION_MORPH_WEIGHT,
	FYUU_ANIMATION_IK_ENABLED,
	FYUU_ANIMATION_VISIBLE,
}

internal partial struct Fyuu_AnimationScalarKey
{
	public float time;

	public float value;
}

internal unsafe partial struct Fyuu_AnimationPropertyTrack
{
	public Fyuu_AnimationProperty property;

	[NativeTypeName("uint32_t")]
	public uint target;

	[NativeTypeName("const Fyuu_AnimationScalarKey *")]
	public Fyuu_AnimationScalarKey* keys;

	[NativeTypeName("size_t")]
	public nuint count;
}

internal partial struct Fyuu_AnimationMorphBone
{
	[NativeTypeName("uint32_t")]
	public uint joint;

	[NativeTypeName("float[3]")]
	public _position_e__FixedBuffer position;

	[NativeTypeName("float[4]")]
	public _rotation_e__FixedBuffer rotation;

	[InlineArray(3)]
	public partial struct _position_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(4)]
	public partial struct _rotation_e__FixedBuffer
	{
		public float e0;
	}
}

internal partial struct Fyuu_AnimationMorphGroup
{
	[NativeTypeName("uint32_t")]
	public uint morph;

	public float weight;
}

internal partial struct Fyuu_AnimationMorphVertex
{
	[NativeTypeName("uint32_t")]
	public uint morph;

	[NativeTypeName("uint32_t")]
	public uint vertex;

	[NativeTypeName("float[3]")]
	public _position_e__FixedBuffer position;

	[NativeTypeName("float[2]")]
	public _uv_e__FixedBuffer uv;

	[InlineArray(3)]
	public partial struct _position_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(2)]
	public partial struct _uv_e__FixedBuffer
	{
		public float e0;
	}
}

internal enum Fyuu_AnimationMorphType
{
	FYUU_MORPH_GROUP,
	FYUU_MORPH_VERTEX,
	FYUU_MORPH_BONE,
	FYUU_MORPH_UV,
	FYUU_MORPH_MATERIAL,
	FYUU_MORPH_UNSUPPORTED,
}

internal unsafe partial struct Fyuu_AnimationMorph
{
	public Fyuu_StringView name;

	public Fyuu_AnimationMorphType type;

	[NativeTypeName("const Fyuu_AnimationMorphBone *")]
	public Fyuu_AnimationMorphBone* bones;

	[NativeTypeName("size_t")]
	public nuint bone_count;

	[NativeTypeName("const Fyuu_AnimationMorphGroup *")]
	public Fyuu_AnimationMorphGroup* groups;

	[NativeTypeName("size_t")]
	public nuint group_count;
}

internal partial struct Fyuu_AnimationRigidBody
{
	[NativeTypeName("int32_t")]
	public int joint;

	[NativeTypeName("uint32_t")]
	public uint group;

	[NativeTypeName("uint32_t")]
	public uint mask;

	[NativeTypeName("uint32_t")]
	public uint shape;

	[NativeTypeName("uint32_t")]
	public uint motion;

	[NativeTypeName("float[3]")]
	public _size_e__FixedBuffer size;

	public Fyuu_Transform bind;

	public float mass;

	public float linear_damping;

	public float angular_damping;

	public float restitution;

	public float friction;

	[InlineArray(3)]
	public partial struct _size_e__FixedBuffer
	{
		public float e0;
	}
}

internal partial struct Fyuu_AnimationRigidJoint
{
	[NativeTypeName("uint32_t")]
	public uint first;

	[NativeTypeName("uint32_t")]
	public uint second;

	public Fyuu_Transform frame;

	[NativeTypeName("float[3]")]
	public _translation_min_e__FixedBuffer translation_min;

	[NativeTypeName("float[3]")]
	public _translation_max_e__FixedBuffer translation_max;

	[NativeTypeName("float[3]")]
	public _rotation_min_e__FixedBuffer rotation_min;

	[NativeTypeName("float[3]")]
	public _rotation_max_e__FixedBuffer rotation_max;

	[NativeTypeName("float[3]")]
	public _linear_spring_e__FixedBuffer linear_spring;

	[NativeTypeName("float[3]")]
	public _angular_spring_e__FixedBuffer angular_spring;

	[InlineArray(3)]
	public partial struct _translation_min_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _translation_max_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _rotation_min_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _rotation_max_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _linear_spring_e__FixedBuffer
	{
		public float e0;
	}

	[InlineArray(3)]
	public partial struct _angular_spring_e__FixedBuffer
	{
		public float e0;
	}
}

internal unsafe partial struct Fyuu_AnimationClipDescriptor
{
	public float duration;

	[NativeTypeName("const Fyuu_AnimationTrack *")]
	public Fyuu_AnimationTrack* tracks;

	[NativeTypeName("size_t")]
	public nuint count;

	[NativeTypeName("const int32_t *")]
	public int* parents;

	[NativeTypeName("const float (*)[16]")]
	public float* inverse_bind_matrices;

	[NativeTypeName("const Fyuu_Transform *")]
	public Fyuu_Transform* rest_pose;

	[NativeTypeName("const Fyuu_AnimationJointConstraint *")]
	public Fyuu_AnimationJointConstraint* constraints;

	[NativeTypeName("const Fyuu_AnimationPropertyTrack *")]
	public Fyuu_AnimationPropertyTrack* properties;

	[NativeTypeName("size_t")]
	public nuint property_count;

	[NativeTypeName("const Fyuu_AnimationMorph *")]
	public Fyuu_AnimationMorph* morphs;

	[NativeTypeName("size_t")]
	public nuint morph_count;

	[NativeTypeName("const Fyuu_AnimationRigidBody *")]
	public Fyuu_AnimationRigidBody* rigid_bodies;

	[NativeTypeName("size_t")]
	public nuint rigid_body_count;

	[NativeTypeName("const Fyuu_AnimationRigidJoint *")]
	public Fyuu_AnimationRigidJoint* rigid_joints;

	[NativeTypeName("size_t")]
	public nuint rigid_joint_count;

	[NativeTypeName("const float (*)[3]")]
	public float* gravity;
}

internal partial struct Fyuu_AnimationPlaybackOptions
{
	public float speed;

	[NativeTypeName("_Bool")]
	public byte loop;

	[NativeTypeName("_Bool")]
	public byte playing;

	[NativeTypeName("_Bool")]
	public byte physics;
}

internal static unsafe partial class NativeMethods
{
	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_CreateRuntime([NativeTypeName("const Fyuu_RuntimeDescriptor *")] Fyuu_RuntimeDescriptor* descriptor, Fyuu_Runtime** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_DestroyRuntime(Fyuu_Runtime* runtime, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RenderBackendIsBuiltIn(Fyuu_RenderBackend backend, [NativeTypeName("_Bool *")] bool* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RendererCreate(Fyuu_RenderBackend backend, [NativeTypeName("const Fyuu_DeviceSelection *")] Fyuu_DeviceSelection* selection, Fyuu_Renderer** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RendererDestroy(Fyuu_Renderer* renderer, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RendererGetBackend([NativeTypeName("const Fyuu_Renderer *")] Fyuu_Renderer* renderer, Fyuu_RenderBackend* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RendererCreateOutput(Fyuu_Renderer* renderer, [NativeTypeName("const Fyuu_RenderOutputDescriptor *")] Fyuu_RenderOutputDescriptor* descriptor, Fyuu_RenderOutput** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RenderOutputDestroy(Fyuu_RenderOutput* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RendererRender(Fyuu_Renderer* renderer, [NativeTypeName("const Fyuu_World *")] Fyuu_World* world, [NativeTypeName("const Fyuu_RenderView *")] Fyuu_RenderView* views, [NativeTypeName("size_t")] nuint count, [NativeTypeName("Fyuu_RenderCallback")] delegate* unmanaged[Cdecl]<Fyuu_RenderOperation*, void*, void> Complete, void* user_data, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RenderOperationGetResult(Fyuu_RenderOperation* operation, Fyuu_RenderResult* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RenderOperationDestroy(Fyuu_RenderOperation* operation, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometryGetID([NativeTypeName("const Fyuu_PlacedStaticGeometry *")] Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("uint64_t *")] ulong* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryGetID([NativeTypeName("const Fyuu_PlacedDynamicGeometry *")] Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("uint64_t *")] ulong* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightGetID([NativeTypeName("const Fyuu_PlacedLight *")] Fyuu_PlacedLight* @object, [NativeTypeName("uint64_t *")] ulong* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldSerialize([NativeTypeName("const Fyuu_World *")] Fyuu_World* world, [NativeTypeName("const uint8_t *")] byte* editor_data, [NativeTypeName("size_t")] nuint editor_size, [NativeTypeName("Fyuu_WorldSerializationCallback")] delegate* unmanaged[Cdecl]<Fyuu_WorldSerialization*, void*, void> Complete, void* user_data, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldSerializationGetResult(Fyuu_WorldSerialization* operation, Fyuu_WorldData** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldSerializationDestroy(Fyuu_WorldSerialization* operation, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldDataGetBytes([NativeTypeName("const Fyuu_WorldData *")] Fyuu_WorldData* data, [NativeTypeName("const uint8_t **")] byte** bytes, [NativeTypeName("size_t *")] nuint* size, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldDataDestroy(Fyuu_WorldData* data, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldDeserialize([NativeTypeName("const uint8_t *")] byte* bytes, [NativeTypeName("size_t")] nuint size, [NativeTypeName("_Bool")] byte read_editor_data, Fyuu_World** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldTakeEditorData(Fyuu_World* world, Fyuu_WorldData** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldTakeLoadedPlacement(Fyuu_World* world, Fyuu_LoadedPlacement* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldCreate([NativeTypeName("const Fyuu_WorldDescriptor *")] Fyuu_WorldDescriptor* descriptor, Fyuu_World** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldDestroy(Fyuu_World* world, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldGetChunkSize([NativeTypeName("const Fyuu_World *")] Fyuu_World* world, float* size, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldGetGravity([NativeTypeName("const Fyuu_World *")] Fyuu_World* world, [NativeTypeName("float[3]")] float* gravity, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldGetEnvironment([NativeTypeName("const Fyuu_World *")] Fyuu_World* world, Fyuu_Environment* environment, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldSetGravity(Fyuu_World* world, [NativeTypeName("const float[3]")] float* gravity, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldSetEnvironment(Fyuu_World* world, [NativeTypeName("const Fyuu_Environment *")] Fyuu_Environment* environment, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldClear(Fyuu_World* world, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldPlaceCamera(Fyuu_World* world, Fyuu_PlacedCamera** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldPlaceLight(Fyuu_World* world, [NativeTypeName("const float[4]")] float* position, [NativeTypeName("const float[4]")] float* rotation, [NativeTypeName("const Fyuu_LightSource *")] Fyuu_LightSource* light, Fyuu_PlacedLight** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldPlaceStaticGeometry(Fyuu_World* world, [NativeTypeName("const Fyuu_Geometry *")] Fyuu_Geometry* geometry, [NativeTypeName("const Fyuu_Transform *")] Fyuu_Transform* transform, Fyuu_PlacedStaticGeometry** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldPlaceDynamicGeometry(Fyuu_World* world, [NativeTypeName("const Fyuu_DynamicGeometryDescriptor *")] Fyuu_DynamicGeometryDescriptor* descriptor, [NativeTypeName("const Fyuu_Transform *")] Fyuu_Transform* transform, Fyuu_PlacedDynamicGeometry** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldRemoveCamera(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraActivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraDeactivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraIsActive([NativeTypeName("const Fyuu_PlacedCamera *")] Fyuu_PlacedCamera* camera, [NativeTypeName("_Bool *")] bool* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraGetID([NativeTypeName("const Fyuu_PlacedCamera *")] Fyuu_PlacedCamera* camera, [NativeTypeName("uint64_t *")] ulong* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraSetPosition(Fyuu_PlacedCamera* camera, [NativeTypeName("const float[4]")] float* position, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraSetRotation(Fyuu_PlacedCamera* camera, [NativeTypeName("const float[4]")] float* rotation, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraSetProjection(Fyuu_PlacedCamera* camera, [NativeTypeName("const Fyuu_Camera *")] Fyuu_Camera* projection, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldRemoveLight(Fyuu_PlacedLight* light, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightSetPosition(Fyuu_PlacedLight* light, [NativeTypeName("const float[4]")] float* position, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightSetRotation(Fyuu_PlacedLight* light, [NativeTypeName("const float[4]")] float* rotation, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightSetLight(Fyuu_PlacedLight* light, [NativeTypeName("const Fyuu_LightSource *")] Fyuu_LightSource* source, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightSetEnabled(Fyuu_PlacedLight* light, [NativeTypeName("_Bool")] byte enabled, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldRemoveStaticGeometry(Fyuu_PlacedStaticGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometryGetPosition([NativeTypeName("const Fyuu_PlacedStaticGeometry *")] Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("float[4]")] float* position, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometrySetPosition(Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("const float[4]")] float* position, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometrySetRotation(Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("const float[4]")] float* rotation, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometrySetScale(Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("const float[3]")] float* scale, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometrySetVisible(Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("_Bool")] byte visible, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetGeometry(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const Fyuu_DynamicGeometryDescriptor *")] Fyuu_DynamicGeometryDescriptor* descriptor, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryRestoreInitialGeometry(Fyuu_PlacedDynamicGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldRemoveDynamicGeometry(Fyuu_PlacedDynamicGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryGetPosition([NativeTypeName("const Fyuu_PlacedDynamicGeometry *")] Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("float[4]")] float* position, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetPosition(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const float[4]")] float* position, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetRotation(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const float[4]")] float* rotation, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetScale(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const float[3]")] float* scale, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetVisible(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("_Bool")] byte visible, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryUpdateVertices(Fyuu_PlacedDynamicGeometry* @object, Fyuu_GeometryAttribute attribute, [NativeTypeName("const void *")] void* data, [NativeTypeName("size_t")] nuint byte_count, [NativeTypeName("size_t")] nuint first_vertex, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryUpdateIndices(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const uint32_t *")] uint* indices, [NativeTypeName("size_t")] nuint count, [NativeTypeName("size_t")] nuint first_index, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetVertexCount(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("size_t")] nuint count, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetIndexCount(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("size_t")] nuint count, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometrySetMaterial(Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("const Fyuu_Material *")] Fyuu_Material* material, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometryClearMaterial(Fyuu_PlacedStaticGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetMaterial(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const Fyuu_Material *")] Fyuu_Material* material, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryClearMaterial(Fyuu_PlacedDynamicGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_TextureCreate([NativeTypeName("const Fyuu_TextureDescriptor *")] Fyuu_TextureDescriptor* descriptor, Fyuu_Texture** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_TextureDestroy(Fyuu_Texture* texture, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_MaterialCreate([NativeTypeName("const Fyuu_MaterialDescriptor *")] Fyuu_MaterialDescriptor* descriptor, Fyuu_Material** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_MaterialDestroy(Fyuu_Material* material, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_WorldCreateRigidBody(Fyuu_World* world, [NativeTypeName("const Fyuu_RigidBodyDescriptor *")] Fyuu_RigidBodyDescriptor* descriptor, [NativeTypeName("const Fyuu_Transform *")] Fyuu_Transform* transform, Fyuu_RigidBody** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RigidBodyDestroy(Fyuu_RigidBody* body, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RigidBodyGetTransform([NativeTypeName("const Fyuu_RigidBody *")] Fyuu_RigidBody* body, Fyuu_Transform* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RigidBodySetTransform(Fyuu_RigidBody* body, [NativeTypeName("const Fyuu_Transform *")] Fyuu_Transform* transform, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RigidBodyGetLinearVelocity([NativeTypeName("const Fyuu_RigidBody *")] Fyuu_RigidBody* body, [NativeTypeName("float (*)[3]")] float** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_RigidBodySetLinearVelocity(Fyuu_RigidBody* body, [NativeTypeName("const float (*)[3]")] float** velocity, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometryCreateRigidBody(Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("const Fyuu_RigidBodyDescriptor *")] Fyuu_RigidBodyDescriptor* descriptor, Fyuu_RigidBody** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryCreateRigidBody(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const Fyuu_RigidBodyDescriptor *")] Fyuu_RigidBodyDescriptor* descriptor, Fyuu_RigidBody** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometryClearRigidBody(Fyuu_PlacedStaticGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryClearRigidBody(Fyuu_PlacedDynamicGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryGetSkinning([NativeTypeName("const Fyuu_PlacedDynamicGeometry *")] Fyuu_PlacedDynamicGeometry* @object, Fyuu_GeometrySkinning** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometryGetTransformAnimation([NativeTypeName("const Fyuu_PlacedStaticGeometry *")] Fyuu_PlacedStaticGeometry* @object, Fyuu_AnimationBinding** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryGetTransformAnimation([NativeTypeName("const Fyuu_PlacedDynamicGeometry *")] Fyuu_PlacedDynamicGeometry* @object, Fyuu_AnimationBinding** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraGetTransformAnimation([NativeTypeName("const Fyuu_PlacedCamera *")] Fyuu_PlacedCamera* @object, Fyuu_AnimationBinding** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightGetTransformAnimation([NativeTypeName("const Fyuu_PlacedLight *")] Fyuu_PlacedLight* @object, Fyuu_AnimationBinding** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryGetAnimation([NativeTypeName("const Fyuu_PlacedDynamicGeometry *")] Fyuu_PlacedDynamicGeometry* @object, Fyuu_AnimationBinding** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationBindingGetPlayer([NativeTypeName("const Fyuu_AnimationBinding *")] Fyuu_AnimationBinding* binding, Fyuu_AnimationPlayer** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometryGetTransform([NativeTypeName("const Fyuu_PlacedStaticGeometry *")] Fyuu_PlacedStaticGeometry* @object, Fyuu_Transform* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryGetTransform([NativeTypeName("const Fyuu_PlacedDynamicGeometry *")] Fyuu_PlacedDynamicGeometry* @object, Fyuu_Transform* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraGetTransform([NativeTypeName("const Fyuu_PlacedCamera *")] Fyuu_PlacedCamera* @object, Fyuu_Transform* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightGetTransform([NativeTypeName("const Fyuu_PlacedLight *")] Fyuu_PlacedLight* @object, Fyuu_Transform* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedStaticGeometrySetTransformAnimation(Fyuu_PlacedStaticGeometry* @object, [NativeTypeName("const Fyuu_AnimationBinding *")] Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetTransformAnimation(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const Fyuu_AnimationBinding *")] Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedCameraSetTransformAnimation(Fyuu_PlacedCamera* @object, [NativeTypeName("const Fyuu_AnimationBinding *")] Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedLightSetTransformAnimation(Fyuu_PlacedLight* @object, [NativeTypeName("const Fyuu_AnimationBinding *")] Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationClipCreate([NativeTypeName("const Fyuu_AnimationClipDescriptor *")] Fyuu_AnimationClipDescriptor* descriptor, Fyuu_AnimationClip** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationClipDestroy(Fyuu_AnimationClip* clip, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerCreate([NativeTypeName("const Fyuu_AnimationClip *")] Fyuu_AnimationClip* clip, [NativeTypeName("const Fyuu_AnimationPlaybackOptions *")] Fyuu_AnimationPlaybackOptions* options, Fyuu_AnimationPlayer** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerDestroy(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerPlay(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerPause(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerSetSpeed(Fyuu_AnimationPlayer* player, float speed, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerSeek(Fyuu_AnimationPlayer* player, float seconds, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerGetTime([NativeTypeName("const Fyuu_AnimationPlayer *")] Fyuu_AnimationPlayer* player, float* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerGetMorphWeight([NativeTypeName("const Fyuu_AnimationPlayer *")] Fyuu_AnimationPlayer* player, [NativeTypeName("uint32_t")] uint morph, float* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerGetPose([NativeTypeName("const Fyuu_AnimationPlayer *")] Fyuu_AnimationPlayer* player, Fyuu_AnimationPose** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerSetPoseOverride(Fyuu_AnimationPlayer* player, [NativeTypeName("uint32_t")] uint joint, [NativeTypeName("const Fyuu_Transform *")] Fyuu_Transform* transform, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPlayerClearPoseOverride(Fyuu_AnimationPlayer* player, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPoseGetCount([NativeTypeName("const Fyuu_AnimationPose *")] Fyuu_AnimationPose* pose, [NativeTypeName("size_t *")] nuint* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPoseGetJoint([NativeTypeName("const Fyuu_AnimationPose *")] Fyuu_AnimationPose* pose, [NativeTypeName("size_t")] nuint index, Fyuu_Transform* output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPoseCopyJoints([NativeTypeName("const Fyuu_AnimationPose *")] Fyuu_AnimationPose* pose, Fyuu_Transform* output, [NativeTypeName("size_t")] nuint count, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationPoseDestroy(Fyuu_AnimationPose* pose, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationBindingCreate([NativeTypeName("const Fyuu_AnimationPlayer *")] Fyuu_AnimationPlayer* player, [NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, Fyuu_AnimationBinding** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationBindingDestroy(Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_AnimationTransformBindingCreate([NativeTypeName("const Fyuu_AnimationPlayer *")] Fyuu_AnimationPlayer* player, [NativeTypeName("uint32_t")] uint track, Fyuu_AnimationBinding** output, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometrySetAnimation(Fyuu_PlacedDynamicGeometry* @object, [NativeTypeName("const Fyuu_AnimationBinding *")] Fyuu_AnimationBinding* binding, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_PlacedDynamicGeometryClearAnimation(Fyuu_PlacedDynamicGeometry* @object, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningGetCounts([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, [NativeTypeName("size_t *")] nuint* joints, [NativeTypeName("size_t *")] nuint* vertices, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningGetJoint([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, [NativeTypeName("size_t")] nuint index, Fyuu_StringView* name, [NativeTypeName("int32_t *")] int* parent, Fyuu_Transform* rest, float* inverse_bind, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningGetConstraint([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, [NativeTypeName("size_t")] nuint index, Fyuu_AnimationJointConstraint* output, Fyuu_AnimationIKLink* links, [NativeTypeName("size_t")] nuint capacity, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningGetDeformationCounts([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, [NativeTypeName("size_t *")] nuint* morphs, [NativeTypeName("size_t *")] nuint* vertices, [NativeTypeName("size_t *")] nuint* bodies, [NativeTypeName("size_t *")] nuint* joints, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningGetMorph([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, [NativeTypeName("size_t")] nuint index, Fyuu_AnimationMorph* output, Fyuu_AnimationMorphBone* bones, [NativeTypeName("size_t")] nuint bone_capacity, Fyuu_AnimationMorphGroup* groups, [NativeTypeName("size_t")] nuint group_capacity, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningCopyMorphVertices([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, Fyuu_AnimationMorphVertex* output, [NativeTypeName("size_t")] nuint count, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningCopyRigidBodies([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, Fyuu_AnimationRigidBody* output, [NativeTypeName("size_t")] nuint count, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningCopyRigidJoints([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, Fyuu_AnimationRigidJoint* output, [NativeTypeName("size_t")] nuint count, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningCopyInfluences([NativeTypeName("const Fyuu_GeometrySkinning *")] Fyuu_GeometrySkinning* skinning, Fyuu_SkinningInfluence* output, [NativeTypeName("size_t")] nuint count, Fyuu_ErrorBuffer* error);

	[DllImport("FyuuEngine", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
	public static extern Fyuu_Result Fyuu_GeometrySkinningDestroy(Fyuu_GeometrySkinning* skinning, Fyuu_ErrorBuffer* error);
}

/// <summary>Defines the type of a member as it was used in the native signature.</summary>
[AttributeUsage(AttributeTargets.Struct | AttributeTargets.Enum | AttributeTargets.Property | AttributeTargets.Field | AttributeTargets.Parameter | AttributeTargets.ReturnValue, AllowMultiple = false, Inherited = true)]
[Conditional("DEBUG")]
internal sealed partial class NativeTypeNameAttribute : Attribute
{
	private readonly string _name;

	/// <summary>Initializes a new instance of the <see cref="NativeTypeNameAttribute" /> class.</summary>
	/// <param name="name">The name of the type that was used in the native signature.</param>
	public NativeTypeNameAttribute(string name)
	{
		_name = name;
	}

	/// <summary>Gets the name of the type that was used in the native signature.</summary>
	public string Name => _name;
}

/// <summary>Defines the annotation found in a native declaration.</summary>
[AttributeUsage(AttributeTargets.Struct | AttributeTargets.Enum | AttributeTargets.Property | AttributeTargets.Field | AttributeTargets.Parameter | AttributeTargets.ReturnValue, AllowMultiple = true, Inherited = false)]
[Conditional("DEBUG")]
internal sealed partial class NativeAnnotationAttribute : Attribute
{
	private readonly string _annotation;

	/// <summary>Initializes a new instance of the <see cref="NativeAnnotationAttribute" /> class.</summary>
	/// <param name="annotation">The annotation that was used in the native declaration.</param>
	public NativeAnnotationAttribute(string annotation)
	{
		_annotation = annotation;
	}

	/// <summary>Gets the annotation that was used in the native declaration.</summary>
	public string Annotation => _annotation;
}
