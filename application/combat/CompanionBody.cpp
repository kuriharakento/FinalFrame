#include "CompanionBody.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

#include "combat/CompanionTuning.h"
#include "combat/EnemyModel.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "math/MatrixFunc.h"
#include "ui/LoadPump.h"

namespace
{
using KCE::Vector3;

constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;

// 部品のモデルと付け根（体の大きさ単位）。tools/blender/make_companion_model.py の PIVOTS と揃える
struct PartDef
{
	const char* model;
	Vector3 pivot;
};
constexpr PartDef kPartDefs[] = {
	{ "body", { 0.0f, 0.0f, 0.0f } },
	{ "eyes", { 0.0f, 0.14f, 0.40f } },
	{ "ear_r", { 0.24f, 0.42f, -0.02f } },
	{ "ear_l", { -0.24f, 0.42f, -0.02f } },
	{ "fin_r", { 0.30f, -0.12f, -0.22f } },
	{ "fin_l", { -0.30f, -0.12f, -0.22f } },
	{ "tail", { 0.0f, -0.46f, -0.14f } },
};

// ばねの1回の刻みの上限（秒）。重いフレームで暴れないように分ける
constexpr float kSpringStepSec = 1.0f / 120.0f;
constexpr float kMaxDeltaSec = 0.1f;
constexpr float kMinDeltaSec = 1e-5f;
// 伸びの下限と上限
constexpr float kMinStretch = 0.45f;
constexpr float kMaxStretch = 2.0f;
// 速さの割合の上限と、なめらかさ。瞬間移動しても振り切れない
constexpr float kMaxMove = 1.3f;
constexpr float kMoveSharpness = 16.0f;
constexpr float kYawSharpness = 18.0f;
constexpr float kOffsetSharpness = 30.0f;

// 待機の揺れの、体からの遅れ（ラジアン）と、ひれのはばたきの速さ（息の何倍か）
constexpr float kEarLag = 0.9f;
constexpr float kTailLag = 1.7f;
constexpr float kFinBeat = 2.0f;
constexpr float kIdleRollDegrees = 5.0f;

// ぶつかった後の形が残る時間（秒）
constexpr float kStrikePoseSec = 0.4f;
// 支援の飛び込みのきりもみ（回転/秒）
constexpr float kDrillTurnsPerSec = 3.0f;
// 震えの速さ（ラジアン/秒）
constexpr float kTrembleSpeed = 70.0f;
// 宙返りの、踏み切りと着地の割合
constexpr float kFlipStart = 0.15f;
constexpr float kFlipEnd = 0.85f;

// まばたきの長さと、きょろきょろの長さ（秒）。片側を見ている割合
constexpr float kBlinkSec = 0.16f;
constexpr float kLookSec = 1.8f;
constexpr float kLookFirst = 0.4f;
constexpr float kLookSecond = 0.8f;
constexpr float kLookSharpness = 14.0f;
constexpr float kClosedEye = 0.12f;
constexpr float kHappyEye = 0.4f;
constexpr float kSurprisedEye = 1.6f;

/** @brief 2つの角度の差を -π〜π にする */
float WrapAngle(float angle)
{
	return std::remainder(angle, kTwoPi);
}

/** @brief 0〜1 を、出だしと終わりがなめらかな 0〜1 にする */
float Smooth(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

/** @brief 0〜1 で、0 から 1 に上がって 0 に戻る放物線 */
float Arc(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return 4.0f * t * (1.0f - t);
}

/** @brief 自分の軸で roll → pitch → yaw と回した向きを、GameObject の回転（X → Y → Z）に直す */
Vector3 ToObjectRotation(float pitch, float yaw, float roll)
{
	const KCE::Matrix4x4 m = KCE::MakeRotateZMatrix(roll) * KCE::MakeRotateXMatrix(pitch) * KCE::MakeRotateYMatrix(yaw);
	const float y = std::asin(std::clamp(-m.m[0][2], -1.0f, 1.0f));
	// 真横を向くと X と Z が区別できないので、Z を 0 にして解く
	constexpr float kGimbal = 0.9999f;
	if (std::abs(m.m[0][2]) > kGimbal)
	{
		return { std::atan2(-m.m[0][2] * m.m[1][0], m.m[1][1]), y, 0.0f };
	}
	return { std::atan2(m.m[1][2], m.m[2][2]), y, std::atan2(m.m[0][1], m.m[0][0]) };
}
} // namespace

void CompanionBody::Initialize(KCE::GameObjectManager* manager, const CompanionTuning* tuning)
{
	tuning_ = tuning;
	static_assert(std::size(kPartDefs) == kPartCount);
	for (size_t i = 0; i < kPartCount; ++i)
	{
		const PartDef& def = kPartDefs[i];
		// 体の子にしておくと、伸び縮みと傾きがそのまま耳やひれにもかかる
		const std::string name = std::string("Arena_Companion_") + def.model;
		KCE::GameObject* object = !manager ? nullptr : i == kBody ? manager->CreateGameObject(name) : manager->CreateChild(parts_[kBody], name);
		LoadPump::Tick();
		parts_[i] = object;
		if (!object)
		{
			continue;
		}
		ApplyModel(*object, std::string("companion/") + def.model);
		if (KCE::IRenderable3d* renderable = object->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
		object->SetPosition(def.pivot);
	}
	Reset();
}

void CompanionBody::Finalize()
{
	parts_.fill(nullptr);
	tuning_ = nullptr;
}

void CompanionBody::Reset()
{
	pose_.fill(0.0f);
	pose_[kUp] = 1.0f;
	pose_[kForward] = 1.0f;
	poseSpeed_.fill(0.0f);
	hasLastPosition_ = false;
	moveForward_ = 0.0f;
	moveRight_ = 0.0f;
	motion_ = CompanionMotion::Idle;
	strikeMotion_ = CompanionMotion::Idle;
	sinceStrike_ = kStrikePoseSec;
	sinceShot_ = 1000.0f;
	emote_ = CompanionEmote::None;
	pendingEmote_ = CompanionEmote::None;
	spinPitch_ = 0.0f;
	spinYaw_ = 0.0f;
	offset_ = { 0.0f, 0.0f, 0.0f };
	eyeOpen_ = 1.0f;
	sinceBlink_ = kBlinkSec;
	sinceLook_ = kLookSec;
	lookYaw_ = 0.0f;
	blinkWait_ = tuning_ ? tuning_->blinkIntervalSec : 0.0f;
	lookWait_ = tuning_ ? tuning_->lookIntervalSec : 0.0f;
}

void CompanionBody::PlayEmote(CompanionEmote emote)
{
	// 同じ動きの途中と、もっと強い気持ちの途中は、そのまま続ける
	if (emote_ != CompanionEmote::None && emote <= emote_)
	{
		return;
	}
	pendingEmote_ = (std::max)(pendingEmote_, emote);
}

void CompanionBody::Update(float realDt, const CompanionBodyInput& input)
{
	if (!tuning_ || !parts_[kBody])
	{
		return;
	}
	realDt = std::clamp(realDt, 0.0f, kMaxDeltaSec);
	if (!hasLastPosition_)
	{
		lastPosition_ = input.position;
		yaw_ = input.yaw;
		hasLastPosition_ = true;
	}
	UpdateVelocity(realDt, input);
	yaw_ = WrapAngle(yaw_ + WrapAngle(input.yaw - yaw_) * (1.0f - std::exp(-kYawSharpness * realDt)));
	phase_ = std::fmod(phase_ + tuning_->breathSpeed * realDt, kTwoPi);

	motionSec_ = input.motion == motion_ ? motionSec_ + realDt : 0.0f;
	motion_ = input.motion;
	sinceStrike_ += realDt;
	sinceShot_ += realDt;
	if (motion_ == CompanionMotion::CounterStrike || motion_ == CompanionMotion::AssistStrike || motion_ == CompanionMotion::UnionSlash)
	{
		if (motionSec_ <= 0.0f)
		{
			strikeMotion_ = motion_;
			sinceStrike_ = 0.0f;
		}
	}

	Pose target{};
	target[kUp] = 1.0f;
	target[kForward] = 1.0f;
	AddIdlePose(target);
	UpdateEmote(target, realDt);
	// 気持ちの動きの間は、撃つ動きや構えを重ねない
	if (emote_ == CompanionEmote::None)
	{
		AddMotionPose(target, input);
	}
	UpdateFidget(realDt, input.calm && motion_ == CompanionMotion::Idle && emote_ == CompanionEmote::None);

	// ばねで追いかける。体は固め、耳とひれと尾はゆるめ
	for (float rest = realDt; rest > kMinDeltaSec; rest -= kSpringStepSec)
	{
		const float step = (std::min)(rest, kSpringStepSec);
		for (size_t i = 0; i < kChannelCount; ++i)
		{
			const bool limb = i >= kEarPitch;
			const float stiffness = limb ? tuning_->limbSpring : tuning_->bodySpring;
			const float damping = limb ? tuning_->limbDamping : tuning_->bodyDamping;
			poseSpeed_[i] += ((target[i] - pose_[i]) * stiffness * stiffness - poseSpeed_[i] * 2.0f * damping * stiffness) * step;
			pose_[i] += poseSpeed_[i] * step;
		}
	}
	Apply(input);
}

void CompanionBody::MoveTo(const Vector3& position)
{
	if (parts_[kBody])
	{
		parts_[kBody]->SetPosition(position);
	}
}

void CompanionBody::UpdateVelocity(float realDt, const CompanionBodyInput& input)
{
	if (realDt <= kMinDeltaSec)
	{
		return;
	}
	const Vector3 moved = input.position - lastPosition_;
	lastPosition_ = input.position;
	const float scale = 1.0f / (realDt * (std::max)(tuning_->leanFullSpeed, 1.0f));
	const float forward = (moved.x * std::sin(yaw_) + moved.z * std::cos(yaw_)) * scale;
	const float right = (moved.x * std::cos(yaw_) - moved.z * std::sin(yaw_)) * scale;
	const float rate = 1.0f - std::exp(-kMoveSharpness * realDt);
	moveForward_ += (std::clamp(forward, -kMaxMove, kMaxMove) - moveForward_) * rate;
	moveRight_ += (std::clamp(right, -kMaxMove, kMaxMove) - moveRight_) * rate;
}

void CompanionBody::AddIdlePose(Pose& pose) const
{
	const CompanionTuning& t = *tuning_;
	pose[kUp] += t.breathAmount * std::sin(phase_);
	pose[kPitch] += t.leanDegrees * moveForward_;
	pose[kRoll] += kIdleRollDegrees * std::sin(phase_) - t.leanDegrees * moveRight_;
	pose[kEarPitch] += t.earSwayDegrees * std::sin(phase_ - kEarLag) - t.flowDegrees * moveForward_;
	pose[kEarRoll] += t.flowDegrees * moveRight_;
	pose[kFinSweep] += t.flowDegrees * moveForward_;
	pose[kFinLift] += t.finSwayDegrees * std::sin(phase_ * kFinBeat);
	pose[kTailPitch] += t.flowDegrees * moveForward_;
	pose[kTailRoll] += t.tailSwayDegrees * std::sin(phase_ - kTailLag) - t.flowDegrees * moveRight_;
}

void CompanionBody::AddMotionPose(Pose& pose, const CompanionBodyInput& input) const
{
	const float amount = tuning_->actionAmount;
	const auto add = [&](Channel channel, float value) { pose[channel] += value * amount; };

	// 数値は形そのもの（伸びは割合、角度は度）。全体の強さは actionAmount で変える
	switch (input.motion)
	{
	case CompanionMotion::Idle:
		break;
	case CompanionMotion::BoltCharge:
		add(kUp, -0.32f * input.charge);
		add(kPitch, -22.0f * input.charge);
		add(kEarPitch, -50.0f * input.charge);
		add(kFinSweep, 55.0f * input.charge);
		add(kTailPitch, -40.0f * input.charge);
		break;
	case CompanionMotion::Guard:
		add(kUp, -0.14f);
		add(kPitch, -14.0f);
		add(kEarSplay, 24.0f);
		add(kFinSweep, -40.0f);
		add(kFinLift, 28.0f);
		add(kTailPitch, 25.0f);
		break;
	case CompanionMotion::Brace:
		add(kUp, -0.38f * input.charge);
		add(kRoll, 9.0f * input.charge * std::sin(motionSec_ * kTrembleSpeed));
		add(kEarPitch, -55.0f);
		add(kFinSweep, 60.0f);
		add(kTailPitch, -45.0f);
		break;
	case CompanionMotion::CounterDash:
		add(kForward, 0.6f);
		add(kEarPitch, -40.0f);
		add(kFinSweep, 35.0f);
		add(kTailPitch, 30.0f);
		break;
	case CompanionMotion::AssistDash:
		add(kForward, 0.35f);
		add(kEarSplay, 20.0f);
		add(kFinSweep, -25.0f);
		add(kFinLift, 15.0f);
		break;
	case CompanionMotion::UnionReady:
		add(kUp, 0.18f * input.charge);
		add(kPitch, -20.0f * input.charge);
		add(kRoll, -28.0f * input.charge);
		add(kEarPitch, -30.0f * input.charge);
		add(kEarSplay, 25.0f * input.charge);
		add(kFinSweep, 35.0f * input.charge);
		add(kFinLift, 85.0f * input.charge);
		add(kTailRoll, 50.0f * input.charge);
		break;
	case CompanionMotion::CounterStrike:
	case CompanionMotion::AssistStrike:
	case CompanionMotion::UnionSlash:
		// 下の、ぶつかった後の形で動かす
		break;
	}

	if (sinceStrike_ < kStrikePoseSec)
	{
		const float rest = 1.0f - sinceStrike_ / kStrikePoseSec;
		if (strikeMotion_ == CompanionMotion::CounterStrike)
		{
			add(kForward, -0.4f * rest);
			add(kPitch, 40.0f * rest);
			add(kEarPitch, 70.0f * rest);
			add(kTailPitch, 60.0f * rest);
		}
		else if (strikeMotion_ == CompanionMotion::UnionSlash)
		{
			// 前へ倒れ込みながら、振りかぶったひれを一気に下ろす
			add(kForward, 0.35f * rest);
			add(kPitch, 38.0f * rest);
			add(kRoll, 42.0f * rest);
			add(kEarPitch, 55.0f * rest);
			add(kFinSweep, -75.0f * rest);
			add(kFinLift, -70.0f * rest);
			add(kTailRoll, -70.0f * rest);
		}
		else
		{
			add(kUp, 0.2f * rest);
			add(kEarSplay, 45.0f * rest);
			add(kFinSweep, -20.0f * rest);
			add(kFinLift, 55.0f * rest);
		}
	}
	if (sinceShot_ < tuning_->shotSec)
	{
		const float rest = 1.0f - sinceShot_ / tuning_->shotSec;
		add(kForward, 0.6f * rest);
		add(kPitch, 12.0f * rest);
		add(kEarPitch, -45.0f * rest);
		add(kFinLift, 50.0f * rest);
		add(kTailPitch, 55.0f * rest);
	}
}

void CompanionBody::UpdateEmote(Pose& pose, float realDt)
{
	const CompanionTuning& t = *tuning_;
	const bool acting = motion_ != CompanionMotion::Idle && motion_ != CompanionMotion::BoltCharge && motion_ != CompanionMotion::Guard;
	if (acting)
	{
		// 技を優先する。驚きは遅れて出すとおかしいので捨てる
		emote_ = CompanionEmote::None;
		if (pendingEmote_ == CompanionEmote::Surprise)
		{
			pendingEmote_ = CompanionEmote::None;
		}
	}
	else if (pendingEmote_ == CompanionEmote::Surprise || (pendingEmote_ != CompanionEmote::None && motion_ != CompanionMotion::Guard))
	{
		emote_ = pendingEmote_;
		pendingEmote_ = CompanionEmote::None;
		emoteSec_ = 0.0f;
	}

	spinPitch_ = 0.0f;
	spinYaw_ = 0.0f;
	float height = 0.0f;
	if (emote_ != CompanionEmote::None)
	{
		const float duration = emote_ == CompanionEmote::Joy ? t.joySec : emote_ == CompanionEmote::Surprise ? t.surpriseSec : t.victorySec;
		emoteSec_ += realDt;
		if (emoteSec_ >= duration)
		{
			emote_ = CompanionEmote::None;
		}
		const float time = duration > 0.0f ? std::clamp(emoteSec_ / duration, 0.0f, 1.0f) : 1.0f;
		switch (emote_)
		{
		case CompanionEmote::None:
			break;
		case CompanionEmote::Joy:
		{
			// 2回跳ねる。床で縮んで、空中で伸びる。2回目で1周回る
			constexpr float kHops = 2.0f;
			const float hop = std::fmod(time * kHops, 1.0f);
			const float swing = std::cos(hop * kTwoPi);
			height = Arc(hop) * t.joyHeight;
			spinYaw_ = Smooth(time * kHops - 1.0f) * kTwoPi;
			pose[kUp] -= 0.3f * swing;
			pose[kEarPitch] -= 35.0f * swing;
			pose[kEarSplay] += 20.0f;
			pose[kFinLift] -= 60.0f * swing;
			pose[kTailPitch] += 30.0f;
			break;
		}
		case CompanionEmote::Surprise:
		{
			// 最初の半分で飛び上がり、固まったまま震えて戻る
			const float rest = 1.0f - time;
			height = Arc(time * 1.5f) * t.surpriseHeight;
			pose[kUp] += 0.7f * rest;
			pose[kPitch] -= 25.0f * rest;
			pose[kRoll] += 12.0f * rest * std::sin(emoteSec_ * kTrembleSpeed);
			pose[kEarPitch] += 35.0f * rest;
			pose[kEarSplay] += 35.0f * rest;
			pose[kFinLift] += 75.0f * rest;
			pose[kTailPitch] += 70.0f * rest;
			break;
		}
		case CompanionEmote::Victory:
		{
			// 縮んで踏み切り、後ろへ回って、縮んで着地する
			const float flight = (time - kFlipStart) / (kFlipEnd - kFlipStart);
			const bool flying = flight > 0.0f && flight < 1.0f;
			height = Arc(flight) * t.victoryHeight;
			spinPitch_ = -Smooth(flight) * kTwoPi * std::round(t.victoryFlips);
			pose[kUp] += flying ? 0.15f : -0.4f;
			pose[kEarPitch] += flying ? -30.0f : 30.0f;
			pose[kFinLift] += flying ? 50.0f : -40.0f;
			pose[kTailPitch] += flying ? 45.0f : 0.0f;
			break;
		}
		}
	}
	// 技の回転
	if (motion_ == CompanionMotion::Idle && emote_ == CompanionEmote::None && strikeMotion_ == CompanionMotion::AssistStrike
		|| motion_ == CompanionMotion::AssistStrike)
	{
		spinYaw_ = Smooth(sinceStrike_ / kStrikePoseSec) * kTwoPi;
	}
	else if (motion_ == CompanionMotion::UnionSlash)
	{
		// 右から左へ抜ける向きに回る
		spinYaw_ = -Smooth(sinceStrike_ / kStrikePoseSec) * kTwoPi;
	}
	// 途中で技に切り替わっても、位置が飛ばないようになめらかに戻す
	offset_.y += (height - offset_.y) * (1.0f - std::exp(-kOffsetSharpness * realDt));
}

void CompanionBody::UpdateFidget(float realDt, bool canLook)
{
	// 間隔をばらつかせる。揺れの位相を使えば、乱数を持たなくても揃わない
	const float vary = 1.0f + 0.4f * std::sin(phase_ * 3.0f);
	blinkWait_ -= realDt;
	sinceBlink_ += realDt;
	if (blinkWait_ <= 0.0f)
	{
		blinkWait_ = tuning_->blinkIntervalSec * vary;
		sinceBlink_ = 0.0f;
	}
	eyeOpen_ = emote_ == CompanionEmote::Surprise ? kSurprisedEye : emote_ != CompanionEmote::None ? kHappyEye : 1.0f;
	if (sinceBlink_ < kBlinkSec)
	{
		eyeOpen_ *= (std::max)(1.0f - Arc(sinceBlink_ / kBlinkSec), kClosedEye);
	}

	lookWait_ -= realDt;
	sinceLook_ += realDt;
	if (lookWait_ <= 0.0f && canLook)
	{
		lookWait_ = tuning_->lookIntervalSec * vary;
		sinceLook_ = 0.0f;
	}
	const float look = sinceLook_ / kLookSec;
	const float side = !canLook || look >= kLookSecond ? 0.0f : look < kLookFirst ? 1.0f : -1.0f;
	lookYaw_ += (side * tuning_->lookDegrees * kDegToRad - lookYaw_) * (1.0f - std::exp(-kLookSharpness * realDt));
}

void CompanionBody::Apply(const CompanionBodyInput& input)
{
	const auto angle = [&](Channel channel) { return pose_[channel] * kDegToRad; };

	// 体積が変わらないように、伸びた分だけ細くする
	const float up = std::clamp(pose_[kUp], kMinStretch, kMaxStretch);
	const float forward = std::clamp(pose_[kForward], kMinStretch, kMaxStretch);
	KCE::GameObject& body = *parts_[kBody];
	body.SetPosition(input.position + offset_);
	body.SetScale({ input.size / std::sqrt(up * forward), input.size * up / std::sqrt(forward), input.size * forward / std::sqrt(up) });
	const float drill = motion_ == CompanionMotion::AssistDash ? motionSec_ * kDrillTurnsPerSec * kTwoPi : 0.0f;
	body.SetRotation(ToObjectRotation(angle(kPitch) + spinPitch_, yaw_ + lookYaw_ + spinYaw_, angle(kRoll) + drill));

	const auto rotate = [&](Part part, const Vector3& rotation)
	{
		if (parts_[part])
		{
			parts_[part]->SetRotation(rotation);
		}
	};
	rotate(kEarRight, { angle(kEarPitch), 0.0f, angle(kEarRoll) - angle(kEarSplay) });
	rotate(kEarLeft, { angle(kEarPitch), 0.0f, angle(kEarRoll) + angle(kEarSplay) });
	rotate(kFinRight, { 0.0f, angle(kFinSweep), angle(kFinLift) });
	rotate(kFinLeft, { 0.0f, -angle(kFinSweep), -angle(kFinLift) });
	rotate(kTail, { angle(kTailPitch), 0.0f, angle(kTailRoll) });
	if (parts_[kEyes])
	{
		parts_[kEyes]->SetScale({ 1.0f, eyeOpen_, 1.0f });
	}
	for (KCE::GameObject* part : parts_)
	{
		if (part)
		{
			part->SetColor(input.color);
		}
	}
}
