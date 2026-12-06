module;
#include <version>
#if defined(_MSC_VER) || defined(__STDC_LIB_EXT1__)
#include <stdlib.h>
#endif // defined(_MSC_VER) || defined(__STDC_LIB_EXT1__)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <cstdlib>
#include <stdexcept>
#include <utility>
#include <vector>
#include <algorithm>
#include <functional>
#include <iterator>
#include <string>
#include <fstream>

#include <chrono>
#include <atomic>
#include <mutex>
#include <thread>

#include <string_view>
#include <filesystem>

#include <source_location>
#include <ranges>
#include <span>
#include <format>
#endif // !defined(__cpp_lib_modules)
#include <boost/hash2/xxhash.hpp>
module fyuu_rhi:cache;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :log;

namespace fs = std::filesystem;

namespace fyuu_rhi::cache {
	/** @brief Cache root and eviction policy owned by one RHI instance. */
	struct Cache {
		fs::path root;
		std::atomic_size_t max_size_bytes{500u * 1024 * 1024};
		/// @brief Last eviction check; mutable so const path queries can throttle cleanup.
		mutable std::chrono::steady_clock::time_point last_check{};
		/// @brief Identity the cache root was derived from; backends report it natively.
		std::string application_name;
		Version application_version{};
		std::string engine_name;
		Version engine_version{};

		/** @brief Resolves and creates this cache root from the identity already stored. */
		void Setup();

		/** @brief Returns this instance's pipeline cache path, creating its directory. */
		fs::path GetCacheFilePath(
		    std::string_view key,
		    std::string_view backend,
		    std::string_view kind,
		    std::string_view program_name = {}
		) const;

		/** @brief Returns this instance's shader cache directory, creating it. */
		fs::path GetCacheDirectory(
		    std::string_view key,
		    std::string_view backend,
		    std::string_view program_name
		) const;

		/** @brief Replaces the eviction limit this instance enforces. */
		void SetMaxCacheSize(std::size_t max_bytes);

		/** @brief Evicts least recently used files when this instance's limit is exceeded. */
		void LazyCleanup() const;
	};

	/** @brief Releases a cache slot when its owning handle is destroyed. */
	struct CacheDeleter {
		void operator()(Cache* cache) const noexcept;
	};

	/** @brief Owning handle to one instance's cache, which lives in a stable slot. */
	using CacheHandle = std::unique_ptr<Cache, CacheDeleter>;

	/** @brief Builds one instance's cache and returns an owning handle. */
	CacheHandle Create(
	    std::string_view app_name,
	    Version const& app_ver,
	    std::string_view engine_name,
	    Version const& engine_ver,
	    fs::path const& root
	);
} // namespace fyuu_rhi::cache

namespace {

	using namespace fyuu_rhi;

	struct CacheEntry {
		fs::path path;
		std::size_t size = 0;
		fs::file_time_type last_modified;
		bool is_bundle = false;
	};

	std::mutex s_cleanup_mutex;
	std::mutex s_file_mutex;
	constexpr auto CHECK_COOLDOWN = std::chrono::seconds(30);

	std::size_t CalculateDirSize(fs::path const& dir) {
		std::size_t size = 0;
		std::error_code ec;
		for (auto const& entry : fs::recursive_directory_iterator(dir, ec)) {
			if (ec) {
				break;
			}
			if (entry.is_regular_file()) {
				size += entry.file_size();
			}
		}
		return size;
	}
	std::vector<CacheEntry> CollectEntries(fyuu_rhi::cache::Cache const& cache) {
		std::vector<CacheEntry> entries;
		if (cache.root.empty() || !fs::exists(cache.root)) {
			return entries;
		}
		std::error_code ec;
		for (auto const& entry : fs::directory_iterator(cache.root, ec)) {
			if (ec) {
				break;
			}
			if (!entry.is_regular_file()) {
				continue;
			}
			entries.push_back(
			    {.path = entry.path(),
				 .size = entry.file_size(),
				 .last_modified = entry.last_write_time(),
				 .is_bundle = false}
			);
		}
		auto bundles_dir = cache.root / "bundles";
		if (fs::exists(bundles_dir)) {
			for (auto const& entry : fs::directory_iterator(bundles_dir, ec)) {
				if (ec) {
					break;
				}
				if (!entry.is_directory()) {
					continue;
				}
				entries.push_back(
				    {.path = entry.path(),
					 .size = CalculateDirSize(entry.path()),
					 .last_modified = entry.last_write_time(),
					 .is_bundle = true}
				);
			}
		}
		// Evict complete variants, not backend/program directories or individual
		// manifest files. Legacy bundles remain included in the same size budget.
		auto shaders_dir = cache.root / "shaders";
		if (fs::exists(shaders_dir)) {
			for (
			    auto iterator = fs::recursive_directory_iterator(shaders_dir, ec);
			    iterator != fs::recursive_directory_iterator{};
			    iterator.increment(ec)
			) {
				if (ec) {
					break;
				}
				if (iterator.depth() == 2 && iterator->is_directory()) {
					iterator.disable_recursion_pending();
					entries.push_back(
					    {.path = iterator->path(),
						 .size = CalculateDirSize(iterator->path()),
						 .last_modified = iterator->last_write_time(),
						 .is_bundle = true}
					);
				}
			}
		}
		auto pipelines_dir = cache.root / "pipelines";
		if (fs::exists(pipelines_dir)) {
			for (auto const& entry : fs::recursive_directory_iterator(pipelines_dir, ec)) {
				if (ec) {
					break;
				}
				if (entry.is_regular_file()) {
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

	void LazyCleanup(fyuu_rhi::cache::Cache const& cache) {
		std::size_t max_size = cache.max_size_bytes.load(std::memory_order_relaxed);
		if (max_size == 0) {
			return;
		}
		std::unique_lock lock(s_cleanup_mutex, std::try_to_lock);
		if (!lock.owns_lock()) {
			return;
		}

		auto now = std::chrono::steady_clock::now();
		if (now - cache.last_check < CHECK_COOLDOWN) {
			return;
		}
		cache.last_check = now;

		auto entries = CollectEntries(cache);
		std::size_t total = 0;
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
			e.is_bundle ? fs::remove_all(e.path, ec) : fs::remove(e.path, ec);
			if (!ec) {
				total -= e.size;
			}
		}
	}

	fs::path BuildSubdirectory(
	    std::string_view app_name,
	    Version const& app_ver,
	    std::string_view engine_name,
	    Version const& engine_ver
	) {
		std::string subdir = std::format(
		    "{}/v{}_{}_{}/{}/v{}_{}_{}",
		    engine_name,
		    engine_ver.major,
		    engine_ver.minor,
		    engine_ver.patch,
		    app_name,
		    app_ver.major,
		    app_ver.minor,
		    app_ver.patch
		);
		return {subdir};
	}

} // namespace

namespace fyuu_rhi::cache {
	std::vector<std::byte> ReadFile(fs::path const& path) {
		std::unique_lock<std::mutex> lock(s_file_mutex);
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

	bool WriteFileAtomically(fs::path const& path, std::span<std::byte const> data) {
		std::unique_lock<std::mutex> lock(s_file_mutex);
		auto temporary = path;
		temporary +=
		    std::format(".tmp-{:x}", std::hash<std::thread::id>{}(std::this_thread::get_id()));
		{
			std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
			output.write(
			    reinterpret_cast<char const*>(data.data()),
			    static_cast<std::streamsize>(data.size())
			);
			if (!output) {
				std::error_code error;
				fs::remove(temporary, error);
				return false;
			}
		}
		std::error_code error;
		fs::remove(path, error);
		error.clear();
		fs::rename(temporary, path, error);
		if (error) {
			fs::remove(temporary, error);
			return false;
		}
		return true;
	}

	/** @brief Resolves and creates this instance's cache root from its identity and optional root. */
	/** @brief Resolves and creates this cache root from the identity already stored.
	 * @note @ref root holds the caller's explicit root on entry and the resolved root on exit.
	 */
	void Cache::Setup() {
		fs::path cache_root;
		if (!root.empty()) {
			cache_root = root;
		} else {
#if defined(__EMSCRIPTEN__)
			/** @brief Use the browser virtual filesystem, without native environment paths.
		 * @note Persistence requires the host to mount and synchronize IDBFS.
		 */
			cache_root = "/cache";
#elif defined(_WIN32)
#if defined(_MSC_VER) || defined(__STDC_LIB_EXT1__)
			std::size_t required_size = 0u;
			std::string local_appdata;
			errno_t err = getenv_s(&required_size, nullptr, 0, "LOCALAPPDATA");
			if (err == 0 && required_size > 0u) {
				local_appdata.resize(required_size);
				err = getenv_s(&required_size, local_appdata.data(), required_size, "LOCALAPPDATA");
				cache_root = local_appdata;
			} else {
				cache_root = "./cache";
			}
#else
			char const* local_appdata = std::getenv("LOCALAPPDATA");
			if (local_appdata) {
				cache_root = local_appdata;
			} else {
				cache_root = "./cache";
			}
#endif // defined(_MSC_VER) || defined(__STDC_LIB_EXT1__)
#elif defined(__linux__) && !defined(__ANDROID__)
#if defined(__STDC_LIB_EXT1__)
			std::size_t required_size = 0u;
			std::string xdg_cache_home;
			errno_t err = getenv_s(&required_size, nullptr, 0, "XDG_CACHE_HOME");
			if (err == 0 && required_size > 0u) {
				xdg_cache_home.resize(required_size);
				err = getenv_s(
				    &required_size,
				    xdg_cache_home.data(),
				    required_size,
				    "XDG_CACHE_HOME"
				);
				cache_root = xdg_cache_home;
			} else {
				errno_t err = getenv_s(&required_size, nullptr, 0, "HOME");
				if (err == 0 && required_size > 0u) {
					std::string home;
					home.resize(required_size);
					err = getenv_s(&required_size, home.data(), required_size, "HOME");
					cache_root = home / ".cache";
				} else {
					cache_root = "./cache";
				}
			}
#else
			char const* xdg_cache_home = std::getenv("XDG_CACHE_HOME");
			if (xdg_cache_home) {
				cache_root = xdg_cache_home;
			} else {
				char const* home = std::getenv("HOME");
				if (home) {
					cache_root = home;
					cache_root /= ".cache";
				} else {
					cache_root = "./cache";
				}
			}
#endif // defined(__STDC_LIB_EXT1__)
#elif defined(__ANDROID__)
			if (root.empty()) {
				throw std::invalid_argument("Android RHI cache root must not be empty");
			}
			cache_root = root;
#elif defined(__APPLE__)
#if defined(__STDC_LIB_EXT1__)
			std::size_t required_size = 0u;
			std::string home;
			errno_t err = getenv_s(&required_size, nullptr, 0, "HOME");
			if (err == 0 && required_size > 0u) {
				std::string home;
				home.resize(required_size);
				err = getenv_s(&required_size, home.data(), required_size, "HOME");
				cache_root = home;
				cache_root /= "Library/Caches";
			} else {
				cache_root = "./cache";
			}
#else
			char const* home = std::getenv("HOME");
			if (home) {
				cache_root = home;
				cache_root /= "Library/Caches";
			} else {
				cache_root = "./cache";
			}
#endif // defined(__STDC_LIB_EXT1__)
#endif // defined(_WIN32)
		}
		cache_root /=
		    BuildSubdirectory(application_name, application_version, engine_name, engine_version);
#if defined(_WIN32)
		/**
		 * @brief Preserve the cache layout while allowing paths beyond MAX_PATH.
		 * @note Extended paths must be absolute and normalized; UNC roots use the UNC prefix.
		 */
		auto native_root = fs::absolute(cache_root).lexically_normal().native();
		if (!native_root.starts_with(L"\\\\?\\")) {
			cache_root = native_root.starts_with(L"\\\\") ?
			    fs::path(L"\\\\?\\UNC\\" + native_root.substr(2u)) :
			    fs::path(L"\\\\?\\" + native_root);
		}
#endif // defined(_WIN32)
		fs::create_directories(cache_root);
		root = std::move(cache_root);
		last_check = {};
	}

	std::string PathName(std::string_view name);

	fs::path Cache::GetCacheFilePath(
	    std::string_view key,
	    std::string_view backend,
	    std::string_view kind,
	    std::string_view program_name
	) const {

		LazyCleanup();

		auto dot_pos = key.rfind('.');
		std::string_view ext = dot_pos != std::string_view::npos && dot_pos != 0 ?
		    key.substr(dot_pos) :
		    std::string_view{};
		boost::hash2::xxhash_64 hasher;
		hasher.update(key.data(), key.size());
		std::uint64_t hash = hasher.result();
		std::string filename = std::format("{:016x}", hash);
		filename += ext.empty() ? ".bin" : ext;
		auto directory = root / "pipelines" / backend / kind;
		if (!program_name.empty()) {
			directory /= PathName(program_name);
		}
		fs::create_directories(directory);
		auto path = directory / filename;

		std::error_code ec;
		if (fs::exists(path, ec)) {
			fs::last_write_time(path, std::chrono::file_clock::now(), ec);
		}

		return path;
	}

	// Prefix avoids Windows reserved device names and dot-only components.
	// Restrict names to portable ASCII; the full original name stays in manifest.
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

	fs::path Cache::GetCacheDirectory(
	    std::string_view key,
	    std::string_view backend,
	    std::string_view program_name
	) const {

		LazyCleanup();

		boost::hash2::xxhash_64 hasher;
		hasher.update(key.data(), key.size());
		std::uint64_t hash = hasher.result();
		std::string dirname = std::format("{:016x}", hash);
		fs::path dir = root / "shaders" / backend / PathName(program_name) / dirname;
		fs::create_directories(dir);

		std::error_code ec;
		fs::last_write_time(dir, std::chrono::file_clock::now(), ec);

		return dir;
	}

	void Cache::SetMaxCacheSize(std::size_t max_bytes) {
		max_size_bytes.store(max_bytes, std::memory_order::relaxed);
	}

	/** @brief Evicts this instance's least recently used entries when its limit is exceeded. */
	void Cache::LazyCleanup() const {
		::LazyCleanup(*this);
	}

	/** @brief One page of cache slots; addresses stay stable because pages never relocate. */
	namespace {
		struct Slot {
			fyuu_rhi::cache::Cache cache;
			bool used = false;
		};

		struct CachePage {
			std::array<Slot, 4u> slots{};
			std::unique_ptr<CachePage> next;
		};

		/** @brief Intrusive page chain; a free slot is one no instance holds. */
		struct CacheTable {
			std::mutex mutex;
			std::unique_ptr<CachePage> head;

			/** @brief Returns the first free slot, appending a page when every slot is taken.
			 * @note Callers serialize through @ref mutex.
			 */
			Slot* Take() {
				CachePage* last = nullptr;
				for (auto* page = head.get(); page; page = page->next.get()) {
					for (auto& slot : page->slots) {
						if (!slot.used) {
							return &slot;
						}
					}
					last = page;
				}
				auto appended = std::make_unique<CachePage>();
				auto* fresh = appended.get();
				if (last) {
					last->next = std::move(appended);
				} else {
					head = std::move(appended);
				}
				return &fresh->slots[0u];
			}
		} s_caches;

	} // namespace

	CacheHandle Create(
	    std::string_view app_name,
	    Version const& app_ver,
	    std::string_view engine_name,
	    Version const& engine_ver,
	    fs::path const& root
	) {
		std::lock_guard lock(s_caches.mutex);
		auto* slot = s_caches.Take();
		slot->used = true;
		slot->cache.root = root;
		slot->cache.application_name = std::string(app_name);
		slot->cache.application_version = app_ver;
		slot->cache.engine_name = std::string(engine_name);
		slot->cache.engine_version = engine_ver;
		slot->cache.Setup();
		return CacheHandle{&slot->cache};
	}

	void CacheDeleter::operator()(Cache* cache) const noexcept {
		if (!cache) {
			return;
		}
		std::lock_guard lock(s_caches.mutex);
		for (auto* page = s_caches.head.get(); page; page = page->next.get()) {
			for (auto& slot : page->slots) {
				if (&slot.cache == cache) {
					slot.used = false;
					return;
				}
			}
		}
	}
} // namespace fyuu_rhi::cache
