module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <string>
#include <cmath>
#include <cstdint>
#include <array>
#include <span>
#endif
#include <PerlinNoise.hpp>
module walking_simulator:grass;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import fyuu_rhi;
import :lighting;
import :terrain;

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
		    s_world_lighting_shader + s_meadow_shader +
		    R"(
struct Constants {
    row_major float4x4 model_view_projection; float4 model_rows[3];
#if GRASS_MESH
    uint4 draw_info;
#endif
};
[[vk::push_constant]] ConstantBuffer<Constants> transforms;
#if GRASS_MESH
[[vk::binding(0,1)]] ByteAddressBuffer geometry : register(t0,space1);
[[vk::binding(1,1)]] ByteAddressBuffer geometry_layout : register(t1,space1);
#else
[[vk::binding(0,0)]] Texture2D<float4> heights : register(t0,space0);
[[vk::binding(1,0)]] SamplerState height_sampler : register(s1,space0);
#endif
struct Vertex { float4 position : SV_Position; float3 normal : TEXCOORD0; float3 color : COLOR0; float3 world : TEXCOORD1; float depth : TEXCOORD2; };
struct Patch { uint blades; float depth; };
uint hash(uint value) { value^=value>>16; value*=0x7feb352d; value^=value>>15; value*=0x846ca68b; return value^(value>>16); }
float random(uint value) { return (hash(value)>>8)*(1.0/16777216.0); }
Patch patch_info(float3 p0,float3 p1,float3 p2) {
    float4 clip=mul(transforms.model_view_projection,float4((p0+p1+p2)/3,1));
    Patch result;
    result.depth=clip.w;
    result.blades=uint(lerp(24.0,5.0,smoothstep(7.0,21.0,result.depth)));
    if (result.depth<-.8 || result.depth>24 || any(abs(clip.xy)>max(result.depth,0.0)+2)) { result.blades=0; }
    return result;
}
/** @brief Identical quadratic Bezier evaluation is used by both entry points. */
Vertex blade_vertex(float3 p0,float3 p1,float3 p2,uint parity,uint blade,float t,float side,Patch patch) {
    float2 translation=float2(transforms.model_rows[0].w,transforms.model_rows[1].w);
    uint cell_seed=hash(asuint(p0.x+translation.x)^hash(asuint(p0.y+translation.y))^hash(parity));
    uint seed=hash(cell_seed+blade*179);
    /** @brief Six neighbouring blades share a tuft anchor while remaining inside their seed triangle. */
    uint tuft=hash(cell_seed+(blade/6)*977);
    float u=sqrt(random(seed)), v=random(seed+1);
    float au=sqrt(random(tuft+71)), av=random(tuft+72);
    float3 anchor=p0*(1-au)+p1*(au*(1-av))+p2*(au*av);
    float3 scattered=p0*(1-u)+p1*(u*(1-v))+p2*(u*v);
    float3 root=lerp(anchor,scattered,.42);
    float2 world=root.xy+translation;
    float3 habitat=meadow(world);
    float survival=smoothstep(random(tuft+73)*.30,random(tuft+73)*.30+.20,habitat.x);
    float fade=survival*(1-smoothstep(19.0,24.0,patch.depth));
    float angle=random(tuft+4)*6.2831853+(random(seed+2)-.5)*2.8;
    float3 forward=float3(cos(angle),sin(angle),0), across=float3(-sin(angle),cos(angle),0);
    float dry=saturate(habitat.y*.55+random(seed+8)*.45-.1);
    float height=lerp(.16,.44,random(tuft+3))*lerp(.65,1.15,random(seed+3))*fade;
    float width=lerp(.008,.015,random(seed+4))*fade;
    float lean=lerp(.25,.85,random(seed+9));
    float3 point=root+float3(0,0,height*(t-.28*t*t))+forward*(height*lean*t*t);
    point.z-=.012;
    /** @brief Taper to a true point; the folded cross-section avoids broad rectangular ribbons. */
    point+=across*side*width*pow(1-t,.85);
    Vertex result;
    float4 local=float4(point,1);
    result.position=mul(transforms.model_view_projection,local);
    result.depth=result.position.w;
    result.world=float3(dot(transforms.model_rows[0],local),dot(transforms.model_rows[1],local),dot(transforms.model_rows[2],local));
    float3 derivative=float3(0,0,height*(1-.56*t))+forward*(height*lean*2*t);
    result.normal=normalize(cross(across,derivative)+across*side*.18*height+float3(0,0,.0001));
    float shade=lerp(.88,1.12,random(seed+5));
    float3 green=lerp(float3(.105,.216,.035),float3(.39,.57,.105),sqrt(t));
    float3 straw=lerp(float3(.155,.201,.041),float3(.49,.51,.147),t);
    result.color=lerp(green,straw,smoothstep(.38,.92,dry))*shade*lerp(.72,1.0,smoothstep(0,.60,t));
    return result;
}
#if GRASS_MESH
groupshared float3 patch_vertices[3];
groupshared uint patch_blades;
groupshared float patch_depth;
[shader("mesh")]
[numthreads(GRASS_MESH_THREADS,1,1)]
[outputtopology("triangle")]
void mesh_main(uint3 group:SV_GroupID,uint thread:SV_GroupIndex,
    OutputVertices<Vertex,120> vertices,OutputIndices<uint3,72> triangles) {
    /** @brief Load and classify the seed triangle once per workgroup, rather than repeating raw-buffer reads in every lane. */
    if (thread==0) {
        uint first=transforms.draw_info.y+group.x*3;
        uint base=geometry_layout.Load(24), positions=geometry_layout.Load(0);
        patch_vertices[0]=asfloat(geometry.Load3(positions+geometry.Load(base+first*4)*12));
        patch_vertices[1]=asfloat(geometry.Load3(positions+geometry.Load(base+(first+1)*4)*12));
        patch_vertices[2]=asfloat(geometry.Load3(positions+geometry.Load(base+(first+2)*4)*12));
        Patch info=patch_info(patch_vertices[0],patch_vertices[1],patch_vertices[2]);
        patch_blades=info.blades;patch_depth=info.depth;
    }
    GroupMemoryBarrierWithGroupSync();
    Patch patch;patch.blades=patch_blades;patch.depth=patch_depth;
    SetMeshOutputCounts(patch.blades*5,patch.blades*3);
    for (uint vertex=thread;vertex<patch.blades*5;vertex+=GRASS_MESH_THREADS) {
        vertices[vertex]=blade_vertex(patch_vertices[0],patch_vertices[1],patch_vertices[2],group.x%2,vertex/5,((vertex%5)/2)*.5,((vertex%5)%2)*2.0-1,patch);
    }
    for (uint primitive=thread;primitive<patch.blades*3;primitive+=GRASS_MESH_THREADS) {
        uint offset=(primitive/3)*5;
        uint face=primitive%3;
        triangles[primitive]=offset+(face==0?uint3(0,1,2):face==1?uint3(1,3,2):uint3(2,3,4));
    }
}
#else
/** @brief Reconstruct the same terrain samples from an exact packed-float height texture. */
float terrain_height(float2 local) {
    float2 world=local+float2(transforms.model_rows[0].w,transforms.model_rows[1].w);
    uint4 bytes=uint4(round(heights.SampleLevel(height_sampler,(world+48.5)/97.0,0)*255));
    return asfloat(bytes.x|(bytes.y<<8)|(bytes.z<<16)|(bytes.w<<24));
}
[shader("vertex")]
Vertex vertex_main(float3 encoded:POSITION) {
    uint id=uint(encoded.x);
    uint triangle=id/(24*9), parity=triangle%2, cell=triangle/2;
    float2 origin=float2(cell%8,cell/8)-4;
    float2 q0=origin, q1=origin+(parity==0?float2(1,0):float2(1,1));
    float2 q2=origin+(parity==0?float2(1,1):float2(0,1));
    float3 p0=float3(q0,terrain_height(q0));
    float3 p1=float3(q1,terrain_height(q1));
    float3 p2=float3(q2,terrain_height(q2));
    Patch patch=patch_info(p0,p1,p2);
    uint blade=(id%(24*9))/9;
    if (blade>=patch.blades) { Vertex hidden=(Vertex)0; hidden.position=float4(2,2,2,1); return hidden; }
    static const uint corners[9]={0,1,2,1,3,2,2,3,4};
    uint corner=corners[id%9];
    return blade_vertex(p0,p1,p2,parity,blade,(corner/2)*.5,(corner%2)*2.0-1,patch);
}
#endif
[shader("fragment")]
float4 fragment_main(Vertex input,bool front:SV_IsFrontFace) : SV_Target0 {
    float3 n=normalize(input.normal)*(front?1:-1);
    float3 light=lighting.direction_to_light.xyz;
    /** @brief A thin blade passes light through its back and catches sky on both sides. */
    float facing=dot(n,light);
    float direct=.20+.62*saturate(facing)+.40*saturate(-facing);
    float3 ambient=hemisphere_light(normalize(n+float3(0,0,.55)));
    float3 color=input.color*(ambient+lighting.directional_radiance.rgb*sun_visibility(input.world)*direct);
    return float4(meadow_haze(display_color(color),input.depth),1);
}
)";
		return material;
	}
	/** @brief Packs world-height float bits exactly into RGBA8; decoding is independent of sampler interpolation. */
	fyuu_engine::TextureDescriptor CreateGrassHeights(siv::BasicPerlinNoise<float> const& perlin) {
		fyuu_engine::TextureDescriptor texture{
		    97,
		    97,
		    fyuu_rhi::ResourceFlagBits::R8G8B8A8Unorm,
		    std::vector<std::byte>(97 * 97 * 4)
		};
		for (int y = 0; y < 97; ++y) {
			for (int x = 0; x < 97; ++x) {
				auto bits = std::bit_cast<std::uint32_t>(
				    TerrainHeight(perlin, float(x - 48), float(y - 48))
				);
				for (unsigned channel = 0; channel < 4; ++channel) {
					texture.pixels[(y * 97 + x) * 4 + channel] =
					    std::byte((bits >> (channel * 8)) & 255u);
				}
			}
		}
		return texture;
	}

	/** @brief Uses identical 8m patches for both stages; the Vertex path shares one compact draw template.
     * @note A shared 27,648-vertex draw template costs under 1 MiB of GPU storage, independent of patch count.
     * The Vertex shader reads explicit blade IDs and reads the compact height texture; no CPU blade meshes are retained.
     */
	std::array<GrassPatch, 144> CreateGrass(
	    fyuu_engine::World& world,
	    siv::BasicPerlinNoise<float> const& perlin,
	    fyuu_rhi::Backend backend,
	    GrassMode mode
	) {
		fyuu_rhi::Instance instance(backend, {.application_name = "Walking Simulator"});
		auto devices = instance.EnumeratePhysicalDevices();
		auto const limits = devices.BestPerformance().GetMeshShaderLimits();
		/** @brief This shader supports any positive X workgroup size up to 128, with fixed output coverage. */
		auto const mesh_threads = limits ?
		    std::min({128u, limits->work_group.max_invocations, limits->work_group.max_size[0]}) :
		    0u;
		bool const supported = mesh_threads != 0 && limits->work_group.max_size[1] >= 1 &&
		    limits->work_group.max_size[2] >= 1 && limits->max_output_vertices >= 120 &&
		    limits->max_output_primitives >= 72;
		if (mode == GrassMode::Mesh && !supported) {
			throw std::runtime_error{"Selected device does not meet Mesh grass limits"};
		}
		bool mesh = mode == GrassMode::Mesh || (mode == GrassMode::Auto && supported);
		auto material = CreateGrassMaterial(mesh ? mesh_threads : 0u);
		if (!mesh) {
			fyuu_engine::MaterialTextureBinding binding{.texture = CreateGrassHeights(perlin)};
			binding.sampler.address_mode_u = fyuu_rhi::AddressMode::ClampToEdge;
			binding.sampler.address_mode_v = fyuu_rhi::AddressMode::ClampToEdge;
			material.textures.push_back(std::move(binding));
		}
		material.Validate();
		constexpr std::size_t vertices = 8 * 8 * 2 * 24 * 9;
		/** @brief The temporary template exceeds the portable stack budget; Geometry borrows it only until compression completes. */
		auto template_positions =
		    mesh ? std::unique_ptr<float[][3]>{} : std::make_unique<float[][3]>(vertices);
		auto template_normals =
		    mesh ? std::unique_ptr<float[][3]>{} : std::make_unique<float[][3]>(vertices);
		if (!mesh) {
			for (std::size_t i = 0; i < vertices; ++i) {
				template_positions[i][0] = float(i);
				template_normals[i][2] = 1;
			}
		}
		std::array<float[3], 8 * 8 * 6> positions{}, normals{};
		for (auto& normal : normals) {
			normal[2] = 1;
		}
		std::array<GrassPatch, 144> grass;
		std::size_t index = 0;
		for (int ty = 0; ty < 12; ++ty) {
			for (int tx = 0; tx < 12; ++tx) {
				float cx = tx * 8.0f - 44, cy = ty * 8.0f - 44;
				std::array<std::array<float, 9>, 9> heights;
				for (std::size_t row = 0; row < heights.size(); ++row) {
					for (std::size_t column = 0; column < heights[row].size(); ++column) {
						heights[row][column] =
						    TerrainHeight(perlin, cx + float(column) - 4, cy + float(row) - 4);
					}
					auto const [low, high] = std::ranges::minmax(heights[row]);
					if (row == 0) {
						grass[index].minimum_height = low;
						grass[index].maximum_height = high;
					} else {
						grass[index].minimum_height = std::min(grass[index].minimum_height, low);
						grass[index].maximum_height = std::max(grass[index].maximum_height, high);
					}
				}
				if (mesh) {
					std::size_t vertex = 0;
					for (int y = -4; y < 4; ++y) {
						for (int x = -4; x < 4; ++x) {
							for (
							    auto corner : std::array<std::array<int, 2>, 6>{
							        {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}
							    }
							) {
								float lx = float(x + corner[0]), ly = float(y + corner[1]);
								positions[vertex][0] = lx;
								positions[vertex][1] = ly;
								positions[vertex][2] =
								    heights[y + corner[1] + 4][x + corner[0] + 4];
								++vertex;
							}
						}
					}
					grass[index].geometry =
					    world.PlaceStaticGeometry({positions, normals}, {{cx, cy, 0}});
				} else {
					fyuu_engine::Geometry source{
					    {template_positions.get(), vertices},
					    {template_normals.get(), vertices}
					};
					grass[index].geometry = world.PlaceStaticGeometry(source, {{cx, cy, 0}});
				}
				grass[index].geometry.SetMaterial(material);
				++index;
			}
		}
		std::println(
		    "Grass pipeline={}; shared blade shape, density LOD and 24m depth limit",
		    mesh ? "Mesh" : "Vertex"
		);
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
