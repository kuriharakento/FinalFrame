#include "EffectLayers.hlsli"
// 芯・斬り口・破片・もや・床の跡・ゆがみを、種類ごとに描き分ける
// 色には濃さを掛けて返す（濃さ 0 で色だけ返すと、光が足される）
Texture2D<float4> gFrame : register(t0);
Texture2D<float> gDepth : register(t1);
SamplerState gSampler : register(s0);

// C++ 側の EffectLayers::Kind と同じ番号
static const int kShock = 0;
static const int kGround = 1;
static const int kSmoke = 2;
static const int kShard = 3;
static const int kArc = 4;
static const int kCut = 5;
static const int kFlash = 6;
static const float3 kWhite = float3(2.6f, 3.1f, 3.3f);
static const float3 kMagenta = float3(1.7f, 0.18f, 1.3f);

float Hash(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float Noise(float2 p)
{
    const float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
}

float Fbm(float2 p)
{
    float sum = 0.0f;
    float scale = 0.5f;
    for (int i = 0; i < 4; ++i)
    {
        sum += Noise(p) * scale;
        p = p * 2.03f + 17.1f;
        scale *= 0.5f;
    }
    return sum / 0.9375f;
}

// もや用。細かい段を使わず、大きなうねりだけにする
float Billow(float2 p)
{
    return Noise(p) * 0.68f + Noise(p * 2.1f + 7.3f) * 0.32f;
}

float SceneRange(float2 pixel)
{
    return gDepthB / min(gDepth.Load(int3(pixel, 0)) - gDepthA, -1.0e-6f);
}

// 色の鮮やかさ。石と土ぼこりは低いので、光る縁を付けない
float Vivid(float3 color)
{
    const float top = max(color.r, max(color.g, color.b));
    const float low = min(color.r, min(color.g, color.b));
    return smoothstep(0.35f, 0.6f, (top - low) / max(top, 1.0e-3f));
}

float4 Smoke(LayerPixel input, float soft)
{
    const float vivid = Vivid(input.color);
    const float age = input.data.y;
    const float2 shift = input.data.z * 57.0f;
    const float radius = length(input.uv);
    // 渦を巻かせて、丸い板に見えないようにする
    const float2 swirl = input.uv + (float2(Noise(input.uv * 1.5f + shift), Noise(input.uv * 1.5f + shift + 9.0f)) - 0.5f) * 0.8f;
    // 土ぼこりは、うねりを大きくして柔らかくする
    const float detail = lerp(1.1f, 2.1f, vivid);
    float body = Billow(swirl * detail + shift - age * 0.5f);
    // 端は四角く欠けて、データに戻る
    const float mosaic = Hash(floor(input.uv * 13.0f) + shift);
    body = lerp(body, mosaic, 0.22f * vivid * smoothstep(0.35f, 0.9f, age));
    const float density = body * 0.95f + (1.0f - radius) * 1.15f - 0.62f - age * age * 1.15f;
    const float shape = smoothstep(0.0f, 0.42f, density) * smoothstep(1.0f, 0.8f, radius);
    // 上から光が当たる、3段の明るさ
    const float lift = Billow(swirl * detail + shift - age * 0.5f + float2(0.12f, 0.18f)) - body;
    const float shade = saturate(0.5f + lift * 1.6f + density * 0.3f);
    const float tone = lerp(shade, floor(shade * 3.99f) / 3.0f, vivid);
    const float edge = shape * (1.0f - smoothstep(0.10f, 0.30f, density));
    const float alpha = shape * soft * lerp(0.42f, 0.72f, vivid) * smoothstep(1.0f, 0.75f, age);
    const float3 color = input.color * (0.18f + 0.95f * tone) + input.color * edge * (9.0f * vivid * exp(-age * 4.5f));
    return float4(color * alpha, alpha);
}

float4 Shock(LayerPixel input)
{
    const float age = input.data.y;
    const float radius = length(input.uv);
    // 大きい輪ほど、割合では細くする。ぼけた太い輪に見えないように
    const float size = max(floor(input.data.z) / 10.0f, 1.0f);
    const float band = exp(-pow((radius - 0.80f) / (0.11f * min(2.6f / size, 1.0f)), 2.0f)) * (1.0f - age) * (1.0f - age);
    const float2 way = input.uv / max(radius, 1.0e-3f);
    const float2 uv = input.position.xy * gInvSize - float2(way.x, -way.y) * band * 0.035f;
    const float mask = smoothstep(0.02f, 0.10f, band);
    float3 color = float3(gFrame.SampleLevel(gSampler, uv + way * band * 0.0015f, 0).r, gFrame.SampleLevel(gSampler, uv, 0).g, gFrame.SampleLevel(gSampler, uv - way * band * 0.0015f, 0).b);
    // 外側だけ、うっすら光る縁
    color += input.color * 0.16f * band * smoothstep(0.80f, 0.84f, radius) * max(size / 2.6f, 1.0f);
    return float4(color * mask, mask);
}

float4 Ground(LayerPixel input, float soft)
{
    const float age = input.data.y;
    const float2 shift = frac(input.data.z) * 31.0f;
    // 割れ目の細かさは床の上の大きさで決める。広げても、太い水たまりにならない
    const float size = max(floor(input.data.z) / 10.0f / 1.9f, 0.6f);
    const float2 p = input.uv * float2(1.0f, input.data.w) * size;
    const float radius = length(input.uv);
    // 折れ曲がった細い割れ目。中心ほど太い
    const float2 bent = p * 3.4f + (Fbm(p * 5.0f + shift) - 0.5f) * 0.8f;
    const float ridge = 1.0f - abs(Noise(bent + shift) * 2.0f - 1.0f);
    const float reach = 1.0f - smoothstep(0.25f, 0.95f, radius + (Fbm(p * 4.0f + shift + 5.0f) - 0.5f) * 0.6f);
    const float crack = smoothstep(0.90f - 0.10f * reach, 0.985f, ridge) * reach;
    const float burn = reach * (0.35f + 0.45f * Fbm(p * 7.0f + shift));
    const float fade = 1.0f - smoothstep(0.55f, 1.0f, age);
    const float alpha = saturate(burn * 0.75f + crack) * fade * soft;
    // 熱は先に冷めて、焦げ跡だけ残る
    const float heat = exp(-age * 5.0f);
    const float3 color = float3(0.012f, 0.010f, 0.022f) * alpha + (input.color * crack * 2.4f + input.color * reach * 0.10f) * heat * fade * soft;
    return float4(color, alpha);
}

float4 Shard(LayerPixel input)
{
    const float light = input.data.z;
    const float third = 1.0f - input.uv.x - input.uv.y;
    const float edge = 1.0f - smoothstep(0.02f, 0.10f, min(min(input.uv.x, input.uv.y), third));
    const float hot = exp(-input.data.y * 5.0f);
    const float vivid = Vivid(input.color);
    const float3 body = input.color * lerp(0.25f + 1.1f * light, 0.04f + 0.34f * light, vivid);
    const float3 color = body + input.color * edge * input.data.w * (0.6f + 2.2f * hot) * vivid + kWhite * 0.18f * hot * light;
    return float4(color, 1.0f);
}

float4 Arc(LayerPixel input)
{
    const float along = input.uv.x;   // 1 が今の剣
    const float across = input.uv.y;  // 1 が刃先
    const float weight = input.data.w;
    // 弧に沿って長く伸びた筋
    const float streak = Fbm(float2(along * 2.2f, across * 15.0f));
    const float fine = Noise(float2(along * 5.0f, across * 46.0f));
    const float mosaic = Hash(floor(float2(along * 40.0f, across * 12.0f)));
    // 後ろと内側から、筋の形にちぎれていく
    const float left = along * 0.95f + across * 0.42f - 0.30f - input.data.y * 1.25f;
    const float keep = left + (streak - 0.5f) * 0.85f + (mosaic - 0.5f) * 0.18f;
    const float shape = smoothstep(0.02f, 0.14f, keep) * smoothstep(0.0f, 0.22f, across);
    const float rim = smoothstep(0.86f, 0.95f, across) * smoothstep(1.0f, 0.985f, across);
    const float mid = smoothstep(0.30f, 0.90f, across);
    const float torn = shape * (1.0f - smoothstep(0.10f, 0.26f, keep));
    float3 color = lerp(float3(0.015f, 0.06f, 0.20f), input.color * 0.75f, mid * (0.35f + 0.75f * streak));
    color += input.color * smoothstep(0.68f, 0.92f, fine) * mid * 0.9f;
    color += kWhite * rim * lerp(0.55f, 1.0f, weight) * smoothstep(0.15f, 0.8f, along);
    color += lerp(input.color, kMagenta, step(0.6f, mosaic)) * torn * 0.55f;
    const float alpha = shape * lerp(0.28f, 0.72f, mid) * smoothstep(1.0f, 0.97f, along);
    return float4(color * alpha, alpha * 0.9f);
}

float4 Cut(LayerPixel input)
{
    const float age = input.data.y;
    const float u = input.uv.x;
    // 三日月に反らせて、両端を細くする
    const float bow = input.uv.y - 0.62f * (u * u - 0.35f);
    // 刃の向きへ走ってから、尾の側から消える
    const float head = smoothstep(0.0f, 0.08f, saturate(age * 9.0f) * 2.1f - 1.0f - u + 0.05f);
    const float tail = age * 1.6f - 0.55f;
    const float taper = pow(saturate(1.0f - u * u), 1.3f);
    const float width = taper * lerp(0.24f, 0.06f, smoothstep(0.0f, 0.55f, age));
    const float streak = Fbm(float2(u * 3.0f + input.data.z * 20.0f, bow * 11.0f));
    const float ragged = width * (0.70f + 0.75f * streak);
    const float inside = 1.0f - smoothstep(ragged * 0.55f, ragged, abs(bow));
    const float keep = smoothstep(0.0f, 0.2f, (u + 1.0f) * 0.5f - tail + (streak - 0.5f) * 0.9f);
    const float core = 1.0f - smoothstep(ragged * 0.12f, ragged * 0.42f, abs(bow));
    const float shape = inside * head * keep;
    // 白 → 水色 → 赤紫と冷める
    const float3 cool = lerp(input.color * 1.2f, kMagenta * 0.7f, smoothstep(0.45f, 0.95f, age));
    const float3 color = cool + kWhite * 1.25f * core * (1.0f - smoothstep(0.15f, 0.6f, age));
    return float4(color * shape, shape * 0.85f);
}

float4 Flash(LayerPixel input)
{
    const float age = input.data.y;
    const float radius = length(input.uv);
    const float angle = atan2(input.uv.y, input.uv.x);
    const float spike = pow(Noise(float2(angle * 3.2f + input.data.z * 40.0f, 1.0f)), 2.5f);
    const float star = saturate(1.0f - radius / lerp(0.22f, 0.98f, spike));
    const float glow = pow(saturate(1.0f - radius), 3.0f);
    const float fade = 1.0f - age;
    const float3 color = (kWhite * pow(star, 1.6f) * 1.5f + input.color * glow * 1.1f) * fade;
    return float4(color, star * fade * 0.6f);
}

float4 Layer(LayerPixel input)
{
    const int kind = (int)(input.data.x + 0.5f);
    const float behind = SceneRange(input.position.xy) - input.range;
    if (kind == kShock)
    {
        return Shock(input);
    }
    if (kind == kSmoke)
    {
        return Smoke(input, saturate(behind / 0.45f) * saturate((input.range - 0.8f) / 1.2f));
    }
    if (kind == kGround)
    {
        // 床の凹凸で欠けないように、少し沈んでいても描く
        return Ground(input, saturate(1.0f + (behind + 0.10f) / 0.05f));
    }
    if (behind < 0.0f)
    {
        discard;
    }
    if (kind == kShard)
    {
        return Shard(input);
    }
    if (kind == kArc)
    {
        return Arc(input) * saturate(behind / 0.08f);
    }
    if (kind == kCut)
    {
        return Cut(input);
    }
    if (kind == kFlash)
    {
        return Flash(input);
    }
    // 光の粒。前が明るく、後ろへ細る
    const float across = 1.0f - smoothstep(0.35f, 1.0f, abs(input.uv.y));
    const float3 mote = (input.color * 1.5f + kWhite * 0.5f * exp(-input.data.y * 5.0f)) * across * smoothstep(-1.0f, 0.4f, input.uv.x);
    return float4(mote, across * 0.3f);
}

float4 main(LayerPixel input) : SV_TARGET
{
    // 色は濃さを掛けた形なので、全部に掛けるだけで薄くなる
    return Layer(input) * input.fade;
}
