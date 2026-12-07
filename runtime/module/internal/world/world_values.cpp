module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <algorithm>

#include <cmath>

#include <type_traits>

#include <variant>

#include <ranges>
#include <span>

#include <numbers>
#endif
module fyuu_engine:world_values;
#if defined(__cpp_lib_modules)
import std;
#endif
import :world_types;

namespace {
	/** @brief Rejects non-unit direction or quaternion values. */
	template <std::size_t N> void ValidateUnit(std::span<float const, N> value) {
		static_assert(N != std::dynamic_extent);
		double squared = 0;
		std::ranges::for_each(value, [&](float component) {
			squared += double{component} * component;
		});
		if (std::abs(squared - 1.0) > 0.001) {
			throw std::invalid_argument{"Direction or quaternion is not unit length"};
		}
	}

} // namespace

namespace fyuu_engine::world {
	/** @brief Checks finite vector components and optional nonnegative ranges. */
	void ValidateVector3(std::span<float const, 3> value, bool nonnegative = false) {
		if (!std::ranges::all_of(value, [nonnegative](float component) {
			    return std::isfinite(component) && (!nonnegative || component >= 0);
		    })) {
			throw std::invalid_argument{"Vector components must be finite and satisfy their range"};
		}
	}

	/** @brief Checks a finite unit quaternion. */
	void ValidateRotation(std::span<float const, 4> value) {
		if (!std::ranges::all_of(value, [](float component) {
			    return std::isfinite(component);
		    })) {
			throw std::invalid_argument{"Rotation components must be finite"};
		}
		ValidateUnit(value);
	}

	/** @brief Validates only the active projection alternative. */
	void ValidateProjection(fyuu_engine::CameraProjection const& projection) {
		std::visit(
		    [](auto const& value) {
			    using Value = std::decay_t<decltype(value)>;
			    if constexpr (!std::is_same_v<Value, std::monostate>) {
				    if (!std::isfinite(value.near_plane) || !std::isfinite(value.far_plane) ||
					    value.near_plane <= 0 || value.far_plane <= value.near_plane) {
					    throw std::invalid_argument{
					        "Camera clipping distances require 0 < near < far"
					    };
				    }
				    if constexpr (std::is_same_v<Value, fyuu_engine::PerspectiveProjection>) {
					    if (!std::isfinite(value.field_of_view) || value.field_of_view <= 0 ||
						    value.field_of_view >= std::numbers::pi_v<float>) {
						    throw std::invalid_argument{
						        "Perspective field of view must be between zero and pi"
						    };
					    }
				    } else {
					    if (!std::isfinite(value.vertical_size) || value.vertical_size <= 0) {
						    throw std::invalid_argument{
						        "Orthographic vertical size must be finite and positive"
						    };
					    }
				    }
			    }
		    },
		    projection
		);
	}

	/** @brief Checks the native light color and active emission alternative. */
	void ValidateLightSource(fyuu_engine::LightSource const& source) {
		ValidateVector3(source.color, true);
		std::visit(
		    [](auto const& emission) {
			    if (!std::isfinite(emission.intensity) || emission.intensity < 0) {
				    throw std::invalid_argument{"Light intensity must be finite and nonnegative"};
			    }
			    using Value = std::decay_t<decltype(emission)>;
			    if constexpr (!std::is_same_v<Value, fyuu_engine::DirectionalEmission>) {
				    if (!std::isfinite(emission.range) || emission.range <= 0) {
					    throw std::invalid_argument{
					        "Point and spot light range must be finite and positive"
					    };
				    }
				    if constexpr (std::is_same_v<Value, fyuu_engine::SpotEmission>) {
					    if (!std::isfinite(emission.inner_angle) ||
						    !std::isfinite(emission.outer_angle) || emission.inner_angle < 0 ||
						    emission.outer_angle < emission.inner_angle ||
						    emission.outer_angle >= std::numbers::pi_v<float> / 2) {
						    throw std::invalid_argument{
						        "Spot angles require 0 <= inner <= outer < pi/2"
						    };
					    }
				    }
			    }
		    },
		    source.source
		);
	}
} // namespace fyuu_engine::world
