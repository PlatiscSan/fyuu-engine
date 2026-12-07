module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>

#include <vector>

#include <string>

#include <cstdint>

#include <array>

#include <span>
#endif
export module fyuu_engine:animation;
export import :world_types;
import :runtime;
export import :animation_types;
#if defined(__cpp_lib_modules)
import std;
#endif
namespace fyuu_engine {
	struct AnimationClipData;
	class AnimationPlayerData;
	class AnimationArchive;
	namespace world {
		class ArchiveReader;
		class ArchiveWriter;
	}
}
export namespace fyuu_engine {
	/** @brief One joint-local TRS key, with time expressed in seconds. */
	struct AnimationKeyframe {
		float time = 0;
		Transform transform;
	};
	/** @brief Borrows strictly ordered keys only while constructing a clip. Empty tracks sample the identity transform. */
	struct AnimationTrack {
		std::span<AnimationKeyframe const> keys;
	};
	/** @brief One CCD link with optional joint-local XYZ Euler limits in radians. */
	struct AnimationIKLink {
		std::uint32_t joint = 0;
		bool limited = false;
		Vector3 minimum{}, maximum{};
	};
	/** @brief Imported joint deformation applied after key sampling, in explicit deformation order. */
	struct AnimationJointConstraint {
		std::int32_t order = 0;
		std::int32_t append_parent = -1;
		float append_ratio = 0;
		bool append_rotation = false, append_translation = false, append_local = false,
		     after_physics = false;
		Vector3 fixed_axis{};
		std::int32_t ik_target = -1;
		std::uint32_t iterations = 0;
		float angle_limit = 0;
		std::vector<AnimationIKLink> links;
	};
	/** @brief Scalar weights interpolate linearly; IK and visibility switches use the last preceding key. */
	enum class AnimationProperty { MorphWeight, IKEnabled, Visible };
	struct AnimationScalarKey {
		float time = 0, value = 0;
	};
	struct AnimationPropertyTrack {
		AnimationProperty property = AnimationProperty::MorphWeight;
		std::uint32_t target = 0;
		std::span<AnimationScalarKey const> keys;
	};
	struct AnimationMorphBone {
		std::uint32_t joint = 0;
		Vector3 position{};
		Quaternion rotation{0, 0, 0, 1};
	};
	struct AnimationMorphGroup {
		std::uint32_t morph = 0;
		float weight = 0;
	};
	/** @brief Named skeletal/group morph; sparse vertex offsets belong to each mesh binding. */
	enum class AnimationMorphType { Group, Vertex, Bone, UV, Material, Unsupported };
	struct AnimationMorph {
		std::string name;
		AnimationMorphType type = AnimationMorphType::Group;
		std::vector<AnimationMorphBone> bones;
		std::vector<AnimationMorphGroup> groups;
	};
	/** @brief Sparse model-space position and primary UV offset applied on GPU before skinning. */
	struct AnimationMorphVertex {
		std::uint32_t morph = 0, vertex = 0;
		Vector3 position{};
		std::array<float, 2> uv{};
	};
	enum class AnimationRigidShape { Sphere, Box, Capsule };
	enum class AnimationRigidMotion { FollowBone, Dynamic, RotationOnly };
	/** @brief A rig-local rigid body; bind is its model-space rest frame and size contains sphere radius, box half extents or capsule radius/height. */
	struct AnimationRigidBody {
		std::int32_t joint = -1;
		std::uint32_t group = 0, mask = 0xffff;
		AnimationRigidShape shape = AnimationRigidShape::Sphere;
		AnimationRigidMotion motion = AnimationRigidMotion::FollowBone;
		Vector3 size{1, 1, 1};
		Transform bind;
		float mass = 1, linear_damping = 0, angular_damping = 0, restitution = 0, friction = .5f;
	};
	/** @brief Model-space spring joint frame; linear and angular limits use the frame's local XYZ axes. */
	struct AnimationRigidJoint {
		std::uint32_t first = 0, second = 0;
		Transform frame;
		Vector3 translation_min{}, translation_max{}, rotation_min{}, rotation_max{},
		    linear_spring{}, angular_spring{};
	};
	struct AnimationClipDescriptor {
		float duration = 1; ///< Positive duration in seconds.
		std::span<AnimationTrack const>
		    tracks; ///< Stable joint order shared by every pose sampled from this clip.
		std::span<std::int32_t const>
		    parents; ///< Earlier joint index or -1; empty means independent roots.
		std::span<Matrix4 const>
		    inverse_bind_matrices; ///< Model-to-joint matrices; empty selects identity.
		std::span<Transform const>
		    rest_pose; ///< Bind-local transforms required by deformation constraints.
		std::span<AnimationJointConstraint const>
		    constraints; ///< Empty disables append transforms and IK.
		std::span<AnimationPropertyTrack const> properties;
		std::span<AnimationMorph const> morphs;
		std::span<AnimationRigidBody const> rigid_bodies;
		std::span<AnimationRigidJoint const> rigid_joints;
		Vector3 gravity{0, -98, 0}; ///< MMD model units; callers using meters can choose -9.81.
	};
	class AnimationPlayer;
	class AnimationBinding;
	/** @brief Owns immutable ozz-compressed joint tracks; multiple players share the encoded data.
     * @note Importing a clip does not require the Animation subsystem; creating playback does.
     */
	class AnimationClip {
		std::shared_ptr<AnimationClipData const> m_data;
		/** @brief Allows only Runtime's playback factory to retain the immutable encoded clip.
		 * @note The factory validates subsystem admission before sharing data; public duration and joint queries cannot establish this ownership.
		 */
		friend AnimationPlayer Runtime::CreateAnimationPlayer(
		    AnimationClip const& clip, AnimationPlaybackOptions const& options
		);

	public:
		explicit AnimationClip(AnimationClipDescriptor const& descriptor);
		float GetDuration() const noexcept;
		std::size_t GetJointCount() const noexcept;
		/** @brief Reports compressed track and owned deformation-array allocation sizes. */
		std::size_t MemoryUsage() const noexcept;
	};
	/** @brief Four zero-based joint influences per source vertex, before topology expansion. Weights must be nonnegative and sum to one. */
	struct SkinningInfluence {
		std::array<std::uint32_t, 4> joints{};
		std::array<float, 4> weights{1, 0, 0, 0};
	};
	/** @brief Named bind-local joint metadata retained by the immutable skin resource. */
	struct GeometryJoint {
		std::string name;
		std::int32_t parent = -1;
		Transform rest;
		Matrix4 inverse_bind;
		AnimationJointConstraint constraint;
	};
	/** @brief Shared immutable rig and expanded mesh weights, usable independently of playback lifetimes. */
	struct GeometrySkinning {
		std::vector<GeometryJoint> joints;
		std::vector<SkinningInfluence> influences;
		std::vector<AnimationMorph> morphs;
		std::vector<AnimationMorphVertex> morph_vertices; ///< Sparse deltas ordered by ascending vertex index.
		std::vector<AnimationRigidBody> rigid_bodies;
		std::vector<AnimationRigidJoint> rigid_joints;
	};
	/** @brief One coherent renderer input; matrices, resolved weights and visibility belong to the same sample. */
	struct AnimationSample {
		std::vector<Matrix4> matrices;
		std::vector<float> weights;
		bool visible = true;
	};
	/** @brief Shares playback and owns immutable skin weights; binding retains playback independently of the player handle. */
	class AnimationBinding {
		struct Data;
		std::shared_ptr<Data const> m_data;

	public:
		AnimationBinding() noexcept;
		AnimationBinding(
		    AnimationPlayer const& player,
		    std::shared_ptr<GeometrySkinning const> const& skinning
		);
		/** @brief Shares immutable editable rig metadata without retaining the player or copying vertex weights. */
		std::shared_ptr<GeometrySkinning const> GetSkinning() const;
		/** @brief Retains one joint-local track as an absolute placement transform without skin weights. */
		AnimationBinding(AnimationPlayer const& player, std::uint32_t transform_track);
		/** @brief Reports whether this binding targets placement transforms instead of mesh vertices. */
		bool IsTransform() const noexcept;
		/** @brief Reads the background sample of a transform binding without allocating a pose vector. */
		Transform ReadTransform() const;
		/** @brief Returns a shared control owner of this binding's existing playback, without creating another clock. */
		AnimationPlayer GetPlayer() const;
		explicit operator bool() const noexcept;
		std::uint64_t GetID() const noexcept;
		/** @brief Identifies shared playback so one render submission samples all meshes at the same time. */
		std::uint64_t GetPlaybackID() const noexcept;
		std::span<SkinningInfluence const> GetInfluences() const;
		std::span<AnimationMorphVertex const> GetMorphVertices() const;
		std::span<std::array<std::uint32_t, 2> const> GetMorphRanges() const;
		/** @brief Copies coherent matrices, morph weights and visibility prepared by the background update thread. */
		AnimationSample Read() const;
		/** @brief Archives this binding and preserves shared playback and clip identities within one World archive. */
		void Serialize(world::ArchiveWriter& writer, AnimationArchive& archive) const;
		/** @brief Restores validated binding data while playback remains paused until the archive admits all owners. */
		static AnimationBinding Deserialize(world::ArchiveReader& reader, AnimationArchive& archive);
	};
	/** @brief Samples a clip automatically on the Runtime update thread; no host Tick call is required.
     * @note Same-player mutations must be serialized. Pose reads may overlap sampling; returned poses own their data.
     * Stop accesses before moving or destroying this object. Runtime shutdown invalidates remaining players.
     */
	class AnimationPlayer {
		std::shared_ptr<AnimationPlayerData> m_data;
		bool IsValid() const noexcept;
		/** @brief Allows only Runtime's playback factory to publish an admitted sampling owner.
		 * @note Ordinary playback controls cannot create or register the stable worker storage required by the factory.
		 */
		friend AnimationPlayer Runtime::CreateAnimationPlayer(
		    AnimationClip const& clip, AnimationPlaybackOptions const& options
		);
		/** @brief Retains playback only after the mesh constructor validates matching joints and normalized weights.
		 * @note Pose snapshots do not retain the sampling owner needed by a binding that outlives this handle.
		 */
		friend AnimationBinding::AnimationBinding(
		    AnimationPlayer const& player, std::shared_ptr<GeometrySkinning const> const& skinning
		);
		/** @brief Retains playback only after the placement constructor validates an active owner and track index.
		 * @note A sampled transform cannot preserve the ongoing playback lifetime required by the binding.
		 */
		friend AnimationBinding::AnimationBinding(AnimationPlayer const& player, std::uint32_t transform_track);
		/** @brief Creates a second control handle for a binding's existing clock without admitting another sampler.
		 * @note The private constructor is required because Runtime's public factory always creates a new playback owner.
		 */
		friend AnimationPlayer AnimationBinding::GetPlayer() const;
		/** @brief Allows validated archived bindings to retain a restored, still-paused playback owner.
		 * @note Runtime's public factory admits playback immediately and cannot preserve archive identity and deferred startup.
		 */
		friend AnimationBinding AnimationBinding::Deserialize(world::ArchiveReader& reader, AnimationArchive& archive);
		explicit AnimationPlayer(std::shared_ptr<AnimationPlayerData> const& data) noexcept;

	public:
		AnimationPlayer(AnimationPlayer const&) = delete;
		AnimationPlayer& operator=(AnimationPlayer const&) = delete;
		AnimationPlayer(AnimationPlayer&&) noexcept;
		AnimationPlayer& operator=(AnimationPlayer&&) noexcept;
		~AnimationPlayer();
		explicit operator bool() const noexcept;
		void Play();
		void Pause();
		void SetSpeed(float speed);
		/** @brief Requests a time in [0, duration]; the update thread applies it before its next sample. */
		void Seek(float seconds);
		float GetTime() const;
		/** @brief Returns one coherent joint-local pose in clip track order. */
		std::vector<Transform> GetPose() const;
		/** @brief Overrides one joint-local transform before morphs, constraints and physics, without rebuilding the clip.
		 * @note Serialize override writes with ClearPoseOverride. Temporary overrides are not stored in World archives.
		 */
		void SetPoseOverride(std::uint32_t joint, Transform const& transform);
		/** @brief Removes the temporary local pose override; the next update restores normal sampling. */
		void ClearPoseOverride();
		/** @brief Reads a resolved group-expanded morph weight from the latest coherent sample. */
		float GetMorphWeight(std::uint32_t morph) const;
	};
} // namespace fyuu_engine
