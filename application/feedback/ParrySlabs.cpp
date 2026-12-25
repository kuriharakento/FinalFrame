#include "ParrySlabs.h"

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
#include "time/TimeManager.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr UINT kRootConstants = 0;
constexpr UINT kRootFrame = 1;
constexpr UINT kRootCount = 2;
constexpr KCE::Vector4 kClearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/ParrySlabs.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/ParrySlabs.PS.hlsl";
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kEpsilon = 1e-4f;

// surface.x。シェーダーと合わせる
constexpr float kKindTop = 0.0f;
constexpr float kKindSide = 1.0f;
constexpr float kKindPit = 2.0f;
constexpr float kKindChunk = 3.0f;
constexpr float kKindSplinter = 4.0f;

// 石板の輪。境目の半径（全体の半径に対する割合）、枚数、持ち上がる高さの割合
constexpr size_t kRings = 3;
constexpr float kRingEdges[kRings + 1] = { 0.155f, 0.39f, 0.68f, 1.0f };
constexpr int kRingSlabs[kRings] = { 5, 7, 10 };
constexpr float kRingLift[kRings] = { 0.4f, 0.85f, 1.0f };
// 弧の分け方と、角度の境目を散らす割合、すき間（m）
constexpr int kArcSteps = 3;
constexpr float kAngleJitter = 0.38f;
constexpr float kGap = 0.035f;
constexpr float kThickness = 0.95f;
// 外へ伝わる速さ（秒/m）と、上がりきるまで（秒）
constexpr float kWaveSecPerMeter = 0.018f;
constexpr float kRiseSec = 0.13f;
// 上がるときの行き過ぎと、石板ごとの高さ・傾きのばらつき
constexpr float kOvershoot = 1.9f;
constexpr float kLiftMin = 0.4f;
constexpr float kTiltOut = 0.2f;
constexpr float kTiltSide = 0.34f;
constexpr float kPushOut = 0.35f;
// カメラとの間を低くする。向きの幅（内積）と、残す高さの割合
constexpr float kCameraDotIn = 0.35f;
constexpr float kCameraDotOut = 0.9f;
constexpr float kCameraLift = 0.5f;
// 敵が飛んでいく道
constexpr float kLaneDotIn = 0.86f;
constexpr float kLaneDotOut = 0.97f;
constexpr float kLaneLift = 0.35f;
// 床と重ならないように、少しだけ浮かせる高さ（m）
constexpr float kRestLift = 0.035f;
constexpr float kPitLift = 0.025f;
// 穴の底。円の分け方と、内側の半径の割合、外へはみ出す割合
constexpr int kPitSteps = 48;
constexpr float kPitInner = 0.11f;
constexpr float kPitOuter = 1.12f;
constexpr float kPitInSec = 0.05f;
constexpr float kPitOutSec = 0.3f;

// かけら
constexpr float kChunkLife = 0.85f;
constexpr float kChunkSizeMin = 0.05f;
constexpr float kChunkSizeMax = 0.17f;
constexpr float kChunkOutMin = 1.5f;
constexpr float kChunkOutMax = 8.0f;
constexpr float kChunkUpMin = 3.0f;
constexpr float kChunkUpMax = 9.5f;
constexpr float kChunkGravity = 17.0f;
constexpr float kChunkSpin = 13.0f;
constexpr float kChunkStart = 1.1f;
constexpr int kSplinterEvery = 3;
constexpr Vector3 kSplinterShape = { 0.22f, 0.22f, 1.5f };

/** @brief ParrySlabs.VS / PS の定数と同じ並び */
struct SlabConstants
{
	KCE::Matrix4x4 viewProjection;
	Vector3 camera;
	float bodyCount;
	Vector3 center;
	float age;
	float radius;
	float glow;
	// PARRY_LOOK_TRIAL
	float look;
	float turn;
	Vector4 bodies[ParrySlabs::kMaxBodies];
};
constexpr size_t kConstantAlign = 256;
constexpr size_t kConstantBytes = (sizeof(SlabConstants) + kConstantAlign - 1) / kConstantAlign * kConstantAlign;

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

/** @brief 番号から決まる 0〜1 のばらつき。毎フレーム同じ値になる */
float Hash01(unsigned int seed, unsigned int index, unsigned int salt)
{
	unsigned int n = seed * 374761393u + index * 668265263u + salt * 2246822519u;
	n = (n ^ (n >> 13)) * 1274126177u;
	n ^= n >> 16;
	return static_cast<float>(n & 0xFFFFu) / 65535.0f;
}

/** @brief 0 → 行き過ぎて → 1 */
float EaseOutBack(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f) - 1.0f;
	return 1.0f + (kOvershoot + 1.0f) * x * x * x + kOvershoot * x * x;
}

/** @brief axis（単位）のまわりに回す */
Vector3 Rotate(const Vector3& v, const Vector3& axis, float radians)
{
	const float c = std::cos(radians);
	const float s = std::sin(radians);
	const float along = (axis.x * v.x + axis.y * v.y + axis.z * v.z) * (1.0f - c);
	return v * c + Vector3{ axis.y * v.z - axis.z * v.y, axis.z * v.x - axis.x * v.z, axis.x * v.y - axis.y * v.x } * s + axis * along;
}
} // namespace

// ------------------------------------------------------------
// 状態
// ------------------------------------------------------------
ParrySlabs& ParrySlabs::GetInstance()
{
	static ParrySlabs instance;
	return instance;
}

void ParrySlabs::Play(const Vector3& feet, const Vector3& direction, const Shape& shape)
{
	shape_ = shape;
	feet_ = feet;
	direction_ = direction;
	age_ = 0.0f;
	++seed_;
	active_ = true;
}

void ParrySlabs::Update(float realDt, const Vector4* bodies, size_t bodyCount)
{
	if (!active_)
	{
		return;
	}
	age_ += realDt;
	bodyCount_ = (std::min)(bodyCount, bodies_.size());
	std::copy_n(bodies, bodyCount_, bodies_.begin());
	const float slabEnd = shape_.radius * kWaveSecPerMeter + kRiseSec + shape_.holdSec + shape_.fallSec;
	active_ = age_ < (std::max)(slabEnd, kChunkLife);
}

// ------------------------------------------------------------
// 描画
// ------------------------------------------------------------
ParrySlabPass::~ParrySlabPass() = default;

bool ParrySlabPass::ShouldExecute(const KCE::RenderPassContext& ctx) const
{
	// 最初の1回は、成功した瞬間に引っかからないように先に作っておく。ポーズ中は元の画面を見せる
	const bool shows = ParrySlabs::GetInstance().IsActive() && !KCE::TimeManager::GetInstance().GameClock().IsPaused();
	return enabled_ && ctx.view && ctx.view->IsValid() && (!created_ || shows);
}

bool ParrySlabPass::Create(const KCE::RenderPassContext& ctx)
{
	created_ = true;
	dxCommon_ = ctx.dxCommon;
	width_ = ctx.view->GetWidth();
	height_ = ctx.view->GetHeight();
	frame_ = std::make_unique<KCE::RenderTexture>();
	frame_->Initialize(dxCommon_, ctx.srvManager, width_, height_, KCE::kSceneColorFormat, kClearColor);
	vertexBuffer_ = dxCommon_->CreateBufferResource(sizeof(Vertex) * kMaxVertices);
	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&vertices_));
	constantBuffer_ = dxCommon_->CreateBufferResource(kConstantBytes);
	constantBuffer_->Map(0, nullptr, &mappedConstants_);

	CD3DX12_DESCRIPTOR_RANGE frameRange;
	frameRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	CD3DX12_ROOT_PARAMETER params[kRootCount]{};
	params[kRootConstants].InitAsConstantBufferView(0);
	params[kRootFrame].InitAsDescriptorTable(1, &frameRange, D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(_countof(params), params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

	std::string error;
	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	const auto vs = dxCommon_->TryCompileShader(kVertexShaderPath, L"vs_6_0", &error);
	const auto ps = vs ? dxCommon_->TryCompileShader(kPixelShaderPath, L"ps_6_0", &error) : nullptr;
	if (!vs || !ps
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon_->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("ParrySlabPass: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	const D3D12_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, rest), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, surface), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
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
	D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
	blend.BlendEnable = TRUE;
	blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	// 出力先のアルファは触らない
	blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
	blend.DestBlendAlpha = D3D12_BLEND_ONE;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("ParrySlabPass: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void ParrySlabPass::Execute(const KCE::RenderPassContext& ctx)
{
	if (!created_)
	{
		Create(ctx);
	}
	const ParrySlabs& slabs = ParrySlabs::GetInstance();
	KCE::Camera* camera = ctx.cameraManager ? ctx.cameraManager->GetActiveCamera() : nullptr;
	KCE::GBuffer* gBuffer = ctx.view->GetGBuffer();
	if (!pipeline_ || !slabs.IsActive() || !camera || !gBuffer)
	{
		return;
	}
	if (ctx.view->GetWidth() != width_ || ctx.view->GetHeight() != height_)
	{
		width_ = ctx.view->GetWidth();
		height_ = ctx.view->GetHeight();
		frame_->Resize(width_, height_);
	}
	BuildVertices(slabs, camera->GetTranslate());
	if (vertexCount_ == 0)
	{
		return;
	}
	KCE::RenderTexture* scene = ctx.view->GetSceneColor();
	frame_->CopyFrom(*scene);

	SlabConstants constants{};
	constants.viewProjection = camera->GetViewProjectionMatrix();
	constants.camera = camera->GetTranslate();
	constants.bodyCount = static_cast<float>(slabs.bodyCount_);
	constants.center = slabs.feet_;
	constants.age = slabs.age_;
	constants.radius = slabs.shape_.radius;
	constants.glow = slabs.shape_.glow;
	constants.look = static_cast<float>(slabs.shape_.look);
	constants.turn = std::atan2(slabs.direction_.x, slabs.direction_.z);
	std::copy(slabs.bodies_.begin(), slabs.bodies_.end(), constants.bodies);
	std::memcpy(mappedConstants_, &constants, sizeof(constants));

	// 後ろの半透明のパスも同じ描画先を使うので、描き終わっても閉じない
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
	commandList->SetGraphicsRootConstantBufferView(kRootConstants, constantBuffer_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(kRootFrame, frame_->GetGPUHandle());
	commandList->DrawInstanced(static_cast<UINT>(vertexCount_), 1, 0, 0);
}

// ------------------------------------------------------------
// 形
// ------------------------------------------------------------
void ParrySlabPass::PushQuad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d)
{
	constexpr size_t kQuadVertices = 6;
	if (vertexCount_ + kQuadVertices > kMaxVertices)
	{
		return;
	}
	for (const Vertex* v : { &a, &b, &c, &a, &c, &d })
	{
		vertices_[vertexCount_++] = *v;
	}
}

void ParrySlabPass::BuildVertices(const ParrySlabs& slabs, const Vector3& camera)
{
	vertexCount_ = 0;
	if (slabs.shape_.look != 0)
	{
		BuildTrial(slabs, camera); // PARRY_LOOK_TRIAL
		return;
	}
	PushPit(slabs);
	PushSlabs(slabs, camera);
	PushChunks(slabs);
}

void ParrySlabPass::PushPit(const ParrySlabs& slabs)
{
	// 石板が落ちきる前に消えると、元の床が見えてしまう。石板と一緒に薄くする
	const ParrySlabs::Shape& shape = slabs.shape_;
	const float end = shape.radius * kWaveSecPerMeter + kRiseSec + shape.holdSec + shape.fallSec;
	const float alpha = Smooth(slabs.age_ / kPitInSec) * (1.0f - Smooth((slabs.age_ - (end - kPitOutSec)) / kPitOutSec));
	if (alpha <= 0.0f)
	{
		return;
	}
	const float inner = shape.radius * kPitInner;
	const float outer = shape.radius * kPitOuter;
	const auto at = [&](int step, float radius)
	{
		const float angle = kTwoPi * static_cast<float>(step) / static_cast<float>(kPitSteps);
		const Vector3 p = slabs.feet_ + Vector3{ std::cos(angle) * radius, kPitLift, std::sin(angle) * radius };
		return Vertex{ p, p, { 0.0f, 1.0f, 0.0f }, { kKindPit, 0.0f, shape.glow, alpha } };
	};
	for (int i = 0; i < kPitSteps; ++i)
	{
		PushQuad(at(i, inner), at(i, outer), at(i + 1, outer), at(i + 1, inner));
	}
}

void ParrySlabPass::PushSlabs(const ParrySlabs& slabs, const Vector3& camera)
{
	const ParrySlabs::Shape& shape = slabs.shape_;
	Vector3 toCamera = { camera.x - slabs.feet_.x, 0.0f, camera.z - slabs.feet_.z };
	toCamera = toCamera / (std::max)(std::sqrt(toCamera.x * toCamera.x + toCamera.z * toCamera.z), kEpsilon);
	const auto random = [&](unsigned int index, unsigned int salt) { return Hash01(slabs.seed_, index, salt); };
	unsigned int slab = 0;
	for (size_t ring = 0; ring < kRings; ++ring)
	{
		const float r0 = shape.radius * kRingEdges[ring];
		const float r1 = shape.radius * kRingEdges[ring + 1];
		const int count = kRingSlabs[ring];
		const float width = kTwoPi / static_cast<float>(count);
		const float turn = random(static_cast<unsigned int>(ring), 9) * kTwoPi;
		const auto edge = [&](int i)
		{
			return turn + width * (static_cast<float>(i) + kAngleJitter * (random(static_cast<unsigned int>(ring * 32 + i % count), 10) - 0.5f));
		};
		for (int i = 0; i < count; ++i, ++slab)
		{
			const float a0 = edge(i);
			const float a1 = edge(i + 1) + (i + 1 == count ? kTwoPi - width * static_cast<float>(count) : 0.0f);
			const float mid = (a0 + a1) * 0.5f;
			const Vector3 radial = { std::cos(mid), 0.0f, std::sin(mid) };
			const Vector3 tangent = { -radial.z, 0.0f, radial.x };
			const float rMid = (r0 + r1) * 0.5f;
			if (shape.look != 0 && !(ParrySlabs::IsOnStage(slabs.feet_ + Vector3{ std::cos(a0), 0.0f, std::sin(a0) } * r1) && ParrySlabs::IsOnStage(slabs.feet_ + Vector3{ std::cos(a1), 0.0f, std::sin(a1) } * r1)))
			{
				continue; // PARRY_LOOK_TRIAL
			}

			// 内側から順に跳ね上がって、少し止まって、重く落ちる
			const float t = slabs.age_ - r0 * kWaveSecPerMeter;
			const float fall = std::clamp((t - kRiseSec - shape.holdSec) / (std::max)(shape.fallSec, kEpsilon), 0.0f, 1.0f);
			const float up = t <= 0.0f ? 0.0f : EaseOutBack(t / kRiseSec) * (1.0f - fall * fall);
			if (up <= 0.0f)
			{
				continue;
			}
			const float cameraSide = Smooth((radial.x * toCamera.x + radial.z * toCamera.z - kCameraDotIn) / (kCameraDotOut - kCameraDotIn));
			const float lane = Smooth((radial.x * slabs.direction_.x + radial.z * slabs.direction_.z - kLaneDotIn) / (kLaneDotOut - kLaneDotIn));
			const float calm = (std::min)(1.0f - (1.0f - kCameraLift) * cameraSide, 1.0f - (1.0f - kLaneLift) * lane);
			const float height = shape.lift * kRingLift[ring] * (kLiftMin + (1.0f - kLiftMin) * random(slab, 1)) * calm * up;
			const float tiltOut = kTiltOut * (0.35f + 0.65f * random(slab, 2)) * calm * up;
			const float tiltSide = kTiltSide * (random(slab, 3) * 2.0f - 1.0f) * calm * up;
			const Vector3 pivot = slabs.feet_ + radial * rMid;
			const Vector3 shift = radial * (kPushOut * calm * up) + Vector3{ 0.0f, kRestLift + height, 0.0f };

			const auto turnVector = [&](const Vector3& v) { return Rotate(Rotate(v, tangent, -tiltOut), radial, tiltSide); };
			// depth は上の面からの深さ（0〜1）
			const auto at = [&](float radius, float angle, float depth, const Vector3& normal, float kind)
			{
				const Vector3 rest = slabs.feet_ + Vector3{ std::cos(angle) * radius, 0.0f, std::sin(angle) * radius };
				const Vector3 local = rest - pivot - Vector3{ 0.0f, kThickness * depth, 0.0f };
				return Vertex{ pivot + turnVector(local) + shift, rest, turnVector(normal), { kind, depth, shape.glow * (std::min)(up, 1.0f), 1.0f } };
			};
			const float in = r0 + kGap;
			const float out = r1 - kGap;
			const float from = a0 + kGap / rMid;
			const float to = a1 - kGap / rMid;
			const Vector3 above = { 0.0f, 1.0f, 0.0f };
			for (int s = 0; s < kArcSteps; ++s)
			{
				const float b0 = from + (to - from) * static_cast<float>(s) / static_cast<float>(kArcSteps);
				const float b1 = from + (to - from) * static_cast<float>(s + 1) / static_cast<float>(kArcSteps);
				PushQuad(at(in, b0, 0.0f, above, kKindTop), at(out, b0, 0.0f, above, kKindTop), at(out, b1, 0.0f, above, kKindTop), at(in, b1, 0.0f, above, kKindTop));
				PushQuad(at(out, b0, 0.0f, radial, kKindSide), at(out, b0, 1.0f, radial, kKindSide), at(out, b1, 1.0f, radial, kKindSide), at(out, b1, 0.0f, radial, kKindSide));
				const Vector3 back = radial * -1.0f;
				PushQuad(at(in, b0, 0.0f, back, kKindSide), at(in, b0, 1.0f, back, kKindSide), at(in, b1, 1.0f, back, kKindSide), at(in, b1, 0.0f, back, kKindSide));
			}
			PushQuad(at(in, from, 0.0f, tangent * -1.0f, kKindSide), at(in, from, 1.0f, tangent * -1.0f, kKindSide), at(out, from, 1.0f, tangent * -1.0f, kKindSide), at(out, from, 0.0f, tangent * -1.0f, kKindSide));
			PushQuad(at(in, to, 0.0f, tangent, kKindSide), at(in, to, 1.0f, tangent, kKindSide), at(out, to, 1.0f, tangent, kKindSide), at(out, to, 0.0f, tangent, kKindSide));
		}
	}
}

void ParrySlabPass::PushChunks(const ParrySlabs& slabs)
{
	if (slabs.age_ >= kChunkLife)
	{
		return;
	}
	const auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
	const float t = slabs.age_;
	const float remain = 1.0f - std::pow(t / kChunkLife, 4.0f);
	for (int i = 0; i < slabs.shape_.chunks; ++i)
	{
		const auto random = [&](unsigned int salt) { return Hash01(slabs.seed_, static_cast<unsigned int>(i) + 500u, salt); };
		const float angle = kTwoPi * random(1);
		const Vector3 radial = { std::cos(angle), 0.0f, std::sin(angle) };
		const float up = lerp(kChunkUpMin, kChunkUpMax, random(2));
		Vector3 center = slabs.feet_ + radial * (kChunkStart + lerp(kChunkOutMin, kChunkOutMax, random(3)) * t);
		center.y += (std::max)(up * t - kChunkGravity * 0.5f * t * t, kRestLift);
		const bool splinter = i % kSplinterEvery == 0;
		const float size = lerp(kChunkSizeMin, kChunkSizeMax, random(4) * random(4)) * remain;
		const Vector3 half = splinter ? kSplinterShape * size : Vector3{ size, size * lerp(0.4f, 1.0f, random(5)), size };
		const Vector3 axis = { std::cos(angle * 3.0f), 0.0f, std::sin(angle * 3.0f) };
		const float spin = kChunkSpin * (0.4f + random(6)) * t + angle;
		const Vector3 x = Rotate({ 1.0f, 0.0f, 0.0f }, axis, spin);
		const Vector3 y = Rotate({ 0.0f, 1.0f, 0.0f }, axis, spin);
		const Vector3 z = Rotate({ 0.0f, 0.0f, 1.0f }, axis, spin);
		const Vector3 sides[3] = { x * half.x, y * half.y, z * half.z };
		const Vector3 normals[3] = { x, y, z };
		for (size_t face = 0; face < 6; ++face)
		{
			const float sign = face < 3 ? 1.0f : -1.0f;
			const size_t n = face % 3;
			const Vector3 u = sides[(n + 1) % 3];
			const Vector3 v = sides[(n + 2) % 3];
			const auto at = [&](float a, float b)
			{
				return Vertex{ center + sides[n] * sign + u * a + v * b, center, normals[n] * sign, { splinter ? kKindSplinter : kKindChunk, 0.0f, slabs.shape_.glow, 1.0f } };
			};
			PushQuad(at(-1.0f, -1.0f), at(1.0f, -1.0f), at(1.0f, 1.0f), at(-1.0f, 1.0f));
		}
	}
}
