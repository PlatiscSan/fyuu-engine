module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cstring>
#include <string>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>
#include <unordered_map>
#include <unordered_set>

#include <variant>

#include <string_view>

#include <span>

#include <bit>
#endif
module fyuu_engine:world_archive;
import :world;
import :world_registry;
import :geometry_catalog;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	class AnimationArchive;
} // namespace fyuu_engine

namespace fyuu_engine::world {
	struct ArchiveGeometry;
	/** @brief Encodes fixed-width little-endian scalars without writing native structure layouts. */
	class ArchiveWriter {
		std::vector<std::byte> m_bytes;

	public:
		void Integer(std::uint64_t value, unsigned width = 8) {
			for (unsigned i = 0; i < width; ++i) {
				m_bytes.push_back(std::byte((value >> (i * 8)) & 255));
			}
		}
		void Float(float value) {
			Integer(std::bit_cast<std::uint32_t>(value), 4);
		}
		template <class Values> void Floats(Values const& values) {
			for (float value : values) {
				Float(value);
			}
		}
		void Boolean(bool value) {
			Integer(value, 1);
		}
		void Bytes(std::span<std::byte const> bytes) {
			Integer(bytes.size());
			m_bytes.insert(m_bytes.end(), bytes.begin(), bytes.end());
		}
		void String(std::string_view value) {
			Bytes(std::as_bytes(std::span{value}));
		}
		/** @brief Encodes a validated texture and its tightly packed mip payloads. */
		void WriteTexture(TextureDescriptor const& image);
		/** @brief Encodes a material and its immutable texture bindings. */
		void WriteMaterial(MaterialDescriptor const& material);
		/** @brief Encodes a transform's TRS values without native padding. */
		void WriteTransform(fyuu_engine::Transform const& value);
		std::vector<std::byte> Finish() && {
			return std::move(m_bytes);
		}
	};
	/** @brief Bounds-checks every scalar and collection before allocating current-format data. */
	class ArchiveReader {
		std::span<std::byte const> m_bytes;
		std::size_t m_offset = 0;

	public:
		explicit ArchiveReader(std::span<std::byte const> bytes) : m_bytes{bytes} {
		}
		std::uint64_t Integer(unsigned width = 8) {
			if (width > m_bytes.size() - m_offset) {
				throw std::invalid_argument{"Truncated World archive"};
			}
			std::uint64_t value = 0;
			for (unsigned i = 0; i < width; ++i) {
				value |= std::uint64_t(std::to_integer<unsigned char>(m_bytes[m_offset++]))
				    << (i * 8);
			}
			return value;
		}
		std::size_t Count(std::size_t minimum = 1) {
			auto count = Integer();
			if (count > (m_bytes.size() - m_offset) / minimum) {
				throw std::invalid_argument{"World collection exceeds archive bounds"};
			}
			return static_cast<std::size_t>(count);
		}
		float Float() {
			auto value = std::bit_cast<float>(static_cast<std::uint32_t>(Integer(4)));
			if (!std::isfinite(value)) {
				throw std::invalid_argument{"World archive contains a non-finite value"};
			}
			return value;
		}
		template <std::size_t N> std::array<float, N> Floats() {
			std::array<float, N> value;
			for (auto& component : value) {
				component = Float();
			}
			return value;
		}
		bool Boolean() {
			auto value = Integer(1);
			if (value > 1) {
				throw std::invalid_argument{"Invalid World boolean"};
			}
			return value != 0;
		}
		std::span<std::byte const> Bytes() {
			auto count = Count();
			auto result = m_bytes.subspan(m_offset, count);
			m_offset += count;
			return result;
		}
		std::string String() {
			auto bytes = Bytes();
			return {reinterpret_cast<char const*>(bytes.data()), bytes.size()};
		}
		template <std::size_t N> auto Array(std::size_t count) {
			if (count > (m_bytes.size() - m_offset) / (N * sizeof(float))) {
				throw std::invalid_argument{"World geometry exceeds archive bounds"};
			}
			/** @brief Typed array allocation supplies actual float[N] elements required by Geometry's spans. */
			auto values = std::make_unique<float[][N]>(count);
			for (std::size_t i = 0; i < count; ++i) {
				for (float& value : values[i]) {
					value = Float();
				}
			}
			return values;
		}
		auto Scalars(std::size_t count) {
			if (count > (m_bytes.size() - m_offset) / sizeof(float)) {
				throw std::invalid_argument{"World scalars exceed archive bounds"};
			}
			auto values = std::make_unique<float[]>(count);
			for (std::size_t i = 0; i < count; ++i) {
				values[i] = Float();
			}
			return values;
		}
		void End() const {
			if (m_offset != m_bytes.size()) {
				throw std::invalid_argument{"Trailing World archive data"};
			}
		}
		/** @brief Parses typed geometry streams with bounds checks before allocation. */
		ArchiveGeometry ReadGeometry();
		/** @brief Reconstructs and validates one immutable texture. */
		TextureDescriptor ReadTexture();
		/** @brief Reconstructs and validates one material and its textures. */
		MaterialDescriptor ReadMaterial();
		/** @brief Reads a finite transform's TRS values. */
		fyuu_engine::Transform ReadTransform();
	};
	/** @brief Holds typed source arrays only until loaded placements have copied them into the geometry pool. */
	struct ArchiveGeometry {
		std::unique_ptr<float[][3]> positions, normals, tangents;
		std::unique_ptr<float[][2]> uv;
		std::unique_ptr<float[][4]> colors;
		std::unique_ptr<float[]> signs;
		std::size_t count = 0;
		GeometryTopology topology{};
		Geometry View() const {
			Geometry value;
			value.model_positions = {positions.get(), count};
			if (normals) {
				value.model_normals = {normals.get(), count};
			}
			if (uv) {
				value.uv = {uv.get(), count};
			}
			if (colors) {
				value.colors = {colors.get(), count};
			}
			if (tangents) {
				value.model_tangents = {tangents.get(), count};
			}
			if (signs) {
				value.bitangent_signs = {signs.get(), count};
			}
			value.topology = topology;
			return value;
		}
	};
	/** @brief Owns resource deduplication and identity validation for one current-format World archive.
	 * @note Placement owners perform their own field encoding and restoration; this context grants no private access.
	 */
	struct ArchiveContext {
		AnimationArchive* animations;
		std::vector<GeometryEntry*> geometry_entries;
		std::unordered_map<std::uint64_t, std::size_t> geometry_ids;
		std::vector<MaterialDescriptor const*> materials;
		std::unordered_multimap<std::size_t, std::size_t> material_ids;
		std::vector<ArchiveGeometry> loaded_geometries;
		std::vector<MaterialDescriptor> loaded_materials;
		std::unordered_set<std::uint64_t> placement_ids;
		std::unordered_set<std::uint64_t> camera_ids;
		std::uint64_t max_placement_id = 0;
		std::uint64_t max_camera_id = 0;
		std::uint64_t registry_id = 0;

		/** @brief Assigns one immutable geometry-table identity for every shared source entry. */
		void CollectGeometry(Registry* registry, std::uint64_t geometry) {
			auto [entry, inserted] = geometry_ids.try_emplace(geometry, geometry_entries.size());
			if (inserted) {
				auto* source = registry->FindGeometry(geometry);
				if (!source) {
					geometry_ids.erase(entry);
					throw std::logic_error{"Placement references missing World geometry"};
				}
				geometry_entries.push_back(source);
			}
		}
		/** @brief Deduplicates nonempty materials by full content, including hash collisions. */
		void CollectMaterial(MaterialDescriptor const* material) {
			if (!*material) {
				return;
			}
			auto const hash = material->ContentHash();
			auto const [first, last] = material_ids.equal_range(hash);
			for (auto entry = first; entry != last; ++entry) {
				if (*materials[entry->second] == *material) {
					return;
				}
			}
			material_ids.emplace(hash, materials.size());
			materials.push_back(material);
		}
		/** @brief Resolves a previously collected material and rejects resources changed during archive admission. */
		std::uint64_t MaterialID(MaterialDescriptor const* material) const {
			if (!*material) {
				return std::numeric_limits<std::uint64_t>::max();
			}
			auto const [first, last] = material_ids.equal_range(material->ContentHash());
			for (auto entry = first; entry != last; ++entry) {
				if (*materials[entry->second] == *material) {
					return entry->second;
				}
			}
			throw std::logic_error{"World material changed during archive collection"};
		}
		/** @brief Validates persistent placement identities before their owning classes restore them. */
		std::uint64_t ReadPlacementID(ArchiveReader& reader) {
			auto const id = reader.Integer();
			if (id == 0 || id == std::numeric_limits<std::uint64_t>::max() || !placement_ids.insert(id).second) {
				throw std::invalid_argument{"Invalid or duplicate World placement ID"};
			}
			if (id > max_placement_id) {
				max_placement_id = id;
			}
			return id;
		}
		/** @brief Validates camera identities independently of the placement identity domain. */
		std::uint64_t ReadCameraID(ArchiveReader& reader) {
			auto const id = reader.Integer();
			if (id == 0 || id == std::numeric_limits<std::uint64_t>::max() || !camera_ids.insert(id).second) {
				throw std::invalid_argument{"Invalid or duplicate World camera ID"};
			}
			if (id > max_camera_id) {
				max_camera_id = id;
			}
			return id;
		}
		/** @brief Validates a material-table reference before placement ownership or bindings change. */
		MaterialDescriptor const* ReadMaterialReference(ArchiveReader& reader) const {
			auto const id = reader.Integer();
			if (id == std::numeric_limits<std::uint64_t>::max()) {
				return nullptr;
			}
			if (id >= loaded_materials.size()) {
				throw std::invalid_argument{"Invalid World material reference"};
			}
			return &loaded_materials[static_cast<std::size_t>(id)];
		}
	};
	/** @brief Parses the six typed geometry streams with bounds checks before every allocation. */
	ArchiveGeometry ArchiveReader::ReadGeometry() {
		auto& reader = *this;
		ArchiveGeometry result;
		result.count = reader.Count(4);
		result.topology = static_cast<GeometryTopology>(reader.Integer(4));
		if (result.topology != GeometryTopology::TriangleList &&
		    result.topology != GeometryTopology::TriangleStrip &&
		    result.topology != GeometryTopology::TriangleFan) {
			throw std::invalid_argument{"Invalid archived topology"};
		}
		auto count = result.count;
		auto mask = reader.Integer(1);
		if (count < 3 || mask > 63 || (mask & 1) == 0) {
			throw std::invalid_argument{"Invalid archived geometry attributes"};
		}
		result.positions = reader.Array<3>(count);
		if (mask & 2) {
			result.normals = reader.Array<3>(count);
		}
		if (mask & 4) {
			result.uv = reader.Array<2>(count);
		}
		if (mask & 8) {
			result.colors = reader.Array<4>(count);
		}
		if (mask & 16) {
			result.tangents = reader.Array<3>(count);
		}
		if (mask & 32) {
			result.signs = reader.Scalars(count);
		}
		return result;
	}
	/** @brief Writes exact texture format and all tightly packed mip payloads. */
	void ArchiveWriter::WriteTexture(TextureDescriptor const& image) {
		auto& writer = *this;
		writer.Integer(image.width, 4);
		writer.Integer(image.height, 4);
		writer.Integer(static_cast<unsigned>(image.format), 4);
		writer.Integer(image.mip_levels, 4);
		writer.Bytes(image.pixels);
	}
	/** @brief Validates an owned texture without converting HDR values or synthesizing missing mip data. */
	TextureDescriptor ArchiveReader::ReadTexture() {
		auto& reader = *this;
		TextureDescriptor image;
		image.width = static_cast<std::uint32_t>(reader.Integer(4));
		image.height = static_cast<std::uint32_t>(reader.Integer(4));
		image.format = static_cast<fyuu_rhi::ResourceFlagBits>(reader.Integer(4));
		image.mip_levels = static_cast<std::uint32_t>(reader.Integer(4));
		auto bytes = reader.Bytes();
		image.pixels.assign(bytes.begin(), bytes.end());
		image.Validate();
		return image;
	}
	/** @brief Writes all generic material and immutable texture data without external asset references. */
	void ArchiveWriter::WriteMaterial(MaterialDescriptor const& material) {
		auto& writer = *this;
		writer.Boolean(bool(material));
		if (!material) {
			return;
		}
		auto const& value = material;
		writer.String(value.shader_source);
		writer.Boolean(std::holds_alternative<MaterialMeshStage>(value.geometry_stage));
		std::visit([&](auto const& stage) {
			writer.String(stage.entry);
			if constexpr (requires { stage.task_entry; }) {
				writer.String(stage.task_entry);
				writer.Integer(stage.triangles_per_group, 4);
			}
		}, value.geometry_stage);
		writer.String(value.fragment_entry);
		writer.Integer(static_cast<unsigned>(value.cull_mode), 4);
		writer.Integer(value.attributes.size());
		for (auto attribute : value.attributes) {
			writer.Integer(static_cast<unsigned>(attribute), 4);
		}
		writer.Integer(value.textures.size());
		for (auto const& binding : value.textures) {
			WriteTexture(binding.texture);
			writer.Integer(binding.space, 4);
			writer.Integer(binding.texture_slot, 4);
			writer.Integer(binding.sampler_slot, 4);
			writer.Integer(binding.array_element, 4);
			writer.Boolean(binding.combined);
			auto const& sampler = binding.sampler;
			writer.Integer(static_cast<unsigned>(sampler.address_mode_u), 4);
			writer.Integer(static_cast<unsigned>(sampler.address_mode_v), 4);
			writer.Integer(static_cast<unsigned>(sampler.address_mode_w), 4);
			writer.Integer(static_cast<unsigned>(sampler.mag_filter), 4);
			writer.Integer(static_cast<unsigned>(sampler.min_filter), 4);
			writer.Integer(static_cast<unsigned>(sampler.mipmap_filter), 4);
			writer.Integer(sampler.max_anisotropy, 4);
			writer.Integer(static_cast<unsigned>(sampler.compare_function), 4);
			writer.Float(sampler.min_lod);
			writer.Float(sampler.max_lod);
		}
	}
	/** @brief Reconstructs validated immutable material and texture owners from archive data. */
	MaterialDescriptor ArchiveReader::ReadMaterial() {
		auto& reader = *this;
		if (!reader.Boolean()) {
			return {};
		}
		MaterialDescriptor value;
		value.shader_source = reader.String();
		if (reader.Boolean()) {
			value.geometry_stage = MaterialMeshStage{reader.String(), reader.String(), static_cast<std::uint32_t>(reader.Integer(4))};
		} else {
			value.geometry_stage = MaterialVertexStage{reader.String()};
		}
		value.fragment_entry = reader.String();
		value.cull_mode = static_cast<fyuu_rhi::pipeline::CullMode>(reader.Integer(4));
		auto attributes = reader.Count(4);
		value.attributes.clear();
		for (std::size_t i = 0; i < attributes; ++i) {
			value.attributes.push_back(static_cast<GeometryAttribute>(reader.Integer(4)));
		}
		auto textures = reader.Count(16);
		for (std::size_t i = 0; i < textures; ++i) {
			MaterialTextureBinding binding;
			binding.texture = ReadTexture();
			binding.space = static_cast<std::uint32_t>(reader.Integer(4));
			binding.texture_slot = static_cast<std::uint32_t>(reader.Integer(4));
			binding.sampler_slot = static_cast<std::uint32_t>(reader.Integer(4));
			binding.array_element = static_cast<std::uint32_t>(reader.Integer(4));
			binding.combined = reader.Boolean();
			auto& sampler = binding.sampler;
			sampler.address_mode_u = static_cast<fyuu_rhi::AddressMode>(reader.Integer(4));
			sampler.address_mode_v = static_cast<fyuu_rhi::AddressMode>(reader.Integer(4));
			sampler.address_mode_w = static_cast<fyuu_rhi::AddressMode>(reader.Integer(4));
			sampler.mag_filter = static_cast<fyuu_rhi::FilterMode>(reader.Integer(4));
			sampler.min_filter = static_cast<fyuu_rhi::FilterMode>(reader.Integer(4));
			sampler.mipmap_filter = static_cast<fyuu_rhi::MipmapFilterMode>(reader.Integer(4));
			auto anisotropy = reader.Integer(4);
			if (anisotropy == 0 || anisotropy > 16) {
				throw std::invalid_argument{"Invalid archived anisotropy"};
			}
			sampler.max_anisotropy = static_cast<std::uint8_t>(anisotropy);
			sampler.compare_function = static_cast<fyuu_rhi::CompareFunction>(reader.Integer(4));
			sampler.min_lod = reader.Float();
			sampler.max_lod = reader.Float();
			value.textures.push_back(std::move(binding));
		}
		value.Validate();
		return value;
	}
} // namespace fyuu_engine::world
