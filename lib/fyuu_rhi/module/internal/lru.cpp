module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <functional>
#endif // !defined(__cpp_lib_modules)
#include <boost/multi_index/hashed_index.hpp>
#include <boost/multi_index/member.hpp>
#include <boost/multi_index/sequenced_index.hpp>
#include <boost/multi_index_container.hpp>

module fyuu_rhi:lru;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

namespace fyuu_rhi {

	/** @brief Bounded LRU cache backed by Boost.MultiIndex. Callers synchronize shared access. */
	template <
	    class Key,
	    class Value,
	    std::size_t Capacity,
	    class Hash = std::hash<Key>,
	    class Equal = std::equal_to<Key>>
	class LRUCache {
		static_assert(Capacity > 0u, "LRUCache requires a positive capacity");

		struct Entry {
			Key key;
			mutable Value value;
		};

		using Entries = boost::multi_index_container<
		    Entry,
		    boost::multi_index::indexed_by<
		        boost::multi_index::
		            hashed_unique<boost::multi_index::member<Entry, Key, &Entry::key>, Hash, Equal>,
		        boost::multi_index::sequenced<>>>;
		Entries m_entries;

	public:
		LRUCache() : m_entries() {}

		/** @brief Retrieves a value and marks it most recently used.
         * @throws std::out_of_range If the key is absent.
         */
		Value& Get(Key const& key) {
			auto const found = m_entries.find(key);
			if (found == m_entries.end()) {
				throw std::out_of_range("LRUCache key not found");
			}
			auto& order = m_entries.template get<1>();
			order.relocate(order.begin(), m_entries.template project<1>(found));
			return found->value;
		}

		/** @brief Inserts or updates a value, evicting the least recently used entry when full. */
		template <class Input> void Put(Key const& key, Input&& value) {
			auto found = m_entries.find(key);
			if (found == m_entries.end()) {
				found = m_entries.emplace(Entry{key, std::forward<Input>(value)}).first;
			} else {
				found->value = std::forward<Input>(value);
			}
			auto& order = m_entries.template get<1>();
			order.relocate(order.begin(), m_entries.template project<1>(found));
			if (m_entries.size() > Capacity) {
				order.pop_back();
			}
		}

		/** @brief Checks membership without changing recency. */
		bool Contains(Key const& key) const {
			return m_entries.find(key) != m_entries.end();
		}

		/** @brief Erases the key and reports whether it was present. */
		bool Erase(Key const& key) {
			return m_entries.erase(key) != 0u;
		}
	};

} // namespace fyuu_rhi
