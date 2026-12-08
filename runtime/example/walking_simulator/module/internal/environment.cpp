module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <algorithm>
#include <iterator>

#include <cmath>

#include <array>

#include <numbers>
#endif
module walking_simulator:environment;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import fyuu_rhi;
import :lighting;
import :meadow;

namespace {
	constexpr unsigned char s_sky_shader[]{
#if defined(FYUU_EXAMPLE_HAS_EMBED)
#embed "../../shader/sky.slang"
#else
#include "sky.slang.bytes"
#endif
	};

	constexpr unsigned char s_ground_shader[]{
#if defined(FYUU_EXAMPLE_HAS_EMBED)
#embed "../../shader/ground.slang"
#else
#include "ground.slang.bytes"
#endif
	};

	constexpr unsigned char s_leaves_shader[]{
#if defined(FYUU_EXAMPLE_HAS_EMBED)
#embed "../../shader/leaves.slang"
#else
#include "leaves.slang.bytes"
#endif
	};
} // namespace

namespace walking_simulator {

	fyuu_engine::Quaternion SunRotation(float cycle_fraction) {
		constexpr float pi = std::numbers::pi_v<float>;
		constexpr float radians_per_degree = pi / 180;
		constexpr float opening_azimuth = -32 * radians_per_degree;
		constexpr float lowest_elevation = 15 * radians_per_degree;
		constexpr float highest_elevation = 55 * radians_per_degree;
		auto const orbit = 2 * pi * cycle_fraction;
		auto const azimuth = opening_azimuth + orbit;
		auto const elevation = std::lerp(lowest_elevation, highest_elevation, (1 - std::cos(orbit)) * .5f);
		/// @brief Rotate the light's local +Z into the descending sunlight rays.
		auto const half_tilt = (pi * .5f + elevation) * .5f;
		auto const sine = std::sin(half_tilt);
		return {-std::cos(azimuth) * sine, -std::sin(azimuth) * sine, 0, std::cos(half_tilt)};
	}

	/** @brief Creates a camera-centered sky whose sun follows the world's directional light. */
	fyuu_engine::PlacedStaticGeometry CreateSky(fyuu_engine::World& world) {
		float const corners[][3]{
		    {-1, -1, -1},
		    {1, -1, -1},
		    {1, 1, -1},
		    {-1, 1, -1},
		    {-1, -1, 1},
		    {1, -1, 1},
		    {1, 1, 1},
		    {-1, 1, 1}
		};
		constexpr std::array indices{0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
		                             1, 2, 6, 1, 6, 5, 2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7};
		float positions[indices.size()][3];
		for (std::size_t i = 0; i < indices.size(); ++i) {
			std::ranges::copy(corners[indices[i]], positions[i]);
		}
		fyuu_engine::MaterialDescriptor material;
		material.shader_source.append(std::begin(s_world_lighting_shader), std::end(s_world_lighting_shader));
		material.shader_source.append(std::begin(s_sky_shader), std::end(s_sky_shader));
		auto sky = world.PlaceStaticGeometry(
		    fyuu_engine::Geometry{
		        positions,
		        {},
		        fyuu_engine::GeometryTopology::TriangleList,
		        {},
		        {},
		        {},
		        {}
		    },
		    fyuu_engine::Transform{.scale = {80, 80, 80}}
		);
		sky.SetMaterial(material);
		return sky;
	}

	/** @brief Paints the meadow in world space using terrain normals and broad color variation. */
	fyuu_engine::MaterialDescriptor CreateGroundMaterial() {
		fyuu_engine::MaterialDescriptor material;
		material.attributes = {
		    fyuu_engine::GeometryAttribute::Position,
		    fyuu_engine::GeometryAttribute::Normal,
		    fyuu_engine::GeometryAttribute::UV
		};
		material.shader_source.append(std::begin(s_world_lighting_shader), std::end(s_world_lighting_shader));
		material.shader_source.append(std::begin(s_meadow_shader), std::end(s_meadow_shader));
		material.shader_source.append(std::begin(s_ground_shader), std::end(s_ground_shader));
		material.Validate();
		return material;
	}

	/** @brief Builds one small leaf-cluster atlas shared by the close and distant canopy meshes.
	 * The distant variant hands its pixels to the coarse mesh over the distance band.
	 */
	fyuu_engine::MaterialDescriptor CreateCanopyMaterial(bool distant) {
		constexpr unsigned size = 64;
		constexpr unsigned levels = 7;
		fyuu_engine::TextureDescriptor
		    atlas{size, size, fyuu_rhi::ResourceFlagBits::R8G8B8A8Unorm, {}, levels};
		atlas.pixels.reserve((size * size * 4 - 1) / 3 * 4);
		for (unsigned y = 0; y < size; ++y) {
			for (unsigned x = 0; x < size; ++x) {
				float const px = (x + .5f) / size * 2 - 1;
				float const py = (y + .5f) / size * 2 - 1;
				float coverage = 0;
				float shade = 0;
				for (int leaf = 0; leaf < 15; ++leaf) {
					auto const angle = leaf * 2.399963f;
					auto const dx = std::cos(angle), dy = std::sin(angle);
					auto const radial = leaf < 5 ? .18f : .48f + .075f * (leaf % 3);
					auto const along = (px * dx + py * dy - radial) / (.29f + .02f * (leaf % 3));
					auto const across = (py * dx - px * dy) / (.10f + .017f * (leaf % 4));
					auto const outline =
					    along * along + across * across * (1 + .8f * std::abs(along));
					auto const alpha = std::clamp((1.10f - outline) * 3.8f, 0.0f, 1.0f);
					if (alpha > coverage) {
						coverage = alpha;
						shade = .61f + .08f * (leaf % 4) +
						    .065f * (1 - std::min(std::abs(across), 1.0f));
					}
				}
				auto const gray = std::byte(static_cast<unsigned char>(shade * 255));
				atlas.pixels.insert(
				    atlas.pixels.end(),
				    {gray, gray, gray, std::byte(static_cast<unsigned char>(coverage * 255))}
				);
			}
		}
		/** @brief Average coverage and weight the next level's color by visible area. */
		std::size_t first = 0;
		for (unsigned width = size; width > 1; width /= 2) {
			for (unsigned y = 0; y < width; y += 2) {
				for (unsigned x = 0; x < width; x += 2) {
					unsigned coverage = 0;
					unsigned shade = 0;
					for (auto offset : {0u, 1u, width, width + 1}) {
						auto const index = first + (y * width + x + offset) * 4;
						auto const alpha = std::to_integer<unsigned>(atlas.pixels[index + 3]);
						coverage += alpha;
						shade += alpha * std::to_integer<unsigned>(atlas.pixels[index]);
					}
					auto const gray = coverage ? std::byte(shade / coverage) : std::byte{};
					atlas.pixels.insert(
					    atlas.pixels.end(),
					    {gray, gray, gray, std::byte(coverage / 4)}
					);
				}
			}
			first += width * width * 4;
		}

		fyuu_engine::MaterialDescriptor material;
		using fyuu_engine::GeometryAttribute;
		material.attributes = {
		    GeometryAttribute::Position,
		    GeometryAttribute::Normal,
		    GeometryAttribute::UV,
		    GeometryAttribute::Color
		};
		fyuu_engine::MaterialTextureBinding leaves{.texture = std::move(atlas)};
		leaves.sampler.address_mode_u = fyuu_rhi::AddressMode::ClampToEdge;
		leaves.sampler.address_mode_v = fyuu_rhi::AddressMode::ClampToEdge;
		material.textures.push_back(std::move(leaves));
		material.shader_source = distant ? "#define LEAF_DISTANT true\n" : "#define LEAF_DISTANT false\n";
		material.shader_source.append(std::begin(s_world_lighting_shader), std::end(s_world_lighting_shader));
		material.shader_source.append(std::begin(s_leaves_shader), std::end(s_leaves_shader));
		return material;
	}

} // namespace walking_simulator
