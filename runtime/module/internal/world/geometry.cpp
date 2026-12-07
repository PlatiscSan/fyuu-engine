module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>
#include <numeric>

#include <cstring>

#include <limits>

#include <cstdint>
#include <tuple>
#include <type_traits>

#include <array>

#include <variant>

#include <ranges>
#include <span>

#include <bit>
#endif
module fyuu_engine:geometry;
import :world_types;
import :geometry_stream;
#if defined(__cpp_lib_modules)
import std;
#endif
namespace fyuu_engine::world {
	/** @brief Optional element order; triangle-list indices never use primitive restart. */
	using GeometryIndices =
	    std::variant<std::monostate, std::vector<std::uint16_t>, std::vector<std::uint32_t>>;
	/** @brief Borrowed element order for allocation-free comparison with expanded input. */
	using GeometryIndexView = std::
	    variant<std::monostate, std::span<std::uint16_t const>, std::span<std::uint32_t const>>;
	/** @brief Byte widths of position, normal, UV, color, tangent and handedness. */
	inline constexpr std::array<std::size_t, 6u> GeometryWidths{
	    sizeof(float[3]),
	    sizeof(float[3]),
	    sizeof(float[2]),
	    sizeof(float[4]),
	    sizeof(float[3]),
	    sizeof(float)
	};
	/** @brief Immutable source metadata retained independently of CPU attribute and index storage.
	 * @note hash is a process-local lookup accelerator, not proof of equality or a persistent file ID.
	 * attributes describes only caller-supplied streams; generated normals never alter source identity.
	 */
	struct GeometryIdentity {
		std::size_t hash = 0;
		std::size_t count = 0;
		unsigned attributes = 0;
		fyuu_engine::GeometryTopology topology{};
		std::strong_ordering operator<=>(GeometryIdentity const&) const = default;
	};
	/** @brief Borrows source bytes for exact comparison or decoding while the payload remains resident. */
	struct GeometryKey {
		GeometryIdentity identity;
		/** @brief Six source attribute slots, in order: model position, model normal, UV, color,
		 * model tangent and bitangent sign. Absent optional attributes retain an empty slot.
		 * @note Slot order matches GeometryWidths and the bits in GeometryIdentity::attributes.
		 */
		std::array<GeometryStreamView, 6u> streams;
		GeometryIndexView indices{};

	private:
		/** @brief Tests exact expanded attribute bits while dispatching each index type once. */
		template <std::size_t Width>
		static bool StreamsEqual(
		    GeometryStreamView const& a,
		    GeometryStreamView const& b,
		    std::size_t count,
		    GeometryIndexView const& left,
		    GeometryIndexView const& right
		) noexcept {
			return std::visit(
			    [&](auto const& left_order, auto const& right_order) {
				    auto Index = [](auto const& order, std::size_t corner) -> std::size_t {
					    if constexpr (
					        std::is_same_v<std::decay_t<decltype(order)>, std::monostate>
					    ) {
						    return corner;
					    } else {
						    return order[corner];
					    }
				    };
				    for (std::size_t corner = 0; corner < count; ++corner) {
					    if (a.Read<Width>(Index(left_order, corner)) !=
						    b.Read<Width>(Index(right_order, corner))) {
						    return false;
					    }
				    }
				    return true;
			    },
			    left,
			    right
			);
		}

	public:
		/** @brief Tests source identity and exact expanded attributes independently of payload encoding. */
		bool operator==(GeometryKey const& other) const noexcept {
			if (identity != other.identity) {
				return false;
			}
			for (std::size_t stream = 0; stream < streams.size(); ++stream) {
				auto const& a = streams[stream];
				auto const& b = other.streams[stream];
				if (a.empty() || b.empty()) {
					if (a.empty() != b.empty()) {
						return false;
					}
					continue;
				}
				auto const raw_a = a.RawBytes();
				auto const raw_b = b.RawBytes();
				if (indices.index() == 0 && other.indices.index() == 0 && !raw_a.empty() &&
				    !raw_b.empty()) {
					if (raw_a.size() != raw_b.size() ||
					    std::memcmp(raw_a.data(), raw_b.data(), raw_a.size()) != 0) {
						return false;
					}
					continue;
				}
				bool equal;
				switch (GeometryWidths[stream]) {
					case sizeof(float):
						equal = StreamsEqual<sizeof(float)>(
						    a,
						    b,
						    identity.count,
						    indices,
						    other.indices
						);
						break;
					case sizeof(float[2]):
						equal = StreamsEqual<sizeof(float[2])>(
						    a,
						    b,
						    identity.count,
						    indices,
						    other.indices
						);
						break;
					case sizeof(float[3]):
						equal = StreamsEqual<sizeof(float[3])>(
						    a,
						    b,
						    identity.count,
						    indices,
						    other.indices
						);
						break;
					case sizeof(float[4]):
						equal = StreamsEqual<sizeof(float[4])>(
						    a,
						    b,
						    identity.count,
						    indices,
						    other.indices
						);
						break;
					default:
						std::unreachable();
				}
				if (!equal) {
					return false;
				}
			}
			return true;
		}
	};

	/** @brief Transient representative selection and final element storage; no input bytes are retained. */
	struct GeometryPacking {
		std::vector<std::uint32_t> vertices;
		GeometryIndices indices;
	};

	/** @brief Owns one immutable attribute array in the smallest accepted exact representation.
	 * @tparam Value A float or a one-to-four-float attribute array with a stable byte representation.
	 * @note The raw construction input can coexist transiently with encoded output; only the selected
	 * alternative remains after construction. Views borrow this object, including inline constant bits,
	 * so move or destroy the owner only after all readers and synchronous decode calls finish.
	 */
	template <class Value> class GeometryBuffer {
	private:
		/** @brief Stores a uniform stream inline instead of allocating repeated vertex values. */
		struct Constant {
			Value
			    value; ///< Exact repeated pattern, preserving distinctions such as positive and negative zero.
			std::size_t
			    count; ///< Original element count, independent of the absence of a dynamic array.
		};
		using Storage = std::variant<std::vector<Value>, Constant, std::vector<std::byte>>;
		Storage
		    m_storage; ///< Exactly one owned raw array, inline constant, or encoded byte buffer.

	public:
		/** @brief Represents an absent attribute without allocating storage. */
		GeometryBuffer() : GeometryBuffer{std::vector<Value>{}} {
		}
		/** @brief Consumes a completed attribute array and selects a representation before publication.
		 * @param values Owning input; moved directly into storage when compression is not worthwhile.
		 * @note Constant detection uses byte equality, not float equality. Packed selection includes
		 * the variant's additional fixed metadata cost when deciding whether it saves storage.
		 * @throws std::bad_alloc If compression scratch, encoded output or scheduling allocation fails.
		 */
		explicit GeometryBuffer(std::vector<Value>&& values) :
		    m_storage{[&]() -> Storage {
			    /** @brief Prefer a repeated inline pattern when it beats the raw owner's footprint. */
			    if (!values.empty() &&
				    values.size() * sizeof(Value) > sizeof(Storage) - sizeof(std::vector<Value>) &&
				    std::ranges::all_of(values, [&](Value const& value) {
				        return std::memcmp(&value, &values.front(), sizeof(Value)) == 0;
			        })) {
				    return Storage{
				        std::in_place_index<1u>,
				        Constant{values.front(), values.size()}
				    };
			    }
			    /** @brief Treat input as bits only; no float arithmetic or quantization is performed. */
			    auto compressed = fyuu_engine::world::CompressGeometryStream(
			        std::as_bytes(std::span{values}),
			        sizeof(Value),
			        sizeof(Storage) - sizeof(std::vector<Value>)
			    );
			    if (compressed.empty()) {
				    /** @brief Empty codec output means no saving; retain the original allocation by move. */
				    return Storage{std::in_place_index<0u>, std::move(values)};
			    }
			    /** @brief Transfer the exact-sized payload; the caller's temporary raw array is not retained. */
			    return Storage{std::in_place_index<2u>, std::move(compressed)};
		    }()} {
		}

		/** @brief Restores a raw array without recompressing a validated disk representation. */
		GeometryBuffer(GeometryStreamView::Raw, std::vector<Value>&& values) :
		    m_storage{std::in_place_index<0>, std::move(values)} {
		}
		/** @brief Restores an inline constant from a validated disk representation. */
		GeometryBuffer(GeometryStreamView::Constant, Value const& value, std::size_t count) :
		    m_storage{std::in_place_index<1>, Constant{value, count}} {
		}
		/** @brief Takes validated native packed bytes without decoding or copying their storage. */
		GeometryBuffer(GeometryStreamView::Packed, std::vector<std::byte>&& bytes) :
		    m_storage{std::in_place_index<2>, std::move(bytes)} {
		}

		/** @brief Produces a non-owning descriptor without copying or decoding attribute data.
		 * @note Raw and packed descriptors borrow vector allocations. Constant descriptors borrow
		 * the inline member's address, so moving this owner invalidates that view even without a free.
		 * Keep the containing geometry reference retained throughout every view use.
		 */
		GeometryStreamView View() const noexcept {
			if (auto const* values = std::get_if<0u>(&m_storage)) {
				return GeometryStreamView{
				    GeometryStreamView::Raw{},
				    std::as_bytes(std::span{*values}),
				    sizeof(Value)
				};
			}
			if (auto const* constant = std::get_if<Constant>(&m_storage)) {
				return GeometryStreamView{
				    GeometryStreamView::Constant{},
				    std::as_bytes(std::span{&constant->value, 1}),
				    constant->count
				};
			}
			return GeometryStreamView{GeometryStreamView::Packed{}, std::get<2u>(m_storage)};
		}

		/** @brief Reports vertex count independently of the chosen representation. */
		/** @brief Reports allocated stream storage; inline constants require no allocation. */
		std::size_t AllocatedBytes() const noexcept {
			if (auto const* values = std::get_if<0u>(&m_storage)) { return values->capacity() * sizeof(Value); }
			if (auto const* packed = std::get_if<2u>(&m_storage)) { return packed->capacity(); }
			return 0;
		}
		std::size_t size() const noexcept {
			return View().size();
		}
	};

	/** @brief Owns resident CPU attributes and indices without retaining source identity metadata. */
	struct GeometryPayload {
		GeometryBuffer<std::array<float, 3u>> model_positions;
		mutable GeometryBuffer<std::array<float, 3u>> model_normals;
		GeometryBuffer<std::array<float, 2u>> uv;
		GeometryBuffer<std::array<float, 4u>> colors;
		GeometryBuffer<std::array<float, 3u>> model_tangents;
		GeometryBuffer<float> bitangent_signs;
		fyuu_engine::world::GeometryIndices indices;

		/** @brief Borrows source attribute views using stable identity metadata, excluding derived normals. */
		GeometryKey Key(GeometryIdentity const& identity) const {
			auto const order = std::visit(
			    [](auto const& stored) -> GeometryIndexView {
				    if constexpr (std::is_same_v<std::decay_t<decltype(stored)>, std::monostate>) {
					    return {};
				    } else {
					    return std::span{stored};
				    }
			    },
			    indices
			);
			return {
			    identity,
			    {model_positions.View(),
				 (identity.attributes & 2u) ? model_normals.View() : GeometryStreamView{},
				 uv.View(),
				 colors.View(),
				 model_tangents.View(),
				 bitangent_signs.View()},
			    order
			};
		}
	};

} // namespace fyuu_engine::world

namespace {
	/** @brief Packs complete attribute tuples only when the final vertex and index buffers are smaller.
	 * @note Missing normals preserve per-face generation semantics. Strips and fans keep their input order.
	 * Scratch arrays are needed only on pool misses, and are released before the geometry is published.
	 */
	fyuu_engine::world::GeometryPacking PackGeometry(fyuu_engine::world::GeometryKey const& key) {
		if (key.identity.topology != fyuu_engine::GeometryTopology::TriangleList ||
		    key.streams[1].empty() || key.identity.count < 6u ||
		    key.identity.count > std::numeric_limits<std::uint32_t>::max()) {
			return {};
		}
		auto CompareVertex = [&key](std::uint32_t left, std::uint32_t right) {
			for (std::size_t stream = 0u; stream < fyuu_engine::world::GeometryWidths.size(); ++stream) {
				if (key.streams[stream].empty()) {
					continue;
				}
				auto const width = fyuu_engine::world::GeometryWidths[stream];
				auto const* data = key.streams[stream].RawBytes().data();
				if (auto const order =
				        std::memcmp(data + left * width, data + right * width, width);
				    order != 0) {
					return order;
				}
			}
			return 0;
		};
		std::vector<std::uint32_t> vertices(key.identity.count);
		std::iota(vertices.begin(), vertices.end(), 0u);
		std::ranges::sort(vertices, [&](auto left, auto right) {
			auto const order = CompareVertex(left, right);
			return order < 0 || (order == 0 && left < right);
		});
		std::size_t unique = 1u;
		for (std::size_t i = 1u; i < vertices.size(); ++i) {
			unique += CompareVertex(vertices[i - 1u], vertices[i]) != 0;
		}
		auto const index_bytes =
		    unique <= 65536u ? sizeof(std::uint16_t) : sizeof(std::uint32_t);
		std::size_t stride = 0u;
		for (std::size_t stream = 0u; stream < fyuu_engine::world::GeometryWidths.size(); ++stream) {
			if (!key.streams[stream].empty()) {
				stride += fyuu_engine::world::GeometryWidths[stream];
			}
		}
		/** @brief Division avoids overflow in the expanded vertex-byte total. */
		if (key.identity.count - unique <=
		    (key.identity.count * index_bytes + sizeof(fyuu_engine::world::GeometryIndices)) / stride) {
			return {};
		}
		fyuu_engine::world::GeometryIndices indices = index_bytes == sizeof(std::uint16_t) ?
		    fyuu_engine::world::GeometryIndices{std::in_place_index<1u>, key.identity.count} :
		    fyuu_engine::world::GeometryIndices{std::in_place_index<2u>, key.identity.count};
		std::visit(
		    [&](auto& order) {
			    if constexpr (!std::is_same_v<std::decay_t<decltype(order)>, std::monostate>) {
				    std::size_t stored = 0u;
				    auto previous = vertices.front();
				    for (auto const vertex : vertices) {
					    if (CompareVertex(previous, vertex) != 0) {
						    ++stored;
					    }
					    previous = vertex;
					    vertices[stored] = vertex;
					    using Index = typename std::decay_t<decltype(order)>::value_type;
					    order[vertex] = static_cast<Index>(stored);
				    }
			    }
		    },
		    indices
		);
		vertices.resize(unique);
		return {std::move(vertices), std::move(indices)};
	}

	/** @brief Copies a validated byte view into its typed owning array in one allocation. */
	template <class Value>
	std::vector<Value> CopyGeometryAttribute(
	    std::span<std::byte const> bytes,
	    std::span<std::uint32_t const> vertices
	) {
		if (bytes.empty()) {
			return {};
		}
		std::vector<Value> result(
		    vertices.empty() ? bytes.size() / sizeof(Value) : vertices.size()
		);
		if (vertices.empty()) {
			std::memcpy(result.data(), bytes.data(), bytes.size());
		} else {
			std::ranges::transform(vertices, result.begin(), [bytes](std::uint32_t vertex) {
				Value value;
				std::memcpy(&value, bytes.data() + vertex * sizeof(Value), sizeof(Value));
				return value;
			});
		}
		return result;
	}
} // namespace

namespace fyuu_engine::world {
	/** @brief Packs source tuples and constructs only the selected owning attribute representation. */
	GeometryPayload CreateGeometryPayload(GeometryKey const& key) {
		auto packing = ::PackGeometry(key);
		return {
		    .model_positions = GeometryBuffer<std::array<float, 3u>>{
		        ::CopyGeometryAttribute<std::array<float, 3u>>(key.streams[0].RawBytes(), packing.vertices)
		    },
		    .model_normals = GeometryBuffer<std::array<float, 3u>>{
		        ::CopyGeometryAttribute<std::array<float, 3u>>(key.streams[1].RawBytes(), packing.vertices)
		    },
		    .uv = GeometryBuffer<std::array<float, 2u>>{
		        ::CopyGeometryAttribute<std::array<float, 2u>>(key.streams[2].RawBytes(), packing.vertices)
		    },
		    .colors = GeometryBuffer<std::array<float, 4u>>{
		        ::CopyGeometryAttribute<std::array<float, 4u>>(key.streams[3].RawBytes(), packing.vertices)
		    },
		    .model_tangents = GeometryBuffer<std::array<float, 3u>>{
		        ::CopyGeometryAttribute<std::array<float, 3u>>(key.streams[4].RawBytes(), packing.vertices)
		    },
		    .bitangent_signs = GeometryBuffer<float>{
		        ::CopyGeometryAttribute<float>(key.streams[5].RawBytes(), packing.vertices)
		    },
		    .indices = std::move(packing.indices)
		};
	}
} // namespace fyuu_engine::world
