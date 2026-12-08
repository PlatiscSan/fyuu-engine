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
