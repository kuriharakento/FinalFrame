#pragma once
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/Vector3.h"

namespace KCE
{
class DirectXCommon;
class RenderTexture;
} // namespace KCE

/**
 * @brief パリィと回避に成功した瞬間の、画面の見せ方。
 *
 * - 描き終わった画面に1回だけ重ねる。ステージの光やブルームの設定には触らないので、消せば必ず元の色に戻る
 * - 時間は持たない。毎フレーム SetLook で渡す。渡すのは SuccessFeedback だけ
 * - メインスレッドからだけ使う
 */
class SuccessLook
{
public:
	/** @brief 1フレーム分の見せ方。濃さはどれも 0 で何もしない */
	struct Look
	{
		// 自機以外を青く沈める濃さ
		float blue = 0.0f;
		// 金の光だけ残して暗くする濃さ
		float dark = 0.0f;
		// 亀裂の長さ（m）・濃さ・本数。free は敵の外まで、body は敵の体にだけ出る
		float crackLength = 0.0f;
		float crackFree = 0.0f;
		float crackBody = 0.0f;
		float crackCount = 0.0f;
		float crackSeed = 0.0f;
		// 亀裂を金ではなく白銀にする（早めのパリィ）
		bool silver = false;
		// 反撃の斬り。半分の長さと太さ（m）。太さ 0 で出さない
		KCE::Vector3 slashDirection = { 1.0f, 0.0f, 0.0f };
		float slashLength = 0.0f;
		float slashWidth = 0.0f;
		// 青い世界が割れて戻る波の半径（画面の高さが 1）。負なら波なし
		float wave = -1.0f;
		float pop = 0.0f;
		float edgeChroma = 0.0f;
		// 当たった点、自機の足元、敵の体の中心と半径
		KCE::Vector3 contact{};
		KCE::Vector3 player{};
		KCE::Vector3 enemy{};
		float enemyRadius = 0.0f;
	};

	static SuccessLook& GetInstance();

	void SetLook(const Look& look);
	/** @brief すぐ消す。シーンの終了時にも呼ぶ */
	void Stop();
	bool IsActive() const { return active_; }
	const Look& GetLook() const { return look_; }

private:
	SuccessLook() = default;

	Look look_;
	bool active_ = false;
};

/**
 * @brief SuccessLook を描くパス。ポストプロセスの前に差し込むので、亀裂がブルームで光る。
 *
 * - 所有は RenderPipeline。MyGame の初期化で1回だけ差し込む
 * - 使っていない間は何もしない
 */
class SuccessLookPass : public KCE::IRenderPass
{
public:
	const char* GetName() const override { return "SuccessLook"; }
	bool ShouldExecute(const KCE::RenderPassContext& ctx) const override;
	void Execute(const KCE::RenderPassContext& ctx) override;
	~SuccessLookPass() override;

private:
	/** @brief シェーダーと控えの絵を作る。最初の1回だけ */
	bool Create(const KCE::RenderPassContext& ctx);

	// 所有しない（Framework が持つ。パイプラインより長く生きる）
	KCE::DirectXCommon* dxCommon_ = nullptr;
	// 重ねる前の画面の控え
	std::unique_ptr<KCE::RenderTexture> frame_;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
	bool created_ = false;
};
