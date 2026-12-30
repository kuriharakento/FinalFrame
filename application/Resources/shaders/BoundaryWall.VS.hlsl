#include "BoundaryWall.hlsli"

// 4辺 × （壁、地面の光）を、頂点番号だけから作る
VSOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    static const float2 kCorners[6] = { float2(0, 0), float2(0, 1), float2(1, 0), float2(1, 0), float2(0, 1), float2(1, 1) };
    static const float2 kOutward[4] = { float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1) };
    // 地面の光が内側へ伸びる幅と、床との重なりを避ける高さ（m）
    static const float kGlowDepth = 1.1f;
    static const float kGlowLift = 0.04f;

    const float2 corner = kCorners[vertexId];
    const float2 outward = kOutward[instanceId % 4];
    const float2 tangent = float2(-outward.y, outward.x);
    const float layer = instanceId / 4;

    const float distance = gHalfSize - dot(gPlayer.xz, outward);
    const float near = saturate((gShowDistance - distance) / (gShowDistance - gFullDistance)) * gStrength;
    const float center = clamp(dot(gPlayer.xz, tangent), -gHalfSize, gHalfSize);
    const float along = clamp(center + (corner.x * 2.0f - 1.0f) * gReach, -gHalfSize, gHalfSize);

    VSOutput output;
    const float inset = layer < 0.5f ? 0.0f : corner.y * kGlowDepth;
    const float height = layer < 0.5f ? corner.y * gHeight : kGlowLift;
    const float2 xz = outward * (gHalfSize - inset) + tangent * along;
    output.world = float3(xz.x, height, xz.y);
    // 遠い辺は1点につぶして、描かない
    output.position = near > 0.0f ? mul(float4(output.world, 1.0f), gViewProjection) : float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.wall = float2(along, corner.y);
    output.fade = float2(near, center);
    output.layer = layer;
    return output;
}
