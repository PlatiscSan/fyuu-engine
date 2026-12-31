struct SceneParameters {
    RaytracingAccelerationStructure scene;
    [format("rgba8")]
    RWTexture2D<float4> outputImage;
};
ParameterBlock<SceneParameters> Scene;

struct RayPayload {
    float distance;
    float3 normal;
    uint material;
};

static const uint groundMaterial = 0;
static const uint blueMaterial = 1;
static const float surfaceOffset = 0.002;

RayPayload traceScene(float3 origin, float3 direction, uint flags) {
    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = direction;
    ray.TMin = 0.0;
    ray.TMax = 100.0;

    const uint instanceMask = 0xff;
    const uint hitGroup = 0;
    const uint hitGroupStride = 1;
    const uint missIndex = 0;
    RayPayload payload = {0.0, float3(0.0), 0};
    TraceRay(Scene.scene, flags, instanceMask, hitGroup, hitGroupStride, missIndex, ray, payload);
    return payload;
}

float3 sky(float3 direction) {
    const float3 horizon = float3(0.19, 0.23, 0.30);
    const float3 zenith = float3(0.055, 0.09, 0.17);
    return lerp(horizon, zenith, saturate(direction.y));
}

float3 albedo(uint material, float3 position) {
    if (material == groundMaterial) {
        int2 tile = int2(floor(position.xz));
        bool lightTile = ((tile.x + tile.y) & 1) == 0;
        return lightTile ? float3(0.23, 0.26, 0.31) : float3(0.13, 0.16, 0.21);
    }
    if (material == blueMaterial) {
        return float3(0.025, 0.25, 0.75);
    }
    return float3(0.79, 0.17, 0.06);
}

float3 shadeSurface(RayPayload hit, float3 position) {
    const float3 lightDirection = normalize(float3(-0.8, 1.4, 0.45));
    float diffuse = saturate(dot(hit.normal, lightDirection));
    if (diffuse > 0.0) {
        RayPayload shadow = traceScene(
            position + hit.normal * surfaceOffset,
            lightDirection,
            RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_SKIP_CLOSEST_HIT_SHADER
        );
        if (shadow.distance >= 0.0) {
            diffuse = 0.0;
        }
    }
    const float ambient = 0.27;
    return albedo(hit.material, position) * (ambient + (1.0 - ambient) * diffuse);
}

[shader("raygeneration")]
void rayGeneration() {
    uint2 pixel = DispatchRaysIndex().xy;
    float2 size = float2(DispatchRaysDimensions().xy);
    float2 uv = (float2(pixel) + 0.5) / size;
    float2 screen = float2(2.0 * uv.x - 1.0, 1.0 - 2.0 * uv.y);

    const float3 eye = float3(3.6, 2.8, 5.6);
    const float3 target = float3(0.0, 0.65, 0.0);
    const float3 forward = normalize(target - eye);
    const float3 right = normalize(cross(forward, float3(0.0, 1.0, 0.0)));
    const float3 up = cross(right, forward);
    const float halfViewportHeight = 0.38;
    float3 direction = normalize(forward + halfViewportHeight *
        (screen.x * (size.x / size.y) * right + screen.y * up));

    RayPayload hit = traceScene(eye, direction, RAY_FLAG_NONE);
    float3 color = sky(direction);
    if (hit.distance >= 0.0) {
        float3 position = eye + hit.distance * direction;
        color = shadeSurface(hit, position);
        if (hit.material == groundMaterial) {
            float3 reflectionOrigin = position + hit.normal * surfaceOffset;
            float3 reflectionDirection = reflect(direction, hit.normal);
            RayPayload reflection = traceScene(reflectionOrigin, reflectionDirection, RAY_FLAG_NONE);
            float3 reflectedColor = sky(reflectionDirection);
            if (reflection.distance >= 0.0) {
                float3 reflectedPosition = reflectionOrigin + reflection.distance * reflectionDirection;
                reflectedColor = shadeSurface(reflection, reflectedPosition);
            }
            const float floorReflectance = 0.38;
            color = lerp(color, reflectedColor, floorReflectance);
        }
    }
    Scene.outputImage[pixel] = float4(pow(saturate(color), 1.0 / 2.2), 1.0);
}

[shader("miss")]
void miss(inout RayPayload payload) {
    payload.distance = -1.0;
}

[shader("closesthit")]
void closestHit(inout RayPayload payload, BuiltInTriangleIntersectionAttributes hit) {
    payload.distance = RayTCurrent();
    payload.material = InstanceID();
    float3 position = ObjectRayOrigin() + payload.distance * ObjectRayDirection();
    float3 distanceFromCenter = abs(position);
    float3 normal;
    if (distanceFromCenter.x >= max(distanceFromCenter.y, distanceFromCenter.z)) {
        normal = float3(sign(position.x), 0.0, 0.0);
    } else if (distanceFromCenter.y >= distanceFromCenter.z) {
        normal = float3(0.0, sign(position.y), 0.0);
    } else {
        normal = float3(0.0, 0.0, sign(position.z));
    }
    payload.normal = normalize(mul(normal, (float3x3)WorldToObject3x4()));
}
