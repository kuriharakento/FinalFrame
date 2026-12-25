#include "JustDodgeEffect.h"

#include <algorithm>
#include <cmath>

#include "feedback/GameClockNames.h"
#include "time/TimeManager.h"

namespace
{
// 0 割りを避ける秒の下限
constexpr float kMinDuration = 1e-4f;
// 倍率の下限。0 だと敵が完全に止まって窓も進まなくなるので避ける
constexpr float kMinScale = 0.01f;
// 経過の初期値（成立していない）
constexpr float kNotTriggered = 1000.0f;
} // namespace

void JustDodgeEffect::ApplyScales(float enemyScale, float playerScale) const
{
	// 名前で指す。時計が無ければ警告だけで何もしない（Game を巻き込まない）
	auto& time = KCE::TimeManager::GetInstance();
	time.SetTimeScale(GameClockNames::kEnemy, enemyScale);
	time.SetTimeScale(GameClockNames::kPlayer, playerScale);
}

void JustDodgeEffect::Trigger()
{
	if (!tuning_)
	{
		return;
	}
	slowActive_ = true;
	slowTimer_ = 0.0f;
	counterRemaining_ = tuning_->counterWindowSec;
	sinceTrigger_ = 0.0f;
	enemyScale_ = std::clamp(tuning_->enemySlowScale, kMinScale, 1.0f);
	ApplyScales(enemyScale_, std::clamp(tuning_->playerSlowScale, kMinScale, 1.0f));
}

void JustDodgeEffect::Update()
{
	if (!tuning_)
	{
		return;
	}
	const float realDt = KCE::RealClock().GetDeltaTime();
	counterRemaining_ = (std::max)(0.0f, counterRemaining_ - realDt);
	if (sinceTrigger_ < kNotTriggered)
	{
		sinceTrigger_ += realDt;
	}
	if (!slowActive_)
	{
		return;
	}

	slowTimer_ += realDt;
	const float hold = (std::max)(tuning_->slowHoldSec, 0.0f);
	const float ret = (std::max)(tuning_->slowReturnSec, kMinDuration);
	const float slowEnemy = std::clamp(tuning_->enemySlowScale, kMinScale, 1.0f);
	const float slowPlayer = std::clamp(tuning_->playerSlowScale, kMinScale, 1.0f);

	if (slowTimer_ <= hold)
	{
		enemyScale_ = slowEnemy;
		ApplyScales(slowEnemy, slowPlayer);
		return;
	}
	const float u = std::clamp((slowTimer_ - hold) / ret, 0.0f, 1.0f);
	if (u >= 1.0f)
	{
		// スローだけ終わる。反撃の窓は残り時間のぶん続く
		ApplyScales(1.0f, 1.0f);
		slowActive_ = false;
		enemyScale_ = 1.0f;
		return;
	}
	// 戻りのカーブ。指数が大きいほど、最初はゆっくりで最後に追いつく
	const float curve = std::pow(u, (std::max)(tuning_->slowReturnPower, kMinScale));
	enemyScale_ = slowEnemy + (1.0f - slowEnemy) * curve;
	ApplyScales(enemyScale_, slowPlayer + (1.0f - slowPlayer) * curve);
}

void JustDodgeEffect::EndSlow()
{
	if (!slowActive_)
	{
		return;
	}
	ApplyScales(1.0f, 1.0f);
	slowActive_ = false;
	enemyScale_ = 1.0f;
}

void JustDodgeEffect::Reset()
{
	if (slowActive_ || enemyScale_ != 1.0f)
	{
		ApplyScales(1.0f, 1.0f);
	}
	slowActive_ = false;
	slowTimer_ = 0.0f;
	enemyScale_ = 1.0f;
	counterRemaining_ = 0.0f;
	sinceTrigger_ = kNotTriggered;
}

float JustDodgeEffect::GetCounterRatio() const
{
	if (!tuning_ || tuning_->counterWindowSec <= 0.0f)
	{
		return 0.0f;
	}
	return std::clamp(counterRemaining_ / tuning_->counterWindowSec, 0.0f, 1.0f);
}

float JustDodgeEffect::GetDamageMultiplier() const
{
	return IsCounterActive() ? (std::max)(tuning_->counterDamageMultiplier, 0.0f) : 1.0f;
}
