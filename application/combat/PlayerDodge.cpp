#include "PlayerDodge.h"

#include <algorithm>
#include <cmath>

namespace
{
// 0 割りを避ける秒の下限
constexpr float kMinDuration = 1e-4f;
// 減速する速度の式（v = 2d/T * (1 - u)）の係数。三角形の面積が距離 d になるように 2 を掛ける（数式由来）
constexpr float kLinearDecayFactor = 2.0f;
} // namespace

void PlayerDodge::Reset()
{
	phase_ = DodgePhase::Idle;
	timer_ = 0.0f;
	cooldown_ = 0.0f;
}

void PlayerDodge::Start(const KCE::Vector3& direction)
{
	direction_ = direction;
	yaw_ = std::atan2(direction.x, direction.z);
	phase_ = DodgePhase::Dodge;
	timer_ = 0.0f;
}

void PlayerDodge::CancelByAttack()
{
	phase_ = DodgePhase::Idle;
	timer_ = 0.0f;
	cooldown_ = tuning_ ? tuning_->cooldownSec : 0.0f;
}

void PlayerDodge::Update(float dt)
{
	if (!tuning_)
	{
		return;
	}
	cooldown_ = (std::max)(0.0f, cooldown_ - dt);

	switch (phase_)
	{
	case DodgePhase::Idle:
		break;

	case DodgePhase::Dodge:
		timer_ += dt;
		if (timer_ >= tuning_->dodgeSec)
		{
			phase_ = DodgePhase::Recovery;
			timer_ = 0.0f;
		}
		break;

	case DodgePhase::Recovery:
		timer_ += dt;
		if (timer_ >= tuning_->recoverySec)
		{
			phase_ = DodgePhase::Idle;
			timer_ = 0.0f;
			// クールダウンは後隙が終わってから数える
			cooldown_ = tuning_->cooldownSec;
		}
		break;
	}
}

bool PlayerDodge::IsInvincible() const
{
	return tuning_ && phase_ == DodgePhase::Dodge && timer_ >= tuning_->invincibleStartSec && timer_ <= tuning_->invincibleEndSec;
}

float PlayerDodge::GetPhaseProgress() const
{
	if (!tuning_)
	{
		return 0.0f;
	}
	float duration = 0.0f;
	switch (phase_)
	{
	case DodgePhase::Dodge: duration = tuning_->dodgeSec; break;
	case DodgePhase::Recovery: duration = tuning_->recoverySec; break;
	default: return 0.0f;
	}
	return std::clamp(timer_ / (std::max)(duration, kMinDuration), 0.0f, 1.0f);
}

bool PlayerDodge::CanCancelToAttack(bool counterActive) const
{
	if (!tuning_ || phase_ == DodgePhase::Idle)
	{
		return false;
	}
	if (counterActive)
	{
		return true;
	}
	if (!tuning_->cancelToAttack)
	{
		return false;
	}
	// 回避の開始から cancelStartSec 経ったら。後隙は常に OK
	return phase_ == DodgePhase::Recovery || timer_ >= tuning_->cancelStartSec;
}

KCE::Vector3 PlayerDodge::GetVelocity() const
{
	if (!tuning_ || phase_ != DodgePhase::Dodge)
	{
		return { 0.0f, 0.0f, 0.0f };
	}
	const float duration = (std::max)(tuning_->dodgeSec, kMinDuration);
	const float u = std::clamp(timer_ / duration, 0.0f, 1.0f);
	const float speed = kLinearDecayFactor * tuning_->dodgeDistance / duration * (1.0f - u);
	return direction_ * speed;
}
