// 止めた画面から「線だけの世界」を作る。止めた瞬間に1回だけ描いて、あとは使い回す
Texture2D<float4> gFrame : register(t0);
Texture2D<float> gDepth : register(t1);
SamplerState gSampler : register(s0);

// C++ 側の WireConstants と一致させること
cbuffer WireConstants : register(b0)
{
    row_major float4x4 gInvViewProjection;
    float3 gCameraPosition;
    float gPixelScale; // 線の太さ（1080p を 1 とする）
    float2 gInvTextureSize;
    float2 gPadding;
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float4 color : COLOR0;
    float3 edge : TEXCOORD1;
};

static const float3 kLineColor = float3(0.10f, 1.25f, 1.65f);
static const float3 kEdgeColor = float3(0.45f, 2.4f, 3.0f);
static const float3 kSkyColor = float3(0.002f, 0.010f, 0.020f);
static const float3 kBodyColor = float3(0.05f, 0.30f, 0.42f);
// 格子の間隔（m）。遠くは大きい格子だけ残す
static const float kFineGrid = 0.5f;
static const float kFineFadeEnd = 9.0f;
static const float kCoarseGrid = 2.0f;
static const float kCoarseFadeEnd = 60.0f;
static const float kFineStrength = 0.30f;
static const float kCoarseStrength = 0.55f;
// 奥行きの曲がりと明るさの差が、この幅を超えたら輪郭とみなす
static const float2 kDepthEdge = float2(0.010f, 0.035f);
static const float2 kColorEdge = float2(0.16f, 0.55f);

// 床とみなす高さ（m）と面の向き
static const float kGroundHeight = 0.15f;
static const float kGroundNormal = 0.7f;
static const float kGroundBody = 0.25f;
// 自機と敵が入る距離（m）と、そこまでのなじませ
static const float kNearEnd = 14.0f;
static const float kNearFade = 4.0f;
static const float kNearBody = 2.6f;

float3 WorldAt(float2 uv, float depth)
{
    const float4 world = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), gInvViewProjection);
    return world.xyz / world.w;
}

float DepthAt(float2 uv)
{
    return gDepth.Load(int3(saturate(uv) / gInvTextureSize - 0.001f, 0));
}

float DistanceAt(float2 uv)
{
    return length(WorldAt(uv, DepthAt(uv)) - gCameraPosition);
}

// 明るさの桁をそろえて、暗い所の形も拾う
float ToneAt(float2 uv)
{
    const float luminance = dot(gFrame.SampleLevel(gSampler, uv, 0).rgb, float3(0.2126f, 0.7152f, 0.0722f));
    return sqrt(saturate(luminance));
}

float GridAt(float3 world, float3 normal, float3 width, float pitch)
{
    const float3 cell = abs(frac(world / pitch + 0.5f) - 0.5f) * pitch;
    const float3 line3 = 1.0f - smoothstep(width * 0.6f, width * 1.6f, cell);
    // 面と同じ向きの軸は、面全体が光ってしまうので使わない。線が詰まる遠くも消す
    const float3 usable = saturate((0.85f - abs(normal)) * 8.0f) * saturate(1.5f - width * 6.0f / pitch);
    const float3 value = line3 * usable;
    return max(value.x, max(value.y, value.z));
}

float4 main(PixelInput input) : SV_TARGET
{
    const float2 uv = input.texcoord;
    const float2 stepUv = gInvTextureSize * gPixelScale;
    const float2 dx = float2(stepUv.x, 0.0f);
    const float2 dy = float2(0.0f, stepUv.y);

    const float tone = ToneAt(uv);
    const float2 toneSlope = float2(ToneAt(uv + dx) - ToneAt(uv - dx), ToneAt(uv + dy) - ToneAt(uv - dy));
    const float depth = DepthAt(uv);
    if (depth >= 1.0f)
    {
        // 空は何も無い暗がりにする
        return float4(kSkyColor * (1.0f + tone), 1.0f);
    }

    const float3 world = WorldAt(uv, depth);
    const float distance = length(world - gCameraPosition);
    // 輪郭をまたいだ側は値が飛ぶので、近いほうの差を使う
    const float3 right = WorldAt(uv + dx, DepthAt(uv + dx)) - world;
    const float3 left = world - WorldAt(uv - dx, DepthAt(uv - dx));
    const float3 down = WorldAt(uv + dy, DepthAt(uv + dy)) - world;
    const float3 up = world - WorldAt(uv - dy, DepthAt(uv - dy));
    const float3 slopeX = dot(right, right) < dot(left, left) ? right : left;
    const float3 slopeY = dot(down, down) < dot(up, up) ? down : up;
    const float3 normal = normalize(cross(slopeX, slopeY) + float3(0.0f, 1.0e-9f, 0.0f));
    const float3 width = abs(slopeX) + abs(slopeY);

    const float fine = GridAt(world, normal, width, kFineGrid) * kFineStrength * saturate(1.0f - distance / kFineFadeEnd);
    const float coarse = GridAt(world, normal, width, kCoarseGrid) * kCoarseStrength * saturate(1.0f - distance / kCoarseFadeEnd);

    const float bend = abs(DistanceAt(uv + dx) + DistanceAt(uv - dx) - 2.0f * distance) + abs(DistanceAt(uv + dy) + DistanceAt(uv - dy) - 2.0f * distance);
    const float outline = smoothstep(kDepthEdge.x, kDepthEdge.y, bend / max(distance, 0.1f));
    const float detail = smoothstep(kColorEdge.x, kColorEdge.y, length(toneSlope));

    // 床は控えめにして、立っている物を目立たせる。近い物（自機と敵）は中も明るく塗る
    const float ground = step(world.y, kGroundHeight) * step(kGroundNormal, abs(normal.y));
    const float near = (1.0f - ground) * saturate((kNearEnd - distance) / kNearFade);
    const float body = lerp(1.0f, kGroundBody, ground) + near * kNearBody;
    const float detailStrength = lerp(0.55f, 0.13f, ground);
    const float3 color = kSkyColor + kBodyColor * (tone * tone * body + near * 0.35f) + kLineColor * max(fine, coarse) * lerp(1.0f, 0.75f, ground)
        + kEdgeColor * max(outline * lerp(0.8f, 0.2f, ground), detail * detailStrength) * (1.0f + near * 0.6f);
    return float4(color, 1.0f);
}
