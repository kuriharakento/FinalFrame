#include "FrameCut.h"

#include <algorithm>
#include <cmath>

#include "DirectXTex/d3dx12.h"
#include "base/Camera.h"
#include "base/DirectXCommon.h"
#include "base/Logger.h"
#include "base/RenderTexture.h"
#include "graphics/RenderFormats.h"
#include "graphics/deferred/GBuffer.h"
#include "graphics/view/RenderView.h"
#include "manager/scene/CameraManager.h"
#include "manager/system/SrvManager.h"
#include "math/MatrixFunc.h"

namespace
{
using KCE::Vector2;

constexpr float kAspect = 16.0f / 9.0f;
constexpr float kDegToRad = 3.14159265f / 180.0f;
constexpr float kEpsilon = 1e-5f;
// これより遠ければ、線は必ず画面の外まで届く
constexpr float kLineReach = 2.2f;

/** @brief 線の通る点と角度（度） */
struct LineSeed
{
	float x;
	float y;
	float degrees;
};
// 斬撃の3本。敵が映る、中央の少し右に集める
constexpr LineSeed kLineSeeds[FrameCut::kCutCount] = {
	{ 0.98f, 0.50f, -24.0f },
	{ 1.05f, 0.44f, 31.0f },
	{ 0.90f, 0.47f, -68.0f },
};
constexpr Vector2 kMiddle = { kAspect * 0.5f, 0.5f };
// 砕けて散る中心
constexpr Vector2 kImpact = { 1.0f, 0.48f };

// 斬れてずれても画面の端に隙間が出ないように、少し広げて描く
constexpr float kFrameGrow = 0.06f;
// 斬撃が端から端まで走る秒と、光が細くなる速さ
constexpr float kBladeTravelSec = 0.06f;
constexpr float kBladeWidth = 0.034f;
constexpr float kBladeRestWidth = 0.0022f;
constexpr float kBladeDecay = 13.0f;
constexpr float kHaloScale = 3.2f;
constexpr float kBladeColor[4] = { 1.6f, 4.4f, 5.2f, 1.0f };
constexpr float kHaloColor[4] = { 0.2f, 1.3f, 1.9f, 0.55f };
constexpr float kVoidColor[4] = { 0.002f, 0.004f, 0.009f, 1.0f };
// 斬り口の光。斬れた直後に強く、すぐ細く落ち着く
constexpr float kCutRim = 0.35f;
constexpr float kCutRimFlash = 1.4f;
constexpr float kCutRimDecay = 9.0f;
// 斬られた所が離れる速さ
constexpr float kSplitSharpness = 16.0f;
// 斬れてずれる量のうち、隙間に回す割合
constexpr float kGapRatio = 0.35f;

// 斬った線のまわりのノイズ。斬れた直後に大きくずれて、少しだけ残る
constexpr float kNoiseRest = 0.16f;
constexpr float kNoiseFlash = 0.84f;
constexpr float kNoiseDecay = 7.0f;
// 模様を変える間隔（秒）。細かく変えるとちらつくので、ゆっくりにする
constexpr float kNoiseStepSec = 0.12f;

// 粒の飛び方。画面の高さを1とした速さ。中心から外へ、順に崩れる
constexpr float kCellDelayPerDistance = 0.12f;
constexpr float kCellDelayRange = 0.07f;
constexpr float kCellSpeedMin = 0.10f;
constexpr float kCellSpeedRange = 0.75f;
constexpr float kCellRise = 0.28f;
constexpr float kCellLifeMin = 0.45f;
constexpr float kCellRim = 0.4f;
// 横に細く伸びて消える粒の割合と、伸び方
constexpr float kCellStreakRatio = 0.16f;
constexpr float kCellStreakLength = 5.0f;
constexpr float kCellStreakThin = 0.75f;

// 頂点の種類（FrameCut.PS.hlsl と合わせる）
constexpr float kKindFrame = 0.0f;
constexpr float kKindLight = 1.0f;
constexpr float kKindFill = 2.0f;

constexpr UINT kRootConstants = 0;
constexpr UINT kRootFrame = 1;
constexpr UINT kRootWire = 2;
constexpr UINT kRootCount = 3;
// ルート定数の枠。2つのパスの大きいほうに合わせる
constexpr UINT kConstantCount = 24;
// 線の太さの基準になる画面の高さ
constexpr float kBaseHeight = 1080.0f;
constexpr KCE::Vector4 kClearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/FrameCut.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/FrameCut.PS.hlsl";
constexpr wchar_t kWireShaderPath[] = L"application/Resources/shaders/FrameCutWire.PS.hlsl";

/** @brief FrameCut.PS.hlsl の CutConstants と同じ並び */
struct CutConstants
{
	float wire;
	float exposure;
	float cells;
	float cellSize;
	float lines[FrameCut::kCutCount][4];
	float noise[4];
};
static_assert(sizeof(CutConstants) <= sizeof(uint32_t) * kConstantCount);

/** @brief FrameCutWire.PS.hlsl の WireConstants と同じ並び */
struct WireConstants
{
	KCE::Matrix4x4 invViewProjection;
	KCE::Vector3 cameraPosition;
	float pixelScale;
	KCE::Vector2 invTextureSize;
	KCE::Vector2 padding;
};
static_assert(sizeof(WireConstants) == sizeof(uint32_t) * kConstantCount);

float Cross(const Vector2& a, const Vector2& b)
{
	return a.x * b.y - a.y * b.x;
}

/** @brief 番号から決まる 0〜1 の散らばり */
float Hash01(size_t n)
{
	const float value = std::sin(static_cast<float>(n) * 12.9898f + 4.1414f) * 43758.5453f;
	return value - std::floor(value);
}

/** @brief 画面の座標を、クリップ空間へ */
Vector2 ToClip(const Vector2& p)
{
	return { p.x / kAspect * 2.0f - 1.0f, 1.0f - p.y * 2.0f };
}
} // namespace

// ------------------------------------------------------------
// 状態と切り分け
// ------------------------------------------------------------
FrameCut& FrameCut::GetInstance()
{
	static FrameCut instance;
	return instance;
}

FrameCut::FrameCut()
{
	for (size_t i = 0; i < kCutCount; ++i)
	{
		const float angle = kLineSeeds[i].degrees * kDegToRad;
		lines_[i] = { { kLineSeeds[i].x, kLineSeeds[i].y }, { std::cos(angle), std::sin(angle) } };
	}
	Build();
}

void FrameCut::Capture()
{
	active_ = true;
	captureRequested_ = true;
	look_ = {};
}

void FrameCut::Stop()
{
	active_ = false;
	captureRequested_ = false;
}

void FrameCut::Build()
{
	Piece& screen = pieces_[0];
	screen.count = 4;
	screen.corners[0] = { 0.0f, 0.0f };
	screen.corners[1] = { kAspect, 0.0f };
	screen.corners[2] = { kAspect, 1.0f };
	screen.corners[3] = { 0.0f, 1.0f };
	pieceCount_ = 1;

	for (size_t n = 0; n < kCutCount; ++n)
	{
		const Line& line = lines_[n];
		// 足した分は、もう線の片側にしかないので見なくていい
		const size_t before = pieceCount_;
		for (size_t p = 0; p < before; ++p)
		{
			const Piece source = pieces_[p];
			Piece sides[2];
			for (size_t i = 0; i < source.count; ++i)
			{
				const Vector2 a = source.corners[i];
				const Vector2 b = source.corners[(i + 1) % source.count];
				const float da = Cross(line.direction, a - line.point);
				const float db = Cross(line.direction, b - line.point);
				Piece& mine = sides[da >= 0.0f ? 0 : 1];
				mine.corners[mine.count] = a;
				mine.cutEdge[mine.count++] = source.cutEdge[i];
				if ((da >= 0.0f) != (db >= 0.0f))
				{
					// 辺が線をまたぐ。出ていく側は、ここから先が斬り口になる
					const Vector2 hit = a + (b - a) * (da / (da - db));
					Piece& other = sides[da >= 0.0f ? 1 : 0];
					mine.corners[mine.count] = hit;
					mine.cutEdge[mine.count++] = n + 1;
					other.corners[other.count] = hit;
					other.cutEdge[other.count++] = source.cutEdge[i];
				}
			}
			if (sides[0].count < 3 || sides[1].count < 3 || pieceCount_ >= kMaxPieces)
			{
				continue;
			}
			pieces_[p] = sides[0];
			pieces_[pieceCount_++] = sides[1];
		}
	}
	for (size_t p = 0; p < pieceCount_; ++p)
	{
		Piece& piece = pieces_[p];
		piece.center = {};
		for (size_t i = 0; i < piece.count; ++i)
		{
			piece.center += piece.corners[i];
		}
		piece.center = piece.center / static_cast<float>(piece.count);
	}
}

// ------------------------------------------------------------
// 描画
// ------------------------------------------------------------
FrameCutPass::~FrameCutPass() = default;

bool FrameCutPass::ShouldExecute(const KCE::RenderPassContext& ctx) const
{
	// 最初の1回は、技の途中で引っかからないように先に作っておく
	return enabled_ && ctx.view && ctx.view->IsValid() && (!created_ || FrameCut::GetInstance().IsActive());
}

bool FrameCutPass::Create(const KCE::RenderPassContext& ctx)
{
	created_ = true;
	dxCommon_ = ctx.dxCommon;
	width_ = ctx.view->GetWidth();
	height_ = ctx.view->GetHeight();
	frame_ = std::make_unique<KCE::RenderTexture>();
	frame_->Initialize(dxCommon_, ctx.srvManager, width_, height_, KCE::kSceneColorFormat, kClearColor);

	wireFrame_ = std::make_unique<KCE::RenderTexture>();
	wireFrame_->Initialize(dxCommon_, ctx.srvManager, width_, height_, KCE::kSceneColorFormat, kClearColor);

	vertexBuffer_ = dxCommon_->CreateBufferResource(sizeof(Vertex) * kBufferVertices);
	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&vertices_));

	CD3DX12_DESCRIPTOR_RANGE range;
	range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	CD3DX12_DESCRIPTOR_RANGE wireRange;
	wireRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
	CD3DX12_ROOT_PARAMETER params[kRootCount]{};
	params[kRootConstants].InitAsConstants(kConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootFrame].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootWire].InitAsDescriptorTable(1, &wireRange, D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(_countof(params), params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

	std::string error;
	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	const auto vs = dxCommon_->TryCompileShader(kVertexShaderPath, L"vs_6_0", &error);
	const auto ps = vs ? dxCommon_->TryCompileShader(kPixelShaderPath, L"ps_6_0", &error) : nullptr;
	const auto wirePs = ps ? dxCommon_->TryCompileShader(kWireShaderPath, L"ps_6_0", &error) : nullptr;
	if (!vs || !ps || !wirePs
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon_->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("FrameCutPass: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	const D3D12_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, texcoord), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, color), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, edge), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};
	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature_.Get();
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	desc.InputLayout = { layout, _countof(layout) };
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = KCE::kSceneColorFormat;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = UINT_MAX;
	desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.DepthStencilState.DepthEnable = FALSE;
	desc.DepthStencilState.StencilEnable = FALSE;
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
	blend.BlendEnable = TRUE;
	blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	// 出力先のアルファは触らない
	blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
	blend.DestBlendAlpha = D3D12_BLEND_ONE;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	D3D12_GRAPHICS_PIPELINE_STATE_DESC wireDesc = desc;
	wireDesc.PS = { wirePs->GetBufferPointer(), wirePs->GetBufferSize() };
	wireDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&wireDesc, IID_PPV_ARGS(&wirePipeline_)))
		|| FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("FrameCutPass: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void FrameCutPass::Execute(const KCE::RenderPassContext& ctx)
{
	if (!created_)
	{
		Create(ctx);
	}
	FrameCut& cut = FrameCut::GetInstance();
	if (!pipeline_ || !cut.IsActive())
	{
		return;
	}
	KCE::RenderTexture* scene = ctx.view->GetSceneColor();
	if (ctx.view->GetWidth() != width_ || ctx.view->GetHeight() != height_)
	{
		// 途中で画面の大きさが変わったら、取り込んだ絵は使えない。次に止めるまで素通しにする
		width_ = ctx.view->GetWidth();
		height_ = ctx.view->GetHeight();
		frame_->Resize(width_, height_);
		wireFrame_->Resize(width_, height_);
		captured_ = false;
	}
	if (cut.captureRequested_)
	{
		frame_->CopyFrom(*scene);
		DrawWireFrame(ctx);
		cut.captureRequested_ = false;
		captured_ = true;
	}
	if (!captured_)
	{
		return;
	}

	BuildVertices(cut);
	scene->BeginRender(false);
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	const D3D12_VERTEX_BUFFER_VIEW view = { vertexBuffer_->GetGPUVirtualAddress(), static_cast<UINT>(sizeof(Vertex) * vertexCount_), sizeof(Vertex) };
	commandList->IASetVertexBuffers(0, 1, &view);
	CutConstants constants{};
	const FrameCut::Look& look = cut.look_;
	constants.wire = look.wire;
	constants.exposure = look.exposure;
	constants.cells = look.cells;
	constants.cellSize = 1.0f / static_cast<float>(kCellRows);
	float newest = 0.0f;
	for (size_t i = 0; i < FrameCut::kCutCount; ++i)
	{
		const FrameCut::Line& line = cut.lines_[i];
		constants.lines[i][0] = line.point.x;
		constants.lines[i][1] = line.point.y;
		constants.lines[i][2] = line.direction.x;
		constants.lines[i][3] = line.direction.y;
		if (look.cutSec[i] >= 0.0f)
		{
			constants.noise[i] = kNoiseRest + kNoiseFlash * std::exp(-kNoiseDecay * look.cutSec[i]);
			newest = (std::max)(newest, look.cutSec[i]);
		}
	}
	constants.noise[3] = std::floor(newest / kNoiseStepSec);
	commandList->SetGraphicsRoot32BitConstants(kRootConstants, sizeof(constants) / sizeof(uint32_t), &constants, 0);
	commandList->SetGraphicsRootDescriptorTable(kRootFrame, frame_->GetGPUHandle());
	commandList->SetGraphicsRootDescriptorTable(kRootWire, wireFrame_->GetGPUHandle());
	commandList->DrawInstanced(static_cast<UINT>(vertexCount_), 1, 0, 0);
	scene->EndRender();
}

void FrameCutPass::DrawWireFrame(const KCE::RenderPassContext& ctx)
{
	KCE::Camera* camera = ctx.cameraManager ? ctx.cameraManager->GetActiveCamera() : nullptr;
	KCE::GBuffer* gBuffer = ctx.view->GetGBuffer();
	if (!camera || !gBuffer)
	{
		return;
	}
	// このあと同じバッファの先頭に欠片を書くので、後ろの空きを使う
	Vertex* corners = vertices_ + kWireVertexStart;
	corners[0] = { { -1.0f, 1.0f }, { 0.0f, 0.0f } };
	corners[1] = { { 3.0f, 1.0f }, { 2.0f, 0.0f } };
	corners[2] = { { -1.0f, -3.0f }, { 0.0f, 2.0f } };

	WireConstants constants{};
	constants.invViewProjection = KCE::Inverse(camera->GetViewProjectionMatrix());
	constants.cameraPosition = camera->GetTranslate();
	constants.pixelScale = (std::max)(static_cast<float>(height_) / kBaseHeight, 1.0f);
	constants.invTextureSize = { 1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_) };

	// 奥行きは、手前の被写界深度のパスと同じく、もう読める状態になっている（ここで切り替えると二重になる）
	wireFrame_->BeginRender();
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(wirePipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	const D3D12_VERTEX_BUFFER_VIEW view = { vertexBuffer_->GetGPUVirtualAddress() + sizeof(Vertex) * kWireVertexStart, sizeof(Vertex) * 3, sizeof(Vertex) };
	commandList->IASetVertexBuffers(0, 1, &view);
	commandList->SetGraphicsRoot32BitConstants(kRootConstants, kConstantCount, &constants, 0);
	commandList->SetGraphicsRootDescriptorTable(kRootFrame, frame_->GetGPUHandle());
	commandList->SetGraphicsRootDescriptorTable(kRootWire, ctx.srvManager->GetGPUDescriptorHandle(gBuffer->GetDepthSRVIndex()));
	commandList->DrawInstanced(3, 1, 0, 0);
	wireFrame_->EndRender();
}

void FrameCutPass::PushTriangle(const Vertex& a, const Vertex& b, const Vertex& c)
{
	if (vertexCount_ + 3 <= kMaxVertices)
	{
		vertices_[vertexCount_++] = a;
		vertices_[vertexCount_++] = b;
		vertices_[vertexCount_++] = c;
	}
}

void FrameCutPass::BuildVertices(const FrameCut& cut)
{
	vertexCount_ = 0;
	const FrameCut::Look& look = cut.look_;
	if (look.shatterSec >= 0.0f)
	{
		PushCells(cut);
		return;
	}
	// 止まっている間は、後ろの世界を隠す
	const auto corner = [](float x, float y)
	{
		return Vertex{ { x, y }, { (x + 1.0f) * 0.5f, (1.0f - y) * 0.5f }, { kVoidColor[0], kVoidColor[1], kVoidColor[2], kVoidColor[3] }, { 0.0f, 0.0f, kKindFill } };
	};
	PushTriangle(corner(-1.0f, 1.0f), corner(3.0f, 1.0f), corner(-1.0f, -3.0f));
	PushPieces(cut);
	for (size_t i = 0; i < FrameCut::kCutCount; ++i)
	{
		if (look.cutSec[i] >= 0.0f)
		{
			PushBlade(cut.lines_[i], look.cutSec[i]);
		}
	}
}

Vector2 FrameCutPass::GetSplitOffset(const FrameCut& cut, const Vector2& center)
{
	Vector2 offset{};
	for (size_t i = 0; i < FrameCut::kCutCount; ++i)
	{
		const FrameCut::Look& look = cut.look_;
		// まだ斬っていない線は離さない
		const float open = look.shatterSec >= 0.0f ? 1.0f : 1.0f - std::exp(-kSplitSharpness * (std::max)(look.cutSec[i], 0.0f));
		const Vector2 d = cut.lines_[i].direction;
		const float side = Cross(d, center - cut.lines_[i].point) >= 0.0f ? 1.0f : -1.0f;
		offset += (d + Vector2{ -d.y, d.x } * kGapRatio) * (side * look.split * open);
	}
	return offset;
}

void FrameCutPass::PushPieces(const FrameCut& cut)
{
	const FrameCut::Look& look = cut.look_;
	const float grow = 1.0f + kFrameGrow * look.wire;
	for (size_t p = 0; p < cut.pieceCount_; ++p)
	{
		const FrameCut::Piece& piece = cut.pieces_[p];
		const Vector2 offset = GetSplitOffset(cut, piece.center);
		const auto vertex = [&](const Vector2& corner, float edge, float rim)
		{
			return Vertex{ ToClip(kMiddle + (corner + offset - kMiddle) * grow), { corner.x / kAspect, corner.y }, { 1.0f, 1.0f, 1.0f, 1.0f }, { edge, rim, kKindFrame } };
		};
		for (size_t i = 0; i < piece.count; ++i)
		{
			const Vector2 a = piece.corners[i];
			const Vector2 b = piece.corners[(i + 1) % piece.count];
			const Vector2 ab = b - a;
			const float length = std::sqrt(ab.x * ab.x + ab.y * ab.y);
			if (length <= kEpsilon)
			{
				continue;
			}
			// 斬った後の線だけ光らせる
			const float sec = piece.cutEdge[i] > 0 ? look.cutSec[piece.cutEdge[i] - 1] : -1.0f;
			const float rim = sec >= 0.0f ? kCutRim + kCutRimFlash * std::exp(-kCutRimDecay * sec) : 0.0f;
			const float inner = std::fabs(Cross(ab, piece.center - a)) / length;
			PushTriangle(vertex(piece.center, inner, rim), vertex(a, 0.0f, rim), vertex(b, 0.0f, rim));
		}
	}
}

void FrameCutPass::PushCells(const FrameCut& cut)
{
	constexpr float kHalf = 0.5f / static_cast<float>(kCellRows);
	const FrameCut::Look& look = cut.look_;
	const float grow = 1.0f + kFrameGrow * look.wire;
	for (size_t n = 0; n < kCellRows * kCellColumns; ++n)
	{
		const Vector2 center = { (static_cast<float>(n % kCellColumns) * 2.0f + 1.0f) * kHalf, (static_cast<float>(n / kCellColumns) * 2.0f + 1.0f) * kHalf };
		const Vector2 away = center - kImpact;
		const float distance = (std::max)(std::sqrt(away.x * away.x + away.y * away.y), kEpsilon);
		const float delay = distance * kCellDelayPerDistance + Hash01(n * 3) * kCellDelayRange;
		const float t = (std::max)(look.shatterSec - delay, 0.0f);
		const float life = (std::max)(look.cellLifeSec - delay, kEpsilon) * (kCellLifeMin + (1.0f - kCellLifeMin) * Hash01(n * 3 + 1));
		const float progress = t / life;
		if (progress >= 1.0f)
		{
			continue;
		}

		Vector2 offset = GetSplitOffset(cut, center) + away / distance * ((kCellSpeedMin + kCellSpeedRange * Hash01(n * 5 + 2)) * t);
		offset.y -= kCellRise * t;
		const float remain = 1.0f - progress * progress;
		Vector2 half = Vector2{ kHalf, kHalf } * remain;
		if (Hash01(n * 7 + 4) < kCellStreakRatio)
		{
			half = { kHalf * (1.0f + kCellStreakLength * progress) * remain, kHalf * (1.0f - kCellStreakThin * (std::min)(progress * 2.0f, 1.0f)) * remain };
		}
		const float rim = kCellRim * (std::min)(progress * 4.0f, 1.0f);
		const auto vertex = [&](float x, float y, float edge)
		{
			// 絵は元の場所のまま小さくする。粒に世界の切れ端が残って見える
			const Vector2 corner = center + Vector2{ x, y } * kHalf;
			const Vector2 moved = center + offset + Vector2{ x * half.x, y * half.y };
			return Vertex{ ToClip(kMiddle + (moved - kMiddle) * grow), { corner.x / kAspect, corner.y }, { 1.0f, 1.0f, 1.0f, remain }, { edge, rim, kKindFrame } };
		};
		constexpr float kCorners[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
		for (size_t i = 0; i < 4; ++i)
		{
			const float* a = kCorners[i];
			const float* b = kCorners[(i + 1) % 4];
			PushTriangle(vertex(0.0f, 0.0f, kHalf), vertex(a[0], a[1], 0.0f), vertex(b[0], b[1], 0.0f));
		}
	}
}

void FrameCutPass::PushBlade(const FrameCut::Line& line, float sec)
{
	const float travel = std::clamp(sec / kBladeTravelSec, 0.0f, 1.0f);
	const float width = kBladeRestWidth + kBladeWidth * std::exp(-kBladeDecay * sec);
	const Vector2 normal = { -line.direction.y, line.direction.x };
	const Vector2 tail = line.point - line.direction * kLineReach;
	const Vector2 tip = tail + line.direction * (kLineReach * 2.0f * travel);
	const Vector2 belly = tail + (tip - tail) * 0.5f;
	const auto draw = [&](float half, const float (&color)[4])
	{
		const auto at = [&](const Vector2& p, float side)
		{
			return Vertex{ ToClip(p + normal * (half * side)), {}, { color[0], color[1], color[2], color[3] }, { side, 0.0f, kKindLight } };
		};
		// 両端が細い刃の形。芯をはさんで上下に分ける
		for (const float side : { -1.0f, 1.0f })
		{
			PushTriangle(at(tail, 0.0f), at(belly, 0.0f), at(belly, side));
			PushTriangle(at(belly, 0.0f), at(tip, 0.0f), at(belly, side));
		}
	};
	draw(width * kHaloScale, kHaloColor);
	draw(width, kBladeColor);
}
