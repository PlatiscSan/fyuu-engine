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

	/**
	 * \~english
	 * @brief Specifies one asset script and the named inputs to its creation entry.
	 * \~chinese
	 * @brief 指定资源脚本及其创建入口的命名参数。
	 * \~
	 */
	struct AssetRecipe {
		std::filesystem::path script; /**<
		 * \~english
		 * Filesystem path to the creation script.
		 * \~chinese
		 * 创建脚本的文件系统路径。
		 * \~
		 */
		std::map<std::string, Value> inputs; /**<
		 * \~english
		 * Values passed to the script as one input table.
		 * \~chinese
		 * 以一张输入表传给脚本的值。
		 * \~
		 */
	};

	/**
	 * \~english
	 * @brief Creates and owns assets in one Runtime-backed package.
	 * @note Destroy this package before its Runtime. Destruction waits for admitted creations.
	 * @note Move and destruction require external synchronization with direct calls.
	 * \~chinese
	 * @brief 在 Runtime 管理的资源包内创建并持有资源。
	 * @note 在销毁 Runtime 前销毁资源包。析构会等待已接纳的创建操作。
	 * @note 移动和析构必须与直接调用采用外部同步。
	 * \~
	 */
	class AssetPackage {
	private:
		class AssetUse;

		RuntimeImplementation* m_runtime;
		std::uint64_t m_owner;
		std::mutex m_mutex;
		std::condition_variable m_drained;
		std::size_t m_pending = 0u;

		/**
		 * \~english
		 * @brief Stores the Runtime borrow and the already-registered package entity.
		 * \~chinese
		 * @brief 保存借用的 Runtime 和已登记的资源包实体。
		 * \~
		 */
		AssetPackage(RuntimeImplementation* runtime, std::uint64_t owner) noexcept;

		/**
		 * \~english
		 * @brief Resolves a published asset and pins it for one synchronous operation.
		 * \~chinese
		 * @brief 查找已发布资源并在一次同步操作期间保持其有效。
		 * \~
		 */
		AssetUse LockAsset(std::string_view name) const;

		/**
		 * \~english
		 * @brief Lets the Runtime factory bind the package entity and run initialization before returning it.
		 * \~chinese
		 * @brief 允许 Runtime 工厂绑定资源包实体，并在返回前完成初始化。
		 * \~
		 */
		friend AssetPackage Runtime::CreateAssetPackage(std::filesystem::path const&);

	public:
		AssetPackage(AssetPackage const&) = delete;
		AssetPackage& operator=(AssetPackage const&) = delete;
		AssetPackage(AssetPackage&& other);
		AssetPackage& operator=(AssetPackage&& other);
		~AssetPackage();

		/**
		 * \~english
		 * @brief Runs the creation script and saves the resulting fields and optional runtime module.
		 * @throws std::invalid_argument If the name or script path is invalid, or the name is already used.
		 * @throws std::logic_error If the requested script backend is disabled.
		 * \~chinese
		 * @brief 执行创建脚本，保存生成的字段及可选运行时脚本模块。
		 * @throws std::invalid_argument 名称或脚本路径无效，或名称已被使用。
		 * @throws std::logic_error 所选脚本后端未启用。
		 * \~
		 */
		[[nodiscard]] AssetCreation Create(std::string_view name, AssetRecipe const& recipe);
		/**
		 * \~english
		 * @brief Runs Operation with Get, Set and Invoke access to one published asset.
		 * @return The operation's result by value, or void.
		 * @throws std::invalid_argument If the asset name is invalid.
		 * @throws std::out_of_range If the named asset is absent or still being created.
		 * @throws std::logic_error If the package was moved from.
		 * @note Operation runs synchronously with the asset locked. It must not retain access
		 * or reenter the Runtime's asset API.
		 * \~chinese
		 * @brief 使用 Get、Set 和 Invoke 权限在一个已发布资源上执行 Operation。
		 * @return 按值返回操作结果，也可以无返回值。
		 * @throws std::invalid_argument 资源名称无效。
		 * @throws std::out_of_range 指定资源不存在或仍在创建。
		 * @throws std::logic_error 资源包已被移动。
		 * @note Operation 在持有资源锁的情况下同步执行。操作不得保留访问权限或重入 Runtime 的资源 API。
		 * \~
		 */
		template <class Callable> auto WithAsset(std::string_view name, Callable&& Operation) const;

		/**
		 * \~english
		 * @brief Removes a published asset.
		 * @throws std::invalid_argument If the asset name is invalid.
		 * @throws std::out_of_range If the asset does not exist.
		 * @throws std::logic_error If creation is still pending or the package was moved from.
		 * \~chinese
		 * @brief 移除一个已发布的资源。
		 * @throws std::invalid_argument 资源名称无效。
		 * @throws std::out_of_range 资源不存在。
		 * @throws std::logic_error 创建仍未完成，或资源包已被移动。
		 * \~
		 */
		void Remove(std::string_view name);
	};

	/**
	 * \~english
	 * @brief Borrows the asset and its package while holding both operation locks.
	 * \~chinese
	 * @brief 持有两把操作锁时借用资源及其所属资源包。
	 * \~
	 */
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

		/**
		 * \~english
		 * @brief Grants only the synchronized lookup permission to bind an asset use.
		 * \~chinese
		 * @brief 仅允许同步查找函数建立资源访问。
		 * \~
		 */
		friend AssetUse AssetPackage::LockAsset(std::string_view) const;

	public:
		AssetUse(AssetUse const&) = delete;
		AssetUse& operator=(AssetUse const&) = delete;

		/**
		 * \~english
		 * @brief Copies an exported property.
		 * \~chinese
		 * @brief 复制一个导出属性。
		 * \~
		 */
		Value Get(std::string_view name) const;
		/**
		 * \~english
		 * @brief Replaces an existing exported property.
		 * \~chinese
		 * @brief 替换一个现有的导出属性。
		 * \~
		 */
		void Set(std::string_view name, Value const& value);
		/**
		 * \~english
		 * @brief Invokes a function by its exported name.
		 * @throws std::logic_error If the asset has no loaded runtime script.
		 * \~chinese
		 * @brief 按导出名称调用函数。
		 * @throws std::logic_error 资源未加载运行时脚本。
		 * \~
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

	/**
	 * \~english
	 * @brief Identifies an asset owned by the Runtime's EnTT registry.
	 * @note Use Asset only while its Runtime is alive. Removing its registration invalidates all copies.
	 * \~chinese
	 * @brief 标识由 Runtime 的 EnTT 注册表持有的资源。
	 * @note 仅在 Runtime 存活期间使用 Asset。移除资源登记会使所有副本失效。
	 * \~
	 */
	class Asset {
	private:
		AssetRegistry* m_registry;
		std::uint64_t m_entity;

		/**
		 * \~english
		 * @brief Borrows the registry and records the published entity with its version.
		 * \~chinese
		 * @brief 借用注册表，并记录已发布实体及其版本。
		 * \~
		 */
		Asset(AssetRegistry* registry, std::uint64_t entity) noexcept;

		/**
		 * \~english
		 * @brief Publishes the only script and value instance for a newly registered asset.
		 * \~chinese
		 * @brief 为新登记的资源发布唯一的脚本和值实例。
		 * \~
		 */
		friend AssetCreation AssetPackage::Create(std::string_view, AssetRecipe const&);

	public:
		Asset(Asset const&) noexcept = default;
		Asset& operator=(Asset const&) noexcept = default;
		Asset(Asset&& other) noexcept;
		Asset& operator=(Asset&& other) noexcept;
		~Asset() = default;

		/**
		 * \~english
		 * @brief Copies an exported property.
		 * \~chinese
		 * @brief 复制一个导出属性。
		 * \~
		 */
		Value Get(std::string_view name) const;
		/**
		 * \~english
		 * @brief Replaces an existing exported property.
		 * \~chinese
		 * @brief 替换一个现有的导出属性。
		 * \~
		 */
		void Set(std::string_view name, Value const& value);
		/**
		 * \~english
		 * @brief Invokes a function by its exported name.
		 * @throws std::logic_error If the asset has no loaded runtime script.
		 * \~chinese
		 * @brief 按导出名称调用函数。
		 * @throws std::logic_error 资源未加载运行时脚本。
		 * \~
		 */
		std::vector<Value> Invoke(
		    std::string_view function,
		    std::span<Value const> arguments = {}
		);
	};

	/**
	 * \~english
	 * @brief Returns the created Asset or rethrows its creation failure when awaited.
	 * @note Discarding the operation leaves the creation running. An awaiting coroutine
	 * must remain alive until completion. A suspended continuation resumes on a task thread.
	 * Do not move the operation after its coroutine begins waiting. Destroy it before Runtime.
	 * \~chinese
	 * @brief 等待时返回已创建的 Asset，或重新抛出创建异常。
	 * @note 丢弃操作后创建仍会继续。等待的协程须存活至完成，并在任务线程上恢复。协程开始等待后不可移动操作对象。先销毁操作对象，再销毁 Runtime。
	 * \~
	 */
	class AssetCreation {
	private:
		AssetRequests* m_requests = nullptr;
		std::uint64_t m_id = 0;

		AssetCreation(AssetRequests* requests, std::uint64_t id) noexcept;
		/**
		 * \~english
		 * @brief Stops observing a request while leaving any admitted work in the Runtime queue.
		 * \~chinese
		 * @brief 停止观察请求，已接纳的工作继续保留在 Runtime 队列中。
		 * \~
		 */
		void Detach() noexcept;

		/**
		 * \~english
		 * @brief Starts observation of a creation admitted by its owning package.
		 * \~chinese
		 * @brief 开始观察资源包已接纳的创建操作。
		 * \~
		 */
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
