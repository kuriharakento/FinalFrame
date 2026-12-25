#include "SuccessFeedback.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "audio/SoundBoard.h"
#include "base/Camera.h"
#include "combat/PlayerModel.h"
#include "feedback/GameClockNames.h"
#include "feedback/SuccessLook.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "graphics/3d/Object3d.h"
#include "time/TimeManager.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr char kTuningPath[] = "json/arena/success_feedback.json";
constexpr float kDegToRad = 3.14159265f / 180.0f;
constexpr float kPi = 3.14159265f;
constexpr float kMinDuration = 1e-4f;
constexpr float kFinished = 1000.0f;
// 刃が当たる所。体の半径に対する割合と、高さの範囲（m）
constexpr float kContactDepth = 0.8f;
constexpr float kMinContactHeight = 0.9f;
constexpr float kMaxContactHeight = 1.7f;
constexpr int kMaxStreakLevel = 2;
// 亀裂と斬りの長さは、体の半径がこの大きさ（ボス）のときの値。雑魚には縮めて出す（m と下限の割合）
constexpr float kFullSizeRadius = 1.7f;
constexpr float kMinSizeRatio = 0.55f;
// カメラが寄りきるまで（秒）と、床にめり込まない高さ（m）
constexpr float kCameraInSec = 0.07f;
constexpr float kMinCameraHeight = 0.5f;
// ジャスト回避で見る高さ（足元から。m）
constexpr float kJustLookHeight = 1.3f;
// 早めの火花の亀裂の本数
constexpr float kEarlySparkCount = 7.0f;
// 斬りが端まで走る割合
constexpr float kSlashGrowRatio = 0.22f;

// 残像の色と、砕けた破片。敵の破片は紫に、亀裂の金を混ぜる
constexpr Vector4 kAfterimageColor = { 0.12f, 1.1f, 3.6f, 1.0f };
constexpr Vector4 kAfterimageAccent = { 1.2f, 3.6f, 5.0f, 1.0f };
constexpr Vector4 kEnemyShardColor = { 0.7f, 0.12f, 1.3f, 1.0f };
constexpr Vector4 kEnemyShardAccent = { 4.6f, 2.4f, 0.4f, 1.0f };
constexpr Vector3 kAfterimageSpread = { 0.35f, 0.85f, 0.35f };
constexpr float kAfterimageHeight = 0.9f;

// 破片の飛び方（m、秒）
constexpr float kShardSpeedMin = 1.6f;
constexpr float kShardSpeedMax = 6.5f;
constexpr float kShardPush = 3.2f;
constexpr float kShardGravity = 9.0f;
constexpr float kShardLifeMin = 0.35f;
constexpr float kShardLifeMax = 0.8f;
constexpr float kShardSizeMin = 0.05f;
constexpr float kShardSizeMax = 0.2f;
constexpr float kShardThickness = 0.018f;
constexpr float kShardSpin = 14.0f;
constexpr Vector3 kHiddenPosition = { 0.0f, -100.0f, 0.0f };

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

/** @brief inSec で 1 に上がり、holdSec 保って、outSec で 0 に戻る */
float Envelope(float t, float inSec, float holdSec, float outSec)
{
	if (t < inSec)
	{
		return Smooth(t / (std::max)(inSec, kMinDuration));
	}
	return 1.0f - Smooth((t - inSec - holdSec) / (std::max)(outSec, kMinDuration));
}

float Random01(unsigned int& seed)
{
	// xorshift。見た目だけに使う
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return static_cast<float>(seed & 0xFFFFu) / 65535.0f;
}

float RandomRange(unsigned int& seed, float lo, float hi)
{
	return lo + (hi - lo) * Random01(seed);
}
} // namespace

SuccessFeedbackTuning::SuccessFeedbackTuning()
{
	Register("earlyStopSec", &earlyStopSec);
	Register("justStopSec", &justStopSec);
	Register("perfectStopSec", &perfectStopSec);
	Register("counterStopSec", &counterStopSec);
	Register("chainSec", &chainSec);
	Register("chainStopScale", &chainStopScale);
	Register("cueHideSec", &cueHideSec);
	Register("duckVolume", &duckVolume);
	Register("duckSec", &duckSec);
	Register("streakSec", &streakSec);
	Register("streakSemitones", &streakSemitones);
	Register("streakCracks", &streakCracks);
	Register("justBlue", &justBlue);
	Register("justBlueInSec", &justBlueInSec);
	Register("justBlueOutSec", &justBlueOutSec);
	Register("perfectDark", &perfectDark);
	Register("perfectDarkHoldSec", &perfectDarkHoldSec);
	Register("perfectDarkOutSec", &perfectDarkOutSec);
	Register("waveSpeed", &waveSpeed);
	Register("popSec", &popSec);
	Register("edgeChroma", &edgeChroma);
	Register("edgeChromaSec", &edgeChromaSec);
	Register("crackLength", &crackLength);
	Register("crackGrowSec", &crackGrowSec);
	Register("crackFadeSec", &crackFadeSec);
	Register("crackCount", &crackCount);
	Register("crackBody", &crackBody);
	Register("earlySparkLength", &earlySparkLength);
	Register("earlySparkSec", &earlySparkSec);
	Register("slashLength", &slashLength);
	Register("slashWidth", &slashWidth);
	Register("slashSec", &slashSec);
	Register("counterShards", &counterShards);
	Register("counterRecoilScale", &counterRecoilScale);
	Register("counterShakeScale", &counterShakeScale);
	Register("afterimageSec", &afterimageSec);
	Register("afterimageShards", &afterimageShards);
	Register("cameraReturnSec", &cameraReturnSec);
	Register("perfectPush", &perfectPush);
	Register("perfectKickDegrees", &perfectKickDegrees);
	Register("perfectRollDegrees", &perfectRollDegrees);
	Register("justSide", &justSide);
	Register("justDrop", &justDrop);
	Register("justPush", &justPush);
	Register("counterFlowDegrees", &counterFlowDegrees);
	Register("counterPush", &counterPush);
	Register("deflectDegrees", &deflectDegrees);
	Register("deflectTwistDegrees", &deflectTwistDegrees);
	Register("deflectHoldSec", &deflectHoldSec);
	Register("deflectReturnSec", &deflectReturnSec);
	Register("blowDegrees", &blowDegrees);
	Register("blowTwistDegrees", &blowTwistDegrees);
	Register("blowHoldSec", &blowHoldSec);
	Register("blowReturnSec", &blowReturnSec);
	Register("blowLift", &blowLift);
	Register("whiffDegrees", &whiffDegrees);
	Register("whiffTwistDegrees", &whiffTwistDegrees);
	Register("whiffHoldSec", &whiffHoldSec);
	Register("whiffReturnSec", &whiffReturnSec);
}

// ------------------------------------------------------------
// 用意と片付け
// ------------------------------------------------------------
void SuccessFeedback::Initialize(KCE::GameObjectManager* manager, PlayerModel* model)
{
	tuning_.Load(kTuningPath);
	model_ = model;
	for (size_t i = 0; i < shards_.size(); ++i)
	{
		Shard& s = shards_[i];
		s = {};
		s.object = manager->CreateGameObject("SuccessShard_" + std::to_string(i));
		if (!s.object)
		{
			continue;
		}
		// 影は見えないのに、枚数ぶん描画の領域を使う
		if (KCE::Object3d* object3d = s.object->GetObject3d())
		{
			object3d->SetCastShadow(false);
		}
		if (KCE::IRenderable3d* renderable = s.object->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
		s.object->SetPosition(kHiddenPosition);
		s.object->SetVisible(false);
		s.object->SetUpdateEnabled(false);
	}
	Reset();
	streak_ = 0;
}

void SuccessFeedback::Finalize()
{
	Reset();
	streak_ = 0;
	// GameObject は管理元が片付ける。参照だけ捨てる
	shards_ = {};
	target_ = {};
	model_ = nullptr;
}

void SuccessFeedback::Reset()
{
	SuccessLook::GetInstance().Stop();
	SetDuck(false);
	if (model_)
	{
		model_->HideAfterimage();
	}
	for (Shard& s : shards_)
	{
		if (s.lifeMax > 0.0f && s.object)
		{
			s.object->SetVisible(false);
			s.object->SetPosition(kHiddenPosition);
		}
		s.lifeMax = 0.0f;
	}
	sinceSuccess_ = kFinished;
	counterReady_ = false;
	parryAge_ = kFinished;
	slashAge_ = kFinished;
	cracked_ = false;
	blueActive_ = false;
	blue_ = 0.0f;
	waveAge_ = -1.0f;
	afterimage_ = -1.0f;
	shot_ = Shot::None;
}

void SuccessFeedback::SetDuck(bool duck)
{
	// 必殺技も同じ口を使うので、自分が下げたときだけ戻す
	if (duck != ducked_)
	{
		ducked_ = duck;
		SoundBoard::GetInstance().SetBgmDuck(duck ? tuning_.duckVolume : 1.0f);
	}
}

// ------------------------------------------------------------
// きっかけ
// ------------------------------------------------------------
float SuccessFeedback::BeginSuccess(float stopSec)
{
	const bool chained = sinceSuccess_ < tuning_.chainSec;
	streak_ = sinceSuccess_ < tuning_.streakSec ? streak_ + 1 : 1;
	sinceSuccess_ = 0.0f;
	counterReady_ = true;
	SetDuck(true);
	return chained ? stopSec * tuning_.chainStopScale : stopSec;
}

Vector3 SuccessFeedback::GetContactPoint(const Target& target, const Vector3& direction)
{
	Vector3 contact = target.position - direction * (target.radius * kContactDepth);
	contact.y = std::clamp(target.position.y, kMinContactHeight, kMaxContactHeight);
	return contact;
}

float SuccessFeedback::GetSemitones() const
{
	return tuning_.streakSemitones * static_cast<float>(std::clamp(streak_ - 1, 0, kMaxStreakLevel));
}

EnemyMotion::Reaction SuccessFeedback::MakeBreak(Break kind, const Vector3& direction) const
{
	EnemyMotion::Reaction reaction;
	reaction.direction = direction;
	switch (kind)
	{
	case Break::Deflect:
		reaction.pose = EnemyMotion::ReactionPose::None;
		reaction.radians = tuning_.deflectDegrees * kDegToRad;
		reaction.twist = tuning_.deflectTwistDegrees * kDegToRad;
		reaction.riseSec = 0.05f;
		reaction.holdSec = tuning_.deflectHoldSec;
		reaction.returnSec = tuning_.deflectReturnSec;
		reaction.stretch = 0.12f;
		break;
	case Break::Blow:
		reaction.pose = EnemyMotion::ReactionPose::ArmsUp;
		reaction.radians = tuning_.blowDegrees * kDegToRad;
		reaction.twist = tuning_.blowTwistDegrees * kDegToRad;
		reaction.riseSec = 0.13f;
		reaction.holdSec = tuning_.blowHoldSec;
		reaction.returnSec = tuning_.blowReturnSec;
		reaction.stretch = 0.32f;
		reaction.lift = tuning_.blowLift;
		break;
	case Break::Whiff:
		reaction.pose = EnemyMotion::ReactionPose::Swung;
		reaction.radians = tuning_.whiffDegrees * kDegToRad;
		reaction.twist = tuning_.whiffTwistDegrees * kDegToRad;
		reaction.riseSec = 0.2f;
		reaction.holdSec = tuning_.whiffHoldSec;
		reaction.returnSec = tuning_.whiffReturnSec;
		reaction.stretch = 0.2f;
		break;
	}
	return reaction;
}

float SuccessFeedback::PlayParry(const Target& target, const Vector3& contact, const Vector3& direction, bool perfect)
{
	const float stop = BeginSuccess(perfect ? tuning_.perfectStopSec : tuning_.earlyStopSec);
	target_ = target;
	contact_ = contact;
	contactOffset_ = target.object ? contact - target.object->GetPosition() : Vector3{};
	parryAge_ = 0.0f;
	parryPerfect_ = perfect;
	cracked_ = perfect;
	// 青が残っていたら、金と混ざらないように引く
	blueActive_ = false;
	slashAge_ = kFinished;
	if (perfect)
	{
		StartShot(Shot::Perfect, contact, direction);
	}
	return stop;
}

void SuccessFeedback::PlayJustDodge(const Target& target, const Vector3& from, float fromYaw)
{
	const float stop = BeginSuccess(tuning_.justStopSec);
	KCE::TimeManager& time = KCE::TimeManager::GetInstance();
	time.StartHitStop(GameClockNames::kPlayer, stop);
	time.StartHitStop(GameClockNames::kEnemy, stop);
	target_ = target;
	contact_ = target.position;
	contactOffset_ = {};
	parryAge_ = kFinished;
	cracked_ = false;
	blueActive_ = true;
	waveAge_ = -1.0f;
	afterimage_ = tuning_.afterimageSec;
	afterimagePosition_ = from;
	if (model_)
	{
		model_->ShowAfterimage(from, fromYaw, kAfterimageColor);
	}
	const Vector3 toEnemy = { target.position.x - from.x, 0.0f, target.position.z - from.z };
	StartShot(Shot::Just, target.position, toEnemy);
}

float SuccessFeedback::PlayCounter(const Target& target, const Vector3& contact, const Vector3& slashDirection)
{
	counterReady_ = false;
	target_ = target;
	contact_ = contact;
	contactOffset_ = target.object ? contact - target.object->GetPosition() : Vector3{};
	slashAge_ = 0.0f;
	slashDirection_ = slashDirection;
	cracked_ = false;
	parryAge_ = kFinished;
	if (blue_ > 0.0f)
	{
		waveAge_ = 0.0f;
	}
	const Vector3 spread = { target.radius * 0.6f, target.radius * 0.7f, target.radius * 0.6f };
	SpawnShards(contact, spread, slashDirection, tuning_.counterShards, kEnemyShardColor, kEnemyShardAccent);
	StartShot(Shot::Counter, contact, slashDirection);
	return tuning_.counterStopSec;
}

// ------------------------------------------------------------
// 更新
// ------------------------------------------------------------
void SuccessFeedback::Update(float realDt, const Vector3& playerFeet, float slow01, bool counterActive)
{
	sinceSuccess_ = (std::min)(sinceSuccess_ + realDt, kFinished);
	if (sinceSuccess_ >= tuning_.duckSec)
	{
		SetDuck(false);
	}
	counterReady_ = counterReady_ && counterActive;
	if (shot_ != Shot::None)
	{
		shotAge_ += realDt;
		if (shotAge_ >= tuning_.cameraReturnSec)
		{
			shot_ = Shot::None;
		}
	}
	if (afterimage_ >= 0.0f)
	{
		afterimage_ -= realDt;
		if (afterimage_ < 0.0f)
		{
			// 敵の攻撃が、誰もいない残像を砕く
			if (model_)
			{
				model_->HideAfterimage();
			}
			Vector3 center = afterimagePosition_;
			center.y = kAfterimageHeight;
			const Vector3 away = shotDirection_ * -1.0f;
			SpawnShards(center, kAfterimageSpread, away, tuning_.afterimageShards, kAfterimageColor, kAfterimageAccent);
		}
	}
	UpdateShards(realDt);
	UpdateLook(realDt, playerFeet, slow01, counterActive);
}

void SuccessFeedback::UpdateLook(float realDt, const Vector3& playerFeet, float slow01, bool counterActive)
{
	parryAge_ = (std::min)(parryAge_ + realDt, kFinished);
	slashAge_ = (std::min)(slashAge_ + realDt, kFinished);

	SuccessLook::Look look;
	look.player = playerFeet;
	if (target_.object && !target_.object->IsVisible())
	{
		// 倒れて枠へ戻った。亀裂だけその場に残さない
		target_.object = nullptr;
		cracked_ = false;
	}
	if (target_.object)
	{
		target_.position = target_.object->GetPosition();
		contact_ = target_.position + contactOffset_;
	}
	look.contact = contact_;
	look.enemy = target_.position;
	look.enemyRadius = target_.radius;
	look.crackSeed = static_cast<float>(streak_);

	const float size = std::clamp(target_.radius / kFullSizeRadius, kMinSizeRatio, 1.0f);

	// 青: スローが効いている間だけ。反撃が当たったら、割れて戻る
	if (waveAge_ >= 0.0f)
	{
		waveAge_ += realDt;
		look.wave = tuning_.waveSpeed * waveAge_;
		// 画面の端から端まで届けば終わり
		constexpr float kWaveEnd = 2.4f;
		if (look.wave >= kWaveEnd)
		{
			waveAge_ = -1.0f;
			look.wave = -1.0f;
			blueActive_ = false;
			blue_ = 0.0f;
		}
	}
	else
	{
		blueActive_ = blueActive_ && slow01 > 0.0f;
		const float goal = blueActive_ ? tuning_.justBlue * (std::min)(slow01 * 1.6f, 1.0f) : 0.0f;
		const float sec = goal > blue_ ? tuning_.justBlueInSec : tuning_.justBlueOutSec;
		const float step = realDt / (std::max)(sec, kMinDuration);
		blue_ += std::clamp(goal - blue_, -step, step);
	}
	look.blue = blue_;

	// 金: 一瞬暗くして、亀裂が1点から走る。敵の体には反撃まで残す
	if (parryPerfect_)
	{
		look.dark = tuning_.perfectDark * Envelope(parryAge_, 0.02f, tuning_.perfectDarkHoldSec, tuning_.perfectDarkOutSec);
		look.crackLength = tuning_.crackLength * size * (0.25f + 0.75f * std::sqrt(std::clamp(parryAge_ / (std::max)(tuning_.crackGrowSec, kMinDuration), 0.0f, 1.0f)));
		look.crackFree = 1.0f - Smooth((parryAge_ - tuning_.perfectDarkHoldSec) / (std::max)(tuning_.crackFadeSec, kMinDuration));
		look.crackCount = tuning_.crackCount + tuning_.streakCracks * static_cast<float>(std::clamp(streak_ - 1, 0, kMaxStreakLevel));
		cracked_ = cracked_ && counterActive;
		look.crackBody = cracked_ ? tuning_.crackBody : 0.0f;
	}
	else
	{
		look.silver = true;
		look.crackLength = tuning_.earlySparkLength;
		look.crackFree = 1.0f - Smooth(parryAge_ / (std::max)(tuning_.earlySparkSec, kMinDuration));
		look.crackCount = kEarlySparkCount;
	}

	// 反撃の斬り。走りきってから細くなる
	const float slash = slashAge_ / (std::max)(tuning_.slashSec, kMinDuration);
	if (slash < 1.0f)
	{
		look.slashDirection = slashDirection_;
		look.slashLength = tuning_.slashLength * size * Smooth(slash / kSlashGrowRatio);
		look.slashWidth = tuning_.slashWidth * (1.0f - slash) * (1.0f - slash);
	}
	look.pop = 1.0f - Smooth(slashAge_ / (std::max)(tuning_.popSec, kMinDuration));
	if (parryPerfect_ || blueActive_)
	{
		look.edgeChroma = tuning_.edgeChroma * (1.0f - Smooth(sinceSuccess_ / (std::max)(tuning_.edgeChromaSec, kMinDuration)));
	}
	SuccessLook::GetInstance().SetLook(look);
}

// ------------------------------------------------------------
// 破片
// ------------------------------------------------------------
void SuccessFeedback::SpawnShards(const Vector3& center, const Vector3& spread, const Vector3& toward, int count, const Vector4& color, const Vector4& accent)
{
	const float length = std::sqrt(toward.x * toward.x + toward.y * toward.y + toward.z * toward.z);
	const Vector3 push = length > kMinDuration ? toward * (kShardPush / length) : Vector3{};
	const int total = (std::min)(count, static_cast<int>(kMaxShards));
	for (int i = 0; i < total; ++i)
	{
		Shard& s = shards_[nextShard_];
		nextShard_ = (nextShard_ + 1) % shards_.size();
		if (!s.object)
		{
			continue;
		}
		const Vector3 side = { RandomRange(seed_, -1.0f, 1.0f), RandomRange(seed_, -0.7f, 1.0f), RandomRange(seed_, -1.0f, 1.0f) };
		s.velocity = side * RandomRange(seed_, kShardSpeedMin, kShardSpeedMax) + push;
		s.spin = Vector3{ RandomRange(seed_, -1.0f, 1.0f), RandomRange(seed_, -1.0f, 1.0f), RandomRange(seed_, -1.0f, 1.0f) } * kShardSpin;
		s.rotation = s.spin;
		s.scale = { RandomRange(seed_, kShardSizeMin, kShardSizeMax), RandomRange(seed_, kShardSizeMin, kShardSizeMax), kShardThickness };
		s.life = 0.0f;
		s.lifeMax = RandomRange(seed_, kShardLifeMin, kShardLifeMax);
		s.object->SetPosition(center + Vector3{ side.x * spread.x, side.y * spread.y, side.z * spread.z });
		s.object->SetRotation(s.rotation);
		s.object->SetScale(s.scale);
		constexpr int kAccentEvery = 3;
		s.object->SetColor(i % kAccentEvery == 0 ? accent : color);
		s.object->SetVisible(true);
	}
}

void SuccessFeedback::UpdateShards(float realDt)
{
	for (Shard& s : shards_)
	{
		if (s.lifeMax <= 0.0f || !s.object)
		{
			continue;
		}
		s.life += realDt;
		if (s.life >= s.lifeMax)
		{
			s.lifeMax = 0.0f;
			s.object->SetVisible(false);
			s.object->SetPosition(kHiddenPosition);
			continue;
		}
		s.velocity.y -= kShardGravity * realDt;
		Vector3 position = s.object->GetPosition() + s.velocity * realDt;
		if (position.y < kShardThickness)
		{
			position.y = kShardThickness;
			s.velocity = { 0.0f, 0.0f, 0.0f };
		}
		s.rotation += s.spin * realDt;
		const float t = s.life / s.lifeMax;
		s.object->SetPosition(position);
		s.object->SetRotation(s.rotation);
		s.object->SetScale(s.scale * (1.0f - t * t));
	}
}

// ------------------------------------------------------------
// カメラ
// ------------------------------------------------------------
void SuccessFeedback::StartShot(Shot shot, const Vector3& focus, const Vector3& direction)
{
	shot_ = shot;
	shotAge_ = 0.0f;
	shotFocus_ = focus;
	shotDirection_ = direction;
}

void SuccessFeedback::ApplyCamera(KCE::Camera* camera) const
{
	if (!camera || shot_ == Shot::None)
	{
		return;
	}
	const KCE::Quaternion rotation = camera->GetRotateQuaternion();
	const Vector3 position = camera->GetTranslate();
	const Vector3 right = rotation.RotateVector({ 1.0f, 0.0f, 0.0f });
	const float total = (std::max)(tuning_.cameraReturnSec, kCameraInSec * 2.0f);
	// 向きが画面の右なら +1、左なら -1
	const float side = shotDirection_.x * right.x + shotDirection_.z * right.z >= 0.0f ? 1.0f : -1.0f;

	Vector3 next = position;
	KCE::Quaternion turned = rotation;
	switch (shot_)
	{
	case Shot::Perfect:
	{
		// 止めの間は当たった点へ寄ったまま。止めが明けたら、弾いた向きへ振れて戻る
		const float hold = (std::min)(tuning_.perfectStopSec, total - kCameraInSec);
		const float push = Envelope(shotAge_, kCameraInSec, hold - kCameraInSec, total - hold);
		const float kick = shotAge_ > hold ? std::sin(kPi * std::clamp((shotAge_ - hold) / (total - hold), 0.0f, 1.0f)) : 0.0f;
		next = position + (shotFocus_ - position) * (tuning_.perfectPush * push);
		turned = rotation * KCE::Quaternion::FromEuler({ -tuning_.perfectKickDegrees * kDegToRad * kick, side * tuning_.perfectKickDegrees * 0.5f * kDegToRad * kick,
			-side * tuning_.perfectRollDegrees * kDegToRad * push });
		break;
	}
	case Shot::Just:
	{
		// 自機の横へ低く入る。残像と、砕く敵の両方が見える高さ
		const float weight = Envelope(shotAge_, kCameraInSec, total * 0.35f, total * 0.65f - kCameraInSec);
		const Vector3 focus = { (afterimagePosition_.x + shotFocus_.x) * 0.5f, kJustLookHeight, (afterimagePosition_.z + shotFocus_.z) * 0.5f };
		const Vector3 forward = { focus.x - position.x, 0.0f, focus.z - position.z };
		Vector3 goal = position + forward * tuning_.justPush + Vector3{ right.x, 0.0f, right.z } * tuning_.justSide;
		goal.y = (std::max)(position.y - tuning_.justDrop, kMinCameraHeight);
		const Vector3 look = focus - goal;
		const float flat = std::sqrt(look.x * look.x + look.z * look.z);
		const KCE::Quaternion lookRotation = KCE::Quaternion::FromEuler({ std::atan2(-look.y, flat), std::atan2(look.x, look.z), 0.0f });
		next = position + (goal - position) * weight;
		turned = KCE::Quaternion::Slerp(rotation, lookRotation, weight);
		break;
	}
	case Shot::Counter:
	{
		// 斬る向きへ流れる
		const float flow = std::sin(kPi * std::sqrt(std::clamp(shotAge_ / total, 0.0f, 1.0f)));
		next = position + (shotFocus_ - position) * (tuning_.counterPush * flow);
		turned = rotation * KCE::Quaternion::FromEuler({ 0.0f, side * tuning_.counterFlowDegrees * kDegToRad * flow, -side * tuning_.counterFlowDegrees * 0.5f * kDegToRad * flow });
		break;
	}
	case Shot::None:
		break;
	}
	next.y = (std::max)(next.y, kMinCameraHeight);
	camera->SetTranslate(next);
	camera->SetRotateQuaternion(turned);
}
