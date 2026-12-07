module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <cmath>

#include <cstdint>

#include <array>

#include <random>

#include <print>
#endif
#include <SDL3/SDL.h>
#if defined(__APPLE__)
#include <SDL3/SDL_metal.h>
#endif
#include <PerlinNoise.hpp>
export module walking_simulator:app;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import fyuu_rhi;
import :lighting;
import :terrain;
import :environment;
import :grass;
import :forest;
import :props;
import :player;

export namespace walking_simulator {

	/** @brief Startup settings consumed by command-line parsing and the application. */
	struct ApplicationOptions {
		std::uint32_t seed = std::random_device{}();
		fyuu_rhi::Backend backend = fyuu_rhi::Backend::Unknown;
		std::uint64_t frame_limit = 0;
		bool vsync = false;
	};

	/** @brief Owns one walking session: window, renderer, World placements and presentation.
	 * Construction prepares every placement; Execute runs the frame loop on the calling thread.
	 */
	class Application {
	private:
		using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
#if defined(__APPLE__)
		using MetalView = std::unique_ptr<void, decltype(&SDL_Metal_DestroyView)>;
#endif

		ApplicationOptions m_options;
		siv::BasicPerlinNoise<float> m_perlin;
		Window m_window;
#if defined(__APPLE__)
		MetalView m_metal_view;
#endif
		fyuu_engine::PlatformHandle m_native_window;
		fyuu_engine::Renderer m_renderer;
		fyuu_engine::World m_world;
		fyuu_engine::PlacedLight m_sun;
		TerrainArea m_terrain;
		std::array<GrassPatch, 144> m_grass;
		Forest m_trees;
		std::pair<fyuu_engine::PlacedStaticGeometry, fyuu_engine::RigidBody> m_windmill;
		fyuu_engine::PlacedStaticGeometry m_sky;
		std::array<fyuu_engine::RigidBody, 4> m_boundaries;
		Walker m_walker;

		/** @brief Creates and validates the resizable SDL window with presentation flags. */
		static Window CreateWindow();
		/** @brief Translates SDL platform properties into RHI's native presentation target. */
		static fyuu_engine::PlatformHandle NativeWindowFromSDL(
		    SDL_Window* window
#if defined(__APPLE__)
		    ,
		    SDL_MetalView metal_view
#endif
		);
		/** @brief Configures output attachments from the actual drawable pixel extent. */
		static fyuu_engine::RenderOutputDescriptor CreateOutputDescriptor(
		    SDL_Window* window,
		    fyuu_engine::PlatformHandle const& native_window
		);
		/** @brief Places the directional sun that lights every material in this session. */
		static fyuu_engine::PlacedLight CreateSun(fyuu_engine::World& world);
#if defined(__APPLE__)
		/** @brief Creates SDL's Metal view that must outlive the renderer and its outputs. */
		static MetalView CreateMetalView(SDL_Window* window);
#endif

		/** @brief Processes SDL events and updates mouse capture and look angles. */
		bool ProcessEvents();

	public:
		Application(fyuu_engine::Runtime& runtime, ApplicationOptions const& options);
		Application(Application const&) = delete;
		Application& operator=(Application const&) = delete;
		~Application() noexcept = default;

		/** @brief Runs the session until the window closes or the frame limit is reached. */
		void Execute();
	};

	/** @brief Creates and validates the resizable SDL window with platform-specific presentation flags. */
	Application::Window Application::CreateWindow() {
		SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__APPLE__)
		window_flags |= SDL_WINDOW_METAL;
#endif
		Window window{
		    SDL_CreateWindow(
		        "Walking Simulator | WASD: walk | Shift: hurry | Click: look | Esc: release / exit",
		        960,
		        640,
		        window_flags
		    ),
		    &SDL_DestroyWindow
		};
		if (!window) {
			throw std::runtime_error{SDL_GetError()};
		}
		if (!SDL_SyncWindow(window.get())) {
			throw std::runtime_error{SDL_GetError()};
		}
		return window;
	}

	/** @brief Translates SDL platform properties into RHI's native presentation target. */
	fyuu_engine::PlatformHandle Application::NativeWindowFromSDL(
	    SDL_Window* window
#if defined(__APPLE__)
	    ,
	    SDL_MetalView metal_view
#endif
	) {
		auto properties = SDL_GetWindowProperties(window);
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
#elif defined(__ANDROID__)
		auto handle = static_cast<fyuu_engine::PlatformHandle>(
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr)
		);
		if (!handle) {
			throw std::runtime_error{"SDL did not provide an Android native window"};
		}
		return handle;
#elif defined(__APPLE__)
		auto layer =
		    static_cast<fyuu_engine::PlatformHandle>(SDL_Metal_GetLayer(metal_view));
		if (!layer) {
			throw std::runtime_error{"SDL did not provide a Metal layer"};
		}
		return layer;
#elif defined(__linux__) && !defined(__ANDROID__)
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
			return fyuu_rhi::execution::WaylandPlatformHandle{
			    static_cast<decltype(fyuu_rhi::execution::WaylandPlatformHandle::display)>(display),
			    static_cast<decltype(fyuu_rhi::execution::WaylandPlatformHandle::surface)>(surface)
			};
		}
		auto* display =
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
		auto handle = SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
		if (!display || !handle) {
			throw std::runtime_error{"SDL did not provide an X11 or Wayland window"};
		}
		return fyuu_rhi::execution::X11PlatformHandle{
		    static_cast<decltype(fyuu_rhi::execution::X11PlatformHandle::display)>(display),
		    static_cast<decltype(fyuu_rhi::execution::X11PlatformHandle::window)>(handle)
		};
#else
#error The walking simulator requires an SDL presentation target supported by RHI.
#endif
	}

	/** @brief Configures output attachments from the actual drawable pixel extent. */
	fyuu_engine::RenderOutputDescriptor Application::CreateOutputDescriptor(
	    SDL_Window* window,
	    fyuu_engine::PlatformHandle const& native_window
	) {
		fyuu_engine::RenderOutputDescriptor descriptor;
		descriptor.window = native_window;
		descriptor.clear = {.58f, .70f, .79f, 1};
		int initial_width = 0, initial_height = 0;
		if (!SDL_GetWindowSizeInPixels(window, &initial_width, &initial_height) ||
		    initial_width <= 0 || initial_height <= 0) {
			throw std::runtime_error{"SDL window has no drawable pixel extent"};
		}
		descriptor.width = static_cast<std::uint32_t>(initial_width);
		descriptor.height = static_cast<std::uint32_t>(initial_height);
		return descriptor;
	}

	/** @brief Places the directional sun that lights every material in this session. */
	fyuu_engine::PlacedLight Application::CreateSun(fyuu_engine::World& world) {
		/** @brief Aim the sun rays from the upper left of the opening view. */
		fyuu_engine::Vector3 const rays{.64f, 1.0f, -.32f};
		auto const inverse_length = 1.0f / std::hypot(rays[0], rays[1], rays[2]);
		auto const w = std::sqrt((1.0f + rays[2] * inverse_length) * 0.5f);
		auto const axis_scale = inverse_length / (2.0f * w);
		return world.PlaceLight(
		    fyuu_engine::LightSource{{1.0f, .88f, .72f}, fyuu_engine::DirectionalEmission{1.25f}},
		    fyuu_engine::Vector3{},
		    fyuu_engine::Quaternion{-rays[1] * axis_scale, rays[0] * axis_scale, 0, w}
		);
	}

#if defined(__APPLE__)
	/** @brief Creates SDL's Metal view that must outlive the renderer and its outputs. */
	Application::MetalView Application::CreateMetalView(SDL_Window* window) {
		MetalView view(SDL_Metal_CreateView(window), SDL_Metal_DestroyView);
		if (!view) {
			throw std::runtime_error{SDL_GetError()};
		}
		return view;
	}
#endif

	/** @brief Processes SDL events and updates mouse capture and look angles on the main thread. */
	bool Application::ProcessEvents() {
		bool running = true;
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
				running = false;
			} else if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
				if (!m_walker.captured) {
					running = false;
				} else {
					if (!SDL_SetWindowRelativeMouseMode(m_window.get(), false)) {
						throw std::runtime_error{SDL_GetError()};
					}
					m_walker.captured = false;
				}
			} else if (
			    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
			    event.button.button == SDL_BUTTON_LEFT && event.button.which != SDL_TOUCH_MOUSEID
			) {
				if (!SDL_SetWindowRelativeMouseMode(m_window.get(), true)) {
					throw std::runtime_error{SDL_GetError()};
				}
				m_walker.captured = true;
			} else if (
			    event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION ||
			    event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED
			) {
				ProcessTouch(m_walker, event.tfinger);
			} else if (
			    event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
			    event.type == SDL_EVENT_WILL_ENTER_BACKGROUND
			) {
				if (!SDL_SetWindowRelativeMouseMode(m_window.get(), false)) {
					throw std::runtime_error{SDL_GetError()};
				}
				m_walker.captured = false;
				m_walker.touch = {};
			} else if (
			    event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which != SDL_TOUCH_MOUSEID &&
			    m_walker.captured
			) {
				m_walker.yaw =
				    std::remainder(m_walker.yaw + event.motion.xrel * .0025f, 6.2831853f);
				m_walker.pitch =
				    std::clamp(m_walker.pitch + event.motion.yrel * .0025f, -1.4f, 1.4f);
			}
		}
		return running;
	}

	/** @brief Overlaps SDL updates with rendering and drains the bounded queue before resize or exit. */
	void Application::Execute() {
		bool running = true;
		auto descriptor = CreateOutputDescriptor(m_window.get(), m_native_window);
		descriptor.vertical_sync = m_options.vsync;
		constexpr std::size_t frame_slots = 2;
		descriptor.frames_in_flight = frame_slots;
		auto output = m_renderer.CreateOutput(descriptor);
		std::array<fyuu_engine::RenderOperation, frame_slots> pending;
		std::uint64_t submitted = 0;
		std::uint64_t completed = 0;
		/** @brief Keep input and preparation on the SDL thread with at most two outstanding render submissions. */
		while (running || completed != submitted) {
			running = ProcessEvents() && running;
			while (completed != submitted) {
				auto& oldest = pending[completed % frame_slots];
				if (!oldest.await_ready()) {
					break;
				}
				if (oldest.await_resume().rendered_views != 1) {
					throw std::runtime_error{"The game frame did not render its camera"};
				}
				oldest = {};
				++completed;
			}
			if (!running || submitted - completed == frame_slots) {
				if (completed != submitted) {
					SDL_Delay(1);
				}
				continue;
			}
			int width = 0, height = 0;
			if (!SDL_GetWindowSizeInPixels(m_window.get(), &width, &height)) {
				throw std::runtime_error{SDL_GetError()};
			}
			if (width <= 0 || height <= 0 ||
			    (SDL_GetWindowFlags(m_window.get()) & SDL_WINDOW_MINIMIZED)) {
				m_walker.body.SetLinearVelocity(
				    std::array<float, 3>{0, 0, m_walker.body.GetLinearVelocity()[2]}
				);
				SDL_Delay(10);
				continue;
			}
			/** @brief Drain both submissions before replacing attachments for the resized window. */
			if (descriptor.width != static_cast<std::uint32_t>(width) ||
			    descriptor.height != static_cast<std::uint32_t>(height)) {
				if (completed != submitted) {
					SDL_Delay(1);
					continue;
				}
				descriptor.width = static_cast<std::uint32_t>(width);
				descriptor.height = static_cast<std::uint32_t>(height);
				output = m_renderer.CreateOutput(descriptor);
			}
			UpdateWalker(
			    m_walker,
			    ReadWalkingInput(m_window.get(), m_walker, m_options.frame_limit)
			);
			m_sky.SetPosition(m_walker.position);
			UpdateGrass(
			    m_grass,
			    m_walker.camera.GetCamera(),
			    float(width) / float(height)
			);
			std::array views{fyuu_engine::RenderView{
			    m_walker.camera.GetID(),
			    output.get(),
			    {0, 0, static_cast<float>(width), static_cast<float>(height)},
			    {}
			}};
			pending[submitted % frame_slots] = m_renderer.Render(m_world, views);
			++submitted;
			if (m_options.frame_limit != 0 && submitted == m_options.frame_limit) {
				running = false;
			}
		}
		std::println("Completed {} walking frames; distance={:.2f}m", completed, m_walker.walked);
	}

} // namespace walking_simulator
