#pragma once
#include "DodgeTuning.h"
#include "math/Vector3.h"

/**
 * @brief 回避の段階。
 */
enum class DodgePhase
{
	Idle,     // 回避していない
	Dodge,    // 回避中。無敵の区間を持つ
	Recovery, // 後隙
};

/**
 * @brief プレイヤーの回避（ステップ）の状態機械。
 *
 * - 見た目や GameObject には触らない。シーンが状態を読んで、動かす・描く
 * - 時間は呼び出し側が渡す dt（プレイヤーの時計）で進む
 * - 毎フレームの確保なし
 */
class PlayerDodge
{
public:
	/**
	 * @brief 調整値を決める。
	 * @param tuning 所有しない。ArenaScene のメンバ。このクラスより長く生きる前提
	 */
	void SetTuning(const DodgeTuning* tuning) { tuning_ = tuning; }

	/** @brief 状態を初期化する（シーンの開始・リセット用） */
	void Reset();

	/**
	 * @brief 1フレーム進める。
	 * @param dt プレイヤーの時計の経過秒
	 */
	void Update(float dt);

	/**
	 * @brief 回避を始められるか（クールダウン・回避中でなければ true）。状況（攻撃中など）はシーンが見る。
	 */
	bool CanStart() const { return phase_ == DodgePhase::Idle && cooldown_ <= 0.0f; }

	/**
	 * @brief 回避を始める。
	 * @param direction 進む向き（水平の単位ベクトル）
	 */
	void Start(const KCE::Vector3& direction);

	/**
	 * @brief 回避を打ち切る（攻撃へキャンセルしたとき）。クールダウンは付く。
	 */
	void CancelByAttack();

	DodgePhase GetPhase() const { return phase_; }
	bool IsBusy() const { return phase_ != DodgePhase::Idle; }
	/** @brief 無敵の区間か */
	bool IsInvincible() const;
	/** @brief 向き（水平の単位ベクトル） */
	const KCE::Vector3& GetDirection() const { return direction_; }
	/** @brief 向き（Y 回転、ラジアン） */
	float GetYaw() const { return yaw_; }
	/** @brief 今の段階の進み具合（0〜1） */
	float GetPhaseProgress() const;
	/** @brief 回避の開始からの経過秒（Dodge のとき。それ以外は 0） */
	float GetElapsed() const { return phase_ == DodgePhase::Dodge ? timer_ : 0.0f; }
	/** @brief クールダウンの残り秒 */
	float GetCooldown() const { return cooldown_; }

	/**
	 * @brief 攻撃へキャンセルできるか。
	 * @param counterActive 反撃の窓の間か（その間は、回避中でも後隙でも、すぐ攻撃へつなげられる）
	 */
	bool CanCancelToAttack(bool counterActive) const;

	/**
	 * @brief 回避で動く速度。出だしが速く、だんだん減速する（合計が dodgeDistance になる）。
	 * @return 水平の速度（m/s）。Dodge 以外は 0
	 */
	KCE::Vector3 GetVelocity() const;

private:
	// 調整値。所有しない（ArenaScene のメンバ）
	const DodgeTuning* tuning_ = nullptr;

	DodgePhase phase_ = DodgePhase::Idle;
	// 今の段階に入ってからの経過秒
	float timer_ = 0.0f;
	float cooldown_ = 0.0f;
	KCE::Vector3 direction_ = { 0.0f, 0.0f, 1.0f };
	float yaw_ = 0.0f;
};
