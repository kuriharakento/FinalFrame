// 止めた世界を線だけの格子に変えて、斬って、データの粒に崩す。トーンマップの前なので、1 を超えた色はブルームで光る
Texture2D<float4> gFrame : register(t0);
Texture2D<float4> gWireFrame : register(t1);
SamplerState gSampler : register(s0);

// C++ 側の CutConstants と一致させること
cbuffer CutConstants : register(b0)
{
    float gWire;     // 線だけの世界に変わった割合（0〜1）
    float gExposure; // 明るさの倍率
    float gCells;    // 砕ける直前に、升目が浮き出る割合（0〜1）
    float gCellSize; // 升目の大きさ（画面の高さを 1 とする）
    float4 gLines[3]; // xy: 斬った線の通る点 zw: 向き
    float4 gNoise;    // xyz: 線ごとの、ノイズのずれの強さ w: 模様の番号
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float4 color : COLOR0;
    float3 edge : TEXCOORD1; // x: 縁までの距離（刃は横の位置 -1〜1） y: 縁の光の強さ z: 種類
};

static const float kKindLight = 0.5f;
static const float kKindFill = 1.5f;
static const float kAspect = 16.0f / 9.0f;
static const float3 kRimColor = float3(0.2f, 2.5f, 3.3f);
static const float kRimWidth = 0.0026f;
static const float3 kCellColor = float3(0.08f, 1.0f, 1.35f);
static const float kCellLineWidth = 0.0012f;
// 格子へ変わる波。広がる中心と、端まで届く距離、先端の光の幅
static const float2 kWaveCenter = float2(1.0f, 0.48f);
static const float kWaveReach = 1.25f;
static const float kWaveGlow = 0.05f;
// 斬った線のまわりのノイズ。届く幅、帯の太さ、ずれの最大
static const float kNoiseReach = 0.10f;
static const float kNoiseBand = 0.0085f;
static const float kNoiseShift = 0.13f;
static const float kNoiseRatio = 0.5f;

float Hash(float2 p)
{
    return frac(sin(dot(p, float2(12.9898f, 78.233f))) * 43758.5453f);
}

// 升目の線。p は画面の高さを 1 とした座標
float CellLine(float2 p)
{
    const float2 cell = abs(frac(p / gCellSize + 0.5f) - 0.5f) * gCellSize;
    return 1.0f - smoothstep(kCellLineWidth * 0.5f, kCellLineWidth * 1.5f, min(cell.x, cell.y));
}

float4 main(PixelInput input) : SV_TARGET
{
    float2 p = float2(input.texcoord.x * kAspect, input.texcoord.y);
    if (input.edge.z > kKindFill)
    {
        return input.color;
    }
    if (input.edge.z > kKindLight)
    {
        // 刃の光。芯は白く、外へ急に落ちる
        const float across = saturate(1.0f - abs(input.edge.x));
        return float4(input.color.rgb * (0.25f + across * across * 3.0f), input.color.a * smoothstep(0.0f, 0.6f, across));
    }

    // 斬った線に沿って、細い帯ごとに絵がずれる
    float torn = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float2 direction = gLines[i].zw;
        const float2 local = input.texcoord * float2(kAspect, 1.0f) - gLines[i].xy;
        const float away = direction.x * local.y - direction.y * local.x;
        const float2 band = float2(floor(away / kNoiseBand), gNoise.w + i * 17.0f);
        // 線に沿っても区切って、角ばった塊にする
        const float chunk = floor(dot(direction, local) / (0.06f + 0.16f * Hash(band + 3.1f)));
        const float pick = step(kNoiseRatio, Hash(float2(band.x + band.y * 7.0f, chunk)));
        const float strength = pick * gNoise[i] * saturate(1.0f - abs(away) / kNoiseReach);
        p += direction * ((Hash(band + chunk * 0.37f) - 0.5f) * 2.0f * kNoiseShift * strength);
        torn = max(torn, strength);
    }
    const float2 uv = float2(p.x / kAspect, p.y);
    float3 color = min(gFrame.SampleLevel(gSampler, uv, 0).rgb, 8.0f);

    // 中心から外へ、升目の単位で線の世界に置きかわる
    const float2 cellCenter = (floor(p / gCellSize) + 0.5f) * gCellSize;
    const float wave = gWire * (kWaveReach + kWaveGlow) - length(cellCenter - kWaveCenter);
    const float3 wire = gWireFrame.SampleLevel(gSampler, uv, 0).rgb;
    color = lerp(color, wire, step(0.0f, wave)) * gExposure;
    color += kCellColor * (1.0f - gWire) * exp(-abs(wave) / kWaveGlow) * step(0.0f, wave) * 0.8f;
    color += kCellColor * torn * 0.16f;

    // 砕ける直前に、升目と、ところどころの塊が浮く
    const float lit = step(0.80f, Hash(cellCenter * 31.0f));
    color += kCellColor * gCells * (CellLine(p) * 0.45f + lit * 0.16f);

    color += kRimColor * input.edge.y * exp(-max(input.edge.x, 0.0f) / kRimWidth);
    return float4(color * input.color.rgb, input.color.a);
}
