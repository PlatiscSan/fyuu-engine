#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#endif
#include "fyuu_render.h"
#include "fyuu_error.hpp"

#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;

namespace {
	/** @brief Converts a C backend selection to the corresponding renderer module value. */
	fyuu_engine::RenderBackend BackendFromC(Fyuu_RenderBackend backend) {
		switch (backend) {
			case FYUU_RENDER_BACKEND_DEFAULT:
				return fyuu_engine::RenderBackend::Unknown;
			case FYUU_RENDER_BACKEND_D3D12:
				return fyuu_engine::RenderBackend::DirectX12;
			case FYUU_RENDER_BACKEND_VULKAN:
				return fyuu_engine::RenderBackend::Vulkan;
			case FYUU_RENDER_BACKEND_OPENGL:
				return fyuu_engine::RenderBackend::OpenGL;
			case FYUU_RENDER_BACKEND_WEBGPU:
				return fyuu_engine::RenderBackend::WebGPU;
			case FYUU_RENDER_BACKEND_METAL:
				return fyuu_engine::RenderBackend::Metal;
			default:
				throw std::invalid_argument{"Invalid renderer backend"};
		}
	}
} // namespace

/** @brief Adapts the renderer module's built-in backend query to the C ABI. */
extern "C" LIB_API Fyuu_Result LIB_CALL Fyuu_RenderBackendIsBuiltIn(
    Fyuu_RenderBackend backend,
    bool* output,
    Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [=]() -> Fyuu_Result {
		if (!output) {
			throw std::invalid_argument{"output is null"};
		}
		*output = fyuu_engine::IsRenderBackendBuiltIn(BackendFromC(backend));
		return FYUU_RESULT_SUCCESS;
	});
}
