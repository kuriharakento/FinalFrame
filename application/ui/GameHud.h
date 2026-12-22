#pragma once
#include <string>

#include "HudCanvas.h"
#include "HudState.h"
#include "HudTuning.h"

namespace KCE
{
class SceneManager;
}

/**
 * @brief アリーナとチュートリアルで共通の HUD（white1x1 の矩形と TextSprite で描く）。
 *
 * - 出すもの: プレイヤーの体力バー / ボスの体力と崩しゲージ / お供の支援のクールダウン /
 *   コンボのヒット数 / チュートリアルの指示パネルとスキップのゲージ
 * - 戦闘やチュートリアルの中身は知らない。シーンが毎フレーム HudFrame を埋めて Update に渡す
 * - 使い方（シーン側）:
 *   1. Initialize(sceneManager)  … シーンの Initialize で1回
 *   2. Update(frame)             … 毎フレーム（CommonUpdate）。置く矩形と文字もここで決まる
 *   3. NotifyPlayerHit()         … プレイヤーの攻撃が敵に当たったとき（コンボ数用）
 *   4. Draw()                    … Draw2D で。何回呼んでも同じ絵（複数ビューで描かれても大丈夫）
 * - 時間は UI の時計（ヒットストップ・スローの影響を受けない）
 */
class GameHud
{
public:
	/**
	 * @brief 描画の入れ物を作り、調整値を JSON から読む。
	 * @param sceneManager 所有しない。シーンの SceneManager（シーンより長生き）
	 * @return 作れたら true
	 */
	bool Initialize(KCE::SceneManager* sceneManager);

	/**
	 * @brief 状態を更新して、このフレームに描く物を決める。
	 * @param frame いまの状態。文字列は呼び出しの間だけ有効でよい
	 */
	void Update(const HudFrame& frame);

	/** @brief プレイヤーの攻撃が当たったことを知らせる（コンボのヒット数が増える） */
	void NotifyPlayerHit();

	/** @brief 決まった物を描く */
	void Draw();

	/** @brief コンボ数を消す（シーンのやり直しなど） */
	void ResetCombo();

	/** @brief ImGui に調整値の編集 UI を出す */
	void DrawTuningImGui();

	const HudTuning& GetTuning() const { return tuning_; }

private:
	// 遅れて減る白い残りつきのゲージの状態
	struct DelayBar
	{
		float fill = 1.0f;
		float trail = 1.0f;
		float hold = 0.0f;
		bool initialized = false;
	};

	void UpdateDelayBar(DelayBar& bar, float target, float dt) const;
	void SubmitPlayer(const HudPlayerState& player, float dt);
	void SubmitBoss(const HudBossState& boss, float dt);
	void SubmitAssist(const HudAssistState& assist);
	void SubmitCombo(float dt);
	void SubmitTutorial(const HudTutorialState& tutorial, float dt);

	HudCanvas canvas_;
	HudTuning tuning_;

	// HUD の中の時計（点滅用。UI の時計で進む）
	float time_ = 0.0f;

	// プレイヤー
	DelayBar playerBar_;
	int prevPlayerHp_ = -1;
	float playerFlash_ = 0.0f;

	// ボス
	DelayBar bossBar_;
	bool bossWasActive_ = false;
	float bossAppear_ = 0.0f;

	// コンボ
	int comboCount_ = 0;
	float comboTimer_ = 0.0f;
	float comboPop_ = 1.0f;

	// チュートリアル
	int prevTutorialStep_ = -1;
	int prevTutorialProgress_ = 0;
	bool prevTutorialHolding_ = false;
	float tutorialGlow_ = 1.0f;
};
