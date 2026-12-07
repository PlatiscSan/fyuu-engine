module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <limits>

#include <cstdint>

#include <array>

#include <atomic>

#include <variant>

#include <span>

#endif
module fyuu_engine:render_geometry_input;
import :world_registry;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	/** @brief One indexed draw and offsets into the original model-space attribute streams. */
	struct DrawRange {
		std::uint32_t first_index;
		std::uint32_t index_count;
		std::uint32_t attributes = 0;
		std::array<std::size_t, 6> vertex_offsets{};
		bool generate_normals = false;
	};
	/** @brief Writes normalized triangle-list indices into an already allocated output span.
	 * @param topology Original primitive topology.
	 * @param source Optional immutable uint16/uint32 index view; monostate means consecutive vertices.
	 * @param output Exact destination range; its size determines the number of output triangles.
	 * @note Large ranges use disjoint parallel writes. The function neither allocates nor resizes a vector.
	 * All workers join before return. The implementation is separate after the reproduced MSVC C1116 failure.
	 */
	void WriteGeometryIndices(
	    GeometryTopology topology,
	    world::GeometryIndexView const& source,
	    std::span<std::uint32_t> output
	);
	/** @brief Decodes once, then gathers complete attributes by normalized triangle corners into disjoint output ranges. */
	void ExpandGeometryStream(
	    world::GeometryStreamView const& source,
	    std::span<std::uint32_t const> corners,
	    std::span<std::byte> output
	);
	/** @brief Decodes immutable geometry once for creation of its shared GPU buffer.
	 * @param geometry Validated immutable geometry; all stream views borrow it only during this call.
	 * @param data Shared upload bytes. Each present attribute is appended as its own contiguous block.
	 * @param indices Shared uint32 index array. Entries remain local to this object's vertex streams.
	 * @return Uploaded attribute offsets, index range and whether GPU normal generation is required.
	 * @note Attribute order is position, normal, UV, color, tangent and bitangent sign.
	 * Missing normals add no CPU bytes; graph construction assigns their GPU-only range. Existing upload contents are preserved.
	 * This function prepares CPU upload data only on a GPU cache miss; queued submission handles GPU allocation and execution.
	 */
	inline DrawRange DecodeGeometry(
	    world::GeometryEntry& geometry,
	    std::vector<std::byte>& data,
	    std::vector<std::uint32_t>& indices
	) {
		return geometry.ReadPayload([&](world::GeometryPayload const& payload) {
			/** @brief Borrows stream views and the original topology/index mapping from the resolved entry. */
			auto key = payload.Key(geometry.identity);
			auto const generated = key.streams[1].empty();
			auto const cached =
			    generated && geometry.normal_state.load(std::memory_order_acquire) == 2;
			if (cached) {
				key.streams[1] = payload.model_normals.View();
			}
			/** @brief Validate the complete index range before multiplication or any buffer growth. */
			auto const limit = std::min<std::size_t>(
			    indices.max_size(),
			    std::numeric_limits<std::uint32_t>::max()
			);
			if (indices.size() > limit) {
				throw std::length_error{"World exceeds one render submission's index limit"};
			}
			auto const available = limit - indices.size();
			auto const list = key.identity.topology == GeometryTopology::TriangleList;
			auto const units = list ? key.identity.count : key.identity.count - 2;
			if ((list && units > available) || (!list && units > available / 3)) {
				throw std::length_error{"World exceeds one render submission's index limit"};
			}
			/** @brief Construct complete draw metadata; the index writer never fills fields back into this record. */
			DrawRange range{
			    .first_index = static_cast<std::uint32_t>(indices.size()),
			    .index_count = static_cast<std::uint32_t>(list ? units : units * 3),
			    .generate_normals = generated && !cached
			};
			/** @brief Normalize source corner mapping once; generated face normals require independent face corners. */
			indices.resize(indices.size() + range.index_count);
			auto corners = std::span{indices}.subspan(range.first_index, range.index_count);
			WriteGeometryIndices(key.identity.topology, key.indices, corners);
			/** @brief Append separate attribute blocks; no interleaved Vertex structure or fabricated attribute arrays are created. */
			for (std::size_t stream = 0; stream < key.streams.size(); ++stream) {
				auto const& source = key.streams[stream];
				/** @brief Generated normals occupy GPU storage only; no zero-filled CPU or upload range is created. */
				if (stream == 1 && range.generate_normals) {
					range.attributes |= 1u << stream;
					continue;
				}
				/** @brief Skip absent optional attributes so their mask bits stay clear and no upload space is reserved. */
				if (source.empty()) {
					continue;
				}
				/** @brief Check the append size before adding it, preventing size arithmetic overflow. */
				auto const expand = generated && stream != 1 &&
				    (!list || !std::holds_alternative<std::monostate>(key.indices));
				auto const width = world::GeometryWidths[stream];
				auto const count = expand ? std::size_t(range.index_count) : source.size();
				if (count > (data.max_size() - data.size()) / width) {
					throw std::length_error{"Geometry attributes exceed upload storage"};
				}
				/** @brief Record the present attribute and its byte offset before growing the shared upload buffer. */
				range.attributes |= 1u << stream;
				range.vertex_offsets[stream] = data.size();
				if (!expand) {
					/** @brief Transfer the first decoded attribute allocation; append later owned attribute bytes. */
					auto decoded = world::DecodeGeometryStream(source);
					if (data.empty()) {
						data = std::move(decoded);
					} else {
						data.insert(data.end(), decoded.begin(), decoded.end());
					}
					continue;
				}
				data.resize(data.size() + count * width);
				/** @brief Prepare the final expanded attribute block.
			 * Expanded attributes use the existing bulk decoder before gathering normalized corners.
			 * All tasks finish before return, so subsequent buffer growth cannot invalidate a worker's output.
			 */
				auto output = std::span{data}.subspan(range.vertex_offsets[stream], count * width);
				if (expand) {
					ExpandGeometryStream(source, corners, output);
				}
			}
			if (generated) {
				/** @brief Expanded streams now use consecutive local vertices; the CPU performs no normal arithmetic. */
				WriteGeometryIndices(GeometryTopology::TriangleList, {}, corners);
			}
			return range;
		});
	}
	/** @brief Identifies geometry in one World without extending either entity's lifetime. */
	using GeometryID = std::pair<std::uint64_t, std::uint64_t>;
} // namespace fyuu_engine::rendering
