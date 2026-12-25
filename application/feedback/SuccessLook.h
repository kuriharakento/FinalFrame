#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/Vector2.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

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
	// サイバー空間で白く縁取る敵の上限。超えた分は背景と同じ見え方になる
	static constexpr size_t kMaxBodies = 16;

	/** @brief PARRY_LOOK_TRIAL パリィの見た目の試作に渡す値。look が 0 なら何もしない */
	struct Trial
	{
		// 1: 案A 2: 案B
		int look = 0;
		// はじけてからの秒。負なら暗転の間。lead は暗転の長さ
		float age = 0.0f;
		float lead = 0.0f;
		// 完璧を 1 とした大きさと、広がる長さ（m）、消えるまでの秒
		float size = 1.0f;
		float reach = 0.0f;
		float sec = 1.0f;
		bool early = false;
		float seed = 0.0f;
		// 輪郭の濃さと、敵の体に残る回路の濃さ
		float outline = 0.0f;
		float body = 0.0f;
	};

	/** @brief 1フレーム分の見せ方。濃さはどれも 0 で何もしない */
	struct Look
	{
		// サイバー空間の濃さ。outside は、開いている途中のゲートの外側の濃さ
		float cyber = 0.0f;
		float cyberOutside = 0.0f;
		// ゲートが開いた半径（m）。負なら開ききっている
		float gateRadius = -1.0f;
		// 自機を通り抜ける輪の、足元からの高さ・半径（m）と明るさ
		float ringHeight = 0.0f;
		float ringRadius = 0.0f;
		float ringGlow = 0.0f;
		// サイバー空間の床の格子（升の m と明るさ）、敵の縁取りの明るさ、流れた時間
		float gridCell = 1.0f;
		float gridGlow = 0.0f;
		float outline = 0.0f;
		float time = 0.0f;
		// 世界を斬る線。向き（画面の横が x、下が y）と、走った割合。負なら斬っていない
		KCE::Vector2 cutDirection = { 1.0f, 0.0f };
		float cutSweep = -1.0f;
		// 割れた上下が離れる・横へずれる量（画面の高さが 1）と、傾き（ラジアン）、光の強さ
		float cutOpen = 0.0f;
		float cutSlide = 0.0f;
		float cutTurn = 0.0f;
		float cutGlow = 0.0f;
		// お供の力で割れたか。true なら光を緑と暖かい白にして、cutOrigin を通る cutAxis の線で割る
		bool cutLife = false;
		KCE::Vector3 cutOrigin{};
		KCE::Vector3 cutAxis = { 1.0f, 0.0f, 0.0f };
		// 当たった所の白い光と、すき間から見える元の世界を明るくする割合
		float cutFlash = 0.0f;
		float cutReveal = 0.0f;
		// サイバー空間の端を暗くする濃さと、画面が寄る割合
		float vignette = 0.0f;
		float zoom = 0.0f;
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
		// 完璧なパリィ。影絵の濃さと、金と黒に裏返した割合
		float ink = 0.0f;
		float inkGold = 0.0f;
		// 当たった点へ画面が寄る割合
		float inkZoom = 0.0f;
		// 爆発の中心と大きさ、光の筋、全体を包む光、稲妻の濃さと長さ（m）、形を変える番号
		KCE::Vector3 burst{};
		float blast = 0.0f;
		float rays = 0.0f;
		float burstFlash = 0.0f;
		float bolt = 0.0f;
		float boltReach = 0.0f;
		float burstSeed = 0.0f;
		// 暗くしても石板の色は残す範囲（m）。0 なら石板は無い
		float slabRadius = 0.0f;
		// 反撃の斬り。半分の長さと太さ（m）。太さ 0 で出さない
		KCE::Vector3 slashDirection = { 1.0f, 0.0f, 0.0f };
		float slashLength = 0.0f;
		float slashWidth = 0.0f;
		float pop = 0.0f;
		float edgeChroma = 0.0f;
		// 当たった点、自機の足元、敵の体の中心と半径
		KCE::Vector3 contact{};
		KCE::Vector3 player{};
		KCE::Vector3 enemy{};
		float enemyRadius = 0.0f;
		// サイバー空間で縁取る敵（xyz: 体の中心 w: 半径）と、色を残すお供。お供は半径 0 でいない扱い
		std::array<KCE::Vector4, kMaxBodies> bodies{};
		size_t bodyCount = 0;
		KCE::Vector3 companion{};
		float companionRadius = 0.0f;
		// PARRY_LOOK_TRIAL
		Trial trial;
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
	// GPU は毎フレーム待ってから次へ進むので、1つを使い回せる
	Microsoft::WRL::ComPtr<ID3D12Resource> constantBuffer_;
	// constantBuffer_ の中身。Map したままで、constantBuffer_ と同じだけ生きる
	void* mappedConstants_ = nullptr;
	bool created_ = false;
};
