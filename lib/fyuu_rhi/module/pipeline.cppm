module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <string>

#include <limits>

#include <cstdint>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:pipeline;
import plastic;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :storage_layout;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi {
	struct DummyResourceGroupBuilder;
} // namespace fyuu_rhi

export namespace fyuu_rhi::pipeline {

	// Pipeline stages are part of a pipeline program description. They do not
	// represent independently creatable RHI objects.
	enum class Stage : std::uint8_t {
		Vertex,
		Fragment,
		TessellationControl,
		Hull = TessellationControl,
		TessellationEvaluation,
		Domain = TessellationEvaluation,
		Geometry,
		Compute,
		Task,
		Amplification = Task,
		Mesh,
		RayGeneration,
		Miss,
		ClosestHit,
		AnyHit,
		Intersection,
		Callable
	};

	/**
	 * \~english
	 * @brief Source-level Slang program description compiled for the active backend.
	 *
	 * All spans are borrowed only for the duration of pipeline creation. Entry-point
	 * stages, reflected bindings, and pipeline-constant ranges form the pipeline ABI.
	 * \~chinese
	 * @brief 为活动后端编译的 Slang 源代码程序描述。
	 * 所有 span 仅在管线创建时借用。入口着色阶段、反射绑定和管线常量范围构成管线 ABI。
	 * \~
	 */
	struct SlangPipelineProgramDescriptor {
		struct Module {
			std::string name;
			std::string source;
		};

		struct EntryPoint {
			std::string name;
			Stage stage;
		};

		struct Macro {
			std::string name;
			std::string value;
		};

		enum class Optimization : std::uint8_t { None, Default, High, Max };

		enum class MatrixLayout : std::uint8_t { RowMajor, ColumnMajor };

		std::span<Module const> modules{};
		std::span<EntryPoint const> entry_points{};
		std::span<Macro const> macros{};
		std::span<std::filesystem::path const> include_paths{};
		Optimization optimization = Optimization::Default;
		MatrixLayout matrix_layout = MatrixLayout::RowMajor;
		bool enable_debug_info = false;
	};

	enum class VertexInputRate : std::uint8_t { Vertex, Instance };

	struct VertexBufferLayout {
		std::uint32_t slot = 0;
		std::uint32_t stride = 0;
		VertexInputRate input_rate = VertexInputRate::Vertex;
	};

	struct VertexAttribute {
		std::uint32_t location = 0;
		std::uint32_t slot = 0;
		std::uint32_t offset = 0;

		ResourceFlagBits format = ResourceFlagBits::Count;
	};

	struct VertexState {
		std::span<VertexBufferLayout const> buffers{};
		std::span<VertexAttribute const> attributes{};
	};

	enum class PrimitiveTopology : std::uint8_t {
		PointList,
		LineList,
		LineStrip,
		TriangleList,
		TriangleStrip
	};

	enum class IndexFormat : std::uint8_t { Uint16, Uint32 };

	struct PrimitiveState {
		PrimitiveTopology topology = PrimitiveTopology::TriangleList;

		// Required by D3D12 and WebGPU when primitive restart is used with a
		// strip topology. Must be empty for non-strip topologies.
		std::optional<IndexFormat> strip_index_format;
	};

	enum class FrontFace : std::uint8_t { CounterClockwise, Clockwise };

	enum class CullMode : std::uint8_t { None, Front, Back };

	struct DepthBiasState {
		std::int32_t constant = 0;
		float slope_scale = 0.0f;
		float clamp = 0.0f;
	};

	struct RasterizationState {
		FrontFace front_face = FrontFace::CounterClockwise;
		CullMode cull_mode = CullMode::None;
		DepthBiasState depth_bias{};
	};

	enum class CompareOperation : std::uint8_t {
		Never,
		Less,
		Equal,
		LessEqual,
		Greater,
		NotEqual,
		GreaterEqual,
		Always
	};

	enum class StencilOperation : std::uint8_t {
		Keep,
		Zero,
		Replace,
		Invert,
		IncrementClamp,
		DecrementClamp,
		IncrementWrap,
		DecrementWrap
	};

	struct StencilFaceState {
		CompareOperation compare = CompareOperation::Always;
		StencilOperation fail_operation = StencilOperation::Keep;
		StencilOperation depth_fail_operation = StencilOperation::Keep;
		StencilOperation pass_operation = StencilOperation::Keep;
	};

	struct DepthStencilState {
		ResourceFlagBits format = ResourceFlagBits::Count;

		bool depth_test_enabled = false;
		bool depth_write_enabled = false;
		CompareOperation depth_compare = CompareOperation::Always;

		bool stencil_enabled = false;
		StencilFaceState stencil_front{};
		StencilFaceState stencil_back{};
		std::uint32_t stencil_read_mask = 0xFFFFFFFFu;
		std::uint32_t stencil_write_mask = 0xFFFFFFFFu;
	};

	enum class BlendFactor : std::uint8_t {
		Zero,
		One,
		SourceColor,
		OneMinusSourceColor,
		SourceAlpha,
		OneMinusSourceAlpha,
		DestinationColor,
		OneMinusDestinationColor,
		DestinationAlpha,
		OneMinusDestinationAlpha,
		SourceAlphaSaturated,
		Constant,
		OneMinusConstant
	};

	enum class BlendOperation : std::uint8_t { Add, Subtract, ReverseSubtract, Min, Max };

	struct BlendComponent {
		BlendFactor source_factor = BlendFactor::One;
		BlendFactor destination_factor = BlendFactor::Zero;
		BlendOperation operation = BlendOperation::Add;
	};

	struct BlendState {
		BlendComponent color{};
		BlendComponent alpha{};
	};

	enum class ColorWriteMask : std::uint8_t {
		None = 0,
		Red = 1u << 0,
		Green = 1u << 1,
		Blue = 1u << 2,
		Alpha = 1u << 3,
		All = 0x0Fu
	};

	constexpr ColorWriteMask operator|(ColorWriteMask lhs, ColorWriteMask rhs) noexcept {
		return static_cast<ColorWriteMask>(
		    static_cast<std::uint8_t>(lhs) | static_cast<std::uint8_t>(rhs)
		);
	}

	constexpr ColorWriteMask operator&(ColorWriteMask lhs, ColorWriteMask rhs) noexcept {
		return static_cast<ColorWriteMask>(
		    static_cast<std::uint8_t>(lhs) & static_cast<std::uint8_t>(rhs)
		);
	}

	struct ColorTargetState {
		// Required when creating D3D12, Vulkan and WebGPU graphics pipelines.
		// OpenGL retains it for framebuffer compatibility validation.
		ResourceFlagBits format = ResourceFlagBits::Count;
		std::optional<BlendState> blend;
		ColorWriteMask write_mask = ColorWriteMask::All;
	};

	struct MultisampleState {
		ResourceFlagBits sample_count = ResourceFlagBits::Sample1;
		std::uint32_t mask = 0xFFFFFFFFu;
		bool alpha_to_coverage_enabled = false;
	};

	/**
	 * \~english
	 * @brief Complete graphics pipeline description, including program and fixed-function state.
	 * @note A mesh program uses one Mesh stage and may include Task and Fragment stages.
	 * Leave vertex inputs and strip index format empty, then record DrawMeshTasks in a rendering scope.
	 * \~chinese
	 * @brief 完整的图形管线描述，包括程序和固定功能状态。
	 * @note 网格程序含一个 Mesh 阶段，并可包含 Task 和 Fragment。将顶点输入和条带索引格式留空，在渲染作用域内录制 DrawMeshTasks。
	 * \~
	 */
	struct GraphicsPipelineDescriptor {
		SlangPipelineProgramDescriptor program{};
		VertexState vertex{};
		PrimitiveState primitive{};
		RasterizationState rasterization{};
		MultisampleState multisample{};
		std::optional<DepthStencilState> depth_stencil;
		std::span<ColorTargetState const> color_targets{};
	};

	/**
	 * \~english
	 * Compute pipeline description containing a program with a compute entry point.
	 * \~chinese
	 * 包含计算入口点程序的计算管线描述。
	 * \~
	 */
	struct ComputePipelineDescriptor {
		SlangPipelineProgramDescriptor program{};
	};

	/**
	 * \~english
	 * @brief Ray tracing program and shader table order.
	 * \~chinese
	 * @brief 光线追踪程序及着色器表顺序。
	 * \~
	 */
	struct RayTracingPipelineDescriptor {
		struct HitGroup {
			/**
			 * \~english
			 * Indices into program.entry_points.
			 * \~chinese
			 * program.entry_points 中的索引。
			 * \~
			 */
			std::optional<std::uint32_t> closest_hit;
			std::optional<std::uint32_t> any_hit;
			std::optional<std::uint32_t> intersection;
		};

		/**
		 * \~english
		 * Exactly one RayGeneration entry. Miss and Callable entries use declaration order.
		 * \~chinese
		 * 需要恰好一个 RayGeneration 入口。Miss 和 Callable 入口采用声明顺序。
		 * \~
		 */
		SlangPipelineProgramDescriptor program{};
		std::span<HitGroup const> hit_groups{};
		std::uint32_t max_recursion_depth = 1u;
		/**
		 * \~english
		 * DXR requires byte limits for shader payloads and hit attributes.
		 * \~chinese
		 * DXR 要求为着色器载荷和命中属性指定字节上限。
		 * \~
		 */
		std::uint32_t max_payload_size = 0u;
		std::uint32_t max_attribute_size = 8u;
	};

	inline constexpr std::size_t PipelineWholeBuffer = std::numeric_limits<std::size_t>::max();

	/**
	 * \~english
	 * @brief A global shader parameter or one of its nested members.
	 * \~chinese
	 * @brief 全局着色器参数或其嵌套成员。
	 * \~
	 */
	struct GlobalVariableMetadata {
		enum class Kind : std::uint8_t { ParameterBlock, Struct, Resource, Value };

		/**
		 * \~english
		 * @brief Local variable name. Only member names form paths within a parameter block.
		 * \~chinese
		 * @brief 变量在当前作用域中的名称。参数块内的路径仅由成员名组成。
		 * \~
		 */
		std::string name;
		/**
		 * \~english
		 * @brief Slang type name, using the element type for arrays and parameter blocks.
		 * \~chinese
		 * @brief Slang 类型名。数组取元素类型，参数块取其内容类型。
		 * \~
		 */
		std::string type_name;
		/**
		 * \~english
		 * @brief Direct members in declaration order.
		 * \~chinese
		 * @brief 按声明顺序排列的直接成员。
		 * \~
		 */
		std::vector<GlobalVariableMetadata> members;
		/**
		 * \~english
		 * @brief Resource type and access requirements. Empty for non-resource variables.
		 * \~chinese
		 * @brief 资源类型和访问要求。非资源变量的标志为空。
		 * \~
		 */
		ResourceFlags flags;
		/**
		 * \~english
		 * @brief Total array element count across all dimensions, or 1 for a non-array.
		 * \~chinese
		 * @brief 数组所有维度的元素总数，非数组为 1。
		 * \~
		 */
		std::uint32_t count = 1;
		/**
		 * \~english
		 * @brief Category of the variable or array element.
		 * \~chinese
		 * @brief 变量或数组元素的类别。
		 * \~
		 */
		Kind kind = Kind::Value;
	};

} // namespace fyuu_rhi::pipeline

namespace fyuu_rhi::details {
	struct ResourceGroup;
	struct ResourceGroupBuilder;
	struct Pipeline;
} // namespace fyuu_rhi::details

export namespace fyuu_rhi {
#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/**
	 * \~english
	 * @brief Keeps a set of shader bindings together so several draws can reuse them.
	 * The group holds the original resources. Its name helps you identify it in your application.
	 * \~chinese
	 * @brief 把一组着色器绑定保存在一起，方便多次绘制时复用。
	 * 资源组保留对原始资源的引用。你可以用组名在应用中区分不同的资源组。
	 * \~
	 */
	class ResourceGroup {
	private:
		plastic::FastPimpl<
		    details::ResourceGroup,
		    details::s_resource_group_storage_size,
		    details::s_resource_group_storage_alignment>
		    m_impl;

	public:
		ResourceGroup() noexcept;

		explicit ResourceGroup(details::ResourceGroup&& impl) noexcept;

		/** @brief Visits the native group together with the command graph's bindings. */
		void VisitNative(
		    execution::CommandGraphBindingPassKey const&,
		    auto const& Bind,
		    auto& bindings
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty resource group");
			}
			[&](auto const& impl, auto const& Invoke) {
				std::visit<void>(Invoke, bindings, std::as_const(impl->native));
			}(m_impl, Bind);
		}

		ResourceGroup(ResourceGroup const&) = delete;
		ResourceGroup& operator=(ResourceGroup const&) = delete;
		ResourceGroup(ResourceGroup&& other) noexcept;
		ResourceGroup& operator=(ResourceGroup&& other) noexcept;
		~ResourceGroup() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/**
		 * \~english
		 * @brief Returns the group name passed to @c Pipeline::CreateResourceGroupBuilder().
		 * \~chinese
		 * @brief 返回调用 @c Pipeline::CreateResourceGroupBuilder() 时指定的资源组名。
		 * \~
		 */
		[[nodiscard]] std::string_view GetName() const noexcept;
	};

	/**
	 * \~english
	 * @brief Matches resources to the names used in a shader.
	 * For a texture named albedo inside surface, pass @c surface.albedo to BindView().
	 * Use @c array_element to select an element of an array.
	 * Each binding retains the GPU object, so you can release the input handle after the call.
	 * \~chinese
	 * @brief 按着色器中的变量名绑定资源。
	 * 例如，纹理 albedo 位于 surface 中，就把 @c surface.albedo 传给 BindView()。
	 * 绑定数组时用 @c array_element 选择元素。绑定会保留对 GPU 对象的引用，调用后就可以释放传入的句柄。
	 * \~
	 */
	class ResourceGroupBuilder {
	private:
		plastic::FastPimpl<
		    details::ResourceGroupBuilder,
		    details::s_resource_group_builder_storage_size,
		    details::s_resource_group_builder_storage_alignment>
		    m_impl;

		/** @brief Validates the builder before visiting its binding operands. */
		void VisitNative(auto const& Bind, auto const& object, auto const&... others) {
			if (!m_impl) {
				throw std::logic_error("Cannot bind resources to an empty resource group builder");
			}
			[&](auto& impl, auto const& target) {
				if (std::holds_alternative<DummyResourceGroupBuilder>(impl->native)) {
					return;
				}
				details::ResourceGroupBindingPassKey key;
				target.VisitNative(key, Bind, impl->native, others...);
			}(m_impl, object);
		}

	public:
		ResourceGroupBuilder() noexcept;
		explicit ResourceGroupBuilder(details::ResourceGroupBuilder&& impl) noexcept;
		ResourceGroupBuilder(ResourceGroupBuilder const&) = delete;
		ResourceGroupBuilder& operator=(ResourceGroupBuilder const&) = delete;
		ResourceGroupBuilder(ResourceGroupBuilder&&) noexcept;
		ResourceGroupBuilder& operator=(ResourceGroupBuilder&&) noexcept;
		~ResourceGroupBuilder() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/** @brief Binds a buffer range in bytes, defaulting to the remaining bytes. */
		void BindBuffer(
		    std::string_view path,
		    Resource const& buffer,
		    std::size_t offset = 0,
		    std::size_t size = pipeline::PipelineWholeBuffer,
		    std::uint32_t array_element = 0
		);

		/** @brief Retains the view and its underlying resource. */
		void BindView(std::string_view path, View const& view, std::uint32_t array_element = 0);

		/** @brief Binds an independent sampler. */
		void BindSampler(
		    std::string_view path,
		    Sampler const& sampler,
		    std::uint32_t array_element = 0
		);

		/** @brief Binds a view and sampler to one combined shader declaration. */
		void BindCombined(
		    std::string_view path,
		    View const& view,
		    Sampler const& sampler,
		    std::uint32_t array_element = 0
		);

		/** @brief Binds a top-level acceleration structure for shader traversal. */
		void BindAccelerationStructure(
		    std::string_view path,
		    Resource const& structure,
		    std::uint32_t array_element = 0
		);

		/** @brief Transfers all bound resources to an immutable group and empties the builder. */
		[[nodiscard]] ResourceGroup Build();
	};

	/**
	 * \~english
	 * @brief Move-only graphics, compute or ray tracing pipeline.
	 * \~chinese
	 * @brief 图形、计算或光线追踪管线，仅可移动。
	 * \~
	 */
	class Pipeline {
	private:
		plastic::FastPimpl<
		    details::Pipeline,
		    details::s_pipeline_storage_size,
		    details::s_pipeline_storage_alignment>
		    m_impl;

	public:
		Pipeline() noexcept;

		explicit Pipeline(details::Pipeline&& impl) noexcept;

		/** @brief Visits the native pipeline together with the command graph's bindings. */
		void VisitNative(
		    execution::CommandGraphBindingPassKey const&,
		    auto const& Bind,
		    auto& bindings
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty pipeline");
			}
			[&](auto const& impl, auto const& Invoke) {
				std::visit<void>(Invoke, bindings, std::as_const(impl->native));
			}(m_impl, Bind);
		}

		Pipeline(Pipeline const&) = delete;
		Pipeline& operator=(Pipeline const&) = delete;
		Pipeline(Pipeline&& other) noexcept;
		Pipeline& operator=(Pipeline&& other) noexcept;
		~Pipeline() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/**
		 * \~english
		 * @brief Lists the shader's global parameters and their members.
		 * Follow member names to find a binding path. The list excludes entry point parameters.
		 * @return A tree you can keep after releasing the pipeline.
		 * \~chinese
		 * @brief 列出着色器的全局参数和它们的成员。
		 * 沿成员名逐层查找，就能得到绑定路径。入口点参数不在这份列表中。
		 * @return 即使释放管线，仍可继续使用返回的变量树。
		 * \~
		 */
		[[nodiscard]] std::vector<pipeline::GlobalVariableMetadata> GetGlobalVariables() const;

		/**
		 * \~english
		 * @brief Creates a builder with a caller-defined name independent of Slang variable names.
		 * @note The builder owns a copy of @p name.
		 * @throws std::logic_error if the pipeline is empty.
		 * @throws std::invalid_argument if @p name is empty on a native pipeline.
		 * \~chinese
		 * @brief 使用调用方自定义的资源组名创建构建器，组名与 Slang 变量名相互独立。
		 * @note 构建器保存组名 @p name 的副本。
		 * @throws std::logic_error 管线为空。
		 * @throws std::invalid_argument 原生管线的资源组名 @p name 为空。
		 * \~
		 */
		[[nodiscard]] ResourceGroupBuilder CreateResourceGroupBuilder(std::string_view name);
	};
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

} // namespace fyuu_rhi
