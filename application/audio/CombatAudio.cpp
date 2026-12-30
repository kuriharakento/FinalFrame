#include "CombatAudio.h"

#include "SoundBoard.h"
#include "SoundNames.h"
#include "combat/BossEncounter.h"
#include "combat/ComboTuning.h"
#include "combat/Companion.h"

namespace
{
/** @brief 振りの音の大きさと高さ（半音） */
struct SwingVoice
{
	float volume;
	float semitones;
};
// 1段目は軽く高く、2段目は少し低く、最後の段は低く太く
constexpr SwingVoice kFirstSwing = { 0.7f, 2.5f };
constexpr SwingVoice kSecondSwing = { 1.0f, -1.0f };
constexpr SwingVoice kHeavySwing = { 1.0f, -2.5f };

/** @brief 当たるまでの秒が、合図の区間（窓の始まり〜当たる瞬間）に入っているか */
bool IsInCueWindow(float timeToHit, float cueLeadSec)
{
	return timeToHit > 0.0f && timeToHit <= cueLeadSec;
}
} // namespace

void CombatAudio::Initialize(const CombatAudioSources& sources, bool playBattleBgm)
{
	*this = CombatAudio{};
	sources_ = sources;
	playBattleBgm_ = playBattleBgm;
	lastAssistCount_ = sources_.companion ? sources_.companion->GetAssistCount() : 0;
	SoundBoard::GetInstance().SetAmbient(SoundNames::kAmbientField);
	if (playBattleBgm_)
	{
		SoundBoard::GetInstance().SetBgm(SoundNames::kBgmBattle);
	}
}

void CombatAudio::Finalize()
{
	// ループはシーンより長く生きるので、ここで止めないとタイトルでも流れ続ける
	SoundBoard::GetInstance().SetBgm({});
	SoundBoard::GetInstance().SetAmbient({});
	// 負けから「もう一度」やタイトルへ抜ける時に、音と BGM の沈みを残さない
	SoundBoard::GetInstance().Stop(SoundNames::kPlayerDown);
	SoundBoard::GetInstance().SetBgmSink(false);
	*this = CombatAudio{};
}

void CombatAudio::StartDefeat()
{
	SoundBoard::GetInstance().Play(SoundNames::kPlayerDown);
	SoundBoard::GetInstance().SetBgmSink(true);
}

void CombatAudio::Update(const AttackCueLead& lead)
{
	UpdatePlayer();
	UpdateEnemies(lead);
	UpdateCompanion();
	UpdateBoss(lead);
}

void CombatAudio::UpdatePlayer()
{
	SoundBoard& board = SoundBoard::GetInstance();
	if (sources_.combat)
	{
		// 振りの音は判定が出る瞬間。当たっても当たらなくても鳴って、当たれば命中の音が重なる
		const AttackPhase phase = sources_.combat->GetPhase();
		if (phase == AttackPhase::Active && lastAttackPhase_ != AttackPhase::Active)
		{
			const size_t move = sources_.combat->GetMoveIndex();
			const bool heavy = move + 1 == ComboTuning::kStepCount || move == ComboTuning::kSweep;
			const SwingVoice voice = heavy ? kHeavySwing : move == 0 ? kFirstSwing : kSecondSwing;
			board.Play(heavy ? SoundNames::kSwingHeavy : SoundNames::kSwingLight, voice.volume, voice.semitones + sources_.combat->GetStep().soundSemitones);
		}
		lastAttackPhase_ = phase;
	}
	if (sources_.dodge)
	{
		const DodgePhase phase = sources_.dodge->GetPhase();
		if (phase == DodgePhase::Dodge && lastDodgePhase_ != DodgePhase::Dodge)
		{
			board.Play(SoundNames::kDodge);
		}
		lastDodgePhase_ = phase;
	}
}

void CombatAudio::UpdateEnemies(const AttackCueLead& lead)
{
	if (sources_.soldiers)
	{
		for (size_t i = 0; i < sources_.soldiers->GetSoldierCount(); ++i)
		{
			const NoiseSoldier& soldier = sources_.soldiers->GetSoldier(i);
			float timeToHit = 0.0f;
			KCE::Vector3 center;
			float radius = 0.0f;
			const bool threat = soldier.GetThreat(sources_.soldiers->GetTuning(), timeToHit, center, radius);
			UpdateCue(soldierWatches_[i], threat && IsInCueWindow(timeToHit, lead.Get(true)));
			UpdateDeath(soldierWatches_[i], soldier.GetState() == NoiseSoldier::State::Dead);
		}
	}
	if (sources_.rushers)
	{
		for (size_t i = 0; i < sources_.rushers->GetRusherCount(); ++i)
		{
			const RushEnemy& rusher = sources_.rushers->GetRusher(i);
			float timeToHit = 0.0f;
			KCE::Vector3 start;
			KCE::Vector3 end;
			float radius = 0.0f;
			const bool threat = rusher.GetThreat(sources_.rushers->GetTuning(), timeToHit, start, end, radius);
			UpdateCue(rusherWatches_[i], threat && IsInCueWindow(timeToHit, lead.Get(sources_.rushers->GetTuning().parryable)));
			UpdateDeath(rusherWatches_[i], rusher.GetState() == RushEnemy::State::Dead);
		}
	}
	if (sources_.shooters)
	{
		for (size_t i = 0; i < sources_.shooters->GetShooterCount(); ++i)
		{
			const ShooterEnemy& shooter = sources_.shooters->GetShooter(i);
			float timeToHit = 0.0f;
			KCE::Vector3 start;
			KCE::Vector3 end;
			float radius = 0.0f;
			const bool threat = shooter.GetThreat(sources_.shooters->GetTuning(), timeToHit, start, end, radius);
			UpdateCue(shooterWatches_[i], threat && IsInCueWindow(timeToHit, lead.Get(sources_.shooters->GetTuning().parryable)));
			UpdateDeath(shooterWatches_[i], shooter.GetState() == ShooterEnemy::State::Dead);
		}
	}
}

void CombatAudio::UpdateCompanion()
{
	if (!sources_.companion)
	{
		return;
	}
	const int count = sources_.companion->GetAssistCount();
	if (count != lastAssistCount_)
	{
		SoundBoard::GetInstance().Play(SoundNames::kCompanionAssist);
	}
	lastAssistCount_ = count;
}

void CombatAudio::UpdateBoss(const AttackCueLead& lead)
{
	if (!sources_.boss)
	{
		return;
	}
	SoundBoard& board = SoundBoard::GetInstance();
	const Boss& boss = sources_.boss->GetBoss();
	const bool active = boss.IsActive();
	if (active && !lastBossActive_)
	{
		board.Play(SoundNames::kBossAppear);
	}
	lastBossActive_ = active;

	float timeToHit = 0.0f;
	KCE::Vector3 start;
	KCE::Vector3 end;
	float radius = 0.0f;
	const bool threat = active && boss.GetThreat(timeToHit, start, end, radius);
	const BossAttackDef* def = boss.GetCurrentAttack();
	// 光と同じ条件で鳴らす
	UpdateCue(bossWatch_, threat && boss.CanShowSignal(lead.parryMarginMeters) && IsInCueWindow(boss.GetTimeToPlayer(timeToHit), lead.Get(def && def->parryable)));

	if (!playBattleBgm_)
	{
		return;
	}
	// 撃破の演出の間は曲を消して、砕ける音を目立たせる。体が消えたら戦闘 BGM に戻る
	if (!active)
	{
		board.SetBgm(SoundNames::kBgmBattle);
	}
	else if (boss.IsDefeated())
	{
		board.SetBgm({});
	}
	else
	{
		board.SetBgm(SoundNames::kBgmBoss);
	}
}

void CombatAudio::UpdateCue(EnemyWatch& watch, bool inCueWindow)
{
	if (inCueWindow && !watch.inCueWindow)
	{
		SoundBoard::GetInstance().Play(SoundNames::kAttackCue);
	}
	watch.inCueWindow = inCueWindow;
}

void CombatAudio::UpdateDeath(EnemyWatch& watch, bool dead)
{
	if (dead && !watch.dead)
	{
		SoundBoard::GetInstance().Play(SoundNames::kEnemyDown);
	}
	watch.dead = dead;
}
