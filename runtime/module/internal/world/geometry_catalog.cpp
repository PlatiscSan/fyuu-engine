module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>
#include <functional>

#include <cmath>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <atomic>
#include <mutex>

#include <optional>

#include <string_view>

#include <filesystem>

#include <ranges>
#include <span>

#endif
#include <boost/scope/unique_resource.hpp>
#include <entt/entity/storage.hpp>
module fyuu_engine:geometry_catalog;
import :geometry;
import :dynamic_source;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	void Geometry::Validate(bool indexed) const {
		auto const count = model_positions.size();
		if (count < 3 || !model_positions.data()) {
			throw std::invalid_argument{
			    "Triangle geometry requires at least three model positions"
			};
		}
		if (count > static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()) /
		        sizeof(float[4])) {
			throw std::length_error{"Geometry attribute arrays exceed the supported byte range"};
		}
		switch (topology) {
			case GeometryTopology::TriangleList:
				if (!indexed && count % 3 != 0) {
					throw std::invalid_argument{
					    "Triangle-list position count must be divisible by three"
					};
				}
				break;
			case GeometryTopology::TriangleStrip:
			case GeometryTopology::TriangleFan:
				break;
			default:
				throw std::invalid_argument{"Invalid geometry topology"};
		}
		auto Check = [count](auto stream, bool unit) {
			if (!stream.empty() && (stream.size() != count || !stream.data())) {
				throw std::invalid_argument{"Geometry attribute count must match positions"};
			}
			for (auto const& value : stream) {
				if (!std::ranges::all_of(value, [](float x) {
					    return std::isfinite(x);
				    })) {
					throw std::invalid_argument{"Geometry attributes must be finite"};
				}
				if (unit) {
					double squared = 0;
					for (float component : value) {
						squared += double{component} * component;
					}
					if (std::abs(squared - 1.0) > 0.001) {
						throw std::invalid_argument{"Geometry directions must have unit length"};
					}
				}
			}
		};
		Check(model_positions, false);
		Check(model_normals, true);
		Check(uv, false);
		Check(colors, false);
		Check(model_tangents, true);
		if (model_tangents.empty() != bitangent_signs.empty() ||
		    (!bitangent_signs.empty() && (!bitangent_signs.data() || bitangent_signs.size() != count))) {
			throw std::invalid_argument{
			    "Geometry tangents and signs must be supplied together for every vertex"
			};
		}
		for (std::size_t i = 0; i < bitangent_signs.size(); ++i) {
			auto const sign = bitangent_signs[i];
			if (sign != 1 && sign != -1) {
				throw std::invalid_argument{"Tangent signs must be +1 or -1"};
			}
			if (!model_normals.empty()) {
				auto const& n = model_normals[i];
				auto const& t = model_tangents[i];
				if (std::abs(double{n[0]} * t[0] + double{n[1]} * t[1] + double{n[2]} * t[2]) >
				    0.001) {
					throw std::invalid_argument{
					    "Geometry tangents must be perpendicular to normals"
					};
				}
			}
		}
	}
} // namespace fyuu_engine

namespace fyuu_engine::world {
	class GeometryRecordOperation;
	struct Registry;
	struct GeometryCatalog;
	using GeometryEntity = std::uint64_t;
	/** @brief Inline dynamic geometry data owns pending uploads without retaining a CPU vertex mirror. */
	struct DynamicGeometryData {
		static constexpr std::size_t page_size = 16; ///< EnTT pool page capacity.
		static constexpr bool in_place_delete = true; ///< Resolved entry borrows this component by address.
		/** @brief Immutable creation data is disk-backed; per-frame GPU updates never modify this source. */
		DynamicGeometrySource initial_source;
		std::size_t vertex_count = 0;
		std::size_t index_count = 0;
		std::size_t vertex_capacity = 0;
		std::size_t index_capacity = 0;
		/** @brief GPU source offsets in Position, Normal, UV, Color, Tangent, BitangentSign order. */
		std::array<std::size_t, 6> source_offsets{};
		std::size_t source_index_offset = 0;
		std::size_t source_bytes = 0;
		/** @brief Initialized element prefix for each attribute, allowing growth without a CPU mirror. */
		std::array<std::size_t, 6> initialized{};
		std::size_t initialized_indices = 0;
		/** @brief Renderer identity owning GPU-only dynamic contents; zero means unbound. */
		std::size_t renderer_id = 0;
		bool bound = false;
		/** @brief Claims GPU initialization once. The atomic also prevents EnTT from relocating this address-borrowed component. */
		std::atomic_bool gpu_started{false};
		/** @brief Pending byte ranges only; Render transfers these into its submission and upload retires them. */
		std::vector<std::pair<std::size_t, std::vector<std::byte>>> updates;
	};
	/** @brief Stable identity and inline CPU payload owned by one World's geometry catalog.
	 * @note Entries remain in the catalog until the owning World is destroyed; users resolve them by entity ID.
	 */
	struct GeometryEntry {
		static constexpr std::size_t page_size = 16; ///< EnTT pool page capacity.
		GeometryEntity entity = static_cast<GeometryEntity>(entt::null);
		static_assert(std::atomic_size_t::is_always_lock_free);
		GeometryIdentity identity;
		/** @brief Borrows the same resource entity's dynamic component, when present. */
		DynamicGeometryData* dynamic = nullptr;
		/** @brief 0: missing, 1: GPU generation in progress, 2: cached face-corner normals, 3: supplied vertex normals.
		 * @note Only the missing-normal buffer is writable. Release/acquire publication protects it without changing source identity.
		 */
		mutable std::atomic_uchar normal_state{0};
		/** @brief 0: unrecorded, 1: task prepared, queued or writing, 2: complete disk record committed. */
		std::atomic_uchar record_state{0};

		std::optional<GeometryPayload> payload;
		/** @brief Durable source SHA-256 locates the backing record after CPU bytes retire. */
		std::array<std::byte, 32> record_id{};
		std::filesystem::path const* record_directory = nullptr; ///< Borrows the Runtime's cache directory.

	private:
		static constexpr std::size_t Absent = std::size_t{1} << (sizeof(std::size_t) * 8 - 1);
		static constexpr std::size_t Evict = Absent >> 1;
		static constexpr std::size_t Loading = std::numeric_limits<std::size_t>::max();
		/** @brief Combines payload readers with pending eviction, absent and restore states. */
		std::atomic_size_t payload_readers{0};
		/** @brief Verifies and restores the recorded representation while the loading state is exclusively owned. */
		void RestorePayload();
		void ReleasePayload() noexcept {
			auto state = payload_readers.load(std::memory_order_acquire);
			for (;;) {
				auto const last = state == (Evict | 1);
				if (payload_readers.compare_exchange_weak(
				        state,
				        last ? Loading : state - 1,
				        std::memory_order_acq_rel
				    )) {
					if (last) {
						payload.reset();
						payload_readers.store(Absent, std::memory_order_release);
						payload_readers.notify_all();
					}
					return;
				}
			}
		}

		/** @brief Pins or restores one payload; exception construction stays outside callable template instantiations. */
		void AcquirePayload() {
			auto state = payload_readers.load(std::memory_order_acquire);
			for (;;) {
				if (state == Loading) {
					payload_readers.wait(state, std::memory_order_acquire);
					state = payload_readers.load(std::memory_order_acquire);
					continue;
				}
				if (state == Absent) {
					if (!payload_readers.compare_exchange_weak(
					        state,
					        Loading,
					        std::memory_order_acq_rel
					    )) {
						continue;
					}
					try {
						RestorePayload();
					} catch (...) {
						payload_readers.store(Absent, std::memory_order_release);
						payload_readers.notify_all();
						throw;
					}
					payload_readers.store(Evict | 1, std::memory_order_release);
					payload_readers.notify_all();
					break;
				}
				if ((state & ~Evict) >= Evict - 1) {
					throw std::overflow_error{"Geometry payload readers exhausted"};
				}
				if (payload_readers.compare_exchange_weak(
				        state,
				        state + 1,
				        std::memory_order_acq_rel
				    )) {
					break;
				}
			}
			if (!payload) {
				ReleasePayload();
				throw std::logic_error{"Geometry CPU payload has no backing record"};
			}
		}
		/** @brief Releases the pinned payload when the read leaves scope. */
		struct PayloadPin {
			GeometryEntry* entry;
			~PayloadPin() noexcept {
				entry->ReleasePayload();
			}
		};

	public:
		/** @brief Borrows resident or verified restored bytes only for the callback scope.
		 * @note The caller must hold the Registry ID lease; borrowed views and references must not escape the callback.
		 */
		template <class Callable> auto ReadPayload(Callable const& Function) {
			AcquirePayload();
			PayloadPin const pin{this};
			try {
				return std::invoke(Function, *payload);
			} catch (...) {
				payload_readers.fetch_and(~Evict, std::memory_order_acq_rel);
				throw;
			}
		}
		/** @brief Publishes a verified backing ID and requests release after all current payload readers finish. */
		void CommitRecord(std::array<std::byte, 32> const& id) noexcept {
			record_id = id;
			record_state.store(2, std::memory_order_release);
			payload_readers.fetch_or(Evict, std::memory_order_acq_rel);
		}

		/** @brief Prepares complete geometry and returns an inline awaitable task; no new job yields an empty task.
		 * @note The caller must hold a Registry ID lease during preparation; the task stores IDs and resolves again when resumed.
		 */
		GeometryRecordOperation Record(std::uint64_t registry_id) noexcept;
		/** @brief Submits this geometry for detached disk recording when its source is cacheable. */
		void RecordAutomatically(std::uint64_t registry_id) noexcept;
	};

	/** @brief Owns geometry entity IDs and stable component pools in the World's EnTT context.
	 * @note Render and recording resolve the World registry ID while borrowing entries; entries live until World destruction.
	 */
	struct GeometryCatalog {
		std::mutex mutex; ///< Excludes concurrent resource-entity traversal and structural changes.
		entt::basic_storage<GeometryEntity, GeometryEntity> entities;
		entt::basic_storage<GeometryEntry, GeometryEntity> entries;
		entt::basic_storage<DynamicGeometryData, GeometryEntity> dynamic_data;
		std::filesystem::path const* record_directory = nullptr; ///< Valid for the catalog's World lifetime.

		/** @brief Removes the components and returns the entity ID to EnTT under the catalog lock. */
		void Destroy(GeometryEntity entity) noexcept {
			dynamic_data.remove(entity);
			entries.remove(entity);
			entities.erase(entity);
		}

		/** @brief Creates and initializes one resource entity under the caller's catalog lock. */
		template <class Callable>
		GeometryEntry* Create(Callable const& Initialize) {
			auto const entity = entities.generate();
			try {
				auto& entry = entries.emplace(entity);
				entry.entity = entity;
				entry.record_directory = record_directory;
				Initialize(entry);
				return &entry;
			} catch (...) {
				Destroy(entity);
				throw;
			}
		}
	};

	/** @brief Finds an identical geometry or creates one in the World's EnTT catalog. */
	GeometryEntity AcquireGeometry(
	    GeometryCatalog& catalog,
	    fyuu_engine::Geometry const* geometry
	) {
		geometry->Validate();
		auto Bytes = [](auto const& stream) {
			using Value = typename std::remove_cvref_t<decltype(stream)>::element_type;
			return GeometryStreamView{
			    GeometryStreamView::Raw{},
			    std::as_bytes(stream),
			    sizeof(Value)
			};
		};
		fyuu_engine::world::GeometryKey key{
		    {.count = geometry->model_positions.size(), .topology = geometry->topology},
		    {Bytes(geometry->model_positions),
			 Bytes(geometry->model_normals),
			 Bytes(geometry->uv),
			 Bytes(geometry->colors),
			 Bytes(geometry->model_tangents),
			 Bytes(geometry->bitangent_signs)}
		};
		for (std::size_t stream = 0; stream < key.streams.size(); ++stream) {
			if (!key.streams[stream].empty()) {
				key.identity.attributes |= 1u << stream;
			}
			auto const raw = key.streams[stream].RawBytes();
			auto const part = std::hash<std::string_view>{}(
			    std::string_view{reinterpret_cast<char const*>(raw.data()), raw.size()}
			);
			key.identity.hash ^=
			    part + 0x9e3779b9u + (key.identity.hash << 6u) + (key.identity.hash >> 2u);
		}
		std::lock_guard lock{catalog.mutex};
		for (auto [entity] : catalog.entities.each()) {
			auto& entry = catalog.entries.get(entity);
			if (entry.dynamic || entry.identity != key.identity) {
				continue;
			}
			auto const matches = entry.ReadPayload([&](GeometryPayload const& resident) {
				return resident.Key(entry.identity) == key;
			});
			if (matches) {
				return entry.entity;
			}
		}
		return catalog.Create([&](GeometryEntry& entry) {
			entry.identity = key.identity;
			entry.payload.emplace(CreateGeometryPayload(key));
			entry.normal_state.store((key.identity.attributes & 2u) ? 3 : 0, std::memory_order_relaxed);
		})->entity;
	}
	/** @brief Creates GPU-only geometry metadata and pending initial uploads; no resident CPU payload is retained. */
	GeometryEntity CreateDynamicGeometry(
	    GeometryCatalog& catalog,
	    DynamicGeometryDescriptor const& descriptor
	) {
		descriptor.geometry.Validate(descriptor.index_capacity != 0);
		auto const vertices = descriptor.geometry.model_positions.size();
		auto const capacity =
		    descriptor.vertex_capacity == 0 ? vertices : descriptor.vertex_capacity;
		if (capacity < vertices || capacity > std::numeric_limits<std::uint32_t>::max() / 3 ||
		    descriptor.indices.size() > descriptor.index_capacity ||
		    descriptor.index_capacity > std::numeric_limits<std::uint32_t>::max() / 3) {
			throw std::invalid_argument{"Dynamic geometry capacity is invalid"};
		}
		for (auto index : descriptor.indices) {
			if (index >= vertices) {
				throw std::out_of_range{"Dynamic index exceeds active vertices"};
			}
		}
		if (descriptor.index_capacity != 0 && descriptor.indices.empty()) {
			throw std::invalid_argument{"Indexed dynamic geometry requires initial indices"};
		}
		auto const count = descriptor.index_capacity == 0 ? vertices : descriptor.indices.size();
		if (count < 3 ||
		    (descriptor.geometry.topology == GeometryTopology::TriangleList && count % 3 != 0)) {
			throw std::invalid_argument{"Dynamic primitive count is invalid"};
		}
		auto const& geometry = descriptor.geometry;
		std::array streams{
		    std::as_bytes(geometry.model_positions),
		    std::as_bytes(geometry.model_normals),
		    std::as_bytes(geometry.uv),
		    std::as_bytes(geometry.colors),
		    std::as_bytes(geometry.model_tangents),
		    std::as_bytes(geometry.bitangent_signs)
		};
		auto initial_source = StoreDynamicSource(descriptor, catalog.record_directory);
		GeometryKey key{{.count = count, .topology = geometry.topology}, {}};
		std::array<std::size_t, 6> offsets{};
		std::vector<std::pair<std::size_t, std::vector<std::byte>>> updates;
		std::size_t bytes = 0;
		for (std::size_t stream = 0; stream < streams.size(); ++stream) {
			if (streams[stream].empty()) {
				continue;
			}
			key.identity.attributes |= 1u << stream;
			offsets[stream] = bytes;
			if (capacity >
			    (std::numeric_limits<std::uint32_t>::max() - bytes) / GeometryWidths[stream]) {
				throw std::length_error{"Dynamic GPU streams exceed addressable storage"};
			}
			updates.emplace_back(
			    bytes,
			    std::vector<std::byte>{streams[stream].begin(), streams[stream].end()}
			);
			bytes += capacity * GeometryWidths[stream];
		}
		auto const index_offset = bytes;
		if (descriptor.index_capacity >
		    (std::numeric_limits<std::uint32_t>::max() - bytes) / sizeof(std::uint32_t)) {
			throw std::length_error{"Dynamic GPU indices exceed addressable storage"};
		}
		bytes += descriptor.index_capacity * sizeof(std::uint32_t);
		if (!descriptor.indices.empty()) {
			auto source = std::as_bytes(descriptor.indices);
			updates.emplace_back(
			    index_offset,
			    std::vector<std::byte>{source.begin(), source.end()}
			);
		}
		std::lock_guard lock{catalog.mutex};
		return catalog.Create([&](GeometryEntry& entry) {
			auto& data = catalog.dynamic_data.emplace(entry.entity);
			data.initial_source = std::move(initial_source);
			data.vertex_count = vertices;
			data.vertex_capacity = capacity;
			data.index_capacity = descriptor.index_capacity;
			data.index_count = descriptor.indices.size();
			data.source_offsets = offsets;
			data.source_index_offset = index_offset;
			data.source_bytes = bytes;
			data.updates = std::move(updates);
			data.initialized_indices = descriptor.indices.size();
			for (std::size_t stream = 0; stream < streams.size(); ++stream) {
				data.initialized[stream] = streams[stream].empty() ? 0 : vertices;
			}
			entry.identity = key.identity;
			entry.dynamic = &data;
		})->entity;
	}
} // namespace fyuu_engine::world
