#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "ArenaTuning.h"

/** @brief まとめて出す敵の数。1つのウェーブは、この組をいくつか順に出す */
struct ArenaWave
{
	// 何ウェーブ目か（1始まり）
	int wave = 1;
	int soldiers = 0;
	// soldiers とは別に出す、盾持ちの雑魚
	int shields = 0;
	int rushers = 0;
	int shooters = 0;
	// 出た時に画面へ出す短い言葉（空なら何も出さない）
	std::string tip;
};

/** @brief 本編の進み方の調整値（json/arena/waves.json） */
class ArenaFlowTuning : public ArenaTuningBase
{
public:
	static constexpr size_t kWaveCount = 3;

	ArenaFlowTuning();

	/** @brief 敵の組の表を読む。読めなければ、ウェーブごとに雑魚3体の組のまま */
	bool LoadGroups(const std::string& relativePath);

	// 出す順に並んだ組。wave は 1 から kWaveCount まで昇順
	std::vector<ArenaWave> groups;

	// 始まってから最初のウェーブまで
	float introSec = 1.2f;
	// ウェーブを倒しきってから次が出るまで
	float intervalSec = 1.4f;
	// ボス撃破 / 体力0 から結果を出すまで
	float clearDelaySec = 3.0f;
	float defeatDelaySec = 1.8f;
	// 同じウェーブの中で、次の組が出るまで
	float groupIntervalSec = 0.8f;
	// ウェーブの合間に戻る体力
	int healBetweenWaves = 25;
	// 同じウェーブの次の組が来る時の回復量
	int healBetweenGroups = 30;
};

/** @brief このフレームに流れから頼まれたこと */
struct ArenaFlowEvent
{
	enum class Type
	{
		None,
		SpawnWave, // wave の数だけ敵を出す。number は何ウェーブ目か（1始まり）。firstOfWave はそのウェーブの最初の組
		SpawnBoss,
		WaveCleared, // ウェーブを倒しきった（次のウェーブがあるときだけ。ボス前は出さない）
		Cleared,
		Defeated,
	};
	Type type = Type::None;
	// SpawnWave で出す組。tuning の groups の要素で、所有しない
	const ArenaWave* wave = nullptr;
	// WaveCleared では、いま倒しきったのが何ウェーブ目か
	int number = 0;
	bool firstOfWave = false;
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

	/** @brief 次の組を待っている間は、その番号（tuning の groups の添字）。ほかは -1。出る場所の予告に使う */
	int GetComingGroup() const
	{
		return state_ == State::Waiting && tuning_ && nextGroup_ < tuning_->groups.size() ? static_cast<int>(nextGroup_) : -1;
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
	size_t nextGroup_ = 0;
};
