// 完璧なパリィでめくれる床。C++ 側の SlabConstants と一致させること
cbuffer SlabConstants : register(b0)
{
    row_major float4x4 gViewProjection;
    float3 gCamera;
    float gBodyCount;
    float3 gCenter; // 自機の足元
    float gAge;     // めくれ始めてからの秒
    float gRadius;  // 石板が出る範囲（m）
    float gGlow;
    float gLook;    // PARRY_LOOK_TRIAL 0: 今の演出 1: 案A 2: 案B
    float gTurn;    // PARRY_LOOK_TRIAL 弾いた向き（ラジアン）
    float4 gBodies[17]; // 床を隠している体。xyz: 中心 w: 半径
};

struct SlabPixel
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 rest : TEXCOORD1;
    float3 normal : NORMAL;
    float4 surface : TEXCOORD2; // x: 種類 y: 上の面からの深さ z: 光の強さ w: 濃さ
};
