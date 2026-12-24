#include "Boss.h"
#include "EnemyModel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "CombatDebugDraw.h"
#include "feedback/AttackCue.h"
#include "feedback/GameClockNames.h"
#include "feedback/HitFeedbackPlayer.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/manager/GameObjectManager.h"
#include "manager/graphics/LineManager.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 体（仮のキューブ。通常の敵より大きい）。scale は半分の大きさ。足元が y=0 になるように置く
constexpr Vector3 kBodyScale = { 1.4f, 1.8f, 1.4f };
// 体の傾き（ラジアン）。溜め・叩き込み・崩れ
// 構えの傾き（正で前のめり）。突進は低く前へ、叩きつけと波は反り返る
constexpr float kRushWindupLean = 0.42f;
constexpr float kSlamWindupLean = -0.3f;
constexpr float kComboWindupLean = -0.12f;
constexpr float kWaveWindupLean = -0.34f;
// 構えの形へ入り切るまでの割合（予兆の長さに対して）。早めに形を決めて、残りは止めて見せる
constexpr float kPoseSettleRatio = 0.35f;
// 打った直後に、打ち終わりのポーズを見せる秒。連撃はこの後また構えに戻る
constexpr float kStrikePoseSec = 0.24f;
// 合図の光を出す高さ（体の中心から。m）と、光の大きさの倍率
constexpr float kCueLift = 0.5f;
constexpr float kCueScale = 2.1f;
constexpr float kBossStrikeLean = 0.35f;
constexpr float kBossDownLean = 0.55f;
// 色。フェーズ1は紫、フェーズ2は赤み。破片など、体の外の演出もこれに合わせる
constexpr Vector4 kPhase1Color = { 0.55f, 0.1f, 0.9f, 1.0f };
constexpr Vector4 kPhase2Color = { 0.95f, 0.08f, 0.3f, 1.0f };
// 体に掛ける色。モデルが自分の色を持つので薄く染めるだけ。残りは HDR で光らせる
constexpr Vector4 kPhase1Tint = { 1.0f, 0.95f, 1.1f, 1.0f };
// 素材が紫で照明も紫に寄るので、青はほぼ残さない（赤紫に見える）。緑を上げると角が金色になり、パリィの合図と紛れる
constexpr Vector4 kPhase2Tint = { 3.4f, 0.45f, 0.06f, 1.0f };
// 被弾の光の色味。素材の紫が勝って色が飛ばないように、今の色へ寄せる
constexpr Vector3 kFlashTintPhase2 = { 2.0f, 1.3f, 0.25f };
constexpr Vector3 kFlashTintDown = { 0.5f, 2.0f, 1.0f };
// 口の奥と目の光。隙とダウンの間は消えかけて、叩けることを見せる
constexpr Vector4 kMawPhase1Color = { 3.6f, 0.1f, 1.9f, 1.0f };
constexpr Vector4 kMawPhase2Color = { 5.0f, 0.9f, 0.08f, 1.0f };
constexpr float kMawWeakRatio = 0.12f;
// 体の色はフェーズとダウンだけで決める（通常は紫、第2形態は赤、ダウンは青）。
// 攻撃と隙とちらつきは、色味を変えずに明るさだけで見せる
constexpr float kAttackBrighten = 1.8f;
constexpr float kRecoverDim = 0.7f;
constexpr float kFlickerBrighten = 1.35f;
// ダウン中の青（明暗の2色を点滅）と、復帰の予兆で混ぜる明るい青
constexpr Vector4 kDownColorA = { 0.12f, 2.6f, 2.6f, 1.0f };
constexpr Vector4 kDownColorB = { 0.08f, 1.5f, 1.6f, 1.0f };
constexpr Vector4 kRiseColor = { 0.4f, 5.0f, 4.6f, 1.0f };
constexpr Vector4 kShiftFlashColor = { 6.0f, 0.9f, 0.1f, 1.0f };
constexpr Vector4 kDefeatedColor = { 4.0f, 4.0f, 4.5f, 1.0f };
// ノックバックの減り方（1フレームあたりの残り率）。重いボスなので強めに止める
constexpr float kAirResistance = 0.85f;
// プレイヤーの体の半径（m）
constexpr float kPlayerBodyRadius = 0.5f;
constexpr float kDirectionEpsilon = 0.001f;
constexpr float kMinDuration = 1e-4f;
constexpr float kMinScale = 0.1f;
// 地面の線を少し浮かせる（Z ファイト防止）
constexpr float kLineLift = 0.03f;
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;

// Idle の動き。下がるときと横歩きは、寄るときより遅い
constexpr float kBackoffRatio = 0.6f;
constexpr float kStrafeRatio = 0.5f;
// 連続攻撃: 次の打撃のこの秒数前から向きを固定する。踏み込みは打撃の中心がこの割合より近ければ止める
constexpr float kComboAimLockSec = 0.15f;
constexpr float kComboLungeStopRatio = 0.6f;
// 判定が過ぎたあとも、脅威として返す秒数（ジャスト回避・パリィの「後ろ側の窓」を拾うため）
constexpr float kThreatLingerSec = 0.2f;
// 予兆の変形。種類ごとの最大の量
constexpr float kRushWiden = 0.25f;
constexpr float kRushShrink = 0.3f;
// これ以上飛ぶと、顔と合図の光が画面上の体力バーに隠れる
constexpr float kSlamRise = 0.9f;
constexpr float kSlamStretch = 0.15f;
constexpr float kComboShakeAmp = 0.1f;
constexpr float kComboShakeHz = 50.0f;
constexpr float kWaveWiden = 0.15f;
// 判定中の見た目
constexpr Vector3 kRushScaleRatio = { 0.7f, 0.7f, 1.8f };
constexpr Vector3 kSlamScaleRatio = { 1.3f, 0.7f, 1.3f };
constexpr float kStrikePulseSec = 0.18f;
constexpr float kStrikePulseStretch = 0.8f;
// ダウン中の形（潰れて広がる）と、点滅の速さ
constexpr Vector3 kDownScaleRatio = { 1.25f, 0.55f, 1.25f };
constexpr float kDownBlinkHz = 8.0f;
constexpr float kRiseBlinkHz = 22.0f;
constexpr float kRiseShakeAmp = 0.05f;
// 移行の脈動
constexpr float kShiftPulse = 0.25f;
constexpr float kShiftPulseHz = 6.0f;
// 待機の揺れ
constexpr float kIdleBobAmp = 0.03f;
constexpr float kIdleBobHz = 6.0f;
// 撃破待ちの震え
constexpr float kDefeatedShakeAmp = 0.06f;
constexpr float kDefeatedShakeHz = 60.0f;

// バグの見た目: ずれ・ちらつきを更新する頻度（回/秒）、パーツのずれの量（親の単位）、ちらつく確率
constexpr float kGlitchHz = 14.0f;
constexpr float kPartJitter = 0.05f;
constexpr float kPartVanishChance = 0.08f;
constexpr float kFlickerChancePhase1 = 0.10f;
constexpr float kFlickerChancePhase2 = 0.20f;
constexpr float kGlitchIntensityPhase2 = 1.8f;
constexpr float kFlickerBodyWiden = 0.06f;
// 背中で回るコマの輪（親の単位。前が +Z）。体の後ろに置いて、自機と予兆を隠さない
constexpr Vector3 kRingCenter = { 0.0f, 0.22f, -0.75f };
constexpr float kRingRadiusX = 1.28f;
constexpr float kRingRadiusY = 1.0f;
constexpr Vector3 kFrameScale = { 0.31f, 0.24f, 0.31f };
// 輪の回る速さ（ラジアン毎秒）。フェーズ2は巻きが速い
constexpr float kRingSpeedPhase1 = 0.35f;
constexpr float kRingSpeedPhase2 = 1.1f;
constexpr Vector4 kPartColorA = { 0.9f, 0.4f, 2.2f, 1.0f };
constexpr Vector4 kPartColorB = { 1.4f, 0.6f, 2.0f, 1.0f };
constexpr Vector4 kPartColorDown = { 0.3f, 1.3f, 2.6f, 1.0f };
constexpr Vector4 kPartColorPhase2 = { 2.6f, 0.6f, 0.35f, 1.0f };

// 波（地面を走る板）
constexpr float kWaveHeight = 0.45f;
constexpr float kWaveHalfHeight = 0.35f;
constexpr float kWaveHalfLength = 0.7f;
constexpr Vector3 kHiddenPosition = { 0.0f, -100.0f, 0.0f };

constexpr int kCircleSegments = 40;
constexpr float kDownRingExtra = 1.2f;
constexpr Vector4 kDownRingColor = { 1.0f, 2.4f, 3.2f, 1.0f };
constexpr Vector4 kRiseRingColor = { 4.0f, 1.6f, 0.4f, 1.0f };
constexpr Vector4 kHitboxColor = { 2.0f, 1.8f, 0.4f, 1.0f };

// 技の構えのポーズ（体と口）。並びは BossAttackType と同じ
struct BossPose
{
	const char* body;
	const char* maw;
};
constexpr BossPose kBasePose = { "enemy/boss", "enemy/boss_maw" };
constexpr BossPose kStrikePose = { "enemy/boss_strike", "enemy/boss_maw_strike" };

BossPose GetWindupPose(BossAttackType type)
{
	switch (type)
	{
	case BossAttackType::Rush: return { "enemy/boss_rush", "enemy/boss_maw_rush" };
	case BossAttackType::Slam: return { "enemy/boss_slam", "enemy/boss_maw_slam" };
	case BossAttackType::Combo: return { "enemy/boss_combo", "enemy/boss_maw_combo" };
	case BossAttackType::Wave: return { "enemy/boss_wave", "enemy/boss_maw_wave" };
	}
	return kBasePose;
}

float GetWindupLean(BossAttackType type)
{
	switch (type)
	{
	case BossAttackType::Rush: return kRushWindupLean;
	case BossAttackType::Slam: return kSlamWindupLean;
	case BossAttackType::Combo: return kComboWindupLean;
	case BossAttackType::Wave: return kWaveWindupLean;
	}
	return 0.0f;
}

Vector4 Lerp(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

Vector4 Scale(const Vector4& c, float k)
{
	return { c.x * k, c.y * k, c.z * k, c.w };
}

// 整数から 0〜1 を作るハッシュ（ずれ・ちらつきを毎回同じ並びで再現するため）
float Hash01(unsigned int value)
{
	value ^= value >> 16;
	value *= 0x7feb352du;
	value ^= value >> 15;
	value *= 0x846ca68bu;
	value ^= value >> 16;
	return static_cast<float>(value & 0xFFFFu) / 65535.0f;
}

// 地面（XZ 平面）に円を線で描く
void DrawCircleXZ(const Vector3& center, float radius, const Vector4& color)
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float step = kTwoPi / static_cast<float>(kCircleSegments);
	for (int i = 0; i < kCircleSegments; ++i)
	{
		const float a0 = step * static_cast<float>(i);
		const float a1 = step * static_cast<float>(i + 1);
		lines->DrawLine({ center.x + std::cos(a0) * radius, kLineLift, center.z + std::sin(a0) * radius },
			{ center.x + std::cos(a1) * radius, kLineLift, center.z + std::sin(a1) * radius }, color);
	}
}

// 水平のベクトルを Y 軸まわりに回す
Vector3 RotateY(const Vector3& v, float radians)
{
	const float c = std::cos(radians);
	const float s = std::sin(radians);
	return { v.x * c + v.z * s, 0.0f, -v.x * s + v.z * c };
}

float DistanceXZ(const Vector3& a, const Vector3& b)
{
	const float dx = a.x - b.x;
	const float dz = a.z - b.z;
	return std::sqrt(dx * dx + dz * dz);
}
} // namespace

// ------------------------------------------------------------
// 生成・出し入れ
// ------------------------------------------------------------
void Boss::Create(KCE::GameObjectManager* manager, const BossTuning* tuning, const BossAttackTable* table)
{
	tuning_ = tuning;
	table_ = table;
	object_ = manager->CreateGameObject("Boss");
	if (!object_)
	{
		return;
	}
	object_->SetClock(GameClockNames::kEnemy);
	ApplyEnemyModel(*object_, "boss");
	object_->SetScale(kBodyScale);
	object_->SetColor(kPhase1Tint);
	physics_ = object_->AddComponent<KCE::GameObjectComponent::PhysicsComponent>();
	if (physics_)
	{
		physics_->SetUseGravity(false);
		physics_->SetExternalAirResistance(kAirResistance);
	}

	// 口の奥と目。体の色の演出に埋もれないように、別に光らせる
	maw_ = manager->CreateChild(object_, "BossMaw");
	if (maw_)
	{
		ApplyEnemyModel(*maw_, "boss_maw");
		maw_->GetRenderable3d()->SetEnableLighting(false);
		maw_->SetColor(kMawPhase1Color);
		maw_->SetVisible(false);
	}

	// 背中のコマ。本体の子（時計も本体に従う）
	for (size_t i = 0; i < parts_.size(); ++i)
	{
		parts_[i].object = manager->CreateChild(object_, "BossPart_" + std::to_string(i));
		if (parts_[i].object)
		{
			ApplyEnemyModel(*parts_[i].object, "boss_frame");
			parts_[i].object->SetPosition(kRingCenter);
			parts_[i].object->SetScale(kFrameScale);
			parts_[i].object->SetColor(kPartColorA);
			parts_[i].object->SetVisible(false);
		}
	}

	// 波の枠。固定数を使い回す
	for (size_t i = 0; i < waves_.size(); ++i)
	{
		Wave& w = waves_[i];
		w.object = manager->CreateGameObject("BossWave_" + std::to_string(i));
		if (w.object)
		{
			w.object->SetClock(GameClockNames::kEnemy);
			w.object->SetPosition(kHiddenPosition);
			w.object->SetVisible(false);
		}
	}

	// 空き枠は隠して、更新も止める
	object_->SetVisible(false);
	object_->SetUpdateEnabled(false);
	state_ = State::Inactive;
}

void Boss::Spawn(const Vector3& position)
{
	if (!object_ || !tuning_)
	{
		return;
	}
	object_->SetPosition({ position.x, kBodyScale.y, position.z });
	object_->SetRotation({ 0.0f, 0.0f, 0.0f });
	object_->SetScale(kBodyScale);
	object_->SetColor(kPhase1Tint);
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
	for (Wave& w : waves_)
	{
		DeactivateWave(w);
	}
	hp_ = tuning_->maxHp;
	stagger_ = 0.0f;
	sinceStaggerGain_ = 0.0f;
	phase2_ = false;
	phaseShiftDone_ = false;
	facing_ = { 0.0f, 0.0f, -1.0f };
	currentAttack_ = -1;
	lastAttack_ = -1;
	pendingHitCount_ = 0;
	pendingPhaseShift_ = false;
	pendingDown_ = false;
	glitchClock_ = 0.0f;
	recoil_.Reset();
	for (Part& p : parts_)
	{
		if (p.object)
		{
			p.object->SetVisible(true);
		}
	}
	if (maw_)
	{
		maw_->SetVisible(true);
	}
	object_->SetVisible(true);
	object_->SetUpdateEnabled(true);
	EnterIdle();
}

void Boss::HideBody()
{
	if (!object_)
	{
		return;
	}
	object_->SetVisible(false);
	if (maw_)
	{
		maw_->SetVisible(false);
	}
	for (Part& p : parts_)
	{
		if (p.object)
		{
			p.object->SetVisible(false);
		}
	}
	for (Wave& w : waves_)
	{
		DeactivateWave(w);
	}
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void Boss::Despawn(HitFeedbackPlayer& feedback)
{
	if (!object_)
	{
		return;
	}
	// 隠す前にフラッシュを止める（保持ポインタを残さない）
	feedback.CancelTarget(object_);
	HideBody();
	object_->SetUpdateEnabled(false);
	pendingHitCount_ = 0;
	state_ = State::Inactive;
}

void Boss::DeactivateWave(Wave& wave)
{
	wave.active = false;
	if (wave.object)
	{
		wave.object->SetVisible(false);
		wave.object->SetPosition(kHiddenPosition);
	}
}

Vector3 Boss::GetPosition() const
{
	return object_ ? object_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
}

Vector4 Boss::GetPhaseColor() const
{
	return phase2_ ? kPhase2Color : kPhase1Color;
}

float Boss::Rand01()
{
	constexpr unsigned int kMul = 1664525u;
	constexpr unsigned int kAdd = 1013904223u;
	constexpr float kToUnit = 1.0f / 4294967296.0f;
	seed_ = seed_ * kMul + kAdd;
	return static_cast<float>(seed_) * kToUnit;
}

bool Boss::IsRiseWarning() const
{
	return state_ == State::Down && tuning_ && timer_ >= tuning_->downSec - tuning_->riseWarnSec;
}

const BossAttackDef* Boss::GetCurrentAttack() const
{
	if ((state_ != State::Telegraph && state_ != State::Attack) || !table_ || currentAttack_ < 0 || static_cast<size_t>(currentAttack_) >= table_->GetCount())
	{
		return nullptr;
	}
	return &table_->Get(static_cast<size_t>(currentAttack_));
}

float Boss::TelegraphProgress() const
{
	const BossAttackDef* def = GetCurrentAttack();
	if (state_ != State::Telegraph || !def)
	{
		return 0.0f;
	}
	return std::clamp(timer_ / (std::max)(def->telegraphSec, kMinDuration), 0.0f, 1.0f);
}

// ------------------------------------------------------------
// 状態の入り口
// ------------------------------------------------------------
void Boss::FaceToward(const Vector3& direction)
{
	facing_ = direction;
	object_->SetRotation({ 0.0f, std::atan2(direction.x, direction.z), 0.0f });
}

void Boss::EnterIdle()
{
	state_ = State::Idle;
	timer_ = 0.0f;
	currentAttack_ = -1;
	parryBroken_ = false;
	const float lo = (std::min)(tuning_->idleSecMin, tuning_->idleSecMax);
	const float hi = (std::max)(tuning_->idleSecMin, tuning_->idleSecMax);
	idleWaitSec_ = lo + (hi - lo) * Rand01();
	strafeSign_ = Rand01() < 0.5f ? -1.0f : 1.0f;
}

void Boss::EnterTelegraph(size_t attackIndex)
{
	if (!table_ || attackIndex >= table_->GetCount())
	{
		EnterIdle();
		return;
	}
	state_ = State::Telegraph;
	timer_ = 0.0f;
	currentAttack_ = static_cast<int>(attackIndex);
	lastAttack_ = currentAttack_;
	strikePassed_.fill(false);
	strikeNegated_.fill(false);
	sinceStrike_ = 1000.0f;
	parryBroken_ = false;
}

void Boss::EnterAttack()
{
	state_ = State::Attack;
	timer_ = 0.0f;
	rushStart_ = object_->GetPosition();
	sinceStrike_ = 1000.0f;
	const BossAttackDef* def = GetCurrentAttack();
	if (def && def->type == BossAttackType::Wave)
	{
		LaunchWaves(*def);
	}
}

void Boss::EnterRecover(float recoverSec, bool parryBroken)
{
	state_ = State::Recover;
	timer_ = 0.0f;
	recoverSec_ = (std::max)(recoverSec, 0.0f);
	parryBroken_ = parryBroken;
}

void Boss::CancelAttackState()
{
	strikeNegated_.fill(true);
	for (Wave& w : waves_)
	{
		DeactivateWave(w);
	}
	pendingHitCount_ = 0;
}

void Boss::EnterDown()
{
	if (state_ == State::Inactive || state_ == State::Defeated || state_ == State::Down || state_ == State::PhaseShift)
	{
		return;
	}
	CancelAttackState();
	state_ = State::Down;
	timer_ = 0.0f;
	stagger_ = 0.0f;
	pendingDown_ = true;
}

void Boss::EnterPhaseShift()
{
	if (state_ == State::Inactive || state_ == State::Defeated || state_ == State::PhaseShift)
	{
		return;
	}
	CancelAttackState();
	state_ = State::PhaseShift;
	timer_ = 0.0f;
	stagger_ = 0.0f;
	phaseShiftDone_ = true;
	pendingPhaseShift_ = true;
}

void Boss::StartAttackNow(size_t index)
{
	if (state_ == State::Idle || state_ == State::Recover)
	{
		EnterTelegraph(index);
	}
}

void Boss::ForceDown()
{
	EnterDown();
}

void Boss::ForcePhaseShift()
{
	if (!phase2_ && !phaseShiftDone_)
	{
		EnterPhaseShift();
	}
}

void Boss::SetHp(int hp)
{
	if (tuning_ && state_ != State::Inactive && state_ != State::Defeated)
	{
		hp_ = std::clamp(hp, 1, tuning_->maxHp);
	}
}

// ------------------------------------------------------------
// 攻撃の選び方
// ------------------------------------------------------------
size_t Boss::SelectAttack(float distance)
{
	const size_t count = (std::min)(table_->GetCount(), BossAttackTable::kMaxAttacks);
	if (forcedAttack_ >= 0 && static_cast<size_t>(forcedAttack_) < count)
	{
		return static_cast<size_t>(forcedAttack_);
	}
	const float hpRatio = tuning_->maxHp > 0 ? static_cast<float>(hp_) / static_cast<float>(tuning_->maxHp) : 0.0f;

	std::array<float, BossAttackTable::kMaxAttacks> weights{};
	// 条件を守った選び方 → 守れる行が無ければ、条件を無視して重みだけで選ぶ
	for (int pass = 0; pass < 2; ++pass)
	{
		float total = 0.0f;
		for (size_t i = 0; i < count; ++i)
		{
			const BossAttackDef& d = table_->Get(i);
			float w = phase2_ ? d.weightPhase2 : d.weight;
			w = (std::max)(w, 0.0f);
			if (pass == 0)
			{
				if (distance < d.minDistance || (d.maxDistance > 0.0f && distance > d.maxDistance))
				{
					w = 0.0f;
				}
				if (hpRatio < d.minHpRatio || hpRatio > d.maxHpRatio)
				{
					w = 0.0f;
				}
				if (d.avoidRepeat && static_cast<int>(i) == lastAttack_ && count > 1)
				{
					w = 0.0f;
				}
			}
			weights[i] = w;
			total += w;
		}
		if (total <= 0.0f)
		{
			continue;
		}
		float pick = Rand01() * total;
		for (size_t i = 0; i < count; ++i)
		{
			if (weights[i] <= 0.0f)
			{
				continue;
			}
			if (pick < weights[i])
			{
				return i;
			}
			pick -= weights[i];
		}
		// 丸め誤差で抜けたら、最後の有効な行
		for (size_t i = count; i > 0; --i)
		{
			if (weights[i - 1] > 0.0f)
			{
				return i - 1;
			}
		}
	}
	return 0;
}

// ------------------------------------------------------------
// ダメージ・崩し
// ------------------------------------------------------------
Boss::HitResult Boss::TakeHit(int damage, float attackMultiplier)
{
	if (!IsAlive() || !tuning_)
	{
		return HitResult::Ignored;
	}
	// 反撃とダウンが重なっても掛け合わせない。一気に溶けるのを防ぐ
	const float multiplier = state_ == State::Down ? (std::max)(attackMultiplier, tuning_->downDamageMultiplier) : attackMultiplier;
	const int applied = (std::max)(static_cast<int>(std::lround(static_cast<float>(damage) * multiplier)), 0);
	// 境目で必ず止めてフェーズ移行へ。大きな一撃やダウン中の連打で、第2形態を飛ばせないようにする
	if (!phaseShiftDone_)
	{
		const int border = (std::max)(static_cast<int>(std::lround(static_cast<float>(tuning_->maxHp) * tuning_->phase2HpRatio)), 1);
		if (hp_ - applied <= border)
		{
			hp_ = (std::min)(hp_, border);
			EnterPhaseShift();
			return HitResult::Hurt;
		}
	}
	hp_ = (std::max)(hp_ - applied, 0);
	if (hp_ <= 0)
	{
		Defeat();
		return HitResult::Killed;
	}
	return HitResult::Hurt;
}

void Boss::Defeat()
{
	hp_ = 0;
	CancelAttackState();
	state_ = State::Defeated;
	timer_ = 0.0f;
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void Boss::AddStagger(float amount)
{
	if (!tuning_ || amount <= 0.0f)
	{
		return;
	}
	if (state_ == State::Inactive || state_ == State::Defeated || state_ == State::Down || state_ == State::PhaseShift)
	{
		return;
	}
	stagger_ = (std::min)(stagger_ + amount, tuning_->staggerMax);
	sinceStaggerGain_ = 0.0f;
	if (stagger_ >= tuning_->staggerMax)
	{
		EnterDown();
	}
}

// ------------------------------------------------------------
// ジャスト回避・パリィの口
// ------------------------------------------------------------
size_t Boss::GetStrikeCount(const BossAttackDef& def) const
{
	if (def.type == BossAttackType::Combo)
	{
		return static_cast<size_t>(std::clamp(def.hitCount, 1, static_cast<int>(kMaxStrikes)));
	}
	return 1;
}

Vector3 Boss::GetStrikeCenter(const BossAttackDef& def) const
{
	const Vector3 pos = object_->GetPosition();
	return { pos.x + facing_.x * def.range, 0.0f, pos.z + facing_.z * def.range };
}

size_t Boss::GetCurrentStrike() const
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def)
	{
		return kMaxStrikes;
	}
	const size_t count = GetStrikeCount(*def);
	if (state_ != State::Attack || def->type != BossAttackType::Combo)
	{
		return 0;
	}
	// 連続攻撃: 避けられておらず、時間が過ぎてから間もない（または未来の）最初の打撃
	for (size_t k = 0; k < count; ++k)
	{
		const float untilStrike = static_cast<float>(k) * def->hitIntervalSec - timer_;
		if (!strikeNegated_[k] && untilStrike > -kThreatLingerSec)
		{
			return k;
		}
	}
	return count;
}

bool Boss::GetThreat(float& outTimeToActive, Vector3& outA, Vector3& outB, float& outRadius) const
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def || !object_)
	{
		return false;
	}
	const size_t strike = GetCurrentStrike();
	if (strike >= GetStrikeCount(*def) || strikeNegated_[strike])
	{
		return false;
	}
	const Vector3 pos = object_->GetPosition();
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const Vector3 origin = { pos.x, 0.0f, pos.z };

	// 判定が出るまでの秒（敵の時計。フェーズ2の倍率ぶん実際の秒は短い）
	if (state_ == State::Telegraph)
	{
		outTimeToActive = (def->telegraphSec - timer_) / sm;
	}
	else if (def->type == BossAttackType::Combo)
	{
		outTimeToActive = (static_cast<float>(strike) * def->hitIntervalSec - timer_) / sm;
	}
	else
	{
		outTimeToActive = -timer_ / sm;
	}

	switch (def->type)
	{
	case BossAttackType::Rush:
	{
		const Vector3 start = state_ == State::Attack ? rushStart_ : pos;
		outA = origin;
		outB = { start.x + facing_.x * def->range, 0.0f, start.z + facing_.z * def->range };
		outRadius = def->width;
		break;
	}
	case BossAttackType::Slam:
		outA = origin;
		outB = origin;
		outRadius = def->range;
		break;
	case BossAttackType::Combo:
		outA = GetStrikeCenter(*def);
		outB = outA;
		outRadius = def->width;
		break;
	case BossAttackType::Wave:
		// 真ん中の1本だけを脅威にする（扇の両脇の波は、避けた攻撃として一緒に消える）
		outA = origin;
		outB = { pos.x + facing_.x * def->range, 0.0f, pos.z + facing_.z * def->range };
		outRadius = def->width;
		break;
	}
	return true;
}

float Boss::GetTimeToContact(float timeToActive, float distance) const
{
	const BossAttackDef* def = GetCurrentAttack();
	// もうぶつかった後なら、走り出しからの秒のまま（後から受けたことにしない）
	if (!def || def->type != BossAttackType::Rush || def->speed <= 0.0f || strikePassed_[0])
	{
		return timeToActive;
	}
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const float travel = (std::max)(distance - def->width - kPlayerBodyRadius, 0.0f) / (def->speed * sm);
	return (std::max)(timeToActive, 0.0f) + travel;
}

void Boss::NegateCurrentStrike()
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def)
	{
		return;
	}
	const size_t strike = GetCurrentStrike();
	if (strike >= GetStrikeCount(*def))
	{
		return;
	}
	strikeNegated_[strike] = true;
	// 同じフレームに出た当たりを取り消す
	for (size_t i = 0; i < pendingHitCount_;)
	{
		if (pendingHits_[i].attackIndex == static_cast<size_t>(currentAttack_) && pendingHits_[i].strikeIndex == strike)
		{
			pendingHits_[i] = pendingHits_[pendingHitCount_ - 1];
			--pendingHitCount_;
		}
		else
		{
			++i;
		}
	}
	if (def->type == BossAttackType::Wave)
	{
		for (Wave& w : waves_)
		{
			if (w.active && w.attackIndex == static_cast<size_t>(currentAttack_))
			{
				DeactivateWave(w);
			}
		}
	}
}

bool Boss::ApplyParryBreak()
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def || !def->parryable)
	{
		return false;
	}
	const float recover = def->parryRecoverSec;
	CancelAttackState();
	EnterRecover(recover, true);
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
	return true;
}

bool Boss::PopPlayerHit(PlayerHit& outHit)
{
	if (pendingHitCount_ == 0)
	{
		return false;
	}
	--pendingHitCount_;
	outHit = pendingHits_[pendingHitCount_];
	return true;
}

bool Boss::ConsumePhaseShift()
{
	const bool value = pendingPhaseShift_;
	pendingPhaseShift_ = false;
	return value;
}

bool Boss::ConsumeDown()
{
	const bool value = pendingDown_;
	pendingDown_ = false;
	return value;
}

void Boss::PushHit(const Vector3& direction, size_t attackIndex, size_t strikeIndex)
{
	if (pendingHitCount_ >= kMaxPendingHits)
	{
		return;
	}
	pendingHits_[pendingHitCount_++] = { direction, attackIndex, strikeIndex };
}

// ------------------------------------------------------------
// 波
// ------------------------------------------------------------
void Boss::LaunchWaves(const BossAttackDef& def)
{
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const size_t count = (std::min)(static_cast<size_t>((std::max)(def.hitCount, 1)), kMaxWaves);
	const Vector3 pos = object_->GetPosition();
	for (size_t i = 0; i < count; ++i)
	{
		// 扇状に並べる（真ん中が facing_）
		const float offset = (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * def.fanAngleDeg * kDegToRad;
		const Vector3 dir = RotateY(facing_, offset);
		for (Wave& w : waves_)
		{
			if (w.active || !w.object)
			{
				continue;
			}
			w.active = true;
			w.direction = dir;
			w.position = { pos.x + dir.x * tuning_->bodyRadius, kWaveHeight, pos.z + dir.z * tuning_->bodyRadius };
			w.traveled = 0.0f;
			w.speed = def.speed * sm;
			w.range = def.range;
			w.width = def.width;
			w.attackIndex = static_cast<size_t>(currentAttack_);
			w.object->SetPosition(w.position);
			w.object->SetRotation({ 0.0f, std::atan2(dir.x, dir.z), 0.0f });
			w.object->SetScale({ def.width, kWaveHalfHeight, kWaveHalfLength });
			// 見た目は EnemyAttackFx が描く。この箱は位置だけ持つ
			break;
		}
	}
}

void Boss::UpdateWaves(float rawDt)
{
	for (Wave& w : waves_)
	{
		if (!w.active)
		{
			continue;
		}
		const float step = w.speed * rawDt;
		w.position = { w.position.x + w.direction.x * step, kWaveHeight, w.position.z + w.direction.z * step };
		w.traveled += step;
		if (w.object)
		{
			w.object->SetPosition(w.position);
		}
		// プレイヤーに届いたら当たり（その波は消える）
		if (DistanceXZ(w.position, playerPosition_) <= w.width + kPlayerBodyRadius)
		{
			const Vector3 dir = w.direction;
			PushHit(dir, w.attackIndex, 0);
			DeactivateWave(w);
			continue;
		}
		if (w.traveled >= w.range)
		{
			DeactivateWave(w);
		}
	}
}

size_t Boss::GetPassedStrikeCount() const
{
	return static_cast<size_t>(std::count(strikePassed_.begin(), strikePassed_.end(), true));
}

bool Boss::GetWave(size_t index, Vector3& outPosition, Vector3& outDirection, float& outWidth) const
{
	if (index >= waves_.size() || !waves_[index].active)
	{
		return false;
	}
	outPosition = waves_[index].position;
	outDirection = waves_[index].direction;
	outWidth = waves_[index].width;
	return true;
}

// ------------------------------------------------------------
// 更新
// ------------------------------------------------------------
void Boss::UpdateAttack(const BossAttackDef& def, float distance, const Vector3& direction, Vector3& outMove)
{
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const Vector3 pos = object_->GetPosition();
	const size_t attackIndex = static_cast<size_t>(currentAttack_);
	switch (def.type)
	{
	case BossAttackType::Rush:
	{
		const float rushSec = def.range / (std::max)(def.speed, kMinDuration);
		if (timer_ < rushSec)
		{
			outMove = facing_ * (def.speed * sm);
			// 判定は体の球。1回の突進で1回だけ
			if (!strikePassed_[0] && !strikeNegated_[0] && distance <= def.width + kPlayerBodyRadius)
			{
				strikePassed_[0] = true;
				PushHit(facing_, attackIndex, 0);
			}
		}
		else
		{
			EnterRecover(def.recoverySec, false);
		}
		break;
	}
	case BossAttackType::Slam:
		// 出た瞬間の1回だけ円の中を見る。そのあと衝撃の見せ時間
		if (!strikePassed_[0])
		{
			strikePassed_[0] = true;
			sinceStrike_ = 0.0f;
			if (!strikeNegated_[0] && distance <= def.range + kPlayerBodyRadius)
			{
				PushHit(direction, attackIndex, 0);
			}
		}
		if (timer_ >= def.activeSec)
		{
			EnterRecover(def.recoverySec, false);
		}
		break;
	case BossAttackType::Combo:
	{
		const size_t count = GetStrikeCount(def);
		for (size_t k = 0; k < count; ++k)
		{
			if (strikePassed_[k] || timer_ < static_cast<float>(k) * def.hitIntervalSec)
			{
				continue;
			}
			strikePassed_[k] = true;
			sinceStrike_ = 0.0f;
			if (!strikeNegated_[k] && DistanceXZ(GetStrikeCenter(def), playerPosition_) <= def.width + kPlayerBodyRadius)
			{
				PushHit(direction, attackIndex, k);
			}
		}
		// 次の打撃へ向かう。直前までは向きを合わせて踏み込む
		size_t next = count;
		for (size_t k = 0; k < count; ++k)
		{
			if (!strikePassed_[k])
			{
				next = k;
				break;
			}
		}
		if (next < count)
		{
			const float nextTime = static_cast<float>(next) * def.hitIntervalSec;
			if (timer_ < nextTime - kComboAimLockSec)
			{
				FaceToward(direction);
			}
			if (distance > def.range * kComboLungeStopRatio + tuning_->bodyRadius)
			{
				outMove = facing_ * (def.speed * sm);
			}
		}
		else if (timer_ >= static_cast<float>(count - 1) * def.hitIntervalSec + def.activeSec)
		{
			EnterRecover(def.recoverySec, false);
		}
		break;
	}
	case BossAttackType::Wave:
		if (timer_ >= def.activeSec)
		{
			EnterRecover(def.recoverySec, false);
		}
		break;
	}
	(void)pos;
}

void Boss::Update(const Vector3& playerPosition, float arenaLimit)
{
	if (state_ == State::Inactive || !object_ || !tuning_ || !table_)
	{
		return;
	}
	playerPosition_ = playerPosition;
	const float rawDt = object_->GetDeltaTime();
	glitchClock_ += rawDt;
	UpdateWaves(rawDt);

	if (state_ == State::Defeated)
	{
		if (physics_)
		{
			physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		}
		ApplyVisual();
		return;
	}

	// フェーズ2は移動・攻撃・隙が速い。ダウンと移行は表の秒どおり
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const float dt = rawDt * sm;
	const bool realTimed = state_ == State::Down || state_ == State::PhaseShift;
	timer_ += realTimed ? rawDt : dt;

	// アリーナの外へ出ていたら戻す
	Vector3 pos = object_->GetPosition();
	const float limit = arenaLimit - kEdgeMargin;
	pos.x = std::clamp(pos.x, -limit, limit);
	pos.z = std::clamp(pos.z, -limit, limit);
	object_->SetPosition(pos);

	const Vector3 toPlayer = { playerPosition.x - pos.x, 0.0f, playerPosition.z - pos.z };
	const float distance = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
	const Vector3 direction = distance > kDirectionEpsilon ? Vector3{ toPlayer.x / distance, 0.0f, toPlayer.z / distance } : facing_;

	// 崩しゲージは、しばらく溜まらないと少しずつ減る
	if (state_ != State::Down && state_ != State::PhaseShift)
	{
		sinceStaggerGain_ += rawDt;
		if (stagger_ > 0.0f && sinceStaggerGain_ > tuning_->staggerDecayDelaySec)
		{
			stagger_ = (std::max)(stagger_ - tuning_->staggerDecayPerSec * rawDt, 0.0f);
		}
	}

	Vector3 move = { 0.0f, 0.0f, 0.0f };
	switch (state_)
	{
	case State::Idle:
	{
		FaceToward(direction);
		const float speed = tuning_->moveSpeed * sm;
		if (distance > tuning_->preferredDistance + tuning_->distanceTolerance)
		{
			move = direction * speed;
		}
		else if (distance < tuning_->preferredDistance - tuning_->distanceTolerance)
		{
			move = direction * (-speed * kBackoffRatio);
		}
		else
		{
			const Vector3 side = { direction.z, 0.0f, -direction.x };
			move = side * (strafeSign_ * speed * kStrafeRatio);
		}
		if (timer_ >= idleWaitSec_ && table_->GetCount() > 0)
		{
			EnterTelegraph(SelectAttack(distance));
		}
		break;
	}
	case State::Telegraph:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			EnterIdle();
			break;
		}
		// 最後の lockSec だけ向きを固定する。それまではプレイヤーを追って向く
		if (timer_ < def->telegraphSec - def->lockSec)
		{
			FaceToward(direction);
		}
		if (timer_ >= def->telegraphSec)
		{
			EnterAttack();
		}
		break;
	}
	case State::Attack:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			EnterIdle();
			break;
		}
		UpdateAttack(*def, distance, direction, move);
		break;
	}
	case State::Recover:
		if (timer_ >= recoverSec_)
		{
			EnterIdle();
		}
		break;
	case State::Down:
		if (timer_ >= tuning_->downSec)
		{
			EnterIdle();
		}
		break;
	case State::PhaseShift:
		FaceToward(direction);
		if (timer_ >= tuning_->phaseShiftSec)
		{
			phase2_ = true;
			EnterIdle();
		}
		break;
	case State::Inactive:
	case State::Defeated:
		break;
	}

	sinceStrike_ += rawDt;
	if (physics_)
	{
		physics_->SetMovementVelocity(move);
	}
	ApplyVisual();
}

// ------------------------------------------------------------
// 見た目
// ------------------------------------------------------------
void Boss::ApplyVisual()
{
	Vector3 scale = kBodyScale;
	float lift = 0.0f;
	Vector4 color = phase2_ ? kPhase2Tint : kPhase1Tint;
	const unsigned int step = static_cast<unsigned int>(glitchClock_ * kGlitchHz);
	const float intensity = phase2_ ? kGlitchIntensityPhase2 : 1.0f;
	bool allowFlicker = true;

	switch (state_)
	{
	case State::Idle:
		scale.y *= 1.0f + kIdleBobAmp * std::sin(glitchClock_ * kIdleBobHz);
		break;
	case State::Telegraph:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			break;
		}
		// 体は染めない（色は合図の光と床に任せる）。早めに形を決めて、残りは止めて見せる
		const float t = GetWindupAmount();
		switch (def->type)
		{
		case BossAttackType::Rush:
			// 縮んで横へ広がる（溜め）
			scale = { scale.x * (1.0f + kRushWiden * t), scale.y * (1.0f - kRushShrink * t), scale.z * (1.0f + kRushWiden * t) };
			break;
		case BossAttackType::Slam:
			// 伸び上がって浮く（振りかぶり）
			scale = { scale.x * (1.0f - 0.1f * t), scale.y * (1.0f + kSlamStretch * t), scale.z * (1.0f - 0.1f * t) };
			lift = kSlamRise * t;
			break;
		case BossAttackType::Combo:
			// 小刻みに震えながら前へ膨らむ
			scale = { scale.x * (1.0f + kComboShakeAmp * t * std::sin(glitchClock_ * kComboShakeHz)), scale.y, scale.z * (1.0f + 0.2f * t) };
			break;
		case BossAttackType::Wave:
			// 息を吸って膨らむ
			scale = { scale.x * (1.0f + kWaveWiden * t), scale.y, scale.z * (1.0f + kWaveWiden * t) };
			break;
		}
		break;
	}
	case State::Attack:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			break;
		}
		const float pulse = 1.0f - std::clamp(sinceStrike_ / kStrikePulseSec, 0.0f, 1.0f);
		switch (def->type)
		{
		case BossAttackType::Rush:
			scale = { scale.x * kRushScaleRatio.x, scale.y * kRushScaleRatio.y, scale.z * kRushScaleRatio.z };
			color = Scale(color, kAttackBrighten);
			break;
		case BossAttackType::Slam:
			scale = { scale.x * kSlamScaleRatio.x, scale.y * kSlamScaleRatio.y, scale.z * kSlamScaleRatio.z };
			color = Scale(color, kAttackBrighten);
			break;
		case BossAttackType::Combo:
			// 打撃のたびに前へ伸びて、すぐ戻る
			scale.z *= 1.0f + kStrikePulseStretch * pulse;
			color = Lerp(color, Scale(color, kAttackBrighten), pulse);
			break;
		case BossAttackType::Wave:
			scale = { scale.x * 0.9f, scale.y, scale.z * (1.0f + kStrikePulseStretch * pulse) };
			color = Scale(color, kAttackBrighten);
			break;
		}
		break;
	}
	case State::Recover:
		color = Scale(color, kRecoverDim);
		scale.y *= 0.92f;
		break;
	case State::Down:
	{
		scale = { scale.x * kDownScaleRatio.x, scale.y * kDownScaleRatio.y, scale.z * kDownScaleRatio.z };
		const bool blink = std::sin(glitchClock_ * kDownBlinkHz * kTwoPi) > 0.0f;
		color = blink ? kDownColorA : kDownColorB;
		if (IsRiseWarning())
		{
			// 復帰の予兆: 青いまま明るく、だんだん速く点滅して震える（暖色は足元の輪が受け持つ）
			const float span = (std::max)(tuning_->riseWarnSec, kMinDuration);
			const float t = std::clamp((timer_ - (tuning_->downSec - span)) / span, 0.0f, 1.0f);
			const bool fast = std::sin(glitchClock_ * kRiseBlinkHz * kTwoPi * (0.5f + t)) > 0.0f;
			color = Lerp(color, kRiseColor, fast ? 0.5f + 0.5f * t : 0.2f * t);
			scale.x *= 1.0f + kRiseShakeAmp * t * std::sin(glitchClock_ * kDefeatedShakeHz);
		}
		allowFlicker = false;
		break;
	}
	case State::PhaseShift:
	{
		const float t = std::clamp(timer_ / (std::max)(tuning_->phaseShiftSec, kMinDuration), 0.0f, 1.0f);
		// 赤熱して、フェーズ2の色へ落ち着いていく。脈動しながら膨らむ
		const float pulse = 1.0f + kShiftPulse * std::sin(glitchClock_ * kShiftPulseHz * kTwoPi) * (1.0f - t);
		scale = { scale.x * pulse, scale.y * pulse, scale.z * pulse };
		color = Lerp(kShiftFlashColor, kPhase2Tint, t);
		allowFlicker = false;
		break;
	}
	case State::Defeated:
		color = kDefeatedColor;
		scale.x *= 1.0f + kDefeatedShakeAmp * std::sin(glitchClock_ * kDefeatedShakeHz);
		scale.z *= 1.0f + kDefeatedShakeAmp * std::cos(glitchClock_ * kDefeatedShakeHz);
		allowFlicker = false;
		break;
	case State::Inactive:
		return;
	}

	// バグっぽさ: ときどき明るくちらつき、体が横へずれて太る
	if (allowFlicker && Hash01(step * 13u + 5u) < (phase2_ ? kFlickerChancePhase2 : kFlickerChancePhase1))
	{
		color = Scale(color, kFlickerBrighten);
		scale.x *= 1.0f + kFlickerBodyWiden;
	}

	const Vector3 pos = object_->GetPosition();
	// 傾きで、溜め・叩き込み・崩れを大きく見せる
	float lean = 0.0f;
	if (state_ == State::Telegraph)
	{
		if (const BossAttackDef* def = GetCurrentAttack())
		{
			lean = GetWindupLean(def->type) * GetWindupAmount();
		}
	}
	else if (state_ == State::Attack)
	{
		lean = kBossStrikeLean;
	}
	else if (state_ == State::Down)
	{
		lean = kBossDownLean;
	}
	// のけぞりが Y 回転も書き換えるので、向きは facing_ から作り直す
	object_->SetRotation({ lean, std::atan2(facing_.x, facing_.z), 0.0f });
	object_->SetScale(scale);
	object_->SetPosition({ pos.x, scale.y + lift, pos.z });
	object_->SetColor(color);
	// 移行と撃破は専用の動きがあるので重ねない
	if (state_ == State::PhaseShift || state_ == State::Defeated)
	{
		recoil_.Reset();
	}
	recoil_.Apply(*object_, tuning_->recoil, state_ == State::Telegraph || state_ == State::Attack);

	UpdatePose();
	UpdateMawColor();

	// コマ: 背中で輪になって回る。位置がガタつき、ときどき消える
	for (size_t i = 0; i < parts_.size(); ++i)
	{
		UpdatePartVisual(parts_[i], i, step, intensity);
	}
}

float Boss::GetWindupAmount() const
{
	const float t = std::clamp(TelegraphProgress() / kPoseSettleRatio, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

void Boss::UpdatePose()
{
	BossPose pose = kBasePose;
	const BossAttackDef* def = GetCurrentAttack();
	if (def && state_ == State::Telegraph)
	{
		pose = GetWindupPose(def->type);
	}
	else if (def && state_ == State::Attack)
	{
		// 突進と波は、構えのまま突っ込む・吐く。連撃は打つたびに腕を振って、また構える
		const bool swing = def->type == BossAttackType::Slam || (def->type == BossAttackType::Combo && sinceStrike_ < kStrikePoseSec);
		pose = swing ? kStrikePose : GetWindupPose(def->type);
	}
	SwapEnemyPose(*object_, pose.body);
	if (maw_)
	{
		SwapEnemyPose(*maw_, pose.maw);
		maw_->GetRenderable3d()->SetEnableLighting(false);
	}
}

void Boss::UpdateMawColor()
{
	if (!maw_)
	{
		return;
	}
	Vector4 color = phase2_ || state_ == State::PhaseShift ? kMawPhase2Color : kMawPhase1Color;
	switch (state_)
	{
	case State::Attack:
		color = Scale(color, kAttackBrighten);
		break;
	case State::Recover:
	case State::Down:
		color = Scale(color, kMawWeakRatio);
		break;
	default:
		break;
	}
	maw_->SetColor(color);
}

void Boss::UpdatePartVisual(Part& part, size_t index, unsigned int step, float intensity)
{
	if (!part.object)
	{
		return;
	}
	const unsigned int key = step * 31u + static_cast<unsigned int>(index) * 7u;
	const Vector3 jitter = {
		(Hash01(key + 1u) - 0.5f) * 2.0f * kPartJitter * intensity,
		(Hash01(key + 2u) - 0.5f) * 2.0f * kPartJitter * intensity,
		(Hash01(key + 3u) - 0.5f) * 2.0f * kPartJitter * intensity,
	};
	const float angle = glitchClock_ * (phase2_ ? kRingSpeedPhase2 : kRingSpeedPhase1) + kTwoPi * static_cast<float>(index) / static_cast<float>(kPartCount);
	part.object->SetPosition({ kRingCenter.x + std::sin(angle) * kRingRadiusX + jitter.x, kRingCenter.y + std::cos(angle) * kRingRadiusY + jitter.y, kRingCenter.z + jitter.z });
	part.object->SetRotation({ 0.0f, 0.0f, -angle });
	const bool visible = state_ != State::Inactive && Hash01(key + 5u) > kPartVanishChance * intensity;
	part.object->SetVisible(visible);
	if (state_ == State::Down)
	{
		part.object->SetColor(kPartColorDown);
	}
	else if (phase2_ || state_ == State::PhaseShift)
	{
		part.object->SetColor(kPartColorPhase2);
	}
	else
	{
		part.object->SetColor((index % 2 == 0) ? kPartColorA : kPartColorB);
	}
}

Vector3 Boss::GetFlashTint() const
{
	if (state_ == State::Down)
	{
		return kFlashTintDown;
	}
	// 移行の演出中も、体はもう赤い
	return phase2_ || state_ == State::PhaseShift ? kFlashTintPhase2 : Vector3{ 1.0f, 1.0f, 1.0f };
}

const char* Boss::GetStateName() const
{
	switch (state_)
	{
	case State::Inactive: return "Inactive";
	case State::Idle: return "Idle";
	case State::Telegraph: return "Telegraph";
	case State::Attack: return "Attack";
	case State::Recover: return "Recover";
	case State::Down: return "Down";
	case State::PhaseShift: return "PhaseShift";
	case State::Defeated: return "Defeated";
	}
	return "?";
}

// ------------------------------------------------------------
// 地面の表示
// ------------------------------------------------------------
void Boss::DrawCue(const AttackCue& cue) const
{
	if (!cue.GetTuning().enabled || !object_)
	{
		return;
	}
	// 避けられた・パリィされた打撃は GetThreat が false を返すので、出ない
	float timeToHit = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	const BossAttackDef* def = GetCurrentAttack();
	if (!def || !GetThreat(timeToHit, a, b, radius) || timeToHit <= 0.0f)
	{
		return;
	}
	const Vector3 pos = object_->GetPosition();
	const Vector3 origin = { pos.x, 0.0f, pos.z };
	// 光は顔の高さに出す（叩きつけで浮いても付いていく）
	const Vector3 mark = { pos.x, pos.y + kCueLift - cue.GetTuning().glowHeight, pos.z };
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	// 予兆の進み。最初の打撃は予兆の長さ、連続攻撃の2発目以降は打撃の間隔で測る
	const float total = (state_ == State::Telegraph ? def->telegraphSec : def->hitIntervalSec) / sm;
	const float progress = 1.0f - timeToHit / (std::max)(total, kMinDuration);

	switch (def->type)
	{
	case BossAttackType::Rush:
		cue.DrawLaneArea(origin, facing_, def->range, def->width, progress, def->parryable);
		cue.DrawSignal(this, mark, origin, tuning_->bodyRadius, timeToHit, def->parryable, kCueScale);
		break;
	case BossAttackType::Slam:
		cue.DrawCircleArea(origin, def->range, progress, def->parryable);
		cue.DrawSignal(this, mark, origin, tuning_->bodyRadius, timeToHit, def->parryable, kCueScale);
		break;
	case BossAttackType::Combo:
		cue.DrawCircleArea(a, def->width, progress, def->parryable);
		cue.DrawSignal(this, mark, a, def->width, timeToHit, def->parryable, kCueScale);
		break;
	case BossAttackType::Wave:
	{
		const size_t count = (std::min)(static_cast<size_t>((std::max)(def->hitCount, 1)), kMaxWaves);
		for (size_t i = 0; i < count; ++i)
		{
			const float offset = (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * def->fanAngleDeg * kDegToRad;
			cue.DrawLaneArea(origin, RotateY(facing_, offset), def->range, def->width, progress, def->parryable);
		}
		cue.DrawSignal(this, mark, origin, tuning_->bodyRadius, timeToHit, def->parryable, kCueScale);
		break;
	}
	}
}

void Boss::DrawLines(bool showHitbox) const
{
	if (!object_ || state_ == State::Inactive)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const Vector3 pos = object_->GetPosition();
	const BossAttackDef* def = GetCurrentAttack();

	// ダウン中は足元に輪。復帰の予兆では暖色の輪が脈打つ
	if (state_ == State::Down)
	{
		const bool warn = IsRiseWarning();
		const float pulse = warn ? 0.5f + 0.5f * std::sin(glitchClock_ * kRiseBlinkHz) : 1.0f;
		DrawCircleXZ(pos, tuning_->bodyRadius + kDownRingExtra, Scale(warn ? kRiseRingColor : kDownRingColor, pulse));
	}

	if (showHitbox)
	{
		CombatDebug::DrawWireSphere(pos, tuning_->bodyRadius, kHitboxColor);
		if (def && state_ == State::Attack && def->type == BossAttackType::Rush)
		{
			CombatDebug::DrawWireSphere(pos, def->width, kHitboxColor);
		}
		for (const Wave& w : waves_)
		{
			if (w.active)
			{
				CombatDebug::DrawWireSphere(w.position, w.width, kHitboxColor);
			}
		}
	}
}
