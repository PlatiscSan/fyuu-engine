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
