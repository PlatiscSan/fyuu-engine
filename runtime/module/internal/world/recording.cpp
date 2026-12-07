module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <limits>

#include <atomic>

#include <filesystem>

#include <coroutine>

#endif
module fyuu_engine:world_recording;
import :world_registry;
import :configuration;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	/** @brief Tracks one geometry recording and its awaited result directly, without owner or dispatch wrappers.
	 * @note Keep an awaiting coroutine alive until completion. Discarding an unsubmitted operation releases its recording claim.
	 */
	class GeometryRecordOperation {
	private:
		std::uint64_t m_registry_id = 0;
		std::uint64_t m_entry_id = 0;
		bool m_valid = false;
		std::filesystem::path m_result;
		std::exception_ptr m_error;
		std::coroutine_handle<> m_continuation;
		/** @brief Resolves the source ID and rolls back an uncommitted recording claim. */
		void Release() noexcept {
			if (m_valid) {
				auto registry = LockRegistry(m_registry_id);
				auto* entry = registry ? registry->FindGeometry(m_entry_id) : nullptr;
				if (entry) {
				unsigned char expected = 1;
					entry->record_state.compare_exchange_strong(expected, 0, std::memory_order_release);
				}
				m_valid = false;
			}
		}

	public:
		GeometryRecordOperation() noexcept = default;
		GeometryRecordOperation(std::uint64_t registry_id, std::uint64_t entry_id) :
		    m_registry_id{registry_id}, m_entry_id{entry_id}, m_valid{true} {
		}

		GeometryRecordOperation(GeometryRecordOperation const&) = delete;
		GeometryRecordOperation& operator=(GeometryRecordOperation const&) = delete;
		GeometryRecordOperation(GeometryRecordOperation&& other) noexcept :
		    m_registry_id{std::exchange(other.m_registry_id, 0)},
		    m_entry_id{std::exchange(other.m_entry_id, 0)},
		    m_valid{std::exchange(other.m_valid, false)}, m_result{std::move(other.m_result)},
		    m_error{std::move(other.m_error)} {
		}
		~GeometryRecordOperation() noexcept {
			Release();
		}
		bool valid() const noexcept {
			return m_valid;
		}
		bool await_ready() const noexcept {
			return !valid();
		}
		void await_suspend(std::coroutine_handle<> Continuation);
		std::filesystem::path await_resume() {
			if (m_error) {
				std::rethrow_exception(m_error);
			}
			return std::move(m_result);
		}

	private:
		/** @brief Automatic recording owns admission and a geometry ID until its queued write retires.
		 * The coroutine await API resumes a caller and cannot express this detached task's write-and-release lifetime;
		 * only this concrete submission function may read the source and retire an uncommitted claim.
		 */
		friend void GeometryEntry::RecordAutomatically(std::uint64_t registry_id) noexcept;
	};
} // namespace fyuu_engine::world
