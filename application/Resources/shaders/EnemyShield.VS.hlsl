#include "EnemyShield.hlsli"

struct ShieldVertex
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 look : TEXCOORD0;
    float2 spot : TEXCOORD1;
};

ShieldPixel main(ShieldVertex input)
{
    ShieldPixel output;
    output.position = mul(float4(input.position, 1.0f), gViewProjection);
    output.world = input.position;
    output.normal = input.normal;
    output.look = input.look;
    output.spot = input.spot;
    return output;
}
