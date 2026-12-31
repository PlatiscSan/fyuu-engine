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
	 	 * Severity of a log record.
		 * \~chinese
	 	 * 日志记录的严重级别。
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
		 * @brief Application-owned synchronous diagnostic destination.
		 *
		 * The Sink passed to an Instance constructor must remain alive while that
		 * instance is in use.
		 * Write() may be invoked from command recording and completion threads.
		 * \~chinese
		 * @brief 应用拥有的同步诊断接收器。传给 Instance 构造函数的 Sink 必须在实例使用期间保持有效。命令录制线程和完成处理线程均可能调用 Write()。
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
