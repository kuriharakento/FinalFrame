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
constexpr float kHitPush = 0.1f;
constexpr float kHitGrow = 0.05f;
// 砕けた破片が飛ぶ距離（m）・跳ね上がり（m/秒）・落ちる速さ（m/秒^2）・回る速さ
constexpr float kShardReach = 3.2f;
constexpr float kShardRise = 3.0f;
constexpr float kShardGravity = 7.0f;
constexpr float kShardSpin = 7.0f;
// ひびの間の震え（m）と速さ、割れ目のすき間（面の大きさに対する割合）
constexpr float kCrackShake = 0.035f;
constexpr float kCrackRate = 60.0f;
constexpr float kCrackGap = 0.14f;
// 自機の体の中心の高さと、重なる範囲（m）。重なった面に残す濃さ
constexpr float kPlayerCenter = 1.0f;
constexpr float kPlayerRadius = 1.1f;
constexpr float kCoveredFade = 0.25f;

float Dot(const Vector3& a, const Vector3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

/** @brief カメラから見て、自機の手前に重なるほど 1 に近い */
float Covers(const Vector3& position, const Vector3& camera, const Vector3& body)
{
	const Vector3 to = position - camera;
	const Vector3 toBody = body - camera;
	const float range = std::sqrt(Dot(to, to));
	if (range <= 0.001f || range > std::sqrt(Dot(toBody, toBody)) + kPlayerRadius)
	{
		return 0.0f;
	}
	const Vector3 ray = to / range;
	const Vector3 aside = toBody - ray * Dot(toBody, ray);
	return std::clamp(2.0f - std::sqrt(Dot(aside, aside)) / kPlayerRadius * 1.5f, 0.0f, 1.0f);
}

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
		{ "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, spotSide), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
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
	BuildVertices(shields, camera->GetTranslate());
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

void EnemyShieldPass::BuildVertices(const EnemyShields& shields, const Vector3& camera)
{
	vertexCount_ = 0;
	for (size_t i = 0; i < shields.count_; ++i)
	{
		PushShield(shields.looks_[i], camera);
	}
}

void EnemyShieldPass::PushShield(const EnemyShieldLook& look, const Vector3& camera)
{
	const bool broken = look.breakAge >= 0.0f;
	if (broken && look.breakAge >= EnemyShields::kBreakSec)
	{
		return;
	}
	// ひびで止まっている間と、散っている間
	const bool cracked = broken && look.breakAge < EnemyShields::kCrackSec;
	const bool scattering = broken && !cracked;
	const float t = scattering ? look.breakAge - EnemyShields::kCrackSec : 0.0f;
	const float u = t / EnemyShields::kScatterSec;
	const bool hit = !broken && look.hitAge >= 0.0f && look.hitAge < EnemyShields::kHitSec;

	const float length = std::sqrt(look.hitDirection.x * look.hitDirection.x + look.hitDirection.z * look.hitDirection.z);
	const Vector3 toward = length > 0.001f ? Vector3{ look.hitDirection.x / length, 0.0f, look.hitDirection.z / length } : Vector3{ 0.0f, 0.0f, 1.0f };
	const Vector3 hitPoint = look.center + toward * kRadius + Vector3{ 0.0f, kLift, 0.0f };
	const Vector3 player = look.playerFeet + Vector3{ 0.0f, kPlayerCenter, 0.0f };

	// 弾いた向きにいちばん近い面だけが反応する
	size_t struck = kPanels;
	float best = -2.0f;
	for (size_t i = 0; hit && i < kPanels; ++i)
	{
		const float angle = look.turn + kTwoPi * static_cast<float>(i) / static_cast<float>(kPanels);
		const float facing = std::cos(angle) * toward.x + std::sin(angle) * toward.z;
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
		Vector3 middle = look.center + normal * (kRadius + kHitPush * k) + Vector3{ 0.0f, kLift, 0.0f };
		if (cracked)
		{
			middle = middle + side * (std::sin(look.breakAge * kCrackRate + static_cast<float>(i) * 2.0f) * kCrackShake);
		}
		// 上下がとがった縦長の六角
		const auto corner = [&](size_t c)
		{
			constexpr float kX[6] = { 0.0f, 1.0f, 1.0f, 0.0f, -1.0f, -1.0f };
			constexpr float kY[6] = { 1.0f, 0.56f, -0.56f, -1.0f, -0.56f, 0.56f };
			return middle + side * (kX[c % 6] * kHalfWidth * grow) + Vector3{ 0.0f, kY[c % 6] * kHalfHeight * grow, 0.0f };
		};
		// 砕けた後は自機の方まで飛ぶので、薄くするのは体の周りにある間だけ
		const float cover = scattering ? 0.0f : Covers(middle, camera, player);
		const float keep = 1.0f - (1.0f - kCoveredFade) * cover;
		for (size_t c = 0; c < kTriangles; ++c)
		{
			Vector3 points[3] = { middle, corner(c), corner(c + 1) };
			const Vector3 centroid = (points[0] + points[1] + points[2]) / 3.0f;
			if (cracked)
			{
				// 割れ目が見えるように、三角ごとに少し縮める
				for (Vector3& p : points)
				{
					p = p + (centroid - p) * kCrackGap;
				}
			}
			else if (scattering)
			{
				// 三角の破片ごとに、外へ飛んで回りながら落ちる。最初に速く飛ぶ
				const Vector3 away = normal + (centroid - middle) * 0.9f;
				const float reach = kShardReach * (0.7f + 0.15f * static_cast<float>((c * 5 + i * 3) % 5)) * (1.0f - (1.0f - u) * (1.0f - u));
				const Vector3 moved = centroid + away * reach + Vector3{ 0.0f, kShardRise * t - kShardGravity * t * t * 0.5f, 0.0f };
				const float spin = kShardSpin * t * ((c + i) % 2 == 0 ? 1.0f : -1.0f);
				const float cs = std::cos(spin);
				const float sn = std::sin(spin);
				for (Vector3& p : points)
				{
					const Vector3 local = p - centroid;
					const float along = local.x * side.x + local.z * side.z;
					const Vector3 out = local - side * along;
					p = moved + out + side * (along * cs - local.y * sn) + Vector3{ 0.0f, along * sn + local.y * cs, 0.0f };
				}
			}
			if (vertexCount_ + 3 > kMaxVertices)
			{
				return;
			}
			// 散り際まではっきり見せて、最後にまとめて消す
			const float fade = scattering ? 1.0f - u * u * u : keep;
			const float flash = broken ? 0.0f : k * keep;
			// 割れた破片は、割れ目側の角も光る
			const float centerRim = broken ? 0.82f : 0.0f;
			for (size_t v = 0; v < 3; ++v)
			{
				const Vector3 offset = points[v] - hitPoint;
				vertices_[vertexCount_++] = { points[v], normal, v == 0 ? centerRim : 1.0f, flash, fade, Dot(offset, side), offset.y };
			}
		}
	}
}
