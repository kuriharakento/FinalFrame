// 砕けた画面の粒。取り込んだ絵を貼って、縁を光らせる。トーンマップの前なので、1 を超えた色はブルームで光る
Texture2D<float4> gFrame : register(t0);
SamplerState gSampler : register(s0);

struct PixelInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float4 color : COLOR0;
    float3 edge : TEXCOORD1; // x: 縁までの距離 y: 縁の光の強さ
};

static const float3 kRimColor = float3(0.2f, 2.5f, 3.3f);
static const float kRimWidth = 0.0026f;

float4 main(PixelInput input) : SV_TARGET
{
    float3 color = min(gFrame.SampleLevel(gSampler, input.texcoord, 0).rgb, 8.0f);
    color += kRimColor * input.edge.y * exp(-max(input.edge.x, 0.0f) / kRimWidth);
    return float4(color * input.color.rgb, input.color.a);
}
