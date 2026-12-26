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
using KCE::Vector3;

constexpr float kAspect = 16.0f / 9.0f;
constexpr float kEpsilon = 1e-5f;
// 砕けて散る中心
constexpr Vector2 kImpact = { 0.89f, 0.48f };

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
// ボスの体の中心の高さと、斬り跡を合わせる半径（m）
constexpr float kBossHeight = 4.0f;
constexpr float kBossRadius = 2.0f;

constexpr UINT kRootConstants = 0;
constexpr UINT kRootFrame = 1;
constexpr UINT kRootDepth = 2;
constexpr UINT kRootCount = 3;
constexpr UINT kConstantCount = 40;
constexpr KCE::Vector4 kClearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/FrameCut.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/FrameCut.PS.hlsl";
constexpr wchar_t kSlashShaderPath[] = L"application/Resources/shaders/FrameCutSlash.PS.hlsl";

/** @brief FrameCutSlash.PS.hlsl の SlashConstants と同じ並び */
struct SlashConstants
{
	KCE::Matrix4x4 invViewProjection;
	Vector3 player;
	float dim;
	Vector3 target;
	float targetRadius;
	Vector2 playerScreen;
	Vector2 targetScreen;
	float gatherSec;
	float rushSec;
	float rushLength;
	float verticalSec;
	float fade;
	float split;
	float screenRadius;
	float kill;
	float killSec;
	float killUntil;
	Vector2 padding;
};
static_assert(sizeof(SlashConstants) == sizeof(uint32_t) * kConstantCount);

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

/** @brief ワールドの点を画面の座標へ。カメラの後ろなら画面の真ん中 */
Vector2 ToScreen(const Vector3& p, const KCE::Matrix4x4& m)
{
	const float w = p.x * m.m[0][3] + p.y * m.m[1][3] + p.z * m.m[2][3] + m.m[3][3];
	if (w <= kEpsilon)
	{
		return { kAspect * 0.5f, 0.5f };
	}
	const float x = (p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0]) / w;
	const float y = (p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1]) / w;
	return { (x + 1.0f) * 0.5f * kAspect, (1.0f - y) * 0.5f };
}
} // namespace

// ------------------------------------------------------------
// 状態
// ------------------------------------------------------------
FrameCut& FrameCut::GetInstance()
{
	static FrameCut instance;
	return instance;
}

void FrameCut::SetLook(const Look& look)
{
	look_ = look;
	active_ = true;
}

void FrameCut::Shatter(float cellLifeSec)
{
	captureRequested_ = true;
	shatterSec_ = 0.0f;
	cellLifeSec_ = cellLifeSec;
}

void FrameCut::Stop()
{
	active_ = false;
	captureRequested_ = false;
	shatterSec_ = -1.0f;
}

void FrameCut::SetKillCut(const KCE::Vector3& foot, float sec, float untilShatterSec, float fade)
{
	killFoot_ = foot;
	killSec_ = sec;
	killUntil_ = untilShatterSec;
	killFade_ = fade;
}

// ------------------------------------------------------------
// 描画
// ------------------------------------------------------------
FrameCutPass::~FrameCutPass() = default;

bool FrameCutPass::ShouldExecute(const KCE::RenderPassContext& ctx) const
{
	// 最初の1回は、技の途中で引っかからないように先に作っておく
	const FrameCut& cut = FrameCut::GetInstance();
	return enabled_ && ctx.view && ctx.view->IsValid() && (!created_ || cut.active_ || cut.killSec_ >= 0.0f);
}

bool FrameCutPass::Create(const KCE::RenderPassContext& ctx)
{
	created_ = true;
	dxCommon_ = ctx.dxCommon;
	width_ = ctx.view->GetWidth();
	height_ = ctx.view->GetHeight();
	frame_ = std::make_unique<KCE::RenderTexture>();
	frame_->Initialize(dxCommon_, ctx.srvManager, width_, height_, KCE::kSceneColorFormat, kClearColor);

	vertexBuffer_ = dxCommon_->CreateBufferResource(sizeof(Vertex) * kBufferVertices);
	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&vertices_));

	CD3DX12_DESCRIPTOR_RANGE range;
	range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	CD3DX12_DESCRIPTOR_RANGE depthRange;
	depthRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
	CD3DX12_ROOT_PARAMETER params[kRootCount]{};
	params[kRootConstants].InitAsConstants(kConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootFrame].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootDepth].InitAsDescriptorTable(1, &depthRange, D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(_countof(params), params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

	std::string error;
	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	const auto vs = dxCommon_->TryCompileShader(kVertexShaderPath, L"vs_6_0", &error);
	const auto ps = vs ? dxCommon_->TryCompileShader(kPixelShaderPath, L"ps_6_0", &error) : nullptr;
	const auto slashPs = ps ? dxCommon_->TryCompileShader(kSlashShaderPath, L"ps_6_0", &error) : nullptr;
	if (!vs || !ps || !slashPs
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
	D3D12_GRAPHICS_PIPELINE_STATE_DESC slashDesc = desc;
	slashDesc.PS = { slashPs->GetBufferPointer(), slashPs->GetBufferSize() };
	slashDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&slashDesc, IID_PPV_ARGS(&slashPipeline_)))
		|| FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&cellPipeline_))))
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
	if (!cellPipeline_ || (!cut.active_ && cut.killSec_ < 0.0f) || !ctx.view->GetGBuffer())
	{
		return;
	}
	if (ctx.view->GetWidth() != width_ || ctx.view->GetHeight() != height_)
	{
		// 途中で画面の大きさが変わったら、取り込んだ絵は使えない
		width_ = ctx.view->GetWidth();
		height_ = ctx.view->GetHeight();
		frame_->Resize(width_, height_);
		captured_ = false;
	}
	const bool shattered = cut.active_ && cut.shatterSec_ >= 0.0f;
	if (!shattered)
	{
		captured_ = false;
		DrawSlash(ctx);
		return;
	}
	if (cut.captureRequested_)
	{
		// 斬り終えた絵をそのまま取り込んで、それを砕く
		DrawSlash(ctx);
		frame_->CopyFrom(*ctx.view->GetSceneColor());
		cut.captureRequested_ = false;
		captured_ = true;
	}
	if (captured_)
	{
		DrawCells(ctx);
	}
}

void FrameCutPass::DrawSlash(const KCE::RenderPassContext& ctx)
{
	KCE::Camera* camera = ctx.cameraManager ? ctx.cameraManager->GetActiveCamera() : nullptr;
	if (!camera)
	{
		return;
	}
	const FrameCut& cut = FrameCut::GetInstance();
	const FrameCut::Look& look = cut.look_;
	const bool ultimate = cut.active_;
	const Vector3 foot = ultimate ? look.target : cut.killFoot_;
	const float height = ultimate ? look.targetHeight : kBossHeight;
	const KCE::Matrix4x4 viewProjection = camera->GetViewProjectionMatrix();
	const Vector3 middle = foot + Vector3{ 0.0f, height * 0.5f, 0.0f };

	SlashConstants constants{};
	constants.invViewProjection = KCE::Inverse(viewProjection);
	constants.player = look.player;
	constants.target = foot;
	constants.targetRadius = ultimate ? look.targetRadius : kBossRadius;
	constants.playerScreen = ToScreen(look.player + Vector3{ 0.0f, 1.0f, 0.0f }, viewProjection);
	constants.targetScreen = ToScreen(middle, viewProjection);
	const Vector2 top = ToScreen(foot + Vector3{ 0.0f, height, 0.0f }, viewProjection);
	constants.screenRadius = (std::max)(std::fabs(constants.targetScreen.y - top.y), 0.06f);
	if (ultimate)
	{
		constants.dim = look.dim;
		constants.gatherSec = look.gatherSec;
		constants.rushSec = look.rushSec;
		constants.rushLength = (std::max)(look.rushLength, kEpsilon);
		constants.verticalSec = look.verticalSec;
		constants.fade = look.fade;
		constants.split = look.split;
		constants.killSec = -1.0f;
	}
	else
	{
		constants.gatherSec = constants.rushSec = constants.verticalSec = -1.0f;
		constants.kill = 1.0f;
		constants.fade = cut.killFade_;
		constants.killSec = cut.killSec_;
		constants.killUntil = (std::max)(cut.killUntil_, kEpsilon);
	}

	KCE::RenderTexture* scene = ctx.view->GetSceneColor();
	frame_->CopyFrom(*scene);
	// 全画面の三角形
	Vertex* corners = vertices_ + kScreenVertexStart;
	corners[0] = { { -1.0f, 1.0f }, { 0.0f, 0.0f } };
	corners[1] = { { 3.0f, 1.0f }, { 2.0f, 0.0f } };
	corners[2] = { { -1.0f, -3.0f }, { 0.0f, 2.0f } };

	// 奥行きは、手前の被写界深度のパスと同じく、もう読める状態になっている（ここで切り替えると二重になる）
	scene->BeginRender(false);
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(slashPipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	const D3D12_VERTEX_BUFFER_VIEW view = { vertexBuffer_->GetGPUVirtualAddress() + sizeof(Vertex) * kScreenVertexStart, sizeof(Vertex) * 3, sizeof(Vertex) };
	commandList->IASetVertexBuffers(0, 1, &view);
	commandList->SetGraphicsRoot32BitConstants(kRootConstants, kConstantCount, &constants, 0);
	commandList->SetGraphicsRootDescriptorTable(kRootFrame, frame_->GetGPUHandle());
	commandList->SetGraphicsRootDescriptorTable(kRootDepth, ctx.srvManager->GetGPUDescriptorHandle(ctx.view->GetGBuffer()->GetDepthSRVIndex()));
	commandList->DrawInstanced(3, 1, 0, 0);
	scene->EndRender();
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

void FrameCutPass::DrawCells(const KCE::RenderPassContext& ctx)
{
	const FrameCut& cut = FrameCut::GetInstance();
	vertexCount_ = 0;
	constexpr float kHalf = 0.5f / static_cast<float>(kCellRows);
	for (size_t n = 0; n < kCellRows * kCellColumns; ++n)
	{
		const Vector2 center = { (static_cast<float>(n % kCellColumns) * 2.0f + 1.0f) * kHalf, (static_cast<float>(n / kCellColumns) * 2.0f + 1.0f) * kHalf };
		const Vector2 away = center - kImpact;
		const float distance = (std::max)(std::sqrt(away.x * away.x + away.y * away.y), kEpsilon);
		const float delay = distance * kCellDelayPerDistance + Hash01(n * 3) * kCellDelayRange;
		const float t = (std::max)(cut.shatterSec_ - delay, 0.0f);
		const float life = (std::max)(cut.cellLifeSec_ - delay, kEpsilon) * (kCellLifeMin + (1.0f - kCellLifeMin) * Hash01(n * 3 + 1));
		const float progress = t / life;
		if (progress >= 1.0f)
		{
			continue;
		}

		Vector2 offset = away / distance * ((kCellSpeedMin + kCellSpeedRange * Hash01(n * 5 + 2)) * t);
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
			return Vertex{ ToClip(moved), { corner.x / kAspect, corner.y }, { 1.0f, 1.0f, 1.0f, remain }, { edge, rim, kKindFrame } };
		};
		constexpr float kCorners[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
		for (size_t i = 0; i < 4; ++i)
		{
			const float* a = kCorners[i];
			const float* b = kCorners[(i + 1) % 4];
			PushTriangle(vertex(0.0f, 0.0f, kHalf), vertex(a[0], a[1], 0.0f), vertex(b[0], b[1], 0.0f));
		}
	}

	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	KCE::RenderTexture* scene = ctx.view->GetSceneColor();
	scene->BeginRender(false);
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(cellPipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	const D3D12_VERTEX_BUFFER_VIEW view = { vertexBuffer_->GetGPUVirtualAddress(), static_cast<UINT>(sizeof(Vertex) * vertexCount_), sizeof(Vertex) };
	commandList->IASetVertexBuffers(0, 1, &view);
	commandList->SetGraphicsRootDescriptorTable(kRootFrame, frame_->GetGPUHandle());
	commandList->SetGraphicsRootDescriptorTable(kRootDepth, ctx.srvManager->GetGPUDescriptorHandle(ctx.view->GetGBuffer()->GetDepthSRVIndex()));
	commandList->DrawInstanced(static_cast<UINT>(vertexCount_), 1, 0, 0);
	scene->EndRender();
}

