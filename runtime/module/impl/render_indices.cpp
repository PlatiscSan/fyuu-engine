module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <vector>

#include <algorithm>
#include <numeric>

#include <cstring>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <variant>

#include <ranges>
#include <span>
#endif
#include <tbb/blocked_range.h>
#include <tbb/parallel_for.h>
module fyuu_engine;
import :render_geometry_input;
import :geometry;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	/** @brief Executes parallel index generation outside the IFC to avoid the reproduced MSVC C1116 import failure. */
	void WriteGeometryIndices(
	    GeometryTopology topology,
	    world::GeometryIndexView const& source,
	    std::span<std::uint32_t> output
	) {
		if (topology != GeometryTopology::TriangleList &&
		    topology != GeometryTopology::TriangleStrip &&
		    topology != GeometryTopology::TriangleFan) {
			throw std::invalid_argument{"Invalid geometry topology"};
		}
		if (output.size() % 3 != 0) {
			throw std::invalid_argument{"Triangle index output must contain complete triangles"};
		}
		if (output.size() > std::numeric_limits<std::uint32_t>::max()) {
			throw std::length_error{"Triangle index output exceeds uint32 draw limits"};
		}
		if (output.empty()) {
			return;
		}
		auto const list = topology == GeometryTopology::TriangleList;
		auto const units = list ? output.size() : output.size() / 3;
		auto const source_count = list ? units : units + 2;
		/** @brief Select the index representation once, outside the worker loops. */
		std::visit(
		    [&](auto const& order) {
			    if constexpr (!std::is_same_v<std::decay_t<decltype(order)>, std::monostate>) {
				    if (order.size() != source_count) {
					    throw std::invalid_argument{
					        "Source index count does not match the destination topology"
					    };
				    }
			    }
			    /** @brief Resolve a corner without changing its local vertex numbering. */
			    auto Index = [&](std::size_t corner) -> std::uint32_t {
				    if constexpr (std::is_same_v<std::decay_t<decltype(order)>, std::monostate>) {
					    return static_cast<std::uint32_t>(corner);
				    } else {
					    return order[corner];
				    }
			    };
			    /** @brief Fill an exclusive output interval: list units are indices, strip/fan units are triangles. */
			    auto WriteRange = [&](std::size_t first, std::size_t last) {
				    if (list) {
					    auto destination = output.subspan(first, last - first);
					    if constexpr (
					        std::is_same_v<std::decay_t<decltype(order)>, std::monostate>
					    ) {
						    /** @brief Generate consecutive indices when the source has no explicit mapping. */
						    std::iota(
						        destination.begin(),
						        destination.end(),
						        static_cast<std::uint32_t>(first)
						    );
					    } else {
						    /** @brief Copy uint32 indices in bulk, or widen uint16 values into the same final output. */
						    std::ranges::copy(
						        order.subspan(first, last - first),
						        destination.begin()
						    );
					    }
				    } else {
					    for (auto triangle = first; triangle < last; ++triangle) {
						    auto const corner = triangle + 2;
						    auto destination = output.subspan(triangle * 3, 3);
						    if (topology == GeometryTopology::TriangleFan) {
							    /** @brief A fan triangle joins the center and the preceding/current corners. */
							    destination[0] = Index(0);
							    destination[1] = Index(corner - 1);
						    } else if (triangle % 2 == 0) {
							    /** @brief Even strip triangles keep their source winding. */
							    destination[0] = Index(corner - 2);
							    destination[1] = Index(corner - 1);
						    } else {
							    /** @brief Odd strip triangles swap their first corners to preserve winding. */
							    destination[0] = Index(corner - 1);
							    destination[1] = Index(corner - 2);
						    }
						    destination[2] = Index(corner);
					    }
				    }
			    };
			    if (output.size_bytes() >= 256u * 1024u) {
				    /** @brief Schedule independent ranges for large output; every task joins before buffers may grow again. */
				    tbb::parallel_for(
				        tbb::blocked_range<std::size_t>{0, units, 4096},
				        [&](auto const& work) {
					        WriteRange(work.begin(), work.end());
				        }
				    );
			    } else {
				    /** @brief Avoid task scheduling overhead for small index streams. */
				    WriteRange(0, units);
			    }
		    },
		    source
		);
	}
} // namespace fyuu_engine::rendering

namespace fyuu_engine::rendering {
	void ExpandGeometryStream(world::GeometryStreamView const& source,
		std::span<std::uint32_t const> corners, std::span<std::byte> output) {
		auto const stride = source.ElementSize();
		if (stride == 0 || corners.size() != output.size() / stride || output.size() % stride != 0) {
			throw std::invalid_argument{"Invalid expanded geometry attribute range"};
		}
		/** @brief Raw and constant streams need no decoded mirror; packed streams are batch-decoded once. */
		auto const raw = source.RawBytes();
		auto const constant = source.StorageEncoding() == world::GeometryStreamView::Encoding::Constant;
		auto const decoded = !constant && raw.empty() ? world::DecodeGeometryStream(source) : std::vector<std::byte>{};
		auto const bytes = constant ? source.StorageBytes() : raw.empty() ? std::span<std::byte const>{decoded} : raw;
		auto CopyRange = [&](std::size_t first, std::size_t last) {
			for (auto corner = first; corner < last; ++corner) {
				std::memcpy(output.data() + corner * stride, bytes.data() + (constant ? 0 : corners[corner] * stride), stride);
			}
		};
		if (output.size() >= 256u * 1024u) {
			tbb::parallel_for(tbb::blocked_range<std::size_t>{0, corners.size(), 4096}, [&](auto const& range) {
				CopyRange(range.begin(), range.end());
			});
		} else {
			CopyRange(0, corners.size());
		}
	}
} // namespace fyuu_engine::rendering
