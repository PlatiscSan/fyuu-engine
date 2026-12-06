module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstdint>
#include <atomic>

#include <string_view>
#if defined(__ANDROID__)
#include <filesystem>
#endif

#include <source_location>
#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:core;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

export namespace fyuu_rhi {

	namespace log {

		/// Severity of a log record. Mirrors fyuu_engine::LogLevel.
		enum class Level {
			Debug,
			Info,
			Warning,
			Error,
			Fatal
		};
	
		/**
		 * @brief Application-owned synchronous diagnostic destination.
		 *
		 * The Sink passed to an Instance constructor must remain alive while that
		 * instance is in use.
		 * Write() may be invoked from command recording and completion threads.
		 */
		class Sink {
		public:
			virtual ~Sink() noexcept = default;
			virtual void Write(
				Level level, 
				std::string_view msg, 
				std::source_location const& loc = std::source_location::current()
			) noexcept = 0;
		};

	}

	/// Rendering API implemented by an Instance.
	enum class Backend : std::uint8_t {
		Unknown,
		Vulkan,
		OpenGL,
		DirectX12,
		Metal,
		WebGPU,
	};

	/// Four-component application or engine version embedded in backend metadata.
	struct Version {
		std::uint8_t variant;
		std::uint8_t major;
		std::uint8_t minor;
		std::uint8_t patch;
	};

} // namespace fyuu_rhi
