struct OutputParameters {
    [format("rgba8")]
    WTexture2D<float4> outputImage;
};
ParameterBlock<OutputParameters> Output;

float3 escapeColor(float iteration) {
    const float3 deepBlue = float3(0.025, 0.045, 0.105);
    const float3 blue = float3(0.10, 0.47, 0.83);
    const float3 gold = float3(0.98, 0.69, 0.25);
    float band = 0.5 - 0.5 * cos(0.21 * iteration);
    float brightness = 1.0 - exp(-0.085 * iteration);
    return lerp(deepBlue, lerp(blue, gold, band), brightness);
}

[shader("compute")]
[numthreads(COMPUTE_TILE_SIZE, COMPUTE_TILE_SIZE, 1)]
void computeMain(uint3 dispatchThread : SV_DispatchThreadID) {
    uint width, height;
    Output.outputImage.GetDimensions(width, height);
    uint2 pixel = dispatchThread.xy;
    if (any(pixel >= uint2(width, height))) {
        return;
    }

    const float2 viewCenter = float2(-0.68, 0.0);
    const float viewHeight = 2.45;
    float2 offset = float2(pixel) + 0.5 - 0.5 * float2(width, height);
    float2 c = viewCenter + offset * float2(1.0, -1.0) * (viewHeight / float(height));
    float2 z = float2(0.0);
    const uint iterationLimit = 192;
    const float escapeRadiusSquared = 16.0;
    for (uint iteration = 0; iteration < iterationLimit; ++iteration) {
        z = float2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
        float radiusSquared = dot(z, z);
        if (radiusSquared > escapeRadiusSquared) {
            float smoothIteration = float(iteration) + 2.0 - log2(0.5 * log2(radiusSquared));
            Output.outputImage.Store(pixel, float4(escapeColor(smoothIteration), 1.0));
            return;
        }
    }
    const float3 inside = float3(0.017, 0.024, 0.045);
    Output.outputImage.Store(pixel, float4(inside, 1.0));
}
