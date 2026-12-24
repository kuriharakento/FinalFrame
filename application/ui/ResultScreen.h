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
};

/**
 * @brief クリアとゲームオーバーの画面。
 *
 * - クリア: 白い閃光 → 見出しが1文字ずつ落ちてくる → 戦績が数え上がる → 評価の文字が叩きつけられる
 * - 敗北: 画面が赤黒く沈み、走るノイズの中に見出しが点滅して出る
 * - 時間は実時間。ゲームの時計を止めていても動く
 */
class ResultScreen
{
public:
	/** @brief 描画の入れ物を作る。シーンの Initialize で1回 */
	bool Initialize(KCE::SceneManager* sceneManager) { open_ = false; return canvas_.Initialize(sceneManager); }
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
	void SubmitChoices(float appear, const KCE::Vector4& accent);
	/** @brief 見出しを1文字ずつ置く。delay 秒から始めて、順に落ちてくる */
	void SubmitHeadline(const char* text, float y, float size, const KCE::Vector4& color, float delay);
	/** @brief 攻撃を防いだ割合（0〜1）。パリィとジャスト回避が成功で、被弾が失敗。どちらも無ければ 0 */
	float DefenseRate() const;
	char Rank() const;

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
