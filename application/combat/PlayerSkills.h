#pragma once
#include <array>
#include <cstdint>

#include "math/Vector3.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class GameObject;
} // namespace KCE

// 画面に出す必殺技の名前（仮）。ここを直せば全部変わる
inline constexpr const char* kUltimateName = "還界一閃";

/** @brief スキルの調整値。JSON は Resources/json/arena/skills.json。 */
class SkillTuning : public ArenaTuningBase
{
public:
	SkillTuning();

	// ゲージの最大と、溜まる量
	float gaugeMax = 100.0f;
	float gainHit = 5.0f;
	float gainJustDodge = 20.0f;
	float gainParry = 25.0f;
	// 抜刀突進: 消費、秒、距離（m）、当たりの半径（m）、ダメージ、敵を自動で狙う距離（m）
	float dashCost = 30.0f;
	float dashSec = 0.22f;
	float dashDistance = 8.0f;
	float dashRadius = 1.8f;
	int dashDamage = 30;
	float dashAimRange = 12.0f;
	// 必殺技: 消費、届く半径（m）、ダメージ
	float finalCost = 100.0f;
	float finalRadius = 16.0f;
	int finalDamage = 300;
	// 流れ（実時間の秒）: 構え、振り抜き、止まって斬れる、静けさ、砕けてカメラが戻る
	float finalReadySec = 0.55f;
	float finalSwingSec = 0.2f;
	float finalCutSec = 0.4f;
	float finalHushSec = 0.5f;
	float finalReturnSec = 0.6f;
	// 寄りの画へ移る秒
	float finalBlendInSec = 0.16f;
	// 寄りの画: 相手の側・横・高さ（プレイヤーの体の中心から。m）と画角（度）
	float finalCloseForward = 0.9f;
	float finalCloseSide = 2.5f;
	float finalCloseHeight = -0.1f;
	float finalCloseFov = 46.0f;
	// 引きの画: 後ろ・横・高さ（m）と画角（度）
	float finalWideBack = 3.4f;
	float finalWideSide = 1.5f;
	float finalWideHeight = 0.3f;
	float finalWideFov = 58.0f;
	// 斬れた所がずれる量（画面の高さに対する割合）
	float finalSplit = 0.022f;
	// 止まっている間の BGM の音量の倍率
	float finalBgmDuck = 0.12f;
	// 砕けた直後の敵の速さ。カメラが戻るのに合わせて元へ戻す
	float finalEnemySlow = 0.15f;
	// 戻りのこの割合が過ぎたら HUD を出す（0〜1）
	float finalHudShowRatio = 0.45f;

	/** @brief 始めてから砕けるまでの秒 */
	float GetFinalSec() const { return finalReadySec + finalSwingSec + finalCutSec + finalHushSec; }
};

/**
 * @brief プレイヤーのスキル（抜刀突進・必殺技）のゲージと進行。お供の拘束の印も持つ。
 *
 * - 当たり判定と演出はシーンが出す。ここは状態と線の描画だけ
 * - 時間停止中（Final）の秒は実時間で進める。見た目は FinalFrameShow が持つ
 * - 毎フレームの確保なし
 */
class PlayerSkills
{
public:
	enum class Phase
	{
		Idle,
		Dash,
		Final,
	};

	/** @brief 鎖の印を付けられる相手の数の上限 */
	static constexpr size_t kMaxBinds = 16;

	/** @param tuning 所有しない。シーンのメンバで、このクラスより長く生きる */
	void SetTuning(const SkillTuning* tuning) { tuning_ = tuning; }
	/** @brief ゲージと状態を空にする */
	void Reset();
	void AddGauge(float amount);

	/** @brief 突進を始める。ゲージが足りなければ false */
	bool StartDash(const KCE::Vector3& origin, const KCE::Vector3& direction);
	/** @brief 必殺を始める。ゲージが足りなければ false */
	bool StartFinal();

	/**
	 * @brief 進める。
	 * @param dt プレイヤーの時計の秒（突進に使う）
	 * @param realDt 実時間の秒（必殺と線に使う）
	 * @return 必殺で止めた世界が崩れて、ダメージを当てるフレームなら true
	 */
	bool Update(float dt, float realDt);

	/** @brief 敵の当たりの記録（突進は1体に1回） */
	bool HasHit(size_t index) const { return (hitMask_ & (1u << index)) != 0; }
	void MarkHit(size_t index) { hitMask_ |= (1u << index); }

	/** @brief お供が縛った相手に鎖の印を付ける。object は所有しない（敵の枠はシーンの間ずっと生きている） */
	void AddBind(const KCE::GameObject* object, float sec);

	/** @brief 突進の軌跡・拘束の鎖を線で描く */
	void DrawLines() const;

	Phase GetPhase() const { return phase_; }
	bool IsBusy() const { return phase_ != Phase::Idle; }
	float GetGauge01() const;
	bool CanDash() const;
	bool CanFinal() const;
	/** @brief 突進の速度（m/s） */
	KCE::Vector3 GetDashVelocity() const;

private:
	struct Bind
	{
		const KCE::GameObject* object = nullptr;
		float remaining = 0.0f;
	};

	const SkillTuning* tuning_ = nullptr;
	Phase phase_ = Phase::Idle;
	float gauge_ = 0.0f;
	float timer_ = 0.0f;
	uint32_t hitMask_ = 0;
	KCE::Vector3 dashOrigin_{};
	KCE::Vector3 dashDirection_ = { 0.0f, 0.0f, 1.0f };
	// 突進の跡が消えるまでの残り秒
	float trailRemaining_ = 0.0f;
	std::array<Bind, kMaxBinds> binds_{};
	float clock_ = 0.0f;
};
