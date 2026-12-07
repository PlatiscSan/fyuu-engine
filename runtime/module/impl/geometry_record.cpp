module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>
#include <string>

#include <limits>

#include <fstream>

#include <cstdint>
#include <type_traits>

#include <array>

#include <chrono>
#include <random>

#include <atomic>
#include <mutex>

#include <system_error>

#include <variant>

#include <string_view>

#include <filesystem>

#include <span>

#include <bit>
#include <format>

#include <coroutine>
#endif
#include <boost/hash2/sha2.hpp>
#include <tbb/task_arena.h>
#include <boost/scope/scope_exit.hpp>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#endif
#include <boost/scope/unique_resource.hpp>
module fyuu_engine;
import :world_recording;
import :configuration;
import :world_archive;
import :dynamic_source;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Identifies the current native geometry record format. */
	constexpr std::array<char, 8> RecordMagic{'F', 'Y', 'U', 'U', 'G', 'E', 'O', 'M'};
	constexpr std::uint32_t RecordVersion = 1;
	/** @brief Distinguishes staging files created within this process. */
	std::atomic_uint64_t RecordSequence{0};
	/** @brief Hashes expanded source attributes without allocating an expanded copy or including generated normals. */
	template <std::size_t Width>
	void HashStream(
	    boost::hash2::sha2_256& hash,
	    fyuu_engine::world::GeometryStreamView const& stream,
	    fyuu_engine::world::GeometryIndexView const& indices,
	    std::size_t count
	) {
		std::visit(
		    [&](auto const& order) {
			    std::array<std::byte, 16384> block;
			    std::size_t used = 0;
			    for (std::size_t corner = 0; corner < count; ++corner) {
				    auto const index = [&]() -> std::size_t {
					    if constexpr (
					        std::is_same_v<std::decay_t<decltype(order)>, std::monostate>
					    ) {
						    return corner;
					    } else {
						    return order[corner];
					    }
				    }();
				    auto const value = stream.Read<Width>(index);
				    if (used + Width > block.size()) {
					    hash.update(block.data(), used);
					    used = 0;
				    }
				    std::memcpy(block.data() + used, value.data(), Width);
				    used += Width;
			    }
			    if (used != 0) {
				    hash.update(block.data(), used);
			    }
		    },
		    indices
		);
	}
	/** @brief Derives a durable source name from original topology, attributes and expanded element bits. */
	std::array<std::byte, 32> SourceID(fyuu_engine::world::GeometryKey const& key) {
		boost::hash2::sha2_256 hash;
		auto Integer = [&](std::uint64_t value, std::size_t width) {
			std::array<std::byte, 8> bytes;
			for (std::size_t i = 0; i < width; ++i) {
				bytes[i] = static_cast<std::byte>(value >> (8 * i));
			}
			hash.update(bytes.data(), width);
		};
		Integer(RecordVersion, 4);
		Integer(static_cast<unsigned>(key.identity.topology), 1);
		Integer(key.identity.count, 8);
		Integer(key.identity.attributes, 4);
		for (std::size_t stream = 0; stream < key.streams.size(); ++stream) {
			auto const& source = key.streams[stream];
			if (source.empty()) {
				continue;
			}
			if (auto const raw = source.RawBytes(); key.indices.index() == 0 && !raw.empty()) {
				hash.update(raw.data(), raw.size());
				continue;
			}
			switch (fyuu_engine::world::GeometryWidths[stream]) {
				case 4:
					HashStream<4>(hash, source, key.indices, key.identity.count);
					break;
				case 8:
					HashStream<8>(hash, source, key.indices, key.identity.count);
					break;
				case 12:
					HashStream<12>(hash, source, key.indices, key.identity.count);
					break;
				case 16:
					HashStream<16>(hash, source, key.indices, key.identity.count);
					break;
			}
		}
		auto const digest = hash.result();
		std::array<std::byte, 32> result;
		std::memcpy(result.data(), digest.data(), result.size());
		return result;
	}
	/** @brief Checks the current record format, native codec ABI, stream shapes, index ranges and whole-file digest.
		 * @return Stored source SHA-256; errors and old formats are reported rather than silently accepted.
		 */
	std::array<std::byte, 32> VerifyGeometryRecord(std::filesystem::path const& path) {
		auto const size = std::filesystem::file_size(path);
		if (size < 217) {
			throw std::invalid_argument{"Geometry record is truncated"};
		}
		std::ifstream input{path, std::ios::binary};
		input.exceptions(std::ios::badbit | std::ios::failbit);
		std::uint64_t remaining = size - 32;
		boost::hash2::sha2_256 hash;
		auto Read = [&](std::span<std::byte> output) {
			if (output.size() > remaining) {
				throw std::invalid_argument{"Geometry record section exceeds file size"};
			}
			input.read(
			    reinterpret_cast<char*>(output.data()),
			    static_cast<std::streamsize>(output.size())
			);
			hash.update(output.data(), output.size());
			remaining -= output.size();
		};
		auto Integer = [&](std::size_t width) {
			std::array<std::byte, 8> bytes;
			Read(std::span{bytes}.first(width));
			std::uint64_t value = 0;
			for (std::size_t i = 0; i < width; ++i) {
				value |= std::uint64_t{std::to_integer<unsigned>(bytes[i])} << (8 * i);
			}
			return value;
		};
		std::array<char, 8> magic;
		Read(std::as_writable_bytes(std::span{magic}));
		if (magic != RecordMagic || Integer(4) != RecordVersion ||
		    Integer(1) != sizeof(std::size_t) ||
		    Integer(1) != (std::endian::native == std::endian::little ? 0u : 1u)) {
			throw std::invalid_argument{"Unsupported geometry record format or native codec ABI"};
		}
		auto const topology = Integer(1), state = Integer(1), attributes = Integer(4);
		auto const count = Integer(8), stored = Integer(8), index_width = Integer(1),
		           index_count = Integer(8);
		if (topology > 2 || (state != 2 && state != 3) || (attributes & ~63u) != 0 ||
		    (attributes & 1u) == 0 || ((attributes & 2u) != 0) != (state == 3) ||
		    ((attributes & 16u) != 0) != ((attributes & 32u) != 0) || count < 3 ||
		    count > static_cast<std::uint64_t>(std::numeric_limits<std::ptrdiff_t>::max()) / 16u ||
		    stored == 0 || stored > count || (topology == 0 && count % 3 != 0) ||
		    (index_width != 0 && index_width != 2 && index_width != 4) ||
		    (index_width == 0 ? (index_count != 0 || stored != count) : index_count != count) ||
		    (index_width == 2 && stored > 65536u) ||
		    (index_width == 4 && stored > 0x100000000ull)) {
			throw std::invalid_argument{"Geometry record metadata is inconsistent"};
		}
		std::array<std::byte, 32> source_id;
		Read(source_id);
		std::array<std::byte, 65536> scratch;
		for (std::size_t stream = 0; stream < fyuu_engine::world::GeometryWidths.size(); ++stream) {
			auto const encoding = Integer(1), width = Integer(1), logical = Integer(8);
			auto bytes = Integer(8);
			auto const expected = stream == 1 && state == 2 ?
			    (topology == 0 ? count : (count - 2) * 3) :
			    (attributes & (std::uint64_t{1} << stream)) != 0 ? stored :
			                                                       0;
			if (encoding > 2 || width != fyuu_engine::world::GeometryWidths[stream] ||
			    logical != expected || bytes > remaining ||
			    (encoding == 0 && bytes != logical * width) ||
			    (encoding == 1 && (logical == 0 || bytes != width)) ||
			    (encoding == 2 && (logical == 0 || bytes < 2 * sizeof(std::size_t)))) {
				throw std::invalid_argument{"Geometry record stream shape is inconsistent"};
			}
			if (encoding == 2) {
				std::array<std::byte, 2 * sizeof(std::size_t)> header;
				Read(header);
				bytes -= header.size();
				auto const blocks = logical / fyuu_engine::world::GeometryBlockVertices +
				    (logical % fyuu_engine::world::GeometryBlockVertices != 0);
				if (fyuu_engine::world::ReadGeometryWord<std::size_t>(header.data()) !=
				        logical * width ||
				    fyuu_engine::world::ReadGeometryWord<std::size_t>(
				        header.data() + sizeof(std::size_t)
				    ) != width ||
				    blocks > bytes / sizeof(std::size_t)) {
					throw std::invalid_argument{"Geometry record packed header is inconsistent"};
				}
			}
			while (bytes != 0) {
				auto const length =
				    static_cast<std::size_t>(std::min<std::uint64_t>(bytes, scratch.size()));
				Read(std::span{scratch}.first(length));
				bytes -= length;
			}
		}
		if (index_width * index_count != remaining) {
			throw std::invalid_argument{"Geometry record index size is inconsistent"};
		}
		while (remaining != 0) {
			auto const length =
			    static_cast<std::size_t>(std::min<std::uint64_t>(remaining, scratch.size()));
			Read(std::span{scratch}.first(length));
			for (std::size_t offset = 0; offset < length; offset += index_width) {
				auto const index = index_width == 2 ?
				    fyuu_engine::world::ReadGeometryWord<std::uint16_t>(scratch.data() + offset) :
				    fyuu_engine::world::ReadGeometryWord<std::uint32_t>(scratch.data() + offset);
				if (index >= stored) {
					throw std::invalid_argument{"Geometry record index exceeds stored vertices"};
				}
			}
		}
		boost::hash2::digest<32> checksum;
		input.read(reinterpret_cast<char*>(checksum.data()), checksum.size());
		if (auto const digest = hash.result();
		    std::memcmp(checksum.data(), digest.data(), digest.size()) != 0) {
			throw std::invalid_argument{"Geometry record checksum mismatch"};
		}
		return source_id;
	}

	/** @brief Owns one staging file and atomically publishes its complete checksummed record. */
	class GeometryRecordWriter {
	private:
		std::filesystem::path m_destination;
		std::filesystem::path m_temporary;
		std::ofstream m_output;
		boost::hash2::sha2_256 m_checksum;

	public:
		/** @brief Opens a uniquely named staging file without truncating another writer's file. */
		explicit GeometryRecordWriter(std::filesystem::path const& destination) :
		    m_destination{destination},
		    m_temporary{
		        destination.native() +
		        std::filesystem::path{
		            std::format(
		                ".tmp-{:x}-{:x}",
		                std::chrono::steady_clock::now().time_since_epoch().count(),
		                RecordSequence.fetch_add(1, std::memory_order_relaxed)
		            )
		        }
		            .native()
		    },
		    m_output{[&]() {
			    std::ofstream output;
			    output.exceptions(std::ios::badbit | std::ios::failbit);
			    output.open(m_temporary, std::ios::binary | std::ios::out | std::ios::noreplace);
			    return output;
		    }()} {
		}
		/** @brief Streams a record section directly from resident storage into both file and checksum. */
		void Bytes(std::span<std::byte const> bytes) {
			while (!bytes.empty()) {
				auto const size = std::min<std::size_t>(bytes.size(), 64u * 1024u);
				m_output.write(
				    reinterpret_cast<char const*>(bytes.data()),
				    static_cast<std::streamsize>(size)
				);
				m_checksum.update(bytes.data(), size);
				bytes = bytes.subspan(size);
			}
		}
		/** @brief Emits fixed-width little-endian metadata without padding or native structure dumps. */
		void Integer(std::uint64_t value, std::size_t width) {
			std::array<std::byte, 8> bytes;
			for (std::size_t i = 0; i < width; ++i) {
				bytes[i] = static_cast<std::byte>(value >> (8 * i));
			}
			Bytes(std::span{bytes}.first(width));
		}
		/** @brief Writes every source attribute, completed normal cache and index array before its checksum. */
		void Write(
		    fyuu_engine::world::GeometryIdentity const& identity,
		    fyuu_engine::world::GeometryPayload const* payload,
		    std::array<std::byte, 32> const& source_id
		) {
			auto const state = (identity.attributes & 2u) != 0 ? 3u : 2u;
			Bytes(std::as_bytes(std::span{RecordMagic}));
			Integer(RecordVersion, 4);
			Integer(sizeof(std::size_t), 1);
			Integer(std::endian::native == std::endian::little ? 0 : 1, 1);
			Integer(static_cast<unsigned>(identity.topology), 1);
			Integer(state, 1);
			Integer(identity.attributes, 4);
			Integer(identity.count, 8);
			Integer(payload->model_positions.size(), 8);
			auto const index_width = payload->indices.index() == 1 ? 2u :
			    payload->indices.index() == 2                      ? 4u :
			                                                         0u;
			Integer(index_width, 1);
			Integer(index_width == 0 ? 0 : identity.count, 8);
			Bytes(std::as_bytes(std::span{source_id.data(), source_id.size()}));
			std::array streams{
			    payload->model_positions.View(),
			    payload->model_normals.View(),
			    payload->uv.View(),
			    payload->colors.View(),
			    payload->model_tangents.View(),
			    payload->bitangent_signs.View()
			};
			for (auto const& stream : streams) {
				Integer(static_cast<unsigned>(stream.StorageEncoding()), 1);
				Integer(stream.ElementSize(), 1);
				Integer(stream.size(), 8);
				Integer(stream.StorageBytes().size(), 8);
				Bytes(stream.StorageBytes());
			}
			std::visit(
			    [&](auto const& indices) {
				    if constexpr (!std::
					                  is_same_v<std::decay_t<decltype(indices)>, std::monostate>) {
					    Bytes(std::as_bytes(std::span{indices}));
				    }
			    },
			    payload->indices
			);
			auto const digest = m_checksum.result();
			m_output.write(reinterpret_cast<char const*>(digest.data()), digest.size());
			m_output.flush();
			m_output.close();
		}
		/** @brief Atomically replaces a complete record without deleting the previous valid file first. */
		void Commit() {
			std::filesystem::rename(m_temporary, m_destination);
			m_temporary.clear();
		}

	public:
		GeometryRecordWriter(GeometryRecordWriter const&) = delete;
		GeometryRecordWriter& operator=(GeometryRecordWriter const&) = delete;
		/** @brief Removes only this writer's uncommitted staging file after failure. */
		~GeometryRecordWriter() noexcept {
			m_output.exceptions(std::ios::goodbit);
			if (m_output.is_open()) {
				m_output.close();
			}
			if (!m_temporary.empty()) {
				std::error_code ignored;
				std::filesystem::remove(m_temporary, ignored);
			}
		}
	};

	/** @brief Lets TBB own worker threads while serializing file publication within the engine. */
	tbb::task_arena RecordArena{tbb::task_arena::not_initialized};
	/** @brief Serializes the first Runtime opening the worker and the last Runtime closing it. */
	std::mutex s_record_lifecycle;
	std::size_t s_record_owners = 0;
	/** @brief Stores the closed bit and the number of accepted tasks. */
	constexpr std::size_t ClosedRecords = std::size_t{1} << (sizeof(std::size_t) * 8 - 1);
	std::atomic_size_t RecordAdmission{ClosedRecords};
	/** @brief Prevents recording tasks and their continuations from waiting on their own admission. */
	thread_local bool s_recording_task = false;
	/** @brief Resolves the durable source ID without retaining a per-entry allocated pathname. */
	std::filesystem::path RecordPath(
	    std::filesystem::path const* directory,
	    std::array<std::byte, 32> const& id
	) {
		std::string name;
		name.reserve(64);
		for (auto value : id) {
			auto const byte = std::to_integer<unsigned>(value);
			name.push_back("0123456789abcdef"[byte >> 4]);
			name.push_back("0123456789abcdef"[byte & 15]);
		}
		return *directory / (name + ".geometry");
	}
	/** @brief Reuses a verified record or atomically writes one complete geometry without a duplicate payload buffer. */
	std::filesystem::path StoreGeometryRecord(
	    fyuu_engine::world::GeometryEntry* entry,
	    fyuu_engine::world::GeometryPayload const* payload
	) {
		if (!payload || payload->model_normals.size() == 0 || !entry->record_directory) {
			throw std::logic_error{"Geometry disk records require configured storage and "
			                       "complete resident geometry"};
		}
		auto const id = SourceID(payload->Key(entry->identity));
		auto const destination = RecordPath(entry->record_directory, id);
		if (std::filesystem::exists(destination)) {
			if (VerifyGeometryRecord(destination) != id) {
				throw std::invalid_argument{"Geometry record source identity mismatch"};
			}
			entry->CommitRecord(id);
			return destination;
		}
		GeometryRecordWriter writer{destination};
		writer.Write(entry->identity, payload, id);
		writer.Commit();
		if (VerifyGeometryRecord(destination) != id) {
			throw std::invalid_argument{"Geometry written record verification failed"};
		}
		entry->CommitRecord(id);
		return destination;
	}

	/** @brief Reads fixed-width little-endian metadata from an already verified record. */
	std::uint64_t ReadRecordInteger(std::ifstream& input, std::size_t width) {
		std::array<std::byte, 8> bytes;
		input.read(reinterpret_cast<char*>(bytes.data()), width);
		std::uint64_t value = 0;
		for (std::size_t i = 0; i < width; ++i) {
			value |= std::uint64_t{std::to_integer<unsigned>(bytes[i])} << (8 * i);
		}
		return value;
	}
	/** @brief Restores exactly the recorded storage form, without expanding compressed or constant streams. */
	template <class Value>
	fyuu_engine::world::GeometryBuffer<Value> ReadRecordBuffer(std::ifstream& input) {
		auto const encoding = ReadRecordInteger(input, 1);
		ReadRecordInteger(input, 1);
		auto const count = ReadRecordInteger(input, 8), bytes = ReadRecordInteger(input, 8);
		using View = fyuu_engine::world::GeometryStreamView;
		if (encoding == 0) {
			std::vector<Value> values(static_cast<std::size_t>(count));
			input.read(reinterpret_cast<char*>(values.data()), static_cast<std::streamsize>(bytes));
			return {View::Raw{}, std::move(values)};
		}
		if (encoding == 1) {
			Value value;
			input.read(reinterpret_cast<char*>(&value), sizeof(Value));
			return {View::Constant{}, value, static_cast<std::size_t>(count)};
		}
		std::vector<std::byte> packed(static_cast<std::size_t>(bytes));
		input.read(reinterpret_cast<char*>(packed.data()), static_cast<std::streamsize>(bytes));
		return {View::Packed{}, std::move(packed)};
	}
	void AcquireRecordTask() {
		auto pending = RecordAdmission.load(std::memory_order_acquire);
		for (;;) {
			if ((pending & ClosedRecords) != 0) {
				throw std::logic_error{"Geometry recording is stopped"};
			}
			if (pending == ClosedRecords - 1) {
				throw std::overflow_error{"Geometry task count exhausted"};
			}
			if (RecordAdmission.compare_exchange_weak(
			        pending,
			        pending + 1,
			        std::memory_order_acq_rel
			    )) {
				break;
			}
		}
	}

	void ReleaseRecordTask() noexcept {
		RecordAdmission.fetch_sub(1, std::memory_order_release);
		RecordAdmission.notify_all();
	}
	void DrainRecordTasks() {
		if (s_recording_task) {
			throw std::logic_error{"Cannot wait for geometry writes from a recording task"};
		}
		auto pending = RecordAdmission.load(std::memory_order_acquire);
		while ((pending & ~ClosedRecords) != 0) {
			RecordAdmission.wait(pending, std::memory_order_acquire);
			pending = RecordAdmission.load(std::memory_order_acquire);
		}
	}
} // namespace

namespace fyuu_engine::world {
	DynamicGeometrySource StoreDynamicSource(
	    fyuu_engine::DynamicGeometryDescriptor const& descriptor,
	    std::filesystem::path const* record_directory
	) {
		if (!record_directory) {
			throw std::logic_error{"Dynamic source storage requires Runtime initialization"};
		}
		ArchiveWriter writer;
		auto const& geometry = descriptor.geometry;
		std::array streams{
		    std::as_bytes(geometry.model_positions),
		    std::as_bytes(geometry.model_normals),
		    std::as_bytes(geometry.uv),
		    std::as_bytes(geometry.colors),
		    std::as_bytes(geometry.model_tangents),
		    std::as_bytes(geometry.bitangent_signs)
		};
		unsigned mask = 0;
		for (std::size_t i = 0; i < streams.size(); ++i) {
			if (!streams[i].empty()) {
				mask |= 1u << i;
			}
		}
		writer.Integer(geometry.model_positions.size());
		writer.Integer(static_cast<unsigned>(geometry.topology), 4);
		writer.Integer(mask, 1);
		for (auto stream : streams) {
			for (std::size_t offset = 0; offset < stream.size(); offset += sizeof(float)) {
				float value;
				std::memcpy(&value, stream.data() + offset, sizeof(float));
				writer.Float(value);
			}
		}
		writer.Integer(
		    descriptor.vertex_capacity == 0 ? geometry.model_positions.size() :
		                                      descriptor.vertex_capacity
		);
		writer.Integer(descriptor.index_capacity);
		writer.Integer(descriptor.indices.size());
		for (auto index : descriptor.indices) {
			writer.Integer(index, 4);
		}
		auto bytes = std::move(writer).Finish();
		boost::hash2::sha2_256 hash;
		hash.update(bytes.data(), bytes.size());
		auto digest = hash.result();
		static std::atomic_uint64_t Sequence{0};
		std::random_device Random;
		auto path = *record_directory /
		    std::format("dynamic-{:016x}-{:08x}{:08x}.source",
			            Sequence.fetch_add(1, std::memory_order_relaxed),
			            Random(),
			            Random());
		bool created = false;
		boost::scope::scope_exit Cleanup{[&]() noexcept {
			if (created && !path.empty()) {
				DynamicSourceDeleter{}(path);
			}
		}};
		{
			std::ofstream file{path, std::ios::binary | std::ios::noreplace};
			if (!file) {
				throw std::runtime_error{"Cannot create dynamic geometry source"};
			}
			created = true;
			file.write(reinterpret_cast<char const*>(digest.data()), digest.size());
			file.write(
			    reinterpret_cast<char const*>(bytes.data()),
			    static_cast<std::streamsize>(bytes.size())
			);
			file.close();
			if (!file) {
				throw std::runtime_error{"Cannot write dynamic geometry source"};
			}
		}
		/** @brief Verify the actual file before releasing the only temporary CPU creation copy. */
		{
			std::ifstream file{path, std::ios::binary};
			std::array<char, 32> stored;
			if (!file.read(stored.data(), stored.size()) ||
			    std::memcmp(stored.data(), digest.data(), stored.size()) != 0) {
				throw std::runtime_error{"Dynamic source digest write verification failed"};
			}
			std::array<char, 16384> block;
			for (std::size_t offset = 0; offset < bytes.size();) {
				auto count = std::min(block.size(), bytes.size() - offset);
				if (!file.read(block.data(), static_cast<std::streamsize>(count)) ||
				    std::memcmp(block.data(), bytes.data() + offset, count) != 0) {
					throw std::runtime_error{"Dynamic source write verification failed"};
				}
				offset += count;
			}
			if (file.peek() != std::char_traits<char>::eof()) {
				throw std::runtime_error{"Unexpected dynamic source trailing bytes"};
			}
		}
		DynamicGeometrySource result{std::move(path), DynamicSourceDeleter{}};
		created = false;
		return result;
	}
	std::vector<std::byte> ReadDynamicSource(DynamicGeometrySource const& source) {
		if (!source.allocated()) {
			throw std::logic_error{"Dynamic geometry has no initial source"};
		}
		std::ifstream file{source.get(), std::ios::binary | std::ios::ate};
		if (!file) {
			throw std::runtime_error{"Cannot open initial dynamic geometry source"};
		}
		auto size = file.tellg();
		if (size < 32 ||
		    static_cast<std::uint64_t>(size) - 32 > std::numeric_limits<std::size_t>::max()) {
			throw std::invalid_argument{"Invalid dynamic source file size"};
		}
		std::vector<std::byte> bytes(static_cast<std::size_t>(size) - 32);
		std::array<char, 32> expected;
		file.seekg(0);
		if (!file.read(expected.data(), expected.size()) ||
		    !file.read(
		        reinterpret_cast<char*>(bytes.data()),
		        static_cast<std::streamsize>(bytes.size())
		    )) {
			throw std::runtime_error{"Cannot read initial dynamic geometry source"};
		}
		boost::hash2::sha2_256 hash;
		hash.update(bytes.data(), bytes.size());
		auto digest = hash.result();
		if (std::memcmp(expected.data(), digest.data(), expected.size()) != 0) {
			throw std::invalid_argument{"Initial dynamic geometry source checksum mismatch"};
		}
		return bytes;
	}
	void GeometryEntry::RestorePayload() {
		auto const path = RecordPath(record_directory, record_id);
		if (VerifyGeometryRecord(path) != record_id) {
			throw std::invalid_argument{"Geometry backing record identity mismatch"};
		}
		std::ifstream input{path, std::ios::binary};
		input.exceptions(std::ios::badbit | std::ios::failbit);
		input.seekg(14);
		auto const topology = ReadRecordInteger(input, 1);
		ReadRecordInteger(input, 1);
		auto const attributes = ReadRecordInteger(input, 4), count = ReadRecordInteger(input, 8);
		ReadRecordInteger(input, 8);
		auto const index_width = ReadRecordInteger(input, 1),
		           index_count = ReadRecordInteger(input, 8);
		if (topology != static_cast<unsigned>(identity.topology) ||
		    attributes != identity.attributes || count != identity.count) {
			throw std::invalid_argument{"Geometry backing metadata mismatch"};
		}
		input.seekg(77);
		GeometryPayload restored;
		restored.model_positions = ReadRecordBuffer<Vector3>(input);
		restored.model_normals = ReadRecordBuffer<Vector3>(input);
		restored.uv = ReadRecordBuffer<std::array<float, 2>>(input);
		restored.colors = ReadRecordBuffer<std::array<float, 4>>(input);
		restored.model_tangents = ReadRecordBuffer<Vector3>(input);
		restored.bitangent_signs = ReadRecordBuffer<float>(input);
		if (index_width == 2) {
			std::vector<std::uint16_t> indices(static_cast<std::size_t>(index_count));
			input.read(
			    reinterpret_cast<char*>(indices.data()),
			    static_cast<std::streamsize>(indices.size() * sizeof(std::uint16_t))
			);
			restored.indices = std::move(indices);
		} else if (index_width == 4) {
			std::vector<std::uint32_t> indices(static_cast<std::size_t>(index_count));
			input.read(
			    reinterpret_cast<char*>(indices.data()),
			    static_cast<std::streamsize>(indices.size() * sizeof(std::uint32_t))
			);
			restored.indices = std::move(indices);
		}
		payload.emplace(std::move(restored));
	}

	GeometryRecords GeometryRecords::Open(RuntimeDescriptor const& descriptor) {
		std::filesystem::path root{"./cache"};
#if defined(__EMSCRIPTEN__)
		root = "/cache";
#elif defined(_WIN32)
		auto const required = GetEnvironmentVariable(TEXT("LOCALAPPDATA"), nullptr, 0);
		if (required != 0) {
			std::basic_string<TCHAR> value(required, TCHAR{});
			auto const copied =
			    GetEnvironmentVariable(TEXT("LOCALAPPDATA"), value.data(), required);
			if (copied == 0 || copied >= required) {
				throw std::runtime_error{"Cannot read LOCALAPPDATA for geometry records"};
			}
			value.resize(copied);
			root = std::move(value);
		}
#elif defined(__ANDROID__)
		root = descriptor.cache_root;
#elif defined(__APPLE__)
		if (auto const* value = std::getenv("HOME"); value && *value) {
			root = std::filesystem::path{value} / "Library/Caches";
		}
#elif defined(__linux__)
		if (auto const* value = std::getenv("XDG_CACHE_HOME"); value && *value) {
			root = value;
		} else if (auto const* home = std::getenv("HOME"); home && *home) {
			root = std::filesystem::path{home} / ".cache";
		}
#endif
		auto const name = descriptor.application_name;
		std::filesystem::path app{
		    std::u8string_view{reinterpret_cast<char8_t const*>(name.data()), name.size()}
		};
		if (app.empty() || app.has_parent_path() || app.has_root_path() || app == "." ||
		    app == ".." || name.find('\0') != std::string_view::npos ||
		    name.find_first_of("/\\") != std::string_view::npos) {
			throw std::invalid_argument{
			    "Application name must be a single cache directory component"
			};
		}
		auto const& version = descriptor.application_version;
		root /= std::format(
		    "FyuuEngine/v{}_{}_{}",
		    FYUU_VERSION_MAJOR,
		    FYUU_VERSION_MINOR,
		    FYUU_VERSION_PATCH
		);
		root /= app;
		root /= std::format("v{}_{}_{}/geometry", version.major, version.minor, version.patch);
		root = std::filesystem::absolute(root).lexically_normal();
#if defined(_WIN32)
		auto const native = root.native();
		if (!native.starts_with(L"\\\\?\\")) {
			root = native.starts_with(L"\\\\") ?
			    std::filesystem::path{L"\\\\?\\UNC\\" + native.substr(2)} :
			    std::filesystem::path{L"\\\\?\\" + native};
		}
#endif
		std::filesystem::create_directories(root);
		std::lock_guard lock{s_record_lifecycle};
		if (s_record_owners == 0u) {
			RecordArena.initialize(1, 0);
			RecordAdmission.store(0, std::memory_order_release);
		}
		++s_record_owners;
		return GeometryRecords{std::move(root)};
	}

	GeometryRecords::~GeometryRecords() {
		if (m_directory.empty()) {
			return;
		}
		std::lock_guard lock{s_record_lifecycle};
		if (--s_record_owners != 0u) {
			return;
		}
		RecordAdmission.fetch_or(ClosedRecords, std::memory_order_acq_rel);
		DrainRecordTasks();
		RecordArena.terminate();
	}

	/** @brief Keeps admission and its ownership rollback beside the complete GeometryEntry definition. */
	GeometryRecordOperation GeometryEntry::Record(std::uint64_t registry_id) noexcept {
		if (dynamic || record_state.load(std::memory_order_acquire) == 2) {
			return {};
		}
		auto const state = normal_state.load(std::memory_order_acquire);
		if ((state != 2 && state != 3) ||
		    (RecordAdmission.load(std::memory_order_acquire) & ClosedRecords) != 0) {
			return {};
		}
		unsigned char expected = 0;
		if (!record_state.compare_exchange_strong(expected, 1, std::memory_order_acq_rel)) {
			return {};
		}
		return {registry_id, entity};
	}

	void GeometryRecordOperation::await_suspend(std::coroutine_handle<> Continuation) {
		m_continuation = Continuation;
		AcquireRecordTask();
		try {
			RecordArena.enqueue([this]() noexcept {
				auto const previous = std::exchange(s_recording_task, true);
				boost::scope::scope_exit Complete{[previous]() noexcept {
					s_recording_task = previous;
					ReleaseRecordTask();
				}};
				try {
					boost::scope::scope_exit Retire{[this]() noexcept {
						Release();
					}};
					auto registry = LockRegistry(m_registry_id);
				auto* entry = registry ? registry->FindGeometry(m_entry_id) : nullptr;
					if (!entry) {
						throw std::logic_error{"World geometry was destroyed before recording completed"};
					}
					m_result = entry->ReadPayload([&](GeometryPayload const& payload) {
						return StoreGeometryRecord(entry, &payload);
					});
				} catch (...) {
					m_error = std::current_exception();
				}
				m_continuation.resume();
			});
		} catch (...) {
			ReleaseRecordTask();
			throw;
		}
	}
	void GeometryEntry::RecordAutomatically(std::uint64_t registry_id) noexcept {
		auto operation = Record(registry_id);
		if (!operation.valid()) {
			return;
		}
		try {
			AcquireRecordTask();
		} catch (...) {
			
			return;
		}
		boost::scope::unique_resource submitted{
		    std::move(operation),
		    [](GeometryRecordOperation& request) noexcept {
			    request.Release();
			    ReleaseRecordTask();
		    }
		};
		try {
			/** @brief TBB destroys the retained request before releasing admission; no raw reference escapes the task. */
			RecordArena.enqueue([submitted = std::move(submitted)]() noexcept {
				auto const& request = submitted.get();
				auto const previous = std::exchange(s_recording_task, true);
				boost::scope::scope_exit RestoreThread{[previous]() noexcept {
					s_recording_task = previous;
				}};
				try {
					auto registry = LockRegistry(request.m_registry_id);
					auto* entry = registry ? registry->FindGeometry(request.m_entry_id) : nullptr;
					if (!entry) {
						return;
					}
					entry->ReadPayload([&](GeometryPayload const& payload) {
						StoreGeometryRecord(entry, &payload);
					});
				} catch (...) {
					
				}
			});
		} catch (...) {
			
		}
	}
} // namespace fyuu_engine::world
