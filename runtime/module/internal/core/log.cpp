module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <utility>

#include <string>
#include <string_view>

#include <filesystem>

#include <source_location>

#include <format>
#endif // !defined(__cpp_lib_modules)

#include <spdlog/fwd.h>

module fyuu_engine:log;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :configuration;
import fyuu_rhi;

namespace fyuu_engine::log {

	/** @brief Forwards one Renderer's RHI diagnostics with explicitly supplied owner identities.
	 * @note Keep its address stable while bound to RHI, until native resource teardown completes.
	 */
	class RHISink final : public fyuu_rhi::log::Sink {
	private:
		std::shared_ptr<spdlog::sinks::sink> m_sink;
		std::string m_name; ///< Immutable Runtime and Renderer identity used as the spdlog record name.

	public:
		/** @brief Binds a shared output and immutable Runtime/Renderer identities; null output disables logging. */
		RHISink(
		    std::size_t runtime_id,
		    std::size_t renderer_id,
		    std::shared_ptr<spdlog::sinks::sink> const& output
		) : m_sink{output}, m_name{std::format("RHI Runtime={} Renderer={}", runtime_id, renderer_id)} {}

		RHISink(RHISink const&) = delete;
		RHISink& operator=(RHISink const&) = delete;
		RHISink(RHISink&&) noexcept = default;
		RHISink& operator=(RHISink&&) noexcept = default;

		/** @brief Routes an RHI record directly into the owned spdlog sink. */
		void Write(
		    fyuu_rhi::log::Level level,
		    std::string_view message,
		    std::source_location const&
		) noexcept override;
	};

	/** @brief Creates the Runtime's shared RHI output with severity filtering and bounded file rotation. */
	std::shared_ptr<spdlog::sinks::sink> CreateRHIOutput(LogChannelOptions const& options);

	/** @brief Registers one Runtime channel in spdlog's logger registry. */
	void RegisterChannel(std::size_t runtime_id, LogChannelOptions const& options);

	/** @brief Drops every registered channel belonging to one Runtime. */
	void UnregisterRuntime(std::size_t runtime_id) noexcept;

	/** @brief Writes a trace record through the Runtime channel logger. */
	void Trace(std::size_t runtime_id, LogSource source, std::string_view message) noexcept;

	/** @brief Writes a debug record through the Runtime channel logger. */
	void Debug(std::size_t runtime_id, LogSource source, std::string_view message) noexcept;

	/** @brief Writes an informational record through the Runtime channel logger. */
	void Info(std::size_t runtime_id, LogSource source, std::string_view message) noexcept;

	/** @brief Writes a warning record through the Runtime channel logger. */
	void Warning(std::size_t runtime_id, LogSource source, std::string_view message) noexcept;

	/** @brief Writes an error record through the Runtime channel logger. */
	void Error(std::size_t runtime_id, LogSource source, std::string_view message) noexcept;

	/** @brief Writes a fatal record through the Runtime channel logger. */
	void Fatal(std::size_t runtime_id, LogSource source, std::string_view message) noexcept;

	/** @brief Formats and writes a trace record. */
	template <class... Arguments>
	void Trace(
	    std::size_t runtime_id,
	    LogSource source,
	    std::format_string<Arguments...> format,
	    Arguments&&... arguments
	) noexcept {
		try {
			auto const message = std::format(format, std::forward<Arguments>(arguments)...);
			Trace(runtime_id, source, std::string_view{message});
		} catch (...) {
		}
	}

	/** @brief Formats and writes a debug record. */
	template <class... Arguments>
	void Debug(
	    std::size_t runtime_id,
	    LogSource source,
	    std::format_string<Arguments...> format,
	    Arguments&&... arguments
	) noexcept {
		try {
			auto const message = std::format(format, std::forward<Arguments>(arguments)...);
			Debug(runtime_id, source, std::string_view{message});
		} catch (...) {
		}
	}

	/** @brief Formats and writes an informational record. */
	template <class... Arguments>
	void Info(
	    std::size_t runtime_id,
	    LogSource source,
	    std::format_string<Arguments...> format,
	    Arguments&&... arguments
	) noexcept {
		try {
			auto const message = std::format(format, std::forward<Arguments>(arguments)...);
			Info(runtime_id, source, std::string_view{message});
		} catch (...) {
		}
	}

	/** @brief Formats and writes a warning record. */
	template <class... Arguments>
	void Warning(
	    std::size_t runtime_id,
	    LogSource source,
	    std::format_string<Arguments...> format,
	    Arguments&&... arguments
	) noexcept {
		try {
			auto const message = std::format(format, std::forward<Arguments>(arguments)...);
			Warning(runtime_id, source, std::string_view{message});
		} catch (...) {
		}
	}

	/** @brief Formats and writes an error record. */
	template <class... Arguments>
	void Error(
	    std::size_t runtime_id,
	    LogSource source,
	    std::format_string<Arguments...> format,
	    Arguments&&... arguments
	) noexcept {
		try {
			auto const message = std::format(format, std::forward<Arguments>(arguments)...);
			Error(runtime_id, source, std::string_view{message});
		} catch (...) {
		}
	}

	/** @brief Formats and writes a fatal record. */
	template <class... Arguments>
	void Fatal(
	    std::size_t runtime_id,
	    LogSource source,
	    std::format_string<Arguments...> format,
	    Arguments&&... arguments
	) noexcept {
		try {
			auto const message = std::format(format, std::forward<Arguments>(arguments)...);
			Fatal(runtime_id, source, std::string_view{message});
		} catch (...) {
		}
	}

} // namespace fyuu_engine::log
