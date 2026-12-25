// PARRY_LOOK_TRIAL パリィの試作で使う模様。画面と床の両方から使う
static const float3 kTrialGold = float3(2.05f, 1.24f, 0.24f);
static const float3 kTrialWhite = float3(3.9f, 2.95f, 1.25f);
static const float3 kTrialCyan = float3(0.16f, 1.5f, 2.3f);

float TrialHash(float2 p)
{
    const float3 q = frac(float3(p.xyx) * 0.1031f + 0.137f);
    const float3 r = q + dot(q, q.yzx + 33.33f);
    return frac((r.x + r.y) * r.z);
}

/** 直角にだけ曲がる回路の模様。1升が 1。返すのは、いちばん近い線までの距離（升） */
float TrialCircuit(float2 p)
{
    const float2 cell = floor(p);
    const float2 f = frac(p) - 0.5f;
    // 升の境目ごとに線を通すかを決めると、隣の升とつながる
    const float right = step(0.42f, TrialHash(cell));
    const float left = step(0.42f, TrialHash(cell - float2(1.0f, 0.0f)));
    const float up = step(0.42f, TrialHash(cell + 57.0f));
    const float down = step(0.42f, TrialHash(cell + 57.0f - float2(0.0f, 1.0f)));
    float distance = 1.0f;
    const float across = max(abs(f.y), 0.0f);
    const float along = abs(f.x);
    distance = min(distance, right > 0.5f && f.x >= 0.0f ? across : 1.0f);
    distance = min(distance, left > 0.5f && f.x <= 0.0f ? across : 1.0f);
    distance = min(distance, up > 0.5f && f.y >= 0.0f ? along : 1.0f);
    distance = min(distance, down > 0.5f && f.y <= 0.0f ? along : 1.0f);
    const float arms = right + left + up + down;
    if (arms > 0.5f && arms < 1.5f)
    {
        // 行き止まりは、四角い端子にする
        distance = min(distance, abs(max(across, along) - 0.16f));
    }
    return distance;
}

float TrialTriangle(float2 p, float size)
{
    // 正三角形の辺までの距離
    const float side = max(dot(p, float2(0.8660254f, -0.5f)), max(dot(p, float2(-0.8660254f, -0.5f)), p.y));
    return abs(side - size * 0.5f);
}

/** お供の魔法陣。二重の輪・六芒星・花びら・目盛り。半径が 1。返すのは、いちばん近い線までの距離 */
float TrialMagicCircle(float2 p, float turn)
{
    float turnSin, turnCos;
    sincos(turn, turnSin, turnCos);
    const float2 q = float2(p.x * turnCos - p.y * turnSin, p.x * turnSin + p.y * turnCos);
    const float2 back = float2(p.x * turnCos + p.y * turnSin, -p.x * turnSin + p.y * turnCos);
    const float r = length(p);
    float distance = min(min(abs(r - 1.0f), abs(r - 0.86f)), abs(r - 0.34f));
    // 六芒星。内側の輪に角が付く
    distance = min(distance, min(TrialTriangle(q, 0.86f), TrialTriangle(-q, 0.86f)));
    // 外の輪の間の目盛り。長さを揃えない
    const float turns = atan2(back.y, back.x) / 6.2831853f * 60.0f;
    const float tick = abs(frac(turns) - 0.5f) / 60.0f * 6.2831853f * r;
    const float top = 0.90f + 0.07f * TrialHash(float2(floor(turns) + 60.0f, 3.0f));
    distance = min(distance, r > 0.88f && r < top ? tick : 1.0f);
    // 花びら 8 枚
    const float petal = 6.2831853f / 8.0f;
    const float around = atan2(back.y, back.x);
    const float inPetal = around - petal * floor(around / petal + 0.5f);
    const float2 leaf = r * float2(cos(inPetal), sin(inPetal));
    distance = min(distance, abs(length((leaf - float2(0.46f, 0.0f)) * float2(1.0f, 1.0f + 0.9f * saturate((leaf.x - 0.34f) * 3.0f))) - 0.125f));
    // 六芒星の角の小さい輪
    const float corner = 6.2831853f / 6.0f;
    const float at = atan2(q.y, q.x) - corner * 0.5f;
    const float inCorner = at - corner * floor(at / corner + 0.5f);
    distance = min(distance, abs(length(r * float2(cos(inCorner), sin(inCorner)) - float2(0.86f, 0.0f)) - 0.065f));
    return distance;
}

/** 距離を線にする。width と pixel は distance と同じ単位 */
float TrialLine(float distance, float width, float pixel)
{
    return (1.0f - smoothstep(width, width + max(pixel, 1.0e-4f) * 1.5f, distance)) * saturate(width * 3.0f / max(pixel, 1.0e-4f));
}
