#include "ParryCrystals.hlsli"
#include "ParryColors.hlsli"

static const float3 kLight = float3(0.35f, 0.86f, -0.37f);
static const float3 kSideLight = float3(0.4f, 0.0f, 0.2f);

float4 main(CrystalPixel input) : SV_TARGET
{
    // 面ごとに明るさを変えて、稜線を白く抜く
    const float3 normal = normalize(input.normal);
    const float3 tint = input.cyan > 0.5f ? kParryCyan : kParryGold;
    const float3 view = normalize(gCamera - input.world);
    const float shine = pow(saturate(dot(reflect(-normalize(kLight), normal), view)), 10.0f);
    const float aside = min(input.face.x - 0.5f * input.face.y, 1.0f - 0.5f * input.face.y - input.face.x);
    const float ridge = 1.0f - smoothstep(0.02f, 0.07f, min(aside, input.face.y));
    const float body = 0.10f + 0.42f * saturate(dot(normal, normalize(kLight + kSideLight))) + 0.35f * pow(1.0f - saturate(dot(normal, view)), 2.0f);
    // 文字の後ろの結晶は沈める
    const float quiet = 1.0f - 0.75f * ParryTextZone(input.position.xy * gInvSize);
    return float4(quiet * (tint * (body + 0.5f * exp(-gAge * 5.0f)) + kParryWhite * (shine * 0.7f + ridge * 0.30f)), 1.0f);
}
