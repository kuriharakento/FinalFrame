#include "SuccessFeedback.h"
#include "EffectLayers.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "audio/SoundBoard.h"
#include "base/Camera.h"
#include "combat/BossEncounter.h"
#include "combat/NoiseSoldier.h"
#include "combat/PlayerModel.h"
#include "combat/RushEnemy.h"
#include "combat/ShooterEnemy.h"
#include "feedback/GameClockNames.h"
#include "feedback/ParryCrystals.h"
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
// 斬りの長さは、体の半径がこの大きさ（ボス）のときの値。雑魚には縮めて出す（m と下限の割合）
constexpr float kFullSizeRadius = 1.7f;
constexpr float kMinSizeRatio = 0.55f;
// カメラが寄りきるまで（秒）と、床にめり込まない高さ（m）
constexpr float kCameraInSec = 0.07f;
constexpr float kMinCameraHeight = 0.5f;
// ジャスト回避で見る高さ（足元から。m）
constexpr float kJustLookHeight = 1.3f;
// パリィごとに種をずらす量。大きくしすぎるとシェーダーの乱数が荒れるので、回して使う
constexpr float kSeedStep = 1.37f;
constexpr float kSeedWrap = 61.0f;
// 小さいパリィでも残す、魔法陣の秒の割合
constexpr float kSmallCircleSec = 0.4f;
// 斬りが端まで走る割合
constexpr float kSlashGrowRatio = 0.22f;
// 暗転の寄りが、はじけた勢いで戻る秒
constexpr float kNightZoomOutSec = 0.12f;
// ゲートの最初の半径（m）。ここから倍々に広げると、近くも遠くも同じ勢いに見える
constexpr float kGateStartRadius = 0.4f;
// 輪が消え始める割合
constexpr float kRingFadeStart = 0.6f;
// 割れた上下が、傾いていても画面の外へ出きる距離（画面の高さが 1）
constexpr float kCutFarOpen = 0.95f;
// 遅くなっている間も、床の光はこの割合の速さで流す
constexpr float kSlowFlowRatio = 0.3f;
// 縦に近い線で割れるときは、横に広いぶん遠くまで離す
constexpr float kCutFarOpenSide = 1.6f;
constexpr float kCompanionRadius = 1.0f;
// 弱い演出を引かせる範囲（m）と秒（実時間）
constexpr float kFocusRadius = 6.0f;
// 叩きつけの土ぼこりや床の跡が消えきる頃まで覚えておく
constexpr float kParryFocusSec = 1.4f;
constexpr float kDodgeFocusSec = 1.6f;
constexpr float kCounterFocusSec = 1.6f;
// 開き始めてから光が引く速さ（開ききる秒に対する倍）
constexpr float kCutGlowOut = 1.8f;
// 斬った瞬間の寄りが戻る速さ（1秒あたり）
constexpr float kCutZoomDecay = 9.0f;

// 残像の色と、砕けた破片。敵の破片は紫に、パリィの金を混ぜる
constexpr Vector4 kAfterimageColor = { 0.12f, 1.1f, 3.6f, 1.0f };
constexpr Vector4 kAfterimageAccent = { 1.2f, 3.6f, 5.0f, 1.0f };
constexpr Vector4 kEnemyShardColor = { 0.7f, 0.12f, 1.3f, 1.0f };
constexpr Vector4 kEnemyShardAccent = { 4.6f, 2.4f, 0.4f, 1.0f };
// 世界を斬ったときの破片。金はパリィの合図なので混ぜない
constexpr Vector4 kCutShardColor = { 0.5f, 1.5f, 2.6f, 1.0f };
constexpr Vector4 kCutShardAccent = { 3.4f, 4.0f, 4.6f, 1.0f };
// お供の力で割れたときの破片。暖かい白と緑
constexpr Vector4 kLifeShardColor = { 0.35f, 1.9f, 0.5f, 1.0f };
constexpr Vector4 kLifeShardAccent = { 3.8f, 4.2f, 2.8f, 1.0f };
// 縛りの線が真横や真上に寄りすぎないように、足す傾き
constexpr Vector3 kBindCutLean = { 0.0f, -0.8f, 0.0f };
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
// カメラの目の前の破片は縮めて、画面をふさがせない（m）
constexpr float kShardNearIn = 2.5f;
constexpr float kShardNearOut = 7.0f;
// 自機の周りで破片を消す半径（m）。ここから 1m で元の大きさ
constexpr float kShardClear = 0.7f;
// 反撃の後、空けたままにしてから戻す秒
constexpr float kGuardOutSec = 1.0f;
// 暗転と全身の金の線を使う重さ（ボスが 1、ザコが 0）
constexpr float kGrandHeavy = 0.6f;
// ザコでも減らしすぎない結晶の割合と、敵の体に残す跡の濃さ
constexpr float kSmallCrystals = 0.6f;
constexpr float kSmallMark = 0.5f;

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
	Register("chainFollowSec", &chainFollowSec);
	Register("cueHideSec", &cueHideSec);
	Register("duckVolume", &duckVolume);
	Register("duckSec", &duckSec);
	Register("streakSec", &streakSec);
	Register("streakSemitones", &streakSemitones);
	Register("perfectDark", &perfectDark);
	Register("perfectDarkHoldSec", &perfectDarkHoldSec);
	Register("perfectDarkOutSec", &perfectDarkOutSec);
	Register("popSec", &popSec);
	Register("nightSec", &nightSec);
	Register("nightZoom", &nightZoom);
	Register("chainSize", &chainSize);
	Register("earlySize", &earlySize);
	Register("parrySmallScale", &parrySmallScale);
	Register("parrySmallRadius", &parrySmallRadius);
	Register("circleRadius", &circleRadius);
	Register("circleSec", &circleSec);
	Register("smallCircleReach", &smallCircleReach);
	Register("crystals", &crystals);
	Register("outlineSec", &outlineSec);
	Register("bodyMark", &bodyMark);
	Register("edgeChroma", &edgeChroma);
	Register("edgeChromaSec", &edgeChromaSec);
	Register("chainWorldScale", &chainWorldScale);
	Register("gateSec", &gateSec);
	Register("gateReach", &gateReach);
	Register("gateRingSec", &gateRingSec);
	Register("gateRingRadius", &gateRingRadius);
	Register("gateRingHeight", &gateRingHeight);
	Register("gateRingGlow", &gateRingGlow);
	Register("cyberStrength", &cyberStrength);
	Register("cyberOutSec", &cyberOutSec);
	Register("cyberQuitSec", &cyberQuitSec);
	Register("cyberHushSec", &cyberHushSec);
	Register("cyberGridCell", &cyberGridCell);
	Register("cyberGridGlow", &cyberGridGlow);
	Register("cyberOutline", &cyberOutline);
	Register("cyberVignette", &cyberVignette);
	Register("cyberZoom", &cyberZoom);
	Register("cutSweepSec", &cutSweepSec);
	Register("cutLeadSec", &cutLeadSec);
	Register("cutHoldSec", &cutHoldSec);
	Register("cutOpenSec", &cutOpenSec);
	Register("cutFlash", &cutFlash);
	Register("cutFlashSec", &cutFlashSec);
	Register("cutZoom", &cutZoom);
	Register("cutReveal", &cutReveal);
	Register("cutGap", &cutGap);
	Register("cutSlide", &cutSlide);
	Register("cutTiltDegrees", &cutTiltDegrees);
	Register("cutTurnDegrees", &cutTurnDegrees);
	Register("cutGlow", &cutGlow);
	Register("bindCutScale", &bindCutScale);
	Register("bindCutStopSec", &bindCutStopSec);
	Register("bindCutShards", &bindCutShards);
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
	Register("launchMeters", &launchMeters);
	Register("launchAirSec", &launchAirSec);
	Register("launchHeight", &launchHeight);
	Register("launchFlips", &launchFlips);
	Register("launchDownSec", &launchDownSec);
	Register("whiffDegrees", &whiffDegrees);
	Register("whiffTwistDegrees", &whiffTwistDegrees);
	Register("whiffHoldSec", &whiffHoldSec);
	Register("whiffReturnSec", &whiffReturnSec);
	Register("cutBlowDegrees", &cutBlowDegrees);
	Register("cutBlowTwistDegrees", &cutBlowTwistDegrees);
	Register("cutBlowHoldSec", &cutBlowHoldSec);
	Register("cutBlowReturnSec", &cutBlowReturnSec);
	Register("cutBlowLift", &cutBlowLift);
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
	ParryCrystals::GetInstance().Stop();
	crystalsPending_ = false;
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
	marked_ = false;
	cyberActive_ = false;
	quit_ = false;
	cutHit_ = false;
	cyber_ = 0.0f;
	gateAge_ = kFinished;
	cutAge_ = -1.0f;
	bodyCount_ = 0;
	hasCompanion_ = false;
	afterimage_ = -1.0f;
	shot_ = Shot::None;
	guard_ = 0.0f;
	EffectLayers::GetInstance().SetClear({}, 0.0f);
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
	chained_ = sinceSuccess_ < tuning_.chainSec;
	streak_ = sinceSuccess_ < tuning_.streakSec ? streak_ + 1 : 1;
	sinceSuccess_ = 0.0f;
	counterReady_ = true;
	SetDuck(true);
	return chained_ ? stopSec * tuning_.chainStopScale : stopSec;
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
	case Break::Launch:
		// 宙で1回転して、背中から落ちて滑る
		reaction.pose = EnemyMotion::ReactionPose::ArmsUp;
		reaction.radians = tuning_.blowDegrees * kDegToRad;
		reaction.riseSec = 0.1f;
		reaction.holdSec = tuning_.launchAirSec + tuning_.launchDownSec;
		reaction.returnSec = tuning_.blowReturnSec;
		reaction.stretch = 0.3f;
		reaction.launchMeters = tuning_.launchMeters;
		reaction.airSec = tuning_.launchAirSec;
		reaction.airHeight = tuning_.launchHeight;
		reaction.flips = tuning_.launchFlips;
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
	case Break::Cut:
		// 止めの間に崩れきって、割れたすき間から大きくのけぞった姿が見える
		reaction.pose = EnemyMotion::ReactionPose::ArmsUp;
		reaction.radians = tuning_.cutBlowDegrees * kDegToRad;
		reaction.twist = tuning_.cutBlowTwistDegrees * kDegToRad;
		reaction.riseSec = 0.12f;
		reaction.holdSec = tuning_.cutBlowHoldSec;
		reaction.returnSec = tuning_.cutBlowReturnSec;
		reaction.stretch = 0.35f;
		reaction.lift = tuning_.cutBlowLift;
		break;
	}
	return reaction;
}

float SuccessFeedback::PlayParry(const Target& target, const Vector3& contact, const Vector3& direction, bool perfect, const Vector3& playerFeet, bool finale)
{
	const float shortStop = BeginSuccess(perfect ? tuning_.perfectStopSec : tuning_.earlyStopSec);
	// 最後の1発は、続けて弾いた後でも全部見せる
	const float stop = !perfect ? shortStop : tuning_.perfectStopSec * (finale ? 1.0f : tuning_.chainStopScale);
	parryFinale_ = finale;
	burst_ = contact;
	// 小さくて軽い相手ほど、弾いた光も小さくする。ボスの大きさならそのまま
	const float heavy = std::clamp((target.radius - tuning_.parrySmallRadius) / (std::max)(kFullSizeRadius - tuning_.parrySmallRadius, kMinDuration), 0.0f, 1.0f);
	parryScale_ = tuning_.parrySmallScale + (1.0f - tuning_.parrySmallScale) * heavy;
	parryGrand_ = heavy >= kGrandHeavy;
	EffectLayers::GetInstance().Hold(playerFeet, kFocusRadius, EffectLayers::Tier::Success, kParryFocusSec);
	parryFeet_ = playerFeet;
	parrySeed_ = std::fmod(parrySeed_ + kSeedStep, kSeedWrap);
	crystalsPending_ = true;
	target_ = target;
	contact_ = contact;
	contactOffset_ = target.object ? contact - target.object->GetPosition() : Vector3{};
	parryAge_ = 0.0f;
	parryPerfect_ = perfect;
	marked_ = perfect;
	// サイバー空間が残っていたら、金と混ざらないように引く
	cyberActive_ = false;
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
	parryPerfect_ = false;
	marked_ = false;
	cyberActive_ = true;
	quit_ = false;
	cyberBefore_ = cutAge_ < 0.0f ? cyber_ : 0.0f;
	cyber_ = tuning_.cyberStrength;
	cyberTime_ = 0.0f;
	gateAge_ = 0.0f;
	gateScale_ = chained_ ? tuning_.chainWorldScale : 1.0f;
	cutAge_ = -1.0f;
	afterimage_ = tuning_.afterimageSec;
	afterimagePosition_ = from;
	if (model_)
	{
		model_->ShowAfterimage(from, fromYaw, kAfterimageColor);
	}
	const Vector3 toEnemy = { target.position.x - from.x, 0.0f, target.position.z - from.z };
	EffectLayers::GetInstance().Hold(from, kFocusRadius, EffectLayers::Tier::Success, kDodgeFocusSec);
	EffectLayers::GetInstance().PlayDodge(from, toEnemy);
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
	marked_ = false;
	parryAge_ = kFinished;
	// サイバー空間にいるときだけ、世界ごと斬る
	const bool cutsWorld = cyberActive_ && cyber_ > 0.0f;
	cutHit_ = cutsWorld;
	if (cutsWorld)
	{
		cyberActive_ = false;
		gateAge_ = kFinished;
		cutAge_ = 0.0f;
		cutScale_ = chained_ ? tuning_.chainWorldScale : 1.0f;
	}
	cutLife_ = cutLife_ && !cutsWorld;
	EffectLayers::GetInstance().Hold(contact, kFocusRadius, EffectLayers::Tier::Counter, kCounterFocusSec);
	const Vector3 spread = { target.radius * 0.6f, target.radius * 0.7f, target.radius * 0.6f };
	SpawnShards(contact, spread, slashDirection, tuning_.counterShards, cutsWorld ? kCutShardColor : kEnemyShardColor, cutsWorld ? kCutShardAccent : kEnemyShardAccent);
	StartShot(Shot::Counter, contact, slashDirection);
	return tuning_.counterStopSec;
}

void SuccessFeedback::PlayBindCut(const Vector3& core, const Vector3& axis)
{
	// 反撃が先に斬っていたら cyberActive_ はもう下りている。二重には割らない
	if (!cyberActive_ || cyber_ <= 0.0f)
	{
		return;
	}
	cyberActive_ = false;
	gateAge_ = kFinished;
	cutAge_ = 0.0f;
	cutScale_ = tuning_.bindCutScale;
	cutLife_ = true;
	cutOrigin_ = core;
	EffectLayers::GetInstance().Hold(core, kFocusRadius, EffectLayers::Tier::Counter, kCounterFocusSec);
	const float length = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
	cutAxis_ = (length > kMinDuration ? axis / length : Vector3{ 1.0f, 0.0f, 0.0f }) + kBindCutLean;
	KCE::TimeManager& time = KCE::TimeManager::GetInstance();
	time.StartHitStop(GameClockNames::kPlayer, tuning_.bindCutStopSec);
	time.StartHitStop(GameClockNames::kEnemy, tuning_.bindCutStopSec);
	SpawnShards(core, { 1.0f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f }, tuning_.bindCutShards, kLifeShardColor, kLifeShardAccent);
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
	UpdateLook(realDt, playerFeet, slow01, counterActive);
	UpdateShards(realDt);
}

void SuccessFeedback::MarkBody(const KCE::GameObject* object, const Vector3& position, float radius)
{
	if (object && bodyCount_ < bodies_.size())
	{
		bodies_[bodyCount_++] = { position.x, position.y, position.z, radius };
	}
}

void SuccessFeedback::MarkEnemies(const NoiseSoldierField& soldiers, const RushEnemyField& rushers, const ShooterEnemyField* shooters, const BossEncounter* boss)
{
	bodyCount_ = 0;
	if (boss && boss->GetBoss().GetGameObject())
	{
		// 縛りの核と輪、ボスの見せ場は元の色で見せる。割れている途中なら、割れきるのを待つ
		const Boss::State state = boss->GetBoss().GetState();
		if (state == Boss::State::Bound || state == Boss::State::PhaseShift || state == Boss::State::Defeated)
		{
			QuitCyber();
		}
	}
	// 16体を超えても、ボスだけは必ず縁取る
	if (boss && boss->GetBoss().IsAlive())
	{
		MarkBody(boss->GetBoss().GetGameObject(), boss->GetBoss().GetPosition(), boss->GetBoss().GetBodyRadius());
	}
	for (size_t i = 0; i < soldiers.GetSoldierCount(); ++i)
	{
		const NoiseSoldier& soldier = soldiers.GetSoldier(i);
		if (soldier.IsAlive())
		{
			MarkBody(soldier.GetGameObject(), soldier.GetPosition(), soldiers.GetTuning().bodyRadius);
		}
	}
	for (size_t i = 0; i < rushers.GetRusherCount(); ++i)
	{
		const RushEnemy& rusher = rushers.GetRusher(i);
		if (rusher.IsAlive())
		{
			MarkBody(rusher.GetGameObject(), rusher.GetPosition(), rushers.GetTuning().bodyRadius);
		}
	}
	for (size_t i = 0; shooters && i < shooters->GetShooterCount(); ++i)
	{
		const ShooterEnemy& shooter = shooters->GetShooter(i);
		if (shooter.IsAlive())
		{
			MarkBody(shooter.GetGameObject(), shooter.GetPosition(), shooters->GetTuning().bodyRadius);
		}
	}
}

void SuccessFeedback::MarkCompanion(const Vector3& position)
{
	companion_ = position;
	hasCompanion_ = true;
}

void SuccessFeedback::UpdateWorld(float realDt, float slow01, SuccessLook::Look& look)
{
	cyberTime_ += realDt * (1.0f - (1.0f - kSlowFlowRatio) * slow01);
	gateAge_ = (std::min)(gateAge_ + realDt, kFinished);

	// 反撃の窓が閉じたら、割らずに静かに戻る
	cyberActive_ = cyberActive_ && counterReady_;
	const float gate = gateAge_ / (std::max)(tuning_.gateSec * gateScale_, kMinDuration);
	float zoomLeft = 1.0f;
	cutGuard_ = 1.0f;
	if (cutAge_ >= 0.0f)
	{
		cutAge_ += realDt;
		const float sweepSec = (std::max)(tuning_.cutSweepSec * cutScale_, kMinDuration);
		const float leadSec = tuning_.cutLeadSec * cutScale_;
		const float holdSec = (std::max)(tuning_.cutHoldSec * cutScale_, kMinDuration);
		const float openSec = (std::max)(tuning_.cutOpenSec * cutScale_, kMinDuration);
		const float open = (cutAge_ - leadSec - holdSec) / openSec;
		if (open >= 1.0f)
		{
			cutAge_ = -1.0f;
			cyber_ = 0.0f;
		}
		else
		{
			// 線だけが走る → 遅れて割れて止まる → 一気に開いて画面の外へ
			const float crack = 1.0f - std::pow(1.0f - std::clamp((cutAge_ - leadSec) / holdSec, 0.0f, 1.0f), 3.0f);
			const float away = (std::max)(open, 0.0f) * (std::max)(open, 0.0f);
			const float tilt = tuning_.cutTiltDegrees * kDegToRad;
			look.cutDirection = { std::cos(tilt), -std::sin(tilt) };
			look.cutLife = cutLife_;
			look.cutOrigin = cutOrigin_;
			look.cutAxis = cutAxis_;
			look.cutSweep = (std::min)(cutAge_ / sweepSec, 1.0f);
			look.cutOpen = tuning_.cutGap * crack + (cutLife_ ? kCutFarOpenSide : kCutFarOpen) * away;
			look.cutSlide = tuning_.cutSlide * (crack + 2.0f * away);
			look.cutTurn = tuning_.cutTurnDegrees * kDegToRad * away;
			// 開き始めたら光はすぐ引く。帯のまま画面を横切らない
			look.cutGlow = tuning_.cutGlow * (1.0f - 0.85f * Smooth(open * kCutGlowOut));
			look.cutFlash = tuning_.cutFlash * (1.0f - Smooth(cutAge_ / (std::max)(tuning_.cutFlashSec * cutScale_, kMinDuration) * 2.0f - 1.0f));
			look.cutReveal = tuning_.cutReveal * (1.0f - Smooth(open));
			cutGuard_ = 1.0f - Smooth(open);
			look.zoom = tuning_.cutZoom * std::exp(-cutAge_ * kCutZoomDecay);
			zoomLeft = 1.0f - Smooth(open);
		}
	}
	else if (!cyberActive_)
	{
		cyber_ = (std::max)(cyber_ - realDt * tuning_.cyberStrength / (std::max)(quit_ ? tuning_.cyberQuitSec : tuning_.cyberOutSec, kMinDuration), 0.0f);
	}
	look.cyber = cyber_;
	look.cyberOutside = cyber_;
	look.time = cyberTime_;
	look.gridCell = tuning_.cyberGridCell;
	look.gridGlow = tuning_.cyberGridGlow;
	look.outline = tuning_.cyberOutline;
	look.vignette = tuning_.cyberVignette;
	look.zoom += tuning_.cyberZoom * cyber_ * zoomLeft * (std::max)(Smooth(gate), cyberBefore_);
	look.bodies = bodies_;
	look.bodyCount = bodyCount_;
	look.companion = companion_;
	look.companionRadius = hasCompanion_ ? kCompanionRadius : 0.0f;

	if (gate < 1.0f)
	{
		look.gateRadius = kGateStartRadius * std::pow((std::max)(tuning_.gateReach / kGateStartRadius, 1.0f), gate);
		look.cyberOutside = (std::min)(cyberBefore_, cyber_);
	}
	const float ring = gateAge_ / (std::max)(tuning_.gateRingSec * gateScale_, kMinDuration);
	if (ring < 1.0f)
	{
		look.ringHeight = tuning_.gateRingHeight * ring;
		look.ringRadius = tuning_.gateRingRadius;
		look.ringGlow = tuning_.gateRingGlow * (1.0f - Smooth((ring - kRingFadeStart) / (1.0f - kRingFadeStart)));
	}
}

void SuccessFeedback::UpdateParry(bool counterActive, SuccessLook::Look& look)
{
	const bool full = parryPerfect_ && parryFinale_;
	// 世界を落とすのは大きい相手だけ。ザコは当たった所の光と魔法陣で見せる
	const bool grand = full && parryGrand_;
	const float night = grand ? tuning_.nightSec : 0.0f;
	// 途中と早めは元から小さいので、相手で縮める分は半分にする
	const float size = full ? parryScale_ : (parryPerfect_ ? tuning_.chainSize : tuning_.earlySize) * (0.5f + 0.5f * parryScale_);
	marked_ = marked_ && counterActive;
	if (grand)
	{
		look.dark = tuning_.perfectDark * Envelope(parryAge_, 0.02f, tuning_.perfectDarkHoldSec, tuning_.perfectDarkOutSec);
	}
	const float age = parryAge_ - night;
	if (!marked_ && age >= (std::max)(tuning_.circleSec, tuning_.outlineSec))
	{
		return;
	}
	if (crystalsPending_ && age >= 0.0f)
	{
		crystalsPending_ = false;
		// 小さいパリィは、数も減らす
		ParryCrystals::GetInstance().Play(burst_, size, static_cast<int>(static_cast<float>(tuning_.crystals) * (parryGrand_ ? size : (std::max)(size, kSmallCrystals * parryPerfect_))));
		if (parryPerfect_)
		{
			EffectLayers::GetInstance().PlayParry(burst_, parryFeet_, size);
		}
	}
	SuccessLook::Parry& parry = look.parry;
	parry.active = true;
	parry.early = !parryPerfect_;
	parry.age = age;
	parry.lead = night;
	parry.size = size;
	// ザコの床の魔法陣は、自機の足元に収める。画面いっぱいはボス相手だけ
	parry.reach = parryGrand_ ? tuning_.circleRadius * size : tuning_.smallCircleReach;
	parry.sec = tuning_.circleSec * (kSmallCircleSec + (1.0f - kSmallCircleSec) * size);
	parry.seed = parrySeed_;
	parry.outline = parryPerfect_ && parryGrand_ ? 1.0f - Smooth(age / (std::max)(tuning_.outlineSec * size, kMinDuration)) : 0.0f;
	parry.body = marked_ ? tuning_.bodyMark * (parryGrand_ ? 1.0f : kSmallMark) : 0.0f;
	parry.burst = burst_;
	parry.feet = parryFeet_;
	if (grand)
	{
		// 暗転の間に寄っていき、はじけた勢いで戻る
		parry.zoom = tuning_.nightZoom * (age < 0.0f ? 0.8f + 0.2f * parryAge_ / (std::max)(night, kMinDuration) : 1.0f - Smooth(age / kNightZoomOutSec));
	}
}

void SuccessFeedback::UpdateLook(float realDt, const Vector3& playerFeet, float slow01, bool counterActive)
{
	parryAge_ = (std::min)(parryAge_ + realDt, kFinished);
	slashAge_ = (std::min)(slashAge_ + realDt, kFinished);

	SuccessLook::Look look;
	look.player = playerFeet;
	if (target_.object && !target_.object->IsVisible())
	{
		// 倒れて枠へ戻った。跡だけその場に残さない
		target_.object = nullptr;
		marked_ = false;
	}
	if (target_.object)
	{
		target_.position = target_.object->GetPosition();
		contact_ = target_.position + contactOffset_;
	}
	look.contact = contact_;
	look.enemy = target_.position;
	look.enemyRadius = target_.radius;

	const float size = std::clamp(target_.radius / kFullSizeRadius, kMinSizeRatio, 1.0f);

	UpdateWorld(realDt, slow01, look);

	UpdateParry(counterActive, look);

	// 反撃の斬り。走りきってから細くなる
	const float slash = slashAge_ / (std::max)(tuning_.slashSec, kMinDuration);
	if (slash < 1.0f)
	{
		look.slashDirection = slashDirection_;
		look.slashLength = tuning_.slashLength * size * Smooth(slash / kSlashGrowRatio);
		look.slashWidth = tuning_.slashWidth * (1.0f - slash) * (1.0f - slash);
	}
	look.pop = 1.0f - Smooth(slashAge_ / (std::max)(tuning_.popSec, kMinDuration));
	if (parryPerfect_ || cyberActive_)
	{
		look.edgeChroma = tuning_.edgeChroma * (1.0f - Smooth(sinceSuccess_ / (std::max)(tuning_.edgeChromaSec, kMinDuration)));
	}
	ParryCrystals::GetInstance().Update(realDt, playerFeet, target_.position, target_.object ? target_.radius : 0.0f);
	// 回避してから反撃が終わるまでは、自機の周りを空ける。世界が戻った後も、敵の攻撃の名残が消えるまで引き延ばす
	const float wanted = cutAge_ >= 0.0f ? 1.0f : std::clamp(cyber_, 0.0f, 1.0f);
	guard_ = (std::max)(wanted, guard_ - realDt / kGuardOutSec);
	guardFeet_ = playerFeet;
	EffectLayers::GetInstance().SetClear(playerFeet, guard_);
	// 体の色と縁は、世界が戻るのと一緒に普段へ。破片を引く時間（guard_）とは別
	look.guard = cutAge_ >= 0.0f ? cutGuard_ : std::clamp(cyber_, 0.0f, 1.0f);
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
		const float nearness = Smooth(((position - eye_).Length() - kShardNearIn) / (kShardNearOut - kShardNearIn));
		const float aside = std::sqrt((position.x - guardFeet_.x) * (position.x - guardFeet_.x) + (position.z - guardFeet_.z) * (position.z - guardFeet_.z));
		const float room = 1.0f - guard_ * (1.0f - Smooth(aside - kShardClear));
		s.object->SetScale(s.scale * ((1.0f - t * t) * nearness * room));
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
	if (!camera)
	{
		return;
	}
	eye_ = camera->GetTranslate();
	if (shot_ == Shot::None)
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
	eye_ = next;
	camera->SetTranslate(next);
	camera->SetRotateQuaternion(turned);
}
