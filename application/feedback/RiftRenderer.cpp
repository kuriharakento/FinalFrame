#include "RiftRenderer.h"

#include <string>

#include "DirectXTex/d3dx12.h"
#include "base/DirectXCommon.h"
#include "base/Logger.h"
#include "graphics/RenderFormats.h"
#include "manager/graphics/TextureManager.h"

namespace
{
constexpr wchar_t kWorldVertexShader[] = L"application/Resources/shaders/Rift.VS.hlsl";
constexpr wchar_t kScreenVertexShader[] = L"application/Resources/shaders/RiftScreen.VS.hlsl";
constexpr wchar_t kPixelShader[] = L"application/Resources/shaders/Rift.PS.hlsl";
// 景色の絵。並びは RiftView と同じ。resources.json の textures にも同じ名前で登録する
constexpr const char* kViewTextures[] = {
	"./Resources/textures/rift/view_ruins.png",
	"./Resources/textures/rift/view_forest.png",
	"./Resources/textures/rift/view_net.png",
	"./Resources/textures/rift/view_lobby.png",
};
constexpr UINT kConstantCount = sizeof(RiftRenderer::Constants) / sizeof(uint32_t);
static_assert(kConstantCount == 44, "Rift.hlsli の RiftConstants と並びを揃える");

// ルート引数の番号
enum RootIndex : UINT
{
	kRootConstants,
	kRootView,
	kRootPrevious,
	kRootCount,
};
} // namespace

bool RiftRenderer::Initialize(KCE::DirectXCommon* dxCommon, bool screen)
{
	dxCommon_ = dxCommon;
	pipeline_.Reset();
	if (!dxCommon_)
	{
		return false;
	}
	// コンパイルは起動してから1回だけ
	static Microsoft::WRL::ComPtr<IDxcBlob> worldVs;
	static Microsoft::WRL::ComPtr<IDxcBlob> screenVs;
	static Microsoft::WRL::ComPtr<IDxcBlob> ps;
	std::string error;
	Microsoft::WRL::ComPtr<IDxcBlob>& vs = screen ? screenVs : worldVs;
	if (!vs)
	{
		vs = dxCommon_->TryCompileShader(screen ? kScreenVertexShader : kWorldVertexShader, L"vs_6_0", &error);
	}
	if (!ps)
	{
		ps = dxCommon_->TryCompileShader(kPixelShader, L"ps_6_0", &error);
	}

	CD3DX12_DESCRIPTOR_RANGE ranges[2];
	ranges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	ranges[1].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
	CD3DX12_ROOT_PARAMETER params[kRootCount]{};
	params[kRootConstants].InitAsConstants(kConstantCount, 0);
	params[kRootView].InitAsDescriptorTable(1, &ranges[0], D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootPrevious].InitAsDescriptorTable(1, &ranges[1], D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(kRootCount, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE);

	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	if (!vs || !ps
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon_->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("RiftRenderer: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature_.Get();
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = screen ? KCE::kDisplayColorFormat : KCE::kSceneColorFormat;
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = UINT_MAX;
	desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	desc.DepthStencilState.DepthEnable = !screen;
	desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	// 色に濃さを掛けて渡す。光は足すだけ、景色は下を隠すのを1回で描ける
	D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
	blend.BlendEnable = TRUE;
	blend.SrcBlend = D3D12_BLEND_ONE;
	blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	blend.SrcBlendAlpha = D3D12_BLEND_ONE;
	blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("RiftRenderer: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void RiftRenderer::Draw(const Constants& constants, RiftView view, RiftView previous, UINT vertexCount, UINT instanceCount) const
{
	if (!pipeline_)
	{
		return;
	}
	KCE::TextureManager* textures = KCE::TextureManager::GetInstance();
	const char* now = kViewTextures[static_cast<size_t>(view)];
	const char* before = kViewTextures[static_cast<size_t>(previous)];
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetGraphicsRoot32BitConstants(kRootConstants, kConstantCount, &constants, 0);
	commandList->SetGraphicsRootDescriptorTable(kRootView, textures->GetSrvHandleGPU(std::string(now)));
	commandList->SetGraphicsRootDescriptorTable(kRootPrevious, textures->GetSrvHandleGPU(std::string(before)));
	commandList->DrawInstanced(vertexCount, instanceCount, 0, 0);
}
