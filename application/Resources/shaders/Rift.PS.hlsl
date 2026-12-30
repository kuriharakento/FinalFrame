#include "Rift.hlsli"

struct VSOutput
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 extra : TEXCOORD1;
    float2 glint : TEXCOORD2;
};

// 中を流れる光の粒。奥行きを3段に分けて、手前ほど大きくずれる
float Motes(float2 local, float3 direction)
{
    float result = 0.0;
    const float toward = max(-dot(direction, gFront), 0.25);
    const float2 slope = float2(dot(direction, gRight), direction.y) / toward;
    for (int i = 0; i < 3; ++i)
    {
        float2 p = local + float2(slope.x, clamp(slope.y, -0.35, 0.35)) * (0.7 + i * 1.6);
        const float r = length(p);
        const float2 polar = float2((atan2(p.y, p.x) / kTau + 0.5) * (18.0 + i * 9.0), r * (2.2 + i) + gTime * sign(gFlow) * 0.9);
        const float2 cell = floor(polar);
        const float h = Hash(cell.x * 31.0 + cell.y * 7.0 + i * 101.0);
        const float2 f = frac(polar) - 0.5;
        result += step(0.86, h) * smoothstep(0.22, 0.0, abs(f.x)) * smoothstep(0.48, 0.0, abs(f.y)) * (1.0 - i * 0.25);
    }
    return result;
}

float4 Face(VSOutput input)
{
    const float2 local = float2(dot(input.world - gCenter, gRight), input.world.y - gCenter.y);
    const float2 open = float2(gOpenX, gOpenY);
    const float3 direction = normalize(input.world - gCameraPos);
    float4 result = 0.0;

    if (gOmen > 0.0)
    {
        // 前ぶれ。1点に光が集まる
        const float r = length(local);
        const float core = exp(-r / (0.03 + 0.1 * gOmen)) * gOmen * 3.0;
        const float cross_ = exp(-abs(local.y) / 0.012) * exp(-abs(local.x) / (0.15 + 0.9 * gOmen)) + exp(-abs(local.x) / 0.012) * exp(-abs(local.y) / (0.15 + 1.4 * gOmen));
        const float ringRadius = 2.2 * (1.0 - gOmen) + 0.08;
        const float ring = smoothstep(0.03, 0.0, abs(r - ringRadius)) * gOmen * step(0.35, Hash(floor(atan2(local.y, local.x) * 5.0)));
        result.rgb = kWhite * (core + cross_ * gOmen * 2.0) + kCyan * (exp(-r / 0.5) * gOmen * 0.6 + ring * 1.6);
        return result;
    }

    const float d = RiftDistance(local, gHalfSize, open);
    const float width = gOpenX;
    // 割れた直後を過ぎたら、縁から離れた所は何も描かない（塗る面積を減らす）
    if (gBurstAge > 1.2 && gPassAge < 0.0 && gGather <= 0.4 && d > 1.8)
    {
        return result;
    }
    float rimBoost = gGlow;
    float wave = 0.0;
    if (gPassAge >= 0.0 && gPassAge < 0.9)
    {
        // 通った場所から波が広がる
        const float r = length(local * float2(1.6, 0.9));
        const float front = gPassAge * 5.0;
        wave = exp(-pow((r - front) * 5.0, 2.0)) * (1.0 - gPassAge / 0.9);
        rimBoost += exp(-gPassAge * 4.0) * 1.2;
    }
    if (d < 0.0 && gOpenX > 0.03)
    {
        const float2 shake = (wave * 0.035 + smoothstep(-0.3, 0.0, d) * 0.006 * sin(local.y * 9.0 + gTime * 2.0)) * normalize(local + 0.001);
        float3 view = SampleView(local, direction, shake, gViewBlend) * 1.08;
        const float edge = -d;
        view = lerp(view, kCyan * 0.9, exp(-edge / 0.16) * 0.75);
        view = lerp(view, view * float3(0.55, 0.75, 1.1) + kNavy, exp(-edge / 0.55) * 0.5);
        view += kWhite * exp(-edge / 0.035) * 1.6;
        view += kWhite * Motes(local, direction) * 0.45 + kCyan * wave * 1.4;
        // 割れた直後は白く飛ぶ
        view = lerp(view, kWhite * 1.6, saturate(exp(-gBurstAge * 11.0)));
        result = float4(view, 1.0);
    }
    const float4 rim = RiftRim(d, local, rimBoost * saturate(width * 6.0));
    result.rgb += rim.rgb;
    result.a = max(result.a, rim.a * saturate(width * 3.0));

    // 亀裂。割れた瞬間が一番強く、後は縁の近くにうっすら残る
    if (d > -0.05 && (gBurstAge < 1.2 || d < 0.7))
    {
        const float reach = 4.6 * saturate(gBurstAge / 0.07);
        const float strong = exp(-max(gBurstAge - 0.06, 0.0) * 5.0);
        const float near = exp(-max(d, 0.0) / 0.22) * 0.35;
        const float crack = GlassCracks(local, max(reach, 0.0)) * (1.0 - gGather);
        result.rgb += lerp(kCyan, kWhite, strong) * crack * (strong * 2.8 + near);
    }
    // 割れた瞬間の閃光
    result.rgb += kWhite * exp(-gBurstAge * 13.0) * exp(-length(local * float2(1.3, 0.75)) / 0.75) * 2.2;
    // 閉じる最後は、細い1本の光になる
    if (gGather > 0.4)
    {
        const float beam = smoothstep(0.4, 0.75, gGather);
        const float tall = gHalfSize.y * max(gOpenY, 0.02);
        const float along = smoothstep(tall * 1.25, tall * 0.4, abs(local.y));
        result.rgb += (kWhite * exp(-abs(local.x) / 0.018) * 3.0 + kCyan * exp(-abs(local.x) / 0.14)) * along * beam;
        result.rgb += kWhite * exp(-length(local) / 0.12) * smoothstep(0.75, 0.92, gGather) * smoothstep(1.0, 0.92, gGather) * 5.0;
    }
    return result;
}

float4 Floor(VSOutput input)
{
    const float2 local = float2(dot(input.world - gCenter, gRight), dot(input.world - gCenter, gFront));
    const float spill = length(float2(local.x / 1.9, (local.y - 0.45) / (local.y > 0.45 ? 2.4 : 1.0)));
    const float line_ = exp(-abs(local.y) / 0.1) * smoothstep(gHalfSize.x * 1.2, 0.0, abs(local.x));
    const float omen = gOmen * exp(-length(local) / 0.6) * 1.5;
    const float light = (pow(saturate(1.0 - spill), 2.0) * 0.42 + line_ * 0.9) * gGlow * gOpenY * saturate(gOpenX * 2.0);
    return float4(kCyan * (light + omen), 0.0);
}

float4 Shard(VSOutput input)
{
    const float3 bary = input.extra;
    const float edge = min(bary.x, min(bary.y, bary.z));
    const float3 direction = normalize(input.world - gCameraPos);
    const float2 local = float2(dot(input.world - gCenter, gRight), input.world.y - gCenter.y);
    // ガラス片。向こうの景色が薄く映り、縁と面が光る
    const float2 uv = frac(local / (gHalfSize * 2.6) * float2(1.0, -1.0) + 0.5 + bary.xy * 0.08);
    float3 color = gViewTexture.SampleLevel(gSampler, uv, 0).rgb * float3(0.55, 0.8, 1.2) + kBlue * 0.25;
    float alpha = 0.35;
    const float line_ = smoothstep(0.07, 0.0, edge);
    color += kWhite * line_ * 1.8 + kWhite * input.glint.x * 2.0;
    alpha = saturate(alpha + line_ * 0.6 + input.glint.x * 0.5);
    alpha *= input.glint.y;
    return float4(color * alpha, alpha * 0.85);
}

// 移動の画面。裂け目の中を進み、行き先の裂け目へ出る
float4 Screen(VSOutput input)
{
    // 画面の高さの半分を 1 とする。上が正
    const float2 p = float2((input.world.x * 2.0 - 1.0) * gAspect, 1.0 - input.world.y * 2.0);
    const float r = length(p);
    const float angle = atan2(p.y, p.x) / kTau + 0.5;
    const float2 half_ = gHalfSize;
    const float zoom = 1.0 + gBurst * gBurst * 7.0;
    float3 color = lerp(kBlue * 0.3, kNavy, saturate(r / 1.5));

    // 手前へ来る裂け目の輪
    for (int i = 0; i < 7; ++i)
    {
        const float depth = frac(i / 7.0 + gTime * 0.75);
        const float size = 0.09 * pow(22.0, depth) * zoom;
        const float2 q = p / size;
        const float turn = (Hash(i * 5.0) - 0.5) * 0.9;
        const float2 turned = float2(q.x * cos(turn) - q.y * sin(turn), q.x * sin(turn) + q.y * cos(turn));
        const float d = RiftDistance(turned, half_, float2(1.0, 1.0), 0.3) * size;
        // 輪は割れた板の縁なので、ところどころ欠ける
        const float piece = step(0.3, Hash(floor((atan2(turned.y, turned.x) / kTau + 0.5) * 11.0) + i * 29.0));
        const float fade = smoothstep(0.0, 0.25, depth) * smoothstep(1.0, 0.7, depth);
        const float thick = 0.003 + 0.016 * depth;
        color += (lerp(kCyan, kWhite, depth * 0.5) * smoothstep(thick, 0.0, abs(d)) * piece + kBlue * exp(-abs(d) / (0.04 + 0.12 * depth)) * 0.3) * fade;
    }
    // 流れる光の筋
    const float column = floor(angle * 150.0);
    const float run = frac(log(max(r, 0.02)) * 0.55 - gTime * (1.1 + Hash(column)) + Hash(column + 7.0));
    color += kCyan * step(0.78, Hash(column + 3.0)) * pow(run, 6.0) * smoothstep(0.2, 0.9, r) * smoothstep(0.5, 0.15, abs(frac(angle * 150.0) - 0.5)) * 0.9;
    // 追い越していく破片
    for (int i = 0; i < 26; ++i)
    {
        const float n = i * 13.0 + 1.0;
        const float depth = frac(Hash(n) + gTime * (0.45 + Hash(n + 1.0) * 0.5));
        const float a = Hash(n + 2.0) * kTau;
        const float2 at = float2(cos(a) * 1.35, sin(a)) * (0.25 + 1.6 * depth * depth) * zoom;
        const float size = (0.012 + 0.16 * depth * depth * Hash(n + 3.0)) * zoom;
        const float2 q = p - at;
        if (dot(q, q) > size * size * 4.0)
        {
            continue;
        }
        const float spin = a + gTime * (Hash(n + 4.0) - 0.5) * 5.0;
        float inside = -10.0;
        for (int k = 0; k < 3; ++k)
        {
            const float turn = spin + k * kTau / 3.0 + (Hash(n + 5.0 + k) - 0.5);
            inside = max(inside, dot(q, float2(cos(turn), sin(turn))) - size * 0.45);
        }
        if (inside < 0.0)
        {
            const float2 uv = frac(q / size * 0.2 + float2(Hash(n + 8.0), Hash(n + 9.0)));
            const float3 glass = gViewTexture.SampleLevel(gSampler, uv, 0).rgb * float3(0.55, 0.8, 1.2) + kBlue * 0.3;
            color = lerp(color, glass + kWhite * smoothstep(-size * 0.09, 0.0, inside), 0.75 * smoothstep(0.0, 0.3, depth));
        }
    }

    // 行き先の裂け目
    const float scale = 0.34 * (1.0 + sin(gTime * 5.0) * 0.025) * zoom;
    const float2 local = p / scale;
    const float d = RiftDistance(local, half_, float2(1.0, 1.0));
    if (d < 0.0)
    {
        const float3 direction = normalize(float3(local.x * 0.05 + sin(gTime * 1.3) * 0.05, local.y * 0.03, 1.0));
        const float2 uv = clamp(local / (half_ * 2.0 * 1.04) * float2(1.0, -1.0) + 0.5 + direction.xy * 0.02, 0.004, 0.996);
        float3 view = gViewTexture.SampleLevel(gSampler, uv, 0).rgb * 1.3;
        view = lerp(view, kCyan * 0.9, exp(d / 0.16) * 0.7);
        view += kWhite * exp(d / 0.035) * 1.2;
        color = view;
    }
    const float4 rim = RiftRim(d * 1.0, local, 1.0 - gBurst);
    color = color * (1.0 - rim.a) + rim.rgb;

    // 飛び込む時は、裂け目の形が画面の外まで広がる
    float alpha = 1.0;
    if (gEnter < 1.0)
    {
        const float size = 0.03 + gEnter * gEnter * 3.2;
        const float open = RiftDistance(p / size, half_, float2(1.0, 1.0)) * size;
        alpha = smoothstep(0.02, -0.02, open);
        color += kWhite * smoothstep(0.06, 0.0, abs(open)) * 1.5;
        alpha = max(alpha, smoothstep(0.06, 0.0, abs(open)));
        alpha = max(alpha, smoothstep(0.75, 1.0, gEnter));
    }
    // 出る時は、行き先の景色が画面いっぱいになってから薄くなる
    alpha *= 1.0 - smoothstep(0.15, 0.95, gBurst);
    return float4(color * alpha, alpha);
}

float4 main(VSOutput input) : SV_TARGET
{
    if (gMode < 0.5)
    {
        return Face(input);
    }
    if (gMode < 1.5)
    {
        return Floor(input);
    }
    if (gMode < 2.5)
    {
        return Shard(input);
    }
    return Screen(input);
}
