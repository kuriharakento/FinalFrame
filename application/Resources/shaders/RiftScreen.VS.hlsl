#include "Rift.hlsli"

struct VSOutput
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0; // xy は画面の UV
    float3 extra : TEXCOORD1;
    float2 glint : TEXCOORD2;
};

// 画面全体を覆う三角形1枚
VSOutput main(uint vertexId : SV_VertexID)
{
    VSOutput output;
    const float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.position = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    output.world = float3(uv, 0.0);
    output.extra = 0.0;
    output.glint = 0.0;
    return output;
}
