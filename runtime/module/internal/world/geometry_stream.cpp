module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <vector>

#include <algorithm>

#include <cstring>

#include <limits>

#include <cstdint>

#include <array>

#include <span>

#include <bit>

#endif
module fyuu_engine:geometry_stream;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	/** @brief Number of vertices sharing one independently decodable block.
	 * @note Every attribute component has its own base and packed XOR payload within a block.
	 * The final block may contain fewer vertices; its actual count determines each lane's byte length.
	 */
	inline constexpr std::size_t GeometryBlockVertices = 256u;

	/** @brief Reads an unaligned native word from engine-owned, in-memory storage.
	 * @param bytes Readable address containing at least sizeof(Value) bytes.
	 * @return The exact stored bits, without alignment assumptions or pointer aliasing violations.
	 * @note Value is a scalar metadata or bit-pattern type. The codec uses native endianness
	 * and native size_t; its bytes are not a portable asset or serialization format.
	 */
	template <class Value> inline Value ReadGeometryWord(std::byte const* bytes) noexcept {
		Value value;
		std::memcpy(&value, bytes, sizeof(value));
		return value;
	}

	/** @brief Compresses float-component bit patterns only when retained storage has a net saving.
	 * @param source Borrowed contiguous attributes, immutable until this call returns.
	 * @param stride Bytes per vertex attribute: one to four 32-bit float components.
	 * @param overhead Extra owner metadata bytes that compression must also recover.
	 * @return Packed bytes, or an empty vector when the caller should retain the original array.
	 * @note Source size must be divisible by stride. This internal entry receives validated input.
	 * The header stores the original byte count and element width followed by one native size_t offset per block.
	 * Each lane stores a uint32_t base, uint8_t shift, uint8_t width, then ceil(count*width/8)
	 * payload bytes. Bits outside the varying XOR range remain represented by the base.
	 * Large streams use synchronous oneTBB tasks for measurement and disjoint block encoding;
	 * all borrowed memory remains valid because the tasks complete before return.
	 * @throws std::bad_alloc If output, block-offset scratch or task scheduling allocation fails.
	 */
	std::vector<std::byte> CompressGeometryStream(
	    std::span<std::byte const> source,
	    std::size_t stride,
	    std::size_t overhead
	);

	/** @brief Borrows binary attributes with a fixed element width and explicit storage encoding.
	 * @note The owner must remain alive, resident and unmoved during all reads. Views allocate nothing
	 * and carry no shared decode state, so immutable views can be read concurrently into disjoint outputs.
	 */
	class GeometryStreamView {
	public:
		/** @brief Selects expanded binary attribute storage during construction. */
		struct Raw {};
		/** @brief Selects one binary attribute pattern repeated a specified number of times. */
		struct Constant {};
		/** @brief Selects trusted block-compressed attribute storage during construction. */
		struct Packed {};

		/** @brief Identifies the native resident representation recorded by the internal geometry cache. */
		enum class Encoding : unsigned char { Raw, Constant, Packed };

	private:
		std::span<std::byte const>
		    m_bytes; ///< Borrowed raw bytes, one constant pattern, or trusted codec output.
		std::size_t m_count = 0; ///< Logical element count, independent of compression.
		unsigned char m_element_size =
		    0; ///< Bytes per attribute element: one to four float components.
		Encoding m_encoding = Encoding::Raw; ///< Interpretation of the borrowed binary storage.

		GeometryStreamView(
		    std::span<std::byte const> bytes,
		    std::size_t count,
		    std::size_t element_size,
		    Encoding encoding
		) noexcept :
		    m_bytes{bytes}, m_count{count},
		    m_element_size{static_cast<unsigned char>(element_size)}, m_encoding{encoding} {
		}
		/** @brief Checks supported float-component widths before size calculations. */
		static void ValidateElementSize(std::size_t element_size) {
			if (element_size == 0 || element_size > sizeof(float[4]) ||
			    element_size % sizeof(float) != 0) {
				throw std::invalid_argument{"Geometry element width must be one to four floats"};
			}
		}
		/** @brief Validates one element index and its requested width independently of the return type.
		 * @note Keep exception construction outside Read's template to preserve Clang MSVC-ABI exception copy metadata.
		 */
		void ValidateRead(std::size_t vertex, std::size_t width) const {
			if (width != m_element_size) {
				throw std::invalid_argument{"Geometry read width differs from its element width"};
			}
			if (vertex >= m_count) {
				throw std::out_of_range{"Geometry vertex exceeds its element count"};
			}
		}
		/** @brief Restores one trusted packed element after Read has checked its index and element width. */
		void CopyPackedElement(std::size_t vertex, std::span<std::byte> output) const noexcept {
			auto const bytes = m_bytes;
			auto const stride = m_element_size;
			/** @brief Locate the containing block and the vertex's position within it. */
			auto const block = vertex / GeometryBlockVertices;
			auto const local = vertex % GeometryBlockVertices;
			auto const vertices = m_count;
			/** @brief The tail block's shorter count changes every lane's packed byte length. */
			auto const count =
			    std::min(GeometryBlockVertices, vertices - block * GeometryBlockVertices);
			/** @brief Skip the byte-size and element-width words and load this block's absolute payload offset. */
			auto offset =
			    ReadGeometryWord<std::size_t>(bytes.data() + sizeof(std::size_t) * (block + 2u));
			for (std::size_t lane = 0u; lane < stride / 4u; ++lane) {
				/** @brief Read the lane base and its varying XOR range; the six-byte header is unpadded. */
				auto const base = ReadGeometryWord<std::uint32_t>(bytes.data() + offset);
				auto const shift = std::to_integer<unsigned>(bytes[offset + 4u]);
				auto const width = std::to_integer<unsigned>(bytes[offset + 5u]);
				offset += 6u;
				std::uint64_t word = 0u;
				if (width != 0u) {
					/** @brief Gather only this vertex's packed bits, which may cross byte boundaries.
					 * A 32-bit payload starting mid-byte needs at most five bytes, so uint64_t suffices.
					 */
					auto const bit = local * width;
					auto const length = (bit % 8u + width + 7u) / 8u;
					for (std::size_t byte = 0u; byte < length; ++byte) {
						word |= static_cast<std::uint64_t>(
						            std::to_integer<unsigned>(bytes[offset + bit / 8u + byte])
						        )
						    << (byte * 8u);
					}
					/** @brief Remove the preceding vertex's bits and mask off the following vertex.
					 * The 64-bit mask also handles width==32 without shifting a 32-bit value by 32.
					 */
					word = (word >> (bit % 8u)) & ((std::uint64_t{1u} << width) - 1u);
				}
				/** @brief Restore the varying bit positions and XOR the base to recover the exact float bits.
				 * width==0 leaves word zero, so a constant lane restores only its base.
				 */
				auto const value = base ^ (static_cast<std::uint32_t>(word) << shift);
				std::memcpy(output.data() + lane * 4u, &value, sizeof(value));
				/** @brief Advance over the complete lane, not merely the selected vertex's bits. */
				offset += (count * width + 7u) / 8u;
			}
		}

	public:
		/** @brief Represents an absent attribute with zero elements and zero width. */
		GeometryStreamView() noexcept = default;
		/** @brief Borrows expanded binary elements, validating their width and whole-element byte count.
		 * @throws std::invalid_argument If the width is unsupported or the byte count is not a whole number of elements.
		 */
		GeometryStreamView(Raw, std::span<std::byte const> bytes, std::size_t element_size) :
		    GeometryStreamView{
		        bytes,
		        [&]() {
			        ValidateElementSize(element_size);
			        if (bytes.size() % element_size != 0) {
				        throw std::invalid_argument{
				            "Geometry raw bytes must contain complete elements"
				        };
			        }
			        return bytes.size() / element_size;
		        }(),
		        element_size,
		        Encoding::Raw
		    } {
		}

		/** @brief Borrows one complete binary element repeated count times; width comes from the pattern.
		 * @throws std::invalid_argument If the pattern width is unsupported.
		 * @throws std::length_error If the logical byte count would overflow.
		 */
		GeometryStreamView(Constant, std::span<std::byte const> value, std::size_t count) :
		    GeometryStreamView{
		        value,
		        [&]() {
			        ValidateElementSize(value.size());
			        if (count > std::numeric_limits<std::size_t>::max() / value.size()) {
				        throw std::length_error{"Geometry constant stream is too large"};
			        }
			        return count;
		        }(),
		        value.size(),
		        Encoding::Constant
		    } {
		}

		/** @brief Borrows trusted CompressGeometryStream output; byte count and width come from its header.
		 * @throws std::invalid_argument If the header shape is incomplete or inconsistent.
		 * @warning Lane payloads must originate from the engine codec; this is not an external-file validator.
		 */
		GeometryStreamView(Packed, std::span<std::byte const> bytes) :
		    m_bytes{bytes}, m_count{[&] {
			    if (bytes.size() < 2 * sizeof(std::size_t)) {
				    throw std::invalid_argument{"Geometry packed header is incomplete"};
			    }
			    auto const size = ReadGeometryWord<std::size_t>(bytes.data());
			    auto const width =
			        ReadGeometryWord<std::size_t>(bytes.data() + sizeof(std::size_t));
			    ValidateElementSize(width);
			    if (size == 0 || size % width != 0) {
				    throw std::invalid_argument{"Geometry packed element count is invalid"};
			    }
			    auto const count = size / width;
			    auto const blocks =
			        count / GeometryBlockVertices + (count % GeometryBlockVertices != 0);
			    if (blocks > bytes.size() / sizeof(std::size_t) - 2) {
				    throw std::invalid_argument{"Geometry packed offset table is incomplete"};
			    }
			    return count;
		    }()},
		    m_element_size{static_cast<unsigned char>(
		        ReadGeometryWord<std::size_t>(bytes.data() + sizeof(std::size_t))
		    )},
		    m_encoding{Encoding::Packed} {
		}

		/** @brief Returns the logical element count, matching span semantics. */
		std::size_t size() const noexcept {
			return m_count;
		}
		/** @brief Returns the logical uncompressed byte count. */
		std::size_t size_bytes() const noexcept {
			return m_count * m_element_size;
		}
		/** @brief Returns the fixed byte width of one attribute; absent attributes may have width zero. */
		std::size_t ElementSize() const noexcept {
			return m_element_size;
		}
		/** @brief Tests whether the view has any logical elements. */
		bool empty() const noexcept {
			return m_count == 0;
		}
		/** @brief Returns retained out-of-line bytes; an owner's inline constant has no dynamic payload. */
		std::size_t StoredBytes() const noexcept {
			return m_encoding == Encoding::Constant ? 0 : m_bytes.size();
		}
		/** @brief Identifies how StorageBytes represents this stream's logical elements. */
		Encoding StorageEncoding() const noexcept {
			return m_encoding;
		}
		/** @brief Borrows the complete resident representation, including inline constants and packed headers. */
		std::span<std::byte const> StorageBytes() const noexcept {
			return m_bytes;
		}
		/** @brief Borrows expanded source bytes, or an empty span for constant, packed or absent attributes. */
		std::span<std::byte const> RawBytes() const noexcept {
			return m_encoding == Encoding::Raw ? m_bytes : std::span<std::byte const>{};
		}
		/** @brief Returns one complete attribute by value without allocating or exposing scratch storage.
		 * @tparam Width Exact byte width of the requested attribute.
		 * @throws std::invalid_argument If Width differs from this stream's element width.
		 * @throws std::out_of_range If vertex is outside the stream.
		 */
		template <std::size_t Width> std::array<std::byte, Width> Read(std::size_t vertex) const {
			static_assert(Width > 0 && Width <= sizeof(float[4]) && Width % sizeof(float) == 0);
			ValidateRead(vertex, Width);
			std::array<std::byte, Width> result;
			if (m_encoding == Encoding::Packed) {
				CopyPackedElement(vertex, result);
			} else {
				auto const offset = m_encoding == Encoding::Raw ? vertex * Width : 0;
				std::memcpy(result.data(), m_bytes.data() + offset, Width);
			}
			return result;
		}
	};

	/** @brief Returns owned decoded bytes, parallelizing large non-raw streams.
	 * @param source Immutable resident view whose width and count determine the result size.
	 * @return Exact uncompressed bytes in stored-element order; an absent stream returns an empty vector.
	 * @note All tasks finish before return. No source reference escapes the call.
	 * @throws std::bad_alloc If output storage or task scheduling allocation fails.
	 */
	std::vector<std::byte> DecodeGeometryStream(GeometryStreamView const& source);

} // namespace fyuu_engine::world
