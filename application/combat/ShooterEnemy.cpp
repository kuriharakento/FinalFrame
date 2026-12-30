#include "ShooterEnemy.h"

#include <algorithm>
#include <cmath>

#include "CombatDebugDraw.h"
#include "EnemyModel.h"
#include "EnemyMotion.h"
#include "feedback/AttackCue.h"
#include "feedback/EffectLayers.h"
#include "feedback/GameClockNames.h"
#include "feedback/HitFeedbackPlayer.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/component/action/common/StatusComponent.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "manager/graphics/LineManager.h"
#include "ui/LoadPump.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 調整値の置き場（application/Resources からの相対）
constexpr char kTuningPath[] = "json/arena/shooter_enemy.json";

// scale は半分の大きさ。脚がないので、床から少し浮かせる
constexpr Vector3 kShooterScale = { 0.65f, 0.85f, 0.65f };
constexpr float kShooterHeight = 1.15f;
// 紫のノイズ兵・赤い突進型と見分けやすい緑。弾はパリィできるので金
constexpr Vector4 kBaseColor = { 0.35f, 1.0f, 0.2f, 1.0f };
constexpr Vector4 kStunColor = { 0.35f, 0.4f, 0.45f, 1.0f };
// 消滅の線の大きさ
constexpr float kDeathBurstSize = 1.5f;
// ノックバックの減り方（1フレームあたりの残り率）
constexpr float kAirResistance = 0.92f;
// 砲口が体の中心から出ている距離（m）
constexpr float kMuzzleForward = 0.7f;
// プレイヤーの体の半径（m）
constexpr float kPlayerBodyRadius = 0.5f;
constexpr float kDirectionEpsilon = 0.001f;
// 0 割りを避ける下限
constexpr float kMinDivisor = 1e-4f;
// 出したばかりの位置の余白（アリーナの端から。m）
constexpr float kSpawnMargin = 1.0f;
// 射程ぎりぎりで近づくのと撃つのを繰り返さないための余裕（射程に掛ける）
constexpr float kApproachRatio = 0.85f;
// 出てすぐに撃たない秒と、枠ごとにずらす秒（一斉に撃たせない）
constexpr float kFirstShotSec = 1.0f;
constexpr float kShotStaggerSec = 1.1f;

// 弾の大きさ（半分の長さ。判定の半径に掛ける）
constexpr Vector3 kBoltScaleRatio = { 0.9f, 0.9f, 1.8f };
constexpr Vector4 kBoltColor = { 5.0f, 2.4f, 0.4f, 1.0f };
// 撃ち返した弾は、プレイヤーの斬撃に寄せた白い水色
constexpr Vector4 kReflectColor = { 4.0f, 5.5f, 6.0f, 1.0f };
// 避けられた弾は暗くする
constexpr Vector4 kNegatedColor = { 0.5f, 0.3f, 0.12f, 1.0f };
// 弾の尾。束ねる本数、長さ（m）、広がり（弾の半径に掛ける）
constexpr int kTailLines = 8;
constexpr float kTailLength = 1.6f;
constexpr float kTailSpread = 0.55f;
constexpr float kTwoPi = 6.2831853f;
constexpr Vector4 kBoltHitboxColor = { 0.4f, 1.8f, 2.0f, 1.0f };

} // namespace

// ------------------------------------------------------------
// ShooterEnemyTuning
// ------------------------------------------------------------
ShooterEnemyTuning::ShooterEnemyTuning()
{
	Register("maxHp", &maxHp);
	Register("moveSpeed", &moveSpeed);
	Register("strafeSpeed", &strafeSpeed);
	Register("fireRange", &fireRange);
	Register("retreatRange", &retreatRange);
	Register("telegraphSec", &telegraphSec);
	Register("telegraphLockSec", &telegraphLockSec);
	Register("recoverySec", &recoverySec);
	Register("cooldownSec", &cooldownSec);
	Register("boltSpeed", &boltSpeed);
	Register("boltRange", &boltRange);
	Register("boltRadius", &boltRadius);
	Register("damage", &damage);
	Register("parryable", &parryable);
	Register("hitProfile", &hitProfile);
	Register("hitIntensity", &hitIntensity);
	Register("reflectSpeed", &reflectSpeed);
	Register("reflectDamage", &reflectDamage);
	Register("earlyReflectDamage", &earlyReflectDamage);
	Register("reflectHitProfile", &reflectHitProfile);
	Register("hitStunSec", &hitStunSec);
	Register("deathDelaySec", &deathDelaySec);
	Register("bodyRadius", &bodyRadius);
	Register("recoilDegrees", &recoil.degrees);
	Register("recoilSquash", &recoil.squash);
	Register("recoilSec", &recoil.sec);
	Register("recoilGuardedRatio", &recoil.guardedRatio);
}

// ------------------------------------------------------------
// ShooterEnemy
// ------------------------------------------------------------
void ShooterEnemy::Create(KCE::GameObjectManager* manager, size_t index)
{
	index_ = index;
	strafeSign_ = index % 2 == 0 ? 1.0f : -1.0f;
	object_ = manager->CreateGameObject("ShooterEnemy_" + std::to_string(index));
	bolt_ = manager->CreateGameObject("ShooterBolt_" + std::to_string(index));
	LoadPump::Tick();
	if (!object_ || !bolt_)
	{
		object_ = nullptr;
		return;
	}
	object_->SetClock(GameClockNames::kEnemy);
	ApplyEnemyModel(*object_, "noise_shooter");
	object_->SetScale(kShooterScale);
	object_->SetColor(kBaseColor);
	physics_ = object_->AddComponent<KCE::GameObjectComponent::PhysicsComponent>();
	if (physics_)
	{
		physics_->SetUseGravity(false);
		physics_->SetExternalAirResistance(kAirResistance);
	}
	status_ = object_->AddComponent<KCE::GameObjectComponent::StatusComponent>();

	// 弾は影を付けず、色のまま光らせる
	bolt_->SetClock(GameClockNames::kEnemy);
	ApplyEnemyModel(*bolt_, "noise_bolt");
	if (KCE::IRenderable3d* renderable = bolt_->GetRenderable3d())
	{
		renderable->SetEnableLighting(false);
	}

	object_->SetVisible(false);
	object_->SetUpdateEnabled(false);
	HideBolt();
	state_ = State::Inactive;
}

void ShooterEnemy::Spawn(const ShooterEnemyTuning& tuning, const Vector3& position)
{
	if (!object_)
	{
		return;
	}
	recoil_.Reset();
	object_->SetPosition({ position.x, kShooterHeight, position.z });
	object_->SetRotation({ 0.0f, 0.0f, 0.0f });
	object_->SetScale(kShooterScale);
	object_->SetColor(kBaseColor);
	StopMoving();
	if (physics_)
	{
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
	cooldown_ = kFirstShotSec + kShotStaggerSec * static_cast<float>(index_);
	parryStunSec_ = 0.0f;
	pendingVanish_ = false;
	HideBolt();
	object_->SetVisible(true);
	object_->SetUpdateEnabled(true);
	state_ = State::Idle;
	timer_ = 0.0f;
}

void ShooterEnemy::Despawn(HitFeedbackPlayer& feedback)
{
	if (!object_)
	{
		return;
	}
	// 隠す前にフラッシュを止める（保持ポインタを残さない）
	feedback.CancelTarget(object_);
	object_->SetVisible(false);
	object_->SetUpdateEnabled(false);
	StopMoving();
	if (physics_)
	{
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
	HideBolt();
	pendingVanish_ = false;
	state_ = State::Inactive;
}

void ShooterEnemy::StopMoving()
{
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void ShooterEnemy::GiveRoom(const Vector3& center, float radius, float step)
{
	if (!object_ || !IsAlive())
	{
		return;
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

Vector3 ShooterEnemy::GetPosition() const
{
	return object_ ? object_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
}

int ShooterEnemy::GetHp() const
{
	return status_ ? status_->GetHp() : 0;
}

Vector3 ShooterEnemy::GetMuzzle() const
{
	const Vector3 pos = GetPosition();
	return { pos.x + facing_.x * kMuzzleForward, kShooterHeight, pos.z + facing_.z * kMuzzleForward };
}

void ShooterEnemy::FaceToward(const Vector3& direction)
{
	facing_ = direction;
}

void ShooterEnemy::EnterState(State next)
{
	state_ = next;
	timer_ = 0.0f;
	object_->SetScale(kShooterScale);
	object_->SetColor(next == State::Hit && parryStunSec_ > 0.0f ? kStunColor : kBaseColor);
	if (next == State::Telegraph)
	{
		attackNegated_ = false;
		boltPassed_ = false;
	}
}

ShooterEnemy::HitResult ShooterEnemy::TakeHit(const ShooterEnemyTuning& tuning, int damage)
{
	if (!IsAlive() || !status_ || !status_->ApplyDamage(damage))
	{
		return HitResult::Ignored;
	}
	if (status_->GetHp() <= 0)
	{
		EnterState(State::Dead);
		EffectLayers::GetInstance().PlayGather(object_->GetPosition(), { kBaseColor.x, kBaseColor.y, kBaseColor.z });
		StopMoving();
		// 倒した相手の弾に当たるのは納得しにくいので、一緒に消す
		HideBolt();
		return HitResult::Killed;
	}
	// 崩れている間は、叩いてものけぞりを延ばさない
	if (state_ == State::Hit && parryStunSec_ > 0.0f)
	{
		return HitResult::Hurt;
	}
	// 予兆の最中でも怯む。近づいて叩けば撃たせずに済む
	cooldown_ = (std::max)(cooldown_, tuning.cooldownSec * 0.5f);
	EnterState(State::Hit);
	StopMoving();
	return HitResult::Hurt;
}

void ShooterEnemy::ApplyParryBreak(float stunSec)
{
	if (!IsAlive() || !object_)
	{
		return;
	}
	parryStunSec_ = (std::max)(stunSec, 0.0f);
	EnterState(State::Hit);
	StopMoving();
}

float ShooterEnemy::GetTelegraphProgress(const ShooterEnemyTuning& tuning) const
{
	return IsTelegraphing() ? std::clamp(timer_ / (std::max)(tuning.telegraphSec, kMinDivisor), 0.0f, 1.0f) : 0.0f;
}

bool ShooterEnemy::GetThreat(const ShooterEnemyTuning& tuning, float& outTimeToContact, Vector3& outA, Vector3& outB, float& outRadius) const
{
	if (!object_ || attackNegated_)
	{
		return false;
	}
	Vector3 start;
	Vector3 direction;
	float remaining = tuning.boltRange;
	if (boltState_ == BoltState::Incoming && !boltPassed_)
	{
		start = boltPosition_;
		direction = boltDirection_;
		remaining -= boltTravel_;
	}
	else if (state_ == State::Telegraph)
	{
		start = GetMuzzle();
		direction = facing_;
	}
	else
	{
		return false;
	}
	outTimeToContact = timeToContact_;
	outA = { start.x, 0.0f, start.z };
	outB = { start.x + direction.x * remaining, 0.0f, start.z + direction.z * remaining };
	outRadius = tuning.boltRadius;
	return true;
}

void ShooterEnemy::NegateCurrentAttack()
{
	attackNegated_ = true;
	pendingPlayerHit_ = false;
	if (boltState_ == BoltState::Incoming)
	{
		bolt_->SetColor(kNegatedColor);
	}
}

void ShooterEnemy::ReflectBolt(const ShooterEnemyTuning& tuning, bool perfect)
{
	if (boltState_ != BoltState::Incoming)
	{
		return;
	}
	boltState_ = BoltState::Reflected;
	boltReflectDamage_ = perfect ? tuning.reflectDamage : tuning.earlyReflectDamage;
	boltDirection_ = boltDirection_ * -1.0f;
	pendingPlayerHit_ = false;
	bolt_->SetVisible(true);
	bolt_->SetColor(kReflectColor);
}

void ShooterEnemy::Fire()
{
	boltState_ = BoltState::Incoming;
	boltPosition_ = GetMuzzle();
	boltDirection_ = facing_;
	boltTravel_ = 0.0f;
	boltPassed_ = false;
	bolt_->SetPosition(boltPosition_);
	bolt_->SetColor(attackNegated_ ? kNegatedColor : kBoltColor);
	bolt_->SetVisible(true);
}

void ShooterEnemy::HideBolt()
{
	boltState_ = BoltState::None;
	pendingPlayerHit_ = false;
	pendingReflectHit_ = false;
	if (bolt_)
	{
		bolt_->SetVisible(false);
	}
}

void ShooterEnemy::Update(const ShooterEnemyTuning& tuning, const Vector3& playerPosition, float arenaLimit)
{
	if (state_ == State::Inactive || !object_)
	{
		return;
	}
	// 弾を先に進める。撃ったフレームは砲口に置くだけにする
	UpdateBolt(tuning, playerPosition);
	UpdateState(tuning, playerPosition, arenaLimit);
	UpdateTimeToContact(tuning, playerPosition);
	ApplyMotion(tuning);
}

void ShooterEnemy::UpdateBolt(const ShooterEnemyTuning& tuning, const Vector3& playerPosition)
{
	if (boltState_ == BoltState::None)
	{
		return;
	}
	const float dt = object_->GetDeltaTime();
	if (boltState_ == BoltState::Reflected)
	{
		// 撃った敵を追いかけて戻る
		const Vector3 body = GetPosition();
		const Vector3 toBody = { body.x - boltPosition_.x, 0.0f, body.z - boltPosition_.z };
		const float distance = toBody.Length();
		const float step = tuning.reflectSpeed * dt;
		if (distance > kDirectionEpsilon)
		{
			boltDirection_ = toBody / distance;
		}
		boltPosition_ += boltDirection_ * (std::min)(step, distance);
		if (distance <= step + tuning.bodyRadius + tuning.boltRadius)
		{
			HideBolt();
			pendingReflectHit_ = true;
			return;
		}
	}
	else
	{
		// 1フレームで進む線分のうち、プレイヤーにいちばん近い所で判定する（速くてもすり抜けない）
		const float step = tuning.boltSpeed * dt;
		const Vector3 toPlayer = { playerPosition.x - boltPosition_.x, 0.0f, playerPosition.z - boltPosition_.z };
		const float along = toPlayer.x * boltDirection_.x + toPlayer.z * boltDirection_.z;
		const float nearest = std::clamp(along, 0.0f, step);
		const Vector3 gap = toPlayer - boltDirection_ * nearest;
		const float reach = tuning.boltRadius + kPlayerBodyRadius;
		boltPosition_ += boltDirection_ * step;
		boltTravel_ += step;
		if (!attackNegated_ && !boltPassed_ && gap.LengthSquared() <= reach * reach)
		{
			// 弾はまだ消さない。同じフレームのパリィで撃ち返せるように、当たりが読まれてから消す
			pendingPlayerHit_ = true;
		}
		else if (boltTravel_ >= tuning.boltRange)
		{
			HideBolt();
			return;
		}
	}
	bolt_->SetPosition(boltPosition_);
	bolt_->SetRotation({ 0.0f, std::atan2(boltDirection_.x, boltDirection_.z), 0.0f });
	bolt_->SetScale(kBoltScaleRatio * tuning.boltRadius);
}

void ShooterEnemy::UpdateTimeToContact(const ShooterEnemyTuning& tuning, const Vector3& playerPosition)
{
	const bool flying = boltState_ == BoltState::Incoming;
	const Vector3 start = flying ? boltPosition_ : GetMuzzle();
	const Vector3 direction = flying ? boltDirection_ : facing_;
	const float along = (playerPosition.x - start.x) * direction.x + (playerPosition.z - start.z) * direction.z;
	const float reach = tuning.boltRadius + kPlayerBodyRadius;
	if (flying && !pendingPlayerHit_ && along < -reach)
	{
		boltPassed_ = true;
	}
	const float travelSec = (std::max)(along - reach, 0.0f) / (std::max)(tuning.boltSpeed, kMinDivisor);
	timeToContact_ = travelSec + (flying ? 0.0f : (std::max)(tuning.telegraphSec - timer_, 0.0f));
}

void ShooterEnemy::UpdateState(const ShooterEnemyTuning& tuning, const Vector3& playerPosition, float arenaLimit)
{
	const float dt = object_->GetDeltaTime();
	timer_ += dt;
	cooldown_ = (std::max)(cooldown_ - dt, 0.0f);

	// アリーナの外へ出ていたら戻す（ノックバック対策）
	Vector3 pos = object_->GetPosition();
	pos.x = std::clamp(pos.x, -arenaLimit, arenaLimit);
	pos.z = std::clamp(pos.z, -arenaLimit, arenaLimit);
	object_->SetPosition(pos);

	const Vector3 toPlayer = { playerPosition.x - pos.x, 0.0f, playerPosition.z - pos.z };
	const float distance = toPlayer.Length();
	const Vector3 direction = distance > kDirectionEpsilon ? toPlayer / distance : facing_;

	Vector3 move = { 0.0f, 0.0f, 0.0f };
	switch (state_)
	{
	case State::Idle:
		EnterState(State::Move);
		break;

	case State::Move:
		FaceToward(direction);
		if (cooldown_ <= 0.0f && distance <= tuning.fireRange && boltState_ == BoltState::None)
		{
			EnterState(State::Telegraph);
			break;
		}
		if (distance > tuning.fireRange * kApproachRatio)
		{
			move = direction * tuning.moveSpeed;
		}
		else if (distance < tuning.retreatRange)
		{
			move = direction * -tuning.moveSpeed;
		}
		else
		{
			move = Vector3{ direction.z, 0.0f, -direction.x } * (tuning.strafeSpeed * strafeSign_);
		}
		break;

	case State::Telegraph:
	{
		if (timer_ < tuning.telegraphSec - tuning.telegraphLockSec)
		{
			FaceToward(direction);
		}
		const float t = GetTelegraphProgress(tuning);
		if (t >= 1.0f)
		{
			Fire();
			EnterState(State::Recover);
		}
		break;
	}

	case State::Recover:
		if (timer_ >= tuning.recoverySec)
		{
			cooldown_ = tuning.cooldownSec;
			EnterState(State::Move);
		}
		break;

	case State::Hit:
		if (timer_ >= (parryStunSec_ > 0.0f ? parryStunSec_ : tuning.hitStunSec))
		{
			parryStunSec_ = 0.0f;
			EnterState(State::Move);
		}
		break;

	case State::Dead:
		if (timer_ >= recoil_.HoldDeath(EffectLayers::GetInstance().GetDeathSec(tuning.deathDelaySec)))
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

void ShooterEnemy::ApplyMotion(const ShooterEnemyTuning& tuning)
{
	motionClock_ += object_->GetDeltaTime();
	const auto ratio = [this](float duration) { return std::clamp(timer_ / (std::max)(duration, kMinDivisor), 0.0f, 1.0f); };
	EnemyMotion::Kind kind = EnemyMotion::Kind::Idle;
	float progress = 0.0f;
	switch (state_)
	{
	case State::Telegraph:
		kind = EnemyMotion::Kind::Windup;
		progress = ratio(tuning.telegraphSec);
		break;
	case State::Recover:
		kind = EnemyMotion::Kind::Recover;
		progress = ratio(tuning.recoverySec);
		break;
	case State::Hit:
		kind = EnemyMotion::Kind::Stunned;
		break;
	case State::Dead:
		kind = EnemyMotion::Kind::Death;
		progress = ratio(recoil_.HoldDeath(EffectLayers::GetInstance().GetDeathSec(tuning.deathDelaySec)));
		break;
	default:
		break;
	}
	EnemyMotion::Apply(*object_, kind, motionClock_, timer_, progress, kShooterHeight, kShooterScale, std::atan2(facing_.x, facing_.z), kShooterEnemyPoses);
	if (state_ == State::Dead)
	{
		recoil_.ResetForDeath();
	}
	recoil_.Apply(*object_, tuning.recoil, state_ == State::Telegraph);
	EnemyMotion::ApplyReactionPose(*object_, recoil_.GetPose(), kShooterEnemyPoses);
}

bool ShooterEnemy::ConsumePlayerHit(Vector3& outDirection)
{
	if (!pendingPlayerHit_)
	{
		return false;
	}
	outDirection = boltDirection_;
	HideBolt();
	return true;
}

bool ShooterEnemy::ConsumeReflectHit(Vector3& outDirection, int& outDamage)
{
	if (!pendingReflectHit_)
	{
		return false;
	}
	pendingReflectHit_ = false;
	outDirection = boltDirection_;
	outDamage = boltReflectDamage_;
	return true;
}

bool ShooterEnemy::ConsumeVanish()
{
	const bool vanish = pendingVanish_;
	pendingVanish_ = false;
	return vanish;
}

const char* ShooterEnemy::GetStateName() const
{
	switch (state_)
	{
	case State::Inactive: return "Inactive";
	case State::Idle: return "Idle";
	case State::Move: return "Move";
	case State::Telegraph: return "Telegraph";
	case State::Recover: return "Recover";
	case State::Hit: return "Hit";
	case State::Dead: return "Dead";
	}
	return "?";
}

// ------------------------------------------------------------
// ShooterEnemyField
// ------------------------------------------------------------
void ShooterEnemyField::Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, float arenaLimit)
{
	feedback_ = feedback;
	arenaLimit_ = arenaLimit;
	tuning_.Load(kTuningPath);
	for (size_t i = 0; i < shooters_.size(); ++i)
	{
		shooters_[i].Create(manager, i);
	}
}

void ShooterEnemyField::Finalize()
{
	// GameObject はマネージャーが片付ける。枠の中の参照だけ捨てる
	shooters_ = {};
	feedback_ = nullptr;
}

bool ShooterEnemyField::Spawn(const Vector3& position)
{
	const float limit = arenaLimit_ - kSpawnMargin;
	for (ShooterEnemy& s : shooters_)
	{
		if (!s.IsActive() && s.GetGameObject())
		{
			s.Spawn(tuning_, { std::clamp(position.x, -limit, limit), 0.0f, std::clamp(position.z, -limit, limit) });
			return true;
		}
	}
	return false;
}

void ShooterEnemyField::ClearAll()
{
	for (ShooterEnemy& s : shooters_)
	{
		if (s.IsActive() && feedback_)
		{
			s.Despawn(*feedback_);
		}
	}
}

size_t ShooterEnemyField::GetAliveCount() const
{
	return static_cast<size_t>(std::count_if(shooters_.begin(), shooters_.end(), [](const ShooterEnemy& s) { return s.IsAlive(); }));
}

void ShooterEnemyField::Update(const Vector3& playerPosition)
{
	for (ShooterEnemy& s : shooters_)
	{
		s.Update(tuning_, playerPosition, arenaLimit_);
		if (s.ConsumeVanish() && feedback_)
		{
			if (EffectLayers::GetInstance().IsEnabled())
			{
				EffectLayers::GetInstance().PlayDeath(s.GetPosition(), { kBaseColor.x, kBaseColor.y, kBaseColor.z });
			}
			else
			{
				PlayEffect("enemy_death", s.GetPosition());
				feedback_->Burst(s.GetPosition(), kDeathBurstSize);
			}
			s.Despawn(*feedback_);
		}
	}
}

void ShooterEnemyField::DrawCue(const AttackCue& cue, const Vector3& playerPosition) const
{
	if (!cue.GetTuning().enabled)
	{
		return;
	}
	for (const ShooterEnemy& s : shooters_)
	{
		float timeToHit = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (!s.GetThreat(tuning_, timeToHit, a, b, radius) || timeToHit <= 0.0f)
		{
			continue;
		}
		const Vector3 path = b - a;
		const float length = path.Length();
		if (length <= kDirectionEpsilon)
		{
			continue;
		}
		const Vector3 direction = path / length;
		const float reach = radius + kPlayerBodyRadius;
		// 通り道は予兆の間だけ。飛んでからは弾そのものを見てもらう
		if (s.IsTelegraphing())
		{
			cue.DrawLaneArea(a, direction, length, radius, s.GetTelegraphProgress(tuning_), tuning_.parryable);
		}
		// 当たらない所まで避けていたら、合図は出さない
		const Vector3 toPlayer = { playerPosition.x - a.x, 0.0f, playerPosition.z - a.z };
		const float along = std::clamp(toPlayer.x * direction.x + toPlayer.z * direction.z, 0.0f, length);
		if ((toPlayer - direction * along).Length() <= reach)
		{
			cue.DrawSignal(&s, a, { playerPosition.x, 0.0f, playerPosition.z }, reach, timeToHit, tuning_.parryable);
		}
	}
}

void ShooterEnemyField::DrawBolts(bool showHitbox) const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	for (const ShooterEnemy& s : shooters_)
	{
		if (s.GetBoltState() == ShooterEnemy::BoltState::None)
		{
			continue;
		}
		// 尾。弾のまわりから後ろの1点へ絞る
		const Vector4 color = s.GetBoltObject()->GetColor();
		const Vector3& position = s.GetBoltPosition();
		const Vector3& direction = s.GetBoltDirection();
		const Vector3 side = { direction.z, 0.0f, -direction.x };
		const Vector3 end = position - direction * kTailLength;
		for (int i = 0; i < kTailLines; ++i)
		{
			const float angle = kTwoPi * static_cast<float>(i) / static_cast<float>(kTailLines);
			const float spread = tuning_.boltRadius * kTailSpread;
			const Vector3 start = position + side * (std::cos(angle) * spread) + Vector3{ 0.0f, std::sin(angle) * spread, 0.0f };
			lines->DrawLine(start, end, color);
		}
		if (showHitbox)
		{
			CombatDebug::DrawWireSphere(position, tuning_.boltRadius, kBoltHitboxColor);
		}
	}
}
