module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <array>

#include <string>
#include <string_view>

#include <filesystem>

#include <source_location>
#endif // !defined(__cpp_lib_modules)

#include <spdlog/details/log_msg.h>
#include <spdlog/sinks/dist_sink.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

module fyuu_engine;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :log;
import fyuu_rhi;

namespace {

	constexpr char s_log_pattern[] = "[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%n] %v";
	constexpr std::array<fyuu_engine::LogSource, 3u> s_log_sources{
	    fyuu_engine::LogSource::Log,
	    fyuu_engine::LogSource::Runtime,
	    fyuu_engine::LogSource::RHI
	};

	/** @brief Returns the process-wide thread-safe console sink. */
	std::shared_ptr<spdlog::sinks::sink> ConsoleSink() {
		static auto s_console_sink = [] {
			auto sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
			sink->set_pattern(s_log_pattern);
			return sink;
		}();
		return s_console_sink;
	}

	/** @brief Maps an RHI severity to the corresponding spdlog severity. */
	spdlog::level::level_enum ToSpdlogLevel(fyuu_rhi::log::Level level) noexcept {
		switch (level) {
			case fyuu_rhi::log::Level::Debug:
				return spdlog::level::debug;
			case fyuu_rhi::log::Level::Info:
				return spdlog::level::info;
			case fyuu_rhi::log::Level::Warning:
				return spdlog::level::warn;
			case fyuu_rhi::log::Level::Error:
				return spdlog::level::err;
			case fyuu_rhi::log::Level::Fatal:
				return spdlog::level::critical;
		}
		return spdlog::level::info;
	}

	/** @brief Maps the engine severity to the corresponding spdlog severity. */
	spdlog::level::level_enum ToSpdlogLevel(fyuu_engine::LogLevel level) noexcept {
		switch (level) {
			case fyuu_engine::LogLevel::Trace:
				return spdlog::level::trace;
			case fyuu_engine::LogLevel::Debug:
				return spdlog::level::debug;
			case fyuu_engine::LogLevel::Info:
				return spdlog::level::info;
			case fyuu_engine::LogLevel::Warning:
				return spdlog::level::warn;
			case fyuu_engine::LogLevel::Error:
				return spdlog::level::err;
			case fyuu_engine::LogLevel::Fatal:
				return spdlog::level::critical;
		}
		return spdlog::level::info;
	}

	/** @brief Copies a standard source location into spdlog's location fields. */
	spdlog::source_loc ToSpdlogLocation(std::source_location const& location) noexcept {
		return spdlog::source_loc{
		    location.file_name(),
		    static_cast<int>(location.line()),
		    location.function_name()
		};
	}

	/** @brief Creates the file sink and combines it with the shared console sink. */
	std::shared_ptr<spdlog::sinks::sink> CreateSink(
	    std::filesystem::path const& path,
	    std::size_t file_bytes,
	    std::size_t backups,
	    bool console
	) {
		if (path.empty()) {
			throw std::invalid_argument{"Log file path must not be empty"};
		}
		if (file_bytes == 0u) {
			throw std::invalid_argument{"Log file size must be positive"};
		}
		if (backups > spdlog::sinks::rotating_file_sink_mt::MaxFiles) {
			throw std::invalid_argument{"Too many log file backups"};
		}

		auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
		    path.string(),
		    file_bytes,
		    backups
		);
		file_sink->set_pattern(s_log_pattern);
		if (!console) {
			return file_sink;
		}

		auto sink = std::make_shared<spdlog::sinks::dist_sink_mt>();
		sink->add_sink(std::move(file_sink));
		sink->add_sink(ConsoleSink());
		return sink;
	}

	/** @brief Returns the stable suffix used in one Runtime channel name. */
	std::string_view LogSourceName(fyuu_engine::LogSource source) noexcept {
		switch (source) {
			case fyuu_engine::LogSource::Log:
				return "Log";
			case fyuu_engine::LogSource::Runtime:
				return "Runtime";
			case fyuu_engine::LogSource::RHI:
				return "RHI";
		}
		return "Unknown";
	}

	/** @brief Builds the unique spdlog logger name for a Runtime channel. */
	std::string MakeChannelName(std::size_t runtime_id, fyuu_engine::LogSource source) {
		std::string name = "fyuu.runtime.";
		name.append(std::to_string(runtime_id));
		name.push_back('.');
		name.append(LogSourceName(source));
		return name;
	}

	/** @brief Writes one engine record through spdlog's named logger registry. */
	void WriteRuntime(
	    std::size_t runtime_id,
	    fyuu_engine::LogSource source,
	    fyuu_engine::LogLevel level,
	    std::string_view message
	) noexcept {
		try {
			auto logger = spdlog::get(MakeChannelName(runtime_id, source));
			if (logger) {
				logger->log(ToSpdlogLevel(level), message);
			}
		} catch (...) {
		}
	}

} // namespace

namespace fyuu_engine::log {

	void RegisterChannel(std::size_t runtime_id, LogChannelOptions const& options) {
		if (options.source == LogSource::RHI) {
			throw std::invalid_argument{"RHI diagnostics must use RHISink"};
		}

		auto logger = std::make_shared<spdlog::logger>(
		    MakeChannelName(runtime_id, options.source),
		    CreateSink(options.path, options.file_bytes, options.backups, options.console)
		);
		logger->set_level(ToSpdlogLevel(options.minimum));
		logger->set_pattern(s_log_pattern);
		logger->flush_on(spdlog::level::err);
		spdlog::register_logger(std::move(logger));
	}

	void UnregisterRuntime(std::size_t runtime_id) noexcept {
		for (auto source : s_log_sources) {
			try {
				spdlog::drop(MakeChannelName(runtime_id, source));
			} catch (...) {
			}
		}
	}

	void Trace(std::size_t runtime_id, LogSource source, std::string_view message) noexcept {
		WriteRuntime(runtime_id, source, LogLevel::Trace, message);
	}

	void Debug(std::size_t runtime_id, LogSource source, std::string_view message) noexcept {
		WriteRuntime(runtime_id, source, LogLevel::Debug, message);
	}

	void Info(std::size_t runtime_id, LogSource source, std::string_view message) noexcept {
		WriteRuntime(runtime_id, source, LogLevel::Info, message);
	}

	void Warning(std::size_t runtime_id, LogSource source, std::string_view message) noexcept {
		WriteRuntime(runtime_id, source, LogLevel::Warning, message);
	}

	void Error(std::size_t runtime_id, LogSource source, std::string_view message) noexcept {
		WriteRuntime(runtime_id, source, LogLevel::Error, message);
	}

	void Fatal(std::size_t runtime_id, LogSource source, std::string_view message) noexcept {
		WriteRuntime(runtime_id, source, LogLevel::Fatal, message);
	}

	std::shared_ptr<spdlog::sinks::sink> CreateRHIOutput(LogChannelOptions const& options) {
		if (options.source != LogSource::RHI) {
			throw std::invalid_argument{"RHI output requires an RHI log channel"};
		}
		auto output = CreateSink(options.path, options.file_bytes, options.backups, options.console);
		output->set_level(ToSpdlogLevel(options.minimum));
		return output;
	}

	void RHISink::Write(
	    fyuu_rhi::log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) noexcept {
		if (!m_sink) {
			return;
		}
		auto const spdlog_level = ToSpdlogLevel(level);
		if (!m_sink->should_log(spdlog_level)) {
			return;
		}
		try {
			m_sink->log(
			    spdlog::details::log_msg{
			        ToSpdlogLocation(location),
			        m_name,
			        spdlog_level,
			        message
			    }
			);
		} catch (...) {
		}
	}

} // namespace fyuu_engine::log
