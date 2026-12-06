module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <deque>
#include <vector>
#include <algorithm>
#include <iterator>
#include <string>
#include <limits>

#include <cstdint>
#include <array>
#include <unordered_map>

#include <mutex>

#include <variant>
#include <string_view>
#include <filesystem>

#include <ranges>
#include <span>
#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <D3D12MemAlloc.h>
#include <d3d12.h>
#include <directx/d3dx12.h>
#include <dxgiformat.h>
#include <wrl.h>
#include <wil/resource.h>
#endif // defined(_WIN32)
#include <slang.h>
#include <boost/hash2/xxhash.hpp>
#include <boost/locale/encoding_utf.hpp>

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_logical_device;
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :cache;
import :log;
import :command_scheduler_factory;
import :d3d12_data;
import :d3d12_utility;
import :logical_device_dispatch;
import :memory_pressure;
import :pipeline;
import :pipeline_factory;
import :resource_factory;
import :sampler;
import :sampler_factory;
import :slang;
import :lru;

namespace {

	using namespace fyuu_rhi;
	using namespace fyuu_rhi::pipeline;

	/** @brief Emits Debug-only heap accounting without retaining allocator or resource references. */
	void TraceAllocation(
	    Microsoft::WRL::ComPtr<D3D12MA::Allocator> const& allocator,
	    fyuu_rhi::log::Logger* log
	) noexcept {
#if !defined(NDEBUG)
		static fyuu_rhi::details::MemoryDiagnosticLimiter limiter;
		if (!limiter.TryAcquire()) {
			return;
		}
		if (!log) {
			return;
		}
		try {
			D3D12MA::TotalStatistics statistics{};
			allocator->CalculateStatistics(&statistics);
			auto const& total = statistics.Total.Stats;
			log->Debug(
			    std::format(
			        "D3D12MA: allocations={} allocation_bytes={} blocks={} block_bytes={} "
					"default_bytes={} upload_bytes={} readback_bytes={}",
			        total.AllocationCount,
			        total.AllocationBytes,
			        total.BlockCount,
			        total.BlockBytes,
			        statistics.HeapType[0].Stats.BlockBytes,
			        statistics.HeapType[1].Stats.BlockBytes,
			        statistics.HeapType[2].Stats.BlockBytes
			    )
			);
		} catch (...) {
			/// @brief Diagnostic failures must not change successful resource creation.
		}
#else
		(void)allocator;
#endif // !defined(NDEBUG)
	}

	D3D12MA::ALLOCATION_FLAGS AllocationFlags(ResourceFlags const& flags) {
		using Bits = ResourceFlagBits;
		if (flags.HasMultipleInRange(Bits::UndedicatedAllocation, Bits::DedicatedAllocation)) {
			throw std::invalid_argument(
			    "A D3D12 resource cannot request both undedicated and dedicated allocation"
			);
		}
		if (flags.HasMultipleInRange(Bits::MinOffsetAllocation, Bits::FirstFitAllocation)) {
			throw std::invalid_argument(
			    "A D3D12 resource cannot request multiple allocation strategies"
			);
		}

		auto result = D3D12MA::ALLOCATION_FLAG_NONE;
		if (flags.Contains(Bits::UndedicatedAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_NEVER_ALLOCATE;
		} else if (flags.Contains(Bits::DedicatedAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_COMMITTED;
		}
		if (flags.Contains(Bits::AllocationWithinBudget)) {
			result |= D3D12MA::ALLOCATION_FLAG_WITHIN_BUDGET;
		}
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			result |= D3D12MA::ALLOCATION_FLAG_UPPER_ADDRESS;
		}
		if (flags.Contains(Bits::AllocationAliasAllowed)) {
			result |= D3D12MA::ALLOCATION_FLAG_CAN_ALIAS;
		}
		if (flags.Contains(Bits::MinOffsetAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_STRATEGY_MIN_OFFSET;
		} else if (flags.Contains(Bits::BestFitAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_STRATEGY_BEST_FIT;
		} else if (flags.Contains(Bits::FirstFitAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_STRATEGY_FIRST_FIT;
		}
		return result;
	}

	D3D12_HEAP_TYPE HeapType(ResourceFlags const& flags) {
		using Bits = ResourceFlagBits;
		if (flags.HasMultipleInRange(Bits::DeviceLocal, Bits::DeviceReadback)) {
			throw std::invalid_argument("A D3D12 resource cannot use multiple heap types");
		}
		if (flags.Contains(Bits::HostVisible)) {
			return D3D12_HEAP_TYPE_UPLOAD;
		}
		if (flags.Contains(Bits::DeviceReadback)) {
			return D3D12_HEAP_TYPE_READBACK;
		}
		return D3D12_HEAP_TYPE_DEFAULT;
	}

	D3D12_RESOURCE_STATES InitialState(ResourceFlags const& flags) {
		using Bits = ResourceFlagBits;
		if (flags.Contains(Bits::AccelerationStructure)) {
			return D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
		}
		if (flags.Contains(Bits::HostVisible)) {
			return D3D12_RESOURCE_STATE_GENERIC_READ;
		}
		if (flags.Contains(Bits::DeviceReadback)) {
			return D3D12_RESOURCE_STATE_COPY_DEST;
		}
		return D3D12_RESOURCE_STATE_COMMON;
	}

	D3D12_RESOURCE_FLAGS NativeResourceFlags(ResourceFlags const& flags) noexcept {
		using Bits = ResourceFlagBits;
		auto result = D3D12_RESOURCE_FLAG_NONE;
		bool is_unordered_access = flags.Contains(Bits::StorageBinding) ||
		    flags.Contains(Bits::StorageAttachment) ||
		    flags.Contains(Bits::AccelerationStructure) ||
		    flags.Contains(Bits::AccelerationStructureScratch);
		if (is_unordered_access) {
			result |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
		}
		if (flags.Contains(Bits::RenderAttachment) || flags.Contains(Bits::TransientAttachment)) {
			bool is_depth_stencil = flags.Contains(Bits::D16Unorm) ||
			    flags.Contains(Bits::D24UnormS8Uint) || flags.Contains(Bits::D32Float) ||
			    flags.Contains(Bits::D32FloatS8X24Uint);
			result |= is_depth_stencil ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL :
			                             D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		}
		return result;
	}

	D3D12_TEXTURE_LAYOUT TextureLayout(ResourceFlags const& flags) {
		using Bits = ResourceFlagBits;
		if (flags.Contains(Bits::HostVisible) || flags.Contains(Bits::DeviceReadback)) {
			return D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		}
		return D3D12_TEXTURE_LAYOUT_UNKNOWN;
	}

	UINT SampleQuality(
	    Microsoft::WRL::ComPtr<ID3D12Device> const& device,
	    DXGI_FORMAT format,
	    UINT sample_count
	) {
		D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS query{
		    .Format = format,
		    .SampleCount = sample_count,
		    .Flags = D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE,
		    .NumQualityLevels = 0u
		};
		auto result = device->CheckFeatureSupport(
		    D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,
		    &query,
		    sizeof(query)
		);
		if (FAILED(result) || query.NumQualityLevels == 0u) {
			throw std::invalid_argument(
			    std::format(
			        "D3D12 sample count {} is unsupported for DXGI format {}",
			        sample_count,
			        static_cast<UINT>(format)
			    )
			);
		}
		return 0u;
	}

	// ---------------------------------------------------------------------------
	// Pipeline helpers
	// ---------------------------------------------------------------------------

	DXGI_FORMAT MapFormat(ResourceFlagBits format) {
		return fyuu_rhi::d3d12::ResourceFormat(ResourceFlags{format}, true);
	}

	UINT MapSampleCount(ResourceFlagBits sample_count) {
		return fyuu_rhi::d3d12::SampleCount(ResourceFlags{sample_count});
	}

	D3D12_DESCRIPTOR_RANGE_TYPE DescriptorRangeType(SlangPipelineBinding const& binding) {
		if (binding.flags.Contains(ResourceFlagBits::SamplerBinding)) {
			if (binding.flags.Count() != 1) {
				throw std::invalid_argument(
				    "D3D12 does not support a combined texture/sampler pipeline binding"
				);
			}
			return D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
		}
		if (binding.flags.Contains(ResourceFlagBits::UniformBuffer)) {
			return D3D12_DESCRIPTOR_RANGE_TYPE_CBV;
		}
		if (binding.flags.Contains(ResourceFlagBits::StorageBinding)) {
			return D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
		}
		if (binding.flags.Contains(ResourceFlagBits::TextureBinding) ||
		    binding.flags.Contains(ResourceFlagBits::AccelerationStructure)) {
			return D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		}
		throw std::invalid_argument(
		    std::format("Unsupported D3D12 pipeline binding '{}'", binding.name)
		);
	}

	std::string RootSignatureCacheKey(SlangPipelineInterface const& pipeline_interface) {
		boost::hash2::xxhash_64 hash;
		/** @brief Schema 7 distinguishes read-only buffer SRVs from writable buffer UAVs. */
		constexpr std::uint32_t schema = 7;
		hash.update(&schema, sizeof(schema));
		for (auto const& entry : pipeline_interface.bindings) {
			auto name_size = entry.name.size();
			hash.update(&name_size, sizeof(name_size));
			hash.update(entry.name.data(), entry.name.size());
			auto const& flags = entry.flags.Words();
			hash.update(flags.data(), sizeof(flags));
			hash.update(&entry.slot, sizeof(entry.slot));
			hash.update(&entry.space, sizeof(entry.space));
			hash.update(&entry.resource_slot, sizeof(entry.resource_slot));
			hash.update(&entry.resource_space, sizeof(entry.resource_space));
			hash.update(&entry.sampler_slot, sizeof(entry.sampler_slot));
			hash.update(&entry.sampler_space, sizeof(entry.sampler_space));
			hash.update(&entry.count, sizeof(entry.count));
			hash.update(&entry.visibility, sizeof(entry.visibility));
		}
		for (auto const& range : pipeline_interface.push_constants) {
			hash.update(&range.offset, sizeof(range.offset));
			hash.update(&range.size, sizeof(range.size));
			hash.update(&range.abi_slot, sizeof(range.abi_slot));
			hash.update(&range.abi_space, sizeof(range.abi_space));
			hash.update(&range.register_slot, sizeof(range.register_slot));
			hash.update(&range.register_space, sizeof(range.register_space));
			hash.update(&range.visibility, sizeof(range.visibility));
		}
		return std::format("d3d12-root-signature-{:016x}.bin", hash.result());
	}

	Microsoft::WRL::ComPtr<ID3D12RootSignature> CreateRootSignature(
	    Microsoft::WRL::ComPtr<ID3D12Device> const& logical_device,
	    cache::Cache& cache,
	    fyuu_rhi::log::Logger* log,
	    SlangPipelineInterface const& pipeline_interface
	) {
		auto cache_path = cache.GetCacheFilePath(
		    RootSignatureCacheKey(pipeline_interface),
		    "d3d12",
		    "root-signatures"
		);
		auto serialized = cache::ReadFile(cache_path);

		if (serialized.empty()) {
			std::vector<D3D12_DESCRIPTOR_RANGE1> ranges;
			std::vector<D3D12_ROOT_PARAMETER1> parameters;
			ranges.reserve(pipeline_interface.bindings.size() * 2u);
			parameters.reserve(
			    pipeline_interface.bindings.size() * 2u + pipeline_interface.push_constants.size()
			);

			for (auto const& entry : pipeline_interface.bindings) {
				// Slang preserves an explicit register(tN) for the texture half of a
				// Sampler2D, but DXIL assigns the implicit sampler halves densely from
				// s0 in each register space. Slang's generic layout reflection reports
				// the logical binding for both categories, so it cannot be used for the
				// native sampler register here.
				bool combined = entry.flags.Contains(ResourceFlagBits::TextureBinding) &&
				    entry.flags.Contains(ResourceFlagBits::SamplerBinding);
				auto AddRangeAndParameter = [&ranges, &parameters, &entry](
				                                D3D12_DESCRIPTOR_RANGE_TYPE type,
				                                std::uint32_t slot,
				                                std::uint32_t space
				                            ) {
					ranges.push_back(
					    {.RangeType = type,
						 .NumDescriptors = entry.count,
						 .BaseShaderRegister = slot,
						 .RegisterSpace = space,
						 .Flags = D3D12_DESCRIPTOR_RANGE_FLAG_NONE,
						 .OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND}
					);
					parameters.push_back(
					    {.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE,
						 .DescriptorTable =
						     {.NumDescriptorRanges = 1, .pDescriptorRanges = &ranges.back()},
						 .ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL}
					);
				};
				if (combined) {
					// A combined binding is two native bindings here: the texture's SRV and the
					// sampler the target compiler paired with it. Both registers come from the
					// reflection, which resolves the sampler's from the target's own layout. The
					// logical identity would put the sampler range in a space the shader never
					// reads - DXIL places the implicit sampler densely from s0 in register space 0,
					// whatever space its texture was declared in - and CreateGraphicsPipelineState
					// rejects that pipeline with E_INVALIDARG.
					AddRangeAndParameter(
					    D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
					    entry.resource_slot,
					    entry.resource_space
					);
					AddRangeAndParameter(
					    D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER,
					    entry.sampler_slot,
					    entry.sampler_space
					);
				} else {
					auto type = DescriptorRangeType(entry);
					bool sampler = type == D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
					AddRangeAndParameter(
					    type,
					    sampler ? entry.sampler_slot : entry.resource_slot,
					    sampler ? entry.sampler_space : entry.resource_space
					);
				}
			}
			for (auto const& range : pipeline_interface.push_constants) {
				if (range.offset != 0 || range.size == 0 ||
				    range.size % sizeof(std::uint32_t) != 0) {
					throw std::invalid_argument(
					    "D3D12 push constants must be a non-empty, four-byte-aligned range "
					    "starting at offset zero"
					);
				}
				parameters.push_back(
				    {.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS,
					 // The register the shader reads the block from, which is
					 // Slang's per-target choice, not the ABI slot/space. An
					 // unannotated block lands on the next CBV register free of the
					 // descriptor tables, so it can never overlap one; declaring the
					 // placeholder register here instead is what made a user CBV at
					 // (b0, space0) collide with the emulated range.
					 .Constants =
					     {.ShaderRegister = range.register_slot,
					      .RegisterSpace = range.register_space,
					      .Num32BitValues = static_cast<UINT>(range.size / sizeof(std::uint32_t))},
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
				auto message = errors ? std::string_view(
				                            static_cast<char const*>(errors->GetBufferPointer()),
				                            errors->GetBufferSize()
				                        ) :
				                        std::string_view{};
				throw std::runtime_error(
				    std::format("D3D12 root signature serialization failed: {}", message)
				);
			}
			auto begin = static_cast<std::byte const*>(blob->GetBufferPointer());
			serialized.assign(begin, begin + blob->GetBufferSize());
			if (!cache::WriteFileAtomically(cache_path, serialized)) {
				if (log) {
					log->Warning("Failed to write D3D12 root-signature cache");
				}
			}
		}

		Microsoft::WRL::ComPtr<ID3D12RootSignature> result;
		d3d12::ThrowIfFailed(logical_device->CreateRootSignature(
		    0,
		    serialized.data(),
		    serialized.size(),
		    IID_PPV_ARGS(&result)
		));
		return result;
	}

	std::vector<d3d12::Pipeline::ConstantRange> MakeConstantRanges(
	    SlangPipelineInterface const& pipeline_interface
	) {
		std::uint32_t root_parameter = 0u;
		std::ranges::for_each(pipeline_interface.bindings, [&root_parameter](auto const& binding) {
			bool combined = binding.flags.Contains(ResourceFlagBits::TextureBinding) &&
			    binding.flags.Contains(ResourceFlagBits::SamplerBinding);
			root_parameter += combined ? 2u : 1u;
		});

		std::vector<d3d12::Pipeline::ConstantRange> result;
		result.reserve(pipeline_interface.push_constants.size());
		std::ranges::transform(
		    pipeline_interface.push_constants,
		    std::back_inserter(result),
		    [&root_parameter](auto const& range) {
			    return d3d12::Pipeline::ConstantRange{
			        .abi_slot = range.abi_slot,
			        .abi_space = range.abi_space,
			        .root_parameter = root_parameter++,
			        .size = range.size
			    };
		    }
		);
		return result;
	}

	D3D12_PRIMITIVE_TOPOLOGY_TYPE MapTopologyType(PrimitiveTopology topology) {
		switch (topology) {
			case PrimitiveTopology::PointList:
				return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
			case PrimitiveTopology::LineList:
			case PrimitiveTopology::LineStrip:
				return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
			case PrimitiveTopology::TriangleList:
			case PrimitiveTopology::TriangleStrip:
				return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
			default:
				throw std::invalid_argument("Unsupported D3D12 primitive topology");
		}
	}

	D3D_PRIMITIVE_TOPOLOGY MapTopology(PrimitiveTopology topology) {
		switch (topology) {
			case PrimitiveTopology::PointList:
				return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
			case PrimitiveTopology::LineList:
				return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
			case PrimitiveTopology::LineStrip:
				return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
			case PrimitiveTopology::TriangleList:
				return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
			case PrimitiveTopology::TriangleStrip:
				return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
			default:
				return D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
		}
	}

	D3D12_COMPARISON_FUNC MapPipelineCompare(CompareOperation operation) {
		switch (operation) {
			case CompareOperation::Never:
				return D3D12_COMPARISON_FUNC_NEVER;
			case CompareOperation::Less:
				return D3D12_COMPARISON_FUNC_LESS;
			case CompareOperation::Equal:
				return D3D12_COMPARISON_FUNC_EQUAL;
			case CompareOperation::LessEqual:
				return D3D12_COMPARISON_FUNC_LESS_EQUAL;
			case CompareOperation::Greater:
				return D3D12_COMPARISON_FUNC_GREATER;
			case CompareOperation::NotEqual:
				return D3D12_COMPARISON_FUNC_NOT_EQUAL;
			case CompareOperation::GreaterEqual:
				return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
			case CompareOperation::Always:
				return D3D12_COMPARISON_FUNC_ALWAYS;
			default:
				return D3D12_COMPARISON_FUNC_ALWAYS;
		}
	}

	D3D12_STENCIL_OP MapStencilOperation(StencilOperation operation) {
		switch (operation) {
			case StencilOperation::Keep:
				return D3D12_STENCIL_OP_KEEP;
			case StencilOperation::Zero:
				return D3D12_STENCIL_OP_ZERO;
			case StencilOperation::Replace:
				return D3D12_STENCIL_OP_REPLACE;
			case StencilOperation::Invert:
				return D3D12_STENCIL_OP_INVERT;
			case StencilOperation::IncrementClamp:
				return D3D12_STENCIL_OP_INCR_SAT;
			case StencilOperation::DecrementClamp:
				return D3D12_STENCIL_OP_DECR_SAT;
			case StencilOperation::IncrementWrap:
				return D3D12_STENCIL_OP_INCR;
			case StencilOperation::DecrementWrap:
				return D3D12_STENCIL_OP_DECR;
			default:
				return D3D12_STENCIL_OP_KEEP;
		}
	}

	D3D12_DEPTH_STENCILOP_DESC MapStencilFace(StencilFaceState const& source) {
		return {
		    .StencilFailOp = MapStencilOperation(source.fail_operation),
		    .StencilDepthFailOp = MapStencilOperation(source.depth_fail_operation),
		    .StencilPassOp = MapStencilOperation(source.pass_operation),
		    .StencilFunc = MapPipelineCompare(source.compare)
		};
	}

	D3D12_BLEND MapBlendFactor(BlendFactor factor) {
		switch (factor) {
			case BlendFactor::Zero:
				return D3D12_BLEND_ZERO;
			case BlendFactor::One:
				return D3D12_BLEND_ONE;
			case BlendFactor::SourceColor:
				return D3D12_BLEND_SRC_COLOR;
			case BlendFactor::OneMinusSourceColor:
				return D3D12_BLEND_INV_SRC_COLOR;
			case BlendFactor::SourceAlpha:
				return D3D12_BLEND_SRC_ALPHA;
			case BlendFactor::OneMinusSourceAlpha:
				return D3D12_BLEND_INV_SRC_ALPHA;
			case BlendFactor::DestinationColor:
				return D3D12_BLEND_DEST_COLOR;
			case BlendFactor::OneMinusDestinationColor:
				return D3D12_BLEND_INV_DEST_COLOR;
			case BlendFactor::DestinationAlpha:
				return D3D12_BLEND_DEST_ALPHA;
			case BlendFactor::OneMinusDestinationAlpha:
				return D3D12_BLEND_INV_DEST_ALPHA;
			case BlendFactor::SourceAlphaSaturated:
				return D3D12_BLEND_SRC_ALPHA_SAT;
			case BlendFactor::Constant:
				return D3D12_BLEND_BLEND_FACTOR;
			case BlendFactor::OneMinusConstant:
				return D3D12_BLEND_INV_BLEND_FACTOR;
			default:
				return D3D12_BLEND_ONE;
		}
	}

	D3D12_BLEND_OP MapBlendOperation(BlendOperation operation) {
		switch (operation) {
			case BlendOperation::Add:
				return D3D12_BLEND_OP_ADD;
			case BlendOperation::Subtract:
				return D3D12_BLEND_OP_SUBTRACT;
			case BlendOperation::ReverseSubtract:
				return D3D12_BLEND_OP_REV_SUBTRACT;
			case BlendOperation::Min:
				return D3D12_BLEND_OP_MIN;
			case BlendOperation::Max:
				return D3D12_BLEND_OP_MAX;
			default:
				return D3D12_BLEND_OP_ADD;
		}
	}

	/** @brief Selects a stable profile name without initializing the compiler on a disk-cache hit. */
	char const* DXILProfile(Microsoft::WRL::ComPtr<ID3D12Device> const& logical_device) {
		char const* profile = "sm_5_1";
		D3D12_FEATURE_DATA_SHADER_MODEL sm_feature = {
		    .HighestShaderModel = D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_7
		};
		HRESULT hr = logical_device->CheckFeatureSupport(
		    D3D12_FEATURE_SHADER_MODEL,
		    &sm_feature,
		    sizeof(D3D12_FEATURE_DATA_SHADER_MODEL)
		);
		if (SUCCEEDED(hr)) {
			switch (sm_feature.HighestShaderModel) {
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_7:
					profile = "sm_6_7";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_6:
					profile = "sm_6_6";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_5:
					profile = "sm_6_5";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_4:
					profile = "sm_6_4";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_3:
					profile = "sm_6_3";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_2:
					profile = "sm_6_2";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_1:
					profile = "sm_6_1";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_6_0:
					profile = "sm_6_0";
					break;
				case D3D_SHADER_MODEL::D3D_SHADER_MODEL_5_1:
					profile = "sm_5_1";
					break;
				default:
					break;
			}
		}
		return profile;
	}

	std::array<std::uint16_t, 4u> QueryDXDriverVersion(DXGI_ADAPTER_DESC1 const& desc) {
		using DXDriverVersion = std::array<std::uint16_t, 4u>;

		struct LUIDHasher {
			std::size_t operator()(LUID const& key) const noexcept {
				return static_cast<std::size_t>(key.LowPart) ^
				    (static_cast<std::size_t>(static_cast<std::uint32_t>(key.HighPart))
				     << (sizeof(std::size_t) * 4));
			}
		};
		struct LUIDEqual {
			bool operator()(LUID const& a, LUID const& b) const noexcept {
				return a.LowPart == b.LowPart && a.HighPart == b.HighPart;
			}
		};
		static fyuu_rhi::LRUCache<LUID, DXDriverVersion, 8u, LUIDHasher, LUIDEqual> cache;
		static std::mutex mutex;

		if (std::unique_lock<std::mutex> lock(mutex); cache.Contains(desc.AdapterLuid)) {
			return cache.Get(desc.AdapterLuid);
		}

		// Fetch the driver version from the registry, keyed by adapter LUID.
		wil::unique_hkey dx_key_handle;
		DWORD num_of_adapters = 0;
		LSTATUS return_code = ::RegOpenKeyEx(
		    HKEY_LOCAL_MACHINE,
		    TEXT("SOFTWARE\\Microsoft\\DirectX"),
		    0,
		    KEY_READ,
		    &dx_key_handle
		);
		if (return_code != ERROR_SUCCESS) {
			return {};
		}

		DWORD sub_key_max_length = 0;
		return_code = ::RegQueryInfoKey(
		    dx_key_handle.get(),
		    nullptr,
		    nullptr,
		    nullptr,
		    &num_of_adapters,
		    &sub_key_max_length,
		    nullptr,
		    nullptr,
		    nullptr,
		    nullptr,
		    nullptr,
		    nullptr
		);
		if (return_code != ERROR_SUCCESS) {
			return {};
		}
		sub_key_max_length += 1; // include the null character

		std::uint64_t driver_version_raw = 0;
		bool is_subkey_found = false;
		std::vector<TCHAR> sub_key_name(sub_key_max_length);

		for (DWORD index = 0; index < num_of_adapters; ++index) {
			DWORD sub_key_length = sub_key_max_length;
			return_code = ::RegEnumKeyEx(
			    dx_key_handle.get(),
			    index,
			    sub_key_name.data(),
			    &sub_key_length,
			    nullptr,
			    nullptr,
			    nullptr,
			    nullptr
			);
			if (return_code != ERROR_SUCCESS) {
				continue;
			}
			LUID adapter_luid = {};
			DWORD qword_size = sizeof(std::uint64_t);
			return_code = ::RegGetValue(
			    dx_key_handle.get(),
			    sub_key_name.data(),
			    TEXT("AdapterLuid"),
			    RRF_RT_QWORD,
			    nullptr,
			    &adapter_luid,
			    &qword_size
			);
			if (return_code == ERROR_SUCCESS &&
			    adapter_luid.HighPart == desc.AdapterLuid.HighPart &&
			    adapter_luid.LowPart == desc.AdapterLuid.LowPart) {
				return_code = ::RegGetValue(
				    dx_key_handle.get(),
				    sub_key_name.data(),
				    TEXT("DriverVersion"),
				    RRF_RT_QWORD,
				    nullptr,
				    &driver_version_raw,
				    &qword_size
				);
				if (return_code == ERROR_SUCCESS) {
					is_subkey_found = true;
					break;
				}
			}
		}
		if (!is_subkey_found) {
			return {};
		}

		DXDriverVersion dx_driver_version{
		    static_cast<std::uint16_t>(driver_version_raw >> 48u),
		    static_cast<std::uint16_t>(driver_version_raw >> 32u),
		    static_cast<std::uint16_t>(driver_version_raw >> 16u),
		    static_cast<std::uint16_t>(driver_version_raw)
		};
		{
			std::unique_lock<std::mutex> lock(mutex);
			cache.Put(desc.AdapterLuid, dx_driver_version);
		}
		return dx_driver_version;
	}

	/** @brief Allocates a native buffer before public ownership and acceleration metadata are finalized. */
	fyuu_rhi::d3d12::Resource AllocateBufferResource(
	    fyuu_rhi::d3d12::LogicalDevice* logical_device,
	    std::size_t size_in_bytes,
	    fyuu_rhi::ResourceFlags const& flags
	) {
		D3D12MA::ALLOCATION_DESC allocation_descriptor{
		    .Flags = AllocationFlags(flags),
		    .HeapType = HeapType(flags),
		    .ExtraHeapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS
		};
		auto resource_descriptor =
		    CD3DX12_RESOURCE_DESC::Buffer(size_in_bytes, NativeResourceFlags(flags));
		Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
		fyuu_rhi::d3d12::ThrowIfFailed(logical_device->memory_allocator->CreateResource(
		    &allocation_descriptor,
		    &resource_descriptor,
		    InitialState(flags),
		    nullptr,
		    &allocation,
		    IID_NULL,
		    nullptr
		));
		TraceAllocation(logical_device->memory_allocator, logical_device->log);
		return fyuu_rhi::d3d12::Resource{
		    .resource_descriptors = logical_device->resource_descriptor_storage,
		    .render_target_descriptors = logical_device->render_target_descriptors,
		    .depth_stencil_descriptors = logical_device->depth_stencil_descriptors,
		    .allocation = std::move(allocation),
		    .acceleration_input =
		        flags.Contains(fyuu_rhi::ResourceFlagBits::AccelerationStructureInput),
		    .acceleration_scratch =
		        flags.Contains(fyuu_rhi::ResourceFlagBits::AccelerationStructureScratch)
		};
	}

} // namespace

namespace fyuu_rhi {

	template <> struct CreateBuffer<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		Resource operator()(std::size_t size_in_bytes, ResourceFlags const& flags) const {
			return MakeResource(
			    AllocateBufferResource(logical_device, size_in_bytes, flags),
			    size_in_bytes,
			    flags
			);
		}
	};

	template <> struct CreateAccelerationStructure<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		AccelerationStructureBuildResources Allocate(
		    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE type,
		    std::uint32_t count,
		    D3D12_GPU_VIRTUAL_ADDRESS instance_input = 0u
		) const {
			auto device = logical_device->rm_tracker.GetDevice();
			Microsoft::WRL::ComPtr<ID3D12Device5> ray_device;
			D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
			if (FAILED(device.As(&ray_device)) ||
			    FAILED(device->CheckFeatureSupport(
			        D3D12_FEATURE_D3D12_OPTIONS5,
			        &options,
			        sizeof(options)
			    )) ||
			    options.RaytracingTier == D3D12_RAYTRACING_TIER_NOT_SUPPORTED) {
				throw std::runtime_error(
				    "D3D12 acceleration structures are unsupported by this device"
				);
			}
			auto geometry = d3d12::AccelerationGeometry(0u, count);
			D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS input{};
			input.Type = type;
			input.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
			input.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
			if (type == D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL) {
				input.NumDescs = 1u;
				input.pGeometryDescs = &geometry;
			} else {
				input.NumDescs = count;
				input.InstanceDescs = instance_input;
			}
			D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sizes{};
			ray_device->GetRaytracingAccelerationStructurePrebuildInfo(&input, &sizes);
			if (!sizes.ResultDataMaxSizeInBytes || !sizes.ScratchDataSizeInBytes) {
				throw std::invalid_argument("D3D12 could not size the acceleration structure");
			}
			CreateBuffer<d3d12::LogicalDevice> Create{logical_device};
			ResourceFlags const flags{
			    ResourceFlagBits::DeviceLocal,
			    ResourceFlagBits::AccelerationStructure
			};
			auto native =
			    AllocateBufferResource(logical_device, sizes.ResultDataMaxSizeInBytes, flags);
			native.acceleration = d3d12::Resource::AccelerationState{
			    type,
			    count,
			    sizes.ScratchDataSizeInBytes,
			    instance_input
			};
			auto scratch = Create(
			    sizes.ScratchDataSizeInBytes,
			    ResourceFlags{
			        ResourceFlagBits::DeviceLocal,
			        ResourceFlagBits::AccelerationStructureScratch
			    }
			);
			return {
			    MakeResource(std::move(native), sizes.ResultDataMaxSizeInBytes, flags),
			    std::move(scratch),
			    {}
			};
		}

		AccelerationStructureBuildResources operator()(std::uint32_t vertex_count) const {
			return Allocate(
			    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL,
			    vertex_count / 3u
			);
		}
	};
	/** @brief Validates same-device BLAS instances and creates their packed d3d12 TLAS resources. */
	AccelerationStructureBuildResources CreateTopLevelAccelerationStructure(
	    d3d12::LogicalDevice* logical_device,
	    std::span<AccelerationStructureInstance const> instances
	) {
		if (!logical_device || instances.empty() || instances.size() > ~std::uint32_t{0}) {
			throw std::invalid_argument("A TLAS requires a valid device and non-empty instances");
		}
		for (auto const& instance : instances) {
			if (!instance.bottom_level || instance.instance_id >= (1u << 24u) ||
			    instance.hit_group_offset >= (1u << 24u)) {
				throw std::invalid_argument("Invalid TLAS instance");
			}
		}
		CreateAccelerationStructure<d3d12::LogicalDevice> Create{logical_device};
		auto device = logical_device->rm_tracker.GetDevice();
		std::vector<D3D12_RAYTRACING_INSTANCE_DESC> packed;
		packed.reserve(instances.size());
		for (auto const& instance : instances) {
			auto const* resource = instance.bottom_level;
			auto const* native = resource && resource->m_impl ?
			    std::get_if<d3d12::Resource>(&resource->m_impl->native) :
			    nullptr;
			Microsoft::WRL::ComPtr<ID3D12Device> owner;
			if (!native || !native->acceleration ||
			    native->acceleration->type !=
			        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL ||
			    FAILED(native->allocation->GetResource()->GetDevice(IID_PPV_ARGS(&owner))) ||
			    owner.Get() != device.Get()) {
				throw std::invalid_argument(
				    "A D3D12 TLAS instance requires a BLAS from the same device"
				);
			}
			D3D12_RAYTRACING_INSTANCE_DESC entry{};
			for (std::size_t row = 0; row < 3; ++row) {
				for (std::size_t col = 0; col < 4; ++col) {
					entry.Transform[row][col] = instance.transform[row * 4 + col];
				}
			}
			entry.InstanceID = instance.instance_id;
			entry.InstanceMask = instance.mask;
			entry.InstanceContributionToHitGroupIndex = instance.hit_group_offset;
			entry.Flags = D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE;
			entry.AccelerationStructure = native->allocation->GetResource()->GetGPUVirtualAddress();
			packed.push_back(entry);
		}
		auto bytes = std::as_bytes(std::span(packed));
		ResourceFlags const flags{
		    ResourceFlagBits::HostVisible,
		    ResourceFlagBits::AccelerationStructureInput
		};
		auto native_input = AllocateBufferResource(logical_device, bytes.size(), flags);
		auto address = native_input.allocation->GetResource()->GetGPUVirtualAddress();
		auto input = MakeResource(std::move(native_input), bytes.size(), flags);
		{
			auto mapping = input.Map({0u, bytes.size()});
			mapping.Write(bytes);
		}
		auto result = Create.Allocate(
		    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL,
		    static_cast<std::uint32_t>(instances.size()),
		    address
		);
		result.instance_input = std::move(input);
		return result;
	}

	template <> struct CreateTexture<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const {
			auto default_clear_value = ResolveTextureClearValue(flags, clear_value);
			using Bits = ResourceFlagBits;
			if (flags.HasMultipleInRange(Bits::Texture1D, Bits::Texture3D)) {
				throw std::invalid_argument("A D3D12 texture must have one dimension");
			}

			D3D12MA::ALLOCATION_DESC allocation_descriptor{
			    .Flags = AllocationFlags(flags),
			    .HeapType = HeapType(flags),
			    .ExtraHeapFlags = D3D12_HEAP_FLAG_NONE
			};
			auto format = d3d12::ResourceFormat(flags, true);
			auto sample_count = d3d12::SampleCount(flags);
			auto resource_flags = NativeResourceFlags(flags);
			auto texture_layout = TextureLayout(flags);
			CD3DX12_RESOURCE_DESC resource_descriptor;
			if (flags.Contains(Bits::Texture1D)) {
				resource_descriptor = CD3DX12_RESOURCE_DESC::Tex1D(
				    format,
				    width,
				    static_cast<UINT16>(depth_or_array_layers),
				    static_cast<UINT16>(mip_levels),
				    resource_flags,
				    texture_layout
				);
			} else if (flags.Contains(Bits::Texture3D)) {
				resource_descriptor = CD3DX12_RESOURCE_DESC::Tex3D(
				    format,
				    width,
				    static_cast<UINT>(height),
				    static_cast<UINT16>(depth_or_array_layers),
				    static_cast<UINT16>(mip_levels),
				    resource_flags,
				    texture_layout
				);
			} else {
				resource_descriptor = CD3DX12_RESOURCE_DESC::Tex2D(
				    format,
				    width,
				    static_cast<UINT>(height),
				    static_cast<UINT16>(depth_or_array_layers),
				    static_cast<UINT16>(mip_levels),
				    sample_count,
				    SampleQuality(logical_device->rm_tracker.GetDevice(), format, sample_count),
				    resource_flags,
				    texture_layout
				);
			}

			/// @brief Matching defaults enable fast clears without initializing texture contents.
			D3D12_CLEAR_VALUE optimized_clear{.Format = format};
			D3D12_CLEAR_VALUE const* optimized_clear_pointer = nullptr;
			if (auto color = std::get_if<ColorClearValue>(&default_clear_value)) {
				optimized_clear.Color[0] = color->red;
				optimized_clear.Color[1] = color->green;
				optimized_clear.Color[2] = color->blue;
				optimized_clear.Color[3] = color->alpha;
				optimized_clear_pointer = &optimized_clear;
			} else if (auto depth = std::get_if<DepthStencilClearValue>(&default_clear_value)) {
				optimized_clear.DepthStencil = {depth->depth, static_cast<UINT8>(depth->stencil)};
				optimized_clear_pointer = &optimized_clear;
			}
			Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
			d3d12::ThrowIfFailed(logical_device->memory_allocator->CreateResource(
			    &allocation_descriptor,
			    &resource_descriptor,
			    InitialState(flags),
			    optimized_clear_pointer,
			    &allocation,
			    IID_NULL,
			    nullptr
			));
			TraceAllocation(logical_device->memory_allocator, logical_device->log);
			return MakeResource(
			    d3d12::Resource{
			        logical_device->resource_descriptor_storage,
			        logical_device->render_target_descriptors,
			        logical_device->depth_stencil_descriptors,
			        std::move(allocation)
			    },
			    ResourceTextureExtent{
			        .width = static_cast<std::uint32_t>(width),
			        .height = static_cast<std::uint32_t>(height),
			        .depth_or_array_layers = static_cast<std::uint32_t>(depth_or_array_layers),
			        .mip_levels = static_cast<std::uint32_t>(mip_levels)
			    },
			    flags,
			    default_clear_value
			);
		}
	};

	template <> struct CreateSampler<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		Sampler operator()(SamplerDescriptor const& descriptor) const {
			D3D12_SAMPLER_DESC sampler_desc = {
			    .Filter = d3d12::BuildFilter(
			        descriptor.mag_filter,
			        descriptor.min_filter,
			        descriptor.mipmap_filter,
			        descriptor.max_anisotropy,
			        descriptor.compare_function
			    ),
			    .AddressU = d3d12::SamplerAddressMode(descriptor.address_mode_u),
			    .AddressV = d3d12::SamplerAddressMode(descriptor.address_mode_v),
			    .AddressW = d3d12::SamplerAddressMode(descriptor.address_mode_w),
			    .MaxAnisotropy = std::clamp(
			        descriptor.max_anisotropy,
			        static_cast<std::uint8_t>(1u),
			        static_cast<std::uint8_t>(16u)
			    ),
			    .ComparisonFunc = d3d12::ComparisonOperation(descriptor.compare_function),
			    .MinLOD = descriptor.min_lod,
			    .MaxLOD = descriptor.max_lod
			};
			auto handle = logical_device->sampler_descriptor_storage.Allocate();
			logical_device->rm_tracker.GetDevice()->CreateSampler(&sampler_desc, handle.CPU());
			return MakeSampler(d3d12::Sampler{std::move(handle)});
		}
	};

	template <> struct CreateGraphicsPipeline<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		Pipeline operator()(pipeline::GraphicsPipelineDescriptor const& descriptor) const {
			auto device = logical_device->rm_tracker.GetDevice();
			using EntryPoint = pipeline::SlangPipelineProgramDescriptor::EntryPoint;
			bool const mesh = std::ranges::contains(
			    descriptor.program.entry_points,
			    pipeline::Stage::Mesh,
			    &EntryPoint::stage
			);
			Microsoft::WRL::ComPtr<ID3D12Device2> mesh_device;
			if (mesh) {
				D3D12_FEATURE_DATA_D3D12_OPTIONS7 options{};
				if (FAILED(device->CheckFeatureSupport(
				        D3D12_FEATURE_D3D12_OPTIONS7,
				        &options,
				        sizeof(options)
				    )) ||
				    options.MeshShaderTier == D3D12_MESH_SHADER_TIER_NOT_SUPPORTED) {
					throw std::runtime_error("D3D12 mesh shaders are unsupported by this device");
				}
				d3d12::ThrowIfFailed(device.As(&mesh_device));
			}
			slang::TargetDesc target{.format = SLANG_DXIL};
			auto adapter = d3d12::GetPhysicalDevice(device);
			DXGI_ADAPTER_DESC1 adapter_desc{};
			d3d12::ThrowIfFailed(adapter->GetDesc1(&adapter_desc));
			auto driver = QueryDXDriverVersion(adapter_desc);
			auto cache_tag = std::format(
			    "d3d12-{:04x}-{:04x}-{}.{}.{}.{}",
			    adapter_desc.VendorId,
			    adapter_desc.DeviceId,
			    driver[0],
			    driver[1],
			    driver[2],
			    driver[3]
			);
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    cache_tag,
			    DXILProfile(device)
			);

			auto bindings = pipeline::MakePipelineBindingMetadata(program.GetInterface());
			auto constant_ranges = MakeConstantRanges(program.GetInterface());
			auto root_signature = CreateRootSignature(
			    device,
			    *logical_device->cache,
			    logical_device->log,
			    program.GetInterface()
			);
			auto primitive_topology = MapTopology(descriptor.primitive.topology);

			D3D12_GRAPHICS_PIPELINE_STATE_DESC native{};
			D3D12_SHADER_BYTECODE task_shader{};
			D3D12_SHADER_BYTECODE mesh_shader{};
			native.pRootSignature = root_signature.Get();
			for (auto const& entry : program.GetEntryPoints()) {
				D3D12_SHADER_BYTECODE bytecode{entry.code.data(), entry.code.size()};
				switch (entry.stage) {
					case pipeline::Stage::Vertex:
						native.VS = bytecode;
						break;
					case pipeline::Stage::Fragment:
						native.PS = bytecode;
						break;
					case pipeline::Stage::TessellationControl:
						native.HS = bytecode;
						break;
					case pipeline::Stage::TessellationEvaluation:
						native.DS = bytecode;
						break;
					case pipeline::Stage::Geometry:
						native.GS = bytecode;
						break;
					case pipeline::Stage::Task:
						task_shader = bytecode;
						break;
					case pipeline::Stage::Mesh:
						mesh_shader = bytecode;
						break;
					default:
						throw std::invalid_argument(
						    "A compute entry point cannot be used by a graphics pipeline"
						);
				}
			}
			if (!mesh && !native.VS.pShaderBytecode) {
				throw std::invalid_argument("D3D12 graphics pipeline has no vertex entry point");
			}

			auto const& reflected_inputs = program.GetInterface().vertex_inputs;
			auto const& vertex_buffers = descriptor.vertex.buffers;
			std::vector<D3D12_INPUT_ELEMENT_DESC> input_elements =
			    descriptor.vertex.attributes | std::views::transform([&](auto const& attribute) {
				    auto reflected = std::ranges::find(
				        reflected_inputs,
				        attribute.location,
				        &pipeline::SlangPipelineVertexInput::location
				    );
				    if (reflected == reflected_inputs.end()) {
					    throw std::invalid_argument(
					        std::format(
					            "No reflected vertex input at location {}",
					            attribute.location
					        )
					    );
				    }
				    auto buffer = std::ranges::find(
				        vertex_buffers,
				        attribute.slot,
				        &pipeline::VertexBufferLayout::slot
				    );
				    if (buffer == vertex_buffers.end()) {
					    throw std::invalid_argument(
					        std::format("No vertex buffer layout for slot {}", attribute.slot)
					    );
				    }
				    return D3D12_INPUT_ELEMENT_DESC{
				        .SemanticName = reflected->semantic_name.c_str(),
				        .SemanticIndex = reflected->semantic_index,
				        .Format = attribute.format == ResourceFlagBits::R32G32B32Float ?
				            DXGI_FORMAT_R32G32B32_FLOAT :
				            MapFormat(attribute.format),
				        .InputSlot = attribute.slot,
				        .AlignedByteOffset = attribute.offset,
				        .InputSlotClass = buffer->input_rate == pipeline::VertexInputRate::Vertex ?
				            D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA :
				            D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA,
				        .InstanceDataStepRate =
				            buffer->input_rate == pipeline::VertexInputRate::Vertex ? 0u : 1u
				    };
			    }) |
			    std::ranges::to<std::vector>();

			native.InputLayout = {input_elements.data(), static_cast<UINT>(input_elements.size())};
			native.PrimitiveTopologyType = MapTopologyType(descriptor.primitive.topology);
			if (descriptor.primitive.strip_index_format) {
				if (descriptor.primitive.topology != pipeline::PrimitiveTopology::LineStrip &&
				    descriptor.primitive.topology != pipeline::PrimitiveTopology::TriangleStrip) {
					throw std::invalid_argument(
					    "D3D12 strip index format requires a strip topology"
					);
				}
				native.IBStripCutValue =
				    *descriptor.primitive.strip_index_format == pipeline::IndexFormat::Uint16 ?
				    D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFF :
				    D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFFFFFF;
			}

			native.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
			native.RasterizerState.FrontCounterClockwise =
			    descriptor.rasterization.front_face == pipeline::FrontFace::CounterClockwise;
			native.RasterizerState.CullMode =
			    descriptor.rasterization.cull_mode == pipeline::CullMode::Front ?
			    D3D12_CULL_MODE_FRONT :
			    descriptor.rasterization.cull_mode == pipeline::CullMode::Back ?
			    D3D12_CULL_MODE_BACK :
			    D3D12_CULL_MODE_NONE;
			native.RasterizerState.DepthBias = descriptor.rasterization.depth_bias.constant;
			native.RasterizerState.SlopeScaledDepthBias =
			    descriptor.rasterization.depth_bias.slope_scale;
			native.RasterizerState.DepthBiasClamp = descriptor.rasterization.depth_bias.clamp;

			native.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
			native.BlendState.AlphaToCoverageEnable =
			    descriptor.multisample.alpha_to_coverage_enabled;
			if (descriptor.color_targets.size() > D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT) {
				throw std::invalid_argument("D3D12 supports at most eight color targets");
			}
			native.NumRenderTargets = static_cast<UINT>(descriptor.color_targets.size());
			for (std::size_t index = 0; index < descriptor.color_targets.size(); ++index) {
				auto const& target_state = descriptor.color_targets[index];
				native.RTVFormats[index] = MapFormat(target_state.format);
				auto& target_blend = native.BlendState.RenderTarget[index];
				target_blend.RenderTargetWriteMask = static_cast<UINT8>(target_state.write_mask);
				if (target_state.blend) {
					target_blend.BlendEnable = true;
					target_blend.SrcBlend = MapBlendFactor(target_state.blend->color.source_factor);
					target_blend.DestBlend =
					    MapBlendFactor(target_state.blend->color.destination_factor);
					target_blend.BlendOp = MapBlendOperation(target_state.blend->color.operation);
					target_blend.SrcBlendAlpha =
					    MapBlendFactor(target_state.blend->alpha.source_factor);
					target_blend.DestBlendAlpha =
					    MapBlendFactor(target_state.blend->alpha.destination_factor);
					target_blend.BlendOpAlpha =
					    MapBlendOperation(target_state.blend->alpha.operation);
				}
			}

			native.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
			native.DepthStencilState.DepthEnable = false;
			native.DepthStencilState.StencilEnable = false;
			if (descriptor.depth_stencil) {
				native.DSVFormat = MapFormat(descriptor.depth_stencil->format);
				native.DepthStencilState.DepthEnable = descriptor.depth_stencil->depth_test_enabled;
				native.DepthStencilState.DepthWriteMask =
				    descriptor.depth_stencil->depth_write_enabled ? D3D12_DEPTH_WRITE_MASK_ALL :
				                                                    D3D12_DEPTH_WRITE_MASK_ZERO;
				native.DepthStencilState.DepthFunc =
				    MapPipelineCompare(descriptor.depth_stencil->depth_compare);
				native.DepthStencilState.StencilEnable = descriptor.depth_stencil->stencil_enabled;
				native.DepthStencilState.StencilReadMask =
				    static_cast<UINT8>(descriptor.depth_stencil->stencil_read_mask);
				native.DepthStencilState.StencilWriteMask =
				    static_cast<UINT8>(descriptor.depth_stencil->stencil_write_mask);
				native.DepthStencilState.FrontFace =
				    MapStencilFace(descriptor.depth_stencil->stencil_front);
				native.DepthStencilState.BackFace =
				    MapStencilFace(descriptor.depth_stencil->stencil_back);
			}
			native.SampleMask = descriptor.multisample.mask;
			native.SampleDesc = {MapSampleCount(descriptor.multisample.sample_count), 0};

			// The PSO blob is driver-specific, so the cache key mixes the driver
			// identity into the compiled DXIL and the non-shader PSO descriptor.
			boost::hash2::xxhash_64 pso_hash;
			constexpr std::uint32_t pso_schema = 2;
			pso_hash.update(&pso_schema, sizeof(pso_schema));
			auto root_key = RootSignatureCacheKey(program.GetInterface());
			pso_hash.update(root_key.data(), root_key.size());
			for (auto const& entry : program.GetEntryPoints()) {
				pso_hash.update(&entry.stage, sizeof(entry.stage));
				pso_hash.update(entry.code.data(), entry.code.size());
			}
			// Hash semantic scalars, not pointer identities or unspecified padding.
			// Whole-struct hashing generated duplicate PSO entries across processes.
			pso_hash.update(cache_tag.data(), cache_tag.size());
			auto fields = [&pso_hash](auto const&... values) {
				(pso_hash.update(&values, sizeof(values)), ...);
			};
			fields(
			    native.BlendState.AlphaToCoverageEnable,
			    native.BlendState.IndependentBlendEnable
			);
			for (auto const& blend_target : native.BlendState.RenderTarget) {
				fields(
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
			fields(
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
				fields(
				    face->StencilFailOp,
				    face->StencilDepthFailOp,
				    face->StencilPassOp,
				    face->StencilFunc
				);
			}
			for (auto format : native.RTVFormats) {
				fields(format);
			}
			for (auto const& element : input_elements) {
				auto const length = std::char_traits<char>::length(element.SemanticName);
				fields(length);
				pso_hash.update(element.SemanticName, length);
				fields(
				    element.SemanticIndex,
				    element.Format,
				    element.InputSlot,
				    element.AlignedByteOffset,
				    element.InputSlotClass,
				    element.InstanceDataStepRate
				);
			}
			auto pso_path = logical_device->cache->GetCacheFilePath(
			    std::format("d3d12-graphics-pso-{:016x}.bin", pso_hash.result()),
			    "d3d12",
			    "graphics",
			    descriptor.program.modules.front().name
			);
			auto cached_pso = cache::ReadFile(pso_path);
			native.CachedPSO = {cached_pso.data(), cached_pso.size()};

			Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
			auto CreateState = [&]() {
				if (!mesh) {
					return device->CreateGraphicsPipelineState(&native, IID_PPV_ARGS(&pso));
				}
				D3DX12_MESH_SHADER_PIPELINE_STATE_DESC mesh_desc{
				    .pRootSignature = native.pRootSignature,
				    .AS = task_shader,
				    .MS = mesh_shader,
				    .PS = native.PS,
				    .BlendState = native.BlendState,
				    .SampleMask = native.SampleMask,
				    .RasterizerState = native.RasterizerState,
				    .DepthStencilState = native.DepthStencilState,
				    .PrimitiveTopologyType = native.PrimitiveTopologyType,
				    .NumRenderTargets = native.NumRenderTargets,
				    .RTVFormats = {},
				    .DSVFormat = native.DSVFormat,
				    .SampleDesc = native.SampleDesc,
				    .NodeMask = native.NodeMask,
				    .CachedPSO = native.CachedPSO,
				    .Flags = native.Flags
				};
				std::ranges::copy(native.RTVFormats, mesh_desc.RTVFormats);
				CD3DX12_PIPELINE_MESH_STATE_STREAM stream(mesh_desc);
				D3D12_PIPELINE_STATE_STREAM_DESC stream_desc{sizeof(stream), &stream};
				return mesh_device->CreatePipelineState(&stream_desc, IID_PPV_ARGS(&pso));
			};
			auto creation_result = CreateState();
			if (FAILED(creation_result) && !cached_pso.empty()) {
				native.CachedPSO = {};
				cached_pso.clear();
				creation_result = CreateState();
			}
			d3d12::ThrowIfFailed(creation_result);
			if (cached_pso.empty()) {
				Microsoft::WRL::ComPtr<ID3DBlob> blob;
				if (SUCCEEDED(pso->GetCachedBlob(&blob)) && blob) {
					auto begin = static_cast<std::byte const*>(blob->GetBufferPointer());
					// A PSO cache is only an optimization. A read-only or unavailable
					// cache directory must not invalidate an already-created pipeline.
					(void)cache::WriteFileAtomically(
					    pso_path,
					    std::span<std::byte const>(begin, blob->GetBufferSize())
					);
				}
			}
			return MakePipeline(
			    d3d12::Pipeline{
			        logical_device->resource_descriptors,
			        logical_device->sampler_descriptors,
			        std::move(root_signature),
			        std::move(pso),
			        std::move(bindings),
			        std::move(constant_ranges),
			        primitive_topology,
			        false,
			        mesh
			    }
			);
		}
	};

	template <> struct CreateRayTracingPipeline<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		Pipeline operator()(pipeline::RayTracingPipelineDescriptor const& descriptor) const {
			using Microsoft::WRL::ComPtr;
			using pipeline::Stage;
			auto device = logical_device->rm_tracker.GetDevice();
			D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
			ComPtr<ID3D12Device5> ray_device;
			if (FAILED(device->CheckFeatureSupport(
			        D3D12_FEATURE_D3D12_OPTIONS5,
			        &options,
			        sizeof(options)
			    )) ||
			    options.RaytracingTier == D3D12_RAYTRACING_TIER_NOT_SUPPORTED ||
			    FAILED(device.As(&ray_device))) {
				throw std::runtime_error(
				    "D3D12 ray tracing pipelines are unsupported by this device"
				);
			}
			if (descriptor.max_recursion_depth == 0u ||
			    descriptor.max_recursion_depth >
			        D3D12_RAYTRACING_MAX_DECLARABLE_TRACE_RECURSION_DEPTH ||
			    descriptor.max_attribute_size > D3D12_RAYTRACING_MAX_ATTRIBUTE_SIZE_IN_BYTES) {
				throw std::out_of_range(
				    "Ray tracing recursion depth or attribute size exceeds D3D12 limits"
				);
			}
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    slang::TargetDesc{.format = SLANG_DXIL},
			    descriptor.program,
			    "d3d12-ray-tracing",
			    DXILProfile(device)
			);
			auto root = CreateRootSignature(
			    device,
			    *logical_device->cache,
			    logical_device->log,
			    program.GetInterface()
			);
			auto const entries = program.GetEntryPoints();
			std::vector<std::wstring> original_names;
			std::vector<std::wstring> names;
			original_names.reserve(entries.size());
			names.reserve(entries.size());
			for (std::size_t i = 0; i < entries.size(); ++i) {
				original_names.push_back(boost::locale::conv::utf_to_utf<wchar_t>(entries[i].name));
				names.push_back(std::format(L"fyuu_entry_{}", i));
			}

			std::vector<D3D12_EXPORT_DESC> exports(entries.size());
			std::vector<D3D12_DXIL_LIBRARY_DESC> libraries(entries.size());
			std::vector<D3D12_STATE_SUBOBJECT> subobjects;
			subobjects.reserve(entries.size() + descriptor.hit_groups.size() + 3u);
			for (std::size_t i = 0; i < entries.size(); ++i) {
				exports[i] = {names[i].c_str(), original_names[i].c_str(), D3D12_EXPORT_FLAG_NONE};
				libraries[i] = {{entries[i].code.data(), entries[i].code.size()}, 1u, &exports[i]};
				subobjects.push_back({D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY, &libraries[i]});
			}
			std::vector<std::wstring> hit_names;
			std::vector<D3D12_HIT_GROUP_DESC> hit_groups;
			hit_names.reserve(descriptor.hit_groups.size());
			hit_groups.reserve(descriptor.hit_groups.size());
			auto Import = [&names](auto const& index) {
				return index ? names[*index].c_str() : nullptr;
			};
			for (auto const& group : descriptor.hit_groups) {
				hit_names.push_back(std::format(L"fyuu_hit_{}", hit_names.size()));
				hit_groups.push_back(
				    {.HitGroupExport = hit_names.back().c_str(),
					 .Type = group.intersection ? D3D12_HIT_GROUP_TYPE_PROCEDURAL_PRIMITIVE :
					                              D3D12_HIT_GROUP_TYPE_TRIANGLES,
					 .AnyHitShaderImport = Import(group.any_hit),
					 .ClosestHitShaderImport = Import(group.closest_hit),
					 .IntersectionShaderImport = Import(group.intersection)}
				);
				subobjects.push_back({D3D12_STATE_SUBOBJECT_TYPE_HIT_GROUP, &hit_groups.back()});
			}
			D3D12_GLOBAL_ROOT_SIGNATURE global_root{root.Get()};
			D3D12_RAYTRACING_SHADER_CONFIG shader_config{
			    descriptor.max_payload_size,
			    descriptor.max_attribute_size
			};
			D3D12_RAYTRACING_PIPELINE_CONFIG pipeline_config{descriptor.max_recursion_depth};
			subobjects.push_back({D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE, &global_root});
			subobjects.push_back(
			    {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_SHADER_CONFIG, &shader_config}
			);
			subobjects.push_back(
			    {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_PIPELINE_CONFIG, &pipeline_config}
			);
			D3D12_STATE_OBJECT_DESC state_desc{
			    D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE,
			    static_cast<UINT>(subobjects.size()),
			    subobjects.data()
			};
			ComPtr<ID3D12StateObject> state;
			d3d12::ThrowIfFailed(ray_device->CreateStateObject(&state_desc, IID_PPV_ARGS(&state)));
			ComPtr<ID3D12StateObjectProperties> properties;
			d3d12::ThrowIfFailed(state.As(&properties));

			std::vector<wchar_t const*> records[4];
			for (std::size_t i = 0; i < entries.size(); ++i) {
				switch (entries[i].stage) {
					case Stage::RayGeneration:
						records[0].push_back(names[i].c_str());
						break;
					case Stage::Miss:
						records[1].push_back(names[i].c_str());
						break;
					case Stage::Callable:
						records[3].push_back(names[i].c_str());
						break;
					default:
						break;
				}
			}
			for (auto const& name : hit_names) {
				records[2].push_back(name.c_str());
			}
			constexpr UINT64 stride = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES;
			constexpr UINT64 alignment = D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT;
			auto AlignedSize = [](UINT64 size) {
				return (size + alignment - 1u) & ~(alignment - 1u);
			};
			std::vector<std::byte> table;
			UINT64 offsets[4]{};
			for (std::size_t i = 0; i < std::size(records); ++i) {
				offsets[i] = table.size();
				for (auto const* name : records[i]) {
					auto const* id =
					    static_cast<std::byte const*>(properties->GetShaderIdentifier(name));
					if (!id) {
						throw std::runtime_error(
						    "D3D12 did not provide a ray tracing shader identifier"
						);
					}
					table.insert(table.end(), id, id + stride);
				}
				table.resize(static_cast<std::size_t>(AlignedSize(table.size())));
			}
			CD3DX12_HEAP_PROPERTIES const heap(D3D12_HEAP_TYPE_UPLOAD);
			auto const buffer = CD3DX12_RESOURCE_DESC::Buffer(table.size());
			ComPtr<ID3D12Resource> shader_table;
			d3d12::ThrowIfFailed(device->CreateCommittedResource(
			    &heap,
			    D3D12_HEAP_FLAG_NONE,
			    &buffer,
			    D3D12_RESOURCE_STATE_GENERIC_READ,
			    nullptr,
			    IID_PPV_ARGS(&shader_table)
			));
			D3D12_RANGE const no_reads{};
			void* mapping = nullptr;
			d3d12::ThrowIfFailed(shader_table->Map(0, &no_reads, &mapping));
			std::ranges::copy(table, static_cast<std::byte*>(mapping));
			D3D12_RANGE const written{0, table.size()};
			shader_table->Unmap(0, &written);
			auto const address = shader_table->GetGPUVirtualAddress();
			auto TableRange = [&](std::size_t index) -> D3D12_GPU_VIRTUAL_ADDRESS_RANGE_AND_STRIDE {
				if (records[index].empty()) {
					return {};
				}
				return {address + offsets[index], stride * records[index].size(), stride};
			};
			return MakePipeline(
			    d3d12::Pipeline{
			        .resource_descriptors = logical_device->resource_descriptors,
			        .sampler_descriptors = logical_device->sampler_descriptors,
			        .root_signature = std::move(root),
			        .bindings = pipeline::MakePipelineBindingMetadata(program.GetInterface()),
			        .constant_ranges = MakeConstantRanges(program.GetInterface()),
			        .compute = true,
			        .ray_tracing = d3d12::Pipeline::RayTracingState{
			            std::move(state),
			            std::move(shader_table),
			            D3D12_DISPATCH_RAYS_DESC{
			                .RayGenerationShaderRecord = {address, stride},
			                .MissShaderTable = TableRange(1),
			                .HitGroupTable = TableRange(2),
			                .CallableShaderTable = TableRange(3)
			            }
			        }
			    }
			);
		}
	};

	template <> struct CreateComputePipeline<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		Pipeline operator()(pipeline::ComputePipelineDescriptor const& descriptor) const {
			auto device = logical_device->rm_tracker.GetDevice();
			slang::TargetDesc target{.format = SLANG_DXIL};
			auto adapter = d3d12::GetPhysicalDevice(device);
			DXGI_ADAPTER_DESC1 adapter_desc{};
			d3d12::ThrowIfFailed(adapter->GetDesc1(&adapter_desc));
			auto driver = QueryDXDriverVersion(adapter_desc);
			auto cache_tag = std::format(
			    "d3d12-compute-{:04x}-{:04x}-{}.{}.{}.{}",
			    adapter_desc.VendorId,
			    adapter_desc.DeviceId,
			    driver[0],
			    driver[1],
			    driver[2],
			    driver[3]
			);
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    cache_tag,
			    DXILProfile(device)
			);

			auto bindings = pipeline::MakePipelineBindingMetadata(program.GetInterface());
			auto constant_ranges = MakeConstantRanges(program.GetInterface());
			auto root_signature = CreateRootSignature(
			    device,
			    *logical_device->cache,
			    logical_device->log,
			    program.GetInterface()
			);

			D3D12_COMPUTE_PIPELINE_STATE_DESC native{};
			native.pRootSignature = root_signature.Get();
			for (auto const& entry : program.GetEntryPoints()) {
				if (entry.stage != pipeline::Stage::Compute) {
					throw std::invalid_argument(
					    "D3D12 compute pipelines accept only a compute entry point"
					);
				}
				if (native.CS.pShaderBytecode) {
					throw std::invalid_argument(
					    "D3D12 compute pipelines require exactly one compute entry point"
					);
				}
				native.CS = {entry.code.data(), entry.code.size()};
			}
			if (!native.CS.pShaderBytecode) {
				throw std::invalid_argument(
				    "D3D12 compute pipelines require one compute entry point"
				);
			}

			boost::hash2::xxhash_64 pso_hash;
			constexpr std::uint32_t pso_schema = 2u;
			pso_hash.update(&pso_schema, sizeof(pso_schema));
			auto root_key = RootSignatureCacheKey(program.GetInterface());
			pso_hash.update(root_key.data(), root_key.size());
			for (auto const& entry : program.GetEntryPoints()) {
				pso_hash.update(&entry.stage, sizeof(entry.stage));
				pso_hash.update(entry.code.data(), entry.code.size());
			}
			pso_hash.update(cache_tag.data(), cache_tag.size());
			pso_hash.update(&native.NodeMask, sizeof(native.NodeMask));
			pso_hash.update(&native.Flags, sizeof(native.Flags));
			auto pso_path = logical_device->cache->GetCacheFilePath(
			    std::format("d3d12-compute-pso-{:016x}.bin", pso_hash.result()),
			    "d3d12",
			    "compute",
			    descriptor.program.modules.front().name
			);
			auto cached_pso = cache::ReadFile(pso_path);
			native.CachedPSO = {cached_pso.data(), cached_pso.size()};

			Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
			auto creation_result = device->CreateComputePipelineState(&native, IID_PPV_ARGS(&pso));
			if (FAILED(creation_result) && !cached_pso.empty()) {
				native.CachedPSO = {};
				cached_pso.clear();
				creation_result = device->CreateComputePipelineState(&native, IID_PPV_ARGS(&pso));
			}
			d3d12::ThrowIfFailed(creation_result);
			if (cached_pso.empty()) {
				Microsoft::WRL::ComPtr<ID3DBlob> blob;
				if (SUCCEEDED(pso->GetCachedBlob(&blob)) && blob) {
					auto begin = static_cast<std::byte const*>(blob->GetBufferPointer());
					(void)cache::WriteFileAtomically(
					    pso_path,
					    std::span<std::byte const>(begin, blob->GetBufferSize())
					);
				}
			}
			return MakePipeline(
			    d3d12::Pipeline{
			        logical_device->resource_descriptors,
			        logical_device->sampler_descriptors,
			        std::move(root_signature),
			        std::move(pso),
			        std::move(bindings),
			        std::move(constant_ranges),
			        D3D_PRIMITIVE_TOPOLOGY_UNDEFINED,
			        true
			    }
			);
		}
	};

	template <> struct CreateScheduler<d3d12::LogicalDevice> {
		d3d12::LogicalDevice* logical_device;

		execution::CommandScheduler operator()() const {
			d3d12::CommandSchedulerContext::Queues queues;
			auto CreateQueue = [&](D3D12_COMMAND_LIST_TYPE type) {
				auto context = std::make_shared<d3d12::QueueContext>();
				auto device = logical_device->rm_tracker.GetDevice();
				D3D12_COMMAND_QUEUE_DESC descriptor{.Type = type};
				d3d12::ThrowIfFailed(
				    device->CreateCommandQueue(&descriptor, IID_PPV_ARGS(&context->impl))
				);
				d3d12::ThrowIfFailed(
				    device->CreateFence(0u, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&context->fence))
				);
				if (type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
					context->presentation_context =
					    std::make_unique<d3d12::QueueContext::PresentationContext>();
				}
				return context;
			};

			auto graphics = CreateQueue(D3D12_COMMAND_LIST_TYPE_DIRECT);
			queues.emplace(execution::QueueType::Graphics, graphics);
			queues.emplace(execution::QueueType::Present, graphics);
			queues.emplace(
			    execution::QueueType::Compute,
			    CreateQueue(D3D12_COMMAND_LIST_TYPE_COMPUTE)
			);
			queues.emplace(
			    execution::QueueType::Transfer,
			    CreateQueue(D3D12_COMMAND_LIST_TYPE_COPY)
			);
			return execution::MakeCommandScheduler(
			    d3d12::CommandSchedulerContext{std::move(queues)}
			);
		}
	};

} // namespace fyuu_rhi
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__)
