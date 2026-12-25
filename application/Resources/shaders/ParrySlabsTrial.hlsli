// PARRY_LOOK_TRIAL パリィの試作の、破片の色。ParrySlabs.PS.hlsl から使う
#include "ParryTrialShapes.hlsli"

float4 TrialSlab(SlabPixel input)
{
    const float kind = input.surface.x;
    const float3 normal = normalize(input.normal);
    if (kind > 5.5f && kind < 6.5f)
    {
        // 弾き返した攻撃のデータ片。金の枠と、中の暗い面に走る線
        const float3 tint = input.surface.y > 0.5f ? kTrialCyan : kTrialGold;
        const float2 uv = abs(input.rest.xy);
        const float frame = step(0.74f, max(uv.x, uv.y));
        const float bar = step(abs(uv.y - 0.30f), 0.10f) * step(uv.x, 0.5f);
        const float face = input.rest.z > 0.5f ? max(frame, bar * 0.8f) : 1.0f;
        const float3 hot = lerp(tint, kTrialWhite, exp(-gAge * 7.0f) * (input.surface.y > 0.5f ? 0.2f : 0.8f));
        return float4(hot * (0.16f + 0.95f * face), 1.0f);
    }
    if (kind > 6.5f)
    {
        // 結晶。面ごとに明るさを変えて、稜線を白く抜く
        const float3 tint = input.surface.y > 0.5f ? kTrialCyan : kTrialGold;
        const float3 view = normalize(gCamera - input.world);
        const float shine = pow(saturate(dot(reflect(-normalize(kLight), normal), view)), 10.0f);
        const float edgeAway = min(input.rest.x - 0.5f * input.rest.y, 1.0f - 0.5f * input.rest.y - input.rest.x);
        const float ridge = 1.0f - smoothstep(0.02f, 0.07f, min(edgeAway, input.rest.y));
        const float body = 0.10f + 0.42f * saturate(dot(normal, normalize(kLight + float3(0.4f, 0.0f, 0.2f)))) + 0.35f * pow(1.0f - saturate(dot(normal, view)), 2.0f);
        const float3 color = tint * (body + 0.5f * exp(-gAge * 5.0f)) + kTrialWhite * (shine * 0.7f + ridge * 0.30f);
        return float4(color, 1.0f);
    }
    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}
