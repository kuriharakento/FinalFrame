#include "ParrySlabs.hlsli"

struct SlabVertex
{
    float3 position : POSITION;
    float3 rest : TEXCOORD0;
    float3 normal : NORMAL;
    float4 surface : TEXCOORD1;
};

SlabPixel main(SlabVertex input)
{
    SlabPixel output;
    output.position = mul(float4(input.position, 1.0f), gViewProjection);
    output.world = input.position;
    output.rest = input.rest;
    output.normal = input.normal;
    output.surface = input.surface;
    return output;
}
