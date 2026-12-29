// パリィの色。画面に重ねる光と、飛び散る結晶でそろえる
static const float3 kParryGold = float3(2.05f, 1.24f, 0.24f);
static const float3 kParryWhite = float3(3.9f, 2.95f, 1.25f);
static const float3 kParryCyan = float3(0.16f, 1.5f, 2.3f);

// 画面右の「完璧」「反撃」の文字がある所なら 1。uv は画面の左上が 0
float ParryTextZone(float2 uv)
{
    return smoothstep(0.74f, 0.80f, uv.x) * smoothstep(0.29f, 0.34f, uv.y) * (1.0f - smoothstep(0.50f, 0.56f, uv.y));
}
