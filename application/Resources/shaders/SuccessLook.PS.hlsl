// パリィと回避に成功した瞬間の、サイバー空間と世界の割れ・金の亀裂・反撃の斬り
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
    float gCrackLength;     // 亀裂の長さ（m）
    float gCrackFree;       // 敵の外へはみ出す亀裂の濃さ
    float gCrackBody;       // 敵の体に残る亀裂の濃さ
    float gCrackCount;
    float2 gSlashDirection;
    float gSlashLength;     // 斬りの半分の長さ（m）
    float gSlashWidth;      // 斬りの太さ（m）。0 なら出さない
    float gPop;             // 色が戻った瞬間の鮮やかさ
    float gEdgeChroma;      // 画面の端の色ずれ
    float gSeed;
    float gAspect;
    float gSilver;          // 1 なら亀裂を白銀にする（早めのパリィ）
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
    float2 gBurst;          // 完璧なパリィの爆発の中心
    float gBurstScale;      // 1m が画面の高さのどれだけか
    float gBurstSeed;
    float gInk;             // 影絵の濃さ
    float gInkGold;         // 影絵を金と黒に裏返した割合
    float gBlast;           // 爆発の大きさと明るさ
    float gRays;
    float gBurstFlash;
    float gBolt;            // 稲妻の濃さ
    float gBoltReach;       // 稲妻の長さ（m）
    float gSlabRadius;      // めくれた石板がある範囲（m）
    float2 gCutOrigin;      // 割れる線が通る点
    float gInkZoom;         // 影絵から爆発の初めまで、当たった点へ寄る割合
    // PARRY_LOOK_TRIAL
    float gTrial;           // 0: 今の演出 1: 案A 2: 案B
    float gTrialAge;        // はじけてからの秒。負なら暗転の間
    float gTrialLead;       // 暗転の長さ
    float gTrialSize;       // 完璧を 1 とした大きさ
    float gTrialReach;      // 広がる長さ（m）
    float gTrialSec;        // 消えるまでの秒
    float gTrialSeed;
    float gTrialOutline;    // 輪郭の濃さ
    float gTrialBody;       // 敵の体に残る回路の濃さ
    float gTrialEarly;      // 1 なら早めのパリィ
    float3 gTrialPadding;
    float4 gBodies[16];     // xyz: 敵の体の中心 w: 半径
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

static const float3 kLuminance = float3(0.2126f, 0.7152f, 0.0722f);
static const float3 kGold = float3(3.2f, 1.55f, 0.18f);
static const float3 kGoldCore = float3(5.0f, 3.6f, 1.5f);
static const float3 kSilver = float3(2.4f, 2.9f, 3.2f);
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
// サイバー空間の色。黒に近い紺と白だけで作る
static const float3 kCyberNavy = float3(0.0035f, 0.0075f, 0.022f);
static const float3 kCyberWhite = float3(0.80f, 0.92f, 1.10f);
static const float3 kCyberLine = float3(0.42f, 0.68f, 1.05f);
static const float3 kGateColor = float3(1.6f, 3.4f, 4.8f);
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
static const float kCutClear = 0.8f; // 斬った線の光を、敵と自機の上で弱める割合
static const float kCutJag = 0.012f;
static const float kCutJagCell = 0.045f;

// 影絵。紙の白、墨、裏返したときの金
static const float3 kInkPaper = float3(1.0f, 0.98f, 0.94f);
static const float3 kInkBlack = float3(0.004f, 0.002f, 0.008f);
static const float3 kInkGold = float3(1.0f, 0.33f, 0.008f);
static const float kSlabTop = 2.4f; // 石板が上がる高さの上限（m）
static const float kInkLines = 58.0f;
static const float kInkEdgePixels = 1.8f;
// 爆発。芯と裾の広がり（m）、筋の数
static const float3 kBlastWhite = float3(2.6f, 1.55f, 0.32f);
static const float3 kBlastCream = float3(1.0f, 0.52f, 0.09f);
static const float kBlastCore = 0.85f;
static const float kRayCount = 96.0f;
// 稲妻の本数・折れる数・太さ（m）・光の広がり（m）
static const int kBolts = 5;
static const int kBoltBends = 8;
static const float kBoltWidth = 0.022f;
static const float kBoltGlow = 0.13f;
static const float3 kBoltCore = float3(5.5f, 4.0f, 1.5f);
static const float3 kBoltRim = float3(3.0f, 1.0f, 0.06f);
// お供の力で割れたときの色
static const float3 kLifeCore = float3(8.5f, 9.6f, 6.6f);
static const float3 kLifeRim = float3(1.1f, 4.6f, 0.9f);
static const float3 kLifeHaze = float3(0.28f, 1.05f, 0.26f);

float Hash(float n)
{
    return frac(sin(n * 12.9898f + gSeed * 3.17f) * 43758.5453f);
}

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

float BurstHash(float n)
{
    return frac(sin(n * 78.233f + gBurstSeed * 5.31f) * 43758.5453f);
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

/** 当たった瞬間の影絵。白地に黒い体と集中線。次に金と黒へ裏返る */
float3 InkColor(float2 uv, float2 offset, float3 world, float depth, float player)
{
    const float2 stepUv = gInvTextureSize * kInkEdgePixels * max(1.0f / (gInvTextureSize.y * kBaseHeight), 1.0f);
    float d0, d1, d2, d3;
    const float range = length(world - gCameraPosition);
    const float left = length(WorldAt(uv - float2(stepUv.x, 0.0f), d0) - gCameraPosition);
    const float right = length(WorldAt(uv + float2(stepUv.x, 0.0f), d1) - gCameraPosition);
    const float up = length(WorldAt(uv - float2(0.0f, stepUv.y), d2) - gCameraPosition);
    const float down = length(WorldAt(uv + float2(0.0f, stepUv.y), d3) - gCameraPosition);
    const float edge = smoothstep(0.010f, 0.022f, max(abs(left + right - 2.0f * range), abs(up + down - 2.0f * range)) / max(range, 1.0f));
    const float body = max(player, BodyMask(world)) * step(depth, 0.99999f);

    // 集中線。外へ行くほど太い。間隔と長さは揃えない
    const float turn = atan2(offset.y, offset.x) / kTwoPi * kInkLines;
    const float cell = floor(turn);
    const float from = 0.26f + 0.42f * BurstHash(cell);
    const float width = (0.25f + 0.75f * BurstHash(cell + 71.0f)) * saturate((length(offset) - from) * 2.6f);
    const float streak = smoothstep(0.0f, 0.06f, width - abs(frac(turn) - 0.5f) * 2.0f) * step(0.02f, width);

    // 1 が墨。体は墨で、体の中の折れ目だけ紙の色で抜く
    const float ink = saturate(max(streak * (1.0f - body), body * (1.0f - edge)));
    return lerp(lerp(kInkPaper, kInkBlack, ink), lerp(kInkBlack, kInkGold, ink), gInkGold);
}

/** 稲妻。当たった点から折れながら伸びる。上と横へ多めに出す。返すのは x: 芯 y: まわりの光 */
float2 Bolts(float2 meters)
{
    float core = 0.0f;
    float halo = 0.0f;
    for (int i = 0; i < kBolts; ++i)
    {
        // 上半分に広げて、2本だけ下へ回す
        const float base = -kTwoPi * 0.25f + (((float)i + 0.7f * BurstHash(i * 3.7f)) / kBolts - 0.5f) * kTwoPi * 0.82f;
        const float reach = gBoltReach * (0.55f + 0.45f * BurstHash(i + 40.0f));
        const float2 along = float2(cos(base), sin(base));
        const float2 side = float2(-along.y, along.x);
        float2 from = along * 0.15f;
        for (int k = 1; k <= kBoltBends; ++k)
        {
            const float t = (float)k / kBoltBends;
            const float2 to = along * reach * t + side * (BurstHash(i * 19.0f + k) - 0.5f) * reach * 0.30f * (1.2f - 0.5f * t);
            const float distance = SegmentDistance(meters, from, to);
            const float thick = kBoltWidth * (1.7f - 1.2f * t);
            core = max(core, saturate(1.6f - distance / thick));
            halo = max(halo, exp(-distance / kBoltGlow) * (1.0f - 0.55f * t));
            // 途中の枝
            if (k == 3 || k == 5)
            {
                const float turn = base + (BurstHash(i * 7.0f + k) > 0.5f ? 0.75f : -0.75f);
                const float branch = SegmentDistance(meters, to, to + float2(cos(turn), sin(turn)) * reach * 0.2f);
                core = max(core, saturate(1.4f - branch / (thick * 0.6f)));
                halo = max(halo, exp(-branch / (kBoltGlow * 0.6f)) * 0.5f);
            }
            from = to;
        }
    }
    return float2(core, halo);
}

#include "ParryTrial.hlsli" // PARRY_LOOK_TRIAL

float4 main(PixelInput input) : SV_TARGET
{
    float2 p = (float2(input.texcoord.x * gAspect, input.texcoord.y) - float2(gAspect * 0.5f, 0.5f)) / (1.0f + gZoom) + float2(gAspect * 0.5f, 0.5f);
    // 影絵の間は、当たった点へ大きく寄る
    const float2 flat = p;
    p = gBurst + (p - gBurst) / (1.0f + gInkZoom);
    p = TrialWarp(p); // PARRY_LOOK_TRIAL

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
        const float ahead = (length(world - gPlayerPosition) - gGateRadius) / gGateRadius;
        cyber = ahead < 0.0f ? cyber : gCyberOutside;
        front = exp(-abs(ahead) * (ahead > 0.0f ? 22.0f : 7.0f));
    }
    if (cyber > 0.0f)
    {
        color = lerp(color, CyberColor(color, uv, world, depth, player, silhouette), cyber);
    }
    color += kGateColor * front * (1.0f - 0.8f * player);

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
            color += kGateColor * gRingGlow * (glowLine + 0.05f * step(radius, gRingRadius));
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
    // めくれた石板は、暗い中で浮かび上がらせる
    const float slab = step(kFloorSkip, height) * step(height, kSlabTop) * step(length(world.xz - gPlayerPosition.xz), gSlabRadius);
    color = lerp(color, night, gDark * (1.0f - gold) * (1.0f - 0.85f * slab));

    // 色が戻った一瞬だけ、少し鮮やかにする
    color = max(lerp(dot(color, kLuminance).xxx, color, 1.0f + 0.45f * gPop), 0.0f) * (1.0f + 0.22f * gPop);

    // 当たった所から広がる白い光。暗い世界との差を一気につける
    // 敵は光らせずに影にして、形を残す
    const float flash = gCutFlash * exp(-length(p - gContact) * kCutFlashFade);
    color = lerp(color, kCutFlashColor, flash * kCutFlashAmount * (1.0f - max(silhouette, player)));
    color *= 1.0f - kCutShade * saturate(flash * 2.0f) * silhouette;

    // 世界を斬る線。端から端まで走って、割れたら割れ口の光だけが残る
    if (gCutSweep >= 0.0f)
    {
        color *= 1.0f + gCutReveal * (1.0f - inPiece);
        // 敵の上では光を弱める。何が斬られたかを見せる
        const float cutClear = 1.0f - kCutClear * max(silhouette, player);
        color += cutHaze * lerp(kGapHaze, kEdgeHaze, inPiece) * exp(-cutNear * kEdgeHazeFade) * gCutGlow * saturate(gCutOpen * 60.0f);
        color += cutRim * inPiece * exp(-cutEdge / kCutRim) * gCutGlow * saturate(gCutOpen * 60.0f);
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
        color += cutCore * kCutHead * exp(-length(toHead) * kCutHeadFade) * step(gCutSweep, 0.999f) * gCutGlow;
    }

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
        // 世界を斬る線と重なるときは、敵の上の光を引く
        color += (kSlashRim * rim * rim + kSlashCore * core) * (1.0f - kCutClear * silhouette);
    }

    // 金の爆発。敵の上は少し弱めて、のけぞる形を残す
    const float2 fromBurst = p - gBurst;
    const float2 meters = fromBurst / max(gBurstScale, 1.0e-4f);
    const float spread = length(meters);
    const float keep = 1.0f - 0.82f * max(max(enemy, player), BodyMask(world));
    if (gBlast > 0.0f)
    {
        const float reach = kBlastCore * (0.4f + gBlast);
        color = lerp(color, kBlastCream, saturate(gBurstFlash * exp(-spread * 0.16f)) * keep);
        color += (kBlastWhite * exp(-spread * spread / (reach * reach)) + kGold * 0.8f * exp(-spread / (reach * 1.5f))) * gBlast * keep;
    }
    if (gRays > 0.0f)
    {
        const float turn = atan2(fromBurst.y, fromBurst.x) / kTwoPi * kRayCount;
        const float cell = floor(turn);
        const float strength = saturate(BurstHash(cell) * 2.2f - 0.9f);
        // 遠くでも同じ太さの線に見えるよう、角度ではなく幅で測る
        const float aside = abs(frac(turn) - 0.2f - 0.6f * BurstHash(cell + 9.0f)) / kRayCount * kTwoPi * spread;
        const float ray = exp(-aside / (0.010f + 0.006f * spread)) * smoothstep(0.3f, 1.4f, spread) * exp(-spread * (0.10f + 0.25f * BurstHash(cell + 33.0f)));
        color += kBoltRim * ray * strength * gRays * keep;
    }
    if (gBolt > 0.0f)
    {
        const float2 bolts = Bolts(meters);
        color += (kBoltCore * bolts.x + kBoltRim * bolts.y * bolts.y * 0.8f) * gBolt * keep;
    }
    if (gInk > 0.0f)
    {
        color = lerp(color, InkColor(uv, flat - gBurst, world, depth, player), gInk);
    }
    color = TrialColor(color, uv, p, world, depth, player, enemy); // PARRY_LOOK_TRIAL
    return float4(color, 1.0f);
}
