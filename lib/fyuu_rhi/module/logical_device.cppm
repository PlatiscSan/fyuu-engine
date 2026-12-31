module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <cstdint>

#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:logical_device;
import plastic;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :storage_layout;
import :resource;
import :pipeline;
import :execution;

namespace fyuu_rhi::details {
	struct LogicalDevice;
} // namespace fyuu_rhi::details

export namespace fyuu_rhi {

	/**
	 * \~english
	 * @brief Move-only factory and ownership boundary for GPU objects.
	 *
	 * Resources, pipelines, samplers, resource groups, and scheduler work submitted
	 * together must originate from the same LogicalDevice.
	 * \~chinese
	 * @brief GPU 对象的创建入口和所有权边界，仅可移动。
	 * 一起提交的资源、管线、采样器、资源组和调度工作必须来自同一个 LogicalDevice。
	 * \~
	 */
	class LogicalDevice {
	private:
		plastic::FastPimpl<
		    details::LogicalDevice,
		    details::s_logical_device_storage_size,
		    details::s_logical_device_storage_alignment> m_impl;

	public:
		LogicalDevice() noexcept;

		LogicalDevice(details::LogicalDevice&& impl) noexcept;

		LogicalDevice(LogicalDevice const&) = delete;
		LogicalDevice& operator=(LogicalDevice const&) = delete;
		LogicalDevice(LogicalDevice&& other) noexcept;
		LogicalDevice& operator=(LogicalDevice&& other) noexcept;
		~LogicalDevice() noexcept;

		/**
		 * \~english
		 * @brief Replaces this device's borrowed sinks. An empty list removes them all.
		 * @note WebGPU resources retain the device. Keep sinks alive until unbound or
		 * until the last device reference is released.
		 * @note On failure the previous list remains bound. Do not rebind from a sink callback.
		 * \~chinese
		 * @brief 替换此设备借用的日志接收器。空列表解除此设备的全部绑定。
		 * @note WebGPU 资源持有设备引用。须保持接收器有效，直到解除绑定或释放最后一份设备引用。
		 * @note 失败时原列表保持有效。不得在接收器回调中重新绑定。
		 * \~
		 */
		void RebindSinks(std::span<log::Sink* const> sinks);

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}

		/**
		 * \~english
		 * Creates a buffer of exactly @p size_in_bytes with the declared usage flags.
		 * \~chinese
		 * 按指定用法创建大小恰为 @p size_in_bytes 字节的缓冲区。
		 * \~
		 */
		Resource CreateBuffer(std::size_t size_in_bytes, ResourceFlags const& flags);

		/**
		 * \~english
		 * Creates a BLAS for a non-indexed triangle list. Supply packed float3 vertices at build time.
		 * \~chinese
		 * 为无索引三角形列表创建底层加速结构（BLAS）。构建时提供紧密排列的 float3 顶点。
		 * \~
		 */
		Resource CreateBottomLevelAccelerationStructure(std::uint32_t vertex_count);

		/**
		 * \~english
		 * Creates a TLAS that owns its packed instance input.
		 * \~chinese
		 * 创建持有已打包实例输入的顶层加速结构（TLAS）。
		 * \~
		 */
		Resource CreateTopLevelAccelerationStructure(
		    std::span<AccelerationStructureInstance const> instances
		);

		/**
		 * \~english
		 * @brief Creates a texture; dimension, format, samples, memory, and usage come from flags.
		 * @param width Base mip width in texels.
		 * @param height Base mip height in texels.
		 * @param depth_arr_layers Base mip depth for a 3D texture or array layer count.
		 * @param mip_lvl_cnt Number of mip levels.
		 * @param flags Texture dimension, format, samples, memory, and permitted usage.
		 * @param clear_value Default attachment clear; actual initialization is deferred to a ClearDefault command.
		 * @note Explicit BeginRendering clears may override this default, possibly losing native fast-clear optimization.
		 * \~chinese
		 * @brief 创建纹理。维度、格式、采样数、内存和用途由标志指定。
		 * @param width 基础 mip 层的宽度，以纹素为单位。
		 * @param height 基础 mip 层的高度，以纹素为单位。
		 * @param depth_arr_layers 三维纹理基础 mip 层的深度，或数组纹理的层数。
		 * @param mip_lvl_cnt mip 层级数。
		 * @param flags 纹理的维度、格式、采样数、内存和允许的用途。
		 * @param clear_value 附件的默认清除值，实际初始化在 ClearDefault 命令中执行。
		 * @note BeginRendering 显式指定的清除值可覆盖默认值，此时可能无法使用原生快速清除。
		 * \~
		 */
		Resource CreateTexture(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_arr_layers,
		    std::size_t mip_lvl_cnt,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value = {}
		);

		/**
		 * \~english
		 * Creates immutable sampling state.
		 * \~chinese
		 * 创建不可变的采样状态。
		 * \~
		 */
		Sampler CreateSampler(SamplerDescriptor const& descriptor);

		/**
		 * \~english
		 * Compiles and creates a graphics pipeline from a Slang program and fixed state.
		 * \~chinese
		 * 根据 Slang 程序和固定功能状态编译并创建图形管线。
		 * \~
		 */
		Pipeline CreateGraphicsPipeline(pipeline::GraphicsPipelineDescriptor const& descriptor);

		/**
		 * \~english
		 * Compiles and creates a compute pipeline from a Slang program.
		 * \~chinese
		 * 根据 Slang 程序编译并创建计算管线。
		 * \~
		 */
		Pipeline CreateComputePipeline(pipeline::ComputePipelineDescriptor const& descriptor);

		/**
		 * \~english
		 * Creates a ray tracing pipeline and its shader binding table.
		 * \~chinese
		 * 创建光线追踪管线及其着色器绑定表。
		 * \~
		 */
		Pipeline CreateRayTracingPipeline(pipeline::RayTracingPipelineDescriptor const& descriptor);

		/**
		 * \~english
		 * Creates a copyable command scheduler sharing this device's native queues.
		 * \~chinese
		 * 创建可复制的命令调度器，共用此设备的原生队列。
		 * \~
		 */
		execution::CommandScheduler CreateScheduler();
	};

} // namespace fyuu_rhi
