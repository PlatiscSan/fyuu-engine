module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <limits>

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
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :storage_layout;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

#if !defined(FYUU_RHI_MEASURE_STORAGE)
export namespace fyuu_rhi {
	class ResourceGroupBuilder;
	class Sampler;
} // namespace fyuu_rhi

namespace fyuu_rhi::execution::details {
	class CommandExecutionBindings;
} // namespace fyuu_rhi::execution::details

namespace fyuu_rhi::execution {
	/** @brief Only graph bindings may retain native handles for an operation. */
	class CommandGraphBindingPassKey {
		friend class details::CommandExecutionBindings;

		CommandGraphBindingPassKey() noexcept = default;
		CommandGraphBindingPassKey(CommandGraphBindingPassKey const&) = delete;
	};
} // namespace fyuu_rhi::execution
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::details {
	struct LogicalDevice;
	struct View;
	struct Resource;
	struct Sampler;

#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/** @brief Only the group builder may borrow a native object for a binding operation. */
	class ResourceGroupBindingPassKey {
		friend class fyuu_rhi::ResourceGroupBuilder;

		ResourceGroupBindingPassKey() noexcept = default;
		ResourceGroupBindingPassKey(ResourceGroupBindingPassKey const&) = delete;
	};
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
} // namespace fyuu_rhi::details

export namespace fyuu_rhi {
	/**
	 * \~english
	 * @brief Describes how you plan to use a buffer, texture or view.
	 * For example, select CopySRC for a buffer you copy from and CopyDST for the destination.
	 * Choose a memory location for each resource. For textures, also specify the dimension,
	 * format, sample count and the kinds of views you plan to create.
	 * \~chinese
	 * @brief 指定缓冲区、纹理或视图的用途。
	 * 例如，复制数据时给源缓冲区选 CopySRC，给目标缓冲区选 CopyDST。
	 * 创建资源时选择数据存放的位置。创建纹理时还要选择维度、格式、采样数和后续会用到的视图类型。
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
	 * @brief Supplies the value used when a render pass requests ClearDefault.
	 * Creating the texture leaves its contents uninitialized. With std::monostate,
	 * a clear writes transparent black for color, 1 for depth and 0 for stencil.
	 * Use std::monostate for textures that are never attachments.
	 * \~chinese
	 * @brief 指定渲染时选择 ClearDefault 所用的清除值。
	 * 创建纹理时还没有写入像素。选择 std::monostate 后，清除颜色时写入透明黑色，
	 * 清除深度时写入 1，清除模板时写入 0。不用作附件的纹理也填 std::monostate。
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
	 * @brief Describes where each row of texture data starts in a buffer.
	 * Align the first byte to OffsetAlignment. If you set bytes_per_row, round it up
	 * to RowPitchAlignment. Allow room for the format's complete blocks and row padding.
	 * \~chinese
	 * @brief 描述纹理的每一行数据在缓冲区里从哪里开始。
	 * 第一行的起点按 OffsetAlignment 对齐。指定 bytes_per_row 时，向上取整到
	 * RowPitchAlignment 的倍数。计算缓冲区大小时，把完整的格式块和行尾填充都算进去。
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

	class View;
#if defined(FYUU_RHI_MEASURE_STORAGE)
	class Resource;
#else

	/**
	 * \~english
	 * @brief Move-only owner of a buffer, texture, or acceleration structure.
	 *
	 * Resources create their own views so backend and logical-device identity can
	 * be validated without exposing native handles. RegisterResource() shares the
	 * native resource with the command graph.
	 * \~chinese
	 * @brief 持有缓冲区、纹理或加速结构，仅可移动。
	 * 资源创建自己的视图，以便校验后端和逻辑设备身份，无需公开原生句柄。
	 * RegisterResource() 让命令图与调用方共享原生资源。
	 * \~
	 */
	class Resource {
	public:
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
		plastic::FastPimpl<
		    details::Resource,
		    details::s_resource_storage_size,
		    details::s_resource_storage_alignment>
		    m_impl;

	public:
		Resource() noexcept;

		explicit Resource(details::Resource&& impl) noexcept;

		/** @brief Visits the native resource together with the command graph's bindings. */
		void VisitNative(
		    execution::CommandGraphBindingPassKey const&,
		    auto const& Bind,
		    auto& bindings
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty resource");
			}
			[&](auto const& impl, auto const& Invoke) {
				std::visit<void>(Invoke, bindings, std::as_const(impl->native));
			}(m_impl, Bind);
		}

		Resource(Resource const&) = delete;
		Resource& operator=(Resource const&) = delete;
		Resource(Resource&& other) noexcept;
		Resource& operator=(Resource&& other) noexcept;
		~Resource() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/** @brief Visits the builder and resource together for one binding. */
		void VisitNative(
		    details::ResourceGroupBindingPassKey const&,
		    auto const& Bind,
		    auto& builders
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty resource");
			}
			[&](auto const& impl, auto const& Invoke) {
				std::visit<void>(Invoke, builders, std::as_const(impl->native));
			}(m_impl, Bind);
		}

		/**
		 * \~english
		 * @brief Returns the GPU address of this bottom-level acceleration structure.
		 * @throws std::logic_error if the resource has no BLAS address.
		 * @throws std::overflow_error if the GPU address does not fit in std::uintptr_t.
		 * \~chinese
		 * @brief 返回此底层加速结构的 GPU 地址。
		 * @throws std::logic_error 资源没有可用的 BLAS 地址。
		 * @throws std::overflow_error GPU 地址超出 std::uintptr_t 的表示范围。
		 * \~
		 */
		[[nodiscard]] std::uintptr_t GetBottomLevelAddress() const;

		/**
		 * \~english
		 * @brief Selects @p range bytes starting at @p offset without copying data.
		 * Choose a positive length. For a typed view, start and end on element boundaries.
		 * @note D3D12 uses a raw view when you omit the format. Align the start to 16 bytes and the length to 4 bytes.
		 * @note For Vulkan texels, create the buffer with UniformTexelBuffer or StorageTexelBuffer.
		 * Choose a view format and align the offset to the device's texel buffer alignment.
		 * @note For OpenGL, choose a texture buffer format. To select a subrange, check range binding
		 * support and align the start to GL_TEXTURE_BUFFER_OFFSET_ALIGNMENT.
		 * \~chinese
		 * @brief 从 @p offset 开始选取 @p range 个字节，视图与缓冲区共用这段数据。
		 * 选择大于零的长度。有元素格式时，让起点和终点都落在元素边界上。
		 * @note 在 D3D12 中，省略格式会创建原始视图。起点按 16 字节对齐，长度按 4 字节对齐。
		 * @note 在 Vulkan 中访问纹素时，创建缓冲区选 UniformTexelBuffer 或 StorageTexelBuffer，
		 * 创建视图时指定格式，并按设备的纹素缓冲区对齐要求选择起点。
		 * @note 在 OpenGL 中选择纹理缓冲区支持的格式。如果只取一段，先确认设备支持范围绑定，
		 * 再按 GL_TEXTURE_BUFFER_OFFSET_ALIGNMENT 对齐起点。
		 * \~
		 */
		View CreateBufferView(std::size_t offset, std::size_t range, ResourceFlags const& flags);

		/**
		 * \~english
		 * @brief Creates a view over the selected mip and array-layer ranges.
		 * @note D3D12 storage and attachment views select one mip level.
		 * Cube ranges count individual faces.
		 * @note Vulkan requires the image's format. OpenGL also supports compatible view formats.
		 * For a 3D image on either backend, select array layer zero with a count of one.
		 * Each selected mip covers its full depth.
		 * \~chinese
		 * @brief 为选定的 mip 和数组层范围创建视图。
		 * @note D3D12 存储视图和附件视图只选择一个 mip 级别。立方体视图的层范围按面计算。
		 * @note Vulkan 视图须使用图像原格式。OpenGL 也可使用兼容的视图格式。
		 * 这两个后端的 3D 图像均选取第 0 层，层数为 1，每个选定的 mip 级别均覆盖其完整深度。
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
		 * @brief Gives the CPU access to a range of buffer bytes.
		 * After the GPU finishes using the range, call Write() on a HostVisible mapping
		 * to upload data or Read() on a DeviceReadback mapping to inspect the result.
		 * To read pixels, first copy the texture into a readback buffer.
		 * @note A size of zero selects all bytes from the offset to the end.
		 * Align the offset to MapOffsetAlignment and the byte count to MapSizeAlignment.
		 * @throws std::invalid_argument if the resulting range is empty or misaligned.
		 * \~chinese
		 * @brief 让 CPU 访问缓冲区中的一段数据。
		 * 等 GPU 用完这段数据后，映射 HostVisible 缓冲区并调用 Write() 写入数据，
		 * 或映射 DeviceReadback 缓冲区并调用 Read() 查看结果。要读取像素，先把纹理复制到读回缓冲区。
		 * @note 大小填零表示从偏移处一直到末尾。偏移按 MapOffsetAlignment 对齐，字节数按 MapSizeAlignment 对齐。
		 * @throws std::invalid_argument 选中的范围为空或没有对齐。
		 * \~
		 */
		ResourceMapScope Map(ResourceDataRange range);
	};

	/**
	 * \~english
	 * @brief Move-only interpretation of a range within a Resource.
	 *
	 * A View does not replace Resource ownership. Bind both the Resource and View
	 * to a graph when a command needs state transitions as well as a native view.
	 * \~chinese
	 * @brief 描述 Resource 中一段范围的仅可移动视图。
	 * 资源的所有权仍由 Resource 持有。当命令同时需要资源状态转换和原生视图时，应将 Resource 和 View 一同绑定到命令图。
	 * \~
	 */
	class View {
	private:
		plastic::FastPimpl<
		    details::View,
		    details::s_view_storage_size,
		    details::s_view_storage_alignment>
		    m_impl;

		/** @brief Only the buffer factory can pair a validated byte range with its native view.
		 * @note The public constructors cannot accept a backend view.
		 */
		friend View Resource::CreateBufferView(
		    std::size_t offset,
		    std::size_t range,
		    ResourceFlags const& flags
		);

		/** @brief Only the texture factory can pair validated subresources with their native view.
		 * @note The public constructors cannot accept a backend view.
		 */
		friend View Resource::CreateTextureView(
		    std::size_t base_mip_lvl,
		    std::size_t mip_lvl_cnt,
		    std::size_t base_arr_layer,
		    std::size_t arr_layer_cnt,
		    ResourceFlags const& flags
		);

		explicit View(details::View&& impl) noexcept;

	public:
		View() noexcept;

		/** @brief Visits the native view together with the command graph's bindings. */
		void VisitNative(
		    execution::CommandGraphBindingPassKey const&,
		    auto const& Bind,
		    auto& bindings
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty view");
			}
			[&](auto const& impl, auto const& Invoke) {
				std::visit<void>(Invoke, bindings, std::as_const(impl->native));
			}(m_impl, Bind);
		}

		View(View const&) = delete;
		View& operator=(View const&) = delete;
		View(View&& other) noexcept;
		View& operator=(View&& other) noexcept;
		~View() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/** @brief Visits the builder and view together for one binding. */
		void VisitNative(
		    details::ResourceGroupBindingPassKey const&,
		    auto const& Bind,
		    auto& builders
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty view");
			}
			[&](auto const& impl, auto const& Invoke) {
				std::visit<void>(Invoke, builders, std::as_const(impl->native));
			}(m_impl, Bind);
		}

		/** @brief Visits the builder, view and sampler together for a combined binding. */
		void VisitNative(
		    details::ResourceGroupBindingPassKey const& key,
		    auto const& Bind,
		    auto& builders,
		    Sampler const& sampler
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty view");
			}
			[&](auto const& impl, auto const& source, auto const& Invoke) {
				source.VisitNative(key, Invoke, builders, impl->native);
			}(m_impl, sampler, Bind);
		}
	};

	/**
	 * \~english
	 * @brief Releases the mapping automatically when this object goes out of scope.
	 * The mapping refers back to the resource. Finish using it before moving or releasing that resource.
	 * \~chinese
	 * @brief 离开作用域时自动解除缓冲区映射。
	 * 映射会用到原来的资源对象。等映射结束后，再移动或释放这个资源。
	 * \~
	 */
	class ResourceMapScope {
	private:
		void* m_context = nullptr;
		std::byte* m_data = nullptr;
		std::size_t m_offset = 0u;
		std::size_t m_size = 0u;
		bool m_writable = false;
		void (*Unmap)(void*, ResourceDataRange, bool) noexcept = nullptr;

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
		    void (*UnmapCallback)(void*, ResourceDataRange, bool) noexcept
		) noexcept :
		    m_context(context), m_data(data), m_offset(offset), m_size(size), m_writable(writable),
		    Unmap(UnmapCallback) {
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
#endif // defined(FYUU_RHI_MEASURE_STORAGE)

	/**
	 * \~english
	 * @brief Instance of a triangle BLAS with a row-major 3x4 transform.
	 * @note Set bottom_level to a BLAS GPU address from the TLAS device. Keep the BLAS alive while the TLAS uses it.
	 * \~chinese
	 * @brief 使用行主序 3×4 变换矩阵的三角形 BLAS 实例。
	 * @note bottom_level 使用与 TLAS 同一设备上的 BLAS GPU 地址。TLAS 使用该地址期间须保持 BLAS 存活。
	 * \~
	 */
	struct AccelerationStructureInstance {
		std::uintptr_t bottom_level = 0;
		float transform[12]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
		std::uint32_t instance_id = 0u;
		std::uint32_t hit_group_offset = 0u;
		std::uint8_t mask = 0xffu;
	};

	enum class AddressMode : std::uint8_t {
		Unknown = 0,
		ClampToEdge,
		Repeat,
		MirroredRepeat,
	};

	enum class FilterMode : std::uint8_t {
		Unknown = 0,
		Nearest,
		Linear,
	};

	enum class MipmapFilterMode : std::uint8_t {
		Unknown = 0,
		Nearest,
		Linear,
	};

	enum class CompareFunction : std::uint8_t {
		Unknown = 0,
		Never,
		Less,
		Equal,
		LessEqual,
		Greater,
		NotEqual,
		GreaterEqual,
		Always,
	};

	/**
	 * \~english
	 * @brief Immutable filtering, addressing, comparison, anisotropy, and LOD state.
	 * \~chinese
	 * @brief 不可变的过滤、寻址、比较、各向异性和细节层级状态。
	 * \~
	 */
	struct SamplerDescriptor {
		AddressMode address_mode_u = AddressMode::Unknown;
		AddressMode address_mode_v = AddressMode::Unknown;
		AddressMode address_mode_w = AddressMode::Unknown;
		FilterMode mag_filter = FilterMode::Unknown;
		FilterMode min_filter = FilterMode::Unknown;
		MipmapFilterMode mipmap_filter = MipmapFilterMode::Unknown;
		std::uint8_t max_anisotropy = 1u; ///< A value of 1 disables anisotropic filtering.
		CompareFunction compare_function = CompareFunction::Unknown;
		float min_lod = 0.0f;
		float max_lod = std::numeric_limits<float>::max();
	};

#if defined(FYUU_RHI_MEASURE_STORAGE)
	class Sampler;
#else
	/**
	 * \~english
	 * @brief Move-only owner of immutable texture-sampling state.
	 * \~chinese
	 * @brief 持有不可变纹理采样状态，仅可移动。
	 * \~
	 */
	class Sampler {
	private:
		plastic::FastPimpl<
		    details::Sampler,
		    details::s_sampler_storage_size,
		    details::s_sampler_storage_alignment>
		    m_impl;

	public:
		Sampler() noexcept;

		explicit Sampler(details::Sampler&& impl) noexcept;

		Sampler(Sampler const&) = delete;
		Sampler& operator=(Sampler const&) = delete;
		Sampler(Sampler&& other) noexcept;
		Sampler& operator=(Sampler&& other) noexcept;
		~Sampler() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/** @brief Visits the builder and sampler together for one binding. */
		void VisitNative(
		    details::ResourceGroupBindingPassKey const&,
		    auto const& Bind,
		    auto& builders,
		    auto const&... views
		) const {
			if (!m_impl) {
				throw std::invalid_argument("Cannot bind an empty sampler");
			}
			[&](auto const& impl, auto const& Invoke) {
				std::visit<void>(Invoke, builders, views..., std::as_const(impl->native));
			}(m_impl, Bind);
		}
	};
#endif // defined(FYUU_RHI_MEASURE_STORAGE)
} // namespace fyuu_rhi
