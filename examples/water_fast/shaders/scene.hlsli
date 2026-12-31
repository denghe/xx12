#include "grit.hlsli"

cbuffer Scene : register(b0) {
    row_major float4x4 viewProjection, view, projection, lightProjection;
    float3 camera; float TIME;
    float2 viewport; float wave_time, night;
    float2 buoy, wake;
    float2 splash_origin; float splash_age, heave;
    float level, bed_extent; bool storm, tableau;
    bool diving; float3 sunDirection;
    float3 sunColor; float sunEnergy;
    float3 rimColor; float rimEnergy;
    float3 ambientColor; float shadowDistance;
    row_major float4x4 model, normalMatrix;
};

Texture2D<float4> flow_map : register(t0);
Texture2D<float4> sites : register(t1);
Texture2D<float2> shore_bed : register(t2);
Texture2D<float4> below : register(t3);
Texture2D<float> shadows : register(t4);
SamplerState linearClamp : register(s0);
SamplerState nearestClamp : register(s1);

