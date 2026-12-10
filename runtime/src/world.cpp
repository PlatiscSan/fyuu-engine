#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cstring>
#include <string>

#include <limits>

#include <type_traits>

#include <array>

#include <variant>

#include <span>
#endif
#if defined(_WIN32)
#define NOMINMAX
#include <Windows.h>
#endif
#include "fyuu_render.h"
#include "fyuu_world.h"
#include "fyuu_physics.h"
#include "fyuu_animation.h"
#include "fyuu_material.h"
#include "fyuu_error.hpp"
#include "fyuu_async.hpp"
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
/** @brief The C ABI handle directly owns one native engine instance. */
typedef struct Fyuu_Runtime {
	fyuu_engine::Runtime value;
} Fyuu_Runtime;
extern Fyuu_Runtime* fyuu_active_runtime;
namespace {
	/** @brief Resolves the single instance owned by the C ABI facade. */
	fyuu_engine::Runtime& ActiveRuntime() {
		if (!fyuu_active_runtime) {
			throw std::invalid_argument{"No active engine instance"};
		}
		return fyuu_active_runtime->value;
	}
} // namespace
/** @brief The C ABI owns native inline storage because C callers cannot instantiate C++ module types. */
typedef struct Fyuu_World {
	fyuu_engine::World value;
	std::vector<fyuu_engine::PlacedStaticGeometry> loaded_objects{};
	std::vector<fyuu_engine::PlacedCamera> loaded_cameras{};
	std::vector<fyuu_engine::PlacedLight> loaded_lights{};
	std::vector<fyuu_engine::PlacedDynamicGeometry> loaded_dynamic_objects{};
	std::vector<std::byte> editor_data{};
	std::vector<fyuu_engine::PlacedTerrain> loaded_terrains{};
} Fyuu_World;
/** @brief C ABI isolation owns actual serialized bytes in one vector. */
typedef struct Fyuu_WorldData {
	std::vector<std::byte> value;
} Fyuu_WorldData;
namespace {
	/** @brief Converts the explicit C collider contract without inferring geometry or retaining the descriptor. */
	fyuu_engine::RigidBodyDescriptor PhysicsDescriptor(Fyuu_RigidBodyDescriptor const* descriptor) {
		fyuu_engine::RigidBodyDescriptor native;
		switch (descriptor->collider.type) {
			case FYUU_COLLIDER_SPHERE:
				native.shape = fyuu_engine::PhysicsSphere{descriptor->collider.sphere_radius};
				break;
			case FYUU_COLLIDER_BOX:
				native.shape = fyuu_engine::PhysicsBox{
				    {descriptor->collider.box_half_extents[0],
					 descriptor->collider.box_half_extents[1],
					 descriptor->collider.box_half_extents[2]}
				};
				break;
			case FYUU_COLLIDER_CAPSULE:
				native.shape = fyuu_engine::PhysicsCapsule{
				    descriptor->collider.capsule.radius,
				    descriptor->collider.capsule.half_height
				};
				break;
			default:
				throw std::invalid_argument{"Unknown physics collider"};
		}
		switch (descriptor->motion) {
			case FYUU_PHYSICS_STATIC:
				native.motion = fyuu_engine::PhysicsMotion::Static;
				break;
			case FYUU_PHYSICS_KINEMATIC:
				native.motion = fyuu_engine::PhysicsMotion::Kinematic;
				break;
			case FYUU_PHYSICS_DYNAMIC:
				native.motion = fyuu_engine::PhysicsMotion::Dynamic;
				break;
			default:
				throw std::invalid_argument{"Unknown physics motion"};
		}
		native.mass = descriptor->mass;
		native.friction = descriptor->friction;
		native.restitution = descriptor->restitution;
		native.gravity_factor = descriptor->gravity_factor;
		native.lock_rotation = descriptor->lock_rotation;
		return native;
	}
} // namespace
/** @brief Owns serialization bytes until the completed C operation is destroyed. */
typedef struct Fyuu_WorldSerialization : fyuu_engine::COperation {
	std::variant<std::monostate, std::vector<std::byte>, std::exception_ptr> result{};
	Fyuu_WorldSerializationCallback Complete;
} Fyuu_WorldSerialization;
/** @brief Starts encoding and delivers its operation exclusively through completion. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerialize(
    Fyuu_World const* world,
    uint8_t const* editor_data,
    size_t editor_size,
    Fyuu_WorldSerializationCallback Complete,
    void* user_data,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!world || !Complete || (!editor_data && editor_size)) {
			throw std::invalid_argument{"World and completion are required"};
		}
		auto editor = std::as_bytes(std::span{editor_data, editor_size});
		fyuu_engine::StartCOperation<Fyuu_WorldSerialization>(
		    world->value.Serialize(editor),
		    Complete,
		    user_data
		);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Transfers the completed byte buffer once without blocking. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerializationGetResult(
    Fyuu_WorldSerialization* operation,
    Fyuu_WorldData** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!operation || !output) {
			throw std::invalid_argument{"World serialization and result output are required"};
		}
		if (operation->consumed) {
			throw std::logic_error{"World serialization is already consumed"};
		}
		if (auto* failure = std::get_if<std::exception_ptr>(&operation->result)) {
			std::rethrow_exception(*failure);
		}
		*output =
		    new Fyuu_WorldData{std::move(std::get<std::vector<std::byte>>(operation->result))};
		operation->consumed = true;
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Releases a serialization operation received through completion. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSerializationDestroy(
    Fyuu_WorldSerialization* operation,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_WorldSerialization> owner{operation};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Borrows the vector's object representation without transferring ownership. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDataGetBytes(
    Fyuu_WorldData const* data,
    uint8_t const** bytes,
    size_t* size,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!data || !bytes || !size) {
			throw std::invalid_argument{"World data and view outputs are required"};
		}
		*bytes = reinterpret_cast<uint8_t const*>(data->value.data());
		*size = data->value.size();
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Ends the opaque data owner's lifetime through RAII. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldDataDestroy(Fyuu_WorldData* data, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_WorldData> owner{data};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Owns the loaded World and placements inline in the actual C handle type. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldDeserialize(
    uint8_t const* bytes,
    size_t size,
    bool read_editor_data,
    Fyuu_World** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!output || (!bytes && size)) {
			throw std::invalid_argument{"World bytes and output are required"};
		}
		auto loaded = ActiveRuntime().DeserializeWorld(
		    std::as_bytes(std::span{bytes, size}),
		    read_editor_data
		);
		*output = new Fyuu_World{
		    std::move(loaded.world),
		    std::move(loaded.objects),
		    std::move(loaded.cameras),
		    std::move(loaded.lights),
		    std::move(loaded.dynamic_objects),
		    std::move(loaded.editor_data),
		    std::move(loaded.terrains)
		};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldTakeEditorData(
    Fyuu_World* world,
    Fyuu_WorldData** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!world || !output) {
			throw std::invalid_argument{"World or editor data output is null"};
		}
		*output = world->editor_data.empty() ? nullptr :
		                                       new Fyuu_WorldData{std::move(world->editor_data)};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Owns the complete inline native renderable, not a separately allocated pointer wrapper. */
typedef struct Fyuu_PlacedStaticGeometry {
	fyuu_engine::PlacedStaticGeometry value;
} Fyuu_PlacedStaticGeometry;
/** @brief Owns the dynamic placement inline; its pending upload bytes are managed by the native object. */
typedef struct Fyuu_PlacedDynamicGeometry {
	fyuu_engine::PlacedDynamicGeometry value;
} Fyuu_PlacedDynamicGeometry;
/** @brief Owns complete inline light state for the C handle's lifetime. */
typedef struct Fyuu_PlacedLight {
	fyuu_engine::PlacedLight value;
} Fyuu_PlacedLight;
/** @brief Actual opaque owners use the same native value layout as the standalone simulation boundary. */
typedef struct Fyuu_RigidBody {
	fyuu_engine::RigidBody value;
} Fyuu_RigidBody;
/** @brief Creates a C body owner in the supplied World, converting the explicit C pose once. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldCreateRigidBody(
    Fyuu_World* world,
    Fyuu_RigidBodyDescriptor const* descriptor,
    Fyuu_Transform const* transform,
    Fyuu_RigidBody** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!world || !descriptor || !output) {
			throw std::invalid_argument{"World, body descriptor and output are required"};
		}
		auto native = PhysicsDescriptor(descriptor);
		if (transform) {
			if (transform->scale[0] != 1 || transform->scale[1] != 1 || transform->scale[2] != 1) {
				throw std::invalid_argument{"Physics transform requires unit scale"};
			}
			native.position =
			    {transform->position[0], transform->position[1], transform->position[2]};
			native.rotation = {
			    transform->rotation[0],
			    transform->rotation[1],
			    transform->rotation[2],
			    transform->rotation[3]
			};
		}
		*output = new Fyuu_RigidBody{world->value.CreateRigidBody(native)};
		return FYUU_RESULT_SUCCESS;
	});
}

typedef struct Fyuu_AnimationBinding {
	fyuu_engine::AnimationBinding value;
} Fyuu_AnimationBinding;
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetID(
    Fyuu_PlacedStaticGeometry const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or ID output is null"};
		}
		*output = object->value.GetID();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetID(
    Fyuu_PlacedDynamicGeometry const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or ID output is null"};
		}
		*output = object->value.GetID();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetID(
    Fyuu_PlacedLight const* object,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or ID output is null"};
		}
		*output = object->value.GetID();
		return FYUU_RESULT_SUCCESS;
	});
}
typedef struct Fyuu_GeometrySkinning {
	std::shared_ptr<fyuu_engine::GeometrySkinning const> value;
} Fyuu_GeometrySkinning;
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetSkinning(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_GeometrySkinning** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or skin output is null"};
		}
		auto value = object->value.GetAnimation().GetSkinning();
		*output = value ? new Fyuu_GeometrySkinning{std::move(value)} : nullptr;
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Owns complete inline camera state for the C handle's lifetime. */
typedef struct Fyuu_PlacedCamera {
	fyuu_engine::PlacedCamera value;
} Fyuu_PlacedCamera;
/** @brief Directly owns the immutable native texture source. */
typedef struct Fyuu_Texture {
	fyuu_engine::TextureDescriptor value;
} Fyuu_Texture;
/** @brief Directly owns a native material identity retained independently by placements. */
typedef struct Fyuu_Material {
	fyuu_engine::MaterialDescriptor value;
} Fyuu_Material;

LIB_API Fyuu_Result LIB_CALL Fyuu_WorldTakeLoadedPlacement(
    Fyuu_World* world,
    Fyuu_LoadedPlacement* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!world || !output) {
			throw std::invalid_argument{"World and placement output are required"};
		}
		Fyuu_LoadedPlacement result{};
		auto CopyTransform = [&](fyuu_engine::Transform const& transform) {
			std::ranges::copy(transform.position, result.transform.position);
			std::ranges::copy(transform.rotation, result.transform.rotation);
			std::ranges::copy(transform.scale, result.transform.scale);
		};
		if (!world->loaded_objects.empty()) {
			auto& value = world->loaded_objects.back();
			CopyTransform(value.GetTransform());
			result.visible = value.IsVisible();
			result.kind = 1;
			result.object = new Fyuu_PlacedStaticGeometry{std::move(value)};
			world->loaded_objects.pop_back();
		} else if (!world->loaded_dynamic_objects.empty()) {
			auto& value = world->loaded_dynamic_objects.back();
			CopyTransform(value.GetTransform());
			result.visible = value.IsVisible();
			result.kind = 2;
			result.dynamic_object = new Fyuu_PlacedDynamicGeometry{std::move(value)};
			world->loaded_dynamic_objects.pop_back();
		} else if (!world->loaded_cameras.empty()) {
			auto& value = world->loaded_cameras.back();
			auto camera = value.GetCamera();
			CopyTransform({camera.position, camera.rotation, {1, 1, 1}});
			std::ranges::copy(camera.position, result.camera_data.position);
			std::ranges::copy(camera.rotation, result.camera_data.rotation);
			std::visit(
			    [&](auto const& projection) {
				    using T = std::decay_t<decltype(projection)>;
				    if constexpr (!std::is_same_v<T, std::monostate>) {
					    result.camera_data.near_plane = projection.near_plane;
					    result.camera_data.far_plane = projection.far_plane;
					    if constexpr (std::is_same_v<T, fyuu_engine::PerspectiveProjection>) {
						    result.camera_data.projection = FYUU_PROJECTION_PERSPECTIVE;
						    result.camera_data.vertical_field_of_view = projection.field_of_view;
					    } else {
						    result.camera_data.projection = FYUU_PROJECTION_ORTHOGRAPHIC;
						    result.camera_data.orthographic_vertical_size =
						        projection.vertical_size;
					    }
				    }
			    },
			    camera.projection
			);
			result.active = value.IsActive();
			result.kind = 3;
			result.camera = new Fyuu_PlacedCamera{std::move(value)};
			world->loaded_cameras.pop_back();
		} else if (!world->loaded_lights.empty()) {
			auto& value = world->loaded_lights.back();
			CopyTransform({value.GetPosition(), value.GetRotation(), {1, 1, 1}});
			auto light = value.GetLight();
			std::ranges::copy(light.color, result.light_data.color);
			std::visit(
			    [&](auto const& emission) {
				    using T = std::decay_t<decltype(emission)>;
				    result.light_data.intensity = emission.intensity;
				    if constexpr (std::is_same_v<T, fyuu_engine::DirectionalEmission>) {
					    result.light_data.type = FYUU_LIGHT_DIRECTIONAL;
				    } else {
					    result.light_data.range = emission.range;
					    if constexpr (std::is_same_v<T, fyuu_engine::SpotEmission>) {
						    result.light_data.type = FYUU_LIGHT_SPOT;
						    result.light_data.inner_angle = emission.inner_angle;
						    result.light_data.outer_angle = emission.outer_angle;
					    } else {
						    result.light_data.type = FYUU_LIGHT_POINT;
					    }
				    }
			    },
			    light.source
			);
			result.visible = value.IsEnabled();
			result.kind = 4;
			result.light = new Fyuu_PlacedLight{std::move(value)};
			world->loaded_lights.pop_back();
		}
		*output = result;
		return FYUU_RESULT_SUCCESS;
	});
}

namespace {
	/** @brief Copies an explicitly sized UTF-8 shader string without accepting a null nonempty view. */
	std::string MaterialString(Fyuu_StringView value) {
		if (!value.str && value.len) {
			throw std::invalid_argument{"Material string is null"};
		}
		return {value.str ? value.str : "", value.len};
	}
	/** @brief Converts supported C texture wrapping values without depending on enum layouts. */
	fyuu_engine::AddressMode Address(Fyuu_AddressMode value) {
		switch (value) {
			case FYUU_ADDRESS_REPEAT:
				return fyuu_engine::AddressMode::Repeat;
			case FYUU_ADDRESS_CLAMP_TO_EDGE:
				return fyuu_engine::AddressMode::ClampToEdge;
			case FYUU_ADDRESS_MIRRORED_REPEAT:
				return fyuu_engine::AddressMode::MirroredRepeat;
			default:
				throw std::invalid_argument{"Invalid texture address mode"};
		}
	}
	/** @brief Converts supported filtering values without depending on enum layouts. */
	fyuu_engine::FilterMode Filter(Fyuu_FilterMode value) {
		switch (value) {
			case FYUU_FILTER_LINEAR:
				return fyuu_engine::FilterMode::Linear;
			case FYUU_FILTER_NEAREST:
				return fyuu_engine::FilterMode::Nearest;
			default:
				throw std::invalid_argument{"Invalid texture filter"};
		}
	}
	/** @brief Rejects a null C handle before accessing its native inline value. */
	template <class Handle> auto* Native(Handle* handle) {
		if (!handle) {
			throw std::invalid_argument{"Handle is null"};
		}
		return &handle->value;
	}
	/** @brief Borrows a required C float3 as a fixed-extent view. */
	std::span<float const, 3> Vector(float const* value) {
		if (!value) {
			throw std::invalid_argument{"Vector is null"};
		}
		return std::span<float const, 3>{value, 3};
	}
	/** @brief Checks the affine coordinate before converting a placement position. */
	std::span<float const, 3> Position(float const* value) {
		if (!value || value[3] != 1) {
			throw std::invalid_argument{"Position requires an affine point (x,y,z,1)"};
		}
		return Vector(value);
	}
	/** @brief Borrows a required x,y,z,w quaternion as a fixed-extent view. */
	std::span<float const, 4> Rotation(float const* value) {
		if (!value) {
			throw std::invalid_argument{"Rotation is null"};
		}
		return std::span<float const, 4>{value, 4};
	}
	/** @brief Selects one typed native emission from the C discriminant. */
	fyuu_engine::LightSource Light(Fyuu_LightSource const* source) {
		if (!source) {
			throw std::invalid_argument{"Light is null"};
		}
		fyuu_engine::Vector3 const color{source->color[0], source->color[1], source->color[2]};
		switch (source->type) {
			case FYUU_LIGHT_DIRECTIONAL:
				return {color, fyuu_engine::DirectionalEmission{source->intensity}};
			case FYUU_LIGHT_POINT:
				return {color, fyuu_engine::PointEmission{source->intensity, source->range}};
			case FYUU_LIGHT_SPOT:
				return {
				    color,
				    fyuu_engine::SpotEmission{
				        source->intensity,
				        source->range,
				        source->inner_angle,
				        source->outer_angle
				    }
				};
			default:
				throw std::invalid_argument{"Unknown light type"};
		}
	}
	/** @brief Converts only the selected C projection alternative. */
	fyuu_engine::CameraProjection Projection(Fyuu_Camera const* projection) {
		if (!projection) {
			throw std::invalid_argument{"Projection is null"};
		}
		switch (projection->projection) {
			case FYUU_PROJECTION_PERSPECTIVE:
				return fyuu_engine::PerspectiveProjection{
				    projection->vertical_field_of_view,
				    projection->near_plane,
				    projection->far_plane
				};
			case FYUU_PROJECTION_ORTHOGRAPHIC:
				return fyuu_engine::OrthographicProjection{
				    projection->orthographic_vertical_size,
				    projection->near_plane,
				    projection->far_plane
				};
			default:
				throw std::invalid_argument{"Unknown projection type"};
		}
	}
	/** @brief Validates borrowed C arrays and the extension chain before creating native geometry. */
	fyuu_engine::Geometry Geometry(Fyuu_Geometry const* source) {
		if (!source || !source->model_positions) {
			throw std::invalid_argument{"Geometry positions are null"};
		}
		auto const count = source->vertex_count;
		if (count > static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()) /
		        sizeof(float[4])) {
			throw std::length_error{"Geometry is too large"};
		}
		fyuu_engine::Geometry result;
		result.model_positions = {source->model_positions, count};
		if (source->model_normals) {
			result.model_normals = {source->model_normals, count};
		}
		switch (source->topology) {
			case FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_LIST:
				result.topology = fyuu_engine::GeometryTopology::TriangleList;
				break;
			case FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_STRIP:
				result.topology = fyuu_engine::GeometryTopology::TriangleStrip;
				break;
			case FYUU_GEOMETRY_TOPOLOGY_TRIANGLE_FAN:
				result.topology = fyuu_engine::GeometryTopology::TriangleFan;
				break;
			default:
				throw std::invalid_argument{"Unknown topology"};
		}
		bool uv = false, colors = false, tangents = false;
		auto const* node = source->next;
		while (node) {
			std::underlying_type_t<Fyuu_ConfigurationType> type;
			std::memcpy(&type, node, sizeof(type));
			switch (type) {
				case FYUU_CONFIGURATION_GEOMETRY_UV: {
					auto const* value = static_cast<Fyuu_GeometryUV const*>(node);
					if (uv || !value->uv) {
						throw std::invalid_argument{"Invalid, duplicate or cyclic UV extension"};
					}
					uv = true;
					result.uv = {value->uv, count};
					node = value->next;
					break;
				}
				case FYUU_CONFIGURATION_GEOMETRY_COLORS: {
					auto const* value = static_cast<Fyuu_GeometryColors const*>(node);
					if (colors || !value->colors) {
						throw std::invalid_argument{"Invalid, duplicate or cyclic color extension"};
					}
					colors = true;
					result.colors = {value->colors, count};
					node = value->next;
					break;
				}
				case FYUU_CONFIGURATION_GEOMETRY_TANGENTS: {
					auto const* value = static_cast<Fyuu_GeometryTangents const*>(node);
					if (tangents || !value->model_tangents || !value->bitangent_signs) {
						throw std::invalid_argument{
						    "Invalid, duplicate or cyclic tangent extension"
						};
					}
					tangents = true;
					result.model_tangents = {value->model_tangents, count};
					result.bitangent_signs = {value->bitangent_signs, count};
					node = value->next;
					break;
				}
				default:
					throw std::invalid_argument{"Unknown geometry extension"};
			}
		}
		return result;
	}

	/** @brief Validates the C format and copies the exact native mip payload without color conversion. */
	fyuu_engine::TextureDescriptor ReadTexture(Fyuu_TextureDescriptor const* image) {
		if (!image || (!image->pixels && image->pixel_size)) {
			throw std::invalid_argument{"Texture descriptor and pixels are required"};
		}
		fyuu_engine::ResourceFlagBits format;
		switch (image->format) {
			case FYUU_TEXTURE_RGBA8_UNORM:
				format = fyuu_engine::ResourceFlagBits::R8G8B8A8Unorm;
				break;
			case FYUU_TEXTURE_RGBA8_SRGB:
				format = fyuu_engine::ResourceFlagBits::R8G8B8A8Srgb;
				break;
			case FYUU_TEXTURE_RGBA16_FLOAT:
				format = fyuu_engine::ResourceFlagBits::R16G16B16A16Float;
				break;
			case FYUU_TEXTURE_RGBA32_FLOAT:
				format = fyuu_engine::ResourceFlagBits::R32G32B32A32Float;
				break;
			default:
				throw std::invalid_argument{"Unsupported texture format"};
		}
		auto bytes = std::as_bytes(std::span{image->pixels, image->pixel_size});
		fyuu_engine::TextureDescriptor result{
		    image->width,
		    image->height,
		    format,
		    {bytes.begin(), bytes.end()},
		    image->mip_levels
		};
		result.Validate();
		return result;
	}
	/** @brief Borrows the native texel bytes through the C ABI until their owner changes or retires. */
	Fyuu_TextureDescriptor BorrowTexture(fyuu_engine::TextureDescriptor const& image) {
		Fyuu_TextureFormat format;
		switch (image.format) {
			case fyuu_engine::ResourceFlagBits::R8G8B8A8Unorm:
				format = FYUU_TEXTURE_RGBA8_UNORM;
				break;
			case fyuu_engine::ResourceFlagBits::R8G8B8A8Srgb:
				format = FYUU_TEXTURE_RGBA8_SRGB;
				break;
			case fyuu_engine::ResourceFlagBits::R16G16B16A16Float:
				format = FYUU_TEXTURE_RGBA16_FLOAT;
				break;
			case fyuu_engine::ResourceFlagBits::R32G32B32A32Float:
				format = FYUU_TEXTURE_RGBA32_FLOAT;
				break;
			default:
				throw std::invalid_argument{"Unsupported texture format"};
		}
		/** @brief Byte reinterpretation is confined to the C ABI's unsigned-byte payload. */
		return {
		    image.width,
		    image.height,
		    format,
		    reinterpret_cast<uint8_t const*>(image.pixels.data()),
		    image.pixels.size(),
		    image.mip_levels
		};
	}

	/** @brief Copies the selected C environment into its native value without retaining borrowed bytes. */
	fyuu_engine::Environment ReadEnvironment(Fyuu_Environment const* environment) {
		if (!environment) {
			throw std::invalid_argument{"Environment is required"};
		}
		if (environment->kind == FYUU_ENVIRONMENT_HEMISPHERE) {
			auto const& value = environment->hemisphere;
			return {fyuu_engine::HemisphereEnvironment{
			    {value.sky_radiance[0], value.sky_radiance[1], value.sky_radiance[2]},
			    {value.ground_radiance[0], value.ground_radiance[1], value.ground_radiance[2]}
			}};
		}
		if (environment->kind != FYUU_ENVIRONMENT_IMAGE) {
			throw std::invalid_argument{"Invalid environment kind"};
		}
		auto const& value = environment->image;
		return {fyuu_engine::ImageEnvironment{
		    ReadTexture(&value.radiance),
		    value.intensity,
		    value.rotation
		}};
	}
	/** @brief Exposes immutable native image storage through the borrowed C descriptor contract. */
	Fyuu_Environment BorrowEnvironment(fyuu_engine::Environment const& environment) {
		Fyuu_Environment result{};
		if (auto const* value =
		        std::get_if<fyuu_engine::HemisphereEnvironment>(&environment.lighting)) {
			result.kind = FYUU_ENVIRONMENT_HEMISPHERE;
			std::ranges::copy(value->sky_radiance, result.hemisphere.sky_radiance);
			std::ranges::copy(value->ground_radiance, result.hemisphere.ground_radiance);
		} else {
			auto const& image = std::get<fyuu_engine::ImageEnvironment>(environment.lighting);
			result.kind = FYUU_ENVIRONMENT_IMAGE;
			result.image = {BorrowTexture(image.radiance), image.intensity, image.rotation};
		}
		return result;
	}
} // namespace
extern "C" {
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryCreateRigidBody(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_RigidBodyDescriptor const* descriptor,
    Fyuu_RigidBody** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !descriptor || !output) {
			throw std::invalid_argument{"Physics placement arguments are null"};
		}
		*output = new Fyuu_RigidBody{object->value.CreateRigidBody(PhysicsDescriptor(descriptor))};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearRigidBody(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object) {
			throw std::invalid_argument{"Placement is null"};
		}
		object->value.ClearRigidBody();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryCreateRigidBody(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_RigidBodyDescriptor const* descriptor,
    Fyuu_RigidBody** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !descriptor || !output) {
			throw std::invalid_argument{"Physics placement arguments are null"};
		}
		*output = new Fyuu_RigidBody{object->value.CreateRigidBody(PhysicsDescriptor(descriptor))};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryClearRigidBody(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object) {
			throw std::invalid_argument{"Placement is null"};
		}
		object->value.ClearRigidBody();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !binding) {
			throw std::invalid_argument{"Placement or animation binding is null"};
		}
		object->value.SetAnimation(binding->value);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object) {
			throw std::invalid_argument{"Placement is null"};
		}
		object->value.ClearAnimation();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetTransformAnimation(
    Fyuu_PlacedStaticGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or binding output is null"};
		}
		auto value = object->value.GetTransformAnimation();
		*output = value ? new Fyuu_AnimationBinding{std::move(value)} : nullptr;
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetTransformAnimation(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or binding output is null"};
		}
		auto value = object->value.GetTransformAnimation();
		*output = value ? new Fyuu_AnimationBinding{std::move(value)} : nullptr;
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetTransformAnimation(
    Fyuu_PlacedCamera const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or binding output is null"};
		}
		auto value = object->value.GetTransformAnimation();
		*output = value ? new Fyuu_AnimationBinding{std::move(value)} : nullptr;
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetTransformAnimation(
    Fyuu_PlacedLight const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or binding output is null"};
		}
		auto value = object->value.GetTransformAnimation();
		*output = value ? new Fyuu_AnimationBinding{std::move(value)} : nullptr;
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetAnimation(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_AnimationBinding** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or binding output is null"};
		}
		auto value = object->value.GetAnimation();
		*output = value ? new Fyuu_AnimationBinding{std::move(value)} : nullptr;
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetTransform(
    Fyuu_PlacedStaticGeometry const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or transform output is null"};
		}
		auto value = object->value.GetTransform();
		for (std::size_t axis = 0; axis < 3; ++axis) {
			output->position[axis] = value.position[axis];
			output->scale[axis] = value.scale[axis];
		}
		for (std::size_t axis = 0; axis < 4; ++axis) {
			output->rotation[axis] = value.rotation[axis];
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetTransform(
    Fyuu_PlacedDynamicGeometry const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or transform output is null"};
		}
		auto value = object->value.GetTransform();
		for (std::size_t axis = 0; axis < 3; ++axis) {
			output->position[axis] = value.position[axis];
			output->scale[axis] = value.scale[axis];
		}
		for (std::size_t axis = 0; axis < 4; ++axis) {
			output->rotation[axis] = value.rotation[axis];
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetTransform(
    Fyuu_PlacedCamera const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or transform output is null"};
		}
		auto camera = object->value.GetCamera();
		fyuu_engine::Transform value{camera.position, camera.rotation, {1, 1, 1}};
		for (std::size_t axis = 0; axis < 3; ++axis) {
			output->position[axis] = value.position[axis];
			output->scale[axis] = value.scale[axis];
		}
		for (std::size_t axis = 0; axis < 4; ++axis) {
			output->rotation[axis] = value.rotation[axis];
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightGetTransform(
    Fyuu_PlacedLight const* object,
    Fyuu_Transform* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object || !output) {
			throw std::invalid_argument{"Placement or transform output is null"};
		}
		auto value = object->value.GetTransform();
		for (std::size_t axis = 0; axis < 3; ++axis) {
			output->position[axis] = value.position[axis];
			output->scale[axis] = value.scale[axis];
		}
		for (std::size_t axis = 0; axis < 4; ++axis) {
			output->rotation[axis] = value.rotation[axis];
		}
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetTransformAnimation(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object) {
			throw std::invalid_argument{"Placement is null"};
		}
		object->value.SetTransformAnimation(
		    binding ? binding->value : fyuu_engine::AnimationBinding{}
		);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetTransformAnimation(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object) {
			throw std::invalid_argument{"Placement is null"};
		}
		object->value.SetTransformAnimation(
		    binding ? binding->value : fyuu_engine::AnimationBinding{}
		);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetTransformAnimation(
    Fyuu_PlacedCamera* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object) {
			throw std::invalid_argument{"Placement is null"};
		}
		object->value.SetTransformAnimation(
		    binding ? binding->value : fyuu_engine::AnimationBinding{}
		);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetTransformAnimation(
    Fyuu_PlacedLight* object,
    Fyuu_AnimationBinding const* binding,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!object) {
			throw std::invalid_argument{"Placement is null"};
		}
		object->value.SetTransformAnimation(
		    binding ? binding->value : fyuu_engine::AnimationBinding{}
		);
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_TextureCreate(
    Fyuu_TextureDescriptor const* descriptor,
    Fyuu_Texture** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!output) {
			throw std::invalid_argument{"Texture output is required"};
		}
		*output = new Fyuu_Texture{ReadTexture(descriptor)};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_TextureDestroy(Fyuu_Texture* texture, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_Texture> owner{texture};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_MaterialCreate(
    Fyuu_MaterialDescriptor const* descriptor,
    Fyuu_Material** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!descriptor || !output || (!descriptor->attributes && descriptor->attribute_count) ||
		    (!descriptor->textures && descriptor->texture_count)) {
			throw std::invalid_argument{"Material descriptor or array storage is null"};
		}
		fyuu_engine::MaterialDescriptor material;
		material.shader_source = MaterialString(descriptor->shader_source);
		switch (descriptor->stage_kind) {
			case FYUU_MATERIAL_VERTEX:
				material.geometry_stage = fyuu_engine::MaterialVertexStage{
				    MaterialString(descriptor->geometry_stage.vertex.entry)
				};
				break;
			case FYUU_MATERIAL_MESH:
				material.geometry_stage = fyuu_engine::MaterialMeshStage{
				    MaterialString(descriptor->geometry_stage.mesh.entry),
				    MaterialString(descriptor->geometry_stage.mesh.task_entry),
				    descriptor->geometry_stage.mesh.triangles_per_group
				};
				break;
			default:
				throw std::invalid_argument{"Unknown material geometry stage"};
		}
		material.fragment_entry = MaterialString(descriptor->fragment_entry);
		material.attributes.clear();
		for (auto input : std::span{descriptor->attributes, descriptor->attribute_count}) {
			if (input < FYUU_GEOMETRY_ATTRIBUTE_POSITION ||
			    input > FYUU_GEOMETRY_ATTRIBUTE_BITANGENT_SIGN) {
				throw std::invalid_argument{"Invalid material attribute"};
			}
			material.attributes.push_back(static_cast<fyuu_engine::GeometryAttribute>(input));
		}
		switch (descriptor->cull_mode) {
			case FYUU_CULL_NONE:
				material.cull_mode = fyuu_engine::CullMode::None;
				break;
			case FYUU_CULL_FRONT:
				material.cull_mode = fyuu_engine::CullMode::Front;
				break;
			case FYUU_CULL_BACK:
				material.cull_mode = fyuu_engine::CullMode::Back;
				break;
			default:
				throw std::invalid_argument{"Invalid material cull mode"};
		}
		for (auto const& binding : std::span{descriptor->textures, descriptor->texture_count}) {
			auto const& sampling = binding.sampler;
			auto mip = Filter(sampling.mipmap_filter) == fyuu_engine::FilterMode::Nearest ?
			    fyuu_engine::MipmapFilterMode::Nearest :
			    fyuu_engine::MipmapFilterMode::Linear;
			material.textures.push_back(
			    {*Native(binding.texture),
				 binding.space,
				 binding.texture_slot,
				 binding.sampler_slot,
				 binding.array_element,
				 binding.combined,
				 {Address(sampling.address_u),
				  Address(sampling.address_v),
				  Address(sampling.address_w),
				  Filter(sampling.mag_filter),
				  Filter(sampling.min_filter),
				  mip,
				  sampling.max_anisotropy,
				  fyuu_engine::CompareFunction::Unknown,
				  sampling.min_lod,
				  sampling.max_lod}}
			);
		}
		material.Validate();
		*output = new Fyuu_Material{std::move(material)};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_MaterialDestroy(Fyuu_Material* material, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_Material> owner{material};
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetMaterial(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_Material const* material,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetMaterial(*Native(material));
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryClearMaterial(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->ClearMaterial();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetMaterial(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_Material const* material,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetMaterial(*Native(material));
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryClearMaterial(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->ClearMaterial();
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Creates one World after engine initialization. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldCreate(
    Fyuu_WorldDescriptor const* descriptor,
    Fyuu_World** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!descriptor || !output) {
			throw std::invalid_argument{"World descriptor and output are required"};
		}
		/** @brief C callers cannot supply native C++ storage; this single allocation is owned until WorldDestroy. */
		*output = new Fyuu_World{ActiveRuntime().CreateWorld(
		    Vector(descriptor->gravity),
		    ReadEnvironment(&descriptor->environment),
		    descriptor->chunk_size
		)};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Destroys the World and invalidates surviving placements; null is accepted. Stop concurrent operations first. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldDestroy(Fyuu_World* world, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_World> owner{world};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Reads or updates finite environment values. */
/** @brief Validates the destination before reading immutable World grid metadata. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldGetChunkSize(Fyuu_World const* world, float* size, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!size) {
			throw std::invalid_argument{"Chunk size output is required"};
		}
		*size = Native(world)->GetChunkSize();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldGetGravity(Fyuu_World const* world, float gravity[3], Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!gravity) {
			throw std::invalid_argument{"Gravity output is null"};
		}
		std::ranges::copy(Native(world)->GetGravity(), gravity);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Reads or updates finite environment values. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldGetEnvironment(
    Fyuu_World const* world,
    Fyuu_Environment* environment,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!environment) {
			throw std::invalid_argument{"Environment output is required"};
		}
		*environment = BorrowEnvironment(Native(world)->GetEnvironment());
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Reads or updates finite environment values. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldSetGravity(Fyuu_World* world, float const gravity[3], Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(world)->SetGravity(Vector(gravity));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Reads or updates finite environment values. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldSetEnvironment(
    Fyuu_World* world,
    Fyuu_Environment const* environment,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(world)->SetEnvironment(ReadEnvironment(environment));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Invalidates placements atomically; their inline data and geometry remain owned until removal. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldClear(Fyuu_World* world, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(world)->Clear();
		world->loaded_objects.clear();
		world->loaded_cameras.clear();
		world->loaded_lights.clear();
		world->loaded_dynamic_objects.clear();
		world->loaded_terrains.clear();
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Creates a C-owned inline camera; separate placement operations may run concurrently. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceCamera(
    Fyuu_World* world,
    Fyuu_PlacedCamera** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!output) {
			throw std::invalid_argument{"Output is null"};
		}
		*output = new Fyuu_PlacedCamera{Native(world)->PlaceCamera()};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Creates a C-owned inline light; separate placement operations may run concurrently. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceLight(
    Fyuu_World* world,
    float const position[4],
    float const rotation[4],
    Fyuu_LightSource const* light,
    Fyuu_PlacedLight** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!output) {
			throw std::invalid_argument{"Output is null"};
		}
		*output = new Fyuu_PlacedLight{
		    Native(world)->PlaceLight(Light(light), Position(position), Rotation(rotation))
		};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Creates a C-owned renderable with inline attributes and retained immutable geometry. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceStaticGeometry(
    Fyuu_World* world,
    Fyuu_Geometry const* geometry,
    Fyuu_Transform const* transform,
    Fyuu_PlacedStaticGeometry** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!output || !transform) {
			throw std::invalid_argument{"Output and transform are required"};
		}
		*output = new Fyuu_PlacedStaticGeometry{Native(world)->PlaceStaticGeometry(
		    Geometry(geometry),
		    fyuu_engine::Transform{
		        {transform->position[0], transform->position[1], transform->position[2]},
		        {transform->rotation[0],
				 transform->rotation[1],
				 transform->rotation[2],
				 transform->rotation[3]},
		        {transform->scale[0], transform->scale[1], transform->scale[2]}
		    }
		)};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveCamera(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_PlacedCamera> owner{camera};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Selects one native camera through the C handle. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedCameraActivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(camera)->Activate();
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Clears this handle's native selection without disturbing another selected camera. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_PlacedCameraDeactivate(Fyuu_PlacedCamera* camera, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(camera)->Deactivate();
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates caller output and copies native activation state. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraIsActive(
    Fyuu_PlacedCamera const* camera,
    bool* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!output) {
			throw std::invalid_argument{"Camera activation output is null"};
		}
		*output = Native(camera)->IsActive();
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates caller output and copies the native runtime camera identifier. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraGetID(
    Fyuu_PlacedCamera const* camera,
    uint64_t* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!output) {
			throw std::invalid_argument{"Camera identifier output is null"};
		}
		*output = Native(camera)->GetID();
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetPosition(
    Fyuu_PlacedCamera* camera,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(camera)->SetPosition(Position(position));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetRotation(
    Fyuu_PlacedCamera* camera,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(camera)->SetRotation(Rotation(rotation));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedCameraSetProjection(
    Fyuu_PlacedCamera* camera,
    Fyuu_Camera const* projection,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(camera)->SetProjection(Projection(projection));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_WorldRemoveLight(Fyuu_PlacedLight* light, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_PlacedLight> owner{light};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetPosition(
    Fyuu_PlacedLight* light,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(light)->SetPosition(Position(position));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetRotation(
    Fyuu_PlacedLight* light,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(light)->SetRotation(Rotation(rotation));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetLight(
    Fyuu_PlacedLight* light,
    Fyuu_LightSource const* source,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(light)->SetLight(Light(source));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedLightSetEnabled(
    Fyuu_PlacedLight* light,
    bool enabled,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(light)->SetEnabled(enabled);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Removes and destroys this placement; null is accepted. Finish all accesses to this handle first. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldRemoveStaticGeometry(
    Fyuu_PlacedStaticGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_PlacedStaticGeometry> owner{object};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Copies the active object position as an affine point. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometryGetPosition(
    Fyuu_PlacedStaticGeometry const* object,
    float position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!position) {
			throw std::invalid_argument{"Position output is null"};
		}
		std::ranges::copy(Native(object)->GetPosition(), position);
		position[3] = 1;
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetPosition(
    Fyuu_PlacedStaticGeometry* object,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetPosition(Position(position));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetRotation(
    Fyuu_PlacedStaticGeometry* object,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetRotation(Rotation(rotation));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetScale(
    Fyuu_PlacedStaticGeometry* object,
    float const scale[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetScale(Vector(scale));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedStaticGeometrySetVisible(
    Fyuu_PlacedStaticGeometry* object,
    bool visible,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetVisible(visible);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates borrowed source streams and replaces geometry without changing the placement owner. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_DynamicGeometryDescriptor const* descriptor,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!descriptor || (descriptor->index_count != 0 && !descriptor->indices)) {
			throw std::invalid_argument{
			    "Dynamic descriptor and nonempty index storage are required"
			};
		}
		Native(object)->SetGeometry(
		    {Geometry(&descriptor->geometry),
			 {descriptor->indices, descriptor->index_count},
			 descriptor->vertex_capacity,
			 descriptor->index_capacity}
		);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Restores the retained creation source without changing placement registration. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryRestoreInitialGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->RestoreInitialGeometry();
		return FYUU_RESULT_SUCCESS;
	});
}
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldRemoveDynamicGeometry(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_PlacedDynamicGeometry> owner{object};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Copies the active object position as an affine point. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryGetPosition(
    Fyuu_PlacedDynamicGeometry const* object,
    float position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!position) {
			throw std::invalid_argument{"Position output is null"};
		}
		std::ranges::copy(Native(object)->GetPosition(), position);
		position[3] = 1;
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetPosition(
    Fyuu_PlacedDynamicGeometry* object,
    float const position[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetPosition(Position(position));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetRotation(
    Fyuu_PlacedDynamicGeometry* object,
    float const rotation[4],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetRotation(Rotation(rotation));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetScale(
    Fyuu_PlacedDynamicGeometry* object,
    float const scale[3],
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetScale(Vector(scale));
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Validates and updates the active placement attribute. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetVisible(
    Fyuu_PlacedDynamicGeometry* object,
    bool visible,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetVisible(visible);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Converts and copies initial dynamic streams without retaining C pointers. */
LIB_API Fyuu_Result LIB_CALL Fyuu_WorldPlaceDynamicGeometry(
    Fyuu_World* world,
    Fyuu_DynamicGeometryDescriptor const* descriptor,
    Fyuu_Transform const* transform,
    Fyuu_PlacedDynamicGeometry** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (!descriptor || !transform || !output ||
		    (descriptor->index_count != 0 && !descriptor->indices)) {
			throw std::invalid_argument{
			    "Dynamic descriptor, transform, output and nonempty index storage are required"
			};
		}
		*output = new Fyuu_PlacedDynamicGeometry{Native(world)->PlaceDynamicGeometry(
		    {Geometry(&descriptor->geometry),
			 {descriptor->indices, descriptor->index_count},
			 descriptor->vertex_capacity,
			 descriptor->index_capacity},
		    {{transform->position[0], transform->position[1], transform->position[2]},
			 {transform->rotation[0],
			  transform->rotation[1],
			  transform->rotation[2],
			  transform->rotation[3]},
			 {transform->scale[0], transform->scale[1], transform->scale[2]}}
		)};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Copies a validated dynamic update into transient native upload storage. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryUpdateVertices(
    Fyuu_PlacedDynamicGeometry* object,
    Fyuu_GeometryAttribute attribute,
    void const* data,
    size_t byte_count,
    size_t first_vertex,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (byte_count != 0 && !data) {
			throw std::invalid_argument{"Nonempty vertex update requires data"};
		}
		Native(object)->UpdateVertices(
		    static_cast<fyuu_engine::GeometryAttribute>(attribute),
		    {static_cast<std::byte const*>(data), byte_count},
		    first_vertex
		);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Copies a validated dynamic index update into transient native upload storage. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometryUpdateIndices(
    Fyuu_PlacedDynamicGeometry* object,
    uint32_t const* indices,
    size_t count,
    size_t first_index,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		if (count != 0 && !indices) {
			throw std::invalid_argument{"Nonempty index update requires data"};
		}
		Native(object)->UpdateIndices({indices, count}, first_index);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Changes active vertices without reallocating fixed GPU storage. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetVertexCount(
    Fyuu_PlacedDynamicGeometry* object,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetVertexCount(count);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Changes active indices without reallocating fixed GPU storage. */
LIB_API Fyuu_Result LIB_CALL Fyuu_PlacedDynamicGeometrySetIndexCount(
    Fyuu_PlacedDynamicGeometry* object,
    size_t count,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [&]() -> Fyuu_Result {
		Native(object)->SetIndexCount(count);
		return FYUU_RESULT_SUCCESS;
	});
}
} // extern "C"

/** @brief Owns the native renderer inline for the lifetime of its opaque C handle. */
typedef struct Fyuu_Renderer {
	fyuu_engine::Renderer value;
} Fyuu_Renderer;

namespace {
	/** @brief Maps C backend selections explicitly to native C++ values. */
	constexpr std::array BackendMappings{
	    std::pair{FYUU_RENDER_BACKEND_DEFAULT, fyuu_engine::RenderBackend::Unknown},
	    std::pair{FYUU_RENDER_BACKEND_D3D12, fyuu_engine::RenderBackend::DirectX12},
	    std::pair{FYUU_RENDER_BACKEND_VULKAN, fyuu_engine::RenderBackend::Vulkan},
	    std::pair{FYUU_RENDER_BACKEND_OPENGL, fyuu_engine::RenderBackend::OpenGL},
	    std::pair{FYUU_RENDER_BACKEND_WEBGPU, fyuu_engine::RenderBackend::WebGPU},
	    std::pair{FYUU_RENDER_BACKEND_METAL, fyuu_engine::RenderBackend::Metal}
	};
	/** @brief Converts the C selection tag and its active union member to the C++ variant. */
	fyuu_engine::DeviceSelection DeviceSelectionFromC(Fyuu_DeviceSelection const& selection) {
		switch (selection.policy) {
			case FYUU_DEVICE_SELECTION_PREFER_PERFORMANCE:
				return fyuu_engine::DeviceSelectionPolicy::PreferPerformance;
			case FYUU_DEVICE_SELECTION_PREFER_INTEGRATED:
				return fyuu_engine::DeviceSelectionPolicy::PreferIntegrated;
			case FYUU_DEVICE_SELECTION_MOST_DEDICATED_MEMORY:
				return fyuu_engine::DeviceSelectionPolicy::MostDedicatedMemory;
			case FYUU_DEVICE_SELECTION_MOST_FEATURES:
				return fyuu_engine::DeviceSelectionPolicy::MostFeatures;
			case FYUU_DEVICE_SELECTION_PREFER_VENDOR:
				return fyuu_engine::VendorPreference{selection.vendor_id};
			case FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES: {
				fyuu_engine::PhysicalDeviceCapabilities required;
				required.mesh_shader = selection.required.mesh_shader;
				required.task_shader = selection.required.task_shader;
				required.ray_tracing_pipeline = selection.required.ray_tracing_pipeline;
				required.acceleration_structure = selection.required.acceleration_structure;
				return fyuu_engine::CapabilityRequirement{required};
			}
			default:
				throw std::invalid_argument{"Invalid device selection policy"};
		}
	}
} // namespace

extern "C" {

/** @brief Creates a C handle that owns its native renderer inline. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererCreate(
    Fyuu_RenderBackend backend,
    Fyuu_DeviceSelection const* selection,
    Fyuu_Renderer** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!output) {
			throw std::invalid_argument{"output is null"};
		}
		if (!selection) {
			throw std::invalid_argument{"selection is null"};
		}
		auto const device_selection = DeviceSelectionFromC(*selection);
		for (auto const& mapping : BackendMappings) {
			if (mapping.first == backend) {
				/** @brief The C caller owns this allocation until Fyuu_RendererDestroy; the opaque ABI cannot provide inline storage. */
				*output = new Fyuu_Renderer{
				    ActiveRuntime().CreateRenderer(mapping.second, device_selection)
				};
				return FYUU_RESULT_SUCCESS;
			}
		}
		throw std::invalid_argument{"Invalid renderer backend"};
	});
}

/** @brief Deletes the native renderer represented by the opaque C handle; null is accepted. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_RendererDestroy(Fyuu_Renderer* renderer, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_Renderer> owner{renderer};
		return FYUU_RESULT_SUCCESS;
	});
}

/** @brief Queries the native renderer and converts its backend to the C ABI value. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererGetBackend(
    Fyuu_Renderer const* renderer,
    Fyuu_RenderBackend* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!renderer) {
			throw std::invalid_argument{"renderer is null"};
		}
		if (!output) {
			throw std::invalid_argument{"output is null"};
		}
		auto const backend = renderer->value.GetBackend();
		for (auto const& mapping : BackendMappings) {
			if (mapping.second == backend) {
				*output = mapping.first;
				return FYUU_RESULT_SUCCESS;
			}
		}
		throw std::logic_error{"Native renderer returned an unknown backend"};
	});
}

} // extern "C"

/** @brief Owns the native output guard without another allocation for its numeric ID. */
typedef struct Fyuu_RenderOutput {
	fyuu_engine::RenderOutput value;
} Fyuu_RenderOutput;
/** @brief Owns the native render task and its one completion notification. */
typedef struct Fyuu_RenderOperation : fyuu_engine::COperation {
	std::variant<std::monostate, fyuu_engine::RenderResult, std::exception_ptr> result{};
	Fyuu_RenderCallback Complete;
} Fyuu_RenderOperation;
extern "C" {
/** @brief Validates C output configuration and constructs its native RAII guard. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererCreateOutput(
    Fyuu_Renderer* renderer,
    Fyuu_RenderOutputDescriptor const* descriptor,
    Fyuu_RenderOutput** output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!renderer || !descriptor || !output) {
			throw std::invalid_argument{"Renderer output arguments are null"};
		}
		fyuu_engine::RenderOutputDescriptor native;
		native.width = descriptor->width;
		native.height = descriptor->height;
		switch (descriptor->color_format) {
			case FYUU_TEXTURE_RGBA8_UNORM:
				native.color_format = fyuu_engine::ResourceFlagBits::R8G8B8A8Unorm;
				break;
			case FYUU_TEXTURE_RGBA8_SRGB:
				native.color_format = fyuu_engine::ResourceFlagBits::R8G8B8A8Srgb;
				break;
			default:
				throw std::invalid_argument{"Render output requires an RGBA8 format"};
		}
		native.clear = {
		    descriptor->clear[0],
		    descriptor->clear[1],
		    descriptor->clear[2],
		    descriptor->clear[3]
		};
		if (descriptor->window) {
#if defined(_WIN32)
			if (descriptor->window->system != FYUU_SURFACE_WIN32 || !descriptor->window->surface ||
			    descriptor->window->display || descriptor->window->buffer_count != 3) {
				throw std::invalid_argument{
				    "Expected a Win32 window with three presentation buffers"
				};
			}
			/** @brief The public C ABI stores HWND as uintptr_t; this platform handle conversion creates no object ownership. */
			native.window = reinterpret_cast<HWND>(descriptor->window->surface);
			native.vertical_sync = descriptor->window->vertical_sync;
#else
            throw std::invalid_argument{"C window output is not implemented on this platform"};
#endif
		}
		*output = new Fyuu_RenderOutput{renderer->value.CreateOutput(native)};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Consumes the C output guard and lets native retirement defer active resource reclamation. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_RenderOutputDestroy(Fyuu_RenderOutput* output, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_RenderOutput> owner{output};
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Captures typed views and publishes nonblocking completion through the C ABI. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RendererRender(
    Fyuu_Renderer* renderer,
    Fyuu_World const* world,
    Fyuu_RenderView const* views,
    size_t count,
    Fyuu_RenderCallback Complete,
    void* user_data,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!renderer || !world || (!views && count) || !Complete) {
			throw std::invalid_argument{"Renderer submission arguments are null"};
		}
		std::vector<fyuu_engine::RenderView> native;
		native.reserve(count);
		for (size_t i = 0; i < count; ++i) {
			auto const& view = views[i];
			if (!view.output) {
				throw std::invalid_argument{"Render output is null"};
			}
			if (!view.readback && view.readback_size) {
				throw std::invalid_argument{"Readback storage is null"};
			}
			native.push_back(
			    {view.camera_id,
				 view.output->value.get(),
				 {view.x, view.y, view.width, view.height},
				 std::as_writable_bytes(std::span{view.readback, view.readback_size})}
			);
		}
		fyuu_engine::StartCOperation<Fyuu_RenderOperation>(
		    renderer->value.Render(world->value, native),
		    Complete,
		    user_data
		);
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Retrieves completed counters once or returns the native execution failure. */
LIB_API Fyuu_Result LIB_CALL Fyuu_RenderOperationGetResult(
    Fyuu_RenderOperation* operation,
    Fyuu_RenderResult* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!operation || !output) {
			throw std::invalid_argument{"Render operation and result output are required"};
		}
		if (operation->consumed) {
			throw std::logic_error{"Render is already consumed"};
		}
		if (auto* failure = std::get_if<std::exception_ptr>(&operation->result)) {
			std::rethrow_exception(*failure);
		}
		auto const& result = std::get<fyuu_engine::RenderResult>(operation->result);
		*output = {result.rendered_views, result.rendered_outputs};
		operation->consumed = true;
		return FYUU_RESULT_SUCCESS;
	});
}
/** @brief Releases a completed operation independently of its Renderer and output handles. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_RenderOperationDestroy(Fyuu_RenderOperation* operation, Fyuu_ErrorBuffer* error) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		std::unique_ptr<Fyuu_RenderOperation> owner{operation};
		return FYUU_RESULT_SUCCESS;
	});
}
}
