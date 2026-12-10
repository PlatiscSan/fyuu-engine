#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <string>
#endif

#include <cstdio>

#if !defined(__cpp_lib_modules)
#include <cstdint>

#include <array>

#include <condition_variable>
#include <mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <span>

#include <coroutine>

#include <print>
#endif

#include <CLI/CLI.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <boost/scope/scope_exit.hpp>

#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_gbc;
import fyuu_gbc.display;
import fyuu_gbc.input;
import fyuu_engine;

namespace {
	constexpr auto s_default_config_name = "fyuu-gbc.json";
	constexpr std::uint32_t s_frames_in_flight = 2;
	struct BackendOption {
		std::string_view argument;
		fyuu_engine::RenderBackend backend;
		std::string_view label;
	};
	constexpr auto s_backends = std::to_array<BackendOption>(
	    {{"auto", fyuu_engine::RenderBackend::Unknown, "Auto"},
		 {"vulkan", fyuu_engine::RenderBackend::Vulkan, "Vulkan"},
		 {"opengl", fyuu_engine::RenderBackend::OpenGL, "OpenGL"},
		 {"d3d12", fyuu_engine::RenderBackend::DirectX12, "Direct3D 12"},
		 {"metal", fyuu_engine::RenderBackend::Metal, "Metal"},
		 {"webgpu", fyuu_engine::RenderBackend::WebGPU, "WebGPU"}}
	);

#if defined(__APPLE__)
	/** @brief Borrows the Metal layer owned by the SDL view. */
	fyuu_engine::PlatformHandle NativeWindowFromSDL(SDL_MetalView view) {
		auto layer = static_cast<fyuu_engine::PlatformHandle>(SDL_Metal_GetLayer(view));
		if (!layer) {
			throw std::runtime_error{"SDL did not provide a Metal layer"};
		}
		return layer;
	}
#else
	/** @brief Reads the native presentation target for the SDL window's active display system. */
	fyuu_engine::PlatformHandle NativeWindowFromSDL(SDL_Window* window) {
		auto const properties = SDL_GetWindowProperties(window);
		if (!properties) {
			throw std::runtime_error{SDL_GetError()};
		}
#if defined(_WIN32)
		auto handle = static_cast<fyuu_engine::PlatformHandle>(
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)
		);
		if (!handle) {
			throw std::runtime_error{"SDL did not provide a Win32 window handle"};
		}
		return handle;
#elif defined(__linux__)
		if (auto* display = SDL_GetPointerProperty(
		        properties,
		        SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER,
		        nullptr
		    )) {
			auto* surface = SDL_GetPointerProperty(
			    properties,
			    SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER,
			    nullptr
			);
			if (!surface) {
				throw std::runtime_error{"SDL did not provide a Wayland surface"};
			}
			return fyuu_engine::WaylandPlatformHandle{
			    static_cast<decltype(fyuu_engine::WaylandPlatformHandle::display)>(display),
			    static_cast<decltype(fyuu_engine::WaylandPlatformHandle::surface)>(surface)
			};
		}
		auto* display =
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
		auto const handle = SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
		if (!display || !handle) {
			throw std::runtime_error{"SDL did not provide an X11 or Wayland window"};
		}
		return fyuu_engine::X11PlatformHandle{
		    static_cast<decltype(fyuu_engine::X11PlatformHandle::display)>(display),
		    static_cast<decltype(fyuu_engine::X11PlatformHandle::window)>(handle)
		};
#else
#error FyuuGBC requires a desktop presentation target supported by FyuuEngine.
#endif
	}
#endif

	/** @brief Reports whether the host should keep presenting frames. */
	bool ProcessEvents(SDL_Window* window, fyuu_gbc::KeyBindings const& keys) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
			    (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == keys.quit)) {
				return false;
			}
			if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
			    event.button.button == SDL_BUTTON_RIGHT &&
			    event.button.windowID == SDL_GetWindowID(window)) {
				if (!fyuu_gbc::ShowKeyBindings(window, keys)) {
					std::println(stderr, "FyuuGBC: Cannot show key bindings ({})", SDL_GetError());
				}
			}
		}
		return true;
	}

	/** @brief Allows a suspended render observer to retire itself after delivering its result. */
	struct RenderNotification {
		struct promise_type {
			RenderNotification get_return_object() const noexcept {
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

	/** @brief Transfers completed renders from the delivery thread to the SDL event loop. */
	class RenderCompletions {
		struct AwaitingRender {};
		using Slot = std::
		    variant<std::monostate, AwaitingRender, fyuu_engine::RenderResult, std::exception_ptr>;

		std::mutex m_mutex;
		std::condition_variable m_completed;
		std::array<Slot, s_frames_in_flight> m_slots;
		std::uint32_t m_event_type;

	public:
		explicit RenderCompletions(std::uint32_t event_type) : m_event_type(event_type) {
		}

		/** @brief Keeps the slots and SDL event queue alive if the host exits with observers pending. */
		~RenderCompletions() {
			std::unique_lock lock(m_mutex);
			m_completed.wait(lock, [this]() {
				return std::ranges::none_of(m_slots, [](Slot const& slot) {
					return std::holds_alternative<AwaitingRender>(slot);
				});
			});
		}

		RenderNotification Submit(
		    fyuu_engine::Renderer& renderer,
		    fyuu_engine::World const& world,
		    std::span<fyuu_engine::RenderView const> views,
		    std::size_t slot_index
		) {
			{
				std::scoped_lock lock(m_mutex);
				m_slots[slot_index] = AwaitingRender{};
			}
			Slot outcome;
			try {
				outcome = co_await renderer.Render(world, views);
			} catch (...) {
				outcome = std::current_exception();
			}
			std::scoped_lock lock(m_mutex);
			m_slots[slot_index] = std::move(outcome);
			SDL_Event completion{};
			completion.type = m_event_type;
			SDL_PushEvent(&completion);
			m_completed.notify_all();
		}

		std::optional<fyuu_engine::RenderResult> TakeCompleted(std::size_t slot_index) {
			std::scoped_lock lock(m_mutex);
			auto& slot = m_slots[slot_index];
			if (auto const* error = std::get_if<std::exception_ptr>(&slot)) {
				std::rethrow_exception(*error);
			}
			if (auto const* result = std::get_if<fyuu_engine::RenderResult>(&slot)) {
				auto const completed = *result;
				slot = {};
				return completed;
			}
			return std::nullopt;
		}
	};
} // namespace

int main(int argc, char** argv) try {
	CLI::App cli{"Fyuu GBC emulator"};
	std::filesystem::path rom_path;
	std::filesystem::path config_path(s_default_config_name);
	std::uint64_t frame_limit = 0u;
	bool mute = false;
	auto backend = fyuu_engine::RenderBackend::Unknown;
	cli.add_option_function<std::string>(
	       "rom",
	       [&rom_path](std::string_view utf8_path) {
		       rom_path = CLI::to_path(utf8_path);
	       },
	       "GB or GBC cartridge image"
	)
	    ->required();
	cli.add_option_function<std::string>(
	       "--config",
	       [&config_path](std::string_view utf8_path) {
		       config_path = CLI::to_path(utf8_path);
	       },
	       "Key bindings JSON file (created with defaults if missing)"
	)
	    ->default_str(s_default_config_name);
	cli.add_flag("--mute", mute, "Run without a playback device");
	cli.add_option("--frames", frame_limit, "Exit after this many presented frames");
	cli.add_option_function<std::string>(
	       "--backend",
	       [&backend](std::string_view name) {
		       auto const normalized = CLI::ignore_case(std::string{name});
		       for (auto const& option : s_backends) {
			       if (normalized == option.argument) {
				       backend = option.backend;
				       return;
			       }
		       }
		       throw CLI::ValidationError{
		           "--backend",
		           "Expected auto, vulkan, opengl, d3d12, metal or webgpu"
		       };
	       },
	       "Rendering backend: auto, vulkan, opengl, d3d12, metal, webgpu"
	)
	    ->default_str("auto");
	argv = cli.ensure_utf8(argv);
	CLI11_PARSE(cli, argc, argv);

	auto const keys = fyuu_gbc::LoadKeyBindings(config_path);
	fyuu_gbc::Machine machine(rom_path);
	auto const filename = rom_path.stem().u8string();
	std::string_view const cartridge{
	    reinterpret_cast<char const*>(filename.data()),
	    filename.size()
	};
	std::string window_title{"Fyuu GBC | "};
	window_title.append(cartridge);
	if (mute) {
		window_title += " (muted)";
	}
	if (!SDL_Init(SDL_INIT_VIDEO | (mute ? 0u : SDL_INIT_AUDIO))) {
		throw std::runtime_error{SDL_GetError()};
	}
	boost::scope::scope_exit QuitSDL{[]() noexcept {
		SDL_Quit();
	}};
	SDL_AudioSpec const audio_format{
	    SDL_AUDIO_U8,
	    fyuu_gbc::s_audio_channels,
	    fyuu_gbc::s_audio_frequency
	};
	std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> audio{
	    mute ? nullptr :
	           SDL_OpenAudioDeviceStream(
	               SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
	               &audio_format,
	               nullptr,
	               nullptr
	           ),
	    &SDL_DestroyAudioStream
	};
	if (!mute && !audio) {
		throw std::runtime_error{SDL_GetError()};
	}
	SDL_WindowFlags window_flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__APPLE__)
	window_flags |= SDL_WINDOW_METAL;
#endif
	float window_scale = 1.0f;
	SDL_Rect desktop{};
	constexpr int titlebar_space = 48;
	if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &desktop) && desktop.w > 0 &&
	    desktop.h > titlebar_space) {
		window_scale = std::min(
		    {window_scale,
			 static_cast<float>(desktop.w) / fyuu_gbc::s_ui_width,
			 static_cast<float>(desktop.h - titlebar_space) / fyuu_gbc::s_ui_height}
		);
	}
	std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{
	    SDL_CreateWindow(
	        window_title.c_str(),
	        std::max(1, static_cast<int>(fyuu_gbc::s_ui_width * window_scale)),
	        std::max(1, static_cast<int>(fyuu_gbc::s_ui_height * window_scale)),
	        window_flags
	    ),
	    &SDL_DestroyWindow
	};
	if (!window || !SDL_SyncWindow(window.get())) {
		throw std::runtime_error{SDL_GetError()};
	}
#if defined(__APPLE__)
	/// The Metal view keeps the presentation layer alive through GPU teardown.
	std::unique_ptr<void, decltype(&SDL_Metal_DestroyView)> metal_view{
	    SDL_Metal_CreateView(window.get()),
	    &SDL_Metal_DestroyView
	};
	if (!metal_view) {
		throw std::runtime_error{SDL_GetError()};
	}
	auto const native_window = NativeWindowFromSDL(metal_view.get());
#else
	auto const native_window = NativeWindowFromSDL(window.get());
#endif
	int width = 0, height = 0;
	if (!SDL_GetWindowSizeInPixels(window.get(), &width, &height) || width <= 0 || height <= 0) {
		throw std::runtime_error{"SDL did not provide the window's pixel dimensions"};
	}

	fyuu_engine::host::Application application(
	    window,
	    [&window, &keys]() {
		    return ProcessEvents(window.get(), keys);
	    },
	    {.application_name = "FyuuGBC", .application_version = {}}
	);
	auto& engine = application.GetRuntime();
	auto renderer = engine.CreateRenderer(backend);
	auto const selected_backend = renderer.GetBackend();
	auto const selected = std::ranges::find(s_backends, selected_backend, &BackendOption::backend);
	if (selected == s_backends.end()) {
		throw std::runtime_error{"The renderer reported an unrecognized backend"};
	}
	std::println("Rendering backend={}", selected->argument);
	auto world = engine.CreateWorld();
	auto camera = world.PlaceCamera(
	    {.position = {fyuu_gbc::s_ui_width / 2.0f, fyuu_gbc::s_ui_height / 2.0f, -1.0f},
		 .projection =
		     fyuu_engine::OrthographicProjection{.vertical_size = float(fyuu_gbc::s_ui_height)}}
	);
	camera.Activate();
	auto output = renderer.CreateOutput(
	    {.width = static_cast<std::uint32_t>(width),
		 .height = static_cast<std::uint32_t>(height),
		 .window = native_window,
		 .frames_in_flight = s_frames_in_flight,
		 .vertical_sync = false}
	);
	auto const output_width = static_cast<float>(width);
	auto const output_height = static_cast<float>(height);
	auto const view_scale =
	    std::min(output_width / fyuu_gbc::s_ui_width, output_height / fyuu_gbc::s_ui_height);
	auto const view_width = std::min(output_width, fyuu_gbc::s_ui_width * view_scale);
	auto const view_height = std::min(output_height, fyuu_gbc::s_ui_height * view_scale);
	std::array views{fyuu_engine::RenderView{
	    .camera_id = camera.GetID(),
	    .output_id = output.get(),
	    .viewport =
	        {(output_width - view_width) / 2,
			 (output_height - view_height) / 2,
			 view_width,
			 view_height},
	    .readback = {}
	}};
	fyuu_gbc::Display display(world, selected->label, renderer.GetDeviceInfo().name);
	auto const render_completed_event = SDL_RegisterEvents(1);
	if (render_completed_event == 0) {
		throw std::runtime_error{SDL_GetError()};
	}
	RenderCompletions renders(render_completed_event);
	std::uint64_t submitted = 0u;
	std::uint64_t completed = 0u;
	bool audio_playing = false;
	auto deadline = SDL_GetTicksNS();
	auto fps_sample_started = deadline;
	auto frames_at_sample_start = completed;
	while (true) {
		bool const running = application.PumpEvents();
		while (completed != submitted) {
			auto const result = renders.TakeCompleted(completed % s_frames_in_flight);
			if (!result) {
				break;
			}
			if (result->rendered_views != 1u || result->rendered_outputs != 1u) {
				throw std::runtime_error{"The LCD camera did not render to the window"};
			}
			++completed;
			if (completed % 60u == 0u) {
				machine.SaveBattery(rom_path);
			}
		}
		if (audio && !audio_playing && completed != 0u) {
			if (!SDL_ResumeAudioStreamDevice(audio.get())) {
				throw std::runtime_error{SDL_GetError()};
			}
			audio_playing = true;
		}

		auto const now = SDL_GetTicksNS();
		auto const fps_elapsed = now - fps_sample_started;
		if (fps_elapsed >= SDL_SECONDS_TO_NS(1)) {
			auto const frames_per_second = static_cast<double>(completed - frames_at_sample_start) *
			    SDL_NS_PER_SECOND / static_cast<double>(fps_elapsed);
			display.UpdateFrameRate(frames_per_second);
			fps_sample_started = now;
			frames_at_sample_start = completed;
		}

		bool const can_submit = running && (frame_limit == 0u || submitted < frame_limit);
		if (!can_submit && completed == submitted) {
			/// @brief Close the visible window while the renderer releases its presentation resources.
			if (!running && !SDL_HideWindow(window.get())) {
				std::println(stderr, "FyuuGBC: Cannot hide the window ({})", SDL_GetError());
			}
			break;
		}
		if (!can_submit || submitted - completed == s_frames_in_flight) {
			/// @brief The timeout also covers a completion event that SDL could not enqueue.
			constexpr int wakeup_timeout_ms = 100;
			SDL_Event discarded;
			SDL_WaitEventTimeout(running ? nullptr : &discarded, wakeup_timeout_ms);
			continue;
		}
		if (now < deadline) {
			SDL_DelayPrecise(deadline - now);
			continue;
		}
		if (now - deadline >= fyuu_gbc::s_frame_nanoseconds) {
			deadline = now;
		}

		auto const frame = machine.AdvanceFrame(fyuu_gbc::ReadButtons(keys));
		if (audio && !frame.samples.empty() &&
		    !SDL_PutAudioStreamData(
		        audio.get(),
		        frame.samples.data(),
		        static_cast<int>(frame.samples.size())
		    )) {
			throw std::runtime_error{SDL_GetError()};
		}
		display.UpdatePixels(frame.pixels);
		renders.Submit(renderer, world, views, submitted % s_frames_in_flight);
		++submitted;
		deadline += fyuu_gbc::s_frame_nanoseconds;
	}
	machine.SaveBattery(rom_path);
	std::println("Presented {} frames", completed);
	return 0;
} catch (std::exception const& error) {
	std::println(stderr, "FyuuGBC: {}", error.what());
	return 1;
}
