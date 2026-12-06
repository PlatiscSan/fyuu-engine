module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

#include <string_view>
#include <source_location>
#endif // !defined(__cpp_lib_modules)
module fyuu_rhi:log;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;

namespace {
	/** @brief Loggers per page; a page is appended only when every existing Logger is taken. */
	constexpr std::size_t LoggerPageSize = 4u;
} // namespace

namespace fyuu_rhi::log {

	/** @brief One owned logger slot that forwards records to a replaceable Sink. */
	struct Logger {
		/// @brief Sink this Logger reports through; null disables diagnostics.
		std::atomic<Sink*> sink{nullptr};
		/// @brief Whether this slot is owned; guarded by s_loggers_mutex.
		bool occupied = false;

		/** @brief Emits one record through the currently bound Sink. */
		void Write(
		    Level level,
		    std::string_view message,
		    std::source_location const& location
		) const noexcept {
			if (auto* target = sink.load(std::memory_order::acquire)) {
				target->Write(level, message, location);
			}
		}

		void Debug(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept {
			Write(Level::Debug, message, location);
		}

		void Info(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept {
			Write(Level::Info, message, location);
		}

		void Warning(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept {
			Write(Level::Warning, message, location);
		}

		void Error(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept {
			Write(Level::Error, message, location);
		}

		void Fatal(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept {
			Write(Level::Fatal, message, location);
		}
	};

	/** @brief Returns @p Logger to the table once its owning handle is destroyed. */
	struct LoggerDeleter {
		void operator()(Logger* logger) const noexcept;
	};

	/** @brief Owning handle to one registered Logger; the slot address stays stable. */
	using LoggerHandle = std::unique_ptr<Logger, LoggerDeleter>;

	/** @brief Reserves an owned Logger slot; a null sink leaves diagnostics disabled. */
	LoggerHandle Acquire(Sink* sink);

	/** @brief Replaces the sink in an existing slot without moving its stable address. */
	void Rebind(LoggerHandle& handle, Sink* sink) noexcept;

	/** @brief Writes through the Logger a native callback received as user data. */
	void WriteLogger(void* user_data, Level level, std::string_view message) noexcept;

} // namespace fyuu_rhi::log

namespace {
	/** @brief One page of loggers; addresses stay stable because pages are never relocated. */
	struct LoggerPage {
		std::array<fyuu_rhi::log::Logger, LoggerPageSize> loggers{};
		std::unique_ptr<LoggerPage> next;
	};

	/** @brief First logger page; overflow pages are appended when all slots are occupied. */
	LoggerPage s_logger_head;

	/** @brief Serializes slot reservation, release and page growth. */
	std::mutex s_loggers_mutex;

	/** @brief Returns the first free Logger, appending a page when all slots are occupied. */
	fyuu_rhi::log::Logger* TakeLogger() {
		LoggerPage* last = &s_logger_head;
		for (auto* page = &s_logger_head; page; page = page->next.get()) {
			for (auto& logger : page->loggers) {
				if (!logger.occupied) {
					return &logger;
				}
			}
			last = page;
		}
		auto appended = std::make_unique<LoggerPage>();
		auto* fresh = appended.get();
		last->next = std::move(appended);
		return &fresh->loggers[0u];
	}

} // namespace

namespace fyuu_rhi::log {

	LoggerHandle Acquire(Sink* sink) {
		std::lock_guard lock(s_loggers_mutex);
		auto* logger = TakeLogger();
		logger->sink.store(sink, std::memory_order::release);
		logger->occupied = true;
		return LoggerHandle{logger};
	}

	void Rebind(LoggerHandle& handle, Sink* sink) noexcept {
		if (handle) {
			handle->sink.store(sink, std::memory_order::release);
		}
	}

	void LoggerDeleter::operator()(Logger* logger) const noexcept {
		if (!logger) {
			return;
		}
		std::lock_guard lock(s_loggers_mutex);
		logger->sink.store(nullptr, std::memory_order::release);
		logger->occupied = false;
	}

	void WriteLogger(void* user_data, Level level, std::string_view message) noexcept {
		if (auto* logger = static_cast<Logger*>(user_data)) {
			logger->Write(level, message, std::source_location::current());
		}
	}

} // namespace fyuu_rhi::log