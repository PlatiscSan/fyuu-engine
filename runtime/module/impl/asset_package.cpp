module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <string>

#include <fstream>
#include <ios>

#include <cstdint>

#include <array>

#include <atomic>

#include <mutex>

#include <system_error>

#include <shared_mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <span>

#include <format>

#include <coroutine>
#endif

#include <boost/scope/scope_exit.hpp>
#include <entt/entity/registry.hpp>
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <archive.h>
#include <archive_entry.h>
#include <nlohmann/json.hpp>
#include <oneapi/tbb/task_arena.h>

module fyuu_engine;
import :asset_package;
import :asset_registry;
import :asset_data;
import :resource_tasks;
import :runtime_impl;
import :script_runtime;
import :script_types;
import :script_values;
import :log;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Rejects names that cannot identify an asset. */
	void ValidateAssetName(std::string_view name);

	/** @brief Borrows asset fields and runtime definitions during one archive write. */
	struct PackageValue {
		std::string path;
		fyuu_engine::AssetData const* asset;
	};

	/** @brief Converts an asset result to a CBOR data model, retaining byte strings and key types. */
	nlohmann::json EncodeStoredValue(fyuu_engine::Value const& value, std::size_t depth = 0u);

	/** @brief Returns the libarchive diagnostic associated with a failed operation. */
	std::runtime_error ArchiveFailure(archive* reader, std::string_view operation) {
		return std::runtime_error{
		    std::string{operation} + ": " +
		    (reader && archive_error_string(reader) ? archive_error_string(reader) :
			                                          "unknown error")
		};
	}

	/** @brief Opens an archive through the platform's native path encoding. */
	int OpenPackageReader(archive* reader, std::filesystem::path const& path) {
#if defined(_WIN32)
		return archive_read_open_filename_w(reader, path.c_str(), 64u * 1024u);
#else
		return archive_read_open_filename(reader, path.c_str(), 64u * 1024u);
#endif
	}

	/** @brief Opens an archive writer through the platform's native path encoding. */
	int OpenPackageWriter(archive* writer, std::filesystem::path const& path) {
#if defined(_WIN32)
		return archive_write_open_filename_w(writer, path.c_str());
#else
		return archive_write_open_filename(writer, path.c_str());
#endif
	}

	/** @brief Writes one regular file entry to an open ZIP archive. */
	void WritePackageEntry(
	    archive* writer,
	    std::string const& path,
	    std::span<std::byte const> contents
	) {
		std::unique_ptr<archive_entry, decltype(&archive_entry_free)> entry{
		    archive_entry_new(),
		    archive_entry_free
		};
		archive_entry_set_pathname(entry.get(), path.c_str());
		archive_entry_set_filetype(entry.get(), AE_IFREG);
		archive_entry_set_perm(entry.get(), 0644);
		archive_entry_set_size(entry.get(), static_cast<la_int64_t>(contents.size()));
		if (archive_write_header(writer, entry.get()) != ARCHIVE_OK) {
			throw ArchiveFailure(writer, "Cannot write asset package entry header");
		}
		std::size_t offset = 0u;
		while (offset < contents.size()) {
			auto const written = archive_write_data(
			    writer,
			    contents.data() + offset,
			    contents.size() - offset
			);
			if (written <= 0) {
				throw ArchiveFailure(writer, "Cannot write asset package entry data");
			}
			offset += static_cast<std::size_t>(written);
		}
	}

	/** @brief Streams retained ZIP members into a temporary archive before atomic replacement. */
	void RewritePackageFiles(
	    std::filesystem::path const& path,
	    std::span<PackageValue const> values
	) {
		static std::atomic_size_t s_write_id{1u};
		auto const suffix = std::to_string(s_write_id.fetch_add(1u));
		auto temporary = path;
		temporary += std::filesystem::path{".tmp." + suffix};
		{
			std::ofstream reservation{temporary, std::ios::binary | std::ios::noreplace};
			if (!reservation) {
				throw std::runtime_error{"Cannot reserve temporary asset package ZIP"};
			}
		}
		boost::scope::scope_exit RemoveTemporary{[&]() noexcept {
			std::error_code ignored;
			std::filesystem::remove(temporary, ignored);
		}};
		std::unique_ptr<archive, decltype(&archive_write_free)> writer{
		    archive_write_new(),
		    archive_write_free
		};
		if (!writer || archive_write_set_format_zip(writer.get()) != ARCHIVE_OK ||
		    archive_write_set_format_option(writer.get(), "zip", "compression", "deflate") !=
		        ARCHIVE_OK ||
		    OpenPackageWriter(writer.get(), temporary) != ARCHIVE_OK) {
			throw ArchiveFailure(writer.get(), "Cannot create asset package ZIP");
		}
		if (std::filesystem::exists(path)) {
			std::unique_ptr<archive, decltype(&archive_read_free)> reader{
			    archive_read_new(),
			    archive_read_free
			};
			if (!reader || archive_read_support_format_zip(reader.get()) != ARCHIVE_OK ||
			    archive_read_support_filter_all(reader.get()) != ARCHIVE_OK ||
			    OpenPackageReader(reader.get(), path) != ARCHIVE_OK) {
				throw ArchiveFailure(reader.get(), "Cannot open asset package ZIP for update");
			}
			archive_entry* source_entry = nullptr;
			for (;;) {
				auto const status = archive_read_next_header(reader.get(), &source_entry);
				if (status == ARCHIVE_EOF) {
					break;
				}
				if (status != ARCHIVE_OK) {
					throw ArchiveFailure(
					    reader.get(),
					    "Cannot read asset package entry for update"
					);
				}
				auto const* source_name = archive_entry_pathname(source_entry);
				if (!source_name || archive_entry_filetype(source_entry) == AE_IFDIR) {
					archive_read_data_skip(reader.get());
					continue;
				}
				if (archive_entry_filetype(source_entry) != AE_IFREG) {
					throw std::invalid_argument{"Asset package contains an unsupported entry type"};
				}
			std::string_view const member{source_name};
			if (member == "manifest.yaml" || member.starts_with(fyuu_engine::s_asset_data_prefix)) {
					archive_read_data_skip(reader.get());
					continue;
				}
				std::unique_ptr<archive_entry, decltype(&archive_entry_free)> copy{
				    archive_entry_clone(source_entry),
				    archive_entry_free
				};
				if (!copy || archive_write_header(writer.get(), copy.get()) != ARCHIVE_OK) {
					throw ArchiveFailure(writer.get(), "Cannot copy asset package entry header");
				}
				std::array<char, 16384u> buffer;
				for (;;) {
					auto const count =
					    archive_read_data(reader.get(), buffer.data(), buffer.size());
					if (count == 0) {
						break;
					}
					if (count < 0) {
						throw ArchiveFailure(reader.get(), "Cannot read asset package entry data");
					}
					la_ssize_t offset = 0;
					while (offset < count) {
						auto const written = archive_write_data(
						    writer.get(),
						    buffer.data() + offset,
						    static_cast<std::size_t>(count - offset)
						);
						if (written <= 0) {
							throw ArchiveFailure(
							    writer.get(),
							    "Cannot copy asset package entry data"
							);
						}
						offset += written;
					}
				}
			}
		}
		auto const manifest = std::format(
		    "format: fyuu-asset-package\nversion: {}\n", fyuu_engine::s_asset_package_version
		);
		WritePackageEntry(writer.get(), "manifest.yaml", std::as_bytes(std::span{manifest}));
		for (auto const& entry : values) {
			using Json = nlohmann::json;
			Json asset{{"fields", EncodeStoredValue(entry.asset->value)}, {"functions", nullptr}};
			if (auto const& functions = entry.asset->script; functions) {
				auto const& source = functions->definitions.source;
				asset["functions"] = {
				    {"language", functions->Language() == fyuu_engine::ScriptLanguage::Lua ? "lua" : "as"},
				    {"source", Json::binary(std::vector<std::uint8_t>(source.begin(), source.end()))}
				};
				auto const& exports = functions->definitions.exports;
				if (!exports.empty()) {
					auto named = Json::array();
					for (auto const& function : exports) {
						named.push_back(Json::array({function.name, function.declaration}));
					}
					asset["functions"]["exports"] = std::move(named);
				}
			}
			auto const encoded = Json::to_cbor(asset);
			WritePackageEntry(writer.get(), entry.path, std::as_bytes(std::span{encoded}));
		}
		if (archive_write_close(writer.get()) != ARCHIVE_OK) {
			throw ArchiveFailure(writer.get(), "Cannot finish asset package ZIP");
		}
		std::filesystem::rename(temporary, path);
		RemoveTemporary.set_active(false);
	}

	nlohmann::json EncodeStoredValue(fyuu_engine::Value const& value, std::size_t depth) {
		if (depth > 128u) {
			throw std::length_error{"Asset package value nesting exceeds 128 levels"};
		}
		using Type = fyuu_engine::Value::Type;
		using Json = nlohmann::json;
		switch (value.GetType()) {
			case Type::Null:
				return nullptr;
			case Type::Boolean:
				return value.Get<bool>();
			case Type::Integer:
				return value.Get<std::int64_t>();
			case Type::Number:
				return value.Get<double>();
			case Type::String: {
				auto const& text = value.Get<std::string>();
				return Json::binary(std::vector<std::uint8_t>(text.begin(), text.end()));
			}
			case Type::Array: {
				auto elements = Json::array();
				for (auto const& element : value.Get<std::vector<fyuu_engine::Value>>()) {
					elements.push_back(EncodeStoredValue(element, depth + 1u));
				}
				return elements;
			}
			case Type::Table: {
				auto entries = Json::array();
				for (auto const& entry : value.Get<std::vector<fyuu_engine::ScriptTableEntry>>()) {
					Json key;
					if (auto const* integer = std::get_if<std::int64_t>(&entry.key)) {
						key = *integer;
					} else {
						auto const& text = std::get<std::string>(entry.key);
						key = Json::binary(std::vector<std::uint8_t>(text.begin(), text.end()));
					}
					entries.push_back(
					    Json::array({std::move(key), EncodeStoredValue(entry.value, depth + 1u)})
					);
				}
				return Json{{"entries", std::move(entries)}};
			}
			case Type::Invalid:
				throw std::invalid_argument{"Asset package result has no active Value type"};
		}
		throw std::invalid_argument{"Unknown asset package result type"};
	}

} // namespace

namespace fyuu_engine {
	void AssetRegistry::PersistPackage(
	    AssetEntity package,
	    AssetEntity include,
	    AssetEntity exclude
	) {
		std::unique_lock lock{mutex};
		auto const& path = Require<AssetPackageData>(package).path;
		std::vector<PackageValue> values;
		for (auto entity : entities.view<AssetRegistration>()) {
			auto const& registration = entities.get<AssetRegistration>(entity);
			if (registration.package != package || entity == exclude ||
			    (registration.pending && entity != include)) {
				continue;
			}
			auto const& asset = Require<AssetData>(entity);
			values.push_back({AssetDataMember(registration.name, asset.value), &asset});
		}
		RewritePackageFiles(path, values);
	}
} // namespace fyuu_engine

namespace {
	/** @brief Chooses the script backend from a usable source path. */
	fyuu_engine::ScriptLanguage AssetScriptLanguage(std::filesystem::path const& path) {
		if (path.empty() || path.native().find(std::filesystem::path::value_type{}) != path.native().npos) {
			throw std::invalid_argument{"Script path is empty or contains null"};
		}
		auto const extension = path.extension();
		if (extension == ".lua") {
			return fyuu_engine::ScriptLanguage::Lua;
		}
		if (extension == ".as") {
			return fyuu_engine::ScriptLanguage::AngelScript;
		}
		throw std::invalid_argument{"Asset script extension must be .lua or .as"};
	}

	/** @brief Reads script bytes from the caller-supplied source file before asynchronous work begins. */
	std::string ReadScriptSource(std::filesystem::path const& path) {
		std::ifstream input{path, std::ios::binary};
		if (!input) {
			throw std::runtime_error{"Cannot open asset script: " + path.string()};
		}
		std::string contents;
		std::array<char, 16384u> buffer;
		while (
		    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) ||
		    input.gcount() != 0
		) {
			contents.append(buffer.data(), static_cast<std::size_t>(input.gcount()));
		}
		if (input.bad() || !input.eof()) {
			throw std::runtime_error{"Cannot read asset script: " + path.string()};
		}
		return contents;
	}

} // namespace

namespace {

	/** @brief Rejects names that cannot identify an asset. */
	void ValidateAssetName(std::string_view name) {
		if (name.empty() || name.find('\0') != name.npos) {
			throw std::invalid_argument{"Asset name is empty or contains null"};
		}
	}

} // namespace

namespace fyuu_engine {
	AssetPackage::AssetPackage(RuntimeImplementation* runtime, std::uint64_t owner) noexcept :
	    m_runtime{runtime}, m_owner{owner} {
	}

	AssetCreation::AssetCreation(AssetRequests* requests, std::uint64_t id) noexcept :
	    m_requests{requests}, m_id{id} {
	}

	AssetCreation::AssetCreation() noexcept = default;

	AssetCreation::AssetCreation(AssetCreation&& other) noexcept :
	    m_requests{std::exchange(other.m_requests, nullptr)}, m_id{std::exchange(other.m_id, 0)} {
	}

	AssetCreation& AssetCreation::operator=(AssetCreation&& other) noexcept {
		if (this != &other) {
			Detach();
			m_requests = std::exchange(other.m_requests, nullptr);
			m_id = std::exchange(other.m_id, 0);
		}
		return *this;
	}

	AssetCreation::~AssetCreation() {
		Detach();
	}

	void AssetCreation::Detach() noexcept {
		if (!m_requests) {
			return;
		}
		std::lock_guard lock{m_requests->mutex};
		auto const found = m_requests->records.find(m_id);
		if (found->second.done) {
			m_requests->records.erase(found);
		} else {
			found->second.detached = true;
		}
		m_requests = nullptr;
		m_id = 0;
	}

	bool AssetCreation::await_ready() const {
		if (!m_requests) {
			return true;
		}
		std::lock_guard lock{m_requests->mutex};
		return m_requests->records.at(m_id).done;
	}

	bool AssetCreation::await_suspend(std::coroutine_handle<> Continuation) {
		if (!m_requests) {
			throw std::logic_error{"Asset creation is empty or already consumed"};
		}
		std::lock_guard lock{m_requests->mutex};
		auto& completion = m_requests->records.at(m_id);
		if (completion.done) {
			return false;
		}
		if (completion.Continuation) {
			throw std::logic_error{"Asset creation already has a waiter"};
		}
		completion.Continuation = Continuation;
		return true;
	}

	Asset AssetCreation::await_resume() {
		if (!m_requests) {
			throw std::logic_error{"Asset creation is empty or already consumed"};
		}
		auto completion = [&] {
			std::lock_guard lock{m_requests->mutex};
			auto const found = m_requests->records.find(m_id);
			if (!found->second.done) {
				throw std::logic_error{"Asset creation has not completed"};
			}
			return m_requests->records.extract(found);
		}();
		m_requests = nullptr;
		m_id = 0;
		if (completion.mapped().failure) {
			std::rethrow_exception(completion.mapped().failure);
		}
		return std::move(*completion.mapped().asset);
	}

	AssetPackage::AssetPackage(AssetPackage&& other) : m_runtime{nullptr}, m_owner{0u} {
		std::lock_guard lock{other.m_mutex};
		if (other.m_pending != 0u) {
			throw std::logic_error{"Cannot move an asset package with pending creations"};
		}
		m_runtime = std::exchange(other.m_runtime, nullptr);
		m_owner = std::exchange(other.m_owner, 0u);
	}

	AssetPackage& AssetPackage::operator=(AssetPackage&& other) {
		if (this != &other) {
			RuntimeImplementation* retired_runtime = nullptr;
			AssetEntity retired_owner = entt::null;
			{
				std::scoped_lock lock{m_mutex, other.m_mutex};
				if (m_pending != 0u || other.m_pending != 0u) {
					throw std::logic_error{"Cannot move an asset package with pending creations"};
				}
				retired_runtime = m_runtime;
				if (m_runtime) {
					retired_owner = static_cast<AssetEntity>(m_owner);
				}
				m_runtime = std::exchange(other.m_runtime, nullptr);
				m_owner = std::exchange(other.m_owner, 0u);
			}
			if (retired_runtime) {
				try {
					retired_runtime->assets.PersistPackage(retired_owner);
				} catch (std::exception const& error) {
					log::Error(retired_runtime->runtime_id, LogSource::Runtime, error.what());
				} catch (...) {
					log::Error(
					    retired_runtime->runtime_id,
					    LogSource::Runtime,
					    "Asset package save failed during move assignment"
					);
				}
				retired_runtime->DestroyAssetPackageEntity(retired_owner);
			}
		}
		return *this;
	}

	AssetPackage::~AssetPackage() {
		if (!m_runtime) {
			return;
		}
		{
			std::unique_lock lock{m_mutex};
			m_drained.wait(lock, [this] {
				return m_pending == 0u;
			});
		}
		try {
			m_runtime->assets.PersistPackage(static_cast<AssetEntity>(m_owner));
		} catch (std::exception const& error) {
			log::Error(m_runtime->runtime_id, LogSource::Runtime, error.what());
		} catch (...) {
			log::Error(
			    m_runtime->runtime_id,
			    LogSource::Runtime,
			    "Asset package save failed during destruction"
			);
		}
		m_runtime->DestroyAssetPackageEntity(static_cast<AssetEntity>(m_owner));
	}

	AssetCreation AssetPackage::Create(std::string_view name, AssetRecipe const& recipe) {
		auto const& script_path = recipe.script;
		ValidateAssetName(name);
		if (!m_runtime) {
			throw std::logic_error{"Asset package is empty after ownership transfer"};
		}
		auto const language = AssetScriptLanguage(script_path);
		if (language == ScriptLanguage::Lua && !m_runtime->lua) {
			throw std::logic_error{"The Lua backend is disabled for this Runtime"};
		}
		if (language == ScriptLanguage::AngelScript && !m_runtime->angelscript) {
			throw std::logic_error{"The AngelScript backend is disabled for this Runtime"};
		}
		std::vector<ScriptTableEntry> inputs;
		inputs.reserve(recipe.inputs.size());
		for (auto const& [key, value] : recipe.inputs) {
			if (key.empty() || key.find('\0') != key.npos) {
				throw std::invalid_argument{
				    "Asset input names must be nonempty and contain no null"
				};
			}
			inputs.push_back({key, value});
		}
		auto path = std::filesystem::absolute(script_path);
		auto source = ReadScriptSource(path);
		auto const filename = path.filename().u8string();
		std::array<Value, 1> arguments{std::move(inputs)};
		auto* runtime = m_runtime;
		auto const package_entity = static_cast<AssetEntity>(m_owner);
		AssetEntity entity = entt::null;
		try {
			auto const request = runtime->asset_requests.Begin();
			try {
				{
					std::lock_guard package_lock{m_mutex};
					std::lock_guard asset_lock{runtime->assets.mutex};
					if (!runtime->assets.entities.all_of<AssetPackageData>(package_entity)) {
						throw std::logic_error{"Asset package is no longer valid"};
					}
					for (auto existing : runtime->assets.entities.view<AssetRegistration>()) {
						auto const& registration =
						    runtime->assets.entities.get<AssetRegistration>(existing);
						if (registration.package == package_entity &&
						    registration.name == name) {
							throw std::invalid_argument{
							    "Asset name is already in use in this package"
							};
						}
					}
					entity = runtime->assets.entities.create();
					runtime->assets.entities.emplace<AssetRegistration>(
					    entity,
					    AssetRegistration{
					        .package = package_entity,
					        .name = std::string{name}
					    }
					);
					++m_pending;
					++runtime->assets.entities.get<AssetPackageData>(package_entity).pending;
				}
				try {
					runtime->resource_tasks.Submit([this,
					                                runtime,
					                                entity,
					                                package_entity,
					                                request,
				                                script_name = std::string{filename.begin(), filename.end()},
				                                source = std::move(source),
					                                arguments = std::move(arguments),
				                                language]() mutable {
						std::exception_ptr failure;
						std::optional<Asset> asset;
						try {
							auto result = [&] {
								std::array const sources{ScriptSource{script_name, source}};
								auto script = scripting::CompileScript(
								    runtime,
								    std::format("fyuu.asset.{}", request),
								    sources,
								    language
								);
								std::shared_lock asset_lock{runtime->assets.mutex};
								auto const* package_data =
								    &runtime->assets.entities.get<AssetPackageData>(package_entity);
								return scripting::ExecuteAssetScript(script, sources.front(), arguments, package_data);
							}();
							if (result.fields.GetType() == Value::Type::Null) {
								throw std::runtime_error{
								    "Asset script must return non-empty fields"
								};
							}
							std::optional<scripting::RuntimeFunctions> functions;
							if (!result.functions.source.empty()) {
								functions.emplace(runtime->CompileAssetFunctions(
								    std::format("fyuu.asset.runtime.{}", request),
								    language,
								    std::move(result.functions)
								));
							}
							std::lock_guard package_lock{m_mutex};
							{
								std::lock_guard asset_lock{runtime->assets.mutex};
								auto& data = runtime->assets.entities.emplace<AssetData>(entity);
								data.value = std::move(result.fields);
								data.script = std::move(functions);
							}
							runtime->assets.PersistPackage(package_entity, entity);
							{
								std::lock_guard asset_lock{runtime->assets.mutex};
								runtime->assets.entities.get<AssetRegistration>(entity).pending =
								    false;
							}
							asset = Asset{&runtime->assets, std::to_underlying(entity)};
						} catch (...) {
							failure = std::current_exception();
							runtime->assets.RetireAsset<AssetData>(entity);
						}
						std::coroutine_handle<> Awaiting;
						{
							std::lock_guard lock{runtime->assets.mutex};
							--runtime->assets.entities.get<AssetPackageData>(package_entity)
							      .pending;
							Awaiting = runtime->asset_requests.Finish(
							    request,
							    std::move(asset),
							    std::move(failure)
							);
						}
						{
							std::lock_guard lock{m_mutex};
							if (--m_pending == 0u) {
								m_drained.notify_all();
							}
						}
						if (Awaiting) {
							try {
								oneapi::tbb::this_task_arena::enqueue([Awaiting] {
									Awaiting.resume();
								});
							} catch (...) {
								Awaiting.resume();
							}
						}
					});
				} catch (...) {
					{
						std::lock_guard lock{runtime->assets.mutex};
						--runtime->assets.entities.get<AssetPackageData>(package_entity).pending;
					}
					{
						std::lock_guard lock{m_mutex};
						if (--m_pending == 0u) {
							m_drained.notify_all();
						}
					}
					throw;
				}
				return AssetCreation{&runtime->asset_requests, request};
			} catch (...) {
				std::lock_guard lock{runtime->asset_requests.mutex};
				runtime->asset_requests.records.erase(request);
				throw;
			}
		} catch (...) {
			if (entity != entt::null) {
				runtime->assets.RetireAsset<AssetData>(entity);
			}
			throw;
		}
	}

	AssetPackage::AssetUse AssetPackage::LockAsset(std::string_view name) const {
		ValidateAssetName(name);
		if (!m_runtime) {
			throw std::logic_error{"Asset package is empty after ownership transfer"};
		}
		auto& registry = m_runtime->assets;
		auto const package = static_cast<AssetEntity>(m_owner);
		std::shared_lock registry_lock{registry.mutex};
		auto const assets = std::as_const(registry.entities).view<AssetRegistration, AssetData>();
		for (auto entity : assets) {
			auto const& registration = assets.get<AssetRegistration>(entity);
			if (registration.package == package && registration.name == name &&
			    !registration.pending) {
				auto& data = registry.Require<AssetData>(entity);
				std::unique_lock asset_lock{data.mutex};
				return AssetUse{
				    std::move(registry_lock),
				    std::move(asset_lock),
				    &data,
				    &registry.Require<AssetPackageData>(package)
				};
			}
		}
		throw std::out_of_range{"Asset has not been published"};
	}

	AssetPackage::AssetUse::AssetUse(
	    std::shared_lock<std::shared_mutex>&& registry_lock,
	    std::unique_lock<std::mutex>&& asset_lock,
	    AssetData* data,
	    AssetPackageData const* package
	) noexcept :
	    m_registry_lock{std::move(registry_lock)}, m_asset_lock{std::move(asset_lock)},
	    m_data{data}, m_package{package} {}

	Value AssetPackage::AssetUse::Get(std::string_view name) const {
		return m_data->RequireProperty(name);
	}

	void AssetPackage::AssetUse::Set(std::string_view name, Value const& value) {
		m_data->SetProperty(name, value);
	}

	std::vector<Value> AssetPackage::AssetUse::Invoke(
	    std::string_view function,
	    std::span<Value const> arguments
	) {
		return m_data->Invoke(function, arguments, m_package);
	}

	void AssetPackage::Remove(std::string_view name) {
		ValidateAssetName(name);
		if (!m_runtime) {
			throw std::logic_error{"Asset package is empty after ownership transfer"};
		}
		auto& assets = m_runtime->assets;
		std::lock_guard package_lock{m_mutex};
		auto const package = static_cast<AssetEntity>(m_owner);
		AssetEntity entity = entt::null;
		{
			std::shared_lock pin{assets.mutex};
			for (auto candidate : assets.entities.view<AssetRegistration>()) {
				auto const& registration = assets.entities.get<AssetRegistration>(candidate);
				if (registration.package == package && registration.name == name) {
					if (registration.pending) {
						throw std::logic_error{"Cannot remove an asset with pending creation"};
					}
					if (!assets.entities.all_of<AssetData>(candidate)) {
						throw std::logic_error{"Cannot remove an asset with pending creation"};
					}
					entity = candidate;
					break;
				}
			}
		}
		if (entity == entt::null) {
			throw std::out_of_range{"Asset has not been published"};
		}
		assets.PersistPackage(package, entt::null, entity);
		assets.RetireAsset<AssetData>(entity);
	}
} // namespace fyuu_engine
