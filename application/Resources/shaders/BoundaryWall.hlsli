// BoundaryWall::Constants と同じ並び
cbuffer WallConstants : register(b0)
{
    float4x4 gViewProjection;
    float3 gPlayer;
    float gTime;
    float3 gCamera;
    float gHalfSize;
    float gStrength;
    float gShowDistance;
    float gFullDistance;
    float gReach;
    float gHeight;
    float3 gPadding;
};

struct VSOutput
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float2 wall : TEXCOORD1; // 縁に沿った位置（m）と、根元からの高さ（0..1）
    float2 fade : TEXCOORD2; // 近づき具合と、立ち上がりの中心
    float layer : TEXCOORD3; // 0 = 立つ壁、1 = 根元の地面の光
};
