#include "EnemyShield.hlsli"

static const float3 kTint = float3(0.16f, 0.75f, 1.0f);
static const float kFill = 0.07f;      // 面の薄い色
static const float kScan = 0.05f;      // 走査線の濃さ
static const float kScanPitch = 11.0f; // 1m あたりの本数
static const float kEdge = 1.5f;       // 縁の明るさ
static const float kBack = 0.35f;      // 奥の面の濃さ

float4 main(ShieldPixel input) : SV_TARGET
{
    const float3 view = normalize(gCamera - input.world);
    // 奥の面は弱くして、手前の体の形を読ませる
    const float side = dot(normalize(input.normal), view) > 0.0f ? 1.0f : kBack;
    const float rim = input.look.x;
    const float edge = smoothstep(0.90f, 0.97f, rim);
    const float halo = pow(saturate(rim), 6.0f) * 0.22f;
    const float scan = step(0.6f, frac(input.world.y * kScanPitch)) * kScan;
    float3 color = kTint * (kFill + scan + halo + edge * kEdge) * side;
    // 弾いた面は、真ん中まで白く光る
    color += lerp(kTint, float3(1.0f, 1.0f, 1.0f), 0.6f) * input.look.y * (0.45f + edge * 2.0f);
    return float4(color * input.look.z, 1.0f);
}
