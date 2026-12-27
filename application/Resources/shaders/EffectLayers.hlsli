// 重ねる演出。C++ 側の Constants と一致させること
cbuffer Constants : register(b0)
{
    row_major float4x4 gViewProjection;
    float gDepthA; // 奥行きをメートルに直す係数
    float gDepthB;
    float2 gInvSize;
};

struct LayerPixel
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 color : COLOR0;
    nointerpolation float4 data : TEXCOORD1; // 種類・進み・ばらつきの種・種類ごとの値
    float range : TEXCOORD2;                 // カメラからの奥行き（m）
    nointerpolation float fade : TEXCOORD3;  // 重なりで薄くする濃さ
};
