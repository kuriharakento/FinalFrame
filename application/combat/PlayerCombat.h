#pragma once
#include "ComboTuning.h"
#include "math/Vector3.h"

/**
 * @brief 攻撃の段階。
 */
enum class AttackPhase
{
	Idle,         // 攻撃していない
	Anticipation, // 予備動作（構え）
	Active,       // 判定が出ている
	Recovery,     // 後隙。条件を満たせば次の段へつなげられる
};

/**
 * @brief プレイヤーの近接コンボの状態機械。
 *
 * - 見た目や GameObject には触らない。シーンが状態を読んで、動かす・描く・当たりを調べる
 * - 時間は呼び出し側が渡す dt（プレイヤーの時計）で進む。ヒットストップ中は dt=0 で止まる
 * - 攻撃ボタンは入力バッファに覚えておき、つなげられる時にまとめて消費する
 * - 毎フレームの確保なし
 */
class PlayerCombat
{
public:
	/**
	 * @brief 調整値を決める。
	 * @param tuning 所有しない。ArenaScene のメンバ。このクラスより長く生きる前提
	 */
	void SetTuning(const ComboTuning* tuning) { tuning_ = tuning; }

	/**
	 * @brief 1フレーム進める。
	 * @param dt プレイヤーの時計の経過秒
	 * @param attackTriggered 攻撃ボタンを押した瞬間か
	 * @param moveDirection 移動入力のワールド方向（水平）。長さがほぼ 0 なら入力なし
	 * @param currentYaw 今の向き（Y 回転、ラジアン）。入力が無いときはこの向きへ攻撃する
	 */
	void Update(float dt, bool attackTriggered, const KCE::Vector3& moveDirection, float currentYaw);

	/** @brief 状態を初期化する（シーンの開始・リセット用） */
	void Reset();

	/**
	 * @brief 新しく攻撃を始めるのを止める（回避中など）。入力バッファには覚えておくので、解除したら出る。
	 * @param blocked true で止める
	 */
	void SetStartBlocked(bool blocked) { startBlocked_ = blocked; }

	AttackPhase GetPhase() const { return phase_; }
	/** @brief 今の段（0 始まり）。Idle のときは次に出す段 */
	size_t GetStepIndex() const { return stepIndex_; }
	/** @brief 攻撃中か（動けない・向きを変えられない） */
	bool IsBusy() const { return phase_ != AttackPhase::Idle; }
	/** @brief 判定が出ているか */
	bool IsHitActive() const { return phase_ == AttackPhase::Active; }
	/** @brief 攻撃ボタンの入力バッファが残っているか */
	bool HasBufferedInput() const { return bufferRemaining_ > 0.0f; }
	/** @brief 攻撃の向き（水平の単位ベクトル）。攻撃が始まったときに決まる */
	const KCE::Vector3& GetDirection() const { return direction_; }
	/** @brief 攻撃の向き（Y 回転、ラジアン） */
	float GetYaw() const { return yaw_; }
	/** @brief 今の段の調整値 */
	const ComboStepTuning& GetStep() const;
	/** @brief 今の段階の進み具合（0〜1） */
	float GetPhaseProgress() const;

	/**
	 * @brief 攻撃中にプレイヤーを動かす速度。判定が出ている間だけ前へ出る。
	 * @return 水平の速度（m/s）。それ以外の段階は 0
	 */
	KCE::Vector3 GetAdvanceVelocity() const;

	/**
	 * @brief 判定の球を求める。
	 * @param playerPosition プレイヤーの位置（足元ではなく GameObject の位置。y は無視して足元を y=0 とみなす）
	 * @param outCenter 球の中心
	 * @param outRadius 球の半径
	 */
	void GetHitSphere(const KCE::Vector3& playerPosition, KCE::Vector3& outCenter, float& outRadius) const;

	/** @brief この振りで、この敵にもう当てたか（同じ振りで多段ヒットさせない） */
	bool HasHit(size_t enemyIndex) const { return (hitMask_ & (1u << enemyIndex)) != 0; }
	/** @brief この振りで、この敵に当てたと記録する */
	void MarkHit(size_t enemyIndex) { hitMask_ |= (1u << enemyIndex); }

private:
	/** @brief 指定の段を始める。向きはここで決める */
	void StartStep(size_t step, const KCE::Vector3& moveDirection, float currentYaw);

	// 調整値。所有しない（ArenaScene のメンバ）
	const ComboTuning* tuning_ = nullptr;

	AttackPhase phase_ = AttackPhase::Idle;
	size_t stepIndex_ = 0;
	// 今の段階に入ってからの経過秒
	float timer_ = 0.0f;
	// 入力バッファの残り秒。0 より大きいあいだ「押された」扱い
	float bufferRemaining_ = 0.0f;
	KCE::Vector3 direction_ = { 0.0f, 0.0f, 1.0f };
	float yaw_ = 0.0f;
	// true の間は Idle から攻撃を始めない（回避中）
	bool startBlocked_ = false;
	// 今の振りで当てた敵（ビット）。敵の上限は 32 以下にする
	unsigned int hitMask_ = 0;
};
