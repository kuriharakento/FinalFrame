#pragma once
#include <array>

#include "combat/NoiseSoldier.h"
#include "combat/PlayerCombat.h"
#include "combat/PlayerDodge.h"
#include "combat/RushEnemy.h"
#include "combat/ShooterEnemy.h"
#include "feedback/AttackCue.h"

class BossEncounter;
class Companion;

/**
 * @brief 音を鳴らすために見張る相手。どれも所有しない（シーンのメンバ。CombatAudio もシーンのメンバなので寿命は同じ）。
 *
 * そのシーンにいないものは nullptr のままでいい。
 */
struct CombatAudioSources
{
	const PlayerCombat* combat = nullptr;
	const PlayerDodge* dodge = nullptr;
	const NoiseSoldierField* soldiers = nullptr;
	const RushEnemyField* rushers = nullptr;
	const BossEncounter* boss = nullptr;
	const Companion* companion = nullptr;
	const ShooterEnemyField* shooters = nullptr;
};

/**
 * @brief 戦闘の状態を毎フレーム見て、変わり目で音を鳴らす。
 *
 * - 戦闘側のクラスは音のことを知らない。ここが読むだけなので、敵やプレイヤーのコードを変えずに音を足せる
 * - 振り・回避・攻撃の合図・敵の撃破・お供の支援・ボスの登場と、BGM の切り替えを受け持つ
 * - 命中・パリィ・ジャスト回避・ボスのダウンなどは、HitFeedbackProfile の soundName から鳴る（ここでは鳴らさない）
 * - 毎フレームの確保なし
 */
class CombatAudio
{
public:
	/**
	 * @brief 見張る相手を決めて、環境音を流し始める。
	 * @param sources 見張る相手
	 * @param playBattleBgm true なら戦闘 BGM も流す
	 */
	void Initialize(const CombatAudioSources& sources, bool playBattleBgm);

	/** @brief 体力が尽きた瞬間に1回呼ぶ。負けの音を鳴らして BGM を沈める。戻すのは Finalize */
	void StartDefeat();

	/** @brief 見張りをやめて、BGM と環境音をフェードで消す（シーン終了時） */
	void Finalize();

	/**
	 * @brief 変わり目を見て鳴らす。戦闘の更新が全部終わったあとに、1フレームに1回呼ぶ。
	 * @param lead 攻撃の合図を出す時刻（当たるまでの秒）。見た目の合図（AttackCue）と同じ値を渡す
	 */
	void Update(const AttackCueLead& lead);

private:
	/** @brief 敵1体の、前フレームの状態 */
	struct EnemyWatch
	{
		bool dead = false;
		bool inCueWindow = false;
	};

	void UpdatePlayer();
	void UpdateEnemies(const AttackCueLead& lead);
	void UpdateCompanion();
	void UpdateBoss(const AttackCueLead& lead);
	/** @brief 合図の区間に入った瞬間だけ鳴らす */
	static void UpdateCue(EnemyWatch& watch, bool inCueWindow);
	/** @brief 倒れた瞬間だけ鳴らす */
	static void UpdateDeath(EnemyWatch& watch, bool dead);

	CombatAudioSources sources_;
	bool playBattleBgm_ = false;

	AttackPhase lastAttackPhase_ = AttackPhase::Idle;
	DodgePhase lastDodgePhase_ = DodgePhase::Idle;
	int lastAssistCount_ = 0;
	bool lastBossActive_ = false;
	std::array<EnemyWatch, NoiseSoldierField::kMaxSoldiers> soldierWatches_{};
	std::array<EnemyWatch, RushEnemyField::kMaxRushers> rusherWatches_{};
	std::array<EnemyWatch, ShooterEnemyField::kMaxShooters> shooterWatches_{};
	EnemyWatch bossWatch_;
};
