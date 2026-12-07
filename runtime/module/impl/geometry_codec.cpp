module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>

#include <limits>

#include <cstdint>
#include <tuple>

#include <span>

#include <bit>
#endif
#include <tbb/blocked_range.h>
#include <tbb/parallel_for.h>
module fyuu_engine;
#if defined(__cpp_lib_modules)
import std;
#endif
import :geometry_stream;

/** @brief The oneTBB codec implementation is kept out of the partition to avoid MSVC C1116 when importing its IFC. */
namespace {
	/** @brief Byte threshold for parallel compression and non-raw batch decoding.
	 * @note This selects a codec execution path, not a process thread count. Small calls avoid
	 * scheduling and offset scratch allocation; oneTBB shares workers with other core users.
	 */
	constexpr std::size_t ParallelGeometryBytes = 256u * 1024u;
	/** @brief Grain size in codec blocks, used to amortize task overhead.
	 * @note blocked_range may split further according to its partitioner; this is not a promise
	 * of one task per sixteen blocks or of any fixed number of active workers.
	 */
	constexpr std::size_t GeometryTaskBlocks = 16u;

	/** @brief Finds the contiguous varying XOR bit range of one component within a block.
	 * @param source Immutable validated float attribute bytes.
	 * @param first First vertex of the block in the source array.
	 * @param count Actual block length, including a potentially shorter tail block.
	 * @param stride Total attribute byte width per vertex.
	 * @param lane Zero-based 32-bit component index within that attribute.
	 * @return Base bit pattern, common low-bit shift and varying bit width in the range zero to 32.
	 * @note Source addressing is vertex-major. No float arithmetic, alignment cast or quantization
	 * is used; XOR operates on the exact uint32_t representations loaded by memcpy.
	 */
	auto GeometryLane(
	    std::span<std::byte const> source,
	    std::size_t first,
	    std::size_t count,
	    std::size_t stride,
	    std::size_t lane
	) noexcept {
		/** @brief Use the first component pattern as the reconstruction base for this lane. */
		auto const base = fyuu_engine::world::ReadGeometryWord<std::uint32_t>(
		    source.data() + first * stride + lane * 4u
		);
		/** @brief OR all differences so a set bit means at least one vertex differs from the base. */
		std::uint32_t varying = 0u;
		for (std::size_t vertex = 0u; vertex < count; ++vertex) {
			varying |= base ^
			    fyuu_engine::world::ReadGeometryWord<std::uint32_t>(
			               source.data() + (first + vertex) * stride + lane * 4u
			    );
		}
		/** @brief Omit the common low bits and bits above the highest difference.
		 * An entirely constant lane has width zero and emits no per-vertex payload.
		 */
		auto const shift = varying == 0u ? 0u : static_cast<unsigned>(std::countr_zero(varying));
		auto const width =
		    varying == 0u ? 0u : 32u - static_cast<unsigned>(std::countl_zero(varying)) - shift;
		return std::tuple{base, shift, width};
	}
} // namespace

namespace fyuu_engine::world {
	/** @brief Measures blocks, lays out exact-sized storage, then encodes disjoint byte regions.
	 * @param source Borrowed immutable attribute bytes; size is divisible by the validated stride.
	 * @param stride One to four float components per vertex, expressed in bytes.
	 * @param overhead Additional fixed owner metadata that any saving must cover.
	 * @return Encoded bytes or an empty vector requesting retention of the original array.
	 * @note This internal entry assumes valid input and a nonzero stride. Only large inputs
	 * allocate a transient size/offset table. Both parallel_for calls finish before return,
	 * so no task retains references to source, local lambdas, offsets or output storage.
	 * @throws std::bad_alloc If output, transient metadata or scheduler allocation fails.
	 */
	std::vector<std::byte> CompressGeometryStream(
	    std::span<std::byte const> source,
	    std::size_t stride,
	    std::size_t overhead
	) {
		static_assert(sizeof(float) == sizeof(std::uint32_t));
		/** @brief Skip block coding below one full block; GeometryBuffer handles inline constants. */
		auto const vertices = source.size() / stride;
		if (vertices < GeometryBlockVertices) {
			return {};
		}
		/** @brief Reserve original byte-count and element-width words, plus one absolute offset word per block.
		 * The subtraction form of ceiling division avoids adding a block size to vertices.
		 */
		auto const blocks = (vertices - 1u) / GeometryBlockVertices + 1u;
		auto const header = sizeof(std::size_t) * (blocks + 2u);
		if (source.size() <= overhead || header >= source.size() - overhead) {
			/** @brief Reject metadata-only expansion before performing any content scan. */
			return {};
		}
		/** @brief Encoded storage must stay strictly below this budget to yield a net saving. */
		auto const budget = source.size() - overhead;
		/** @brief Reproduce the encoder's exact lane sizes without producing payload bytes.
		 * Each lane has six header bytes plus a byte-rounded bitstream; lanes do not share bytes.
		 */
		auto MeasureBlock = [&](std::size_t block) {
			auto const first = block * GeometryBlockVertices;
			auto const count = std::min(GeometryBlockVertices, vertices - first);
			std::size_t bytes = 0u;
			for (std::size_t lane = 0u; lane < stride / 4u; ++lane) {
				auto const [base, shift, width] = GeometryLane(source, first, count, stride, lane);
				bytes += 6u + (count * width + 7u) / 8u;
			}
			return bytes;
		};
		auto const parallel = source.size() >= ParallelGeometryBytes;
		/** @brief Reuse this transient table for measured sizes, then absolute output offsets.
		 * Parallel encoding needs every destination range fixed before tasks start writing.
		 * Small calls allocate no table; GeometryBuffer retains none of this scratch storage.
		 */
		std::vector<std::size_t> offsets(parallel ? blocks : 0u);
		if (parallel) {
			/** @brief Each measurement task writes only its own table entries and reads shared source.
			 * Completion of parallel_for precedes the prefix pass, so no extra atomics are needed.
			 */
			tbb::parallel_for(
			    tbb::blocked_range<std::size_t>{0u, blocks, GeometryTaskBlocks},
			    [&](auto const& range) {
				    for (auto block = range.begin(); block != range.end(); ++block) {
					    offsets[block] = MeasureBlock(block);
				    }
			    }
			);
		}
		/** @brief Compute a checked prefix layout in block order. This preserves the serial format
		 * regardless of task scheduling; the same table now holds starting offsets instead of sizes.
		 */
		auto size = header;
		for (std::size_t block = 0u; block < blocks; ++block) {
			auto const bytes = parallel ? offsets[block] : MeasureBlock(block);
			if (bytes >= budget - size) {
				/** @brief Subtract before comparing to avoid overflowing size+bytes.
				 * Equality is rejected too: a representation with no saving is not selected.
				 */
				return {};
			}
			if (parallel) {
				offsets[block] = size;
			}
			size += bytes;
		}
		/** @brief Allocate only the measured output size. Value initialization supplies the zero
		 * bits required by the encoder's byte-wise OR operations and unused trailing payload bits.
		 */
		std::vector<std::byte> result(size);
		auto const raw_bytes = source.size();
		std::memcpy(result.data(), &raw_bytes, sizeof(raw_bytes));
		std::memcpy(result.data() + sizeof(std::size_t), &stride, sizeof(stride));
		/** @brief Encode one block into its assigned range and return its exclusive ending offset.
		 * Tasks share neither offset-table words nor payload bytes, including byte-rounded lane tails.
		 */
		auto EncodeBlock = [&](std::size_t block, std::size_t offset) {
			/** @brief Publish this block's absolute byte offset in its own header-table entry. */
			std::memcpy(
			    result.data() + sizeof(std::size_t) * (block + 2u),
			    &offset,
			    sizeof(offset)
			);
			auto const first = block * GeometryBlockVertices;
			auto const count = std::min(GeometryBlockVertices, vertices - first);
			for (std::size_t lane = 0u; lane < stride / 4u; ++lane) {
				/** @brief Recompute the small lane descriptor rather than retaining per-lane metadata
				 * from measurement. Both passes read the same immutable source and agree exactly.
				 */
				auto const [base, shift, width] = GeometryLane(source, first, count, stride, lane);
				/** @brief Write an unpadded base/shift/width header; integers retain their exact bits. */
				std::memcpy(result.data() + offset, &base, sizeof(base));
				result[offset + 4u] = static_cast<std::byte>(shift);
				result[offset + 5u] = static_cast<std::byte>(width);
				offset += 6u;
				for (std::size_t vertex = 0u; vertex < count && width != 0u; ++vertex) {
					/** @brief XOR away the base and omit low bits known to be zero in every difference.
					 * Width-zero lanes skip this loop entirely and reconstruct directly from the base.
					 */
					auto const bits = (ReadGeometryWord<std::uint32_t>(
					                       source.data() + (first + vertex) * stride + lane * 4u
					                   ) ^
					                   base) >>
					    shift;
					/** @brief Pack vertices consecutively at bit granularity. The 64-bit staging word
					 * holds a full 32-bit difference even when its first bit falls inside a byte.
					 */
					auto const bit = vertex * width;
					auto const word = static_cast<std::uint64_t>(bits) << (bit % 8u);
					auto const bytes = (bit % 8u + width + 7u) / 8u;
					for (std::size_t byte = 0u; byte < bytes; ++byte) {
						/** @brief Neighboring vertices may share a byte, but this block has one writer;
						 * parallelism is across blocks, never across vertices within this bitstream.
						 */
						result[offset + bit / 8u + byte] |=
						    static_cast<std::byte>(word >> (byte * 8u));
					}
				}
				/** @brief Round the complete lane up to a byte boundary before the next lane header. */
				offset += (count * width + 7u) / 8u;
			}
			return offset;
		};
		if (parallel) {
			/** @brief All sizes and offsets are now fixed; workers write only their assigned regions.
			 * The vector is never resized while tasks hold its storage address.
			 */
			tbb::parallel_for(
			    tbb::blocked_range<std::size_t>{0u, blocks, GeometryTaskBlocks},
			    [&](auto const& range) {
				    for (auto block = range.begin(); block != range.end(); ++block) {
					    EncodeBlock(block, offsets[block]);
				    }
			    }
			);
		} else {
			/** @brief Serial encoding carries the preceding block's end directly, avoiding a table. */
			auto offset = header;
			for (std::size_t block = 0u; block < blocks; ++block) {
				offset = EncodeBlock(block, offset);
			}
		}
		return result;
	}

	/** @brief Allocates decoded storage once and schedules disjoint element ranges before returning ownership. */
	std::vector<std::byte> DecodeGeometryStream(GeometryStreamView const& source) {
		std::vector<std::byte> result(source.size_bytes());
		if (result.empty()) {
			return result;
		}
		if (auto const raw = source.RawBytes(); !raw.empty()) {
			std::memcpy(result.data(), raw.data(), result.size());
			return result;
		}
		/** @brief Dispatch width once; each task reads attributes by value into its own output interval. */
		auto Decode = [&]<std::size_t Width>() {
			auto DecodeRange = [&](std::size_t first, std::size_t last) {
				for (auto vertex = first; vertex < last; ++vertex) {
					auto const value = source.Read<Width>(vertex);
					std::memcpy(result.data() + vertex * Width, value.data(), Width);
				}
			};
			if (result.size() < ParallelGeometryBytes) {
				DecodeRange(0, source.size());
			} else {
				tbb::parallel_for(
				    tbb::blocked_range<std::size_t>{0, source.size(), GeometryTaskBlocks * GeometryBlockVertices},
				    [&](auto const& range) { DecodeRange(range.begin(), range.end()); });
			}
		};
		switch (source.ElementSize()) {
			case 4: Decode.template operator()<4>(); break;
			case 8: Decode.template operator()<8>(); break;
			case 12: Decode.template operator()<12>(); break;
			case 16: Decode.template operator()<16>(); break;
		}
		return result;
	}
} // namespace fyuu_engine::world
