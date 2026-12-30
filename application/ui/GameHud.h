#pragma once
#include <string>

#include "BondHud.h"
#include "HudCanvas.h"
#include "HudGauges.h"
#include "HudState.h"
#include "HudTuning.h"

namespace KCE
{
class SceneManager;
}

/**
 * @brief アリーナとチュートリアルで共通の HUD（矩形と文字は HudCanvas、斜めの形は HudShapes で描く）。
 *
 * - 出すもの: プレイヤーの体力バー / ボスの体力と崩しゲージ / 必殺技のたまり / お供との合わせ技（BondHud） /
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

	/**
	 * @brief 画面の中央に、大きな文字を一瞬出す（パリィ成功など）。
	 * @param text 文字列リテラルを渡す（ポインタを持ち続ける）
	 * @param sec 出している秒。0 以下なら普段の長さ
	 */
	void ShowCallout(const char* text, float sec = 0.0f);

	/**
	 * @brief 今の大きな文字が消えた後に、同じ位置へ出す。待てるのは1つだけ。
	 * @param text 文字列リテラルか、出し終わるまで残る文字列
	 */
	void QueueCallout(const char* text) { nextCallout_ = text; }

	/** @brief パッドを使っているか（案内のボタン名の切り替え） */
	bool IsUsingGamepad() const { return usingGamepad_; }

	/**
	 * @brief 防御に成功した名前を、反撃の札の上に小さく出す。中央だと敵に重なる。
	 * @param text 文字列リテラルを渡す（ポインタを持ち続ける）
	 */
	void ShowSuccess(const char* text);

	/**
	 * @brief 画面の上に、短い文を一瞬出す（チュートリアルの成功など）。
	 * @param text ポインタを持ち続けるので、表示が終わるまで生きている文字列を渡す
	 */
	void ShowMessage(const char* text);

	/** @brief 決まった物を描く */
	void Draw();

	/** @brief コンボ数を消す（シーンのやり直しなど） */
	void ResetCombo();

	/** @brief ImGui に調整値の編集 UI を出す */
	void DrawTuningImGui();

	const HudTuning& GetTuning() const { return tuning_; }

	/**
	 * @brief ワールドの点が画面のどこかを出して、ボスの状態に入れる。
	 * @param viewProjection いま使っているカメラの行列
	 * @param world 合図を寄せたい点（ボスの体の真ん中）
	 */
	static void PlaceOnScreen(const KCE::Matrix4x4& viewProjection, const KCE::Vector3& world, HudBossState& out);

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
	/** @param origin 体力バーの左上 */
	void SubmitPlayer(const HudPlayerState& player, const KCE::Vector2& origin, float dt);
	void SubmitBoss(const HudBossState& boss, float dt);
	/** @brief 右下の、剣の形のたまりと突進の案内 */
	void SubmitSkill(const HudSkillState& skill);
	/** @brief 回避・パリィを押すタイミングの合図 */
	void SubmitDefendPrompt(const HudFrame& frame);
	// 最後に触ったのがパッドか（アイコンの切り替え用）
	bool usingGamepad_ = false;
	void SubmitCombo(float dt, bool keep);
	void SubmitTutorial(const HudFrame& frame, float dt);
	/** @brief 行き先の目印。画面の外なら端の矢印にする */
	void SubmitGuide(const HudGuideState& guide);
	/** @brief シーン開始の、斜めの板が抜けていく演出 */
	void SubmitWipe();
	/** @brief 負けの演出中の HUD。暗くするだけで、ほかは出さない */
	void SubmitDefeat(const HudFrame& frame);
	/** @brief 被弾したときの、画面の端の赤み */
	void SubmitDamageEdge();
	/** @brief ボスの見せ場の帯・見出し・閃光 */
	void SubmitCinematic(const HudCinematicState& cinematic);
	/** @brief 必殺の見せ場の帯と題字 */
	void SubmitFinal(const HudFinalState& state);
	void SubmitCallout(float dt);
	void SubmitMessage(float dt);
	void SubmitSuccess(float dt);
	void SubmitCounter(const HudCounterState& counter);

	HudCanvas canvas_;
	HudTuning tuning_;
	// 体力と必殺技の形
	HudGauges gauges_;
	// お供との合わせ技
	BondHud bond_;

	// HUD の中の時計（点滅用。UI の時計で進む）
	float time_ = 0.0f;
	// HUD が見えてからの秒。滑り込みに使う
	float enterTime_ = 0.0f;
	// 中央の大きな文字。文字列リテラルを指す（所有しない）
	const char* calloutText_ = nullptr;
	// 次に出す文字（所有しない）
	const char* nextCallout_ = nullptr;
	float callout_ = 1000.0f;
	float calloutSec_ = 0.0f;
	// 上の短い文。持ち主はシーン（所有しない）
	const char* messageText_ = nullptr;
	float message_ = 1000.0f;
	// 反撃の札の上の小さい文字。文字列リテラルを指す（所有しない）
	const char* successText_ = nullptr;
	float success_ = 1000.0f;

	// プレイヤー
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
	int prevTutorialPhase_ = 0;
	// 今の指示を出してからと、回数が増えてからの秒
	float tutorialAge_ = 0.0f;
	float tutorialLeafAge_ = 0.0f;
};
