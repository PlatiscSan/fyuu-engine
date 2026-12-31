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

#include <string>
#endif // !defined(__cpp_lib_modules)

#include <cstdio>

#if !defined(__cpp_lib_modules)
#include <cstdint>

#include <array>

#include <atomic>

#include <string_view>

#include <span>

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
#embed "hello_ray_tracing.slang"
#endif // defined(FYUU_RHI_EXAMPLE_SHADER_BYTES)
	};

	enum class Material : std::uint32_t { Ground, Blue, Copper };

	/** @brief Places a scaled unit cube in the scene using the RHI's row-major transform. */
	fyuu_rhi::AccelerationStructureInstance PlaceBox(
	    std::uintptr_t cube_address,
	    std::array<float, 3> const& center,
	    std::array<float, 3> const& size,
	    Material material
	) {
		auto const [x, y, z] = center;
		auto const [width, height, depth] = size;
		return {
		    .bottom_level = cube_address,
		    .transform = {width, 0.0f, 0.0f, x, 0.0f, height, 0.0f, y, 0.0f, 0.0f, depth, z},
		    .instance_id = static_cast<std::uint32_t>(material)
		};
	}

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
	auto const default_backend = available.front() == Backend::DirectX12 ? "d3d12" : "vulkan";
	std::string_view const backend_name = argc > 1 ? argv[1] : default_backend;
	if (argc > 2 || (backend_name != "d3d12" && backend_name != "vulkan")) {
		std::println(stderr, "Usage: FyuuRHIHelloRayTracing [d3d12|vulkan]");
		return 1;
	}
	auto const backend = backend_name == "vulkan" ? Backend::Vulkan : Backend::DirectX12;
	if (!std::ranges::contains(available, backend)) {
		throw std::invalid_argument("The selected ray tracing backend is unavailable");
	}

	if (!SDL_Init(SDL_INIT_VIDEO)) {
		throw std::runtime_error(SDL_GetError());
	}
	boost::scope::scope_exit QuitSDL{[]() noexcept {
		SDL_Quit();
	}};
	auto const title = std::format(
	    "FyuuRHI Hello Ray Tracing [{}]", s_example_backend_names[std::to_underlying(backend)]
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

	Instance instance(backend, {.application_name = "HelloRayTracing", .engine_name = "FyuuRHI"});
	auto adapters = instance.EnumeratePhysicalDevices(
	    Instance::PhysicalDeviceOrder::BestPerformance,
	    Instance::PhysicalDevice::Capabilities{
	        .ray_tracing_pipeline = true, .acceleration_structure = true
	    }
	);
	if (adapters.empty()) {
		throw std::runtime_error("The backend exposes no physical device with ray tracing");
	}
	auto device = adapters.front().CreateLogicalDevice();
	auto scheduler = device.CreateScheduler();

	constexpr auto cube_vertices = [] {
		constexpr float low = -0.5f, high = 0.5f;
		constexpr std::array corners{
		    std::array{low, low, low},
		    std::array{high, low, low},
		    std::array{high, high, low},
		    std::array{low, high, low},
		    std::array{low, low, high},
		    std::array{high, low, high},
		    std::array{high, high, high},
		    std::array{low, high, high}
		};
		constexpr std::array triangle_indices{0u, 3u, 2u, 0u, 2u, 1u, 4u, 5u, 6u, 4u, 6u, 7u,
		                                      0u, 4u, 7u, 0u, 7u, 3u, 1u, 2u, 6u, 1u, 6u, 5u,
		                                      0u, 1u, 5u, 0u, 5u, 4u, 3u, 7u, 6u, 3u, 6u, 2u};
		std::array<std::array<float, 3>, triangle_indices.size()> vertices;
		std::ranges::transform(triangle_indices, vertices.begin(), [&corners](auto corner) {
			return corners[corner];
		});
		return vertices;
	}();
	auto const vertex_bytes = std::as_bytes(std::span(cube_vertices));
	auto geometry = device.CreateBuffer(
	    vertex_bytes.size(),
	    {ResourceFlagBits::HostVisible, ResourceFlagBits::AccelerationStructureInput}
	);
	geometry.Map({.size = vertex_bytes.size()}).Write(vertex_bytes);

	constexpr auto cube_vertex_count = static_cast<std::uint32_t>(cube_vertices.size());
	auto blas = device.CreateBottomLevelAccelerationStructure(cube_vertex_count);
	auto const cube_address = blas.GetBottomLevelAddress();
	constexpr float floor_thickness = 0.12f, blue_height = 1.8f, copper_height = 1.05f;
	std::array const instances{
	    PlaceBox(
	        cube_address,
	        {0.0f, -floor_thickness / 2, 0.0f},
	        {12.0f, floor_thickness, 12.0f},
	        Material::Ground
	    ),
	    PlaceBox(
	        cube_address,
	        {-0.95f, blue_height / 2, 0.0f},
	        {1.25f, blue_height, 1.25f},
	        Material::Blue
	    ),
	    PlaceBox(
	        cube_address,
	        {0.95f, copper_height / 2, -0.4f},
	        {1.3f, copper_height, 1.3f},
	        Material::Copper
	    )
	};
	auto tlas = device.CreateTopLevelAccelerationStructure(instances);

	using Program = pipeline::SlangPipelineProgramDescriptor;
	std::array const modules{Program::Module{
	    .name = "hello_ray_tracing",
	    .source = std::string(reinterpret_cast<char const*>(s_shader_bytes), sizeof(s_shader_bytes))
	}};
	std::array const entries{
	    Program::EntryPoint{"rayGeneration", pipeline::Stage::RayGeneration},
	    Program::EntryPoint{"miss", pipeline::Stage::Miss},
	    Program::EntryPoint{"closestHit", pipeline::Stage::ClosestHit}
	};
	constexpr std::uint32_t closest_hit_entry = 2u;
	constexpr std::array hit_groups{
	    pipeline::RayTracingPipelineDescriptor::HitGroup{.closest_hit = closest_hit_entry}
	};
	constexpr auto ray_payload_bytes = 4u * sizeof(float) + sizeof(std::uint32_t);
	auto pipeline = device.CreateRayTracingPipeline(
	    {.program = {.modules = modules, .entry_points = entries},
		 .hit_groups = hit_groups,
		 .max_payload_size = ray_payload_bytes}
	);

	ResourceFlags const output_flags{
	    ResourceFlagBits::DeviceLocal,
	    ResourceFlagBits::Texture2D,
	    ResourceFlagBits::TextureView2D,
	    ResourceFlagBits::TextureViewAspectAll,
	    ResourceFlagBits::Sample1,
	    ResourceFlagBits::R8G8B8A8Unorm,
	    ResourceFlagBits::StorageBinding,
	    ResourceFlagBits::CopySRC
	};
	auto output = device.CreateTexture(width, height, 1u, 1u, output_flags);
	auto output_view = output.CreateTextureView(0u, 1u, 0u, 1u, output_flags);
	auto group_builder = pipeline.CreateResourceGroupBuilder("Scene");
	group_builder.BindAccelerationStructure("scene", tlas);
	group_builder.BindView("outputImage", output_view);
	auto resource_group = group_builder.Build();

	auto graph = scheduler.schedule();
	auto const geometry_slot = graph.RegisterResource(geometry);
	auto const blas_slot = graph.RegisterResource(blas);
	auto const tlas_slot = graph.RegisterResource(tlas);
	auto const output_slot = graph.RegisterResource(output);
	auto const pipeline_slot = graph.RegisterPipeline(pipeline);
	auto const group_slot = graph.RegisterResourceGroup(resource_group);

	auto build_blas = graph.CreateNode(QueueType::Compute);
	build_blas
	    .Access({geometry_slot, AccessMode::Read, ResourceUsage::AccelerationStructureInput, {}})
	    .Access({blas_slot, AccessMode::Write, ResourceUsage::AccelerationStructure, {}})
	    .Record(BuildAccelerationStructure{.destination = blas_slot, .input = geometry_slot});
	auto build_tlas = graph.CreateNode(QueueType::Compute, build_blas);
	build_tlas.Access({blas_slot, AccessMode::Read, ResourceUsage::AccelerationStructure, {}})
	    .Access({tlas_slot, AccessMode::Write, ResourceUsage::AccelerationStructure, {}})
	    .Record(BuildAccelerationStructure{.destination = tlas_slot});
	auto trace = graph.CreateNode(QueueType::Compute, build_tlas);
	trace.Access({blas_slot, AccessMode::Read, ResourceUsage::AccelerationStructure, {}})
	    .Access({tlas_slot, AccessMode::Read, ResourceUsage::AccelerationStructure, {}})
	    .Access({output_slot, AccessMode::Write, ResourceUsage::Storage, {}})
	    .Record(BindPipeline{pipeline_slot})
	    .Record(BindResourceGroup{.group = group_slot})
	    .Record(TraceRays{.width = width, .height = height});
	graph.CreateNode(QueueType::Present, trace)
	    .Access({output_slot, AccessMode::Read, ResourceUsage::PresentationSource, {}})
	    .Record(Present{.source = output_slot});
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
			throw std::runtime_error("Ray tracing stopped");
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
	std::println(stderr, "FyuuRHIHelloRayTracing: {}", error.what());
	return 1;
}
