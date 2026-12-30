#include "PlayerCombat.h"
#include "MotionTempo.h"

#include <algorithm>
#include <cmath>

namespace
{
// 向きの長さがほぼ 0 とみなす値
constexpr float kDirectionEpsilon = 0.01f;
// 0 割りを避ける秒の下限
constexpr float kMinDuration = 1e-4f;
// 薙ぎ払いへ分岐できる段（0 始まりで 2 段目）と、突きからつながる段
constexpr size_t kSweepFromStep = 1;
constexpr size_t kStepAfterThrust = 1;
// 薙ぎ払いの受付が閉じている印
constexpr float kSweepClosed = -1.0f;
} // namespace

void PlayerCombat::Reset()
{
	phase_ = AttackPhase::Idle;
	stepIndex_ = 0;
	timer_ = 0.0f;
	bufferRemaining_ = 0.0f;
	hitMask_ = 0;
	cameraImpactUsed_ = false;
	groundImpactUsed_ = false;
	sinceSecondStep_ = kSweepClosed;
	thrustRemaining_ = 0.0f;
	thrustAim_ = { 0.0f, 0.0f, 0.0f };
}

const ComboStepTuning& PlayerCombat::GetStep() const
{
	return tuning_->steps[(std::min)(stepIndex_, ComboTuning::kMoveCount - 1)];
}

size_t PlayerCombat::GetStepIndex() const
{
	if (stepIndex_ < ComboTuning::kMaxStepCount || !tuning_)
	{
		return stepIndex_;
	}
	return static_cast<size_t>(std::clamp(GetStep().motionStep, 1, static_cast<int>(tuning_->GetStepCount())) - 1);
}

void PlayerCombat::OpenThrustWindow()
{
	thrustRemaining_ = tuning_ ? tuning_->thrustWindowSec : 0.0f;
}

void PlayerCombat::SetThrustAim(const KCE::Vector3& direction, float maxAdvance)
{
	thrustAim_ = direction;
	thrustMaxAdvance_ = (std::max)(maxAdvance, 0.0f);
}

bool PlayerCombat::IsSweepReady() const
{
	return tuning_ && sinceSecondStep_ >= tuning_->sweepStartSec && sinceSecondStep_ <= tuning_->sweepEndSec;
}

void PlayerCombat::StartStep(size_t step, const KCE::Vector3& moveDirection, float currentYaw)
{
	stepIndex_ = step;
	phase_ = AttackPhase::Anticipation;
	timer_ = 0.0f;
	bufferRemaining_ = 0.0f;
	hitMask_ = 0;
	cameraImpactUsed_ = false;
	groundImpactUsed_ = false;
	sinceSecondStep_ = kSweepClosed;
	thrustRemaining_ = 0.0f;
	advanceDistance_ = GetStep().advanceDistance;

	// 突きは狙った相手へ。通り越さないように前進も削る
	if (step == ComboTuning::kThrust && thrustAim_.LengthSquared() > kDirectionEpsilon)
	{
		direction_ = thrustAim_;
		yaw_ = std::atan2(direction_.x, direction_.z);
		advanceDistance_ = (std::min)(advanceDistance_, thrustMaxAdvance_);
		return;
	}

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

	lastDt_ = dt;

	// 入力バッファ。押したら満タンにして、時間で減らす
	bufferRemaining_ = (std::max)(0.0f, bufferRemaining_ - dt);
	if (attackTriggered)
	{
		bufferRemaining_ = tuning_->inputBufferSec;
	}
	const bool buffered = bufferRemaining_ > 0.0f;
	thrustRemaining_ = (std::max)(0.0f, thrustRemaining_ - dt);
	if (sinceSecondStep_ >= 0.0f)
	{
		sinceSecondStep_ += dt;
	}

	switch (phase_)
	{
	case AttackPhase::Idle:
		if (buffered && !startBlocked_)
		{
			const size_t first = IsThrustReady() ? ComboTuning::kThrust : IsSweepReady() ? ComboTuning::kSweep : 0;
			StartStep(first, moveDirection, currentYaw);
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
			// 薙ぎ払いの間はここから数える。後隙が終わって動けるようになっても続く
			sinceSecondStep_ = stepIndex_ == kSweepFromStep ? 0.0f : kSweepClosed;
		}
		break;

	case AttackPhase::Recovery:
	{
		timer_ += dt;
		const bool thrust = stepIndex_ == ComboTuning::kThrust;
		const bool hasNext = thrust || stepIndex_ + 1 < tuning_->GetStepCount();
		if (buffered && hasNext && timer_ >= GetStep().chainStartSec)
		{
			// 次の段へ。後隙を途中で打ち切ってつなぐ
			StartStep(thrust ? kStepAfterThrust : stepIndex_ + 1, moveDirection, currentYaw);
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
	const float activeSec = (std::max)(step.activeSec, kMinDuration);
	float speed = advanceDistance_ / activeSec;
	if (lastDt_ > kMinDuration)
	{
		// 踏み込みは最初に一気に出る。1フレームで進む距離から速さを出すので、合計の距離はずれない
		const float moved = MotionTempo::EaseOut((timer_ + lastDt_) / activeSec) - MotionTempo::EaseOut(timer_ / activeSec);
		speed = MotionTempo::Mix(speed, advanceDistance_ * moved / lastDt_, step.tempo);
	}
	return direction_ * speed;
}

void PlayerCombat::GetHitSphere(const KCE::Vector3& playerPosition, KCE::Vector3& outCenter, float& outRadius) const
{
	const ComboStepTuning& step = GetStep();
	outCenter = { playerPosition.x + direction_.x * step.hitForwardOffset, step.hitHeight, playerPosition.z + direction_.z * step.hitForwardOffset };
	outRadius = step.hitRadius;
}
