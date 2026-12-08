struct Constants { row_major float4x4 model_view_projection; float4 model_rows[3]; };
[[vk::push_constant]] ConstantBuffer<Constants> transforms;
struct Input { float3 position : POSITION; float3 normal : NORMAL; float2 appearance : TEXCOORD; };
struct Output { float4 position : SV_Position; float3 world : TEXCOORD0; float3 normal : TEXCOORD1; float depth : TEXCOORD2; float2 appearance : TEXCOORD3; };
[shader("vertex")]
Output vertex_main(Input input) {
    Output output;
    float4 p = float4(input.position, 1);
    output.position = mul(transforms.model_view_projection, p);
    output.depth = output.position.w;
    output.appearance = input.appearance;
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
    float3 habitat=meadow(input.appearance);
    float path=1-smoothstep(-.22,.67,habitat.z);
    float macro=lerp(.91,1.08,meadow_noise(input.appearance*.12));
    float3 earth=lerp(float3(.25,.174,.104),float3(.33,.245,.156),meadow_noise(input.appearance*2.6));
    float3 living=lerp(float3(.26,.39,.078),float3(.43,.54,.13),habitat.x);
    living*=lerp(.87,1.12,meadow_noise(input.appearance*.47));
    float3 litter=float3(.41,.43,.15);
    float3 meadow_color=lerp(living,litter,habitat.y*.5)*macro;
    float3 albedo=lerp(lerp(earth,meadow_color,.88+.12*habitat.x),earth,path);
    /** @brief Dense cover darkens the ground at the same world-space locations where blade roots accumulate. */
    albedo*=lerp(1.0,.80,habitat.x*(1-path));
    /** @brief Sparse cream blossoms dissolve with distance to avoid sparkling subpixel dots. */
    float2 flower_grid = input.appearance * 2.1;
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
