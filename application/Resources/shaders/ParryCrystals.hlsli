// パリィで飛び散る結晶。C++ 側の CrystalConstants と一致させること
cbuffer CrystalConstants : register(b0)
{
    row_major float4x4 gViewProjection;
    float3 gCamera;
    float gAge; // 飛び始めてからの秒
    float2 gInvSize;
};

struct CrystalPixel
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : NORMAL;
    float2 face : TEXCOORD1; // 三角の面の中の位置。底辺が y = 0、先が (0.5, 1)
    float cyan : TEXCOORD2;  // 1 なら水色
};
