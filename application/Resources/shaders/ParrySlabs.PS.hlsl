#include "ParrySlabs.hlsli"
Texture2D<float4> gFrame : register(t0);
SamplerState gSampler : register(s0);

static const float3 kMagma = float3(2.7f, 0.72f, 0.035f);
static const float3 kMagmaCore = float3(5.0f, 2.2f, 0.3f);
static const float3 kStone = float3(0.085f, 0.075f, 0.115f); // 床の絵を取れない所の色
static const float3 kStoneSide = float3(0.014f, 0.012f, 0.018f);
static const float3 kPit = float3(0.008f, 0.006f, 0.010f);
static const float3 kSplinter = float3(5.0f, 2.5f, 0.35f);
static const float3 kLight = float3(0.35f, 0.86f, -0.37f);
// 爆発の光の高さ（m）と、消えていく速さ
static const float kBurstHeight = 1.3f;
static const float kBurstFade = 3.2f;
// 体を避ける余裕（m）
static const float kBodyMargin = 0.35f;
static const float kEighth = 0.70710678f;

float Hash21(float2 p)
{
    return frac(sin(dot(p, float2(127.1f, 311.7f))) * 43758.5453f);
}

float Noise(float2 p)
{
    const float2 i = floor(p);
    const float2 f = frac(p);
    const float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(Hash21(i), Hash21(i + float2(1, 0)), u.x), lerp(Hash21(i + float2(0, 1)), Hash21(i + float2(1, 1)), u.x), u.y);
}

/** 床のその場所が、今の画面に写っていれば色を取る。体に隠れていたら false */
bool SampleFloor(float3 p, out float3 color)
{
    color = kStone;
    const float4 clip = mul(float4(p, 1.0f), gViewProjection);
    if (clip.w < 0.1f)
    {
        return false;
    }
    const float2 uv = float2(clip.x, -clip.y) / clip.w * 0.5f + 0.5f;
    if (any(uv < 0.002f) || any(uv > 0.998f))
    {
        return false;
    }
    const float3 toFloor = p - gCamera;
    const float range = length(toFloor);
    const float3 ray = toFloor / range;
    const int count = (int)gBodyCount;
    for (int i = 0; i < count; ++i)
    {
        // 体は縦に長いので、縦の差は小さく見る
        const float3 toBody = gBodies[i].xyz - gCamera;
        const float along = clamp(dot(toBody, ray), 0.0f, range);
        const float3 away = (toBody - ray * along) * float3(1.0f, 0.6f, 1.0f);
        if (dot(away, away) < (gBodies[i].w + kBodyMargin) * (gBodies[i].w + kBodyMargin))
        {
            return false;
        }
    }
    color = gFrame.SampleLevel(gSampler, uv, 0).rgb;
    return true;
}

float3 FloorColor(float3 rest)
{
    float3 color;
    if (SampleFloor(rest, color))
    {
        return color;
    }
    // 遺跡の床は、広場の中心から見て 45 度ごとに同じ模様
    if (SampleFloor(float3((rest.x - rest.z) * kEighth, rest.y, (rest.x + rest.z) * kEighth), color)
        || SampleFloor(float3((rest.x + rest.z) * kEighth, rest.y, (rest.z - rest.x) * kEighth), color))
    {
        return color;
    }
    return kStone;
}

#include "ParrySlabsTrial.hlsli" // PARRY_LOOK_TRIAL

float4 main(SlabPixel input) : SV_TARGET
{
    if (gLook > 0.5f)
    {
        return TrialSlab(input); // PARRY_LOOK_TRIAL
    }
    const float kind = input.surface.x;
    const float glow = input.surface.z;
    const float3 normal = normalize(input.normal);
    // 爆発の光。真ん中から石板の縁を照らして、すぐ弱まる
    const float3 toBurst = gCenter + float3(0.0f, kBurstHeight, 0.0f) - input.world;
    const float distance2 = dot(toBurst, toBurst);
    const float burst = exp(-gAge * kBurstFade) / (1.0f + distance2 * 0.09f);
    const float facing = saturate(dot(normal, toBurst / sqrt(max(distance2, 1.0e-4f))) * 0.8f + 0.2f);

    if (kind < 0.5f)
    {
        // 上の面。元の床の色のまま、傾きで明るさだけ変える
        const float lit = saturate(dot(normal, kLight)) / kLight.y;
        const float3 color = FloorColor(input.rest) * lerp(1.0f, lit, 0.7f) + kMagma * burst * facing * 0.22f * glow * gGlow;
        return float4(color, 1.0f);
    }
    if (kind < 1.5f)
    {
        // 側面。上は黒い石、下へ行くほど焼けた金
        const float rough = Noise(float2(input.rest.x + input.rest.z, input.surface.y) * float2(5.0f, 3.0f)) * 0.3f;
        const float heat = pow(saturate((input.surface.y - 0.3f) * 1.5f - rough), 1.7f);
        const float3 color = kStoneSide + kMagma * (heat * (0.45f + 1.0f * exp(-gAge * 1.4f)) + burst * facing * 0.05f) * glow * gGlow;
        return float4(color, 1.0f);
    }
    if (kind < 2.5f)
    {
        // 穴の底。流れる金のひび
        const float2 p = input.world.xz;
        const float away = length(p - gCenter.xz);
        const float2 warp = float2(Noise(p * 0.7f + 3.1f), Noise(p * 0.7f + 17.0f)) * 2.4f;
        const float ridge = 1.0f - abs(Noise(p * 0.85f + warp) * 2.0f - 1.0f);
        const float vein = pow(ridge, 26.0f) + 0.35f * pow(ridge, 9.0f);
        const float edge = away / gRadius;
        const float rim = exp(-abs(edge - 1.02f) * 26.0f);
        const float fade = exp(-gAge * 1.3f);
        const float3 color = kPit + (lerp(kMagma, kMagmaCore, saturate(vein)) * vein * (0.35f + fade) + kMagma * (rim * 0.9f * fade + burst * 0.25f)) * glow;
        // 自機の足元と外の端は、元の床へなじませる
        const float alpha = smoothstep(0.115f, 0.17f, edge) * (1.0f - smoothstep(1.0f, 1.115f, edge));
        return float4(color, alpha * input.surface.w);
    }
    if (kind < 3.5f)
    {
        return float4(kStoneSide * 1.6f + kMagma * burst * facing * 0.5f, 1.0f);
    }
    return float4(kSplinter * (0.25f + 0.75f * exp(-gAge * 2.6f)), 1.0f);
}
