#include "RushEnemy.h"
#include "combat/EnemyMotion.h"
#include "EnemyModel.h"
#include "ui/LoadPump.h"

#include <algorithm>
#include <cmath>

#include "CombatDebugDraw.h"
#include "feedback/AttackCue.h"
#include "feedback/EffectLayers.h"
#include "feedback/GameClockNames.h"
#include "feedback/HitFeedbackPlayer.h"
#include "MeleePacer.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/component/action/common/StatusComponent.h"
#include "gameobject/manager/GameObjectManager.h"
#include "manager/graphics/LineManager.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 調整値の置き場（application/Resources からの相対）
constexpr char kTuningPath[] = "json/arena/rush_enemy.json";

// 突進型（仮のキューブ）。scale は半分の大きさ。足元が y=0 になるように置く
// 消滅の線の大きさ
constexpr float kDeathBurstSize = 1.8f;
constexpr Vector3 kRusherScale = { 0.7f, 0.8f, 0.7f };
constexpr float kRusherHeight = kRusherScale.y;
// 基本色（ノイズ兵の紫と区別できる深い赤）、予兆の色、突進中の色、隙の色。HDR で光らせる
constexpr Vector4 kBaseColor = { 1.1f, 0.24f, 0.62f, 1.0f };
constexpr Vector4 kRushColor = { 4.0f, 3.5f, 2.0f, 1.0f };
// 隙は「叩ける」合図に、冷たい青に光らせる
constexpr Vector4 kRecoverColor = { 0.3f, 1.0f, 2.5f, 1.0f };
// 予兆で体が横へ広がる量（縮む分の逆）
constexpr float kTelegraphWiden = 0.25f;
// 突進中の体の伸び縮み（前後に伸びて、横は細くなる）
constexpr Vector3 kRushScaleRatio = { 0.7f, 0.7f, 2.0f };
// ノックバックの減り方（1フレームあたりの残り率）
constexpr float kAirResistance = 0.92f;
// プレイヤーの体の半径（m）。突進の球との重なりに使う
constexpr float kPlayerBodyRadius = 0.5f;
// 向きの長さがほぼ 0 とみなす値
constexpr float kDirectionEpsilon = 0.001f;
// 0 割りを避ける秒の下限
constexpr float kMinDuration = 1e-4f;
// 出したばかりの位置の余白（アリーナの端から。m）
constexpr float kSpawnMargin = 1.0f;
// 突進の判定の線の色
constexpr Vector4 kRushHitboxColor = { 2.0f, 1.8f, 0.4f, 1.0f };

} // namespace

// ------------------------------------------------------------
// RushEnemyTuning
// ------------------------------------------------------------
RushEnemyTuning::RushEnemyTuning()
{
	Register("maxHp", &maxHp);
	Register("guardDamageScale", &guardDamageScale);
	Register("brokenSec", &brokenSec);
	Register("brokenDamageScale", &brokenDamageScale);
	Register("moveSpeed", &moveSpeed);
	Register("detectRange", &detectRange);
	Register("telegraphRange", &telegraphRange);
	Register("telegraphSec", &telegraphSec);
	Register("telegraphLockSec", &telegraphLockSec);
	Register("telegraphShrink", &telegraphShrink);
	Register("rushSpeed", &rushSpeed);
	Register("rushDistance", &rushDistance);
	Register("rushHitRadius", &rushHitRadius);
	Register("waitStrafeSpeed", &waitStrafeSpeed);
	Register("recoverySec", &recoverySec);
	Register("damage", &damage);
	Register("parryable", &parryable);
	Register("hitProfile", &hitProfile);
	Register("hitIntensity", &hitIntensity);
	Register("hitStunSec", &hitStunSec);
	Register("deathDelaySec", &deathDelaySec);
	Register("bodyRadius", &bodyRadius);
	Register("recoilDegrees", &recoil.degrees);
	Register("recoilSquash", &recoil.squash);
	Register("recoilSec", &recoil.sec);
	Register("recoilGuardedRatio", &recoil.guardedRatio);
}

// ------------------------------------------------------------
// RushEnemy
// ------------------------------------------------------------
Vector4 RushEnemy::GetBaseColor()
{
	return kBaseColor;
}

void RushEnemy::Create(KCE::GameObjectManager* manager, size_t index)
{
	object_ = manager->CreateGameObject("RushEnemy_" + std::to_string(index));
	LoadPump::Tick();
	if (!object_)
	{
		return;
	}
	object_->SetClock(GameClockNames::kEnemy);
	ApplyEnemyModel(*object_, "rush_enemy");
	object_->SetScale(kRusherScale);
	object_->SetColor(kBaseColor);
	physics_ = object_->AddComponent<KCE::GameObjectComponent::PhysicsComponent>();
	if (physics_)
	{
		physics_->SetUseGravity(false);
		physics_->SetExternalAirResistance(kAirResistance);
	}
	status_ = object_->AddComponent<KCE::GameObjectComponent::StatusComponent>();

	// 空き枠は隠して、更新も止める
	object_->SetVisible(false);
	object_->SetUpdateEnabled(false);
	state_ = State::Inactive;
}

void RushEnemy::Spawn(const RushEnemyTuning& tuning, const Vector3& position)
{
	if (!object_)
	{
		return;
	}
	recoil_.Reset();
	object_->SetPosition({ position.x, kRusherHeight, position.z });
	object_->SetRotation({ 0.0f, 0.0f, 0.0f });
	object_->SetScale(kRusherScale);
	object_->SetColor(kBaseColor);
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
	if (status_)
	{
		status_->SetMaxHp(tuning.maxHp);
		status_->SetHp(tuning.maxHp);
		status_->SetAlive(true);
		status_->SetInvincibleTimer(0.0f);
	}
	facing_ = { 0.0f, 0.0f, 1.0f };
	attackHitChecked_ = false;
	attackNegated_ = false;
	pendingPlayerHit_ = false;
	pendingVanish_ = false;
	parryRecoverSec_ = 0.0f;
	flinchSec_ = 0.0f;
	brokenTimer_ = 0.0f;
	brokenHoldSec_ = tuning.brokenSec;
	object_->SetVisible(true);
	object_->SetUpdateEnabled(true);
	state_ = State::Idle;
	timer_ = 0.0f;
}

void RushEnemy::Despawn(HitFeedbackPlayer& feedback)
{
	if (!object_)
	{
		return;
	}
	// 隠す前にフラッシュを止める（保持ポインタを残さない）
	feedback.CancelTarget(object_);
	object_->SetVisible(false);
	object_->SetUpdateEnabled(false);
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
	pendingPlayerHit_ = false;
	pendingVanish_ = false;
	state_ = State::Inactive;
}

void RushEnemy::GiveRoom(const Vector3& center, float radius, float step)
{
	if (!object_ || !IsAlive())
	{
		return;
	}
	// 突っ込む色のまま止まると白く光って自機を隠す
	if (state_ == State::Rush)
	{
		object_->SetColor(kBaseColor);
	}
	Vector3 position = object_->GetPosition();
	const Vector3 away = { position.x - center.x, 0.0f, position.z - center.z };
	const float distance = std::sqrt(away.x * away.x + away.z * away.z);
	if (distance >= radius || distance <= 0.001f)
	{
		return;
	}
	const float move = (std::min)(step, radius - distance) / distance;
	position.x += away.x * move;
	position.z += away.z * move;
	object_->SetPosition(position);
}

Vector3 RushEnemy::GetPosition() const
{
	return object_ ? object_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
}

int RushEnemy::GetHp() const
{
	return status_ ? status_->GetHp() : 0;
}

void RushEnemy::FaceToward(const Vector3& direction)
{
	facing_ = direction;
	object_->SetRotation({ 0.0f, std::atan2(direction.x, direction.z), 0.0f });
}

void RushEnemy::EnterState(State next)
{
	state_ = next;
	timer_ = 0.0f;
	switch (next)
	{
	case State::Telegraph:
		attackHitChecked_ = false;
		attackNegated_ = false;
		break;
	case State::Rush:
		rushStart_ = object_->GetPosition();
		object_->SetColor(kRushColor);
		object_->SetScale({ kRusherScale.x * kRushScaleRatio.x, kRusherScale.y * kRushScaleRatio.y, kRusherScale.z * kRushScaleRatio.z });
		break;
	case State::Recover:
		// 隙。見た目を戻して、冷たい色にする
		object_->SetColor(kRecoverColor);
		object_->SetScale(kRusherScale);
		break;
	default:
		object_->SetColor(kBaseColor);
		object_->SetScale(kRusherScale);
		break;
	}
}

RushEnemy::HitResult RushEnemy::TakeHit(const RushEnemyTuning& tuning, int damage)
{
	(void)tuning;
	if (!IsAlive() || !status_)
	{
		return HitResult::Ignored;
	}
	if (!status_->ApplyDamage(damage))
	{
		return HitResult::Ignored;
	}
	if (status_->GetHp() <= 0)
	{
		EnterState(State::Dead);
		EffectLayers::GetInstance().PlayGather(object_->GetPosition(), { kBaseColor.x, kBaseColor.y, kBaseColor.z });
		if (physics_)
		{
			physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		}
		return HitResult::Killed;
	}
	// 突進中と隙は怯まない（隙が長くなる／突進が止まるのを避ける）。それ以外はのけぞって追跡へ戻る
	if (state_ == State::Idle || state_ == State::Chase || state_ == State::Hit)
	{
		EnterState(State::Hit);
		if (physics_)
		{
			physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		}
	}
	return HitResult::Hurt;
}

float RushEnemy::GetTelegraphProgress(const RushEnemyTuning& tuning) const
{
	if (state_ != State::Telegraph)
	{
		return 0.0f;
	}
	return std::clamp(timer_ / (std::max)(tuning.telegraphSec, kMinDuration), 0.0f, 1.0f);
}

bool RushEnemy::GetThreat(const RushEnemyTuning& tuning, float& outTimeToActive, Vector3& outA, Vector3& outB, float& outRadius) const
{
	if (!object_ || attackNegated_)
	{
		return false;
	}
	const Vector3 pos = object_->GetPosition();
	if (state_ == State::Telegraph)
	{
		outTimeToActive = tuning.telegraphSec - timer_;
		outA = { pos.x, 0.0f, pos.z };
		outB = { pos.x + facing_.x * tuning.rushDistance, 0.0f, pos.z + facing_.z * tuning.rushDistance };
	}
	else if (state_ == State::Rush)
	{
		outTimeToActive = -timer_;
		outA = { pos.x, 0.0f, pos.z };
		outB = { rushStart_.x + facing_.x * tuning.rushDistance, 0.0f, rushStart_.z + facing_.z * tuning.rushDistance };
	}
	else
	{
		return false;
	}
	outRadius = tuning.rushHitRadius;
	return true;
}

void RushEnemy::NegateCurrentAttack()
{
	attackNegated_ = true;
	attackHitChecked_ = true;
	pendingPlayerHit_ = false;
}

int RushEnemy::ScaleSlashDamage(const RushEnemyTuning& tuning, int damage) const
{
	const float scale = IsBroken() ? tuning.brokenDamageScale : IsGuarding() ? tuning.guardDamageScale : 1.0f;
	return (std::max)(static_cast<int>(std::lround(static_cast<float>(damage) * scale)), 1);
}

void RushEnemy::Flinch(float sec)
{
	// 突進中と崩れている間はそのまま
	if (!object_ || IsBroken() || (state_ != State::Idle && state_ != State::Chase && state_ != State::Telegraph))
	{
		return;
	}
	NegateCurrentAttack();
	const Vector3 pos = object_->GetPosition();
	object_->SetPosition({ pos.x, kRusherHeight, pos.z });
	EnterState(State::Hit);
	flinchSec_ = sec;
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void RushEnemy::ApplyParryBreak(float recoverSec)
{
	// 予兆か突進の最中だけ崩れる（それ以外は崩す攻撃が無い）
	if (!object_ || (state_ != State::Telegraph && state_ != State::Rush))
	{
		return;
	}
	NegateCurrentAttack();
	// 予兆で縮めた高さを戻してから隙へ入る
	const Vector3 pos = object_->GetPosition();
	object_->SetPosition({ pos.x, kRusherHeight, pos.z });
	EnterState(State::Recover);
	parryRecoverSec_ = (std::max)(recoverSec, 0.0f);
	brokenTimer_ = brokenHoldSec_;
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void RushEnemy::Update(const RushEnemyTuning& tuning, const Vector3& playerPosition, float arenaLimit)
{
	UpdateState(tuning, playerPosition, arenaLimit);
	ApplyMotion(tuning);
}

void RushEnemy::ApplyMotion(const RushEnemyTuning& tuning)
{
	if (state_ == State::Inactive || !object_)
	{
		return;
	}
	motionClock_ += object_->GetDeltaTime();
	EnemyMotion::Kind kind = EnemyMotion::Kind::Idle;
	float progress = 0.0f;
	switch (state_)
	{
	case State::Chase:
		kind = EnemyMotion::Kind::Walk;
		break;
	case State::Telegraph:
		kind = EnemyMotion::Kind::Crouch;
		progress = std::clamp(timer_ / (std::max)(tuning.telegraphSec, kMinDuration), 0.0f, 1.0f);
		break;
	case State::Rush:
		kind = EnemyMotion::Kind::Rush;
		break;
	case State::Recover:
		kind = EnemyMotion::Kind::Stagger;
		progress = std::clamp(timer_ / (std::max)(parryRecoverSec_ > 0.0f ? parryRecoverSec_ : tuning.recoverySec, kMinDuration), 0.0f, 1.0f);
		break;
	case State::Hit:
		kind = EnemyMotion::Kind::Stunned;
		break;
	case State::Dead:
		kind = EnemyMotion::Kind::Death;
		progress = std::clamp(timer_ / (std::max)(EffectLayers::GetInstance().GetDeathSec(tuning.deathDelaySec), kMinDuration), 0.0f, 1.0f);
		break;
	default:
		break;
	}
	// 予兆の縮みで高さを合わせているときは、そのままにする
	const float height = state_ == State::Telegraph ? object_->GetPosition().y : kRusherHeight;
	EnemyMotion::Apply(*object_, kind, motionClock_, timer_, progress, height, kRusherScale, std::atan2(facing_.x, facing_.z), kRushEnemyPoses);
	if (state_ == State::Dead)
	{
		recoil_.Reset();
	}
	recoil_.Apply(*object_, tuning.recoil, state_ == State::Telegraph || state_ == State::Rush);
	EnemyMotion::ApplyReactionPose(*object_, recoil_.GetPose(), kRushEnemyPoses);
}

void RushEnemy::UpdateState(const RushEnemyTuning& tuning, const Vector3& playerPosition, float arenaLimit)
{
	if (state_ == State::Inactive || !object_)
	{
		return;
	}
	const float dt = object_->GetDeltaTime();
	timer_ += dt;
	brokenTimer_ = (std::max)(brokenTimer_ - dt, 0.0f);

	// アリーナの外へ出ていたら戻す（ノックバック・突進の突き当たり対策）
	Vector3 pos = object_->GetPosition();
	pos.x = std::clamp(pos.x, -arenaLimit, arenaLimit);
	pos.z = std::clamp(pos.z, -arenaLimit, arenaLimit);
	object_->SetPosition(pos);

	// プレイヤーへの向きと距離（水平）
	const Vector3 toPlayer = { playerPosition.x - pos.x, 0.0f, playerPosition.z - pos.z };
	const float distance = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
	const Vector3 direction = distance > kDirectionEpsilon ? Vector3{ toPlayer.x / distance, 0.0f, toPlayer.z / distance } : facing_;

	Vector3 move = { 0.0f, 0.0f, 0.0f };
	switch (state_)
	{
	case State::Idle:
		if (distance <= tuning.detectRange)
		{
			EnterState(State::Chase);
		}
		break;

	case State::Chase:
		FaceToward(direction);
		if (distance <= tuning.telegraphRange)
		{
			// 突進が届くまでの秒。ノイズ兵の殴りと当たる時刻がかぶらないようにする
			const float impactSec = tuning.telegraphSec + distance / (std::max)(tuning.rushSpeed, kMinDuration);
			if (pacer_ && !pacer_->CanStart(impactSec))
			{
				// 順番待ちは、距離を保って横へ回る
				move = Vector3{ direction.z * strafeSign_, 0.0f, -direction.x * strafeSign_ } * tuning.waitStrafeSpeed;
			}
			else
			{
				if (pacer_)
				{
					pacer_->Start(impactSec);
				}
				EnterState(State::Telegraph);
			}
		}
		else
		{
			move = direction * tuning.moveSpeed;
		}
		break;

	case State::Telegraph:
	{
		// 最後の telegraphLockSec だけ向きを固定する。それまではプレイヤーを追って向く
		const float lockStart = tuning.telegraphSec - tuning.telegraphLockSec;
		if (timer_ < lockStart)
		{
			FaceToward(direction);
		}
		// 体が縮んで（高さ）横に広がる
		const float t = GetTelegraphProgress(tuning);
		object_->SetScale({ kRusherScale.x * (1.0f + kTelegraphWiden * t), kRusherScale.y * (1.0f - tuning.telegraphShrink * t), kRusherScale.z * (1.0f + kTelegraphWiden * t) });
		// 縮んだぶん、足元が浮かないように高さを合わせる
		object_->SetPosition({ pos.x, kRusherHeight * (1.0f - tuning.telegraphShrink * t), pos.z });
		if (t >= 1.0f)
		{
			object_->SetPosition({ pos.x, kRusherHeight, pos.z });
			EnterState(State::Rush);
		}
		break;
	}

	case State::Rush:
	{
		const float rushSec = tuning.rushDistance / (std::max)(tuning.rushSpeed, kMinDuration);
		if (timer_ < rushSec)
		{
			move = facing_ * tuning.rushSpeed;
			// 判定は体の球。1回の突進で1回だけ
			if (!attackHitChecked_ && distance <= tuning.rushHitRadius + kPlayerBodyRadius)
			{
				attackHitChecked_ = true;
				pendingPlayerHit_ = true;
				pendingHitDirection_ = facing_;
			}
		}
		else
		{
			EnterState(State::Recover);
		}
		break;
	}

	case State::Recover:
		if (timer_ >= (parryRecoverSec_ > 0.0f ? parryRecoverSec_ : tuning.recoverySec))
		{
			parryRecoverSec_ = 0.0f;
			EnterState(State::Chase);
		}
		break;

	case State::Hit:
		if (timer_ >= (flinchSec_ > 0.0f ? flinchSec_ : tuning.hitStunSec))
		{
			flinchSec_ = 0.0f;
			EnterState(State::Chase);
		}
		break;

	case State::Dead:
		if (timer_ >= EffectLayers::GetInstance().GetDeathSec(tuning.deathDelaySec) && !pendingVanish_)
		{
			pendingVanish_ = true;
		}
		break;

	case State::Inactive:
		break;
	}

	if (physics_)
	{
		physics_->SetMovementVelocity(move);
	}
}

bool RushEnemy::ConsumePlayerHit(Vector3& outDirection)
{
	if (!pendingPlayerHit_)
	{
		return false;
	}
	pendingPlayerHit_ = false;
	outDirection = pendingHitDirection_;
	return true;
}

bool RushEnemy::ConsumeVanish()
{
	if (!pendingVanish_)
	{
		return false;
	}
	pendingVanish_ = false;
	return true;
}

const char* RushEnemy::GetStateName() const
{
	switch (state_)
	{
	case State::Inactive: return "Inactive";
	case State::Idle: return "Idle";
	case State::Chase: return "Chase";
	case State::Telegraph: return "Telegraph";
	case State::Rush: return "Rush";
	case State::Recover: return "Recover";
	case State::Hit: return "Hit";
	case State::Dead: return "Dead";
	}
	return "?";
}

// ------------------------------------------------------------
// RushEnemyField
// ------------------------------------------------------------
void RushEnemyField::Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, float arenaLimit)
{
	feedback_ = feedback;
	arenaLimit_ = arenaLimit;
	tuning_.Load(kTuningPath);
	for (size_t i = 0; i < rushers_.size(); ++i)
	{
		rushers_[i].Create(manager, i);
	}
}

void RushEnemyField::SetPacer(MeleePacer* pacer)
{
	for (size_t i = 0; i < rushers_.size(); ++i)
	{
		rushers_[i].SetPacer(pacer, i % 2 == 0 ? -1.0f : 1.0f);
	}
}

void RushEnemyField::Finalize()
{
	// GameObject はマネージャーが片付ける。枠の中の参照だけ捨てる
	rushers_ = {};
	feedback_ = nullptr;
	playerHitCount_ = 0;
}

bool RushEnemyField::Spawn(const Vector3& position)
{
	const float limit = arenaLimit_ - kSpawnMargin;
	for (RushEnemy& r : rushers_)
	{
		if (!r.IsActive() && r.GetGameObject())
		{
			r.Spawn(tuning_, { std::clamp(position.x, -limit, limit), 0.0f, std::clamp(position.z, -limit, limit) });
			return true;
		}
	}
	return false;
}

void RushEnemyField::ClearAll()
{
	for (RushEnemy& r : rushers_)
	{
		if (r.IsActive() && feedback_)
		{
			r.Despawn(*feedback_);
		}
	}
}

size_t RushEnemyField::GetAliveCount() const
{
	return static_cast<size_t>(std::count_if(rushers_.begin(), rushers_.end(), [](const RushEnemy& r) { return r.IsAlive(); }));
}

void RushEnemyField::GetPlayerHit(size_t i, size_t& outRusherIndex, Vector3& outDirection) const
{
	outRusherIndex = hitRusher_[i];
	outDirection = hitDirection_[i];
}

void RushEnemyField::Update(const Vector3& playerPosition)
{
	playerHitCount_ = 0;
	for (size_t i = 0; i < rushers_.size(); ++i)
	{
		RushEnemy& r = rushers_[i];
		r.Update(tuning_, playerPosition, arenaLimit_);

		Vector3 direction;
		if (r.ConsumePlayerHit(direction))
		{
			hitRusher_[playerHitCount_] = i;
			hitDirection_[playerHitCount_] = direction;
			++playerHitCount_;
		}
		if (r.ConsumeVanish() && feedback_)
		{
			if (EffectLayers::GetInstance().IsEnabled())
			{
				EffectLayers::GetInstance().PlayDeath(r.GetPosition(), { kBaseColor.x, kBaseColor.y, kBaseColor.z });
			}
			else
			{
				PlayEffect("enemy_death", r.GetPosition());
				feedback_->Burst(r.GetPosition(), kDeathBurstSize);
			}
			r.Despawn(*feedback_);
		}
	}
}

void RushEnemyField::DrawCue(const AttackCue& cue) const
{
	if (!cue.GetTuning().enabled)
	{
		return;
	}
	for (const RushEnemy& r : rushers_)
	{
		// 避けられた・パリィされた突進は GetThreat が false を返すので、出ない
		float timeToHit = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (!r.IsTelegraphing() || !r.GetThreat(tuning_, timeToHit, a, b, radius) || timeToHit <= 0.0f)
		{
			continue;
		}
		const float progress = 1.0f - timeToHit / (std::max)(tuning_.telegraphSec, kMinDuration);
		cue.DrawLaneArea(a, r.GetFacing(), tuning_.rushDistance, radius, progress, tuning_.parryable);
		cue.DrawSignal(&r, a, a, tuning_.bodyRadius, timeToHit, tuning_.parryable);
	}
}

void RushEnemyField::DrawHitboxes() const
{
	for (const RushEnemy& r : rushers_)
	{
		if (r.GetState() == RushEnemy::State::Rush)
		{
			CombatDebug::DrawWireSphere(r.GetPosition(), tuning_.rushHitRadius, kRushHitboxColor);
		}
	}
}
