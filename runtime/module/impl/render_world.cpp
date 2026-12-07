module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>

#include <cstdint>

#include <array>

#include <atomic>

#include <optional>
#endif
module fyuu_engine;
import :world_registry;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	std::optional<Camera> World::ReadRenderCamera(std::uint64_t camera_id) const {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		return WithRegistry([&](world::Registry* registry) -> std::optional<Camera> {
			if (!registry) {
				throw std::invalid_argument{"RenderView camera ID does not belong to this World"};
			}
			std::optional<Camera> result;
			bool found = false;
			registry->Visit<world::CameraPlacement>([&](auto const* camera) {
				if (camera->identity.id != camera_id) {
					return true;
				}
				found = true;
				if (registry->IsCurrent(camera->identity) && camera->active.load(std::memory_order_acquire)) {
					result = camera->ReadCamera();
				}
				return false;
			});
			if (!found) {
				throw std::invalid_argument{"RenderView camera ID does not belong to this World"};
			}
			return result;
		});
	}
} // namespace fyuu_engine
