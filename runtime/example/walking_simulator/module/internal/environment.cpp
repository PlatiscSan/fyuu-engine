module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <string>
#include <cmath>
#include <array>
#include <vector>
#endif
module walking_simulator:environment;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import fyuu_rhi;
import :lighting;

namespace walking_simulator {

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
		material.shader_source = std::string{s_world_lighting_shader} + R"(
struct Constants { row_major float4x4 model_view_projection; float4 model_rows[3]; };
[[vk::push_constant]] ConstantBuffer<Constants> transforms;
struct SkyVertex { float4 position : SV_Position; float3 ray : TEXCOORD0; };
[shader("vertex")]
SkyVertex vertex_main(float3 local : POSITION) {
    SkyVertex v;
    v.position = mul(transforms.model_view_projection, float4(local, 1));
    v.ray = local;
    return v;
}
/** @brief Joins soft lobes into a single rounded cloud silhouette. */
float cloud_lobe(float2 p, float2 center, float2 radius) {
    return 1-smoothstep(.57,1.0,length((p-center)/radius));
}
[shader("fragment")]
float4 fragment_main(SkyVertex input) : SV_Target0 {
    float3 ray = normalize(input.ray);
    float altitude = max(0, ray.z);
    float3 horizon = float3(.87, .78, .81);
    float3 sky = lerp(horizon, float3(.31,.65,.87), smoothstep(0,.45,altitude));
    float sun_alignment = saturate(dot(ray, lighting.direction_to_light.xyz));
    float sun = pow(sun_alignment, 10);
    float halo = pow(sun_alignment, 120);
    sky = lerp(sky, float3(1,.85,.67), saturate(.44*sun + .38*halo));
    /** @brief Antialias the sun's angular silhouette before clouds and terrain obscure it. */
    float sun_distance = length(ray - lighting.direction_to_light.xyz);
    float edge = max(.5*fwidth(sun_distance), .0001);
    float disc = 1-smoothstep(.027-edge,.027+edge,sun_distance);
    sky = lerp(sky, float3(1,.96,.83), disc);
    float2 p = float2(ray.x+.018*sin(ray.z*71),ray.z+.014*sin(ray.x*81));
    float cloud = cloud_lobe(p,float2(-.22,.46),float2(.30,.145));
    cloud += cloud_lobe(p,float2(-.34,.52),float2(.16,.17));
    cloud += cloud_lobe(p,float2(-.14,.63),float2(.17,.22));
    cloud += cloud_lobe(p,float2(-.03,.51),float2(.17,.14));
    cloud += cloud_lobe(p,float2(.53,.29),float2(.26,.075));
    cloud += cloud_lobe(p,float2(.62,.34),float2(.16,.095));
    float cover = smoothstep(.22,.69,cloud) * smoothstep(-.05,.35,-ray.y);
    float bright = smoothstep(.34,.67,altitude + .09*sun - .055*min(cloud,2));
    float3 clouds = lerp(float3(.87,.67,.76),float3(1,.94,.80),bright);
    float3 painted = lerp(sky,clouds,cover);
    /** @brief Two cool silhouettes establish the depth of the painted horizon. */
    float azimuth = atan2(ray.x, -ray.y);
    float ridge = .102 + .058*cos(azimuth*3-1.5) + .033*cos(azimuth*7-2.8)
                       + .012*cos(azimuth*17+1.0) + .008*cos(azimuth*29);
    float foothills = .055 + .023*cos(azimuth*5+.75) + .016*cos(azimuth*11-.8);
    painted = lerp(painted,float3(.64,.71,.85),1-smoothstep(ridge-.003,ridge+.003,ray.z));
    painted = lerp(painted,float3(.62,.73,.83),1-smoothstep(foothills-.002,foothills+.003,ray.z));
    return float4(painted,1);
}
)";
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
		    fyuu_engine::GeometryAttribute::Normal
		};
		material.shader_source = std::string{s_world_lighting_shader} + s_meadow_shader +
		    R"(
struct Constants { row_major float4x4 model_view_projection; float4 model_rows[3]; };
[[vk::push_constant]] ConstantBuffer<Constants> transforms;
struct Input { float3 position : POSITION; float3 normal : NORMAL; };
struct Output { float4 position : SV_Position; float3 world : TEXCOORD0; float3 normal : TEXCOORD1; float depth : TEXCOORD2; };
[shader("vertex")]
Output vertex_main(Input input) {
    Output output;
    float4 p = float4(input.position, 1);
    output.position = mul(transforms.model_view_projection, p);
    output.depth = output.position.w;
    output.world = float3(dot(transforms.model_rows[0],p), dot(transforms.model_rows[1],p), dot(transforms.model_rows[2],p));
    float3 a=float3(transforms.model_rows[0].x, transforms.model_rows[1].x, transforms.model_rows[2].x);
    float3 b=float3(transforms.model_rows[0].y, transforms.model_rows[1].y, transforms.model_rows[2].y);
    float3 c=float3(transforms.model_rows[0].z, transforms.model_rows[1].z, transforms.model_rows[2].z);
    output.normal = cross(b,c)*input.normal.x + cross(c,a)*input.normal.y + cross(a,b)*input.normal.z;
    return output;
}
[shader("fragment")]
float4 fragment_main(Output input) : SV_Target0 {
    float3 n=normalize(input.normal);
    float3 habitat=meadow(input.world.xy);
    float path=1-smoothstep(-.22,.67,habitat.z);
    float macro=lerp(.91,1.08,meadow_noise(input.world.xy*.12));
    float3 earth=lerp(float3(.25,.174,.104),float3(.33,.245,.156),meadow_noise(input.world.xy*2.6));
    float3 living=lerp(float3(.26,.39,.078),float3(.43,.54,.13),habitat.x);
    living*=lerp(.87,1.12,meadow_noise(input.world.xy*.47));
    float3 litter=float3(.41,.43,.15);
    float3 meadow_color=lerp(living,litter,habitat.y*.5)*macro;
    float3 albedo=lerp(lerp(earth,meadow_color,.88+.12*habitat.x),earth,path);
    /** @brief Dense cover darkens the ground at the same world-space locations where blade roots accumulate. */
    albedo*=lerp(1.0,.80,habitat.x*(1-path));
    /** @brief Sparse cream blossoms dissolve with distance to avoid sparkling subpixel dots. */
    float2 flower_grid = input.world.xy * 2.1;
    float2 tile = floor(flower_grid);
    float seed = meadow_noise(tile*1.13);
    float2 flower = abs(frac(flower_grid) - float2(.25 + .5*seed,.70 - .4*seed));
    float petal = min(length(flower-float2(.065,0)),length(flower-float2(0,.065)));
    float bloom = (1-smoothstep(.037,.069,petal)) * step(.63,seed) * habitat.x * (1-path);
    bloom *= 1-smoothstep(7,18,input.depth);
    float heart = 1-smoothstep(.024,.047,length(flower));
    albedo = lerp(albedo,lerp(float3(.88,.84,.60),float3(.95,.55,.13),heart),bloom);
    float sunlight=saturate((dot(n,lighting.direction_to_light.xyz)+.15)/1.15);
    float3 ambient=hemisphere_light(n);
    float3 color=albedo*(ambient+lighting.directional_radiance.rgb*sun_visibility(input.world)*sunlight*lerp(.78,.66,path));
    /** @brief This example presents an UNORM attachment; encode linear lighting exactly once here. */
    return float4(meadow_haze(display_color(color),input.depth),1);
}
)";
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
		material.shader_source = std::string{s_world_lighting_shader} +
		    (distant ? "#define LEAF_DISTANT 1\n" : "#define LEAF_DISTANT 0\n") + R"(
struct Constants { row_major float4x4 model_view_projection; float4 model_rows[3]; };
[[vk::push_constant]] ConstantBuffer<Constants> transforms;
[[vk::binding(0,0)]] Texture2D<float4> atlas : register(t0, space0);
[[vk::binding(1,0)]] SamplerState leaf_sampler : register(s1, space0);
struct Input { float3 position : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD0; float4 color : COLOR0; };
struct Output { float4 position : SV_Position; float3 normal : TEXCOORD0; float2 uv : TEXCOORD1;
                float depth : TEXCOORD2; float3 color : COLOR0; };
[shader("vertex")]
Output vertex_main(Input input) {
    Output v;
    v.position = mul(transforms.model_view_projection, float4(input.position, 1));
    v.depth = v.position.w;
    v.normal = float3(dot(transforms.model_rows[0].xyz,input.normal),
                      dot(transforms.model_rows[1].xyz,input.normal),
                      dot(transforms.model_rows[2].xyz,input.normal));
    v.uv = input.uv;
    v.color = input.color.rgb;
    return v;
}
/** @brief Interleaved gradient noise scatters the cross-fade without temporal flicker. */
float fade_threshold(float2 pixel) {
    return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}
[shader("fragment")]
float4 fragment_main(Output input) : SV_Target0 {
    /** @brief Both detail levels stay resident; distance decides which pixels each one keeps.
     * The near mesh hands its pixels to the distant mesh over one band, so the two
     * canopy shapes never swap within a single frame.
     */
    float blend = smoothstep(24.0, 29.0, input.depth);
    float threshold = fade_threshold(input.position.xy);
    if (LEAF_DISTANT ? threshold >= blend : threshold < blend) { discard; }
    float4 leaf = atlas.Sample(leaf_sampler,input.uv);
    if (leaf.a < .43) { discard; }
    float3 normal = normalize(input.normal);
    float direct = .36 + .57 * saturate(dot(normal,lighting.direction_to_light.xyz));
    float3 color = leaf.r * input.color * (hemisphere_light(normal) + lighting.directional_radiance.rgb * direct);
    return float4(meadow_haze(display_color(color),input.depth),1);
}
)";
		return material;
	}

	/** @brief Selects automatic capability dispatch or one explicit grass pipeline for comparison. */
	enum class GrassMode { Auto, Mesh, Vertex };
	/** @brief Retains the render placement and the sampled ground height interval used for patch culling. */
	struct GrassPatch {
		fyuu_engine::PlacedStaticGeometry geometry;
		float minimum_height = 0;
		float maximum_height = 0;
	};

} // namespace walking_simulator
