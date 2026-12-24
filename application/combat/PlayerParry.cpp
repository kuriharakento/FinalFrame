#include "PlayerParry.h"

#include <algorithm>

namespace
{
// 0 割りを避ける秒の下限
constexpr float kMinDuration = 1e-4f;
// 経過の初期値（成立していない）
constexpr float kNotTriggered = 1000.0f;
} // namespace

void PlayerParry::Reset()
{
	phase_ = ParryPhase::Idle;
	timer_ = 0.0f;
	recoverySec_ = 0.0f;
	whiff_ = false;
	counterRemaining_ = 0.0f;
	sinceSuccess_ = kNotTriggered;
}

void PlayerParry::Start()
{
	phase_ = ParryPhase::Stance;
	timer_ = 0.0f;
	whiff_ = false;
}

void PlayerParry::Update(float dt)
{
	if (!tuning_)
	{
		return;
	}
	switch (phase_)
	{
	case ParryPhase::Idle:
		break;

	case ParryPhase::Stance:
		timer_ += dt;
		if (timer_ >= tuning_->stanceSec)
		{
			// 空振り。長い後隙で連打を防ぐ
			phase_ = ParryPhase::Recovery;
			timer_ = 0.0f;
			whiff_ = true;
			recoverySec_ = tuning_->whiffRecoverySec;
		}
		break;

	case ParryPhase::Recovery:
		timer_ += dt;
		if (timer_ >= recoverySec_)
		{
			phase_ = ParryPhase::Idle;
			timer_ = 0.0f;
			whiff_ = false;
		}
		break;
	}
}

void PlayerParry::UpdateRealTime(float realDt)
{
	counterRemaining_ = (std::max)(0.0f, counterRemaining_ - realDt);
	if (sinceSuccess_ < kNotTriggered)
	{
		sinceSuccess_ += realDt;
	}
}

void PlayerParry::OnSuccess(bool perfect)
{
	if (!tuning_)
	{
		return;
	}
	phase_ = ParryPhase::Recovery;
	timer_ = 0.0f;
	whiff_ = false;
	recoverySec_ = tuning_->successRecoverySec;
	// 強い反撃の窓が開いている間は、早めの成立で弱い窓に上書きしない
	const float multiplier = perfect ? tuning_->counterDamageMultiplier : tuning_->earlyCounterDamageMultiplier;
	if (perfect || !IsCounterActive() || counterMultiplier_ <= multiplier)
	{
		counterWindowSec_ = perfect ? tuning_->counterWindowSec : tuning_->earlyCounterWindowSec;
		counterRemaining_ = counterWindowSec_;
		counterMultiplier_ = multiplier;
	}
	sinceSuccess_ = 0.0f;
}

void PlayerParry::Interrupt()
{
	phase_ = ParryPhase::Idle;
	timer_ = 0.0f;
	whiff_ = false;
}

float PlayerParry::GetPhaseProgress() const
{
	if (!tuning_)
	{
		return 0.0f;
	}
	float duration = 0.0f;
	switch (phase_)
	{
	case ParryPhase::Stance: duration = tuning_->stanceSec; break;
	case ParryPhase::Recovery: duration = recoverySec_; break;
	default: return 0.0f;
	}
	return std::clamp(timer_ / (std::max)(duration, kMinDuration), 0.0f, 1.0f);
}

float PlayerParry::GetCounterRatio() const
{
	if (counterWindowSec_ <= 0.0f)
	{
		return 0.0f;
	}
	return std::clamp(counterRemaining_ / counterWindowSec_, 0.0f, 1.0f);
}

float PlayerParry::GetDamageMultiplier() const
{
	return IsCounterActive() ? (std::max)(counterMultiplier_, 0.0f) : 1.0f;
}
