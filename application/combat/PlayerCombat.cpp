#include "PlayerCombat.h"

#include <algorithm>
#include <cmath>

namespace
{
// 向きの長さがほぼ 0 とみなす値
constexpr float kDirectionEpsilon = 0.01f;
// 0 割りを避ける秒の下限
constexpr float kMinDuration = 1e-4f;
} // namespace

void PlayerCombat::Reset()
{
	phase_ = AttackPhase::Idle;
	stepIndex_ = 0;
	timer_ = 0.0f;
	bufferRemaining_ = 0.0f;
	hitMask_ = 0;
}

const ComboStepTuning& PlayerCombat::GetStep() const
{
	return tuning_->steps[(std::min)(stepIndex_, ComboTuning::kStepCount - 1)];
}

void PlayerCombat::StartStep(size_t step, const KCE::Vector3& moveDirection, float currentYaw)
{
	stepIndex_ = step;
	phase_ = AttackPhase::Anticipation;
	timer_ = 0.0f;
	bufferRemaining_ = 0.0f;
	hitMask_ = 0;

	// 向き: 移動入力があればその向き、なければ今の向き
	const float length = std::sqrt(moveDirection.x * moveDirection.x + moveDirection.z * moveDirection.z);
	if (length > kDirectionEpsilon)
	{
		direction_ = { moveDirection.x / length, 0.0f, moveDirection.z / length };
		yaw_ = std::atan2(direction_.x, direction_.z);
	}
	else
	{
		yaw_ = currentYaw;
		direction_ = { std::sin(currentYaw), 0.0f, std::cos(currentYaw) };
	}
}

void PlayerCombat::Update(float dt, bool attackTriggered, const KCE::Vector3& moveDirection, float currentYaw)
{
	if (!tuning_)
	{
		return;
	}

	// 入力バッファ。押したら満タンにして、時間で減らす
	bufferRemaining_ = (std::max)(0.0f, bufferRemaining_ - dt);
	if (attackTriggered)
	{
		bufferRemaining_ = tuning_->inputBufferSec;
	}
	const bool buffered = bufferRemaining_ > 0.0f;

	switch (phase_)
	{
	case AttackPhase::Idle:
		if (buffered && !startBlocked_)
		{
			StartStep(0, moveDirection, currentYaw);
		}
		break;

	case AttackPhase::Anticipation:
		timer_ += dt;
		if (timer_ >= GetStep().anticipationSec)
		{
			phase_ = AttackPhase::Active;
			timer_ = 0.0f;
			hitMask_ = 0;
		}
		break;

	case AttackPhase::Active:
		timer_ += dt;
		if (timer_ >= GetStep().activeSec)
		{
			phase_ = AttackPhase::Recovery;
			timer_ = 0.0f;
		}
		break;

	case AttackPhase::Recovery:
	{
		timer_ += dt;
		const bool hasNext = stepIndex_ + 1 < ComboTuning::kStepCount;
		if (buffered && hasNext && timer_ >= GetStep().chainStartSec)
		{
			// 次の段へ。後隙を途中で打ち切ってつなぐ
			StartStep(stepIndex_ + 1, moveDirection, currentYaw);
		}
		else if (timer_ >= GetStep().recoverySec)
		{
			// つながなかった（または最終段）。コンボは最初に戻る
			phase_ = AttackPhase::Idle;
			stepIndex_ = 0;
			timer_ = 0.0f;
		}
		break;
	}
	}
}

float PlayerCombat::GetPhaseProgress() const
{
	const ComboStepTuning& step = GetStep();
	float duration = 0.0f;
	switch (phase_)
	{
	case AttackPhase::Anticipation: duration = step.anticipationSec; break;
	case AttackPhase::Active: duration = step.activeSec; break;
	case AttackPhase::Recovery: duration = step.recoverySec; break;
	default: return 0.0f;
	}
	return std::clamp(timer_ / (std::max)(duration, kMinDuration), 0.0f, 1.0f);
}

KCE::Vector3 PlayerCombat::GetAdvanceVelocity() const
{
	if (phase_ != AttackPhase::Active)
	{
		return { 0.0f, 0.0f, 0.0f };
	}
	const ComboStepTuning& step = GetStep();
	const float speed = step.advanceDistance / (std::max)(step.activeSec, kMinDuration);
	return direction_ * speed;
}

void PlayerCombat::GetHitSphere(const KCE::Vector3& playerPosition, KCE::Vector3& outCenter, float& outRadius) const
{
	const ComboStepTuning& step = GetStep();
	outCenter = { playerPosition.x + direction_.x * step.hitForwardOffset, step.hitHeight, playerPosition.z + direction_.z * step.hitForwardOffset };
	outRadius = step.hitRadius;
}
