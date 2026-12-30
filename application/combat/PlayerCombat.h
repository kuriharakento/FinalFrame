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
 * - 分岐は2つ。2段目のあと間を空けて押すと薙ぎ払い、回避直後に押すと突き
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

	/** @brief 突きの受付を開く。回避している間、毎フレーム呼ぶ */
	void OpenThrustWindow();
	/** @brief 今押したら突きが出るか */
	bool IsThrustReady() const { return phase_ == AttackPhase::Idle && thrustRemaining_ > 0.0f; }
	/**
	 * @brief 次の突きの狙いを決める。IsThrustReady の間、Update の前に呼ぶ。
	 * @param direction 向き（水平の単位ベクトル）。ゼロなら狙いなし（移動入力か今の向きへ出る）
	 * @param maxAdvance 前進の上限（m）。相手を通り越さないため
	 */
	void SetThrustAim(const KCE::Vector3& direction, float maxAdvance);
	/** @brief 今押したら薙ぎ払いが出るか（合図の表示用） */
	bool IsSweepReady() const;

	AttackPhase GetPhase() const { return phase_; }
	/** @brief この武器のコンボの段数 */
	size_t GetStepCount() const { return tuning_ ? tuning_->GetStepCount() : 1; }
	/** @brief 今の技がコンボの最後の段（締め）か */
	bool IsFinisher() const { return stepIndex_ + 1 == GetStepCount(); }
	/** @brief 体の動きに使う段（0〜段数-1）。分岐のときは、借りている段 */
	size_t GetStepIndex() const;
	/** @brief 今の技（ComboTuning::steps の番号。分岐も含む）。Idle のときは次に出す段 */
	size_t GetMoveIndex() const { return stepIndex_; }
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
	/** @brief この振りで当てた敵の印（ビット）。増えたら新しく当たっている */
	unsigned int GetHitMask() const { return hitMask_; }
	/** @brief この振りで、この敵に当てたと記録する */
	void MarkHit(size_t enemyIndex) { hitMask_ |= (1u << enemyIndex); }
	/** @brief この振りで最初の1回だけ true。カメラの演出を、何体に当てても1回にするため */
	bool ConsumeCameraImpact()
	{
		const bool first = !cameraImpactUsed_;
		cameraImpactUsed_ = true;
		return first;
	}

	/** @brief 床を割る技で、この振りの最初の1回だけ true */
	bool ConsumeGroundImpact()
	{
		const bool first = !groundImpactUsed_;
		groundImpactUsed_ = true;
		return first;
	}

private:
	/** @brief 指定の技を始める。向きはここで決める */
	void StartStep(size_t step, const KCE::Vector3& moveDirection, float currentYaw);

	// 調整値。所有しない（ArenaScene のメンバ）
	const ComboTuning* tuning_ = nullptr;

	AttackPhase phase_ = AttackPhase::Idle;
	size_t stepIndex_ = 0;
	// 今の段階に入ってからの経過秒
	float timer_ = 0.0f;
	// 直前の Update の経過秒。前進の距離を1フレーム分で測るのに使う
	float lastDt_ = 0.0f;
	// 入力バッファの残り秒。0 より大きいあいだ「押された」扱い
	float bufferRemaining_ = 0.0f;
	KCE::Vector3 direction_ = { 0.0f, 0.0f, 1.0f };
	float yaw_ = 0.0f;
	// true の間は Idle から攻撃を始めない（回避中）
	bool startBlocked_ = false;
	// 2段目の判定が消えてからの秒。負なら薙ぎ払いの受付なし
	float sinceSecondStep_ = -1.0f;
	// 突きの受付の残り秒
	float thrustRemaining_ = 0.0f;
	// 突きの狙い。ゼロなら狙いなし
	KCE::Vector3 thrustAim_ = { 0.0f, 0.0f, 0.0f };
	float thrustMaxAdvance_ = 0.0f;
	// 今の技で前進する距離（m）
	float advanceDistance_ = 0.0f;
	// 今の振りで当てた敵（ビット）。敵の上限は 32 以下にする
	unsigned int hitMask_ = 0;
	// 今の振りで、カメラの演出をもう出したか
	bool cameraImpactUsed_ = false;
	// 今の振りで、床の演出をもう出したか
	bool groundImpactUsed_ = false;
};
