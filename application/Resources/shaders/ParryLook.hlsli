// パリィの、画面に重ねる光。お供の魔法陣が開いて、金の輪が広がる。SuccessLook.PS.hlsl から使う
#include "ParryColors.hlsli"

static const float3 kParryFlash = float3(1.05f, 0.66f, 0.15f);
static const float3 kParryNight = float3(0.0035f, 0.0045f, 0.0105f);
// 早めのパリィは、白に寄せて控えめにする
static const float3 kParryEarly = float3(1.945f, 1.632f, 1.157f);
static const int kParryRings = 3;
// ザコを弾いた時の、芯の広さ（m の2乗）と輪の届く半径（m）
static const float kSnapCore = 0.12f;
static const float kSnapReach = 2.1f;
static const float kSnapShrink = 0.55f;
// ザコを弾いた時の、短い火花の本数と届く半径（m）
static const float kSparks = 14.0f;
static const float kSparkReach = 1.5f;
// 外の輪を分ける升の数と、回路にする区切りの割合
static const float kParryCells = 60.0f;
static const float kParryCircuitRatio = 0.5f;

float ParryHash(float2 p)
{
    const float3 q = frac(float3(p.xyx) * 0.1031f + 0.137f);
    const float3 r = q + dot(q, q.yzx + 33.33f);
    return frac((r.x + r.y) * r.z);
}

/** 正三角形の辺までの距離 */
float ParryTriangle(float2 p, float size)
{
    const float side = max(dot(p, float2(0.8660254f, -0.5f)), max(dot(p, float2(-0.8660254f, -0.5f)), p.y));
    return abs(side - size * 0.5f);
}

/** 外の輪の間を走る回路の、中心からの半径。4升ごとに高さが変わる */
float ParryTrackLevel(float cell)
{
    return ParryHash(float2(floor(cell / 4.0f) + 7.0f, 11.0f)) < 0.5f ? 0.905f : 0.955f;
}

/** お供の魔法陣。二重の輪・六芒星・花びらに、自機の回路を混ぜる。半径が 1。返すのは、いちばん近い線までの距離 */
float ParryMagicCircle(float2 p, float turn)
{
    float turnSin, turnCos;
    sincos(turn, turnSin, turnCos);
    const float2 q = float2(p.x * turnCos - p.y * turnSin, p.x * turnSin + p.y * turnCos);
    const float2 back = float2(p.x * turnCos + p.y * turnSin, -p.x * turnSin + p.y * turnCos);
    const float r = length(p);
    // 線の太さに差を付ける。外の輪は太く、模様は細く。同じ太さだと、線の束に見える
    const float bold = min(abs(r - 1.0f) / 2.6f, abs(r - 0.34f) / 1.5f);
    // 六芒星。内側の輪に角が付く
    const float star6 = min(ParryTriangle(q, 0.86f), ParryTriangle(-q, 0.86f));
    float distance = abs(r - 0.86f);

    // 外の輪の間。目盛りの所と、直角に段の付く回路の所を交ぜる
    const float around = atan2(back.y, back.x);
    const float turns = around / kTwoPi * kParryCells + kParryCells * 0.5f;
    const float cell = floor(turns);
    const float arc = kTwoPi / kParryCells * r;
    if (r > 0.88f && r < 0.98f)
    {
        const float level = ParryTrackLevel(cell);
        if (ParryHash(float2(floor(cell / 10.0f), 5.0f)) < kParryCircuitRatio)
        {
            distance = min(distance, abs(r - level));
            const float edge = floor(turns + 0.5f);
            const float before = ParryTrackLevel(edge - 1.0f);
            const float after = ParryTrackLevel(edge);
            distance = min(distance, before != after && r > 0.905f && r < 0.955f ? abs(turns - edge) * arc : 1.0f);
        }
        else
        {
            const float top = 0.90f + 0.07f * ParryHash(float2(cell, 3.0f));
            distance = min(distance, r < top ? abs(frac(turns) - 0.5f) * arc : 1.0f);
        }
    }

    // 花びら 8 枚
    const float petal = kTwoPi / 8.0f;
    const float inPetal = around - petal * floor(around / petal + 0.5f);
    const float2 leaf = r * float2(cos(inPetal), sin(inPetal));
    distance = min(distance, abs(length((leaf - float2(0.46f, 0.0f)) * float2(1.0f, 1.0f + 0.9f * saturate((leaf.x - 0.34f) * 3.0f))) - 0.125f));
    // 花びらの間から外へ、直角に折れて端子で止まる線を1つおきに
    const float gap = floor(around / petal);
    if (abs(frac(gap * 0.5f)) < 0.25f && r > 0.34f && r < 0.84f)
    {
        const float inGap = around - petal * (gap + 0.5f);
        const float2 at = r * float2(cos(inGap), sin(inGap));
        distance = min(distance, SegmentDistance(at, float2(0.35f, 0.0f), float2(0.60f, 0.0f)));
        distance = min(distance, SegmentDistance(at, float2(0.60f, 0.0f), float2(0.60f, 0.07f)));
        distance = min(distance, SegmentDistance(at, float2(0.60f, 0.07f), float2(0.70f, 0.07f)));
        const float2 pad = abs(at - float2(0.722f, 0.07f));
        distance = min(distance, abs(max(pad.x, pad.y) - 0.022f));
    }

    // 六芒星の角の小さい輪
    const float corner = kTwoPi / 6.0f;
    const float star = atan2(q.y, q.x) - corner * 0.5f;
    const float inCorner = star - corner * floor(star / corner + 0.5f);
    distance = min(distance, abs(length(r * float2(cos(inCorner), sin(inCorner)) - float2(0.86f, 0.0f)) - 0.065f));
    return min(min(bold, star6), distance * 2.2f);
}

/** 距離を線にする。width と pixel は distance と同じ単位 */
float ParryLine(float distance, float width, float pixel)
{
    return (1.0f - smoothstep(width, width + max(pixel, 1.0e-4f) * 1.5f, distance)) * saturate(width * 3.0f / max(pixel, 1.0e-4f));
}

/** 自機・敵・お供の体なら 1 */
float ParryFigure(float3 world, float depth)
{
    const float height = world.y - gPlayerPosition.y;
    const float player = step(length(world.xz - gPlayerPosition.xz), kPlayerRadius * 0.9f) * step(kFloorSkip, height) * step(height, kPlayerHeight);
    return max(player, BodyMask(world)) * step(depth, 0.99999f);
}

/** 体の輪郭。x: 線 y: まわりの光 z: 体の中の折れ目 */
float3 ParryOutline(float2 uv, float3 world, float depth)
{
    const float2 pixel = gInvTextureSize * max(1.0f / (gInvTextureSize.y * kBaseHeight), 1.0f);
    const float self = ParryFigure(world, depth);
    const float range = length(world - gCameraPosition);
    float near = 0.0f;
    float wide = 0.0f;
    float opposite[2] = { 0.0f, 0.0f };
    for (int i = 0; i < 4; ++i)
    {
        const float2 way = i < 2 ? float2(i == 0 ? 1.0f : -1.0f, 0.0f) : float2(0.0f, i == 2 ? 1.0f : -1.0f);
        float d;
        const float3 at = WorldAt(uv + way * pixel * 1.7f, d);
        near = max(near, abs(ParryFigure(at, d) - self));
        opposite[i / 2] += length(at - gCameraPosition);
        const float2 slant = float2(way.x - way.y, way.x + way.y) * 0.7071f;
        const float3 far = WorldAt(uv + slant * pixel * 5.5f, d);
        wide += abs(ParryFigure(far, d) - self) * 0.25f;
    }
    const float bend = max(abs(opposite[0] - 2.0f * range), abs(opposite[1] - 2.0f * range)) / max(range, 1.0f);
    return float3(near, wide, smoothstep(0.012f, 0.03f, bend) * self);
}

float3 ParryColor(float3 color, float2 uv, float2 p, float3 world, float depth, float enemy)
{
    if (gParry < 0.5f)
    {
        return color;
    }
    const float2 meters = (p - gBurst) / max(gBurstScale, 1.0e-4f);
    const float pixel = gInvTextureSize.y / max(gBurstScale, 1.0e-4f);
    const float figure = ParryFigure(world, depth);
    const float r = length(meters);

    if (gParryAge < 0.0f)
    {
        // 世界が落ちて、3人の輪郭だけが光る。その間に魔法陣が一気に開いて、一瞬止まる
        const float passed = saturate(1.0f + gParryAge / max(gParryLead, 1.0e-4f));
        const float run = 1.0f - pow(1.0f - saturate(passed * 1.9f), 3.0f);
        const float3 outline = ParryOutline(uv, world, depth);
        const float radius = 1.9f * run * lerp(0.4f, 1.0f, saturate(gParrySize)) + 0.05f;
        const float circle = ParryMagicCircle(meters / radius, gParryAge * 5.0f) * radius;
        float3 night = lerp(kParryNight + dot(color, kLuminance) * 0.012f, float3(0.012f, 0.010f, 0.008f), figure);
        night += kParryGold * (ParryLine(circle, 0.014f, pixel) * 1.2f + exp(-circle / 0.06f) * 0.10f) * step(r, radius * 1.1f) * (1.0f - 0.7f * figure);
        return night + kParryWhite * outline.x + kParryGold * (outline.y * 0.9f + outline.z * 0.42f);
    }

    const float life = saturate(gParryAge / max(gParrySec, 1.0e-4f));
    const float3 tint = gParryEarly > 0.5f ? kParryEarly : kParryGold;
    const float3 outline = gParryOutline > 0.0f ? ParryOutline(uv, world, depth) : 0.0f;
    // 体の上と、輪郭のすぐ外は光を引く。まわりが眩しいほど、体を濃い色で残す
    const float keep = (1.0f - 0.94f * figure) * (1.0f - 0.70f * saturate(outline.y) * (1.0f - figure));
    // 画面全体の白い金は、大きい相手ほど強い。小さい相手と、連続の途中はほぼ出さない
    const float heavy = saturate(gParrySize * 2.0f - 0.8f);
    const float glare = exp(-gParryAge * 8.0f) * heavy;
    const float3 deep = max(lerp(dot(color, kLuminance).xxx, color, 1.7f), 0.0f) * 0.45f;
    color = lerp(color, deep, glare * figure);
    // はじけた瞬間だけ、画面の全部が白い金に近づく
    color = lerp(color, kParryFlash, saturate(0.55f * exp(-gParryAge * 40.0f - max(abs(meters.x), abs(meters.y)) * 0.10f) * gParrySize) * keep * heavy);

    const float hit = exp(-gParryAge * 13.0f);
    color += (kParryWhite * exp(-r * r / (0.16f * gParrySize + 0.03f)) + tint * 0.40f * exp(-r / (0.55f * gParrySize + 0.08f))) * hit * keep;
    // ザコは世界を落とさないぶん、当たった所を白く硬く光らせて、細い輪を一気に走らせる
    const float light = (1.0f - saturate(gParrySize * 2.0f - 0.8f)) * (1.0f - step(0.5f, gParryEarly));
    if (light > 0.0f)
    {
        const float snap = abs(r - kSnapReach * (1.0f - exp(-gParryAge * 18.0f)));
        color += (kParryWhite * exp(-r * r / kSnapCore) * exp(-gParryAge * 11.0f) * 2.4f * (1.0f - 0.85f * figure)
            + (kParryWhite * ParryLine(snap, 0.035f, pixel) + tint * exp(-snap / 0.10f) * 0.3f) * exp(-gParryAge * 9.0f) * keep) * light;
        // 当たった所から弾ける短い火花。長さは1本ずつ変える
        const float turn = atan2(meters.y, meters.x) / kTwoPi * kSparks + gParrySeed;
        const float length01 = 0.45f + 0.55f * ParryHash(float2(floor(turn), 9.0f));
        const float tip = kSparkReach * length01 * (1.0f - exp(-gParryAge * 24.0f));
        const float across = abs(frac(turn) - 0.5f) * kTwoPi / kSparks * r;
        color += kParryWhite * ParryLine(across, 0.028f * saturate(1.0f - r / max(tip, 1.0e-4f)), pixel)
            * step(tip * 0.35f, r) * step(r, tip) * exp(-gParryAge * 10.0f) * 1.6f * keep * light;
    }
    // 当たった点に立つ魔法陣。開ききって、薄れながら回る
    // ザコは立つ魔法陣と輪を一回り小さく。密着した自機と敵に線が重なる
    const float tight = 1.0f - kSnapShrink * light;
    const float radius = (0.2f + 4.7f * gParrySize * (1.0f - exp(-gParryAge * 15.0f)) + 0.5f * gParryAge) * tight;
    const float show = 1.0f - smoothstep(0.22f, 0.62f, life);
    if (show > 0.0f && r < radius * 1.12f)
    {
        const float circle = ParryMagicCircle(meters / radius, 0.5f + gParryAge * 1.5f) * radius;
        const float3 main = lerp(kParryWhite, tint, saturate(life * 3.0f));
        color += (main * ParryLine(circle, 0.017f * (0.5f + 0.5f * gParrySize), pixel) + tint * 0.16f * exp(-circle / 0.07f)) * show * keep * smoothstep(0.10f, 0.75f, r / radius);
    }
    // 光の輪が、続けて広がる
    for (int i = 0; i < kParryRings; ++i)
    {
        const float started = gParryAge - 0.045f * i;
        if (started > 0.0f)
        {
            const float ring = (12.5f - 2.5f * i) * gParrySize * (1.0f - exp(-started * 7.0f)) * tight;
            const float aside = abs(r - ring);
            const float fade = exp(-started * 8.5f);
            color += (kParryWhite * ParryLine(aside, 0.045f * gParrySize, pixel) + tint * exp(-aside / (0.16f * gParrySize + 0.02f)) * 0.28f) * fade * keep;
        }
    }
    // 足元の大きい魔法陣。弾いた場所に残って、平らな床を滑って開く
    const float2 onFloor = world.xz - gParryFeet.xz;
    const float open = gParryReach * (1.0f - exp(-gParryAge * 13.0f)) + 0.1f;
    const float on = step(depth, 0.99999f) * (1.0f - figure) * step(abs(world.y - gParryFeet.y), kFloorSkip) * step(length(onFloor), open * 1.12f);
    if (on > 0.0f)
    {
        const float range = length(world - gCameraPosition);
        const float foot = range * range * gInvTextureSize.y * 0.9f / max(gCameraPosition.y - world.y, 0.3f);
        const float circle = ParryMagicCircle(onFloor / open, -gParryAge * 0.55f) * open;
        const float fade = 1.0f - smoothstep(0.5f, 1.0f, life);
        // 光の波が、模様の上を何度も外へ走る
        const float chase = pow(saturate(0.5f + 0.5f * cos((length(onFloor) - gParryAge * 20.0f) * 0.9f)), 6.0f);
        color += (lerp(kParryWhite, tint, saturate(0.5f + life * 3.0f)) * ParryLine(circle, 0.034f * (0.4f + 0.6f * gParrySize), foot * 0.5f) + tint * 0.12f * exp(-circle / 0.10f))
            * (0.75f + 1.1f * chase) * fade * on * (gParryEarly > 0.5f ? 0.5f : 1.0f);
    }

    color += (kParryWhite * outline.x * 0.9f + kParryGold * outline.y * 0.5f * (1.0f - glare)) * gParryOutline;
    if (gParryBody > 0.0f && enemy > 0.0f)
    {
        // 反撃まで、敵の体に魔法陣の跡が残る
        const float2 offset = (p - gContact) / max(gContactScale, 1.0e-4f);
        const float shape = ParryMagicCircle(offset / 0.95f, gParrySeed) * 0.95f;
        const float mark = ParryLine(shape, 0.013f, pixel) * (1.0f - smoothstep(0.75f, 1.05f, length(offset)));
        color = lerp(color, kParryGold * 1.15f, saturate(mark * gParryBody * enemy));
    }
    return color;
}
