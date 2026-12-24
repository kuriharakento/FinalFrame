#include "BossShowcase.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "manager/graphics/LineManager.h"
#include "math/Vector4.h"
#include "sequencer/runtime/CutsceneManager.h"
#include "time/TimeManager.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr char kTuningPath[] = "json/arena/boss_showcase.json";
// カメラのシーケンス（Resources/json/sequence からの相対）
constexpr char kIntroSequence[] = "boss/intro.json";
constexpr char kPhaseSequence[] = "boss/phase2.json";
constexpr char kFinishSequence[] = "boss/finish.json";
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kMinDuration = 1e-4f;
constexpr float kMaxDt = 0.1f;
constexpr float kDirectionEpsilon = 0.001f;
// 帯が出入りする速さ（カメラの重みに掛ける）
constexpr float kLetterboxGain = 1.5f;
// 見出しが出始める時刻と、出きるまで
constexpr float kTitleDelaySec = 0.25f;
constexpr float kTitleFadeSec = 0.2f;

// 衝撃波: 輪の分割、重ねる本数、輪どうしの間隔と高さ
constexpr int kRingSegments = 64;
constexpr int kRingCount = 4;
constexpr float kRingGap = 0.35f;
constexpr float kRingBaseHeight = 0.15f;
constexpr float kRingHeightStep = 0.45f;
constexpr Vector3 kRingColor = { 6.0f, 0.6f, 1.6f };
constexpr Vector3 kShatterRingColor = { 6.0f, 6.0f, 7.0f };

// ひび: 本数、節の数、届く長さ、折れ幅、体の中心の高さ
constexpr int kCrackCount = 14;
constexpr int kCrackSegments = 5;
constexpr float kCrackLength = 3.6f;
constexpr float kCrackJitter = 0.5f;
constexpr float kCrackCenterHeight = 1.8f;
constexpr Vector3 kCrackColor = { 6.0f, 6.5f, 7.5f };

float Hash01(int seed)
{
	const float value = std::sin(static_cast<float>(seed) * 12.9898f) * 43758.5453f;
	return value - std::floor(value);
}

void Line(const Vector3& from, const Vector3& to, const Vector3& color, float fade)
{
	KCE::LineManager::GetInstance()->DrawLine(from, to, { color.x * fade, color.y * fade, color.z * fade, 1.0f });
}
} // namespace

BossShowcaseTuning::BossShowcaseTuning()
{
	Register("blendInSec", &blendInSec);
	Register("blendOutSec", &blendOutSec);
	Register("introSkipDelaySec", &introSkipDelaySec);
	Register("phaseTimeScale", &phaseTimeScale);
	Register("shockwaveSec", &shockwaveSec);
	Register("shockwaveRadius", &shockwaveRadius);
	Register("flashSec", &flashSec);
	Register("flashAlpha", &flashAlpha);
	Register("moodSec", &moodSec);
	Register("moodLightTint", &moodLightTint);
	Register("moodFogColor", &moodFogColor);
}

void BossShowcase::Initialize()
{
	tuning_.Load(kTuningPath);
	Reset();
}

void BossShowcase::Reset()
{
	// 再生中なら止めて、カメラを追従へ戻す
	if (shot_ != Shot::None && KCE::CutsceneManager::HasInstance())
	{
		KCE::CutsceneManager::GetInstance()->Stop();
	}
	shot_ = Shot::None;
	time_ = 0.0f;
	ending_ = false;
	impact_ = 1000.0f;
	shattered_ = false;
	phase2_ = false;
	mood_ = 0.0f;
}

void BossShowcase::Start(Shot shot, const char* sequencePath, float blendInSec, const Vector3& boss, const Vector3& player)
{
	focus_ = { boss.x, 0.0f, boss.z };
	const Vector3 d = { player.x - boss.x, 0.0f, player.z - boss.z };
	const float length = std::sqrt(d.x * d.x + d.z * d.z);
	toPlayer_ = length > kDirectionEpsilon ? Vector3{ d.x / length, 0.0f, d.z / length } : Vector3{ 0.0f, 0.0f, -1.0f };

	KCE::CutsceneRequest request;
	request.sequencePath = sequencePath;
	request.blendInTime = blendInSec;
	request.blendOutTime = tuning_.blendOutSec;
	// 操作の止め方とスキップはシーンが持つ（START はポーズに使う）
	request.lockInput = false;
	request.skippable = false;
	request.useOrigin = true;
	request.originPosition = focus_;
	request.originYaw = std::atan2(toPlayer_.x, toPlayer_.z);
	// このクラスは Reset で再生を止めてから消えるので、this は残らない
	request.onFinished = [this](bool) { OnCutsceneFinished(); };

	KCE::CutsceneManager* cutscene = KCE::CutsceneManager::GetInstance();
	// 読めなければ、カメラ演出なしで進む（理由はマネージャーがログに出す）
	const bool played = cutscene->Play(request);
	// ポーズで一緒に止まるようにする。前の演出の後片付けは Play の中で済んでいる
	if (played)
	{
		cutscene->SetClock(KCE::TimeManager::GetInstance().GameClock());
	}
	shot_ = played ? shot : Shot::None;
	time_ = 0.0f;
	ending_ = false;
	shattered_ = false;
}

void BossShowcase::OnCutsceneFinished()
{
	// ほかの演出に差し替えられたときもここに来る。時計は既定へ戻しておく
	KCE::CutsceneManager::GetInstance()->SetClock(KCE::ClockId{});
	shot_ = Shot::None;
	ending_ = false;
}

void BossShowcase::BeginEnding()
{
	if (!ending_)
	{
		ending_ = true;
		endTime_ = time_;
	}
}

void BossShowcase::StartImpact()
{
	impact_ = 0.0f;
}

void BossShowcase::StartIntro(const Vector3& boss, const Vector3& player)
{
	// 登場は最初から寄った画（カット）
	Start(Shot::Intro, kIntroSequence, 0.0f, boss, player);
}

void BossShowcase::StartPhaseShift(const Vector3& boss, const Vector3& player)
{
	Start(Shot::PhaseShift, kPhaseSequence, tuning_.blendInSec, boss, player);
	phase2_ = true;
	StartImpact();
}

void BossShowcase::StartFinish(const Vector3& boss, const Vector3& player, float untilShatterSec)
{
	Start(Shot::Finish, kFinishSequence, tuning_.blendInSec, boss, player);
	untilShatter_ = untilShatterSec;
	// 倒したら、光は元へ戻していく
	phase2_ = false;
}

void BossShowcase::Shatter()
{
	shattered_ = true;
	shatterTime_ = time_;
	StartImpact();
}

void BossShowcase::Update(float realDt)
{
	const float dt = std::clamp(realDt, 0.0f, kMaxDt);
	impact_ += dt;
	const float step = dt / (std::max)(tuning_.moodSec, kMinDuration);
	mood_ = std::clamp(mood_ + (phase2_ ? step : -step), 0.0f, 1.0f);
	if (shot_ == Shot::None)
	{
		return;
	}
	time_ += dt;
	if (KCE::CutsceneManager::GetInstance()->GetState() == KCE::CutsceneManager::State::BlendingOut)
	{
		BeginEnding();
	}
}

bool BossShowcase::IsIntroPlaying() const
{
	// 戻りの区間はもう遊べる
	return shot_ == Shot::Intro && !ending_;
}

void BossShowcase::SkipIntro()
{
	if (IsIntroPlaying() && time_ >= tuning_.introSkipDelaySec)
	{
		BeginEnding();
		KCE::CutsceneManager::GetInstance()->Skip();
	}
}

bool BossShowcase::GetTimeScale(float& outScale) const
{
	if (IsIntroPlaying())
	{
		outScale = 0.0f;
		return true;
	}
	if (shot_ == Shot::PhaseShift)
	{
		// カメラが戻るのに合わせて、元の速さへ戻していく
		const float slow = std::clamp(tuning_.phaseTimeScale, 0.0f, 1.0f);
		outScale = ending_ ? slow + (1.0f - slow) * (1.0f - Weight()) : slow;
		return true;
	}
	return false;
}

float BossShowcase::Weight() const
{
	if (shot_ == Shot::None)
	{
		return 0.0f;
	}
	if (ending_)
	{
		return 1.0f - std::clamp((time_ - endTime_) / (std::max)(tuning_.blendOutSec, kMinDuration), 0.0f, 1.0f);
	}
	return shot_ == Shot::Intro ? 1.0f : std::clamp(time_ / (std::max)(tuning_.blendInSec, kMinDuration), 0.0f, 1.0f);
}

void BossShowcase::DrawLines() const
{
	// 砕ける前: 体の中心からひびが伸びる
	if (shot_ == Shot::Finish && !shattered_)
	{
		const float grow = std::clamp(time_ / (std::max)(untilShatter_, kMinDuration), 0.0f, 1.0f);
		const Vector3 center = { focus_.x, kCrackCenterHeight, focus_.z };
		const Vector3 right = { toPlayer_.z, 0.0f, -toPlayer_.x };
		// ひびは時間とともに本数も増える
		const int count = 1 + static_cast<int>(grow * (kCrackCount - 1));
		for (int i = 0; i < count; ++i)
		{
			const float angle = kTwoPi * Hash01(i * 7 + 1);
			const Vector3 axis = right * std::cos(angle) + Vector3{ 0.0f, std::sin(angle), 0.0f };
			Vector3 from = center + toPlayer_ * 1.0f;
			for (int s = 1; s <= kCrackSegments; ++s)
			{
				const float reach = kCrackLength * grow * static_cast<float>(s) / kCrackSegments;
				const float bend = (Hash01(i * 31 + s * 5) - 0.5f) * 2.0f * kCrackJitter;
				const Vector3 to = center + toPlayer_ * 1.0f + axis * reach + Vector3{ right.x * bend, bend, right.z * bend };
				Line(from, to, kCrackColor, 1.0f);
				from = to;
			}
		}
	}

	if (impact_ >= tuning_.shockwaveSec)
	{
		return;
	}
	const float t = impact_ / (std::max)(tuning_.shockwaveSec, kMinDuration);
	const float out = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
	const float fade = 1.0f - t * t;
	const Vector3 color = shattered_ ? kShatterRingColor : kRingColor;
	for (int ring = 0; ring < kRingCount; ++ring)
	{
		const float radius = (std::max)(tuning_.shockwaveRadius * out - kRingGap * static_cast<float>(ring), 0.0f);
		const float y = kRingBaseHeight + kRingHeightStep * static_cast<float>(ring);
		Vector3 previous = focus_ + Vector3{ radius, y, 0.0f };
		for (int i = 1; i <= kRingSegments; ++i)
		{
			const float angle = kTwoPi * static_cast<float>(i) / kRingSegments;
			const Vector3 next = focus_ + Vector3{ std::cos(angle) * radius, y, std::sin(angle) * radius };
			Line(previous, next, color, fade);
			previous = next;
		}
	}
}

HudCinematicState BossShowcase::GetOverlay() const
{
	HudCinematicState state;
	if (impact_ < tuning_.flashSec)
	{
		state.flash01 = (1.0f - impact_ / (std::max)(tuning_.flashSec, kMinDuration)) * tuning_.flashAlpha;
	}
	if (shot_ == Shot::None)
	{
		return state;
	}
	state.letterbox01 = std::clamp(Weight() * kLetterboxGain, 0.0f, 1.0f);
	float titleTime = time_ - kTitleDelaySec;
	switch (shot_)
	{
	case Shot::Intro:
		state.title = "バグの親玉";
		state.subTitle = "WARNING";
		state.showSkipHint = IsIntroPlaying();
		break;
	case Shot::PhaseShift:
		state.title = "暴走";
		state.subTitle = "PHASE 2";
		break;
	case Shot::Finish:
		// 見出しは砕けてから
		titleTime = shattered_ ? time_ - shatterTime_ - kTitleDelaySec : 0.0f;
		state.title = "撃破";
		state.subTitle = "DEBUG COMPLETE";
		break;
	case Shot::None:
		break;
	}
	state.titleAlpha = std::clamp(titleTime / kTitleFadeSec, 0.0f, 1.0f) * state.letterbox01;
	return state;
}
