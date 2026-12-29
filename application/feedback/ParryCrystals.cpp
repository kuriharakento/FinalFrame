#include "ParryCrystals.h"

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
#include "time/TimeManager.h"

namespace
{
using KCE::Vector3;

constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/ParryCrystals.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/ParryCrystals.PS.hlsl";
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kEpsilon = 1e-4f;

// 飛ぶ速さ（m/秒）・減速・落ちる速さ・太さ（m）・太さに対する長さ・消えるまでの秒・回る速さ
constexpr float kSpeedMin = 9.0f;
constexpr float kSpeedMax = 28.0f;
constexpr float kDrag = 3.6f;
constexpr float kGravity = 3.4f;
constexpr float kWidthMin = 0.05f;
constexpr float kWidthMax = 0.32f;
constexpr float kLongRatio = 5.2f;
constexpr float kLifeMin = 0.45f;
constexpr float kLifeMax = 0.95f;
constexpr float kSpin = 9.0f;
constexpr int kSides = 4;
constexpr int kCyanEvery = 9;
// 上下の向きの幅。少し下から、ほぼ真上まで
constexpr float kRiseMin = -0.1f;
constexpr float kRiseMax = 1.1f;
// 小さいパリィでも残す、速さ・太さ・秒の割合
constexpr float kSmallSpeed = 1.0f;
constexpr float kSmallWidth = 0.7f;
constexpr float kSmallLife = 0.5f;
// 床に沈まない高さ（m）
constexpr float kFloorLift = 0.035f;
// カメラに近い結晶は小さくして、画面をふさがせない（m）
constexpr float kNearCameraIn = 3.0f;
constexpr float kNearCameraOut = 9.0f;
// 体の前に来た結晶を小さくする。はじけた瞬間だけは隠れてよい（秒）
constexpr float kClearDelaySec = 0.03f;
constexpr float kClearSec = 0.07f;
constexpr float kClearScale = 0.25f;
// 体の半径に対する、空ける範囲の割合
constexpr float kClearInner = 0.85f;
constexpr float kClearOuter = 1.25f;
constexpr float kPlayerRadius = 0.8f;
constexpr float kPlayerCenter = 1.0f;

/** @brief ParryCrystals.VS / PS の定数と同じ並び */
struct CrystalConstants
{
	KCE::Matrix4x4 viewProjection;
	Vector3 camera;
	float age;
	float invWidth;
	float invHeight;
};
constexpr size_t kConstantAlign = 256;
constexpr size_t kConstantBytes = (sizeof(CrystalConstants) + kConstantAlign - 1) / kConstantAlign * kConstantAlign;

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

float Lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

/** @brief 番号から決まる 0〜1 のばらつき。毎フレーム同じ値になる */
float Hash01(unsigned int seed, unsigned int index, unsigned int salt)
{
	unsigned int n = seed * 374761393u + index * 668265263u + salt * 2246822519u;
	n = (n ^ (n >> 13)) * 1274126177u;
	n ^= n >> 16;
	return static_cast<float>(n & 0xFFFFu) / 65535.0f;
}

float Dot(const Vector3& a, const Vector3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector3 Cross(const Vector3& a, const Vector3& b)
{
	return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

float Length(const Vector3& v)
{
	return std::sqrt(Dot(v, v));
}

Vector3 Unit(const Vector3& v)
{
	return v / (std::max)(Length(v), kEpsilon);
}

/** @brief axis（単位）のまわりに回す */
Vector3 Rotate(const Vector3& v, const Vector3& axis, float radians)
{
	const float c = std::cos(radians);
	return v * c + Cross(axis, v) * std::sin(radians) + axis * (Dot(axis, v) * (1.0f - c));
}

/** @brief カメラから見て、体の前にあるほど 1 に近い */
float Covers(const Vector3& position, const Vector3& camera, const Vector3& body, float radius)
{
	const Vector3 to = position - camera;
	const Vector3 toBody = body - camera;
	const float range = Length(to);
	if (radius <= 0.0f || range > Length(toBody) + radius)
	{
		return 0.0f;
	}
	const Vector3 ray = to / (std::max)(range, kEpsilon);
	const float aside = Length(toBody - ray * Dot(toBody, ray)) / radius;
	return 1.0f - Smooth((aside - kClearInner) / (kClearOuter - kClearInner));
}
} // namespace

// ------------------------------------------------------------
// 状態
// ------------------------------------------------------------
ParryCrystals& ParryCrystals::GetInstance()
{
	static ParryCrystals instance;
	return instance;
}

void ParryCrystals::Play(const Vector3& burst, float size, int count)
{
	burst_ = burst;
	size_ = size;
	count_ = count;
	age_ = 0.0f;
	++seed_;
	active_ = true;
}

void ParryCrystals::Update(float realDt, const Vector3& playerFeet, const Vector3& enemy, float enemyRadius)
{
	if (!active_)
	{
		return;
	}
	age_ += realDt;
	playerFeet_ = playerFeet;
	enemy_ = enemy;
	enemyRadius_ = enemyRadius;
	active_ = age_ < kLifeMax;
}

// ------------------------------------------------------------
// 描画
// ------------------------------------------------------------
ParryCrystalPass::~ParryCrystalPass() = default;

bool ParryCrystalPass::ShouldExecute(const KCE::RenderPassContext& ctx) const
{
	// 最初の1回は、成功した瞬間に引っかからないように先に作っておく。ポーズ中は元の画面を見せる
	const bool shows = ParryCrystals::GetInstance().IsActive() && !KCE::TimeManager::GetInstance().GameClock().IsPaused();
	return enabled_ && ctx.view && ctx.view->IsValid() && (!created_ || shows);
}

bool ParryCrystalPass::Create(const KCE::RenderPassContext& ctx)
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
		KCE::Logger::Log("ParryCrystalPass: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	const D3D12_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, face), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Vertex, cyan), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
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
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	// 出力先のアルファは触らない
	desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("ParryCrystalPass: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void ParryCrystalPass::Execute(const KCE::RenderPassContext& ctx)
{
	if (!created_)
	{
		Create(ctx);
	}
	const ParryCrystals& crystals = ParryCrystals::GetInstance();
	KCE::Camera* camera = ctx.cameraManager ? ctx.cameraManager->GetActiveCamera() : nullptr;
	KCE::GBuffer* gBuffer = ctx.view->GetGBuffer();
	if (!pipeline_ || !crystals.IsActive() || !camera || !gBuffer)
	{
		return;
	}
	BuildVertices(crystals, camera->GetTranslate());
	if (vertexCount_ == 0)
	{
		return;
	}
	CrystalConstants constants{};
	constants.viewProjection = camera->GetViewProjectionMatrix();
	constants.camera = camera->GetTranslate();
	constants.age = crystals.age_;
	constants.invWidth = 1.0f / static_cast<float>(ctx.view->GetWidth());
	constants.invHeight = 1.0f / static_cast<float>(ctx.view->GetHeight());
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

// ------------------------------------------------------------
// 形
// ------------------------------------------------------------
void ParryCrystalPass::BuildVertices(const ParryCrystals& crystals, const Vector3& camera)
{
	vertexCount_ = 0;
	const float t = crystals.age_;
	const float size = crystals.size_;
	const Vector3 player = crystals.playerFeet_ + Vector3{ 0.0f, kPlayerCenter, 0.0f };
	const float clear = (1.0f - kClearScale) * Smooth((t - kClearDelaySec) / kClearSec);
	for (int i = 0; i < crystals.count_; ++i)
	{
		const auto random = [&](unsigned int salt) { return Hash01(crystals.seed_, static_cast<unsigned int>(i), salt); };
		const float life = Lerp(kLifeMin, kLifeMax, random(1)) * Lerp(kSmallLife, 1.0f, size);
		if (t >= life)
		{
			continue;
		}
		// 花が開くように、全部の向きへ
		const float angle = kTwoPi * random(2);
		const Vector3 way = Unit({ std::cos(angle), Lerp(kRiseMin, kRiseMax, random(3)), std::sin(angle) });
		const float speed = Lerp(kSpeedMin, kSpeedMax, random(4) * random(4)) * Lerp(kSmallSpeed, 1.0f, size);
		Vector3 center = crystals.burst_ + way * (speed * (1.0f - std::exp(-kDrag * t)) / kDrag);
		center.y = (std::max)(center.y - kGravity * t * t, kFloorLift);
		const float remain = 1.0f - std::pow(t / life, 3.0f);
		const float nearCamera = Smooth((Length(center - camera) - kNearCameraIn) / (kNearCameraOut - kNearCameraIn));
		const float covers = (std::max)(Covers(center, camera, player, kPlayerRadius), Covers(center, camera, crystals.enemy_, crystals.enemyRadius_));
		const float width = Lerp(kWidthMin, kWidthMax, random(5) * random(5)) * remain * Lerp(kSmallWidth, 1.0f, size) * nearCamera * (1.0f - clear * covers);
		const Vector3 axis = Unit({ random(6) - 0.5f, random(7) - 0.5f, random(8) - 0.5f });
		PushCrystal(center, Rotate(way, axis, kSpin * (random(9) - 0.5f) * t), width, random(10) * kTwoPi, i % kCyanEvery == 0 ? 1.0f : 0.0f);
	}
}

void ParryCrystalPass::PushCrystal(const Vector3& center, const Vector3& along, float width, float turn, float cyan)
{
	constexpr size_t kCrystalVertices = static_cast<size_t>(kSides) * 2 * 3;
	if (vertexCount_ + kCrystalVertices > kMaxVertices)
	{
		return;
	}
	const bool upright = std::abs(along.y) > 0.9f;
	const Vector3 side = Unit(Cross(along, upright ? Vector3{ 1.0f, 0.0f, 0.0f } : Vector3{ 0.0f, 1.0f, 0.0f }));
	const Vector3 other = Cross(along, side);
	const Vector3 half = along * (width * kLongRatio * 0.5f);
	const auto corner = [&](int i)
	{
		const float angle = turn + kTwoPi * static_cast<float>(i) / static_cast<float>(kSides);
		return center + (side * std::cos(angle) + other * std::sin(angle)) * width;
	};
	for (int i = 0; i < kSides; ++i)
	{
		const Vector3 a = corner(i);
		const Vector3 b = corner(i + 1);
		for (const Vector3& tip : { center + half, center - half })
		{
			Vector3 normal = Unit(Cross(b - a, tip - a));
			normal = Dot(normal, a - center) < 0.0f ? normal * -1.0f : normal;
			vertices_[vertexCount_++] = { a, normal, { 0.0f, 0.0f }, cyan };
			vertices_[vertexCount_++] = { b, normal, { 1.0f, 0.0f }, cyan };
			vertices_[vertexCount_++] = { tip, normal, { 0.5f, 1.0f }, cyan };
		}
	}
}
