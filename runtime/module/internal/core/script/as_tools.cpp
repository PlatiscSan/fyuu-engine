module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <new>
#include <stdexcept>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <functional>

#include <string>

#include <cstdint>

#include <array>

#include <variant>

#include <string_view>

#include <span>
#endif

#include <angelscript.h>
#include <scriptdictionary/scriptdictionary.h>
#include <boost/scope/scope_exit.hpp>

module fyuu_engine:as_tools;
#if defined(__cpp_lib_modules)
import std;
#endif
import :script_values;
import :script_execution;
import :asset_registry;
import :as_values;
import :as_diagnostics;
import :script_image;
import :script_animation;
import :script_model;
import :script_shader;

namespace {
	/** @brief Converts native exceptions into script exceptions without unwinding through the SDK callback. */
	void ReportToolFailure(std::string_view operation, char const* reason) noexcept {
		auto* context = asGetActiveContext();
		if (!context) {
			return;
		}
		try {
			std::string message{operation};
			message += ": ";
			message += reason;
			context->SetException(message.c_str());
		} catch (...) {
			context->SetException("Native tool failed while reporting its original error");
		}
	}

	/** @brief Serializes SDK access against compilation while preserving an outer initializer's lock ownership. */
	template <class Operation>
	void RunTool(asIScriptGeneric* call, std::string_view name, Operation const& Invoke) noexcept {
		try {
			auto* execution = fyuu_engine::scripting::CurrentScriptToolExecution(call->GetEngine());
			auto const acquired = !execution->compiler_lock->owns_lock();
			if (acquired) {
				execution->compiler_lock->lock();
			}
			boost::scope::scope_exit Unlock{[execution, acquired] {
				if (acquired) {
					execution->compiler_lock->unlock();
				}
			}};
			Invoke(execution);
		} catch (std::exception const& error) {
			ReportToolFailure(name, error.what());
		} catch (...) {
			ReportToolFailure(name, "unknown native exception");
		}
	}

	/** @brief Borrows a binary-safe standard string for the duration of a synchronous tool call. */
	std::string_view StringArgument(asIScriptGeneric* call, asUINT index) {
		auto const* value = static_cast<std::string const*>(call->GetArgObject(index));
		if (!value) {
			throw std::invalid_argument{"A required string argument is null"};
		}
		return *value;
	}

	/** @brief Copies standard array/dictionary data without allowing VM objects to escape the bridge. */
	fyuu_engine::Value DataArgument(asIScriptGeneric* call, asUINT index) {
		return fyuu_engine::scripting::ReadAngelScriptObject(
		    call->GetEngine(),
		    call->GetArgTypeId(index),
		    call->GetArgObject(index)
		);
	}

	/** @brief Validates an already copied ordinary sequence for a native data-processing function. */
	std::span<fyuu_engine::Value const> ArrayValues(fyuu_engine::Value const& value) {
		auto const* array = value.GetIf<std::vector<fyuu_engine::Value>>();
		if (!array) {
			throw std::invalid_argument{"A required array argument is null or is not an array"};
		}
		return *array;
	}

	/** @brief Copies a native result into the SDK's return slot, letting the SDK acquire handle references. */
	void ReturnValue(asIScriptGeneric* call, fyuu_engine::Value const& value) {
		auto prepared = fyuu_engine::scripting::PrepareAngelScriptArgument(
		    call->GetEngine(),
		    call->GetReturnTypeId(),
		    value
		);
		auto const* object = std::get_if<fyuu_engine::scripting::AngelScriptObject>(&prepared);
		if (!object || call->SetReturnObject(object->get()) < 0) {
			throw std::runtime_error{
			    "The native result does not match the tool's registered return type"
			};
		}
	}

	void ReadSourceGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::source::Read", [&](auto* execution) {
			auto const path = StringArgument(call, 0);
			try {
				if (!execution->asset_package) {
					throw std::logic_error{"Source reads require this invocation's asset package"};
				}
				ReturnValue(
				    call,
				    {execution->asset_package->ReadSource(path)}
				);
			} catch (std::exception const& error) {
				if (path.find('\0') != path.npos) {
					throw;
				}
				throw std::runtime_error{
				    "relative file '" + std::string{path} + "': " + error.what()
				};
			}
		});
	}

	void DecodeImageGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::image::Decode", [&](auto*) {
			ReturnValue(call, fyuu_engine::scripting::DecodeImage(StringArgument(call, 0)));
		});
	}

	void ResizeImageGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::image::Resize", [&](auto*) {
			ReturnValue(
			    call,
			    {fyuu_engine::scripting::ResizeImage(
			        StringArgument(call, 0),
			        static_cast<std::int64_t>(call->GetArgQWord(1)),
			        static_cast<std::int64_t>(call->GetArgQWord(2)),
			        static_cast<std::int64_t>(call->GetArgQWord(3)),
			        static_cast<std::int64_t>(call->GetArgQWord(4)),
			        StringArgument(call, 5)
			    )}
			);
		});
	}

	void PrepareSkeletonGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::animation::PrepareSkeleton", [&](auto*) {
			auto const joints = DataArgument(call, 0);
			ReturnValue(call, fyuu_engine::scripting::PrepareSkeleton(ArrayValues(joints)));
		});
	}

	void PrepareClipGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::animation::PrepareClip", [&](auto*) {
			auto const tracks = DataArgument(call, 1);
			ReturnValue(
			    call,
			    fyuu_engine::scripting::PrepareClip(call->GetArgDouble(0), ArrayValues(tracks))
			);
		});
	}

	void PrepareSkinningGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::animation::PrepareSkinning", [&](auto*) {
			auto const influences = DataArgument(call, 1);
			ReturnValue(
			    call,
			    fyuu_engine::scripting::PrepareSkinning(
			        static_cast<std::int64_t>(call->GetArgQWord(0)),
			        ArrayValues(influences)
			    )
			);
		});
	}

	/** @brief Releases a synchronous nested callback context before its borrowed string argument dies. */
	struct CallbackContextDeleter {
		void operator()(asIScriptContext* context) const noexcept {
			context->Release();
		}
	};

	/** @brief Calls a model file reader only within the current tool invocation and copies its result bytes. */
	std::string ReadModelFile(
	    fyuu_engine::scripting::ScriptToolExecution* execution,
	    asIScriptFunction* function,
	    std::string_view file_reference
	) {
		std::string reference{file_reference};
		std::unique_ptr<asIScriptContext, CallbackContextDeleter> context{
		    execution->engine->CreateContext()
		};
		if (!context || context->Prepare(function) < 0 ||
		    context->SetArgObject(0, &reference) < 0) {
			throw std::runtime_error{"Could not prepare the model external-file callback"};
		}
		boost::scope::scope_exit Relock{[execution] {
			if (!execution->compiler_lock->owns_lock()) {
				execution->compiler_lock->lock();
			}
		}};
		execution->compiler_lock->unlock();
		auto const status = context->Execute();
		execution->compiler_lock->lock();
		if (status != asEXECUTION_FINISHED) {
			fyuu_engine::scripting::ThrowAngelScriptExecutionFailure(
			    context.get(),
			    "reading an external model file",
			    status
			);
		}
		auto const* bytes = static_cast<std::string const*>(context->GetReturnObject());
		if (!bytes) {
			throw std::runtime_error{
			    "The model external-file callback did not return string bytes"
			};
		}
		return *bytes;
	}

	void DecodeModelGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::model::Decode", [&](auto* execution) {
			/** @brief A reader may reenter the VM and mutate aliased globals, so retain input bytes outside the VM. */
			std::string const encoded{StringArgument(call, 0)};
			std::string const format{StringArgument(call, 1)};
			auto* reader = static_cast<asIScriptFunction*>(call->GetArgObject(2));
			if (!reader) {
				throw std::invalid_argument{"The model external-file callback must not be null"};
			}
			std::function<std::string(std::string_view)> const ReadExternalFile{
			    [execution, reader](std::string_view reference) {
				    return ReadModelFile(execution, reader, reference);
			    }
			};
			ReturnValue(
			    call,
			    fyuu_engine::scripting::DecodeModel(encoded, format, ReadExternalFile)
			);
		});
	}

	void PrepareShaderGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::shader::Prepare", [&](auto*) {
			auto const sources = DataArgument(call, 0);
			auto const entries = DataArgument(call, 1);
			if (call->GetArgCount() == 3) {
				auto const options = DataArgument(call, 2);
				ReturnValue(
				    call,
				    fyuu_engine::scripting::PrepareShader(
				        ArrayValues(sources),
				        ArrayValues(entries),
				        &options
				    )
				);
			} else {
				ReturnValue(
				    call,
				    fyuu_engine::scripting::PrepareShader(
				        ArrayValues(sources),
				        ArrayValues(entries),
				        nullptr
				    )
				);
			}
		});
	}

	/** @brief Constructs the opaque script result with SDK-owned field and function entries. */
	void CreateAssetResultGeneric(asIScriptGeneric* call) noexcept {
		RunTool(call, "fyuu::asset::Asset", [&](auto*) {
			auto* engine = call->GetEngine();
			auto* dictionary_type = engine->GetTypeInfoByDecl("dictionary");
			fyuu_engine::scripting::AngelScriptObject result{
			    CScriptDictionary::Create(engine), {engine, dictionary_type}
			};
			if (!result) {
				throw std::bad_alloc{};
			}
			auto* data = static_cast<CScriptDictionary*>(result.get());
			data->Set("fields", call->GetArgAddress(0), call->GetArgTypeId(0));
			auto const* functions = static_cast<CScriptDictionary const*>(call->GetArgObject(1));
			data->Set("functions", &functions,
			    dictionary_type->GetTypeId() | asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST);
			if (call->SetReturnObject(data) < 0) {
				throw std::runtime_error{"Could not return the asset creation result"};
			}
		});
	}

	/** @brief Retains an opaque Asset using the underlying dictionary's SDK lifetime. */
	void RetainAssetResult(asIScriptGeneric* call) {
		static_cast<CScriptDictionary*>(call->GetObject())->AddRef();
	}

	/** @brief Releases the reference owned by an AngelScript Asset handle. */
	void ReleaseAssetResult(asIScriptGeneric* call) {
		static_cast<CScriptDictionary*>(call->GetObject())->Release();
	}

	/** @brief Describes one concrete SDK registration, including overloads with distinct declarations. */
	struct ToolBinding {
		char const* name_space;
		char const* declaration;
		asGENFUNC_t Function;
	};
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Registers the concrete native tools after the standard string/container add-ons. */
	void RegisterAngelScriptTools(asIScriptEngine* engine) {
		std::string const previous{engine->GetDefaultNamespace()};
		boost::scope::scope_exit RestoreNamespace{[engine, &previous] {
			engine->SetDefaultNamespace(previous.c_str());
		}};
		auto const CheckAssetRegistration = [](int status, std::string_view operation) {
			if (status < 0) {
				throw std::runtime_error{"Could not register AngelScript asset " +
				    std::string{operation} + " (" + std::to_string(status) + ")"};
			}
		};
		CheckAssetRegistration(engine->SetDefaultNamespace("fyuu::asset"), "namespace");
		CheckAssetRegistration(engine->RegisterObjectType("Asset", 0, asOBJ_REF), "type");
		CheckAssetRegistration(engine->RegisterObjectBehaviour("Asset", asBEHAVE_ADDREF, "void f()",
		    asFUNCTION(RetainAssetResult), asCALL_GENERIC), "retain behaviour");
		CheckAssetRegistration(engine->RegisterObjectBehaviour("Asset", asBEHAVE_RELEASE, "void f()",
		    asFUNCTION(ReleaseAssetResult), asCALL_GENERIC), "release behaviour");
		asGENFUNC_t const CreateAsset = CreateAssetResultGeneric;
		CheckAssetRegistration(engine->RegisterObjectBehaviour("Asset", asBEHAVE_FACTORY,
		    "Asset@ f(const dictionary &in, const dictionary &in)",
		    asFUNCTION(CreateAsset), asCALL_GENERIC), "dictionary factory");
		CheckAssetRegistration(engine->RegisterObjectBehaviour("Asset", asBEHAVE_FACTORY,
		    "Asset@ f(const ?&in, const dictionary &in)",
		    asFUNCTION(CreateAsset), asCALL_GENERIC), "value factory");
		if (engine->SetDefaultNamespace("fyuu::model") < 0 ||
		    engine->RegisterFuncdef("string ExternalFileReader(const string &in file_reference)") <
		        0) {
			throw std::runtime_error{
			    "Could not register the model external-file callback signature"
			};
		}
		static constexpr std::array s_tools{
		    ToolBinding{
		        "fyuu::source",
		        "string Read(const string &in)",
		        ReadSourceGeneric
		    },
		    ToolBinding{"fyuu::image", "dictionary@ Decode(const string &in)", DecodeImageGeneric},
		    ToolBinding{
		        "fyuu::image",
		        "string Resize(const string &in, int64, int64, int64, int64, const string &in)",
		        ResizeImageGeneric
		    },
		    ToolBinding{
		        "fyuu::animation",
		        "dictionary@ PrepareSkeleton(const array<any> &in)",
		        PrepareSkeletonGeneric
		    },
		    ToolBinding{
		        "fyuu::animation",
		        "dictionary@ PrepareClip(double, const array<any> &in)",
		        PrepareClipGeneric
		    },
		    ToolBinding{
		        "fyuu::animation",
		        "dictionary@ PrepareSkinning(int64, const array<any> &in)",
		        PrepareSkinningGeneric
		    },
		    ToolBinding{
		        "fyuu::model",
		        "dictionary@ Decode(const string &in, const string &in, ExternalFileReader@+)",
		        DecodeModelGeneric
		    },
		    ToolBinding{
		        "fyuu::shader",
		        "dictionary@ Prepare(const array<any> &in, const array<any> &in)",
		        PrepareShaderGeneric
		    },
		    ToolBinding{
		        "fyuu::shader",
		        "dictionary@ Prepare(const array<any> &in, const array<any> &in, const dictionary "
		        "&in)",
		        PrepareShaderGeneric
		    }
		};
		for (auto const& binding : s_tools) {
			if (engine->SetDefaultNamespace(binding.name_space) < 0 ||
			    engine->RegisterGlobalFunction(
			        binding.declaration,
			        asFUNCTION(binding.Function),
			        asCALL_GENERIC
			    ) < 0) {
				throw std::runtime_error{
				    std::string{"Could not register native tool "} + binding.name_space +
				    "::" + binding.declaration
				};
			}
		}
	}
} // namespace fyuu_engine::scripting
