#include "EffectLayers.hlsli"

struct LayerVertex
{
    float3 position : POSITION;
    float2 uv : TEXCOORD0;
    float3 color : COLOR0;
    float4 data : TEXCOORD1;
    float fade : TEXCOORD2;
};

LayerPixel main(LayerVertex input)
{
    LayerPixel output;
    output.position = mul(float4(input.position, 1.0f), gViewProjection);
    output.uv = input.uv;
    output.color = input.color;
    output.data = input.data;
    output.fade = input.fade;
    output.range = output.position.w;
    return output;
}
