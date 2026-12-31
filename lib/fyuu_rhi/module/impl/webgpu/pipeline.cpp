module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <string>

#include <cstdint>
#include <type_traits>

#include <array>

#include <optional>
#include <variant>

#include <string_view>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)
#include <slang.h>
#include <slang-com-ptr.h>

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import plastic;
import :pipeline;
import :slang_compiler;
import :webgpu_shared_handle;
import :webgpu_instance;
import :webgpu_logical_device;
import :webgpu_resource;
import :webgpu_utility;
import :core;
import :resource;
import :pipeline_dispatching;
import :pipeline_validation;
import :logical_device_dispatching;
import :webgpu_pipeline;

namespace fyuu_rhi::webgpu {
	[[nodiscard]] LogicalDevice Pipeline::GetLogicalDevice() const noexcept {
		return GetHeader().device;
	}

	bool Pipeline::UsesNativeImmediates() const noexcept {
		return GetHeader().native_immediates;
	}

	[[nodiscard]] plastic::InlineShared<ProgramBindings> Pipeline::GetLayout() const noexcept {
		return GetHeader().layout;
	}
} // namespace fyuu_rhi::webgpu

namespace {
	using fyuu_rhi::ResourceFlagBits;
	using fyuu_rhi::log::Level;
	using fyuu_rhi::shader::CheckedUint32;
	using fyuu_rhi::webgpu::LogicalDevice;
	using fyuu_rhi::webgpu::Pipeline;
	using fyuu_rhi::webgpu::PipelineHeader;
	using fyuu_rhi::webgpu::ProgramBindings;
	using fyuu_rhi::webgpu::ResourceGroup;
	using fyuu_rhi::webgpu::ResourceGroupBuilder;

	struct RejectBinding {
		fyuu_rhi::webgpu::LogicalDevice device;

		[[noreturn]] void operator()(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const {
			device.WriteLog(Level::Error, message, location);
			throw std::invalid_argument(std::string(message));
		}
	};

	/** @brief Replaces one array element without resolving the shader path until Build. */
	void SetBinding(
	    ResourceGroupBuilder& builder,
	    std::string_view path,
	    std::uint32_t array_element,
	    ResourceGroupBuilder::Value&& value
	) {
		if (path.empty() || path.front() == '.' || path.back() == '.' || path.contains("..") ||
		    path.contains('\0')) {
			RejectBinding{builder.device}("Invalid WebGPU resource binding path");
		}
		for (auto& binding : builder.bindings) {
			if (binding.array_element == array_element && binding.path == path) {
				binding.value = std::move(value);
				return;
			}
		}
		builder.bindings.push_back({std::string(path), std::move(value), array_element});
	}

	void ValidateBindingSampler(
	    ResourceGroupBuilder const& builder,
	    fyuu_rhi::webgpu::Sampler const& sampler
	) {
		auto const device = sampler.GetLogicalDevice();
		if (!sampler || !device || !builder.device || device->Get() != builder.device->Get()) {
			RejectBinding{builder.device}("The WebGPU sampler must belong to the group's device");
		}
	}

	/** @brief One WGSL declaration and its bound elements, borrowed only during Build. */
	struct BindingRange {
		std::span<ResourceGroupBuilder::Binding const> elements;
		fyuu_rhi::shader::DescriptorBinding binding;
		bool texel_buffer;
	};

	/** @brief Resolve variable names relative to a parameter block independently of the group name. */
	[[nodiscard]] std::vector<BindingRange> ResolveBindings(
	    ResourceGroupBuilder const& builder,
	    ProgramBindings const& program
	) {
		using Binding = ResourceGroupBuilder::Binding;
		RejectBinding const Reject{builder.device};
		std::vector<BindingRange> ranges;
		ranges.reserve(builder.bindings.size());
		std::size_t matched = 0;
		program.modules.WithLayouts(SLANG_WGSL, [&](auto* layout, auto* native) {
			std::string path;
			auto Append = [&](this auto const& Self,
			                  fyuu_rhi::shader::BindingLocation const& field) -> void {
				if (field.parent && (field.parent->parent || !field.block)) {
					Self(*field.parent);
					path += '.';
				}
				/// @brief The implicit uniform buffer uses the block variable's own name.
				auto* variable = field.block && !field.parent ? field.block : field.variable;
				auto const* name = variable->getName();
				if (!name || !*name) {
					throw std::runtime_error("Missing WebGPU shader variable name");
				}
				path += name;
			};
			fyuu_rhi::shader::VisitBindings(
			    layout,
			    native,
			    [&](auto const& binding, auto const& location) {
				    path.clear();
				    Append(location);
				    auto const elements =
				        std::ranges::equal_range(builder.bindings, path, {}, &Binding::path);
				    if (elements.empty()) {
					    return;
				    }
				    if (std::ranges::any_of(ranges, [&](auto const& range) {
					        return range.elements.front().path == path;
				        })) {
					    Reject(std::format("Ambiguous WebGPU shader variable '{}'", path));
				    }
				    if (elements.size() != binding.count ||
					    elements.back().array_element >= binding.count) {
					    Reject(
					        std::format(
					            "WebGPU '{}' requires exactly {} element{} starting at index 0",
					            path,
					            binding.count,
					            binding.count == 1 ? "" : "s"
					        )
					    );
				    }
				    if (binding.space >= program.layouts.size() ||
					    !program.layouts[binding.space]) {
					    Reject(std::format("Inactive WebGPU bind group for '{}'", path));
				    }
				    auto* type = location.variable->getTypeLayout()->unwrapArray();
				    auto const shape = type->getResourceShape() & SLANG_RESOURCE_BASE_SHAPE_MASK;
				    ranges.push_back({elements, binding, shape == SLANG_TEXTURE_BUFFER});
				    matched += elements.size();
			    }
			);
		});
		if (matched != builder.bindings.size()) {
			for (auto const& element : builder.bindings) {
				if (std::ranges::none_of(ranges, [&](auto const& range) {
					    return range.elements.front().path == element.path;
				    })) {
					Reject(std::format("Unknown WebGPU shader variable '{}'", element.path));
				}
			}
		}
		return ranges;
	}

	/** @brief Check the resource kind and emit the native entries for one array element. */
	struct WriteBinding {
		BindingRange const& range;
		std::vector<wgpu::BindGroupEntry>& entries;
#if !defined(__EMSCRIPTEN__)
		std::vector<wgpu::TexelBufferBindingEntry>& texels;
#endif // !defined(__EMSCRIPTEN__)
		RejectBinding Reject;
		std::uint32_t slot;

		[[noreturn]] void Mismatch() const {
			Reject(
			    std::format(
			        "WebGPU binding does not match shader variable '{}'",
			        range.elements.front().path
			    )
			);
		}

		void operator()(fyuu_rhi::webgpu::BufferView const& view) const {
			auto const& flags = range.binding.flags;
			if (range.texel_buffer ||
			    (!flags.Contains(ResourceFlagBits::UniformBuffer) &&
			     !flags.Contains(ResourceFlagBits::StorageBuffer))) {
				Mismatch();
			}
			entries.push_back(
			    {.binding = slot, .buffer = view.buffer, .offset = view.offset, .size = view.size}
			);
		}

#if !defined(__EMSCRIPTEN__)
		void operator()(wgpu::TexelBufferView const& view) const {
			if (!range.texel_buffer) {
				Mismatch();
			}
			auto& entry = texels.emplace_back();
			entry.texelBufferView = view;
			entries.push_back({.nextInChain = &entry, .binding = slot});
		}
#endif // !defined(__EMSCRIPTEN__)

		void operator()(fyuu_rhi::webgpu::TextureView const& view) const {
			auto const& flags = range.binding.flags;
			auto const storage = flags.Contains(ResourceFlagBits::StorageBinding);
			auto const usage =
			    storage ? wgpu::TextureUsage::StorageBinding : wgpu::TextureUsage::TextureBinding;
			if (range.texel_buffer || flags.Contains(ResourceFlagBits::StorageBuffer) ||
			    flags.Contains(ResourceFlagBits::SamplerBinding) ||
			    (!storage && !flags.Contains(ResourceFlagBits::TextureBinding)) ||
			    !(view.usage & usage)) {
				Mismatch();
			}
			entries.push_back({.binding = slot, .textureView = view.handle});
		}

		void operator()(wgpu::Sampler const& sampler) const {
			auto const& flags = range.binding.flags;
			if (!flags.Contains(ResourceFlagBits::SamplerBinding) ||
			    flags.Contains(ResourceFlagBits::TextureBinding)) {
				Mismatch();
			}
			entries.push_back({.binding = slot, .sampler = sampler});
		}

		void operator()(ResourceGroupBuilder::Combined const& pair) const {
			auto const& flags = range.binding.flags;
			if (!flags.Contains(ResourceFlagBits::SamplerBinding) ||
			    !flags.Contains(ResourceFlagBits::TextureBinding)) {
				Mismatch();
			}
			entries.push_back({.binding = slot, .textureView = pair.view});
			entries.push_back({.binding = slot + 1, .sampler = pair.sampler});
		}
	};

	/** @brief Create only the selected groups. Automatic layouts omit unused shader declarations. */
	[[nodiscard]] std::vector<ResourceGroup::BindGroup> CreateBindGroups(
	    ResourceGroupBuilder const& builder,
	    ProgramBindings const& program
	) {
		auto const ranges = ResolveBindings(builder, program);
		std::vector<ResourceGroup::BindGroup> groups;
		std::vector<wgpu::BindGroupEntry> entries;
		entries.reserve(builder.bindings.size());
#if !defined(__EMSCRIPTEN__)
		/// @brief Entries borrow chain addresses until CreateBindGroup returns.
		std::vector<wgpu::TexelBufferBindingEntry> texels;
		texels.reserve(std::ranges::count_if(builder.bindings, [](auto const& element) {
			return std::holds_alternative<wgpu::TexelBufferView>(element.value);
		}));
#endif // !defined(__EMSCRIPTEN__)
		for (std::uint32_t space = 0; space < program.layouts.size(); ++space) {
			entries.clear();
			for (auto const& range : ranges) {
				if (range.binding.space != space) {
					continue;
				}
				for (auto const& element : range.elements) {
					WriteBinding Write{
					    range,
					    entries,
#if !defined(__EMSCRIPTEN__)
					    texels,
#endif // !defined(__EMSCRIPTEN__)
					    {builder.device},
					    range.binding.slot + element.array_element
					};
					std::visit(Write, element.value);
				}
			}
			if (entries.empty()) {
				continue;
			}
			wgpu::BindGroupDescriptor const descriptor{
			    .label = {builder.name.data(), builder.name.size()},
			    .layout = program.layouts[space],
			    .entryCount = entries.size(),
			    .entries = entries.data()
			};
			auto handle = fyuu_rhi::webgpu::CreateWithErrorScopes(
			    builder.device,
			    [&](wgpu::Device const& device) {
				    return device.CreateBindGroup(&descriptor);
			    },
			    "Device::CreateBindGroup"
			);
			groups.push_back({std::move(handle), space});
		}
		return groups;
	}

	struct RejectPipeline {
		LogicalDevice const& logical_device;

		[[noreturn]] void operator()(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const {
			logical_device.WriteLog(Level::Error, location, "{}", message);
			throw std::invalid_argument(std::string(message));
		}
	};

	constexpr std::string_view s_wgsl_immediate = "var<immediate>";
	constexpr std::string_view s_wgsl_whitespace = " \t\r\n";

	/** @brief Reads the first identifier in a WGSL variable or type declaration. */
	[[nodiscard]] std::string_view WgslIdentifier(std::string_view declaration) {
		auto const start = declaration.find_first_not_of(s_wgsl_whitespace);
		if (start == std::string_view::npos) {
			return {};
		}
		declaration.remove_prefix(start);
		return declaration.substr(0u, declaration.find_first_of(" \t\r\n:<,;}"));
	}

	/** @brief Checks for arrays in the emitted type, including Slang's matrix storage structures. */
	bool SupportsImmediateType(std::string_view source, std::string_view type, unsigned depth = 0) {
		if (depth >= 64 || type.empty() || type == "array") {
			return false;
		}
		auto const declaration = std::format("struct {}", type);
		for (
		    auto position = source.find(declaration); position != std::string_view::npos;
		    position = source.find(declaration, position + declaration.size())
		) {
			auto body = source.substr(position + declaration.size());
			auto const open = body.find_first_not_of(s_wgsl_whitespace);
			if (open == std::string_view::npos || body[open] != '{') {
				continue;
			}
			body.remove_prefix(open + 1u);
			body = body.substr(0u, body.find('}'));
			for (
			    auto colon = body.find(':'); colon != std::string_view::npos;
			    colon = body.find(':', colon + 1u)
			) {
				if (!SupportsImmediateType(
				        source,
				        WgslIdentifier(body.substr(colon + 1u)),
				        depth + 1
				    )) {
					return false;
				}
			}
			break;
		}
		return true;
	}

	/** @brief Borrows WGSL from the cache or the Slang blob through shader module creation. */
	[[nodiscard]] std::string_view ShaderText(fyuu_rhi::shader::ShaderCode const& code) {
		return std::visit(
		    [](auto const& storage) -> std::string_view {
			    if constexpr (requires { storage->getBufferPointer(); }) {
				    return {
				        static_cast<char const*>(storage->getBufferPointer()),
				        storage->getBufferSize()
				    };
			    } else {
				    return {reinterpret_cast<char const*>(storage.data()), storage.size()};
			    }
		    },
		    code
		);
	}

	/** @brief Temporary limits and locations needed to create the native bind group layouts. */
	struct ProgramLayout {
		struct Slot {
			std::uint32_t space;
			std::uint32_t slot;
			std::uint32_t last_slot;
			bool texel_buffer;
		};

		std::vector<Slot> bindings;
		std::vector<std::string_view> names;
		std::uint32_t group_count = 0;
		std::uint32_t max_constant_size = 0;
		std::uint32_t constant_offset = 0;
	};

	/** @brief All stages must agree on the address space of the pipeline constants. */
	[[nodiscard]] bool UseNativeImmediates(
	    LogicalDevice const& logical_device,
	    ProgramLayout const& layout,
	    wgpu::Limits const& limits,
	    std::span<fyuu_rhi::shader::ShaderCode const> code
	) {
		if (layout.names.size() != 1 || layout.constant_offset || layout.max_constant_size % 4 ||
		    layout.max_constant_size > limits.maxImmediateSize) {
			return false;
		}
		for (auto const& entry : code) {
			auto const source = ShaderText(entry);
			auto const position = source.find(s_wgsl_immediate);
			if (position == std::string_view::npos) {
				continue;
			}
			auto const tail = source.substr(position + s_wgsl_immediate.size());
			auto const colon = tail.find(':');
			if (colon >= tail.find(';') || tail.contains(s_wgsl_immediate) ||
			    !SupportsImmediateType(source, WgslIdentifier(tail.substr(colon + 1)))) {
				return false;
			}
		}
		return logical_device.WithDevice([&](wgpu::Device const&) {
			auto instance = logical_device.GetInstance();
			return instance->HasWGSLLanguageFeature(
			    wgpu::WGSLLanguageFeatureName::ImmediateAddressSpace
			);
		});
	}

	/** @brief Match Slang's suffixed WGSL names to the same slots even when a stage omits a range. */
	[[nodiscard]] std::string UniformSource(
	    std::string_view source,
	    std::span<std::string_view const> names,
	    std::size_t group,
	    RejectPipeline const& Reject
	) {
		std::string result(source);
		constexpr std::string_view requirement = "requires immediate_address_space;";
		if (auto const position = result.find(requirement); position != std::string::npos) {
			result.erase(position, requirement.size());
		}
		std::size_t position = 0;
		while ((position = result.find(s_wgsl_immediate, position)) != std::string::npos) {
			std::size_t binding = 0;
			if (names.size() != 1) {
				auto const tail =
				    std::string_view(result).substr(position + s_wgsl_immediate.size());
				auto const identifier = WgslIdentifier(tail);
				auto const suffix = identifier.rfind('_');
				auto const found = std::ranges::find(names, identifier.substr(0, suffix));
				if (identifier.empty() || found == names.end()) {
					Reject("Cannot match a WGSL pipeline constant to its Slang declaration");
				}
				binding = static_cast<std::size_t>(found - names.begin());
			}
			auto const replacement =
			    std::format("@group({}) @binding({})\nvar<uniform>", group, binding);
			result.replace(position, s_wgsl_immediate.size(), replacement);
			position += replacement.size();
		}
		return result;
	}

	/** @brief Request layouts only for groups used by at least one entry point. */
	void RecordActiveGroups(
	    std::vector<bool>& active_groups,
	    std::span<ProgramLayout::Slot const> bindings,
	    slang::IMetadata* metadata,
	    LogicalDevice const& logical_device,
	    auto const& compiler
	) {
		for (auto const& binding : bindings) {
			auto Record = [&](std::uint32_t slot) {
				if (active_groups[binding.space] && !binding.texel_buffer) {
					return;
				}
				bool used{};
				compiler.Check(
				    nullptr,
				    metadata->isParameterLocationUsed(
				        SLANG_PARAMETER_CATEGORY_DESCRIPTOR_TABLE_SLOT,
				        binding.space,
				        slot,
				        used
				    ),
				    "WebGPU binding usage"
				);
				if (!used) {
					return;
				}
				/// @brief Only Dawn's Vulkan backend implements native texel buffer bindings.
				if (binding.texel_buffer) {
#if defined(__EMSCRIPTEN__)
					compiler.Reject("Browser WebGPU does not support texel buffers");
#else
					auto const supported =
					    logical_device.WithDevice([](wgpu::Device const& device) {
						    wgpu::AdapterInfo adapter;
						    return device.GetAdapterInfo(&adapter) == wgpu::Status::Success &&
						        adapter.backendType == wgpu::BackendType::Vulkan;
					    });
					if (!supported) {
						compiler.Reject(
						    "WebGPU texel buffer bindings require Dawn's Vulkan backend"
						);
					}
#endif // defined(__EMSCRIPTEN__)
				}
				active_groups[binding.space] = true;
			};
			Record(binding.slot);
			if (binding.last_slot != binding.slot) {
				Record(binding.last_slot);
			}
		}
	}

	/** @brief Reflect the WGSL target itself so split samplers use the slots Dawn receives. */
	[[nodiscard]] ProgramLayout ReflectLayout(
	    slang::ProgramLayout* layout,
	    wgpu::Limits const& limits,
	    RejectPipeline const& Reject
	) {
		using Category = slang::ParameterCategory;
		ProgramLayout result;
		fyuu_rhi::shader::VisitBindings(
		    layout,
		    layout,
		    [&](auto const& binding, auto const& location) {
			    bool const combined = binding.flags.Contains(ResourceFlagBits::TextureBinding) &&
			        binding.flags.Contains(ResourceFlagBits::SamplerBinding);
			    auto const slots = combined ? 2u : binding.count;
			    if (binding.space >= limits.maxBindGroups ||
				    binding.slot >= limits.maxBindingsPerBindGroup ||
				    slots > limits.maxBindingsPerBindGroup - binding.slot || !binding.count) {
				    Reject("Invalid WebGPU bind group, binding index or array length");
			    }
			    if (combined && binding.count != 1) {
				    Reject("WebGPU does not support combined texture/sampler arrays");
			    }
			    auto const last_slot = binding.slot + slots - 1;
			    if (std::ranges::any_of(result.bindings, [&](auto const& previous) {
				        return previous.space == binding.space && previous.slot <= last_slot &&
				            previous.last_slot >= binding.slot;
			        })) {
				    Reject("Overlapping WebGPU bindings in the same group");
			    }
			    result.group_count = std::max(result.group_count, binding.space + 1);
			    auto* type = location.variable->getTypeLayout()->unwrapArray();
			    auto const shape = type->getResourceShape() & SLANG_RESOURCE_BASE_SHAPE_MASK;
			    result.bindings.push_back(
			        {binding.space, binding.slot, last_slot, shape == SLANG_TEXTURE_BUFFER}
			    );
		    },
		    [&](auto* variable, auto*) {
			    auto* type = variable->getTypeLayout();
			    auto* block = type->getElementTypeLayout();
			    auto const size = CheckedUint32(
			        (block ? block : type)->getSize(Category::Uniform),
			        "constant size"
			    );
			    auto const offset = CheckedUint32(
			        variable->getOffset(Category::PushConstantBuffer),
			        "constant offset"
			    );
			    if (!size) {
				    Reject("WebGPU pipeline constants require a nonempty range");
			    }
			    result.max_constant_size = std::max(result.max_constant_size, size);
			    result.constant_offset = offset;
			    result.names.emplace_back(variable->getName() ? variable->getName() : "");
		    }
		);
		return result;
	}

	/** @brief Keeps shader modules alive while their entry points are used in native descriptors. */
	struct CompiledProgram {
		PipelineHeader header;
		std::array<wgpu::ShaderModule, 2> modules;
		std::vector<bool> active_groups;

		[[nodiscard]] Pipeline Create(auto const& CreateNative) && {
			auto handle = fyuu_rhi::webgpu::CreateWithErrorScopes(
			    header.device,
			    CreateNative,
			    "WebGPU pipeline creation"
			);
			std::vector<wgpu::BindGroupLayout> layouts(active_groups.size());
			for (std::uint32_t group = 0; group < layouts.size(); ++group) {
				if (active_groups[group]) {
					layouts[group] = fyuu_rhi::webgpu::CreateWithErrorScopes(
					    header.device,
					    [&](wgpu::Device const&) {
						    return handle.GetBindGroupLayout(group);
					    },
					    "Pipeline::GetBindGroupLayout"
					);
				}
			}
			header.layout.With([&](ProgramBindings& program) {
				program.layouts = std::move(layouts);
			});
			return Pipeline{std::move(handle), std::move(header)};
		}
	};

	[[nodiscard]] wgpu::Limits DeviceLimits(LogicalDevice const& logical_device) {
		return logical_device.WithDevice([&](wgpu::Device const& device) {
			wgpu::Limits limits;
			auto const status = device.GetLimits(&limits);
			if (status != wgpu::Status::Success) {
				logical_device.LogAndThrow(status, "Device::GetLimits (pipeline)");
			}
			return limits;
		});
	}

	/** @brief Compile outside the device lock and select the groups used by the native pipeline. */
	[[nodiscard]] CompiledProgram CompileProgram(
	    LogicalDevice const& logical_device,
	    fyuu_rhi::shader::Program const& program,
	    wgpu::Limits const& limits
	) {
		RejectPipeline const Reject{logical_device};
		fyuu_rhi::shader::Compiler compiler{program, [&](Level level, std::string_view message) {
			                                    logical_device.WriteLog(level, message);
		                                    }};
		slang::TargetDesc const targets[]{{.format = SLANG_WGSL}};
		auto session = compiler.CreateSession(targets);
		auto linked = compiler.LinkProgram(session.get());
		auto* layout = compiler.Layout(linked.get(), 0);
		auto const entries = program.entry_points;
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto* entry = layout->getEntryPointByIndex(static_cast<SlangUInt>(i));
			if (!entry || entry->getStage() != fyuu_rhi::shader::ShaderStage(entries[i].stage)) {
				compiler.Reject(std::format("Slang stage mismatch: {}", entries[i].name));
			}
		}
		CompiledProgram result{
		    .header = {
		        .device = logical_device,
		        .layout{fyuu_rhi::shader::CompiledModules::Capture(
		            session.get(),
		            program,
		            targets[0].profile
		        )}
		    }
		};
		auto& header = result.header;
		auto locations = ReflectLayout(layout, limits, Reject);
		auto const& names = locations.names;
		auto const code =
		    compiler.CompileEntryPoints(logical_device.GetDiskCache(), linked.get(), SLANG_WGSL);
		header.native_immediates = UseNativeImmediates(logical_device, locations, limits, code);
		auto const group = locations.group_count;
		result.active_groups.resize(group);
		if (!header.native_immediates && !names.empty()) {
			if (group >= limits.maxBindGroups || names.size() > limits.maxBindingsPerBindGroup ||
			    locations.max_constant_size > limits.maxUniformBufferBindingSize) {
				Reject("WebGPU pipeline constants exceed the uniform binding limits");
			}
			result.active_groups.push_back(true);
		}
		for (std::size_t i = 0; i < code.size(); ++i) {
			if (!locations.bindings.empty()) {
				Slang::ComPtr<slang::IMetadata> metadata;
				Slang::ComPtr<slang::IBlob> diagnostics;
				auto const status = linked->getEntryPointMetadata(
				    static_cast<SlangInt>(i),
				    0,
				    metadata.writeRef(),
				    diagnostics.writeRef()
				);
				compiler.Check(diagnostics.get(), status, "WebGPU entry point metadata");
				if (!metadata) {
					Reject("Missing Slang binding usage for a WebGPU entry point");
				}
				RecordActiveGroups(
				    result.active_groups,
				    locations.bindings,
				    metadata.get(),
				    logical_device,
				    compiler
				);
			}
			auto text = ShaderText(code[i]);
			std::string uniform;
			if (!header.native_immediates && text.contains(s_wgsl_immediate)) {
				uniform = UniformSource(text, names, group, Reject);
				text = uniform;
			}
			wgpu::ShaderSourceWGSL const source(
			    wgpu::ShaderSourceWGSL::Init{.code = {text.data(), text.size()}}
			);
			wgpu::ShaderModuleDescriptor const descriptor{.nextInChain = &source};
			result.modules[i] = fyuu_rhi::webgpu::CreateWithErrorScopes(
			    header.device,
			    [&](wgpu::Device const& device) {
				    return device.CreateShaderModule(&descriptor);
			    },
			    "Device::CreateShaderModule",
			    [&](std::string_view message) {
				    return std::format("WebGPU shader '{}': {}", entries[i].name, message);
			    }
			);
		}
		return result;
	}

	wgpu::StencilOperation MapStencilOperation(
	    fyuu_rhi::pipeline::StencilOperation operation
	) noexcept {
		switch (operation) {
			case fyuu_rhi::pipeline::StencilOperation::Keep:
				return wgpu::StencilOperation::Keep;
			case fyuu_rhi::pipeline::StencilOperation::Zero:
				return wgpu::StencilOperation::Zero;
			case fyuu_rhi::pipeline::StencilOperation::Replace:
				return wgpu::StencilOperation::Replace;
			case fyuu_rhi::pipeline::StencilOperation::Invert:
				return wgpu::StencilOperation::Invert;
			case fyuu_rhi::pipeline::StencilOperation::IncrementClamp:
				return wgpu::StencilOperation::IncrementClamp;
			case fyuu_rhi::pipeline::StencilOperation::DecrementClamp:
				return wgpu::StencilOperation::DecrementClamp;
			case fyuu_rhi::pipeline::StencilOperation::IncrementWrap:
				return wgpu::StencilOperation::IncrementWrap;
			case fyuu_rhi::pipeline::StencilOperation::DecrementWrap:
				return wgpu::StencilOperation::DecrementWrap;
			default:
				return wgpu::StencilOperation::Keep;
		}
	}

	wgpu::StencilFaceState MapStencilFace(
	    fyuu_rhi::pipeline::StencilFaceState const& state
	) noexcept {
		return {
		    .compare = fyuu_rhi::webgpu::ComparisonFunction(state.compare),
		    .failOp = MapStencilOperation(state.fail_operation),
		    .depthFailOp = MapStencilOperation(state.depth_fail_operation),
		    .passOp = MapStencilOperation(state.pass_operation)
		};
	}

	wgpu::BlendFactor MapBlendFactor(fyuu_rhi::pipeline::BlendFactor factor) noexcept {
		switch (factor) {
			case fyuu_rhi::pipeline::BlendFactor::Zero:
				return wgpu::BlendFactor::Zero;
			case fyuu_rhi::pipeline::BlendFactor::One:
				return wgpu::BlendFactor::One;
			case fyuu_rhi::pipeline::BlendFactor::SourceColor:
				return wgpu::BlendFactor::Src;
			case fyuu_rhi::pipeline::BlendFactor::OneMinusSourceColor:
				return wgpu::BlendFactor::OneMinusSrc;
			case fyuu_rhi::pipeline::BlendFactor::SourceAlpha:
				return wgpu::BlendFactor::SrcAlpha;
			case fyuu_rhi::pipeline::BlendFactor::OneMinusSourceAlpha:
				return wgpu::BlendFactor::OneMinusSrcAlpha;
			case fyuu_rhi::pipeline::BlendFactor::DestinationColor:
				return wgpu::BlendFactor::Dst;
			case fyuu_rhi::pipeline::BlendFactor::OneMinusDestinationColor:
				return wgpu::BlendFactor::OneMinusDst;
			case fyuu_rhi::pipeline::BlendFactor::DestinationAlpha:
				return wgpu::BlendFactor::DstAlpha;
			case fyuu_rhi::pipeline::BlendFactor::OneMinusDestinationAlpha:
				return wgpu::BlendFactor::OneMinusDstAlpha;
			case fyuu_rhi::pipeline::BlendFactor::SourceAlphaSaturated:
				return wgpu::BlendFactor::SrcAlphaSaturated;
			case fyuu_rhi::pipeline::BlendFactor::Constant:
				return wgpu::BlendFactor::Constant;
			case fyuu_rhi::pipeline::BlendFactor::OneMinusConstant:
				return wgpu::BlendFactor::OneMinusConstant;
			default:
				return wgpu::BlendFactor::One;
		}
	}

	wgpu::BlendOperation MapBlendOperation(fyuu_rhi::pipeline::BlendOperation operation) noexcept {
		switch (operation) {
			case fyuu_rhi::pipeline::BlendOperation::Add:
				return wgpu::BlendOperation::Add;
			case fyuu_rhi::pipeline::BlendOperation::Subtract:
				return wgpu::BlendOperation::Subtract;
			case fyuu_rhi::pipeline::BlendOperation::ReverseSubtract:
				return wgpu::BlendOperation::ReverseSubtract;
			case fyuu_rhi::pipeline::BlendOperation::Min:
				return wgpu::BlendOperation::Min;
			case fyuu_rhi::pipeline::BlendOperation::Max:
				return wgpu::BlendOperation::Max;
			default:
				return wgpu::BlendOperation::Add;
		}
	}

	wgpu::VertexFormat MapVertexFormat(ResourceFlagBits format, RejectPipeline const& Reject) {
		switch (format) {
			case ResourceFlagBits::R8Unorm:
				return wgpu::VertexFormat::Unorm8;
			case ResourceFlagBits::R8Snorm:
				return wgpu::VertexFormat::Snorm8;
			case ResourceFlagBits::R8Uint:
				return wgpu::VertexFormat::Uint8;
			case ResourceFlagBits::R8Sint:
				return wgpu::VertexFormat::Sint8;
			case ResourceFlagBits::R8G8Unorm:
				return wgpu::VertexFormat::Unorm8x2;
			case ResourceFlagBits::R8G8Snorm:
				return wgpu::VertexFormat::Snorm8x2;
			case ResourceFlagBits::R8G8Uint:
				return wgpu::VertexFormat::Uint8x2;
			case ResourceFlagBits::R8G8Sint:
				return wgpu::VertexFormat::Sint8x2;
			case ResourceFlagBits::R8G8B8A8Unorm:
				return wgpu::VertexFormat::Unorm8x4;
			case ResourceFlagBits::R8G8B8A8Snorm:
				return wgpu::VertexFormat::Snorm8x4;
			case ResourceFlagBits::R8G8B8A8Uint:
				return wgpu::VertexFormat::Uint8x4;
			case ResourceFlagBits::R8G8B8A8Sint:
				return wgpu::VertexFormat::Sint8x4;
			case ResourceFlagBits::R16Unorm:
				return wgpu::VertexFormat::Unorm16;
			case ResourceFlagBits::R16Snorm:
				return wgpu::VertexFormat::Snorm16;
			case ResourceFlagBits::R16Uint:
				return wgpu::VertexFormat::Uint16;
			case ResourceFlagBits::R16Sint:
				return wgpu::VertexFormat::Sint16;
			case ResourceFlagBits::R16Float:
				return wgpu::VertexFormat::Float16;
			case ResourceFlagBits::R16G16Unorm:
				return wgpu::VertexFormat::Unorm16x2;
			case ResourceFlagBits::R16G16Snorm:
				return wgpu::VertexFormat::Snorm16x2;
			case ResourceFlagBits::R16G16Uint:
				return wgpu::VertexFormat::Uint16x2;
			case ResourceFlagBits::R16G16Sint:
				return wgpu::VertexFormat::Sint16x2;
			case ResourceFlagBits::R16G16Float:
				return wgpu::VertexFormat::Float16x2;
			case ResourceFlagBits::R16G16B16A16Unorm:
				return wgpu::VertexFormat::Unorm16x4;
			case ResourceFlagBits::R16G16B16A16Snorm:
				return wgpu::VertexFormat::Snorm16x4;
			case ResourceFlagBits::R16G16B16A16Uint:
				return wgpu::VertexFormat::Uint16x4;
			case ResourceFlagBits::R16G16B16A16Sint:
				return wgpu::VertexFormat::Sint16x4;
			case ResourceFlagBits::R16G16B16A16Float:
				return wgpu::VertexFormat::Float16x4;
			case ResourceFlagBits::R10G10B10A2Unorm:
				return wgpu::VertexFormat::Unorm10_10_10_2;
			case ResourceFlagBits::R32Uint:
				return wgpu::VertexFormat::Uint32;
			case ResourceFlagBits::R32Sint:
				return wgpu::VertexFormat::Sint32;
			case ResourceFlagBits::R32Float:
				return wgpu::VertexFormat::Float32;
			case ResourceFlagBits::R32G32Uint:
				return wgpu::VertexFormat::Uint32x2;
			case ResourceFlagBits::R32G32Sint:
				return wgpu::VertexFormat::Sint32x2;
			case ResourceFlagBits::R32G32Float:
				return wgpu::VertexFormat::Float32x2;
			case ResourceFlagBits::R32G32B32Float:
				return wgpu::VertexFormat::Float32x3;
			case ResourceFlagBits::R32G32B32A32Uint:
				return wgpu::VertexFormat::Uint32x4;
			case ResourceFlagBits::R32G32B32A32Sint:
				return wgpu::VertexFormat::Sint32x4;
			case ResourceFlagBits::R32G32B32A32Float:
				return wgpu::VertexFormat::Float32x4;
			default:
				Reject("Unsupported WebGPU vertex format");
		}
	}

	wgpu::PrimitiveTopology MapPrimitiveTopology(
	    fyuu_rhi::pipeline::PrimitiveTopology topology
	) noexcept {
		switch (topology) {
			case fyuu_rhi::pipeline::PrimitiveTopology::PointList:
				return wgpu::PrimitiveTopology::PointList;
			case fyuu_rhi::pipeline::PrimitiveTopology::LineList:
				return wgpu::PrimitiveTopology::LineList;
			case fyuu_rhi::pipeline::PrimitiveTopology::LineStrip:
				return wgpu::PrimitiveTopology::LineStrip;
			case fyuu_rhi::pipeline::PrimitiveTopology::TriangleList:
				return wgpu::PrimitiveTopology::TriangleList;
			case fyuu_rhi::pipeline::PrimitiveTopology::TriangleStrip:
				return wgpu::PrimitiveTopology::TriangleStrip;
			default:
				return wgpu::PrimitiveTopology::TriangleList;
		}
	}

	wgpu::IndexFormat MapIndexFormat(
	    std::optional<fyuu_rhi::pipeline::IndexFormat> format
	) noexcept {
		if (!format) {
			return wgpu::IndexFormat::Undefined;
		}
		if (*format == fyuu_rhi::pipeline::IndexFormat::Uint16) {
			return wgpu::IndexFormat::Uint16;
		}
		return wgpu::IndexFormat::Uint32;
	}

	wgpu::VertexStepMode MapVertexStepMode(
	    fyuu_rhi::pipeline::VertexInputRate input_rate
	) noexcept {
		if (input_rate == fyuu_rhi::pipeline::VertexInputRate::Vertex) {
			return wgpu::VertexStepMode::Vertex;
		}
		return wgpu::VertexStepMode::Instance;
	}

	wgpu::FrontFace MapFrontFace(fyuu_rhi::pipeline::FrontFace front_face) noexcept {
		if (front_face == fyuu_rhi::pipeline::FrontFace::CounterClockwise) {
			return wgpu::FrontFace::CCW;
		}
		return wgpu::FrontFace::CW;
	}

	wgpu::CullMode MapCullMode(fyuu_rhi::pipeline::CullMode cull_mode) noexcept {
		if (cull_mode == fyuu_rhi::pipeline::CullMode::Front) {
			return wgpu::CullMode::Front;
		}
		if (cull_mode == fyuu_rhi::pipeline::CullMode::Back) {
			return wgpu::CullMode::Back;
		}
		return wgpu::CullMode::None;
	}

	[[nodiscard]] wgpu::BlendComponent MapBlendComponent(
	    fyuu_rhi::pipeline::BlendComponent const& component
	) {
		return {
		    .operation = MapBlendOperation(component.operation),
		    .srcFactor = MapBlendFactor(component.source_factor),
		    .dstFactor = MapBlendFactor(component.destination_factor)
		};
	}

	/** @brief Holds the native arrays borrowed by a render pipeline descriptor. */
	struct RenderState {
		std::vector<wgpu::VertexBufferLayout> buffers;
		std::vector<wgpu::VertexAttribute> attributes;
		std::vector<wgpu::ColorTargetState> targets;
		std::vector<wgpu::BlendState> blends;
		std::optional<wgpu::DepthStencilState> depth_stencil;

		void PrepareVertexInput(
		    fyuu_rhi::pipeline::VertexState const& input,
		    wgpu::Limits const& limits,
		    RejectPipeline const& Reject
		) {
			if (input.attributes.size() > limits.maxVertexAttributes) {
				Reject("Too many WebGPU vertex attributes");
			}
			attributes.reserve(input.attributes.size());
			for (auto const& buffer : input.buffers) {
				if (buffer.slot >= limits.maxVertexBuffers) {
					Reject("WebGPU vertex buffer slot exceeds the device limit");
				}
				if (buffers.size() <= buffer.slot) {
					/// @brief Empty layouts preserve explicit slots across gaps.
					buffers.resize(buffer.slot + 1);
				}
				auto& layout = buffers[buffer.slot];
				if (layout.stepMode != wgpu::VertexStepMode::Undefined) {
					Reject("Duplicate WebGPU vertex buffer slot");
				}
				auto const first = attributes.size();
				for (auto const& attribute : input.attributes) {
					if (attribute.slot == buffer.slot) {
						attributes.push_back(
						    {.format = MapVertexFormat(attribute.format, Reject),
							 .offset = attribute.offset,
							 .shaderLocation = attribute.location}
						);
					}
				}
				layout = {
				    .stepMode = MapVertexStepMode(buffer.input_rate),
				    .arrayStride = buffer.stride,
				    .attributeCount = attributes.size() - first,
				    .attributes = first == attributes.size() ? nullptr : attributes.data() + first
				};
			}
			if (attributes.size() != input.attributes.size()) {
				Reject("A WebGPU vertex attribute refers to an undeclared buffer slot");
			}
		}

		void PrepareAttachments(
		    fyuu_rhi::pipeline::GraphicsPipelineDescriptor const& descriptor,
		    RejectPipeline const& Reject
		) {
			auto Format = [&](ResourceFlagBits format) {
				if (format == ResourceFlagBits::Count) {
					Reject("A WebGPU attachment requires a format");
				}
				fyuu_rhi::ResourceFlags const flags{format};
				return fyuu_rhi::webgpu::WebGPUTextureFormat(flags, Reject).native;
			};
			if (descriptor.depth_stencil) {
				auto const& state = *descriptor.depth_stencil;
				auto const& bias = descriptor.rasterization.depth_bias;
				auto& depth = depth_stencil.emplace();
				depth.format = Format(state.format);
				depth.depthWriteEnabled = state.depth_write_enabled ? wgpu::OptionalBool::True :
				                                                      wgpu::OptionalBool::False;
				depth.depthCompare = state.depth_test_enabled ?
				    fyuu_rhi::webgpu::ComparisonFunction(state.depth_compare) :
				    wgpu::CompareFunction::Always;
				if (state.stencil_enabled) {
					depth.stencilFront = MapStencilFace(state.stencil_front);
					depth.stencilBack = MapStencilFace(state.stencil_back);
					depth.stencilReadMask = state.stencil_read_mask;
					depth.stencilWriteMask = state.stencil_write_mask;
				}
				depth.depthBias = bias.constant;
				depth.depthBiasSlopeScale = bias.slope_scale;
				depth.depthBiasClamp = bias.clamp;
			}
			blends.reserve(descriptor.color_targets.size());
			targets.reserve(descriptor.color_targets.size());
			for (auto const& target : descriptor.color_targets) {
				if (target.blend) {
					blends.push_back(
					    {.color = MapBlendComponent(target.blend->color),
						 .alpha = MapBlendComponent(target.blend->alpha)}
					);
				}
				targets.push_back(
				    {.format = Format(target.format),
					 .blend = target.blend ? &blends.back() : nullptr,
					 .writeMask = static_cast<wgpu::ColorWriteMask>(target.write_mask)}
				);
			}
		}
	};
} // namespace

namespace fyuu_rhi {
	[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> GetGlobalVariables<
	    webgpu::Pipeline>::operator()() const {
		if (!pipeline || !pipeline.GetLogicalDevice()) {
			throw std::logic_error("Cannot reflect an empty WebGPU pipeline");
		}
		return pipeline.GetLayout().With([](webgpu::ProgramBindings const& program) {
			return program.modules.ReflectGlobalVariables(SLANG_WGSL);
		});
	}

	[[nodiscard]] webgpu::ResourceGroupBuilder CreateResourceGroupBuilder<
	    webgpu::Pipeline>::operator()(std::string_view name) const {
		auto device = pipeline.GetLogicalDevice();
		if (!pipeline || !device) {
			throw std::logic_error("Cannot create a resource group on an empty WebGPU pipeline");
		}
		if (name.empty()) {
			constexpr auto message = "WebGPU resource group name cannot be empty";
			device.WriteLog(log::Level::Error, message);
			throw std::invalid_argument(message);
		}

		return {
		    .device = std::move(device),
		    .pipeline = pipeline.Get(),
		    .layout = pipeline.GetLayout(),
		    .name = std::string(name)
		};
	}

	void BindBuffer<webgpu::ResourceGroupBuilder, webgpu::Resource>::operator()(
	    std::string_view path,
	    webgpu::Resource const& buffer,
	    std::size_t offset,
	    std::size_t size,
	    std::uint32_t array_element
	) const {
		using Usage = wgpu::BufferUsage;
		RejectBinding const Reject{builder.device};
		auto const* handle = std::get_if<wgpu::Buffer>(&buffer.Get());
		auto const owner = buffer.GetLogicalDevice();
		if (!handle || !*handle || !owner || !builder.device ||
		    owner->Get() != builder.device->Get()) {
			Reject("The WebGPU buffer must belong to the resource group's device");
		}
		auto const [usage, capacity] = builder.device.WithDevice([&](wgpu::Device const&) {
			return std::pair{handle->GetUsage(), handle->GetSize()};
		});
		if (!(usage & (Usage::Uniform | Usage::Storage))) {
			Reject("A WebGPU buffer binding requires uniform or storage buffer usage");
		}
		if (offset >= capacity || !size) {
			Reject("A WebGPU buffer binding requires a nonempty range within the buffer");
		}
		auto const remaining = capacity - offset;
		if (size == pipeline::PipelineWholeBuffer) {
			size = static_cast<std::size_t>(remaining);
		} else if (size > remaining) {
			Reject("The WebGPU binding range exceeds the buffer size");
		}
		SetBinding(builder, path, array_element, webgpu::BufferView{*handle, offset, size});
	}

	void BindView<webgpu::ResourceGroupBuilder, webgpu::View>::operator()(
	    std::string_view path,
	    webgpu::View const& view,
	    std::uint32_t array_element
	) const {
		using Usage = wgpu::TextureUsage;
		RejectBinding const Reject{builder.device};
		auto const device = view.GetLogicalDevice();
		if (!view || !device || !builder.device || device->Get() != builder.device->Get()) {
			Reject("The WebGPU view must belong to the resource group's device");
		}
		std::visit(
		    [&]<class Native>(Native const& native) {
			    if constexpr (std::is_same_v<Native, webgpu::TextureView>) {
				    if (!(native.usage & (Usage::TextureBinding | Usage::StorageBinding))) {
					    Reject("The WebGPU texture view cannot be bound to a shader");
				    }
			    }
			    SetBinding(builder, path, array_element, native);
		    },
		    view.Get()
		);
	}

	void BindSampler<webgpu::ResourceGroupBuilder, webgpu::Sampler>::operator()(
	    std::string_view path,
	    webgpu::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		ValidateBindingSampler(builder, sampler);
		SetBinding(builder, path, array_element, sampler.Get());
	}

	void BindCombined<webgpu::ResourceGroupBuilder, webgpu::View, webgpu::Sampler>::operator()(
	    std::string_view path,
	    webgpu::View const& view,
	    webgpu::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		RejectBinding const Reject{builder.device};
		auto const* texture = std::get_if<webgpu::TextureView>(&view.Get());
		if (!texture || !texture->handle ||
		    !(texture->usage & wgpu::TextureUsage::TextureBinding)) {
			Reject("A combined WebGPU binding requires a sampled texture");
		}
		auto const device = view.GetLogicalDevice();
		if (!view || !device || !builder.device || device->Get() != builder.device->Get()) {
			Reject("The WebGPU view must belong to the resource group's device");
		}
		ValidateBindingSampler(builder, sampler);
		SetBinding(
		    builder,
		    path,
		    array_element,
		    webgpu::ResourceGroupBuilder::Combined{texture->handle, sampler.Get()}
		);
	}

	[[noreturn]] void BindAccelerationStructure<webgpu::ResourceGroupBuilder, webgpu::Resource>::
	operator()(std::string_view, webgpu::Resource const&, std::uint32_t) const {
		RejectBinding{builder.device}("WebGPU does not support acceleration structure bindings");
	}

	[[nodiscard]] webgpu::ResourceGroup BuildResourceGroup<
	    webgpu::ResourceGroupBuilder>::operator()() const {
		if (!builder.device) {
			throw std::logic_error("Cannot build an empty WebGPU resource group builder");
		}
		webgpu::ResourceGroup group{.device = builder.device};
		if (!builder.bindings.empty()) {
			std::ranges::sort(builder.bindings, [](auto const& a, auto const& b) {
				return a.path == b.path ? a.array_element < b.array_element : a.path < b.path;
			});
			group.groups = builder.layout.With([&](webgpu::ProgramBindings const& program) {
				return CreateBindGroups(builder, program);
			});
		}
		group.pipeline = std::move(builder.pipeline);
		group.name = std::move(builder.name);
		builder = webgpu::ResourceGroupBuilder{};
		return group;
	}

	[[nodiscard]] std::string_view GetResourceGroupName<
	    webgpu::ResourceGroup>::operator()() const noexcept {
		return group.name;
	}

	[[nodiscard]] webgpu::Pipeline CreateGraphicsPipeline<webgpu::LogicalDevice>::operator()(
	    pipeline::GraphicsPipelineDescriptor const& descriptor
	) const {
		RejectPipeline const Reject{logical_device};
		auto const stages = ValidateGraphicsPipeline(descriptor, Reject);
		if (!stages.vertex || stages.hull || stages.domain || stages.geometry) {
			Reject("WebGPU graphics pipelines support only vertex and fragment stages");
		}
		if (!stages.fragment && !descriptor.color_targets.empty()) {
			Reject("WebGPU color targets require a fragment stage");
		}
		auto const samples = descriptor.multisample.sample_count;
		if (samples != ResourceFlagBits::Sample1 && samples != ResourceFlagBits::Sample4) {
			Reject("WebGPU pipelines require a sample count of 1 or 4");
		}
		auto const limits = DeviceLimits(logical_device);
		if (descriptor.color_targets.size() > limits.maxColorAttachments) {
			Reject("Too many WebGPU color attachments");
		}
		RenderState state;
		state.PrepareVertexInput(descriptor.vertex, limits, Reject);
		state.PrepareAttachments(descriptor, Reject);

		auto program = CompileProgram(logical_device, descriptor.program, limits);
		std::optional<wgpu::FragmentState> fragment;
		if (stages.fragment) {
			fragment = wgpu::FragmentState{
			    .module = std::move(program.modules[*stages.fragment]),
			    .targetCount = state.targets.size(),
			    .targets = state.targets.data()
			};
		}
		/// @brief Each Slang module contains exactly one entry point, including renamed entries.
		wgpu::RenderPipelineDescriptor const native{
		    .vertex =
		        {.module = std::move(program.modules[*stages.vertex]),
				 .bufferCount = state.buffers.size(),
				 .buffers = state.buffers.data()},
		    .primitive =
		        {.topology = MapPrimitiveTopology(descriptor.primitive.topology),
				 .stripIndexFormat = MapIndexFormat(descriptor.primitive.strip_index_format),
				 .frontFace = MapFrontFace(descriptor.rasterization.front_face),
				 .cullMode = MapCullMode(descriptor.rasterization.cull_mode)},
		    .depthStencil = state.depth_stencil ? &*state.depth_stencil : nullptr,
		    .multisample =
		        {.count = samples == ResourceFlagBits::Sample4 ? 4u : 1u,
				 .mask = descriptor.multisample.mask,
				 .alphaToCoverageEnabled = descriptor.multisample.alpha_to_coverage_enabled},
		    .fragment = fragment ? &*fragment : nullptr
		};
		return std::move(program).Create([&](wgpu::Device const& device) {
			return device.CreateRenderPipeline(&native);
		});
	}

	[[nodiscard]] webgpu::Pipeline CreateComputePipeline<webgpu::LogicalDevice>::operator()(
	    pipeline::ComputePipelineDescriptor const& descriptor
	) const {
		ValidateComputePipeline(descriptor, RejectPipeline{logical_device});
		auto program =
		    CompileProgram(logical_device, descriptor.program, DeviceLimits(logical_device));
		wgpu::ComputePipelineDescriptor const native{
		    .compute = {.module = std::move(program.modules.front())}
		};
		return std::move(program).Create([&](wgpu::Device const& device) {
			return device.CreateComputePipeline(&native);
		});
	}

	[[nodiscard]] webgpu::Pipeline CreateRayTracingPipeline<webgpu::LogicalDevice>::operator()(
	    pipeline::RayTracingPipelineDescriptor const&
	) const {
		RejectPipeline const Reject{logical_device};
		Reject("WebGPU does not support ray tracing pipelines");
	}
} // namespace fyuu_rhi
