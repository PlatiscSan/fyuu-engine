struct VertexOutput {
    float4 position : SV_Position;
    float3 color : COLOR0;
};

[shader("vertex")]
VertexOutput vertexMain(uint vertex : SV_VertexID) {
    const float2 positions[3] = {
        float2(0.0, 0.65),
        float2(-0.65, -0.55),
        float2(0.65, -0.55)
    };
    const float3 colors[3] = {
        float3(1.0, 0.25, 0.2),
        float3(0.2, 0.9, 0.3),
        float3(0.2, 0.45, 1.0)
    };

    VertexOutput output;
    output.position = float4(positions[vertex], 0.0, 1.0);
    output.color = colors[vertex];
    return output;
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target {
    return float4(input.color, 1.0);
}
