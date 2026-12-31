module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <string>

#include <cstdint>
#include <type_traits>

#include <variant>

#include <string_view>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#endif // defined(__APPLE__)

module fyuu_rhi:metal_pipeline;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :pipeline;
import :slang_compiler;
import :metal_shared_handle;
import :metal_logical_device;
import :metal_resource;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :pipeline_dispatching;
import :logical_device_dispatching;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::metal {
	struct Layout {
		LogicalDevice device;
		shader::CompiledModules modules;
		std::uint64_t id;
	};

	struct ConstantRange {
		std::uint32_t index;
		std::uint32_t size;
	};

	[[nodiscard]] ConstantRange GetConstantRange(Layout const& layout, std::uint32_t slot);

	struct RenderLayout : Layout {
		pipeline::RasterizationState rasterization;
		MTL::PrimitiveType primitive;
	};

	struct ComputeLayout : Layout {
		MTL::Size threads;
	};

	template <class Native, class Header, class Child>
	class PipelineState final : public SharedHandle<Native, Header, Child> {
	public:
		using SharedHandle<Native, Header, Child>::SharedHandle;

		[[nodiscard]] NS::SharedPtr<MTL::DepthStencilState> GetDepthStencilState() const noexcept
		    requires std::is_same_v<Child, NS::SharedPtr<MTL::DepthStencilState>>
		{
			return this->GetChild();
		}

		[[nodiscard]] Header const& GetLayout() const noexcept {
			return this->GetHeader();
		}
	};

	using RenderPipeline = PipelineState<
	    MTL::RenderPipelineState,
	    RenderLayout,
	    NS::SharedPtr<MTL::DepthStencilState>>;
	using ComputePipeline = PipelineState<MTL::ComputePipelineState, ComputeLayout, NoChild>;
	using Pipeline = std::variant<RenderPipeline, ComputePipeline>;

	struct Combined {
		TextureView texture;
		Sampler sampler;
	};

	using Value = std::variant<BufferView, TextureView, Sampler, Combined>;

	struct ResourceGroupBuilder {
		struct Binding {
			std::string path;
			Value value;
			std::uint32_t element;
		};
		Pipeline pipeline;
		std::vector<Binding> bindings;
		std::string name;
	};

	struct ResourceGroup {
		struct Binding {
			Value value;
			std::uint32_t slot;
			/** @brief Byte offset inside an argument buffer, or UINT32_MAX for a direct slot. */
			std::uint32_t offset;
			std::uint32_t sampler_slot;
			std::uint32_t argument_size;
		};
		Pipeline pipeline;
		std::vector<Binding> bindings;
		std::string name;
	};
} // namespace fyuu_rhi::metal

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct GetGlobalVariables<metal::Pipeline> {
		metal::Pipeline const& pipeline;

		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> operator()() const;
	};

	/** @brief Creates a named builder that retains the Metal pipeline and device. */
	template <> struct CreateResourceGroupBuilder<metal::Pipeline> {
		metal::Pipeline& pipeline;

		[[nodiscard]] metal::ResourceGroupBuilder operator()(std::string_view name) const;
	};

	template <> struct BindBuffer<metal::ResourceGroupBuilder, metal::Resource> {
		metal::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    metal::Resource const& buffer,
		    std::size_t offset,
		    std::size_t size,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindView<metal::ResourceGroupBuilder, metal::View> {
		metal::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    metal::View const& view,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindSampler<metal::ResourceGroupBuilder, metal::Sampler> {
		metal::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    metal::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindCombined<metal::ResourceGroupBuilder, metal::View, metal::Sampler> {
		metal::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    metal::View const& view,
		    metal::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	/** @brief Consume the builder only after all selected native groups have passed validation. */
	template <> struct BuildResourceGroup<metal::ResourceGroupBuilder> {
		metal::ResourceGroupBuilder& builder;

		[[nodiscard]] metal::ResourceGroup operator()() const;
	};

	template <> struct GetResourceGroupName<metal::ResourceGroup> {
		metal::ResourceGroup const& group;

		[[nodiscard]] std::string_view operator()() const noexcept;
	};

	template <> struct CreateGraphicsPipeline<metal::LogicalDevice> {
		metal::LogicalDevice const& logical_device;

		[[nodiscard]] metal::Pipeline operator()(
		    pipeline::GraphicsPipelineDescriptor const& descriptor
		) const;
	};

	template <> struct CreateComputePipeline<metal::LogicalDevice> {
		metal::LogicalDevice const& logical_device;

		[[nodiscard]] metal::Pipeline operator()(
		    pipeline::ComputePipelineDescriptor const& descriptor
		) const;
	};

} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

#endif // defined(__APPLE__)
