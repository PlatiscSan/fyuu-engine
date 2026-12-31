module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <functional>

#include <cstdint>

#include <array>

#include <atomic>

#include <optional>
#endif // !defined(__cpp_lib_modules)
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/scope_fail.hpp>
#include <boost/unordered/concurrent_node_map.hpp>

module fyuu_rhi:cache_lru;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

namespace fyuu_rhi::cache {

	/** @brief Thread-local cache for immutable device queries with eight-way LRU eviction. */
	template <class Key, class Value, std::size_t Capacity, class Hash = std::hash<Key>>
	class QueryCache {
		static constexpr std::size_t s_ways = 8;
		static_assert(Capacity >= s_ways && Capacity % s_ways == 0);

		struct Entry {
			Key key;
			Value value;
			std::uint64_t last_use;
		};

		std::array<Entry, Capacity> m_entries{};
		std::size_t m_last{};
		std::uint64_t m_sequence{};

	public:
		/** @brief Repeated hits on the most recent key need no hash or recency update. */
		template <class Factory>
		[[nodiscard]] Value GetOrCreate(Key const& key, Factory&& Create) {
			auto const& last = m_entries[m_last];
			if (last.last_use && last.key == key) {
				return last.value;
			}
			auto const first = Hash{}(key) % (Capacity / s_ways) * s_ways;
			auto victim = first;
			for (auto i = first; i < first + s_ways; ++i) {
				auto& entry = m_entries[i];
				if (!entry.last_use) {
					victim = i;
					break;
				}
				if (entry.key == key) {
					entry.last_use = ++m_sequence;
					m_last = i;
					return entry.value;
				}
				if (entry.last_use < m_entries[victim].last_use) {
					victim = i;
				}
			}
			/// @brief A failed query leaves the previous entry intact.
			m_entries[victim] = Entry{key, std::forward<Factory>(Create)(), ++m_sequence};
			m_last = victim;
			return m_entries[victim].value;
		}
	};

	/** @brief Concurrent LRU cache. Only overflow requires scanning for the oldest entry. */
	template <
	    class Key,
	    class Value,
	    std::size_t Capacity,
	    class Hash = std::hash<Key>,
	    class Equal = std::equal_to<Key>>
	class LRUCache {
		static_assert(Capacity > 0u, "LRUCache requires a positive capacity");

		struct Entry {
			std::uint64_t last_use{};
			std::optional<Value> value;
		};

		boost::concurrent_node_map<Key, Entry, Hash, Equal> m_entries;
		std::atomic_uint64_t m_sequence{};
		std::atomic_size_t m_count{};

		/** @brief Evict the oldest eligible entry. A later visit retries if all entries are busy. */
		void Trim() noexcept {
			while (m_count.load(std::memory_order_relaxed) > Capacity) {
				std::optional<std::uint64_t> oldest;
				m_entries.cvisit_all([&](auto const& item) {
					auto const& entry = item.second;
					if (!entry.value || (oldest && entry.last_use >= *oldest)) {
						return;
					}
					if constexpr (requires { entry.value->CanEvict(); }) {
						if (!entry.value->CanEvict()) {
							return;
						}
					}
					oldest = entry.last_use;
				});
				if (!oldest) {
					return;
				}
				m_entries.erase_if([&](auto const& item) {
					auto const& entry = item.second;
					if (!entry.value || entry.last_use != *oldest) {
						return false;
					}
					if constexpr (requires { entry.value->CanEvict(); }) {
						if (!entry.value->CanEvict()) {
							return false;
						}
					}
					auto count = m_count.load(std::memory_order_relaxed);
					while (count > Capacity) {
						if (m_count.compare_exchange_weak(
						        count, count - 1, std::memory_order_relaxed
						    )) {
							return true;
						}
					}
					return false;
				});
			}
		}

	public:
		/** @brief Inspects a cached value without changing eviction order. */
		template <class Visitor>
		void WithCached(Key const& key, Visitor&& Visit) const {
			m_entries.cvisit(key, [&](auto const& item) {
				if (item.second.value) {
					std::forward<Visitor>(Visit)(*item.second.value);
				}
			});
		}

		/** @brief Promotes a hit or creates and visits a new value in one map operation.
		 * @note A failed visit discards the value before another caller can use it.
		 *       Callbacks must not reenter this cache or retain references to its entries.
		 */
		template <class Factory, class Visitor>
		void WithOrCreate(Key const& key, Factory&& Create, Visitor&& Visit) {
			auto const Use = [&](auto& item) {
				auto& entry = item.second;
				if (!entry.value) {
					entry.value.emplace(std::forward<Factory>(Create)());
				}
				entry.last_use = m_sequence.fetch_add(1, std::memory_order_relaxed);
				boost::scope::scope_fail invalidate{[&]() noexcept { entry.value.reset(); }};
				std::forward<Visitor>(Visit)(*entry.value);
			};
			boost::scope::scope_exit trim{[this]() noexcept { Trim(); }};
			boost::scope::scope_fail cleanup{[&]() noexcept {
				m_entries.erase_if(key, [this](auto const& item) {
					if (item.second.value) {
						return false;
					}
					m_count.fetch_sub(1, std::memory_order_relaxed);
					return true;
				});
			}};
			m_entries.try_emplace_and_visit(
			    key,
			    [&](auto& item) {
				    m_count.fetch_add(1, std::memory_order_relaxed);
				    Use(item);
			    },
			    Use
			);
		}

		/** @brief Removes the entry after any active visit finishes. */
		bool Erase(Key const& key) {
			return m_entries.erase_if(key, [this](auto const&) {
				m_count.fetch_sub(1, std::memory_order_relaxed);
				return true;
			}) != 0u;
		}
	};
} // namespace fyuu_rhi::cache
