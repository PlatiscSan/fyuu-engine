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
#if defined(__linux__)
#include <X11/Xlib.h>
#endif

#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_gbc;
import fyuu_gbc.display;
import fyuu_gbc.input;
import fyuu_engine;

namespace {
	constexpr auto s_default_config_name = "fyuu-gbc.yaml";
	constexpr std::uint32_t s_frames_in_flight = 2;
	constexpr auto s_fullscreen_key = SDL_SCANCODE_RETURN;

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

	/** @brief Selects an exact pixel resolution at the closest available refresh rate. */
	std::optional<SDL_DisplayMode> FindExclusiveDisplayMode(
	    SDL_Window* window,
	    std::optional<fyuu_gbc::Resolution> resolution
	) {
#if defined(__linux__)
		auto const properties = SDL_GetWindowProperties(window);
		if (properties == 0) {
			return std::nullopt;
		}
		if (SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr)) {
			SDL_SetError("The Wayland compositor does not provide exclusive display modes");
			return std::nullopt;
		}
		auto* x11_display = static_cast<::Display*>(
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr)
		);
		int opcode, event_base, error_base;
		if (x11_display &&
		    XQueryExtension(x11_display, "XWAYLAND", &opcode, &event_base, &error_base)) {
			SDL_SetError("XWayland emulates fullscreen display modes");
			return std::nullopt;
		}
#endif
		auto const display = SDL_GetDisplayForWindow(window);
		if (display == 0) {
			return std::nullopt;
		}
		auto const* current = SDL_GetCurrentDisplayMode(display);
		if (!current) {
			return std::nullopt;
		}
		auto const PixelExtent = [](SDL_DisplayMode const& mode) {
			return fyuu_gbc::Resolution{
			    static_cast<int>(SDL_round(static_cast<double>(mode.w) * mode.pixel_density)),
			    static_cast<int>(SDL_round(static_cast<double>(mode.h) * mode.pixel_density))
			};
		};
		auto const target = resolution.value_or(PixelExtent(*current));
		std::unique_ptr<SDL_DisplayMode* [], decltype(&SDL_free)> modes {
			SDL_GetFullscreenDisplayModes(display, nullptr), SDL_free
		};
		if (!modes) {
			return std::nullopt;
		}
		SDL_DisplayMode const* best = nullptr;
		for (auto const* entry = modes.get(); *entry; ++entry) {
			auto const& mode = **entry;
			auto const size = PixelExtent(mode);
			if (size.width == target.width && size.height == target.height &&
			    (!best ||
			     SDL_fabsf(mode.refresh_rate - current->refresh_rate) <
			         SDL_fabsf(best->refresh_rate - current->refresh_rate))) {
				best = &mode;
			}
		}
		if (!best) {
			SDL_SetError("No exclusive display mode for %dx%d", target.width, target.height);
			return std::nullopt;
		}
		return *best;
	}

	/** @brief Applies the chosen window mode before the host submits another frame. */
	bool SetWindowMode(SDL_Window* window, fyuu_gbc::DisplaySettings settings) {
		if (settings.mode == fyuu_gbc::WindowMode::Windowed) {
			if (!SDL_SetWindowFullscreen(window, false) || !SDL_SyncWindow(window)) {
				return false;
			}
			return (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) == 0 ||
			    SDL_SetError("The window manager did not restore windowed mode");
		}
		bool const exclusive = settings.mode == fyuu_gbc::WindowMode::Fullscreen;
		auto const mode =
		    exclusive ? FindExclusiveDisplayMode(window, settings.resolution) : std::nullopt;
		if ((exclusive && !mode) || !SDL_SetWindowFullscreenMode(window, mode ? &*mode : nullptr)) {
			return false;
		}

		SDL_ClearError();
		bool const switched = SDL_SetWindowFullscreen(window, true) && SDL_ShowWindow(window) &&
		    SDL_SyncWindow(window);
		if (switched && (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0 &&
		    (SDL_GetWindowFullscreenMode(window) != nullptr) == exclusive) {
			return true;
		}
		std::string const error = SDL_GetError();
		if (!SDL_SetWindowFullscreen(window, false) || !SDL_SyncWindow(window) ||
		    (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0) {
			throw std::runtime_error{
			    "Cannot restore windowed mode after a failed fullscreen switch"
			};
		}
		return SDL_SetError(
		    "%s",
		    error.empty() ? "The window manager did not enter the requested fullscreen mode" :
		                    error.c_str()
		);
	}

	/** @brief Centers the Game Boy presentation at the largest scale that fits the output. */
	fyuu_engine::Viewport FitViewport(float width, float height) {
		auto const scale = std::min(width / fyuu_gbc::s_ui_width, height / fyuu_gbc::s_ui_height);
		auto const view_width = std::min(width, fyuu_gbc::s_ui_width * scale);
		auto const view_height = std::min(height, fyuu_gbc::s_ui_height * scale);
		return {(width - view_width) / 2, (height - view_height) / 2, view_width, view_height};
	}

	/** @brief Applies a mouse click to the open menu in the fitted presentation. */
	fyuu_gbc::MenuItem MenuPanelAfterClick(
	    SDL_Window* window, SDL_MouseButtonEvent const& button, fyuu_gbc::MenuItem open_panel
	) {
		int width = 0, height = 0, pixel_width = 0, pixel_height = 0;
		if (!SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0 ||
		    !SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height) || pixel_width <= 0 ||
		    pixel_height <= 0) {
			return open_panel;
		}
		auto const viewport =
		    FitViewport(static_cast<float>(pixel_width), static_cast<float>(pixel_height));
		auto const x =
		    (button.x * pixel_width / width - viewport.x) * fyuu_gbc::s_ui_width / viewport.width;
		auto const y = (button.y * pixel_height / height - viewport.y) * fyuu_gbc::s_ui_height /
		    viewport.height;
		return fyuu_gbc::MenuPanelAfterClick(x, y, open_panel);
	}

	/** @brief Queues display changes and reports whether the host should continue. */
	bool ProcessEvents(
	    SDL_Window* window,
	    fyuu_gbc::KeyBindings const& keys,
	    fyuu_gbc::MenuItem& open_panel,
	    bool& fullscreen_requested,
	    bool& fullscreen_key_held
	) {
		auto const window_id = SDL_GetWindowID(window);
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
				return false;
			}
			if ((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
			    event.key.windowID == window_id && event.key.scancode == s_fullscreen_key) {
				if (event.type == SDL_EVENT_KEY_UP) {
					fullscreen_key_held = false;
				} else if ((event.key.mod & SDL_KMOD_ALT) != 0) {
					fullscreen_key_held = true;
					if (!event.key.repeat) {
						fullscreen_requested = !fullscreen_requested;
					}
					continue;
				} else if (fullscreen_key_held) {
					continue;
				}
			}
			if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == window_id && !event.key.repeat) {
				if (open_panel != fyuu_gbc::MenuItem::NoItem && event.key.scancode == SDL_SCANCODE_ESCAPE) {
					open_panel = fyuu_gbc::MenuItem::NoItem;
					continue;
				}
				if (event.key.scancode == keys.quit) {
					return false;
				}
			}
			if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT &&
			    event.button.windowID == window_id) {
				open_panel = MenuPanelAfterClick(window, event.button, open_panel);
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
	cli.validate_optional_arguments();
	std::filesystem::path rom_path;
	std::filesystem::path config_path(s_default_config_name);
	std::uint64_t frame_limit = 0u;
	bool mute = false;
	bool fullscreen_windowed = false;
	std::string fullscreen_resolution;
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
	       "YAML settings file (created with defaults if missing)"
	)
	    ->default_str(s_default_config_name);
	cli.add_flag("--mute", mute, "Run without a playback device");
	auto* fullscreen_windowed_option = cli.add_flag(
	    "--fullscreen_windowed",
	    fullscreen_windowed,
	    "Start in borderless fullscreen"
	);
	auto const* fullscreen_option =
	    cli.add_option(
	           "--fullscreen",
	           fullscreen_resolution,
	           "Start in exclusive fullscreen at the current display resolution or WIDTHxHEIGHT"
	    )
	        ->expected(0, 1)
	        ->type_name("WIDTHxHEIGHT")
	        ->check([](std::string_view value) -> std::string {
		        if (value.empty() || fyuu_gbc::ParseResolution(value)) {
			        return {};
		        }
		        return "Expected a positive resolution in WIDTHxHEIGHT format";
	        })
	        ->excludes(fullscreen_windowed_option);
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

	auto const config = fyuu_gbc::LoadConfiguration(config_path);
	auto display_settings = config.display;
	if (fullscreen_option->count() != 0) {
		display_settings = {
		    .mode = fyuu_gbc::WindowMode::Fullscreen,
		    .resolution = fyuu_gbc::ParseResolution(fullscreen_resolution)
		};
	} else if (fullscreen_windowed) {
		display_settings = {.mode = fyuu_gbc::WindowMode::FullscreenWindowed, .resolution = {}};
	}
	bool const start_fullscreen = display_settings.mode != fyuu_gbc::WindowMode::Windowed;
	if (!start_fullscreen) {
		display_settings.mode = fyuu_gbc::WindowMode::Fullscreen;
	}
	auto const& keys = config.keys;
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
	if (start_fullscreen) {
		window_flags |= SDL_WINDOW_HIDDEN;
	}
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
	if (start_fullscreen && !SetWindowMode(window.get(), display_settings)) {
		throw std::runtime_error{std::string{"Cannot start in fullscreen: "} + SDL_GetError()};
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

	auto open_panel = fyuu_gbc::MenuItem::NoItem;
	bool fullscreen_requested = false;
	bool fullscreen_key_held = false;
	fyuu_engine::host::Application application(
	    window,
	    [&window, &keys, &open_panel, &fullscreen_requested, &fullscreen_key_held]() {
		    return ProcessEvents(window.get(), keys, open_panel, fullscreen_requested, fullscreen_key_held);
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
	fyuu_engine::RenderOutputDescriptor output_descriptor{
	    .width = static_cast<std::uint32_t>(width),
	    .height = static_cast<std::uint32_t>(height),
	    .window = native_window,
	    .frames_in_flight = s_frames_in_flight,
	    .vertical_sync = false
	};
	auto output = renderer.CreateOutput(output_descriptor);
	std::array views{fyuu_engine::RenderView{
	    .camera_id = camera.GetID(),
	    .output_id = output.get(),
	    .viewport = FitViewport(static_cast<float>(width), static_cast<float>(height)),
	    .readback = {}
	}};
	fyuu_gbc::Display display(world, selected->label, renderer.GetDeviceInfo().name,
	                          fyuu_gbc::FormatKeyBindings(keys));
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
		auto const previous_panel = open_panel;
		bool const running = application.PumpEvents();
		if (open_panel != previous_panel) {
			display.SetMenuPanel(open_panel);
		}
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
		/// @brief Display changes wait until all frames targeting the current output have completed.
		bool const drained = completed == submitted;
		if (can_submit && drained && fullscreen_requested) {
			fullscreen_requested = false;
			bool const windowed = (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN) == 0;
			if (!SetWindowMode(
			        window.get(),
			        windowed ? display_settings : fyuu_gbc::DisplaySettings{}
			    )) {
				std::println(stderr, "FyuuGBC: Fullscreen switch failed ({})", SDL_GetError());
			}
		}
		bool const visible = (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_MINIMIZED) == 0;
		if (can_submit && visible && !SDL_GetWindowSizeInPixels(window.get(), &width, &height)) {
			throw std::runtime_error{SDL_GetError()};
		}
		bool const drawable = visible && width > 0 && height > 0;
		bool const size_changed = drawable &&
		    (static_cast<std::uint32_t>(width) != output_descriptor.width ||
		     static_cast<std::uint32_t>(height) != output_descriptor.height);
		if (can_submit && drained && size_changed) {
			output_descriptor.width = static_cast<std::uint32_t>(width);
			output_descriptor.height = static_cast<std::uint32_t>(height);
			output = renderer.CreateOutput(output_descriptor);
			views.front().output_id = output.get();
			views.front().viewport =
			    FitViewport(static_cast<float>(width), static_cast<float>(height));
		}
		if (!can_submit || !drawable || fullscreen_requested || (size_changed && !drained) ||
		    submitted - completed == s_frames_in_flight) {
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

		if (open_panel == fyuu_gbc::MenuItem::NoItem) {
			auto const frame = machine.AdvanceFrame(
			    fyuu_gbc::ReadButtons(keys, fullscreen_key_held ? s_fullscreen_key : SDL_SCANCODE_UNKNOWN)
			);
			if (audio && !frame.samples.empty() &&
			    !SDL_PutAudioStreamData(
			        audio.get(), frame.samples.data(), static_cast<int>(frame.samples.size())
			    )) {
				throw std::runtime_error{SDL_GetError()};
			}
			display.UpdatePixels(frame.pixels);
		}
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
