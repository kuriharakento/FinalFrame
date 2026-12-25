#pragma once
#include "DodgeTuning.h"

/**
 * @brief ジャスト回避が成立したあとの、スローと反撃の窓を管理する。
 *
 * - スローは Game 全体ではなく、Enemy の時計（と、あればプレイヤーの時計の倍率）だけ変える。
 *   ポーズ（Game の時計）や、ヒットストップ（時計ごとの停止）と倍率が競合しない
 * - スローは「保つ → カーブで戻す」。時間は実時間
 * - 反撃の窓は実時間で数える。スローより長くてもよい
 * - 単一スレッド（メインスレッド）から使う
 */
class JustDodgeEffect
{
public:
	/**
	 * @brief 調整値を決める。
	 * @param tuning 所有しない。ArenaScene のメンバ。このクラスより長く生きる前提
	 */
	void SetTuning(const DodgeTuning* tuning) { tuning_ = tuning; }

	/** @brief ジャスト回避が成立した。スローと反撃の窓を始める（重なったら、始め直す） */
	void Trigger();

	/** @brief 実時間で1フレーム進める。倍率を時計に反映する */
	void Update();

	/** @brief スローだけをすぐ終える。反撃の窓は残る */
	void EndSlow();

	/** @brief 止める。時計の倍率を 1 に戻す（シーンの終了・リセット用） */
	void Reset();

	/** @brief スロー中か（戻している間も含む） */
	bool IsSlowActive() const { return slowActive_; }
	/** @brief 今の敵の時計の倍率 */
	float GetEnemyScale() const { return enemyScale_; }
	/** @brief 反撃の窓の間か */
	bool IsCounterActive() const { return counterRemaining_ > 0.0f; }
	/** @brief 反撃の窓の残り（0〜1。表示用） */
	float GetCounterRatio() const;
	/** @brief 反撃の窓の間のダメージ倍率。窓の外なら 1 */
	float GetDamageMultiplier() const;
	/** @brief 成立してからの経過（実時間の秒）。表示の演出用。成立していなければ大きい値 */
	float GetSinceTrigger() const { return sinceTrigger_; }

private:
	/** @brief 倍率を時計へ反映する */
	void ApplyScales(float enemyScale, float playerScale) const;

	// 調整値。所有しない（ArenaScene のメンバ）
	const DodgeTuning* tuning_ = nullptr;

	bool slowActive_ = false;
	// スロー開始からの経過（実時間）
	float slowTimer_ = 0.0f;
	float enemyScale_ = 1.0f;
	float counterRemaining_ = 0.0f;
	float sinceTrigger_ = 1000.0f;
};
