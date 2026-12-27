#include "HudShapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <string>

#include "DirectXTex/d3dx12.h"
#include "base/DirectXCommon.h"
#include "base/Logger.h"
#include "graphics/2d/Sprite.h"
#include "HudGlyphs.h"
#include "graphics/RenderFormats.h"

namespace
{
using KCE::Vector2;
using KCE::Vector4;

constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/HudShape.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/HudShape.PS.hlsl";
constexpr float kHalf = 0.5f;
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
// 縁のぼかし（px）。画面が仮想画面より小さくても1画素ぶんは残る
constexpr float kFeather = 1.6f;
// 画面全体の幕: 升目の数と、色が変わり始める・終わる距離（中央 0、左右の端の真ん中が 1）
constexpr int kShadeColumns = 32;
constexpr int kShadeRows = 18;
constexpr float kShadeInner = 0.55f;
constexpr float kShadeOuter = 1.35f;
// とがった角で、縁が遠くまで伸びすぎないようにする
constexpr float kMaxMiter = 2.5f;
constexpr float kMinLength = 1e-3f;
// 円を何本の直線で描くか
constexpr float kPixelsPerSegment = 9.0f;
constexpr int kMinSegments = 16;
constexpr int kMaxSegments = 72;
// 文字の線の光の濃さ
constexpr float kWireGlowAlpha = 0.3f;

Vector4 Fade(const Vector4& color, float alpha)
{
	return { color.x, color.y, color.z, color.w * alpha };
}

Vector2 Around(const Vector2& center, float radius, float angle)
{
	return { center.x + std::sin(angle) * radius, center.y - std::cos(angle) * radius };
}

/** @brief 輪郭の i 番目の辺の、外向きの長さ1の向き */
Vector2 LoopSide(const int16_t* loop, int count, int i)
{
	const int16_t* p = loop + (i % count) * 2;
	const int16_t* q = loop + ((i + 1) % count) * 2;
	const float x = static_cast<float>(q[0] - p[0]);
	const float y = static_cast<float>(q[1] - p[1]);
	const float length = (std::max)(std::sqrt(x * x + y * y), kMinLength);
	return { y / length, -x / length };
}

/** @brief 輪郭の i 番目の角を、外へ 1 ずらす量。隣の辺と隙間なくつながる */
Vector2 LoopCorner(const int16_t* loop, int count, int i)
{
	const Vector2 a = LoopSide(loop, count, i + count - 1);
	const Vector2 b = LoopSide(loop, count, i);
	const Vector2 sum = { a.x + b.x, a.y + b.y };
	const float square = (std::max)(sum.x * sum.x + sum.y * sum.y, kMinLength);
	const float reach = (std::min)(2.0f / square, kMaxMiter / std::sqrt(square));
	return { sum.x * reach, sum.y * reach };
}
} // namespace

bool HudShapeBatch::Initialize(KCE::DirectXCommon* dxCommon)
{
	dxCommon_ = dxCommon;
	mapped_ = nullptr;
	if (!dxCommon_ || !CreatePipeline())
	{
		return false;
	}
	buffer_ = dxCommon_->CreateBufferResource(sizeof(Vertex) * kMaxVertices);
	if (!buffer_ || FAILED(buffer_->Map(0, nullptr, reinterpret_cast<void**>(&mapped_))))
	{
		mapped_ = nullptr;
		return false;
	}
	vertices_.reserve(kMaxVertices);
	return true;
}

bool HudShapeBatch::CreatePipeline()
{
	CD3DX12_ROOT_PARAMETER param{};
	param.InitAsShaderResourceView(0, 0, D3D12_SHADER_VISIBILITY_VERTEX);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

	std::string error;
	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	// コンパイルは起動してから1回だけ。画面の部品ごとに繰り返すと、場面の切り替えが延びる
	static Microsoft::WRL::ComPtr<IDxcBlob> vs;
	static Microsoft::WRL::ComPtr<IDxcBlob> ps;
	if (!vs)
	{
		vs = dxCommon_->TryCompileShader(kVertexShaderPath, L"vs_6_0", &error);
	}
	if (vs && !ps)
	{
		ps = dxCommon_->TryCompileShader(kPixelShaderPath, L"ps_6_0", &error);
	}
	if (!vs || !ps
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon_->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("HudShapeBatch: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature_.Get();
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = KCE::kDisplayColorFormat;
	// 2D の描画先に一緒に束ねられている深度の形式（Sprite と同じ）。深度は使わない
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = UINT_MAX;
	desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.DepthStencilState.DepthEnable = FALSE;
	desc.DepthStencilState.StencilEnable = FALSE;
	desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
	blend.BlendEnable = TRUE;
	blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	blend.SrcBlendAlpha = D3D12_BLEND_ONE;
	blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("HudShapeBatch: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void HudShapeBatch::Begin()
{
	vertices_.clear();
	alpha_ = 1.0f;
	offset_ = { 0.0f, 0.0f };
}

void HudShapeBatch::Triangle(const Vertex& a, const Vertex& b, const Vertex& c)
{
	if (!mapped_ || vertices_.size() + 3 > kMaxVertices)
	{
		return;
	}
	for (const Vertex* v : { &a, &b, &c })
	{
		vertices_.push_back({ { v->position.x + offset_.x, v->position.y + offset_.y }, Fade(v->color, alpha_) });
	}
}

void HudShapeBatch::Border(const Vector2* points, int count, const Vector4& color, float inner, float outer)
{
	// へこみの無い形なので、向きは面積の符号だけで決まる
	float area = 0.0f;
	for (int i = 0; i < count; ++i)
	{
		const Vector2& p = points[i];
		const Vector2& q = points[(i + 1) % count];
		area += p.x * q.y - q.x * p.y;
	}
	const float sign = area >= 0.0f ? 1.0f : -1.0f;
	const auto normalOf = [&](int i)
	{
		const Vector2& p = points[i % count];
		const Vector2& q = points[(i + 1) % count];
		const Vector2 d = { q.x - p.x, q.y - p.y };
		const float length = (std::max)(std::sqrt(d.x * d.x + d.y * d.y), kMinLength);
		return Vector2{ d.y / length * sign, -d.x / length * sign };
	};
	std::array<Vector2, kMaxPoints> miters;
	for (int i = 0; i < count; ++i)
	{
		const Vector2 a = normalOf(i + count - 1);
		const Vector2 b = normalOf(i);
		const Vector2 sum = { a.x + b.x, a.y + b.y };
		const float square = (std::max)(sum.x * sum.x + sum.y * sum.y, kMinLength);
		// 角の先まで縁の幅を保つ
		const float scale = (std::min)(2.0f / square, kMaxMiter / std::sqrt(square));
		miters[i] = { sum.x * scale, sum.y * scale };
	}
	const Vector4 clear = Fade(color, 0.0f);
	for (int i = 0; i < count; ++i)
	{
		const int j = (i + 1) % count;
		const auto at = [&](int k, float d) { return Vector2{ points[k].x + miters[k].x * d, points[k].y + miters[k].y * d }; };
		const Vertex i0 = { at(i, inner), color };
		const Vertex j0 = { at(j, inner), color };
		const Vertex i1 = { at(i, outer), clear };
		const Vertex j1 = { at(j, outer), clear };
		Triangle(i0, j0, i1);
		Triangle(i1, j0, j1);
	}
}

void HudShapeBatch::Polygon(const Vector2* points, int count, const Vector4& color)
{
	if (!mapped_ || count < 3 || count > kMaxPoints || color.w * alpha_ <= 0.0f)
	{
		return;
	}
	for (int i = 2; i < count; ++i)
	{
		Triangle({ points[0], color }, { points[i - 1], color }, { points[i], color });
	}
	Border(points, count, color, 0.0f, kFeather);
}

void HudShapeBatch::Glow(const Vector2* points, int count, const Vector4& color, float width)
{
	if (!mapped_ || count < 3 || count > kMaxPoints || color.w * alpha_ <= 0.0f)
	{
		return;
	}
	Border(points, count, color, 0.0f, width);
}

void HudShapeBatch::Line(const Vector2& a, const Vector2& b, float width, const Vector4& color)
{
	const Vector2 d = { b.x - a.x, b.y - a.y };
	const float length = std::sqrt(d.x * d.x + d.y * d.y);
	if (length < kMinLength || width <= 0.0f)
	{
		return;
	}
	const Vector2 side = { -d.y / length * width * kHalf, d.x / length * width * kHalf };
	const Vector2 points[] = { { a.x + side.x, a.y + side.y }, { b.x + side.x, b.y + side.y }, { b.x - side.x, b.y - side.y }, { a.x - side.x, a.y - side.y } };
	Polygon(points, static_cast<int>(std::size(points)), color);
}

void HudShapeBatch::DashedLine(const Vector2& a, const Vector2& b, float width, float dash, float gap, const Vector4& color)
{
	const Vector2 d = { b.x - a.x, b.y - a.y };
	const float length = std::sqrt(d.x * d.x + d.y * d.y);
	const float step = dash + gap;
	if (length < kMinLength || step < 1.0f)
	{
		return;
	}
	for (float s = 0.0f; s < length; s += step)
	{
		const float from = s / length;
		const float to = (std::min)(s + dash, length) / length;
		Line({ a.x + d.x * from, a.y + d.y * from }, { a.x + d.x * to, a.y + d.y * to }, width, color);
	}
}

void HudShapeBatch::Band(const Vector2& center, float innerRadius, float outerRadius, const Vector4& innerColor, const Vector4& outerColor, float fill01)
{
	const float angle = kTwoPi * std::clamp(fill01, 0.0f, 1.0f);
	const int segments = std::clamp(static_cast<int>(outerRadius * angle / kPixelsPerSegment), kMinSegments, kMaxSegments);
	for (int i = 0; i < segments; ++i)
	{
		const float a = angle * static_cast<float>(i) / static_cast<float>(segments);
		const float b = angle * static_cast<float>(i + 1) / static_cast<float>(segments);
		const Vertex a0 = { Around(center, innerRadius, a), innerColor };
		const Vertex b0 = { Around(center, innerRadius, b), innerColor };
		const Vertex a1 = { Around(center, outerRadius, a), outerColor };
		const Vertex b1 = { Around(center, outerRadius, b), outerColor };
		Triangle(a0, b0, a1);
		Triangle(a1, b0, b1);
	}
}

void HudShapeBatch::Shade(const Vector4& center, const Vector4& edge)
{
	if (!mapped_ || (center.w <= 0.0f && edge.w <= 0.0f))
	{
		return;
	}
	// 升目の角ごとに濃さを出すので、段や角の筋が出ない
	const auto at = [&](int column, int row)
	{
		const float u = static_cast<float>(column) / static_cast<float>(kShadeColumns);
		const float v = static_cast<float>(row) / static_cast<float>(kShadeRows);
		const float x = u * 2.0f - 1.0f;
		const float y = v * 2.0f - 1.0f;
		const float t = std::clamp((std::sqrt(x * x + y * y) - kShadeInner) / (kShadeOuter - kShadeInner), 0.0f, 1.0f);
		const float k = t * t * (3.0f - 2.0f * t);
		const Vector4 color = { center.x + (edge.x - center.x) * k, center.y + (edge.y - center.y) * k, center.z + (edge.z - center.z) * k, center.w + (edge.w - center.w) * k };
		return Vertex{ { u * KCE::Sprite::kCoordinateWidth, v * KCE::Sprite::kCoordinateHeight }, color };
	};
	for (int row = 0; row < kShadeRows; ++row)
	{
		for (int column = 0; column < kShadeColumns; ++column)
		{
			Triangle(at(column, row), at(column + 1, row), at(column, row + 1));
			Triangle(at(column, row + 1), at(column + 1, row), at(column + 1, row + 1));
		}
	}
}

void HudShapeBatch::Ring(const Vector2& center, float radius, float width, const Vector4& color, float fill01)
{
	if (!mapped_ || width <= 0.0f || fill01 <= 0.0f || color.w * alpha_ <= 0.0f)
	{
		return;
	}
	const float inner = (std::max)(radius - width * kHalf, 0.0f);
	const float outer = radius + width * kHalf;
	const Vector4 clear = Fade(color, 0.0f);
	Band(center, (std::max)(inner - kFeather, 0.0f), inner, clear, color, fill01);
	Band(center, inner, outer, color, color, fill01);
	Band(center, outer, outer + kFeather, color, clear, fill01);
}

void HudShapeBatch::Disc(const Vector2& center, float radius, const Vector4& color)
{
	if (!mapped_ || radius <= 0.0f || color.w * alpha_ <= 0.0f)
	{
		return;
	}
	Band(center, 0.0f, radius, color, color, 1.0f);
	Band(center, radius, radius + kFeather, color, Fade(color, 0.0f), 1.0f);
}

void HudShapeBatch::DiscGlow(const Vector2& center, float radius, float width, const Vector4& color)
{
	if (!mapped_ || width <= 0.0f || color.w * alpha_ <= 0.0f)
	{
		return;
	}
	Band(center, radius, radius + width, color, Fade(color, 0.0f), 1.0f);
}

void HudShapeBatch::Glyph(const HudGlyph& glyph, const Vector2& origin, float size, const Vector4& color, float soft)
{
	if (!mapped_ || color.w * alpha_ <= 0.0f)
	{
		return;
	}
	const float scale = size / HudGlyphs::kUnitsPerEm;
	const auto at = [&](const int16_t* points, int i) { return Vector2{ origin.x + points[i * 2] * scale, origin.y + points[i * 2 + 1] * scale }; };
	for (int i = 0; i + 2 < glyph.fillCount; i += 3)
	{
		Triangle({ at(glyph.fill, i), color }, { at(glyph.fill, i + 1), color }, { at(glyph.fill, i + 2), color });
	}
	// 輪郭は進む向きの左が外。外へ向けて薄くする
	const float feather = soft > 0.0f ? soft : kFeather;
	const Vector4 clear = Fade(color, 0.0f);
	const int16_t* loop = glyph.edge;
	for (int l = 0; l < glyph.loopCount; ++l)
	{
		const int count = glyph.loops[l];
		const auto pushed = [&](int i)
		{
			const Vector2 corner = LoopCorner(loop, count, i);
			const Vector2 p = at(loop, i % count);
			return Vector2{ p.x + corner.x * feather, p.y + corner.y * feather };
		};
		for (int i = 0; i < count; ++i)
		{
			const Vertex a = { at(loop, i), color };
			const Vertex b = { at(loop, (i + 1) % count), color };
			const Vertex c = { pushed(i), clear };
			const Vertex d = { pushed(i + 1), clear };
			Triangle(a, b, c);
			Triangle(c, b, d);
		}
		loop += count * 2;
	}
}

void HudShapeBatch::GlyphWire(const HudGlyph& glyph, const Vector2& origin, float size, float width, float glow, const Vector4& color, float trace01)
{
	const Vector4 clear = Fade(color, 0.0f);
	const Vector4 haze = Fade(color, kWireGlowAlpha);
	// 角が多いので Line は使わない。両側へ薄くなる帯だけで済ませて、頂点を減らす
	const auto strip = [&](const Vector2& a, const Vector2& b, const Vector2& cornerA, const Vector2& cornerB, float reach, const Vector4& innerColor)
	{
		const Vertex c = { { a.x + cornerA.x * reach, a.y + cornerA.y * reach }, clear };
		const Vertex d = { { b.x + cornerB.x * reach, b.y + cornerB.y * reach }, clear };
		Triangle({ a, innerColor }, { b, innerColor }, c);
		Triangle(c, { b, innerColor }, d);
	};
	const float scale = size / HudGlyphs::kUnitsPerEm;
	const int16_t* loop = glyph.edge;
	for (int l = 0; l < glyph.loopCount; ++l)
	{
		const int count = glyph.loops[l];
		const float end = static_cast<float>(count) * std::clamp(trace01, 0.0f, 1.0f);
		for (int i = 0; static_cast<float>(i) < end; ++i)
		{
			const int j = (i + 1) % count;
			const float t = (std::min)(end - static_cast<float>(i), 1.0f);
			const Vector2 a = { origin.x + loop[i * 2] * scale, origin.y + loop[i * 2 + 1] * scale };
			const Vector2 b = { origin.x + loop[j * 2] * scale, origin.y + loop[j * 2 + 1] * scale };
			const Vector2 d = { (b.x - a.x) * t, (b.y - a.y) * t };
			const Vector2 end = { a.x + d.x, a.y + d.y };
			const Vector2 cornerA = LoopCorner(loop, count, i);
			const Vector2 cornerB = LoopCorner(loop, count, i + 1);
			const float half = width * kHalf + kFeather;
			if (glow > 0.0f)
			{
				strip(a, end, cornerA, cornerB, glow, haze);
				strip(a, end, cornerA, cornerB, -glow, haze);
			}
			strip(a, end, cornerA, cornerB, half, color);
			strip(a, end, cornerA, cornerB, -half, color);
		}
		loop += count * 2;
	}
}

void HudShapeBatch::Draw()
{
	if (!mapped_ || vertices_.empty())
	{
		return;
	}
	std::memcpy(mapped_, vertices_.data(), sizeof(Vertex) * vertices_.size());
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetGraphicsRootShaderResourceView(0, buffer_->GetGPUVirtualAddress());
	commandList->DrawInstanced(static_cast<UINT>(vertices_.size()), 1, 0, 0);
}
