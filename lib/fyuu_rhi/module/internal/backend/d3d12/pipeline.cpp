module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <string>

#include <cstdint>

#include <variant>

#include <string_view>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <directx/d3d12.h>
#include <D3D12MemAlloc.h>
#include <wrl.h>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_pipeline;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import plastic;
import :core;
import :resource;
import :pipeline;
import :slang_compiler;
import :d3d12_logical_device;
import :d3d12_resource;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :logical_device_dispatching;
import :pipeline_dispatching;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::d3d12 {
	/** @brief Owns the native pipeline and the compiled Slang modules used for binding queries. */
	struct Pipeline {
		struct GraphicsState {
			Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
			/// @brief Mesh pipelines have no input assembler and use UNDEFINED.
			D3D_PRIMITIVE_TOPOLOGY primitive_topology;
		};

		using ComputeState = Microsoft::WRL::ComPtr<ID3D12PipelineState>;
		using RayTracingState = Microsoft::WRL::ComPtr<ID3D12StateObject>;

		plastic::InlineShared<shader::CompiledModules> modules{};
		std::variant<GraphicsState, ComputeState, RayTracingState> state;
	};

	/** @brief Retains native bindings independently of the pipeline and the caller's handles. */
	struct ResourceGroupBuilder {
		struct Buffer {
			Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
			ResourceDataRange range;
		};

		struct Combined {
			View view;
			Sampler sampler;
		};

		using AccelerationStructure = Microsoft::WRL::ComPtr<D3D12MA::Allocation>;
		using Value = std::variant<Buffer, View, Sampler, Combined, AccelerationStructure>;

		struct Binding {
			std::string path;
			Value value;
			std::uint32_t array_element;
		};

		Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
		/// @brief Keeps the compiled input alive for reflection even if the pipeline is destroyed.
		plastic::InlineShared<shader::CompiledModules> modules{};
		std::vector<Binding> bindings;
		std::string name;
	};

	/** @brief Owns the shader-visible tables and every native binding referenced by them. */
	struct ResourceGroup {
		struct Table {
			Descriptor descriptors;
			UINT root_parameter;
			UINT first_binding;
		};

		Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
		std::vector<ResourceGroupBuilder::Binding> bindings;
		std::vector<Table> tables;
		std::string name;
	};
} // namespace fyuu_rhi::d3d12

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi::d3d12 {
	/** @brief Root constants follow all reflected descriptor ranges, including unbound groups. */
	UINT ConstantParameter(
	    plastic::InlineShared<shader::CompiledModules> const& compiled,
	    LogicalDevice const& device,
	    UINT slot,
	    UINT offset,
	    UINT count
	);

	/** @brief Rebuilds an offset binding without modifying the registered descriptor tables. */
	std::vector<ResourceGroup::Table> OffsetTables(
	    Pipeline const& pipeline,
	    ResourceGroup const& group,
	    std::span<std::size_t const> offsets
	);

	/** @brief Uses the same shader table layout as pipeline creation. */
	D3D12_DISPATCH_RAYS_DESC RayDispatch(
	    ID3D12StateObject* state,
	    UINT width,
	    UINT height,
	    UINT depth
	);
} // namespace fyuu_rhi::d3d12

namespace fyuu_rhi {
	template <> struct GetGlobalVariables<d3d12::Pipeline> {
		d3d12::Pipeline const& pipeline;

		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> operator()() const;
	};

	/** @brief Creates a named builder that retains the pipeline's root signature. */
	template <> struct CreateResourceGroupBuilder<d3d12::Pipeline> {
		d3d12::Pipeline& pipeline;

		[[nodiscard]] d3d12::ResourceGroupBuilder operator()(std::string_view name) const;
	};

	template <> struct BindBuffer<d3d12::ResourceGroupBuilder, d3d12::Resource> {
		d3d12::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    d3d12::Resource const& buffer,
		    std::size_t offset,
		    std::size_t size,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindView<d3d12::ResourceGroupBuilder, d3d12::View> {
		d3d12::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    d3d12::View const& view,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindSampler<d3d12::ResourceGroupBuilder, d3d12::Sampler> {
		d3d12::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    d3d12::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindCombined<d3d12::ResourceGroupBuilder, d3d12::View, d3d12::Sampler> {
		d3d12::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    d3d12::View const& view,
		    d3d12::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindAccelerationStructure<d3d12::ResourceGroupBuilder, d3d12::Resource> {
		d3d12::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    d3d12::Resource const& structure,
		    std::uint32_t array_element
		) const;
	};

	/** @brief Consumes the builder only after all shader paths and descriptor tables succeed. */
	template <> struct BuildResourceGroup<d3d12::ResourceGroupBuilder> {
		d3d12::ResourceGroupBuilder& builder;

		[[nodiscard]] d3d12::ResourceGroup operator()() const;
	};

	template <> struct GetResourceGroupName<d3d12::ResourceGroup> {
		d3d12::ResourceGroup const& group;

		[[nodiscard]] std::string_view operator()() const noexcept;
	};

	/** @brief Builds a compute PSO for the single declared entry point. */
	template <> struct CreateComputePipeline<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Pipeline operator()(
		    pipeline::ComputePipelineDescriptor const& descriptor
		) const;
	};

	/** @brief Creates either a vertex-input PSO or a mesh pipeline state stream. */
	template <> struct CreateGraphicsPipeline<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Pipeline operator()(
		    pipeline::GraphicsPipelineDescriptor const& descriptor
		) const;
	};

	/** @brief Links DXIL exports and builds aligned shader table regions in declaration order. */
	template <> struct CreateRayTracingPipeline<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Pipeline operator()(
		    pipeline::RayTracingPipelineDescriptor const& descriptor
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
