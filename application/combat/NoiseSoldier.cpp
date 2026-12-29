#include "manager/graphics/LineManager.h"
#include "NoiseSoldier.h"
#include "combat/EnemyMotion.h"
#include "EnemyModel.h"
#include "ui/LoadPump.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "CombatDebugDraw.h"
#include "behavior/BehaviorDebugUi.h"
#include "MeleePacer.h"
#include "feedback/AttackCue.h"
#include "feedback/EffectLayers.h"
#include "feedback/EnemyShield.h"
#include "feedback/GameClockNames.h"
#include "feedback/HitFeedbackPlayer.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/component/action/common/StatusComponent.h"
#include "gameobject/manager/GameObjectManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 調整値の置き場（application/Resources からの相対）
constexpr char kTuningPath[] = "json/arena/noise_soldier.json";
constexpr char kBehaviorPath[] = "json/arena/behavior/noise_soldier.json";

// 行動グラフから $名前 で読める調整値。並びは UpdateByGraph の params と同じにする
constexpr std::array<std::string_view, 5> kBehaviorParams = { "moveSpeed", "detectRange", "attackRange", "hitStunSec", "deathDelaySec" };
// 行動グラフの Attack ノードが指せる攻撃。並びは UpdateByGraph の attacks と同じにする
constexpr std::array<std::string_view, 1> kBehaviorAttacks = { "punch" };

// ノイズ兵（仮のキューブ）。scale は半分の大きさ。足元が y=0 になるように置く
// 消滅の線の大きさ
constexpr float kDeathBurstSize = 1.0f;
constexpr Vector3 kSoldierScale = { 0.6f, 0.9f, 0.6f };
constexpr float kSoldierHeight = kSoldierScale.y;
// 盾の面が回る速さ（ラジアン/秒）
constexpr float kShieldTurnSpeed = 0.5f;
// 基本色（バグった魔物っぽい紫）、予兆の色、殴りの瞬間の色。後ろ2つは HDR で光らせる
constexpr Vector4 kBaseColor = { 0.7f, 0.15f, 0.85f, 1.0f };
constexpr Vector4 kStrikeColor = { 3.0f, 2.5f, 1.0f, 1.0f };
// パリィで崩れている間の色（HDR の冷たい白）。叩きどきが分かるようにする
constexpr Vector4 kParryBreakColor = { 1.2f, 2.2f, 3.0f, 1.0f };
// ノックバックの減り方（1フレームあたりの残り率）。床との当たりが無いので既定の 0.98 だと滑りすぎる
constexpr float kAirResistance = 0.92f;
// プレイヤーの体の半径（m）。殴りの球との重なりに使う
constexpr float kPlayerBodyRadius = 0.5f;
// 向きの長さがほぼ 0 とみなす値
constexpr float kDirectionEpsilon = 0.001f;
// 0 割りを避ける秒の下限
constexpr float kMinDuration = 1e-4f;
// 出したばかりの位置の余白（アリーナの端から。m）
constexpr float kSpawnMargin = 1.0f;

// 破片
constexpr Vector3 kDebrisHiddenPosition = { 0.0f, -100.0f, 0.0f };
constexpr char kDebrisShardModel[] = "debris/shard";
// この数ごとに1つを尖った欠片にして、残りは横長の帯にする
constexpr size_t kDebrisShardEvery = 3;
constexpr float kDebrisMinSize = 0.10f;
constexpr float kDebrisMaxSize = 0.22f;
// 大きさに掛ける、形ごとの比
constexpr Vector3 kDebrisStripRatio = { 2.2f, 0.22f, 0.7f };
constexpr Vector3 kDebrisShardRatio = { 1.0f, 1.2f, 1.0f };
// 帯は落ちずに、横へ流れながら昇る
constexpr float kDebrisStripOutScale = 0.3f;
constexpr float kDebrisStripUpScale = 0.2f;
constexpr float kDebrisStripLift = 1.5f;
constexpr float kDebrisSpreadXZ = 0.4f;

// 倒れた体の崩れ方。段ごとに背が縮んで、横にずれる
constexpr int kCrumbleSteps = 7;
constexpr float kCrumbleHeightLoss = 0.85f;
constexpr float kCrumbleWiden = 0.3f;
constexpr float kCrumbleTwist = 0.22f;
constexpr float kCrumbleLean = 0.12f;
// 一段欠けるごとに出す破片の数と、最後に散らす上下の幅（m）
constexpr int kCrumbleDebrisCount = 2;
constexpr float kShatterSpreadY = 0.6f;
// 段ごとのずれ（-1〜1）。横幅・奥行・向きで読む位置をずらして使う
constexpr float kCrumbleShift[kCrumbleSteps + 1] = { 0.0f, 0.9f, -0.6f, 0.3f, -1.0f, 0.7f, -0.3f, 1.0f };
// 新しい演出の、はじける前の溜め。ふくらみ終わる進み・ふくらむ割合・縮む割合・最後の色
constexpr float kImplodeSwellEnd = 0.45f;
constexpr float kImplodeSwell = 0.14f;
constexpr float kImplodeShrink = 0.55f;
constexpr Vector3 kImplodeColor = { 2.6f, 1.6f, 3.2f };
constexpr float kDebrisMinLife = 0.6f;
constexpr float kDebrisMaxLife = 1.0f;
constexpr float kDebrisOutSpeedMin = 2.0f;
constexpr float kDebrisOutSpeedMax = 5.0f;
constexpr float kDebrisUpSpeedMin = 3.0f;
constexpr float kDebrisUpSpeedMax = 6.5f;
constexpr float kDebrisSpinMax = 12.0f;
constexpr float kDebrisGravity = 16.0f;
// 床で跳ねる強さ（縦）と、跳ねたときの横の残り率
constexpr float kDebrisBounce = 0.35f;
constexpr float kDebrisGroundFriction = 0.7f;
// 寿命の最後のこの割合で縮んで消える
constexpr float kDebrisShrinkRatio = 0.4f;
// 破片の色。本体の色を少し明るくして、はじけた感じを出す
constexpr float kDebrisBrighten = 1.6f;

// 擬似乱数（0〜1）。毎回同じ並びで再現しやすいように LCG にする
constexpr unsigned int kLcgMul = 1664525u;
constexpr unsigned int kLcgAdd = 1013904223u;
constexpr float kLcgToUnit = 1.0f / 4294967296.0f;
float Rand01(unsigned int& seed)
{
	seed = seed * kLcgMul + kLcgAdd;
	return static_cast<float>(seed) * kLcgToUnit;
}
float RandRange(unsigned int& seed, float lo, float hi)
{
	return lo + (hi - lo) * Rand01(seed);
}

Vector4 Lerp(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}
} // namespace

// ------------------------------------------------------------
// NoiseSoldierTuning
// ------------------------------------------------------------
NoiseSoldierTuning::NoiseSoldierTuning()
{
	Register("maxHp", &maxHp);
	Register("moveSpeed", &moveSpeed);
	Register("detectRange", &detectRange);
	Register("attackRange", &attackRange);
	Register("telegraphSec", &telegraphSec);
	Register("telegraphScaleUp", &telegraphScaleUp);
	Register("attackActiveSec", &attackActiveSec);
	Register("attackRecoverySec", &attackRecoverySec);
	Register("attackReach", &attackReach);
	Register("attackRadius", &attackRadius);
	Register("lungeDistance", &lungeDistance);
	Register("standDistance", &standDistance);
	Register("meleeStartGapSec", &meleeStartGapSec);
	Register("meleeImpactGapSec", &meleeImpactGapSec);
	Register("waitDistance", &waitDistance);
	Register("waitStrafeSpeed", &waitStrafeSpeed);
	Register("damage", &damage);
	Register("hitProfile", &hitProfile);
	Register("hitIntensity", &hitIntensity);
	Register("hitStunSec", &hitStunSec);
	Register("guardDamageScale", &guardDamageScale);
	Register("brokenSec", &brokenSec);
	Register("shieldHits", &shieldHits);
	Register("brokenDamageScale", &brokenDamageScale);
	Register("deathDelaySec", &deathDelaySec);
	Register("bodyRadius", &bodyRadius);
	Register("debrisCount", &debrisCount);
	Register("useBehaviorGraph", &useBehaviorGraph);
	Register("recoilDegrees", &recoil.degrees);
	Register("recoilSquash", &recoil.squash);
	Register("recoilSec", &recoil.sec);
	Register("recoilGuardedRatio", &recoil.guardedRatio);
}

// ------------------------------------------------------------
// NoiseSoldier
// ------------------------------------------------------------
Vector4 NoiseSoldier::GetBaseColor()
{
	return kBaseColor;
}

void NoiseSoldier::Create(KCE::GameObjectManager* manager, size_t index)
{
	object_ = manager->CreateGameObject("NoiseSoldier_" + std::to_string(index));
	LoadPump::Tick();
	if (!object_)
	{
		return;
	}
	object_->SetClock(GameClockNames::kEnemy);
	ApplyEnemyModel(*object_, "noise_soldier");
	object_->SetScale(kSoldierScale);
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

void NoiseSoldier::Spawn(const NoiseSoldierTuning& tuning, const Vector3& position, const BehaviorGraph* graph)
{
	if (!object_)
	{
		return;
	}
	recoil_.Reset();
	object_->SetPosition({ position.x, kSoldierHeight, position.z });
	object_->SetRotation({ 0.0f, 0.0f, 0.0f });
	object_->SetScale(kSoldierScale);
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
	shielded_ = false;
	brokenTimer_ = 0.0f;
	brokenHoldSec_ = tuning.brokenSec;
	shieldHitsLeft_ = tuning.shieldHits;
	shieldHitAge_ = -1.0f;
	shieldBreakAge_ = -1.0f;
	pendingPlayerHit_ = false;
	pendingShatter_ = false;
	crumbleStep_ = 0;
	pendingCrumble_ = false;
	parryStunSec_ = 0.0f;
	object_->SetVisible(true);
	object_->SetUpdateEnabled(true);
	state_ = State::Idle;
	timer_ = 0.0f;
	runner_.Stop();
	if (graph)
	{
		runner_.Start(*graph);
	}
	if (runner_.IsRunning())
	{
		EnterState(GetGraphState());
	}
}

void NoiseSoldier::Despawn(HitFeedbackPlayer& feedback)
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
	pendingShatter_ = false;
	state_ = State::Inactive;
	runner_.Stop();
}

void NoiseSoldier::GiveRoom(const Vector3& center, float radius, float step)
{
	if (!object_ || !IsAlive())
	{
		return;
	}
	// 殴った瞬間の色のまま止まると白く光って自機を隠す
	if (state_ == State::Attack)
	{
		object_->SetColor(kBaseColor);
		object_->SetScale(kSoldierScale);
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

Vector3 NoiseSoldier::GetPosition() const
{
	return object_ ? object_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
}

int NoiseSoldier::GetHp() const
{
	return status_ ? status_->GetHp() : 0;
}

void NoiseSoldier::FaceToward(const Vector3& direction)
{
	facing_ = direction;
	object_->SetRotation({ 0.0f, std::atan2(direction.x, direction.z), 0.0f });
}

void NoiseSoldier::EnterState(State next)
{
	state_ = next;
	timer_ = 0.0f;
	switch (next)
	{
	case State::Telegraph:
		attackHitChecked_ = false;
		attackNegated_ = false;
		break;
	case State::Attack:
		// 殴りの瞬間は明るく大きく
		object_->SetColor(kStrikeColor);
		break;
	default:
		// 予兆・殴りで変えた見た目を戻す
		object_->SetColor(kBaseColor);
		object_->SetScale(kSoldierScale);
		break;
	}
}

NoiseSoldier::HitResult NoiseSoldier::TakeHit(const NoiseSoldierTuning& tuning, int damage)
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
		// グラフには Killed → Die が必ずある（読み込みで確かめている）
		runner_.RaiseEvent(BehaviorEvent::Killed);
		EnterState(State::Dead);
		EffectLayers::GetInstance().PlayGather(object_->GetPosition(), { kBaseColor.x, kBaseColor.y, kBaseColor.z });
		if (physics_)
		{
			physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		}
		return HitResult::Killed;
	}
	if (runner_.IsRunning())
	{
		// 怯むかどうかはグラフの割り込みが決める
		if (runner_.RaiseEvent(BehaviorEvent::Hurt))
		{
			EnterState(GetGraphState());
			if (physics_)
			{
				physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
			}
		}
		return HitResult::Hurt;
	}
	// 予兆と殴りの最中は、斬っても止まらない（連打で潰せないように）。避けるかパリィで返す
	if (state_ == State::Telegraph || state_ == State::Attack)
	{
		return HitResult::Hurt;
	}
	// パリィで崩れている間は、叩いてものけぞりを延ばさない（永久に固まるのを防ぐ）
	if (state_ == State::Hit && parryStunSec_ > 0.0f)
	{
		return HitResult::Hurt;
	}
	EnterState(State::Hit);
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
	return HitResult::Hurt;
}

bool NoiseSoldier::GetAttackSphere(const NoiseSoldierTuning& tuning, Vector3& outCenter, float& outRadius) const
{
	if (!object_ || !IsAttacking())
	{
		return false;
	}
	const Vector3 pos = object_->GetPosition();
	outCenter = { pos.x + facing_.x * tuning.attackReach, pos.y, pos.z + facing_.z * tuning.attackReach };
	outRadius = tuning.attackRadius;
	return true;
}

bool NoiseSoldier::GetThreat(const NoiseSoldierTuning& tuning, float& outTimeToActive, Vector3& outCenter, float& outRadius) const
{
	if (!object_ || attackNegated_)
	{
		return false;
	}
	if (state_ == State::Telegraph)
	{
		outTimeToActive = tuning.telegraphSec - timer_;
	}
	else if (state_ == State::Attack && timer_ < tuning.attackActiveSec)
	{
		outTimeToActive = -timer_;
	}
	else
	{
		return false;
	}
	return GetAttackSphere(tuning, outCenter, outRadius);
}

void NoiseSoldier::NegateCurrentAttack()
{
	attackNegated_ = true;
	attackHitChecked_ = true;
	pendingPlayerHit_ = false;
}

int NoiseSoldier::ScaleSlashDamage(const NoiseSoldierTuning& tuning, int damage) const
{
	const float scale = brokenTimer_ > 0.0f ? tuning.brokenDamageScale : IsGuarding(tuning) ? tuning.guardDamageScale : 1.0f;
	return (std::max)(static_cast<int>(std::lround(static_cast<float>(damage) * scale)), 1);
}

void NoiseSoldier::Flinch(float sec)
{
	// 崩れている敵の隙は、短くしない
	if (!IsAlive() || !object_ || runner_.IsRunning() || brokenTimer_ > 0.0f)
	{
		return;
	}
	NegateCurrentAttack();
	EnterState(State::Hit);
	parryStunSec_ = sec;
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void NoiseSoldier::ApplyParryBreak(float stunSec)
{
	BreakShield();
	if (!IsAlive() || !object_)
	{
		return;
	}
	NegateCurrentAttack();
	brokenTimer_ = brokenHoldSec_;
	if (runner_.IsRunning())
	{
		// 秒が 0 以下のときは、旧実装と同じで通常ののけぞりにする
		const bool broken = stunSec > 0.0f ? runner_.RaiseEvent(BehaviorEvent::Parried, stunSec) : runner_.RaiseEvent(BehaviorEvent::Hurt);
		if (!broken)
		{
			return;
		}
		EnterState(GetGraphState());
	}
	else
	{
		EnterState(State::Hit);
		parryStunSec_ = (std::max)(stunSec, 0.0f);
	}
	// 崩れている間は色で分かるようにする（EnterState が戻した色を上書き）
	object_->SetColor(kParryBreakColor);
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

NoiseSoldier::State NoiseSoldier::GetGraphState() const
{
	const BehaviorNode* node = runner_.GetCurrentNode();
	if (!node)
	{
		return state_;
	}
	switch (node->type)
	{
	case BehaviorNodeType::Wait: return State::Idle;
	case BehaviorNodeType::Approach: return State::Chase;
	// 判定と隙は、旧実装と同じでどちらも Attack
	case BehaviorNodeType::Attack: return runner_.GetPhase() == BehaviorAttackPhase::Telegraph ? State::Telegraph : State::Attack;
	case BehaviorNodeType::HitStun: return State::Hit;
	case BehaviorNodeType::Die: return State::Dead;
	case BehaviorNodeType::Count: break;
	}
	return state_;
}

float NoiseSoldier::GetLungeSpeed(const NoiseSoldierTuning& tuning, float distance, const Vector3& direction, float dt) const
{
	const float speed = tuning.lungeDistance / (std::max)(tuning.attackActiveSec, kMinDuration);
	// 横や後ろへ抜けられていたら、ぶつからないのでそのまま踏み込む
	if (facing_.x * direction.x + facing_.z * direction.z <= 0.0f)
	{
		return speed;
	}
	const float room = (std::max)(distance - tuning.standDistance, 0.0f);
	return (std::min)(speed, room / (std::max)(dt, kMinDuration));
}

Vector3 NoiseSoldier::GetStepBackVelocity(const NoiseSoldierTuning& tuning, float distance, const Vector3& direction, float dt) const
{
	const float lack = (std::max)(tuning.standDistance - distance, 0.0f);
	return direction * -(std::min)(tuning.moveSpeed, lack / (std::max)(dt, kMinDuration));
}

// 見た目と判定は、下の旧実装（Update の switch）と同じ式。旧実装を消すまでは、片方を直したらもう片方も直す
Vector3 NoiseSoldier::UpdateByGraph(const NoiseSoldierTuning& tuning, const Vector3& playerPosition, float dt, float distance, const Vector3& direction)
{
	// 値は毎フレーム渡す。攻撃エディタやチュートリアルが途中で変えても、すぐ効く
	const std::array<float, kBehaviorParams.size()> params = { tuning.moveSpeed, tuning.detectRange, tuning.attackRange, tuning.hitStunSec, EffectLayers::GetInstance().GetDeathSec(tuning.deathDelaySec) };
	const std::array<BehaviorAttackTiming, kBehaviorAttacks.size()> attacks = { { { tuning.telegraphSec, tuning.attackActiveSec, tuning.attackRecoverySec } } };
	const BehaviorStep step = runner_.Update({ distance, params, attacks }, dt);

	// 切り替わる前のノードで、このフレームにすること
	Vector3 move = { 0.0f, 0.0f, 0.0f };
	switch (step.type)
	{
	case BehaviorNodeType::Approach:
		// 移るフレームは向くだけで進まない。予兆の向きはここで固定される
		FaceToward(direction);
		if (!step.nodeChanged)
		{
			move = direction * step.speed;
		}
		break;

	case BehaviorNodeType::Attack:
		if (step.phase == BehaviorAttackPhase::Telegraph)
		{
			const float t = std::clamp(timer_ / (std::max)(tuning.telegraphSec, kMinDuration), 0.0f, 1.0f);
			const float scale = 1.0f + tuning.telegraphScaleUp * t;
			object_->SetScale({ kSoldierScale.x * scale, kSoldierScale.y * scale, kSoldierScale.z * scale });
		}
		else if (step.phase == BehaviorAttackPhase::Strike)
		{
			move = facing_ * GetLungeSpeed(tuning, distance, direction, dt);
			Vector3 center;
			float radius = 0.0f;
			if (!attackHitChecked_ && GetAttackSphere(tuning, center, radius))
			{
				const float dx = playerPosition.x - center.x;
				const float dy = playerPosition.y - center.y;
				const float dz = playerPosition.z - center.z;
				if (std::sqrt(dx * dx + dy * dy + dz * dz) <= radius + kPlayerBodyRadius)
				{
					attackHitChecked_ = true;
					pendingPlayerHit_ = true;
					pendingHitDirection_ = direction;
				}
			}
		}
		else if (step.phase == BehaviorAttackPhase::Recovery)
		{
			move = GetStepBackVelocity(tuning, distance, direction, dt);
		}
		break;

	case BehaviorNodeType::Die:
		if (step.timerDone)
		{
			pendingShatter_ = true;
		}
		break;

	default:
		break;
	}

	// 切り替わりを、周りが見る状態へ反映する
	if (step.nodeChanged || step.strikeStarted)
	{
		EnterState(GetGraphState());
	}
	if (step.strikeStarted)
	{
		object_->SetScale({ kSoldierScale.x * (1.0f + tuning.telegraphScaleUp), kSoldierScale.y * (1.0f - tuning.telegraphScaleUp * 0.5f), kSoldierScale.z * (1.0f + tuning.telegraphScaleUp) });
	}
	return move;
}

void NoiseSoldier::Update(const NoiseSoldierTuning& tuning, const Vector3& playerPosition, float arenaLimit)
{
	UpdateState(tuning, playerPosition, arenaLimit);
	ApplyMotion(tuning);
}

void NoiseSoldier::SubmitShield(const Vector3& playerFeet) const
{
	const bool breaking = shieldBreakAge_ >= 0.0f && shieldBreakAge_ < EnemyShields::kBreakSec;
	if (state_ == State::Inactive || !object_ || (!breaking && !(shielded_ && IsAlive())))
	{
		return;
	}
	EnemyShieldLook look;
	look.center = object_->GetPosition();
	look.playerFeet = playerFeet;
	look.turn = motionClock_ * kShieldTurnSpeed;
	look.hitDirection = shieldHitDirection_;
	look.hitAge = shieldHitAge_;
	look.breakAge = breaking ? shieldBreakAge_ : -1.0f;
	EnemyShields::GetInstance().Submit(look);
}

void NoiseSoldier::ApplyMotion(const NoiseSoldierTuning& tuning)
{
	if (state_ == State::Inactive || !object_)
	{
		return;
	}
	motionClock_ += object_->GetDeltaTime();
	if (shieldHitAge_ >= 0.0f)
	{
		shieldHitAge_ += object_->GetDeltaTime();
	}
	// 砕けるのはパリィの演出（実時間）を待つので、敵の時計ではなく実時間で進める
	if (shieldBreakAge_ >= 0.0f)
	{
		shieldBreakAge_ += KCE::RealClock().GetDeltaTime();
	}
	if (state_ == State::Dead)
	{
		const float progress = std::clamp(timer_ / (std::max)(EffectLayers::GetInstance().GetDeathSec(tuning.deathDelaySec), kMinDuration), 0.0f, 1.0f);
		if (EffectLayers::GetInstance().IsEnabled())
		{
			ApplyImplode(progress);
		}
		else
		{
			ApplyCrumble(progress);
		}
		return;
	}
	EnemyMotion::Kind kind = EnemyMotion::Kind::Idle;
	float progress = 0.0f;
	switch (state_)
	{
	case State::Chase:
		kind = EnemyMotion::Kind::Walk;
		break;
	case State::Telegraph:
		kind = EnemyMotion::Kind::Windup;
		progress = std::clamp(timer_ / (std::max)(tuning.telegraphSec, kMinDuration), 0.0f, 1.0f);
		break;
	case State::Attack:
		kind = EnemyMotion::Kind::Strike;
		if (timer_ >= tuning.attackActiveSec)
		{
			kind = EnemyMotion::Kind::Recover;
			progress = std::clamp((timer_ - tuning.attackActiveSec) / (std::max)(tuning.attackRecoverySec, kMinDuration), 0.0f, 1.0f);
		}
		break;
	case State::Hit:
		kind = EnemyMotion::Kind::Stunned;
		break;
	default:
		break;
	}
	// 予兆の縮みで高さを合わせているときは、そのままにする
	const float height = state_ == State::Telegraph ? object_->GetPosition().y : kSoldierHeight;
	EnemyMotion::Apply(*object_, kind, motionClock_, timer_, progress, height, kSoldierScale, std::atan2(facing_.x, facing_.z), kNoiseSoldierPoses);
	if (kind == EnemyMotion::Kind::Windup)
	{
		// 溜めの形はモデル側が持つ。体ごと後ろへ倒すと寝そべって見えるので、傾けない
		Vector3 rotation = object_->GetRotation();
		rotation.x = 0.0f;
		object_->SetRotation(rotation);
	}
	recoil_.Apply(*object_, tuning.recoil, state_ == State::Telegraph || state_ == State::Attack);
	EnemyMotion::ApplyReactionPose(*object_, recoil_.GetPose(), kNoiseSoldierPoses);
}

void NoiseSoldier::ApplyImplode(float progress)
{
	// 斬られてふくらみ、最後に中心へ縮んで白熱する。はじける前の溜め
	const float swell = std::sin((std::min)(progress / kImplodeSwellEnd, 1.0f) * std::numbers::pi_v<float>) * kImplodeSwell;
	const float squeeze = std::clamp((progress - kImplodeSwellEnd) / (1.0f - kImplodeSwellEnd), 0.0f, 1.0f);
	const float size = (1.0f + swell) * (1.0f - kImplodeShrink * squeeze * squeeze);
	object_->SetScale(kSoldierScale * size);
	const Vector4 hot = { kImplodeColor.x, kImplodeColor.y, kImplodeColor.z, 1.0f };
	object_->SetColor(Lerp(kBaseColor, hot, squeeze * squeeze));
}

void NoiseSoldier::ApplyCrumble(float progress)
{
	// なめらかに縮めず、段で飛ばして映像が壊れたように見せる
	const int step = static_cast<int>(progress * static_cast<float>(kCrumbleSteps));
	if (step != crumbleStep_)
	{
		crumbleStep_ = step;
		pendingCrumble_ = true;
	}
	const float t = static_cast<float>(step) / static_cast<float>(kCrumbleSteps);
	const float shift = kCrumbleShift[step];
	const float shiftBack = kCrumbleShift[kCrumbleSteps - step];
	const float height = kSoldierScale.y * (1.0f - kCrumbleHeightLoss * t);
	object_->SetScale({ kSoldierScale.x * (1.0f + kCrumbleWiden * shift), height, kSoldierScale.z * (1.0f + kCrumbleWiden * shiftBack * t) });
	object_->SetRotation({ 0.0f, std::atan2(facing_.x, facing_.z) + kCrumbleTwist * shift, kCrumbleLean * shiftBack * t });
	// 足元は床に付けたまま
	Vector3 position = object_->GetPosition();
	position.y = height;
	object_->SetPosition(position);
}

void NoiseSoldier::UpdateState(const NoiseSoldierTuning& tuning, const Vector3& playerPosition, float arenaLimit)
{
	if (state_ == State::Inactive || !object_)
	{
		return;
	}
	const float dt = object_->GetDeltaTime();
	timer_ += dt;
	brokenTimer_ = (std::max)(brokenTimer_ - dt, 0.0f);

	// アリーナの外へ出ていたら戻す（ノックバック対策）
	Vector3 pos = object_->GetPosition();
	pos.x = std::clamp(pos.x, -arenaLimit, arenaLimit);
	pos.z = std::clamp(pos.z, -arenaLimit, arenaLimit);
	object_->SetPosition(pos);

	// プレイヤーへの向きと距離（水平）
	Vector3 toPlayer = { playerPosition.x - pos.x, 0.0f, playerPosition.z - pos.z };
	const float distance = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
	const Vector3 direction = distance > kDirectionEpsilon ? Vector3{ toPlayer.x / distance, 0.0f, toPlayer.z / distance } : facing_;

	if (runner_.IsRunning())
	{
		const Vector3 graphMove = UpdateByGraph(tuning, playerPosition, dt, distance, direction);
		if (physics_)
		{
			physics_->SetMovementVelocity(graphMove);
		}
		return;
	}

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
		if (pacer_ && distance <= tuning.waitDistance && !pacer_->CanStart(tuning.telegraphSec))
		{
			// 順番待ち。間合いを保ちながら横へ回って、棒立ちにしない
			const Vector3 side = { direction.z * strafeSign_, 0.0f, -direction.x * strafeSign_ };
			const float pull = std::clamp(distance - tuning.waitDistance, -1.0f, 1.0f);
			move = side * tuning.waitStrafeSpeed + direction * (pull * tuning.moveSpeed);
		}
		else if (distance <= tuning.attackRange)
		{
			if (pacer_)
			{
				pacer_->Start(tuning.telegraphSec);
			}
			// 向きはここで固定する。予兆のあいだに動けば避けられる
			EnterState(State::Telegraph);
		}
		else
		{
			move = direction * tuning.moveSpeed;
		}
		break;

	case State::Telegraph:
	{
		// 色は基本→予兆色へ、大きさは膨らむ。t=1 で殴りへ
		const float t = std::clamp(timer_ / (std::max)(tuning.telegraphSec, kMinDuration), 0.0f, 1.0f);
		const float scale = 1.0f + tuning.telegraphScaleUp * t;
		object_->SetScale({ kSoldierScale.x * scale, kSoldierScale.y * scale, kSoldierScale.z * scale });
		if (t >= 1.0f)
		{
			EnterState(State::Attack);
			object_->SetScale({ kSoldierScale.x * (1.0f + tuning.telegraphScaleUp), kSoldierScale.y * (1.0f - tuning.telegraphScaleUp * 0.5f), kSoldierScale.z * (1.0f + tuning.telegraphScaleUp) });
		}
		break;
	}

	case State::Attack:
	{
		if (timer_ < tuning.attackActiveSec)
		{
			// 判定が出ている間だけ前へ出る。判定は1回だけ調べる（多段ヒットしない）
			move = facing_ * GetLungeSpeed(tuning, distance, direction, dt);
			Vector3 center;
			float radius = 0.0f;
			if (!attackHitChecked_ && GetAttackSphere(tuning, center, radius))
			{
				const float dx = playerPosition.x - center.x;
				const float dy = playerPosition.y - center.y;
				const float dz = playerPosition.z - center.z;
				if (std::sqrt(dx * dx + dy * dy + dz * dz) <= radius + kPlayerBodyRadius)
				{
					attackHitChecked_ = true;
					pendingPlayerHit_ = true;
					pendingHitDirection_ = direction;
				}
			}
		}
		else if (timer_ >= tuning.attackActiveSec + tuning.attackRecoverySec)
		{
			EnterState(State::Chase);
		}
		else
		{
			move = GetStepBackVelocity(tuning, distance, direction, dt);
		}
		break;
	}

	case State::Hit:
		if (timer_ >= (parryStunSec_ > 0.0f ? parryStunSec_ : tuning.hitStunSec))
		{
			parryStunSec_ = 0.0f;
			EnterState(State::Chase);
		}
		break;

	case State::Dead:
		if (timer_ >= EffectLayers::GetInstance().GetDeathSec(tuning.deathDelaySec) && !pendingShatter_)
		{
			pendingShatter_ = true;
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

bool NoiseSoldier::ConsumePlayerHit(Vector3& outDirection)
{
	if (!pendingPlayerHit_)
	{
		return false;
	}
	pendingPlayerHit_ = false;
	outDirection = pendingHitDirection_;
	return true;
}

bool NoiseSoldier::ConsumeShatter(Vector3& outPosition)
{
	if (!pendingShatter_)
	{
		return false;
	}
	pendingShatter_ = false;
	outPosition = GetPosition();
	return true;
}

bool NoiseSoldier::ConsumeCrumble(Vector3& outPosition)
{
	if (!pendingCrumble_)
	{
		return false;
	}
	pendingCrumble_ = false;
	outPosition = GetPosition();
	outPosition.y *= 2.0f;
	return true;
}

const char* NoiseSoldier::GetStateName() const
{
	switch (state_)
	{
	case State::Inactive: return "Inactive";
	case State::Idle: return "Idle";
	case State::Chase: return "Chase";
	case State::Telegraph: return "Telegraph";
	case State::Attack: return "Attack";
	case State::Hit: return "Hit";
	case State::Dead: return "Dead";
	}
	return "?";
}

// ------------------------------------------------------------
// NoiseSoldierField
// ------------------------------------------------------------
void NoiseSoldierField::Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, float arenaLimit)
{
	feedback_ = feedback;
	arenaLimit_ = arenaLimit;
	tuning_.Load(kTuningPath);
	// 旧実装で動かすときも読んでおく（ImGui ですぐ切り替えられるように）
	behaviorGraph_.Load(kBehaviorPath, { kBehaviorParams, kBehaviorAttacks });
	for (size_t i = 0; i < soldiers_.size(); ++i)
	{
		soldiers_[i].Create(manager, i);
	}
	for (size_t i = 0; i < debris_.size(); ++i)
	{
		Debris& d = debris_[i];
		d.object = manager->CreateGameObject("NoiseDebris_" + std::to_string(i));
		LoadPump::Tick();
		if (d.object)
		{
			d.object->SetClock(GameClockNames::kEnemy);
			d.strip = i % kDebrisShardEvery != 0;
			if (!d.strip)
			{
				ApplyModel(*d.object, kDebrisShardModel);
			}
			d.object->SetPosition(kDebrisHiddenPosition);
			d.object->SetVisible(false);
		}
	}
}

void NoiseSoldierField::SetPacer(MeleePacer* pacer)
{
	pacer_ = pacer;
	if (pacer_)
	{
		pacer_->Reset();
	}
	for (size_t i = 0; i < soldiers_.size(); ++i)
	{
		// 枠ごとに回る向きを変えて、挟むように散らす
		soldiers_[i].SetPacer(pacer, i % 2 == 0 ? 1.0f : -1.0f);
	}
}

void NoiseSoldierField::Finalize()
{
	pacer_ = nullptr;
	// GameObject はマネージャーが片付ける。枠の中の参照だけ捨てる
	soldiers_ = {};
	debris_ = {};
	feedback_ = nullptr;
	playerHitCount_ = 0;
}

bool NoiseSoldierField::Spawn(const Vector3& position)
{
	const float limit = arenaLimit_ - kSpawnMargin;
	for (NoiseSoldier& s : soldiers_)
	{
		if (!s.IsActive() && s.GetGameObject())
		{
			s.Spawn(tuning_, { std::clamp(position.x, -limit, limit), 0.0f, std::clamp(position.z, -limit, limit) }, tuning_.useBehaviorGraph && behaviorGraph_.IsValid() ? &behaviorGraph_ : nullptr);
			if (shieldEvery_ > 0 && ++spawnCount_ % shieldEvery_ == 0)
			{
				s.RaiseShield();
			}
			return true;
		}
	}
	return false;
}

void NoiseSoldierField::ClearAll()
{
	for (NoiseSoldier& s : soldiers_)
	{
		if (s.IsActive() && feedback_)
		{
			s.Despawn(*feedback_);
		}
	}
	for (Debris& d : debris_)
	{
		if (d.active && d.object)
		{
			d.object->SetVisible(false);
			d.object->SetPosition(kDebrisHiddenPosition);
		}
		d.active = false;
	}
}

size_t NoiseSoldierField::GetAliveCount() const
{
	return static_cast<size_t>(std::count_if(soldiers_.begin(), soldiers_.end(), [](const NoiseSoldier& s) { return s.IsAlive(); }));
}

void NoiseSoldierField::GetPlayerHit(size_t i, size_t& outSoldierIndex, Vector3& outDirection) const
{
	outSoldierIndex = hitSoldier_[i];
	outDirection = hitDirection_[i];
}

void NoiseSoldierField::DrawShields() const
{
	EnemyShields::GetInstance().Begin();
	for (const NoiseSoldier& soldier : soldiers_)
	{
		soldier.SubmitShield(playerFeet_);
	}
}

void NoiseSoldierField::Update(const Vector3& playerPosition)
{
	playerHitCount_ = 0;
	playerFeet_ = playerPosition;
	// 破片の枠は敵の時計で、ヒットストップで個別に止まらないので、時間を測るのに使う
	if (pacer_ && debris_[0].object)
	{
		pacer_->Update(debris_[0].object->GetDeltaTime(), tuning_.meleeStartGapSec, tuning_.meleeImpactGapSec);
	}
	for (size_t i = 0; i < soldiers_.size(); ++i)
	{
		NoiseSoldier& s = soldiers_[i];
		s.Update(tuning_, playerPosition, arenaLimit_);

		Vector3 direction;
		if (s.ConsumePlayerHit(direction))
		{
			hitSoldier_[playerHitCount_] = i;
			hitDirection_[playerHitCount_] = direction;
			++playerHitCount_;
		}
		Vector3 crumblePosition;
		if (s.ConsumeCrumble(crumblePosition))
		{
			SpawnDebris(crumblePosition, kCrumbleDebrisCount, 0.0f);
		}
		Vector3 shatterPosition;
		if (s.ConsumeShatter(shatterPosition))
		{
			// 体は床まで縮んでいるので、立っていた高さに戻して散らす
			shatterPosition.y = kSoldierHeight;
			const bool layered = EffectLayers::GetInstance().IsEnabled();
			if (layered)
			{
				const Vector4 color = NoiseSoldier::GetBaseColor();
				EffectLayers::GetInstance().PlayDeath(shatterPosition, { color.x, color.y, color.z });
			}
			else
			{
				SpawnDebris(shatterPosition, tuning_.debrisCount, kShatterSpreadY);
				PlayEffect("enemy_death", shatterPosition);
			}
			if (feedback_)
			{
				if (!layered)
				{
					feedback_->Burst(shatterPosition, kDeathBurstSize);
				}
				s.Despawn(*feedback_);
			}
		}
	}
	UpdateDebris();
}

void NoiseSoldierField::SpawnDebris(const Vector3& position, int count, float spreadY)
{
	const Vector4 base = NoiseSoldier::GetBaseColor();
	const Vector4 color = { base.x * kDebrisBrighten, base.y * kDebrisBrighten, base.z * kDebrisBrighten, 1.0f };
	int remaining = count;
	for (Debris& d : debris_)
	{
		if (remaining <= 0)
		{
			break;
		}
		if (d.active || !d.object)
		{
			continue;
		}
		const float angle = Rand01(debrisSeed_) * 6.2831853f;
		const float outSpeed = RandRange(debrisSeed_, kDebrisOutSpeedMin, kDebrisOutSpeedMax) * (d.strip ? kDebrisStripOutScale : 1.0f);
		d.velocity = { std::cos(angle) * outSpeed, RandRange(debrisSeed_, kDebrisUpSpeedMin, kDebrisUpSpeedMax), std::sin(angle) * outSpeed };
		d.spin = { RandRange(debrisSeed_, -kDebrisSpinMax, kDebrisSpinMax), RandRange(debrisSeed_, -kDebrisSpinMax, kDebrisSpinMax), RandRange(debrisSeed_, -kDebrisSpinMax, kDebrisSpinMax) };
		if (d.strip)
		{
			// 帯は水平のまま流す
			d.velocity.y *= kDebrisStripUpScale;
			d.spin = { 0.0f, 0.0f, 0.0f };
		}
		d.rotation = d.spin;
		const float size = RandRange(debrisSeed_, kDebrisMinSize, kDebrisMaxSize);
		d.scale = (d.strip ? kDebrisStripRatio : kDebrisShardRatio) * size;
		d.lifeMax = RandRange(debrisSeed_, kDebrisMinLife, kDebrisMaxLife);
		d.life = 0.0f;
		d.active = true;
		d.object->SetPosition(position + Vector3{ RandRange(debrisSeed_, -kDebrisSpreadXZ, kDebrisSpreadXZ), RandRange(debrisSeed_, -spreadY, spreadY), RandRange(debrisSeed_, -kDebrisSpreadXZ, kDebrisSpreadXZ) });
		d.object->SetRotation(d.rotation);
		d.object->SetScale(d.scale);
		d.object->SetColor(color);
		d.object->SetVisible(true);
		--remaining;
	}
}

void NoiseSoldierField::UpdateDebris()
{
	for (Debris& d : debris_)
	{
		if (!d.active || !d.object)
		{
			continue;
		}
		const float dt = d.object->GetDeltaTime();
		d.life += dt;
		if (d.life >= d.lifeMax)
		{
			d.active = false;
			d.object->SetVisible(false);
			d.object->SetPosition(kDebrisHiddenPosition);
			continue;
		}
		d.velocity.y += (d.strip ? kDebrisStripLift : -kDebrisGravity) * dt;
		Vector3 pos = d.object->GetPosition() + d.velocity * dt;
		if (pos.y < d.scale.y)
		{
			// 床で跳ねる
			pos.y = d.scale.y;
			d.velocity.y = -d.velocity.y * kDebrisBounce;
			d.velocity.x *= kDebrisGroundFriction;
			d.velocity.z *= kDebrisGroundFriction;
		}
		d.object->SetPosition(pos);
		d.rotation += d.spin * dt;
		d.object->SetRotation(d.rotation);

		// 寿命の終わり際に縮む
		const float shrinkStart = d.lifeMax * (1.0f - kDebrisShrinkRatio);
		const float k = d.life > shrinkStart ? 1.0f - (d.life - shrinkStart) / (d.lifeMax - shrinkStart) : 1.0f;
		const float s = (std::max)(k, 0.0f);
		// 帯は細さを保って、長さだけ縮める
		d.object->SetScale({ d.scale.x * s, d.strip ? d.scale.y : d.scale.y * s, d.scale.z * s });
	}
}

void NoiseSoldierField::ReloadBehaviorGraph()
{
	for (NoiseSoldier& s : soldiers_)
	{
		if (s.GetBehaviorRunner().IsRunning() && feedback_)
		{
			s.Despawn(*feedback_);
		}
	}
	behaviorGraph_.Load(kBehaviorPath, { kBehaviorParams, kBehaviorAttacks });
}

void NoiseSoldierField::DrawBehaviorImGui()
{
#ifdef USE_IMGUI
	ImGui::Checkbox("グラフで動かす（次に出す敵から。保存は「ノイズ兵の調整値」の Save）", &tuning_.useBehaviorGraph);
	BehaviorDebugUi::DrawGraphStatus(behaviorGraph_);
	if (ImGui::Button("JSON を読み直す（グラフの敵は消える）"))
	{
		ReloadBehaviorGraph();
	}
	for (size_t i = 0; i < soldiers_.size(); ++i)
	{
		if (soldiers_[i].IsActive())
		{
			BehaviorDebugUi::DrawRunner("敵", static_cast<int>(i), soldiers_[i].GetBehaviorRunner());
		}
	}
#endif
}

void NoiseSoldierField::DrawCue(const AttackCue& cue) const
{
	if (!cue.GetTuning().enabled)
	{
		return;
	}
	for (const NoiseSoldier& s : soldiers_)
	{
		// 避けられた・パリィされた殴りは GetThreat が false を返すので、出ない
		float timeToHit = 0.0f;
		Vector3 center;
		float radius = 0.0f;
		if (!s.IsAttacking() || !s.GetThreat(tuning_, timeToHit, center, radius) || timeToHit <= 0.0f)
		{
			continue;
		}
		const Vector3 floorCenter = { center.x, 0.0f, center.z };
		const float progress = 1.0f - timeToHit / (std::max)(tuning_.telegraphSec, kMinDuration);
		cue.DrawCircleArea(floorCenter, radius, progress, true);
		const Vector3 pos = s.GetPosition();
		cue.DrawSignal(&s, { pos.x, 0.0f, pos.z }, floorCenter, radius, timeToHit, true);
	}
}

void NoiseSoldierField::DrawDebug() const
{
	// 予兆は薄い赤、殴りは明るい黄
	constexpr Vector4 kTelegraphLine = { 1.0f, 0.2f, 0.1f, 1.0f };
	constexpr Vector4 kAttackLine = { 2.0f, 1.8f, 0.4f, 1.0f };
	for (const NoiseSoldier& s : soldiers_)
	{
		Vector3 center;
		float radius = 0.0f;
		if (s.GetAttackSphere(tuning_, center, radius))
		{
			CombatDebug::DrawWireSphere(center, radius, s.GetState() == NoiseSoldier::State::Attack ? kAttackLine : kTelegraphLine);
		}
	}
}
