#include "Rift.hlsli"

struct VSOutput
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 extra : TEXCOORD1; // 破片: 重心座標。面: 使わない
    float2 glint : TEXCOORD2; // 破片: 光り方と濃さ
};

static const float2 kCorners[6] = { float2(-1, -1), float2(-1, 1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(1, -1) };
// 面の板は、裂け目より広く取って光と亀裂を出す
static const float2 kFaceExtent = float2(3.6, 1.75);
static const float kFloorRadius = 3.2;

float3 RandomAxis(float n)
{
    return normalize(float3(Hash(n), Hash(n + 1.0), Hash(n + 2.0)) - 0.5);
}

float3 Rotate(float3 v, float3 axis, float angle)
{
    return v * cos(angle) + cross(axis, v) * sin(angle) + axis * dot(axis, v) * (1.0 - cos(angle));
}

VSOutput main(uint vertexId : SV_VertexID, uint instance : SV_InstanceID)
{
    VSOutput output;
    output.extra = 0.0;
    output.glint = 0.0;
    float3 world = gCenter;
    if (gMode < 0.5)
    {
        const float2 corner = kCorners[vertexId] * gHalfSize * kFaceExtent;
        world += gRight * corner.x + float3(0.0, corner.y, 0.0);
    }
    else if (gMode < 1.5)
    {
        // 床に落ちる光
        const float2 corner = kCorners[vertexId] * kFloorRadius;
        world = gCenter + gRight * corner.x + gFront * (corner.y + 0.6);
        world.y = gCenter.y - gHalfSize.y + 0.08;
    }
    else
    {
        // 割れて飛ぶ破片
        const float n = instance * 17.0 + 3.0;
        const float angle = Hash(n) * kTau;
        const float spread = sqrt(Hash(n + 1.0));
        const float3 outward = gRight * cos(angle) + float3(0.0, sin(angle), 0.0);
        const float3 start = gRight * (cos(angle) * spread * gHalfSize.x * 0.8) + float3(0.0, sin(angle) * spread * gHalfSize.y * 0.7, 0.0);
        const float t = max(gBurstAge, 0.0);
        const float fly = 1.0 - exp(-t * 7.0);
        const bool drifting = Hash(n + 2.0) < 0.6;
        // 手前へはじけて、裂け目のまわりに浮く
        float3 offset = start + outward * fly * lerp(0.35, 1.5, Hash(n + 3.0)) + gFront * fly * lerp(0.15, 2.3, Hash(n + 4.0) * Hash(n + 5.0));
        offset.y += sin(gTime * lerp(0.6, 1.5, Hash(n + 6.0)) + n) * 0.12 * fly;
        float size = lerp(0.05, 0.3, pow(Hash(n + 7.0), 3.0)) * lerp(1.8, 1.0, saturate(t * 1.6));
        float fade = drifting ? 1.0 : 1.0 - smoothstep(0.5, 1.2, t);
        if (drifting && t > 0.6)
        {
            // 落ち着いた後は、吸い込む向きか吹き出す向きへ流れ続ける
            const float cycle = frac(gTime * 0.22 + Hash(n + 8.0));
            const float along = gFlow > 0.0 ? cycle : 1.0 - cycle;
            const float settle = smoothstep(0.6, 1.3, t);
            const float3 wide = outward * lerp(gHalfSize.x * 1.7, gHalfSize.x * 2.7, Hash(n + 9.0)) + gFront * lerp(0.3, 2.2, Hash(n + 4.0));
            offset = lerp(offset, lerp(wide, gFront * 0.05 + outward * gHalfSize.x * 0.4, along), settle);
            offset.y = max(offset.y, -gHalfSize.y + 0.2);
            fade *= lerp(1.0, smoothstep(0.0, 0.15, cycle) * smoothstep(1.0, 0.8, cycle), settle);
            size *= lerp(1.0, 1.0 - along * 0.6, settle);
        }
        // 閉じる時は、吸い寄せられて戻る
        const float pull = smoothstep(0.0, 0.85, gGather);
        offset = lerp(offset, float3(0.0, offset.y * 0.25, 0.0), pull * pull);
        size *= 1.0 - smoothstep(0.55, 0.9, gGather);
        const float3 axis = RandomAxis(n + 10.0);
        const float spin = n + 9.0 * (1.0 - exp(-t * 2.5)) + gTime * (Hash(n + 11.0) - 0.5) * 1.6;
        const float corner = (vertexId % 3) * kTau / 3.0 + (Hash(n + 12.0 + vertexId % 3) - 0.5) * 1.3;
        float3 local = gRight * cos(corner) + float3(0.0, sin(corner) * lerp(1.0, 2.0, Hash(n + 13.0)), 0.0);
        local = Rotate(local * size, axis, spin);
        world += offset + local;
        output.extra = float3(vertexId % 3 == 0, vertexId % 3 == 1, vertexId % 3 == 2);
        const float3 normal = Rotate(gFront, axis, spin);
        output.glint = float2(pow(abs(dot(normal, normalize(float3(0.35, 0.6, 0.72)))), 10.0), gBurstAge > 0.0 ? fade : 0.0);
    }
    output.world = world;
    output.position = mul(float4(world, 1.0), gViewProjection);
    return output;
}
