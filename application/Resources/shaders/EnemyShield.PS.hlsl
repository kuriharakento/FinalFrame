#include "EnemyShield.hlsli"

static const float3 kTint = float3(0.16f, 0.75f, 1.0f);
static const float kFill = 0.07f;      // 面の薄い色
static const float kScan = 0.05f;      // 走査線の濃さ
static const float kScanPitch = 11.0f; // 1m あたりの本数
static const float kEdge = 1.5f;       // 縁の明るさ
static const float kBack = 0.35f;      // 奥の面の濃さ
static const float kSpotTight = 9.0f;  // 弾いた点の光の絞り（大きいほど小さい）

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
    // 弾いた面は、当たった点が白く光る。ほかは縁がうっすら明るくなるだけ
    const float spot = exp(-dot(input.spot, input.spot) * kSpotTight);
    color += lerp(kTint, float3(1.0f, 1.0f, 1.0f), 0.6f) * input.look.y * (spot * 1.6f + edge * 0.7f + 0.04f);
    return float4(color * input.look.z, 1.0f);
}
