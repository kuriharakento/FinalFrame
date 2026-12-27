#pragma once

#include <cstddef>

#include "ArenaTuning.h"

/** @brief 1ウェーブで出す敵の数 */
struct ArenaWave
{
	int soldiers = 0;
	int rushers = 0;
	int shooters = 0;
};

/** @brief 本編の進み方の調整値（json/arena/waves.json） */
class ArenaFlowTuning : public ArenaTuningBase
{
public:
	static constexpr size_t kWaveCount = 3;

	ArenaFlowTuning();

	/** @brief index 番目のウェーブの数。kWaveCount 未満を渡す */
	ArenaWave GetWave(size_t index) const;

	// 始まってから最初のウェーブまで
	float introSec = 1.2f;
	// ウェーブを倒しきってから次が出るまで
	float intervalSec = 1.4f;
	// ボス撃破 / 体力0 から結果を出すまで
	float clearDelaySec = 3.0f;
	float defeatDelaySec = 1.8f;
	// ウェーブの合間に戻る体力
	int healBetweenWaves = 25;
	// 雑魚の何体に1体が盾を持つか（0 で無し）
	int shieldEvery = 3;
	// ウェーブごとの敵の数（雑魚 / 突進型 / 射撃型）
	int wave1Soldiers = 3;
	int wave1Rushers = 0;
	int wave1Shooters = 0;
	int wave2Soldiers = 2;
	int wave2Rushers = 1;
	int wave2Shooters = 1;
	int wave3Soldiers = 3;
	int wave3Rushers = 1;
	int wave3Shooters = 2;
};

/** @brief このフレームに流れから頼まれたこと */
struct ArenaFlowEvent
{
	enum class Type
	{
		None,
		SpawnWave, // wave の数だけ敵を出す。number は何ウェーブ目か（1始まり）
		SpawnBoss,
		WaveCleared, // ウェーブを倒しきった（次のウェーブがあるときだけ。ボス前は出さない）
		Cleared,
		Defeated,
	};
	Type type = Type::None;
	ArenaWave wave{};
	// WaveCleared では、いま倒しきったのが何ウェーブ目か
	int number = 0;
};

/**
 * @brief 本編の進行。ウェーブ → ボス → クリア、途中で体力が尽きたら敗北。
 *
 * - 敵を出すのも画面を出すのもシーンの仕事。ここは順番と待ち時間だけ持つ
 * - 時間は呼ぶ側の dt（ポーズ中は呼ばない）
 */
class ArenaFlow
{
public:
	/** @brief 最初からやり直す。tuning は所有しない（シーンのメンバで、寿命は同じ） */
	void Start(const ArenaFlowTuning* tuning);

	/**
	 * @brief 1フレーム進める。
	 * @param dt 経過秒
	 * @param aliveEnemies 生きている雑魚・突進型・射撃型の数
	 * @param playerDown プレイヤーの体力が尽きているか
	 * @param bossDefeated ボスを倒したか
	 */
	ArenaFlowEvent Update(float dt, size_t aliveEnemies, bool playerDown, bool bossDefeated);

	/** @brief 次のウェーブを待っている間は、その番号（0始まり）。ほかは -1。出る場所の予告に使う */
	int GetComingWave() const
	{
		return state_ == State::Waiting && nextWave_ < ArenaFlowTuning::kWaveCount ? static_cast<int>(nextWave_) : -1;
	}

private:
	enum class State
	{
		Waiting,  // 次のウェーブ（かボス）を待っている
		Fighting, // ウェーブと戦っている
		Boss,
		Clearing,
		Losing,
		Done,
	};

	const ArenaFlowTuning* tuning_ = nullptr;
	State state_ = State::Done;
	float timer_ = 0.0f;
	size_t nextWave_ = 0;
};
