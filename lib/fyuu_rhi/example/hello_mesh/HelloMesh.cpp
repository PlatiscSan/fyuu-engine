#include <version>
#if !defined(__cpp_lib_modules) && defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
#include <execution>
#endif // !defined(__cpp_lib_modules) && defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
#if !defined(__cpp_lib_modules)
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <algorithm>
#include <iterator>

#include <string>
#endif // !defined(__cpp_lib_modules)

#include <cstdio>

#if !defined(__cpp_lib_modules)
#include <cstdint>

#include <array>

#include <atomic>

#include <string_view>

#include <format>

#include <print>
#endif // !defined(__cpp_lib_modules)

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <boost/scope/scope_exit.hpp>

#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import fyuu_rhi;
import fyuu_rhi_example_window;

namespace {
	constexpr unsigned char s_shader_bytes[]{
#if defined(FYUU_RHI_EXAMPLE_SHADER_BYTES)
	    FYUU_RHI_EXAMPLE_SHADER_BYTES
#else
#embed "hello_mesh.slang"
#endif // defined(FYUU_RHI_EXAMPLE_SHADER_BYTES)
	};

	enum class Status { Pending, Completed, Failed, Stopped };

	/** @brief Reports command graph completion to the window thread. */
	struct Receiver {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		using receiver_concept = std::execution::receiver_tag;
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L

		std::atomic<Status>& status;
		std::exception_ptr& failure;

		struct Environment {};

		Environment get_env() const noexcept {
			return {};
		}

		void set_value() && noexcept {
			status.store(Status::Completed, std::memory_order_release);
		}

		void set_error(std::exception_ptr error) && noexcept {
			failure = std::move(error);
			status.store(Status::Failed, std::memory_order_release);
		}

		void set_stopped() && noexcept {
			status.store(Status::Stopped, std::memory_order_release);
		}
	};
} // namespace

int main(int argc, char** argv) try {
	using namespace fyuu_rhi;
	using namespace fyuu_rhi::execution;

	auto const available = EnumerateBackends();
	auto backend = available.front();
	if (argc > 1) {
		constexpr std::pair<std::string_view, Backend> names[]{
		    {"d3d12", Backend::DirectX12},
		    {"vulkan", Backend::Vulkan},
		    {"opengl", Backend::OpenGL}
		};
		std::string_view const requested(argv[1]);
		auto const selected = std::ranges::find_if(names, [requested](auto const& entry) {
			return entry.first == requested;
		});
		if (argc != 2 || selected == std::end(names) ||
		    !std::ranges::contains(available, selected->second)) {
			std::println(stderr, "Usage: FyuuRHIHelloMesh [d3d12|vulkan|opengl]");
			return 1;
		}
		backend = selected->second;
	}

	if (!SDL_Init(SDL_INIT_VIDEO)) {
		throw std::runtime_error(SDL_GetError());
	}
	boost::scope::scope_exit QuitSDL{[]() noexcept {
		SDL_Quit();
	}};
	auto const title = std::format(
	    "FyuuRHI Hello Mesh [{}]", s_example_backend_names[std::to_underlying(backend)]
	);
	std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
	    SDL_CreateWindow(title.c_str(), 800, 600, s_example_window_flags),
	    SDL_DestroyWindow
	);
	if (!window) {
		throw std::runtime_error(SDL_GetError());
	}

	auto target = CreateExamplePresentationTarget(window.get());
	int pixel_width = 0, pixel_height = 0;
	if (!SDL_GetWindowSizeInPixels(window.get(), &pixel_width, &pixel_height) ||
	    pixel_width <= 0 || pixel_height <= 0) {
		throw std::runtime_error("SDL window has no drawable pixels");
	}
	auto const width = static_cast<std::uint32_t>(pixel_width);
	auto const height = static_cast<std::uint32_t>(pixel_height);

	Instance instance(backend, {.application_name = "HelloMesh", .engine_name = "FyuuRHI"});
	auto adapters = instance.EnumeratePhysicalDevices(
	    Instance::PhysicalDeviceOrder::BestPerformance,
	    Instance::PhysicalDevice::Capabilities{.mesh_shader = true}
	);
	if (adapters.empty()) {
		throw std::runtime_error("The backend exposes no physical device with mesh shaders");
	}
	auto device = adapters.front().CreateLogicalDevice();
	auto scheduler = device.CreateScheduler();

	using Program = pipeline::SlangPipelineProgramDescriptor;
	std::array const modules{Program::Module{
	    .name = "hello_mesh",
	    .source = std::string(reinterpret_cast<char const*>(s_shader_bytes), sizeof(s_shader_bytes))
	}};
	std::array const entries{
	    Program::EntryPoint{"meshMain", pipeline::Stage::Mesh},
	    Program::EntryPoint{"fragmentMain", pipeline::Stage::Fragment}
	};
	constexpr DrawMeshTasks torus_meshlets{.group_count_x = 12u, .group_count_y = 6u};
	auto const aspect = static_cast<float>(width) / static_cast<float>(height);
	std::array const macros{
	    Program::Macro{"TORUS_RING_MESHLETS", std::to_string(torus_meshlets.group_count_x)},
	    Program::Macro{"TORUS_TUBE_MESHLETS", std::to_string(torus_meshlets.group_count_y)},
	    Program::Macro{"TORUS_VIEW_ASPECT", std::to_string(aspect)}
	};

	using enum ResourceFlagBits;
	constexpr auto color_format = R8G8B8A8Unorm;
	constexpr auto depth_format = D32Float;
	constexpr std::array targets{pipeline::ColorTargetState{.format = color_format}};
	auto pipeline = device.CreateGraphicsPipeline({
	    .program = {.modules = modules, .entry_points = entries, .macros = macros},
	    .depth_stencil = pipeline::DepthStencilState{
	        .format = depth_format,
	        .depth_test_enabled = true,
	        .depth_write_enabled = true,
	        .depth_compare = pipeline::CompareOperation::Less
	    },
	    .color_targets = targets
	});

	ResourceFlags const color_flags{
	    DeviceLocal, Texture2D, TextureView2D, TextureViewAspectAll,
	    Sample1, color_format, RenderAttachment, CopySRC
	};
	ResourceFlags const depth_flags{
	    DeviceLocal, Texture2D, TextureView2D, TextureViewAspectAll,
	    Sample1, depth_format, RenderAttachment
	};
	auto color = device.CreateTexture(width, height, 1u, 1u, color_flags);
	auto color_view = color.CreateTextureView(0u, 1u, 0u, 1u, color_flags);
	auto depth = device.CreateTexture(width, height, 1u, 1u, depth_flags);
	auto depth_view = depth.CreateTextureView(0u, 1u, 0u, 1u, depth_flags);

	auto graph = scheduler.schedule();
	auto const color_slot = graph.RegisterResource(color);
	auto const color_view_slot = graph.RegisterView(color_view);
	auto const depth_slot = graph.RegisterResource(depth);
	auto const depth_view_slot = graph.RegisterView(depth_view);
	auto const pipeline_slot = graph.RegisterPipeline(pipeline);

	auto draw = graph.CreateNode(QueueType::Graphics);
	draw.Access({color_slot, AccessMode::Write, ResourceUsage::ColorAttachment, {}})
	    .Access({depth_slot, AccessMode::Write, ResourceUsage::DepthStencilAttachment, {}})
	    .Record(BeginRendering{
	        .area = {0, 0, width, height},
	        .colors = {{.resource = color_slot, .view = color_view_slot, .clear = {0.04f, 0.05f, 0.08f, 1.0f}}},
	        .depth_stencil = DepthStencilAttachment{
	            .resource = depth_slot, .view = depth_view_slot, .depth_store = StoreOperation::Discard
	        }
	    })
	    .Record(Viewport{.width = static_cast<float>(width), .height = static_cast<float>(height)})
	    .Record(Scissor{.width = width, .height = height})
	    .Record(BindPipeline{pipeline_slot})
	    .Record(torus_meshlets)
	    .Record(EndRendering{});
	graph.CreateNode(QueueType::Present, draw)
	    .Access({color_slot, AccessMode::Read, ResourceUsage::PresentationSource, {}})
	    .Record(Present{.source = color_slot});
	graph.SetPresentationTarget(target.handle);

	std::atomic<Status> status{Status::Pending};
	std::exception_ptr failure;
	auto operation = graph.connect(Receiver{status, failure});
	operation.start();

	bool closing = false;
	SDL_Event event;
	for (;;) {
		auto const current = status.load(std::memory_order_acquire);
		if (current == Status::Failed) {
			std::rethrow_exception(failure);
		}
		if (current == Status::Stopped) {
			throw std::runtime_error("Draw stopped");
		}
		if (current == Status::Pending) {
			/// @brief Keep the operation and window alive until the receiver finishes.
			if (!SDL_WaitEventTimeout(&event, 16)) {
				continue;
			}
		} else if (closing) {
			return 0;
		} else if (!SDL_WaitEvent(&event)) {
			throw std::runtime_error(SDL_GetError());
		}
		if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
		    (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE)) {
			closing = true;
		}
	}
} catch (std::exception const& error) {
	std::println(stderr, "FyuuRHIHelloMesh: {}", error.what());
	return 1;
}
