module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <utility>

#include <vector>

#include <algorithm>
#include <iterator>

#include <string>

#include <cmath>

#include <cstdint>

#include <array>

#include <variant>

#include <span>

#include <bit>
#endif
module walking_simulator:grass;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import fyuu_rhi;
import :lighting;
import :terrain;
import :meadow;

namespace {
	constexpr unsigned char s_grass_shader[]{
#if defined(FYUU_EXAMPLE_HAS_EMBED)
#embed "../../shader/grass.slang"
#else
#include "grass.slang.bytes"
#endif
	};
} // namespace

namespace walking_simulator {

	/** @brief Shares blade shape, distribution, lighting and LOD between Mesh and traditional Vertex stages. */
	fyuu_engine::MaterialDescriptor CreateGrassMaterial(std::uint32_t mesh_threads) {
		bool const mesh = mesh_threads != 0;
		fyuu_engine::MaterialDescriptor material;
		if (mesh) {
			material.geometry_stage = fyuu_engine::MaterialMeshStage{"mesh_main", {}, 1};
		}
		material.shader_source =
		    std::string{mesh ? "#define GRASS_MESH 1\n" : "#define GRASS_MESH 0\n"} +
		    "#define GRASS_MESH_THREADS " + std::to_string(mesh_threads) + "\n" +
		    "#define CHUNK_EDGE " + std::to_string(s_chunk_size) + "\n" +
		    "#define CHUNK_SAMPLES " + std::to_string(s_chunk_samples) + "\n";
		material.shader_source.append(std::begin(s_world_lighting_shader), std::end(s_world_lighting_shader));
		material.shader_source.append(std::begin(s_meadow_shader), std::end(s_meadow_shader));
		material.shader_source.append(std::begin(s_grass_shader), std::end(s_grass_shader));
		return material;
	}
	/** @brief Selects the mesh path only on devices supporting every requirement of the blade shader. */
	std::uint32_t SelectGrassMeshThreads(fyuu_engine::RenderBackend backend) {
		fyuu_rhi::Instance instance(backend, {.application_name = "Walking Simulator"});
		auto devices = instance.EnumeratePhysicalDevices();
		auto const limits = devices.BestPerformance().GetMeshShaderLimits();
		if (!limits || limits->work_group.max_size[1] == 0 || limits->work_group.max_size[2] == 0 ||
		    limits->max_output_vertices < 120 || limits->max_output_primitives < 72) {
			return 0;
		}
		return std::min({128u, limits->work_group.max_invocations, limits->work_group.max_size[0]});
	}

	/** @brief Adds absolute appearance coordinates after the packed height rows. */
	fyuu_engine::TextureDescriptor GrassHeights(ChunkHeights const& heights, ChunkCoordinate chunk) {
		constexpr auto columns = s_chunk_samples;
		constexpr auto rows = columns + 1;
		fyuu_engine::TextureDescriptor texture{
		    columns,
		    rows,
		    fyuu_engine::ResourceFlagBits::R8G8B8A8Unorm,
		    std::vector<std::byte>(columns * rows * sizeof(float))
		};
		auto Pack = [&](std::size_t index, float value) {
			auto const bits = std::bit_cast<std::uint32_t>(value);
			for (unsigned channel = 0; channel < sizeof(float); ++channel) {
				texture.pixels[index * sizeof(float) + channel] =
				    std::byte((bits >> (channel * 8)) & 255u);
			}
		};
		for (std::size_t i = 0; i < heights.size(); ++i) {
			Pack(i, heights[i]);
		}
		Pack(heights.size(), static_cast<float>(double(chunk[0]) * s_chunk_size));
		Pack(heights.size() + 1, static_cast<float>(double(chunk[1]) * s_chunk_size));
		return texture;
	}

	/** @brief Reuses one seed mesh for each patch or one blade-ID stream on vertex-only devices. */
	fyuu_engine::Geometry GrassGeometry(bool mesh) {
		constexpr int half = s_grass_patch_edge / 2;
		constexpr int cells = s_grass_patch_edge * s_grass_patch_edge;
		constexpr int seed_vertices = cells * 6;
		if (mesh) {
			static auto const s_positions = [] {
				std::array<float[3], seed_vertices> positions{};
				constexpr std::array corners{
				    std::array{0, 0}, std::array{1, 0}, std::array{1, 1},
				    std::array{0, 0}, std::array{1, 1}, std::array{0, 1}
				};
				std::size_t vertex = 0;
				for (int y = -half; y < half; ++y) {
					for (int x = -half; x < half; ++x) {
						for (auto const& corner : corners) {
							positions[vertex][0] = float(x + corner[0]);
							positions[vertex][1] = float(y + corner[1]);
							++vertex;
						}
					}
				}
				return positions;
			}();
			static auto const s_normals = [] {
				std::array<float[3], seed_vertices> normals{};
				for (auto& normal : normals) {
					normal[2] = 1;
				}
				return normals;
			}();
			return {s_positions, s_normals};
		}

		/** @brief Keep the large Vertex fallback template off the stack and reuse it across all streamed chunks. */
		constexpr std::size_t vertices = cells * 2 * 24 * 9;
		static auto const s_template = [] {
			auto positions = std::make_unique<float[][3]>(vertices);
			auto normals = std::make_unique<float[][3]>(vertices);
			for (std::size_t i = 0; i < vertices; ++i) {
				positions[i][0] = float(i);
				normals[i][2] = 1;
			}
			return std::pair{std::move(positions), std::move(normals)};
		}();
		return {{s_template.first.get(), vertices}, {s_template.second.get(), vertices}};
	}

	/** @brief Places grass only for the nearby chunks using their terrain samples. */
	GrassTile CreateGrassTile(
	    fyuu_engine::World& world,
	    ChunkCoordinate chunk,
	    ChunkCoordinate origin,
	    ChunkHeights const& heights,
	    fyuu_engine::MaterialDescriptor const& base_material
	) {
		auto material = base_material;
		fyuu_engine::MaterialTextureBinding binding{.texture = GrassHeights(heights, chunk)};
		binding.sampler.address_mode_u = fyuu_engine::AddressMode::ClampToEdge;
		binding.sampler.address_mode_v = fyuu_engine::AddressMode::ClampToEdge;
		material.textures.push_back(std::move(binding));
		auto const geometry = GrassGeometry(
		    std::holds_alternative<fyuu_engine::MaterialMeshStage>(material.geometry_stage)
		);
		auto const center = LocalChunkCenter(chunk, origin);
		GrassTile grass;
		for (int y = 0; y < s_patches_per_edge; ++y) {
			for (int x = 0; x < s_patches_per_edge; ++x) {
				auto const column = x * s_grass_patch_edge, row = y * s_grass_patch_edge;
				auto& patch = grass[y * s_patches_per_edge + x];
				patch.minimum_height = patch.maximum_height = heights[row * s_chunk_samples + column];
				for (int dy = 0; dy <= s_grass_patch_edge; ++dy) {
					for (int dx = 0; dx <= s_grass_patch_edge; ++dx) {
						auto const height = heights[(row + dy) * s_chunk_samples + column + dx];
						patch.minimum_height = std::min(patch.minimum_height, height);
						patch.maximum_height = std::max(patch.maximum_height, height);
					}
				}
				constexpr auto first = -s_chunk_half + s_grass_patch_edge / 2;
				patch.geometry = world.PlaceStaticGeometry(
				    geometry, {{center[0] + column + first, center[1] + row + first, 0}}
				);
				patch.geometry.SetMaterial(material);
			}
		}
		return grass;
	}

	/** @brief Rejects distant or off-screen patches before either grass pipeline consumes their templates. */
	void UpdateGrass(std::span<GrassPatch> grass, fyuu_engine::Camera const& camera, float aspect) {
		using fyuu_engine::Vector3;
		auto const [x, y, z, w] = camera.rotation;
		Vector3 const right{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)};
		Vector3 const up{2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)};
		Vector3 const forward{2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
		auto const half_height = std::tan(
		    std::get<fyuu_engine::PerspectiveProjection>(camera.projection).field_of_view * .5f
		);
		auto const half_width = aspect * half_height;
		std::array<Vector3, 5> planes{};
		planes[0] = forward;
		for (std::size_t axis = 0; axis < 3; ++axis) {
			planes[1][axis] = half_width * forward[axis] + right[axis];
			planes[2][axis] = half_width * forward[axis] - right[axis];
			planes[3][axis] = half_height * forward[axis] + up[axis];
			planes[4][axis] = half_height * forward[axis] - up[axis];
		}
		for (auto& patch : grass) {
			auto const center = patch.geometry.GetPosition();
			auto const mid_height = (patch.minimum_height + patch.maximum_height) * .5f;
			Vector3 const offset{
			    center[0] - camera.position[0],
			    center[1] - camera.position[1],
			    center[2] + mid_height - camera.position[2]
			};
			/** @brief The extra half metre bounds the grass blade's procedural displacement. */
			Vector3 const extent{
			    4.5f,
			    4.5f,
			    (patch.maximum_height - patch.minimum_height) * .5f + .5f
			};
			auto const outside = std::ranges::any_of(planes, [&](Vector3 const& plane) {
				float support = 0;
				for (std::size_t axis = 0; axis < 3; ++axis) {
					support += plane[axis] * offset[axis] + std::abs(plane[axis]) * extent[axis];
				}
				return support < 0;
			});
			patch.geometry.SetVisible(
			    !outside && offset[0] * offset[0] + offset[1] * offset[1] < 30 * 30
			);
		}
	}

} // namespace walking_simulator
