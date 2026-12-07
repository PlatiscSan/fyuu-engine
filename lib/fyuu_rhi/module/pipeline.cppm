module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>
#include <string>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <optional>
#include <variant>

#include <filesystem>

#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:pipeline;
import plastic;
import :native_operations;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :view;
import :sampler;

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

		enum class Optimization : std::uint8_t {
			None,
			Default,
			High,
			Max
		};

		enum class MatrixLayout : std::uint8_t {
			RowMajor,
			ColumnMajor
		};

		std::span<Module const> modules{};
		std::span<EntryPoint const> entry_points{};
		std::span<Macro const> macros{};
		std::span<std::filesystem::path const> include_paths{};
		Optimization optimization = Optimization::Default;
		MatrixLayout matrix_layout = MatrixLayout::RowMajor;
		bool enable_debug_info = false;
	};

	enum class VertexInputRate : std::uint8_t {
		Vertex,
		Instance
	};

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

	enum class IndexFormat : std::uint8_t {
		Uint16,
		Uint32
	};

	struct PrimitiveState {
		PrimitiveTopology topology = PrimitiveTopology::TriangleList;

		// Required by D3D12 and WebGPU when primitive restart is used with a
		// strip topology. Must be empty for non-strip topologies.
		std::optional<IndexFormat> strip_index_format;
	};

	enum class FrontFace : std::uint8_t {
		CounterClockwise,
		Clockwise
	};

	enum class CullMode : std::uint8_t {
		None,
		Front,
		Back
	};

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

	enum class BlendOperation : std::uint8_t {
		Add,
		Subtract,
		ReverseSubtract,
		Min,
		Max
	};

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
	 * @brief One value supplied while materializing an immutable resource group.
	 *
	 * The factories borrow their arguments only during resource-group creation.
	 * FromBuffer records a base byte offset and range; BindResourceGroup may add a
	 * per-submission offset without rebuilding the public resource group.
	 * \~chinese
	 * @brief 生成不可变资源组时提供的一项绑定值。
	 * 工厂仅在资源组创建时借用参数。FromBuffer 记录基础字节偏移和范围，BindResourceGroup 可添加逐次提交的偏移，无需重建公开资源组。
	 * \~
	 */
	class BindingValue {
	private:
		struct BufferBinding {
			Resource const* buffer;
			std::size_t offset = 0;
			std::size_t size = PipelineWholeBuffer;
		};

		using ViewBinding = View const*;
		using SamplerBinding = Sampler const*;

		struct AccelerationStructureBinding {
			Resource const* structure;
		};

		struct CombinedBinding {
			View const* view;
			Sampler const* sampler;
		};

		using Value = std::variant<BufferBinding, ViewBinding, SamplerBinding, CombinedBinding,
		    AccelerationStructureBinding>;
		Value m_value;

		template <class T>
		explicit BindingValue(T&& value) noexcept
			: m_value(std::forward<T>(value)) {

		}

	public:
		static BindingValue FromBuffer(
			Resource const& buffer,
			std::size_t offset = 0,
			std::size_t size = PipelineWholeBuffer
		) noexcept {
			return BindingValue(BufferBinding{ &buffer, offset, size });
		}

		static BindingValue FromView(View const& view) noexcept {
			return BindingValue(ViewBinding{ &view });
		}

		/**
		 * \~english
		 * Binds a top-level acceleration structure for shader traversal.
		 * \~chinese
		 * 绑定供着色器遍历的顶层加速结构。
		 * \~
		 */
		static BindingValue FromAccelerationStructure(Resource const& structure) noexcept {
			return BindingValue(AccelerationStructureBinding{&structure});
		}

		Resource const* BoundAccelerationStructure() const noexcept {
			auto const* binding = std::get_if<AccelerationStructureBinding>(&m_value);
			return binding ? binding->structure : nullptr;
		}

		/**
		 * \~english
		 * Binds a sampler declared independently from its sampled texture.
		 * \~chinese
		 * 绑定与采样纹理分别声明的采样器。
		 * \~
		 */
		static BindingValue FromSampler(Sampler const& sampler) noexcept {
			return BindingValue(SamplerBinding{ &sampler });
		}

		/**
		 * \~english
		 * Binds one logical combined texture/sampler declaration. Backends whose
		 * native ABI separates them materialize two adjacent native bindings.
		 * \~chinese
		 * 绑定一个逻辑组合纹理采样器。原生 ABI 将其分开的后端会创建两个相邻的原生绑定。
		 * \~
		 */
		static BindingValue FromCombined(
			View const& view,
			Sampler const& sampler
		) noexcept {
			return BindingValue(CombinedBinding{ &view, &sampler });
		}

		Resource const* Buffer() const noexcept {
			if (auto const* binding = std::get_if<BufferBinding>(&m_value)) {
				return binding->buffer;
			}
			return nullptr;
		}

		View const* BoundView() const noexcept {
			if (auto const* binding = std::get_if<ViewBinding>(&m_value)) {
				return *binding;
			}
			if (auto const* binding = std::get_if<CombinedBinding>(&m_value)) {
				return binding->view;
			}
			return nullptr;
		}

		Sampler const* BoundSampler() const noexcept {
			if (auto const* binding = std::get_if<SamplerBinding>(&m_value)) {
				return *binding;
			}
			if (auto const* binding = std::get_if<CombinedBinding>(&m_value)) {
				return binding->sampler;
			}
			return nullptr;
		}

		std::size_t Offset() const noexcept {
			auto binding = std::get_if<BufferBinding>(&m_value);
			return binding ? binding->offset : 0;
		}

		std::size_t Size() const noexcept {
			auto binding = std::get_if<BufferBinding>(&m_value);
			return binding ? binding->size : PipelineWholeBuffer;
		}
	};

	/**
	 * \~english
	 * Supplies one array element of one reflected slot in a pipeline space.
	 * \~chinese
	 * 提供管线空间中某个反射槽位的一个数组元素。
	 * \~
	 */
	struct ResourceBinding {
		std::uint32_t slot = 0;
		std::uint32_t array_element = 0;
		BindingValue value;
	};

	struct BindingMetadata {
		ResourceFlags flags;
		std::uint32_t slot = 0;
		std::uint32_t space = 0;
		std::uint32_t count = 1;
		/**
		 * \~english
		 * Native binding index of the sampler half of a combined texture/sampler
		 * binding, as the target's own layout reports it. It equals @c slot when
		 * that layout does not distinguish the two halves, which is the case for
		 * every target whose native ABI has no combined sampler.
		 * \~chinese
		 * 目标布局报告的组合纹理采样器中采样器部分的原生绑定索引。如果布局不区分两部分，该值等于 @c slot。原生 ABI 不提供组合采样器的目标均采用此规则。
		 * \~
		 */
		std::uint32_t sampler_slot = 0;
	};

} // namespace fyuu_rhi::pipeline

export namespace fyuu_rhi {
	// A resource group is created for one pipeline space and is immutable after
	// creation. BindingValue borrows the uniquely owned objects only while the
	// group is being created. Each backend implementation must retain whatever
	// native ownership its materialized descriptors require.
	/**
	 * \~english
	 * @brief Move-only immutable materialization of one reflected pipeline space.
	 *
	 * Create it from the Pipeline that defines the ABI. At recording time bind it
	 * to the same space and optionally provide additional buffer offsets.
	 * \~chinese
	 * @brief 一个反射管线空间的不可变原生资源组，仅可移动。
	 * 使用定义 ABI 的 Pipeline 创建该资源组。录制命令时绑定到同一个空间，并可提供额外的缓冲区偏移。
	 * \~
	 */
	class PipelineResourceGroup {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct PipelineResourceGroupImplementation, 160u>;

	private:
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    d3d12::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    metal::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    vulkan::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    opengl::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    webgpu::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
		ImplementationStorage m_impl;

	public:
		PipelineResourceGroup() noexcept;

		explicit PipelineResourceGroup(ImplementationStorage&& impl) noexcept;

		PipelineResourceGroup(PipelineResourceGroup const&) = delete;
		PipelineResourceGroup& operator=(PipelineResourceGroup const&) = delete;
		PipelineResourceGroup(PipelineResourceGroup&& other) noexcept;
		PipelineResourceGroup& operator=(PipelineResourceGroup&& other) noexcept;
		~PipelineResourceGroup() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/**
		 * \~english
		 * Returns the logical shader space/set supplied at creation.
		 * \~chinese
		 * 返回创建时提供的逻辑着色器空间或描述符集。
		 * \~
		 */
		std::uint32_t Space() const noexcept;

	};

	/**
	 * \~english
	 * @brief Move-only graphics or compute pipeline and its reflected binding ABI.
	 * \~chinese
	 * @brief 图形或计算管线及其反射绑定 ABI，仅可移动。
	 * \~
	 */
	class Pipeline {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct PipelineImplementation, 448u>;

	private:
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    d3d12::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    metal::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    vulkan::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    opengl::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    webgpu::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
		ImplementationStorage m_impl;

	public:
		Pipeline() noexcept;

		explicit Pipeline(ImplementationStorage&& impl) noexcept;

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
		 * @brief Snapshot of the reflected binding layout, one entry per logical slot.
		 *
		 * A caller that pins its bindings already knows the slots. A caller that lets the shader
		 * place them - a declaration with neither a Vulkan binding nor a D3D register - reads them
		 * from here instead of assuming them: the entries are the ones a resource group is
		 * validated against, so a slot taken from this list always binds, and the number is the
		 * dense per-space sequence the shader's own target assigns in declaration order.
		 * \~chinese
		 * @brief 反射绑定布局的快照，每个逻辑槽位对应一项。
		 * 显式指定绑定的调用方已知槽位。声明既未指定 Vulkan 绑定也未指定 D3D 寄存器时，从此处读取编译后的槽位。资源组按这些项校验，槽位号是着色器编译目标按声明顺序在各空间内分配的连续编号。
		 * \~
		 */
		std::vector<pipeline::BindingMetadata> Bindings() const;

		/**
		 * \~english
		 * @brief Materializes every declared binding in one shader space.
		 * @param space Logical register space / descriptor set.
		 * @param bindings Values for every required slot and array element in space.
		 * \~chinese
		 * @brief 为一个着色器空间生成全部已声明的绑定。
		 * @param space 逻辑寄存器空间或描述符集。
		 * @param bindings space 中每个必需槽位和数组元素的值。
		 * \~
		 */
		PipelineResourceGroup CreatePipelineResourceGroup(
			std::uint32_t space,
			std::span<pipeline::ResourceBinding const> bindings
		);
	};

}
