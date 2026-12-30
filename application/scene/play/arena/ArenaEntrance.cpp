#include "ArenaEntrance.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "manager/graphics/LineManager.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 裂け目は、着地する場所のこれだけ後ろに開く（m）
constexpr float kRiftDistance = 5.5f;
// 飛び出す高さと、山なりの高さ（m）
constexpr float kLeapStartHeight = 1.5f;
constexpr float kLeapArc = 1.1f;
// お供の通り道。自機の右後ろへ来る
constexpr float kCompanionHeight = 1.7f;
constexpr float kCompanionArc = 0.8f;
constexpr float kCompanionSide = 1.1f;
constexpr float kCompanionBack = 1.0f;
// 出てくるまでは、床のずっと下に隠しておく
constexpr float kHiddenHeight = -30.0f;
// 着地してから立ち上がるまで
constexpr float kLandRecoverSec = 0.35f;

// 着地の輪
constexpr float kLandRingSec = 0.5f;
constexpr float kLandRingRadius = 3.2f;
constexpr float kLandRingHeight = 0.06f;
constexpr int kLandRingSegments = 40;
constexpr Vector4 kLandRingColor = { 0.6f, 2.4f, 3.4f, 1.0f };
} // namespace

const ArenaEntrance::Timing ArenaEntrance::kFull = { 0.55f, 1.35f, 2.05f, 1.75f, 2.5f, 2.6f };
const ArenaEntrance::Timing ArenaEntrance::kQuick = { 0.05f, 0.6f, 1.15f, 0.8f, 1.35f, 1.35f };

void ArenaEntrance::Initialize(KCE::Object3dCommon* common, KCE::LightManager* lights)
{
	// 向こう側は、抜けてきた練習の部屋
	rift_.Initialize(common, lights, RiftView::Net);
	active_ = false;
}

void ArenaEntrance::Finalize()
{
	rift_.Finalize();
	active_ = false;
}

void ArenaEntrance::Start(const Vector3& landing, bool quick)
{
	timing_ = quick ? &kQuick : &kFull;
	landing_ = landing;
	active_ = true;
	opened_ = false;
	leapPending_ = false;
	leapt_ = false;
	time_ = 0.0f;
}

void ArenaEntrance::Update(bool playing, float dt)
{
	rift_.Update(dt);
	if (!active_)
	{
		return;
	}
	time_ += dt;
	if (!opened_ && time_ >= timing_->openSec)
	{
		opened_ = true;
		rift_.Open({ landing_.x, 0.0f, landing_.z - kRiftDistance }, 0.0f, false);
	}
	if (!leapt_ && time_ >= timing_->leapSec)
	{
		leapt_ = true;
		leapPending_ = true;
		rift_.Pass();
	}
	if (time_ >= timing_->closeSec)
	{
		rift_.Close();
	}
	// スキップされたか、最後まで終わった。カメラの前をふさがないように、すぐ消す
	if (!playing)
	{
		rift_.Hide();
		leapPending_ = false;
		active_ = false;
	}
}

bool ArenaEntrance::ConsumeLeap()
{
	const bool leap = leapPending_;
	leapPending_ = false;
	return leap;
}

float ArenaEntrance::GetLeapSec() const
{
	return timing_->landSec - timing_->leapSec + kLandRecoverSec;
}

Vector3 ArenaEntrance::GetPlayerPosition() const
{
	if (!active_ || time_ >= timing_->landSec)
	{
		return landing_;
	}
	if (time_ < timing_->leapSec)
	{
		return { landing_.x, kHiddenHeight, landing_.z };
	}
	const float t = (time_ - timing_->leapSec) / (timing_->landSec - timing_->leapSec);
	return {
		landing_.x,
		landing_.y + kLeapStartHeight * (1.0f - t) + std::sin(t * std::numbers::pi_v<float>) * kLeapArc,
		landing_.z - kRiftDistance * (1.0f - t)
	};
}

bool ArenaEntrance::HoldsCompanion() const
{
	return active_ && time_ < timing_->companionEndSec;
}

Vector3 ArenaEntrance::GetCompanionPosition() const
{
	if (time_ < timing_->companionSec)
	{
		return { landing_.x, kHiddenHeight, landing_.z };
	}
	const float raw = std::clamp((time_ - timing_->companionSec) / (timing_->companionEndSec - timing_->companionSec), 0.0f, 1.0f);
	// 飛び出しは速く、着くころにゆっくり
	const float t = 1.0f - (1.0f - raw) * (1.0f - raw);
	return {
		landing_.x + kCompanionSide * t,
		kCompanionHeight + std::sin(t * std::numbers::pi_v<float>) * kCompanionArc,
		landing_.z - kRiftDistance + (kRiftDistance - kCompanionBack) * t
	};
}

void ArenaEntrance::DrawLines() const
{
	rift_.DrawLines();
	const float t = (time_ - timing_->landSec) / kLandRingSec;
	if (!active_ || t < 0.0f || t >= 1.0f)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float radius = kLandRingRadius * (1.0f - (1.0f - t) * (1.0f - t));
	const float fade = 1.0f - t;
	const Vector4 color = { kLandRingColor.x * fade, kLandRingColor.y * fade, kLandRingColor.z * fade, 1.0f };
	const auto pointAt = [&](int i)
	{
		const float angle = std::numbers::pi_v<float> * 2.0f * static_cast<float>(i) / static_cast<float>(kLandRingSegments);
		return Vector3{ landing_.x + std::cos(angle) * radius, kLandRingHeight, landing_.z + std::sin(angle) * radius };
	};
	for (int i = 0; i < kLandRingSegments; ++i)
	{
		lines->DrawLine(pointAt(i), pointAt(i + 1), color);
	}
}
