module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <string>

#include <cstdint>

#include <variant>

#include <string_view>
#elif defined(__EMSCRIPTEN__)
#include <variant>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_pipeline;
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
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :core;
import :resource;
import :pipeline_dispatching;
import :logical_device_dispatching;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::webgpu {
	/** @brief Builders share the compiled modules and the pipeline's automatic layouts. */
	struct ProgramBindings {
		shader::CompiledModules modules;
		std::vector<wgpu::BindGroupLayout> layouts;
	};

	struct PipelineHeader {
		LogicalDevice device;
		plastic::InlineShared<ProgramBindings> layout{};
		bool native_immediates{};
	};

	using PipelineHandle = std::variant<wgpu::RenderPipeline, wgpu::ComputePipeline>;

	/** @brief Owns a native pipeline and the automatic layouts of its active groups. */
	class Pipeline final : public WebGPUHandle<PipelineHandle, PipelineHeader> {
	public:
		using WebGPUHandle::WebGPUHandle;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept;

		[[nodiscard]] plastic::InlineShared<ProgramBindings> GetLayout() const noexcept;

		[[nodiscard]] bool UsesNativeImmediates() const noexcept;
	};

	/** @brief Retains the pipeline and named resources until the group is built. */
	struct ResourceGroupBuilder {
		struct Combined {
			wgpu::TextureView view;
			wgpu::Sampler sampler;
		};

		using Value = std::variant<
		    BufferView,
#if !defined(__EMSCRIPTEN__)
		    wgpu::TexelBufferView,
#endif // !defined(__EMSCRIPTEN__)
		    TextureView,
		    wgpu::Sampler,
		    Combined>;

		struct Binding {
			std::string path;
			Value value;
			std::uint32_t array_element;
		};

		LogicalDevice device;
		PipelineHandle pipeline;
		plastic::InlineShared<ProgramBindings> layout{};
		std::vector<Binding> bindings;
		std::string name;
	};

	/** @brief Native bind groups retain their resources and use the creating pipeline's layouts. */
	struct ResourceGroup {
		struct BindGroup {
			wgpu::BindGroup handle;
			std::uint32_t space; ///< WGSL group index, including gaps between active groups.
		};

		LogicalDevice device;
		PipelineHandle pipeline;
		std::vector<BindGroup> groups;
		std::string name;
	};
} // namespace fyuu_rhi::webgpu

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct GetGlobalVariables<webgpu::Pipeline> {
		webgpu::Pipeline const& pipeline;

		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> operator()() const;
	};

	/** @brief Creates a named builder that retains the WebGPU pipeline and device. */
	template <> struct CreateResourceGroupBuilder<webgpu::Pipeline> {
		webgpu::Pipeline& pipeline;

		[[nodiscard]] webgpu::ResourceGroupBuilder operator()(std::string_view name) const;
	};

	template <> struct BindBuffer<webgpu::ResourceGroupBuilder, webgpu::Resource> {
		webgpu::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    webgpu::Resource const& buffer,
		    std::size_t offset,
		    std::size_t size,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindView<webgpu::ResourceGroupBuilder, webgpu::View> {
		webgpu::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    webgpu::View const& view,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindSampler<webgpu::ResourceGroupBuilder, webgpu::Sampler> {
		webgpu::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    webgpu::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindCombined<webgpu::ResourceGroupBuilder, webgpu::View, webgpu::Sampler> {
		webgpu::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    webgpu::View const& view,
		    webgpu::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindAccelerationStructure<webgpu::ResourceGroupBuilder, webgpu::Resource> {
		webgpu::ResourceGroupBuilder& builder;

		[[noreturn]] void operator()(
		    std::string_view,
		    webgpu::Resource const&,
		    std::uint32_t
		) const;
	};

	/** @brief Consume the builder only after all selected native groups have passed validation. */
	template <> struct BuildResourceGroup<webgpu::ResourceGroupBuilder> {
		webgpu::ResourceGroupBuilder& builder;

		[[nodiscard]] webgpu::ResourceGroup operator()() const;
	};

	template <> struct GetResourceGroupName<webgpu::ResourceGroup> {
		webgpu::ResourceGroup const& group;

		[[nodiscard]] std::string_view operator()() const noexcept;
	};

	template <> struct CreateGraphicsPipeline<webgpu::LogicalDevice> {
		webgpu::LogicalDevice const& logical_device;

		[[nodiscard]] webgpu::Pipeline operator()(
		    pipeline::GraphicsPipelineDescriptor const& descriptor
		) const;
	};

	template <> struct CreateComputePipeline<webgpu::LogicalDevice> {
		webgpu::LogicalDevice const& logical_device;

		[[nodiscard]] webgpu::Pipeline operator()(
		    pipeline::ComputePipelineDescriptor const& descriptor
		) const;
	};

	template <> struct CreateRayTracingPipeline<webgpu::LogicalDevice> {
		webgpu::LogicalDevice const& logical_device;

		[[nodiscard]] webgpu::Pipeline operator()(
		    pipeline::RayTracingPipelineDescriptor const&
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
