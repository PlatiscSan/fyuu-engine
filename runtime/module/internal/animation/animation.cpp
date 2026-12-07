module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>
#include <iterator>

#include <cstring>

#include <cmath>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <atomic>

#include <optional>

#include <span>
#endif
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/animation/offline/animation_builder.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/base/maths/soa_transform.h>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/io/archive.h>
#include <ozz/base/io/stream.h>
#include <ozz/base/memory/unique_ptr.h>
module fyuu_engine:animation_runtime;
import :animation;
import :updates;
import :simulation_snapshot;
import :world_values;
import :render_transforms;
import :animation_constraints;
import :animation_physics;
import :animation_archive;
import :world_archive;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
    /** @brief Bounds-checks ozz reads and seeks against one immutable compressed record. */
    class AnimationInput final : public ozz::io::Stream {
        std::span<std::byte const> m_bytes;
        std::size_t m_offset = 0;
    public:
        explicit AnimationInput(std::span<std::byte const> bytes) : m_bytes{bytes} {
            if (bytes.empty() || bytes.size() > 64u * 1024u * 1024u) { throw std::invalid_argument{"Invalid compressed animation size"}; }
        }
        bool opened() const override { return true; }
        std::size_t Read(void* output, std::size_t size) override {
            if (size > m_bytes.size() - m_offset) { throw std::invalid_argument{"Truncated compressed animation"}; }
            if (size != 0) { std::memcpy(output, m_bytes.data() + m_offset, size); }
            m_offset += size; return size;
        }
        std::size_t Write(void const*, std::size_t) override { throw std::logic_error{"Animation input is read-only"}; }
        int Seek(int offset, Origin origin) override {
            auto base = origin == kSet ? 0 : origin == kCurrent ? static_cast<std::int64_t>(m_offset) : static_cast<std::int64_t>(m_bytes.size());
            auto position = base + offset;
            if (position < 0 || static_cast<std::uint64_t>(position) > m_bytes.size()) { throw std::invalid_argument{"Invalid compressed animation seek"}; }
            m_offset = static_cast<std::size_t>(position); return 0;
        }
        int Tell() const override { return static_cast<int>(m_offset); }
        std::size_t Size() const override { return m_bytes.size(); }
    };
} // namespace

namespace fyuu_engine::world {
    /** @brief Writes each TRS component explicitly, independent of native padding. */
    void ArchiveWriter::WriteTransform(fyuu_engine::Transform const& value) {
        Floats(value.position); Floats(value.rotation); Floats(value.scale);
    }
    /** @brief Reads a finite TRS; clip and binding construction validate its semantic constraints. */
    fyuu_engine::Transform ArchiveReader::ReadTransform() {
        return {Floats<3>(), Floats<4>(), Floats<3>()};
    }
} // namespace fyuu_engine::world

namespace {
    /** @brief Builds aggregate clip metadata and validates deformation dependencies before publication. */
    template <class Data>
    Data CreateAnimationClipData(
        ozz::unique_ptr<ozz::animation::Animation>&& value,
        fyuu_engine::AnimationClipDescriptor const& source
    ) {
        Data data{
            .animation = std::move(value),
            .parents = {source.parents.begin(), source.parents.end()},
            .inverse_bind = {source.inverse_bind_matrices.begin(), source.inverse_bind_matrices.end()},
            .rest = {source.rest_pose.begin(), source.rest_pose.end()},
            .constraints = {source.constraints.begin(), source.constraints.end()},
            .morphs = {source.morphs.begin(), source.morphs.end()},
            .rigid_bodies = {source.rigid_bodies.begin(), source.rigid_bodies.end()},
            .rigid_joints = {source.rigid_joints.begin(), source.rigid_joints.end()},
            .gravity = source.gravity
        };
        for (auto const& track : source.properties) { data.properties.push_back({track.property, track.target, {track.keys.begin(), track.keys.end()}}); }
        std::vector<unsigned char> state(data.morphs.size());
        auto VisitMorph = [&](auto const& Self, std::uint32_t morph) -> void {
            if (state[morph] == 2) { return; }
            if (state[morph] == 1) { throw std::invalid_argument{"Morph groups contain a cycle"}; }
            state[morph] = 1;
            for (auto const& group : data.morphs[morph].groups) { Self(Self, group.morph); }
            state[morph] = 2; data.morph_order.push_back(morph);
        };
        for (std::uint32_t morph = 0; morph < data.morphs.size(); ++morph) { VisitMorph(VisitMorph, morph); }
        std::ranges::reverse(data.morph_order);
        std::vector<bool> required(data.morphs.size());
        for (auto const& track : data.properties) { if (track.property == fyuu_engine::AnimationProperty::MorphWeight && std::ranges::any_of(track.keys, [](auto const& key) { return key.value != 0; })) { required[track.target] = true; } }
        for (auto morph : data.morph_order) {
            if (!required[morph]) { continue; }
            if (data.morphs[morph].type == fyuu_engine::AnimationMorphType::Material || data.morphs[morph].type == fyuu_engine::AnimationMorphType::Unsupported) { throw std::invalid_argument{"Selected morph type is not supported: " + data.morphs[morph].name}; }
            for (auto const& group : data.morphs[morph].groups) { if (group.weight != 0) { required[group.morph] = true; } }
        }
        for (std::uint32_t joint = 0; joint < data.constraints.size(); ++joint) {
            auto const& c = data.constraints[joint];
            if (c.append_parent >= 0 || c.ik_target >= 0 || c.fixed_axis != fyuu_engine::Vector3{}) { data.order.push_back(joint); }
        }
        std::stable_sort(data.order.begin(), data.order.end(), [&](auto left, auto right) { return data.constraints[left].order < data.constraints[right].order; });
        if (!data.order.empty()) {
            data.subtree_begin.resize(data.parents.size()); data.subtree_end.resize(data.parents.size()); data.traversal.reserve(data.parents.size());
            auto Visit = [&](auto const& Self, std::uint32_t joint) -> void {
                data.subtree_begin[joint] = static_cast<std::uint32_t>(data.traversal.size()); data.traversal.push_back(joint);
                for (std::uint32_t child = joint + 1; child < data.parents.size(); ++child) { if (data.parents[child] == static_cast<std::int32_t>(joint)) { Self(Self, child); } }
                data.subtree_end[joint] = static_cast<std::uint32_t>(data.traversal.size());
            };
            for (std::uint32_t root = 0; root < data.parents.size(); ++root) { if (data.parents[root] < 0) { Visit(Visit, root); } }
        }
        return data;
    }
} // namespace

namespace fyuu_engine {
    /** @brief Stores only compressed ozz tracks after clip construction; raw keys are temporary. */
    struct AnimationClipData {
        struct Property {
            AnimationProperty property;
            std::uint32_t target;
            std::vector<AnimationScalarKey> keys;
        };
        ozz::unique_ptr<ozz::animation::Animation> animation;
        std::vector<std::int32_t> parents;
        std::vector<Matrix4> inverse_bind;
        std::vector<Transform> rest;
        std::vector<AnimationJointConstraint> constraints;
        std::vector<std::uint32_t> order;
        std::vector<std::uint32_t> traversal, subtree_begin, subtree_end;
        std::vector<Property> properties;
        std::vector<AnimationMorph> morphs;
        std::vector<std::uint32_t> morph_order;
        std::vector<AnimationRigidBody> rigid_bodies;
        std::vector<AnimationRigidJoint> rigid_joints;
        Vector3 gravity;
        /** @brief Encodes this immutable clip without exposing its compressed tracks or deformation arrays. */
        void Serialize(world::ArchiveWriter& writer) const {
            auto const& clip = *this;
            writer.Float(clip.animation->duration()); writer.Integer(clip.animation->num_tracks(), 4);
            ozz::io::MemoryStream stream;
            ozz::io::OArchive archive{&stream, ozz::kLittleEndian};
            clip.animation->Save(archive);
            std::vector<std::byte> compressed(stream.Size()); stream.Seek(0, ozz::io::Stream::kSet);
            stream.Read(compressed.data(), compressed.size()); writer.Integer(7, 4); writer.Bytes(compressed);
            writer.Integer(clip.parents.size()); for (auto value : clip.parents) { writer.Integer(static_cast<std::uint32_t>(value), 4); }
            writer.Integer(clip.inverse_bind.size()); for (auto const& value : clip.inverse_bind) { writer.Floats(value); }
            writer.Integer(clip.rest.size()); for (auto const& value : clip.rest) { writer.WriteTransform(value); }
            writer.Integer(clip.constraints.size());
            for (auto const& c : clip.constraints) {
                writer.Integer(static_cast<std::uint32_t>(c.order), 4); writer.Integer(static_cast<std::uint32_t>(c.append_parent), 4); writer.Float(c.append_ratio);
                writer.Boolean(c.append_rotation); writer.Boolean(c.append_translation); writer.Boolean(c.append_local); writer.Boolean(c.after_physics);
                writer.Floats(c.fixed_axis); writer.Integer(static_cast<std::uint32_t>(c.ik_target), 4); writer.Integer(c.iterations, 4); writer.Float(c.angle_limit);
                writer.Integer(c.links.size());
                for (auto const& link : c.links) { writer.Integer(link.joint, 4); writer.Boolean(link.limited); writer.Floats(link.minimum); writer.Floats(link.maximum); }
            }
            writer.Integer(clip.properties.size());
            for (auto const& property : clip.properties) {
                writer.Integer(static_cast<unsigned>(property.property), 1); writer.Integer(property.target, 4); writer.Integer(property.keys.size());
                for (auto const& key : property.keys) { writer.Float(key.time); writer.Float(key.value); }
            }
            writer.Integer(clip.morphs.size());
            for (auto const& morph : clip.morphs) {
                writer.String(morph.name); writer.Integer(static_cast<unsigned>(morph.type), 1); writer.Integer(morph.bones.size());
                for (auto const& bone : morph.bones) { writer.Integer(bone.joint, 4); writer.Floats(bone.position); writer.Floats(bone.rotation); }
                writer.Integer(morph.groups.size()); for (auto const& group : morph.groups) { writer.Integer(group.morph, 4); writer.Float(group.weight); }
            }
            writer.Integer(clip.rigid_bodies.size());
            for (auto const& body : clip.rigid_bodies) {
                writer.Integer(static_cast<std::uint32_t>(body.joint), 4); writer.Integer(body.group, 4); writer.Integer(body.mask, 4);
                writer.Integer(static_cast<unsigned>(body.shape), 1); writer.Integer(static_cast<unsigned>(body.motion), 1);
                writer.Floats(body.size); writer.WriteTransform(body.bind);
                writer.Float(body.mass); writer.Float(body.linear_damping); writer.Float(body.angular_damping); writer.Float(body.restitution); writer.Float(body.friction);
            }
            writer.Integer(clip.rigid_joints.size());
            for (auto const& joint : clip.rigid_joints) {
                writer.Integer(joint.first, 4); writer.Integer(joint.second, 4); writer.WriteTransform(joint.frame);
                writer.Floats(joint.translation_min); writer.Floats(joint.translation_max); writer.Floats(joint.rotation_min); writer.Floats(joint.rotation_max);
                writer.Floats(joint.linear_spring); writer.Floats(joint.angular_spring);
            }
            writer.Floats(clip.gravity);
        }
        /** @brief Validates the current compressed format and all deformation metadata before sharing this clip. */
        static std::shared_ptr<AnimationClipData const> Deserialize(world::ArchiveReader& reader) {
            auto duration = reader.Float(); auto tracks_count = reader.Integer(4);
            if (tracks_count == 0 || tracks_count > ozz::animation::Skeleton::kMaxJoints || duration <= 0 || reader.Integer(4) != 7) { throw std::invalid_argument{"Unsupported archived animation"}; }
            auto compressed = reader.Bytes();
            std::vector<AnimationTrack> tracks(tracks_count);
            std::vector<std::int32_t> parents(reader.Count(4)); for (auto& value : parents) { value = static_cast<std::int32_t>(reader.Integer(4)); }
            std::vector<Matrix4> inverse(reader.Count(64)); for (auto& value : inverse) { value = reader.Floats<16>(); }
            std::vector<Transform> rest(reader.Count(40)); for (auto& value : rest) { value = reader.ReadTransform(); }
            std::vector<AnimationJointConstraint> constraints(reader.Count(44));
            for (auto& c : constraints) {
                c.order = static_cast<std::int32_t>(reader.Integer(4)); c.append_parent = static_cast<std::int32_t>(reader.Integer(4)); c.append_ratio = reader.Float();
                c.append_rotation = reader.Boolean(); c.append_translation = reader.Boolean(); c.append_local = reader.Boolean(); c.after_physics = reader.Boolean();
                c.fixed_axis = reader.Floats<3>(); c.ik_target = static_cast<std::int32_t>(reader.Integer(4)); c.iterations = static_cast<std::uint32_t>(reader.Integer(4)); c.angle_limit = reader.Float();
                c.links.resize(reader.Count(29)); for (auto& link : c.links) { link.joint = static_cast<std::uint32_t>(reader.Integer(4)); link.limited = reader.Boolean(); link.minimum = reader.Floats<3>(); link.maximum = reader.Floats<3>(); }
            }
            std::vector<AnimationPropertyTrack> properties(reader.Count(13)); std::vector<std::vector<AnimationScalarKey>> keys(properties.size());
            for (std::size_t i = 0; i < properties.size(); ++i) {
                auto& p = properties[i]; p.property = static_cast<AnimationProperty>(reader.Integer(1)); p.target = static_cast<std::uint32_t>(reader.Integer(4));
                keys[i].resize(reader.Count(8)); for (auto& key : keys[i]) { key.time = reader.Float(); key.value = reader.Float(); } p.keys = keys[i];
            }
            std::vector<AnimationMorph> morphs(reader.Count(25));
            for (auto& morph : morphs) {
                morph.name = reader.String(); morph.type = static_cast<AnimationMorphType>(reader.Integer(1));
                if (morph.type > AnimationMorphType::Unsupported) { throw std::invalid_argument{"Invalid archived morph type"}; }
                morph.bones.resize(reader.Count(32)); for (auto& bone : morph.bones) { bone.joint = static_cast<std::uint32_t>(reader.Integer(4)); bone.position = reader.Floats<3>(); bone.rotation = reader.Floats<4>(); }
                morph.groups.resize(reader.Count(8)); for (auto& group : morph.groups) { group.morph = static_cast<std::uint32_t>(reader.Integer(4)); group.weight = reader.Float(); }
            }
            std::vector<AnimationRigidBody> bodies(reader.Count(86));
            for (auto& body : bodies) {
                body.joint = static_cast<std::int32_t>(reader.Integer(4)); body.group = static_cast<std::uint32_t>(reader.Integer(4)); body.mask = static_cast<std::uint32_t>(reader.Integer(4));
                body.shape = static_cast<AnimationRigidShape>(reader.Integer(1)); body.motion = static_cast<AnimationRigidMotion>(reader.Integer(1)); body.size = reader.Floats<3>(); body.bind = reader.ReadTransform();
                body.mass = reader.Float(); body.linear_damping = reader.Float(); body.angular_damping = reader.Float(); body.restitution = reader.Float(); body.friction = reader.Float();
            }
            std::vector<AnimationRigidJoint> joints(reader.Count(120));
            for (auto& joint : joints) {
                joint.first = static_cast<std::uint32_t>(reader.Integer(4)); joint.second = static_cast<std::uint32_t>(reader.Integer(4)); joint.frame = reader.ReadTransform();
                joint.translation_min = reader.Floats<3>(); joint.translation_max = reader.Floats<3>(); joint.rotation_min = reader.Floats<3>(); joint.rotation_max = reader.Floats<3>();
                joint.linear_spring = reader.Floats<3>(); joint.angular_spring = reader.Floats<3>();
            }
            auto gravity = reader.Floats<3>();
            /** @brief Reuse full descriptor validation and build traversal metadata without storing duplicate raw tracks. */
            AnimationClip{AnimationClipDescriptor{duration, tracks, parents, inverse, rest, constraints, properties, morphs, bodies, joints, gravity}};
            AnimationInput input{compressed};
            ozz::io::IArchive check{&input}; float encoded_duration; std::uint32_t encoded_tracks; check >> encoded_duration; check >> encoded_tracks;
            if (encoded_duration != duration || encoded_tracks != tracks_count) { throw std::invalid_argument{"Compressed animation header differs from its descriptor"}; }
            /** @brief Bound every allocation count in the current ozz v7 header before Load allocates its arrays. */
            for (unsigned i = 0; i < 11; ++i) { std::uint32_t count; check >> count; if (count > compressed.size()) { throw std::invalid_argument{"Compressed animation allocation exceeds its record"}; } }
            input.Seek(0, ozz::io::Stream::kSet); ozz::io::IArchive archive{&input};
            auto animation = ozz::make_unique<ozz::animation::Animation>(); animation->Load(archive, 7);
            if (static_cast<std::size_t>(input.Tell()) != input.Size()) { throw std::invalid_argument{"Trailing compressed animation data"}; }
            return std::make_shared<AnimationClipData>(
                ::CreateAnimationClipData<AnimationClipData>(
                    std::move(animation),
                    AnimationClipDescriptor{duration, tracks, parents, inverse, rest, constraints, properties, morphs, bodies, joints, gravity}
                )
            );
        }
    };
    /** @brief Owns a sampling context and fixed output arrays at a stable address across player moves. */
    class AnimationPlayerData final : public UpdateTarget {
    public:
        std::shared_ptr<AnimationClipData const> m_clip;
        ozz::animation::SamplingJob::Context m_context;
        std::vector<ozz::math::SoaTransform> m_locals;
        std::vector<FloatSnapshot<10>> m_pose;
        std::vector<Matrix4> m_models;
        std::vector<FloatSnapshot<16>> m_palette;
        std::vector<Transform> m_sampled_pose, m_constraint_globals, m_base_pose, m_append_pose;
        std::vector<float> m_weights;
        std::vector<FloatSnapshot<1>> m_morph_weights;
        std::vector<unsigned char> m_ik_enabled;
        std::atomic_bool m_visible{true};
        std::atomic_bool m_active{true};
        std::optional<AnimationPhysics> m_physics;
        std::atomic_uint64_t m_pose_revision{0};
        FloatSnapshot<10> m_override_pose;
        std::atomic_uint32_t m_override_joint{std::numeric_limits<std::uint32_t>::max()};
        std::atomic_uint64_t m_override_revision{0};
        std::uint64_t m_last_override = 0;
        std::atomic_bool m_playing;
        bool m_loop;
        bool m_physics_enabled;
        std::atomic<float> m_speed;
        std::atomic<float> m_time{0};
        std::atomic<float> m_desired_time{0};
        std::atomic_uint64_t m_seek_revision{0};
        std::uint64_t m_last_seek = 0;
        bool m_sampled = false; ///< Unchanged paused poses retain the previous sample without decoding again.
        std::uint64_t m_id = [] {
            static std::atomic_uint64_t s_next{1}; auto value = s_next.load(std::memory_order_relaxed);
            for (;;) {
                if (value == std::numeric_limits<std::uint64_t>::max()) { throw std::overflow_error{"Animation playback IDs exhausted"}; }
                if (s_next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed)) { return value; }
            }
        }();

        /** @brief Serializes the shared clip and playback controls owned by this sampler. */
        void Serialize(world::ArchiveWriter& writer, AnimationArchive& archive) const {
            if (!m_active.load(std::memory_order_acquire)) { throw std::logic_error{"Cannot archive inactive animation playback"}; }
            archive.WriteClip(writer, m_clip);
            writer.Boolean(m_playing.load(std::memory_order_acquire));
            writer.Boolean(m_loop); writer.Boolean(m_physics_enabled);
            writer.Float(m_speed.load(std::memory_order_acquire));
            writer.Float(m_time.load(std::memory_order_acquire));
        }
        /** @brief Samples restored controls privately before any background worker can observe the new owner. */
        static RestoredAnimationPlayback Deserialize(world::ArchiveReader& reader, AnimationArchive& archive, UpdateWorker& updates) {
            auto clip = archive.ReadClip(reader);
            auto playing = reader.Boolean(); AnimationPlaybackOptions options;
            options.playing = false; options.loop = reader.Boolean(); options.physics = reader.Boolean();
            options.speed = reader.Float(); auto time = reader.Float();
            updates.Require(Subsystem::Animation);
            if (time < 0 || time > clip->animation->duration()) { throw std::invalid_argument{"Archived playback time exceeds duration"}; }
            /** @brief Stable sampling arrays are shared by retained bindings and the update worker, independent of handle moves. */
            auto data = std::make_shared<AnimationPlayerData>(clip, options, updates.Enabled(Subsystem::Physics));
            data->m_desired_time.store(time); data->m_seek_revision.store(1); data->Update(0);
            return {std::move(data), playing};
        }
        AnimationPlayerData(
            std::shared_ptr<AnimationClipData const> const& source,
            AnimationPlaybackOptions const& options,
            bool physics_available
        ) :
            UpdateTarget(), m_clip(source), m_context(source->animation->num_tracks()),
            m_locals(static_cast<std::size_t>(source->animation->num_soa_tracks())),
            m_pose(static_cast<std::size_t>(source->animation->num_tracks())),
            m_models(m_pose.size()), m_palette(m_pose.size()),
            m_sampled_pose(m_pose.size()), m_constraint_globals(source->order.empty() ? 0 : m_pose.size()),
            m_base_pose(m_constraint_globals.size()), m_append_pose(m_constraint_globals.size()),
            m_weights(source->morphs.size()), m_morph_weights(source->morphs.size()), m_ik_enabled(m_pose.size(), 1),
            m_physics{[&]() -> std::optional<AnimationPhysics> {
                if (options.physics && physics_available && !source->rigid_bodies.empty()) { return std::optional<AnimationPhysics>{std::in_place, source->rigid_bodies, source->rigid_joints, source->rest, source->parents, source->gravity}; }
                return {};
            }()},
            m_playing(options.playing), m_loop(options.loop), m_physics_enabled(options.physics), m_speed(options.speed) {}
        ~AnimationPlayerData() override { Stop(); }
        void Stop() noexcept { m_active.store(false, std::memory_order_release); if (m_physics) { m_physics->Stop(); } }

        void Update(float seconds) override {
            float current = m_time.load(std::memory_order_relaxed);
            auto const previous = current;
            auto const seek = m_seek_revision.load(std::memory_order_acquire);
            std::uint64_t override_version;
            std::uint32_t overridden;
            std::array<float, 10> overridden_pose;
            for (;;) {
                override_version = m_override_revision.load(std::memory_order_acquire);
                if ((override_version & 1) != 0) { continue; }
                overridden = m_override_joint.load(std::memory_order_relaxed);
                overridden_pose = m_override_pose.Read();
                if (override_version == m_override_revision.load(std::memory_order_acquire)) { break; }
            }
            auto reset = !m_sampled || seek != m_last_seek;
            reset = reset || override_version != m_last_override;
            m_last_override = override_version;
            if (seek != m_last_seek) {
                current = m_desired_time.load(std::memory_order_relaxed);
                m_last_seek = seek;
            } else if (m_playing.load(std::memory_order_acquire)) {
                auto const duration = m_clip->animation->duration();
                double next = double{current} + double{seconds} * m_speed.load(std::memory_order_relaxed);
                if (m_loop) {
                    next = std::fmod(next, duration);
                    if (next < 0) { next += duration; }
                } else {
                    if (next < 0 || next > duration) { m_playing.store(false, std::memory_order_release); }
                    next = std::clamp(next, 0.0, double{duration});
                }
                current = static_cast<float>(next);
            }
            reset = reset || current < previous;
            if (m_sampled && current == previous && !reset) { return; }
            ozz::animation::SamplingJob job;
            job.animation = m_clip->animation.get();
            job.context = &m_context;
            job.ratio = current / m_clip->animation->duration();
            job.output = {m_locals.data(), m_locals.size()};
            if (!job.Run()) { throw std::runtime_error{"ozz animation sampling failed"}; }
            /** @brief Solve in worker-owned scratch while readers retain the previous coherent pose. */
            for (std::size_t joint = 0; joint < m_pose.size(); ++joint) {
                auto const& local = m_locals[joint / 4];
                auto const lane = joint % 4;
                std::array<float, 10> components;
                auto Store = [&](std::size_t index, ozz::math::SimdFloat4 value) {
                    float lanes[4];
                    ozz::math::StorePtrU(value, lanes);
                    components[index] = lanes[lane];
                };
                Store(0, local.translation.x); Store(1, local.translation.y); Store(2, local.translation.z);
                Store(3, local.rotation.x); Store(4, local.rotation.y); Store(5, local.rotation.z); Store(6, local.rotation.w);
                Store(7, local.scale.x); Store(8, local.scale.y); Store(9, local.scale.z);
                m_sampled_pose[joint] = UnpackTransform(components);
            }
            if (overridden != std::numeric_limits<std::uint32_t>::max()) { m_sampled_pose[overridden] = UnpackTransform(overridden_pose); }
            /** @brief Re-evaluate absolute control state on every sample, including reverse seeks and loop boundaries. */
            std::ranges::fill(m_weights, 0.f); std::ranges::fill(m_ik_enabled, static_cast<unsigned char>(1)); bool shown = true;
            for (auto const& track : m_clip->properties) {
                if (track.keys.empty()) { continue; }
                auto next = std::upper_bound(track.keys.begin(), track.keys.end(), current, [](float time, auto const& key) { return time < key.time; });
                auto value = track.keys.front().value;
                if (track.property == AnimationProperty::MorphWeight) {
                    auto const& a = next == track.keys.begin() ? *next : *std::prev(next);
                    auto const& b = next == track.keys.end() ? a : *next;
                    value = a.time == b.time ? a.value : std::lerp(a.value, b.value, std::clamp((current - a.time) / (b.time - a.time), 0.f, 1.f));
                    m_weights[track.target] = value;
                } else if (next != track.keys.begin()) {
                    value = std::prev(next)->value;
                    if (track.property == AnimationProperty::IKEnabled) { m_ik_enabled[track.target] = value != 0; }
                    else { shown = value != 0; }
                }
            }
            for (auto morph : m_clip->morph_order) {
                for (auto const& group : m_clip->morphs[morph].groups) { m_weights[group.morph] += m_weights[morph] * group.weight; }
            }
            if (!std::ranges::all_of(m_weights, [](float value) { return std::isfinite(value); })) { throw std::overflow_error{"Morph weight is not finite"}; }
            ApplyAnimationMorphs(m_sampled_pose, m_clip->morphs, m_weights);
            if (!m_clip->order.empty()) {
                std::ranges::copy(m_sampled_pose, m_base_pose.begin());
                SolveAnimationConstraints(m_sampled_pose, m_clip->rest, m_clip->parents, m_clip->constraints, m_clip->order, m_constraint_globals, m_clip->traversal, m_clip->subtree_begin, m_clip->subtree_end, m_base_pose, m_append_pose, m_ik_enabled, false);
            }
            if (m_physics) { m_physics->Update(m_sampled_pose, m_clip->parents, seconds, reset); }
            if (!m_clip->order.empty()) { SolveAnimationConstraints(m_sampled_pose, m_clip->rest, m_clip->parents, m_clip->constraints, m_clip->order, m_constraint_globals, m_clip->traversal, m_clip->subtree_begin, m_clip->subtree_end, m_base_pose, m_append_pose, m_ik_enabled, true); }
            for (std::size_t joint = 0; joint < m_pose.size(); ++joint) {
                auto const& value = m_sampled_pose[joint];
                auto model = rendering::ModelMatrix(value);
                auto const parent = m_clip->parents.empty() ? -1 : m_clip->parents[joint];
                if (parent >= 0) { model = rendering::Multiply(m_models[static_cast<std::size_t>(parent)], model); }
                m_models[joint] = model;
                auto const skin = m_clip->inverse_bind.empty() ? model : rendering::Multiply(model, m_clip->inverse_bind[joint]);
                if (!std::ranges::all_of(skin, [](float value) { return std::isfinite(value); })) { throw std::overflow_error{"Animation skinning matrix is not finite"}; }
            }
            /** @brief Only the bounded publication interval excludes readers; failed sampling never leaves an odd revision. */
            m_pose_revision.fetch_add(1);
            for (std::size_t joint = 0; joint < m_pose.size(); ++joint) {
                auto const& value = m_sampled_pose[joint];
                m_pose[joint].Store({value.position[0], value.position[1], value.position[2], value.rotation[0], value.rotation[1], value.rotation[2], value.rotation[3], value.scale[0], value.scale[1], value.scale[2]});
                auto const skin = m_clip->inverse_bind.empty() ? m_models[joint] : rendering::Multiply(m_models[joint], m_clip->inverse_bind[joint]);
                m_palette[joint].Store(skin);
            }
            m_time.store(current, std::memory_order_release);
            for (std::size_t morph = 0; morph < m_weights.size(); ++morph) { m_morph_weights[morph].Store({m_weights[morph]}); }
            m_visible.store(shown, std::memory_order_relaxed);
            m_pose_revision.fetch_add(1);
            m_sampled = true;
        }
    };

    AnimationClip::AnimationClip(AnimationClipDescriptor const& descriptor) : m_data{[&]() {
        if (!std::isfinite(descriptor.duration) || descriptor.duration <= 0 || descriptor.tracks.empty() || descriptor.tracks.size() > ozz::animation::Skeleton::kMaxJoints) {
            throw std::invalid_argument{"Animation requires a positive duration and a supported nonempty joint count"};
        }
        ozz::animation::offline::RawAnimation raw;
        if (descriptor.morphs.size() > 4096 || descriptor.properties.size() > descriptor.morphs.size() + descriptor.tracks.size() + 1) { throw std::length_error{"Animation control count exceeds its limit"}; }
        std::vector<bool> property_seen(descriptor.morphs.size() + descriptor.tracks.size() + 1);
        for (auto const& track : descriptor.properties) {
            std::size_t target;
            switch (track.property) {
                case AnimationProperty::MorphWeight:
                    if (track.target >= descriptor.morphs.size()) { throw std::out_of_range{"Morph track target is invalid"}; }
                    target = track.target; break;
                case AnimationProperty::IKEnabled:
                    if (track.target >= descriptor.constraints.size() || descriptor.constraints[track.target].ik_target < 0) { throw std::out_of_range{"IK switch target has no IK chain"}; }
                    target = descriptor.morphs.size() + track.target; break;
                case AnimationProperty::Visible:
                    if (track.target != 0) { throw std::out_of_range{"Visibility track target must be zero"}; }
                    target = property_seen.size() - 1; break;
                default: throw std::invalid_argument{"Unknown animation property"};
            }
            if (property_seen[target]) { throw std::invalid_argument{"Duplicate animation property track"}; }
            property_seen[target] = true; float previous = -1;
            for (auto const& key : track.keys) {
                if (!std::isfinite(key.time) || key.time <= previous || key.time < 0 || key.time > descriptor.duration || !std::isfinite(key.value) ||
                    (track.property != AnimationProperty::MorphWeight && key.value != 0 && key.value != 1)) { throw std::invalid_argument{"Invalid animation property key"}; }
                previous = key.time;
            }
        }
        for (auto const& morph : descriptor.morphs) {
            for (auto const& bone : morph.bones) {
                if (bone.joint >= descriptor.tracks.size()) { throw std::out_of_range{"Bone morph target is invalid"}; }
                world::ValidateVector3(bone.position); world::ValidateRotation(bone.rotation);
            }
            for (auto const& group : morph.groups) { if (group.morph >= descriptor.morphs.size() || !std::isfinite(group.weight)) { throw std::invalid_argument{"Invalid morph group"}; } }
        }
        if (descriptor.rigid_bodies.size() > 8192 || descriptor.rigid_joints.size() > 8192) { throw std::length_error{"Rig physics count exceeds its limit"}; }
        if (!descriptor.rigid_bodies.empty() && (descriptor.rest_pose.size() != descriptor.tracks.size() || descriptor.parents.size() != descriptor.tracks.size())) { throw std::invalid_argument{"Rig physics requires a hierarchy and rest pose"}; }
        world::ValidateVector3(descriptor.gravity);
        for (auto const& body : descriptor.rigid_bodies) {
            if (body.joint < -1 || body.joint >= static_cast<int>(descriptor.tracks.size()) || body.group > 15 || body.mask > 0xffff ||
                body.shape < AnimationRigidShape::Sphere || body.shape > AnimationRigidShape::Capsule || body.motion < AnimationRigidMotion::FollowBone || body.motion > AnimationRigidMotion::RotationOnly ||
                !std::isfinite(body.mass) || body.mass < 0 || !std::isfinite(body.friction) || body.friction < 0 || !std::isfinite(body.restitution) || body.restitution < 0 || body.restitution > 1 ||
                !std::isfinite(body.linear_damping) || body.linear_damping < 0 || body.linear_damping > 1 || !std::isfinite(body.angular_damping) || body.angular_damping < 0 || body.angular_damping > 1) { throw std::invalid_argument{"Invalid rig body"}; }
            world::ValidateVector3(body.bind.position); world::ValidateRotation(body.bind.rotation); world::ValidateVector3(body.size);
            if (body.size[0] <= 0 || (body.shape == AnimationRigidShape::Box && (body.size[1] <= 0 || body.size[2] <= 0)) || (body.shape == AnimationRigidShape::Capsule && body.size[1] < 0)) { throw std::invalid_argument{"Invalid rig collision shape"}; }
        }
        for (auto const& joint : descriptor.rigid_joints) {
            if (joint.first >= descriptor.rigid_bodies.size() || joint.second >= descriptor.rigid_bodies.size() || joint.first == joint.second) { throw std::out_of_range{"Rig joint body is invalid"}; }
            world::ValidateVector3(joint.frame.position); world::ValidateRotation(joint.frame.rotation);
            for (auto const& values : {joint.translation_min, joint.translation_max, joint.rotation_min, joint.rotation_max, joint.linear_spring, joint.angular_spring}) { world::ValidateVector3(values); }
            for (unsigned axis = 0; axis < 3; ++axis) {
                if (joint.linear_spring[axis] < 0 || joint.angular_spring[axis] < 0 || joint.rotation_min[axis] < -3.141593f || joint.rotation_max[axis] > 3.141593f) { throw std::invalid_argument{"Invalid rig spring or angular limit"}; }
            }
        }
        if ((!descriptor.parents.empty() && descriptor.parents.size() != descriptor.tracks.size()) ||
            (!descriptor.inverse_bind_matrices.empty() && descriptor.inverse_bind_matrices.size() != descriptor.tracks.size())) {
            throw std::invalid_argument{"Animation hierarchy and inverse bind counts must match tracks"};
        }
        for (std::size_t joint = 0; joint < descriptor.parents.size(); ++joint) {
            auto const parent = descriptor.parents[joint];
            if (parent < -1 || (parent >= 0 && static_cast<std::size_t>(parent) >= joint)) { throw std::invalid_argument{"Animation parents must precede their children"}; }
        }
        for (auto const& matrix : descriptor.inverse_bind_matrices) {
            if (!std::ranges::all_of(matrix, [](float value) { return std::isfinite(value); }) ||
                matrix[12] != 0 || matrix[13] != 0 || matrix[14] != 0 || matrix[15] != 1) { throw std::invalid_argument{"Inverse bind matrices must be finite affine matrices"}; }
        }
        if (!descriptor.constraints.empty()) {
            if (descriptor.constraints.size() != descriptor.tracks.size() || descriptor.rest_pose.size() != descriptor.tracks.size() || descriptor.parents.size() != descriptor.tracks.size()) {
                throw std::invalid_argument{"Joint constraints require matching hierarchy and rest pose"};
            }
            for (std::size_t joint = 0; joint < descriptor.constraints.size(); ++joint) {
                auto const& c = descriptor.constraints[joint];
                auto ValidIndex = [&](std::int32_t index) { return index >= -1 && (index < 0 || static_cast<std::size_t>(index) < descriptor.tracks.size()); };
                if (!ValidIndex(c.append_parent) || c.append_parent == static_cast<int>(joint) || !ValidIndex(c.ik_target) || !std::isfinite(c.append_ratio) || c.iterations > 256 ||
                    !std::isfinite(c.angle_limit) || c.angle_limit < 0 || c.links.size() > 256) { throw std::invalid_argument{"Invalid joint constraint"}; }
                world::ValidateVector3(c.fixed_axis);
                world::ValidateVector3(descriptor.rest_pose[joint].position); world::ValidateRotation(descriptor.rest_pose[joint].rotation);
                for (auto const& link : c.links) {
                    if (link.joint >= descriptor.tracks.size()) { throw std::out_of_range{"IK link is outside the skeleton"}; }
                    world::ValidateVector3(link.minimum); world::ValidateVector3(link.maximum);
                    for (std::size_t axis = 0; axis < 3; ++axis) { if (link.minimum[axis] > link.maximum[axis]) { throw std::invalid_argument{"Reversed IK angle limits"}; } }
                }
            }
        }
        raw.duration = descriptor.duration;
        raw.tracks.resize(descriptor.tracks.size());
        for (std::size_t index = 0; index < descriptor.tracks.size(); ++index) {
            auto& track = raw.tracks[index];
            auto const keys = descriptor.tracks[index].keys;
            track.translations.reserve(keys.size()); track.rotations.reserve(keys.size()); track.scales.reserve(keys.size());
            float previous = -1;
            for (auto const& key : keys) {
                if (!std::isfinite(key.time) || key.time <= previous || key.time < 0 || key.time > descriptor.duration) { throw std::invalid_argument{"Animation key times must increase within the clip duration"}; }
                world::ValidateVector3(key.transform.position);
                world::ValidateRotation(key.transform.rotation);
                world::ValidateVector3(key.transform.scale);
                auto const& value = key.transform;
                track.translations.push_back({key.time, {value.position[0], value.position[1], value.position[2]}});
                track.rotations.push_back({key.time, {value.rotation[0], value.rotation[1], value.rotation[2], value.rotation[3]}});
                track.scales.push_back({key.time, {value.scale[0], value.scale[1], value.scale[2]}});
                previous = key.time;
            }
        }
        ozz::animation::offline::AnimationBuilder Build;
        auto animation = Build(raw);
        if (!animation) { throw std::runtime_error{"ozz could not build the animation clip"}; }
        /** @brief Encoded tracks are immutable and shared by independently owned players. */
        return std::make_shared<AnimationClipData>(::CreateAnimationClipData<AnimationClipData>(std::move(animation), descriptor));
    }()} {}
    float AnimationClip::GetDuration() const noexcept { return m_data->animation->duration(); }
    std::size_t AnimationClip::MemoryUsage() const noexcept {
        auto const& data = *m_data;
        std::size_t bytes = sizeof(AnimationClipData) + data.animation->size();
        auto Count = [&](auto const& values) { bytes += values.capacity() * sizeof(typename std::remove_reference_t<decltype(values)>::value_type); };
        Count(data.parents); Count(data.inverse_bind); Count(data.rest); Count(data.constraints);
        Count(data.order); Count(data.traversal); Count(data.subtree_begin); Count(data.subtree_end);
        Count(data.properties); Count(data.morphs); Count(data.morph_order); Count(data.rigid_bodies); Count(data.rigid_joints);
        for (auto const& constraint : data.constraints) { Count(constraint.links); }
        for (auto const& property : data.properties) { Count(property.keys); }
        for (auto const& morph : data.morphs) { bytes += morph.name.capacity(); Count(morph.bones); Count(morph.groups); }
        return bytes;
    }
    std::size_t AnimationClip::GetJointCount() const noexcept { return static_cast<std::size_t>(m_data->animation->num_tracks()); }

    AnimationPlayer::AnimationPlayer(AnimationPlayer&&) noexcept = default;
    AnimationPlayer::AnimationPlayer(std::shared_ptr<AnimationPlayerData> const& data) noexcept : m_data{data} {}
    AnimationPlayer& AnimationPlayer::operator=(AnimationPlayer&&) noexcept = default;
    AnimationPlayer::~AnimationPlayer() = default;
    bool AnimationPlayer::IsValid() const noexcept { return m_data && m_data->m_active.load(std::memory_order_acquire); }
    AnimationPlayer::operator bool() const noexcept { return IsValid(); }
    void AnimationPlayer::Play() {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        m_data->m_playing.store(true, std::memory_order_release);
    }
    void AnimationPlayer::Pause() {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        m_data->m_playing.store(false, std::memory_order_release);
    }
    void AnimationPlayer::SetSpeed(float speed) {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        if (!std::isfinite(speed)) { throw std::invalid_argument{"Animation speed must be finite"}; }
        m_data->m_speed.store(speed, std::memory_order_release);
    }
    void AnimationPlayer::Seek(float seconds) {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        if (!std::isfinite(seconds) || seconds < 0 || seconds > m_data->m_clip->animation->duration()) { throw std::out_of_range{"Animation seek time is outside the clip"}; }
        m_data->m_desired_time.store(seconds, std::memory_order_relaxed);
        m_data->m_seek_revision.fetch_add(1, std::memory_order_release);
    }
    float AnimationPlayer::GetTime() const {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        return m_data->m_time.load(std::memory_order_acquire);
    }
    void AnimationPlayer::SetPoseOverride(std::uint32_t joint, Transform const& transform) {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        if (joint >= m_data->m_pose.size()) { throw std::out_of_range{"Pose override joint is outside the clip"}; }
        world::ValidateVector3(transform.position); world::ValidateRotation(transform.rotation); world::ValidateVector3(transform.scale);
        for (auto value : transform.scale) { if (value == 0) { throw std::invalid_argument{"Pose override scale must be nonzero"}; } }
        m_data->m_override_revision.fetch_add(1, std::memory_order_acq_rel);
        m_data->m_override_pose.Store(PackTransform(transform)); m_data->m_override_joint.store(joint, std::memory_order_relaxed);
        m_data->m_override_revision.fetch_add(1, std::memory_order_release);
    }
    void AnimationPlayer::ClearPoseOverride() {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        m_data->m_override_revision.fetch_add(1, std::memory_order_acq_rel);
        m_data->m_override_joint.store(std::numeric_limits<std::uint32_t>::max(), std::memory_order_relaxed);
        m_data->m_override_revision.fetch_add(1, std::memory_order_release);
    }
    std::vector<Transform> AnimationPlayer::GetPose() const {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        std::vector<Transform> result(m_data->m_pose.size());
        for (;;) {
            if (!m_data->m_active.load(std::memory_order_acquire)) { throw std::logic_error{"Animation player stopped while reading its pose"}; }
            auto const revision = m_data->m_pose_revision.load();
            if ((revision & 1) != 0) { continue; }
            for (std::size_t joint = 0; joint < result.size(); ++joint) { result[joint] = UnpackTransform(m_data->m_pose[joint].Read()); }
            if (revision == m_data->m_pose_revision.load()) { return result; }
        }
    }
    float AnimationPlayer::GetMorphWeight(std::uint32_t morph) const {
        if (!IsValid()) { throw std::logic_error{"Animation player is inactive"}; }
        return m_data->m_morph_weights.at(morph).Read()[0];
    }
    /** @brief Immutable weights retain only the existing playback state, with no public-object address borrowing. */
    struct AnimationBinding::Data {
        std::shared_ptr<AnimationPlayerData> player;
        std::shared_ptr<GeometrySkinning const> skin;
        std::vector<std::array<std::uint32_t, 2>> ranges;
        std::uint64_t id = [] {
            static std::atomic_uint64_t s_next{1};
            auto value = s_next.load(std::memory_order_relaxed);
            for (;;) {
                if (value == std::numeric_limits<std::uint64_t>::max()) { throw std::overflow_error{"Animation binding IDs exhausted"}; }
                if (s_next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed)) { return value; }
            }
        }();
        std::uint32_t transform_track = std::numeric_limits<std::uint32_t>::max();
    };
    AnimationBinding::AnimationBinding() noexcept = default;
    AnimationBinding::AnimationBinding(AnimationPlayer const& player, std::shared_ptr<GeometrySkinning const> const& skinning) : m_data{[&]() {
        if (!skinning) { throw std::invalid_argument{"Skinning resource is empty"}; }
        auto const& influences = skinning->influences;
        auto const& morphs = skinning->morph_vertices;
        if (!player.IsValid() || influences.empty()) { throw std::invalid_argument{"Skinning requires active playback and vertex influences"}; }
        auto const joints = player.m_data->m_pose.size();
        if (skinning->joints.size() != joints) { throw std::invalid_argument{"Skinning hierarchy must match playback track count"}; }
        for (auto const& influence : influences) {
            double sum = 0;
            for (std::size_t lane = 0; lane < 4; ++lane) {
                if (influence.joints[lane] >= joints || !std::isfinite(influence.weights[lane]) || influence.weights[lane] < 0) { throw std::invalid_argument{"Invalid skinning joint or weight"}; }
                sum += influence.weights[lane];
            }
            if (std::abs(sum - 1) > 0.001) { throw std::invalid_argument{"Skinning weights must sum to one"}; }
        }
        if (morphs.size() > std::numeric_limits<std::uint32_t>::max()) { throw std::length_error{"Morph offsets exceed GPU address range"}; }
        std::uint32_t previous_vertex = 0;
        for (auto const& delta : morphs) {
            if (delta.vertex < previous_vertex) { throw std::invalid_argument{"Skinning morph vertices must be ordered by vertex"}; }
            previous_vertex = delta.vertex;
            if (delta.vertex >= influences.size() || delta.morph >= player.m_data->m_weights.size()) { throw std::out_of_range{"Mesh morph reference is invalid"}; }
            world::ValidateVector3(delta.position);
            if (!std::isfinite(delta.uv[0]) || !std::isfinite(delta.uv[1])) { throw std::invalid_argument{"Morph UV is not finite"}; }
        }
        auto data = std::make_shared<Data>(Data{
            .player = player.m_data,
            .skin = skinning,
            .ranges = std::vector<std::array<std::uint32_t, 2>>(morphs.empty() ? 0 : influences.size())
        });
        for (std::uint32_t index = 0; index < morphs.size(); ++index) {
            auto& range = data->ranges[morphs[index].vertex];
            if (range[1] == 0) { range[0] = index; }
            ++range[1];
        }
        return data;
    }()} {}
    AnimationBinding::operator bool() const noexcept { return bool(m_data); }
    AnimationBinding::AnimationBinding(AnimationPlayer const& player, std::uint32_t transform_track) :
        m_data{[&]() -> std::shared_ptr<Data const> {
            if (!player.IsValid() || transform_track >= player.m_data->m_pose.size()) { throw std::out_of_range{"Transform animation requires an active player and valid track"}; }
            return std::make_shared<Data>(Data{
                .player = player.m_data,
                .transform_track = transform_track
            });
        }()} {}
    bool AnimationBinding::IsTransform() const noexcept { return m_data && m_data->transform_track != std::numeric_limits<std::uint32_t>::max(); }
    std::shared_ptr<GeometrySkinning const> AnimationBinding::GetSkinning() const { return m_data ? m_data->skin : nullptr; }
    AnimationPlayer AnimationBinding::GetPlayer() const {
        if (!m_data) { throw std::logic_error{"Animation binding is empty"}; }
        return AnimationPlayer{m_data->player};
    }
    Transform AnimationBinding::ReadTransform() const {
        if (!IsTransform() || !m_data->player->m_active.load(std::memory_order_acquire)) { throw std::logic_error{"Transform animation is empty or inactive"}; }
        auto const& player = *m_data->player;
        for (;;) {
            if (!player.m_active.load(std::memory_order_acquire)) { throw std::logic_error{"Animation stopped while reading its transform"}; }
            auto revision = player.m_pose_revision.load();
            if ((revision & 1) != 0) { continue; }
            auto result = UnpackTransform(player.m_pose[m_data->transform_track].Read());
            if (revision == player.m_pose_revision.load()) { return result; }
        }
    }
    std::uint64_t AnimationBinding::GetID() const noexcept { return m_data ? m_data->id : 0; }
    std::uint64_t AnimationBinding::GetPlaybackID() const noexcept { return m_data ? m_data->player->m_id : 0; }
    std::span<SkinningInfluence const> AnimationBinding::GetInfluences() const {
        if (!m_data) { throw std::logic_error{"Animation binding is empty"}; }
        return m_data->skin ? std::span<SkinningInfluence const>{m_data->skin->influences} : std::span<SkinningInfluence const>{};
    }
    std::span<AnimationMorphVertex const> AnimationBinding::GetMorphVertices() const {
        if (!m_data) { throw std::logic_error{"Animation binding is empty"}; }
        return m_data->skin ? std::span<AnimationMorphVertex const>{m_data->skin->morph_vertices} : std::span<AnimationMorphVertex const>{};
    }
    std::span<std::array<std::uint32_t, 2> const> AnimationBinding::GetMorphRanges() const {
        if (!m_data) { throw std::logic_error{"Animation binding is empty"}; }
        return m_data->ranges;
    }
    AnimationSample AnimationBinding::Read() const {
        if (!m_data || !m_data->player->m_active.load(std::memory_order_acquire)) { throw std::logic_error{"Animation binding is inactive"}; }
        auto const& player = *m_data->player;
        AnimationSample result{std::vector<Matrix4>(player.m_palette.size()), std::vector<float>(player.m_weights.size())};
        for (;;) {
            if (!player.m_active.load(std::memory_order_acquire)) { throw std::logic_error{"Animation playback stopped while reading its palette"}; }
            auto const revision = player.m_pose_revision.load();
            if ((revision & 1) != 0) { continue; }
            for (std::size_t joint = 0; joint < result.matrices.size(); ++joint) { result.matrices[joint] = player.m_palette[joint].Read(); }
            for (std::size_t morph = 0; morph < result.weights.size(); ++morph) { result.weights[morph] = player.m_morph_weights[morph].Read()[0]; }
            result.visible = player.m_visible.load(std::memory_order_relaxed);
            if (revision == player.m_pose_revision.load()) { return result; }
        }
    }
    bool AnimationArchive::WriteBindingReference(world::ArchiveWriter& writer, AnimationBinding const& binding) {
        writer.Boolean(bool(binding));
        if (!binding) { return false; }
        auto found = std::find_if(m_bindings.begin(), m_bindings.end(), [&](auto const& value) { return value.GetID() == binding.GetID(); });
        writer.Integer(found - m_bindings.begin());
        if (found != m_bindings.end()) { return false; }
        m_bindings.push_back(binding); return true;
    }
    std::optional<AnimationBinding> AnimationArchive::ReadBindingReference(world::ArchiveReader& reader) const {
        if (!reader.Boolean()) { return AnimationBinding{}; }
        auto index = reader.Integer();
        if (index < m_bindings.size()) { return m_bindings[index]; }
        if (index != m_bindings.size()) { throw std::invalid_argument{"Invalid animation binding reference"}; }
        return std::nullopt;
    }
    void AnimationArchive::RememberBinding(AnimationBinding const& binding) {
        if (!binding) { throw std::invalid_argument{"Cannot remember an empty animation binding payload"}; }
        m_bindings.push_back(binding);
    }
    void AnimationArchive::WriteClip(world::ArchiveWriter& writer, std::shared_ptr<AnimationClipData const> const& clip) {
        auto found = std::find(m_clips.begin(), m_clips.end(), clip);
        writer.Integer(found - m_clips.begin());
        if (found != m_clips.end()) { return; }
        m_clips.push_back(clip); clip->Serialize(writer);
    }
    std::shared_ptr<AnimationClipData const> AnimationArchive::ReadClip(world::ArchiveReader& reader) {
        auto index = reader.Integer();
        if (index > m_clips.size()) { throw std::invalid_argument{"Invalid animation clip reference"}; }
        if (index == m_clips.size()) { m_clips.push_back(AnimationClipData::Deserialize(reader)); }
        return m_clips[index];
    }
    void AnimationArchive::WritePlayback(world::ArchiveWriter& writer, std::shared_ptr<AnimationPlayerData> const& player) {
        auto found = std::find(m_players.begin(), m_players.end(), player);
        writer.Integer(found - m_players.begin());
        if (found != m_players.end()) { return; }
        m_players.push_back(player); player->Serialize(writer, *this);
    }
    std::shared_ptr<AnimationPlayerData> AnimationArchive::ReadPlayback(world::ArchiveReader& reader) {
        auto index = reader.Integer();
        if (index > m_players.size()) { throw std::invalid_argument{"Invalid animation player reference"}; }
        if (index == m_players.size()) {
            auto restored = AnimationPlayerData::Deserialize(reader, *this, *m_updates);
            m_players.push_back(std::move(restored.player)); m_playing.push_back(restored.playing);
        }
        return m_players[index];
    }
    void AnimationBinding::Serialize(world::ArchiveWriter& writer, AnimationArchive& archive) const {
        if (m_data && !m_data->player->m_active.load(std::memory_order_acquire)) { throw std::logic_error{"Cannot archive inactive animation playback"}; }
        if (!archive.WriteBindingReference(writer, *this)) { return; }
        archive.WritePlayback(writer, m_data->player);
        writer.Integer(m_data->transform_track, 4);
        auto influences = GetInfluences(); auto morphs = GetMorphVertices();
        writer.Integer(influences.size());
        for (auto const& influence : influences) { for (auto joint : influence.joints) { writer.Integer(joint, 4); } writer.Floats(influence.weights); }
        writer.Integer(morphs.size());
        for (auto const& morph : morphs) { writer.Integer(morph.morph, 4); writer.Integer(morph.vertex, 4); writer.Floats(morph.position); writer.Floats(morph.uv); }
        auto skin = GetSkinning(); writer.Integer(skin ? skin->joints.size() : 0);
        if (skin) { for (auto const& joint : skin->joints) { writer.String(joint.name); } }
    }
    AnimationBinding AnimationBinding::Deserialize(world::ArchiveReader& reader, AnimationArchive& archive) {
        if (auto existing = archive.ReadBindingReference(reader)) { return *existing; }
        auto restored = archive.ReadPlayback(reader);
        /** @brief The retained view validates binding payloads without creating or admitting a second clock. */
        AnimationPlayer player{restored};
        auto track = static_cast<std::uint32_t>(reader.Integer(4));
        std::vector<SkinningInfluence> influences(reader.Count(32));
        for (auto& influence : influences) { for (auto& joint : influence.joints) { joint = static_cast<std::uint32_t>(reader.Integer(4)); } influence.weights = reader.Floats<4>(); }
        std::vector<AnimationMorphVertex> morphs(reader.Count(28));
        for (auto& morph : morphs) { morph.morph = static_cast<std::uint32_t>(reader.Integer(4)); morph.vertex = static_cast<std::uint32_t>(reader.Integer(4)); morph.position = reader.Floats<3>(); morph.uv = reader.Floats<2>(); }
        auto joint_count = reader.Count(8);
        AnimationBinding result;
        if (track != std::numeric_limits<std::uint32_t>::max()) {
            if (!influences.empty() || !morphs.empty() || joint_count != 0) { throw std::invalid_argument{"Transform binding contains skin data"}; }
            result = AnimationBinding{player, track};
        } else {
            auto const& clip = *restored->m_clip;
            if (joint_count != static_cast<std::size_t>(clip.animation->num_tracks())) { throw std::invalid_argument{"Archived skin hierarchy differs from playback"}; }
            auto skin = std::make_shared<GeometrySkinning>(); skin->joints.resize(joint_count);
            for (std::size_t i = 0; i < joint_count; ++i) {
                auto& joint = skin->joints[i]; joint.name = reader.String();
                joint.parent = clip.parents.empty() ? -1 : clip.parents[i]; joint.rest = clip.rest.empty() ? Transform{} : clip.rest[i];
                joint.inverse_bind = clip.inverse_bind.empty() ? Matrix4{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1} : clip.inverse_bind[i];
                if (!clip.constraints.empty()) { joint.constraint = clip.constraints[i]; }
            }
            skin->influences = std::move(influences); skin->morph_vertices = std::move(morphs);
            skin->morphs = clip.morphs; skin->rigid_bodies = clip.rigid_bodies; skin->rigid_joints = clip.rigid_joints;
            result = AnimationBinding{player, skin};
        }
        archive.RememberBinding(result); return result;
    }
    void AnimationArchive::Start() {
        if (m_players.size() != m_playing.size()) { throw std::logic_error{"Only restored animation playback can be started"}; }
        /** @brief Admission precedes all saved playing states, so failure cannot start only part of a World. */
        for (auto const& player : m_players) { m_updates->Register(Subsystem::Animation, player); }
        for (std::size_t i = 0; i < m_players.size(); ++i) { m_players[i]->m_playing.store(m_playing[i], std::memory_order_release); }
    }
} // namespace fyuu_engine
