#include <version>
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

#include <future>

#include <string_view>

#include <span>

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
	    fyuu_rhi::Resource const* cube,
	    std::array<float, 3> const& center,
	    std::array<float, 3> const& size,
	    Material material
	) {
		auto const [x, y, z] = center;
		auto const [width, height, depth] = size;
		return {
		    .bottom_level = cube,
		    .transform = {width, 0.0f, 0.0f, x, 0.0f, height, 0.0f, y, 0.0f, 0.0f, depth, z},
		    .instance_id = static_cast<std::uint32_t>(material)
		};
	}

	/** @brief Returns the submitted resources or an error to the window thread. */
	struct Receiver {
		std::promise<fyuu_rhi::execution::CommandGraphResources> completion;

		struct Environment {};

		Environment get_env() const noexcept {
			return {};
		}

		void RecoverBindings(fyuu_rhi::execution::CommandGraphResources&&) noexcept {
		}

		void set_value(fyuu_rhi::execution::CommandGraphResources&& resources) && noexcept {
			completion.set_value(std::move(resources));
		}

		void set_error(std::exception_ptr error) && noexcept {
			completion.set_exception(std::move(error));
		}

		void set_stopped() && noexcept {
			completion.set_exception(
			    std::make_exception_ptr(std::runtime_error("Ray tracing stopped"))
			);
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
	std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
	    SDL_CreateWindow("FyuuRHI Hello Ray Tracing", 800, 600, s_example_window_flags),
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
	auto adapters = instance.EnumeratePhysicalDevices();
	auto device =
	    adapters.BestPerformanceWith({.ray_tracing_pipeline = true, .acceleration_structure = true})
	        .CreateLogicalDevice();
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
	constexpr float floor_thickness = 0.12f, blue_height = 1.8f, copper_height = 1.05f;
	std::array const instances{
	    PlaceBox(
	        &blas.structure,
	        {0.0f, -floor_thickness / 2, 0.0f},
	        {12.0f, floor_thickness, 12.0f},
	        Material::Ground
	    ),
	    PlaceBox(
	        &blas.structure,
	        {-0.95f, blue_height / 2, 0.0f},
	        {1.25f, blue_height, 1.25f},
	        Material::Blue
	    ),
	    PlaceBox(
	        &blas.structure,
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
	std::array const bindings{
	    pipeline::ResourceBinding{
	        .slot = 0u,
	        .value = pipeline::BindingValue::FromAccelerationStructure(tlas.structure)
	    },
	    pipeline::ResourceBinding{
	        .slot = 1u,
	        .value = pipeline::BindingValue::FromView(output_view)
	    }
	};
	auto resource_group = pipeline.CreatePipelineResourceGroup(0u, bindings);

	auto graph = scheduler.schedule();
	auto const geometry_slot = graph.RegisterResource();
	auto const blas_slot = graph.RegisterResource();
	auto const blas_scratch_slot = graph.RegisterResource();
	auto const instances_slot = graph.RegisterResource();
	auto const tlas_slot = graph.RegisterResource();
	auto const tlas_scratch_slot = graph.RegisterResource();
	auto const output_slot = graph.RegisterResource();
	auto const pipeline_slot = graph.RegisterPipeline();
	auto const group_slot = graph.RegisterResourceGroup();

	auto build_blas = graph.CreateNode(QueueType::Compute);
	build_blas
	    .Access({geometry_slot, AccessMode::Read, ResourceUsage::AccelerationStructureInput, {}})
	    .Access({blas_slot, AccessMode::Write, ResourceUsage::AccelerationStructure, {}})
	    .Access(
	        {blas_scratch_slot, AccessMode::Write, ResourceUsage::AccelerationStructureScratch, {}}
	    )
	    .Record(
	        BuildAccelerationStructure{
	            .destination = blas_slot,
	            .input = geometry_slot,
	            .scratch = blas_scratch_slot
	        }
	    );
	auto build_tlas = graph.CreateNode(QueueType::Compute, build_blas);
	build_tlas.Access({blas_slot, AccessMode::Read, ResourceUsage::AccelerationStructure, {}})
	    .Access({instances_slot, AccessMode::Read, ResourceUsage::AccelerationStructureInput, {}})
	    .Access({tlas_slot, AccessMode::Write, ResourceUsage::AccelerationStructure, {}})
	    .Access(
	        {tlas_scratch_slot, AccessMode::Write, ResourceUsage::AccelerationStructureScratch, {}}
	    )
	    .Record(
	        BuildAccelerationStructure{
	            .destination = tlas_slot,
	            .input = instances_slot,
	            .scratch = tlas_scratch_slot
	        }
	    );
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

	Receiver receiver;
	auto completion = receiver.completion.get_future();
	auto operation = std::move(graph).connect(std::move(receiver));
	operation.BindResource(geometry_slot, std::move(geometry));
	operation.BindResource(blas_slot, std::move(blas.structure));
	operation.BindResource(blas_scratch_slot, std::move(blas.scratch));
	operation.BindResource(instances_slot, std::move(tlas.instance_input));
	operation.BindResource(tlas_slot, std::move(tlas.structure));
	operation.BindResource(tlas_scratch_slot, std::move(tlas.scratch));
	operation.BindResource(output_slot, std::move(output));
	operation.BindPipeline(pipeline_slot, std::move(pipeline));
	operation.BindResourceGroup(group_slot, std::move(resource_group));
	operation.SetPresentationTarget(target.handle);
	operation.start();
	auto frame = completion.get();

	SDL_Event event;
	while (SDL_WaitEvent(&event)) {
		if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
		    (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE)) {
			return 0;
		}
	}
	throw std::runtime_error(SDL_GetError());
} catch (std::exception const& error) {
	std::println(stderr, "FyuuRHIHelloRayTracing: {}", error.what());
	return 1;
}
