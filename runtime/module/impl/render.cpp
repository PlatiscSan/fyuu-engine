module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cmath>
#include <limits>

#include <cstdint>

#include <atomic>

#include <variant>

#include <ranges>
#include <span>
#endif
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/scope_fail.hpp>
#include <boost/scope/unique_resource.hpp>
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
module fyuu_engine;
import :render_submission;
import :render_transforms;
import :render_outputs;
import :render_queue;
import :render_cache;
import :world_render_snapshot;
import :world_registry;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	std::atomic_uint64_t s_next_output_id{1};
	/** @brief Rejects invalid viewport bounds before creating or moving GPU resources. */
	void ValidateViewport(
	    fyuu_rhi::execution::Viewport const& view,
	    fyuu_engine::RenderOutputDescriptor const& output
	) {
		if (!std::isfinite(view.x) || !std::isfinite(view.y) || !std::isfinite(view.width) ||
		    !std::isfinite(view.height) || view.x < 0 || view.y < 0 || view.width <= 0 ||
		    view.height <= 0 || double(view.x) + view.width > output.width ||
		    double(view.y) + view.height > output.height || !std::isfinite(view.minimum_depth) ||
		    !std::isfinite(view.maximum_depth) || view.minimum_depth < 0 ||
		    view.maximum_depth > 1 || view.minimum_depth > view.maximum_depth ||
		    (view.clip_space != fyuu_rhi::execution::ClipSpace::YUp &&
		     view.clip_space != fyuu_rhi::execution::ClipSpace::ApiNative)) {
			throw std::invalid_argument{"Invalid render viewport or output bounds"};
		}
	}
} // namespace

namespace fyuu_engine {
	RenderOutput Renderer::CreateOutput(RenderOutputDescriptor const& descriptor) {
		if (!m_geometry) {
			throw std::logic_error{"Renderer is empty after ownership transfer"};
		}
		using enum fyuu_rhi::ResourceFlagBits;
		if (descriptor.width == 0 || descriptor.height == 0 ||
		    descriptor.width >
		        static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
		    descriptor.height >
		        static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
		    descriptor.frames_in_flight == 0 || descriptor.frames_in_flight > 8 ||
		    (descriptor.color_format != R8G8B8A8Unorm && descriptor.color_format != R8G8B8A8Srgb &&
		     descriptor.color_format != B8G8R8A8Srgb) ||
		    !std::isfinite(descriptor.clear.red) || !std::isfinite(descriptor.clear.green) ||
		    !std::isfinite(descriptor.clear.blue) || !std::isfinite(descriptor.clear.alpha)) {
			throw std::invalid_argument{"Invalid render output descriptor"};
		}
		auto id = s_next_output_id.load(std::memory_order_relaxed);
		do {
			if (id == std::numeric_limits<std::uint64_t>::max()) {
				throw std::overflow_error{"Render output IDs exhausted"};
			}
		} while (!s_next_output_id.compare_exchange_weak(id, id + 1, std::memory_order_relaxed));
		rendering::OutputPage* candidate = nullptr;
		boost::scope::scope_exit Cleanup{[&]() noexcept {
			if (candidate) {
				intrusive_ptr_release(candidate);
			}
		}};
		for (;;) {
			auto* head = m_outputs.load(std::memory_order_acquire);
			for (auto* page = head; page; page = page->next) {
				for (auto& slot : page->slots) {
					auto expected = rendering::Closed;
					if (slot.gate.compare_exchange_strong(
					        expected,
					        rendering::Reserved,
					        std::memory_order_acquire
					    )) {
						try {
							slot.output.emplace(
							    rendering::Output{
							        descriptor,
							        std::vector<rendering::Frame>(descriptor.frames_in_flight)
							    }
							);
							slot.id.store(id, std::memory_order_relaxed);
							slot.gate.store(0, std::memory_order_release);
							return RenderOutput{
							    id,
							    RenderOutputDeleter{
							        page,
							        static_cast<std::size_t>(&slot - page->slots.data())
							    }
							};
						} catch (...) {
							slot.output.reset();
							slot.id.store(0, std::memory_order_relaxed);
							slot.gate.store(rendering::Closed, std::memory_order_release);
							throw;
						}
					}
				}
			}
			if (!candidate) {
				/** @brief Concurrent readers require stable slot addresses until Renderer retirement. */
				candidate = new rendering::OutputPage;
				intrusive_ptr_add_ref(candidate);
			}
			candidate->next = head;
			if (m_outputs.compare_exchange_strong(
			        head,
			        candidate,
			        std::memory_order_release,
			        std::memory_order_acquire
			    )) {
				candidate = nullptr;
			}
		}
	}
	RenderOperation Renderer::Render(World const& world, std::span<RenderView const> views) {
		if (!m_geometry) {
			throw std::logic_error{"Renderer is empty after ownership transfer"};
		}
		if (!world) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		std::vector<rendering::Ticket> tickets;
		tickets.reserve(views.size());
		/** @brief Own view values for queued graph construction; caller addresses never escape. */
		std::vector<rendering::ViewInput> selected;
		selected.reserve(views.size());
		for (auto const& view : views) {
			auto camera = world.ReadRenderCamera(view.camera_id);
			if (!camera) {
				continue;
			}
			if (std::holds_alternative<std::monostate>(camera->projection)) {
				throw std::invalid_argument{"An active render camera needs a projection"};
			}
			auto found = std::ranges::find_if(tickets, [&](auto const& ticket) {
				return ticket.m_slot->id.load(std::memory_order_relaxed) == view.output_id;
			});
			if (found == tickets.end()) {
				auto* pages = m_outputs.load(std::memory_order_acquire);
				auto const acquired = pages ? pages->Acquire(view.output_id) :
				                              rendering::OutputPage::Acquisition{nullptr, nullptr};
				if (!acquired.slot) {
					throw std::invalid_argument{"RenderView output ID is invalid or retired"};
				}
				auto* slot = acquired.slot;
				rendering::Ticket claim{acquired.page, slot};
				for (auto& frame : slot->output->frames) {
					bool expected = false;
					if (frame.busy.compare_exchange_strong(
					        expected,
					        true,
					        std::memory_order_acquire
					    )) {
						claim.m_frame = &frame;
						break;
					}
				}
				if (!claim.m_frame) {
					throw std::runtime_error{"Render output has no free frame"};
				}
				tickets.push_back(std::move(claim));
				found = tickets.end() - 1;
			}
			ValidateViewport(view.viewport, found->m_slot->output->descriptor);
			if (!view.readback.empty()) {
				auto const& output = found->m_slot->output->descriptor;
				if ((output.color_format != fyuu_rhi::ResourceFlagBits::R8G8B8A8Unorm &&
				     output.color_format != fyuu_rhi::ResourceFlagBits::R8G8B8A8Srgb) ||
				    std::uint64_t(output.width) * output.height * 4 != view.readback.size()) {
					throw std::invalid_argument{
					    "Readback requires exact-sized RGBA8 output storage"
					};
				}
			}
			selected.push_back(
			    {view.viewport,
				 rendering::ViewProjection(*camera, view.viewport),
				 static_cast<std::size_t>(found - tickets.begin()),
				 view.readback,
				 camera->position}
			);
		}
		if (selected.empty()) {
			return {};
		}
		RenderOperation result{new rendering::Completion};
		auto* completion = result.m_completion.get();
		completion->result = {selected.size(), tickets.size()};
		completion->tickets = std::move(tickets);
		completion->cache = m_geometry;
		completion->views = std::move(selected);
		auto snapshot = world.CaptureRenderSnapshot(m_geometry->m_renderer_id);
		boost::scope::scope_fail RestoreDynamicUploads{[&]() noexcept {
			for (auto& upload : completion->dynamic_uploads) {
				auto registry = world::LockRegistry(upload.geometry.first);
				if (auto* geometry =
				        registry ? registry->FindGeometry(upload.geometry.second) : nullptr) {
					geometry->dynamic->updates = std::move(upload.updates);
				}
			}
			for (auto& upload : snapshot.dynamic_uploads) {
				auto registry = world::LockRegistry(upload.geometry.first);
				if (auto* geometry =
				        registry ? registry->FindGeometry(upload.geometry.second) : nullptr) {
					geometry->dynamic->updates = std::move(upload.updates);
				}
			}
			for (auto const& source : snapshot.new_renderer_bindings) {
				auto registry = world::LockRegistry(source.first);
				if (auto* geometry = registry ? registry->FindGeometry(source.second) : nullptr) {
					geometry->dynamic->renderer_id = 0;
					geometry->dynamic->bound = false;
				}
			}
		}};
		completion->sources = std::move(snapshot.sources);
		completion->draws = std::move(snapshot.draws);
		completion->dynamic_uploads = std::move(snapshot.dynamic_uploads);
		completion->animation_samples = std::move(snapshot.animation_samples);
		completion->hemisphere = snapshot.hemisphere;
		completion->direction_to_light = snapshot.direction_to_light;
		completion->directional_radiance = snapshot.directional_radiance;
		completion->directional_rotation = snapshot.directional_rotation;
		WithScheduler([&](auto& scheduler) {
			completion->scheduler = scheduler;
		});
		RestoreDynamicUploads.set_active(false);
		completion->Enqueue();
		return result;
	}
} // namespace fyuu_engine
