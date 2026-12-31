module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstdlib>
#include <stdexcept>

#include <string>

#include <initializer_list>

#include <string_view>

#include <filesystem>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <windows.h>
#endif // defined(_WIN32)

module fyuu_rhi:cache_directory;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :instance;

namespace fs = std::filesystem;

namespace {
	/** @brief Selects the platform cache root when the host supplies none. */
	fs::path DefaultCacheRoot() {
#if defined(__EMSCRIPTEN__)
		return "/cache";
#elif defined(__ANDROID__)
		throw std::invalid_argument("Android RHI cache root must not be empty");
#else
#if defined(_WIN32)
		auto const required = GetEnvironmentVariable(TEXT("LOCALAPPDATA"), nullptr, 0);
		if (required != 0) {
			std::basic_string<TCHAR> value(required, TCHAR{});
			auto const copied =
			    GetEnvironmentVariable(TEXT("LOCALAPPDATA"), value.data(), required);
			if (copied == 0 || copied >= required) {
				throw std::runtime_error("Cannot read LOCALAPPDATA for the RHI cache");
			}
			value.resize(copied);
			return fs::path(value);
		}
#elif defined(__linux__)
		if (auto const* root = std::getenv("XDG_CACHE_HOME"); root && *root) {
			return root;
		}
		if (auto const* home = std::getenv("HOME"); home && *home) {
			return fs::path(home) / ".cache";
		}
#elif defined(__APPLE__)
		if (auto const* home = std::getenv("HOME"); home && *home) {
			return fs::path(home) / "Library/Caches";
		}
#endif // defined(_WIN32)
		return "./cache";
#endif // defined(__EMSCRIPTEN__)
	}
} // namespace

namespace fyuu_rhi::cache {
	/** @brief Creates the instance directory shared by all versions of the engine and application. */
	fs::path PrepareCacheDirectory(fyuu_rhi::InstanceDescriptor const& descriptor) {
		auto directory = descriptor.cache_root.empty() ? DefaultCacheRoot() : descriptor.cache_root;
		for (auto name : {descriptor.engine_name, descriptor.application_name}) {
			if (name.empty()) {
				continue;
			}
			fs::path component{std::u8string(name.begin(), name.end())};
			if (component.has_root_path() || component.has_parent_path() || name == "." ||
			    name == ".." || name.find('\0') != std::string_view::npos) {
				throw std::invalid_argument(
				    "Engine and application names must be single directory names"
				);
			}
			directory /= component;
		}
		directory = fs::absolute(directory).lexically_normal();
#if defined(_WIN32)
		auto const& native = directory.native();
		if (!native.starts_with(L"\\\\?\\")) {
			directory = native.starts_with(L"\\\\") ? fs::path(L"\\\\?\\UNC\\" + native.substr(2)) :
			                                          fs::path(L"\\\\?\\" + native);
		}
#endif // defined(_WIN32)
		fs::create_directories(directory);
		return directory;
	}
} // namespace fyuu_rhi::cache
