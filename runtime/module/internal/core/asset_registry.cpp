module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <map>

#include <string>

#include <array>

#include <limits>

#include <cstdint>

#include <mutex>

#include <shared_mutex>

#include <optional>

#include <string_view>

#include <coroutine>

#include <filesystem>
#endif
#include <entt/entity/registry.hpp>
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <archive.h>
#include <archive_entry.h>

module fyuu_engine:asset_registry;
import :asset_package;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Accepts UTF-8 scalar sequences and rejects overlong encodings and surrogates. */
	bool IsValidUtf8(std::string_view text) noexcept {
		for (std::size_t index = 0; index < text.size();) {
			auto const first = static_cast<unsigned char>(text[index++]);
			if (first < 0x80u) {
				continue;
			}
			unsigned continuation = 0u;
			std::uint32_t code = 0u;
			std::uint32_t minimum = 0u;
			if (first >= 0xc2u && first <= 0xdfu) {
				continuation = 1u;
				code = first & 0x1fu;
				minimum = 0x80u;
			} else if (first >= 0xe0u && first <= 0xefu) {
				continuation = 2u;
				code = first & 0x0fu;
				minimum = 0x800u;
			} else if (first >= 0xf0u && first <= 0xf4u) {
				continuation = 3u;
				code = first & 0x07u;
				minimum = 0x10000u;
			} else {
				return false;
			}
			if (continuation > text.size() - index) {
				return false;
			}
			for (unsigned count = 0u; count < continuation; ++count) {
				auto const next = static_cast<unsigned char>(text[index++]);
				if ((next & 0xc0u) != 0x80u) {
					return false;
				}
				code = (code << 6u) | (next & 0x3fu);
			}
			if (code < minimum || code > 0x10ffffu || (code >= 0xd800u && code <= 0xdfffu)) {
				return false;
			}
		}
		return true;
	}
} // namespace

namespace fyuu_engine {
	enum class AssetEntity : std::uint64_t {};

	/** @brief Owns all the Runtime's asset components. The lock pins a component during use. */
	struct AssetRegistry {
		mutable std::shared_mutex mutex;
		entt::basic_registry<AssetEntity> entities;
		/** @brief Persists the package header and asset values. */
		void PersistPackage(
		    AssetEntity package,
		    AssetEntity include = entt::null,
		    AssetEntity exclude = entt::null
		);

		/** @brief Resolves a live component under the caller's registry lock. */
		template <class Component> Component& Require(AssetEntity entity) {
			auto* data = entities.try_get<Component>(entity);
			if (!data) {
				throw std::out_of_range{"Asset registration is no longer valid"};
			}
			return *data;
		}

		/** @brief Erases an asset and releases its compiled code after the registry lock. */
		template <class Component> void RetireAsset(AssetEntity entity) noexcept {
			using Script = typename decltype(std::declval<Component&>().script)::value_type;
			std::optional<Script> retired;
			std::lock_guard lock{mutex};
			if (auto* data = entities.try_get<Component>(entity); data && data->script) {
				retired.emplace(std::move(*data->script));
			}
			entities.destroy(entity);
		}
	};

	/** @brief Stores one package's destination path and admitted creation count. */
	struct AssetPackageData {
		static constexpr std::size_t page_size = 16;
		std::filesystem::path path;
		std::size_t pending = 0u;

		/** @brief Reads a validated package-relative file from this package. */
		std::string ReadSource(std::string_view relative_file_path) const {
			if (relative_file_path.empty() ||
			    relative_file_path.find('\0') != relative_file_path.npos ||
			    !IsValidUtf8(relative_file_path)) {
				throw std::invalid_argument{
				    "Source relative file path must be nonempty UTF-8 without null bytes"
				};
			}
			std::filesystem::path const relative{
			    std::u8string{relative_file_path.begin(), relative_file_path.end()}
			};
			if (relative.has_root_path()) {
				throw std::invalid_argument{"Source file path must be relative"};
			}
			for (auto const& component : relative) {
				if (component == "..") {
					throw std::invalid_argument{"Relative file path contains parent traversal"};
				}
			}
			auto const encoded_path = relative.generic_u8string();
			std::string package_path;
			package_path.reserve(encoded_path.size());
			for (auto const character : encoded_path) {
				package_path.push_back(static_cast<char>(character));
			}
			return ReadPackageFile(package_path);
		}

		/** @brief Reads one regular ZIP member from this package. */
		std::string ReadPackageFile(std::string_view name) const {
			std::optional<std::string> contents;
			VisitPackageFiles(
			    [name](std::string_view entry) { return entry == name; },
			    [&contents](std::string_view, std::string&& bytes) {
				    if (contents) {
					    throw std::invalid_argument{"Asset package contains a duplicate entry"};
				    }
				    contents.emplace(std::move(bytes));
			    }
			);
			if (!contents) {
				throw std::out_of_range{"Asset package entry was not found"};
			}
			return std::move(*contents);
		}

		/** @brief Visits matching ZIP files one at a time without buffering unrelated entries. */
		template <class Predicate, class Visitor>
		void VisitPackageFiles(Predicate const& Matches, Visitor const& Visit) const {
			std::unique_ptr<archive, decltype(&archive_read_free)> reader{
			    archive_read_new(),
			    archive_read_free
			};
			if (!reader || archive_read_support_format_zip(reader.get()) != ARCHIVE_OK ||
			    archive_read_support_filter_all(reader.get()) != ARCHIVE_OK) {
				throw std::runtime_error{"Cannot initialize asset package ZIP reader"};
			}
#if defined(_WIN32)
			if (archive_read_open_filename_w(reader.get(), path.c_str(), 64u * 1024u) != ARCHIVE_OK) {
#else
			if (archive_read_open_filename(reader.get(), path.c_str(), 64u * 1024u) != ARCHIVE_OK) {
#endif
				auto const* message = archive_error_string(reader.get());
				throw std::runtime_error{
				    std::string{"Cannot open asset package ZIP: "} +
				    (message ? message : "unknown error")
				};
			}
			archive_entry* entry = nullptr;
			for (;;) {
				auto const status = archive_read_next_header(reader.get(), &entry);
				if (status == ARCHIVE_EOF) {
					break;
				}
				if (status != ARCHIVE_OK) {
					auto const* message = archive_error_string(reader.get());
					throw std::runtime_error{
					    std::string{"Cannot read asset package entry: "} +
					    (message ? message : "unknown error")
					};
				}
				auto const* entry_name = archive_entry_pathname(entry);
				if (!entry_name) {
					throw std::invalid_argument{"Asset package contains an unsupported entry type"};
				}
				if (!Matches(std::string_view{entry_name}) || archive_entry_filetype(entry) == AE_IFDIR) {
					archive_read_data_skip(reader.get());
					continue;
				}
				if (archive_entry_filetype(entry) != AE_IFREG) {
					throw std::invalid_argument{"Asset package contains an unsupported entry type"};
				}
				std::string contents;
				std::array<char, 16384u> buffer;
				for (;;) {
					auto const count = archive_read_data(reader.get(), buffer.data(), buffer.size());
					if (count == 0) {
						break;
					}
					if (count < 0) {
						auto const* message = archive_error_string(reader.get());
						throw std::runtime_error{
						    std::string{"Cannot read asset package entry data: "} +
						    (message ? message : "unknown error")
						};
					}
					contents.append(buffer.data(), static_cast<std::size_t>(count));
				}
				Visit(std::string_view{entry_name}, std::move(contents));
			}
		}
	};

	/** @brief Owns creation notifications independently of the queue and of the observing awaitable. */
	struct AssetRequests {
		struct Completion {
			std::exception_ptr failure;
			std::optional<Asset> asset;
			std::coroutine_handle<> Continuation{};
			bool done = false;
			bool detached = false;
		};

		std::mutex mutex;
		std::map<std::uint64_t, Completion> records;
		std::uint64_t next_id = 1u;

		/** @brief Creates a notification and a unique name suffix for the script module. */
		std::uint64_t Begin() {
			std::lock_guard lock{mutex};
			if (next_id == std::numeric_limits<std::uint64_t>::max()) {
				throw std::overflow_error{"Asset creation identifiers exhausted"};
			}
			auto const id = next_id++;
			records.try_emplace(id);
			return id;
		}

		/** @brief Publishes completion, or reclaims a record whose awaitable was discarded. */
		std::coroutine_handle<> Finish(
		    std::uint64_t id,
		    std::optional<Asset>&& asset,
		    std::exception_ptr failure
		) {
			std::lock_guard lock{mutex};
			auto const found = records.find(id);
			auto& record = found->second;
			if (record.detached) {
				records.erase(found);
				return {};
			}
			record.failure = std::move(failure);
			record.asset = std::move(asset);
			record.done = true;
			return std::exchange(record.Continuation, {});
		}
	};
} // namespace fyuu_engine
