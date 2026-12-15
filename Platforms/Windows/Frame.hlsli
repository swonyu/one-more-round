// Units are metres, with the floor on XY and a right-handed Z-up world.
// Camera depth is reversed and infinite, so z = near / hardware_depth.
cbuffer Frame : register(b0)
{
    float4 Eye;             // w = near plane
    float4 Ahead;           // w = tan(vertical FOV / 2)
    float4 Across;          // w = tan(horizontal FOV / 2)
    float4 Rise;            // w = venue (0..3) plus 4 for the exterior
    float4 Key;             // w = maximum height of shadow casters
    float4 KeyLight;        // w = number of live practical lights
    float4 Ambient;         // w = quality
    float4 Bounce;          // w = ring lighting
    float4 Fog;             // w = atmospheric density
    float4 ShadowNear;      // xy = ground centre, z = half-span, w = texel
    float4 ShadowFar;
    float4 Pixel;           // width, height, reciprocal width, reciprocal height
    float4 Lens;            // focus distance, aperture effect, exposure, contrast
    float4 Treads[4];       // two points on each sole in world metres, w = active
    float4 Sources[64];     // position and inverse radius squared, linear RGB and power
};

float3 worldRay(float2 uv)
{
    float2 p = uv * float2(2,-2) + float2(-1,1);
    return Ahead.xyz + Across.xyz * (p.x * Across.w) + Rise.xyz * (p.y * Ahead.w);
}
