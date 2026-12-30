#include "BoundaryWall.h"

#include <string>

#include "DirectXTex/d3dx12.h"
#include "base/DirectXCommon.h"
#include "base/Logger.h"
#include "base/Camera.h"
#include "graphics/3d/Object3dCommon.h"
#include "graphics/RenderFormats.h"
#include "manager/scene/CameraManager.h"

namespace
{
constexpr wchar_t kVertexShader[] = L"application/Resources/shaders/BoundaryWall.VS.hlsl";
constexpr wchar_t kPixelShader[] = L"application/Resources/shaders/BoundaryWall.PS.hlsl";
// 端からこの距離（m）で出始めて、ここまで寄るといちばん濃い
constexpr float kShowDistance = 5.0f;
constexpr float kFullDistance = 1.2f;
// プレイヤーの正面から左右へ伸ばす長さと、壁の高さ（m）
constexpr float kReach = 6.0f;
constexpr float kHeight = 2.4f;
// 4辺 × （壁、地面の光）
constexpr UINT kVertexCount = 6;
constexpr UINT kInstanceCount = 8;
} // namespace

void BoundaryWall::Initialize(KCE::Object3dCommon* common, float halfSize)
{
	common_ = common;
	halfSize_ = halfSize;
	time_ = 0.0f;
	pipeline_.Reset();
	if (!common_)
	{
		return;
	}
	KCE::DirectXCommon* dxCommon = common_->GetDXCommon();
	// コンパイルは起動してから1回だけ
	static Microsoft::WRL::ComPtr<IDxcBlob> vs;
	static Microsoft::WRL::ComPtr<IDxcBlob> ps;
	std::string error;
	if (!vs)
	{
		vs = dxCommon->TryCompileShader(kVertexShader, L"vs_6_0", &error);
	}
	if (!ps)
	{
		ps = dxCommon->TryCompileShader(kPixelShader, L"ps_6_0", &error);
	}

	constexpr UINT kConstantCount = sizeof(Constants) / sizeof(uint32_t);
	static_assert(kConstantCount == 32, "BoundaryWall.hlsli の WallConstants と並びを揃える");
	CD3DX12_ROOT_PARAMETER param{};
	param.InitAsConstants(kConstantCount, 0);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	if (!vs || !ps
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("BoundaryWall: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return;
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature_.Get();
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = KCE::kSceneColorFormat;
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = UINT_MAX;
	desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
	blend.BlendEnable = TRUE;
	blend.SrcBlend = D3D12_BLEND_ONE;
	blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	blend.SrcBlendAlpha = D3D12_BLEND_ONE;
	blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	if (FAILED(dxCommon->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("BoundaryWall: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
	}
}

void BoundaryWall::Update(float dt)
{
	time_ += dt;
}

void BoundaryWall::Draw(const KCE::Vector3& playerPosition, float strength) const
{
	if (!pipeline_ || strength <= 0.0f)
	{
		return;
	}
	// どの辺からも離れていれば、描画を積まない
	const float nearest = halfSize_ - (std::fmax)(std::fabs(playerPosition.x), std::fabs(playerPosition.z));
	if (nearest >= kShowDistance)
	{
		return;
	}
	// Object3d が描くのと同じカメラ。演出カメラに切り替わっても付いていく
	KCE::CameraManager* manager = common_->GetCameraManager();
	const KCE::Camera* camera = manager ? manager->GetActiveCamera() : common_->GetDefaultCamera();
	if (!camera)
	{
		return;
	}
	Constants c;
	c.viewProjection = camera->GetViewProjectionMatrix();
	c.player = playerPosition;
	c.time = time_;
	c.camera = camera->GetTranslate();
	c.halfSize = halfSize_;
	c.strength = strength;
	c.showDistance = kShowDistance;
	c.fullDistance = kFullDistance;
	c.reach = kReach;
	c.height = kHeight;

	ID3D12GraphicsCommandList* commandList = common_->GetDXCommon()->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetGraphicsRoot32BitConstants(0, sizeof(Constants) / sizeof(uint32_t), &c, 0);
	commandList->DrawInstanced(kVertexCount, kInstanceCount, 0, 0);
	common_->TransparentRenderingSetting();
}
