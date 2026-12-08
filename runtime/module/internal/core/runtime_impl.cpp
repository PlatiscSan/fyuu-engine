module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <utility>

#include <string>

#include <atomic>
#include <mutex>

#include <string_view>

#include <filesystem>
#endif // !defined(__cpp_lib_modules)

#include <spdlog/fwd.h>

module fyuu_engine:runtime_impl;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :log;
import :physics_runtime;
import :updates;
import :configuration;
import :lua;
import :angelscript;
import :resource_tasks;
import :asset_registry;
import :script_types;
import :dynamic_source;
import fyuu_rhi;

namespace fyuu_engine::scripting {
	struct RuntimeFunctions;
}

namespace fyuu_engine {
	struct RuntimeImplementation {
		std::size_t runtime_id = 0u;
		std::string_view application_name;
		fyuu_rhi::Version application_version{};
		std::shared_ptr<spdlog::sinks::sink> rhi_output;
		scripting::LuaState lua; ///< Owns the Lua backend when selected by the Script subsystem.
		scripting::AngelScriptEngine angelscript; ///< Owns the AngelScript backend when selected.
		PhysicsDomain physics; ///< Keeps Jolt registered until the update worker has stopped.
		UpdateWorker updates;
		Subsystem subsystems;
		world::GeometryRecords geometry_records;
		std::atomic_size_t next_renderer{1u}; ///< Per-Runtime Renderer ids; issued ids are never reused.
		/// @brief Serializes reading the Lua prototype while creating independent module states.
		std::mutex lua_mutex;
		/// @brief Excludes compilation diagnostics from module initialization, context setup and retirement.
		std::mutex angelscript_mutex;
		AssetRegistry assets;
		AssetRequests asset_requests;
		ResourceTasks resource_tasks;

		/** @brief Reserves a normalized package path in this Runtime's asset registry. */
		[[nodiscard]] AssetEntity RegisterAssetPackage(std::filesystem::path const& path);
		/** @brief Loads package assets and releases the reservation if initialization fails. */
		void InitializeAssetPackage(AssetEntity package);
		/** @brief Reconstructs package assets from their CBOR entries. */
		void InitializePackageContents(AssetEntity package);
		/** @brief Removes package assets and its registry entity. */
		void DestroyAssetPackageEntity(AssetEntity package);
		/** @brief Compiles only the runtime definitions for one asset. */
		[[nodiscard]] scripting::RuntimeFunctions CompileAssetFunctions(
		    std::string_view module_name,
		    ScriptLanguage language,
		    AssetFunctionDefinitions&& definitions
		);
	};
}
