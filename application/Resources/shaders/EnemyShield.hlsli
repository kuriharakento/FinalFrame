// 盾持ちの敵の電子の盾。C++ 側の ShieldConstants と一致させること
cbuffer ShieldConstants : register(b0)
{
    row_major float4x4 gViewProjection;
    float3 gCamera;
    float gPad;
};

struct ShieldPixel
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : NORMAL;
    float3 look : TEXCOORD1; // x: 縁で 1、y: 弾いた光、z: 全体の濃さ
    float2 spot : TEXCOORD2; // 弾いた点からのずれ（m）
};
