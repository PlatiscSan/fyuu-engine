module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstdint>

#include <unordered_map>
#endif
module fyuu_engine:world_render_snapshot;
import :world;
import :render_submission;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	/** @brief Owns admitted draw state and geometry IDs independently of placement lifetime. */
	struct RenderSnapshot {
		std::vector<rendering::GeometryID> sources;
		std::vector<rendering::DrawInstance> draws;
		std::vector<rendering::DynamicUpload> dynamic_uploads;
		/** @brief First Renderer associations to undo on admission failure. */
		std::vector<std::pair<std::uint64_t, std::uint64_t>> new_renderer_bindings;
		std::vector<std::pair<std::uint64_t, AnimationSample>> animation_samples;
		HemisphereEnvironment hemisphere{{1, 1, 1}, {1, 1, 1}};
		Vector3 direction_to_light{};
		Vector3 directional_radiance{};
		Quaternion directional_rotation{};
	};
	/** @brief Deduplicates geometry IDs and background samples during one World snapshot admission. */
	struct RenderCapture {
		RenderSnapshot snapshot;
		std::size_t renderer_id;
		std::unordered_map<std::uint64_t, std::size_t> geometry_indices;
		std::vector<std::pair<std::uint64_t, Transform>> motion_samples;

		/** @brief Reads each shared transform binding once so mesh parts agree within this submission. */
		Transform ReadTransform(AnimationBinding const& binding) {
			auto const id = binding.GetID();
			auto found = std::find_if(motion_samples.begin(), motion_samples.end(), [id](auto const& entry) {
				return entry.first == id;
			});
			if (found != motion_samples.end()) {
				return found->second;
			}
			auto value = binding.ReadTransform();
			motion_samples.emplace_back(id, value);
			return value;
		}
	};
} // namespace fyuu_engine::world
