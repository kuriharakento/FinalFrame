#pragma once
#include "ParryTuning.h"

/**
 * @brief パリィの段階。
 */
enum class ParryPhase
{
	Idle,     // 構えていない
	Stance,   // 構え。この間に敵の攻撃の窓が重なれば成立
	Recovery, // 後隙。外したときは長く、成立したときは短い
};

/**
 * @brief プレイヤーのパリィ（構え）の状態機械と、成立後の反撃の窓。
 *
 * - 見た目や GameObject には触らない。シーンが状態を読んで、判定・描画をする
 * - 構えと後隙は呼び出し側が渡す dt（プレイヤーの時計）で進む。反撃の窓と表示用の経過は実時間
 * - 毎フレームの確保なし
 */
class PlayerParry
{
public:
	/**
	 * @brief 調整値を決める。
	 * @param tuning 所有しない。ArenaScene のメンバ。このクラスより長く生きる前提
	 */
	void SetTuning(const ParryTuning* tuning) { tuning_ = tuning; }

	/** @brief 構え・後隙を打ち切る（回避を優先するとき）。反撃の窓は残す */
	void Cancel()
	{
		phase_ = ParryPhase::Idle;
		timer_ = 0.0f;
		whiff_ = false;
	}

	/** @brief 状態を全部初期化する（シーンの開始・終了用。反撃の窓も消える） */
	void Reset();

	/**
	 * @brief 構えと後隙を進める。
	 * @param dt プレイヤーの時計の経過秒
	 */
	void Update(float dt);

	/**
	 * @brief 反撃の窓と表示用の経過を進める。
	 * @param realDt 実時間の経過秒
	 */
	void UpdateRealTime(float realDt);

	/** @brief 構えを始められるか（何もしていなければ true）。攻撃中などの状況はシーンが見る */
	bool CanStart() const { return phase_ == ParryPhase::Idle; }

	/** @brief 構えを始める */
	void Start();

	/**
	 * @brief パリィが成立した。短い後隙に入って、反撃の窓が開く（重なったら始め直す）。
	 * @details 構え中でなくても呼べる（デバッグのテスト発動用）
	 * @param perfect ぎりぎりで受けたか。早めの構えなら false で、反撃の窓が短く弱い
	 */
	void OnSuccess(bool perfect = true);

	/** @brief 被弾などで構えと後隙を打ち切る。反撃の窓は残す */
	void Interrupt();

	ParryPhase GetPhase() const { return phase_; }
	/** @brief 構えか後隙の最中か（動けない・攻撃を始められない） */
	bool IsBusy() const { return phase_ != ParryPhase::Idle; }
	/** @brief 構えの最中か（この間だけ敵の攻撃を受け止める） */
	bool IsStance() const { return phase_ == ParryPhase::Stance; }
	/** @brief 構えてからの秒（プレイヤーの時計）。構えていなければ 0 */
	float GetStanceElapsed() const { return IsStance() ? timer_ : 0.0f; }
	/** @brief 今の段階の進み具合（0〜1） */
	float GetPhaseProgress() const;
	/** @brief 今の後隙が、外したときのものか */
	bool IsWhiffRecovery() const { return phase_ == ParryPhase::Recovery && whiff_; }

	/** @brief 反撃の窓の間か */
	bool IsCounterActive() const { return counterRemaining_ > 0.0f; }
	/** @brief 反撃の窓の残り秒（実時間） */
	float GetCounterRemaining() const { return counterRemaining_; }
	/** @brief 反撃の窓の残り（0〜1。表示用） */
	float GetCounterRatio() const;
	/** @brief 反撃の窓の間のダメージ倍率。窓の外なら 1 */
	float GetDamageMultiplier() const;
	/** @brief 成立してからの経過（実時間の秒）。表示用。成立していなければ大きい値 */
	float GetSinceSuccess() const { return sinceSuccess_; }

private:
	// 調整値。所有しない（ArenaScene のメンバ）
	const ParryTuning* tuning_ = nullptr;

	ParryPhase phase_ = ParryPhase::Idle;
	// 今の段階に入ってからの経過秒（プレイヤーの時計）
	float timer_ = 0.0f;
	// 今の後隙の長さ。外したか成立したかで変わるので、入ったときに決めておく
	float recoverySec_ = 0.0f;
	// 今の後隙が外したときのものか
	bool whiff_ = false;
	float counterRemaining_ = 0.0f;
	// 今の反撃の窓の長さと倍率。ぎりぎりか早めかで変わるので、成立したときに決めておく
	float counterWindowSec_ = 0.0f;
	float counterMultiplier_ = 1.0f;
	float sinceSuccess_ = 1000.0f;
};
