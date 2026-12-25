#include "SuccessLook.h"

#include <algorithm>
#include <cmath>
#include <cstring>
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
#include "manager/system/SrvManager.h"
#include "math/MatrixFunc.h"
#include "time/TimeManager.h"

namespace
{
using KCE::Vector2;
using KCE::Vector3;

constexpr UINT kRootConstants = 0;
constexpr UINT kRootFrame = 1;
constexpr UINT kRootDepth = 2;
constexpr UINT kRootCount = 3;
constexpr float kMinLength = 1e-4f;
// カメラの後ろの点は画面に置けないので、これより手前なら真ん中とみなす
constexpr float kMinDepth = 0.05f;
constexpr KCE::Vector4 kClearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/SuccessLook.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/SuccessLook.PS.hlsl";

/** @brief SuccessLook.PS.hlsl の LookConstants と同じ並び */
struct LookConstants
{
	KCE::Matrix4x4 invViewProjection;
	Vector3 player;
	float cyber;
	Vector3 enemy;
	float enemyRadius;
	Vector3 camera;
	float time;
	Vector3 companion;
	float companionRadius;
	Vector2 contact;
	float contactScale;
	float dark;
	float crackLength;
	float crackFree;
	float crackBody;
	float crackCount;
	Vector2 slashDirection;
	float slashLength;
	float slashWidth;
	float pop;
	float edgeChroma;
	float seed;
	float aspect;
	float silver;
	float cyberOutside;
	float gateRadius;
	float ringHeight;
	float ringRadius;
	float ringGlow;
	float gridCell;
	float gridGlow;
	Vector2 cutDirection;
	float cutSweep;
	float cutOpen;
	float cutSlide;
	float cutTurn;
	float cutGlow;
	float outline;
	Vector2 invTextureSize;
	float bodyCount;
	float vignette;
	float zoom;
	float cutFlash;
	float cutReveal;
	float cutLife;
	Vector2 burst;
	float burstScale;
	float burstSeed;
	float ink;
	float inkGold;
	float blast;
	float rays;
	float burstFlash;
	float bolt;
	float boltReach;
	float slabRadius;
	Vector2 cutOrigin;
	float inkZoom;
	// PARRY_LOOK_TRIAL ここから 9 個。消すときは padding を戻して、kConstantCount を 88 にする
	float trial;
	float trialAge;
	float trialLead;
	float trialSize;
	float trialReach;
	float trialSec;
	float trialSeed;
	float trialOutline;
	float trialBody;
	float trialEarly;
	float trialPadding[3];
	KCE::Vector4 bodies[SuccessLook::kMaxBodies];
};
constexpr size_t kConstantCount = 100 + 4 * SuccessLook::kMaxBodies;
static_assert(sizeof(LookConstants) == sizeof(float) * kConstantCount);
// 定数バッファの大きさは 256 の倍数と決まっている
constexpr size_t kConstantAlign = 256;
constexpr size_t kConstantBytes = (sizeof(LookConstants) + kConstantAlign - 1) / kConstantAlign * kConstantAlign;

/** @brief ワールドの点を、縦が 0〜1、横がアスペクト比までの座標にする */
Vector2 Project(const KCE::Matrix4x4& m, const Vector3& v, float aspect, float& outDepth)
{
	const float x = v.x * m.m[0][0] + v.y * m.m[1][0] + v.z * m.m[2][0] + m.m[3][0];
	const float y = v.x * m.m[0][1] + v.y * m.m[1][1] + v.z * m.m[2][1] + m.m[3][1];
	outDepth = v.x * m.m[0][3] + v.y * m.m[1][3] + v.z * m.m[2][3] + m.m[3][3];
	if (outDepth < kMinDepth)
	{
		return { aspect * 0.5f, 0.5f };
	}
	return { (x / outDepth * 0.5f + 0.5f) * aspect, 0.5f - y / outDepth * 0.5f };
}
} // namespace

SuccessLook& SuccessLook::GetInstance()
{
	static SuccessLook instance;
	return instance;
}

void SuccessLook::SetLook(const Look& look)
{
	look_ = look;
	active_ = look.cyber > 0.0f || look.cutSweep >= 0.0f || look.ringGlow > 0.0f || look.dark > 0.0f || look.crackFree > 0.0f || look.crackBody > 0.0f || look.slashWidth > 0.0f || look.pop > 0.0f || look.edgeChroma > 0.0f || look.ink > 0.0f || look.blast > 0.0f || look.rays > 0.0f || look.bolt > 0.0f
		|| look.trial.look != 0; // PARRY_LOOK_TRIAL
}

void SuccessLook::Stop()
{
	look_ = {};
	active_ = false;
}

SuccessLookPass::~SuccessLookPass() = default;

bool SuccessLookPass::ShouldExecute(const KCE::RenderPassContext& ctx) const
{
	// 最初の1回は、成功した瞬間に引っかからないように先に作っておく。ポーズ中は元の画面を見せる
	const bool shows = SuccessLook::GetInstance().IsActive() && !KCE::TimeManager::GetInstance().GameClock().IsPaused();
	return enabled_ && ctx.view && ctx.view->IsValid() && (!created_ || shows);
}

bool SuccessLookPass::Create(const KCE::RenderPassContext& ctx)
{
	created_ = true;
	dxCommon_ = ctx.dxCommon;
	width_ = ctx.view->GetWidth();
	height_ = ctx.view->GetHeight();
	frame_ = std::make_unique<KCE::RenderTexture>();
	frame_->Initialize(dxCommon_, ctx.srvManager, width_, height_, KCE::kSceneColorFormat, kClearColor);

	constantBuffer_ = dxCommon_->CreateBufferResource(kConstantBytes);
	constantBuffer_->Map(0, nullptr, &mappedConstants_);

	CD3DX12_DESCRIPTOR_RANGE frameRange;
	frameRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	CD3DX12_DESCRIPTOR_RANGE depthRange;
	depthRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
	CD3DX12_ROOT_PARAMETER params[kRootCount]{};
	params[kRootConstants].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootFrame].InitAsDescriptorTable(1, &frameRange, D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootDepth].InitAsDescriptorTable(1, &depthRange, D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(_countof(params), params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE);

	std::string error;
	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	const auto vs = dxCommon_->TryCompileShader(kVertexShaderPath, L"vs_6_0", &error);
	const auto ps = vs ? dxCommon_->TryCompileShader(kPixelShaderPath, L"ps_6_0", &error) : nullptr;
	if (!vs || !ps
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon_->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("SuccessLookPass: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature_.Get();
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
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
	// 出力先のアルファは触らない
	desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("SuccessLookPass: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void SuccessLookPass::Execute(const KCE::RenderPassContext& ctx)
{
	if (!created_)
	{
		Create(ctx);
	}
	const SuccessLook& state = SuccessLook::GetInstance();
	KCE::Camera* camera = ctx.cameraManager ? ctx.cameraManager->GetActiveCamera() : nullptr;
	KCE::GBuffer* gBuffer = ctx.view->GetGBuffer();
	if (!pipeline_ || !state.IsActive() || !camera || !gBuffer)
	{
		return;
	}
	if (ctx.view->GetWidth() != width_ || ctx.view->GetHeight() != height_)
	{
		width_ = ctx.view->GetWidth();
		height_ = ctx.view->GetHeight();
		frame_->Resize(width_, height_);
	}
	KCE::RenderTexture* scene = ctx.view->GetSceneColor();
	frame_->CopyFrom(*scene);

	const SuccessLook::Look& look = state.GetLook();
	const KCE::Matrix4x4& viewProjection = camera->GetViewProjectionMatrix();
	const float aspect = static_cast<float>(width_) / static_cast<float>((std::max)(height_, 1u));
	LookConstants constants{};
	constants.invViewProjection = KCE::Inverse(viewProjection);
	constants.player = look.player;
	constants.cyber = look.cyber;
	constants.enemy = look.enemy;
	constants.enemyRadius = look.enemyRadius;
	constants.camera = camera->GetTranslate();
	constants.time = look.time;
	constants.companion = look.companion;
	constants.companionRadius = look.companionRadius;
	float depth = 0.0f;
	constants.contact = Project(viewProjection, look.contact, aspect, depth);
	constants.contactScale = 0.5f / (std::tan(camera->GetFovY() * 0.5f) * (std::max)(depth, kMinDepth));
	constants.dark = look.dark;
	constants.crackLength = look.crackLength;
	constants.crackFree = look.crackFree;
	constants.crackBody = look.crackBody;
	constants.crackCount = look.crackCount;
	float ignored = 0.0f;
	const Vector2 tip = Project(viewProjection, look.contact + look.slashDirection, aspect, ignored) - constants.contact;
	const float length = std::sqrt(tip.x * tip.x + tip.y * tip.y);
	constants.slashDirection = length > kMinLength ? tip / length : Vector2{ 1.0f, 0.0f };
	constants.slashLength = look.slashLength;
	constants.slashWidth = look.slashWidth;
	constants.pop = look.pop;
	constants.edgeChroma = look.edgeChroma;
	constants.seed = look.crackSeed;
	constants.aspect = aspect;
	constants.silver = look.silver ? 1.0f : 0.0f;
	constants.cyberOutside = look.cyberOutside;
	constants.gateRadius = look.gateRadius;
	constants.ringHeight = look.ringHeight;
	constants.ringRadius = look.ringRadius;
	constants.ringGlow = look.ringGlow;
	constants.gridCell = look.gridCell;
	constants.gridGlow = look.gridGlow;
	constants.cutDirection = look.cutDirection;
	constants.cutSweep = look.cutSweep;
	constants.cutOpen = look.cutOpen;
	constants.cutSlide = look.cutSlide;
	constants.cutTurn = look.cutTurn;
	constants.cutGlow = look.cutGlow;
	constants.outline = look.outline;
	constants.vignette = look.vignette;
	constants.zoom = look.zoom;
	constants.cutFlash = look.cutFlash;
	constants.cutReveal = look.cutReveal;
	constants.ink = look.ink;
	constants.inkZoom = look.inkZoom;
	constants.inkGold = look.inkGold;
	constants.blast = look.blast;
	constants.rays = look.rays;
	constants.burstFlash = look.burstFlash;
	constants.bolt = look.bolt;
	constants.boltReach = look.boltReach;
	constants.burstSeed = look.burstSeed;
	constants.slabRadius = look.slabRadius;
	constants.burst = Project(viewProjection, look.burst, aspect, depth);
	constants.burstScale = 0.5f / (std::tan(camera->GetFovY() * 0.5f) * (std::max)(depth, kMinDepth));
	// PARRY_LOOK_TRIAL
	constants.trial = static_cast<float>(look.trial.look);
	constants.trialAge = look.trial.age;
	constants.trialLead = look.trial.lead;
	constants.trialSize = look.trial.size;
	constants.trialReach = look.trial.reach;
	constants.trialSec = look.trial.sec;
	constants.trialSeed = look.trial.seed;
	constants.trialOutline = look.trial.outline;
	constants.trialBody = look.trial.body;
	constants.trialEarly = look.trial.early ? 1.0f : 0.0f;
	constants.cutOrigin = { aspect * 0.5f, 0.5f };
	if (look.cutLife)
	{
		constants.cutLife = 1.0f;
		constants.cutOrigin = Project(viewProjection, look.cutOrigin, aspect, ignored);
		const Vector2 axis = Project(viewProjection, look.cutOrigin + look.cutAxis, aspect, ignored) - constants.cutOrigin;
		const float axisLength = std::sqrt(axis.x * axis.x + axis.y * axis.y);
		constants.cutDirection = axisLength > kMinLength ? axis / axisLength : look.cutDirection;
	}
	constants.bodyCount = static_cast<float>(look.bodyCount);
	std::copy(look.bodies.begin(), look.bodies.end(), constants.bodies);
	constants.invTextureSize = { 1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_) };
	std::memcpy(mappedConstants_, &constants, sizeof(constants));

	// 奥行きは、手前の被写界深度のパスでもう読める状態になっている（ここで切り替えると二重になる）
	scene->BeginRender(false);
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetGraphicsRootConstantBufferView(kRootConstants, constantBuffer_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(kRootFrame, frame_->GetGPUHandle());
	commandList->SetGraphicsRootDescriptorTable(kRootDepth, ctx.srvManager->GetGPUDescriptorHandle(gBuffer->GetDepthSRVIndex()));
	commandList->DrawInstanced(3, 1, 0, 0);
	scene->EndRender();
}
