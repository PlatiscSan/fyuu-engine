module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <cstdint>
#include <initializer_list>
#include <type_traits>

#include <array>

#include <variant>

#include <span>

#include <bit>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:resource;
import plastic;
import :native_operations;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :view;

export namespace fyuu_rhi {
	/**
	 * \~english
	 * @brief Orthogonal creation capabilities for buffers, textures, and views.
	 *
	 * A resource must declare every operation it will participate in. Select one
	 * memory policy, one texture dimension for textures, one sample count, and one
	 * format where required. View flags describe which views may be created later.
	 * \~chinese
	 * @brief 用于缓冲区、纹理和视图的独立创建能力标志。
	 * 资源须声明它会参与的所有操作。内存策略、纹理维度、采样数和所需格式各选择一项。视图标志指定以后可创建的视图。
	 * \~
	 */
	enum class ResourceFlagBits : std::uint32_t {
		CopySRC,
		CopyDST,

		UniformTexelBuffer,
		StorageTexelBuffer,
		UniformBuffer,
		StorageBuffer,
		IndexBuffer,
		VertexBuffer,
		IndirectBuffer,

		TextureBinding,
		SamplerBinding,
		StorageBinding,
		RenderAttachment,
		TransientAttachment,
		StorageAttachment,

		Texture1D,
		Texture2D,
		Texture3D,

		TextureView1D,
		TextureView2D,
		TextureView2DArray,
		TextureViewCube,
		TextureViewCubeArray,
		TextureView3D,

		TextureViewAspectAll,
		TextureViewAspectStencilOnly,
		TextureViewAspectDepthOnly,

		TextureViewAspectPlane0Only,
		TextureViewAspectPlane1Only,
		TextureViewAspectPlane2Only,

		UndedicatedAllocation,
		DedicatedAllocation,

		AllocationWithinBudget,
		AllocationAtUpperAddress,
		AllocationAliasAllowed,

		MinOffsetAllocation,
		BestFitAllocation,
		FirstFitAllocation,

		DeviceLocal,
		HostVisible,
		DeviceReadback,

		Sample1,
		Sample2,
		Sample4,
		Sample8,
		Sample16,
		Sample32,
		Sample64,

		// 8-bit per component
		R8Unorm,
		R8Snorm,
		R8Uint,
		R8Sint,

		// 16-bit per component (2-channel)
		R8G8Unorm,
		R8G8Snorm,
		R8G8Uint,
		R8G8Sint,

		// 32-bit per component (4-channel)
		R8G8B8A8Unorm,
		R8G8B8A8Snorm,
		R8G8B8A8Uint,
		R8G8B8A8Sint,
		R8G8B8A8Srgb,
		B8G8R8A8Srgb,

		// 16-bit per component (1-channel)
		R16Unorm,
		R16Snorm,
		R16Uint,
		R16Sint,
		R16Float,

		// 16-bit per component (2-channel)
		R16G16Unorm,
		R16G16Snorm,
		R16G16Uint,
		R16G16Sint,
		R16G16Float,

		// 16-bit per component (4-channel)
		R16G16B16A16Unorm,
		R16G16B16A16Snorm,
		R16G16B16A16Uint,
		R16G16B16A16Sint,
		R16G16B16A16Float,

		// 32-bit per component (1-channel)
		R32Uint,
		R32Sint,
		R32Float,

		// 32-bit per component (2-channel)
		R32G32Uint,
		R32G32Sint,
		R32G32Float,

		// 32-bit per component (4-channel)
		R32G32B32A32Uint,
		R32G32B32A32Sint,
		R32G32B32A32Float,

		// Packed formats
		R10G10B10A2Unorm, // DXGI_R10G10B10A2_UNORM → Vulkan A2R10G10B10_UNORM_PACK32
		R10G10B10A2Uint,
		R11G11B10Float,    // DXGI_R11G11B10_FLOAT → Vulkan B10G11R11_UFLOAT_PACK32
		R9G9B9E5SharedExp, // DXGI_R9G9B9E5_SHAREDEXP → Vulkan E5B9G9R9_UFLOAT_PACK32

		// Depth/stencil
		D16Unorm,
		D24UnormS8Uint,
		D32Float,
		D32FloatS8X24Uint,

		// BC compressed formats
		Bc1Unorm,     // BC1_UNORM (RGBA, 1-bit alpha)
		Bc1UnormSrgb, // BC1_UNORM_SRGB
		Bc2Unorm,
		Bc2UnormSrgb,
		Bc3Unorm,
		Bc3UnormSrgb,
		Bc4Unorm,
		Bc4Snorm,
		Bc5Unorm,
		Bc5Snorm,
		Bc6HUfloat, // BC6H_UF16
		Bc6HSfloat, // BC6H_SF16
		Bc7Unorm,
		Bc7UnormSrgb,

		/**
		 * \~english
		 * @brief Three 32-bit floating-point vertex components (12 bytes).
		 * @note Vertex-input format only; texture and typed-view support is not implied.
		 * \~chinese
		 * @brief 三个 32 位浮点顶点分量，共 12 字节。
		 * @note 仅定义顶点输入格式，无需支持相同格式的纹理或类型化视图。
		 * \~
		 */
		R32G32B32Float,
		AccelerationStructureInput,
		AccelerationStructureScratch,
		AccelerationStructure,

		Count
	};

	/**
	 * \~english
	 * @brief Value-type resource creation flags. Concurrent mutation requires external synchronization.
	 * \~chinese
	 * @brief 值类型的资源创建标志。并发修改需要外部同步。
	 * \~
	 */
	class ResourceFlags {
		static constexpr std::size_t kBitsPerWord = sizeof(std::size_t) * 8u;
		static constexpr std::size_t kFlagCount = static_cast<std::size_t>(ResourceFlagBits::Count);
		static constexpr std::size_t kWordCount = (kFlagCount + kBitsPerWord - 1u) / kBitsPerWord;
		std::array<std::size_t, kWordCount> m_bits{};

		static constexpr std::size_t Index(ResourceFlagBits flag) {
			auto const index = static_cast<std::size_t>(flag);
			if (index >= kFlagCount) {
				throw std::out_of_range("Invalid resource flag");
			}
			return index;
		}

	public:
		ResourceFlags() noexcept = default;
		explicit constexpr ResourceFlags(ResourceFlagBits flag) {
			Add(flag);
		}
		constexpr ResourceFlags(std::initializer_list<ResourceFlagBits> flags) {
			for (auto flag : flags) {
				Add(flag);
			}
		}

		/**
		 * \~english
		 * Adds one creation flag.
		 * \~chinese
		 * 添加一项创建标志。
		 * \~
		 */
		constexpr void Add(ResourceFlagBits flag) {
			auto const index = Index(flag);
			auto const mask = std::size_t{1} << (index % kBitsPerWord);
			m_bits[index / kBitsPerWord] |= mask;
		}

		/**
		 * \~english
		 * Removes one creation flag.
		 * \~chinese
		 * 移除一项创建标志。
		 * \~
		 */
		constexpr void Remove(ResourceFlagBits flag) {
			auto const index = Index(flag);
			m_bits[index / kBitsPerWord] &= ~(std::size_t{1} << (index % kBitsPerWord));
		}

		/**
		 * \~english
		 * Tests one creation flag.
		 * \~chinese
		 * 测试一项创建标志是否已设置。
		 * \~
		 */
		constexpr bool Contains(ResourceFlagBits flag) const {
			auto const index = Index(flag);
			return (m_bits[index / kBitsPerWord] & (std::size_t{1} << (index % kBitsPerWord))) !=
			    0u;
		}

		/**
		 * \~english
		 * Counts the set flags.
		 * \~chinese
		 * 统计已设置的标志数。
		 * \~
		 */
		constexpr std::size_t Count() const noexcept {
			std::size_t count = 0u;
			for (auto word : m_bits) {
				count += std::popcount(word);
			}
			return count;
		}

		/**
		 * \~english
		 * Tests whether no creation flags are set.
		 * \~chinese
		 * 检查是否未设置任何创建标志。
		 * \~
		 */
		constexpr bool Empty() const noexcept {
			for (auto word : m_bits) {
				if (word != 0u) {
					return false;
				}
			}
			return true;
		}

		/**
		 * \~english
		 * Tests whether an inclusive flag range contains more than one set flag.
		 * \~chinese
		 * 检查包含两端的标志区间内是否有多个标志已设置。
		 * \~
		 */
		constexpr bool HasMultipleInRange(ResourceFlagBits from, ResourceFlagBits to) const {
			auto const first = Index(from);
			auto const last = Index(to);
			if (first > last) {
				throw std::invalid_argument("Invalid resource flag range");
			}
			std::size_t count = 0u;
			for (auto index = first; index <= last; ++index) {
				if (Contains(static_cast<ResourceFlagBits>(index)) && ++count > 1u) {
					return true;
				}
			}
			return false;
		}

		/**
		 * \~english
		 * Returns the packed words used by shader interface serialization and hashing.
		 * \~chinese
		 * 返回用于着色器接口序列化和哈希的打包字。
		 * \~
		 */
		constexpr auto const& Words() const noexcept {
			return m_bits;
		}

		/**
		 * \~english
		 * Constructs flags from packed words, rejecting unknown bits.
		 * \~chinese
		 * 从打包字构造标志，拒绝未知位。
		 * \~
		 */
		explicit constexpr ResourceFlags(std::array<std::size_t, kWordCount> const& words) :
		    m_bits([&] {
			    constexpr auto trailing_bits = kFlagCount % kBitsPerWord;
			    if constexpr (trailing_bits != 0u) {
				    if ((words.back() >> trailing_bits) != 0u) {
					    throw std::invalid_argument(
					        "Unknown resource flags in serialized interface"
					    );
				    }
			    }
			    return words;
		    }()) {
		}
	};

	/**
	 * \~english
	 * @brief Linear color used for attachment clearing, not creation-time initialization.
	 * \~chinese
	 * @brief 用于附件清除的线性颜色。创建时不据此初始化。
	 * \~
	 */
	struct ColorClearValue {
		float red = 0.0f;
		float green = 0.0f;
		float blue = 0.0f;
		float alpha = 0.0f;
	};

	/**
	 * \~english
	 * @brief Default depth and stencil values; depth lies in [0, 1], stencil in [0, 255].
	 * \~chinese
	 * @brief 默认深度和模板值。深度范围为 [0, 1]，模板范围为 [0, 255]。
	 * \~
	 */
	struct DepthStencilClearValue {
		float depth = 1.0f;
		std::uint32_t stencil = 0u;
	};

	/**
	 * \~english
	 * @brief Attachment default clear value shared by every backend.
	 * @note Monostate selects transparent black for color attachments or depth 1,
	 * stencil 0 for depth attachments. Non-attachments must use monostate.
	 * Creation does not initialize contents. Actual clearing occurs only when
	 * a rendering command requests it; native fast-clear hints are optional.
	 * \~chinese
	 * @brief 各后端共用的附件默认清除值。
	 * @note monostate 为颜色附件选择透明黑色，为深度附件选择深度 1、模板 0。非附件须使用 monostate。创建时不初始化内容，渲染命令请求清除时才执行清除。后端可使用原生快速清除提示。
	 * \~
	 */
	using TextureClearValue = std::variant<std::monostate, ColorClearValue, DepthStencilClearValue>;

	/**
	 * \~english
	 * Byte interval within a buffer.
	 * \~chinese
	 * 缓冲区中的字节区间。
	 * \~
	 */
	struct ResourceDataRange {
		std::size_t offset = 0u;
		std::size_t size = 0u;
	};

	/**
	 * \~english
	 * Immutable dimensions recorded for a texture resource.
	 * \~chinese
	 * 纹理资源记录的不可变尺寸。
	 * \~
	 */
	struct ResourceTextureExtent {
		std::uint32_t width = 0u;
		std::uint32_t height = 0u;
		std::uint32_t depth_or_array_layers = 0u;
		std::uint32_t mip_levels = 0u;
	};

	class ResourceMapScope;

	/**
	 * \~english
	 * @brief Buffer layout used by buffer-to-texture and texture-to-buffer copies.
	 * @note offset must be a multiple of OffsetAlignment; non-zero bytes_per_row must
	 * be a multiple of RowPitchAlignment. Format block size and copy bounds still apply.
	 * \~chinese
	 * @brief 缓冲区与纹理之间复制时采用的缓冲区布局。
	 * @note offset 须为 OffsetAlignment 的倍数，非零 bytes_per_row 须为 RowPitchAlignment 的倍数。仍须满足格式块大小和复制边界要求。
	 * \~
	 */
	struct TextureDataLayout {
		/**
		 * \~english
		 * @brief Portable byte alignment required for each buffer-to-texture or texture-to-buffer row pitch.
		 * \~chinese
		 * @brief 缓冲区与纹理之间复制时，每行步长所需的跨后端字节对齐。
		 * \~
		 */
		static constexpr std::uint32_t RowPitchAlignment = 256u;
		/**
		 * \~english
		 * @brief Portable byte alignment required for the start of a texture copy footprint in a buffer.
		 * \~chinese
		 * @brief 缓冲区中的纹理复制布局起始位置所需的跨后端字节对齐。
		 * \~
		 */
		static constexpr std::size_t OffsetAlignment = 512u;

		std::size_t offset = 0u;
		std::uint32_t bytes_per_row = 0u;
		std::uint32_t rows_per_image = 0u;
	};

	/**
	 * \~english
	 * Texture subresource and texel box used by copy commands.
	 * \~chinese
	 * 复制命令使用的纹理子资源和纹素区域。
	 * \~
	 */
	struct TextureRegion {
		std::uint32_t mip_level = 0u;
		std::uint32_t base_array_layer = 0u;
		std::uint32_t array_layer_count = 1u;
		std::uint32_t offset_x = 0u;
		std::uint32_t offset_y = 0u;
		std::uint32_t offset_z = 0u;
		std::uint32_t width = 0u;
		std::uint32_t height = 0u;
		std::uint32_t depth = 1u;
	};

	/**
	 * \~english
	 * @brief Move-only owner of either a buffer or texture.
	 *
	 * Resources create their own views so backend and logical-device identity can
	 * be validated without exposing native handles. During command execution a
	 * Resource is moved into CommandGraphBindings and returned at completion.
	 * \~chinese
	 * @brief 持有缓冲区或纹理，仅可移动。
	 * 资源创建自己的视图，以便校验后端和逻辑设备身份，无需公开原生句柄。执行命令时，Resource 移入 CommandGraphBindings，完成时归还。
	 * \~
	 */
	class Resource {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct ResourceImplementation, 256u>;
		/**
		 * \~english
		 * @brief Portable byte alignment required for Map offsets on every backend.
		 * \~chinese
		 * @brief 各后端通用的 Map 偏移字节对齐要求。
		 * \~
		 */
		static constexpr std::size_t MapOffsetAlignment = 8u;
		/**
		 * \~english
		 * @brief Portable byte alignment required for resolved non-empty Map lengths on every backend.
		 * \~chinese
		 * @brief 各后端通用的 Map 实际非空长度的字节对齐要求。
		 * \~
		 */
		static constexpr std::size_t MapSizeAlignment = 4u;

	private:
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    d3d12::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    metal::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    vulkan::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    opengl::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    webgpu::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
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
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes same-device BLAS validation and native instance packing for TLAS creation.
		 * @note Native acceleration addresses are not public resource data; only this creation
		 * function may read them, after checking the BLAS type and logical device.
		 * \~chinese
		 * @brief 授权 TLAS 创建函数校验同一设备的 BLAS 并打包原生实例。
		 * @note 原生加速结构地址属于内部资源数据。只有此创建函数可在确认 BLAS 类型和逻辑设备之后读取地址。
		 * \~
		 */
		friend AccelerationStructureBuildResources CreateTopLevelAccelerationStructure(
		    d3d12::LogicalDevice*, std::span<AccelerationStructureInstance const>
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes same-device BLAS validation and native instance packing for TLAS creation.
		 * @note Native acceleration addresses are not public resource data; only this creation
		 * function may read them, after checking the BLAS type and logical device.
		 * \~chinese
		 * @brief 授权 TLAS 创建函数校验同一设备的 BLAS 并打包原生实例。
		 * @note 原生加速结构地址属于内部资源数据。只有此创建函数可在确认 BLAS 类型和逻辑设备之后读取地址。
		 * \~
		 */
		friend AccelerationStructureBuildResources CreateTopLevelAccelerationStructure(
		    vulkan::LogicalDevice*, std::span<AccelerationStructureInstance const>
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)

		ImplementationStorage m_impl;

	public:
		Resource() noexcept;

		explicit Resource(ImplementationStorage&& impl) noexcept;

		Resource(Resource const&) = delete;
		Resource& operator=(Resource const&) = delete;
		Resource(Resource&& other) noexcept;
		Resource& operator=(Resource&& other) noexcept;
		~Resource() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/**
		 * \~english
		 * Creates a typed view over the byte range [offset, offset + range).
		 * \~chinese
		 * 为字节区间 [offset, offset + range) 创建类型化视图。
		 * \~
		 */
		View CreateBufferView(std::size_t offset, std::size_t range, ResourceFlags const& flags);

		/**
		 * \~english
		 * Creates a view over the selected mip and array-layer ranges.
		 * \~chinese
		 * 为选定的 mip 和数组层范围创建视图。
		 * \~
		 */
		View CreateTextureView(
		    std::size_t base_mip_lvl,
		    std::size_t mip_lvl_cnt,
		    std::size_t base_arr_layer,
		    std::size_t arr_layer_cnt,
		    ResourceFlags const& flags
		);

		/**
		 * \~english
		 * Returns the byte size; calling this on a texture is an error.
		 * \~chinese
		 * 返回字节数。对纹理调用会报错。
		 * \~
		 */
		std::size_t GetBufferSize() const;

		/**
		 * \~english
		 * Returns the immutable creation flags.
		 * \~chinese
		 * 返回不可变的创建标志。
		 * \~
		 */
		ResourceFlags GetFlags() const noexcept;

		/**
		 * \~english
		 * Returns texture dimensions; calling this on a buffer is an error.
		 * \~chinese
		 * 返回纹理尺寸。对缓冲区调用会报错。
		 * \~
		 */
		ResourceTextureExtent GetTextureExtent() const;

		/**
		 * \~english
		 * @brief Maps a host-visible or readback buffer interval.
		 *
		 * DeviceReadback mappings expose Read(), while HostVisible mappings expose
		 * Write(). GPU work using the interval must already be complete. Textures
		 * must first be copied into a buffer. The returned scope owns the mapping
		 * and automatically unmaps it on destruction.
		 * @note offset must be a multiple of MapOffsetAlignment. A zero size selects the
		 * remaining bytes; the resolved size must be non-zero and a multiple of MapSizeAlignment.
		 * @throws std::invalid_argument if the interval violates these portable alignment requirements.
		 * @note Keep this Resource alive and do not move it while the mapping is active.
		 * \~chinese
		 * @brief 映射主机可见或回读缓冲区的一个区间。
		 * DeviceReadback 映射提供 Read()，HostVisible 映射提供 Write()。使用此区间的 GPU 工作须已完成。纹理须先复制到缓冲区。返回的作用域对象持有映射，并在析构时自动解除映射。
		 * @note offset 须为 MapOffsetAlignment 的倍数。大小为零时选择剩余字节，实际大小须非零且为 MapSizeAlignment 的倍数。
		 * @throws std::invalid_argument 区间不符合跨后端的对齐要求。
		 * @note 映射有效期间须保持此 Resource 存活且不移动。
		 * \~
		 */
		ResourceMapScope Map(ResourceDataRange range);
	};

	/**
	 * \~english
	 * @brief Scoped buffer mapping; its Resource must remain alive and unmoved until unmapping.
	 * \~chinese
	 * @brief 带作用域的缓冲区映射。解除映射前，其 Resource 须存活且不能移动。
	 * \~
	 */
	class ResourceMapScope {
	private:
		void* m_context = nullptr;
		std::byte* m_data = nullptr;
		std::size_t m_offset = 0u;
		std::size_t m_size = 0u;
		bool m_writable = false;
		void (*m_Unmap)(void*, ResourceDataRange, bool) noexcept = nullptr;

		/**
		 * \~english
		 * @brief Allows Resource::Map to pair a validated mapping with its unique unmap obligation.
		 * @note The resource validates host access, range and alignment before mapping; a public
		 * raw-pointer constructor would allow fabricated scopes and duplicate unmapping.
		 * \~chinese
		 * @brief 允许 Resource::Map 将经过校验的映射与唯一的解除映射责任关联。
		 * @note 资源在映射前校验主机访问、范围和对齐。限制构造权限以防止伪造映射或重复解除。
		 * \~
		 */
		friend ResourceMapScope Resource::Map(ResourceDataRange range);

		ResourceMapScope(
		    void* context,
		    std::byte* data,
		    std::size_t offset,
		    std::size_t size,
		    bool writable,
		    void (*Unmap)(void*, ResourceDataRange, bool) noexcept
		) noexcept :
		    m_context(context), m_data(data), m_offset(offset), m_size(size), m_writable(writable),
		    m_Unmap(Unmap) {
		}

	public:
		ResourceMapScope(ResourceMapScope const&) = delete;
		ResourceMapScope& operator=(ResourceMapScope const&) = delete;

		ResourceMapScope(ResourceMapScope&& other) noexcept;
		ResourceMapScope& operator=(ResourceMapScope&& other) noexcept;

		~ResourceMapScope() noexcept;

		/**
		 * \~english
		 * Ends the mapping immediately. Calling Reset() again has no effect.
		 * \~chinese
		 * 立即解除映射。再次调用 Reset() 没有效果。
		 * \~
		 */
		void Reset() noexcept;

		/**
		 * \~english
		 * Returns a read-only view of the mapped byte interval.
		 * \~chinese
		 * 返回映射字节区间的只读视图。
		 * \~
		 */
		std::span<std::byte const> Read() noexcept {
			return {m_data, m_size};
		}

		/**
		 * \~english
		 * @brief Copies bytes into the mapped interval.
		 * @param data Bytes copied to the beginning of the mapped interval.
		 * @throws std::logic_error if the resource was not created as HostVisible.
		 * @throws std::out_of_range if @p data is larger than the mapped interval.
		 * \~chinese
		 * @brief 将字节复制到映射区间。
		 * @param data 复制到映射区间起始位置的字节。
		 * @throws std::logic_error 资源创建时未指定 HostVisible。
		 * @throws std::out_of_range @p data 大于映射区间。
		 * \~
		 */
		void Write(std::span<std::byte const> data);
	};

	/**
	 * \~english
	 * @brief Instance of a triangle BLAS with a row-major 3x4 transform.
	 * \~chinese
	 * @brief 使用行主序 3×4 变换矩阵的三角形 BLAS 实例。
	 * \~
	 */
	struct AccelerationStructureInstance {
		Resource const* bottom_level = nullptr;
		float transform[12]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
		std::uint32_t instance_id = 0u;
		std::uint32_t hit_group_offset = 0u;
		std::uint8_t mask = 0xffu;
	};

	/**
	 * \~english
	 * @brief Resources used by an acceleration structure build.
	 * @note Supply a separate packed float3 vertex buffer for BLAS input.
	 * \~chinese
	 * @brief 构建加速结构所用的资源。
	 * @note BLAS 输入使用单独的紧密排列 float3 顶点缓冲区。
	 * \~
	 */
	struct AccelerationStructureBuildResources {
		Resource structure;
		Resource scratch;
		Resource instance_input;
	};

} // namespace fyuu_rhi
