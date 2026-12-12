module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>

#include <variant>

#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <Windows.h>
#endif

module fyuu_rhi:command_scheduler_dispatch;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :execution;

namespace fyuu_rhi::execution {
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
	/** @brief Reads the monitor's active resolution in physical pixels. */
	FullScreenResolution ReadDisplayResolution(HMONITOR monitor) {
		MONITORINFOEX info{};
		info.cbSize = sizeof(info);
		DEVMODE mode{};
		mode.dmSize = sizeof(mode);
		if (!GetMonitorInfo(monitor, &info) ||
		    !EnumDisplaySettings(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) {
			throw std::runtime_error("Cannot query the Win32 target display resolution");
		}
		return {mode.dmPelsWidth, mode.dmPelsHeight};
	}
#endif

	/** @brief Identifies attachment defaults that must be resolved before native recording. */
	bool UsesDefaultClear(BeginRendering const& value) noexcept {
		for (auto const& color : value.colors) {
			if (color.load == LoadOperation::ClearDefault) {
				return true;
			}
		}
		return value.depth_stencil &&
			(value.depth_stencil->depth_load == LoadOperation::ClearDefault ||
			value.depth_stencil->stencil_load == LoadOperation::ClearDefault);
	}

	/** @brief Resolves only default-clear aspects; Load, Discard and explicit Clear remain unchanged. */
	template <class Lookup>
	void ResolveAttachmentClears(BeginRendering& value, Lookup const& GetDefault) {
		for (auto& color : value.colors) {
			if (color.load == LoadOperation::ClearDefault) {
				auto clear = std::get_if<ColorClearValue>(&GetDefault(color.resource));
				if (!clear) {
					throw std::invalid_argument("Color clear default requires a color attachment texture");
				}
				color.clear = *clear;
				color.load = LoadOperation::Clear;
			}
		}
		if (value.depth_stencil) {
			auto depth = &*value.depth_stencil;
			if (depth->depth_load == LoadOperation::ClearDefault || depth->stencil_load == LoadOperation::ClearDefault) {
				auto clear = std::get_if<DepthStencilClearValue>(&GetDefault(depth->resource));
				if (!clear) {
					throw std::invalid_argument("Depth/stencil clear default requires a depth attachment texture");
				}
				if (depth->depth_load == LoadOperation::ClearDefault) {
					depth->clear_depth = clear->depth;
					depth->depth_load = LoadOperation::Clear;
				}
				if (depth->stencil_load == LoadOperation::ClearDefault) {
					depth->clear_stencil = clear->stencil;
					depth->stencil_load = LoadOperation::Clear;
				}
			}
		}
	}

	/** @brief Rejects a native scheduler alternative without an execution implementation. */
	template <class NativeCommandSchedulerContext>
	CompletionToken ExecuteCommands(NativeCommandSchedulerContext*, CommandExecutionBindings const&) {
		throw std::runtime_error("Command execution is not implemented for this backend");
	}

} // namespace fyuu_rhi::execution
