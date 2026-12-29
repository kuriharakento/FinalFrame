#include "EnemyShield.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <string>

#include "DirectXTex/d3dx12.h"
#include "base/Camera.h"
#include "base/DirectXCommon.h"
#include "base/Logger.h"
#include "base/RenderTexture.h"
#include "graphics/RenderFormats.h"
#include "graphics/deferred/GBuffer.h"
#include "graphics/view/RenderView.h"
#include "manager/scene/CameraManager.h"
#include "math/MatrixFunc.h"

namespace
{
using KCE::Vector3;

constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/EnemyShield.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/EnemyShield.PS.hlsl";
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;

// 体の中心から面までの距離・面の半分の幅と高さ・面の中心の高さ（体の中心から。m）
constexpr float kRadius = 0.98f;
constexpr float kHalfWidth = 0.46f;
constexpr float kHalfHeight = 0.92f;
constexpr float kLift = 0.08f;
// 弾いた面が押し出される距離（m）と、ふくらむ割合
constexpr float kHitPush = 0.16f;
constexpr float kHitGrow = 0.12f;
// 砕けた破片の飛ぶ速さ（m/秒）・跳ね上がり・落ちる速さ（m/秒^2）・回る速さ
constexpr float kShardSpeed = 3.4f;
constexpr float kShardRise = 1.6f;
constexpr float kShardGravity = 7.0f;
constexpr float kShardSpin = 9.0f;

/** @brief EnemyShield.VS / PS の定数と同じ並び */
struct ShieldConstants
{
	KCE::Matrix4x4 viewProjection;
	Vector3 camera;
	float pad;
};
constexpr size_t kConstantAlign = 256;
constexpr size_t kConstantBytes = (sizeof(ShieldConstants) + kConstantAlign - 1) / kConstantAlign * kConstantAlign;
} // namespace

EnemyShields& EnemyShields::GetInstance()
{
	static EnemyShields instance;
	return instance;
}

void EnemyShields::Submit(const EnemyShieldLook& look)
{
	if (count_ < looks_.size())
	{
		looks_[count_++] = look;
	}
}

bool EnemyShieldPass::ShouldExecute(const KCE::RenderPassContext& ctx) const
{
	// 最初の1回は、盾持ちが出た瞬間に引っかからないように先に作っておく
	return enabled_ && ctx.view && ctx.view->IsValid() && (!created_ || EnemyShields::GetInstance().count_ > 0);
}

bool EnemyShieldPass::Create(const KCE::RenderPassContext& ctx)
{
	created_ = true;
	dxCommon_ = ctx.dxCommon;
	vertexBuffer_ = dxCommon_->CreateBufferResource(sizeof(Vertex) * kMaxVertices);
	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&vertices_));
	constantBuffer_ = dxCommon_->CreateBufferResource(kConstantBytes);
	constantBuffer_->Map(0, nullptr, &mappedConstants_);

	CD3DX12_ROOT_PARAMETER param{};
	param.InitAsConstantBufferView(0);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

	std::string error;
	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	const auto vs = dxCommon_->TryCompileShader(kVertexShaderPath, L"vs_6_0", &error);
	const auto ps = vs ? dxCommon_->TryCompileShader(kPixelShaderPath, L"ps_6_0", &error) : nullptr;
	if (!vs || !ps
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon_->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("EnemyShieldPass: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	const D3D12_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, rim), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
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
	desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	auto& target = desc.BlendState.RenderTarget[0];
	target.BlendEnable = TRUE;
	target.SrcBlend = D3D12_BLEND_ONE;
	target.DestBlend = D3D12_BLEND_ONE;
	// 出力先のアルファは触らない
	target.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("EnemyShieldPass: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void EnemyShieldPass::Execute(const KCE::RenderPassContext& ctx)
{
	if (!created_)
	{
		Create(ctx);
	}
	const EnemyShields& shields = EnemyShields::GetInstance();
	KCE::Camera* camera = ctx.cameraManager ? ctx.cameraManager->GetActiveCamera() : nullptr;
	KCE::GBuffer* gBuffer = ctx.view->GetGBuffer();
	if (!pipeline_ || shields.count_ == 0 || !camera || !gBuffer)
	{
		return;
	}
	BuildVertices(shields);
	// シーンを抜けた後に残らないように、描いたら空にする
	EnemyShields::GetInstance().Begin();
	if (vertexCount_ == 0)
	{
		return;
	}
	ShieldConstants constants{};
	constants.viewProjection = camera->GetViewProjectionMatrix();
	constants.camera = camera->GetTranslate();
	std::memcpy(mappedConstants_, &constants, sizeof(constants));

	// 後ろの半透明のパスも同じ描画先を使うので、描き終わっても閉じない
	KCE::RenderTexture* scene = ctx.view->GetSceneColor();
	scene->BeginRender(false);
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	const D3D12_CPU_DESCRIPTOR_HANDLE rtv = scene->GetRTVHandle();
	const D3D12_CPU_DESCRIPTOR_HANDLE dsv = gBuffer->GetDSVHandle();
	commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	const D3D12_VERTEX_BUFFER_VIEW view = { vertexBuffer_->GetGPUVirtualAddress(), static_cast<UINT>(sizeof(Vertex) * vertexCount_), sizeof(Vertex) };
	commandList->IASetVertexBuffers(0, 1, &view);
	commandList->SetGraphicsRootConstantBufferView(0, constantBuffer_->GetGPUVirtualAddress());
	commandList->DrawInstanced(static_cast<UINT>(vertexCount_), 1, 0, 0);
}

void EnemyShieldPass::BuildVertices(const EnemyShields& shields)
{
	vertexCount_ = 0;
	for (size_t i = 0; i < shields.count_; ++i)
	{
		PushShield(shields.looks_[i]);
	}
}

void EnemyShieldPass::PushShield(const EnemyShieldLook& look)
{
	const bool broken = look.breakAge >= 0.0f;
	const float t = broken ? look.breakAge : 0.0f;
	const float remain = broken ? 1.0f - t / EnemyShields::kBreakSec : 1.0f;
	if (remain <= 0.0f)
	{
		return;
	}
	const bool hit = look.hitAge >= 0.0f && look.hitAge < EnemyShields::kHitSec;
	// 弾いた向きにいちばん近い面だけが反応する
	size_t struck = kPanels;
	float best = -2.0f;
	for (size_t i = 0; hit && i < kPanels; ++i)
	{
		const float angle = look.turn + kTwoPi * static_cast<float>(i) / static_cast<float>(kPanels);
		const float facing = std::cos(angle) * look.hitDirection.x + std::sin(angle) * look.hitDirection.z;
		if (facing > best)
		{
			best = facing;
			struck = i;
		}
	}
	for (size_t i = 0; i < kPanels; ++i)
	{
		const float angle = look.turn + kTwoPi * static_cast<float>(i) / static_cast<float>(kPanels);
		const Vector3 normal = { std::cos(angle), 0.0f, std::sin(angle) };
		const Vector3 side = { -normal.z, 0.0f, normal.x };
		const float k = i == struck ? 1.0f - look.hitAge / EnemyShields::kHitSec : 0.0f;
		const float grow = 1.0f + kHitGrow * k;
		const Vector3 middle = look.center + normal * (kRadius + kHitPush * k) + Vector3{ 0.0f, kLift, 0.0f };
		// 上下がとがった縦長の六角
		const auto corner = [&](size_t c)
		{
			constexpr float kX[6] = { 0.0f, 1.0f, 1.0f, 0.0f, -1.0f, -1.0f };
			constexpr float kY[6] = { 1.0f, 0.56f, -0.56f, -1.0f, -0.56f, 0.56f };
			return middle + side * (kX[c % 6] * kHalfWidth * grow) + Vector3{ 0.0f, kY[c % 6] * kHalfHeight * grow, 0.0f };
		};
		for (size_t c = 0; c < 6; ++c)
		{
			Vector3 points[3] = { middle, corner(c), corner(c + 1) };
			if (broken)
			{
				// 三角の破片ごとに、外へ飛んで回りながら落ちる
				const Vector3 centroid = (points[0] + points[1] + points[2]) / 3.0f;
				const Vector3 away = normal + (centroid - middle) * 1.5f;
				const float speed = kShardSpeed * (0.7f + 0.15f * static_cast<float>((c * 5 + i * 3) % 5));
				const Vector3 moved = centroid + away * (speed * t * remain) + Vector3{ 0.0f, kShardRise * t - kShardGravity * t * t * 0.5f, 0.0f };
				const float spin = kShardSpin * t * ((c + i) % 2 == 0 ? 1.0f : -1.0f);
				const float cs = std::cos(spin);
				const float sn = std::sin(spin);
				for (Vector3& p : points)
				{
					const Vector3 local = (p - centroid) * remain;
					const float along = local.x * side.x + local.z * side.z;
					const Vector3 out = local - side * along;
					p = moved + out + side * (along * cs - local.y * sn) + Vector3{ 0.0f, along * sn + local.y * cs, 0.0f };
				}
			}
			if (vertexCount_ + 3 > kMaxVertices)
			{
				return;
			}
			const float fade = broken ? remain : 1.0f;
			const float flash = broken ? (std::max)(1.0f - t / EnemyShields::kHitSec, 0.0f) : k;
			// 割れた破片は、外周だけでなく割れ目も光る
			const float centerRim = broken ? 0.55f : 0.0f;
			vertices_[vertexCount_++] = { points[0], normal, centerRim, flash, fade };
			vertices_[vertexCount_++] = { points[1], normal, 1.0f, flash, fade };
			vertices_[vertexCount_++] = { points[2], normal, 1.0f, flash, fade };
		}
	}
}
