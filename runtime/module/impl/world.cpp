module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>

#include <cmath>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <atomic>

#include <variant>

#include <filesystem>

#include <span>
#endif
#include <boost/scope/scope_fail.hpp>
#include <boost/scope/unique_resource.hpp>
module fyuu_engine;
#if defined(__cpp_lib_modules)
import std;
#endif
import :world_registry;
import :physics_runtime;
import :geometry_catalog;
import :world_values;
import :geometry;
import :world_render_snapshot;
import :render_transforms;
import :material_layout;
namespace {
	/** @brief Records visible static geometry in the retained render snapshot. */
	void CapturePlacement(
	    fyuu_engine::world::Registry* registry,
	    fyuu_engine::world::StaticPlacement const* placement,
	    fyuu_engine::world::RenderCapture& capture
	) {
		if (!registry->IsCurrent(placement->identity) ||
		    !placement->visible.load(std::memory_order_acquire)) {
			return;
		}
		auto& snapshot = capture.snapshot;
		auto const geometry = placement->geometry;
		auto const source = std::pair{registry->id, static_cast<std::uint64_t>(geometry)};
		auto [found, inserted] =
		    capture.geometry_indices.try_emplace(source.second, snapshot.sources.size());
		if (inserted) {
			snapshot.sources.push_back(source);
		}
		auto const transform = placement->motion ?
		    capture.ReadTransform(placement->motion) :
		    placement->ReadTransform();
		snapshot.draws.push_back(
		    {found->second,
			 fyuu_engine::rendering::ModelMatrix(transform),
			 placement->material,
			 placement->material_hash,
			 {registry->id, placement->identity.id}}
		);
	}
	/** @brief Records visible dynamic geometry in the retained render snapshot. */
	void CapturePlacement(
	    fyuu_engine::world::Registry* registry,
	    fyuu_engine::world::DynamicPlacement const* placement,
	    fyuu_engine::world::RenderCapture& capture
	) {
		if (!registry->IsCurrent(placement->identity) ||
		    !placement->visible.load(std::memory_order_acquire)) {
			return;
		}
		auto& snapshot = capture.snapshot;
		std::size_t sample_index = 0;
		if (placement->animation) {
			auto const id = placement->animation.GetPlaybackID();
			auto found = std::find_if(
			    snapshot.animation_samples.begin(),
			    snapshot.animation_samples.end(),
			    [id](auto const& entry) {
				    return entry.first == id;
			    }
			);
			if (found == snapshot.animation_samples.end()) {
				sample_index = snapshot.animation_samples.size();
				snapshot.animation_samples.emplace_back(id, placement->animation.Read());
			} else {
				sample_index = static_cast<std::size_t>(found - snapshot.animation_samples.begin());
			}
			if (!snapshot.animation_samples[sample_index].second.visible) {
				return;
			}
		}
		auto* geometry = registry->FindGeometry(placement->geometry);
		if (!geometry || !geometry->dynamic) {
			throw std::logic_error{"Dynamic placement geometry is missing from its World"};
		}
		auto& dynamic = *geometry->dynamic;
		if (dynamic.vertex_count == 0 ||
		    (dynamic.index_capacity != 0 && dynamic.index_count == 0)) {
			return;
		}
		if (dynamic.bound && dynamic.renderer_id != capture.renderer_id) {
			throw std::logic_error{
			    "GPU-only dynamic geometry belongs to another or retired Renderer"
			};
		}
		if (!dynamic.bound) {
			capture.snapshot.new_renderer_bindings.emplace_back(
			    registry->id,
			    static_cast<std::uint64_t>(placement->geometry)
			);
		}
		dynamic.renderer_id = capture.renderer_id;
		dynamic.bound = true;
		auto const index = snapshot.sources.size();
		auto const source =
		    std::pair{registry->id, static_cast<std::uint64_t>(placement->geometry)};
		snapshot.sources.push_back(source);
		snapshot.dynamic_uploads.push_back(
		    {source,
			 dynamic.vertex_count,
			 dynamic.index_count,
			 {},
			 placement->animation,
			 sample_index}
		);
		snapshot.dynamic_uploads.back().updates = std::move(dynamic.updates);
		auto const transform = placement->motion ?
		    capture.ReadTransform(placement->motion) :
		    placement->ReadTransform();
		snapshot.draws.push_back(
		    {index,
			 fyuu_engine::rendering::ModelMatrix(transform),
			 placement->material,
			 placement->material_hash,
			 {registry->id, placement->identity.id}}
		);
	}
} // namespace

namespace fyuu_engine {
	void Environment::Validate() const {
		std::visit(
		    [](auto const& value) {
			    if constexpr (
			        std::is_same_v<std::decay_t<decltype(value)>, HemisphereEnvironment>
			    ) {
				    world::ValidateVector3(value.sky_radiance, true);
				    world::ValidateVector3(value.ground_radiance, true);
			    } else {
				    value.radiance.Validate();
				    if (value.radiance.height > std::numeric_limits<std::uint32_t>::max() / 2 ||
					    value.radiance.width != value.radiance.height * 2 ||
					    !std::isfinite(value.intensity) || value.intensity < 0 ||
					    !std::isfinite(value.rotation)) {
					    throw std::invalid_argument{"Environment requires a 2:1 image, finite "
						                            "nonnegative intensity and finite rotation"};
				    }
			    }
		    },
		    lighting
		);
	}

	std::uint64_t PlacedStaticGeometry::GetID() const noexcept {
		return world::WithPlacement<world::StaticPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component ? component->identity.id : 0;
		    }
		);
	}
	std::uint64_t PlacedDynamicGeometry::GetID() const noexcept {
		return world::WithPlacement<world::DynamicPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component ? component->identity.id : 0;
		    }
		);
	}
	std::uint64_t PlacedLight::GetID() const noexcept {
		return world::WithPlacement<world::LightPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component ? component->identity.id : 0;
		    }
		);
	}
	AnimationBinding PlacedStaticGeometry::GetTransformAnimation() const {
		return world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->motion;
		    }
		);
	}
	AnimationBinding PlacedDynamicGeometry::GetTransformAnimation() const {
		return world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->motion;
		    }
		);
	}
	AnimationBinding PlacedCamera::GetTransformAnimation() const {
		return world::WithPlacement<world::CameraPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->motion;
		    }
		);
	}
	AnimationBinding PlacedLight::GetTransformAnimation() const {
		return world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->motion;
		    }
		);
	}
	AnimationBinding PlacedDynamicGeometry::GetAnimation() const {
		return world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->animation;
		    }
		);
	}
	void PlacedStaticGeometry::SetTransformAnimation(AnimationBinding const& binding) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    if (binding && !binding.IsTransform()) {
			    	throw std::invalid_argument{"A placement transform binding is required"};
			    }
			    if (binding && component->rigid_body) {
			    	throw std::logic_error{
			    	    "Physics and transform animation cannot drive the same placement"
			    	};
			    }
			    if (!binding && component->motion) {
			    	component->transform.store(
			    	    component->motion.ReadTransform(),
			    	    std::memory_order_release
			    	);
			    }
			    component->motion = binding;
		    }
		);
	}
	void PlacedDynamicGeometry::SetTransformAnimation(AnimationBinding const& binding) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    if (binding && !binding.IsTransform()) {
			    	throw std::invalid_argument{"A placement transform binding is required"};
			    }
			    if (binding && component->rigid_body) {
			    	throw std::logic_error{
			    	    "Physics and transform animation cannot drive the same placement"
			    	};
			    }
			    if (!binding && component->motion) {
			    	component->transform.store(
			    	    component->motion.ReadTransform(),
			    	    std::memory_order_release
			    	);
			    }
			    component->motion = binding;
		    }
		);
	}
	void PlacedCamera::SetTransformAnimation(AnimationBinding const& binding) {
		world::WithPlacement<world::CameraPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    if (binding && !binding.IsTransform()) {
			    	throw std::invalid_argument{"A placement transform binding is required"};
			    }
			    if (!binding && component->motion) {
			    	auto value = component->motion.ReadTransform();
			    	component->position.store(value.position);
			    	component->rotation.store(value.rotation);
			    }
			    component->motion = binding;
		    }
		);
	}
	void PlacedLight::SetTransformAnimation(AnimationBinding const& binding) {
		world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    if (binding && !binding.IsTransform()) {
			    	throw std::invalid_argument{"A placement transform binding is required"};
			    }
			    if (!binding && component->motion) {
			    	auto value = component->motion.ReadTransform();
			    	component->position.store(value.position);
			    	component->rotation.store(value.rotation);
			    }
			    component->motion = binding;
		    }
		);
	}
	PlacedStaticGeometry::PlacedStaticGeometry() noexcept = default;
	PlacedDynamicGeometry::PlacedDynamicGeometry() noexcept = default;
	void PlacedDynamicGeometry::SetAnimation(AnimationBinding const& binding) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto* geometry = registry->FindGeometry(component->geometry);
			    if (!geometry || !geometry->dynamic) {
			    	throw std::logic_error{"Dynamic placement geometry is missing from its World"};
			    }
			    auto& dynamic = *geometry->dynamic;
			    if (!binding || binding.GetInfluences().size() != dynamic.vertex_capacity) {
			    	throw std::invalid_argument{
			    	    "Skin weights must cover the complete dynamic vertex capacity"
			    	};
			    }
			    component->animation = binding;
		    }
		);
	}
	void PlacedDynamicGeometry::ClearAnimation() {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    component->animation = {};
		    }
		);
	}
	PlacedCamera::PlacedCamera() noexcept = default;
	PlacedLight::PlacedLight() noexcept = default;
} // namespace fyuu_engine

namespace fyuu_engine {
	PlacedStaticGeometry::PlacedStaticGeometry(
	    std::uint64_t registry_id,
	    std::uint64_t entity
	) noexcept : m_registry_id{registry_id}, m_entity{entity}, m_has_component{true} {
	}

	PlacedStaticGeometry::PlacedStaticGeometry(PlacedStaticGeometry&& other) noexcept :
	    m_registry_id{std::exchange(other.m_registry_id, 0)},
	    m_entity{std::exchange(other.m_entity, 0)},
	    m_has_component{std::exchange(other.m_has_component, false)} {
	}

	PlacedStaticGeometry& PlacedStaticGeometry::operator=(PlacedStaticGeometry&& other) noexcept {
		if (this != &other) {
			Unregister();
			m_registry_id = std::exchange(other.m_registry_id, 0);
			m_entity = std::exchange(other.m_entity, 0);
			m_has_component = std::exchange(other.m_has_component, false);
		}
		return *this;
	}

	PlacedStaticGeometry::~PlacedStaticGeometry() noexcept {
		Unregister();
	}

	void PlacedStaticGeometry::Unregister() noexcept {
		if (m_has_component) {
			auto const entity = std::exchange(m_entity, 0);
			m_has_component = false;
			if (auto registry = world::LockRegistry(m_registry_id)) {
				registry->Remove(static_cast<world::WorldEntity>(entity));
			}
			m_registry_id = 0;
		}
	}

	Transform PlacedStaticGeometry::GetTransform() const {
		return world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->ReadTransform();
		    }
		);
	}
	RigidBody PlacedStaticGeometry::CreateRigidBody(RigidBodyDescriptor const& descriptor) {
		return world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    if (component->motion) {
			        throw std::logic_error{"Detach transform animation before attaching physics"};
			    }
			    auto* physics = registry->entities.ctx().find<WorldPhysics>();
			    if (!physics) {
			        throw std::logic_error{"This World has no active Physics subsystem"};
			    }
			    auto native = descriptor;
			    auto const transform = component->ReadTransform();
			    native.position = transform.position;
			    native.rotation = transform.rotation;
			    auto body = fyuu_engine::CreateRigidBody(*physics, native);
			    component->rigid_body = body;
			    return body;
		    }
		);
	}
	void PlacedStaticGeometry::ClearRigidBody() {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    auto const transform = component->ReadTransform();
			    component->transform.store(transform, std::memory_order_release);
			    component->rigid_body = {};
		    }
		);
	}
	Vector3 PlacedStaticGeometry::GetPosition() const {
		return GetTransform().position;
	}
	void PlacedStaticGeometry::SetPosition(std::span<float const, 3> value) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateVector3(value);
			    auto expected = component->transform.load(std::memory_order_relaxed);
			    Transform desired;
			    do {
			    	desired = expected;
			    	desired.position = {value[0], value[1], value[2]};
			    } while (!component->transform.compare_exchange_weak(
			        expected,
			        desired,
			        std::memory_order_release,
			        std::memory_order_relaxed
			    ));
			    if (component->rigid_body) {
			    	component->rigid_body.SetPosition(value);
			    }
		    }
		);
	}
	void PlacedStaticGeometry::SetRotation(std::span<float const, 4> value) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateRotation(value);
			    auto expected = component->transform.load(std::memory_order_relaxed);
			    Transform desired;
			    do {
			    	desired = expected;
			    	desired.rotation = {value[0], value[1], value[2], value[3]};
			    } while (!component->transform.compare_exchange_weak(
			        expected,
			        desired,
			        std::memory_order_release,
			        std::memory_order_relaxed
			    ));
			    if (component->rigid_body) {
			    	component->rigid_body.SetRotation(value);
			    }
		    }
		);
	}
	void PlacedStaticGeometry::SetScale(std::span<float const, 3> value) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateVector3(value);
			    auto expected = component->transform.load(std::memory_order_relaxed);
			    Transform desired;
			    do {
			    	desired = expected;
			    	desired.scale = {value[0], value[1], value[2]};
			    } while (!component->transform.compare_exchange_weak(
			        expected,
			        desired,
			        std::memory_order_release,
			        std::memory_order_relaxed
			    ));
		    }
		);
	}
	void PlacedStaticGeometry::SetVisible(bool value) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    component->visible.store(value, std::memory_order_release);
		    }
		);
	}

	void PlacedStaticGeometry::SetMaterial(MaterialDescriptor const& material) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    component->material_hash =
			        StoreMaterial(component->material, material, component->material_hash);
		    }
		);
	}
	void PlacedStaticGeometry::ClearMaterial() {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    component->material = {};
			    component->material_hash = 0;
		    }
		);
	}
	MaterialDescriptor PlacedStaticGeometry::GetMaterial() const {
		return world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->material;
		    }
		);
	}
	PlacedDynamicGeometry::PlacedDynamicGeometry(
	    std::uint64_t registry_id,
	    std::uint64_t entity
	) noexcept : m_registry_id{registry_id}, m_entity{entity}, m_has_component{true} {
	}

	PlacedDynamicGeometry::PlacedDynamicGeometry(PlacedDynamicGeometry&& other) noexcept :
	    m_registry_id{std::exchange(other.m_registry_id, 0)},
	    m_entity{std::exchange(other.m_entity, 0)},
	    m_has_component{std::exchange(other.m_has_component, false)} {
	}

	PlacedDynamicGeometry& PlacedDynamicGeometry::operator=(
	    PlacedDynamicGeometry&& other
	) noexcept {
		if (this != &other) {
			Unregister();
			m_registry_id = std::exchange(other.m_registry_id, 0);
			m_entity = std::exchange(other.m_entity, 0);
			m_has_component = std::exchange(other.m_has_component, false);
		}
		return *this;
	}

	PlacedDynamicGeometry::~PlacedDynamicGeometry() noexcept {
		Unregister();
	}

	void PlacedDynamicGeometry::Unregister() noexcept {
		if (m_has_component) {
			auto const entity = std::exchange(m_entity, 0);
			m_has_component = false;
			if (auto registry = world::LockRegistry(m_registry_id)) {
				registry->Remove(static_cast<world::WorldEntity>(entity));
			}
			m_registry_id = 0;
		}
	}

	Transform PlacedDynamicGeometry::GetTransform() const {
		return world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->ReadTransform();
		    }
		);
	}
	RigidBody PlacedDynamicGeometry::CreateRigidBody(RigidBodyDescriptor const& descriptor) {
		return world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    if (component->motion) {
			        throw std::logic_error{"Detach transform animation before attaching physics"};
			    }
			    auto* physics = registry->entities.ctx().find<WorldPhysics>();
			    if (!physics) {
			        throw std::logic_error{"This World has no active Physics subsystem"};
			    }
			    auto native = descriptor;
			    auto const transform = component->ReadTransform();
			    native.position = transform.position;
			    native.rotation = transform.rotation;
			    auto body = fyuu_engine::CreateRigidBody(*physics, native);
			    component->rigid_body = body;
			    return body;
		    }
		);
	}
	void PlacedDynamicGeometry::ClearRigidBody() {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    auto const transform = component->ReadTransform();
			    component->transform.store(transform, std::memory_order_release);
			    component->rigid_body = {};
		    }
		);
	}
	Vector3 PlacedDynamicGeometry::GetPosition() const {
		return GetTransform().position;
	}
	void PlacedDynamicGeometry::SetPosition(std::span<float const, 3> value) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateVector3(value);
			    auto expected = component->transform.load(std::memory_order_relaxed);
			    Transform desired;
			    do {
			    	desired = expected;
			    	desired.position = {value[0], value[1], value[2]};
			    } while (!component->transform.compare_exchange_weak(
			        expected,
			        desired,
			        std::memory_order_release,
			        std::memory_order_relaxed
			    ));
			    if (component->rigid_body) {
			    	component->rigid_body.SetPosition(value);
			    }
		    }
		);
	}
	void PlacedDynamicGeometry::SetRotation(std::span<float const, 4> value) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateRotation(value);
			    auto expected = component->transform.load(std::memory_order_relaxed);
			    Transform desired;
			    do {
			    	desired = expected;
			    	desired.rotation = {value[0], value[1], value[2], value[3]};
			    } while (!component->transform.compare_exchange_weak(
			        expected,
			        desired,
			        std::memory_order_release,
			        std::memory_order_relaxed
			    ));
			    if (component->rigid_body) {
			    	component->rigid_body.SetRotation(value);
			    }
		    }
		);
	}
	void PlacedDynamicGeometry::SetScale(std::span<float const, 3> value) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateVector3(value);
			    auto expected = component->transform.load(std::memory_order_relaxed);
			    Transform desired;
			    do {
			    	desired = expected;
			    	desired.scale = {value[0], value[1], value[2]};
			    } while (!component->transform.compare_exchange_weak(
			        expected,
			        desired,
			        std::memory_order_release,
			        std::memory_order_relaxed
			    ));
		    }
		);
	}
	void PlacedDynamicGeometry::SetVisible(bool value) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    component->visible.store(value, std::memory_order_release);
		    }
		);
	}

	void PlacedDynamicGeometry::SetMaterial(MaterialDescriptor const& material) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    component->material_hash =
			        StoreMaterial(component->material, material, component->material_hash);
		    }
		);
	}
	void PlacedDynamicGeometry::ClearMaterial() {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    component->material = {};
			    component->material_hash = 0;
		    }
		);
	}
	MaterialDescriptor PlacedDynamicGeometry::GetMaterial() const {
		return world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->material;
		    }
		);
	}
	void PlacedDynamicGeometry::UpdateVertices(
	    GeometryAttribute attribute,
	    std::span<std::byte const> data,
	    std::size_t first_vertex
	) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto* geometry = registry->FindGeometry(component->geometry);
			    if (!geometry || !geometry->dynamic) {
			    	throw std::logic_error{"Dynamic placement geometry is missing from its World"};
			    }
			    auto& dynamic = *geometry->dynamic;
			    auto const stream = static_cast<std::size_t>(attribute);
			    if (stream >= world::GeometryWidths.size() ||
			        (geometry->identity.attributes & (1u << stream)) == 0) {
			    	throw std::invalid_argument{"Dynamic attribute is absent from the fixed layout"};
			    }
			    auto const width = world::GeometryWidths[stream];
			    if (data.size() % width != 0) {
			    	throw std::invalid_argument{"Dynamic updates require complete elements"};
			    }
			    auto const count = data.size() / width;
			    if (first_vertex > dynamic.vertex_capacity ||
			        count > dynamic.vertex_capacity - first_vertex ||
			        first_vertex > dynamic.initialized[stream]) {
			    	throw std::out_of_range{
			    	    "Dynamic vertex range exceeds capacity or leaves an uninitialized gap"
			    	};
			    }
			    for (std::size_t offset = 0; offset < data.size(); offset += width) {
			    	std::array<float, 4> value{};
			    	std::memcpy(value.data(), data.data() + offset, width);
			    	double length = 0;
			    	for (std::size_t index = 0; index < width / sizeof(float); ++index) {
			    		if (!std::isfinite(value[index])) {
			    			throw std::invalid_argument{"Dynamic vertex values must be finite"};
			    		}
			    		length += double{value[index]} * value[index];
			    	}
			    	if ((attribute == GeometryAttribute::Normal ||
			    	     attribute == GeometryAttribute::Tangent) &&
			    	    std::abs(length - 1) > .001) {
			    		throw std::invalid_argument{"Dynamic directions must have unit length"};
			    	}
			    	if (attribute == GeometryAttribute::BitangentSign && value[0] != -1 && value[0] != 1) {
			    		throw std::invalid_argument{"Dynamic tangent signs must be +1 or -1"};
			    	}
			    }
			    if (data.empty()) {
			    	return;
			    }
			    auto bytes = std::vector<std::byte>{data.begin(), data.end()};
			    dynamic.updates.emplace_back(
			        dynamic.source_offsets[stream] + first_vertex * width,
			        std::move(bytes)
			    );
			    dynamic.initialized[stream] =
			        std::max(dynamic.initialized[stream], first_vertex + count);
		    }
		);
	}
	void PlacedDynamicGeometry::UpdateIndices(
	    std::span<std::uint32_t const> indices,
	    std::size_t first_index
	) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto* geometry = registry->FindGeometry(component->geometry);
			    if (!geometry || !geometry->dynamic) {
			    	throw std::logic_error{"Dynamic placement geometry is missing from its World"};
			    }
			    auto& dynamic = *geometry->dynamic;
			    if (dynamic.index_capacity == 0) {
			    	throw std::logic_error{"Dynamic geometry is non-indexed"};
			    }
			    if (first_index > dynamic.index_capacity ||
			        indices.size() > dynamic.index_capacity - first_index ||
			        first_index > dynamic.initialized_indices) {
			    	throw std::out_of_range{
			    	    "Dynamic index range exceeds capacity or leaves an uninitialized gap"
			    	};
			    }
			    for (auto index : indices) {
			    	if (index >= dynamic.vertex_count) {
			    		throw std::out_of_range{"Dynamic index exceeds active vertices"};
			    	}
			    }
			    if (indices.empty()) {
			    	return;
			    }
			    auto bytes = std::as_bytes(indices);
			    dynamic.updates.emplace_back(
			        dynamic.source_index_offset + first_index * sizeof(std::uint32_t),
			        std::vector<std::byte>{bytes.begin(), bytes.end()}
			    );
			    dynamic.initialized_indices =
			        std::max(dynamic.initialized_indices, first_index + indices.size());
		    }
		);
	}
	void PlacedDynamicGeometry::SetVertexCount(std::size_t count) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto* geometry = registry->FindGeometry(component->geometry);
			    if (!geometry || !geometry->dynamic) {
			    	throw std::logic_error{"Dynamic placement geometry is missing from its World"};
			    }
			    auto& dynamic = *geometry->dynamic;
			    if (count > dynamic.vertex_capacity) {
			    	throw std::out_of_range{"Dynamic vertex count exceeds capacity"};
			    }
			    for (
			        std::size_t stream = 0;
			        stream < dynamic.initialized.size();
			        ++stream
			    ) {
			    	if ((geometry->identity.attributes &
			    	     (1u << stream)) != 0 &&
			    	    count >
			    	        dynamic.initialized[stream]) {
			    		throw std::out_of_range{"Dynamic vertex count includes uninitialized attributes"};
			    	}
			    }
			    if (dynamic.index_capacity == 0 &&
			        count != 0 &&
			        (count < 3 ||
			         (geometry->identity.topology ==
			              GeometryTopology::TriangleList &&
			          count % 3 != 0))) {
			    	throw std::invalid_argument{"Dynamic primitive count is invalid"};
			    }
			    dynamic.vertex_count = count;
		    }
		);
	}
	void PlacedDynamicGeometry::SetIndexCount(std::size_t count) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto* geometry = registry->FindGeometry(component->geometry);
			    if (!geometry || !geometry->dynamic) {
			    	throw std::logic_error{"Dynamic placement geometry is missing from its World"};
			    }
			    auto& dynamic = *geometry->dynamic;
			    if (dynamic.index_capacity == 0) {
			    	throw std::logic_error{"Dynamic geometry is non-indexed"};
			    }
			    if (count > dynamic.initialized_indices) {
			    	throw std::out_of_range{"Dynamic index count includes uninitialized indices"};
			    }
			    if (count != 0 &&
			        (count < 3 ||
			         (geometry->identity.topology ==
			              GeometryTopology::TriangleList &&
			          count % 3 != 0))) {
			    	throw std::invalid_argument{"Dynamic primitive count is invalid"};
			    }
			    dynamic.index_count = count;
		    }
		);
	}
	PlacedCamera::PlacedCamera(std::uint64_t registry_id, std::uint64_t entity) noexcept :
	    m_registry_id{registry_id}, m_entity{entity}, m_has_component{true} {
	}

	PlacedCamera::PlacedCamera(PlacedCamera&& other) noexcept :
	    m_registry_id{std::exchange(other.m_registry_id, 0)},
	    m_entity{std::exchange(other.m_entity, 0)},
	    m_has_component{std::exchange(other.m_has_component, false)} {
	}

	PlacedCamera& PlacedCamera::operator=(PlacedCamera&& other) noexcept {
		if (this != &other) {
			Unregister();
			m_registry_id = std::exchange(other.m_registry_id, 0);
			m_entity = std::exchange(other.m_entity, 0);
			m_has_component = std::exchange(other.m_has_component, false);
		}
		return *this;
	}

	PlacedCamera::~PlacedCamera() noexcept {
		Unregister();
	}

	void PlacedCamera::Unregister() noexcept {
		if (m_has_component) {
			auto const entity = std::exchange(m_entity, 0);
			m_has_component = false;
			if (auto registry = world::LockRegistry(m_registry_id)) {
				registry->Remove(static_cast<world::WorldEntity>(entity));
			}
			m_registry_id = 0;
		}
	}

	void PlacedCamera::Activate() {
		world::WithPlacement<world::CameraPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    component->active.store(true, std::memory_order_release);
		    }
		);
	}
	void PlacedCamera::Deactivate() noexcept {
		world::WithPlacement<world::CameraPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    if (component) {
				    component->active.store(false, std::memory_order_release);
			    }
		    }
		);
	}
	bool PlacedCamera::IsActive() const noexcept {
		return world::WithPlacement<world::CameraPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component && component->active.load(std::memory_order_acquire);
		    }
		);
	}
	std::uint64_t PlacedCamera::GetID() const noexcept {
		auto registry = world::LockRegistry(m_registry_id);
		if (!registry) {
			return 0;
		}
		std::lock_guard lock{registry->placement_mutex};
		auto const* component = registry->entities.try_get<world::CameraPlacement>(
		    static_cast<world::WorldEntity>(m_entity)
		);
		return component ? component->identity.id : 0;
	}
	Camera PlacedCamera::GetCamera() const {
		return world::WithPlacement<world::CameraPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->ReadCamera();
		    }
		);
	}
	bool PlacedStaticGeometry::IsVisible() const noexcept {
		return world::WithPlacement<world::StaticPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component && component->visible.load();
		    }
		);
	}
	bool PlacedDynamicGeometry::IsVisible() const noexcept {
		return world::WithPlacement<world::DynamicPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component && component->visible.load();
		    }
		);
	}
	Vector3 PlacedCamera::GetPosition() const {
		return GetCamera().position;
	}
	void PlacedCamera::SetPosition(std::span<float const, 3> value) {
		world::WithPlacement<world::CameraPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateVector3(value);
			    component->position.store(
			        Vector3{value[0], value[1], value[2]},
			        std::memory_order_release
			    );
		    }
		);
	}
	void PlacedCamera::SetRotation(std::span<float const, 4> value) {
		world::WithPlacement<world::CameraPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateRotation(value);
			    component->rotation.store(
			        Quaternion{value[0], value[1], value[2], value[3]},
			        std::memory_order_release
			    );
		    }
		);
	}
	void PlacedCamera::SetProjection(CameraProjection const& projection) {
		world::WithPlacement<world::CameraPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateProjection(projection);
			    component->projection.store(projection, std::memory_order_release);
		    }
		);
	}
	PlacedLight::PlacedLight(std::uint64_t registry_id, std::uint64_t entity) noexcept :
	    m_registry_id{registry_id}, m_entity{entity}, m_has_component{true} {
	}

	PlacedLight::PlacedLight(PlacedLight&& other) noexcept :
	    m_registry_id{std::exchange(other.m_registry_id, 0)},
	    m_entity{std::exchange(other.m_entity, 0)},
	    m_has_component{std::exchange(other.m_has_component, false)} {
	}

	PlacedLight& PlacedLight::operator=(PlacedLight&& other) noexcept {
		if (this != &other) {
			Unregister();
			m_registry_id = std::exchange(other.m_registry_id, 0);
			m_entity = std::exchange(other.m_entity, 0);
			m_has_component = std::exchange(other.m_has_component, false);
		}
		return *this;
	}

	PlacedLight::~PlacedLight() noexcept {
		Unregister();
	}

	void PlacedLight::Unregister() noexcept {
		if (m_has_component) {
			auto const entity = std::exchange(m_entity, 0);
			m_has_component = false;
			if (auto registry = world::LockRegistry(m_registry_id)) {
				registry->Remove(static_cast<world::WorldEntity>(entity));
			}
			m_registry_id = 0;
		}
	}

	Quaternion PlacedLight::GetRotation() const {
		return world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->ReadRotation();
		    }
		);
	}
	Transform PlacedLight::GetTransform() const {
		return world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) -> Transform {
			    if (component->motion) {
			    	auto value = component->motion.ReadTransform();
			    	value.scale = {1, 1, 1};
			    	return value;
			    }
			    return {
			        component->position.load(),
			        component->rotation.load(),
			        {1, 1, 1}
			    };
		    }
		);
	}
	LightSource PlacedLight::GetLight() const {
		return world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->source.load();
		    }
		);
	}
	bool PlacedLight::IsEnabled() const noexcept {
		return world::WithPlacement<world::LightPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component && component->enabled.load();
		    }
		);
	}
	Vector3 PlacedLight::GetPosition() const {
		return world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    return component->motion ?
			        component->motion.ReadTransform().position :
			        component->position.load(std::memory_order_acquire);
		    }
		);
	}
	void PlacedLight::SetPosition(std::span<float const, 3> value) {
		world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateVector3(value);
			    component->position.store(
			        Vector3{value[0], value[1], value[2]},
			        std::memory_order_release
			    );
		    }
		);
	}
	void PlacedLight::SetRotation(std::span<float const, 4> value) {
		world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateRotation(value);
			    component->rotation.store(
			        Quaternion{value[0], value[1], value[2], value[3]},
			        std::memory_order_release
			    );
		    }
		);
	}
	void PlacedLight::SetLight(LightSource const& source) {
		world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    world::ValidateLightSource(source);
			    component->source.store(source, std::memory_order_release);
		    }
		);
	}
	void PlacedLight::SetEnabled(bool value) {
		world::WithPlacement<world::LightPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    component->enabled.store(value, std::memory_order_release);
		    }
		);
	}
	World::World(
	    UpdateWorker& updates,
	    std::filesystem::path const& record_directory,
	    std::span<float const, 3> gravity,
	    Environment const& environment,
	    float chunk_size
	) :
	    m_gravity{Vector3{gravity[0], gravity[1], gravity[2]}}, m_environment{environment},
	    m_chunk_size{chunk_size}, m_updates{&updates}, m_record_directory{&record_directory} {
	}
	World::World(World&& other) noexcept :
	    m_gravity{other.m_gravity.load(std::memory_order_relaxed)},
	    m_environment{std::move(other.m_environment)}, m_chunk_size{other.m_chunk_size},
	    m_updates{std::exchange(other.m_updates, nullptr)},
	    m_record_directory{std::exchange(other.m_record_directory, nullptr)} {
		std::lock_guard lock{other.m_registry_mutex};
		m_registry = std::move(other.m_registry);
	}
	World& World::operator=(World&& other) noexcept {
		if (this != &other) {
			std::scoped_lock lock{m_registry_mutex, other.m_registry_mutex};
			if (m_registry) {
				world::UnregisterRegistry(m_registry->id);
				m_registry->Invalidate();
			}
			m_registry = std::move(other.m_registry);
			m_chunk_size = other.m_chunk_size;
			m_updates = std::exchange(other.m_updates, nullptr);
			m_record_directory = std::exchange(other.m_record_directory, nullptr);
			m_gravity.store(
			    other.m_gravity.load(std::memory_order_relaxed),
			    std::memory_order_relaxed
			);
			m_environment = std::move(other.m_environment);
		}
		return *this;
	}
	World::~World() noexcept {
		std::lock_guard lock{m_registry_mutex};
		if (m_registry) {
			world::UnregisterRegistry(m_registry->id);
			m_registry->Invalidate();
		}
	}

	World::operator bool() const noexcept {
		return IsValid();
	}
	bool World::IsValid() const noexcept {
		return m_updates != nullptr;
	}
	void World::EnsureRegistryLocked() {
		if (!m_updates) {
			throw std::logic_error{"World has no Runtime update worker"};
		}
		world::AcquireRegistry(
		    m_registry, m_gravity.load(std::memory_order_acquire), *m_updates, m_record_directory
		);
	}
	float World::GetChunkSize() const {
		if (!IsValid()) {
			throw std::logic_error{"World is empty or moved from"};
		}
		return m_chunk_size;
	}
	Vector3 World::GetGravity() const {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		return m_gravity.load(std::memory_order_acquire);
	}
	Environment const& World::GetEnvironment() const {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		return m_environment;
	}
	RigidBody World::CreateRigidBody(RigidBodyDescriptor const& descriptor) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		return WithRegistryOrCreate([&](world::Registry* registry) {
			auto* physics = registry->entities.ctx().find<WorldPhysics>();
			if (!physics) {
				throw std::logic_error{"This World has no active Physics subsystem"};
			}
			return fyuu_engine::CreateRigidBody(*physics, descriptor);
		});
	}
	void World::SetGravity(std::span<float const, 3> gravity) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		world::ValidateVector3(gravity);
		m_gravity.store(Vector3{gravity[0], gravity[1], gravity[2]}, std::memory_order_release);
		WithRegistry([&](world::Registry* registry) {
			if (!registry) {
				return;
			}
			if (auto* physics = registry->entities.ctx().find<WorldPhysics>()) {
				physics->SetGravity(gravity);
			}
		});
	}
	void World::SetEnvironment(Environment const& environment) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		environment.Validate();
		Environment replacement{environment};
		m_environment = std::move(replacement);
	}

	void World::Clear() {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		WithRegistry([&](world::Registry* registry) {
			if (!registry) {
				return;
			}
			std::lock_guard lock{registry->placement_mutex};
			auto generation = registry->generation.load(std::memory_order_relaxed);
			do {
				if (generation >= std::numeric_limits<std::size_t>::max() - 1) {
					throw std::overflow_error{"World generation exhausted"};
				}
			} while (!registry->generation.compare_exchange_weak(
			    generation,
			    generation + 1,
			    std::memory_order_acq_rel,
			    std::memory_order_relaxed
			));
			if (auto* physics = registry->entities.ctx().find<WorldPhysics>()) {
				physics->Clear();
			}
		});
	}
	PlacedStaticGeometry World::PlaceStaticGeometry(
	    Geometry const& geometry,
	    Transform const& transform
	) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		world::ValidateVector3(transform.position);
		world::ValidateRotation(transform.rotation);
		world::ValidateVector3(transform.scale);
		return WithRegistryOrCreate([&](world::Registry* registry) {
			auto const entity = registry->CreateStatic(geometry, transform);
			return PlacedStaticGeometry{
			    registry->id,
			    static_cast<std::uint64_t>(entity)
			};
		});
	}
	PlacedDynamicGeometry World::PlaceDynamicGeometry(
	    DynamicGeometryDescriptor const& descriptor,
	    Transform const& transform
	) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		world::ValidateVector3(transform.position);
		world::ValidateRotation(transform.rotation);
		world::ValidateVector3(transform.scale);
		return WithRegistryOrCreate([&](world::Registry* registry) {
			auto& catalog = registry->entities.ctx().get<world::GeometryCatalog>();
			auto const source = world::CreateDynamicGeometry(catalog, descriptor);
			auto const entity = registry->Create<world::DynamicPlacement>([&](auto& placement) {
				placement.transform.store(transform, std::memory_order_relaxed);
				placement.geometry = source;
				placement.identity.id = world::Registry::AllocateID(registry->next_placement_id);
			});
			return PlacedDynamicGeometry{
			    registry->id,
			    static_cast<std::uint64_t>(entity)
			};
		});
	}
	PlacedCamera World::PlaceCamera(Camera const& camera) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		world::ValidateVector3(camera.position);
		world::ValidateRotation(camera.rotation);
		world::ValidateProjection(camera.projection);
		return WithRegistryOrCreate([&](world::Registry* registry) {
			auto const entity = registry->Create<world::CameraPlacement>([&](auto& placement) {
				placement.position.store(camera.position, std::memory_order_relaxed);
				placement.rotation.store(camera.rotation, std::memory_order_relaxed);
				placement.projection.store(camera.projection, std::memory_order_relaxed);
				placement.identity.id = world::Registry::AllocateID(registry->next_camera_id);
			});
			return PlacedCamera{
			    registry->id,
			    static_cast<std::uint64_t>(entity)
			};
		});
	}
	PlacedLight World::PlaceLight(
	    LightSource const& source,
	    std::span<float const, 3> position,
	    std::span<float const, 4> rotation
	) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		world::ValidateVector3(position);
		world::ValidateRotation(rotation);
		world::ValidateLightSource(source);
		return WithRegistryOrCreate([&](world::Registry* registry) {
			auto const entity = registry->Create<world::LightPlacement>([&](auto& placement) {
				placement.position.store(
				    Vector3{position[0], position[1], position[2]},
				    std::memory_order_relaxed
				);
				placement.rotation.store(
				    Quaternion{rotation[0], rotation[1], rotation[2], rotation[3]},
				    std::memory_order_relaxed
				);
				placement.source.store(source, std::memory_order_relaxed);
				placement.identity.id = world::Registry::AllocateID(registry->next_placement_id);
			});
			return PlacedLight{
			    registry->id,
			    static_cast<std::uint64_t>(entity)
			};
		});
	}
	void PlacedStaticGeometry::SetGeometry(Geometry const& geometry) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto& catalog = registry->entities.ctx().get<world::GeometryCatalog>();
			    component->geometry = world::AcquireGeometry(catalog, &geometry);
		    }
		);
	}
	world::RenderSnapshot World::CaptureRenderSnapshot(RendererID renderer_id) const {
		if (!IsValid() || renderer_id == 0) {
			throw std::logic_error{"Render admission requires a live World and Renderer"};
		}
		return WithRegistry([&](world::Registry* registry) {
			world::RenderCapture capture{{}, renderer_id, {}, {}};
			boost::scope::scope_fail RestoreDynamicUploads{[&]() noexcept {
				for (auto& upload : capture.snapshot.dynamic_uploads) {
					auto registry = world::LockRegistry(upload.geometry.first);
					if (auto* geometry =
					        registry ? registry->FindGeometry(upload.geometry.second) : nullptr) {
						geometry->dynamic->updates = std::move(upload.updates);
					}
				}
				for (auto const& source : capture.snapshot.new_renderer_bindings) {
					auto registry = world::LockRegistry(source.first);
					if (auto* geometry =
					        registry ? registry->FindGeometry(source.second) : nullptr) {
						geometry->dynamic->renderer_id = 0;
						geometry->dynamic->bound = false;
					}
				}
			}};
			if (auto const* hemisphere =
			        std::get_if<HemisphereEnvironment>(&GetEnvironment().lighting)) {
				capture.snapshot.hemisphere = *hemisphere;
			}
			if (registry) {
				std::uint64_t directional_id = 0;
				registry->Visit<world::LightPlacement>([&](auto const* light) {
					if (!registry->IsCurrent(light->identity) || !light->enabled.load()) {
						return true;
					}
					auto const id = light->identity.id;
					auto const source = light->source.load();
					auto const* emission = std::get_if<DirectionalEmission>(&source.source);
					if (!emission || emission->intensity == 0 ||
					    (directional_id && id >= directional_id)) {
						return true;
					}
					directional_id = id;
					capture.snapshot.directional_rotation = light->ReadRotation();
					auto const rotation =
					    rendering::ModelMatrix({{}, capture.snapshot.directional_rotation});
					/** @brief Local +Z follows emitted rays; shading uses their opposite direction. */
					capture.snapshot.direction_to_light =
					    {-rotation[2], -rotation[6], -rotation[10]};
					for (std::size_t channel = 0; channel < 3; ++channel) {
						auto const radiance = source.color[channel] * emission->intensity;
						if (!std::isfinite(radiance)) {
							throw std::overflow_error{"Directional light radiance is not finite"};
						}
						capture.snapshot.directional_radiance[channel] = radiance;
					}
					return true;
				});
				registry->Visit<world::StaticPlacement>([&](auto const* object) {
					CapturePlacement(registry, object, capture);
					return true;
				});
				registry->Visit<world::DynamicPlacement>([&](auto const* object) {
					CapturePlacement(registry, object, capture);
					return true;
				});
			}
			RestoreDynamicUploads.set_active(false);
			return std::move(capture.snapshot);
		});
	}

} // namespace fyuu_engine
