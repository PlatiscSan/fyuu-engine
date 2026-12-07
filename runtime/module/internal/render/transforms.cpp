module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <algorithm>

#include <cmath>

#include <type_traits>

#include <array>

#include <variant>

#include <ranges>

#endif
module fyuu_engine:render_transforms;
import :world_types;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	using Matrix4 = std::array<float, 16>;
	/** @brief Prepares a model matrix; no vertex data is transformed on the CPU. */
	constexpr Matrix4 ModelMatrix(Transform const& transform) noexcept {
		auto const x = transform.rotation[0], y = transform.rotation[1];
		auto const z = transform.rotation[2], w = transform.rotation[3];
		auto const sx = transform.scale[0], sy = transform.scale[1], sz = transform.scale[2];
		return {
		    (1 - 2 * (y * y + z * z)) * sx,
		    2 * (x * y - z * w) * sy,
		    2 * (x * z + y * w) * sz,
		    transform.position[0],
		    2 * (x * y + z * w) * sx,
		    (1 - 2 * (x * x + z * z)) * sy,
		    2 * (y * z - x * w) * sz,
		    transform.position[1],
		    2 * (x * z - y * w) * sx,
		    2 * (y * z + x * w) * sy,
		    (1 - 2 * (x * x + y * y)) * sz,
		    transform.position[2],
		    0,
		    0,
		    0,
		    1
		};
	}
	/** @brief Keep the CPU matrix and Slang push-constant layout consistent. */
	static_assert(sizeof(Matrix4) == 64);
	static_assert(
	    ModelMatrix(Transform{}) == Matrix4{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}
	);
	static_assert(
	    ModelMatrix(Transform{{5, 6, 7}, {0, 0, 1, 0}, {2, 3, 4}}) ==
	    Matrix4{-2, 0, 0, 5, 0, -3, 0, 6, 0, 0, 4, 7, 0, 0, 0, 1}
	);
	/** @brief Multiplies row-major matrices for column-vector shader inputs. */
	fyuu_engine::rendering::Matrix4 Multiply(
	    fyuu_engine::rendering::Matrix4 const& left,
	    fyuu_engine::rendering::Matrix4 const& right
	) noexcept {
		fyuu_engine::rendering::Matrix4 result{};
		for (std::size_t row = 0; row < 4; ++row) {
			for (std::size_t column = 0; column < 4; ++column) {
				for (std::size_t axis = 0; axis < 4; ++axis) {
					result[row * 4 + column] += left[row * 4 + axis] * right[axis * 4 + column];
				}
			}
		}
		return result;
	}
	/** @brief Prepares view/projection matrices without reading or modifying vertex positions. */
	fyuu_engine::rendering::Matrix4 ViewProjection(
	    fyuu_engine::Camera const& camera,
	    fyuu_rhi::execution::Viewport const& viewport
	) {
		auto const pose =
		    fyuu_engine::rendering::ModelMatrix({camera.position, camera.rotation, {1, 1, 1}});
		fyuu_engine::rendering::Matrix4 view{};
		for (std::size_t row = 0; row < 3; ++row) {
			for (std::size_t column = 0; column < 3; ++column) {
				view[row * 4 + column] = pose[column * 4 + row];
				view[row * 4 + 3] -= view[row * 4 + column] * camera.position[column];
			}
		}
		view[15] = 1;
		auto const aspect = viewport.width / viewport.height;
		auto projection = std::visit(
		    [&](auto const& value) -> fyuu_engine::rendering::Matrix4 {
			    using Projection = std::decay_t<decltype(value)>;
			    fyuu_engine::rendering::Matrix4 matrix{};
			    if constexpr (std::is_same_v<Projection, fyuu_engine::PerspectiveProjection>) {
				    auto const scale = 1 / std::tan(value.field_of_view / 2);
				    matrix[0] = scale / aspect;
				    matrix[5] = scale;
				    matrix[10] = value.far_plane / (value.far_plane - value.near_plane);
				    matrix[11] = -matrix[10] * value.near_plane;
				    matrix[14] = 1;
			    } else if constexpr (
			        std::is_same_v<Projection, fyuu_engine::OrthographicProjection>
			    ) {
				    matrix[0] = 2 / (value.vertical_size * aspect);
				    matrix[5] = 2 / value.vertical_size;
				    matrix[10] = 1 / (value.far_plane - value.near_plane);
				    matrix[11] = -value.near_plane * matrix[10];
				    matrix[15] = 1;
			    } else {
				    throw std::invalid_argument{"An active render camera needs a projection"};
			    }
			    return matrix;
		    },
		    camera.projection
		);
		auto result = Multiply(projection, view);
		if (std::ranges::any_of(result, [](float value) {
			    return !std::isfinite(value);
		    })) {
			throw std::overflow_error{"Camera matrices contain a non-finite value"};
		}
		return result;
	}

} // namespace fyuu_engine::rendering
