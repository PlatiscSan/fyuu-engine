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
#endif
[[vk::binding(0,0)]] Texture2D<float4> heights : register(t0,space0);
[[vk::binding(1,0)]] SamplerState height_sampler : register(s1,space0);
struct Vertex { float4 position : SV_Position; float3 normal : TEXCOORD0; float3 color : COLOR0; float3 world : TEXCOORD1; float depth : TEXCOORD2; };
struct blade_patch { uint blades; float depth; };
float height_texel(float2 texel) {
    float2 uv=(texel+.5)/float2(CHUNK_SAMPLES,CHUNK_SAMPLES+1);
    uint4 bytes=uint4(round(heights.SampleLevel(height_sampler,uv,0)*255));
    return asfloat(bytes.x|(bytes.y<<8)|(bytes.z<<16)|(bytes.w<<24));
}
float2 patch_offset() {
    float2 translation=float2(transforms.model_rows[0].w,transforms.model_rows[1].w);
    return translation-floor(translation/CHUNK_EDGE+.5)*CHUNK_EDGE;
}
float terrain_height(float2 local) {
    return height_texel(local+patch_offset()+CHUNK_EDGE*.5);
}
float2 patch_appearance() {
    return patch_offset()+float2(height_texel(float2(0,CHUNK_SAMPLES)),height_texel(float2(1,CHUNK_SAMPLES)));
}
uint hash(uint value) { value^=value>>16; value*=0x7feb352d; value^=value>>15; value*=0x846ca68b; return value^(value>>16); }
float random(uint value) { return (hash(value)>>8)*(1.0/16777216.0); }
blade_patch patch_info(float3 p0,float3 p1,float3 p2) {
    float4 clip=mul(transforms.model_view_projection,float4((p0+p1+p2)/3,1));
    blade_patch result;
    result.depth=clip.w;
    result.blades=uint(lerp(24.0,5.0,smoothstep(7.0,21.0,result.depth)));
    if (result.depth<-.8 || result.depth>24 || any(abs(clip.xy)>max(result.depth,0.0)+2)) { result.blades=0; }
    return result;
}
/** @brief Identical quadratic Bezier evaluation is used by both entry points. */
Vertex blade_vertex(float3 p0,float3 p1,float3 p2,uint parity,uint blade,float t,float side,blade_patch blade_patch) {
    float2 appearance=patch_appearance();
    uint cell_seed=hash(asuint(p0.x+appearance.x)^hash(asuint(p0.y+appearance.y))^hash(parity));
    uint seed=hash(cell_seed+blade*179);
    /** @brief Six neighbouring blades share a tuft anchor while remaining inside their seed triangle. */
    uint tuft=hash(cell_seed+(blade/6)*977);
    float u=sqrt(random(seed)), v=random(seed+1);
    float au=sqrt(random(tuft+71)), av=random(tuft+72);
    float3 anchor=p0*(1-au)+p1*(au*(1-av))+p2*(au*av);
    float3 scattered=p0*(1-u)+p1*(u*(1-v))+p2*(u*v);
    float3 root=lerp(anchor,scattered,.42);
    float2 world=root.xy+appearance;
    float3 habitat=meadow(world);
    float survival=smoothstep(random(tuft+73)*.30,random(tuft+73)*.30+.20,habitat.x);
    float fade=survival*(1-smoothstep(19.0,24.0,blade_patch.depth));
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
        patch_vertices[0].z=terrain_height(patch_vertices[0].xy);
        patch_vertices[1].z=terrain_height(patch_vertices[1].xy);
        patch_vertices[2].z=terrain_height(patch_vertices[2].xy);
        blade_patch info=patch_info(patch_vertices[0],patch_vertices[1],patch_vertices[2]);
        patch_blades=info.blades;patch_depth=info.depth;
    }
    GroupMemoryBarrierWithGroupSync();
    blade_patch blade_patch;blade_patch.blades=patch_blades;blade_patch.depth=patch_depth;
    SetMeshOutputCounts(blade_patch.blades*5,blade_patch.blades*3);
    for (uint vertex=thread;vertex<blade_patch.blades*5;vertex+=GRASS_MESH_THREADS) {
        vertices[vertex]=blade_vertex(patch_vertices[0],patch_vertices[1],patch_vertices[2],group.x%2,vertex/5,((vertex%5)/2)*.5,((vertex%5)%2)*2.0-1,blade_patch);
    }
    for (uint primitive=thread;primitive<blade_patch.blades*3;primitive+=GRASS_MESH_THREADS) {
        uint offset=(primitive/3)*5;
        uint face=primitive%3;
        triangles[primitive]=offset+(face==0?uint3(0,1,2):face==1?uint3(1,3,2):uint3(2,3,4));
    }
}
#else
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
    blade_patch blade_patch=patch_info(p0,p1,p2);
    uint blade=(id%(24*9))/9;
    if (blade>=blade_patch.blades) { Vertex hidden=(Vertex)0; hidden.position=float4(2,2,2,1); return hidden; }
    static const uint corners[9]={0,1,2,1,3,2,2,3,4};
    uint corner=corners[id%9];
    return blade_vertex(p0,p1,p2,parity,blade,(corner/2)*.5,(corner%2)*2.0-1,blade_patch);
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
