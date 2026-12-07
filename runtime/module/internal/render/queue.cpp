module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>
#include <unordered_map>

#include <atomic>

#include <optional>
#include <variant>

#include <ranges>
#include <span>
#endif
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/unique_resource.hpp>
#include <boost/intrusive_ptr.hpp>
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
module fyuu_engine:render_queue;
import :render_cache;
import :render_graph;
import :world_registry;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	/** @brief Returns graph-owned cache buffers and attachments before releasing any source or output lease. */
	void Completion::Recover() noexcept {
		auto const successful = !this->error;
		try {
			if (this->returned) {
				auto returned_resources = std::move(*this->returned);
				this->returned.reset();
				if (successful) {
					for (auto const& image : this->output_readbacks) {
						auto buffer = returned_resources.TakeResource(image.resource);
						auto mapping = buffer.Map({0, image.pitch * image.height});
						auto bytes = mapping.Read();
						for (std::size_t row = 0; row < image.height; ++row) {
							std::ranges::copy(
							    bytes.subspan(row * image.pitch, std::size_t(image.width) * 4),
							    image.destination.begin() + row * image.width * 4
							);
						}
					}
				}
				for (auto const& binding : this->mesh_groups) {
					binding.geometry->mesh_groups[binding.cache_index].group =
					    returned_resources.TakeResourceGroup(binding.group);
				}
				for (auto& binding : this->materials) {
					if (binding.owns_pipeline_slot) {
						*binding.cached->pipeline = returned_resources.TakePipeline(binding.pipeline);
					}
					for (std::size_t i = 0; i < binding.groups.size(); ++i) {
						binding.cached->groups[i].second =
						    returned_resources.TakeResourceGroup(binding.groups[i].second);
					}
					binding.cached->ready = successful;
				}
				for (auto& binding : this->textures) {
					binding.cached->resource = returned_resources.TakeResource(binding.resource);
					binding.cached->ready = successful;
				}
				for (std::size_t layout = 0; layout < this->dynamic_pipeline.size(); ++layout) {
					if (this->dynamic_pipeline[layout]) {
						this->cache->m_dynamic_pipeline[layout] =
						    returned_resources.TakePipeline(*this->dynamic_pipeline[layout]);
					}
				}
				if (this->shadow_color) {
					this->cache->m_shadow_color = returned_resources.TakeResource(*this->shadow_color);
					this->cache->m_shadow_color_view = returned_resources.TakeView(*this->shadow_color_view);
				}
				if (this->shadow_depth) {
					this->cache->m_shadow_depth = returned_resources.TakeResource(*this->shadow_depth);
					this->cache->m_shadow_depth_view = returned_resources.TakeView(*this->shadow_depth_view);
				}
				if (this->shadow_pipeline) {
					this->cache->m_shadow_pipeline = returned_resources.TakePipeline(*this->shadow_pipeline);
					this->cache->m_shadow_ready = successful && bool(this->cache->m_shadow_color);
				}
				if (this->normal_pipeline) {
					this->cache->m_normal_pipeline = returned_resources.TakePipeline(*this->normal_pipeline);
				}
				for (auto const& binding : this->bindings) {
					binding.geometry->buffer = returned_resources.TakeResource(binding.resource);
					if (binding.mesh_layout) {
						binding.geometry->mesh_layout = returned_resources.TakeResource(*binding.mesh_layout);
						binding.geometry->mesh_layout_ready = bool(binding.geometry->mesh_layout) &&
						    (binding.geometry->mesh_layout_ready || successful);
					}
					if (binding.skinning_source) {
						binding.geometry->skinning_source =
						    returned_resources.TakeResource(*binding.skinning_source);
					}
					if (binding.dynamic_source) {
						binding.geometry->dynamic_source =
						    returned_resources.TakeResource(*binding.dynamic_source);
					}
					binding.geometry->ready = successful ||
					    (!binding.initialization && !binding.geometry->dynamic);
				}
				for (auto& ticket : this->tickets) {
					ticket.m_frame->color = returned_resources.TakeResource(ticket.m_color);
					ticket.m_frame->depth = returned_resources.TakeResource(ticket.m_depth);
					ticket.m_frame->color_view = returned_resources.TakeView(ticket.m_color_view);
					ticket.m_frame->depth_view = returned_resources.TakeView(ticket.m_depth_view);
					for (std::size_t layout = 0; layout < ticket.m_pipelines.size(); ++layout) {
						if (ticket.m_pipelines[layout]) {
							ticket.m_frame->pipelines[layout] =
							    returned_resources.TakePipeline(*ticket.m_pipelines[layout]);
						}
					}
				}
				if (successful) {
					for (auto& readback : this->normal_readbacks) {
						readback.Publish(returned_resources);
					}
				}
			}
		} catch (...) {
			if (!this->error) {
				this->error = std::current_exception();
			}
		}
		for (auto const& binding : this->bindings) {
			if (!binding.geometry->buffer || (this->error && binding.initialization)) {
				binding.geometry->ready = false;
			}
		}
		this->normal_readbacks.clear();
		for (auto const& binding : this->materials) {
			if (!*binding.cached->pipeline || this->error) {
				binding.cached->ready = false;
			}
		}
		this->materials.clear();
		this->mesh_groups.clear();
		for (auto const& binding : this->textures) {
			if (!binding.cached->resource || this->error) {
				binding.cached->ready = false;
			}
		}
		this->textures.clear();
		this->bindings.clear();
		this->sources.clear();
		this->cache->PruneGeometry();
	}

} // namespace fyuu_engine::rendering

namespace fyuu_engine::rendering {
	/** @brief Takes a FIFO batch from the producer-only intrusive stack without dereferencing an unowned head. */
	Completion* GeometryCache::Pop() noexcept {
		if (!m_ready) {
			auto* batch = m_pending.exchange(nullptr, std::memory_order_acquire);
			while (batch) {
				auto* next = batch->next;
				batch->next = m_ready;
				m_ready = batch;
				batch = next;
			}
		}
		auto* work = m_ready;
		if (work) {
			m_ready = work->next;
			work->next = nullptr;
		}
		return work;
	}
	/** @brief Serializes cache ownership with work requests; producers never wait for GPU completion. */
	void GeometryCache::Pump() noexcept {
		if (m_requests.fetch_add(1, std::memory_order_acq_rel) != 0) {
			return;
		}
		do {
			auto* finished = m_completed.exchange(nullptr, std::memory_order_acquire);
			if (finished) {
				m_busy = false;
				finished->Recover();
			}
			if (!m_busy) {
				PruneGeometry();
				if (auto* next = Pop()) {
					m_busy = true;
					try {
						next->Start();
					} catch (...) {
						next->error = std::current_exception();
						m_completed.store(next, std::memory_order_release);
						m_requests.fetch_add(1, std::memory_order_release);
					}
				}
			}
			if (finished) {
				finished->Finish();
				boost::intrusive_ptr<fyuu_engine::rendering::Completion> retired{finished, false};
			}
		} while (m_requests.fetch_sub(1, std::memory_order_acq_rel) != 1);
	}
	void Completion::Enqueue() noexcept {
		/** @brief The queue owns one reference even if its observing RenderOperation is discarded. */
		intrusive_ptr_add_ref(this);
		/** @brief Retain ownership before publication; another pump may finish and destroy work immediately. */
		auto cache_owner = cache;
		auto* previous = cache_owner->m_pending.load(std::memory_order_relaxed);
		do {
			next = previous;
		} while (!cache_owner->m_pending.compare_exchange_weak(
		    previous,
		    this,
		    std::memory_order_release,
		    std::memory_order_relaxed
		));
		cache_owner->Pump();
	}
	void Completion::Complete() noexcept {
		auto cache_owner = cache;
		cache_owner->m_completed.store(this, std::memory_order_release);
		cache_owner->Pump();
	}
} // namespace fyuu_engine::rendering
