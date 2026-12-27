// 必殺技の暗転と斬り跡、ボスのとどめの斬り跡。色は水色と白だけ（回路とデータ片）
// トーンマップの前なので、1 を超えた色はブルームで光る
Texture2D<float4> gFrame : register(t0);
Texture2D<float> gDepth : register(t1);
SamplerState gSampler : register(s0);

// C++ 側の SlashConstants と一致させること
cbuffer SlashConstants : register(b0)
{
    row_major float4x4 gInvViewProjection;
    float3 gPlayer;       // 自機の足元
    float gDim;           // 周りを暗くする割合
    float3 gTarget;       // 相手の足元
    float gTargetRadius;  // 相手の横の半径（m）
    float2 gPlayerScreen; // 画面の高さを 1 とした座標
    float2 gTargetScreen; // 相手の体の中心
    float gGatherSec;     // 秒は、負ならまだ
    float gRushSec;
    float gRushLength;
    float gVerticalSec;
    float gFade;          // 斬り跡の濃さ
    float gSplit;         // 縦に斬れた体のずれ
    float gScreenRadius;  // 相手の画面上の半分の高さ
    float gKill;          // 1 なら、とどめの斬り跡
    float gKillSec;
    float gKillUntil;     // 砕けるまでの秒
    float2 gPadding;
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float4 color : COLOR0;
    float3 edge : TEXCOORD1;
};

static const float kAspect = 16.0f / 9.0f;
static const float3 kCore = float3(4.5f, 6.0f, 6.5f);
static const float3 kCyan = float3(0.12f, 2.2f, 3.0f);
static const float3 kDeep = float3(0.02f, 0.40f, 0.75f);
static const float3 kShade = float3(0.055f, 0.085f, 0.15f);
// 連続の斬りの本数と、1本が走り切る秒、残る傷の太さ
static const int kRushCount = 11;
static const float kTravelSec = 0.045f;
static const float kScarWidth = 0.0011f;

float Hash(float n)
{
    return frac(sin(n * 12.9898f + 4.1414f) * 43758.5453f);
}

float3 WorldAt(float2 uv, float depth)
{
    const float4 world = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), gInvViewProjection);
    return world.xyz / world.w;
}

float DepthAt(float2 uv)
{
    float2 size;
    gDepth.GetDimensions(size.x, size.y);
    return gDepth.Load(int3(clamp(uv * size, 0.0f, size - 1.0f), 0));
}

// 足元から立っている体の範囲。床は含めない
float BodyMask(float3 world, float3 foot, float radius)
{
    const float side = length(world.xz - foot.xz);
    return saturate((radius - side) / 0.25f + 1.0f) * smoothstep(0.04f, 0.12f, world.y);
}

float Square(float2 p, float2 center, float size)
{
    const float2 d = abs(p - center);
    const float edge = max(d.x, d.y);
    // 中は薄く、縁を明るく
    return step(edge, size) * (0.35f + 0.65f * step(size * 0.6f, edge));
}

float Segment(float2 p, float2 a, float2 b)
{
    const float2 ab = b - a;
    const float t = saturate(dot(p - a, ab) / max(dot(ab, ab), 1.0e-6f));
    return length(p - a - ab * t);
}

// 1本の斬り。head まで走り、太く光ってから細い傷が残る
float3 Blade(float2 p, float2 center, float2 direction, float halfLength, float age, float thick, float scar)
{
    const float2 local = p - center;
    const float along = dot(local, direction);
    const float away = direction.x * local.y - direction.y * local.x;
    const float head = lerp(-halfLength, halfLength, saturate(age / kTravelSec));
    if (along > head || along < -halfLength)
    {
        return 0.0f;
    }
    const float taper = saturate(1.0f - abs(along) / halfLength);
    const float width = (scar + thick * exp(-16.0f * age)) * sqrt(taper);
    const float core = smoothstep(width, width * 0.35f, abs(away));
    const float halo = exp(-abs(away) / max(width * 2.6f, 1.0e-4f)) * taper;
    // 走っている先端は、ぼかして切り口を見せない
    const float tip = saturate((head - along) / 0.08f + step(halfLength - 0.001f, head));
    return (core * lerp(kCyan, kCore, saturate(exp(-9.0f * age) + 0.15f)) + kDeep * halo * (0.35f + 1.2f * exp(-10.0f * age))) * tip;
}

// 斬り口から飛ぶ、四角いデータ片
float3 Shards(float2 p, float2 center, float2 direction, float halfLength, float age, float seed, int count)
{
    float3 sum = 0.0f;
    const float life = 0.4f;
    if (age >= life)
    {
        return sum;
    }
    const float2 normal = float2(-direction.y, direction.x);
    for (int j = 0; j < count; ++j)
    {
        const float n = seed * 31.0f + j;
        const float side = Hash(n + 0.3f) < 0.5f ? -1.0f : 1.0f;
        const float2 from = center + direction * ((Hash(n) * 2.0f - 1.0f) * halfLength * 0.6f);
        const float speed = 0.10f + 0.55f * Hash(n + 0.7f);
        const float2 at = from + (normal * side * speed + direction * 0.12f) * (age - age * age);
        const float size = (0.004f + 0.011f * Hash(n + 1.9f)) * (1.0f - age / life);
        sum += kCyan * Square(p, at, size);
    }
    return sum;
}

float4 main(PixelInput input) : SV_TARGET
{
    const float2 uv = input.texcoord;
    const float2 p = float2(uv.x * kAspect, uv.y);
    float2 q = p;
    const float radius = gScreenRadius;

    // ---- 斬れた体のずれ（相手の周りだけ） ----
    const float2 fromTarget = p - gTargetScreen;
    const float near = smoothstep(radius * 1.9f, radius * 1.1f, length(fromTarget));
    float2 cutDirection = float2(0.0f, 1.0f);
    float open = 0.0f;
    if (gVerticalSec >= 0.0f)
    {
        open = gSplit * (1.0f - exp(-14.0f * gVerticalSec)) * gFade;
    }
    if (gKill > 0.5f && gKillSec >= 0.1f)
    {
        cutDirection = normalize(float2(0.86f, -0.5f));
        // すぐ少しだけずれて、砕ける時へ向けてじわじわ開く
        const float grow = saturate((gKillSec - 0.1f) / gKillUntil);
        open = (0.04f * saturate((gKillSec - 0.3f) * 8.0f) + 0.07f * grow * grow) * gFade;
    }
    const float2 cutNormal = float2(-cutDirection.y, cutDirection.x);
    const float signedAway = dot(fromTarget, cutNormal);
    const float side = signedAway >= 0.0f ? 1.0f : -1.0f;
    // とどめは切り口に沿って大きく滑らせて、体が2つになったと分かるようにする
    const float slide = gKill > 0.5f ? 1.3f : 0.7f;
    q -= (cutDirection * side * slide + cutNormal * side * 0.6f) * open * near;
    const float2 sampleUv = float2(q.x / kAspect, q.y);

    float3 color = min(gFrame.SampleLevel(gSampler, sampleUv, 0).rgb, 8.0f);
    const float depth = DepthAt(sampleUv);
    const bool sky = depth >= 1.0f;
    const float3 world = WorldAt(sampleUv, depth);

    // ---- 暗転。自機と相手だけ残す ----
    const float dim = gKill > 0.5f ? saturate(gKillSec / 0.05f) * 0.75f * gFade : gDim;
    const float playerMask = sky ? 0.0f : BodyMask(world, gPlayer, 1.0f);
    const float targetMask = sky ? 0.0f : BodyMask(world, gTarget, gTargetRadius);
    const float keep = max(playerMask, targetMask);
    color *= lerp(float3(1.0f, 1.0f, 1.0f), kShade, dim * (1.0f - keep));
    if (!sky)
    {
        // 床に、相手から走る回路
        const float ground = step(world.y, 0.12f) * step(length(world.xz - gTarget.xz), 14.0f);
        const float2 cell = abs(frac(world.xz / 1.2f + 0.5f) - 0.5f) * 1.2f;
        const float lineX = step(cell.x, 0.025f) * step(0.55f, Hash(floor(world.x / 1.2f + 0.5f) * 7.0f + floor(world.z / 2.4f)));
        const float lineZ = step(cell.y, 0.025f) * step(0.55f, Hash(floor(world.z / 1.2f + 0.5f) * 13.0f + floor(world.x / 2.4f)));
        const float reach = max(max(gRushSec, gKillSec), 0.0f) * 22.0f;
        const float far = length(world.xz - gTarget.xz);
        const float wave = step(far, reach) * (0.25f + exp(-abs(far - reach) * 0.7f));
        color += kDeep * max(lineX, lineZ) * ground * wave * dim * 0.9f;

        // 残した2人は、水色の縁で浮かせる
        const float2 texel = float2(2.0f / 1920.0f, 2.0f / 1080.0f);
        const float here = length(world);
        float behind = 0.0f;
        const float2 offsets[4] = { float2(texel.x, 0.0f), float2(-texel.x, 0.0f), float2(0.0f, texel.y), float2(0.0f, -texel.y) };
        for (int k = 0; k < 4; ++k)
        {
            const float2 other = sampleUv + offsets[k];
            behind = max(behind, length(WorldAt(other, DepthAt(other)) - world));
        }
        color += kCyan * keep * step(0.6f, behind) * dim * 0.55f;
    }

    // ---- 開いた傷の中は、何も無い暗がり。縁を水色に光らせる ----
    const float gapWidth = gKill > 0.5f ? 0.32f : 0.55f;
    const float gap = open * gapWidth * saturate((radius * 1.9f - length(fromTarget)) / (radius * 0.6f));
    if (gap > 0.0005f)
    {
        // とどめの隙間は体の上だけ。外まで伸びると貼り物に見える
        const float onBody = gKill > 0.5f ? targetMask : 1.0f;
        const float inside = smoothstep(gap, gap * 0.7f, abs(signedAway)) * onBody;
        color = lerp(color, float3(0.002f, 0.012f, 0.03f), inside);
        color += kCyan * exp(-abs(abs(signedAway) - gap) / 0.0022f) * (gKill > 0.5f ? 0.3f : 0.6f) * saturate(gap / 0.006f) * onBody;
    }

    float3 light = 0.0f;

    // ---- 構え: データ片が自機へ集まる ----
    if (gGatherSec >= 0.0f && gRushSec < 0.0f)
    {
        for (int i = 0; i < 28; ++i)
        {
            const float angle = i * 2.39996f;
            const float phase = frac(gGatherSec * 3.2f + Hash(i + 5.0f));
            const float far = (0.12f + 0.3f * Hash(i + 2.0f)) * (1.0f - phase) * (1.0f - phase);
            const float2 at = gPlayerScreen + float2(cos(angle), sin(angle)) * far;
            light += kCyan * Square(p, at, 0.008f * phase) * saturate(gGatherSec * 8.0f);
        }
    }

    // ---- 連続の斬り ----
    if (gRushSec >= 0.0f)
    {
        const float interval = gRushLength / kRushCount;
        for (int i = 0; i < kRushCount; ++i)
        {
            const float age = gRushSec - interval * i;
            if (age < 0.0f)
            {
                continue;
            }
            // 前の1本と大きく向きを変える
            const float angle = i * 2.2f + Hash(i + 11.0f) * 0.7f;
            const float2 direction = float2(cos(angle), sin(angle) * 0.75f);
            const float2 center = gTargetScreen + (float2(Hash(i + 3.0f), Hash(i + 7.0f)) - 0.5f) * radius * 0.9f;
            const float halfLength = radius * (1.7f + 1.1f * Hash(i + 19.0f));
            const float2 unit = normalize(direction);
            // 縦の一太刀が来たら、細い傷は引っこめる
            const float scar = gVerticalSec >= 0.0f ? 0.0f : kScarWidth;
            light += Blade(p, center, unit, halfLength, age, 0.014f, scar) * (gVerticalSec >= 0.0f ? exp(-20.0f * gVerticalSec) : 1.0f);
            light += Shards(p, center, unit, halfLength, age, i + 1.0f, 7);
        }
    }

    // ---- 縦の一太刀 ----
    if (gVerticalSec >= 0.0f)
    {
        const float2 center = float2(gTargetScreen.x, 0.5f);
        const float2 down = float2(0.0f, 1.0f);
        light += Blade(p, center, down, 0.75f, gVerticalSec, 0.05f, 0.0035f) * 1.3f;
        light += Shards(p, gTargetScreen, down, radius * 1.8f, gVerticalSec, 40.0f, 40);
        // 直角に曲がる回路が、左右へ伸びる
        const float grow = saturate((gVerticalSec - 0.03f) / 0.16f);
        for (int i = 0; i < 12; ++i)
        {
            const float way = (i & 1) ? 1.0f : -1.0f;
            const float y = gTargetScreen.y + (Hash(i + 51.0f) * 2.0f - 1.0f) * radius * 1.5f;
            const float first = (0.04f + 0.16f * Hash(i + 61.0f)) * grow;
            const float rise = (Hash(i + 71.0f) - 0.5f) * 0.09f * grow;
            const float last = (0.02f + 0.09f * Hash(i + 81.0f)) * grow;
            const float2 a = float2(gTargetScreen.x, y);
            const float2 b = a + float2(way * first, 0.0f);
            const float2 c = b + float2(0.0f, rise);
            const float2 d = c + float2(way * last, 0.0f);
            const float distance = min(Segment(p, a, b), min(Segment(p, b, c), Segment(p, c, d)));
            light += kCyan * (step(distance, 0.0016f) + Square(p, d, 0.007f * grow)) * step(0.001f, grow);
        }
        // 当たった瞬間だけ明るくする
        color += kDeep * 0.12f * exp(-24.0f * gVerticalSec);
    }

    // ---- ボスのとどめ: 体を通る1本 ----
    if (gKill > 0.5f && gKillSec >= 0.1f)
    {
        const float age = gKillSec - 0.1f;
        const float2 direction = cutDirection;
        // 割れたあとは芯を消して、隙間をちゃんと空ける
        const float closed = 1.0f - saturate((gKillSec - 0.3f) * 8.0f);
        light += Blade(p, gTargetScreen, direction, radius * 3.4f, age, 0.03f, 0.0028f * closed);
        // ずれが開くほど、傷の中の光が漏れる
        const float along = dot(fromTarget, direction);
        const float taper = saturate(1.0f - abs(along) / (radius * 1.5f));
        light += kCyan * smoothstep(open * 0.45f, 0.0f, abs(signedAway)) * taper * step(0.001f, open) * 0.55f * closed;
        light += Shards(p, gTargetScreen, direction, radius * 2.0f, age, 90.0f, 24);
        // 傷から、間をあけてデータ片がこぼれる
        for (int i = 0; i < 18; ++i)
        {
            const float born = 0.35f + Hash(i + 101.0f) * gKillUntil;
            const float live = gKillSec - born;
            if (live < 0.0f || live > 0.6f)
            {
                continue;
            }
            const float2 from = gTargetScreen + direction * (Hash(i + 111.0f) * 2.0f - 1.0f) * radius * 1.2f;
            const float2 at = from + float2((Hash(i + 121.0f) - 0.5f) * 0.05f, -0.12f) * live;
            light += kCyan * Square(p, at, 0.008f * (1.0f - live / 0.6f));
        }
    }

    color += light * (gFade);
    return float4(color, 1.0f);
}
