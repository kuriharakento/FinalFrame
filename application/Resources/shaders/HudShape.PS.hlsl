// HUD の図形: 頂点の色で塗る。縁のぼかしは頂点の透明度で付けてある
struct VertexOutput
{
    float4 position : SV_POSITION;
    float4 color : COLOR0;
};

float4 main(VertexOutput input) : SV_TARGET
{
    return input.color;
}
