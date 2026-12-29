// パリィと回避に成功した瞬間の、サイバー空間と世界の割れ・金の魔法陣・反撃の斬り
Texture2D<float4> gFrame : register(t0);
Texture2D<float> gDepth : register(t1);
SamplerState gSampler : register(s0);

// C++ 側の LookConstants と一致させること
cbuffer LookConstants : register(b0)
{
    row_major float4x4 gInvViewProjection;
    float3 gPlayerPosition; // 足元
    float gCyber;           // サイバー空間の濃さ
    float3 gEnemyPosition;  // 体の中心
    float gEnemyRadius;
    float3 gCameraPosition;
    float gTime;            // サイバー空間に入ってからの時間
    float3 gCompanionPosition;
    float gCompanionRadius; // 0 ならお供はいない
    float2 gContact;        // 当たった点（横はアスペクト比を掛けた座標）
    float gContactScale;    // 1m が画面の高さのどれだけか
    float gDark;            // 金だけ残して暗くする濃さ
    float2 gSlashDirection;
    float gSlashLength;     // 斬りの半分の長さ（m）
    float gSlashWidth;      // 斬りの太さ（m）。0 なら出さない
    float gPop;             // 色が戻った瞬間の鮮やかさ
    float gEdgeChroma;      // 画面の端の色ずれ
    float gAspect;
    float gCyberOutside;    // 開いている途中のゲートの、外側の濃さ
    float gGateRadius;      // ゲートの半径（m）。負なら開ききっている
    float gRingHeight;      // 自機を通り抜ける輪（m）
    float gRingRadius;
    float gRingGlow;
    float gGridCell;        // 床の格子の升（m）
    float gGridGlow;
    float2 gCutDirection;   // 世界を斬る線の向き
    float gCutSweep;        // 線が走った割合。負なら斬っていない
    float gCutOpen;         // 上下が離れた量（画面の高さが 1）
    float gCutSlide;
    float gCutTurn;
    float gCutGlow;
    float gOutline;
    float2 gInvTextureSize;
    float gBodyCount;
    float gVignette;        // サイバー空間の端を暗くする濃さ
    float gZoom;            // 画面が寄る割合
    float gCutFlash;        // 斬った瞬間の、当たった所の白い光
    float gCutReveal;       // すき間から見える元の世界を明るくする割合
    float gCutLife;         // 1 ならお供の力で割れた（緑と暖かい白）
    float2 gBurst;          // パリィがはじける中心
    float gBurstScale;      // 1m が画面の高さのどれだけか
    float gParryZoom;       // 暗転からはじけるまで、当たった点へ寄る割合
    float2 gCutOrigin;      // 割れる線が通る点
    float gParry;           // 1 ならパリィの魔法陣を出す
    float gParryAge;        // はじけてからの秒。負なら暗転の間
    float gParryLead;       // 暗転の長さ
    float gParrySize;       // 完璧を 1 とした大きさ
    float gParryReach;      // 足元の魔法陣の半径（m）
    float gParrySec;        // 消えるまでの秒
    float gParrySeed;
    float gParryOutline;    // 体の輪郭の濃さ
    float3 gParryFeet;      // 弾いた時の自機の足元
    float gParryBody;       // 敵の体に残る魔法陣の濃さ
    float gParryEarly;      // 1 なら早めのパリィ
    float gGuard;           // 回避の後に自機の形を浮かせる度合い
    float2 gPadding;
    float4 gBodies[16];     // xyz: 敵の体の中心 w: 半径
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

static const float3 kLuminance = float3(0.2126f, 0.7152f, 0.0722f);
static const float3 kSlashCore = float3(9.0f, 11.0f, 12.0f);
static const float3 kSlashRim = float3(0.5f, 3.6f, 5.2f);
static const float kTwoPi = 6.2831853f;
// 自機とみなす筒の半径と高さ（m）
static const float kPlayerRadius = 0.95f;
static const float kPlayerHeight = 2.5f;
static const float kFloorSkip = 0.07f;
// 回避の後に自機を浮かせる時の、体の半径（m）と縁の太さ（高さ 1080 のときのピクセル）と体の色
static const float kSelfRadius = 0.75f;
static const float kRimPixels = 5.0f;
static const float3 kSelfTone = float3(0.20f, 0.62f, 0.85f);
// 弾いた直後の敵: 引く速さ（1秒あたり）、体に許す明るさ、縁の太さ（高さ 1080 のときのピクセル）
static const float kFoeFade = 4.0f;
static const float kFoeBright = 0.42f;
static const float kFoeRimPixels = 6.0f;
// サイバー空間の色。黒に近い紺と白だけで作る
static const float3 kCyberNavy = float3(0.0035f, 0.0075f, 0.022f);
static const float3 kCyberWhite = float3(0.80f, 0.92f, 1.10f);
static const float3 kCyberLine = float3(0.42f, 0.68f, 1.05f);
static const float3 kGateColor = float3(1.6f, 3.4f, 4.8f);
// 広がる輪の太さ（m と、半径に対する割合）、内側の輪の位置と濃さ、体の上で弱める割合
static const float2 kGateWidth = float2(0.06f, 0.012f);
static const float2 kGateInner = float2(0.72f, 0.5f);
static const float kGateClear = 0.85f;
static const float2 kRingNear = float2(1.5f, 5.0f); // 昇る輪を薄くし始める距離（m）
static const float kGateGlow = 1.25f; // 細くした分、線は強く
// 縁取りの太さ（高さ 1080 のときのピクセル）
static const float kOutlinePixels = 1.6f;
static const float kBaseHeight = 1080.0f;
// 床とみなす高さの幅（m）と、太い格子の間隔（升の数）
static const float kFloorBand = 0.3f;
static const float kMajorCells = 4.0f;
// 細い格子と太い格子の、明るさ
static const float2 kGridBrightness = float2(0.30f, 0.75f);
// 床を外へ流れる光の波。間隔（m）と速さ（波/秒）
static const float kPulseSpacing = 9.0f;
static const float kPulseSpeed = 0.9f;
static const float kGridFade = 0.022f; // 遠くの格子が薄れる速さ（1m あたり）
// 背景の線の明るさ。敵の縁取り（kBodyLine）より目立たせない
static const float kSceneLine = 0.32f;
static const float3 kBodyLine = float3(1.7f, 1.9f, 2.1f);
// 空を落ちるデータの筋。1ラジアンあたりの列の数、出す列の割合、明るさ
static const float kThreadColumns = 40.0f;
static const float kThreadRatio = 0.4f;
static const float kThreadGlow = 0.7f;
// 合図とみなす明るさ。たいまつはこれより暗い
static const float2 kCueBright = float2(1.4f, 2.2f);
// 敵の体とみなす筒。体の半径に対する割合
static const float kBodyWidth = 1.7f;
static const float kBodyTop = 2.6f;
// 金と赤の合図を残す範囲。敵の体の半径に対する割合と、自機からの距離（m）
static const float kCueReach = 2.2f;
static const float kCueNearPlayer = 3.0f;
// 斬った線の光の太さと、割れ口のぎざぎざ（画面の高さが 1）
static const float kCutWidth = 0.030f;
// 線が細くなる速さ。割れが見えてきたら、元の色を隠さないように引く
static const float kCutFade = 14.0f;
static const float kCutRim = 0.006f;
// 線と割れ口のまわりへ広がる青い光。色と、薄れる速さ
static const float3 kCutHaze = float3(0.10f, 0.75f, 1.30f);
static const float kLineHazeFade = 30.0f;
static const float kEdgeHazeFade = 28.0f;
static const float kEdgeHaze = 0.55f;
static const float kGapHaze = 0.2f; // すき間の側。元の色を隠さないように弱く
// 走る線の先端の光の玉と、当たった所の白い光
static const float kCutHead = 0.55f;
static const float kCutHeadFade = 15.0f;
static const float3 kCutFlashColor = float3(1.5f, 1.65f, 1.8f);
static const float kCutFlashFade = 5.5f;
static const float kCutShade = 0.75f; // 白い光の前で、敵を影にする濃さ
static const float kCutFlashAmount = 0.6f; // 画面が白く飛ばない濃さ
static const float kCutClear = 0.92f; // 斬った線の光を、敵と自機のまわりで弱める割合
// 線の光を避ける範囲。敵は体の半径に対する割合、自機は m（内側は全部引き、外側で元に戻る）
static const float2 kCutClearEnemy = float2(1.1f, 2.0f);
static const float2 kCutClearPlayer = float2(0.9f, 1.9f);
// 割れ口の青いもやは、開き始めたら引く。開いた量がここを超えた分で薄くする
static const float2 kCutHazeOut = float2(0.08f, 5.0f);
static const float kCutJag = 0.012f;
static const float kCutJagCell = 0.045f;

// お供の力で割れたときの色
static const float3 kLifeCore = float3(8.5f, 9.6f, 6.6f);
static const float3 kLifeRim = float3(1.1f, 4.6f, 0.9f);
static const float3 kLifeHaze = float3(0.28f, 1.05f, 0.26f);

float SegmentDistance(float2 p, float2 a, float2 b)
{
    const float2 ab = b - a;
    return length(p - a - ab * saturate(dot(p - a, ab) / max(dot(ab, ab), 1.0e-8f)));
}

float3 WorldAt(float2 uv, out float depth)
{
    depth = gDepth.Load(int3(clamp(uv, 0.0f, 0.9999f) / gInvTextureSize, 0));
    const float4 world = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), gInvViewProjection);
    return world.xyz / world.w;
}

/** 点から、カメラを通る視線までの距離。奥行きを持たない光が、どの体のものかを見る */
float RayDistance(float3 center, float3 ray)
{
    const float3 to = center - gCameraPosition;
    return length(to - ray * dot(to, ray));
}

/** 升目の線。遠くで細かくなりすぎたら消す */
float GridLine(float2 position, float2 pixel, float cell, float width)
{
    const float2 away = abs(frac(position / cell + 0.5f) - 0.5f) * cell;
    const float2 thick = max(pixel * width, 0.012f * width);
    const float2 lines = (1.0f - smoothstep(thick * 0.5f, thick * 1.5f, away)) * saturate(1.5f - pixel * 5.0f / cell);
    return max(lines.x, lines.y);
}

/** 色のある世界を、サイバー空間の見え方にする */
float3 CyberColor(float3 color, float2 uv, float3 world, float depth, float player, out float body)
{
    const float2 stepUv = gInvTextureSize * kOutlinePixels * max(1.0f / (gInvTextureSize.y * kBaseHeight), 1.0f);
    float ignored;
    const float3 left = WorldAt(uv - float2(stepUv.x, 0.0f), ignored);
    const float3 right = WorldAt(uv + float2(stepUv.x, 0.0f), ignored);
    const float3 up = WorldAt(uv - float2(0.0f, stepUv.y), ignored);
    const float3 down = WorldAt(uv + float2(0.0f, stepUv.y), ignored);
    const float3 toWorld = world - gCameraPosition;
    const float range = length(toWorld);
    const float3 ray = toWorld / max(range, 1.0e-4f);

    // 奥行きの折れ目だけを線にする。平らな床や壁は、差が打ち消し合って出ない
    const float bendX = abs(length(left - gCameraPosition) + length(right - gCameraPosition) - 2.0f * range);
    const float bendY = abs(length(up - gCameraPosition) + length(down - gCameraPosition) - 2.0f * range);
    const float edge = smoothstep(0.012f, 0.05f, max(bendX, bendY) / max(range, 1.0f));

    body = 0.0f;
    float cueNear = 1.0f - smoothstep(kCueNearPlayer * 0.7f, kCueNearPlayer, RayDistance(gPlayerPosition + float3(0.0f, 1.0f, 0.0f), ray));
    const int count = (int)gBodyCount;
    for (int i = 0; i < count; ++i)
    {
        const float3 center = gBodies[i].xyz;
        const float radius = gBodies[i].w;
        const float inside = step(length(world.xz - center.xz), radius * kBodyWidth) * step(kFloorSkip, world.y - gPlayerPosition.y) * step(world.y, center.y + radius * kBodyTop);
        body = max(body, inside);
        cueNear = max(cueNear, 1.0f - smoothstep(radius * kCueReach * 0.8f, radius * kCueReach, RayDistance(center, ray)));
    }

    const float companionGlow = gCompanionRadius > 0.0f ? 1.0f - smoothstep(gCompanionRadius, gCompanionRadius * 1.4f, RayDistance(gCompanionPosition, ray)) : 0.0f;
    const float luminance = dot(color, kLuminance);
    const float shade = saturate(luminance * 1.5f);
    float3 cyber = kCyberNavy + kCyberWhite * shade * shade * 0.5f;

    const float sky = step(0.99999f, depth);
    const float3 normal = normalize(cross(right - left, down - up) + float3(0.0f, 1.0e-6f, 0.0f));
    const float ground = step(abs(world.y - gPlayerPosition.y), kFloorBand) * step(0.8f, abs(normal.y)) * (1.0f - sky);
    const float2 pixel = (abs(right.xz - left.xz) + abs(down.xz - up.xz)) / (2.0f * kOutlinePixels);
    const float away = length(world.xz - gPlayerPosition.xz);
    // 床の格子。自機から外へ、光の波が流れる
    const float pulse = pow(saturate(1.0f - abs(frac(away / kPulseSpacing - gTime * kPulseSpeed) - 0.5f) * 2.0f), 6.0f);
    const float grid = GridLine(world.xz, pixel, gGridCell, 1.2f) * kGridBrightness.x + GridLine(world.xz, pixel, gGridCell * kMajorCells, 2.4f) * kGridBrightness.y;
    cyber += kCyberLine * grid * ground * gGridGlow * (0.75f + 1.9f * pulse) * exp(-away * kGridFade);
    // 背景は細い線だけ。敵より目立たせない
    cyber += kCyberLine * edge * kSceneLine * (1.0f - body) * (1.0f - sky);
    // 空には、縦に落ちるデータの筋
    const float column = floor(atan2(ray.x, ray.z) * kThreadColumns);
    const float fall = frac(ray.y * 1.4f + gTime * (0.25f + 0.5f * frac(sin(column * 12.99f) * 43758.5f)) + frac(sin(column * 78.23f) * 43758.5f));
    const float thread = step(abs(frac(atan2(ray.x, ray.z) * kThreadColumns) - 0.5f), 0.05f) * step(1.0f - kThreadRatio, frac(sin(column * 39.35f) * 43758.5f));
    cyber += kCyberLine * sky * thread * pow(fall, 5.0f) * kThreadGlow;

    // 敵は白い輪郭と、動きが読める明るさの体
    cyber = lerp(cyber, kCyberNavy * 3.0f + kCyberWhite * saturate(luminance * 2.0f) * 0.6f, body);
    cyber += kBodyLine * edge * body * gOutline;

    // 端を暗くして、真ん中の自機と敵へ目を集める。敵の体は読めるように暗くしない
    cyber *= 1.0f - gVignette * (1.0f - 0.7f * body) * smoothstep(0.18f, 0.68f, length(uv - 0.5f));

    // 金と赤の合図は、色ごと残す。背景のたいまつは合図より暗いので消える
    const float warm = saturate((color.r - max(color.b * 1.7f, 0.0f)) / max(color.r, 1.0e-4f) * 2.0f) * smoothstep(0.35f, 0.8f, color.r);
    const float onFloor = step(world.y - gPlayerPosition.y, kFloorSkip);
    const float cue = warm * max(cueNear * smoothstep(kCueBright.x, kCueBright.y, color.r), max(onFloor, companionGlow));
    // 自機の剣や残像の、青い光も残す
    const float glow = saturate(color.b * 0.9f - color.r * 2.0f - 0.7f);
    // 近くの敵の紫は残さない。自機とお供に紫は無い
    const float purple = saturate((min(color.r, color.b) - color.g * 1.35f) / max(color.b, 1.0e-4f) * 4.0f);
    const float companion = gCompanionRadius > 0.0f ? 1.0f - smoothstep(gCompanionRadius * 0.85f, gCompanionRadius, length(world - gCompanionPosition)) : 0.0f;
    return lerp(cyber, color, saturate(max(max(cue, glow * 0.8f), max(player, companion) * (1.0f - purple))));
}

/** 敵とお供の体なら 1。床と背景は 0 */
float BodyMask(float3 world)
{
    float mask = gCompanionRadius > 0.0f ? step(length(world - gCompanionPosition), gCompanionRadius) : 0.0f;
    const int count = (int)gBodyCount;
    for (int i = 0; i < count; ++i)
    {
        const float4 body = gBodies[i];
        mask = max(mask, step(length(world.xz - body.xz), body.w * kBodyWidth) * step(world.y, body.y + body.w * kBodyTop));
    }
    return mask * step(kFloorSkip, world.y - gPlayerPosition.y);
}

#include "ParryLook.hlsli"

/** その画素に自機の体が見えていれば 1 */
float PlayerMask(float2 uv)
{
    float depth;
    const float3 world = WorldAt(uv, depth);
    const float height = world.y - gPlayerPosition.y;
    return step(length(world.xz - gPlayerPosition.xz), kSelfRadius) * step(kFloorSkip, height) * step(height, kPlayerHeight) * step(depth, 0.99999f);
}

/** その画素に敵の体が見えていれば 1 */
float FoeMask(float2 uv)
{
    float depth;
    const float3 world = WorldAt(uv, depth);
    const float mine = step(length(world.xz - gPlayerPosition.xz), kSelfRadius);
    const float friendly = gCompanionRadius > 0.0f ? step(length(world - gCompanionPosition), gCompanionRadius) : 0.0f;
    return BodyMask(world) * (1.0f - max(mine, friendly)) * step(depth, 0.99999f);
}

float4 main(PixelInput input) : SV_TARGET
{
    float2 p = (float2(input.texcoord.x * gAspect, input.texcoord.y) - float2(gAspect * 0.5f, 0.5f)) / (1.0f + gZoom) + float2(gAspect * 0.5f, 0.5f);
    // パリィの暗転の間は、当たった点へ大きく寄る
    p = gBurst + (p - gBurst) / (1.0f + gParryZoom);

    // 割れた上下は、絵ごとずれる。source はそこに見えている絵の元の位置、すき間なら元の色の世界
    const float2 center = gCutOrigin;
    const float3 cutCore = lerp(kSlashCore, kLifeCore, gCutLife);
    const float3 cutRim = lerp(kSlashRim, kLifeRim, gCutLife);
    const float3 cutHaze = lerp(kCutHaze, kLifeHaze, gCutLife);
    const float2 cutUp = float2(gCutDirection.y, -gCutDirection.x);
    float2 source = p;
    float inPiece = 1.0f;
    float cutEdge = 1.0f;
    float cutNear = 1.0f; // 割れ口までの近さ。すき間の側も含む
    if (gCutSweep >= 0.0f)
    {
        inPiece = 0.0f;
        for (int side = -1; side <= 1; side += 2)
        {
            const float2 moved = p - center - (cutUp * gCutOpen + gCutDirection * gCutSlide) * side;
            float turnSin, turnCos;
            sincos(gCutTurn * side, turnSin, turnCos);
            const float2 local = float2(moved.x * turnCos - moved.y * turnSin, moved.x * turnSin + moved.y * turnCos);
            const float along = dot(local, gCutDirection);
            const float jag = (frac(sin(floor(along / kCutJagCell) * 91.7f) * 43758.5f) - 0.5f) * kCutJag;
            const float inside = (dot(local, cutUp) - jag) * side;
            cutNear = min(cutNear, abs(inside));
            // 鏡のように折り返して、ずれた分の端を空けない
            float2 at = local + center;
            at.x = gAspect - abs(gAspect - abs(at.x));
            at.y = 1.0f - abs(1.0f - abs(at.y));
            if (inside >= 0.0f && at.y >= 0.0f && at.y <= 1.0f)
            {
                source = at;
                inPiece = 1.0f;
                cutEdge = inside;
            }
        }
    }
    const float2 uv = float2(source.x / gAspect, source.y);
    const float2 middle = uv - 0.5f;

    // 色ずれは画面の端だけ。真ん中の敵と自機はくっきり残す
    const float2 shift = middle * gEdgeChroma * smoothstep(0.32f, 0.72f, length(middle));
    float3 color = gFrame.SampleLevel(gSampler, uv, 0).rgb;
    color.r = gFrame.SampleLevel(gSampler, uv + shift, 0).r;
    color.b = gFrame.SampleLevel(gSampler, uv - shift, 0).b;

    float depth;
    const float3 world = WorldAt(uv, depth);
    const float height = world.y - gPlayerPosition.y;
    const float player = (1.0f - smoothstep(kPlayerRadius * 0.8f, kPlayerRadius, length(world.xz - gPlayerPosition.xz)))
        * step(kFloorSkip, height) * (1.0f - smoothstep(kPlayerHeight * 0.9f, kPlayerHeight, height));
    const float enemy = (1.0f - smoothstep(gEnemyRadius * 0.85f, gEnemyRadius, length(world - gEnemyPosition))) * step(kFloorSkip, world.y) * (1.0f - player);

    // ゲートの内側からサイバー空間に変わる
    float cyber = gCyber * inPiece;
    float front = 0.0f;
    float silhouette = 0.0f;
    if (gGateRadius >= 0.0f)
    {
        const float range = length(world - gPlayerPosition);
        const float ahead = range - gGateRadius;
        cyber = ahead < 0.0f ? cyber : gCyberOutside;
        // 中を抜いた細い輪を2本。面で光らせると、足元の自機と敵が読めなくなる
        const float width = kGateWidth.x + kGateWidth.y * gGateRadius;
        front = exp(-abs(ahead) / width) + kGateInner.y * exp(-abs(range - gGateRadius * kGateInner.x) / (width * 0.5f));
        front *= 1.0f - kGateClear * max(player, BodyMask(world));
    }
    if (cyber > 0.0f)
    {
        color = lerp(color, CyberColor(color, uv, world, depth, player, silhouette), cyber);
    }
    color += kGateColor * front * kGateGlow;

    // 足元から昇って、自機を通り抜ける光の輪。体の後ろは隠す
    if (gRingGlow > 0.0f)
    {
        const float3 toWorld = world - gCameraPosition;
        const float range = length(toWorld);
        const float3 ray = toWorld / max(range, 1.0e-4f);
        const float reach = (gPlayerPosition.y + gRingHeight - gCameraPosition.y) / (abs(ray.y) > 1.0e-4f ? ray.y : 1.0e-4f);
        if (reach > 0.0f && reach < range + 0.05f)
        {
            const float radius = length(gCameraPosition.xz + ray.xz * reach - gPlayerPosition.xz);
            const float glowLine = exp(-abs(radius - gRingRadius) / 0.035f) * 1.6f + exp(-abs(radius - gRingRadius) / 0.16f) * 0.35f;
            // カメラの目の前を通る時は薄く。帯になって画面を横切る
            color += kGateColor * gRingGlow * (glowLine + 0.05f * step(radius, gRingRadius)) * smoothstep(kRingNear.x, kRingNear.y, reach);
        }
        // 輪が通っている高さの体が光る
        color += kGateColor * gRingGlow * player * exp(-abs(height - gRingHeight) / 0.07f) * 0.8f;
    }

    const float luminance = dot(color, kLuminance);
    // 金の光だけを残して暗くする
    const float top = max(color.r, max(color.g, color.b));
    const float gold = saturate((min(color.r, color.g * 1.7f) - color.b * 1.5f) / max(top, 1.0e-4f) * 2.0f) * saturate(top * 1.5f);
    // 敵と自機は少し色を残す。真っ暗だと、のけぞる動きが読めない
    const float body = max(enemy, player);
    const float3 night = lerp(luminance.xxx * 0.13f, lerp(luminance.xxx, color, 0.6f) * 1.15f, body);
    color = lerp(color, night, gDark * (1.0f - gold));

    // 色が戻った一瞬だけ、少し鮮やかにする
    color = max(lerp(dot(color, kLuminance).xxx, color, 1.0f + 0.45f * gPop), 0.0f) * (1.0f + 0.22f * gPop);

    // 画面の上で自機と敵のまわりにいるか。斬った光はここを避ける
    float viewDepth;
    const float3 view = normalize(WorldAt(input.texcoord, viewDepth) - gCameraPosition);
    const float nearEnemy = 1.0f - smoothstep(gEnemyRadius * kCutClearEnemy.x, gEnemyRadius * kCutClearEnemy.y + 1.0e-4f, RayDistance(gEnemyPosition, view));
    const float nearPlayer = 1.0f - smoothstep(kCutClearPlayer.x, kCutClearPlayer.y, RayDistance(gPlayerPosition + float3(0.0f, 1.0f, 0.0f), view));

    // 当たった所から広がる白い光。暗い世界との差を一気につける
    // 敵は光らせずに影にして、形を残す
    const float flash = gCutFlash * exp(-length(p - gContact) * kCutFlashFade);
    color = lerp(color, kCutFlashColor, flash * kCutFlashAmount * (1.0f - max(max(silhouette, player), nearPlayer)));
    color *= 1.0f - kCutShade * saturate(flash * 2.0f) * silhouette;

    // 世界を斬る線。端から端まで走って、割れたら割れ口の光だけが残る
    if (gCutSweep >= 0.0f)
    {
        color *= 1.0f + gCutReveal * (1.0f - inPiece);
        // 敵と自機のまわりでは光を弱める。何が斬られたか、どこへ反撃するかを見せる
        const float cutClear = 1.0f - kCutClear * max(max(silhouette, player), max(nearEnemy, nearPlayer));
        const float edgeGlow = gCutGlow * saturate(gCutOpen * 60.0f) * cutClear;
        color += cutHaze * lerp(kGapHaze, kEdgeHaze, inPiece) * exp(-cutNear * kEdgeHazeFade) * edgeGlow * (1.0f - saturate((gCutOpen - kCutHazeOut.x) * kCutHazeOut.y));
        color += cutRim * inPiece * exp(-cutEdge / kCutRim) * edgeGlow;
        const float2 local = p - center;
        const float along = dot(local, gCutDirection) / (gAspect * 0.5f);
        const float head = gCutSweep * 2.4f - 1.2f;
        const float reached = saturate((head - along) * 8.0f + step(1.0f, gCutSweep));
        const float lineLeft = saturate(1.0f - gCutOpen * kCutFade);
        const float thin = kCutWidth * saturate(1.15f - along * along) * lineLeft;
        const float aside = abs(dot(local, cutUp));
        const float core = saturate(1.0f - aside / max(thin * 0.45f, 1.0e-4f));
        const float rim = saturate(1.0f - aside / max(thin, 1.0e-4f));
        color += (cutCore * core + cutRim * rim * rim) * reached * gCutGlow * cutClear;
        color += cutHaze * exp(-aside * kLineHazeFade) * reached * lineLeft * gCutGlow * cutClear;
        const float2 toHead = float2((along - head) * gAspect * 0.5f, aside * 1.6f);
        color += cutCore * kCutHead * exp(-length(toHead) * kCutHeadFade) * step(gCutSweep, 0.999f) * gCutGlow * cutClear;
    }

    const float2 offset = p - gContact;
    const float meter = max(gContactScale, 1.0e-4f);
    if (gSlashWidth > 0.0f)
    {
        const float along = dot(offset, gSlashDirection) / meter / max(gSlashLength, 1.0e-4f);
        // 少し弓なりにする
        const float aside = abs((offset.x * gSlashDirection.y - offset.y * gSlashDirection.x) / meter + 0.22f * (along * along - 0.3f));
        const float body = saturate(1.0f - along * along) * gSlashWidth;
        const float core = saturate(1.0f - aside / max(body * 0.42f, 1.0e-4f));
        const float rim = saturate(1.0f - aside / max(body, 1.0e-4f));
        // 世界を斬る線と重なるときは、敵の上の光を引く
        color += (kSlashRim * rim * rim + kSlashCore * core) * (1.0f - kCutClear * max(silhouette, nearPlayer));
    }

    const float3 before = color;
    color = ParryColor(color, uv, p, world, depth, enemy);
    // 文字の後ろでは、足した金を弱める
    color = lerp(color, min(color, before + 0.1f), 0.8f * ParryTextZone(input.texcoord));

    // 弾いた直後は、敵の体の白飛びを抑えて暗い縁を付ける。何を弾いたかを最初から読ませる
    if (gParry > 0.5f && gParryAge >= 0.0f)
    {
        const float fresh = exp(-gParryAge * kFoeFade);
        const float self = FoeMask(uv);
        const float2 rim = gInvTextureSize * kFoeRimPixels * max(1.0f / (gInvTextureSize.y * kBaseHeight), 1.0f);
        const float around = max(max(FoeMask(uv + float2(rim.x, 0.0f)), FoeMask(uv - float2(rim.x, 0.0f))),
            max(FoeMask(uv + float2(0.0f, rim.y)), FoeMask(uv - float2(0.0f, rim.y))));
        // 色ごとに上限を掛ける。重なった金の線も、体の紫や赤より明るくしない
        color = lerp(color, min(color, kFoeBright), self * saturate(fresh * 1.6f));
        color = lerp(color, kCyberNavy, saturate(around - self) * fresh);
    }

    // 回避してから反撃が終わるまでは、光が重なっても自機の形が分かるように、体を濃く残して暗い縁を付ける
    const float guard = saturate(gGuard);
    if (guard > 0.0f)
    {
        const float self = PlayerMask(uv);
        const float2 rim = gInvTextureSize * kRimPixels * max(1.0f / (gInvTextureSize.y * kBaseHeight), 1.0f);
        const float around = max(max(PlayerMask(uv + float2(rim.x, 0.0f)), PlayerMask(uv - float2(rim.x, 0.0f))),
            max(PlayerMask(uv + float2(0.0f, rim.y)), PlayerMask(uv - float2(0.0f, rim.y))));
        color = lerp(color, min(color, float3(1.0f, 1.0f, 1.0f)) * kSelfTone, self * guard * 0.82f);
        color = lerp(color, kCyberNavy, saturate(around - self) * guard);
    }
    return float4(color, 1.0f);
}
