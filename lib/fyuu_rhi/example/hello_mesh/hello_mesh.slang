struct MeshVertex {
    float4 position : SV_Position;
    float3 normal : NORMAL;
    float2 patchUV : TEXCOORD0;
    nointerpolation float3 tint : COLOR0;
};

static const uint quadsPerSide = 4;
static const uint verticesPerSide = quadsPerSide + 1;
static const uint vertexCount = verticesPerSide * verticesPerSide;
static const uint triangleCount = 2 * quadsPerSide * quadsPerSide;
static const float fullTurn = 6.28318530718;
static const float ringRadius = 1.18;
static const float tubeRadius = 0.43;
static const float3 viewDirection = normalize(float3(0.65, 0.85, 1.25));

float4 projectTorus(float3 position) {
    const float3 right = normalize(cross(float3(0.0, 1.0, 0.0), viewDirection));
    const float3 up = cross(viewDirection, right);
    const float viewHalfHeight = 1.5;
    const float viewHalfWidth = viewHalfHeight * TORUS_VIEW_ASPECT;
    const float depthRange = 2.0 * (ringRadius + tubeRadius);
    return float4(
        dot(position, right) / viewHalfWidth,
        dot(position, up) / viewHalfHeight,
        0.5 - dot(position, viewDirection) / depthRange,
        1.0
    );
}

[shader("mesh")]
[numthreads(triangleCount, 1, 1)]
[outputtopology("triangle")]
void meshMain(
    uint3 meshlet : SV_GroupID,
    uint lane : SV_GroupIndex,
    out vertices MeshVertex vertices[vertexCount],
    out indices uint3 triangles[triangleCount]
) {
    SetMeshOutputCounts(vertexCount, triangleCount);

    if (lane < vertexCount) {
        const uint2 meshletCount = uint2(TORUS_RING_MESHLETS, TORUS_TUBE_MESHLETS);
        const uint2 segmentCount = meshletCount * quadsPerSide;
        uint2 localVertex = uint2(lane % verticesPerSide, lane / verticesPerSide);
        uint2 surfaceVertex = (meshlet.xy * quadsPerSide + localVertex) % segmentCount;
        float2 angles = fullTurn * float2(surfaceVertex) / float2(segmentCount);

        float3 radial = float3(cos(angles.x), 0.0, sin(angles.x));
        float3 normal = cos(angles.y) * radial + float3(0.0, sin(angles.y), 0.0);
        float variation = 0.5 + 0.5 * cos(fullTurn * float(meshlet.x) / float(meshletCount.x));
        float3 tint = lerp(float3(0.04, 0.25, 0.73), float3(0.07, 0.68, 0.55), variation);
        float checker = ((meshlet.x + meshlet.y) & 1) == 0 ? 1.0 : 0.72;

        vertices[lane].position = projectTorus(ringRadius * radial + tubeRadius * normal);
        vertices[lane].normal = normal;
        vertices[lane].patchUV = float2(localVertex) / float(quadsPerSide);
        vertices[lane].tint = tint * checker;
    }

    uint quad = lane / 2;
    uint topLeft = (quad / quadsPerSide) * verticesPerSide + quad % quadsPerSide;
    uint bottomLeft = topLeft + verticesPerSide;
    triangles[lane] = (lane & 1) == 0
        ? uint3(topLeft, topLeft + 1, bottomLeft)
        : uint3(topLeft + 1, bottomLeft + 1, bottomLeft);
}

[shader("fragment")]
float4 fragmentMain(MeshVertex input) : SV_Target {
    const float3 light = normalize(float3(-0.6, 1.0, 0.7));
    float3 normal = normalize(input.normal);
    float diffuse = saturate(dot(normal, light));
    float specular = pow(saturate(dot(normal, normalize(light + viewDirection))), 24.0);
    float3 color = sqrt(saturate(input.tint * (0.28 + 0.72 * diffuse) + 0.24 * specular));

    float2 distanceToEdge = min(input.patchUV, 1.0 - input.patchUV);
    float2 distanceInPixels = distanceToEdge / max(fwidth(input.patchUV), 1e-5);
    float edge = 1.0 - smoothstep(0.25, 1.5, min(distanceInPixels.x, distanceInPixels.y));
    return float4(lerp(color, float3(0.035, 0.09, 0.14), edge * 0.85), 1.0);
}
