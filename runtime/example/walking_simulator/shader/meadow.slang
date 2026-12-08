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
