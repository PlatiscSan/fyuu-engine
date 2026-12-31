module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>
#include <string>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <variant>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <slang.h>
#include <slang-com-ptr.h>
#include <Windows.h>
#include <directx/d3d12.h>
#include <directx/d3d12shader.h>
#include <directx/d3dx12.h>
#include <D3D12MemAlloc.h>
#include <dxcapi.h>
#include <wrl.h>
#include <boost/hash2/xxhash.hpp>
#include <boost/locale/encoding_utf.hpp>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)

module fyuu_rhi;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import plastic;
import :core;
import :resource;
import :pipeline;
import :slang_compiler;
import :d3d12_utility;
import :d3d12_logical_device;
import :d3d12_resource;
import :logical_device_dispatching;
import :pipeline_dispatching;
import :pipeline_validation;
import :cache_disk;
import :resource_dispatching;
import :d3d12_pipeline;

namespace {
	using fyuu_rhi::d3d12::DescriptorType;
	using fyuu_rhi::d3d12::ID3D12DeviceContext;
	using fyuu_rhi::d3d12::LogicalDevice;
	using fyuu_rhi::d3d12::ResourceGroup;
	using fyuu_rhi::d3d12::ResourceGroupBuilder;
	using fyuu_rhi::d3d12::ThrowIfFailed;
	using fyuu_rhi::log::Level;
	using fyuu_rhi::shader::CheckedUint32;
	using fyuu_rhi::shader::HasCategory;
	using fyuu_rhi::shader::Program;
	using fyuu_rhi::shader::ShaderStage;

	/// @brief The table buffer supplies the base address. Record counts determine all regions.
	constexpr GUID s_ray_counts_data_key =
	    fyuu_rhi::d3d12::GenerateGUID("fyuu_rhi.d3d12.ray_counts");

	/** @brief Acquires the device context retained by the root signature. */
	[[nodiscard]] Microsoft::WRL::ComPtr<ID3D12DeviceContext> GetDeviceContext(
	    ResourceGroupBuilder const& builder
	) {
		if (!builder.root_signature) {
			throw std::logic_error("Cannot use an empty D3D12 resource group builder");
		}
		Microsoft::WRL::ComPtr<ID3D12DeviceContext> context;
		UINT bytes = sizeof(ID3D12DeviceContext*);
		ThrowIfFailed(builder.root_signature->GetPrivateData(
		    __uuidof(ID3D12DeviceContext),
		    &bytes,
		    context.GetAddressOf()
		));
		return context;
	}

	struct RejectPipeline {
		Microsoft::WRL::ComPtr<ID3D12DeviceContext> const& context;

		[[noreturn]] void operator()(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const {
			context->WriteLog(Level::Error, message, location);
			throw std::invalid_argument(std::string(message));
		}
	};

	/** @brief Stores one owned value per group-relative path and array element. */
	void SetBinding(
	    ResourceGroupBuilder& builder,
	    std::string_view path,
	    std::uint32_t array_element,
	    ResourceGroupBuilder::Value&& value
	) {
		if (path.empty() || path.front() == '.' || path.back() == '.' || path.contains("..") ||
		    path.contains('\0')) {
			RejectPipeline{GetDeviceContext(builder)}("Invalid D3D12 resource binding path");
		}
		for (auto& binding : builder.bindings) {
			if (binding.array_element == array_element && binding.path == path) {
				binding.value = std::move(value);
				return;
			}
		}
		builder.bindings.push_back({std::string(path), std::move(value), array_element});
	}

	/** @brief Queries the build data attached to a BLAS or TLAS without borrowing its inputs. */
	[[nodiscard]] bool HasAccelerationData(ID3D12Resource* resource, GUID const& key) {
		UINT bytes{};
		auto const status = resource->GetPrivateData(key, &bytes, nullptr);
		if (status == DXGI_ERROR_NOT_FOUND) {
			return false;
		}
		ThrowIfFailed(status);
		return bytes != 0;
	}

	/** @brief Only a sampled texture can share a shader declaration with a sampler. */
	void ValidateBindingView(
	    Microsoft::WRL::ComPtr<ID3D12DeviceContext> const& context,
	    fyuu_rhi::d3d12::View const& view,
	    bool combined
	) {
		using fyuu_rhi::d3d12::DescriptorType;
		RejectPipeline const Reject{context};
		if (!view.allocation || !view.descriptors || !view.descriptors->BelongsTo(context.Get())) {
			Reject("The D3D12 view must belong to the resource group's device");
		}
		auto* srv = view.descriptors->Find(DescriptorType::SRV);
		if (combined) {
			if (!srv ||
			    view.allocation->GetResource()->GetDesc().Dimension ==
			        D3D12_RESOURCE_DIMENSION_BUFFER) {
				Reject("A combined D3D12 binding requires a texture SRV");
			}
		} else if (!srv && !view.descriptors->Find(DescriptorType::UAV)) {
			Reject("A D3D12 view binding requires an SRV or UAV");
		}
	}

	void ValidateBindingSampler(
	    Microsoft::WRL::ComPtr<ID3D12DeviceContext> const& context,
	    fyuu_rhi::d3d12::Sampler const& sampler
	) {
		if (!sampler || !sampler->BelongsTo(context.Get()) ||
		    !sampler->Find(fyuu_rhi::d3d12::DescriptorType::Sampler)) {
			RejectPipeline{context}("The D3D12 sampler must belong to the resource group's device");
		}
	}

	struct VertexInput {
		std::string semantic_name;
		std::uint32_t location;
		std::uint32_t semantic_index;
	};

	/** @brief Keeps disk transactions short and leaves compilation outside the cache lock. */
	struct CacheFile {
		LogicalDevice const& logical_device;
		std::string_view kind;
		std::string_view name;
		std::string key;

		void Access(auto const& Operation) const {
			try {
				logical_device->GetDiskCache().WithPipelineFile(
				    key,
				    "d3d12",
				    kind,
				    name,
				    Operation
				);
			} catch (std::filesystem::filesystem_error const& error) {
				logical_device->WriteLog(Level::Warning, error.what());
			}
		}

		[[nodiscard]] std::vector<std::byte> Read() const {
			std::vector<std::byte> data;
			Access([&](auto const& path) {
				data = fyuu_rhi::cache::ReadBytes(path);
			});
			return data;
		}

		void Write(std::span<std::byte const> data) const {
			std::filesystem::path failed_path;
			Access([&](auto const& path) {
				if (!fyuu_rhi::cache::WriteFileAtomically(path, data)) {
					failed_path = path;
				}
			});
			if (!failed_path.empty()) {
				logical_device->WriteLog(
				        Level::Warning,
				        std::format(
				            "Failed to write {} bytes to D3D12 pipeline cache '{}'",
				            data.size(),
				            boost::locale::conv::utf_to_utf<char>(failed_path.native())
				        )
				    );
			}
		}
	};

	/** @brief Keeps bytecode and input semantics alive through native state creation. */
	struct CompiledProgram {
		fyuu_rhi::d3d12::Pipeline pipeline;
		Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
		std::vector<fyuu_rhi::shader::ShaderCode> code;
		std::vector<VertexInput> vertex_inputs;
		std::uint64_t root_hash;

		/** @brief Borrows DXIL from its cache buffer or the original Slang blob. */
		[[nodiscard]] D3D12_SHADER_BYTECODE Bytecode(std::size_t index) const noexcept {
			return std::visit(
			    []<class Storage>(Storage const& storage) -> D3D12_SHADER_BYTECODE {
				    if constexpr (std::is_same_v<Storage, Slang::ComPtr<slang::IBlob>>) {
					    return {storage->getBufferPointer(), storage->getBufferSize()};
				    } else {
					    return {storage.data(), storage.size()};
				    }
			    },
			    code[index]
			);
		}

		/** @brief Both the pipeline state and the root signature retain the device context. */
		void AttachInterfaces(ID3D12Object* state, ID3D12DeviceContext* context) const {
			auto Format = [](std::string_view message) {
				return std::format("Attaching D3D12 pipeline interfaces failed: {}", message);
			};
			auto const& key = __uuidof(ID3D12DeviceContext);
			if (HRESULT const hr = root_signature->SetPrivateDataInterface(key, context);
			    FAILED(hr)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
				context->WriteLog(fyuu_rhi::log::Level::Error, Format(com_error.what()));
				throw com_error;
			}
			if (HRESULT const hr = state->SetPrivateDataInterface(key, context); FAILED(hr)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
				context->WriteLog(fyuu_rhi::log::Level::Error, Format(com_error.what()));
				throw com_error;
			}
			if (HRESULT const hr = state->SetPrivateDataInterface(
			        __uuidof(ID3D12RootSignature),
			        root_signature.Get()
			    );
			    FAILED(hr)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
				context->WriteLog(fyuu_rhi::log::Level::Error, Format(com_error.what()));
				throw com_error;
			}
		}
	};

	/** @brief Selects the highest DXIL profile supported by both the device and Slang. */
	[[nodiscard]] SlangProfileID FindDXILProfile(
	    slang::IGlobalSession* global,
	    D3D_SHADER_MODEL shader_model
	) {
		for (unsigned model = shader_model; model >= D3D_SHADER_MODEL_6_0; --model) {
			auto const name = std::format("sm_6_{}", model - D3D_SHADER_MODEL_6_0);
			auto const profile = global->findProfile(name.c_str());
			if (profile != SLANG_PROFILE_UNKNOWN) {
				return profile;
			}
		}
		throw std::runtime_error("No common DXIL shader profile for Slang and D3D12");
	}

	/** @brief Traverses vertex structs while ignoring system-generated inputs. */
	void ReflectVertexInput(CompiledProgram& result, slang::VariableLayoutReflection* variable) {
		auto* type = variable ? variable->getTypeLayout() : nullptr;
		if (!type) {
			return;
		}
		if (type->getFieldCount()) {
			for (unsigned i = 0; i < type->getFieldCount(); ++i) {
				ReflectVertexInput(result, type->getFieldByIndex(i));
			}
			return;
		}
		auto const* semantic = variable->getSemanticName();
		if (semantic && !std::string_view(semantic).starts_with("SV_") &&
		    variable->getCategory() == slang::ParameterCategory::VaryingInput) {
			result.vertex_inputs.push_back(
			    {semantic,
				 CheckedUint32(variable->getBindingIndex(), "vertex input location"),
				 CheckedUint32(variable->getSemanticIndex(), "semantic index")}
			);
		}
	}

	/** @brief A combined texture sampler occupies separate SRV and sampler tables. */
	void VisitDescriptorRanges(
	    fyuu_rhi::shader::DescriptorBinding const& binding,
	    RejectPipeline const& Reject,
	    auto const& Visit
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		using Category = slang::ParameterCategory;
		auto const& flags = binding.flags;
		bool const sampler = flags.Contains(Bits::SamplerBinding);
		bool const combined = sampler && flags.Contains(Bits::TextureBinding);
		if (!binding.count || (combined && binding.count != 1u)) {
			Reject("D3D12 requires nonempty bindings and scalar combined texture samplers");
		}
		if (flags.Contains(Bits::UniformBuffer)) {
			Visit(DescriptorType::CBV, D3D12_DESCRIPTOR_RANGE_TYPE_CBV, Category::ConstantBuffer);
		} else if (flags.Contains(Bits::StorageBinding)) {
			Visit(DescriptorType::UAV, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, Category::UnorderedAccess);
		} else if (!sampler || combined) {
			Visit(DescriptorType::SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, Category::ShaderResource);
		}
		if (sampler) {
			Visit(
			    DescriptorType::Sampler,
			    D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER,
			    Category::SamplerState
			);
		}
	}

	/** @brief Writes one descriptor at the reflected array index in a shader-visible table. */
	struct WriteGroupDescriptor {
		RejectPipeline Reject;
		std::string_view path;
		D3D12_CPU_DESCRIPTOR_HANDLE destination;
		DescriptorType type;
		UINT shape;
		UINT structure_stride;
		bool combined;

		[[noreturn]] void Mismatch() const {
			Reject(std::format("Resource does not match D3D12 shader variable '{}'", path));
		}

		void Copy(fyuu_rhi::d3d12::Descriptor const& source) const {
			auto* slot = source->Find(type);
			if (!slot) {
				Mismatch();
			}
			Reject.context->GetDevice()->CopyDescriptorsSimple(
			    1,
			    destination,
			    slot->GetHostHandle(),
			    type == DescriptorType::Sampler ? D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER :
			                                      D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV
			);
		}

		void operator()(fyuu_rhi::d3d12::View const& view) const {
			auto const dimension = view.allocation->GetResource()->GetDesc().Dimension;
			bool const buffer = shape == SLANG_TEXTURE_BUFFER || shape == SLANG_BYTE_ADDRESS_BUFFER;
			if (combined || shape == SLANG_ACCELERATION_STRUCTURE ||
			    shape == SLANG_STRUCTURED_BUFFER ||
			    buffer != (dimension == D3D12_RESOURCE_DIMENSION_BUFFER)) {
				Mismatch();
			}
			Copy(view.descriptors);
		}

		void operator()(fyuu_rhi::d3d12::Sampler const& sampler) const {
			if (combined || type != DescriptorType::Sampler) {
				Mismatch();
			}
			Copy(sampler);
		}

		void operator()(ResourceGroupBuilder::Combined const& pair) const {
			if (!combined) {
				Mismatch();
			}
			Copy(type == DescriptorType::Sampler ? pair.sampler : pair.view.descriptors);
		}

		void operator()(ResourceGroupBuilder::AccelerationStructure const& structure) const {
			if (shape != SLANG_ACCELERATION_STRUCTURE) {
				Mismatch();
			}
			auto const desc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::RaytracingAccelStruct(
			    structure->GetResource()->GetGPUVirtualAddress()
			);
			Reject.context->GetDevice()->CreateShaderResourceView(
			    nullptr,
			    &desc,
			    destination
			);
		}

		void operator()(ResourceGroupBuilder::Buffer const& buffer) const {
			auto* device = Reject.context->GetDevice();
			auto* resource = buffer.allocation->GetResource();
			auto const [offset, size] = buffer.range;
			auto const desc = resource->GetDesc();
			if (type == DescriptorType::CBV) {
				constexpr auto alignment = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
				if (offset % alignment || size > D3D12_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 16u) {
					Reject(std::format("Invalid D3D12 constant buffer range for '{}'", path));
				}
				auto const bytes = (size + alignment - 1) / alignment * alignment;
				if (bytes > desc.Width - offset) {
					Reject(
					    std::format(
					        "Aligned D3D12 constant buffer '{}' exceeds its allocation",
					        path
					    )
					);
				}
				D3D12_CONSTANT_BUFFER_VIEW_DESC const cbv{
				    resource->GetGPUVirtualAddress() + offset,
				    static_cast<UINT>(bytes)
				};
				device->CreateConstantBufferView(&cbv, destination);
				return;
			}
			if (shape != SLANG_BYTE_ADDRESS_BUFFER && shape != SLANG_STRUCTURED_BUFFER) {
				Mismatch();
			}
			auto const stride = structure_stride ? structure_stride : sizeof(UINT);
			if (offset % stride || size % stride ||
			    (!structure_stride && offset % D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT) ||
			    size / stride > (UINT64{1} << D3D12_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP)) {
				Reject(std::format("Invalid D3D12 storage buffer range for '{}'", path));
			}
			auto const count = static_cast<UINT>(size / stride);
			auto const first = offset / stride;
			if (type == DescriptorType::UAV) {
				if (!(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) {
					Reject(std::format("D3D12 buffer '{}' requires unordered access", path));
				}
				using UAV = CD3DX12_UNORDERED_ACCESS_VIEW_DESC;
				auto const uav = structure_stride ?
				    UAV::StructuredBuffer(count, structure_stride, first) :
				    UAV::RawBuffer(count, first);
				device->CreateUnorderedAccessView(resource, nullptr, &uav, destination);
			} else {
				using SRV = CD3DX12_SHADER_RESOURCE_VIEW_DESC;
				auto const srv = structure_stride ?
				    SRV::StructuredBuffer(count, structure_stride, first) :
				    SRV::RawBuffer(count, first);
				device->CreateShaderResourceView(resource, &srv, destination);
			}
		}
	};

	/** @brief Skips the synthetic element layout at the root of a Slang parameter block. */
	[[nodiscard]] std::string BindingPath(fyuu_rhi::shader::BindingLocation const& field) {
		if (field.block && !field.parent) {
			/// @brief The implicit constant buffer belongs to the block variable itself.
			return field.block->getName();
		}
		std::string path;
		auto Append = [&](this auto const& Self, auto const& current) -> void {
			if (current.parent && (current.parent->parent || !current.block)) {
				Self(*current.parent);
				path += '.';
			}
			auto const* name = current.variable->getName();
			if (!name || !*name) {
				throw std::runtime_error("Missing D3D12 shader variable name");
			}
			path += name;
		};
		Append(field);
		return path;
	}

	/** @brief Writes the sorted elements to consecutive slots in the appropriate device heap. */
	[[nodiscard]] fyuu_rhi::d3d12::Descriptor BuildDescriptorTable(
	    RejectPipeline const& Reject,
	    DescriptorType type,
	    slang::TypeLayoutReflection* leaf,
	    std::span<ResourceGroupBuilder::Binding const> elements,
	    bool combined
	) {
		auto const& path = elements.front().path;
		auto const shape = leaf->getResourceShape() & SLANG_RESOURCE_BASE_SHAPE_MASK;
		UINT stride = 0;
		if (shape == SLANG_STRUCTURED_BUFFER) {
			auto* element = leaf->getElementTypeLayout();
			stride = element ? CheckedUint32(element->getStride(), "structured buffer stride") : 0;
			if (!stride || stride % sizeof(UINT) ||
			    stride > D3D12_REQ_MULTI_ELEMENT_STRUCTURE_SIZE_IN_BYTES) {
				Reject(std::format("Invalid D3D12 structured buffer stride for '{}'", path));
			}
		}
		auto table = Reject.context->AllocateDescriptorTable(
		    type,
		    static_cast<UINT>(elements.size())
		);
		auto const increment = table->GetHandleIncrement();
		WriteGroupDescriptor
		    Write{Reject, path, table->GetHostHandle(), type, shape, stride, combined};
		for (auto const& element : elements) {
			std::visit(Write, element.value);
			Write.destination.ptr += increment;
		}
		return table;
	}

	/** @brief Resolve group-relative paths while the linked layouts are alive. */
	[[nodiscard]] std::vector<ResourceGroup::Table> BuildDescriptorTables(
	    RejectPipeline const& Reject,
	    ResourceGroupBuilder const& builder,
	    slang::ProgramLayout* layout,
	    slang::ProgramLayout* native_layout
	) {
		using Binding = ResourceGroupBuilder::Binding;
		using Bits = fyuu_rhi::ResourceFlagBits;
		std::vector<ResourceGroup::Table> tables;
		tables.reserve(std::min<std::size_t>(builder.bindings.size(), D3D12_MAX_ROOT_COST));
		UINT root = 0;
		std::size_t matched = 0;
		fyuu_rhi::shader::VisitBindings(
		    layout,
		    native_layout,
		    [&](auto const& binding, fyuu_rhi::shader::BindingLocation const& native) {
			    auto const path = BindingPath(native);
			    auto const elements =
			        std::ranges::equal_range(builder.bindings, path, {}, &Binding::path);
			    auto const first =
			        CheckedUint32(elements.begin() - builder.bindings.begin(), "binding index");
			    if (!elements.empty()) {
				    if (std::ranges::contains(
				            tables,
				            first,
				            &ResourceGroup::Table::first_binding
				        )) {
					    Reject(std::format("Ambiguous D3D12 shader variable '{}'", path));
				    }
				    if (elements.size() != binding.count ||
					    elements.back().array_element >= binding.count) {
					    Reject(
					        std::format(
					            "D3D12 '{}' requires exactly {} elements",
					            path,
					            binding.count
					        )
					    );
				    }
				    matched += elements.size();
			    }
			    VisitDescriptorRanges(binding, Reject, [&](DescriptorType type, auto, auto) {
				    auto const parameter = root++;
				    if (elements.empty()) {
					    return;
				    }
				    auto* leaf = native.variable->getTypeLayout()->unwrapArray();
				    bool const combined = binding.flags.Contains(Bits::TextureBinding) &&
				        binding.flags.Contains(Bits::SamplerBinding);
				    tables.push_back(
				        {BuildDescriptorTable(Reject, type, leaf, elements, combined),
						 parameter,
						 first}
				    );
			    });
		    }
		);
		if (matched != builder.bindings.size()) {
			for (auto const& binding : builder.bindings) {
				if (std::ranges::none_of(tables, [&](auto const& table) {
					    return builder.bindings[table.first_binding].path == binding.path;
				    })) {
					Reject(std::format("Unknown D3D12 shader variable '{}'", binding.path));
				}
			}
		}
		return tables;
	}

	/** @brief Accumulates native descriptor tables and root constants in binding order. */
	struct RootSignatureLayout {
		std::vector<D3D12_DESCRIPTOR_RANGE1> ranges;
		std::vector<D3D12_ROOT_CONSTANTS> constants;

		void AddConstants(
		    slang::VariableLayoutReflection* variable,
		    slang::VariableLayoutReflection* native,
		    RejectPipeline const& Reject
		) {
			using Category = slang::ParameterCategory;
			auto* type = variable->getTypeLayout();
			auto* block = type->getElementTypeLayout();
			auto size = CheckedUint32(
			    (block ? block : type)->getSize(Category::Uniform),
			    "push constant size"
			);
			if (!native || variable->getOffset(Category::PushConstantBuffer) != 0 || !size ||
			    size % sizeof(UINT)) {
				Reject(
				    "D3D12 push constants require a nonempty DWORD-aligned block at offset zero"
				);
			}
			constants.push_back(
			    {CheckedUint32(native->getBindingIndex(), "constant register"),
				 CheckedUint32(native->getBindingSpace(), "constant register space"),
				 static_cast<UINT>(size / sizeof(UINT))}
			);
		}

		[[nodiscard]] std::uint64_t Hash() const {
			boost::hash2::xxhash_64 hash;
			auto Fields = [&hash](auto const&... values) {
				(hash.update(&values, sizeof(values)), ...);
			};
			Fields(ranges.size(), constants.size());
			for (auto const& range : ranges) {
				Fields(
				    range.RangeType,
				    range.NumDescriptors,
				    range.BaseShaderRegister,
				    range.RegisterSpace
				);
			}
			for (auto const& block : constants) {
				Fields(block.ShaderRegister, block.RegisterSpace, block.Num32BitValues);
			}

			return hash.result();
		}
	};

	/** @brief Each resource table costs one DWORD. Push constants follow all tables. */
	[[nodiscard]] Microsoft::WRL::ComPtr<ID3D12RootSignature> CreateRootSignature(
	    LogicalDevice const& logical_device,
	    RootSignatureLayout const& layout,
	    std::uint64_t root_hash
	) {
		CacheFile const
		    cache{logical_device, "root-signatures", {}, std::format("{:016x}", root_hash)};
		Microsoft::WRL::ComPtr<ID3D12RootSignature> signature;
		auto Create = [&](std::span<std::byte const> serialized) {
			return logical_device->GetDevice()->CreateRootSignature(
			    0,
			    serialized.data(),
			    serialized.size(),
			    IID_PPV_ARGS(&signature)
			);
		};
		if (auto cached = cache.Read(); !cached.empty() && SUCCEEDED(Create(cached))) {
			return signature;
		}
		std::vector<D3D12_ROOT_PARAMETER1> parameters;
		parameters.reserve(layout.ranges.size() + layout.constants.size());
		for (auto const& range : layout.ranges) {
			parameters.push_back(
			    {.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE,
				 .DescriptorTable = {1, &range},
				 .ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL}
			);
		}
		for (auto const& block : layout.constants) {
			parameters.push_back(
			    {.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS,
				 .Constants = block,
				 .ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL}
			);
		}
		D3D12_VERSIONED_ROOT_SIGNATURE_DESC descriptor{
		    .Version = D3D_ROOT_SIGNATURE_VERSION_1_1,
		    .Desc_1_1 = {
		        .NumParameters = static_cast<UINT>(parameters.size()),
		        .pParameters = parameters.data(),
		        .NumStaticSamplers = 0,
		        .pStaticSamplers = nullptr,
		        .Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		    }
		};
		Microsoft::WRL::ComPtr<ID3DBlob> blob;
		Microsoft::WRL::ComPtr<ID3DBlob> errors;
		auto result = D3D12SerializeVersionedRootSignature(&descriptor, &blob, &errors);
		if (FAILED(result)) {
			std::string_view message;
			if (errors) {
				message = {
				    static_cast<char const*>(errors->GetBufferPointer()),
				    errors->GetBufferSize()
				};
				if (message.ends_with('\0')) {
					message.remove_suffix(1);
				}
			}
			auto com_error = fyuu_rhi::d3d12::FromCOMError(result);
			logical_device->WriteLog(
			    Level::Error,
			    std::format("D3D12SerializeVersionedRootSignature: {} {}", com_error.what(), message)
			);
			throw com_error;
		}
		std::span const serialized{
		    static_cast<std::byte const*>(blob->GetBufferPointer()),
		    blob->GetBufferSize()
		};
		if (HRESULT const hr = Create(serialized); FAILED(hr)) {
			logical_device->LogAndThrow(hr, "CreateRootSignature");
		}
		cache.Write(serialized);
		return signature;
	}

	/** @brief Validates declared stages before creating a root signature or consulting shader caches. */
	[[nodiscard]] CompiledProgram ReflectProgram(
	    LogicalDevice const& logical_device,
	    slang::ProgramLayout* native_layout,
	    slang::ProgramLayout* layout,
	    std::span<Program::EntryPoint const> entries
	) {
		RejectPipeline const Reject{logical_device};
		CompiledProgram result{};
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto const index = static_cast<SlangUInt>(i);
			auto* entry = native_layout->getEntryPointByIndex(index);
			if (!entry || entry->getStage() != ShaderStage(entries[i].stage)) {
				Reject("Slang stage mismatch: " + entries[i].name);
			}
			if (entries[i].stage != fyuu_rhi::pipeline::Stage::Vertex) {
				continue;
			}
			auto* vertex = layout->getEntryPointByIndex(index);
			if (!vertex || vertex->getStage() != SLANG_STAGE_VERTEX) {
				continue;
			}
			for (unsigned p = 0; p < vertex->getParameterCount(); ++p) {
				ReflectVertexInput(result, vertex->getParameterByIndex(p));
			}
		}

		RootSignatureLayout root;
		fyuu_rhi::shader::VisitBindings(
		    layout,
		    native_layout,
		    [&](auto const& binding, auto const& native) {
			    VisitDescriptorRanges(
			        binding,
			        Reject,
			        [&](DescriptorType, auto kind, auto category) {
				        if (!HasCategory(native.variable, category)) {
					        Reject("Missing DXIL register category for a reflected resource");
				        }
				        root.ranges.push_back(
				            {kind,
							 binding.count,
							 native.Offset(category),
							 native.Space(category),
							 D3D12_DESCRIPTOR_RANGE_FLAG_NONE,
							 D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND}
				        );
			        }
			    );
		    },
		    [&](auto* variable, auto* native) {
			    root.AddConstants(variable, native, Reject);
		    }
		);

		auto cost = root.ranges.size();
		for (auto const& block : root.constants) {
			cost += block.Num32BitValues;
		}
		if (cost > D3D12_MAX_ROOT_COST) {
			Reject("D3D12 root signature exceeds 64 DWORDs");
		}

		result.root_hash = root.Hash();
		result.root_signature = CreateRootSignature(logical_device, root, result.root_hash);
		return result;
	}

	/** @brief Completes Slang's serial front end and reflection before scheduling DXIL generation. */
	[[nodiscard]] CompiledProgram CompileDXIL(
	    LogicalDevice const& logical_device,
	    D3D_SHADER_MODEL shader_model,
	    Program const& program
	) {
		fyuu_rhi::shader::Compiler compiler{program, [&](Level level, std::string_view message) {
			                                    logical_device->WriteLog(level, message);
		                                    }};
		/// @brief DXIL provides native registers. SPIR-V supplies the RHI binding numbers.
		constexpr SlangInt dxil_target = 0;
		constexpr SlangInt binding_target = 1;
		slang::TargetDesc targets[2]{};
		targets[dxil_target].format = SLANG_DXIL;
		targets[dxil_target].profile = FindDXILProfile(compiler.global, shader_model);
		targets[binding_target].format = SLANG_SPIRV;
		auto session = compiler.CreateSession(targets);
		auto linked = compiler.LinkProgram(session.get());
		auto* native = compiler.Layout(linked.get(), dxil_target);
		auto* layout = compiler.Layout(linked.get(), binding_target);
		auto output = ReflectProgram(logical_device, native, layout, program.entry_points);
		output.pipeline.modules.With([&](auto& modules) {
			modules = fyuu_rhi::shader::CompiledModules::Capture(
			    session.get(),
			    program,
			    targets[0].profile
			);
		});
		output.code =
		    compiler.CompileEntryPoints(logical_device->GetDiskCache(), linked.get(), SLANG_DXIL);
		return output;
	}

	/** @brief Hashes the fixed-function state and input semantics without pointers or padding. */
	void HashGraphicsState(
	    boost::hash2::xxhash_64& hash,
	    D3D12_GRAPHICS_PIPELINE_STATE_DESC const& native
	) {
		auto Fields = [&hash](auto const&... values) {
			(hash.update(&values, sizeof(values)), ...);
		};
		Fields(native.BlendState.AlphaToCoverageEnable, native.BlendState.IndependentBlendEnable);
		for (auto const& blend_target : native.BlendState.RenderTarget) {
			Fields(
			    blend_target.BlendEnable,
			    blend_target.LogicOpEnable,
			    blend_target.SrcBlend,
			    blend_target.DestBlend,
			    blend_target.BlendOp,
			    blend_target.SrcBlendAlpha,
			    blend_target.DestBlendAlpha,
			    blend_target.BlendOpAlpha,
			    blend_target.LogicOp,
			    blend_target.RenderTargetWriteMask
			);
		}
		Fields(
		    native.SampleMask,
		    native.RasterizerState.FillMode,
		    native.RasterizerState.CullMode,
		    native.RasterizerState.FrontCounterClockwise,
		    native.RasterizerState.DepthBias,
		    native.RasterizerState.DepthBiasClamp,
		    native.RasterizerState.SlopeScaledDepthBias,
		    native.RasterizerState.DepthClipEnable,
		    native.RasterizerState.MultisampleEnable,
		    native.RasterizerState.AntialiasedLineEnable,
		    native.RasterizerState.ForcedSampleCount,
		    native.RasterizerState.ConservativeRaster,
		    native.DepthStencilState.DepthEnable,
		    native.DepthStencilState.DepthWriteMask,
		    native.DepthStencilState.DepthFunc,
		    native.DepthStencilState.StencilEnable,
		    native.DepthStencilState.StencilReadMask,
		    native.DepthStencilState.StencilWriteMask,
		    native.InputLayout.NumElements,
		    native.IBStripCutValue,
		    native.PrimitiveTopologyType,
		    native.NumRenderTargets,
		    native.DSVFormat,
		    native.SampleDesc.Count,
		    native.SampleDesc.Quality,
		    native.NodeMask,
		    native.Flags
		);
		for (
		    auto const* face :
		    {&native.DepthStencilState.FrontFace, &native.DepthStencilState.BackFace}
		) {
			Fields(
			    face->StencilFailOp,
			    face->StencilDepthFailOp,
			    face->StencilPassOp,
			    face->StencilFunc
			);
		}
		for (auto format : native.RTVFormats) {
			Fields(format);
		}
		auto const& layout = native.InputLayout;
		for (auto const& element : std::span{layout.pInputElementDescs, layout.NumElements}) {
			auto const length = std::char_traits<char>::length(element.SemanticName);
			Fields(length);
			hash.update(element.SemanticName, length);
			Fields(
			    element.SemanticIndex,
			    element.Format,
			    element.InputSlot,
			    element.AlignedByteOffset,
			    element.InputSlotClass,
			    element.InstanceDataStepRate
			);
		}
	}

	/** @brief Includes the adapter identity, layout and stage order in native PSO keys. */
	[[nodiscard]] CacheFile PipelineCache(
	    LogicalDevice const& logical_device,
	    fyuu_rhi::d3d12::PipelineCapabilities const& capabilities,
	    CompiledProgram const& program,
	    Program const& descriptor,
	    D3D12_GRAPHICS_PIPELINE_STATE_DESC const* graphics = nullptr
	) {
		boost::hash2::xxhash_64 hash;
		hash.update(&capabilities.vendor_id, sizeof(capabilities.vendor_id));
		hash.update(&capabilities.device_id, sizeof(capabilities.device_id));
		hash.update(&capabilities.subsystem_id, sizeof(capabilities.subsystem_id));
		hash.update(&capabilities.revision, sizeof(capabilities.revision));
		hash.update(
		    &capabilities.driver_version_or_luid,
		    sizeof(capabilities.driver_version_or_luid)
		);
		hash.update(&program.root_hash, sizeof(program.root_hash));
		for (std::size_t i = 0; i < program.code.size(); ++i) {
			auto stage = descriptor.entry_points[i].stage;
			hash.update(&stage, sizeof(stage));
			auto const bytecode = program.Bytecode(i);
			hash.update(bytecode.pShaderBytecode, bytecode.BytecodeLength);
		}
		if (graphics) {
			HashGraphicsState(hash, *graphics);
		}
		return {
		    logical_device,
		    graphics ? "graphics" : "compute",
		    descriptor.modules.front().name,
		    std::format("{:016x}", hash.result())
		};
	}

	/** @brief Rebuilds a cached PSO if the current driver rejects its blob. */
	template <class Descriptor>
	[[nodiscard]] Microsoft::WRL::ComPtr<ID3D12PipelineState> CreateCachedPSO(
	    CacheFile const& cache,
	    Descriptor& native
	) {
		Microsoft::WRL::ComPtr<ID3D12PipelineState> state;
		auto* device = cache.logical_device->GetDevice();
		Microsoft::WRL::ComPtr<ID3D12Device2> mesh_device;
		if constexpr (std::is_same_v<Descriptor, CD3DX12_PIPELINE_STATE_STREAM2>) {
			if (auto const status = device->QueryInterface(IID_PPV_ARGS(&mesh_device));
			    FAILED(status)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(status);
				cache.logical_device->WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format("QueryInterface(ID3D12Device2): {}", com_error.what())
				);
				throw com_error;
			}
		}
		auto Create = [&] {
			if constexpr (std::is_same_v<Descriptor, D3D12_COMPUTE_PIPELINE_STATE_DESC>) {
				return device->CreateComputePipelineState(&native, IID_PPV_ARGS(&state));
			} else if constexpr (std::is_same_v<Descriptor, D3D12_GRAPHICS_PIPELINE_STATE_DESC>) {
				return device->CreateGraphicsPipelineState(&native, IID_PPV_ARGS(&state));
			} else {
				D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof(native), &native};
				return mesh_device->CreatePipelineState(&stream, IID_PPV_ARGS(&state));
			}
		};

		if (auto cached = cache.Read(); !cached.empty()) {
			native.CachedPSO = D3D12_CACHED_PIPELINE_STATE{cached.data(), cached.size()};
			auto const status = Create();
			native.CachedPSO = D3D12_CACHED_PIPELINE_STATE{};
			if (SUCCEEDED(status)) {
				return state;
			}
		}

		if (HRESULT const hr = Create(); FAILED(hr)) {
			auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
			cache.logical_device->WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format("D3D12 {} pipeline creation failed: {}", cache.kind, com_error.what())
			);
			throw com_error;
		}
		Microsoft::WRL::ComPtr<ID3DBlob> blob;
		if (SUCCEEDED(state->GetCachedBlob(&blob)) && blob) {
			cache.Write(
			    {static_cast<std::byte const*>(blob->GetBufferPointer()), blob->GetBufferSize()}
			);
		}
		return state;
	}

	/** @brief The hull shader input patch determines how many vertices form a primitive. */
	[[nodiscard]] D3D_PRIMITIVE_TOPOLOGY PatchTopology(D3D12_SHADER_BYTECODE const& hull) {
		Microsoft::WRL::ComPtr<IDxcUtils> utils;
		ThrowIfFailed(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils)));
		DxcBuffer const buffer{hull.pShaderBytecode, hull.BytecodeLength, DXC_CP_ACP};
		Microsoft::WRL::ComPtr<ID3D12ShaderReflection> reflection;
		ThrowIfFailed(utils->CreateReflection(&buffer, IID_PPV_ARGS(&reflection)));
		D3D12_SHADER_DESC shader{};
		ThrowIfFailed(reflection->GetDesc(&shader));
		if (shader.InputPrimitive < D3D_PRIMITIVE_1_CONTROL_POINT_PATCH ||
		    shader.InputPrimitive > D3D_PRIMITIVE_32_CONTROL_POINT_PATCH) {
			throw std::invalid_argument("A D3D12 hull shader requires an input patch");
		}
		return static_cast<D3D_PRIMITIVE_TOPOLOGY>(
		    D3D_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST +
		    (shader.InputPrimitive - D3D_PRIMITIVE_1_CONTROL_POINT_PATCH)
		);
	}

	/** @brief Pairs the pipeline topology type with the input assembler's concrete topology. */
	struct NativeTopology {
		D3D12_PRIMITIVE_TOPOLOGY_TYPE type;
		D3D_PRIMITIVE_TOPOLOGY input;
	};

	[[nodiscard]] NativeTopology MapTopology(fyuu_rhi::pipeline::PrimitiveTopology topology) {
		using enum fyuu_rhi::pipeline::PrimitiveTopology;
		switch (topology) {
			case PointList:
				return {D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT, D3D_PRIMITIVE_TOPOLOGY_POINTLIST};
			case LineList:
				return {D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE, D3D_PRIMITIVE_TOPOLOGY_LINELIST};
			case LineStrip:
				return {D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE, D3D_PRIMITIVE_TOPOLOGY_LINESTRIP};
			case TriangleList:
				return {
				    D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
				    D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST
				};
			case TriangleStrip:
				return {
				    D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
				    D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP
				};
			default:
				throw std::invalid_argument("Invalid D3D12 primitive topology");
		}
	}

	D3D12_COMPARISON_FUNC MapPipelineCompare(fyuu_rhi::pipeline::CompareOperation operation) {
		using enum fyuu_rhi::pipeline::CompareOperation;
		switch (operation) {
			case Never:
				return D3D12_COMPARISON_FUNC_NEVER;
			case Less:
				return D3D12_COMPARISON_FUNC_LESS;
			case Equal:
				return D3D12_COMPARISON_FUNC_EQUAL;
			case LessEqual:
				return D3D12_COMPARISON_FUNC_LESS_EQUAL;
			case Greater:
				return D3D12_COMPARISON_FUNC_GREATER;
			case NotEqual:
				return D3D12_COMPARISON_FUNC_NOT_EQUAL;
			case GreaterEqual:
				return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
			case Always:
				return D3D12_COMPARISON_FUNC_ALWAYS;
			default:
				throw std::invalid_argument("Invalid D3D12 comparison operation");
		}
	}

	D3D12_STENCIL_OP MapStencilOperation(fyuu_rhi::pipeline::StencilOperation operation) {
		using enum fyuu_rhi::pipeline::StencilOperation;
		switch (operation) {
			case Keep:
				return D3D12_STENCIL_OP_KEEP;
			case Zero:
				return D3D12_STENCIL_OP_ZERO;
			case Replace:
				return D3D12_STENCIL_OP_REPLACE;
			case Invert:
				return D3D12_STENCIL_OP_INVERT;
			case IncrementClamp:
				return D3D12_STENCIL_OP_INCR_SAT;
			case DecrementClamp:
				return D3D12_STENCIL_OP_DECR_SAT;
			case IncrementWrap:
				return D3D12_STENCIL_OP_INCR;
			case DecrementWrap:
				return D3D12_STENCIL_OP_DECR;
			default:
				throw std::invalid_argument("Invalid D3D12 stencil operation");
		}
	}

	D3D12_DEPTH_STENCILOP_DESC MapStencilFace(fyuu_rhi::pipeline::StencilFaceState const& source) {
		return {
		    .StencilFailOp = MapStencilOperation(source.fail_operation),
		    .StencilDepthFailOp = MapStencilOperation(source.depth_fail_operation),
		    .StencilPassOp = MapStencilOperation(source.pass_operation),
		    .StencilFunc = MapPipelineCompare(source.compare)
		};
	}

	D3D12_BLEND MapBlendFactor(fyuu_rhi::pipeline::BlendFactor factor) {
		using enum fyuu_rhi::pipeline::BlendFactor;
		switch (factor) {
			case Zero:
				return D3D12_BLEND_ZERO;
			case One:
				return D3D12_BLEND_ONE;
			case SourceColor:
				return D3D12_BLEND_SRC_COLOR;
			case OneMinusSourceColor:
				return D3D12_BLEND_INV_SRC_COLOR;
			case SourceAlpha:
				return D3D12_BLEND_SRC_ALPHA;
			case OneMinusSourceAlpha:
				return D3D12_BLEND_INV_SRC_ALPHA;
			case DestinationColor:
				return D3D12_BLEND_DEST_COLOR;
			case OneMinusDestinationColor:
				return D3D12_BLEND_INV_DEST_COLOR;
			case DestinationAlpha:
				return D3D12_BLEND_DEST_ALPHA;
			case OneMinusDestinationAlpha:
				return D3D12_BLEND_INV_DEST_ALPHA;
			case SourceAlphaSaturated:
				return D3D12_BLEND_SRC_ALPHA_SAT;
			case Constant:
				return D3D12_BLEND_BLEND_FACTOR;
			case OneMinusConstant:
				return D3D12_BLEND_INV_BLEND_FACTOR;
			default:
				throw std::invalid_argument("Invalid D3D12 blend factor");
		}
	}

	D3D12_BLEND_OP MapBlendOperation(fyuu_rhi::pipeline::BlendOperation operation) {
		using enum fyuu_rhi::pipeline::BlendOperation;
		switch (operation) {
			case Add:
				return D3D12_BLEND_OP_ADD;
			case Subtract:
				return D3D12_BLEND_OP_SUBTRACT;
			case ReverseSubtract:
				return D3D12_BLEND_OP_REV_SUBTRACT;
			case Min:
				return D3D12_BLEND_OP_MIN;
			case Max:
				return D3D12_BLEND_OP_MAX;
			default:
				throw std::invalid_argument("Invalid D3D12 blend operation");
		}
	}

	[[nodiscard]] DXGI_FORMAT MapFormat(
	    fyuu_rhi::ResourceFlagBits format,
	    RejectPipeline const& Reject
	) {
		if (format >= fyuu_rhi::ResourceFlagBits::Count) {
			Reject("A D3D12 pipeline requires an explicit format");
		}
		return fyuu_rhi::d3d12::TextureFormat(fyuu_rhi::ResourceFlags{format}, Reject);
	}

	/** @brief Resolves the reflected semantic and input rate for each vertex attribute. */
	[[nodiscard]] std::vector<D3D12_INPUT_ELEMENT_DESC> BuildInputLayout(
	    fyuu_rhi::pipeline::VertexState const& vertex,
	    std::span<VertexInput const> inputs,
	    RejectPipeline const& Reject
	) {
		std::vector<D3D12_INPUT_ELEMENT_DESC> elements;
		elements.reserve(vertex.attributes.size());
		for (auto const& attribute : vertex.attributes) {
			auto reflected = std::ranges::find(inputs, attribute.location, &VertexInput::location);
			if (reflected == inputs.end()) {
				Reject(std::format("No reflected vertex input at location {}", attribute.location));
			}
			auto buffer = std::ranges::find(
			    vertex.buffers,
			    attribute.slot,
			    &fyuu_rhi::pipeline::VertexBufferLayout::slot
			);
			if (buffer == vertex.buffers.end()) {
				Reject(std::format("No vertex buffer layout for slot {}", attribute.slot));
			}
			bool const per_vertex =
			    buffer->input_rate == fyuu_rhi::pipeline::VertexInputRate::Vertex;
			elements.push_back(
			    {.SemanticName = reflected->semantic_name.c_str(),
				 .SemanticIndex = reflected->semantic_index,
				 .Format = attribute.format == fyuu_rhi::ResourceFlagBits::R32G32B32Float ?
				     DXGI_FORMAT_R32G32B32_FLOAT :
				     MapFormat(attribute.format, Reject),
				 .InputSlot = attribute.slot,
				 .AlignedByteOffset = attribute.offset,
				 .InputSlotClass = per_vertex ? D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA :
				                                D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA,
				 .InstanceDataStepRate = per_vertex ? 0u : 1u}
			);
		}
		return elements;
	}

	[[nodiscard]] D3D12_RASTERIZER_DESC MapRasterization(
	    fyuu_rhi::pipeline::RasterizationState const& source
	) {
		using fyuu_rhi::pipeline::CullMode;
		CD3DX12_RASTERIZER_DESC result(D3D12_DEFAULT);
		result.FrontCounterClockwise =
		    source.front_face == fyuu_rhi::pipeline::FrontFace::CounterClockwise;
		result.CullMode = D3D12_CULL_MODE_NONE;
		if (source.cull_mode == CullMode::Front) {
			result.CullMode = D3D12_CULL_MODE_FRONT;
		} else if (source.cull_mode == CullMode::Back) {
			result.CullMode = D3D12_CULL_MODE_BACK;
		}
		result.DepthBias = source.depth_bias.constant;
		result.SlopeScaledDepthBias = source.depth_bias.slope_scale;
		result.DepthBiasClamp = source.depth_bias.clamp;
		return result;
	}

	[[nodiscard]] D3D12_DEPTH_STENCIL_DESC MapDepthStencil(
	    fyuu_rhi::pipeline::DepthStencilState const& source
	) {
		return {
		    .DepthEnable = source.depth_test_enabled,
		    .DepthWriteMask = source.depth_write_enabled ? D3D12_DEPTH_WRITE_MASK_ALL :
		                                                   D3D12_DEPTH_WRITE_MASK_ZERO,
		    .DepthFunc = MapPipelineCompare(source.depth_compare),
		    .StencilEnable = source.stencil_enabled,
		    .StencilReadMask = static_cast<UINT8>(source.stencil_read_mask),
		    .StencilWriteMask = static_cast<UINT8>(source.stencil_write_mask),
		    .FrontFace = MapStencilFace(source.stencil_front),
		    .BackFace = MapStencilFace(source.stencil_back)
		};
	}

	/** @brief Builds the parts of a graphics PSO that can be validated before compilation. */
	[[nodiscard]] D3D12_GRAPHICS_PIPELINE_STATE_DESC BuildGraphicsState(
	    fyuu_rhi::pipeline::GraphicsPipelineDescriptor const& descriptor,
	    NativeTopology topology,
	    bool tessellation,
	    RejectPipeline const& Reject
	) {
		using fyuu_rhi::ResourceFlagBits;
		auto const& samples = descriptor.multisample;
		if (descriptor.color_targets.size() > D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT) {
			Reject("D3D12 supports at most eight color targets");
		}
		if (samples.sample_count < ResourceFlagBits::Sample1 ||
		    samples.sample_count > ResourceFlagBits::Sample64) {
			Reject("Invalid D3D12 pipeline sample count");
		}

		auto const strip = descriptor.primitive.strip_index_format;
		if (strip &&
		    (tessellation ||
		     (topology.input != D3D_PRIMITIVE_TOPOLOGY_LINESTRIP &&
		      topology.input != D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP))) {
			Reject("D3D12 strip index format requires a strip topology");
		}
		auto const cut = !strip ? D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED :
		    *strip == fyuu_rhi::pipeline::IndexFormat::Uint16 ?
		                          D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFF :
		                          D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFFFFFF;
		auto const rasterizer = MapRasterization(descriptor.rasterization);
		auto const sample_count =
		    fyuu_rhi::d3d12::SampleCount(fyuu_rhi::ResourceFlags{samples.sample_count});
		auto const& depth = descriptor.depth_stencil;
		auto const depth_format = depth ? MapFormat(depth->format, Reject) : DXGI_FORMAT_UNKNOWN;
		CD3DX12_DEPTH_STENCIL_DESC const defaults{D3D12_DEFAULT};
		auto const depth_state = depth ? MapDepthStencil(*depth) :
		                                 D3D12_DEPTH_STENCIL_DESC{
		                                     .DepthEnable = false,
		                                     .DepthWriteMask = defaults.DepthWriteMask,
		                                     .DepthFunc = defaults.DepthFunc,
		                                     .StencilEnable = defaults.StencilEnable,
		                                     .StencilReadMask = defaults.StencilReadMask,
		                                     .StencilWriteMask = defaults.StencilWriteMask,
		                                     .FrontFace = defaults.FrontFace,
		                                     .BackFace = defaults.BackFace
		                                 };

		auto const& targets = descriptor.color_targets;
		auto Blend = [&](std::size_t index) -> D3D12_RENDER_TARGET_BLEND_DESC {
			auto const* target = index < targets.size() ? &targets[index] : nullptr;
			auto const* blend = target && target->blend ? &*target->blend : nullptr;
			return {
			    .BlendEnable = blend != nullptr,
			    .SrcBlend = blend ? MapBlendFactor(blend->color.source_factor) : D3D12_BLEND_ONE,
			    .DestBlend =
			        blend ? MapBlendFactor(blend->color.destination_factor) : D3D12_BLEND_ZERO,
			    .BlendOp = blend ? MapBlendOperation(blend->color.operation) : D3D12_BLEND_OP_ADD,
			    .SrcBlendAlpha =
			        blend ? MapBlendFactor(blend->alpha.source_factor) : D3D12_BLEND_ONE,
			    .DestBlendAlpha =
			        blend ? MapBlendFactor(blend->alpha.destination_factor) : D3D12_BLEND_ZERO,
			    .BlendOpAlpha =
			        blend ? MapBlendOperation(blend->alpha.operation) : D3D12_BLEND_OP_ADD,
			    .LogicOp = D3D12_LOGIC_OP_NOOP,
			    .RenderTargetWriteMask = target ? static_cast<UINT8>(target->write_mask) :
			                                      static_cast<UINT8>(D3D12_COLOR_WRITE_ENABLE_ALL)
			};
		};
		return [&]<std::size_t... I>(std::index_sequence<I...>) {
			return D3D12_GRAPHICS_PIPELINE_STATE_DESC{
			    .BlendState =
			        {.AlphaToCoverageEnable = samples.alpha_to_coverage_enabled,
					 .IndependentBlendEnable = targets.size() > 1u,
					 .RenderTarget = {Blend(I)...}},
			    .SampleMask = samples.mask,
			    .RasterizerState = rasterizer,
			    .DepthStencilState = depth_state,
			    .IBStripCutValue = cut,
			    .PrimitiveTopologyType =
			        tessellation ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH : topology.type,
			    .NumRenderTargets = static_cast<UINT>(targets.size()),
			    .RTVFormats = {(
			        I < targets.size() ? MapFormat(targets[I].format, Reject) : DXGI_FORMAT_UNKNOWN
			    )...},
			    .DSVFormat = depth_format,
			    .SampleDesc = {sample_count, 0}
			};
		}(std::make_index_sequence<D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT>{});
	}

	/** @brief Retains only the export names needed to look up shader identifiers after linking. */
	struct LinkedRayTracingPipeline {
		Microsoft::WRL::ComPtr<ID3D12StateObject> state;
		std::vector<std::wstring> entries;
		std::vector<std::wstring> hit_groups;
	};

	/** @brief Keeps all DXIL libraries, exports and hit group imports stable through CreateStateObject. */
	[[nodiscard]] LinkedRayTracingPipeline LinkRayTracingPipeline(
	    ID3D12Device5* device,
	    fyuu_rhi::pipeline::RayTracingPipelineDescriptor const& descriptor,
	    CompiledProgram const& program
	) {
		struct Library {
			std::wstring source_name;
			D3D12_EXPORT_DESC symbol;
			D3D12_DXIL_LIBRARY_DESC description;
		};

		LinkedRayTracingPipeline linked{};
		auto const entries = descriptor.program.entry_points;
		linked.entries.resize(entries.size());
		linked.hit_groups.resize(descriptor.hit_groups.size());
		std::vector<Library> libraries(entries.size());
		std::vector<D3D12_HIT_GROUP_DESC> hit_groups(descriptor.hit_groups.size());
		std::vector<D3D12_STATE_SUBOBJECT> subobjects;
		subobjects.reserve(entries.size() + hit_groups.size() + 3u);
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto& library = libraries[i];
			linked.entries[i] = std::format(L"fyuu_entry_{}", i);
			library.source_name = boost::locale::conv::utf_to_utf<wchar_t>(entries[i].name);
			library.symbol =
			    {linked.entries[i].c_str(), library.source_name.c_str(), D3D12_EXPORT_FLAG_NONE};
			library.description = {program.Bytecode(i), 1u, &library.symbol};
			subobjects.push_back({D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY, &library.description});
		}

		auto Import = [&linked](auto const& index) {
			return index ? linked.entries[*index].c_str() : nullptr;
		};
		for (std::size_t i = 0; i < hit_groups.size(); ++i) {
			auto const& group = descriptor.hit_groups[i];
			linked.hit_groups[i] = std::format(L"fyuu_hit_{}", i);
			hit_groups[i] = {
			    .HitGroupExport = linked.hit_groups[i].c_str(),
			    .Type = group.intersection ? D3D12_HIT_GROUP_TYPE_PROCEDURAL_PRIMITIVE :
			                                 D3D12_HIT_GROUP_TYPE_TRIANGLES,
			    .AnyHitShaderImport = Import(group.any_hit),
			    .ClosestHitShaderImport = Import(group.closest_hit),
			    .IntersectionShaderImport = Import(group.intersection)
			};
			subobjects.push_back({D3D12_STATE_SUBOBJECT_TYPE_HIT_GROUP, &hit_groups[i]});
		}

		D3D12_GLOBAL_ROOT_SIGNATURE global_root{program.root_signature.Get()};
		D3D12_RAYTRACING_SHADER_CONFIG shader_config{
		    descriptor.max_payload_size,
		    descriptor.max_attribute_size
		};
		D3D12_RAYTRACING_PIPELINE_CONFIG pipeline_config{descriptor.max_recursion_depth};
		subobjects.push_back({D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE, &global_root});
		subobjects.push_back({D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_SHADER_CONFIG, &shader_config});
		subobjects.push_back(
		    {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_PIPELINE_CONFIG, &pipeline_config}
		);
		D3D12_STATE_OBJECT_DESC state_desc{
		    D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE,
		    static_cast<UINT>(subobjects.size()),
		    subobjects.data()
		};

		ThrowIfFailed(device->CreateStateObject(&state_desc, IID_PPV_ARGS(&linked.state)));
		return linked;
	}

	/** @brief Byte offsets in the upload buffer. The ray generation record starts at zero. */
	struct ShaderTableLayout {
		std::size_t miss_offset;
		std::size_t hit_offset;
		std::size_t callable_offset;
		std::size_t size;
	};

	[[nodiscard]] ShaderTableLayout LayoutShaderTable(fyuu_rhi::RayTracingShaderCounts counts) {
		constexpr std::uint64_t stride = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;
		constexpr std::uint64_t alignment = D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT;
		auto RegionSize = [](std::uint32_t count) {
			return (count * stride + alignment - 1u) & ~(alignment - 1u);
		};
		auto const miss = RegionSize(1u);
		auto const hit = miss + RegionSize(counts.miss);
		auto const callable = hit + RegionSize(counts.hit);
		auto const size = callable + RegionSize(counts.callable);
		if (size > std::numeric_limits<std::size_t>::max()) {
			throw std::length_error("D3D12 shader table size exceeds the address space");
		}
		return {
		    static_cast<std::size_t>(miss),
		    static_cast<std::size_t>(hit),
		    static_cast<std::size_t>(callable),
		    static_cast<std::size_t>(size)
		};
	}

	/** @brief Writes the shader identifiers directly into the upload buffer in declaration order. */
	void WriteShaderTable(
	    ID3D12Resource* table,
	    ShaderTableLayout const& layout,
	    LinkedRayTracingPipeline const& linked,
	    std::span<Program::EntryPoint const> entries
	) {
		using fyuu_rhi::pipeline::Stage;
		Microsoft::WRL::ComPtr<ID3D12StateObjectProperties> properties;
		ThrowIfFailed(linked.state.As(&properties));
		D3D12_RANGE const no_reads{};
		void* data = nullptr;
		ThrowIfFailed(table->Map(0, &no_reads, &data));
		fyuu_rhi::ResourceMapping const mapping{
		    table,
		    {static_cast<std::byte*>(data), layout.size},
		    0,
		    true,
		    fyuu_rhi::MapResource<fyuu_rhi::d3d12::Resource>::Unmap
		};

		constexpr std::size_t stride = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;
		auto WriteIdentifier = [&](std::size_t offset, wchar_t const* name) {
			auto const* id = properties->GetShaderIdentifier(name);
			if (!id) {
				throw std::runtime_error("D3D12 did not provide a ray tracing shader identifier");
			}
			std::memcpy(mapping.m_data.data() + offset, id, stride);
		};
		auto miss_offset = layout.miss_offset;
		auto callable_offset = layout.callable_offset;
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto const* name = linked.entries[i].c_str();
			switch (entries[i].stage) {
				case Stage::RayGeneration:
					WriteIdentifier(0, name);
					break;
				case Stage::Miss:
					WriteIdentifier(miss_offset, name);
					miss_offset += stride;
					break;
				case Stage::Callable:
					WriteIdentifier(callable_offset, name);
					callable_offset += stride;
					break;
				default:
					break;
			}
		}
		for (std::size_t i = 0; i < linked.hit_groups.size(); ++i) {
			WriteIdentifier(layout.hit_offset + i * stride, linked.hit_groups[i].c_str());
		}
	}

	/** @brief Retains the upload buffer and the record counts on the DXR state object. */
	void AttachShaderTable(
	    ID3D12Device5* device,
	    LinkedRayTracingPipeline const& linked,
	    std::span<Program::EntryPoint const> entries,
	    fyuu_rhi::RayTracingShaderCounts counts
	) {
		auto const layout = LayoutShaderTable(counts);
		CD3DX12_HEAP_PROPERTIES const heap(D3D12_HEAP_TYPE_UPLOAD);
		auto const buffer = CD3DX12_RESOURCE_DESC::Buffer(layout.size);
		Microsoft::WRL::ComPtr<ID3D12Resource> shader_table;
		ThrowIfFailed(device->CreateCommittedResource(
		    &heap,
		    D3D12_HEAP_FLAG_NONE,
		    &buffer,
		    D3D12_RESOURCE_STATE_GENERIC_READ,
		    nullptr,
		    IID_PPV_ARGS(&shader_table)
		));

		WriteShaderTable(shader_table.Get(), layout, linked, entries);
		ThrowIfFailed(
		    linked.state->SetPrivateDataInterface(__uuidof(ID3D12Resource), shader_table.Get())
		);
		ThrowIfFailed(linked.state->SetPrivateData(
		    s_ray_counts_data_key,
		    sizeof(counts),
		    &counts
		));
	}
} // namespace

namespace fyuu_rhi::d3d12 {
	UINT ConstantParameter(
	    plastic::InlineShared<shader::CompiledModules> const& compiled,
	    LogicalDevice const& device,
	    UINT slot,
	    UINT offset,
	    UINT count
	) {
		return compiled.With([&](auto const& modules) {
			return modules.WithLayouts(SLANG_DXIL, [&](auto* layout, auto* native_layout) {
				UINT tables = 0;
				RootSignatureLayout root;
				RejectPipeline const Reject{device};
				shader::VisitBindings(
				    layout,
				    native_layout,
				    [&](auto const& binding, auto const&) {
					    VisitDescriptorRanges(binding, Reject, [&](auto, auto, auto) {
						    ++tables;
					    });
				    },
				    [&](auto* variable, auto* native) {
					    root.AddConstants(variable, native, Reject);
				    }
				);
				auto const size = root.constants.at(slot).Num32BitValues;
				if (offset > size || count > size - offset) {
					Reject("D3D12 root constant write exceeds the reflected range");
				}
				return tables + slot;
			});
		});
	}

	std::vector<ResourceGroup::Table> OffsetTables(
	    Pipeline const& pipeline,
	    ResourceGroup const& group,
	    std::span<std::size_t const> offsets
	) {
		ResourceGroupBuilder builder{
		    .root_signature = group.root_signature,
		    .modules = pipeline.modules,
		    .bindings = group.bindings,
		    .name = group.name
		};
		std::size_t index = 0;
		for (auto const& table : group.tables) {
			auto const& path = builder.bindings.at(table.first_binding).path;
			for (
			    auto i = table.first_binding;
			    i < builder.bindings.size() && builder.bindings[i].path == path;
			    ++i
			) {
				std::visit(
				    [&]<class T>(T& value) {
					    if constexpr (std::is_same_v<T, ResourceGroupBuilder::Buffer>) {
						    if (index == offsets.size()) {
							    throw std::invalid_argument("Missing D3D12 buffer offset");
						    }
						    auto const width = value.allocation->GetResource()->GetDesc().Width;
						    auto const extra = offsets[index++];
						    if (value.range.offset > width || extra > width - value.range.offset ||
							    value.range.size > width - value.range.offset - extra) {
							    throw std::out_of_range(
							        "D3D12 buffer binding exceeds its allocation"
							    );
						    }
						    value.range.offset += extra;
					    }
				    },
				    builder.bindings[i].value
				);
			}
		}
		if (index != offsets.size()) {
			throw std::invalid_argument("Excess D3D12 buffer offsets");
		}
		auto const context = GetDeviceContext(builder);
		return builder.modules.With([&](auto const& modules) {
			return modules.WithLayouts(SLANG_DXIL, [&](auto* layout, auto* native) {
				return BuildDescriptorTables({context}, builder, layout, native);
			});
		});
	}

	D3D12_DISPATCH_RAYS_DESC RayDispatch(
	    ID3D12StateObject* state,
	    UINT width,
	    UINT height,
	    UINT depth
	) {
		RayTracingShaderCounts counts{};
		UINT bytes = sizeof(counts);
		ThrowIfFailed(state->GetPrivateData(s_ray_counts_data_key, &bytes, &counts));
		Microsoft::WRL::ComPtr<ID3D12Resource> table;
		bytes = sizeof(ID3D12Resource*);
		ThrowIfFailed(
		    state->GetPrivateData(__uuidof(ID3D12Resource), &bytes, table.GetAddressOf())
		);
		auto const layout = LayoutShaderTable(counts);
		auto const base = table->GetGPUVirtualAddress();
		constexpr UINT64 stride = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;
		auto const Region = [base](std::size_t offset, UINT count) {
			return count ?
			    D3D12_GPU_VIRTUAL_ADDRESS_RANGE_AND_STRIDE{base + offset, count * stride, stride} :
			    D3D12_GPU_VIRTUAL_ADDRESS_RANGE_AND_STRIDE{};
		};
		return {{base, stride}, Region(layout.miss_offset, counts.miss), Region(layout.hit_offset, counts.hit),
		        Region(layout.callable_offset, counts.callable), width, height, depth};
	}
} // namespace fyuu_rhi::d3d12

namespace fyuu_rhi {
	[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> GetGlobalVariables<
	    d3d12::Pipeline>::operator()() const {
		return pipeline.modules.With([](auto const& modules) {
			return modules.ReflectGlobalVariables(SLANG_DXIL);
		});
	}

	[[nodiscard]] d3d12::ResourceGroupBuilder CreateResourceGroupBuilder<
	    d3d12::Pipeline>::operator()(std::string_view name) const {
		auto* state = std::visit(
		    []<class State>(State const& native) -> ID3D12Object* {
			    if constexpr (std::is_same_v<State, d3d12::Pipeline::GraphicsState>) {
				    return native.pipeline.Get();
			    } else {
				    return native.Get();
			    }
		    },
		    pipeline.state
		);
		if (!state) {
			throw std::logic_error("Cannot create a resource group on an empty D3D12 pipeline");
		}

		d3d12::ResourceGroupBuilder builder{.modules = pipeline.modules};
		UINT bytes = sizeof(ID3D12RootSignature*);
		d3d12::ThrowIfFailed(state->GetPrivateData(
		    __uuidof(ID3D12RootSignature),
		    &bytes,
		    builder.root_signature.GetAddressOf()
		));
		if (name.empty()) {
			RejectPipeline{
			    GetDeviceContext(builder)
			}("D3D12 resource group name cannot be empty");
		}

		builder.name = name;
		return builder;
	}

	void BindBuffer<d3d12::ResourceGroupBuilder, d3d12::Resource>::operator()(
	    std::string_view path,
	    d3d12::Resource const& buffer,
	    std::size_t offset,
	    std::size_t size,
	    std::uint32_t array_element
	) const {
		auto const context = GetDeviceContext(builder);
		RejectPipeline const Reject{context};
		if (!buffer.allocation || buffer.logical_device != context) {
			Reject("The D3D12 buffer must belong to the resource group's device");
		}
		auto* resource = buffer.allocation->GetResource();
		auto const desc = resource->GetDesc();
		if (desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
		    HasAccelerationData(resource, d3d12::s_acceleration_scratch_key)) {
			Reject("A D3D12 buffer binding requires an ordinary buffer");
		}
		if (offset >= desc.Width || !size) {
			Reject("A D3D12 buffer binding requires a nonempty range within the buffer");
		}
		auto const remaining = static_cast<std::size_t>(desc.Width) - offset;
		if (size == pipeline::PipelineWholeBuffer) {
			size = remaining;
		} else if (size > remaining) {
			Reject("The D3D12 binding range exceeds the buffer size");
		}
		SetBinding(
		    builder,
		    path,
		    array_element,
		    d3d12::ResourceGroupBuilder::Buffer{buffer.allocation, {offset, size}}
		);
	}

	void BindView<d3d12::ResourceGroupBuilder, d3d12::View>::operator()(
	    std::string_view path,
	    d3d12::View const& view,
	    std::uint32_t array_element
	) const {
		ValidateBindingView(GetDeviceContext(builder), view, false);
		SetBinding(builder, path, array_element, view);
	}

	void BindSampler<d3d12::ResourceGroupBuilder, d3d12::Sampler>::operator()(
	    std::string_view path,
	    d3d12::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		ValidateBindingSampler(GetDeviceContext(builder), sampler);
		SetBinding(builder, path, array_element, sampler);
	}

	void BindCombined<d3d12::ResourceGroupBuilder, d3d12::View, d3d12::Sampler>::operator()(
	    std::string_view path,
	    d3d12::View const& view,
	    d3d12::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		auto const context = GetDeviceContext(builder);
		ValidateBindingView(context, view, true);
		ValidateBindingSampler(context, sampler);
		SetBinding(
		    builder,
		    path,
		    array_element,
		    d3d12::ResourceGroupBuilder::Combined{view, sampler}
		);
	}

	void BindAccelerationStructure<d3d12::ResourceGroupBuilder, d3d12::Resource>::operator()(
	    std::string_view path,
	    d3d12::Resource const& structure,
	    std::uint32_t array_element
	) const {
		auto const context = GetDeviceContext(builder);
		if (!structure.allocation || structure.logical_device != context ||
		    !HasAccelerationData(
		        structure.allocation->GetResource(),
		        d3d12::s_acceleration_input_key
		    )) {
			RejectPipeline{
			    context
			}("A D3D12 acceleration structure binding requires a TLAS on the group's device");
		}
		SetBinding(builder, path, array_element, structure.allocation);
	}

	[[nodiscard]] d3d12::ResourceGroup BuildResourceGroup<
	    d3d12::ResourceGroupBuilder>::operator()() const {
		auto const context = GetDeviceContext(builder);
		std::ranges::sort(builder.bindings, [](auto const& a, auto const& b) {
			return a.path == b.path ? a.array_element < b.array_element : a.path < b.path;
		});
		auto tables = builder.modules.With([&](auto const& modules) {
			return modules.WithLayouts(SLANG_DXIL, [&](auto* layout, auto* native) {
				return BuildDescriptorTables({context}, builder, layout, native);
			});
		});
		return {
		    .root_signature = std::move(builder.root_signature),
		    .bindings = std::move(builder.bindings),
		    .tables = std::move(tables),
		    .name = std::move(builder.name)
		};
	}

	[[nodiscard]] std::string_view GetResourceGroupName<
	    d3d12::ResourceGroup>::operator()() const noexcept {
		return group.name;
	}

	[[nodiscard]] d3d12::Pipeline CreateComputePipeline<d3d12::LogicalDevice>::operator()(
	    pipeline::ComputePipelineDescriptor const& descriptor
	) const {
		if (!logical_device) {
			throw std::logic_error("Cannot create a compute pipeline on an empty D3D12 device");
		}
		RejectPipeline const Reject{logical_device};
		ValidateComputePipeline(descriptor, Reject);

		auto* device = logical_device->GetDevice();
		auto const capabilities = d3d12::QueryPipelineCapabilities(device);
		auto program =
		    CompileDXIL(logical_device, capabilities.shader_model, descriptor.program);
		D3D12_COMPUTE_PIPELINE_STATE_DESC native{
		    .pRootSignature = program.root_signature.Get(),
		    .CS = program.Bytecode(0)
		};
		auto const cache =
		    PipelineCache(logical_device, capabilities, program, descriptor.program);
		auto state = CreateCachedPSO(cache, native);
		program.AttachInterfaces(state.Get(), logical_device.Get());
		program.pipeline.state = std::move(state);
		return std::move(program.pipeline);
	}

	[[nodiscard]] d3d12::Pipeline CreateGraphicsPipeline<d3d12::LogicalDevice>::operator()(
	    pipeline::GraphicsPipelineDescriptor const& descriptor
	) const {
		if (!logical_device) {
			throw std::logic_error(
			    "Cannot create a graphics pipeline on an empty D3D12 device"
			);
		}
		RejectPipeline const Reject{logical_device};
		auto const stages = ValidateGraphicsPipeline(descriptor, Reject);
		auto const topology = MapTopology(descriptor.primitive.topology);
		auto native = BuildGraphicsState(descriptor, topology, stages.hull.has_value(), Reject);

		auto* device = logical_device->GetDevice();
		auto const caps = d3d12::QueryPipelineCapabilities(device);
		if (stages.mesh && !caps.mesh_shader) {
			constexpr auto message = "D3D12 mesh shaders are unsupported by this device";
			logical_device->WriteLog(log::Level::Error, message);
			throw std::runtime_error(message);
		}

		auto const& source = descriptor.program;
		auto program = CompileDXIL(logical_device, caps.shader_model, source);
		auto Shader = [&program](auto const& index) {
			return index ? program.Bytecode(*index) : D3D12_SHADER_BYTECODE{};
		};
		native.pRootSignature = program.root_signature.Get();
		native.PS = Shader(stages.fragment);

		auto& graphics = program.pipeline.state.emplace<d3d12::Pipeline::GraphicsState>();
		if (stages.mesh) {
			CD3DX12_PIPELINE_STATE_STREAM2 stream(native);
			stream.AS = Shader(stages.task);
			stream.MS = program.Bytecode(*stages.mesh);
			auto const cache = PipelineCache(logical_device, caps, program, source, &native);
			graphics.pipeline = CreateCachedPSO(cache, stream);
			graphics.primitive_topology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
		} else {
			native.VS = program.Bytecode(*stages.vertex);
			native.HS = Shader(stages.hull);
			native.DS = Shader(stages.domain);
			native.GS = Shader(stages.geometry);
			auto const elements =
			    BuildInputLayout(descriptor.vertex, program.vertex_inputs, Reject);
			native.InputLayout = {elements.data(), static_cast<UINT>(elements.size())};
			graphics.primitive_topology =
			    stages.hull ? PatchTopology(native.HS) : topology.input;
			auto const cache = PipelineCache(logical_device, caps, program, source, &native);
			graphics.pipeline = CreateCachedPSO(cache, native);
		}
		program.AttachInterfaces(graphics.pipeline.Get(), logical_device.Get());
		return std::move(program.pipeline);
	}

	[[nodiscard]] d3d12::Pipeline CreateRayTracingPipeline<d3d12::LogicalDevice>::operator()(
	    pipeline::RayTracingPipelineDescriptor const& descriptor
	) const {
		if (!logical_device) {
			throw std::logic_error(
			    "Cannot create a ray tracing pipeline on an empty D3D12 device"
			);
		}
		RejectPipeline const Reject{logical_device};
		auto const counts = ValidateRayTracingPipeline(descriptor, Reject);
		if (descriptor.max_recursion_depth == 0u ||
		    descriptor.max_recursion_depth >
		        D3D12_RAYTRACING_MAX_DECLARABLE_TRACE_RECURSION_DEPTH ||
		    descriptor.max_attribute_size > D3D12_RAYTRACING_MAX_ATTRIBUTE_SIZE_IN_BYTES) {
			throw std::out_of_range(
			    "Ray tracing recursion depth or attribute size exceeds D3D12 limits"
			);
		}

		auto const capabilities = d3d12::QueryPipelineCapabilities(logical_device->GetDevice());
		auto ray_device = capabilities.RayTracingDevice(logical_device);
		auto program =
		    CompileDXIL(logical_device, capabilities.shader_model, descriptor.program);
		auto linked = LinkRayTracingPipeline(ray_device.Get(), descriptor, program);
		AttachShaderTable(ray_device.Get(), linked, descriptor.program.entry_points, counts);
		program.AttachInterfaces(linked.state.Get(), logical_device.Get());
		program.pipeline.state = std::move(linked.state);
		return std::move(program.pipeline);
	}
} // namespace fyuu_rhi
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
