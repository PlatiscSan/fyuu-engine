module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <string>

#include <cstdint>

#include <array>

#include <optional>
#include <variant>

#include <string_view>
#endif // !defined(__cpp_lib_modules)
#include <glad/gl.h>
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi:opengl_pipeline;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :pipeline;
import :resource;
import :slang_compiler;
import :opengl_utility;
import :opengl_logical_device;
import :opengl_resource;
import :opengl_shared_handle;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :core;
import :pipeline_dispatching;
import :logical_device_dispatching;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::opengl {
	/** @brief Limits and draw parameters for the linked program's first mesh or task stage. */
	struct MeshDispatch {
		std::array<GLuint, 3> max_groups;
		GLuint max_total;
		MeshShaderExtension extension;
		GLint group_count_location = -1;

		/** @brief Issues a draw with this program bound in its current context. */
		void Draw(GladGLContext const& gl, GLuint x, GLuint y, GLuint z) const;
	};

	/** @brief Keeps the translation's unit assignments and the input for on-demand reflection. */
	struct ProgramBindings {
		struct Unit {
			std::uint32_t binding; ///< Index in the linked Slang descriptor traversal.
			std::optional<std::uint32_t> sampler; ///< Separate sampler paired by SPIRV-Cross.
		};

		shader::CompiledModules modules;
		std::vector<Unit> units;
	};

	struct PipelineHeader {
		struct GraphicsState {
			std::vector<pipeline::VertexBufferLayout> vertex_buffers;
			std::vector<pipeline::VertexAttribute> vertex_attributes;
			std::vector<pipeline::ColorTargetState> color_targets;
			pipeline::PrimitiveState primitive;
			pipeline::RasterizationState rasterization;
			pipeline::MultisampleState multisample;
			std::optional<pipeline::DepthStencilState> depth_stencil;
			MeshDispatch mesh;
		};

		LogicalDevice logical_device;
		ProgramBindings layout;
		std::optional<GraphicsState> graphics; ///< Absent for compute programs.

		static void InternalDestroy(PipelineHeader const& header, GLuint program) noexcept;
	};

	class Pipeline final : public OpenGLSharedHandle<GLuint, PipelineHeader> {
		using Base = OpenGLSharedHandle<GLuint, PipelineHeader>;

	public:
		using Base::Base;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const;

		/** @brief Compute programs have no graphics state. */
		[[nodiscard]] std::optional<PipelineHeader::GraphicsState> const& GetGraphicsState() const;

		[[nodiscard]] ProgramBindings const& GetLayout() const;
	};

	/** @brief Retains the linked program and named bindings until the group is built. */
	struct ResourceGroupBuilder {
		struct Buffer {
			Resource handle;
			ResourceDataRange range;
		};

		struct Combined {
			View view;
			Sampler sampler;
		};

		using Value = std::variant<Buffer, View, Sampler, Combined>;

		struct Binding {
			std::string path;
			Value value;
			std::uint32_t array_element;
		};

		Pipeline program;
		std::vector<Binding> bindings;
		std::string name;
	};

	/** @brief A program's resolved units share the resources retained by this group. */
	struct ResourceGroup {
		enum class Kind {
			UniformBuffer,
			StorageBuffer,
			Texture,
			Fetch, ///< A samplerless fetch must clear any sampler left on its unit.
			Image,
			Sampler,
			Combined
		};

		struct Unit {
			GLuint index;          ///< Native GL binding point.
			std::uint32_t binding; ///< Index in bindings, shared across all uses of one resource.
			Kind kind;
		};

		Pipeline program;
		std::vector<ResourceGroupBuilder::Binding> bindings;
		std::vector<Unit> units;
		std::string name;
	};
} // namespace fyuu_rhi::opengl

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct GetGlobalVariables<opengl::Pipeline> {
		opengl::Pipeline const& pipeline;

		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> operator()() const;
	};

	/** @brief Creates a named builder that retains the linked program. */
	template <> struct CreateResourceGroupBuilder<opengl::Pipeline> {
		opengl::Pipeline& pipeline;

		[[nodiscard]] opengl::ResourceGroupBuilder operator()(std::string_view name) const;
	};

	template <> struct BindBuffer<opengl::ResourceGroupBuilder, opengl::Resource> {
		opengl::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    opengl::Resource const& buffer,
		    std::size_t offset,
		    std::size_t size,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindView<opengl::ResourceGroupBuilder, opengl::View> {
		opengl::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    opengl::View const& view,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindSampler<opengl::ResourceGroupBuilder, opengl::Sampler> {
		opengl::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    opengl::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindCombined<opengl::ResourceGroupBuilder, opengl::View, opengl::Sampler> {
		opengl::ResourceGroupBuilder& builder;

		void operator()(
		    std::string_view path,
		    opengl::View const& view,
		    opengl::Sampler const& sampler,
		    std::uint32_t array_element
		) const;
	};

	template <> struct BindAccelerationStructure<opengl::ResourceGroupBuilder, opengl::Resource> {
		opengl::ResourceGroupBuilder& builder;

		[[noreturn]] void operator()(
		    std::string_view,
		    opengl::Resource const&,
		    std::uint32_t
		) const;
	};

	/** @brief Resolve first so a failed build can be corrected without rebinding every resource. */
	template <> struct BuildResourceGroup<opengl::ResourceGroupBuilder> {
		opengl::ResourceGroupBuilder& builder;

		[[nodiscard]] opengl::ResourceGroup operator()() const;
	};

	template <> struct GetResourceGroupName<opengl::ResourceGroup> {
		opengl::ResourceGroup const& group;

		[[nodiscard]] std::string_view operator()() const noexcept;
	};

	template <> struct CreateGraphicsPipeline<opengl::LogicalDevice> {
		opengl::LogicalDevice& logical_device;

		[[nodiscard]] opengl::Pipeline operator()(
		    pipeline::GraphicsPipelineDescriptor const& descriptor
		) const;
	};

	template <> struct CreateComputePipeline<opengl::LogicalDevice> {
		opengl::LogicalDevice& logical_device;

		[[nodiscard]] opengl::Pipeline operator()(
		    pipeline::ComputePipelineDescriptor const& descriptor
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
