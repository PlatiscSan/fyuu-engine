#include <version>
#include <cstdlib>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <stdexcept>

#include <string>

#include <cstdio>

#include <array>

#include <string_view>

#include <filesystem>

#include <print>
#endif
#include <CLI/CLI.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_system.h>
#include <boost/scope/scope_exit.hpp>
#include <frozen/map.h>
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import walking_simulator;

/** @brief Maps command-line backend names to RHI backends. */
static constexpr frozen::map<std::string_view, walking_simulator::Backend, 6> s_backends{
    {"auto", walking_simulator::Backend::Unknown},
    {"vulkan", walking_simulator::Backend::Vulkan},
    {"opengl", walking_simulator::Backend::OpenGL},
    {"d3d12", walking_simulator::Backend::DirectX12},
    {"metal", walking_simulator::Backend::Metal},
    {"webgpu", walking_simulator::Backend::WebGPU}
};

/** @brief Runs the walking simulator and reports failures through the process exit status. */
int main(int argc, char** argv) {

	walking_simulator::ApplicationOptions options;

	CLI::App arguments{"Walking Simulator"};
	arguments.add_flag("--vsync", options.vsync, "Enable vertical sync");
	arguments.add_option("--frames", options.frame_limit, "Exit after this many frames");
	arguments.add_option(
	    "--seed",
	    options.seed,
	    "Terrain seed (uint32); omitted selects a random seed"
	);
	arguments.add_option_function<std::string>(
	    "--backend",
	    [&options](std::string_view name) {
		    auto selected = s_backends.find(CLI::ignore_case(std::string{name}));
		    if (selected == s_backends.end()) {
			    throw CLI::ValidationError{
			        "--backend",
			        "Expected auto, vulkan, opengl, d3d12, metal or webgpu"
			    };
		    }
		    options.backend = selected->second;
	    },
	    "Rendering backend: auto, vulkan, opengl, d3d12, metal, webgpu"
	);

	try {
		arguments.parse(argc, argv);
		std::println("Terrain seed={}", options.seed);
		if (!SDL_Init(SDL_INIT_VIDEO)) {
			throw std::runtime_error{SDL_GetError()};
		}
		boost::scope::scope_exit QuitSDL{[]() noexcept {
			SDL_Quit();
		}};
#if defined(__ANDROID__)
		auto const* cache_path = SDL_GetAndroidCachePath();
		auto const* storage_path = SDL_GetAndroidInternalStoragePath();
		if (!cache_path || !*cache_path || !storage_path || !*storage_path) {
			throw std::runtime_error{SDL_GetError()};
		}
		auto const log_directory = std::filesystem::path{storage_path} / "log";
#else
		std::filesystem::path const log_directory{"log"};
#endif
		std::array const log_channels{
		    fyuu_engine::LogChannelOptions{fyuu_engine::LogSource::Log, log_directory / "Log.log"},
		    fyuu_engine::LogChannelOptions{
		        fyuu_engine::LogSource::Runtime,
		        log_directory / "Runtime.log"
		    },
		    fyuu_engine::LogChannelOptions{fyuu_engine::LogSource::RHI, log_directory / "RHI.log"}
		};
		fyuu_engine::LogOptions logging{{fyuu_engine::ConfigurationType::Log, nullptr}, log_channels};
		fyuu_engine::RuntimeDescriptor engine_descriptor;
		engine_descriptor.application_name = "Walking Simulator";
		engine_descriptor.subsystems =
		    fyuu_engine::Subsystem::Log | fyuu_engine::Subsystem::Physics;
		engine_descriptor.next = &logging;
#if defined(__ANDROID__)
		engine_descriptor.cache_root = cache_path;
#endif
		fyuu_engine::Runtime runtime(engine_descriptor);
		walking_simulator::Application application(runtime, options);
		application.Execute();
		return EXIT_SUCCESS;
	} catch (CLI::CallForHelp const&) {
		std::println("{}", arguments.help());
		return EXIT_SUCCESS;
	} catch (CLI::ParseError const& error) {
		std::println(stderr, "Error: {}", error.what());
		return arguments.exit(error);
	} catch (std::exception const& error) {
		std::println(stderr, "Error: {}", error.what());
		return EXIT_FAILURE;
	}
}
