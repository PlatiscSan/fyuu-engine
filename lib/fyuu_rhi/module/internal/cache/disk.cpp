module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>
#include <functional>
#include <iterator>

#include <string>

#include <fstream>

#include <cstdint>

#include <chrono>

#include <atomic>
#include <thread>

#include <system_error>

#include <string_view>

#include <filesystem>

#include <ranges>
#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <boost/hash2/xxhash.hpp>
module fyuu_rhi:cache_disk;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

namespace {
	namespace fs = std::filesystem;

	struct CacheEntry {
		fs::path path;
		std::uintmax_t size = 0;
		fs::file_time_type last_modified;
		bool is_bundle = false;
	};

	constexpr auto s_check_cooldown = std::chrono::seconds(30);

	/** @brief Recognizes the lowercase 64-bit hash used for cache entry names. */
	bool IsHashName(fs::path const& name) {
		auto const& text = name.native();
		return text.size() == 16 && std::ranges::all_of(text, [](auto ch) {
			       return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
		       });
	}

	bool IsProgramDirectory(fs::path const& directory) {
		return directory.filename().native().starts_with(fs::path("shader-").native());
	}

	std::uintmax_t CalculateDirSize(fs::path const& dir) {
		std::uintmax_t size = 0;
		std::error_code ec;
		for (auto const& entry : fs::recursive_directory_iterator(dir, ec)) {
			if (ec) {
				break;
			}
			if (!entry.is_symlink() && entry.is_regular_file()) {
				size += entry.file_size();
			}
		}
		return size;
	}

	std::vector<CacheEntry> CollectEntries(fs::path const& root) {
		std::vector<CacheEntry> entries;
		if (root.empty() || !fs::exists(root)) {
			return entries;
		}
		std::error_code ec;
		/// @brief A shader variant is evicted together with its manifest and compiled modules.
		auto shaders_dir = root / "shaders";
		if (fs::is_directory(shaders_dir) && !fs::is_symlink(shaders_dir)) {
			for (
			    auto iterator = fs::recursive_directory_iterator(shaders_dir, ec);
			    iterator != fs::recursive_directory_iterator{};
			    iterator.increment(ec)
			) {
				if (ec) {
					break;
				}
				if (iterator.depth() == 2 && iterator->is_directory() && !iterator->is_symlink()) {
					iterator.disable_recursion_pending();
					if (!IsProgramDirectory(iterator->path().parent_path()) ||
					    !IsHashName(iterator->path().filename())) {
						continue;
					}
					entries.push_back(
					    {.path = iterator->path(),
						 .size = CalculateDirSize(iterator->path()),
						 .last_modified = iterator->last_write_time(),
						 .is_bundle = true}
					);
				}
			}
		}
		auto pipelines_dir = root / "pipelines";
		if (fs::is_directory(pipelines_dir) && !fs::is_symlink(pipelines_dir)) {
			for (
			    auto iterator = fs::recursive_directory_iterator(pipelines_dir, ec);
			    iterator != fs::recursive_directory_iterator{};
			    iterator.increment(ec)
			) {
				auto const& entry = *iterator;
				if (iterator.depth() >= 3) {
					iterator.disable_recursion_pending();
				}
				if (iterator.depth() < 2 ||
				    (iterator.depth() == 3 && !IsProgramDirectory(entry.path().parent_path()))) {
					continue;
				}
				if (!entry.is_symlink() && entry.is_regular_file() &&
				    entry.path().has_extension() && IsHashName(entry.path().stem())) {
					entries.push_back(
					    {.path = entry.path(),
						 .size = entry.file_size(),
						 .last_modified = entry.last_write_time(),
						 .is_bundle = false}
					);
				}
			}
		}
		return entries;
	}

} // namespace

namespace fyuu_rhi::cache {
	namespace fs = std::filesystem;

	/** @brief Restricts shader names to portable path components. */
	std::string PathName(std::string_view name) {
		std::string result = "shader-";
		std::ranges::transform(
		    name.substr(0u, 64u),
		    std::back_inserter(result),
		    [](char character) {
			    return (character >= 'a' && character <= 'z') ||
			            (character >= 'A' && character <= 'Z') ||
			            (character >= '0' && character <= '9') || character == '-' ||
			            character == '_' ?
			        character :
			        '_';
		    }
		);
		return result;
	}

	[[nodiscard]] std::vector<std::byte> ReadBytes(fs::path const& path) {
		std::ifstream input(path, std::ios::binary | std::ios::ate);
		if (!input) {
			return {};
		}
		auto size = input.tellg();
		if (size <= 0) {
			return {};
		}
		std::vector<std::byte> result(static_cast<std::size_t>(size));
		input.seekg(0);
		input.read(reinterpret_cast<char*>(result.data()), size);
		if (!input) {
			return {};
		}
		return result;
	}

	[[nodiscard]] bool WriteFileAtomically(fs::path const& path, std::span<std::byte const> data) {
		auto temporary = path;
		temporary += std::format(
		    ".tmp-{:x}-{:x}",
		    std::hash<std::thread::id>{}(std::this_thread::get_id()),
		    std::chrono::steady_clock::now().time_since_epoch().count()
		);
		{
			std::ofstream output(temporary, std::ios::binary | std::ios::noreplace);
			if (!output) {
				return false;
			}
			output.write(
			    reinterpret_cast<char const*>(data.data()),
			    static_cast<std::streamsize>(data.size())
			);
			output.close();
			if (!output) {
				std::error_code error;
				fs::remove(temporary, error);
				return false;
			}
		}
		std::error_code error;
		fs::rename(temporary, path, error);
#if defined(_WIN32)
		/// @brief An open stream can temporarily deny replacement of the destination on Windows.
		for (int retry = 0; retry < 3 && error == std::errc::permission_denied; ++retry) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			fs::rename(temporary, path, error);
		}
#endif // defined(_WIN32)
		if (error) {
			fs::remove(temporary, error);
			return false;
		}
		return true;
	}

	/** @brief Disk cache owned by a logical device, rooted in its instance directory. */
	class DiskCache {
		using Clock = std::chrono::steady_clock;
		using Tick = Clock::rep;
		fs::path m_root;
		alignas(std::atomic_ref<Tick>::required_alignment) Tick m_next_check{};

		/** @brief Evicts complete cache entries in order of last use. */
		void LazyCleanup() {
			constexpr std::size_t max_size = 500u * 1024u * 1024u;
			std::atomic_ref next{m_next_check};
			auto const now = Clock::now();
			auto deadline = next.load(std::memory_order_relaxed);
			if (now.time_since_epoch().count() < deadline ||
			    !next.compare_exchange_strong(
			        deadline, (now + s_check_cooldown).time_since_epoch().count(),
			        std::memory_order_relaxed
			    )) {
				return;
			}
			std::vector<CacheEntry> entries;
			try {
				entries = CollectEntries(m_root);
			} catch (fs::filesystem_error const& error) {
				if (error.code() == std::errc::no_such_file_or_directory) {
					return;
				}
				throw;
			}
			std::uintmax_t total = 0;
			for (auto const& e : entries) {
				total += e.size;
			}
			if (total <= max_size) {
				return;
			}

			std::ranges::sort(entries, std::less{}, &CacheEntry::last_modified);

			for (auto const& e : entries) {
				if (total <= max_size) {
					break;
				}
				std::error_code ec;
				if (fs::last_write_time(e.path, ec) != e.last_modified || ec) {
					continue;
				}
				auto const removed = e.is_bundle ? fs::remove_all(e.path, ec) : fs::remove(e.path, ec);
				if (!ec && removed) {
					total -= e.size;
				}
			}
		}

		static std::string HashName(std::string_view key) {
			boost::hash2::xxhash_64 hasher;
			hasher.update(key.data(), key.size());
			return std::format("{:016x}", hasher.result());
		}

		static void ValidateComponent(std::string_view component) {
			if (component.empty() ||
			    component.find_first_not_of(
			        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-"
			    ) != std::string_view::npos) {
				throw std::invalid_argument("Invalid cache path component");
			}
		}

	public:
		explicit DiskCache(fs::path const& root) : m_root(root) {
			if (m_root.empty()) {
				throw std::invalid_argument("A logical device requires a cache directory");
			}
		}

		/** @brief Resolve a pipeline file for whole-file reads or atomic publication. */
		template <class Operation>
		void WithPipelineFile(
		    std::string_view key,
		    std::string_view backend,
		    std::string_view kind,
		    std::string_view program_name,
		    Operation&& Access
		) {
			ValidateComponent(backend);
			ValidateComponent(kind);
			auto directory = m_root / "pipelines" / backend / kind;
			if (!program_name.empty()) {
				directory /= PathName(program_name);
			}
			auto filename = HashName(key);
			auto const dot = key.rfind('.');
			if (dot != std::string_view::npos && dot != 0) {
				ValidateComponent(key.substr(dot + 1));
				filename += key.substr(dot);
			} else {
				filename += ".bin";
			}
			auto const path = directory / filename;
			LazyCleanup();
			fs::create_directories(directory);
			std::error_code ignored;
			fs::last_write_time(path, fs::file_time_type::clock::now(), ignored);
			std::forward<Operation>(Access)(path);
		}

		/** @brief Resolve the directory shared by one shader variant. */
		template <class Operation>
		void WithShaderDirectory(
		    std::string_view key,
		    std::string_view backend,
		    std::string_view program_name,
		    Operation&& Access
		) {
			ValidateComponent(backend);
			auto const path = m_root / "shaders" / backend / PathName(program_name) / HashName(key);
			LazyCleanup();
			fs::create_directories(path);
			std::error_code ignored;
			fs::last_write_time(path, fs::file_time_type::clock::now(), ignored);
			std::forward<Operation>(Access)(path);
		}
	};
} // namespace fyuu_rhi::cache
