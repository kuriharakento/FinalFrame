#include "combat/FinalFrameShow.h"

#include <algorithm>
#include <cmath>

#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "base/Camera.h"
#include "combat/PlayerSkills.h"
#include "feedback/FrameCut.h"

using KCE::Vector3;
using KCE::Vector4;

namespace
{
constexpr float kDegToRad = 3.14159265f / 180.0f;
constexpr float kMinDuration = 1e-4f;
constexpr float kAspect = 16.0f / 9.0f;
// 相手の体の大きさ（m）。ボスと雑魚
constexpr float kBossHeight = 4.4f;
constexpr float kBossRadius = 1.8f;
constexpr float kCrowdHeight = 2.2f;
constexpr float kCrowdRadius = 1.8f;
// 自機の背の高さと横の半径（m）
constexpr float kPlayerHeight = 2.0f;
constexpr float kPlayerRadius = 0.6f;
// カメラの画角（度）と、足りない時に広げる上限
constexpr float kFovDegrees = 48.0f;
constexpr float kMaxFovDegrees = 82.0f;
// 画面の端からどれだけ内側に収めるか
constexpr float kFrameMargin = 0.86f;
constexpr float kMinDistance = 3.6f;
constexpr float kMinCameraHeight = 0.5f;
// 壁より内側に置く（m）
constexpr float kWallInset = 0.6f;
// 試す向き。自機の後ろから横へ何度回すかと、見下ろす角度
constexpr float kYawDegrees[] = { 34.0f, 55.0f, 80.0f, 115.0f };
// 相手がすぐ前にいると重なるので、真横に近い向きから試す（m はその距離の境目）
constexpr float kCloseYawDegrees[] = { 80.0f, 100.0f, 55.0f, 115.0f };
constexpr float kCloseMeters = 4.5f;
constexpr float kPitchDegrees[] = { 12.0f, 28.0f, 45.0f };
// 斬っている間と、縦の一太刀で寄る割合
constexpr float kRushPush = 0.06f;
constexpr float kVerticalPush = 0.09f;
// 暗転しきるまで
constexpr float kDimInSec = 0.14f;
// 戻りで、暗転と斬り跡が消える速さ
constexpr float kReturnDimRate = 2.2f;
// 連続の斬りの本数（FrameCutSlash.PS.hlsl と合わせる）と、音を鳴らす間隔（本）
constexpr int kRushCount = 11;
constexpr int kRushSoundEvery = 2;
constexpr float kRushVolume = 0.55f;
// 縦の一太刀の振り下ろしの秒
constexpr float kVerticalSwingSec = 0.1f;
// 題字。縦の一太刀の後に出す
constexpr float kTitleDelaySec = 0.06f;
constexpr float kTitleInSec = 0.06f;

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

float Dot(const Vector3& a, const Vector3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}
} // namespace

void FinalFrameShow::Start(const Vector3& player, const Vector3& focus, float side, float cameraLimit, bool crowd)
{
	Stop();
	stage_ = Stage::Ready;
	time_ = 0.0f;
	cutsPlayed_ = 0;
	lethal_ = false;
	player_ = { player.x, 0.0f, player.z };
	target_ = { focus.x, 0.0f, focus.z };
	targetHeight_ = crowd ? kCrowdHeight : kBossHeight;
	targetRadius_ = crowd ? kCrowdRadius : kBossRadius;
	const Vector3 to = target_ - player_;
	if (to.Length() > kMinDuration)
	{
		forward_ = to / to.Length();
	}
	FitCamera(side, cameraLimit);
	SoundBoard::GetInstance().SetBgmDuck(tuning_->finalBgmDuck);
	SoundBoard::GetInstance().Play("boss_phase");
}

void FinalFrameShow::FitCamera(float side, float cameraLimit)
{
	const Vector3 right = { forward_.z, 0.0f, -forward_.x };
	const Vector3 targetSide = right * targetRadius_;
	const Vector3 playerSide = right * kPlayerRadius;
	const Vector3 up = { 0.0f, 1.0f, 0.0f };
	// 画面に必ず入れる点。2人の足元から頭まで
	const Vector3 points[] = {
		player_ - playerSide, player_ + playerSide, player_ + up * kPlayerHeight,
		target_ - targetSide, target_ + targetSide, target_ + up * targetHeight_,
		target_ - targetSide + up * targetHeight_, target_ + targetSide + up * targetHeight_,
		target_ - forward_ * targetRadius_, target_ + forward_ * targetRadius_,
	};
	const float tanY = std::tan(kFovDegrees * kDegToRad * 0.5f);
	const float tanX = tanY * kAspect;
	const float limit = cameraLimit - kWallInset;
	float bestOutside = -1.0f;
	const bool close = (target_ - player_).Length() < kCloseMeters;
	for (const float pitch : kPitchDegrees)
	{
		for (const float yaw : close ? kCloseYawDegrees : kYawDegrees)
		{
			for (const float way : { side, -side })
			{
				const float cosYaw = std::cos(yaw * kDegToRad);
				const float sinYaw = std::sin(yaw * kDegToRad);
				const float cosPitch = std::cos(pitch * kDegToRad);
				const Vector3 flat = forward_ * cosYaw - right * (way * sinYaw);
				const Vector3 f = { flat.x * cosPitch, -std::sin(pitch * kDegToRad), flat.z * cosPitch };
				const Vector3 r = { flat.z, 0.0f, -flat.x };
				const Vector3 u = { f.y * r.z - f.z * r.y, f.z * r.x - f.x * r.z, f.x * r.y - f.y * r.x };
				Vector3 low{ 1e9f, 1e9f, 1e9f };
				Vector3 high{ -1e9f, -1e9f, -1e9f };
				for (const Vector3& q : points)
				{
					const Vector3 v = { Dot(q - player_, r), Dot(q - player_, u), Dot(q - player_, f) };
					low = { (std::min)(low.x, v.x), (std::min)(low.y, v.y), (std::min)(low.z, v.z) };
					high = { (std::max)(high.x, v.x), (std::max)(high.y, v.y), (std::max)(high.z, v.z) };
				}
				const Vector3 center = player_ + r * ((low.x + high.x) * 0.5f) + u * ((low.y + high.y) * 0.5f) + f * ((low.z + high.z) * 0.5f);
				float distance = kMinDistance;
				for (const Vector3& q : points)
				{
					const Vector3 v = q - center;
					const float depth = Dot(v, f);
					distance = (std::max)(distance, std::fabs(Dot(v, r)) / (tanX * kFrameMargin) - depth);
					distance = (std::max)(distance, std::fabs(Dot(v, u)) / (tanY * kFrameMargin) - depth);
				}
				const Vector3 position = center - f * distance;
				const float outside = (std::max)({ std::fabs(position.x) - limit, std::fabs(position.z) - limit, kMinCameraHeight - position.y, 0.0f });
				if (bestOutside < 0.0f || outside < bestOutside)
				{
					bestOutside = outside;
					cameraCenter_ = center;
					cameraForward_ = f;
					cameraDistance_ = distance;
				}
				if (outside <= 0.0f)
				{
					cameraFovDegrees_ = kFovDegrees;
					return;
				}
			}
		}
	}
	// どれも壁の外なら、壁の内側へ寄せて、入り切るまで画角を広げる
	Vector3 position = cameraCenter_ - cameraForward_ * cameraDistance_;
	position.x = std::clamp(position.x, -limit, limit);
	position.z = std::clamp(position.z, -limit, limit);
	position.y = (std::max)(position.y, kMinCameraHeight);
	const Vector3 to = cameraCenter_ - position;
	cameraDistance_ = (std::max)(to.Length(), kMinDuration);
	cameraForward_ = to / cameraDistance_;
	const float flat = (std::max)(std::sqrt(cameraForward_.x * cameraForward_.x + cameraForward_.z * cameraForward_.z), kMinDuration);
	const Vector3 r = { cameraForward_.z / flat, 0.0f, -cameraForward_.x / flat };
	const Vector3 f = cameraForward_;
	const Vector3 u = { f.y * r.z - f.z * r.y, f.z * r.x - f.x * r.z, f.x * r.y - f.y * r.x };
	float need = tanY;
	for (const Vector3& q : points)
	{
		const Vector3 v = q - position;
		const float depth = (std::max)(Dot(v, f), 0.5f);
		need = (std::max)({ need, std::fabs(Dot(v, u)) / (depth * kFrameMargin), std::fabs(Dot(v, r)) / (depth * kFrameMargin * kAspect) });
	}
	cameraFovDegrees_ = (std::min)(2.0f * std::atan(need) / kDegToRad, kMaxFovDegrees);
}

void FinalFrameShow::Shatter(bool lethal)
{
	// 斬り終えた絵を出してから、とどめならそれを砕く
	stage_ = Stage::Vertical;
	time_ = tuning_->finalHushSec;
	SendLook();
	stage_ = Stage::Return;
	time_ = 0.0f;
	lethal_ = lethal;
	SoundBoard::GetInstance().SetBgmDuck(1.0f);
	if (lethal_)
	{
		FrameCut::GetInstance().Shatter(tuning_->finalReturnSec);
		SoundBoard::GetInstance().Play("boss_shatter");
	}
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
	// 区切りの秒は、skills.json の finalReady（暗転）→ finalCut（連続の斬り）→ finalSwing（ひと呼吸）→ finalHush（縦の一太刀）
	if (stage_ == Stage::Ready && time_ >= tuning_->finalReadySec)
	{
		stage_ = Stage::Rush;
		time_ -= tuning_->finalReadySec;
	}
	if (stage_ == Stage::Rush)
	{
		const float interval = tuning_->finalCutSec / static_cast<float>(kRushCount);
		while (cutsPlayed_ < kRushCount && time_ >= interval * static_cast<float>(cutsPlayed_))
		{
			if (cutsPlayed_ % kRushSoundEvery == 0)
			{
				SoundBoard::GetInstance().Play(SoundNames::kSwingHeavy, kRushVolume);
				SoundBoard::GetInstance().Play("hit_strong", kRushVolume);
			}
			++cutsPlayed_;
		}
		if (time_ >= tuning_->finalCutSec)
		{
			stage_ = Stage::Pause;
			time_ -= tuning_->finalCutSec;
		}
	}
	if (stage_ == Stage::Pause && time_ >= tuning_->finalSwingSec)
	{
		stage_ = Stage::Vertical;
		time_ -= tuning_->finalSwingSec;
		SoundBoard::GetInstance().Play("parry");
		SoundBoard::GetInstance().Play("hit_strong");
	}
	if (stage_ == Stage::Return)
	{
		if (time_ >= tuning_->finalReturnSec)
		{
			Stop();
			return;
		}
		if (lethal_)
		{
			FrameCut::GetInstance().SetShatterSec(time_);
			return;
		}
	}
	SendLook();
}

void FinalFrameShow::SendLook() const
{
	FrameCut::Look look;
	look.player = player_;
	look.target = target_;
	look.targetHeight = targetHeight_;
	look.targetRadius = targetRadius_;
	look.rushLength = tuning_->finalCutSec;
	look.split = tuning_->finalSplit;
	look.dim = 1.0f;
	// 今の区切りより前の分も足して、各演出の始まりからの秒にする
	switch (stage_)
	{
	case Stage::Ready:
		look.dim = Smooth(time_ / kDimInSec);
		look.gatherSec = time_;
		break;
	case Stage::Rush:
		look.rushSec = time_;
		break;
	case Stage::Pause:
		look.rushSec = tuning_->finalCutSec + time_;
		break;
	case Stage::Vertical:
		look.rushSec = tuning_->finalCutSec + tuning_->finalSwingSec + time_;
		look.verticalSec = time_;
		break;
	case Stage::Return:
	{
		const float gone = std::clamp(GetReturn01() * kReturnDimRate, 0.0f, 1.0f);
		look.dim = 1.0f - gone;
		look.fade = 1.0f - gone;
		look.rushSec = tuning_->finalCutSec + tuning_->finalSwingSec + tuning_->finalHushSec + time_;
		look.verticalSec = tuning_->finalHushSec + time_;
		break;
	}
	case Stage::None:
		return;
	}
	FrameCut::GetInstance().SetLook(look);
}

void FinalFrameShow::ApplyCamera(KCE::Camera* camera) const
{
	if (!camera || stage_ == Stage::None)
	{
		return;
	}
	float weight = 1.0f;
	float push = 0.0f;
	if (stage_ == Stage::Ready)
	{
		weight = Smooth(time_ / (std::max)(tuning_->finalBlendInSec, kMinDuration));
	}
	else if (stage_ == Stage::Rush)
	{
		push = kRushPush * std::clamp(time_ / (std::max)(tuning_->finalCutSec, kMinDuration), 0.0f, 1.0f);
	}
	else if (stage_ == Stage::Pause)
	{
		push = kRushPush;
	}
	else if (stage_ == Stage::Vertical)
	{
		push = kRushPush + (kVerticalPush - kRushPush) * Smooth(time_ / kVerticalSwingSec);
	}
	else if (stage_ == Stage::Return)
	{
		weight = 1.0f - Smooth(GetReturn01());
		push = kVerticalPush;
	}
	const Vector3 wanted = cameraCenter_ - cameraForward_ * (cameraDistance_ * (1.0f - push));
	const Vector3 from = camera->GetTranslate();
	const Vector3 position = from + (wanted - from) * weight;
	const float flat = std::sqrt(cameraForward_.x * cameraForward_.x + cameraForward_.z * cameraForward_.z);
	const KCE::Quaternion rotation = KCE::Quaternion::FromEuler({ std::atan2(-cameraForward_.y, flat), std::atan2(cameraForward_.x, cameraForward_.z), 0.0f });
	camera->SetRotateQuaternion(KCE::Quaternion::Slerp(camera->GetRotateQuaternion(), rotation, weight));
	camera->SetTranslate(position);
	camera->SetFovY(camera->GetFovY() + (cameraFovDegrees_ * kDegToRad - camera->GetFovY()) * weight);
}

float FinalFrameShow::GetReturn01() const
{
	return stage_ == Stage::Return ? std::clamp(time_ / (std::max)(tuning_->finalReturnSec, kMinDuration), 0.0f, 1.0f) : 0.0f;
}

float FinalFrameShow::GetMotion() const
{
	const auto ratio = [this](float length) { return std::clamp(time_ / (std::max)(length, kMinDuration), 0.0f, 1.0f); };
	switch (stage_)
	{
	case Stage::Ready: return ratio(tuning_->finalReadySec);
	case Stage::Rush:
	{
		// 1本ごとに振り抜き直す
		const float swing = time_ / (std::max)(tuning_->finalCutSec, kMinDuration) * static_cast<float>(kRushCount);
		return 1.0f + (swing - std::floor(swing));
	}
	case Stage::Pause: return 0.9f * ratio(tuning_->finalSwingSec);
	case Stage::Vertical: return 1.0f + ratio(kVerticalSwingSec);
	default: return 2.0f;
	}
}

float FinalFrameShow::GetTitleAlpha() const
{
	return stage_ == Stage::Vertical ? std::clamp((time_ - kTitleDelaySec) / kTitleInSec, 0.0f, 1.0f) : 0.0f;
}

bool FinalFrameShow::IsHudHidden() const
{
	// 大きく減るボスの体力を見せたいので、戻りの途中で出す
	return stage_ != Stage::None && (stage_ != Stage::Return || GetReturn01() < tuning_->finalHudShowRatio);
}
