// 空間の裂け目。戦闘の場面の面と、移動の画面が同じ形・同じ色を使う
// C++ 側の RiftRenderer::Constants と並びを揃える
cbuffer RiftConstants : register(b0)
{
    float4x4 gViewProjection;
    float3 gCenter;
    float gTime;
    float3 gRight;
    float gMode;
    float3 gFront;
    float gOmen;       // 前ぶれの進み（0〜1）。割れたら 0
    float3 gCameraPos;
    float gOpenX;
    float gOpenY;
    float gBurstAge;   // 割れてからの秒。前は負
    float gPassAge;    // 何かが通ってからの秒。通っていなければ負
    float gGather;     // 閉じる進み（0〜1）
    float2 gHalfSize;
    float gGlow;
    float gFlow;       // 正で吸い込む、負で吹き出す
    float gViewBlend;  // 景色の差し替え。1 で新しい方
    float gBurst;      // 移動の画面: 行き先の裂け目が広がる進み
    float gEnter;      // 移動の画面: 飛び込む進み
    float gAspect;
};

Texture2D<float4> gViewTexture : register(t0);
Texture2D<float4> gPrevTexture : register(t1);
SamplerState gSampler : register(s0);

static const float kTau = 6.2831853;
// 色は水色・白・濃い紺
static const float3 kWhite = float3(0.82, 0.95, 1.0);
static const float3 kCyan = float3(0.08, 0.7, 1.0);
static const float3 kBlue = float3(0.02, 0.18, 0.75);
static const float3 kNavy = float3(0.004, 0.01, 0.045);

float Hash(float n)
{
    return frac(sin(n * 12.9898) * 43758.547);
}

float Noise(float x)
{
    const float i = floor(x);
    return lerp(Hash(i), Hash(i + 1.0), frac(x));
}

// 縁の欠け方。左右で別の形になる
float HalfWidth(float y, float side, float rough)
{
    const float t = saturate(abs(y));
    const float step = (y + 1.0) * 5.5 + side * 31.0;
    const float i = floor(step);
    const float a = lerp(0.62, 1.04, Hash(i));
    const float b = lerp(0.62, 1.04, Hash(i + 1.0));
    return (1.0 - pow(t, 1.7)) * lerp(0.86, lerp(a, b, frac(step)), rough);
}

// 裂け目の縁までの距離（m）。中が負。local は中心からの右と上（m）
float RiftDistance(float2 local, float2 halfSize, float2 open, float rough = 1.0)
{
    const float2 size = max(halfSize * open, float2(0.012, 0.012));
    const float2 p = local / size;
    const float x = p.x - 0.1 * sin(p.y * 4.0);
    const float width = HalfWidth(clamp(p.y, -1.0, 1.0), x < 0.0 ? 0.0 : 1.0, rough);
    const float across = (abs(x) - width) * size.x;
    const float over = max(abs(p.y) - 1.0, 0.0) * size.y;
    return over > 0.0 ? length(float2(max(across, 0.0), over)) : across;
}

// 向こうの景色。窓の奥にあるように、見る角度でずれる。下の方（床）ほど手前にある
float3 SampleView(float2 local, float3 direction, float2 shake, float blend)
{
    static const float kReference = 8.0;  // この距離から真っすぐ見ると、絵がそのまま映る
    static const float kFarDepth = 12.0;
    static const float kNearDepth = 1.2;
    static const float kHorizon = 0.68;
    static const float kMargin = 1.04;
    const float toward = max(-dot(direction, gFront), 0.25);
    const float2 slope = float2(dot(direction, gRight), direction.y) / toward;
    float depth = kFarDepth;
    float2 uv = 0.5;
    for (int i = 0; i < 3; ++i)
    {
        // 目の高さから見下ろすぶんは捨てて、ずれだけを効かせる
        const float2 hit = local + float2(slope.x, clamp(slope.y, -0.35, 0.35)) * depth;
        const float scale = (kReference + depth) / kReference;
        uv = hit / (gHalfSize * 2.0 * lerp(1.0, scale, 0.45) * kMargin) * float2(1.0, -1.0) + 0.5;
        depth = lerp(kFarDepth, kNearDepth, saturate((uv.y - kHorizon) / (1.0 - kHorizon)));
    }
    uv = clamp(uv + shake, 0.004, 0.996);
    const float3 now = gViewTexture.SampleLevel(gSampler, uv, 0).rgb;
    if (blend >= 1.0)
    {
        return now;
    }
    return lerp(gPrevTexture.SampleLevel(gSampler, uv, 0).rgb, now, blend);
}

// ガラスが割れたような線。中心から伸びる直線と、それをつなぐ弧
float GlassCracks(float2 local, float reach)
{
    static const float kCount = 13.0;
    static const float kKink = 1.4;
    const float r = length(local);
    if (r > reach || r < 0.05)
    {
        return 0.0;
    }
    const float angle = atan2(local.y, local.x) / kTau + 0.5;
    float line_ = 0.0;
    const float sector = floor(angle * kCount);
    for (float n = sector - 1.0; n <= sector + 1.0; n += 1.0)
    {
        const float id = fmod(n + kCount, kCount);
        const float ring = floor(r / kKink);
        const float a = lerp(Hash(id * 7.0 + ring), Hash(id * 7.0 + ring + 1.0), frac(r / kKink));
        const float at = (n + 0.5 + (Hash(id) - 0.5) * 0.7 + (a - 0.5) * 0.08) / kCount;
        const float dist = abs(angle - at) * kTau * r;
        const float longer = step(r, reach * lerp(0.45, 1.0, Hash(id + 3.0)));
        line_ = max(line_, smoothstep(0.02, 0.0, dist) * longer * saturate(1.0 - r / reach * 0.6));
    }
    // 弧は区画ごとに半径がずれる
    for (float k = 1.0; k <= 3.0; k += 1.0)
    {
        const float radius = k * 0.78 + Hash(sector * 5.0 + k) * 0.5;
        const float chord = radius * cos(kTau / kCount * 0.5) / max(cos((frac(angle * kCount) - 0.5) * kTau / kCount), 0.5);
        line_ = max(line_, smoothstep(0.016, 0.0, abs(r - chord)) * step(Hash(sector + k * 11.0), 0.65) * step(chord, reach));
    }
    return line_;
}

// 縁の光。premultiplied で返す（rgb は足す量、a は下を暗くする量）
float4 RiftRim(float d, float2 local, float boost)
{
    const float breath = 1.0 + 0.12 * sin(gTime * 2.4);
    const float wobble = (Noise(local.y * 5.0 + gTime * 1.7) - 0.5) * 0.06;
    float3 color = 0.0;
    color += kWhite * smoothstep(0.055, 0.008, abs(d)) * 2.6;
    color += kCyan * smoothstep(0.025, 0.0, abs(d - 0.12 - wobble)) * 1.4;
    color += kCyan * exp(-max(d, 0.0) / 0.16) * step(0.0, d) * 0.9;
    color += kBlue * exp(-max(d, 0.0) / 0.6) * step(0.0, d) * 0.55;
    color *= breath * boost;
    // 明るい空の前でも縁が立つように、外側をすこし紺に沈める
    const float shade = step(0.0, d) * exp(-d / 0.45) * 0.45;
    return float4(color + kNavy * shade, shade);
}
