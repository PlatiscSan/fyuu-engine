module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <stdexcept>
#include <utility>
#endif // !defined(__cpp_lib_modules)

#include <SDL3/SDL_video.h>
#if defined(__APPLE__)
#include <SDL3/SDL_metal.h>
#endif // defined(__APPLE__)

export module fyuu_rhi_example_window;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import fyuu_rhi;

/// @brief Window title labels in fyuu_rhi::Backend order.
export inline constexpr char const* s_example_backend_names[]{
    "Default", "Vulkan", "OpenGL", "Direct3D 12", "Metal", "WebGPU"
};

export inline constexpr auto s_example_window_flags = SDL_WINDOW_HIGH_PIXEL_DENSITY
#if defined(__APPLE__)
    | SDL_WINDOW_METAL
#endif // defined(__APPLE__)
    ;

/** @brief Keeps the native presentation target valid while a window is in use. */
export struct ExamplePresentationTarget {
	fyuu_rhi::execution::PlatformHandle handle;
#if defined(__APPLE__)
	std::unique_ptr<void, decltype(&SDL_Metal_DestroyView)> metal_view;
#endif // defined(__APPLE__)
};

/** @brief Acquires the presentation target from the SDL window's active video driver. */
export ExamplePresentationTarget CreateExamplePresentationTarget(SDL_Window* window) {
	using namespace fyuu_rhi::execution;
	if (!SDL_SyncWindow(window)) {
		throw std::runtime_error(SDL_GetError());
	}

#if defined(__APPLE__)
	std::unique_ptr<void, decltype(&SDL_Metal_DestroyView)> view(
	    SDL_Metal_CreateView(window), SDL_Metal_DestroyView
	);
	if (!view) {
		throw std::runtime_error(SDL_GetError());
	}
	auto layer = static_cast<PlatformHandle>(SDL_Metal_GetLayer(view.get()));
	if (layer) {
		return {.handle = layer, .metal_view = std::move(view)};
	}
#else
	auto const properties = SDL_GetWindowProperties(window);
	if (!properties) {
		throw std::runtime_error(SDL_GetError());
	}
#if defined(_WIN32)
	auto handle = static_cast<PlatformHandle>(
	    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)
	);
	if (handle) {
		return {.handle = handle};
	}
#elif defined(__linux__)
	auto* wayland_display =
	    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
	auto* wayland_surface =
	    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
	if (wayland_display && wayland_surface) {
		return {.handle = WaylandPlatformHandle{
		    static_cast<decltype(WaylandPlatformHandle::display)>(wayland_display),
		    static_cast<decltype(WaylandPlatformHandle::surface)>(wayland_surface)
		}};
	}
	auto* x11_display = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
	auto const x11_window = SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
	if (x11_display && x11_window) {
		return {.handle = X11PlatformHandle{
		    static_cast<decltype(X11PlatformHandle::display)>(x11_display),
		    static_cast<decltype(X11PlatformHandle::window)>(x11_window)
		}};
	}
#endif // defined(_WIN32)
#endif // defined(__APPLE__)

	throw std::runtime_error("SDL did not provide a presentation target");
}
