module;
#include <version>
module walking_simulator:lighting;

namespace walking_simulator {

	/** @brief Reads the Renderer-owned lighting block shared by all views and lit materials. */
	inline constexpr char s_world_lighting_shader[] = R"(
struct WorldLighting {
    float4 sky;
    float4 ground;
    float4 direction_to_light;
    float4 directional_radiance;
    row_major float4x4 world_to_shadow;
};
[[vk::binding(0, 2)]] ConstantBuffer<WorldLighting> lighting : register(b0, space2);
[[vk::binding(1, 2)]] Texture2D<float> shadow_depth : register(t1, space2);
[[vk::binding(2, 2)]] SamplerState shadow_sampler : register(s2, space2);
float sun_visibility(float3 world) {
    if (lighting.direction_to_light.w == 0) { return 1.0; }
    float3 clip = mul(lighting.world_to_shadow, float4(world, 1)).xyz;
    float2 uv = clip.xy * float2(.5, -.5) + .5;
    if (any(uv < 0) || any(uv > 1) || clip.z < 0 || clip.z > 1) { return 1.0; }
    /** @brief Compare four neighboring texels, then interpolate the comparison results. */
    float2 texel = uv * 1024 - .5;
    float2 blend = frac(texel);
    float2 origin = (floor(texel) + .5) / 1024;
    float depth = clip.z - .0008;
    float top_left = step(depth, shadow_depth.SampleLevel(shadow_sampler, origin, 0));
    float top_right = step(depth, shadow_depth.SampleLevel(shadow_sampler, origin + float2(1, 0) / 1024, 0));
    float bottom_left = step(depth, shadow_depth.SampleLevel(shadow_sampler, origin + float2(0, 1) / 1024, 0));
    float bottom_right = step(depth, shadow_depth.SampleLevel(shadow_sampler, origin + float2(1, 1) / 1024, 0));
    float visible = lerp(lerp(top_left, top_right, blend.x), lerp(bottom_left, bottom_right, blend.x), blend.y);
    float border = max(abs(clip.x), abs(clip.y));
    return lerp(visible, 1.0, smoothstep(.88, 1.0, border));
}
/** @brief Compress bright foliage tips gently before encoding the UNORM output. */
float3 meadow_haze(float3 display, float depth) {
    return lerp(display, float3(.70,.79,.87), smoothstep(16,85,depth)*.78);
}
float3 display_color(float3 linear_color) {
    float3 color = max(linear_color, 0);
    float peak = max(color.r, max(color.g, color.b));
    color /= 1 + .45 * max(0, peak - .38);
    return lerp(12.92 * color, 1.055 * pow(color, float3(1.0 / 2.4)) - .055, step(.0031308, color));
}
float3 hemisphere_light(float3 normal) {
    return lerp(lighting.ground.rgb, lighting.sky.rgb, saturate(0.5 + 0.5 * normal.z));
}
)";
	/** @brief Shares continuous meadow coverage, dry patches and worn path edges between soil and blades. */
	inline constexpr char s_meadow_shader[] = R"(
float meadow_noise(float2 p) {
    float2 cell=floor(p), f=frac(p); f=f*f*(3-2*f);
    float4 h=frac(sin(float4(dot(cell,float2(127.1,311.7)),dot(cell+float2(1,0),float2(127.1,311.7)),
        dot(cell+float2(0,1),float2(127.1,311.7)),dot(cell+1,float2(127.1,311.7))))*43758.5453);
    return lerp(lerp(h.x,h.y,f.x),lerp(h.z,h.w,f.x),f.y);
}
/** @brief X is live cover, Y is dryness, Z is signed distance outside the worn paths. */
float3 meadow(float2 p) {
    float dry=smoothstep(.28,.8,meadow_noise(p*.085+13));
    float edge=min(abs(p.x)-1.35,abs(p.y+4)-1.15);
    edge+=(meadow_noise(p*1.7)-.5)*.45+(meadow_noise(p*.31)-.5)*.55;
    float cover=smoothstep(-.08,.65,edge)*smoothstep(.12,.55,meadow_noise(p*.62)+.15*meadow_noise(p*2.3));
    return float3(cover,dry,edge);
}
)";

} // namespace walking_simulator
