module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>
#include <iterator>

#include <cstring>
#include <string>

#include <limits>

#include <cstdint>
#include <tuple>

#include <variant>

#include <string_view>

#include <filesystem>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <slang.h>
#include <slang-com-ptr.h>
#include <boost/container/small_vector.hpp>
#include <boost/container_hash/hash.hpp>

module fyuu_rhi:slang_compiler;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :pipeline;
import :resource;
import :cache_disk;
import :cache_lru;
import :slang_session;

namespace fyuu_rhi::shader {
	using Program = pipeline::SlangPipelineProgramDescriptor;
	using ShaderCode = std::variant<std::vector<std::byte>, Slang::ComPtr<slang::IBlob>>;

	SlangStage ShaderStage(fyuu_rhi::pipeline::Stage stage) {
		using enum fyuu_rhi::pipeline::Stage;
		switch (stage) {
			case Vertex:
				return SLANG_STAGE_VERTEX;
			case Fragment:
				return SLANG_STAGE_FRAGMENT;
			case Hull:
				return SLANG_STAGE_HULL;
			case Domain:
				return SLANG_STAGE_DOMAIN;
			case Geometry:
				return SLANG_STAGE_GEOMETRY;
			case Compute:
				return SLANG_STAGE_COMPUTE;
			case Task:
				return SLANG_STAGE_AMPLIFICATION;
			case Mesh:
				return SLANG_STAGE_MESH;
			case RayGeneration:
				return SLANG_STAGE_RAY_GENERATION;
			case Miss:
				return SLANG_STAGE_MISS;
			case ClosestHit:
				return SLANG_STAGE_CLOSEST_HIT;
			case AnyHit:
				return SLANG_STAGE_ANY_HIT;
			case Intersection:
				return SLANG_STAGE_INTERSECTION;
			case Callable:
				return SLANG_STAGE_CALLABLE;
			default:
				throw std::invalid_argument("Invalid shader stage");
		}
	}

	/** @brief Rejects unknown, unbounded and overflowing reflection values. */
	std::uint32_t CheckedUint32(std::size_t value, std::string_view subject) {
		if (value == SLANG_UNKNOWN_SIZE || value == SLANG_UNBOUNDED_SIZE ||
		    value > std::numeric_limits<std::uint32_t>::max()) {
			throw std::runtime_error(
			    std::format("Slang reported an unsupported {} value ({})", subject, value)
			);
		}
		return static_cast<std::uint32_t>(value);
	}

	/** @brief Returns the total element count of a reflected variable across all dimensions. */
	std::uint32_t BindingCount(slang::TypeLayoutReflection* type) {
		if (!type->isArray()) {
			return 1;
		}
		return CheckedUint32(type->getTotalArrayElementCount(), "array size");
	}

	/** @brief Combines the resource shape and access flags exposed by Slang. */
	fyuu_rhi::ResourceFlags BindingFlags(
	    slang::ParameterCategory category,
	    slang::TypeLayoutReflection* type
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		using Binding = slang::BindingType;
		using Category = slang::ParameterCategory;
		auto* leaf = type->unwrapArray();
		auto const binding =
		    leaf && leaf->getBindingRangeCount() ? leaf->getBindingRangeType(0) : Binding::Unknown;
		switch (binding) {
			case Binding::Sampler:
				return {Bits::SamplerBinding};
			case Binding::ConstantBuffer:
			case Binding::InlineUniformData:
				return {Bits::UniformBuffer};
			case Binding::Texture:
			case Binding::InputRenderTarget:
				return {Bits::TextureBinding};
			case Binding::MutableTexture:
				return {Bits::StorageBinding};
			case Binding::TypedBuffer:
			case Binding::RawBuffer:
				return {Bits::StorageBuffer, Bits::TextureBinding};
			case Binding::MutableTypedBuffer:
			case Binding::MutableRawBuffer:
				return {Bits::StorageBuffer, Bits::StorageBinding};
			case Binding::CombinedTextureSampler:
				return {Bits::TextureBinding, Bits::SamplerBinding};
			case Binding::RayTracingAccelerationStructure:
				return {Bits::AccelerationStructure};
			default:
				break;
		}
		switch (category) {
			case Category::ConstantBuffer:
				return {Bits::UniformBuffer};
			case Category::SamplerState:
				return {Bits::SamplerBinding};
			case Category::ShaderResource:
			case Category::UnorderedAccess: {
				auto const access = category == Category::ShaderResource ? Bits::TextureBinding :
				                                                           Bits::StorageBinding;
				auto const shape = leaf ?
				    leaf->getResourceShape() & SLANG_RESOURCE_BASE_SHAPE_MASK :
				    SLANG_RESOURCE_NONE;
				if (shape == SLANG_STRUCTURED_BUFFER || shape == SLANG_BYTE_ADDRESS_BUFFER) {
					return {Bits::StorageBuffer, access};
				}
				return {access};
			}
			default:
				return {};
		}
	}

	/** @brief Tests whether the target layout exposes the requested register category. */
	bool HasCategory(slang::VariableLayoutReflection* variable, slang::ParameterCategory category) {
		for (unsigned index = 0u; index < variable->getCategoryCount(); ++index) {
			if (variable->getCategoryByIndex(index) == category) {
				return true;
			}
		}
		return false;
	}

	/** @brief Copies direct fields while the Slang session owns their names and type layouts. */
	[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> ReflectFields(
	    slang::TypeLayoutReflection* scope
	) {
		using Kind = pipeline::GlobalVariableMetadata::Kind;
		using Type = slang::TypeReflection::Kind;
		std::vector<pipeline::GlobalVariableMetadata> fields;
		fields.reserve(scope->getFieldCount());
		for (unsigned i = 0; i < scope->getFieldCount(); ++i) {
			auto* variable = scope->getFieldByIndex(i);
			auto* declared = variable->getTypeLayout();
			auto* type = declared->unwrapArray();
			auto& field = fields.emplace_back();
			field.name = variable->getName();
			field.count = BindingCount(declared);

			if (type->getKind() == Type::ConstantBuffer &&
			    HasCategory(variable, slang::ParameterCategory::PushConstantBuffer)) {
				type = type->getElementTypeLayout();
			}
			auto* contents = type;
			switch (type->getKind()) {
				case Type::ParameterBlock:
					field.kind = Kind::ParameterBlock;
					type = type->getElementTypeLayout();
					contents = type;
					break;
				case Type::Struct:
					field.kind = Kind::Struct;
					break;
				case Type::ConstantBuffer:
				case Type::TextureBuffer:
				case Type::ShaderStorageBuffer:
				case Type::SamplerState:
				case Type::Resource:
					field.kind = Kind::Resource;
					field.flags = BindingFlags(variable->getCategory(), type);
					contents = type->getElementTypeLayout();
					break;
				default:
					break;
			}

			Slang::ComPtr<slang::IBlob> name;
			if (SLANG_FAILED(type->getType()->getFullName(name.writeRef())) || !name) {
				throw std::runtime_error(std::format("Missing Slang type name for '{}'", field.name));
			}
			field.type_name.assign(
			    static_cast<char const*>(name->getBufferPointer()), name->getBufferSize()
			);
			if (contents && contents->getKind() == Type::Struct) {
				field.members = ReflectFields(contents);
			}
		}
		return fields;
	}

	/** @brief Describes one logical descriptor range during native pipeline layout creation. */
	struct DescriptorBinding {
		ResourceFlags flags;
		std::uint32_t slot;
		std::uint32_t space;
		std::uint32_t count;
	};

	/** @brief Borrows the path from a parameter block's element to one resource. */
	struct BindingLocation {
		slang::VariableLayoutReflection* variable;
		slang::VariableLayoutReflection* block = nullptr;
		BindingLocation const* parent = nullptr;

		/** @brief Field offsets are relative to each enclosing struct, including the block element. */
		[[nodiscard]] std::uint32_t Offset(slang::ParameterCategory category) const {
			std::size_t offset = 0;
			for (auto const* field = this; field; field = field->parent) {
				offset += CheckedUint32(field->variable->getOffset(category), "binding offset");
			}
			return CheckedUint32(offset, "binding slot");
		}

		[[nodiscard]] std::uint32_t Space(slang::ParameterCategory category) const {
			return CheckedUint32(
			    block ? block->getOffset(slang::ParameterCategory::SubElementRegisterSpace) :
			            variable->getBindingSpace(category),
			    "binding space"
			);
		}
	};

	/** @brief Walks the same linked declarations in logical and native register layouts. */
	void VisitBindings(
	    slang::ProgramLayout* layout,
	    slang::ProgramLayout* native_layout,
	    auto const& Visit,
	    auto const&... PushConstants
	) {
		using Category = slang::ParameterCategory;
		using Kind = slang::TypeReflection::Kind;
		constexpr auto slot_category = Category::DescriptorTableSlot;
		auto VisitField =
		    [&](this auto const& Self, BindingLocation field, BindingLocation native) -> void {
			auto* type = field.variable->getTypeLayout();
			if (type->getKind() == Kind::Struct) {
				auto* native_type = native.variable->getTypeLayout();
				if (type->getFieldCount() != native_type->getFieldCount()) {
					throw std::runtime_error("Mismatched Slang parameter block fields");
				}
				for (unsigned i = 0; i < type->getFieldCount(); ++i) {
					Self(
					    {type->getFieldByIndex(i), field.block, &field},
					    {native_type->getFieldByIndex(i), native.block, &native}
					);
				}
				return;
			}
			if (type->unwrapArray()->getKind() == Kind::ParameterBlock) {
				throw std::invalid_argument(
				    "Resource groups require individual global parameter blocks"
				);
			}
			if (!HasCategory(field.variable, slot_category)) {
				return;
			}
			auto const flags = BindingFlags(field.variable->getCategory(), type);
			if (!flags.Empty()) {
				auto const slot = field.Offset(slot_category);
				Visit(
				    DescriptorBinding{flags, slot, field.Space(slot_category), BindingCount(type)},
				    native
				);
			}
		};

		if (layout->getParameterCount() != native_layout->getParameterCount()) {
			throw std::runtime_error("Mismatched Slang program layouts");
		}
		for (unsigned i = 0; i < layout->getParameterCount(); ++i) {
			auto* variable = layout->getParameterByIndex(i);
			auto* native = native_layout->getParameterByIndex(i);
			auto* type = variable->getTypeLayout();
			if (HasCategory(variable, Category::PushConstantBuffer)) {
				(PushConstants(variable, native), ...);
				continue;
			}
			if (type->getKind() != Kind::ParameterBlock) {
				VisitField({variable}, {native});
				continue;
			}

			auto* native_type = native->getTypeLayout();
			auto* container = type->getContainerVarLayout();
			/// @brief Ordinary data shares one implicit constant buffer ahead of resource fields.
			if (HasCategory(container, slot_category)) {
				BindingLocation const buffer{container, variable};
				auto const slot = buffer.Offset(slot_category);
				Visit(
				    DescriptorBinding{
				        {ResourceFlagBits::UniformBuffer}, slot, buffer.Space(slot_category), 1
				    },
				    BindingLocation{native_type->getContainerVarLayout(), native}
				);
			}
			VisitField(
			    {type->getElementVarLayout(), variable},
			    {native_type->getElementVarLayout(), native}
			);
		}
	}

	/** @brief Combines the Slang build tag with the entry's options and transitive dependencies. */
	[[nodiscard]] std::string ShaderCacheKey(
	    slang::IComponentType* linked,
	    std::size_t index,
	    std::string_view build_tag
	) {
		Slang::ComPtr<slang::IBlob> hash;
		linked->getEntryPointHash(static_cast<SlangInt>(index), 0, hash.writeRef());
		if (!hash || !hash->getBufferSize()) {
			return {};
		}
		std::string key{build_tag};
		key.append(static_cast<char const*>(hash->getBufferPointer()), hash->getBufferSize());
		return key;
	}

	/** @brief One uncached entry and its independent Slang outputs. */
	struct PendingCompile {
		std::string key;
		std::size_t entry_index;
		Slang::ComPtr<slang::IBlob> code;
		Slang::ComPtr<slang::IBlob> diagnostics;
		SlangResult status;
	};

	void CompilePending(slang::IComponentType* linked, std::span<PendingCompile> pending);

	/** @brief Keeps the logger's concrete type in each backend. */
	template <class Logger> struct Compiler {
		Program const& program;
		Logger Log;
		slang::IGlobalSession* global = GetThreadSlangSession();

		[[noreturn]] void Reject(std::string_view message) const {
			Log(log::Level::Error, message);
			throw std::invalid_argument(std::string(message));
		}

		/** @brief Converts a Slang status and its diagnostics into the engine exception model. */
		void Check(
		    slang::IBlob* diagnostics,
		    SlangResult result,
		    std::string_view operation
		) const {
			if (SLANG_FAILED(result)) {
				auto message = diagnostics ?
				    std::string_view(
				        static_cast<char const*>(diagnostics->getBufferPointer()),
				        diagnostics->getBufferSize()
				    ) :
				    std::string_view{};
				auto error = std::format("Slang {} failed ({}): {}", operation, result, message);
				Log(log::Level::Error, error);
				throw std::runtime_error(error);
			}
		}

		/** @brief The first target generates code, any other targets supply reflection only. */
		[[nodiscard]] Slang::ComPtr<slang::ISession> CreateSession(
		    std::span<slang::TargetDesc const> targets
		) const {
			std::vector<std::string> paths;
			std::vector<char const*> search_paths;
			paths.reserve(program.include_paths.size());
			search_paths.reserve(program.include_paths.size());
			for (auto const& path : program.include_paths) {
				paths.push_back(path.generic_string());
				search_paths.push_back(paths.back().c_str());
			}
			std::vector<slang::PreprocessorMacroDesc> macros;
			macros.reserve(program.macros.size());
			for (auto const& macro : program.macros) {
				macros.push_back({macro.name.c_str(), macro.value.c_str()});
			}

			auto const debug_info = program.enable_debug_info ? SLANG_DEBUG_INFO_LEVEL_MAXIMAL :
			                                                    SLANG_DEBUG_INFO_LEVEL_NONE;
			slang::CompilerOptionEntry options[]{
			    {slang::CompilerOptionName::Optimization,
				 {slang::CompilerOptionValueKind::Int, static_cast<int>(program.optimization)}},
			    {slang::CompilerOptionName::DebugInformation,
				 {slang::CompilerOptionValueKind::Int, static_cast<int>(debug_info)}}
			};
			slang::SessionDesc const desc{
			    .targets = targets.data(),
			    .targetCount = static_cast<SlangInt>(targets.size()),
			    .defaultMatrixLayoutMode = program.matrix_layout == Program::MatrixLayout::RowMajor ?
			        SLANG_MATRIX_LAYOUT_ROW_MAJOR : SLANG_MATRIX_LAYOUT_COLUMN_MAJOR,
			    .searchPaths = search_paths.data(),
			    .searchPathCount = static_cast<SlangInt>(search_paths.size()),
			    .preprocessorMacros = macros.data(),
			    .preprocessorMacroCount = static_cast<SlangInt>(macros.size()),
			    .compilerOptionEntries = options,
			    .compilerOptionEntryCount = std::size(options)
			};

			Slang::ComPtr<slang::ISession> session;
			auto const status = global->createSession(desc, session.writeRef());
			Check(nullptr, status, "session creation");
			return session;
		}

		/** @brief Resolves an entry point in exactly one of the program's explicit modules. */
		[[nodiscard]] Slang::ComPtr<slang::IEntryPoint> ResolveEntryPoint(
		    std::span<slang::IModule* const> modules,
		    Program::EntryPoint const& entry
		) const {
			Slang::ComPtr<slang::IEntryPoint> selected;
			for (auto* module : modules) {
				Slang::ComPtr<slang::IEntryPoint> candidate;
				auto const status =
				    module->findEntryPointByName(entry.name.c_str(), candidate.writeRef());
				if (SLANG_FAILED(status) || !candidate) {
					continue;
				}
				if (selected) {
					Reject("Ambiguous Slang entry point: " + entry.name);
				}
				selected = std::move(candidate);
			}
			if (!selected) {
				Reject("Missing Slang entry point: " + entry.name);
			}
			return selected;
		}

		/** @brief Preserves the explicit module and entry order for both source and compiled input. */
		[[nodiscard]] Slang::ComPtr<slang::IComponentType> LinkModules(
		    slang::ISession* session,
		    std::span<slang::IModule* const> modules
		) const {
			Slang::ComPtr<slang::IBlob> diagnostics;
			std::vector<Slang::ComPtr<slang::IEntryPoint>> entries;
			std::vector<slang::IComponentType*> components;
			entries.reserve(program.entry_points.size());
			components.reserve(modules.size() + program.entry_points.size());
			components.insert(components.end(), modules.begin(), modules.end());
			for (auto const& entry : program.entry_points) {
				entries.push_back(ResolveEntryPoint(modules, entry));
				components.push_back(entries.back().get());
			}

			Slang::ComPtr<slang::IComponentType> composite;
			auto const composition = session->createCompositeComponentType(
			    components.data(),
			    static_cast<SlangInt>(components.size()),
			    composite.writeRef(),
			    diagnostics.writeRef()
			);
			Check(diagnostics.get(), composition, "composition");
			Slang::ComPtr<slang::IComponentType> linked;
			auto const status = composite->link(linked.writeRef(), diagnostics.writeRef());
			Check(diagnostics.get(), status, "link");
			return linked;
		}

		/** @brief Loads shader sources before linking the selected entries. */
		[[nodiscard]] Slang::ComPtr<slang::IComponentType> LinkProgram(
		    slang::ISession* session
		) const {
			if (program.modules.empty()) {
				Reject("Slang requires at least one module");
			}
			Slang::ComPtr<slang::IBlob> diagnostics;
			std::vector<slang::IModule*> modules;
			modules.reserve(program.modules.size());
			for (auto const& source : program.modules) {
				auto path = source.name + ".slang";
				auto* module = session->loadModuleFromSourceString(
				    source.name.c_str(),
				    path.c_str(),
				    source.source.c_str(),
				    diagnostics.writeRef()
				);
				Check(diagnostics.get(), module ? SLANG_OK : SLANG_FAIL, source.name);
				modules.push_back(module);
			}
			return LinkModules(session, modules);
		}

		/** @brief Retrieves the requested target layout with its own diagnostics. */
		[[nodiscard]] slang::ProgramLayout* Layout(
		    slang::IComponentType* linked,
		    SlangInt target
		) const {
			Slang::ComPtr<slang::IBlob> diagnostics;
			auto* layout = linked->getLayout(target, diagnostics.writeRef());
			Check(
			    diagnostics.get(),
			    layout ? SLANG_OK : SLANG_FAIL,
			    target ? "binding reflection" : "reflection"
			);
			return layout;
		}

		/** @brief Restricts the disk lock to one cache read or atomic write. */
		void AccessShader(
		    cache::DiskCache& disk_cache,
		    std::string_view key,
		    SlangCompileTarget format,
		    auto const& Operation
		) const {
			if (key.empty()) {
				return;
			}
			char const* backend;
			char const* file;
			switch (format) {
				case SLANG_WGSL:
					backend = "webgpu";
					file = "entry.wgsl";
					break;
				case SLANG_SPIRV:
					backend = "vulkan";
					file = "entry.spv";
					break;
				case SLANG_DXIL:
					backend = "d3d12";
					file = "entry.dxil";
					break;
				default:
					Reject("Unsupported Slang shader cache target");
			}
			try {
				disk_cache.WithShaderDirectory(
				    key,
				    backend,
				    program.modules.front().name,
				    [&](auto const& path) {
					    Operation(path / file);
				    }
				);
			} catch (std::filesystem::filesystem_error const& error) {
				Log(log::Level::Warning, error.what());
			}
		}

		[[nodiscard]] std::vector<std::byte> ReadShader(
		    cache::DiskCache& disk_cache,
		    std::string_view key,
		    SlangCompileTarget format
		) const {
			std::vector<std::byte> cached;
			AccessShader(disk_cache, key, format, [&](auto const& path) {
				cached = cache::ReadBytes(path);
			});
			if (format == SLANG_WGSL) {
				if (cached.empty()) {
					return {};
				}
				std::string_view const source{
				    reinterpret_cast<char const*>(cached.data()),
				    cached.size()
				};
				if (!source.contains("fn ") || !source.contains('}') || source.contains('\0')) {
					return {};
				}
				return cached;
			}
			bool const valid = format == SLANG_SPIRV ?
			    cached.size() >= 20 && cached.size() % 4 == 0 &&
			        std::memcmp(cached.data(), "\x03\x02\x23\x07", 4) == 0 :
			    cached.size() >= 32 && std::memcmp(cached.data(), "DXBC", 4) == 0;
			if (!valid) {
				return {};
			}
			return cached;
		}

		/** @brief Links cache hits and compiled blobs back to the original entry order. */
		[[nodiscard]] std::vector<ShaderCode> CompileEntryPoints(
		    cache::DiskCache& disk_cache,
		    slang::IComponentType* linked,
		    SlangCompileTarget format
		) const {
			auto const tag = global->getBuildTagString();
			std::vector<ShaderCode> output(program.entry_points.size());
			std::vector<PendingCompile> pending;
			for (std::size_t i = 0; i < output.size(); ++i) {
				auto key = ShaderCacheKey(linked, i, tag);
				auto cached = ReadShader(disk_cache, key, format);
				if (cached.empty()) {
					pending.push_back({std::move(key), i});
				} else {
					output[i] = std::move(cached);
				}
			}
			CompilePending(linked, pending);
			for (auto& task : pending) {
				auto const& name = program.entry_points[task.entry_index].name;
				Check(task.diagnostics.get(), task.status, name);
				auto const size = task.code ? task.code->getBufferSize() : 0u;
				if (!size) {
					throw std::runtime_error(
					    std::string(
					        format == SLANG_WGSL      ? "Empty WGSL for " :
					            format == SLANG_SPIRV ? "Empty SPIR-V for " :
					                                    "Empty DXIL for "
					    ) +
					    name
					);
				}
				bool failed = false;
				AccessShader(disk_cache, task.key, format, [&](auto const& path) {
					failed = !cache::WriteFileAtomically(
					    path,
					    {static_cast<std::byte const*>(task.code->getBufferPointer()), size}
					);
				});
				if (failed) {
					Log(log::Level::Warning, "Failed to write shader cache file");
				}
				output[task.entry_index] = std::move(task.code);
			}
			return output;
		}
	};

	/** @brief Retains compiled Slang modules without keeping a session or a reflected layout alive. */
	struct CompiledModules {
		struct Module {
			std::string name;
			Slang::ComPtr<slang::IBlob> code;
			std::size_t index;
		};

		std::vector<Module> modules;
		std::vector<Program::EntryPoint> entries;
		std::size_t explicit_count;
		SlangProfileID profile;
		Program::MatrixLayout matrix_layout;
		Program::Optimization optimization;
		bool enable_debug_info;

		/** @brief Includes imported modules in load order and records the explicit link order. */
		[[nodiscard]] static CompiledModules Capture(
		    slang::ISession* session,
		    Program const& program,
		    SlangProfileID profile
		) {
			CompiledModules result{
			    .entries = {program.entry_points.begin(), program.entry_points.end()},
			    .explicit_count = program.modules.size(),
			    .profile = profile,
			    .matrix_layout = program.matrix_layout,
			    .optimization = program.optimization,
			    .enable_debug_info = program.enable_debug_info
			};
			auto const count = session->getLoadedModuleCount();
			result.modules.reserve(static_cast<std::size_t>(count));
			for (SlangInt i = 0; i < count; ++i) {
				auto* module = session->getLoadedModule(i);
				auto const name = module->getName();
				auto const entry = std::ranges::find(program.modules, name, &Program::Module::name);
				Slang::ComPtr<slang::IBlob> code;
				if (SLANG_FAILED(module->serialize(code.writeRef())) || !code) {
					throw std::runtime_error(std::format("Failed to serialize Slang module {}", name));
				}
				result.modules.push_back({
				    name, std::move(code), static_cast<std::size_t>(entry - program.modules.begin())
				});
			}
			return result;
		}

		struct Layouts {
			/// @brief Keep the blob identities in the cache key unique until eviction.
			boost::container::small_vector<Slang::ComPtr<slang::IBlob>, 4> blobs;
			Slang::ComPtr<slang::ISession> session;
			Slang::ComPtr<slang::IComponentType> linked;
			slang::ProgramLayout* layout;
			slang::ProgramLayout* native;
		};

		/** @brief Shares linked layouts across reflection calls on the owning Slang thread. */
		[[nodiscard]] Layouts GetLayouts(SlangCompileTarget format) const {
			Program const program{
			    .entry_points = entries,
			    .optimization = optimization,
			    .matrix_layout = matrix_layout,
			    .enable_debug_info = enable_debug_info
			};
			Compiler compiler{program, [](log::Level, std::string_view) {}};
			auto Link = [&] {
				/// @brief Use SPIR-V for logical binding spaces on targets with native register layouts.
				slang::TargetDesc const targets[]{
				    {.format = format, .profile = profile},
				    {.format = SLANG_SPIRV}
				};
				auto const target_count = format == SLANG_DXIL || format == SLANG_METAL ? 2u : 1u;
				auto session = compiler.CreateSession({targets, target_count});
				std::vector<slang::IModule*> inputs(explicit_count);
				for (auto const& module : modules) {
					Slang::ComPtr<slang::IBlob> diagnostics;
					auto const path = std::format("{}.slang", module.name);
					auto* input = session->loadModuleFromIRBlob(
					    module.name.c_str(),
					    path.c_str(),
					    module.code.get(),
					    diagnostics.writeRef()
					);
					compiler.Check(diagnostics.get(), input ? SLANG_OK : SLANG_FAIL, module.name);
					if (module.index < explicit_count) {
						inputs[module.index] = input;
					}
				}
				if (std::ranges::contains(inputs, nullptr)) {
					throw std::runtime_error("Missing compiled Slang module");
				}
				auto linked = compiler.LinkModules(session.get(), inputs);
				auto* native = compiler.Layout(linked.get(), 0);
				auto* layout = target_count == 2u ? compiler.Layout(linked.get(), 1) : native;
				Layouts result{{}, std::move(session), std::move(linked), layout, native};
				for (auto const& module : modules) {
					result.blobs.push_back(module.code);
				}
				return result;
			};
			if (format == SLANG_METAL) {
				return Link();
			}
			using Modules = boost::container::
			    small_vector<std::tuple<slang::IBlob*, std::size_t, std::string>, 4>;
			using Entries =
			    boost::container::small_vector<std::pair<std::string, pipeline::Stage>, 4>;
			Modules sources;
			for (auto const& module : modules) {
				sources.emplace_back(module.code.get(), module.index, module.name);
			}
			Entries points;
			for (auto const& entry : entries) {
				points.emplace_back(entry.name, entry.stage);
			}
			auto key = std::tuple{
			    format,
			    profile,
			    matrix_layout,
			    optimization,
			    enable_debug_info,
			    explicit_count,
			    std::move(sources),
			    std::move(points)
			};
			using Key = decltype(key);
			/// @brief Initialize after the thread's global session so cached sessions die first.
			static thread_local cache::QueryCache<Key, Layouts, 8u, boost::hash<Key>> s_layouts;
			return s_layouts.GetOrCreate(key, Link);
		}

		/** @brief Retains both layouts throughout the callback, including nested queries. */
		auto WithLayouts(SlangCompileTarget format, auto const& Reflect) const {
			auto const layouts = GetLayouts(format);
			return Reflect(layouts.layout, layouts.native);
		}

		/** @brief Reflects the global scope without exposing its implicit container or entry points. */
		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> ReflectGlobalVariables(
		    SlangCompileTarget format
		) const {
			return WithLayouts(format, [](slang::ProgramLayout* layout, slang::ProgramLayout*) {
				using Type = slang::TypeReflection::Kind;
				auto* scope = layout->getGlobalParamsTypeLayout();
				if (scope->getKind() == Type::ConstantBuffer ||
				    scope->getKind() == Type::ParameterBlock) {
					scope = scope->getElementTypeLayout();
				}
				return ReflectFields(scope);
			});
		}
	};
} // namespace fyuu_rhi::shader
