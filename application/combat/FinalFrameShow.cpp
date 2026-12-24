#include "combat/FinalFrameShow.h"

#include <algorithm>
#include <cmath>

#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "base/Camera.h"
#include "combat/PlayerSkills.h"
#include "feedback/FrameCut.h"
#include "manager/graphics/LineManager.h"

using KCE::Vector3;
using KCE::Vector4;

namespace
{
constexpr float kDegToRad = 3.14159265f / 180.0f;
constexpr float kTwoPi = 6.2831853f;
constexpr float kMinDuration = 1e-4f;
// カメラが床にめり込まない高さ
constexpr float kMinCameraHeight = 0.35f;
// 相手が近すぎても遠すぎても、画の中心が極端にならないように見る距離（m）
constexpr float kFocusMin = 2.5f;
constexpr float kFocusMax = 7.0f;
// 体の中心から見た、寄りの注視点の高さと、引きの注視点の高さ（m）
constexpr float kCloseLookHeight = 0.55f;
constexpr float kWideLookHeight = 0.75f;
// 引きの画で、相手のほうへ寄せて見る割合
constexpr float kWideLookRatio = 0.62f;
// 群れが相手のときは、手前の敵がかぶらないように引きのカメラを上げる（m）
constexpr float kCrowdLift = 1.8f;
// 上げた分に合わせて、見る所を下げる割合。自機が画面の下に寄りすぎないように
constexpr float kCrowdLookDrop = 0.7f;
// 寄りのカメラが、構えの間に近づく割合
constexpr float kPushIn = 0.22f;
// 題字。3回目の斬撃と同時に出す
constexpr float kTitleInSec = 0.06f;
// 升目が浮き出るのは、砕ける直前のこの秒
constexpr float kCellSec = 0.18f;
// 斬れた直後の明るさと、静かな間の明るさ
constexpr float kCutExposure = 1.2f;
constexpr float kExposureDecay = 14.0f;
constexpr float kHushExposure = 0.95f;
// 線だけの世界へ変わるまでの秒。最初の斬撃が来る前に終わらせる
constexpr float kWireSec = 0.12f;
// 静けさの間も、斬れた所がじわっと離れ続ける
constexpr float kDriftScale = 0.35f;
// 音。斬撃は回ごとに強くする
constexpr float kCutVolumeStart = 0.6f;
constexpr float kCutVolumeStep = 0.2f;

// 集まる光: 本数、始まりの半径（m）、長さ（m）、流れる回数
constexpr int kGatherLines = 90;
constexpr float kGatherRadius = 3.2f;
constexpr float kGatherLength = 1.1f;
constexpr float kGatherCycles = 2.0f;
constexpr float kGoldenAngle = 2.3999632f;
constexpr Vector4 kGatherColor = { 1.5f, 7.0f, 9.0f, 1.0f };

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}
} // namespace

void FinalFrameShow::Start(const Vector3& player, const Vector3& focus, float side, float cameraLimit, bool crowd)
{
	stage_ = Stage::Ready;
	time_ = 0.0f;
	cutsPlayed_ = 0;
	player_ = player;
	side_ = side;
	cameraLimit_ = cameraLimit;
	wideLift_ = crowd ? kCrowdLift : 0.0f;
	const Vector3 to = { focus.x - player.x, 0.0f, focus.z - player.z };
	distance_ = to.Length();
	if (distance_ > kMinDuration)
	{
		forward_ = to / distance_;
	}
	SoundBoard::GetInstance().Play("boss_phase");
}

void FinalFrameShow::Shatter()
{
	stage_ = Stage::Return;
	time_ = 0.0f;
	SoundBoard::GetInstance().SetBgmDuck(1.0f);
	SoundBoard::GetInstance().Play("boss_shatter");
	SoundBoard::GetInstance().Play("hit_strong");
	FrameCut::Look look;
	look.wire = 1.0f;
	look.split = tuning_->finalSplit * (1.0f + kDriftScale);
	look.shatterSec = 0.0f;
	look.cellLifeSec = tuning_->finalReturnSec;
	FrameCut::GetInstance().SetLook(look);
}

void FinalFrameShow::Stop()
{
	if (stage_ == Stage::None)
	{
		return;
	}
	stage_ = Stage::None;
	FrameCut::GetInstance().Stop();
	SoundBoard::GetInstance().SetBgmDuck(1.0f);
}

void FinalFrameShow::Update(float realDt)
{
	if (stage_ == Stage::None)
	{
		return;
	}
	time_ += realDt;
	if (stage_ == Stage::Ready && time_ >= tuning_->finalReadySec)
	{
		stage_ = Stage::Swing;
		time_ -= tuning_->finalReadySec;
		SoundBoard::GetInstance().Play(SoundNames::kSwingHeavy);
	}
	if (stage_ == Stage::Swing && time_ >= tuning_->finalSwingSec)
	{
		stage_ = Stage::Frozen;
		time_ -= tuning_->finalSwingSec;
		FrameCut::GetInstance().Capture();
		SoundBoard::GetInstance().SetBgmDuck(tuning_->finalBgmDuck);
	}
	if (stage_ == Stage::Frozen)
	{
		UpdateFrozen();
	}
	if (stage_ == Stage::Return)
	{
		if (time_ >= tuning_->finalReturnSec)
		{
			Stop();
			return;
		}
		FrameCut::Look look;
		look.wire = 1.0f;
		look.split = tuning_->finalSplit * (1.0f + kDriftScale);
		look.shatterSec = time_;
		look.cellLifeSec = tuning_->finalReturnSec;
		FrameCut::GetInstance().SetLook(look);
	}
}

void FinalFrameShow::UpdateFrozen()
{
	FrameCut::Look look;
	look.wire = std::clamp(time_ / kWireSec, 0.0f, 1.0f);
	const float interval = tuning_->finalCutSec / static_cast<float>(FrameCut::kCutCount);
	// 止まった一拍のあと、等間隔で斬る
	float sinceCut = -1.0f;
	for (size_t i = 0; i < FrameCut::kCutCount; ++i)
	{
		look.cutSec[i] = time_ - interval * static_cast<float>(i + 1);
		if (look.cutSec[i] < 0.0f)
		{
			continue;
		}
		sinceCut = look.cutSec[i];
		if (cutsPlayed_ <= static_cast<int>(i))
		{
			SoundBoard::GetInstance().Play("parry", kCutVolumeStart + kCutVolumeStep * static_cast<float>(cutsPlayed_));
			++cutsPlayed_;
		}
	}
	const float hush = time_ - tuning_->finalCutSec;
	const float hush01 = std::clamp(hush / (std::max)(tuning_->finalHushSec, kMinDuration), 0.0f, 1.0f);
	if (sinceCut >= 0.0f)
	{
		look.exposure = kHushExposure + (kCutExposure - kHushExposure) * std::exp(-kExposureDecay * sinceCut);
		look.split = tuning_->finalSplit * (1.0f + kDriftScale * hush01);
	}
	look.cells = std::clamp((hush - (tuning_->finalHushSec - kCellSec)) / kCellSec, 0.0f, 1.0f);
	FrameCut::GetInstance().SetLook(look);
}

Vector3 FinalFrameShow::Place(float forward, float side, float height) const
{
	const Vector3 right = { forward_.z, 0.0f, -forward_.x };
	Vector3 position = player_ + forward_ * forward + right * (side * side_);
	position.x = std::clamp(position.x, -cameraLimit_, cameraLimit_);
	position.z = std::clamp(position.z, -cameraLimit_, cameraLimit_);
	position.y = (std::max)(player_.y + height, kMinCameraHeight);
	return position;
}

FinalFrameShow::Pose FinalFrameShow::MakeClosePose() const
{
	const float t = std::clamp(time_ / (std::max)(tuning_->finalReadySec, kMinDuration), 0.0f, 1.0f);
	const float scale = 1.0f - kPushIn * Smooth(t);
	return { Place(tuning_->finalCloseForward * scale, tuning_->finalCloseSide * scale, tuning_->finalCloseHeight),
		player_ + Vector3{ 0.0f, kCloseLookHeight, 0.0f }, tuning_->finalCloseFov };
}

FinalFrameShow::Pose FinalFrameShow::MakeWidePose() const
{
	const float focus = std::clamp(distance_, kFocusMin, kFocusMax) * kWideLookRatio;
	// 題字を右下に出すので、自機がいつも左に来る側から撮る
	return { Place(-tuning_->finalWideBack, tuning_->finalWideSide * side_, tuning_->finalWideHeight + wideLift_),
		player_ + forward_ * focus + Vector3{ 0.0f, kWideLookHeight - wideLift_ * kCrowdLookDrop, 0.0f }, tuning_->finalWideFov };
}

void FinalFrameShow::ApplyCamera(KCE::Camera* camera) const
{
	if (!camera || stage_ == Stage::None)
	{
		return;
	}
	// 寄りへは滑らかに入る。引きへはカット。最後は引きから追従へ滑らかに戻す
	const Pose pose = stage_ == Stage::Ready ? MakeClosePose() : MakeWidePose();
	float weight = 1.0f;
	if (stage_ == Stage::Ready)
	{
		weight = Smooth(time_ / (std::max)(tuning_->finalBlendInSec, kMinDuration));
	}
	else if (stage_ == Stage::Return)
	{
		weight = 1.0f - Smooth(GetReturn01());
	}
	const Vector3 from = camera->GetTranslate();
	const Vector3 position = from + (pose.position - from) * weight;
	const Vector3 look = pose.target - pose.position;
	const float flat = std::sqrt(look.x * look.x + look.z * look.z);
	const KCE::Quaternion rotation = KCE::Quaternion::FromEuler({ std::atan2(-look.y, flat), std::atan2(look.x, look.z), 0.0f });
	camera->SetRotateQuaternion(KCE::Quaternion::Slerp(camera->GetRotateQuaternion(), rotation, weight));
	camera->SetTranslate(position);
	camera->SetFovY(camera->GetFovY() + (pose.fovDegrees * kDegToRad - camera->GetFovY()) * weight);
}

void FinalFrameShow::DrawLines() const
{
	if (stage_ != Stage::Ready)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float progress = time_ / (std::max)(tuning_->finalReadySec, kMinDuration);
	for (int i = 0; i < kGatherLines; ++i)
	{
		// 球の面に散らした所から、体の中心へ吸い込む
		const float n = static_cast<float>(i);
		const float up = 1.0f - 2.0f * (n + 0.5f) / static_cast<float>(kGatherLines);
		const float flat = std::sqrt(1.0f - up * up);
		const float angle = std::fmod(n * kGoldenAngle, kTwoPi);
		const Vector3 direction = { std::cos(angle) * flat, up, std::sin(angle) * flat };
		const float cycle = progress * kGatherCycles + n / static_cast<float>(kGatherLines);
		const float phase = cycle - std::floor(cycle);
		const float radius = kGatherRadius * (1.0f - phase) * (1.0f - phase);
		const float bright = phase * std::clamp(progress * 2.0f, 0.0f, 1.0f);
		const Vector3 from = player_ + direction * radius;
		if (from.y > 0.0f)
		{
			lines->DrawLine(from, from + direction * (kGatherLength * (1.0f - phase)), { kGatherColor.x * bright, kGatherColor.y * bright, kGatherColor.z * bright, 1.0f });
		}
	}
}

float FinalFrameShow::GetReturn01() const
{
	return stage_ == Stage::Return ? std::clamp(time_ / (std::max)(tuning_->finalReturnSec, kMinDuration), 0.0f, 1.0f) : 0.0f;
}

float FinalFrameShow::GetMotion() const
{
	switch (stage_)
	{
	case Stage::Ready: return std::clamp(time_ / (std::max)(tuning_->finalReadySec, kMinDuration), 0.0f, 1.0f);
	case Stage::Swing: return 1.0f + std::clamp(time_ / (std::max)(tuning_->finalSwingSec, kMinDuration), 0.0f, 1.0f);
	default: return 2.0f;
	}
}

float FinalFrameShow::GetTitleAlpha() const
{
	return stage_ == Stage::Frozen ? std::clamp((time_ - tuning_->finalCutSec) / kTitleInSec, 0.0f, 1.0f) : 0.0f;
}

bool FinalFrameShow::IsHudHidden() const
{
	// 大きく減るボスの体力を見せたいので、戻りの途中で出す
	return stage_ != Stage::None && (stage_ != Stage::Return || GetReturn01() < tuning_->finalHudShowRatio);
}
