#include "BoundaryWall.hlsli"

// 紫はバグの色（HDR）
static const float3 kBodyColor = float3(0.42f, 0.10f, 1.05f);
static const float3 kEdgeColor = float3(1.30f, 0.55f, 2.20f);

float Hash(float2 p)
{
    return frac(sin(dot(p, float2(12.9898f, 78.233f))) * 43758.5453f);
}

float Noise(float2 p)
{
    const float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
}

// 色に濃さを掛けて返す（ONE, INV_SRC_ALPHA で重ねる）
float4 main(VSOutput input) : SV_TARGET
{
    const float along = input.wall.x;
    const float v = input.wall.y;
    // プレイヤーの正面から横へ離れるほど薄くする
    float fade = input.fade.x * (1.0f - smoothstep(0.25f, 1.0f, abs(along - input.fade.y) / gReach));
    // カメラが壁の近くに来た時に、画面を覆わないようにする
    fade *= smoothstep(1.0f, 3.5f, distance(input.world, gCamera));

    float body;
    float edge;
    if (input.layer < 0.5f)
    {
        const float y = v * gHeight;
        // ゆっくり昇る、もやと四角いノイズ
        const float smoke = Noise(float2(along * 1.7f, y * 2.2f - gTime * 1.1f)) * 0.65f + Noise(float2(along * 5.3f, y * 6.1f - gTime * 2.3f)) * 0.35f;
        const float2 cell = floor(float2(along, y - gTime * 0.55f) / 0.14f);
        const float block = step(0.86f, Hash(cell + floor(gTime * 6.0f + Hash(cell) * 6.0f) * 0.013f));
        const float rise = 1.0f - v;
        body = smoothstep(0.30f, 0.85f, smoke) * rise * rise * 0.75f + block * rise * 0.55f;
        // 根元は、高さがばらばらの短い火の粉のように光らせる。横につながると線に見える
        const float lick = Noise(float2(along * 3.1f, gTime * 1.7f));
        edge = (1.0f - smoothstep(0.0f, 0.05f + 0.22f * lick * lick, v)) * smoothstep(0.45f, 0.8f, Noise(float2(along * 2.3f, gTime * 0.9f + 7.0f)));
    }
    else
    {
        const float smoke = Noise(float2(along * 2.4f - gTime * 0.5f, v * 5.0f + gTime * 0.8f));
        body = smoothstep(0.35f, 0.9f, smoke) * (1.0f - v) * (1.0f - v) * 0.8f;
        edge = 0.0f;
    }

    const float3 color = (kBodyColor * body + kEdgeColor * edge * 0.3f) * fade;
    return float4(color, saturate(body * 0.45f + edge * 0.2f) * fade);
}
