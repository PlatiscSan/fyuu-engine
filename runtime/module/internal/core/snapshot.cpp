module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <cstdint>

#include <array>

#include <atomic>
#endif
module fyuu_engine:simulation_snapshot;
import :world_types;
#if defined(__cpp_lib_modules)
import std;
#endif
namespace fyuu_engine {
	/** @brief Fixed scalar snapshot with coherent reads and one serialized writer; all storage is allocated once. */
	template <std::size_t Size> class FloatSnapshot {
		std::array<std::atomic<float>, Size> m_values;
		std::atomic_uint64_t m_revision{0};
		static_assert(std::atomic<float>::is_always_lock_free);
		static_assert(std::atomic_uint64_t::is_always_lock_free);
		template <std::size_t... Index>
		FloatSnapshot(std::array<float, Size> const& values, std::index_sequence<Index...>) noexcept
		    : m_values{values[Index]...} {
		}

	public:
		explicit FloatSnapshot(std::array<float, Size> const& values = {}) noexcept :
		    FloatSnapshot(values, std::make_index_sequence<Size>{}) {
		}
		void Store(std::array<float, Size> const& values) noexcept {
			m_revision.fetch_add(1);
			for (std::size_t i = 0; i < Size; ++i) {
				m_values[i].store(values[i]);
			}
			m_revision.fetch_add(1);
		}
		std::array<float, Size> Read() const noexcept {
			std::array<float, Size> result;
			for (;;) {
				auto const revision = m_revision.load();
				if ((revision & 1) != 0) {
					continue;
				}
				for (std::size_t i = 0; i < Size; ++i) {
					result[i] = m_values[i].load();
				}
				if (revision == m_revision.load()) {
					return result;
				}
			}
		}
	};
	/** @brief Packs model-independent TRS for lock-free publication of individual scalar components. */
	inline std::array<float, 10> PackTransform(Transform const& value) noexcept {
		return {
		    value.position[0],
		    value.position[1],
		    value.position[2],
		    value.rotation[0],
		    value.rotation[1],
		    value.rotation[2],
		    value.rotation[3],
		    value.scale[0],
		    value.scale[1],
		    value.scale[2]
		};
	}
	/** @brief Restores the public TRS value from one coherent scalar snapshot. */
	inline Transform UnpackTransform(std::array<float, 10> const& value) noexcept {
		return {
		    {value[0], value[1], value[2]},
		    {value[3], value[4], value[5], value[6]},
		    {value[7], value[8], value[9]}
		};
	}
} // namespace fyuu_engine
