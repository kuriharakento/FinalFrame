// HUD の図形: 三角形の頂点をそのまま置く（座標は 1920x1080 の仮想画面）
struct ShapeVertex
{
    float2 position;
    float4 color;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float4 color : COLOR0;
};

// C++ 側の HudShapeBatch::Vertex と一致させること
StructuredBuffer<ShapeVertex> gVertices : register(t0);

// Sprite::kCoordinateWidth / kCoordinateHeight と同じ
static const float2 kVirtualScreenSize = float2(1920.0f, 1080.0f);

VertexOutput main(uint vertexId : SV_VertexID)
{
    ShapeVertex vertex = gVertices[vertexId];
    VertexOutput output;
    output.position = float4(vertex.position.x / kVirtualScreenSize.x * 2.0f - 1.0f, 1.0f - vertex.position.y / kVirtualScreenSize.y * 2.0f, 0.0f, 1.0f);
    output.color = vertex.color;
    return output;
}
