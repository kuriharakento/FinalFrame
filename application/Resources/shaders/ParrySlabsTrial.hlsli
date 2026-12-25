// PARRY_LOOK_TRIAL パリィの試作の、床と破片の色。ParrySlabs.PS.hlsl から使う
#include "ParryTrialShapes.hlsli"

static const float3 kTrialGlow = float3(1.55f, 1.12f, 0.46f);

float4 TrialSlab(SlabPixel input)
{
    const float kind = input.surface.x;
    const float glow = input.surface.z;
    const float3 normal = normalize(input.normal);
    const float3 toBurst = gCenter + float3(0.0f, kBurstHeight, 0.0f) - input.world;
    const float distance2 = dot(toBurst, toBurst);
    const float burst = exp(-gAge * 4.5f) / (1.0f + distance2 * 0.05f);
    const float facing = saturate(dot(normal, toBurst / sqrt(max(distance2, 1.0e-4f))) * 0.8f + 0.2f);
    const float lit = saturate(dot(normal, kLight)) / kLight.y;
    const float cyber = step(gLook, 1.5f);
    const float range = length(gCamera - input.world);
    const float pixel = range * 0.0009f;
    float turnSin, turnCos;
    sincos(gTurn, turnSin, turnCos);
    const float2 from = input.world.xz - gCenter.xz;
    // 弾いた向きを奥にした座標。板の並びと、回路の升がそろう
    const float2 local = float2(from.x * turnCos - from.y * turnSin, from.x * turnSin + from.y * turnCos);
    const float pulse = exp(-abs(length(from) - gAge * 22.0f) * 0.55f);

    if (kind < 0.5f)
    {
        // 上の面。元の床の色のまま。光は石の下から漏れるだけなので、面は焼かない
        const float3 color = FloorColor(input.rest) * lerp(1.0f, lit, 0.75f) + kTrialGlow * burst * facing * 0.30f * glow;
        return float4(color, 1.0f);
    }
    if (kind < 2.5f && kind > 1.5f)
    {
        // 穴の底。案A は回路、案B は魔法陣が覗く
        const float edge = length(from) / gRadius;
        const float circle = TrialMagicCircle(from / (cyber > 0.5f ? 5.4f : 8.4f), cyber > 0.5f ? 0.0f : -gAge * 0.55f) * (cyber > 0.5f ? 5.4f : 8.4f);
        const float circuit = TrialCircuit(local / 0.675f) * 0.675f;
        const float strength = 0.55f + 1.1f * exp(-gAge * 2.4f);
        float3 color = kPit;
        if (cyber > 0.5f)
        {
            color += kTrialGold * (TrialLine(circuit, 0.026f, pixel) * (0.75f + 1.6f * pulse) + exp(-circuit / 0.09f) * 0.10f) * strength;
            color += lerp(kTrialWhite, kTrialGold, 0.4f) * TrialLine(circle, 0.035f, pixel) * 0.55f * strength;
            color += kTrialCyan * TrialLine(circuit, 0.026f, pixel) * step(0.86f, TrialHash(floor(local / 2.7f) + 5.0f)) * 0.5f;
        }
        else
        {
            color += lerp(kTrialWhite, kTrialGold, 0.45f) * (TrialLine(circle, 0.055f, pixel) + exp(-circle / 0.22f) * 0.16f) * strength;
        }
        const float alpha = cyber > 0.5f ? 1.0f : smoothstep(0.115f, 0.17f, edge) * (1.0f - smoothstep(1.0f, 1.05f, edge));
        return float4(color * glow, alpha * input.surface.w);
    }
    if (kind < 1.5f)
    {
        // 案B の側面。冷たい石に、上の縁の細い金の線と、下からの淡い光
        const float under = pow(saturate(input.surface.y), 3.0f);
        const float rim = 1.0f - smoothstep(0.035f, 0.055f, input.surface.y);
        const float3 color = kStoneSide * (1.6f + 1.6f * facing) + (kTrialGold * rim * 1.1f + kTrialGlow * (under * 0.30f + burst * facing * 0.10f)) * glow;
        return float4(color, 1.0f);
    }
    if (kind > 4.5f && kind < 5.5f)
    {
        // 案A の側面。縁の線から、回路が縦に下りて直角に折れる
        const float2 at = input.rest.xy;
        const float top = 1.0f - smoothstep(0.020f, 0.020f + pixel, at.y);
        const float circuit = TrialCircuit(float2(at.x, at.y) / 0.21f + input.rest.z * 7.0f) * 0.21f;
        const float strength = 0.5f + 0.9f * exp(-gAge * 2.4f);
        const float3 color = kStoneSide * (1.5f + 1.5f * facing)
            + (kTrialGold * top * 1.5f + kTrialGold * TrialLine(circuit, 0.011f, pixel) * (0.55f + 1.2f * pulse) * strength + kTrialGlow * burst * facing * 0.10f) * glow;
        return float4(color, 1.0f);
    }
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
    // 石のかけらと、細い金の片
    if (kind < 3.5f)
    {
        return float4(kStoneSide * 2.2f + kTrialGlow * burst * facing * 0.35f, 1.0f);
    }
    return float4(lerp(kTrialGold, kTrialWhite, exp(-gAge * 6.0f)) * (0.3f + 0.7f * exp(-gAge * 2.6f)), 1.0f);
}
