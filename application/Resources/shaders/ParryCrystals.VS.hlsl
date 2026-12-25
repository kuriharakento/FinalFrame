#include "ParryCrystals.hlsli"

struct CrystalVertex
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 face : TEXCOORD0;
    float cyan : TEXCOORD1;
};

CrystalPixel main(CrystalVertex input)
{
    CrystalPixel output;
    output.position = mul(float4(input.position, 1.0f), gViewProjection);
    output.world = input.position;
    output.normal = input.normal;
    output.face = input.face;
    output.cyan = input.cyan;
    return output;
}
