module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <map>
#include <vector>

#include <string>

#include <cstdint>
#include <type_traits>

#include <condition_variable>
#include <mutex>

#include <shared_mutex>

#include <string_view>

#include <filesystem>

#include <span>

#include <coroutine>
#endif
export module fyuu_engine:asset_package;
#if defined(__cpp_lib_modules)
import std;
#endif
import :runtime;
import :script_values;

namespace fyuu_engine {
	struct RuntimeImplementation;
	struct AssetRegistry;
	struct AssetRequests;
	struct AssetData;
	struct AssetPackageData;
} // namespace fyuu_engine

export namespace fyuu_engine {
	class AssetCreation;

	/** @brief Specifies one asset script and the named inputs to its creation entry. */
	struct AssetRecipe {
		std::filesystem::path script; ///< Filesystem path to the creation script.
		std::map<std::string, Value> inputs; ///< Values passed to the script as one input table.
	};

	/** @brief Creates and owns assets in one Runtime-backed package.
	 * @note Destroy this package before its Runtime. Destruction waits for admitted creations.
	 * @note Move and destruction require external synchronization with direct calls.
	 */
	class AssetPackage {
	private:
		class AssetUse;

		RuntimeImplementation* m_runtime;
		std::uint64_t m_owner;
		std::mutex m_mutex;
		std::condition_variable m_drained;
		std::size_t m_pending = 0u;

		/** @brief Stores the Runtime borrow and the already-registered package entity. */
		AssetPackage(RuntimeImplementation* runtime, std::uint64_t owner) noexcept;

		/** @brief Resolves a published asset and pins it for one synchronous operation. */
		AssetUse LockAsset(std::string_view name) const;

		/** @brief Lets the Runtime factory bind the package entity and run initialization before returning it. */
		friend AssetPackage Runtime::CreateAssetPackage(std::filesystem::path const&);

	public:
		AssetPackage(AssetPackage const&) = delete;
		AssetPackage& operator=(AssetPackage const&) = delete;
		AssetPackage(AssetPackage&& other);
		AssetPackage& operator=(AssetPackage&& other);
		~AssetPackage();

		/** @brief Runs the creation script and saves the resulting fields and optional runtime module.
		 * @throws std::invalid_argument If the name or script path is invalid, or the name is already used.
		 * @throws std::logic_error If the requested script backend is disabled.
		 */
		[[nodiscard]] AssetCreation Create(std::string_view name, AssetRecipe const& recipe);
		/** @brief Runs Operation with Get, Set and Invoke access to one published asset.
		 * @return The operation's result by value, or void.
		 * @throws std::invalid_argument If the asset name is invalid.
		 * @throws std::out_of_range If the named asset is absent or still being created.
		 * @throws std::logic_error If the package was moved from.
		 * @note Operation runs synchronously with the asset locked. It must not retain access
		 * or reenter the Runtime's asset API.
		 */
		template <class Callable> auto WithAsset(std::string_view name, Callable&& Operation) const;

		/** @brief Removes a published asset.
		 * @throws std::invalid_argument If the asset name is invalid.
		 * @throws std::out_of_range If the asset does not exist.
		 * @throws std::logic_error If creation is still pending or the package was moved from.
		 */
		void Remove(std::string_view name);
	};

	/** @brief Borrows the asset and its package while holding both operation locks. */
	class AssetPackage::AssetUse {
	private:
		std::shared_lock<std::shared_mutex> m_registry_lock;
		std::unique_lock<std::mutex> m_asset_lock;
		AssetData* m_data;
		AssetPackageData const* m_package;

		AssetUse(
		    std::shared_lock<std::shared_mutex>&& registry_lock,
		    std::unique_lock<std::mutex>&& asset_lock,
		    AssetData* data,
		    AssetPackageData const* package
		) noexcept;

		/** @brief Grants only the synchronized lookup permission to bind an asset use. */
		friend AssetUse AssetPackage::LockAsset(std::string_view) const;

	public:
		AssetUse(AssetUse const&) = delete;
		AssetUse& operator=(AssetUse const&) = delete;

		/** @brief Copies an exported property. */
		Value Get(std::string_view name) const;
		/** @brief Replaces an existing exported property. */
		void Set(std::string_view name, Value const& value);
		/** @brief Invokes a function by its exported name.
		 * @throws std::logic_error If the asset has no loaded runtime script.
		 */
		std::vector<Value> Invoke(
		    std::string_view function,
		    std::span<Value const> arguments = {}
		);
	};

	template <class Callable>
	auto AssetPackage::WithAsset(std::string_view name, Callable&& Operation) const {
		auto asset = LockAsset(name);
		using Result = decltype(std::forward<Callable>(Operation)(asset));
		static_assert(!std::is_pointer_v<Result> && !std::is_reference_v<Result>);
		return std::forward<Callable>(Operation)(asset);
	}

	/** @brief Identifies an asset owned by the Runtime's EnTT registry.
	 * @note Use Asset only while its Runtime is alive. Removing its registration invalidates all copies.
	 */
	class Asset {
	private:
		AssetRegistry* m_registry;
		std::uint64_t m_entity;

		/** @brief Borrows the registry and records the published entity with its version. */
		Asset(AssetRegistry* registry, std::uint64_t entity) noexcept;

		/** @brief Publishes the only script and value instance for a newly registered asset. */
		friend AssetCreation AssetPackage::Create(std::string_view, AssetRecipe const&);

	public:
		Asset(Asset const&) noexcept = default;
		Asset& operator=(Asset const&) noexcept = default;
		Asset(Asset&& other) noexcept;
		Asset& operator=(Asset&& other) noexcept;
		~Asset() = default;

		/** @brief Copies an exported property. */
		Value Get(std::string_view name) const;
		/** @brief Replaces an existing exported property. */
		void Set(std::string_view name, Value const& value);
		/** @brief Invokes a function by its exported name.
		 * @throws std::logic_error If the asset has no loaded runtime script.
		 */
		std::vector<Value> Invoke(
		    std::string_view function,
		    std::span<Value const> arguments = {}
		);
	};

	/** @brief Returns the created Asset or rethrows its creation failure when awaited.
	 * @note Discarding the operation leaves the creation running. An awaiting coroutine
	 * must remain alive until completion. A suspended continuation resumes on a task thread.
	 * Do not move the operation after its coroutine begins waiting. Destroy it before Runtime.
	 */
	class AssetCreation {
	private:
		AssetRequests* m_requests = nullptr;
		std::uint64_t m_id = 0;

		AssetCreation(AssetRequests* requests, std::uint64_t id) noexcept;
		/** @brief Stops observing a request while leaving any admitted work in the Runtime queue. */
		void Detach() noexcept;

		/** @brief Starts observation of a creation admitted by its owning package. */
		friend AssetCreation AssetPackage::Create(std::string_view, AssetRecipe const&);

	public:
		AssetCreation() noexcept;
		AssetCreation(AssetCreation const&) = delete;
		AssetCreation& operator=(AssetCreation const&) = delete;
		AssetCreation(AssetCreation&&) noexcept;
		AssetCreation& operator=(AssetCreation&&) noexcept;
		~AssetCreation();

		[[nodiscard]] bool await_ready() const;
		bool await_suspend(std::coroutine_handle<> Continuation);
		Asset await_resume();
	};
} // namespace fyuu_engine
