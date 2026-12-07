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
	/**
	 * \~english
	 * @brief One joint-local TRS key, with time expressed in seconds.
	 * \~chinese
	 * @brief 一个关节局部平移、旋转和缩放关键帧，时间以秒为单位。
	 * \~
	 */
	struct AnimationKeyframe {
		float time = 0;
		Transform transform;
	};
	/**
	 * \~english
	 * @brief Borrows strictly ordered keys only while constructing a clip. Empty tracks sample the identity transform.
	 * \~chinese
	 * @brief 仅在构建片段时借用严格有序的关键帧。空轨道采样为恒等变换。
	 * \~
	 */
	struct AnimationTrack {
		std::span<AnimationKeyframe const> keys;
	};
	/**
	 * \~english
	 * @brief One CCD link with optional joint-local XYZ Euler limits in radians.
	 * \~chinese
	 * @brief 一条 CCD 链节，可选关节局部 XYZ 欧拉角限制，单位为弧度。
	 * \~
	 */
	struct AnimationIKLink {
		std::uint32_t joint = 0;
		bool limited = false;
		Vector3 minimum{}, maximum{};
	};
	/**
	 * \~english
	 * @brief Imported joint deformation applied after key sampling, in explicit deformation order.
	 * \~chinese
	 * @brief 按显式变形顺序，在关键帧采样后应用导入的关节变形。
	 * \~
	 */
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
	/**
	 * \~english
	 * @brief Scalar weights interpolate linearly; IK and visibility switches use the last preceding key.
	 * \~chinese
	 * @brief 标量权重线性插值。IK 和可见性开关采用当前时间最近的前一关键帧。
	 * \~
	 */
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
	/**
	 * \~english
	 * @brief Named skeletal/group morph; sparse vertex offsets belong to each mesh binding.
	 * \~chinese
	 * @brief 命名的骨骼或组合变形。稀疏顶点偏移由各网格绑定持有。
	 * \~
	 */
	enum class AnimationMorphType { Group, Vertex, Bone, UV, Material, Unsupported };
	struct AnimationMorph {
		std::string name;
		AnimationMorphType type = AnimationMorphType::Group;
		std::vector<AnimationMorphBone> bones;
		std::vector<AnimationMorphGroup> groups;
	};
	/**
	 * \~english
	 * @brief Sparse model-space position and primary UV offset applied on GPU before skinning.
	 * \~chinese
	 * @brief 蒙皮前在 GPU 上应用的稀疏模型空间位置和主 UV 偏移。
	 * \~
	 */
	struct AnimationMorphVertex {
		std::uint32_t morph = 0, vertex = 0;
		Vector3 position{};
		std::array<float, 2> uv{};
	};
	enum class AnimationRigidShape { Sphere, Box, Capsule };
	enum class AnimationRigidMotion { FollowBone, Dynamic, RotationOnly };
	/**
	 * \~english
	 * @brief A rig-local rigid body; bind is its model-space rest frame and size contains sphere radius, box half extents or capsule radius/height.
	 * \~chinese
	 * @brief 骨架局部刚体。bind 是模型空间中的静止坐标系，size 保存球体半径、盒体各轴半长，或胶囊半径和高度。
	 * \~
	 */
	struct AnimationRigidBody {
		std::int32_t joint = -1;
		std::uint32_t group = 0, mask = 0xffff;
		AnimationRigidShape shape = AnimationRigidShape::Sphere;
		AnimationRigidMotion motion = AnimationRigidMotion::FollowBone;
		Vector3 size{1, 1, 1};
		Transform bind;
		float mass = 1, linear_damping = 0, angular_damping = 0, restitution = 0, friction = .5f;
	};
	/**
	 * \~english
	 * @brief Model-space spring joint frame; linear and angular limits use the frame's local XYZ axes.
	 * \~chinese
	 * @brief 模型空间弹簧关节坐标系。线性与角度限制沿其局部 XYZ 轴定义。
	 * \~
	 */
	struct AnimationRigidJoint {
		std::uint32_t first = 0, second = 0;
		Transform frame;
		Vector3 translation_min{}, translation_max{}, rotation_min{}, rotation_max{},
		    linear_spring{}, angular_spring{};
	};
	struct AnimationClipDescriptor {
		float duration = 1; /**<
		 * \~english
		 * Positive duration in seconds.
		 * \~chinese
		 * 正的时长，单位为秒。
		 * \~
		 */
		std::span<AnimationTrack const>
		    tracks; /**<
		     * \~english
		     * Stable joint order shared by every pose sampled from this clip.
		     * \~chinese
		     * 此片段的所有采样姿势共用的稳定关节顺序。
		     * \~
		     */
		std::span<std::int32_t const>
		    parents; /**<
		     * \~english
		     * Earlier joint index or -1; empty means independent roots.
		     * \~chinese
		     * 较早的关节索引或 -1。为空表示各关节是独立根。
		     * \~
		     */
		std::span<Matrix4 const>
		    inverse_bind_matrices; /**<
		     * \~english
		     * Model-to-joint matrices; empty selects identity.
		     * \~chinese
		     * 从模型空间到关节空间的矩阵。空值选择恒等矩阵。
		     * \~
		     */
		std::span<Transform const>
		    rest_pose; /**<
		     * \~english
		     * Bind-local transforms required by deformation constraints.
		     * \~chinese
		     * 变形约束所需的绑定姿势局部变换。
		     * \~
		     */
		std::span<AnimationJointConstraint const>
		    constraints; /**<
		     * \~english
		     * Empty disables append transforms and IK.
		     * \~chinese
		     * 为空时禁用附加变换和 IK。
		     * \~
		     */
		std::span<AnimationPropertyTrack const> properties;
		std::span<AnimationMorph const> morphs;
		std::span<AnimationRigidBody const> rigid_bodies;
		std::span<AnimationRigidJoint const> rigid_joints;
		Vector3 gravity{0, -98, 0}; /**<
		 * \~english
		 * MMD model units; callers using meters can choose -9.81.
		 * \~chinese
		 * MMD 模型单位。以米为单位的调用方可选择 -9.81。
		 * \~
		 */
	};
	class AnimationPlayer;
	class AnimationBinding;
	/**
	 * \~english
	 * @brief Owns immutable ozz-compressed joint tracks; multiple players share the encoded data.
	 * @note Importing a clip does not require the Animation subsystem; creating playback does.
	 * \~chinese
	 * @brief 持有不可变的 ozz 压缩关节轨道。多个播放器共享编码数据。
	 * @note 导入片段可以独立于 Animation 子系统执行。创建播放需要启用该子系统。
	 * \~
	 */
	class AnimationClip {
		std::shared_ptr<AnimationClipData const> m_data;
		/**
		 * \~english
		 * @brief Allows only Runtime's playback factory to retain the immutable encoded clip.
		 * @note The factory validates subsystem admission before sharing data; public duration and joint queries cannot establish this ownership.
		 * \~chinese
		 * @brief 仅允许 Runtime 的播放工厂保留不可变的编码片段。
		 * @note 工厂在共享数据前校验子系统已接纳播放。公开的时长和关节查询无法建立此所有权。
		 * \~
		 */
		friend AnimationPlayer Runtime::CreateAnimationPlayer(
		    AnimationClip const& clip, AnimationPlaybackOptions const& options
		);

	public:
		explicit AnimationClip(AnimationClipDescriptor const& descriptor);
		float GetDuration() const noexcept;
		std::size_t GetJointCount() const noexcept;
		/**
		 * \~english
		 * @brief Reports compressed track and owned deformation-array allocation sizes.
		 * \~chinese
		 * @brief 报告压缩轨道和所持变形数组的分配大小。
		 * \~
		 */
		std::size_t MemoryUsage() const noexcept;
	};
	/**
	 * \~english
	 * @brief Four zero-based joint influences per source vertex, before topology expansion. Weights must be nonnegative and sum to one.
	 * \~chinese
	 * @brief 拓扑展开前，每个源顶点有四个从零编号的关节影响。权重非负且总和为一。
	 * \~
	 */
	struct SkinningInfluence {
		std::array<std::uint32_t, 4> joints{};
		std::array<float, 4> weights{1, 0, 0, 0};
	};
	/**
	 * \~english
	 * @brief Named bind-local joint metadata retained by the immutable skin resource.
	 * \~chinese
	 * @brief 不可变蒙皮资源保留的命名绑定姿势局部关节元数据。
	 * \~
	 */
	struct GeometryJoint {
		std::string name;
		std::int32_t parent = -1;
		Transform rest;
		Matrix4 inverse_bind;
		AnimationJointConstraint constraint;
	};
	/**
	 * \~english
	 * @brief Shared immutable rig and expanded mesh weights, usable independently of playback lifetimes.
	 * \~chinese
	 * @brief 共享的不可变骨架和已展开网格权重，可在播放结束后继续使用。
	 * \~
	 */
	struct GeometrySkinning {
		std::vector<GeometryJoint> joints;
		std::vector<SkinningInfluence> influences;
		std::vector<AnimationMorph> morphs;
		std::vector<AnimationMorphVertex> morph_vertices; /**<
		 * \~english
		 * Sparse deltas ordered by ascending vertex index.
		 * \~chinese
		 * 按顶点索引升序排列的稀疏增量。
		 * \~
		 */
		std::vector<AnimationRigidBody> rigid_bodies;
		std::vector<AnimationRigidJoint> rigid_joints;
	};
	/**
	 * \~english
	 * @brief One coherent renderer input; matrices, resolved weights and visibility belong to the same sample.
	 * \~chinese
	 * @brief 同一次采样中的渲染输入，包括矩阵、解析后的权重和可见性。
	 * \~
	 */
	struct AnimationSample {
		std::vector<Matrix4> matrices;
		std::vector<float> weights;
		bool visible = true;
	};
	/**
	 * \~english
	 * @brief Shares playback and owns immutable skin weights; binding retains playback independently of the player handle.
	 * \~chinese
	 * @brief 共享播放并持有不可变蒙皮权重。绑定可独立于播放器句柄保留播放。
	 * \~
	 */
	class AnimationBinding {
		struct Data;
		std::shared_ptr<Data const> m_data;

	public:
		AnimationBinding() noexcept;
		AnimationBinding(
		    AnimationPlayer const& player,
		    std::shared_ptr<GeometrySkinning const> const& skinning
		);
		/**
		 * \~english
		 * @brief Shares immutable editable rig metadata without retaining the player or copying vertex weights.
		 * \~chinese
		 * @brief 共享可用于编辑的不可变骨架元数据，无需保留播放器或复制顶点权重。
		 * \~
		 */
		std::shared_ptr<GeometrySkinning const> GetSkinning() const;
		/**
		 * \~english
		 * @brief Retains one joint-local track as an absolute placement transform without skin weights.
		 * \~chinese
		 * @brief 将一条关节局部轨道保留为绝对放置变换，无需蒙皮权重。
		 * \~
		 */
		AnimationBinding(AnimationPlayer const& player, std::uint32_t transform_track);
		/**
		 * \~english
		 * @brief Reports whether this binding targets placement transforms instead of mesh vertices.
		 * \~chinese
		 * @brief 返回绑定是否作用于放置变换而非网格顶点。
		 * \~
		 */
		bool IsTransform() const noexcept;
		/**
		 * \~english
		 * @brief Reads the background sample of a transform binding without allocating a pose vector.
		 * \~chinese
		 * @brief 读取变换绑定的后台采样，无需分配姿势向量。
		 * \~
		 */
		Transform ReadTransform() const;
		/**
		 * \~english
		 * @brief Returns a shared control owner of this binding's existing playback, without creating another clock.
		 * \~chinese
		 * @brief 返回此绑定现有播放的共享控制句柄，沿用同一播放时钟。
		 * \~
		 */
		AnimationPlayer GetPlayer() const;
		explicit operator bool() const noexcept;
		std::uint64_t GetID() const noexcept;
		/**
		 * \~english
		 * @brief Identifies shared playback so one render submission samples all meshes at the same time.
		 * \~chinese
		 * @brief 标识共享播放，使一次渲染提交中的所有网格使用同一采样时刻。
		 * \~
		 */
		std::uint64_t GetPlaybackID() const noexcept;
		std::span<SkinningInfluence const> GetInfluences() const;
		std::span<AnimationMorphVertex const> GetMorphVertices() const;
		std::span<std::array<std::uint32_t, 2> const> GetMorphRanges() const;
		/**
		 * \~english
		 * @brief Copies coherent matrices, morph weights and visibility prepared by the background update thread.
		 * \~chinese
		 * @brief 复制后台更新线程为同一次采样生成的矩阵、变形权重和可见性。
		 * \~
		 */
		AnimationSample Read() const;
		/**
		 * \~english
		 * @brief Archives this binding and preserves shared playback and clip identities within one World archive.
		 * \~chinese
		 * @brief 归档此绑定，并在同一个 World 归档中保留共享的播放和片段标识。
		 * \~
		 */
		void Serialize(world::ArchiveWriter& writer, AnimationArchive& archive) const;
		/**
		 * \~english
		 * @brief Restores validated binding data while playback remains paused until the archive admits all owners.
		 * \~chinese
		 * @brief 恢复已校验的绑定数据。在归档接纳所有持有者前，播放保持暂停。
		 * \~
		 */
		static AnimationBinding Deserialize(world::ArchiveReader& reader, AnimationArchive& archive);
	};
	/**
	 * \~english
	 * @brief Samples a clip automatically on the Runtime update thread; no host Tick call is required.
	 * @note Same-player mutations must be serialized. Pose reads may overlap sampling; returned poses own their data.
	 * Stop accesses before moving or destroying this object. Runtime shutdown invalidates remaining players.
	 * \~chinese
	 * @brief 在 Runtime 更新线程上自动采样，无需宿主调用 Tick。
	 * @note 修改同一个播放器须串行。姿势可与采样并发读取，返回的姿势自行持有数据。移动或销毁前须停止访问。关闭 Runtime 会使剩余播放器失效。
	 * \~
	 */
	class AnimationPlayer {
		std::shared_ptr<AnimationPlayerData> m_data;
		bool IsValid() const noexcept;
		/**
		 * \~english
		 * @brief Allows only Runtime's playback factory to publish an admitted sampling owner.
		 * @note Ordinary playback controls cannot create or register the stable worker storage required by the factory.
		 * \~chinese
		 * @brief 仅允许 Runtime 的播放工厂发布获准采样的所有者。
		 * @note 普通播放控制无法创建或登记工厂所需的稳定工作线程存储。
		 * \~
		 */
		friend AnimationPlayer Runtime::CreateAnimationPlayer(
		    AnimationClip const& clip, AnimationPlaybackOptions const& options
		);
		/**
		 * \~english
		 * @brief Retains playback only after the mesh constructor validates matching joints and normalized weights.
		 * @note Pose snapshots do not retain the sampling owner needed by a binding that outlives this handle.
		 * \~chinese
		 * @brief 仅在网格构造函数校验关节匹配及权重归一化后保留播放。
		 * @note 姿势快照不会保留采样所有权，而绑定在此句柄失效后仍需要该所有权。
		 * \~
		 */
		friend AnimationBinding::AnimationBinding(
		    AnimationPlayer const& player, std::shared_ptr<GeometrySkinning const> const& skinning
		);
		/**
		 * \~english
		 * @brief Retains playback only after the placement constructor validates an active owner and track index.
		 * @note A sampled transform cannot preserve the ongoing playback lifetime required by the binding.
		 * \~chinese
		 * @brief 仅在放置构造函数校验活动所有者和轨道索引后保留播放。
		 * @note 采样所得变换无法维持绑定所需的持续播放。
		 * \~
		 */
		friend AnimationBinding::AnimationBinding(AnimationPlayer const& player, std::uint32_t transform_track);
		/**
		 * \~english
		 * @brief Creates a second control handle for a binding's existing clock without admitting another sampler.
		 * @note The private constructor is required because Runtime's public factory always creates a new playback owner.
		 * \~chinese
		 * @brief 为绑定的现有时钟创建第二个控制句柄，仍使用原采样器。
		 * @note Runtime 的公开工厂始终创建新的播放所有者，复用时钟需通过此构造函数。
		 * \~
		 */
		friend AnimationPlayer AnimationBinding::GetPlayer() const;
		/**
		 * \~english
		 * @brief Allows validated archived bindings to retain a restored, still-paused playback owner.
		 * @note Runtime's public factory admits playback immediately and cannot preserve archive identity and deferred startup.
		 * \~chinese
		 * @brief 允许通过校验的归档绑定保留已恢复且暂停的播放。
		 * @note Runtime 的公开工厂会立即接纳播放，无法保留归档标识和延迟启动。
		 * \~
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
		/**
		 * \~english
		 * @brief Requests a time in [0, duration]; the update thread applies it before its next sample.
		 * \~chinese
		 * @brief 请求 [0, duration] 内的播放时间。更新线程在下一次采样前应用。
		 * \~
		 */
		void Seek(float seconds);
		float GetTime() const;
		/**
		 * \~english
		 * @brief Returns one coherent joint-local pose in clip track order.
		 * \~chinese
		 * @brief 按片段轨道顺序返回同一次采样的关节局部姿势。
		 * \~
		 */
		std::vector<Transform> GetPose() const;
		/**
		 * \~english
		 * @brief Overrides one joint-local transform before morphs, constraints and physics, without rebuilding the clip.
		 * @note Serialize override writes with ClearPoseOverride. Temporary overrides are not stored in World archives.
		 * \~chinese
		 * @brief 在变形、约束和物理步骤之前覆盖一个关节局部变换，无需重建片段。
		 * @note 覆盖写入须与 ClearPoseOverride 串行。World 归档不保存临时覆盖。
		 * \~
		 */
		void SetPoseOverride(std::uint32_t joint, Transform const& transform);
		/**
		 * \~english
		 * @brief Removes the temporary local pose override; the next update restores normal sampling.
		 * \~chinese
		 * @brief 移除临时局部姿势覆盖，下次更新恢复正常采样。
		 * \~
		 */
		void ClearPoseOverride();
		/**
		 * \~english
		 * @brief Reads a resolved group-expanded morph weight from the latest coherent sample.
		 * \~chinese
		 * @brief 读取最近一次完整采样中解析并展开组合后的变形权重。
		 * \~
		 */
		float GetMorphWeight(std::uint32_t morph) const;
	};
} // namespace fyuu_engine
