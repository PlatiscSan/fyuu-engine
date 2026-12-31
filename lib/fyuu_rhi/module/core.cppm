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

		/**
		 * \~english
		 * @brief Indicates how serious a log message is.
		 * \~chinese
		 * @brief 表示日志消息的严重程度。
		 * \~
		 */
		enum class Level {
			Debug,
			Info,
			Warning,
			Error,
			Fatal
		};
	
		/**
		 * \~english
		 * @brief Receives log messages from the instance or device.
		 * The application owns the sink. Recording and completion threads can call Write()
		 * at the same time, so protect any data they share.
		 * \~chinese
		 * @brief 接收实例或设备发出的日志消息。
		 * 应用负责管理接收器的生命周期。录制线程和完成线程可能同时调用 Write()，
		 * 如果它们共用一份日志缓冲区，请在写入时保护这份数据。
		 * \~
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

	/**
	 * \~english
	 * Rendering API implemented by an Instance.
	 * \~chinese
	 * Instance 使用的渲染 API。
	 * \~
	 */
	enum class Backend : std::uint8_t {
		Default,
		Vulkan,
		OpenGL,
		DirectX12,
		Metal,
		WebGPU,
	};

	/**
	 * \~english
	 * Four-component application or engine version embedded in backend metadata.
	 * \~chinese
	 * 写入后端元数据的四段式应用或引擎版本号。
	 * \~
	 */
	struct Version {
		std::uint8_t variant;
		std::uint8_t major;
		std::uint8_t minor;
		std::uint8_t patch;
	};

} // namespace fyuu_rhi
