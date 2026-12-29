#pragma once
#include "HudCanvas.h"
#include "MenuOverlay.h"

/** @brief 結果画面に出す戦績 */
struct ResultStats
{
	bool cleared = false;
	float playSec = 0.0f;
	int parryCount = 0;
	int justDodgeCount = 0;
	int damageTaken = 0;
	// 攻撃を受けた回数。防御の成功率に使う
	int hitsTaken = 0;
	// 途中で一度でも「やさしい」にしたか
	bool easyMode = false;
	// どこまで進んだか（負けたときに出す。文字列リテラル）
	const char* reached = "";
	// 最後に受けた攻撃が、パリィできない赤だったか
	bool lastHitRed = false;
};

/**
 * @brief クリアとゲームオーバーの画面。
 *
 * - 左に、右端が粒に崩れたデータの板を出す。右には世界と主人公が見える
 * - クリア: 回路が板のふちを走る → 戦績が数え上がる → 評価が叩きつけられて、葉と花が一斉に開く
 * - 敗北: 同じ板が大きく欠けていて、回路は途中で消えかけ、花は咲かない
 * - 時間は実時間。ゲームの時計を止めていても動く
 */
class ResultScreen
{
public:
	/** @brief 描画の入れ物を作る。シーンの Initialize で1回 */
	bool Initialize(KCE::SceneManager* sceneManager) { open_ = false; return canvas_.Initialize(sceneManager) && canvas_.EnableShapes(); }
	void Open(const ResultStats& stats);
	void Close() { open_ = false; }
	bool IsOpen() const { return open_; }

	/** @brief 進める。決めたら 0（もう一度）か 1（タイトル）、まだなら -1 */
	int Update();
	/** @brief Draw2D で呼ぶ。閉じていれば何もしない */
	void Draw();

private:
	void SubmitClear();
	void SubmitDefeat();
	/**
	 * @brief 右端が粒に崩れたデータの板と、本来の形の点線。
	 * @param burst01 粒が飛び散って止まるまでの進み
	 * @param broken 大きく欠けた板にする（敗北）
	 */
	void SubmitBoard(float burst01, bool broken);
	void SubmitChoices(float appear);
	/** @brief 評価の文字と、次の評価まであと何%か */
	void SubmitRank();
	/** @brief 攻撃を防いだ割合（0〜1）。パリィとジャスト回避が成功で、被弾が失敗。どちらも無ければ 0 */
	float DefenseRate() const;
	/** @brief 評価の点（0〜100）。内訳は、防御・速さ・被ダメージの順に parts へ入る（それぞれ 0〜1） */
	float Score(float (&parts)[3]) const;
	char Rank(float score) const;

	HudCanvas canvas_;
	MenuCursor menuCursor_;
	MenuMotion motion_;
	ResultStats stats_{};
	float age_ = 0.0f;
	int cursor_ = 0;
	bool open_ = false;
	// 最後に触ったのがパッドか（アイコンの切り替え用）
	bool usingGamepad_ = false;
};
