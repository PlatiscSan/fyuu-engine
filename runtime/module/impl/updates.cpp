module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <stop_token>
#include <utility>
#include <vector>

#endif // !defined(__cpp_lib_modules)

#include <boost/lockfree/queue.hpp>

module fyuu_engine;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :configuration;
import :updates;
import plastic;

namespace {
	using Clock = std::chrono::steady_clock;
	constexpr std::size_t QueueCapacity = 1024u;

	struct Pending {
		fyuu_engine::Subsystem subsystem = fyuu_engine::Subsystem::None;
		std::weak_ptr<fyuu_engine::UpdateTarget> target;
	};

	struct State {
		using Queue = boost::lockfree::queue<Pending*, boost::lockfree::capacity<QueueCapacity>>;

		std::array<Pending, QueueCapacity> storage{};
		Queue pending;
		Queue free;
		std::condition_variable_any condition;
		std::mutex wait_mutex;
		std::atomic_bool shutting_down = false;
		double physics_rate;
		double animation_rate;

		void Enqueue(
		    fyuu_engine::Subsystem subsystem,
		    std::shared_ptr<fyuu_engine::UpdateTarget> const& target
		) {
			Pending* node = nullptr;
			if (!free.pop(node)) {
				throw std::runtime_error{"Simulation update queue is full"};
			}
			node->subsystem = subsystem;
			node->target = target;
			if (!pending.push(node)) {
				node->target.reset();
				node->subsystem = fyuu_engine::Subsystem::None;
				free.push(node);
				throw std::runtime_error{"Simulation update queue is full"};
			}
			condition.notify_one();
		}
	};

	using RunFunction = void (*)(State&, std::stop_token);
	using StopFunction = void (*)(State&) noexcept;

	void StopWorker(State& state) noexcept {
		state.shutting_down.store(true, std::memory_order_release);
		state.condition.notify_all();
	}

	void RunLoop(State& state, std::stop_token stop) noexcept {
		/** @brief Identifies a registered target retained by the worker thread. */
		struct Target {
			fyuu_engine::Subsystem subsystem;
			std::weak_ptr<fyuu_engine::UpdateTarget> value;
		};
		std::vector<Target> targets;
		try {
			if (state.shutting_down.load(std::memory_order_acquire) || stop.stop_requested()) {
				return;
			}

			auto physics_next = Clock::now();
			auto animation_next = physics_next;
			auto const physics_period = std::chrono::duration_cast<Clock::duration>(
			    std::chrono::duration<double>{1.0 / state.physics_rate}
			);
			auto const animation_period = std::chrono::duration_cast<Clock::duration>(
			    std::chrono::duration<double>{1.0 / state.animation_rate}
			);

			auto& pending = state.pending;
			auto& shutting_down = state.shutting_down;

			for (;;) {
				Pending* node = nullptr;
				while (pending.pop(node)) {
					targets.push_back(Target{node->subsystem, std::move(node->target)});
					node->subsystem = fyuu_engine::Subsystem::None;
					state.free.push(node);
				}
				if (shutting_down.load(std::memory_order_acquire) || stop.stop_requested()) {
					break;
				}

				std::erase_if(targets, [](auto const& target) {
					return target.value.expired();
				});

				auto const now = Clock::now();
				for (
				    auto subsystem :
				    {fyuu_engine::Subsystem::Animation, fyuu_engine::Subsystem::Physics}
				) {
					auto& next = subsystem == fyuu_engine::Subsystem::Physics ? physics_next :
					                                                            animation_next;
					auto const period = subsystem == fyuu_engine::Subsystem::Physics ?
					    physics_period :
					    animation_period;
					auto const seconds = static_cast<float>(
					    subsystem == fyuu_engine::Subsystem::Physics ? 1.0 / state.physics_rate :
					                                                   1.0 / state.animation_rate
					);
					for (int step = 0; step < 4 && now >= next; ++step, next += period) {
						for (std::size_t index = 0; index < targets.size(); ++index) {
							if (targets[index].subsystem != subsystem) {
								continue;
							}
							auto target = targets[index].value.lock();
							if (!target) {
								continue;
							}
							try {
								target->Update(seconds);
							} catch (...) {
								targets.erase(targets.begin() + static_cast<std::ptrdiff_t>(index));
								--index;
							}
						}
					}
					if (next <= now) {
						next = now + period;
					}
				}

				auto const deadline = std::min(physics_next, animation_next);
				std::unique_lock lock{state.wait_mutex};
				state.condition.wait_until(
				    lock,
				    stop,
				    deadline,
				    [&stop, &pending, &shutting_down]() {
					    return stop.stop_requested() ||
					        shutting_down.load(std::memory_order_acquire) || !pending.empty();
				    }
				);
			}
		} catch (...) {
		}
	}

} // namespace

namespace fyuu_engine {

	struct UpdateWorker::Data {
		plastic::WorkerFrame<State, RunFunction, StopFunction> frame;
	};

	UpdateWorker::UpdateWorker(
	    Subsystem enabled,
	    PhysicsOptions const* physics,
	    AnimationOptions const* animation
	) :
	    m_impl{[=]() -> decltype(m_impl) {
		    double physics_rate = 60.0;
		    double animation_rate = 60.0;
		    if ((enabled & Subsystem::Physics) != Subsystem::None && physics) {
			    physics_rate = physics->update_frequency;
		    }
		    if ((enabled & Subsystem::Animation) != Subsystem::None && animation) {
			    animation_rate = animation->update_frequency;
		    }
		    for (double rate : {physics_rate, animation_rate}) {
			    if (!std::isfinite(rate) || rate < 1.0 || rate > 1000.0) {
				    throw std::invalid_argument{"Simulation update frequency must be in [1, 1000]"};
			    }
		    }
		    return decltype(m_impl){plastic::WorkerFrame<State, RunFunction, StopFunction>{
			    &RunLoop, &StopWorker,
			    [physics_rate, animation_rate](State& state) {
				    state.physics_rate = physics_rate;
				    state.animation_rate = animation_rate;
				    for (auto& node : state.storage) {
					    state.free.push(&node);
				    }
			    }
		    }};
	    }()},
	    m_enabled{enabled & (Subsystem::Physics | Subsystem::Animation)} {
	}

	UpdateWorker::UpdateWorker(UpdateWorker&&) noexcept = default;

	UpdateWorker::~UpdateWorker() noexcept = default;

	bool UpdateWorker::Enabled(Subsystem subsystem) const noexcept {
		return (m_enabled & subsystem) != Subsystem::None;
	}

	void UpdateWorker::Require(Subsystem subsystem) const {
		if (!Enabled(subsystem)) {
			throw std::logic_error{"Requested simulation subsystem is disabled"};
		}
	}

	void UpdateWorker::Register(Subsystem subsystem, std::shared_ptr<UpdateTarget> const& target) {
		if (!target) {
			throw std::invalid_argument{"Update target must not be null"};
		}
		Require(subsystem);
		auto* state = m_impl->frame.Get();
		if (!state || state->shutting_down.load(std::memory_order_acquire)) {
			throw std::logic_error{"Simulation worker is shutting down"};
		}
		state->Enqueue(subsystem, target);
	}

} // namespace fyuu_engine
