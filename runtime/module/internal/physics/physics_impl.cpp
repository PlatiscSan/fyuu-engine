module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cmath>
#include <limits>

#include <type_traits>

#include <atomic>
#include <mutex>

#include <shared_mutex>

#include <optional>
#include <variant>

#include <ranges>
#endif
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <tbb/concurrent_queue.h>
#include <boost/scope/scope_fail.hpp>
module fyuu_engine;
import :physics_runtime;
import :physics;
import :updates;
import :simulation_snapshot;
import :world_values;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Static bodies occupy broad-phase layer zero; moving bodies occupy layer one. */
	class BroadPhase final : public JPH::BroadPhaseLayerInterface {
	public:
		JPH::uint GetNumBroadPhaseLayers() const override {
			return 2;
		}
		JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
			return JPH::BroadPhaseLayer{static_cast<JPH::uint8>(layer)};
		}
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
		char const* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
			return layer.GetValue() == 0 ? "Static" : "Moving";
		}
#endif
	};
	class BroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
	public:
		bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broad) const override {
			return layer != 0 || broad.GetValue() != 0;
		}
	};
	class PairFilter final : public JPH::ObjectLayerPairFilter {
	public:
		bool ShouldCollide(JPH::ObjectLayer left, JPH::ObjectLayer right) const override {
			return left != 0 || right != 0;
		}
	};
	BroadPhase s_broad_phase;
	BroadFilter s_broad_filter;
	PairFilter s_pair_filter;
	/** @brief Serializes registration and retirement of Jolt's process-wide factory. */
	std::mutex s_physics_domain_mutex;

	/** @brief Jolt resources remain private and are used only by one Runtime update thread after admission. */
	struct NativePhysics {
		JPH::PhysicsSystem system;
		JPH::TempAllocatorMalloc allocator;
		JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
	};
} // namespace

namespace fyuu_engine {
	/** @brief Coordinates body admission and operations with clearing or destroying their World. */
	struct PhysicsAdmission {
		std::shared_mutex mutex;
		std::atomic_uint32_t count{0};
		std::uint64_t generation = 0;
		bool active = true;
	};

	/** @brief Holds host intentions separately from worker-published body snapshots. */
	struct RigidBodyData {
		std::shared_ptr<UpdateTarget> world;
		PhysicsAdmission* admission; ///< Borrowed from the World retained by this body.
		std::uint64_t generation;
		std::atomic_bool released{false};
		RigidBodyDescriptor descriptor;
		/** @brief Initializes both published and requested snapshots from the aggregate's preceding descriptor. */
		FloatSnapshot<10> desired{PackTransform({descriptor.position, descriptor.rotation, {1, 1, 1}})};
		FloatSnapshot<10> current{PackTransform({descriptor.position, descriptor.rotation, {1, 1, 1}})};
		FloatSnapshot<3> desired_velocity{descriptor.linear_velocity};
		FloatSnapshot<3> current_velocity{descriptor.linear_velocity};
		std::atomic_uint transform_fields{0};
		std::atomic_uint64_t velocity_revision{0};
		void ReleaseAdmission() noexcept {
			if (!released.exchange(true, std::memory_order_acq_rel)) {
				admission->count.fetch_sub(1, std::memory_order_release);
			}
		}
		/** @brief Pins this body's admission throughout a host operation. */
		template <class Callable> auto WithBody(Callable const& Operation) {
			std::shared_lock lock{admission->mutex};
			if (!admission->active || generation != admission->generation) {
				throw std::logic_error{"Physics body is inactive"};
			}
			return Operation();
		}
		~RigidBodyData() {
			ReleaseAdmission();
		}
	};
	/** @brief Stable collision-world owner; body registration never stores public-object addresses. */
	class WorldPhysics::Data final : public UpdateTarget {
	public:
		struct BodyRecord {
			std::weak_ptr<RigidBodyData> owner;
			JPH::BodyID id;
			std::uint64_t transform_revision = 0;
			std::uint64_t velocity_revision = 0;
		};
		std::optional<NativePhysics> m_native;
		std::vector<BodyRecord> m_bodies;
		tbb::concurrent_queue<std::weak_ptr<RigidBodyData>> m_pending;
		PhysicsAdmission m_admission;
		FloatSnapshot<3> m_gravity;
		std::atomic_bool m_gravity_changed{false};
		std::uint32_t m_capacity;
		std::uint32_t m_max_pairs;
		std::uint32_t m_max_contacts;
		explicit Data(std::span<float const, 3> value) : UpdateTarget(), m_gravity(Vector3{value[0], value[1], value[2]}), m_capacity(4096), m_max_pairs(8192), m_max_contacts(4096) {
		}
		~Data() override {
			Stop();
		}
		/** @brief Prevents further host operations and native steps after the World releases ownership. */
		void Deactivate() noexcept {
			std::unique_lock lock{m_admission.mutex};
			m_admission.active = false;
		}
		/** @brief Removes every native body before retiring the native world. */
		void Stop() noexcept {
			if (m_native) {
				auto& interface = m_native->system.GetBodyInterface();
				for (auto const& body : m_bodies) {
					if (auto owner = body.owner.lock()) {
						owner->ReleaseAdmission();
					}
					interface.RemoveBody(body.id);
					interface.DestroyBody(body.id);
				}
				m_bodies.clear();
				m_native.reset();
			}
		}
		void Update(float seconds) override {
			std::shared_lock lock{m_admission.mutex};
			if (!m_admission.active) {
				return;
			}
			std::weak_ptr<RigidBodyData> request;
			std::shared_ptr<RigidBodyData> first;
			if (!m_native) {
				/** @brief Empty Worlds and losing registration candidates allocate no Jolt scene; native construction stays on the update thread. */
				while (m_pending.try_pop(request)) {
					first = request.lock();
					if (first && first->generation == m_admission.generation) {
						break;
					}
					if (first) {
						first->ReleaseAdmission();
						first = {};
					}
				}
				if (!first) {
					return;
				}
				m_native.emplace();
				m_native->system.Init(
				    m_capacity,
				    0,
				    m_max_pairs,
				    m_max_contacts,
				    s_broad_phase,
				    s_broad_filter,
				    s_pair_filter
				);
				auto const value = m_gravity.Read();
				m_native->system.SetGravity(JPH::Vec3{value[0], value[1], value[2]});
			}
			auto& interface = m_native->system.GetBodyInterface();
			if (m_gravity_changed.exchange(false, std::memory_order_acq_rel)) {
				auto const value = m_gravity.Read();
				m_native->system.SetGravity(JPH::Vec3{value[0], value[1], value[2]});
				for (auto const& record : m_bodies) {
					if (auto body = record.owner.lock();
					    body && body->descriptor.motion != PhysicsMotion::Static) {
						interface.ActivateBody(record.id);
					}
				}
			}
			/** @brief Retire expired owners before admitting replacements into the bounded Jolt body array. */
			std::erase_if(m_bodies, [&](BodyRecord const& record) {
				if (auto body = record.owner.lock()) {
					if (body->generation == m_admission.generation) {
						return false;
					}
					body->ReleaseAdmission();
				}
				interface.RemoveBody(record.id);
				interface.DestroyBody(record.id);
				return true;
			});
			for (;;) {
				std::shared_ptr<RigidBodyData> body;
				if (first) {
					body = std::move(first);
					request = body;
				} else {
					if (!m_pending.try_pop(request)) {
						break;
					}
					body = request.lock();
				}
				if (!body) {
					continue;
				}
				if (body->generation != m_admission.generation) {
					body->ReleaseAdmission();
					continue;
				}
				auto shape = std::visit(
				    [](auto const& value) -> JPH::RefConst<JPH::Shape> {
					    if constexpr (
					        std::is_same_v<std::decay_t<decltype(value)>, PhysicsSphere>
					    ) {
						    return new JPH::SphereShape{value.radius};
					    } else if constexpr (
					        std::is_same_v<std::decay_t<decltype(value)>, PhysicsBox>
					    ) {
						    return new JPH::BoxShape{
						        JPH::Vec3{
						            value.half_extent[0],
						            value.half_extent[1],
						            value.half_extent[2]
						        },
						        0
						    };
					    } else if constexpr (
					        std::is_same_v<std::decay_t<decltype(value)>, PhysicsCapsule>
					    ) {
						    if (value.half_height == 0) {
							    return new JPH::SphereShape{value.radius};
						    }
						    JPH::RefConst<JPH::Shape> capsule =
						        new JPH::CapsuleShape{value.half_height, value.radius};
						    return new JPH::RotatedTranslatedShape{
						        JPH::Vec3::sZero(),
						        JPH::Quat{0.70710677f, 0, 0, 0.70710677f},
						        capsule
						    };
					    } else {
						    JPH::VertexList vertices;
						    vertices.reserve(value.positions.size());
						    for (auto const& point : value.positions) {
							    vertices.emplace_back(point[0], point[1], point[2]);
						    }
						    JPH::IndexedTriangleList triangles;
						    triangles.reserve(value.indices.size() / 3);
						    for (std::size_t index = 0; index < value.indices.size(); index += 3) {
							    triangles.emplace_back(
							        value.indices[index],
							        value.indices[index + 1],
							        value.indices[index + 2]
							    );
						    }
						    JPH::MeshShapeSettings settings{
						        std::move(vertices),
						        std::move(triangles)
						    };
						    auto result = settings.Create();
						    if (result.HasError()) {
							    throw std::invalid_argument{result.GetError().c_str()};
						    }
						    return result.Get();
					    }
				    },
				    body->descriptor.shape
				);
				auto const pose = UnpackTransform(body->desired.Read());
				auto const velocity = body->desired_velocity.Read();
				auto const motion = body->descriptor.motion == PhysicsMotion::Static ?
				    JPH::EMotionType::Static :
				    body->descriptor.motion == PhysicsMotion::Kinematic ?
				    JPH::EMotionType::Kinematic :
				    JPH::EMotionType::Dynamic;
				JPH::BodyCreationSettings settings{
				    shape,
				    JPH::RVec3{pose.position[0], pose.position[1], pose.position[2]},
				    JPH::Quat{
				        pose.rotation[0],
				        pose.rotation[1],
				        pose.rotation[2],
				        pose.rotation[3]
				    },
				    motion,
				    static_cast<JPH::ObjectLayer>(motion == JPH::EMotionType::Static ? 0 : 1)
				};
				settings.mLinearVelocity = JPH::Vec3{velocity[0], velocity[1], velocity[2]};
				settings.mFriction = body->descriptor.friction;
				settings.mRestitution = body->descriptor.restitution;
				settings.mGravityFactor = body->descriptor.gravity_factor;
				if (motion == JPH::EMotionType::Dynamic) {
					settings.mOverrideMassProperties =
					    JPH::EOverrideMassProperties::CalculateInertia;
					settings.mMassPropertiesOverride.mMass = body->descriptor.mass;
				}
				if (body->descriptor.lock_rotation) {
					settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX |
					    JPH::EAllowedDOFs::TranslationY | JPH::EAllowedDOFs::TranslationZ;
				}
				auto const activation = motion == JPH::EMotionType::Static ?
				    JPH::EActivation::DontActivate :
				    JPH::EActivation::Activate;
				auto id = interface.CreateAndAddBody(settings, activation);
				if (id.IsInvalid()) {
					/** @brief An owner may expire after the first sweep and release admission before its native slot retires. */
					std::erase_if(m_bodies, [&](BodyRecord const& record) {
						if (auto body = record.owner.lock()) {
							if (body->generation == m_admission.generation) {
								return false;
							}
							body->ReleaseAdmission();
						}
						interface.RemoveBody(record.id);
						interface.DestroyBody(record.id);
						return true;
					});
					id = interface.CreateAndAddBody(settings, activation);
				}
				if (id.IsInvalid()) {
					throw std::runtime_error{"Jolt body capacity exhausted"};
				}
				try {
					m_bodies.push_back({request, id});
				} catch (...) {
					interface.RemoveBody(id);
					interface.DestroyBody(id);
					throw;
				}
			}
			/** @brief Apply host intentions only when their revision changes, preserving physical velocity between steps. */
			for (auto& record : m_bodies) {
				if (auto body = record.owner.lock()) {
					auto const fields =
					    body->transform_fields.exchange(0, std::memory_order_acq_rel);
					if (fields != 0) {
						auto transform = UnpackTransform(body->desired.Read());
						JPH::RVec3 position;
						JPH::Quat rotation;
						interface.GetPositionAndRotation(record.id, position, rotation);
						if ((fields & 1) == 0) {
							transform.position = {
							    static_cast<float>(position.GetX()),
							    static_cast<float>(position.GetY()),
							    static_cast<float>(position.GetZ())
							};
						}
						if ((fields & 2) == 0) {
							transform.rotation = {
							    rotation.GetX(),
							    rotation.GetY(),
							    rotation.GetZ(),
							    rotation.GetW()
							};
						}
						interface.SetPositionAndRotation(
						    record.id,
						    JPH::RVec3{
						        transform.position[0],
						        transform.position[1],
						        transform.position[2]
						    },
						    JPH::Quat{
						        transform.rotation[0],
						        transform.rotation[1],
						        transform.rotation[2],
						        transform.rotation[3]
						    },
						    JPH::EActivation::Activate
						);
					}
					auto const velocity_revision =
					    body->velocity_revision.load(std::memory_order_acquire);
					if (velocity_revision != record.velocity_revision) {
						auto const velocity = body->desired_velocity.Read();
						interface.SetLinearVelocity(
						    record.id,
						    JPH::Vec3{velocity[0], velocity[1], velocity[2]}
						);
						record.velocity_revision = velocity_revision;
					}
				}
			}
			if (m_native->system.Update(seconds, 1, &m_native->allocator, &m_native->jobs) !=
			    JPH::EPhysicsUpdateError::None) {
				throw std::runtime_error{"Jolt physics update exceeded configured capacities"};
			}
			/** @brief Publish completed poses; the host never reads Jolt storage concurrently with Update. */
			for (auto const& record : m_bodies) {
				if (auto body = record.owner.lock()) {
					JPH::RVec3 position;
					JPH::Quat rotation;
					interface.GetPositionAndRotation(record.id, position, rotation);
					body->current.Store(PackTransform(
					    {{static_cast<float>(position.GetX()),
						  static_cast<float>(position.GetY()),
						  static_cast<float>(position.GetZ())},
						 {rotation.GetX(), rotation.GetY(), rotation.GetZ(), rotation.GetW()},
						 {1, 1, 1}}
					));
					auto const velocity = interface.GetLinearVelocity(record.id);
					body->current_velocity.Store(
					    {velocity.GetX(), velocity.GetY(), velocity.GetZ()}
					);
				}
			}
		}
	};

	PhysicsDomain::PhysicsDomain(Subsystem enabled) {
		if ((enabled & Subsystem::Physics) == Subsystem::None) {
			return;
		}
		std::scoped_lock lock(s_physics_domain_mutex);
		if (JPH::Factory::sInstance) {
			throw std::logic_error{"Jolt factory is already owned outside this Runtime"};
		}
		JPH::RegisterDefaultAllocator();
		m_factory.emplace();
		JPH::Factory::sInstance = &*m_factory;
		try {
			JPH::RegisterTypes();
		} catch (...) {
			JPH::UnregisterTypes();
			JPH::Factory::sInstance = nullptr;
			m_factory.reset();
			throw;
		}
	}
	PhysicsDomain::~PhysicsDomain() noexcept {
		if (m_factory) {
			std::scoped_lock lock(s_physics_domain_mutex);
			JPH::UnregisterTypes();
			JPH::Factory::sInstance = nullptr;
			m_factory.reset();
		}
	}

	WorldPhysics WorldPhysics::Create(UpdateWorker& updates, std::span<float const, 3> gravity) {
		updates.Require(Subsystem::Physics);
		world::ValidateVector3(gravity);
		/** @brief Worker simulation storage remains stable across World moves. */
		auto data = std::make_shared<Data>(gravity);
		updates.Register(Subsystem::Physics, data);
		return WorldPhysics{std::move(data)};
	}
	WorldPhysics::WorldPhysics(std::shared_ptr<Data>&& data) noexcept : m_data{std::move(data)} {
	}
	WorldPhysics::WorldPhysics(WorldPhysics&&) noexcept = default;
	WorldPhysics& WorldPhysics::operator=(WorldPhysics&& other) noexcept {
		if (this != &other) {
			if (m_data) {
				m_data->Deactivate();
			}
			m_data = std::move(other.m_data);
		}
		return *this;
	}
	WorldPhysics::~WorldPhysics() {
		if (m_data) {
			m_data->Deactivate();
		}
	}
	RigidBody CreateRigidBody(WorldPhysics& simulation, RigidBodyDescriptor const& descriptor) {
		if (!simulation.m_data) {
			throw std::logic_error{"Physics world is inactive"};
		}
		auto& admission = simulation.m_data->m_admission;
		std::shared_lock lock{admission.mutex};
		if (!admission.active) {
			throw std::logic_error{"Physics world is inactive"};
		}
		world::ValidateVector3(descriptor.position);
		world::ValidateVector3(descriptor.linear_velocity);
		world::ValidateRotation(descriptor.rotation);
		if (descriptor.motion != PhysicsMotion::Static &&
		    descriptor.motion != PhysicsMotion::Kinematic &&
		    descriptor.motion != PhysicsMotion::Dynamic) {
			throw std::invalid_argument{"Unknown physics motion type"};
		}
		if (!std::isfinite(descriptor.friction) || descriptor.friction < 0 ||
		    !std::isfinite(descriptor.restitution) || descriptor.restitution < 0 ||
		    descriptor.restitution > 1) {
			throw std::invalid_argument{"Invalid physics material"};
		}
		if (!std::isfinite(descriptor.gravity_factor) ||
		    (descriptor.motion == PhysicsMotion::Dynamic &&
		     (!std::isfinite(descriptor.mass) || descriptor.mass <= 0))) {
			throw std::invalid_argument{
			    "Physics gravity factor must be finite and dynamic mass must be positive"
			};
		}
		std::visit(
		    [&](auto const& shape) {
			    if constexpr (std::is_same_v<std::decay_t<decltype(shape)>, PhysicsSphere>) {
				    if (!std::isfinite(shape.radius) || shape.radius <= 0) {
					    throw std::invalid_argument{"Sphere radius must be positive"};
				    }
			    } else if constexpr (std::is_same_v<std::decay_t<decltype(shape)>, PhysicsBox>) {
				    world::ValidateVector3(shape.half_extent, true);
				    if (std::ranges::any_of(shape.half_extent, [](float size) {
					        return size <= 0;
				        })) {
					    throw std::invalid_argument{"Box half extents must be positive"};
				    }
			    } else if constexpr (
			        std::is_same_v<std::decay_t<decltype(shape)>, PhysicsCapsule>
			    ) {
				    if (!std::isfinite(shape.radius) || shape.radius <= 0 ||
					    !std::isfinite(shape.half_height) || shape.half_height < 0) {
					    throw std::invalid_argument{"Invalid capsule dimensions"};
				    }
			    } else {
				    if (descriptor.motion != PhysicsMotion::Static) {
					    throw std::invalid_argument{"Triangle mesh colliders must be static"};
				    }
				    if (shape.positions.size() < 3 ||
					    shape.positions.size() > std::numeric_limits<std::uint32_t>::max() ||
					    shape.indices.empty() || shape.indices.size() % 3 != 0) {
					    throw std::invalid_argument{
					        "Physics mesh requires vertices and complete indexed triangles"
					    };
				    }
				    for (auto const& point : shape.positions) {
					    world::ValidateVector3(point);
				    }
				    for (auto index : shape.indices) {
					    if (index >= shape.positions.size()) {
						    throw std::out_of_range{"Physics mesh index exceeds vertex count"};
					    }
				    }
				    for (std::size_t index = 0; index < shape.indices.size(); index += 3) {
					    auto const& a = shape.positions[shape.indices[index]];
					    auto const& b = shape.positions[shape.indices[index + 1]];
					    auto const& c = shape.positions[shape.indices[index + 2]];
					    double ux = double(b[0]) - a[0], uy = double(b[1]) - a[1],
					           uz = double(b[2]) - a[2];
					    double vx = double(c[0]) - a[0], vy = double(c[1]) - a[1],
					           vz = double(c[2]) - a[2];
					    if (uy * vz == uz * vy && uz * vx == ux * vz && ux * vy == uy * vx) {
						    throw std::invalid_argument{
						        "Physics mesh contains a degenerate triangle"
						    };
					    }
				    }
			    }
		    },
		    descriptor.shape
		);
		auto count = admission.count.load(std::memory_order_acquire);
		for (;;) {
			if (count >= simulation.m_data->m_capacity) {
				throw std::length_error{"Physics world body capacity exceeded"};
			}
			if (admission.count.compare_exchange_weak(
			        count,
			        count + 1,
			        std::memory_order_acq_rel
			    )) {
				break;
			}
		}
		/** @brief A body has independent ownership and remains stable across handle moves and worker access. */
		auto body = [&]() {
			boost::scope::scope_fail Rollback{[&]() noexcept {
				admission.count.fetch_sub(1, std::memory_order_release);
			}};
			return std::make_shared<RigidBodyData>(
			    simulation.m_data,
			    &admission,
			    admission.generation,
			    false,
			    descriptor
			);
		}();
		simulation.m_data->m_pending.push(body);
		return RigidBody{std::move(body)};
	}
	RigidBody::RigidBody(std::shared_ptr<RigidBodyData>&& data) noexcept : m_data(std::move(data)) {
	}
	RigidBody::RigidBody() noexcept = default;
	RigidBody::RigidBody(RigidBody const&) = default;
	RigidBody& RigidBody::operator=(RigidBody const&) = default;
	RigidBody::RigidBody(RigidBody&&) noexcept = default;
	RigidBody& RigidBody::operator=(RigidBody&&) noexcept = default;
	RigidBody::~RigidBody() = default;
	RigidBody::operator bool() const noexcept {
		return static_cast<bool>(m_data);
	}
	Transform RigidBody::GetTransform() const {
		if (!m_data) {
			throw std::logic_error{"Physics body is inactive"};
		}
		return m_data->WithBody([&] {
			return UnpackTransform(m_data->current.Read());
		});
	}
	Vector3 RigidBody::GetLinearVelocity() const {
		if (!m_data) {
			throw std::logic_error{"Physics body is inactive"};
		}
		return m_data->WithBody([&] {
			return m_data->current_velocity.Read();
		});
	}
	void RigidBody::SetTransform(Transform const& transform) {
		if (!m_data) {
			throw std::logic_error{"Physics body is inactive"};
		}
		m_data->WithBody([&] {
			world::ValidateVector3(transform.position);
			world::ValidateRotation(transform.rotation);
			if (transform.scale != Vector3{1, 1, 1}) {
				throw std::invalid_argument{"Physics shape scale is fixed at creation"};
			}
			m_data->desired.Store(PackTransform(transform));
			m_data->transform_fields.fetch_or(3, std::memory_order_release);
		});
	}
	void RigidBody::SetPosition(std::span<float const, 3> position) {
		if (!m_data) {
			throw std::logic_error{"Physics body is inactive"};
		}
		m_data->WithBody([&] {
			world::ValidateVector3(position);
			auto desired = UnpackTransform(m_data->desired.Read());
			desired.position = {position[0], position[1], position[2]};
			m_data->desired.Store(PackTransform(desired));
			m_data->transform_fields.fetch_or(1, std::memory_order_release);
		});
	}
	void RigidBody::SetRotation(std::span<float const, 4> rotation) {
		if (!m_data) {
			throw std::logic_error{"Physics body is inactive"};
		}
		m_data->WithBody([&] {
			world::ValidateRotation(rotation);
			auto desired = UnpackTransform(m_data->desired.Read());
			desired.rotation = {rotation[0], rotation[1], rotation[2], rotation[3]};
			m_data->desired.Store(PackTransform(desired));
			m_data->transform_fields.fetch_or(2, std::memory_order_release);
		});
	}
	void RigidBody::SetLinearVelocity(std::span<float const, 3> velocity) {
		if (!m_data) {
			throw std::logic_error{"Physics body is inactive"};
		}
		m_data->WithBody([&] {
			if (m_data->descriptor.motion == PhysicsMotion::Static) {
				throw std::logic_error{"Static bodies have no velocity"};
			}
			world::ValidateVector3(velocity);
			m_data->desired_velocity.Store({velocity[0], velocity[1], velocity[2]});
			m_data->velocity_revision.fetch_add(1, std::memory_order_release);
		});
	}
	void WorldPhysics::Clear() noexcept {
		if (m_data) {
			auto& admission = m_data->m_admission;
			std::unique_lock lock{admission.mutex};
			++admission.generation;
		}
	}
	void WorldPhysics::SetGravity(std::span<float const, 3> gravity) {
		if (!m_data) {
			throw std::logic_error{"Physics world is inactive"};
		}
		auto& admission = m_data->m_admission;
		std::shared_lock lock{admission.mutex};
		if (!admission.active) {
			throw std::logic_error{"Physics world is inactive"};
		}
		world::ValidateVector3(gravity);
		m_data->m_gravity.Store({gravity[0], gravity[1], gravity[2]});
		m_data->m_gravity_changed.store(true, std::memory_order_release);
	}
} // namespace fyuu_engine
