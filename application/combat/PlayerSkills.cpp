#include "combat/PlayerSkills.h"
#include "feedback/EffectLayers.h"

#include <algorithm>
#include <cmath>

#include "gameobject/base/GameObject.h"
#include "manager/graphics/LineManager.h"

using KCE::Vector3;
using KCE::Vector4;

namespace
{
constexpr float kTwoPi = 6.2831853f;
// 突進の跡: 残る秒、本数、本の間隔（m）
constexpr float kTrailSec = 0.35f;
constexpr int kTrailLines = 7;
constexpr float kTrailSpacing = 0.13f;
// 鎖の輪: 半径（m）、分割、高さの段、回る速さ
constexpr float kBindRadius = 1.0f;
constexpr int kBindSegments = 6;
constexpr int kBindRings = 3;
constexpr float kBindSpin = 2.0f;
constexpr Vector4 kTrailColor = { 0.6f, 3.5f, 5.0f, 1.0f };
constexpr Vector4 kBindColor = { 3.2f, 2.3f, 0.7f, 1.0f };
} // namespace

SkillTuning::SkillTuning()
{
	Register("gaugeMax", &gaugeMax);
	Register("gainHit", &gainHit);
	Register("gainJustDodge", &gainJustDodge);
	Register("gainParry", &gainParry);
	Register("dashCost", &dashCost);
	Register("dashSec", &dashSec);
	Register("dashDistance", &dashDistance);
	Register("dashRadius", &dashRadius);
	Register("dashDamage", &dashDamage);
	Register("dashAimRange", &dashAimRange);
	Register("finalCost", &finalCost);
	Register("finalRadius", &finalRadius);
	Register("finalDamage", &finalDamage);
	Register("finalReadySec", &finalReadySec);
	Register("finalSwingSec", &finalSwingSec);
	Register("finalCutSec", &finalCutSec);
	Register("finalHushSec", &finalHushSec);
	Register("finalReturnSec", &finalReturnSec);
	Register("finalBlendInSec", &finalBlendInSec);
	Register("finalCloseForward", &finalCloseForward);
	Register("finalCloseSide", &finalCloseSide);
	Register("finalCloseHeight", &finalCloseHeight);
	Register("finalCloseFov", &finalCloseFov);
	Register("finalWideBack", &finalWideBack);
	Register("finalWideSide", &finalWideSide);
	Register("finalWideHeight", &finalWideHeight);
	Register("finalWideFov", &finalWideFov);
	Register("finalSplit", &finalSplit);
	Register("finalBgmDuck", &finalBgmDuck);
	Register("finalEnemySlow", &finalEnemySlow);
	Register("finalHudShowRatio", &finalHudShowRatio);
}

void PlayerSkills::Reset()
{
	phase_ = Phase::Idle;
	gauge_ = 0.0f;
	timer_ = 0.0f;
	trailRemaining_ = 0.0f;
	binds_ = {};
}

void PlayerSkills::AddGauge(float amount)
{
	if (tuning_)
	{
		gauge_ = std::clamp(gauge_ + amount, 0.0f, tuning_->gaugeMax);
	}
}

float PlayerSkills::GetGauge01() const
{
	return tuning_ && tuning_->gaugeMax > 0.0f ? gauge_ / tuning_->gaugeMax : 0.0f;
}

bool PlayerSkills::CanDash() const
{
	return tuning_ && !IsBusy() && gauge_ >= tuning_->dashCost;
}

bool PlayerSkills::CanFinal() const
{
	return tuning_ && !IsBusy() && gauge_ >= tuning_->finalCost;
}

bool PlayerSkills::StartDash(const Vector3& origin, const Vector3& direction)
{
	if (!CanDash())
	{
		return false;
	}
	gauge_ -= tuning_->dashCost;
	phase_ = Phase::Dash;
	timer_ = 0.0f;
	hitMask_ = 0;
	dashOrigin_ = origin;
	dashDirection_ = direction;
	return true;
}

bool PlayerSkills::StartFinal()
{
	if (!CanFinal())
	{
		return false;
	}
	gauge_ -= tuning_->finalCost;
	phase_ = Phase::Final;
	timer_ = 0.0f;
	return true;
}

bool PlayerSkills::Update(float dt, float realDt)
{
	clock_ += realDt;
	trailRemaining_ = (std::max)(0.0f, trailRemaining_ - realDt);
	for (Bind& bind : binds_)
	{
		bind.remaining = (std::max)(0.0f, bind.remaining - dt);
	}
	if (phase_ == Phase::Dash)
	{
		timer_ += dt;
		if (timer_ >= tuning_->dashSec)
		{
			phase_ = Phase::Idle;
		}
		trailRemaining_ = kTrailSec;
	}
	else if (phase_ == Phase::Final)
	{
		timer_ += realDt;
		if (timer_ >= tuning_->GetFinalSec())
		{
			phase_ = Phase::Idle;
			return true;
		}
	}
	return false;
}

Vector3 PlayerSkills::GetDashVelocity() const
{
	if (phase_ != Phase::Dash || tuning_->dashSec <= 0.0f)
	{
		return { 0.0f, 0.0f, 0.0f };
	}
	return dashDirection_ * (tuning_->dashDistance / tuning_->dashSec);
}

void PlayerSkills::AddBind(const KCE::GameObject* object, float sec)
{
	for (Bind& bind : binds_)
	{
		if (bind.remaining <= 0.0f || bind.object == object)
		{
			bind = { object, sec };
			return;
		}
	}
}

void PlayerSkills::DrawLines() const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	// 新しい演出では、EffectLayers::PlayDash が跡を出す
	if (trailRemaining_ > 0.0f && !EffectLayers::GetInstance().IsEnabled())
	{
		const float fade = trailRemaining_ / kTrailSec;
		const Vector3 side = { dashDirection_.z, 0.0f, -dashDirection_.x };
		const float length = tuning_->dashDistance * (std::min)(1.0f, timer_ / tuning_->dashSec);
		for (int i = 0; i < kTrailLines; ++i)
		{
			const float offset = static_cast<float>(i - kTrailLines / 2);
			const Vector3 from = dashOrigin_ + side * (offset * kTrailSpacing) + Vector3{ 0.0f, offset * kTrailSpacing * 0.5f, 0.0f };
			lines->DrawLine(from, from + dashDirection_ * length, { kTrailColor.x * fade, kTrailColor.y * fade, kTrailColor.z * fade, 1.0f });
		}
	}

	for (const Bind& bind : binds_)
	{
		if (bind.remaining <= 0.0f || !bind.object || !bind.object->IsVisible())
		{
			continue;
		}
		const Vector3 center = bind.object->GetPosition();
		for (int r = 0; r < kBindRings; ++r)
		{
			const float y = static_cast<float>(r - 1) * 0.45f;
			const float spin = clock_ * kBindSpin * (r % 2 == 0 ? 1.0f : -1.0f);
			for (int i = 0; i < kBindSegments; ++i)
			{
				const float a0 = spin + kTwoPi * static_cast<float>(i) / kBindSegments;
				const float a1 = spin + kTwoPi * static_cast<float>(i + 1) / kBindSegments;
				const Vector3 p0 = center + Vector3{ std::cos(a0) * kBindRadius, y, std::sin(a0) * kBindRadius };
				const Vector3 p1 = center + Vector3{ std::cos(a1) * kBindRadius, y, std::sin(a1) * kBindRadius };
				lines->DrawLine(p0, p1, kBindColor);
				lines->DrawLine(p0, { center.x, 0.05f, center.z }, kBindColor);
			}
		}
	}
}
