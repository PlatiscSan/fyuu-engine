module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <string>

#include <cstdint>

#include <array>

#include <variant>

#include <string_view>
#endif // !defined(__cpp_lib_modules)
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi:vulkan_pipeline;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :pipeline;
import :resource;
import :vulkan_resource;
import :vulkan_logical_device;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :core;
import :logical_device_dispatching;
import :pipeline_dispatching;
import :slang_compiler;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::vulkan {
#if defined(FYUU_RHI_MEASURE_STORAGE)
	struct PipelineHeader;
#else
	struct PipelineHeader {
		struct GraphicsState {
			DeviceObject<vk::RenderPass> compatible_render_pass;
			std::vector<vk::Format> color_formats;
			vk::Format depth_stencil_format;
			vk::SampleCountFlagBits samples;
		};

		struct RayTracingState {
			Resource shader_table;
			std::array<vk::StridedDeviceAddressRegionKHR, 4> regions;
		};

		std::vector<DeviceObject<vk::DescriptorSetLayout>> descriptor_set_layouts;
		shader::CompiledModules modules;
		DeviceObject<vk::PipelineLayout> layout;
		/// @brief Compute pipelines have no render targets or shader tables.
		std::variant<std::monostate, GraphicsState, RayTracingState> state;
		vk::ShaderStageFlags stages;

		static void internalDestroy(PipelineHeader const& header, vk::Pipeline pipeline) noexcept;
	};
#endif // defined(FYUU_RHI_MEASURE_STORAGE)

	struct ResourceGroupBuilder;

	/** @brief Keeps native state and its layout in the same Vulkan-Hpp ownership block. */
	class Pipeline final
	    : public vk::SharedHandleBase<vk::Pipeline, PipelineHeader, PipelineHeader> {
		using Base = vk::SharedHandleBase<vk::Pipeline, PipelineHeader, PipelineHeader>;

	public:
		using Base::Base;

#if !defined(FYUU_RHI_MEASURE_STORAGE)
		/** @brief Selects the command bind point of this pipeline. */
		[[nodiscard]] vk::PipelineBindPoint GetBindPoint() const noexcept;

		struct PushConstantRange {
			DeviceObject<vk::PipelineLayout> layout;
			vk::PushConstantRange range;
		};

		/** @brief Returns the pipeline layout and reflected range for one constant slot. */
		[[nodiscard]] PushConstantRange GetPushConstantRange(std::uint32_t slot) const;

		/** @brief Returns ray generation, miss, hit and callable regions in trace order. */
		[[nodiscard]] std::array<vk::StridedDeviceAddressRegionKHR, 4> GetRayTracingRegions() const;

		[[nodiscard]] Device GetDevice() const noexcept;

		/** @brief Reflects the Slang modules owned by the Vulkan pipeline header. */
		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> GetGlobalVariables() const;

		/** @brief Creates a named builder that retains this pipeline. */
		[[nodiscard]] ResourceGroupBuilder CreateResourceGroupBuilder(std::string_view name);

		class BuildResourceGroupPassKey {
			friend struct fyuu_rhi::BuildResourceGroup<ResourceGroupBuilder>;

			BuildResourceGroupPassKey() noexcept = default;
			BuildResourceGroupPassKey(BuildResourceGroupPassKey const&) = delete;
		};

		struct DescriptorLayout {
			DeviceObject<vk::PipelineLayout> layout;
			std::vector<DeviceObject<vk::DescriptorSetLayout>> set_layouts;
			shader::CompiledModules const& modules; ///< Borrowed while the builder retains the pipeline.
		};

		/** @brief Provides the native layouts and shader modules for resource group construction. */
		[[nodiscard]] DescriptorLayout GetDescriptorLayout(BuildResourceGroupPassKey) const;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
	};

	/** @brief Retains the pipeline and its named bindings until the group is built. */
	struct ResourceGroupBuilder {
		struct Buffer {
			Resource resource;
			ResourceDataRange range;
		};

		struct Combined {
			View view;
			Sampler sampler;
		};

		/// @brief A standalone resource is a TLAS. Buffers always include a byte range.
		using Value = std::variant<Buffer, View, Sampler, Combined, Resource>;

		struct Binding {
			std::string path;
			Value value;
			std::uint32_t array_element;
		};

		Pipeline pipeline;
		std::vector<Binding> bindings;
		std::string name;
	};

	/** @brief The pool owns all descriptor sets and is released before their bound resources. */
	struct ResourceGroup {
		struct Set {
			vk::DescriptorSet handle;           ///< Borrowed from the group's descriptor pool.
			std::uint32_t space;                ///< Original SPIR-V set number, including gaps.
			std::uint32_t dynamic_offset_count; ///< One offset per dynamic buffer array element.
		};

		DeviceObject<vk::PipelineLayout> layout;
		std::vector<ResourceGroupBuilder::Binding> bindings;
		DeviceObject<vk::DescriptorPool> pool;
		std::vector<Set> sets;
		std::string name;
	};
} // namespace fyuu_rhi::vulkan

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct BindBuffer<vulkan::ResourceGroupBuilder, vulkan::Resource> {
		vulkan::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    vulkan::Resource const& buffer,
		    std::size_t offset,
		    std::size_t size,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindView<vulkan::ResourceGroupBuilder, vulkan::View> {
		vulkan::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    vulkan::View const& view,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindSampler<vulkan::ResourceGroupBuilder, vulkan::Sampler> {
		vulkan::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    vulkan::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindCombined<vulkan::ResourceGroupBuilder, vulkan::View, vulkan::Sampler> {
		vulkan::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    vulkan::View const& view,
		    vulkan::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindAccelerationStructure<vulkan::ResourceGroupBuilder, vulkan::Resource> {
		vulkan::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    vulkan::Resource const& structure,
		    std::uint32_t array_element
		) const;
	};

	/** @brief Transfer ownership only after all descriptor sets have been populated. */
	template <> struct BuildResourceGroup<vulkan::ResourceGroupBuilder> {
		vulkan::ResourceGroupBuilder& builder;

		[[nodiscard]] vulkan::ResourceGroup operator()() const;
	};

	template <> struct GetResourceGroupName<vulkan::ResourceGroup> {
		vulkan::ResourceGroup const& group;

		[[nodiscard]] std::string_view operator()() const noexcept;
	};

	template <> struct CreateComputePipeline<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Pipeline operator()(
		    pipeline::ComputePipelineDescriptor const& descriptor
		) const;
	};

	template <> struct CreateGraphicsPipeline<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Pipeline operator()(
		    pipeline::GraphicsPipelineDescriptor const& descriptor
		) const;
	};

	template <> struct CreateRayTracingPipeline<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Pipeline operator()(
		    pipeline::RayTracingPipelineDescriptor const& descriptor
		) const;
	};
} // namespace fyuu_rhi

#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
