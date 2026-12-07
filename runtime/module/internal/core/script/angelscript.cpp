module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cstring>
#include <string>

#include <type_traits>

#include <array>
#include <unordered_set>

#include <mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <span>
#endif

#include <angelscript.h>
#include <scriptstdstring/scriptstdstring.h>
#include <scriptarray/scriptarray.h>
#include <scriptdictionary/scriptdictionary.h>
#include <scriptany/scriptany.h>
#include <boost/scope/scope_fail.hpp>
#include <boost/scope/scope_exit.hpp>

module fyuu_engine:angelscript;
import :script_types;
import :script_values;
import :as_values;
import :as_diagnostics;
import :script_execution;
import :as_tools;
import :asset_registry;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Releases the SDK preparation reference represented by its thread-manager token.
	 * @note The SDK owns the pointed-to manager; its protected destructor must not be called directly.
	 */
	struct AngelScriptThreadManagerDeleter {
		void operator()(asIThreadManager*) const noexcept {
			asUnprepareMultithread();
		}
	};
	/** @brief Releases thread-local SDK data only after all contexts on this thread have unwound. */
	void CleanupAngelScriptThread() noexcept {
		if (!asGetActiveContext()) {
			asThreadCleanup();
		}
	}

	/** @brief Releases the SDK context while its invocation scope already holds the compiler mutex. */
	struct AngelScriptContextDeleter {
		void operator()(asIScriptContext* context) const noexcept {
			context->Release();
		}
	};
	using AngelScriptContext = std::unique_ptr<asIScriptContext, AngelScriptContextDeleter>;

	/** @brief Holds diagnostics only for one synchronous registration or compilation callback scope.
	 * @note failure temporarily captures exceptions because unwinding through the SDK callback would
	 * bypass the SDK's cleanup. The calling boundary rethrows the original exception after the SDK returns;
	 * neither this object nor its exception is retained by the engine or module.
	 */
	struct AngelScriptDiagnostics {
		std::string messages;
		std::exception_ptr failure;
		bool has_errors = false;
	};

	/** @brief Collects complete source diagnostics without allowing C++ exceptions across the SDK callback boundary. */
	void CollectAngelScriptDiagnostic(asSMessageInfo const* message, void* user_data) noexcept {
		auto& diagnostics = *static_cast<AngelScriptDiagnostics*>(user_data);
		diagnostics.has_errors |= message->type == asMSGTYPE_ERROR;
		if (diagnostics.failure) {
			return;
		}
		try {
			if (!diagnostics.messages.empty()) {
				diagnostics.messages += '\n';
			}
			diagnostics.messages += message->section ? message->section : "<unknown source>";
			diagnostics.messages += ':';
			diagnostics.messages += std::to_string(message->row);
			diagnostics.messages += ':';
			diagnostics.messages += std::to_string(message->col);
			diagnostics.messages += ": ";
			switch (message->type) {
				case asMSGTYPE_ERROR:
					diagnostics.messages += "error: ";
					break;
				case asMSGTYPE_WARNING:
					diagnostics.messages += "warning: ";
					break;
				case asMSGTYPE_INFORMATION:
					diagnostics.messages += "information: ";
					break;
				default:
					diagnostics.messages += "SDK diagnostic: ";
					break;
			}
			diagnostics.messages += message->message ? message->message : "<no diagnostic text>";
		} catch (...) {
			diagnostics.failure = std::current_exception();
		}
	}

	/** @brief Rejects names and textual inputs that would be truncated by the SDK's C-string interfaces. */
	void ValidateAngelScriptText(
	    std::string_view text,
	    std::string_view subject,
	    bool allow_empty = false
	) {
		if (!allow_empty && text.empty()) {
			throw std::invalid_argument{
			    std::string{"AngelScript "} + std::string{subject} + " must not be empty"
			};
		}
		if (text.find('\0') != text.npos) {
			throw std::invalid_argument{
			    std::string{"AngelScript "} + std::string{subject} + " contains a null byte"
			};
		}
	}

	/** @brief Preserves SDK failure codes and any complete source diagnostics at the operation boundary. */
	void CheckAngelScriptStatus(
	    int status,
	    std::string_view operation,
	    std::string_view diagnostics = {}
	) {
		if (status < 0) {
			auto message = std::string{"AngelScript "} + std::string{operation} +
			    " failed with SDK status " + std::to_string(status);
			if (!diagnostics.empty()) {
				message += '\n';
				message += diagnostics;
			}
			throw std::runtime_error{message};
		}
	}

	/** @brief Finds the body of an exported function in its original AngelScript section. */
	std::string_view AngelScriptFunctionBody(
	    asIScriptFunction const* function,
	    fyuu_engine::ScriptSource const& source
	) {
		char const* section = nullptr;
		int row = 0;
		int column = 0;
		if (function->GetDeclaredAt(&section, &row, &column) < 0 || !section ||
		    source.source_name != section || row < 1 || column < 1) {
			throw std::invalid_argument{"Cannot locate AngelScript runtime function in the asset script"};
		}
		std::size_t cursor = 0u;
		for (int line = 1; line < row; ++line) {
			auto const end = source.code.find('\n', cursor);
			if (end == source.code.npos) {
				throw std::invalid_argument{"Invalid AngelScript runtime function source location"};
			}
			cursor = end + 1u;
		}
		cursor += static_cast<std::size_t>(column - 1);
		auto* engine = function->GetEngine();
		std::size_t opening = source.code.npos;
		int parentheses = 0;
		int braces = 0;
		while (cursor < source.code.size()) {
			auto const remaining = source.code.substr(cursor);
			asUINT length = 0u;
			engine->ParseToken(remaining.data(), remaining.size(), &length);
			if (length == 0u || length > remaining.size()) {
				break;
			}
			auto const token = remaining.substr(0, length);
			if (opening == source.code.npos) {
				if (token == "(") {
					++parentheses;
				} else if (token == ")") {
					--parentheses;
				} else if (token == "{" && parentheses == 0) {
					opening = cursor;
					++braces;
				}
			} else if (token == "{") {
				++braces;
			} else if (token == "}" && --braces == 0) {
				return source.code.substr(opening, cursor + length - opening);
			}
			cursor += length;
		}
		throw std::invalid_argument{"Cannot extract the body of an AngelScript runtime function"};
	}

	/** @brief Reads a typed asset result while its creating context owns the function handles. */
	fyuu_engine::AssetScriptResult ReadAngelScriptAssetResult(
	    asIScriptContext* context,
	    int type,
	    asIScriptModule const* module,
	    fyuu_engine::ScriptSource const& source
	) {
		auto* engine = context->GetEngine();
		if (type != engine->GetTypeIdByDecl("fyuu::asset::Asset@")) {
			return {.fields = fyuu_engine::scripting::ReadAngelScriptResult(context, type), .functions = {}};
		}
		auto const* result = static_cast<CScriptDictionary const*>(context->GetReturnObject());
		if (!result) {
			throw std::invalid_argument{"AngelScript asset result must not be null"};
		}
		auto const fields = result->find("fields");
		auto const functions = result->find("functions");
		if (fields == result->end() || functions == result->end()) {
			throw std::runtime_error{"AngelScript asset result is incomplete"};
		}
		CScriptDictionary const* exports = nullptr;
		std::memcpy(&exports, functions.GetAddressOfValue(), sizeof(exports));
		if (!exports) {
			throw std::invalid_argument{"AngelScript asset function dictionary must not be null"};
		}
		fyuu_engine::AssetFunctionDefinitions definitions;
		definitions.exports.reserve(exports->GetSize());
		std::unordered_set<asIScriptFunction const*> defined;
		for (auto entry = exports->begin(); entry != exports->end(); ++entry) {
			auto const handle_type = entry.GetTypeId();
			auto const* info = engine->GetTypeInfoById(handle_type);
			if (!(handle_type & asTYPEID_OBJHANDLE) || !info || !(info->GetFlags() & asOBJ_FUNCDEF)) {
				throw std::invalid_argument{"AngelScript asset function entries must be function handles"};
			}
			asIScriptFunction const* function = nullptr;
			std::memcpy(&function, entry.GetAddressOfValue(), sizeof(function));
			if (!function || function->GetFuncType() != asFUNC_SCRIPT ||
			    function->GetModule() != module || function->GetObjectType() ||
			    std::string_view{function->GetNamespace()} != "" ||
			    std::string_view{function->GetName()} == "main") {
				throw std::invalid_argument{"AngelScript asset exports must be global runtime functions from the asset script"};
			}
			definitions.exports.push_back({entry.GetKey(), function->GetDeclaration()});
			if (defined.insert(function).second) {
				definitions.source.append(function->GetDeclaration(true, false, true)).push_back('\n');
				definitions.source.append(AngelScriptFunctionBody(function, source)).push_back('\n');
			}
		}
		return {
		    .fields = fyuu_engine::scripting::ReadAngelScriptStoredValue(
		        engine, fields.GetTypeId(), fields.GetAddressOfValue()
		    ),
		    .functions = std::move(definitions)
		};
	}

} // namespace

namespace fyuu_engine::scripting {
	/** @brief Shuts down the SDK engine and releases its sole application-owned reference.
	 * @note Destroy borrowed contexts and script objects before this owner; only the SDK releases its allocation.
	 */
	struct AngelScriptEngineDeleter {
		void operator()(asIScriptEngine* engine) const noexcept {
			boost::scope::scope_exit Cleanup{CleanupAngelScriptThread};
			engine->ShutDownAndRelease();
		}
	};

	/** @brief Owns one core AngelScript engine directly, without an additional allocation or shared owner. */
	using AngelScriptEngine = std::unique_ptr<asIScriptEngine, AngelScriptEngineDeleter>;

	/** @brief Owns the right to discard a module while borrowing its Runtime's compiler mutex.
	 * @note The Runtime, mutex and imported dependency modules must outlive the module owner.
	 * Module use is externally synchronized; SDK Discard clears globals and may defer physical reclamation.
	 */
	struct AngelScriptModuleDeleter {
		std::mutex* compiler_mutex = nullptr;

		void operator()(asIScriptModule* module) const noexcept {
			boost::scope::scope_exit Cleanup{CleanupAngelScriptThread};
			if (!compiler_mutex) {
				std::terminate();
			}
			std::lock_guard lock{*compiler_mutex};
			module->Discard();
		}
	};

	/** @brief Direct RAII owner of one SDK module's Discard obligation, without an extra allocation. */
	using AngelScriptModule = std::unique_ptr<asIScriptModule, AngelScriptModuleDeleter>;

	/** @brief Keeps compiled module ownership and whether its bound globals have initialized successfully. */
	struct AngelScriptModuleData {
		AngelScriptModule module;
		bool initialized = false;

		/** @brief Verifies the persisted exports resolve in a module containing only runtime code. */
		void ValidateRuntimeFunctions(std::span<AssetFunctionExport const> exports) const {
			std::lock_guard lock{*module.get_deleter().compiler_mutex};
			for (asUINT index = 0; index < module->GetFunctionCount(); ++index) {
				auto const* function = module->GetFunctionByIndex(index);
				if (std::string_view{function->GetNamespace()}.empty() &&
				    std::string_view{function->GetName()} == "main") {
					throw std::invalid_argument{"AngelScript asset runtime module must omit the creation entry main"};
				}
			}
			for (auto const& entry : exports) {
				if (!module->GetFunctionByDecl(entry.declaration.c_str())) {
					throw std::invalid_argument{"AngelScript export declaration does not exist: " + entry.name};
				}
			}
		}
	};

	/** @brief Creates an independent SDK engine with the official string, array, dictionary and any registrations.
	 * @return An exclusive engine owner with the official string, array, dictionary, any and string-utility registrations checked.
	 * @throws std::runtime_error If SDK threading, creation, configuration or standard add-on registration fails.
	 * @note C++ serializes the function-static token's initialization before any caller creates an engine.
	 * The token retains the SDK's preparation reference across concurrent Runtime creation and destruction;
	 * it is released automatically during module teardown. All engine/context owners and SDK-using workers
	 * must retire before that teardown. Threads that later execute scripts must call asThreadCleanup before exit.
	 */
	AngelScriptEngine CreateAngelScriptEngine() {
		static std::unique_ptr<asIThreadManager, AngelScriptThreadManagerDeleter> const
		    s_thread_manager{[]() -> asIThreadManager* {
			    auto const* options = asGetLibraryOptions();
			    if (!options) {
				    throw std::runtime_error{"AngelScript asGetLibraryOptions returned null"};
			    }
			    if (std::string_view{options}.find("AS_NO_THREADS") != std::string_view::npos) {
				    throw std::runtime_error{"AngelScript cannot support concurrent Runtime "
					                         "engines: SDK option AS_NO_THREADS is enabled"};
			    }
			    auto const status = asPrepareMultithread();
			    if (status < 0) {
				    throw std::runtime_error{
				        std::string{"AngelScript asPrepareMultithread failed with SDK status "} +
				        std::to_string(status)
				    };
			    }
			    /** @brief Rolls back preparation if acquiring the SDK-owned manager token fails. */
			    boost::scope::scope_fail Rollback{[]() noexcept {
				    asUnprepareMultithread();
			    }};
			    auto* manager = asGetThreadManager();
			    if (!manager) {
				    throw std::runtime_error{
				        "AngelScript SDK reported successful preparation without a thread manager"
				    };
			    }
			    return manager;
		    }()};
		boost::scope::scope_exit Cleanup{CleanupAngelScriptThread};
		AngelScriptEngine engine{asCreateScriptEngine(ANGELSCRIPT_VERSION)};
		if (!engine) {
			auto const* version = asGetLibraryVersion();
			throw std::runtime_error{
			    std::string{"AngelScript asCreateScriptEngine returned null without an SDK "
				            "diagnostic; header version "} +
			    ANGELSCRIPT_VERSION_STRING + ", library version " +
			    (version ? version : "unreported")
			};
		}
		CheckAngelScriptStatus(
		    engine->SetEngineProperty(asEP_COPY_SCRIPT_SECTIONS, true),
		    "enabling source section copying"
		);
		CheckAngelScriptStatus(
		    engine->SetEngineProperty(asEP_INIT_GLOBAL_VARS_AFTER_BUILD, false),
		    "deferring module global initialization"
		);
		CheckAngelScriptStatus(
		    engine->SetEngineProperty(asEP_GENERIC_CALL_MODE, 1),
		    "enabling SDK-managed generic auto-handle parameters"
		);
		AngelScriptDiagnostics diagnostics;
		boost::scope::scope_exit ClearDiagnostics{[native_engine = engine.get()]() noexcept {
			native_engine->ClearMessageCallback();
		}};
		CheckAngelScriptStatus(
		    engine->SetMessageCallback(
		        asFUNCTION(CollectAngelScriptDiagnostic),
		        &diagnostics,
		        asCALL_CDECL
		    ),
		    "installing standard add-on registration diagnostics"
		);
		auto CheckRegistration = [&]() {
			if (diagnostics.failure) {
				std::rethrow_exception(diagnostics.failure);
			}
			if (diagnostics.has_errors) {
				throw std::runtime_error{
				    "AngelScript standard add-on registration failed:\n" + diagnostics.messages
				};
			}
		};
		auto RequireType = [&](std::string_view declaration) -> asITypeInfo* {
			std::string const name{declaration};
			auto* type = engine->GetTypeInfoByDecl(name.c_str());
			CheckRegistration();
			if (!type) {
				throw std::runtime_error{
				    "AngelScript standard add-on type was not registered: " + name + '\n' +
				    diagnostics.messages
				};
			}
			return type;
		};
		auto RequireMethod = [&](asITypeInfo* type, std::string_view declaration) {
			std::string const method{declaration};
			auto* function = type->GetMethodByDecl(method.c_str());
			CheckRegistration();
			if (!function) {
				throw std::runtime_error{
				    "AngelScript standard add-on method was not registered: " + method + '\n' +
				    diagnostics.messages
				};
			}
		};
		/** @brief Official entry points select native or generic registration from the SDK library options. */
		RegisterStdString(engine.get());
		auto* string_type = RequireType("string");
		RequireMethod(string_type, "uint length() const");
		RequireMethod(string_type, "string &opAssign(const string &in)");
		RegisterScriptArray(engine.get(), true);
		auto* array_type = RequireType("array<string>");
		RequireMethod(array_type, "uint length() const");
		RegisterScriptDictionary(engine.get());
		auto* dictionary_type = RequireType("dictionary");
		RequireMethod(dictionary_type, "void set(const string &in, const ?&in)");
		RequireMethod(dictionary_type, "bool get(const string &in, ?&out) const");
		RequireMethod(dictionary_type, "array<string>@ getKeys() const");
		RegisterScriptAny(engine.get());
		auto* any_type = RequireType("any");
		RequireMethod(any_type, "void store(?&in)");
		RequireMethod(any_type, "bool retrieve(?&out) const");
		RegisterStdStringUtils(engine.get());
		CheckRegistration();
		try {
			RegisterAngelScriptTools(engine.get());
		} catch (std::exception const& error) {
			if (diagnostics.failure) {
				std::rethrow_exception(diagnostics.failure);
			}
			if (!diagnostics.messages.empty()) {
				throw std::runtime_error{std::string{error.what()} + '\n' + diagnostics.messages};
			}
			throw;
		}
		CheckRegistration();
		RequireMethod(string_type, "array<string>@ split(const string &in) const");
		if (!engine->GetGlobalFunctionByDecl(
		        "string join(const array<string> &in, const string &in)"
		    )) {
			CheckRegistration();
			throw std::runtime_error{
			    "AngelScript standard add-on string join function was not registered\n" +
			    diagnostics.messages
			};
		}
		for (
		    auto const* declaration : std::array{"array<any>", "array<any@>", "array<dictionary@>"}
		) {
			if (RequireType(declaration)->GetFactoryCount() == 0) {
				throw std::runtime_error{
				    std::string{"AngelScript standard array has no registered factory: "} +
				    declaration
				};
			}
		}
		asIStringFactory* string_factory = nullptr;
		auto const string_factory_type = engine->GetStringFactory(nullptr, &string_factory);
		auto* array_template = engine->GetTypeInfoByName("array");
		if (!string_factory || string_factory_type != string_type->GetTypeId() || !array_template ||
		    engine->GetDefaultArrayTypeId() != array_template->GetTypeId() ||
		    engine->GetEngineProperty(asEP_COPY_SCRIPT_SECTIONS) != 1 ||
		    engine->GetEngineProperty(asEP_INIT_GLOBAL_VARS_AFTER_BUILD) != 0) {
			CheckRegistration();
			throw std::runtime_error{
			    "AngelScript standard add-on factories or fixed engine configuration are "
				"inconsistent\n" +
			    diagnostics.messages
			};
		}
		CheckRegistration();
		return engine;
	}

	/** @brief Compiles copied source sections without running global initializers or replacing an existing module.
	 * @param engine Borrowed engine that outlives the resulting module.
	 * @param compiler_mutex Borrowed per-Runtime mutex that serializes compilation, import binding and Discard.
	 * @param module_name Nonempty module name without null bytes.
	 * @param sources Named source sections copied into the SDK during this call.
	 * @return An exclusive compiled module whose globals remain uninitialized until its first invocation.
	 * @throws std::invalid_argument If inputs are invalid or the module name already exists.
	 * @throws std::runtime_error If an SDK operation or compilation fails; includes complete source diagnostics.
	 * @note Exceptions raised while collecting synchronous diagnostics are rethrown with their original type.
	 */
	AngelScriptModuleData CompileAngelScript(
	    asIScriptEngine* engine,
	    std::mutex* compiler_mutex,
	    std::string_view module_name,
	    std::span<ScriptSource const> sources
	) {
		if (!engine || !compiler_mutex) {
			throw std::invalid_argument{
			    "AngelScript compilation requires an engine and compiler mutex"
			};
		}
		ValidateAngelScriptText(module_name, "module name");
		if (sources.empty()) {
			throw std::invalid_argument{
			    "AngelScript compilation requires at least one source section"
			};
		}
		for (std::size_t index = 0; index < sources.size(); ++index) {
			auto const& source = sources[index];
			ValidateAngelScriptText(source.source_name, "source name");
			ValidateAngelScriptText(source.code, "source text", true);
			/** @brief SDK 2.38 narrows section byte counts to int before passing them to the compiler. */
			if (!std::in_range<int>(source.code.size())) {
				throw std::length_error{
				    "AngelScript source section exceeds the SDK compiler's supported length"
				};
			}
			for (std::size_t previous = 0; previous < index; ++previous) {
				if (sources[previous].source_name == source.source_name) {
					throw std::invalid_argument{"AngelScript source section names must be unique"};
				}
			}
		}
		boost::scope::scope_exit Cleanup{CleanupAngelScriptThread};
		/** @brief Declare the owner before the lock, so failure unlocks before its deleter reacquires the compiler mutex. */
		AngelScriptModule module{nullptr, AngelScriptModuleDeleter{compiler_mutex}};
		std::lock_guard lock{*compiler_mutex};
		std::string const name{module_name};
		if (engine->GetModule(name.c_str(), asGM_ONLY_IF_EXISTS)) {
			throw std::invalid_argument{std::string{"AngelScript module already exists: "} + name};
		}
		AngelScriptDiagnostics diagnostics;
		boost::scope::scope_exit ClearDiagnostics{[engine]() noexcept {
			engine->ClearMessageCallback();
		}};
		auto CheckCompilation = [&](int status, std::string_view operation) {
			if (diagnostics.failure) {
				std::rethrow_exception(diagnostics.failure);
			}
			CheckAngelScriptStatus(status, operation, diagnostics.messages);
		};
		CheckCompilation(
		    engine->SetMessageCallback(
		        asFUNCTION(CollectAngelScriptDiagnostic),
		        &diagnostics,
		        asCALL_CDECL
		    ),
		    "installing the compilation diagnostic callback"
		);
		module = AngelScriptModule{
		    engine->GetModule(name.c_str(), asGM_CREATE_IF_NOT_EXISTS),
		    AngelScriptModuleDeleter{compiler_mutex}
		};
		if (!module) {
			throw std::runtime_error{
			    std::string{"AngelScript could not create module "} + name +
			    " without an SDK diagnostic"
			};
		}
		for (auto const& source : sources) {
			std::string const source_name{source.source_name};
			CheckCompilation(
			    module->AddScriptSection(
			        source_name.c_str(),
			        source.code.empty() ? "" : source.code.data(),
			        source.code.size()
			    ),
			    "adding a source section"
			);
		}
		CheckCompilation(module->Build(), "compiling module " + name);
		return {std::move(module), false};
	}

	/** @brief Initializes imports and globals once, then invokes a function through the standard value bridge.
	 * @param data Borrowed exclusive module state; the caller serializes all operations on this instance.
	 * @param function_declaration Exact SDK declaration, or nullopt to find the unique resource entry main.
	 * @param arguments Owned input values converted and retained before global initialization begins.
	 * @return No values for void, otherwise one independently owned value produced by the internal bridge.
	 * @throws std::invalid_argument If the signature, argument count or value shapes are unsupported.
	 * @throws std::out_of_range If numeric conversion or a returned value exceeds the bridge's supported range.
	 * @throws std::runtime_error If linking, initialization or execution fails, preserving SDK status and execution details.
	 * @note Only Execute runs without the compiler mutex. Relocking precedes result inspection and releases
	 * the context before its retained arguments, all while locked. Thread-local cleanup runs after unlocking;
	 * nested invocations preserve the outer active context's thread data.
	 */
	template <class Reader>
	auto RunAngelScript(
	    AngelScriptModuleData& data,
	    std::optional<std::string_view> function_declaration,
	    std::span<Value const> arguments,
	    AssetPackageData const* asset_package,
	    Reader const& ReadResult,
	    bool allow_asset_result = false
	) {
		if (!data.module) {
			throw std::logic_error{"AngelScript module is empty or moved from"};
		}
		auto* compiler_mutex = data.module.get_deleter().compiler_mutex;
		if (!compiler_mutex) {
			throw std::logic_error{"AngelScript module has no compiler mutex"};
		}
		if (function_declaration) {
			ValidateAngelScriptText(*function_declaration, "function declaration");
		}
		boost::scope::scope_exit Cleanup{CleanupAngelScriptThread};
		std::unique_lock compiler_lock{*compiler_mutex};
		ScriptToolExecution execution{data.module->GetEngine(), &compiler_lock, asset_package};
		ScriptToolExecutionScope tool_scope{&execution};
		std::vector<AngelScriptArgument> prepared;
		AngelScriptContext context{nullptr};
		/** @brief Restore lock ownership before either SDK context or prepared SDK objects are destroyed. */
		boost::scope::scope_exit Relock{[&] {
			if (!compiler_lock.owns_lock()) {
				compiler_lock.lock();
			}
		}};
		std::string declaration{function_declaration.value_or("main")};
		auto* engine = data.module->GetEngine();
		auto* function = function_declaration
		    ? data.module->GetFunctionByDecl(declaration.c_str())
		    : data.module->GetFunctionByName("::main");
		if (!function) {
			if (!function_declaration) {
				throw std::invalid_argument{"AngelScript resource script requires a unique global main"};
			}
			throw std::invalid_argument{
			    std::string{"AngelScript function declaration was not found: "} + declaration
			};
		}
		if (!function_declaration) {
			declaration = function->GetDeclaration();
		}
		if (arguments.size() != function->GetParamCount()) {
			throw std::invalid_argument{
			    std::string{"AngelScript argument count does not match "} + declaration
			};
		}
		asDWORD return_flags = 0;
		auto const return_type = function->GetReturnTypeId(&return_flags);
		if (!function_declaration && return_type == asTYPEID_VOID) {
			throw std::invalid_argument{"AngelScript resource main must return a value"};
		}
		if (!allow_asset_result || return_type != engine->GetTypeIdByDecl("fyuu::asset::Asset@") ||
		    (return_flags & asTM_INOUTREF) != asTM_NONE) {
			ValidateAngelScriptValueType(engine, return_type, return_flags, true);
		}
		prepared.reserve(arguments.size());
		/** @brief Cache real SDK input owners before globals run, including the lifetime needed by const-reference inputs. */
		for (asUINT index = 0; index < function->GetParamCount(); ++index) {
			int type = asTYPEID_VOID;
			asDWORD flags = 0;
			CheckAngelScriptStatus(
			    function->GetParam(index, &type, &flags),
			    "reading the function parameter signature"
			);
			ValidateAngelScriptValueType(engine, type, flags, false);
			prepared.push_back(PrepareAngelScriptArgument(engine, type, arguments[index]));
		}
		/** @brief CreateContext calls PrepareEngine and therefore shares the registration and diagnostic exclusion lock. */
		context = AngelScriptContext{engine->CreateContext()};
		if (!context) {
			throw std::runtime_error{
			    "AngelScript CreateContext returned null without an SDK diagnostic"
			};
		}
		if (!data.initialized) {
			auto const status = data.module->BindAllImportedFunctions();
			if (status < 0) {
				std::string imports;
				for (asUINT index = 0; index < data.module->GetImportedFunctionCount(); ++index) {
					if (!imports.empty()) {
						imports += '\n';
					}
					auto const* source = data.module->GetImportedFunctionSourceModule(index);
					imports += source ? source : "<unknown module>";
					imports += ": ";
					auto const* imported = data.module->GetImportedFunctionDeclaration(index);
					imports += imported ? imported : "<unknown imported declaration>";
				}
				CheckAngelScriptStatus(
				    status,
				    "binding imported functions for " + declaration,
				    imports
				);
			}
			auto const initialization_status = data.module->ResetGlobalVars(context.get());
			if (initialization_status < 0) {
				ThrowAngelScriptExecutionFailure(
				    context.get(),
				    "initializing globals before " + declaration,
				    initialization_status
				);
			}
			data.initialized = true;
		}
		CheckAngelScriptStatus(context->Prepare(function), "preparing " + declaration);
		for (asUINT index = 0; index < function->GetParamCount(); ++index) {
			auto const status = std::visit(
			    [&](auto const& value) -> int {
				    using Value = std::remove_cvref_t<decltype(value)>;
				    if constexpr (std::is_same_v<Value, asBYTE>) {
					    return context->SetArgByte(index, value);
				    } else if constexpr (std::is_same_v<Value, asWORD>) {
					    return context->SetArgWord(index, value);
				    } else if constexpr (std::is_same_v<Value, asDWORD>) {
					    return context->SetArgDWord(index, value);
				    } else if constexpr (std::is_same_v<Value, asQWORD>) {
					    return context->SetArgQWord(index, value);
				    } else if constexpr (std::is_same_v<Value, float>) {
					    return context->SetArgFloat(index, value);
				    } else if constexpr (std::is_same_v<Value, double>) {
					    return context->SetArgDouble(index, value);
				    } else {
					    auto const status = context->SetArgObject(index, value.get());
					    if (status >= 0 && value) {
						    auto const* slot = context->GetAddressOfArg(index);
						    if (!slot) {
							    throw std::runtime_error{
							        "AngelScript could not expose a prepared object argument slot"
							    };
						    }
						    /** @brief SetArgObject can report success after a failed by-value copy; reject its null slot before execution. */
						    void* bound_object = nullptr;
						    std::memcpy(&bound_object, slot, sizeof(bound_object));
						    if (!bound_object) {
							    throw std::bad_alloc{};
						    }
					    }
					    return status;
				    }
			    },
			    prepared[index]
			);
			CheckAngelScriptStatus(status, "setting an argument for " + declaration);
		}
		compiler_lock.unlock();
		auto const status = context->Execute();
		compiler_lock.lock();
		if (status != asEXECUTION_FINISHED) {
			ThrowAngelScriptExecutionFailure(context.get(), "executing " + declaration, status);
		}
		return ReadResult(context.get(), return_type);
	}

	/** @brief Calls an AngelScript function and copies its ordinary values. */
	std::vector<Value> InvokeAngelScript(
	    AngelScriptModuleData& data,
	    std::optional<std::string_view> function_declaration,
	    std::span<Value const> arguments,
	    AssetPackageData const* package = nullptr
	) {
		return RunAngelScript(data, function_declaration, arguments, package,
		    [](asIScriptContext* context, int type) {
			    std::vector<Value> result;
			    if (type != asTYPEID_VOID) {
				    result.push_back(ReadAngelScriptResult(context, type));
			    }
			    return result;
		    });
	}

	/** @brief Calls creation and copies the fields and any functions carried by its result. */
	AssetScriptResult ExecuteAngelScriptAsset(
	    AngelScriptModuleData& data,
	    ScriptSource const& source,
	    std::span<Value const> arguments,
	    AssetPackageData const* package
	) {
		return RunAngelScript(data, std::nullopt, arguments, package,
		    [&data, &source](asIScriptContext* context, int type) {
			    return ReadAngelScriptAssetResult(context, type, data.module.get(), source);
		    }, true);
	}
} // namespace fyuu_engine::scripting
