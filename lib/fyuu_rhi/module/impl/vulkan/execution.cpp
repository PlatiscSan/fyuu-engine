module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#include <deque>
#include <vector>

#include <algorithm>

#include <cstdint>
#include <tuple>
#include <type_traits>

#include <array>

#include <atomic>

#include <optional>
#include <variant>

#include <source_location>

#include <span>

#include <coroutine>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <Windows.h>
#endif
#include <boost/container_hash/hash.hpp>
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/scope_fail.hpp>
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_format_traits.hpp>
#include <vulkan/vulkan_shared.hpp>
#undef None
#endif
#include <tbb/flow_graph.h>
#include <tbb/parallel_for.h>
#include <tbb/task_arena.h>
#include <vma/vk_mem_alloc.h>
#endif

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif
import :core;
import :resource;
import :execution;
import :execution_dispatching;
import :cache_lru;
import :vulkan_instance;
import :vulkan_logical_device;
import :vulkan_resource;
import :vulkan_pipeline;
import :vulkan_execution;
import :vulkan_utility;

namespace fyuu_rhi::vulkan {
	bool operator==(CommandScheduler const& lhs, CommandScheduler const& rhs) noexcept {
		return lhs.get() == rhs.get();
	}
} // namespace fyuu_rhi::vulkan

namespace {
	/** @brief Appends a native object while preserving graph registration order. */
	template <class Object>
	void AppendCommandObject(
	    std::vector<Object>& objects,
	    std::size_t index,
	    Object const& object
	) {
		if (index != objects.size()) {
			throw std::logic_error("Command graph bindings must be appended in registration order");
		}
		objects.emplace_back(object);
	}
} // namespace

namespace fyuu_rhi {
	vulkan::CommandScheduler CreateScheduler<vulkan::LogicalDevice>::operator()() const {
		return logical_device;
	}

	void AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::Resource>::operator()(
	    std::size_t index,
	    vulkan::Resource const& resource
	) const {
		AppendCommandObject(bindings.resources, index, resource);
	}

	void AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::View>::operator()(
	    std::size_t index,
	    vulkan::View const& view
	) const {
		AppendCommandObject(bindings.views, index, view);
	}

	void AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::Pipeline>::operator()(
	    std::size_t index,
	    vulkan::Pipeline const& pipeline
	) const {
		AppendCommandObject(bindings.pipelines, index, pipeline);
	}

	void AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::ResourceGroup>::operator()(
	    std::size_t index,
	    vulkan::ResourceGroup const& group
	) const {
		AppendCommandObject(bindings.resource_groups, index, group);
	}
} // namespace fyuu_rhi

namespace {
	/** @brief Retrieves the native object required by a typed command. */
	template <class Handle> Handle Native(fyuu_rhi::vulkan::Resource const& resource) {
		return std::visit(
		    []<class T>(T value) -> Handle {
			    if constexpr (std::is_same_v<T, Handle>) {
				    return value;
			    } else {
				    throw std::invalid_argument("Vulkan command resource type mismatch");
			    }
		    },
		    resource.get()
		);
	}

	/** @brief Each consumer owns the binary semaphores signaled by its producers. */
	struct BinarySync {
		std::vector<fyuu_rhi::vulkan::Semaphore> waits;
		std::vector<vk::Semaphore> signals;
	};

	using namespace fyuu_rhi::vulkan;

	struct Presentation {
		SwapChain chain;
		Resource source;
		DeviceObject<vk::Semaphore> available;
		DeviceObject<vk::Semaphore> ready;
		Fence retirement;
		DeviceObject<vk::Semaphore> marker;
		vk::Queue queue;
		vk::Image image;
		vk::Extent2D extent;
		std::uint32_t index{};
		bool blit{};
	};

	Surface CreateSurface(Device const& device, fyuu_rhi::execution::PlatformHandle target) {
		auto const instance = GetInstance(device.GetPhysicalDevice().parent);
		auto const& dispatch = instance.GetDispatcher();
#if defined(_WIN32)
		if (!target) {
			constexpr auto message = "Vulkan presentation requires a window";
			instance.WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::invalid_argument(message);
		}
		vk::SurfaceKHR native;
		auto const info = vk::Win32SurfaceCreateInfoKHR{{}, GetModuleHandle(nullptr), target};
		auto const result = instance->createWin32SurfaceKHR(&info, nullptr, &native, dispatch);
		if (result != vk::Result::eSuccess) {
			instance.LogAndThrow(result, "vkCreateWin32SurfaceKHR");
		}
#elif defined(__ANDROID__)
		if (!target) {
			constexpr auto message = "Vulkan presentation requires a native window";
			instance.WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::invalid_argument(message);
		}
		vk::SurfaceKHR native;
		auto const info = vk::AndroidSurfaceCreateInfoKHR{{}, target};
		auto const result = instance->createAndroidSurfaceKHR(&info, nullptr, &native, dispatch);
		if (result != vk::Result::eSuccess) {
			instance.LogAndThrow(result, "vkCreateAndroidSurfaceKHR");
		}
#else
		auto const native = std::visit(
		    [&]<class T>(T const& handle) -> vk::SurfaceKHR {
			    if constexpr (std::is_same_v<T, fyuu_rhi::execution::X11PlatformHandle>) {
				    vk::SurfaceKHR native;
				    auto const info =
				        vk::XlibSurfaceCreateInfoKHR{{}, handle.display, handle.window};
				    auto const result =
				        instance->createXlibSurfaceKHR(&info, nullptr, &native, dispatch);
				    if (result != vk::Result::eSuccess) {
					    instance.LogAndThrow(result, "vkCreateXlibSurfaceKHR");
				    }
				    return native;
			    } else if constexpr (
			        std::is_same_v<T, fyuu_rhi::execution::WaylandPlatformHandle>
			    ) {
				    vk::SurfaceKHR native;
				    auto const info =
				        vk::WaylandSurfaceCreateInfoKHR{{}, handle.display, handle.surface};
				    auto const result =
				        instance->createWaylandSurfaceKHR(&info, nullptr, &native, dispatch);
				    if (result != vk::Result::eSuccess) {
					    instance.LogAndThrow(result, "vkCreateWaylandSurfaceKHR");
				    }
				    return native;
			    } else {
				    constexpr auto message = "Vulkan direct display presentation is unavailable";
				    instance.WriteLog(
				        fyuu_rhi::log::Level::Error,
				        std::source_location::current(),
				        "{}",
				        message
				    );
				    throw std::invalid_argument(message);
			    }
		    },
		    target
		);
#endif
		boost::scope::scope_fail rollback{[&]() noexcept {
			instance->destroySurfaceKHR(native, nullptr, dispatch);
		}};
		return {native, instance};
	}

	/** @brief WSI requires binary semaphores even when the batch graph uses timelines. */
	DeviceObject<vk::Semaphore> BinarySemaphore(Device const& device) {
		vk::SemaphoreCreateInfo const info{};
		vk::Semaphore semaphore;
		auto const result =
		    device->createSemaphore(&info, nullptr, &semaphore, device.GetDispatcher());
		if (result != vk::Result::eSuccess) {
			device.LogAndThrow(result, "vkCreateSemaphore");
		}
		return ShareDeviceObject(device, semaphore);
	}

	void AcquireImage(
	    Surface const& surface,
	    CachedSwapChain& chain,
	    Presentation& frame,
	    fyuu_rhi::execution::Present const& cmd,
	    std::uint32_t graphics,
	    std::uint32_t present
	) {
		auto const scheduler = frame.source.GetLogicalDevice();
		auto const device = scheduler.GetDevice();
		auto const physical = device.GetPhysicalDevice();
		auto const& dispatch = device.GetDispatcher();
		auto const& instance = physical.GetDispatcher();
		auto const source = frame.source.GetImageInfo();
		vk::SurfaceCapabilitiesKHR caps;
		if (auto const result =
		        physical.impl.getSurfaceCapabilitiesKHR(surface.get(), &caps, instance);
		    result != vk::Result::eSuccess) {
			GetInstance(physical.parent)
			    .LogAndThrow(result, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
		}
		if (!(caps.supportedUsageFlags & vk::ImageUsageFlagBits::eTransferDst)) {
			constexpr auto message = "Vulkan surface cannot receive transfer writes";
			GetInstance(physical.parent)
			    .WriteLog(
			        fyuu_rhi::log::Level::Error,
			        std::source_location::current(),
			        "{}",
			        message
			    );
			throw std::invalid_argument(message);
		}
		auto extent = caps.currentExtent;
		if (extent.width == UINT32_MAX) {
			extent.width = std::clamp(
			    source.extent.width,
			    caps.minImageExtent.width,
			    caps.maxImageExtent.width
			);
			extent.height = std::clamp(
			    source.extent.height,
			    caps.minImageExtent.height,
			    caps.maxImageExtent.height
			);
		}
		if (!extent.width || !extent.height) {
			return;
		}
		auto count = (std::max)(cmd.buffer_count, caps.minImageCount);
		if (caps.maxImageCount) {
			count = (std::min)(count, caps.maxImageCount);
		}
		std::vector<vk::PresentModeKHR> modes;
		for (;;) {
			std::uint32_t size{};
			auto result =
			    physical.impl.getSurfacePresentModesKHR(surface.get(), &size, nullptr, instance);
			if (result != vk::Result::eSuccess) {
				GetInstance(physical.parent)
				    .LogAndThrow(result, "vkGetPhysicalDeviceSurfacePresentModesKHR");
			}
			modes.resize(size);
			if (!size) {
				break;
			}
			result = physical.impl.getSurfacePresentModesKHR(
			    surface.get(),
			    &size,
			    modes.data(),
			    instance
			);
			if (result == vk::Result::eIncomplete) {
				continue;
			}
			if (result != vk::Result::eSuccess) {
				GetInstance(physical.parent)
				    .LogAndThrow(result, "vkGetPhysicalDeviceSurfacePresentModesKHR");
			}
			modes.resize(size);
			break;
		}
		auto mode = vk::PresentModeKHR::eFifo;
		if (!cmd.vertical_sync &&
		    std::ranges::find(modes, vk::PresentModeKHR::eImmediate) != modes.end()) {
			mode = vk::PresentModeKHR::eImmediate;
		} else if (std::ranges::find(modes, vk::PresentModeKHR::eMailbox) != modes.end()) {
			mode = vk::PresentModeKHR::eMailbox;
		}
		std::vector<vk::SurfaceFormatKHR> formats;
		for (;;) {
			std::uint32_t size{};
			auto result =
			    physical.impl.getSurfaceFormatsKHR(surface.get(), &size, nullptr, instance);
			if (result != vk::Result::eSuccess) {
				GetInstance(physical.parent)
				    .LogAndThrow(result, "vkGetPhysicalDeviceSurfaceFormatsKHR");
			}
			formats.resize(size);
			if (!size) {
				break;
			}
			result =
			    physical.impl.getSurfaceFormatsKHR(surface.get(), &size, formats.data(), instance);
			if (result == vk::Result::eIncomplete) {
				continue;
			}
			if (result != vk::Result::eSuccess) {
				GetInstance(physical.parent)
				    .LogAndThrow(result, "vkGetPhysicalDeviceSurfaceFormatsKHR");
			}
			formats.resize(size);
			break;
		}
		if (formats.empty()) {
			constexpr auto message = "Vulkan surface has no formats";
			GetInstance(physical.parent)
			    .WriteLog(
			        fyuu_rhi::log::Level::Error,
			        std::source_location::current(),
			        "{}",
			        message
			    );
			throw std::runtime_error(message);
		}
		auto selected = std::ranges::find(formats, source.format, &vk::SurfaceFormatKHR::format);
		auto format = selected == formats.end() ? formats.front() : *selected;
		if (format.format == vk::Format::eUndefined) {
			format.format = source.format;
		}
		frame.blit = source.format != format.format || extent.width != source.extent.width ||
		    extent.height != source.extent.height;
		if (frame.blit) {
			auto const device_id = device.GetDeviceID();
			using Key = std::tuple<std::uint64_t, vk::Format>;
			static thread_local fyuu_rhi::cache::
			    QueryCache<Key, vk::FormatProperties, 64u, boost::hash<Key>>
			        s_blit_formats;
			std::array const blit_formats{source.format, format.format};
			std::array<vk::FormatProperties, 2> results;
			for (std::size_t i = 0; i < blit_formats.size(); ++i) {
				auto const CreateFormatProperties = [&]() {
					return physical.impl.getFormatProperties(blit_formats[i], instance);
				};
				results[i] = s_blit_formats.GetOrCreate(
				    {device_id, blit_formats[i]},
				    CreateFormatProperties
				);
			}
			auto const& [properties, destination] = results;
			auto const features = source.tiling == vk::ImageTiling::eLinear ?
			    properties.linearTilingFeatures :
			    properties.optimalTilingFeatures;
			if (!(features & vk::FormatFeatureFlagBits::eBlitSrc) ||
			    !(destination.optimalTilingFeatures & vk::FormatFeatureFlagBits::eBlitDst)) {
				constexpr auto message =
				    "Vulkan presentation requires blit support for scaling or conversion";
				GetInstance(physical.parent)
				    .WriteLog(
				        fyuu_rhi::log::Level::Error,
				        std::source_location::current(),
				        "{}",
				        message
				    );
				throw std::invalid_argument(message);
			}
		}
		std::array<std::uint32_t, 2> families{VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED};
		if (graphics != present) {
			families = {(std::min)(graphics, present), (std::max)(graphics, present)};
		}
		for (int attempt = 0; attempt < 2; ++attempt) {
			if (!chain.native || chain.native.IsOutOfDate() || chain.extent != extent ||
			    chain.format != format || chain.present_mode != mode ||
			    chain.image_count != count || chain.sharing_families != families) {
				vk::SwapchainCreateInfoKHR info;
				info.surface = surface.get();
				info.minImageCount = count;
				info.imageFormat = format.format;
				info.imageColorSpace = format.colorSpace;
				info.imageExtent = extent;
				info.imageArrayLayers = 1;
				info.imageUsage = vk::ImageUsageFlagBits::eTransferDst;
				if (graphics != present) {
					info.setImageSharingMode(vk::SharingMode::eConcurrent)
					    .setQueueFamilyIndices(families);
				}
				info.preTransform = caps.currentTransform;
				auto const alpha = static_cast<std::uint32_t>(caps.supportedCompositeAlpha);
				info.compositeAlpha =
				    static_cast<vk::CompositeAlphaFlagBitsKHR>(alpha & (0u - alpha));
				info.presentMode = mode;
				info.clipped = true;
				info.oldSwapchain = chain.native.get();
				vk::SwapchainKHR native;
				if (auto const status =
				        device->createSwapchainKHR(&info, nullptr, &native, dispatch);
				    status != vk::Result::eSuccess) {
					device.LogAndThrow(status, "vkCreateSwapchainKHR");
				}
				boost::scope::scope_fail rollback{[&]() noexcept {
					device->destroySwapchainKHR(native, nullptr, dispatch);
				}};
				std::vector<vk::Image> images;
				for (;;) {
					std::uint32_t size{};
					auto result = device->getSwapchainImagesKHR(native, &size, nullptr, dispatch);
					if (result != vk::Result::eSuccess) {
						device.LogAndThrow(result, "vkGetSwapchainImagesKHR");
					}
					images.resize(size);
					if (!size) {
						break;
					}
					result = device->getSwapchainImagesKHR(native, &size, images.data(), dispatch);
					if (result == vk::Result::eIncomplete) {
						continue;
					}
					if (result != vk::Result::eSuccess) {
						device.LogAndThrow(result, "vkGetSwapchainImagesKHR");
					}
					images.resize(size);
					break;
				}
				chain.native = SwapChain{native, device, surface};
				rollback.set_active(false);
				chain.back_buffers = std::move(images);
				chain.present_ready.clear();
				chain.present_ready.resize(chain.back_buffers.size());
				chain.extent = extent;
				chain.present_mode = mode;
				chain.format = format;
				chain.image_count = count;
				chain.sharing_families = families;
			}
			frame.available = BinarySemaphore(device);
			auto const result = device->acquireNextImageKHR(
			    chain.native.get(),
			    0,
			    frame.available.get(),
			    {},
			    &frame.index,
			    dispatch
			);
			if (result == vk::Result::eErrorOutOfDateKHR) {
				device.WriteLog(
				    fyuu_rhi::log::Level::Debug,
				    std::source_location::current(),
				    "Vulkan swapchain out of date during image acquisition, retrying"
				);
				chain.native.Invalidate();
				continue;
			}
			if (result == vk::Result::eNotReady || result == vk::Result::eTimeout) {
				return;
			}
			if (result == vk::Result::eSuboptimalKHR) {
				device.WriteLog(
				    fyuu_rhi::log::Level::Debug,
				    std::source_location::current(),
				    "Vulkan acquired image {} from a suboptimal swapchain",
				    frame.index
				);
				chain.native.Invalidate();
			} else if (result != vk::Result::eSuccess) {
				device.LogAndThrow(result, "vkAcquireNextImageKHR");
			}
			frame.chain = chain.native;
			frame.extent = extent;
			frame.image = chain.back_buffers.at(frame.index);
			auto& ready = chain.present_ready.at(frame.index);
			if (!ready) {
				ready = BinarySemaphore(device);
			}
			frame.ready = ready;
			auto const support =
			    physical.QueryExtensionSupport(physical.impl.getProperties(instance));
			vk::PhysicalDeviceSwapchainMaintenance1FeaturesKHR maintenance;
			if (support.instance.properties2 &&
			    ((support.instance.surface_maintenance1_khr &&
			      support.Has(vk::KHRSwapchainMaintenance1ExtensionName)) ||
			     (support.instance.surface_maintenance1_ext &&
			      support.Has(vk::EXTSwapchainMaintenance1ExtensionName)))) {
				vk::PhysicalDeviceFeatures2 features{{}, &maintenance};
				if (support.instance.api_version >= vk::ApiVersion11) {
					physical.impl.getFeatures2(&features, instance);
				} else {
					physical.impl.getFeatures2KHR(&features, instance);
				}
			}
			if (maintenance.swapchainMaintenance1) {
				frame.retirement = scheduler.AllocateFence();
			}
			return;
		}
	}

	struct BatchHandles {
		fyuu_rhi::vulkan::CommandQueue queue;
		std::size_t queue_owner{}; ///< Index of the batch holding the exclusive queue loan.
		fyuu_rhi::vulkan::CommandBuffer commands;
		std::variant<BinarySync, Semaphore> sync;
		std::uint64_t point{};
		std::vector<fyuu_rhi::vulkan::Resource> uploads;
		std::vector<DeviceObject<vk::RenderPass>> render_passes;
		std::vector<DeviceObject<vk::Framebuffer>> framebuffers;
		std::vector<std::size_t> dependencies;
		std::vector<Presentation> presentations;
		std::vector<CommandQueue> present_queues;
	};

	/** @brief Presentation batches record graphics work before surface presentation. */
	fyuu_rhi::vulkan::CommandQueueType RequiredQueue(fyuu_rhi::execution::QueueType type) {
		using fyuu_rhi::execution::QueueType;
		using fyuu_rhi::vulkan::CommandQueueType;
		switch (type) {
			case QueueType::Graphics:
			case QueueType::Present:
				return CommandQueueType::Graphics;
			case QueueType::Compute:
				return CommandQueueType::Compute;
			case QueueType::Transfer:
				return CommandQueueType::Copy;
		}
		throw std::invalid_argument("Unknown Vulkan queue type");
	}

	/** @brief Resolve presentation queues before parallel recording so existing loans can be reused. */
	void PreparePresentations(
	    LogicalDevice const& scheduler,
	    CommandExecutionBindings const& bindings,
	    std::span<fyuu_rhi::execution::details::ExecutionBatch const> batches,
	    std::span<BatchHandles> recorded
	) {
		auto const device = scheduler.GetDevice();
		std::vector<fyuu_rhi::execution::PlatformHandle> targets;
		for (std::size_t i = 0; i < batches.size(); ++i) {
			if (batches[i].queue != fyuu_rhi::execution::QueueType::Present) {
				continue;
			}
			auto& batch = recorded[i];
			auto const& graphics = recorded[batch.queue_owner].queue;
			auto Prepare = [&](fyuu_rhi::execution::Present const& cmd) {
				if (cmd.mode == fyuu_rhi::execution::PresentationMode::FullScreen) {
					constexpr auto message =
					    "Exclusive Vulkan fullscreen presentation is unavailable";
					device.WriteLog(
					    fyuu_rhi::log::Level::Error,
					    std::source_location::current(),
					    "{}",
					    message
					);
					throw std::invalid_argument(message);
				}
				auto const& target = bindings.presentation_targets.at(cmd.target);
				if (std::ranges::find(targets, target) != targets.end()) {
					constexpr auto message =
					    "Vulkan presentation target repeated in one submission";
					device.WriteLog(
					    fyuu_rhi::log::Level::Error,
					    std::source_location::current(),
					    "{}",
					    message
					);
					throw std::invalid_argument(message);
				}
				targets.push_back(target);
				auto& frame = batch.presentations.emplace_back();
				frame.source = bindings.resources.at(cmd.source);
				auto const info = frame.source.GetImageInfo();
				if (info.type != vk::ImageType::e2D ||
				    info.samples != vk::SampleCountFlagBits::e1 ||
				    !(info.usage & vk::ImageUsageFlagBits::eTransferSrc)) {
					constexpr auto message =
					    "Vulkan Present requires a single-sample 2D transfer source";
					device.WriteLog(
					    fyuu_rhi::log::Level::Error,
					    std::source_location::current(),
					    "{}",
					    message
					);
					throw std::invalid_argument(message);
				}
				scheduler.GetSwapChainCache().WithOrCreate(
				    target,
				    [] {
					    return CachedSwapChain{};
				    },
				    [&](CachedSwapChain& chain) {
					    auto const surface = chain.native ? chain.native.GetSurface() :
					                                        CreateSurface(device, target);
					    auto const physical = device.GetPhysicalDevice();
					    auto Supports = [&](CommandQueue const& queue) {
						    if (!queue) {
							    return false;
						    }
						    vk::Bool32 supported{};
						    auto const result = physical.impl.getSurfaceSupportKHR(
						        queue.GetInfo().identifier.family,
						        surface.get(),
						        &supported,
						        physical.GetDispatcher()
						    );
						    if (result != vk::Result::eSuccess) {
							    GetInstance(physical.parent)
							        .LogAndThrow(result, "vkGetPhysicalDeviceSurfaceSupportKHR");
						    }
						    return supported != 0;
					    };
					    auto Select = [&]() -> CommandQueue const& {
						    if (Supports(graphics)) {
							    return graphics;
						    }
						    for (auto const& other : recorded) {
							    if (Supports(other.queue)) {
								    return other.queue;
							    }
							    for (auto const& queue : other.present_queues) {
								    if (Supports(queue)) {
									    return queue;
								    }
							    }
						    }
						    auto& queue = batch.present_queues.emplace_back(
						        scheduler.AllocatePresentQueue(surface.get())
						    );
						    if (!queue) {
							    constexpr auto message =
							        "No Vulkan queue can present to the surface";
							    GetInstance(physical.parent)
							        .WriteLog(
							            fyuu_rhi::log::Level::Error,
							            std::source_location::current(),
							            "{}",
							            message
							        );
							    throw std::runtime_error(message);
						    }
						    return queue;
					    };
					    auto const& queue = Select();
					    frame.queue = queue.get();
					    AcquireImage(
					        surface,
					        chain,
					        frame,
					        cmd,
					        graphics.GetInfo().identifier.family,
					        queue.GetInfo().identifier.family
					    );
				    }
				);
			};
			for (auto const& node : batches[i].nodes) {
				for (auto const& record : node.commands) {
					std::visit(
					    [&]<class T>(T const& cmd) {
						    if constexpr (std::is_same_v<T, fyuu_rhi::execution::Present>) {
							    Prepare(cmd);
						    }
					    },
					    record
					);
				}
			}
		}
	}

	/** @brief A detached submission owns its coroutine frame through final suspension. */
	struct SubmissionTask {
		struct promise_type {
			SubmissionTask get_return_object() const noexcept {
				return {};
			}

			std::suspend_never initial_suspend() const noexcept {
				return {};
			}

			std::suspend_never final_suspend() const noexcept {
				return {};
			}

			void return_void() const noexcept {
			}

			void unhandled_exception() const noexcept {
				std::terminate();
			}
		};
	};

	/** @brief Keep the swapchain and presentation semaphore alive independently of readback. */
	SubmissionTask RetirePresentation(
	    SwapChain chain,
	    DeviceObject<vk::Semaphore> ready,
	    Fence retirement
	) {
		auto const device = ready.GetDevice();
		auto const status = co_await PendingWait{device, retirement.get()};
		if (status != vk::Result::eSuccess) {
			chain.Invalidate();
			device.WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::source_location::current(),
			    "Vulkan presentation fence query failed (VkResult {})",
			    static_cast<int>(status)
			);
		}
		co_return;
	}

	/** @brief A present fence retires WSI resources separately from the command graph. */
	vk::Result PresentImage(Presentation& frame) {
		auto const device = frame.ready.GetDevice();
		vk::PresentInfoKHR info;
		auto const ready = frame.ready.get();
		auto const chain = frame.chain.get();
		info.setWaitSemaphores(ready).setSwapchains(chain).setImageIndices(frame.index);
		vk::SwapchainPresentFenceInfoKHR fences;
		if (frame.retirement) {
			fences.setFences(frame.retirement.get());
			info.setPNext(&fences);
		}
		auto const result = frame.queue.presentKHR(&info, device.GetDispatcher());
		if (result == vk::Result::eSuboptimalKHR || result == vk::Result::eErrorOutOfDateKHR) {
			device.WriteLog(
			    fyuu_rhi::log::Level::Debug,
			    std::source_location::current(),
			    "Vulkan presentation invalidated the swapchain for image {} (VkResult {})",
			    frame.index,
			    static_cast<int>(result)
			);
		}
		if (result != vk::Result::eSuccess) {
			frame.chain.Invalidate();
		}
		if (frame.retirement &&
		    (result == vk::Result::eSuccess || result == vk::Result::eSuboptimalKHR ||
		     result == vk::Result::eErrorOutOfDateKHR ||
		     result == vk::Result::eErrorSurfaceLostKHR)) {
			RetirePresentation(frame.chain, frame.ready, std::move(frame.retirement));
		}
		return result;
	}

	/** @brief Orders submissions by batch dependencies and native queue order. */
	template <class SubmitBatch>
	vk::Result SubmitBatches(
	    Device const& device,
	    std::vector<BatchHandles>& batches,
	    vk::Fence completion,
	    SubmitBatch const& Submit
	) {
		using Message = tbb::flow::continue_msg;
		using Task = tbb::flow::continue_node<Message>;
		tbb::flow::graph graph;
		tbb::flow::broadcast_node<Message> start{graph};
		std::deque<Task> tasks;
		std::vector<Task*> tails(batches.size());
		auto const last_queue = batches[batches.back().queue_owner].queue.get();
		bool defer_completion = false;
		std::vector<std::pair<vk::Queue, vk::Semaphore>> markers;
		std::vector<vk::Semaphore> waits;
		for (auto& batch : batches) {
			for (auto& frame : batch.presentations) {
				if (!frame.chain || frame.retirement) {
					continue;
				}
				defer_completion = true;
				if (frame.queue != last_queue &&
				    std::ranges::none_of(markers, [&](auto const& entry) {
					    return entry.first == frame.queue;
				    })) {
					frame.marker = BinarySemaphore(device);
					markers.emplace_back(frame.queue, frame.marker.get());
					waits.push_back(frame.marker.get());
				}
			}
		}
		std::vector<vk::PipelineStageFlags> stages(
		    waits.size(),
		    vk::PipelineStageFlagBits::eAllCommands
		);
		std::vector<std::uint64_t> values(waits.size());
		for (std::size_t index = 0; index < batches.size(); ++index) {
			auto const& batch = batches[index];
			auto& task = tasks.emplace_back(graph, [&, index](Message) {
				auto& current = batches[index];
				auto const fence =
				    !defer_completion && index + 1 == batches.size() ? completion : vk::Fence{};
				std::visit(
				    [&](auto& sync) {
					    Submit(index, sync, fence);
				    },
				    current.sync
				);
				return Message{};
			});
			auto& previous = tails[batch.queue_owner];
			if (previous) {
				tbb::flow::make_edge(*previous, task);
			} else if (batch.dependencies.empty()) {
				tbb::flow::make_edge(start, task);
			}
			for (auto dependency : batch.dependencies) {
				if (dependency >= index) {
					throw std::logic_error("Vulkan batch dependency must precede its consumer");
				}
				if (&tasks[dependency] != previous) {
					tbb::flow::make_edge(tasks[dependency], task);
				}
			}
			previous = &task;
		}
		start.try_put(Message{});
		graph.wait_for_all();

		vk::Result failure = vk::Result::eSuccess;
		for (auto& batch : batches) {
			for (auto& frame : batch.presentations) {
				if (!frame.chain) {
					continue;
				}
				auto const result = PresentImage(frame);
				if (result != vk::Result::eSuccess && result != vk::Result::eSuboptimalKHR &&
				    result != vk::Result::eErrorOutOfDateKHR) {
					failure = result;
				}
			}
		}

		/** @brief Without present fences, order retirement after the WSI queue waits.
		 * @note Queue completion does not indicate display scanout completion.
		 */
		if (defer_completion) {
			for (auto const& [queue, signal] : markers) {
				vk::SubmitInfo submit;
				submit.setSignalSemaphores(signal);
				queue.submit(submit, {}, device.GetDispatcher());
			}
			vk::SubmitInfo submit;
			submit.setWaitSemaphores(waits).setWaitDstStageMask(stages);
			vk::TimelineSemaphoreSubmitInfo timeline;
			if (!completion) {
				auto& last = batches.back();
				auto& signal = std::get<Semaphore>(last.sync);
				last.point = signal.Signal();
				timeline.setWaitSemaphoreValues(values).setSignalSemaphoreValues(last.point);
				submit.setPNext(&timeline).setSignalSemaphores(signal.get());
			}
			last_queue.submit(submit, completion, device.GetDispatcher());
		}
		return failure;
	}

	[[nodiscard]] vk::ImageAspectFlags AttachmentAspects(vk::Format format) {
		using Aspect = vk::ImageAspectFlagBits;
		switch (format) {
			case vk::Format::eD16Unorm:
			case vk::Format::eD32Sfloat:
				return Aspect::eDepth;
			case vk::Format::eD24UnormS8Uint:
			case vk::Format::eD32SfloatS8Uint:
				return Aspect::eDepth | Aspect::eStencil;
			default:
				return Aspect::eColor;
		}
	}

	/** @brief Converts byte pitches and storage rows to Vulkan texel units. */
	[[nodiscard]] vk::BufferImageCopy BufferImageRegion(
	    BufferInfo buffer,
	    ImageInfo const& image,
	    fyuu_rhi::TextureDataLayout const& layout,
	    fyuu_rhi::TextureRegion const& region,
	    bool upload
	) {
		auto const buffer_usage = upload ? vk::BufferUsageFlagBits::eTransferSrc :
		                                   vk::BufferUsageFlagBits::eTransferDst;
		auto const image_usage = upload ? vk::ImageUsageFlagBits::eTransferDst :
		                                  vk::ImageUsageFlagBits::eTransferSrc;
		auto const aspects = AttachmentAspects(image.format);
		if (!(buffer.usage & buffer_usage) || !(image.usage & image_usage) ||
		    image.samples != vk::SampleCountFlagBits::e1 ||
		    (aspects & vk::ImageAspectFlagBits::eStencil)) {
			throw std::invalid_argument("Vulkan buffer copies require a single-sample, single-aspect image and transfer usage");
		}
		auto const block = vk::blockExtent(image.format);
		auto const bytes = vk::blockSize(image.format);
		if (!bytes || layout.bytes_per_row % bytes || layout.offset % bytes) {
			throw std::invalid_argument("Vulkan buffer copy is not aligned to the format block");
		}
		vk::DeviceSize const pitch = layout.bytes_per_row;
		vk::DeviceSize const rows = layout.rows_per_image;
		auto const row_length = pitch / bytes * block[0];
		auto const image_height = rows * block[1];
		if (row_length < region.width || image_height < region.height ||
		    !std::in_range<std::uint32_t>(row_length) ||
		    !std::in_range<std::uint32_t>(image_height)) {
			throw std::out_of_range("Invalid Vulkan buffer copy pitch");
		}
		auto const slices = vk::DeviceSize{region.depth} * region.array_layer_count;
		auto const last_row = (region.height - 1u) / block[1];
		auto const row_bytes = vk::DeviceSize{(region.width - 1u) / block[0] + 1u} * bytes;
		auto const last_slice_bytes = last_row * pitch + row_bytes;
		if (layout.offset > buffer.size || last_slice_bytes > buffer.size - layout.offset ||
		    slices - 1u > (buffer.size - layout.offset - last_slice_bytes) / (pitch * rows)) {
			throw std::out_of_range("Vulkan texture copy exceeds the buffer");
		}
		return {
		    layout.offset,
		    static_cast<std::uint32_t>(row_length),
		    static_cast<std::uint32_t>(image_height),
		    {aspects, region.mip_level, region.base_array_layer, region.array_layer_count},
		    {static_cast<int>(region.offset_x),
		     static_cast<int>(region.offset_y),
		     static_cast<int>(region.offset_z)},
		    {region.width, region.height, region.depth}
		};
	}

	/** @brief Validate the attachment against the image declared to the scheduler. */
	[[nodiscard]] vk::ImageView AttachmentView(
	    View const& view,
	    Resource const& resource,
	    vk::ImageUsageFlagBits usage,
	    vk::Rect2D area
	) {
		using ImageView = ViewHandle<vk::ImageView>;
		if (!std::holds_alternative<ImageView>(view)) {
			throw std::invalid_argument("Rendering requires a Vulkan image view");
		}
		auto const& handle = std::get<ImageView>(view);
		if (!handle || handle.GetResource().get() != resource.get() ||
		    !(resource.GetImageUsage() & usage)) {
			throw std::invalid_argument("Invalid Vulkan attachment resource or view");
		}
		auto const extent = resource.GetImageInfo().extent;
		if (area.extent.width + static_cast<vk::DeviceSize>(area.offset.x) > extent.width ||
		    area.extent.height + static_cast<vk::DeviceSize>(area.offset.y) > extent.height) {
			throw std::out_of_range("Vulkan render area exceeds the attachment extent");
		}
		return handle.get();
	}

	[[nodiscard]] vk::AttachmentLoadOp AttachmentLoadOp(fyuu_rhi::execution::LoadOperation load) {
		using Load = fyuu_rhi::execution::LoadOperation;
		switch (load) {
			case Load::Load:
				return vk::AttachmentLoadOp::eLoad;
			case Load::Clear:
			case Load::ClearDefault:
				return vk::AttachmentLoadOp::eClear;
			case Load::Discard:
				return vk::AttachmentLoadOp::eDontCare;
		}
		throw std::invalid_argument("Invalid Vulkan attachment load operation");
	}

	[[nodiscard]] vk::AttachmentStoreOp AttachmentStoreOp(
	    fyuu_rhi::execution::StoreOperation store
	) {
		return store == fyuu_rhi::execution::StoreOperation::Store ?
		    vk::AttachmentStoreOp::eStore :
		    vk::AttachmentStoreOp::eDontCare;
	}

	/** @brief Integer attachments require a matching clear union and sample-zero resolve. */
	[[nodiscard]] std::pair<vk::ClearColorValue, vk::ResolveModeFlagBits> ColorClear(
	    vk::Format format,
	    fyuu_rhi::ColorClearValue color
	) {
		std::array const values{color.red, color.green, color.blue, color.alpha};
		switch (format) {
			case vk::Format::eR8Uint:
			case vk::Format::eR8G8Uint:
			case vk::Format::eR8G8B8A8Uint:
			case vk::Format::eR16Uint:
			case vk::Format::eR16G16Uint:
			case vk::Format::eR16G16B16A16Uint:
			case vk::Format::eR32Uint:
			case vk::Format::eR32G32Uint:
			case vk::Format::eR32G32B32A32Uint:
			case vk::Format::eA2R10G10B10UintPack32: {
				std::array<std::uint32_t, 4> result;
				for (std::size_t i = 0; i < values.size(); ++i) {
					if (!(values[i] >= 0.0f && values[i] < 4294967296.0f)) {
						throw std::out_of_range("Invalid integer attachment clear value");
					}
					result[i] = static_cast<std::uint32_t>(values[i]);
				}
				return {vk::ClearColorValue{result}, vk::ResolveModeFlagBits::eSampleZero};
			}
			case vk::Format::eR8Sint:
			case vk::Format::eR8G8Sint:
			case vk::Format::eR8G8B8A8Sint:
			case vk::Format::eR16Sint:
			case vk::Format::eR16G16Sint:
			case vk::Format::eR16G16B16A16Sint:
			case vk::Format::eR32Sint:
			case vk::Format::eR32G32Sint:
			case vk::Format::eR32G32B32A32Sint: {
				std::array<std::int32_t, 4> result;
				for (std::size_t i = 0; i < values.size(); ++i) {
					if (!(values[i] >= -2147483648.0f && values[i] < 2147483648.0f)) {
						throw std::out_of_range("Invalid integer attachment clear value");
					}
					result[i] = static_cast<std::int32_t>(values[i]);
				}
				return {vk::ClearColorValue{result}, vk::ResolveModeFlagBits::eSampleZero};
			}
			default:
				return {vk::ClearColorValue{values}, vk::ResolveModeFlagBits::eAverage};
		}
	}

	vk::ImageLayout ColorLayout(fyuu_rhi::execution::ResourceUsage usage) {
		using Usage = fyuu_rhi::execution::ResourceUsage;
		if (usage == Usage::None) {
			return vk::ImageLayout::eUndefined;
		}
		if (HasUsage(usage, Usage::DepthStencilAttachment)) {
			return vk::ImageLayout::eDepthStencilAttachmentOptimal;
		}
		if (HasUsage(usage, Usage::ColorAttachment) || HasUsage(usage, Usage::ResolveDestination) ||
		    HasUsage(usage, Usage::ResolveSource)) {
			return vk::ImageLayout::eColorAttachmentOptimal;
		}
		if (HasUsage(usage, Usage::CopyDestination)) {
			return vk::ImageLayout::eTransferDstOptimal;
		}
		if (HasUsage(usage, Usage::CopySource) || HasUsage(usage, Usage::PresentationSource)) {
			return vk::ImageLayout::eTransferSrcOptimal;
		}
		if (HasUsage(usage, Usage::Sampled) && !HasUsage(usage, Usage::Storage)) {
			return vk::ImageLayout::eShaderReadOnlyOptimal;
		}
		return vk::ImageLayout::eGeneral;
	}

	/** @brief Release and acquire barriers use the same layouts and queue family pair. */
	void ResourceBarrier(
	    fyuu_rhi::execution::details::ExecutionBarrier const& barrier,
	    fyuu_rhi::vulkan::CommandExecutionBindings const& bindings,
	    std::span<BatchHandles const> handles,
	    bool release
	) {
		auto const Family = [&](std::size_t index) {
			auto const& owner = handles[handles[index].queue_owner];
			return owner.queue.GetInfo().identifier.family;
		};
		auto const source = Family(barrier.source_batch);
		auto const target = Family(barrier.destination_batch);
		bool const transfer = source != target;
		if (release && !transfer) {
			return;
		}
		auto const& resource = bindings.resources.at(barrier.resource);
		auto const commands =
		    handles[release ? barrier.source_batch : barrier.destination_batch].commands.get();
		auto const& dispatcher = resource.GetLogicalDevice().GetDevice().GetDispatcher();
		auto const access = vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;
		auto const stage = vk::PipelineStageFlagBits::eAllCommands;
		if (std::holds_alternative<vk::Image>(resource.get())) {
			vk::ImageMemoryBarrier image{
			    (transfer && !release) ||
			            barrier.source_usage == fyuu_rhi::execution::ResourceUsage::None ?
			        vk::AccessFlags{} :
			        access,
			    release ? vk::AccessFlags{} : access,
			    ColorLayout(barrier.source_usage),
			    ColorLayout(barrier.destination_usage),
			    transfer ? source : VK_QUEUE_FAMILY_IGNORED,
			    transfer ? target : VK_QUEUE_FAMILY_IGNORED,
			    Native<vk::Image>(resource),
			    {AttachmentAspects(resource.GetImageInfo().format),
				 0,
				 VK_REMAINING_MIP_LEVELS,
				 0,
				 VK_REMAINING_ARRAY_LAYERS}
			};
			std::visit(
			    [&]<class Range>(Range const& range) {
				    if constexpr (std::is_same_v<Range, fyuu_rhi::execution::TextureRange>) {
					    image.subresourceRange = vk::ImageSubresourceRange{
					        image.subresourceRange.aspectMask,
					        range.base_mip_level,
					        range.mip_level_count,
					        range.base_array_layer,
					        range.array_layer_count
					    };
				    }
			    },
			    barrier.range
			);
			commands.pipelineBarrier(stage, stage, {}, {}, {}, image, dispatcher);
			return;
		}
		vk::BufferMemoryBarrier memory{
		    transfer && !release ? vk::AccessFlags{} : access,
		    release ? vk::AccessFlags{} : access,
		    transfer ? source : VK_QUEUE_FAMILY_IGNORED,
		    transfer ? target : VK_QUEUE_FAMILY_IGNORED,
		    std::holds_alternative<vk::AccelerationStructureKHR>(resource.get()) ?
		        resource.GetBuildInfo().storage :
		        Native<vk::Buffer>(resource),
		    0,
		    VK_WHOLE_SIZE
		};
		std::visit(
		    [&]<class Range>(Range const& range) {
			    if constexpr (std::is_same_v<Range, fyuu_rhi::execution::BufferRange>) {
				    memory.offset = range.offset;
				    memory.size = range.size;
			    }
		    },
		    barrier.range
		);
		commands.pipelineBarrier(stage, stage, {}, {}, memory, {}, dispatcher);
	}

	enum class RenderingMode { RenderPass, DynamicKHR, DynamicCore };

	/** @brief Records GPU commands with the pipeline bound in the current node. */
	struct RecordCommand {
		fyuu_rhi::vulkan::CommandExecutionBindings const& bindings;
		std::size_t& cursor;
		Device const& native_device;
		BatchHandles& batch_handles;
		RenderingMode mode;
		fyuu_rhi::vulkan::Pipeline const* pipeline{};

		void operator()(fyuu_rhi::execution::BeginRendering const& cmd) {
			using Load = fyuu_rhi::execution::LoadOperation;
			using Usage = vk::ImageUsageFlagBits;
			constexpr auto color_layout = vk::ImageLayout::eColorAttachmentOptimal;
			constexpr auto depth_layout = vk::ImageLayout::eDepthStencilAttachmentOptimal;
			vk::Rect2D const area{{cmd.area.x, cmd.area.y}, {cmd.area.width, cmd.area.height}};
			std::vector<vk::RenderingAttachmentInfo> colors;
			colors.reserve(cmd.colors.size());
			std::optional<vk::SampleCountFlagBits> samples;
			bool resolve = false;
			for (auto const& color : cmd.colors) {
				auto const& resource = bindings.resources.at(color.resource);
				auto const& view = bindings.views.at(color.view);
				auto const image = AttachmentView(view, resource, Usage::eColorAttachment, area);
				auto const info = resource.GetImageInfo();
				if (samples && *samples != info.samples) {
					throw std::invalid_argument("Vulkan attachment sample counts differ");
				}
				samples = info.samples;
				auto const clear = color.load == Load::ClearDefault ?
				    std::get<fyuu_rhi::ColorClearValue>(info.clear_value) :
				    color.load == Load::Clear ? color.clear :
				                                fyuu_rhi::ColorClearValue{};
				auto const [value, resolve_mode] = ColorClear(info.format, clear);
				auto& attachment = colors.emplace_back();
				attachment.setImageView(image)
				    .setImageLayout(color_layout)
				    .setLoadOp(AttachmentLoadOp(color.load))
				    .setStoreOp(AttachmentStoreOp(color.store))
				    .setClearValue(vk::ClearValue{value});
				if (color.resolve_resource) {
					auto const& target = bindings.resources.at(*color.resolve_resource);
					auto const& target_view = bindings.views.at(color.resolve_view.value());
					auto const handle =
					    AttachmentView(target_view, target, Usage::eColorAttachment, area);
					if (info.samples == vk::SampleCountFlagBits::e1 ||
					    target.GetImageInfo().samples != vk::SampleCountFlagBits::e1 ||
					    target.GetImageInfo().format != info.format) {
						throw std::invalid_argument("Invalid Vulkan color resolve attachment");
					}
					attachment.setResolveMode(resolve_mode)
					    .setResolveImageView(handle)
					    .setResolveImageLayout(color_layout);
					resolve = true;
				}
			}

			vk::RenderingAttachmentInfo depth, stencil;
			vk::Format depth_format = vk::Format::eUndefined;
			if (cmd.depth_stencil) {
				auto const& ds = *cmd.depth_stencil;
				auto const& resource = bindings.resources.at(ds.resource);
				auto const& view = bindings.views.at(ds.view);
				auto const handle =
				    AttachmentView(view, resource, Usage::eDepthStencilAttachment, area);
				auto const info = resource.GetImageInfo();
				if (samples && *samples != info.samples) {
					throw std::invalid_argument("Vulkan depth and color sample counts differ");
				}
				samples = info.samples;
				depth_format = info.format;
				auto const defaults = std::get<fyuu_rhi::DepthStencilClearValue>(info.clear_value);
				vk::ClearValue const clear{vk::ClearDepthStencilValue{
				    ds.depth_load == Load::ClearDefault ? defaults.depth : ds.clear_depth,
				    ds.stencil_load == Load::ClearDefault ? defaults.stencil : ds.clear_stencil
				}};
				if (AttachmentAspects(depth_format) & vk::ImageAspectFlagBits::eDepth) {
					depth.setImageView(handle)
					    .setImageLayout(depth_layout)
					    .setLoadOp(AttachmentLoadOp(ds.depth_load))
					    .setStoreOp(AttachmentStoreOp(ds.depth_store))
					    .setClearValue(clear);
				}
				if (AttachmentAspects(depth_format) & vk::ImageAspectFlagBits::eStencil) {
					stencil.setImageView(handle)
					    .setImageLayout(depth_layout)
					    .setLoadOp(AttachmentLoadOp(ds.stencil_load))
					    .setStoreOp(AttachmentStoreOp(ds.stencil_store))
					    .setClearValue(clear);
				}
			}

			if (mode != RenderingMode::RenderPass) {
				vk::RenderingInfo rendering;
				rendering.setRenderArea(area)
				    .setLayerCount(1)
				    .setColorAttachments(colors)
				    .setPDepthAttachment(depth.imageView ? &depth : nullptr)
				    .setPStencilAttachment(stencil.imageView ? &stencil : nullptr);
				if (mode == RenderingMode::DynamicCore) {
					batch_handles.commands->beginRendering(rendering, native_device.GetDispatcher());
				} else {
					batch_handles.commands->beginRenderingKHR(rendering, native_device.GetDispatcher());
				}
				return;
			}

			/** @brief Keep attachment order identical across the pass, framebuffer and clears. */
			std::vector<vk::AttachmentDescription> descriptions;
			std::vector<vk::ImageView> views;
			std::vector<vk::ClearValue> clears;
			std::vector<vk::AttachmentReference> targets, resolves;
			constexpr auto discard = vk::AttachmentLoadOp::eDontCare;
			constexpr auto drop = vk::AttachmentStoreOp::eDontCare;
			for (std::size_t i = 0; i < colors.size(); ++i) {
				auto const& color = colors[i];
				auto const format =
				    bindings.resources.at(cmd.colors[i].resource).GetImageInfo().format;
				targets.emplace_back(static_cast<std::uint32_t>(views.size()), color_layout);
				descriptions.emplace_back(
				    vk::AttachmentDescriptionFlags{},
				    format,
				    *samples,
				    color.loadOp,
				    color.storeOp,
				    discard,
				    drop,
				    color_layout,
				    color_layout
				);
				views.push_back(color.imageView);
				clears.push_back(color.clearValue);
				if (resolve) {
					resolves.emplace_back(
					    color.resolveImageView ? static_cast<std::uint32_t>(views.size()) :
					                             VK_ATTACHMENT_UNUSED,
					    color_layout
					);
					if (color.resolveImageView) {
						descriptions.emplace_back(
						    vk::AttachmentDescriptionFlags{},
						    format,
						    vk::SampleCountFlagBits::e1,
						    discard,
						    vk::AttachmentStoreOp::eStore,
						    discard,
						    drop,
						    color_layout,
						    color_layout
						);
						views.push_back(color.resolveImageView);
						clears.emplace_back();
					}
				}
			}
			vk::AttachmentReference const ds_ref{
			    static_cast<std::uint32_t>(views.size()),
			    depth_layout
			};
			if (cmd.depth_stencil) {
				descriptions.emplace_back(
				    vk::AttachmentDescriptionFlags{},
				    depth_format,
				    *samples,
				    depth.imageView ? depth.loadOp : discard,
				    depth.imageView ? depth.storeOp : drop,
				    stencil.imageView ? stencil.loadOp : discard,
				    stencil.imageView ? stencil.storeOp : drop,
				    depth_layout,
				    depth_layout
				);
				auto const& attachment = depth.imageView ? depth : stencil;
				views.push_back(attachment.imageView);
				clears.push_back(attachment.clearValue);
			}
			vk::SubpassDescription const subpass(
			    {},
			    vk::PipelineBindPoint::eGraphics,
			    {},
			    targets,
			    resolves,
			    cmd.depth_stencil ? &ds_ref : nullptr
			);
			vk::RenderPassCreateInfo const pass_info({}, descriptions, subpass);
			auto const& pass = batch_handles.render_passes.emplace_back(ShareDeviceObject(
			    native_device,
			    native_device->createRenderPass(pass_info, nullptr, native_device.GetDispatcher())
			));
			vk::FramebufferCreateInfo const frame_info(
			    {},
			    pass.get(),
			    views,
			    static_cast<std::uint32_t>(area.offset.x) + area.extent.width,
			    static_cast<std::uint32_t>(area.offset.y) + area.extent.height,
			    1
			);
			auto const& frame = batch_handles.framebuffers.emplace_back(ShareDeviceObject(
			    native_device,
			    native_device->createFramebuffer(frame_info, nullptr, native_device.GetDispatcher())
			));
			vk::RenderPassBeginInfo const begin(pass.get(), frame.get(), area, clears);
			batch_handles.commands->beginRenderPass(
			    begin,
			    vk::SubpassContents::eInline,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::EndRendering const&) {
			switch (mode) {
				case RenderingMode::DynamicCore:
					batch_handles.commands->endRendering(native_device.GetDispatcher());
					break;
				case RenderingMode::DynamicKHR:
					batch_handles.commands->endRenderingKHR(native_device.GetDispatcher());
					break;
				case RenderingMode::RenderPass:
					batch_handles.commands->endRenderPass(native_device.GetDispatcher());
					break;
			}
		}

		/** @brief Stage the bytes immediately and order the destination write on the GPU. */
		void operator()(fyuu_rhi::execution::WriteBuffer const& cmd) {
			auto const& destination = bindings.resources.at(cmd.resource);
			auto const info = destination.GetBufferInfo();
			if (!(info.usage & vk::BufferUsageFlagBits::eTransferDst)) {
				throw std::invalid_argument(
				    "WriteBuffer requires Vulkan transfer destination usage"
				);
			}
			auto const device = destination.GetLogicalDevice();
			::VkMemoryPropertyFlags properties{};
			vmaGetAllocationMemoryProperties(
			    device.get(),
			    destination.GetAllocation(),
			    &properties
			);
			if (!(properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
				throw std::invalid_argument("WriteBuffer requires a host-visible Vulkan buffer");
			}
			if (cmd.offset > info.size || cmd.data.size() > info.size - cmd.offset) {
				throw std::out_of_range("Vulkan buffer write exceeds the buffer");
			}
			if (cmd.data.empty()) {
				return;
			}
			using Bits = fyuu_rhi::ResourceFlagBits;
			auto& upload = batch_handles.uploads.emplace_back(
			    fyuu_rhi::CreateBuffer<fyuu_rhi::vulkan::LogicalDevice>{
			        device
			    }(cmd.data.size(), {Bits::HostVisible, Bits::CopySRC})
			);
			if (auto const result = static_cast<vk::Result>(vmaCopyMemoryToAllocation(
			        device.get(),
			        cmd.data.data(),
			        upload.GetAllocation(),
			        0,
			        cmd.data.size()
			    ));
			    result != vk::Result::eSuccess) {
				device.GetDevice().LogAndThrow(result, "vmaCopyMemoryToAllocation");
			}

			auto const buffer = Native<vk::Buffer>(destination);
			auto const Barrier = [&](vk::AccessFlags before, vk::AccessFlags after) {
				vk::BufferMemoryBarrier const barrier{
				    before,
				    after,
				    VK_QUEUE_FAMILY_IGNORED,
				    VK_QUEUE_FAMILY_IGNORED,
				    buffer,
				    cmd.offset,
				    cmd.data.size()
				};
				auto const stage = vk::PipelineStageFlagBits::eAllCommands;
				batch_handles.commands->pipelineBarrier(
				    stage,
				    stage,
				    {},
				    {},
				    barrier,
				    {},
				    native_device.GetDispatcher()
				);
			};
			auto const access = vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;
			Barrier(access, vk::AccessFlagBits::eTransferWrite);
			batch_handles.commands->copyBuffer(
			    Native<vk::Buffer>(upload),
			    buffer,
			    vk::BufferCopy{0, cmd.offset, cmd.data.size()},
			    native_device.GetDispatcher()
			);
			Barrier(vk::AccessFlagBits::eTransferWrite, access);
		}

		void operator()(fyuu_rhi::execution::BindPipeline const& cmd) {
			pipeline = &bindings.pipelines.at(cmd.pipeline);
			batch_handles.commands->bindPipeline(pipeline->GetBindPoint(), pipeline->get(), native_device.GetDispatcher());
		}

		void operator()(fyuu_rhi::execution::BindResourceGroup const& cmd) {
			if (!pipeline) {
				throw std::logic_error("Vulkan descriptor sets require a bound pipeline");
			}
			auto const& group = bindings.resource_groups.at(cmd.group);
			std::size_t offset = 0;
			for (auto const& set : group.sets) {
				std::vector<std::uint32_t> dynamic_offsets(set.dynamic_offset_count);
				if (!cmd.additional_buffer_offsets.empty()) {
					for (auto& value : dynamic_offsets) {
						auto const supplied = cmd.additional_buffer_offsets.at(offset++);
						if (!std::in_range<std::uint32_t>(supplied)) {
							throw std::out_of_range("Vulkan dynamic offset exceeds uint32_t");
						}
						value = static_cast<std::uint32_t>(supplied);
					}
				}
				batch_handles.commands->bindDescriptorSets(
				    pipeline->GetBindPoint(),
				    group.layout.get(),
				    set.space,
				    set.handle,
				    dynamic_offsets,
				    native_device.GetDispatcher()
				);
			}
			if (offset != cmd.additional_buffer_offsets.size()) {
				throw std::invalid_argument("Unexpected Vulkan dynamic buffer offsets");
			}
		}

		void operator()(fyuu_rhi::execution::BindVertexBuffer const& cmd) {
			batch_handles.commands->bindVertexBuffers(
			    cmd.slot,
			    Native<vk::Buffer>(bindings.resources.at(cmd.resource)),
			    vk::DeviceSize{cmd.offset},
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::BindIndexBuffer const& cmd) {
			batch_handles.commands->bindIndexBuffer(
			    Native<vk::Buffer>(bindings.resources.at(cmd.resource)),
			    cmd.offset,
			    cmd.type == fyuu_rhi::execution::IndexType::Uint16 ? vk::IndexType::eUint16 :
			                                                         vk::IndexType::eUint32,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::Viewport const& cmd) {
			bool const flip = cmd.clip_space == fyuu_rhi::execution::ClipSpace::YUp;
			batch_handles.commands->setViewport(
			    0,
			    vk::Viewport{
			        cmd.x,
			        flip ? cmd.y + cmd.height : cmd.y,
			        cmd.width,
			        flip ? -cmd.height : cmd.height,
			        cmd.minimum_depth,
			        cmd.maximum_depth
			    },
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::Scissor const& cmd) {
			batch_handles.commands->setScissor(
			    0,
			    vk::Rect2D{{cmd.x, cmd.y}, {cmd.width, cmd.height}},
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::Draw const& cmd) {
			batch_handles.commands->draw(
			    cmd.vertex_count,
			    cmd.instance_count,
			    cmd.first_vertex,
			    cmd.first_instance,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::DrawIndexed const& cmd) {
			batch_handles.commands->drawIndexed(
			    cmd.index_count,
			    cmd.instance_count,
			    cmd.first_index,
			    cmd.vertex_offset,
			    cmd.first_instance,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::DrawMeshTasks const& cmd) {
			batch_handles.commands->drawMeshTasksEXT(
			    cmd.group_count_x,
			    cmd.group_count_y,
			    cmd.group_count_z,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::Dispatch const& cmd) {
			batch_handles.commands->dispatch(
			    cmd.group_count_x,
			    cmd.group_count_y,
			    cmd.group_count_z,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::TraceRays const& cmd) {
			if (!pipeline) {
				throw std::logic_error("TraceRays requires a bound Vulkan pipeline");
			}
			auto const regions = pipeline->GetRayTracingRegions();
			batch_handles.commands->traceRaysKHR(
			    regions[0],
			    regions[1],
			    regions[2],
			    regions[3],
			    cmd.width,
			    cmd.height,
			    cmd.depth,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::BuildAccelerationStructure const& cmd) {
			auto const& destination = bindings.resources.at(cmd.destination);
			auto const build = destination.GetBuildInfo();
			auto const& dispatcher = native_device.GetDispatcher();
			auto const type = build.GetType();
			bool const bottom = type == vk::AccelerationStructureTypeKHR::eBottomLevel;
			if (bottom != cmd.input.has_value()) {
				throw std::invalid_argument("Only a Vulkan BLAS requires a vertex buffer");
			}
			auto const& input = bottom ? bindings.resources.at(*cmd.input) : build.instance_input;
			auto const info = input.GetBufferInfo();
			if (!(info.usage &
			      vk::BufferUsageFlagBits::eAccelerationStructureBuildInputReadOnlyKHR) ||
			    (bottom && info.size < build.count * 9ull * sizeof(float))) {
				throw std::invalid_argument("Invalid Vulkan acceleration structure input buffer");
			}
			auto const physical = native_device.GetPhysicalDevice();
			vk::PhysicalDeviceAccelerationStructurePropertiesKHR limits;
			vk::PhysicalDeviceProperties2 properties{{}, &limits};
			physical.impl.getProperties2(&properties, physical.GetDispatcher());
			bool const core =
			    physical.EffectiveApiVersion(properties.properties) >= vk::ApiVersion12;
			vk::BufferDeviceAddressInfo const vertices{Native<vk::Buffer>(input)};
			vk::BufferDeviceAddressInfo const scratch{Native<vk::Buffer>(build.scratch)};
			auto const address = core ? native_device->getBufferAddress(vertices, dispatcher) :
			                            native_device->getBufferAddressKHR(vertices, dispatcher);
			auto const temporary = core ? native_device->getBufferAddress(scratch, dispatcher) :
			                              native_device->getBufferAddressKHR(scratch, dispatcher);
			if (!address || !temporary || address % (bottom ? 4u : 16u)) {
				throw std::runtime_error("Invalid Vulkan acceleration structure buffer address");
			}
			/** @brief The scratch allocation reserves up to alignment - 1 extra bytes. */
			vk::DeviceSize const mask = limits.minAccelerationStructureScratchOffsetAlignment - 1u;
			auto const geometry = AccelerationGeometry(type, address, build.count);
			vk::AccelerationStructureBuildGeometryInfoKHR const request(
			    type,
			    vk::BuildAccelerationStructureFlagBitsKHR::ePreferFastTrace,
			    vk::BuildAccelerationStructureModeKHR::eBuild,
			    {},
			    Native<vk::AccelerationStructureKHR>(destination),
			    geometry,
			    {},
			    vk::DeviceOrHostAddressKHR{(temporary + mask) & ~mask}
			);
			vk::AccelerationStructureBuildRangeInfoKHR const range{build.count};
			auto const ranges = &range;
			batch_handles.commands->buildAccelerationStructuresKHR(request, ranges, dispatcher);
		}

		void operator()(fyuu_rhi::execution::CopyBuffer const& cmd) {
			batch_handles.commands->copyBuffer(
			    Native<vk::Buffer>(bindings.resources.at(cmd.source)),
			    Native<vk::Buffer>(bindings.resources.at(cmd.destination)),
			    vk::BufferCopy{cmd.source_offset, cmd.destination_offset, cmd.size},
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::Present const&) {
			auto const& frame = batch_handles.presentations.at(cursor++);
			if (!frame.chain) {
				return;
			}
			auto const source = Native<vk::Image>(frame.source);
			auto const src = frame.source.GetImageInfo().extent;
			auto const dst = frame.extent;
			auto const transfer = vk::PipelineStageFlagBits::eTransfer;
			auto const write = vk::AccessFlagBits::eTransferWrite;
			auto const from = vk::ImageLayout::eTransferSrcOptimal;
			auto const to = vk::ImageLayout::eTransferDstOptimal;
			vk::ImageMemoryBarrier barrier{
			    {},
			    write,
			    vk::ImageLayout::eUndefined,
			    to,
			    VK_QUEUE_FAMILY_IGNORED,
			    VK_QUEUE_FAMILY_IGNORED,
			    frame.image,
			    {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1}
			};
			batch_handles.commands->pipelineBarrier(
			    transfer,
			    transfer,
			    {},
			    {},
			    {},
			    barrier,
			    native_device.GetDispatcher()
			);
			vk::ImageSubresourceLayers const layers{vk::ImageAspectFlagBits::eColor, 0, 0, 1};
			if (frame.blit) {
				vk::ImageBlit region;
				region.srcSubresource = layers;
				region.dstSubresource = layers;
				region.srcOffsets[1] =
				    vk::Offset3D{static_cast<int>(src.width), static_cast<int>(src.height), 1};
				region.dstOffsets[1] =
				    vk::Offset3D{static_cast<int>(dst.width), static_cast<int>(dst.height), 1};
				batch_handles.commands->blitImage(
				    source,
				    from,
				    frame.image,
				    to,
				    region,
				    vk::Filter::eNearest,
				    native_device.GetDispatcher()
				);
			} else {
				batch_handles.commands->copyImage(
				    source,
				    from,
				    frame.image,
				    to,
				    vk::ImageCopy{layers, {}, layers, {}, src},
				    native_device.GetDispatcher()
				);
			}
			barrier.setOldLayout(to)
			    .setNewLayout(vk::ImageLayout::ePresentSrcKHR)
			    .setSrcAccessMask(write)
			    .setDstAccessMask({});
			batch_handles.commands->pipelineBarrier(
			    transfer,
			    vk::PipelineStageFlagBits::eBottomOfPipe,
			    {},
			    {},
			    {},
			    barrier,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::SetPipelineConstants const& cmd) {
			if (!pipeline || pipeline->GetBindPoint() == vk::PipelineBindPoint::eRayTracingKHR) {
				throw std::logic_error("Vulkan constants require a bound graphics or compute pipeline");
			}
			auto const [layout, range] = pipeline->GetPushConstantRange(cmd.slot);
			if (cmd.offset > range.size || cmd.data.size() > range.size - cmd.offset) {
				throw std::out_of_range("Vulkan push constant write exceeds the reflected range");
			}
			batch_handles.commands->pushConstants(
			    layout.get(),
			    range.stageFlags,
			    range.offset + cmd.offset,
			    static_cast<std::uint32_t>(cmd.data.size()),
			    cmd.data.data(),
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::CopyBufferToTexture const& cmd) {
			auto const& source = bindings.resources.at(cmd.source);
			auto const& destination = bindings.resources.at(cmd.destination);
			auto const region = BufferImageRegion(
			    source.GetBufferInfo(),
			    destination.GetImageInfo(),
			    cmd.source_layout,
			    cmd.destination_region,
			    true
			);
			batch_handles.commands->copyBufferToImage(
			    Native<vk::Buffer>(source),
			    Native<vk::Image>(destination),
			    vk::ImageLayout::eTransferDstOptimal,
			    region,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::CopyTextureToBuffer const& cmd) {
			auto const& source = bindings.resources.at(cmd.source);
			auto const& destination = bindings.resources.at(cmd.destination);
			auto const region = BufferImageRegion(
			    destination.GetBufferInfo(),
			    source.GetImageInfo(),
			    cmd.destination_layout,
			    cmd.source_region,
			    false
			);
			batch_handles.commands->copyImageToBuffer(
			    Native<vk::Image>(source),
			    vk::ImageLayout::eTransferSrcOptimal,
			    Native<vk::Buffer>(destination),
			    region,
			    native_device.GetDispatcher()
			);
		}

		void operator()(fyuu_rhi::execution::CopyTexture const& cmd) {
			auto const& source = bindings.resources.at(cmd.source);
			auto const& destination = bindings.resources.at(cmd.destination);
			auto const src = source.GetImageInfo();
			auto const dst = destination.GetImageInfo();
			auto const aspects = AttachmentAspects(src.format);
			if (!(src.usage & vk::ImageUsageFlagBits::eTransferSrc) ||
			    !(dst.usage & vk::ImageUsageFlagBits::eTransferDst) ||
			    src.samples != dst.samples || aspects != AttachmentAspects(dst.format) ||
			    (aspects != vk::ImageAspectFlagBits::eColor && src.format != dst.format)) {
				throw std::invalid_argument("Incompatible Vulkan texture copy");
			}
			auto const& from = cmd.source_region;
			auto const& to = cmd.destination_region;
			vk::ImageCopy const region{
			    {aspects, from.mip_level, from.base_array_layer, from.array_layer_count},
			    {static_cast<int>(from.offset_x),
			     static_cast<int>(from.offset_y),
			     static_cast<int>(from.offset_z)},
			    {aspects, to.mip_level, to.base_array_layer, to.array_layer_count},
			    {static_cast<int>(to.offset_x),
			     static_cast<int>(to.offset_y),
			     static_cast<int>(to.offset_z)},
			    {from.width, from.height, from.depth}
			};
			batch_handles.commands->copyImage(
			    Native<vk::Image>(source),
			    vk::ImageLayout::eTransferSrcOptimal,
			    Native<vk::Image>(destination),
			    vk::ImageLayout::eTransferDstOptimal,
			    region,
			    native_device.GetDispatcher()
			);
		}
	};

	/** @brief Retain command buffers and synchronization loans until the joined GPU signal. */
	SubmissionTask RunSubmissions(
	    fyuu_rhi::execution::details::IOperation* op,
	    CommandScheduler const& scheduler,
	    CommandExecutionBindings const& bindings,
	    std::span<fyuu_rhi::execution::details::ExecutionBatch const> batches,
	    std::optional<fyuu_rhi::execution::ReadbackOutput> output
	) {
		std::vector<std::byte> bytes;
		bool stopped = false;
		try {
			stopped = op->StopRequested();
			auto stage = "readback validation";
			boost::scope::scope_fail log_failure{[&]() noexcept {
				if (scheduler) {
					scheduler.GetDevice().WriteLog(
					    fyuu_rhi::log::Level::Error,
					    std::source_location::current(),
					    "Vulkan execution failed during {} ({} batches, readback={})",
					    stage,
					    batches.size(),
					    output.has_value()
					);
				}
			}};
			if (!stopped && output) {
				auto const& buffer = bindings.resources.at(output->slot);
				if (!std::holds_alternative<vk::Buffer>(buffer.get())) {
					throw std::invalid_argument("ReadbackOutput requires a Vulkan buffer");
				}
				::VkMemoryPropertyFlags properties{};
				vmaGetAllocationMemoryProperties(
				    buffer.GetLogicalDevice().get(),
				    buffer.GetAllocation(),
				    &properties
				);
				if (!(properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
					throw std::invalid_argument(
					    "ReadbackOutput requires a host-visible Vulkan buffer"
					);
				}
			}
			if (!stopped && !batches.empty()) {
				auto const device = scheduler.GetDevice();

				stage = "batch and queue preparation";
				std::vector<BatchHandles> recordings(batches.size());
				std::vector<std::atomic_size_t> signal_counts(batches.size());
				auto BorrowQueue = [&](std::size_t index) {
					auto const& batch = batches[index];
					recordings[index].queue =
					    scheduler.AllocateQueue(RequiredQueue(batch.queue), batch.nodes.size());
				};

				tbb::parallel_for(std::size_t{0}, batches.size(), [&](std::size_t index) {
					BorrowQueue(index);
					auto& batch = recordings[index];
					batch.dependencies = batches[index].dependencies;
					auto semaphore = scheduler.AllocateSemaphore();
					if (semaphore.IsTimeline()) {
						batch.sync = std::move(semaphore);
						return;
					}
					auto& sync = std::get<BinarySync>(batch.sync);
					sync.waits.reserve(batch.dependencies.size());
					for (auto source : batch.dependencies) {
						if (source >= index) {
							throw std::logic_error(
							    "Vulkan batch dependency must precede its consumer"
							);
						}
						sync.waits.push_back(
						    semaphore ? std::move(semaphore) : scheduler.AllocateSemaphore()
						);
						signal_counts[source].fetch_add(1, std::memory_order_relaxed);
					}
				});

				/** @brief A compatible loan may belong to a later batch when allocation runs in parallel. */
				auto FindOwner = [&](std::size_t index) -> std::size_t {
					if (recordings[index].queue) {
						return index;
					}
					auto const required = RequiredQueue(batches[index].queue);
					auto const owner =
					    std::ranges::find_if(recordings, [required](BatchHandles const& batch) {
						    return batch.queue &&
						        (batch.queue.GetInfo().capabilities & required) == required;
					    });
					return static_cast<std::size_t>(owner - recordings.begin());
				};

				std::atomic_bool retry{};
				tbb::parallel_for(std::size_t{0}, batches.size(), [&](std::size_t index) {
					auto& batch = recordings[index];
					batch.queue_owner = FindOwner(index);
					if (batch.queue_owner == recordings.size()) {
						retry.store(true, std::memory_order_relaxed);
					}
					if (std::holds_alternative<BinarySync>(batch.sync)) {
						auto& sync = std::get<BinarySync>(batch.sync);
						sync.signals.resize(signal_counts[index].load(std::memory_order_relaxed));
					}
				});

				/** @brief A concurrent pool scan may temporarily hold the only compatible queue. */
				if (retry.load(std::memory_order_relaxed)) {
					for (std::size_t index = 0; index < batches.size(); ++index) {
						auto& batch = recordings[index];
						if (batch.queue_owner == recordings.size()) {
							BorrowQueue(index);
							batch.queue_owner = FindOwner(index);
							if (batch.queue_owner == recordings.size()) {
								throw std::runtime_error("No compatible Vulkan queue is available");
							}
						}
					}
				}

				boost::scope::scope_exit discard{[&]() noexcept {
					for (auto const& batch : recordings) {
						for (auto const& frame : batch.presentations) {
							if (frame.chain) {
								frame.chain.Invalidate();
							}
						}
					}
				}};
				/// @brief Presentation mixes instance and device calls. Each reports to its own sinks.
				log_failure.set_active(false);
				PreparePresentations(scheduler, bindings, batches, recordings);
				log_failure.set_active(true);
				stage = "command recording";
				auto rendering = RenderingMode::RenderPass;
				if (std::ranges::find(batches, fyuu_rhi::execution::QueueType::Graphics,
				        &fyuu_rhi::execution::details::ExecutionBatch::queue) != batches.end()) {
					auto const physical = device.GetPhysicalDevice();
					auto const& instance_dispatcher = physical.GetDispatcher();
					auto const properties = physical.impl.getProperties(instance_dispatcher);
					auto const version = physical.EffectiveApiVersion(properties);
					auto const& functions = device.GetDispatcher();
					bool const core = version >= vk::ApiVersion13;
					if ((core && functions.vkCmdBeginRendering && functions.vkCmdEndRendering) ||
					    (!core && version >= vk::ApiVersion11 && functions.vkCmdBeginRenderingKHR &&
					     functions.vkCmdEndRenderingKHR)) {
						vk::PhysicalDeviceDynamicRenderingFeatures dynamic;
						vk::PhysicalDeviceFeatures2 features{{}, &dynamic};
						physical.impl.getFeatures2(&features, instance_dispatcher);
						if (dynamic.dynamicRendering) {
							rendering = core ? RenderingMode::DynamicCore : RenderingMode::DynamicKHR;
						}
					}
				}
				tbb::parallel_for(std::size_t{0}, batches.size(), [&](std::size_t index) {
					auto const& batch = batches[index];
					auto& native = recordings[index];
					if (std::holds_alternative<BinarySync>(native.sync)) {
						auto& consumer = std::get<BinarySync>(native.sync);
						for (std::size_t edge = 0; edge < native.dependencies.size(); ++edge) {
							auto const source = native.dependencies[edge];
							auto& producer = std::get<BinarySync>(recordings[source].sync);
							/** @brief Each consumer claims a distinct slot in the fixed producer array. */
							auto const slot =
							    signal_counts[source].fetch_sub(1, std::memory_order_relaxed) - 1;
							producer.signals[slot] = consumer.waits[edge].get();
						}
					}
					auto const& queue = recordings[native.queue_owner].queue;
					native.commands =
					    scheduler.AllocateCommandPool(queue.GetInfo()).AllocateCommandBuffer();
					auto const commands = native.commands.get();
					auto const& dispatcher = device.GetDispatcher();
					commands.begin(
					    vk::CommandBufferBeginInfo{vk::CommandBufferUsageFlagBits::eOneTimeSubmit},
					    dispatcher
					);

					std::size_t cursor{};
					for (auto const& node : batch.nodes) {
						/** @brief A first write has no producer to provide the image layout transition. */
						for (auto const& access : node.accesses) {
							using namespace fyuu_rhi::execution;
							if (access.mode != AccessMode::Write ||
							    !std::holds_alternative<vk::Image>(
							        bindings.resources.at(access.resource).get()
							    )) {
								continue;
							}
							bool incoming = false;
							for (auto const& barrier : batch.barriers) {
								if (barrier.destination_node == node.id &&
								    barrier.resource == access.resource) {
									incoming = true;
									break;
								}
							}
							if (!incoming) {
								ResourceBarrier(
								    {.resource = access.resource,
									 .source_batch = index,
									 .destination_batch = index,
									 .source_usage = ResourceUsage::None,
									 .destination_usage = access.usage,
									 .range = access.range},
								    bindings,
								    recordings,
								    false
								);
							}
						}
						for (auto const& barrier : batch.barriers) {
							if (barrier.destination_node == node.id) {
								ResourceBarrier(barrier, bindings, recordings, false);
							}
						}
						RecordCommand Encode{bindings, cursor, device, native, rendering};
						for (auto const& record : node.commands) {
							std::visit(Encode, record);
						}
						for (auto const& barrier : batch.release_barriers) {
							if (barrier.source_node == node.id) {
								ResourceBarrier(barrier, bindings, recordings, true);
							}
						}
					}
					commands.end(dispatcher);
				});

				/** @brief Join the last submission of each independent queue before signaling completion. */
				stage = "queue synchronization";
				BatchHandles join;
				join.queue_owner = recordings.back().queue_owner;
				bool const uses_timeline =
				    std::holds_alternative<Semaphore>(recordings.back().sync);
				std::vector<bool> covered(recordings.size());
				for (std::size_t index = recordings.size(); index-- > 0;) {
					auto& batch = recordings[index];
					bool const tail = !covered[batch.queue_owner];
					covered[batch.queue_owner] = true;
					if (!tail || batch.queue_owner == join.queue_owner) {
						continue;
					}
					join.dependencies.push_back(index);
					if (!uses_timeline) {
						auto& waits = std::get<BinarySync>(join.sync).waits;
						waits.push_back(scheduler.AllocateSemaphore());
						std::get<BinarySync>(batch.sync).signals.push_back(waits.back().get());
					}
				}
				if (!join.dependencies.empty()) {
					if (uses_timeline) {
						join.sync = scheduler.AllocateSemaphore();
					}
					recordings.push_back(std::move(join));
				}
				Fence completion;
				if (!uses_timeline) {
					completion = scheduler.AllocateFence();
				}

				bool core_timeline = false;
				if (uses_timeline) {
					auto const physical = device.GetPhysicalDevice();
					auto const properties = physical.impl.getProperties(physical.GetDispatcher());
					core_timeline = physical.EffectiveApiVersion(properties) >= vk::ApiVersion12;
				}
				stopped = op->StopRequested();
				if (!stopped) {
					stage = "queue submission and presentation";
					vk::Result presentation;
					try {
						presentation = SubmitBatches(
						    device,
						    recordings,
						    completion.get(),
						    [&device, &recordings]<class Sync>(
						        std::size_t index,
						        Sync& sync,
						        vk::Fence fence
						    ) {
							    auto& batch = recordings[index];
							    std::vector<vk::Semaphore> waits;
							    std::vector<vk::Semaphore> signals;
							    std::vector<std::uint64_t> signal_values;
							    std::vector<std::uint64_t> values;
							    vk::TimelineSemaphoreSubmitInfo timeline;
							    vk::SubmitInfo submit;
							    if constexpr (std::is_same_v<Sync, BinarySync>) {
								    for (auto const& semaphore : sync.waits) {
									    waits.push_back(semaphore.get());
								    }
								    signals = sync.signals;
							    } else {
								    for (auto source : batch.dependencies) {
									    auto const& producer = recordings[source];
									    waits.push_back(std::get<Semaphore>(producer.sync).get());
									    values.push_back(producer.point);
								    }
								    batch.point = sync.Signal();
								    signals.push_back(sync.get());
							    }
							    for (auto const& frame : batch.presentations) {
								    if (frame.chain) {
									    waits.push_back(frame.available.get());
									    signals.push_back(frame.ready.get());
								    }
							    }
							    if constexpr (std::is_same_v<Sync, Semaphore>) {
								    values.resize(waits.size());
								    signal_values.resize(signals.size());
								    signal_values.front() = batch.point;
								    timeline.setWaitSemaphoreValues(values)
								        .setSignalSemaphoreValues(signal_values);
								    submit.setPNext(&timeline);
							    }
							    submit.setSignalSemaphores(signals);
							    std::vector<vk::PipelineStageFlags> stages(
							        waits.size(),
							        vk::PipelineStageFlagBits::eAllCommands
							    );
							    submit.setWaitSemaphores(waits).setWaitDstStageMask(stages);
							    if (batch.commands) {
								    submit.setCommandBuffers(batch.commands.get());
							    }
							    recordings[batch.queue_owner].queue->submit(
							        submit,
							        fence,
							        device.GetDispatcher()
							    );
						    }
						);
					} catch (...) {
						/** @brief A failed submission may have no final signal. Drain only borrowed queues. */
						for (auto const& batch : recordings) {
							if (batch.queue) {
								batch.queue->waitIdle(device.GetDispatcher());
							}
							for (auto const& queue : batch.present_queues) {
								queue->waitIdle(device.GetDispatcher());
							}
						}
						throw;
					}

					/** @brief Return exclusive queue loans before suspending for GPU completion. */
					for (auto& batch : recordings) {
						auto queue = std::move(batch.queue);
						batch.present_queues.clear();
					}
					stage = "GPU completion";
					auto const& last = recordings.back();
					auto const status = co_await PendingWait{
					    .device = device,
					    .fence = completion.get(),
					    .semaphore =
					        uses_timeline ? std::get<Semaphore>(last.sync).get() : vk::Semaphore{},
					    .point = last.point,
					    .core_timeline = core_timeline
					};
					if (status != vk::Result::eSuccess) {
						throw vk::SystemError(
						    vk::make_error_code(status),
						    "Vulkan completion query failed"
						);
					}
					if (presentation != vk::Result::eSuccess) {
						throw vk::SystemError(
						    vk::make_error_code(presentation),
						    "Vulkan presentation failed"
						);
					}
					discard.set_active(false);
				}
			}
			if (!stopped && output) {
				stage = "buffer readback";
				auto const& buffer = bindings.resources.at(output->slot);
				auto const device = buffer.GetLogicalDevice();
				auto const size = buffer.GetBufferInfo().size;
				bytes.resize(static_cast<std::size_t>(size));
				if (auto const result = static_cast<vk::Result>(vmaCopyAllocationToMemory(
				        device.get(),
				        buffer.GetAllocation(),
				        0,
				        bytes.data(),
				        size
				    ));
				    result != vk::Result::eSuccess) {
					device.GetDevice().LogAndThrow(result, "vmaCopyAllocationToMemory");
				}
			}
		} catch (...) {
			std::exchange(op, nullptr)->SetError(std::current_exception());
			co_return;
		}

		auto* receiver = std::exchange(op, nullptr);
		if (stopped) {
			receiver->SetStopped();
		} else if (output) {
			receiver->SetValue(std::move(bytes));
		} else {
			receiver->SetValue();
		}
		co_return;
	}

	/** @brief The operation owns its scheduler and execution plan until notification. */
	struct ExecuteOperation {
		mutable fyuu_rhi::execution::details::IOperation* operation;
		CommandScheduler const& scheduler;
		CommandExecutionBindings const& bindings;
		std::span<fyuu_rhi::execution::details::ExecutionBatch const> batches;
		std::optional<fyuu_rhi::execution::ReadbackOutput> output;

		void operator()() const noexcept {
			auto* op = std::exchange(operation, nullptr);
			try {
				RunSubmissions(op, scheduler, bindings, batches, output);
			} catch (...) {
				/// @brief Allocation of the coroutine frame failed before execution started.
				op->SetError(std::current_exception());
			}
		}
	};
} // namespace

namespace fyuu_rhi {
	void EnqueueOperation<vulkan::CommandScheduler, vulkan::CommandExecutionBindings>::operator()(
	    execution::details::IOperation* op,
	    vulkan::CommandScheduler const& scheduler,
	    vulkan::CommandExecutionBindings const& bindings,
	    std::span<execution::details::ExecutionBatch const> batches,
	    std::optional<execution::ReadbackOutput> const& output
	) const {
		if (!scheduler) {
			throw std::logic_error("Cannot submit with an empty Vulkan scheduler");
		}
		tbb::this_task_arena::enqueue(ExecuteOperation{op, scheduler, bindings, batches, output});
	}
} // namespace fyuu_rhi
#endif
