module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cstdint>

#include <array>

#include <atomic>

#include <optional>

#include <span>

#include <coroutine>

#endif
#include <boost/scope/unique_resource.hpp>
#include <boost/intrusive_ptr.hpp>
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
module fyuu_engine:render_submission;
import :renderer;
import :world;
import :animation;
import :materials;
import :geometry_catalog;
import :render_materials;
import :render_transforms;
import :render_geometry_input;
import :render_outputs;
import :render_normals;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	class GeometryCache;
	struct CachedGeometry;
	/** @brief Captures one object's model matrix without copying geometry attributes. */
	struct DrawInstance {
		std::size_t geometry;
		Matrix4 model;
		MaterialDescriptor material{};
		std::size_t material_hash = 0;
		std::pair<std::uint64_t, std::uint64_t> placement{}; ///< World registry and placement ID.
	};
	/** @brief Owns view input needed after Render returns; no World or caller-owned view is borrowed. */
	struct ViewInput {
		fyuu_rhi::execution::Viewport viewport;
		Matrix4 view_projection;
		std::size_t ticket;
		std::span<std::byte> readback;
		Vector3 camera_position{};
	};
	/** @brief Borrows caller-owned output bytes until GPU completion and records the readback layout. */
	struct OutputReadback {
		std::size_t resource;
		std::size_t pitch;
		std::uint32_t width, height;
		std::span<std::byte> destination;
	};
	/** @brief Identifies one cached buffer transferred into the active graph. */
	struct GeometryBinding {
		CachedGeometry* geometry;
		std::size_t resource;
		bool initialization;
		std::optional<std::size_t> dynamic_source{};
		std::optional<std::size_t> skinning_source{};
		fyuu_rhi::execution::ResourceUsage usage = fyuu_rhi::execution::ResourceUsage::None;
		std::optional<std::size_t> mesh_layout{};
	};
	/** @brief Identifies cached geometry groups transferred into one graph; indices survive vector growth during admission. */
	struct MeshGroupBinding {
		CachedGeometry* geometry;
		CachedMaterial* material;
		std::size_t cache_index;
		std::size_t group;
	};
	/** @brief Owns only byte ranges consumed by one dynamic submission; source metadata is resolved by ID. */
	struct DynamicUpload {
		GeometryID geometry;
		std::size_t vertices;
		std::size_t indices;
		std::vector<std::pair<std::size_t, std::vector<std::byte>>> updates;
		AnimationBinding animation;
		std::size_t sample_index = 0;
	};
	inline char Completed;
	/** @brief Owns queued rendering input, leases and the awaitable outcome independently of Renderer movement.
	 * @note Default-initialize nodes under their operation owner before setting result and tickets; the reference counter has a protected destructor.
	 */
	struct Completion : boost::intrusive_ref_counter<Completion, boost::thread_safe_counter> {
		std::atomic<void*> continuation{nullptr};
		std::exception_ptr error;
		RenderResult result;
		std::vector<Ticket> tickets;
		std::shared_ptr<GeometryCache> cache;
		Completion* next = nullptr;
		fyuu_rhi::execution::CommandScheduler scheduler;
		std::vector<GeometryID> sources;
		std::vector<DrawInstance> draws;
		std::vector<DynamicUpload> dynamic_uploads;
        std::vector<std::pair<std::uint64_t, AnimationSample>> animation_samples;
		/** @brief Captures the built-in material's diffuse light before the World can change. */
		HemisphereEnvironment hemisphere{{1, 1, 1}, {1, 1, 1}};
		Vector3 direction_to_light{};
		Vector3 directional_radiance{};
		Quaternion directional_rotation{};
		std::vector<ViewInput> views;
		std::vector<GeometryBinding> bindings;
		std::vector<MaterialBinding> materials;
		std::vector<MeshGroupBinding> mesh_groups;
		std::vector<TextureBinding> textures;
		std::vector<NormalReadback> normal_readbacks;
		std::vector<OutputReadback> output_readbacks;
		std::optional<fyuu_rhi::execution::CommandGraphResources> returned;
		/** @brief Graph slot owning the Renderer's cached normal pipeline during execution. */
		std::optional<std::size_t> normal_pipeline;
		std::optional<std::size_t> shadow_pipeline;
		std::optional<std::size_t> shadow_color, shadow_color_view, shadow_depth, shadow_depth_view;
		std::array<std::optional<std::size_t>, 2> dynamic_pipeline;
		/** @brief Drops source IDs and frame claims before publishing or resuming the observer. */
		void Finish() noexcept {
			scheduler = {};
			sources.clear();
			draws.clear();
			dynamic_uploads.clear();
			views.clear();
			tickets.clear();
			cache = {};
			auto* previous = continuation.exchange(&Completed, std::memory_order_acq_rel);
			continuation.notify_all();
			if (previous && previous != &Completed) {
				std::coroutine_handle<>::from_address(previous).resume();
			}
		}
		void Start();
		void Recover() noexcept;
		void Enqueue() noexcept;
		void Complete() noexcept;
		/** @brief Prepares GPU work while the caller pins the resolved geometry entry. */
		[[nodiscard]] fyuu_rhi::execution::CommandGraphBuilder::Node PrepareDynamicGeometry(
		    world::GeometryEntry const* entry,
		    CachedGeometry& cached,
		    DynamicUpload& upload,
		    fyuu_rhi::execution::CommandGraphBuilder& builder,
		    std::size_t vertex,
		    std::vector<std::pair<std::size_t, fyuu_rhi::Resource>>& buffers,
		    std::vector<std::pair<std::size_t, fyuu_rhi::PipelineResourceGroup>>& groups
		);
	};

	/** @brief Delivers returned ownership to the serialized cache pump without borrowing the Renderer object. */
	struct Receiver {
		Completion* completion;
		struct Environment {};
		Environment get_env() const noexcept {
			return {};
		}
		void RecoverBindings(fyuu_rhi::execution::CommandGraphResources&& resources) noexcept {
			completion->returned.emplace(std::move(resources));
		}
		void set_value(fyuu_rhi::execution::CommandGraphResources&& resources) && noexcept {
			RecoverBindings(std::move(resources));
			completion->Complete();
		}
		void set_error(std::exception_ptr error) && noexcept {
			completion->error = std::move(error);
			completion->Complete();
		}
		void set_stopped() && noexcept {
			try {
				throw std::runtime_error{"Rendering stopped before completion"};
			} catch (...) {
				completion->error = std::current_exception();
			}
			completion->Complete();
		}
	};
} // namespace fyuu_engine::rendering
