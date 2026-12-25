// パリィと回避に成功した瞬間の、世界の色・金の亀裂・反撃の斬り
Texture2D<float4> gFrame : register(t0);
Texture2D<float> gDepth : register(t1);
SamplerState gSampler : register(s0);

// C++ 側の LookConstants と一致させること
cbuffer LookConstants : register(b0)
{
    row_major float4x4 gInvViewProjection;
    float3 gPlayerPosition; // 足元
    float gBlue;            // 青く沈める濃さ
    float3 gEnemyPosition;  // 体の中心
    float gEnemyRadius;
    float2 gContact;        // 当たった点（横はアスペクト比を掛けた座標）
    float gContactScale;    // 1m が画面の高さのどれだけか
    float gDark;            // 金だけ残して暗くする濃さ
    float gCrackLength;     // 亀裂の長さ（m）
    float gCrackFree;       // 敵の外へはみ出す亀裂の濃さ
    float gCrackBody;       // 敵の体に残る亀裂の濃さ
    float gCrackCount;
    float2 gSlashDirection;
    float gSlashLength;     // 斬りの半分の長さ（m）
    float gSlashWidth;      // 斬りの太さ（m）。0 なら出さない
    float gWave;            // 色が戻る波の半径。負なら波なし
    float gPop;             // 色が戻った瞬間の鮮やかさ
    float gEdgeChroma;      // 画面の端の色ずれ
    float gSeed;
    float gAspect;
    float gSilver;          // 1 なら亀裂を白銀にする（早めのパリィ）
    float2 gInvTextureSize;
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

static const float3 kLuminance = float3(0.2126f, 0.7152f, 0.0722f);
static const float3 kBlueTint = float3(0.10f, 0.36f, 1.05f);
static const float3 kGold = float3(3.2f, 1.55f, 0.18f);
static const float3 kGoldCore = float3(5.0f, 3.6f, 1.5f);
static const float3 kSilver = float3(2.4f, 2.9f, 3.2f);
static const float3 kWaveColor = float3(1.0f, 3.2f, 4.6f);
static const float3 kSlashCore = float3(9.0f, 11.0f, 12.0f);
static const float3 kSlashRim = float3(0.5f, 3.6f, 5.2f);
static const float kTwoPi = 6.2831853f;
static const int kMaxCracks = 16;
static const int kCrackBends = 5;
// 亀裂の太さ。長さに対する割合
static const float kCrackWidth = 0.011f;
// 自機とみなす筒の半径と高さ（m）
static const float kPlayerRadius = 0.95f;
static const float kPlayerHeight = 2.5f;
static const float kFloorSkip = 0.07f;
// 世界が割れる破片の細かさ（画面の高さに並ぶ数）と、波の先の光の幅
static const float kShardCells = 7.0f;
static const float kWaveFront = 0.22f;

float Hash(float n)
{
    return frac(sin(n * 12.9898f + gSeed * 3.17f) * 43758.5453f);
}

float SegmentDistance(float2 p, float2 a, float2 b)
{
    const float2 ab = b - a;
    return length(p - a - ab * saturate(dot(p - a, ab) / max(dot(ab, ab), 1.0e-8f)));
}

float2 Hash2(float2 p)
{
    return frac(sin(float2(dot(p, float2(127.1f, 311.7f)), dot(p, float2(269.5f, 183.3f)))) * 43758.5453f);
}

/** 折れ線の亀裂1本。角を立てたいので、曲線ではなく線分をつなぐ。枝は途中の節から分かれる */
float Crack(float2 offset, float index, float count, float reach)
{
    const float limit = reach * (0.4f + 0.6f * Hash(index + 3.0f));
    const float distance = length(offset);
    if (distance >= limit)
    {
        return 0.0f;
    }
    const float base = (index + 0.75f * Hash(index)) / count * kTwoPi;
    float2 from = 0.0f;
    float crack = 0.0f;
    for (int i = 1; i <= kCrackBends; ++i)
    {
        const float along = (float)i / kCrackBends;
        const float angle = base + (Hash(index * 17.0f + i) - 0.5f) * 0.95f;
        const float2 to = float2(cos(angle), sin(angle)) * limit * along;
        // 根元は太く、先は細く
        const float width = kCrackWidth * limit * (1.0f - 0.85f * along);
        crack = max(crack, saturate(1.5f - SegmentDistance(offset, from, to) / width));
        if (i == 2 || i == 3)
        {
            const float turn = angle + (Hash(index + i * 5.0f) > 0.5f ? 0.8f : -0.8f);
            crack = max(crack, saturate(1.5f - SegmentDistance(offset, to, to + float2(cos(turn), sin(turn)) * limit * 0.24f) / (width * 0.6f)));
        }
        from = to;
    }
    return crack;
}

float4 main(PixelInput input) : SV_TARGET
{
    const float2 uv = input.texcoord;
    const float2 p = float2(uv.x * gAspect, uv.y);
    const float2 middle = uv - 0.5f;

    // 色ずれは画面の端だけ。真ん中の敵と自機はくっきり残す
    const float2 shift = middle * gEdgeChroma * smoothstep(0.32f, 0.72f, length(middle));
    float3 color = gFrame.SampleLevel(gSampler, uv, 0).rgb;
    color.r = gFrame.SampleLevel(gSampler, uv + shift, 0).r;
    color.b = gFrame.SampleLevel(gSampler, uv - shift, 0).b;

    const float depth = gDepth.Load(int3(min(uv / gInvTextureSize, 1.0f / gInvTextureSize - 1.0f), 0));
    const float4 world4 = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), gInvViewProjection);
    const float3 world = world4.xyz / world4.w;
    const float height = world.y - gPlayerPosition.y;
    const float player = (1.0f - smoothstep(kPlayerRadius * 0.8f, kPlayerRadius, length(world.xz - gPlayerPosition.xz)))
        * step(kFloorSkip, height) * (1.0f - smoothstep(kPlayerHeight * 0.9f, kPlayerHeight, height));
    const float enemy = (1.0f - smoothstep(gEnemyRadius * 0.85f, gEnemyRadius, length(world - gEnemyPosition))) * step(kFloorSkip, world.y) * (1.0f - player);

    // 反撃で、青い世界が破片ごとに割れて色が戻る
    // 残像のような青い光は沈めない
    const float glow = saturate(color.b * 0.9f - color.r * 2.0f - 0.7f);
    float blue = gBlue * (1.0f - player) * (1.0f - 0.8f * glow);
    float front = 0.0f;
    if (gWave >= 0.0f)
    {
        const float2 grid = p * kShardCells;
        const float2 cell = floor(grid);
        float nearest = 8.0f;
        float second = 8.0f;
        float2 center = p;
        for (int y = -1; y <= 1; ++y)
        {
            for (int x = -1; x <= 1; ++x)
            {
                const float2 at = cell + float2(x, y);
                const float2 seed = at + Hash2(at);
                const float d = length(grid - seed);
                if (d < nearest)
                {
                    second = nearest;
                    nearest = d;
                    center = seed / kShardCells;
                }
                else
                {
                    second = min(second, d);
                }
            }
        }
        const float ahead = length(center - gContact) - gWave;
        blue *= step(0.0f, ahead);
        const float border = 1.0f - smoothstep(0.02f, 0.07f, second - nearest);
        front = border * saturate(1.0f - abs(ahead) / kWaveFront) * gBlue;
    }

    const float luminance = dot(color, kLuminance);
    // 敵は動きが読めるように、背景より少し明るく残す
    const float3 sunk = kBlueTint * luminance * lerp(0.62f, 2.4f, enemy) + float3(0.0f, 0.004f, 0.016f);
    color = lerp(color, sunk, saturate(blue));

    // 金の光だけを残して暗くする
    const float top = max(color.r, max(color.g, color.b));
    const float gold = saturate((min(color.r, color.g * 1.7f) - color.b * 1.5f) / max(top, 1.0e-4f) * 2.0f) * saturate(top * 1.5f);
    // 敵と自機は少し色を残す。真っ暗だと、のけぞる動きが読めない
    const float body = max(enemy, player);
    const float3 night = lerp(luminance.xxx * 0.13f, lerp(luminance.xxx, color, 0.6f) * 1.15f, body);
    color = lerp(color, night, gDark * (1.0f - gold));

    // 色が戻った一瞬だけ、少し鮮やかにする
    color = max(lerp(dot(color, kLuminance).xxx, color, 1.0f + 0.45f * gPop), 0.0f) * (1.0f + 0.22f * gPop);
    color += kWaveColor * front;

    const float2 offset = p - gContact;
    const float meter = max(gContactScale, 1.0e-4f);
    if (gCrackFree + gCrackBody > 0.0f && gCrackLength > 0.0f)
    {
        const float reach = gCrackLength * meter;
        float crack = 0.0f;
        const int count = min((int)gCrackCount, kMaxCracks);
        for (int i = 0; i < count; ++i)
        {
            crack = max(crack, Crack(offset, i, count, reach));
        }
        const float fade = saturate(1.0f - length(offset) / max(reach, 1.0e-4f));
        const float visible = max(gCrackFree, gCrackBody * enemy);
        const float3 tint = gSilver > 0.5f ? kSilver : lerp(kGold, kGoldCore, saturate(crack * fade * 1.4f));
        color = lerp(color, tint, saturate(crack * visible));
        // 当たった1点の光。広げすぎると敵が見えなくなるので小さく
        const float spot = length(offset) / meter;
        color += (gSilver > 0.5f ? kSilver : kGold) * gCrackFree * exp(-spot * spot * 60.0f);
    }

    if (gSlashWidth > 0.0f)
    {
        const float along = dot(offset, gSlashDirection) / meter / max(gSlashLength, 1.0e-4f);
        // 少し弓なりにする
        const float aside = abs((offset.x * gSlashDirection.y - offset.y * gSlashDirection.x) / meter + 0.22f * (along * along - 0.3f));
        const float body = saturate(1.0f - along * along) * gSlashWidth;
        const float core = saturate(1.0f - aside / max(body * 0.42f, 1.0e-4f));
        const float rim = saturate(1.0f - aside / max(body, 1.0e-4f));
        color += kSlashRim * rim * rim + kSlashCore * core;
    }
    return float4(color, 1.0f);
}
