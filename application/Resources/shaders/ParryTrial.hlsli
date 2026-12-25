// PARRY_LOOK_TRIAL パリィの試作の、画面に重ねる光。SuccessLook.PS.hlsl から使う
#include "ParryTrialShapes.hlsli"

static const float kTrialCell = 0.42f;      // 衝撃波の升（m）
static const float3 kTrialFlash = float3(1.05f, 0.66f, 0.15f);
static const float3 kTrialNight = float3(0.0035f, 0.0045f, 0.0105f);
static const int kTraces = 22;
static const int kTraceSteps = 5;

float TrialRandom(float n)
{
    return frac(sin(n * 78.233f + gTrialSeed * 5.31f) * 43758.5453f);
}

/** 弾けた衝撃の先頭（m）。一気に出て、外で遅くなる */
float TrialFront(float speed, float reach)
{
    return reach * (1.0f - exp(-max(gTrialAge, 0.0f) * speed));
}

/** 案A: 衝撃の先頭が通る所だけ、絵が四角くずれる */
float2 TrialWarp(float2 p)
{
    if (abs(gTrial - 1.0f) > 0.5f || gTrialAge < 0.0f || gTrialAge > 0.16f)
    {
        return p;
    }
    const float2 meters = (p - gBurst) / max(gBurstScale, 1.0e-4f);
    const float2 cell = floor(meters / (kTrialCell * float2(3.0f, 1.0f)));
    const float2 middle = abs((cell + 0.5f) * kTrialCell * float2(3.0f, 1.0f));
    const float away = max(middle.x, middle.y) - TrialFront(11.0f, 13.0f) * gTrialSize;
    const float band = exp(-abs(away) * 0.9f) * step(0.45f, TrialRandom(cell.x * 7.1f + cell.y * 13.7f));
    return p + float2((TrialRandom(cell.y * 3.3f + cell.x) - 0.5f) * 0.085f * gTrialSize * band * (1.0f - gTrialAge / 0.16f), 0.0f);
}

float TrialFigure(float3 world, float depth)
{
    const float height = world.y - gPlayerPosition.y;
    const float player = step(length(world.xz - gPlayerPosition.xz), kPlayerRadius * 0.9f) * step(kFloorSkip, height) * step(height, kPlayerHeight);
    return max(player, BodyMask(world)) * step(depth, 0.99999f);
}

/** 体の輪郭。x: 線 y: まわりの光 z: 体の中の折れ目 */
float3 TrialOutline(float2 uv, float3 world, float depth)
{
    const float2 pixel = gInvTextureSize * max(1.0f / (gInvTextureSize.y * kBaseHeight), 1.0f);
    const float self = TrialFigure(world, depth);
    const float range = length(world - gCameraPosition);
    float near = 0.0f;
    float wide = 0.0f;
    float bend = 0.0f;
    float opposite[2] = { 0.0f, 0.0f };
    for (int i = 0; i < 4; ++i)
    {
        const float2 way = i < 2 ? float2(i == 0 ? 1.0f : -1.0f, 0.0f) : float2(0.0f, i == 2 ? 1.0f : -1.0f);
        float d;
        const float3 at = WorldAt(uv + way * pixel * 1.7f, d);
        near = max(near, abs(TrialFigure(at, d) - self));
        opposite[i / 2] += length(at - gCameraPosition);
        const float2 slant = float2(way.x - way.y, way.x + way.y) * 0.7071f;
        const float3 far = WorldAt(uv + slant * pixel * 5.5f, d);
        wide += abs(TrialFigure(far, d) - self) * 0.25f;
    }
    bend = max(abs(opposite[0] - 2.0f * range), abs(opposite[1] - 2.0f * range)) / max(range, 1.0f);
    return float3(near, wide, smoothstep(0.012f, 0.03f, bend) * self);
}

/** 当たった点から外へ走る、直角に折れる回路の線。x: 芯 y: 脇の細い線 z: まわりの光 w: 先頭の四角 */
float4 TrialTraces(float2 m, float reach, float head01, float tail01)
{
    const float thin = 0.6f + 0.4f * gTrialSize;
    float best = 1.0e3f;
    float hair = 1.0e3f;
    float bestAt = 0.0f;
    float spot = 1.0e3f;
    float pads = 1.0e3f;
    for (int i = 0; i < kTraces; ++i)
    {
        const float angle = ((float)i + 0.65f * (TrialRandom(i * 3.1f) - 0.5f)) / kTraces * kTwoPi;
        const float2 way = float2(cos(angle), sin(angle));
        const float2 total = way * reach * (0.5f + 0.5f * TrialRandom(i + 21.0f));
        // 長く進む向きから始めて、交互に折れる。割合は揃えない
        const bool sideways = abs(total.x) > abs(total.y);
        const float a = 0.22f + 0.24f * TrialRandom(i + 5.0f);
        const float b = 0.30f + 0.40f * TrialRandom(i + 9.0f);
        const float c = 0.28f + 0.2f * TrialRandom(i + 13.0f);
        const float share[kTraceSteps] = { a, b, c, 1.0f - b, 1.0f - a - c };
        const float whole = abs(total.x) + abs(total.y);
        const float head = whole * head01;
        const float tail = whole * tail01;
        float2 from = way * 0.18f;
        float passed = 0.0f;
        for (int k = 0; k < kTraceSteps; ++k)
        {
            const bool alongX = (k % 2 == 0) == sideways;
            const float2 move = alongX ? float2(total.x * share[k], 0.0f) : float2(0.0f, total.y * share[k]);
            const float size = abs(move.x) + abs(move.y);
            const float start = clamp(tail - passed, 0.0f, size);
            const float end = clamp(head - passed, 0.0f, size);
            if (end > start)
            {
                const float2 p0 = from + move * (start / max(size, 1.0e-4f));
                const float2 p1 = from + move * (end / max(size, 1.0e-4f));
                const float2 q = abs(m - (p0 + p1) * 0.5f) - abs(p1 - p0) * 0.5f;
                // 3本に1本だけ太い束。残りは細い1本で、奥にあるように見せる
                const float away = max(max(q.x, q.y), 0.0f);
                const float2 step01 = (m - from) * (alongX ? float2(1.0f, 0.0f) : float2(0.0f, 1.0f));
                bestAt = away < min(best, hair) ? passed + abs(step01.x + step01.y) + i * 1.7f : bestAt;
                best = min(best, i % 3 == 0 ? away : 1.0e3f);
                hair = min(hair, i % 3 == 0 ? 1.0e3f : away);
                if (end < size || k == kTraceSteps - 1)
                {
                    const float2 tip = abs(m - p1);
                    const float square = max(tip.x, tip.y) + (i % 3 == 0 ? 0.0f : 0.045f);
                    spot = min(spot, square);
                    pads = min(pads, head01 >= 1.0f ? abs(square - 0.17f) : 1.0e3f);
                }
            }
            passed += size;
            from += move;
        }
    }
    const float pixel = gInvTextureSize.y / max(gBurstScale, 1.0e-4f);
    const float core = max(TrialLine(best, 0.026f * thin, pixel), TrialLine(hair, 0.011f * thin, pixel) * 0.8f)
        * (0.55f + 1.6f * smoothstep(0.62f, 0.95f, frac(bestAt / 3.2f - gTrialAge * 6.5f))); // 光の粒が外へ流れ続ける
    const float side = max(TrialLine(abs(best - 0.13f * thin), 0.007f, pixel), TrialLine(pads, 0.022f, pixel));
    return float4(core, side, max(exp(-best / (0.10f * thin)), 0.5f * exp(-hair / (0.05f * thin))), TrialLine(spot, 0.075f * thin, pixel));
}

/** 四角い衝撃波。升ごとに灯って消える。x: 塗り y: 枠 */
float2 TrialShock(float2 m)
{
    const float2 cell = floor(m / kTrialCell);
    const float2 inside = abs(frac(m / kTrialCell) - 0.5f) * 2.0f;
    const float2 middle = abs((cell + 0.5f) * kTrialCell);
    const float away = max(middle.x, middle.y);
    const float front = TrialFront(9.0f, 12.0f) * gTrialSize + 0.3f;
    const float chance = TrialHash(cell + floor(gTrialSeed * 17.0f));
    const float behind = front - away;
    const float lit = step(0.0f, behind) * exp(-behind * (1.6f + 2.2f * chance) / (0.35f + 0.65f * gTrialSize));
    const float block = max(inside.x, inside.y);
    return float2(step(block, 0.86f) * step(0.38f, chance), step(0.80f, block) * step(block, 0.92f)) * lit;
}

float3 TrialColor(float3 color, float2 uv, float2 p, float3 world, float depth, float player, float enemy)
{
    if (gTrial < 0.5f)
    {
        return color;
    }
    const float2 meters = (p - gBurst) / max(gBurstScale, 1.0e-4f);
    const float pixel = gInvTextureSize.y / max(gBurstScale, 1.0e-4f);
    const float figure = TrialFigure(world, depth);
    const float keep = 1.0f - 0.86f * figure;
    const float cyber = step(abs(gTrial - 1.0f), 0.5f);
    const float height = world.y - gPlayerPosition.y;
    const float2 onFloor = world.xz - gPlayerPosition.xz;
    const float sky = step(0.99999f, depth);
    const float3 tint = gTrialEarly > 0.5f ? lerp(kTrialGold, float3(1.9f, 1.8f, 1.55f), 0.7f) : kTrialGold;

    if (gTrialAge < 0.0f)
    {
        // 世界が落ちて、3人の輪郭だけが光る。その間に回路（案B は魔法陣）が一気に走って、一瞬止まる
        const float passed = saturate(1.0f + gTrialAge / max(gTrialLead, 1.0e-4f));
        const float run = 1.0f - pow(1.0f - saturate(passed * 1.9f), 3.0f);
        const float3 outline = TrialOutline(uv, world, depth);
        float3 night = kTrialNight + dot(color, kLuminance) * 0.012f;
        night = lerp(night, float3(0.012f, 0.010f, 0.008f), figure);
        if (cyber > 0.5f)
        {
            const float4 traces = TrialTraces(meters, gTrialReach * 0.62f, run, 0.0f);
            night += (kTrialGold * (traces.x * 1.1f + traces.y * 0.5f + traces.z * traces.z * 0.10f) + kTrialWhite * traces.w) * (1.0f - figure);
        }
        else
        {
            const float radius = 1.9f * run + 0.05f;
            const float circle = TrialMagicCircle(meters / radius, gTrialAge * 5.0f) * radius;
            night += kTrialGold * (TrialLine(circle, 0.014f, pixel) * 1.2f + exp(-circle / 0.06f) * 0.10f) * step(length(meters), radius * 1.1f) * (1.0f - 0.7f * figure);
        }
        night += kTrialWhite * outline.x + kTrialGold * (outline.y * 0.9f + outline.z * 0.42f);
        return night;
    }

    const float life = saturate(gTrialAge / max(gTrialSec, 1.0e-4f));
    const float left = 1.0f - life;
    const float hit = exp(-gTrialAge * 13.0f);
    // はじけた瞬間だけ、画面の全部が白い金に近づく
    color = lerp(color, kTrialFlash, saturate(0.55f * exp(-gTrialAge * 40.0f - max(abs(meters.x), abs(meters.y)) * 0.10f) * gTrialSize) * keep * step(0.9f, gTrialSize));

    if (cyber > 0.5f)
    {
        const float2 shock = TrialShock(meters);
        color += (kTrialGold * 0.62f * shock.x + kTrialWhite * 0.40f * shock.y) * keep * (0.25f + 0.75f * left);
        const float core = max(abs(meters.x), abs(meters.y));
        color += (kTrialWhite * exp(-core * core / (0.26f * gTrialSize + 0.03f)) + tint * 0.65f * exp(-core / (0.8f * gTrialSize + 0.08f))) * hit * keep;
        // 根元から順に抜けていく
        const float run = 1.0f - pow(1.0f - saturate(gTrialAge / 0.09f + 0.35f), 3.0f);
        const float gone = saturate((life - 0.38f) / 0.62f);
        const float4 traces = TrialTraces(meters, gTrialReach, run, gone * gone);
        const float3 main = lerp(kTrialWhite, tint, saturate(life * 2.0f));
        color += (main * traces.x + tint * traces.y * 0.9f + tint * traces.z * traces.z * 0.34f + kTrialWhite * traces.w * 1.2f) * keep * (0.35f + 0.65f * left);
        color += kTrialCyan * traces.y * keep * step(0.72f, TrialHash(floor(meters / 1.7f) + 11.0f)) * 0.8f * left;
        // 自機の足元に、お供の魔法陣が小さく開く
        const float mark = length(onFloor);
        if (abs(height) < kFloorSkip && mark < 1.5f && gTrialSize > 0.9f)
        {
            const float circle = TrialMagicCircle(onFloor / 1.4f, gTrialAge) * 1.4f;
            color += kTrialGold * (TrialLine(circle, 0.018f, 0.006f) * 1.1f + 0.08f * exp(-circle / 0.05f)) * (1.0f - smoothstep(0.6f, 1.0f, life));
        }
        // 床の回路が、遠くまで順に灯る
        const float away = max(abs(onFloor.x), abs(onFloor.y));
        const float floorOn = step(abs(height), kFloorSkip) * (1.0f - sky);
        if (floorOn > 0.0f)
        {
            const float behind = TrialFront(5.0f, 30.0f) * gTrialSize - away;
            const float range = length(world - gCameraPosition);
            const float foot = range * range * gInvTextureSize.y * 0.9f / max(gCameraPosition.y - world.y, 0.3f) / 1.15f;
            const float circuit = TrialCircuit(world.xz / 1.15f);
            // 先頭が走った後も、光の波が3本追いかける
            const float chase = pow(saturate(0.5f + 0.5f * cos((away - gTrialAge * 26.0f) * 0.9f)), 6.0f);
            const float wave = step(0.0f, behind) * (exp(-behind * 0.24f) + 0.30f + 1.1f * chase * exp(-away * 0.05f)) * (1.0f - smoothstep(0.55f, 1.0f, life));
            color += (kTrialGold * TrialLine(circuit, 0.026f, foot * 0.5f) * 1.3f + kTrialGold * 0.13f * exp(-circuit / 0.10f)) * wave * floorOn;
        }
    }
    else
    {
        const float r = length(meters);
        color += (kTrialWhite * exp(-r * r / (0.16f * gTrialSize + 0.03f)) + tint * 0.40f * exp(-r / (0.55f * gTrialSize + 0.08f))) * hit * keep;
        // 当たった点に立つ魔法陣。開ききって、薄れながら回る
        const float radius = 0.2f + 4.7f * gTrialSize * (1.0f - exp(-gTrialAge * 15.0f)) + 0.5f * gTrialAge;
        const float show = 1.0f - smoothstep(0.22f, 0.62f, life);
        if (show > 0.0f && r < radius * 1.12f)
        {
            const float circle = TrialMagicCircle(meters / radius, 0.5f + gTrialAge * 1.5f) * radius;
            const float3 main = lerp(kTrialWhite, tint, saturate(life * 3.0f));
            color += (main * TrialLine(circle, 0.017f * (0.5f + 0.5f * gTrialSize), pixel) + tint * 0.16f * exp(-circle / 0.07f)) * show * keep * smoothstep(0.10f, 0.75f, r / radius);
        }
        // 光の輪が、続けて3つ広がる
        for (int i = 0; i < 3; ++i)
        {
            const float started = gTrialAge - 0.045f * i;
            if (started > 0.0f)
            {
                const float ring = (12.5f - 2.5f * i) * gTrialSize * (1.0f - exp(-started * 7.0f));
                const float aside = abs(r - ring);
                const float fade = exp(-started * 8.5f);
                color += (kTrialWhite * TrialLine(aside, 0.045f * gTrialSize, pixel) + tint * exp(-aside / (0.16f * gTrialSize + 0.02f)) * 0.28f) * fade * keep;
            }
        }
        // 足元の大きい魔法陣。平らな床を滑って開く
        {
            const float open = gTrialReach * (1.0f - exp(-gTrialAge * 13.0f)) + 0.1f;
            const float2 q = onFloor / open;
            const float on = (1.0f - sky) * (1.0f - figure) * step(abs(height), kFloorSkip) * step(length(q), 1.12f);
            if (on > 0.0f)
            {
                const float range = length(world - gCameraPosition);
                const float foot = range * range * gInvTextureSize.y * 0.9f / max(gCameraPosition.y - world.y, 0.3f);
                const float circle = TrialMagicCircle(q, -gTrialAge * 0.55f) * open;
                const float fade = 1.0f - smoothstep(0.5f, 1.0f, life);
                // 光の波が、模様の上を何度も外へ走る
                const float chase = pow(saturate(0.5f + 0.5f * cos((length(onFloor) - gTrialAge * 20.0f) * 0.9f)), 6.0f);
                color += (lerp(kTrialWhite, tint, saturate(0.5f + life * 3.0f)) * TrialLine(circle, 0.034f * (0.4f + 0.6f * gTrialSize), foot * 0.5f) + tint * 0.12f * exp(-circle / 0.10f)) * (0.75f + 1.1f * chase) * fade * on * (gTrialEarly > 0.5f ? 0.5f : 1.0f);
            }
        }
    }

    if (gTrialOutline > 0.0f)
    {
        const float3 outline = TrialOutline(uv, world, depth);
        color += (kTrialWhite * outline.x * 0.9f + kTrialGold * outline.y * 0.5f) * gTrialOutline;
    }
    if (gTrialBody > 0.0f && enemy > 0.0f)
    {
        // 反撃まで、敵の体に跡が残る。折れ線ではなく、回路か花の形
        const float2 offset = (p - gContact) / max(gContactScale, 1.0e-4f);
        const float3 near = float3(offset, length(offset));
        const float shape = cyber > 0.5f ? TrialCircuit(offset / 0.34f + 0.5f) * 0.34f : TrialMagicCircle(offset / 0.95f, gTrialSeed) * 0.95f;
        const float mark = TrialLine(shape, 0.013f, pixel) * (1.0f - smoothstep(0.75f, 1.05f, near.z));
        color = lerp(color, kTrialGold * 1.15f, saturate(mark * gTrialBody * enemy));
    }
    return color;
}
