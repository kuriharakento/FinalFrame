#pragma once
#include "HudCanvas.h"
#include "HudState.h"
#include "HudTuning.h"

/**
 * @brief お供との合わせ技の表示。お供の印、「縛れ」の合図、核の残り、核を砕いた時の花。
 *
 * - 合図は左下（お供の印の左上）に出す。戦いの中心に重ねない
 * - 出た瞬間は大きく、すぐ小さく落ち着く。反撃の窓の間はさらに小さい
 * - 動きは「回路が走る → 一瞬止まる → 葉が開く」。残り時間はボタンのまわりの目盛り
 * - 花は核を砕いた時だけ。時間切れで解けた時は出さない
 */
class BondHud
{
public:
	/** @brief 動きを全部止める（見せ場に入った時など） */
	void Reset();

	/**
	 * @brief 状態を進めて、このフレームの形を置く。
	 * @param dock お供の印の中心
	 * @param usingGamepad ボタンの名前を Y にする
	 * @param dt UI の時計の秒
	 */
	void Update(HudCanvas& canvas, const HudTuning& tuning, const HudAssistState& assist, const HudBossState& boss, const KCE::Vector2& dock, bool usingGamepad, float dt);

private:
	enum class Phase
	{
		Idle,
		Call,    // 今押せば縛れる
		Pressed, // 押した。お供が飛んでいる
		Missed,  // 間に合わなかった
		Core,    // 縛っている。核を斬れる
		Break,   // 核が砕けた
	};

	void ChangePhase(Phase phase);
	/** @brief 今の状態から、次の段階を決める */
	void UpdatePhase(const HudTuning& tuning, const HudAssistState& assist, const HudBossState& boss);
	/** @brief 合図と花の場所、今の大きさを決める */
	void UpdatePosition(const HudTuning& tuning, const HudBossState& boss, float dt);
	void DrawDock(HudCanvas& canvas, const HudTuning& tuning, const HudAssistState& assist, const KCE::Vector2& dock, bool usingGamepad) const;
	/** @brief 印から合図まで走る回路 */
	void DrawCircuit(HudCanvas& canvas, const HudTuning& tuning, const KCE::Vector2& dock) const;
	void DrawCall(HudCanvas& canvas, const HudTuning& tuning, const HudAssistState& assist, bool usingGamepad) const;
	void DrawCore(HudCanvas& canvas, const HudTuning& tuning, const HudBossState& boss) const;
	void DrawBreak(HudCanvas& canvas, const HudTuning& tuning) const;

	Phase phase_ = Phase::Idle;
	// 今の段階に入ってからの秒
	float age_ = 0.0f;
	// 点滅に使う時計
	float time_ = 0.0f;
	// 合図の中心と、花の文字をボスのどちら側に出すか（-1 で左）
	KCE::Vector2 position_ = { 0.0f, 0.0f };
	float side_ = -1.0f;
	// 合図の大きさ。出た瞬間が 1
	float calm_ = 1.0f;
	// 核があった所（花を咲かせる）
	KCE::Vector2 core_ = { 0.0f, 0.0f };
	// 前の核の残りと、斬られてからの秒
	float lastCore_ = 1.0f;
	float sinceHit_ = 1000.0f;
	// つぼみが開いてからの秒と、開いた数
	float sinceBud_ = 1000.0f;
	int openBuds_ = 0;
};
