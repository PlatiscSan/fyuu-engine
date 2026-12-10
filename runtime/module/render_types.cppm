/** @file render_types.cppm
 * \~english
 * @brief Graphics types shared by the public Runtime rendering and material interfaces.
 * \~chinese
 * @brief Runtime 公开渲染和材质接口使用的图形类型。
 * \~
 */
export module fyuu_engine:render_types;
import fyuu_rhi;

export namespace fyuu_engine {
	using RenderBackend = fyuu_rhi::Backend;
	using PhysicalDeviceInfo = fyuu_rhi::PhysicalDevice::Info;
	using PhysicalDeviceCapabilities = fyuu_rhi::PhysicalDevice::Capabilities;
	using ResourceFlagBits = fyuu_rhi::ResourceFlagBits;
	using ColorClearValue = fyuu_rhi::ColorClearValue;
	using Viewport = fyuu_rhi::execution::Viewport;
	using ClipSpace = fyuu_rhi::execution::ClipSpace;
} // namespace fyuu_engine
