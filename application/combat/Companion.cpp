#include "Companion.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "audio/SoundBoard.h"
#include "combat/EnemyModel.h"
#include "effects/particle/ParticleEffect.h"
#include "feedback/HitFeedbackPlayer.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "manager/graphics/LineManager.h"
#include "math/Vector4.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;

// 見た目（models/companion の精霊と輪）。Forward・ライト無しで、色を少し持ち上げて光らせる
constexpr float kBodySize = 0.42f;
// 光の弾の尾の長さ（m）・太さ
constexpr float kBoltTailLength = 0.9f;
constexpr float kBoltTailWidth = 0.03f;
constexpr Vector4 kFollowColor = { 1.25f, 1.15f, 1.0f, 1.0f };
constexpr Vector4 kGuardColor = { 2.2f, 1.9f, 1.4f, 1.0f };
constexpr Vector4 kDashColor = { 2.6f, 2.2f, 1.4f, 1.0f };
// 輪の大きさ（体との比）・高さ（体の大きさ単位）・傾き・回る速さ（rad/秒）
constexpr float kHaloScale = 1.25f;
constexpr float kHaloDrop = 0.7f;
constexpr float kHaloTilt = 0.18f;
constexpr float kHaloSpinSpeed = 1.6f;
// まわりを漂う光の粒
constexpr int kMoteCount = 6;
constexpr float kMoteRadius = 0.62f;
constexpr float kMoteLength = 0.09f;
constexpr Vector4 kMoteColor = { 2.6f, 2.2f, 1.0f, 1.0f };
constexpr Vector4 kMoteGemColor = { 0.9f, 2.4f, 2.2f, 1.0f };
// 突撃の尾
constexpr int kTailCount = 7;
constexpr float kTailSpread = 0.16f;
constexpr float kTailLength = 1.6f;
// 受け止め・攻撃の瞬間の光。ヒットフラッシュ（hit/parry.json）の白橙に揃える
constexpr Vector3 kFlashRgb = { 9.0f, 8.0f, 6.0f };
constexpr float kReactFlashSec = 0.25f;
constexpr float kStrikeFlashSec = 0.22f;
constexpr float kReadyFlashSec = 0.35f;
// 連続成功で光る長さ（秒）と、鳴き声の高さ（半音）
constexpr float kCheerFlashSec = 0.6f;
constexpr float kCheerSemitones = 5.0f;
// 光の戻り方。ヒットフラッシュの Smooth と同じ、なめらかに戻る
constexpr float kFlashFadePower = 2.0f;
// 戦闘の出入りで光の強さが変わる速さ
constexpr float kLightSharpness = 4.0f;
// 画面から外すときの高さ（m）
constexpr float kHiddenHeight = -50.0f;
// 左右を移る途中で、足元へ下がる量（m）。自機の体の前を横切らない
constexpr float kSideSwitchDip = 0.8f;
// 倒した敵がはじける間は、画面の真ん中を横切らない（秒）
constexpr float kCombatHoldSec = 1.1f;
constexpr float kSideSwitchWaitSec = 0.7f;
// 状態ごとの大きさの倍率
constexpr float kGuardScale = 1.35f;
constexpr float kDashScale = 0.8f;
constexpr float kStrikeScale = 1.8f;

// 攻撃を出す距離（m）。目標にこれだけ近づいたら当てる
constexpr float kStrikeTriggerMeters = 0.9f;
// 戻りの到着とみなす距離（m）
constexpr float kReturnArriveMeters = 0.6f;
// 飛ぶときの高さ（敵の体の中心あたり）
constexpr float kDashFallbackHeight = 1.0f;
// クリアの演出の居場所（主人公の右・前・高さ。m）と、力を溜めている間に昇る高さ
constexpr float kEndingSide = 0.95f;
constexpr float kEndingFront = 0.35f;
constexpr float kEndingHeight = 1.5f;
constexpr float kEndingRise = 0.45f;
// 溜めた力で光る強さ（色の倍率に足す分）と、ふくらむ割合
constexpr float kEndingGlowGain = 1.3f;
constexpr float kEndingGlowSwell = 0.35f;
// 放つ光の筋の本数と、体の中心からの始まりと長さ（m）
constexpr int kEndingRayCount = 20;
constexpr float kEndingRayStart = 0.55f;
constexpr float kEndingRayLength = 0.9f;
// クリアで溜める光の色（金はパリィの色なので使わない）
constexpr Vector4 kEndingRayColor = { 1.2f, 2.8f, 2.4f, 1.0f };
// 向きがほぼ無いとみなす長さ
constexpr float kDirectionEpsilon = 1e-4f;
// 位置の更新を止める dt の下限
constexpr float kMinDelta = 1e-5f;

// 輪の演出
constexpr int kRingSegments = 32;
constexpr float kRingHeight = 0.05f;
constexpr float kGuardRingRadius = 1.15f;
// 魔法陣の下の端を床から浮かせる高さ（m）
constexpr float kGuardRingClearance = 0.1f;
// 魔法陣の内側の輪と星の大きさ（外側の輪に対する比）
constexpr float kMagicInnerRatio = 0.82f;
// 支援の衝撃波。輪を何枚重ねるか、輪ごとの遅れ（秒）、光の柱の本数と高さ（m）
constexpr int kShockRingCount = 3;
constexpr float kShockRingDelaySec = 0.07f;
constexpr int kShockPillarCount = 12;
constexpr float kShockPillarHeight = 2.6f;
constexpr float kReactRingSec = 0.4f;
constexpr float kReactRingStartRadius = 0.6f;
constexpr float kReactRingGrow = 2.4f;
constexpr float kShockSec = 0.5f;
constexpr float kShockStartRatio = 0.25f;
constexpr Vector4 kGuardRingColor = { 3.4f, 2.6f, 0.9f, 1.0f };
constexpr Vector4 kReactRingColor = { 4.0f, 3.6f, 2.4f, 1.0f };
constexpr Vector4 kShockRingColor = { 4.0f, 3.2f, 1.0f, 1.0f };
// ボス戦でたまった輝きと、縛りの輪・糸の色。金（パリィ）と赤（回避）に紛れない若草色
constexpr Vector4 kBindColor = { 0.7f, 4.2f, 1.7f, 1.0f };
// 輪のモデルは金色なので、赤みを抜いて緑に見せる
constexpr Vector4 kBindRingTint = { 0.15f, 1.1f, 2.6f, 1.0f };
constexpr Vector4 kBindWarnColor = { 4.5f, 6.0f, 4.8f, 1.0f };
constexpr Vector4 kChargedColor = { 2.4f, 4.2f, 2.8f, 1.0f };
constexpr float kChargedSwell = 0.25f;
constexpr float kChargeGlowSharpness = 8.0f;
// 輝きの筋の本数と、体の中心からの始まりと長さ（m）
constexpr int kChargeRayCount = 14;
constexpr float kChargeRayStart = 0.5f;
constexpr float kChargeRayLength = 0.55f;
// 縛るときの場所。ボスの中心から前へ・足元からの高さ（m）
constexpr float kBindForward = 1.25f;
constexpr float kBindHeight = 3.3f;
// 腕の位置。中心から左右・足元からの高さと、輪の大きさ
constexpr float kBindArmSide = 1.75f;
constexpr float kBindArmHeight = 1.9f;
constexpr float kBindRingScale = 0.72f;
// 輪が締まる秒と、締まる前の大きさ（倍率）
constexpr float kBindCloseSec = 0.2f;
constexpr float kBindOpenScale = 2.6f;
// 踏ん張りの強さ（Brace の溜め）。限界が近いと最大になる
constexpr float kBindStrain = 0.55f;
constexpr float kBindBodyScale = 1.3f;
constexpr float kBindJitter = 0.05f;
constexpr float kBindJitterSpeed = 60.0f;
constexpr float kBindBlinkSpeed = 24.0f;
// 糸の束。1本の腕に張る数と間隔（m）
constexpr int kBindThreadCount = 5;
constexpr float kBindThreadGap = 0.035f;
// 鳴き声の高さ（半音）。限界の合図は高く
constexpr float kBindWarnSemitones = 9.0f;
constexpr float kBindEndSemitones = 5.0f;
// 弾けて戻るときの輪の大きさ（m）
constexpr float kBindBurstRadius = 3.0f;
// 合体攻撃で大きくなった体の色。大きいので、白飛びしない明るさにする
constexpr float kUnionHaloRatio = 0.55f; // 輪まで大きくすると、画面からはみ出す
constexpr Vector4 kUnionColor = { 1.3f, 1.5f, 1.2f, 1.0f };
// デバッグ表示
constexpr Vector4 kDebugTargetColor = { 1.8f, 0.6f, 2.4f, 1.0f };
constexpr Vector4 kDebugLineColor = { 2.4f, 1.2f, 0.4f, 1.0f };
constexpr float kDebugCrossSize = 0.25f;

/** @brief 主人公の向きから、前と右（XZ 平面）を出す。シーンの移動と同じ並び */
void ForwardRight(float yaw, Vector3& forward, Vector3& right)
{
	forward = { std::sin(yaw), 0.0f, std::cos(yaw) };
	right = { std::cos(yaw), 0.0f, -std::sin(yaw) };
}

/** @brief 水平の単位ベクトルにする。ゼロに近ければ fallback を返す */
Vector3 NormalizeXZ(const Vector3& v, const Vector3& fallback)
{
	const float length = std::sqrt(v.x * v.x + v.z * v.z);
	if (length < kDirectionEpsilon)
	{
		return fallback;
	}
	return { v.x / length, 0.0f, v.z / length };
}

/** @brief 色を a から b へ t（0〜1）で混ぜる */
Vector4 Mix(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w };
}

/** @brief 色の明るさを k 倍する（フェード用） */
Vector4 Scaled(const Vector4& c, float k)
{
	return { c.x * k, c.y * k, c.z * k, 1.0f };
}

/** @brief 縛りの色。限界が近いと白く点滅する */
Vector4 GetBindColor(bool warned, float sec)
{
	return warned ? Mix(kBindColor, kBindWarnColor, 0.5f + 0.5f * std::sin(sec * kBindBlinkSpeed)) : kBindColor;
}

/** @brief 地面（XZ）に円を描く */
void DrawCircleXZ(const Vector3& center, float radius, const Vector4& color)
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float step = kTwoPi / static_cast<float>(kRingSegments);
	for (int i = 0; i < kRingSegments; ++i)
	{
		const float a0 = step * static_cast<float>(i);
		const float a1 = step * static_cast<float>(i + 1);
		lines->DrawLine({ center.x + std::cos(a0) * radius, center.y, center.z + std::sin(a0) * radius },
			{ center.x + std::cos(a1) * radius, center.y, center.z + std::sin(a1) * radius }, color);
	}
}

/** @brief 主人公の向きに正対する縦の輪（盾）を描く。right 方向と上方向の面 */
void DrawShieldRing(const Vector3& center, const Vector3& right, float radius, const Vector4& color)
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float step = kTwoPi / static_cast<float>(kRingSegments);
	for (int i = 0; i < kRingSegments; ++i)
	{
		const float a0 = step * static_cast<float>(i);
		const float a1 = step * static_cast<float>(i + 1);
		const Vector3 p0 = center + right * (std::cos(a0) * radius) + Vector3{ 0.0f, std::sin(a0) * radius, 0.0f };
		const Vector3 p1 = center + right * (std::cos(a1) * radius) + Vector3{ 0.0f, std::sin(a1) * radius, 0.0f };
		lines->DrawLine(p0, p1, color);
	}
}
/** @brief お供の盾。二重の輪と六芒星の魔法陣 */
void DrawMagicCircle(const Vector3& center, const Vector3& right, float radius, const Vector4& color)
{
	DrawShieldRing(center, right, radius, color);
	DrawShieldRing(center, right, radius * kMagicInnerRatio, color);
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const auto pointAt = [&](int corner)
	{
		// 6つの角を、真上から順に取る
		const float angle = kTwoPi * (static_cast<float>(corner) / 6.0f + 0.25f);
		const float r = radius * kMagicInnerRatio;
		return center + right * (std::cos(angle) * r) + Vector3{ 0.0f, std::sin(angle) * r, 0.0f };
	};
	for (int i = 0; i < 6; ++i)
	{
		lines->DrawLine(pointAt(i), pointAt(i + 2), color);
	}
}
} // namespace

void Companion::Initialize(KCE::GameObjectManager* manager, const CompanionTuning* tuning, float arenaLimit)
{
	tuning_ = tuning;
	arenaLimit_ = arenaLimit;
	body_.Initialize(manager, tuning);
	for (KCE::GameObject*& ring : bindRings_)
	{
		ring = manager ? manager->CreateGameObject("Arena_CompanionBindRing") : nullptr;
		if (!ring)
		{
			continue;
		}
		ApplyModel(*ring, "companion/halo");
		if (KCE::IRenderable3d* renderable = ring->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
		ring->SetVisible(false);
	}
	halo_ = manager ? manager->CreateGameObject("Arena_CompanionHalo") : nullptr;
	if (!halo_)
	{
		return;
	}
	ApplyModel(*halo_, "companion/halo");
	halo_->SetScale({ kBodySize, kBodySize, kBodySize });
	halo_->SetColor(kFollowColor);
	if (KCE::IRenderable3d* renderable = halo_->GetRenderable3d())
	{
		renderable->SetRenderingType(KCE::RenderingType::Forward);
		renderable->SetEnableLighting(false);
	}
}

void Companion::Finalize()
{
	ReleaseEffect(aura_);
	ReleaseEffect(bolt_);
	body_.Finalize();
	halo_ = nullptr;
	bindRings_.fill(nullptr);
	tuning_ = nullptr;
}

void Companion::Reset(const Vector3& playerPosition)
{
	state_ = CompanionState::Follow;
	ending_ = false;
	endingGlow_ = 0.0f;
	lastContext_ = {};
	lastContext_.playerPosition = playerPosition;
	combatSide_ = 1.0f;
	combatSideBlend_ = 1.0f;
	combatHoldSec_ = 0.0f;
	sideWaitSec_ = 0.0f;
	lightScale_ = 1.0f;
	bodyScale_ = 1.0f;
	position_ = ComputeFollowTarget(lastContext_);
	braceRemaining_ = 0.0f;
	guardHoldRemaining_ = 0.0f;
	strikeRemaining_ = 0.0f;
	hasStrike_ = false;
	charge_ = 0;
	chargeGlow_ = 0.0f;
	sinceDefend_ = 1000.0f;
	bindQueued_ = false;
	bindWarned_ = false;
	boltFlying_ = false;
	boltWait_ = tuning_ ? tuning_->boltIntervalSec : 0.0f;
	if (bolt_)
	{
		bolt_->Stop();
	}
	cooldownRemaining_ = 0.0f;
	sinceReact_ = 1000.0f;
	sinceCheer_ = 1000.0f;
	sinceShock_ = 1000.0f;
	sinceStrike_ = 1000.0f;
	sinceReady_ = 1000.0f;
	body_.Reset();
	ApplyVisual(0.0f);
}

void Companion::SetPosition(const Vector3& position)
{
	position_ = position;
	ApplyVisual(0.0f);
	UpdateAura();
}

void Companion::Update(float dt, const CompanionContext& context)
{
	if (!tuning_)
	{
		return;
	}
	// ボス戦に出入りしたら、ためた分は持ち越さない
	if (context.bossFight != lastContext_.bossFight)
	{
		charge_ = 0;
	}
	lastContext_ = context;
	facingYaw_ = context.playerYaw;
	if (!context.bindHold && bindQueued_)
	{
		// 待っている間の早押しを、ここで効かせる。たまらなかったら忘れる
		bindQueued_ = false;
		if (IsBindReady())
		{
			RequestAssist();
		}
	}
	// 揺れは常に進める（止まっているときもふわふわさせる）
	bobPhase_ = std::fmod(bobPhase_ + tuning_->bobSpeed * dt, kTwoPi);
	combatHoldSec_ = context.hasEnemy ? kCombatHoldSec : (std::max)(combatHoldSec_ - dt, 0.0f);
	UpdateCombatSide(dt, context);
	const bool combat = IsCombat(context);
	const float lightRate = 1.0f - std::exp(-kLightSharpness * dt);
	lightScale_ += ((combat ? tuning_->combatLightScale : 1.0f) - lightScale_) * lightRate;
	bodyScale_ += ((combat ? tuning_->combatBodyScale : 1.0f) - bodyScale_) * lightRate;
	lastFollowTarget_ = ComputeFollowTarget(context);

	// 構えたら、何をしていても（飛んでいる最中以外は）すぐ主人公の前へ割り込む
	if (context.guarding)
	{
		guardHoldRemaining_ = tuning_->guardHoldSec;
		if (state_ == CompanionState::Follow || state_ == CompanionState::Return || state_ == CompanionState::Strike)
		{
			state_ = CompanionState::Guard;
			position_ = ComputeGuardTarget(context);
		}
	}

	switch (state_)
	{
	case CompanionState::Follow:
		SmoothTo(lastFollowTarget_, tuning_->followSharpness, dt);
		break;
	case CompanionState::Guard:
		// 構えが終わっても少しだけ前に残って、守ったことが見えるようにする
		SmoothTo(ComputeGuardTarget(context), tuning_->guardSharpness, dt);
		if (!context.guarding)
		{
			guardHoldRemaining_ -= dt;
			if (guardHoldRemaining_ <= 0.0f)
			{
				state_ = CompanionState::Follow;
			}
		}
		break;
	case CompanionState::Brace:
		// 構えが終わっても、溜めの間は主人公の前にいる
		SmoothTo(ComputeGuardTarget(context), tuning_->guardSharpness, dt);
		braceRemaining_ -= dt;
		if (braceRemaining_ <= 0.0f)
		{
			if (context.hasEnemy)
			{
				BeginDash(pendingKind_, context);
			}
			else
			{
				// 敵がいなければ飛ばない（受け止めの演出だけ）
				state_ = CompanionState::Return;
			}
		}
		break;
	case CompanionState::Dash:
		// 敵が見えている間は追い続ける。見えなくなったら最後の位置へ
		if (context.hasEnemy && dashKind_ == CompanionStrikeKind::Counter)
		{
			dashTarget_ = context.enemyPosition;
		}
		else if (dashKind_ == CompanionStrikeKind::Bind && context.bossFight)
		{
			dashTarget_ = ComputeBindTarget(context);
		}
		if (MoveTowards(dashTarget_, tuning_->dashSpeed, dt) || (dashTarget_ - position_).Length() <= kStrikeTriggerMeters)
		{
			EmitStrike(context);
		}
		break;
	case CompanionState::Strike:
	case CompanionState::Return:
		// 攻撃の後の引き上げは UpdateRealTime で進める
		break;
	case CompanionState::Bind:
		UpdateBind(dt, context);
		break;
	case CompanionState::Union:
		// 場所は PoseUnion が決める
		break;
	}

	ClampToArena();
	UpdateBolt(dt, context);
	UpdateAura();
}

void Companion::UpdateAura()
{
	const bool combat = IsCombat(lastContext_);
	if (aura_ && combat != auraCombat_)
	{
		ReleaseEffect(aura_);
	}
	if (!aura_)
	{
		aura_ = PlayLoopEffect(combat ? "companion_aura_combat" : "companion_aura", position_);
		auraCombat_ = combat;
	}
	if (aura_)
	{
		// 跳ねたときに、光だけ下に残さない
		aura_->SetPosition(position_ + body_.GetOffset());
	}
}

void Companion::UpdateBolt(float dt, const CompanionContext& context)
{
	if (boltFlying_)
	{
		// 敵がいなくなったら消す
		if (!context.hasEnemy)
		{
			boltFlying_ = false;
			if (bolt_)
			{
				bolt_->Stop();
			}
			return;
		}
		const Vector3 diff = context.enemyPosition - boltPosition_;
		const float distance = diff.Length();
		const float step = tuning_->boltSpeed * dt;
		if (distance > step + tuning_->boltRadius)
		{
			boltPosition_ += diff * (step / distance);
			if (bolt_)
			{
				bolt_->SetPosition(boltPosition_);
			}
			return;
		}
		// ほかの攻撃の知らせが残っていたら、次のフレームに回す
		if (hasStrike_)
		{
			return;
		}
		boltFlying_ = false;
		if (bolt_)
		{
			bolt_->Stop();
		}
		strike_ = { CompanionStrikeKind::Bolt, context.enemyPosition, tuning_->boltRadius, tuning_->boltDamage, dashDirection_ };
		hasStrike_ = true;
		return;
	}

	boltWait_ -= dt;
	if (boltWait_ > 0.0f || tuning_->boltIntervalSec <= 0.0f || state_ != CompanionState::Follow || !context.hasEnemy
		|| (context.enemyPosition - position_).Length() > tuning_->boltRange)
	{
		return;
	}
	boltWait_ = tuning_->boltIntervalSec;
	boltFlying_ = true;
	boltPosition_ = position_;
	if (!bolt_)
	{
		bolt_ = PlayLoopEffect("companion_bolt", boltPosition_);
	}
	else
	{
		bolt_->SetPosition(boltPosition_);
		bolt_->Play();
	}
	// 撃った瞬間は光って知らせる
	sinceStrike_ = 0.0f;
	body_.PlayShot();
}

void Companion::UpdateRealTime(float realDt)
{
	UpdateRetreat(realDt);
	const bool wasCoolingDown = cooldownRemaining_ > 0.0f;
	cooldownRemaining_ = (std::max)(0.0f, cooldownRemaining_ - realDt);
	sinceReady_ += realDt;
	if (wasCoolingDown && cooldownRemaining_ <= 0.0f)
	{
		sinceReady_ = 0.0f;
	}
	if (!lastContext_.bindHold)
	{
		sinceDefend_ += realDt;
	}
	bindSec_ += realDt;
	const bool charged = UsesCharge() && charge_ >= GetChargeMax();
	chargeGlow_ += ((charged ? 1.0f : 0.0f) - chargeGlow_) * (1.0f - std::exp(-kChargeGlowSharpness * realDt));
	sinceReact_ += realDt;
	sinceCheer_ += realDt;
	sinceShock_ += realDt;
	sinceStrike_ += realDt;
	haloAngle_ = std::fmod(haloAngle_ + kHaloSpinSpeed * realDt, kTwoPi);
	ApplyVisual(realDt);
}

void Companion::UpdateRetreat(float realDt)
{
	if (state_ == CompanionState::Strike)
	{
		strikeRemaining_ -= realDt;
		if (strikeRemaining_ <= 0.0f)
		{
			state_ = CompanionState::Return;
		}
	}
	else if (state_ == CompanionState::Return)
	{
		if (MoveTowards(lastFollowTarget_, tuning_->returnSpeed, realDt) || (lastFollowTarget_ - position_).Length() <= kReturnArriveMeters)
		{
			state_ = CompanionState::Follow;
		}
		ClampToArena();
	}
}

void Companion::Cheer(float semitones)
{
	sinceCheer_ = 0.0f;
	body_.PlayEmote(CompanionEmote::Joy);
	SoundBoard::GetInstance().Play("companion_assist", 1.0f, kCheerSemitones + semitones);
}

void Companion::OnParrySuccess()
{
	// 反撃から戻ったら喜ぶ
	body_.PlayEmote(CompanionEmote::Joy);
	// 受け止めの光と輪は、状態にかかわらず出す
	sinceReact_ = 0.0f;
	reactCenter_ = tuning_ ? ComputeGuardCenter(lastContext_) : position_;
	if (tuning_ && IsIdleState())
	{
		pendingKind_ = CompanionStrikeKind::Counter;
		pendingDamage_ = tuning_->counterDamage;
		position_ = ComputeGuardTarget(lastContext_);
		BeginBrace();
	}
}

void Companion::StartEnding(const Vector3& playerPosition, float playerYaw)
{
	lastContext_.playerPosition = playerPosition;
	lastContext_.playerYaw = playerYaw;
	facingYaw_ = playerYaw;
	state_ = CompanionState::Follow;
	ending_ = true;
	endingGlow_ = 0.0f;
	position_ = ComputeEndingTarget(lastContext_);
}

void Companion::OnJustDodge()
{
	body_.PlayEmote(CompanionEmote::Joy);
	if (tuning_ && tuning_->justDodgeSupport && IsIdleState())
	{
		pendingKind_ = CompanionStrikeKind::Counter;
		pendingDamage_ = tuning_->justDodgeSupportDamage;
		BeginBrace();
	}
}

bool Companion::RequestAssist()
{
	if (!tuning_)
	{
		return false;
	}
	if (UsesCharge() && lastContext_.bindHold)
	{
		// 連続攻撃を返している途中に、ためた分を普通の支援で使わない
		bindQueued_ = true;
		return false;
	}
	if (IsBindReady())
	{
		charge_ = 0;
		++assistCount_;
		BeginDash(CompanionStrikeKind::Bind, lastContext_);
		return true;
	}
	if (!IsIdleState() || (UsesCharge() ? charge_ < GetChargeMax() : cooldownRemaining_ > 0.0f))
	{
		return false;
	}
	if (UsesCharge())
	{
		charge_ = 0;
	}
	else
	{
		cooldownRemaining_ = tuning_->assistCooldownSec;
	}
	++assistCount_;
	BeginDash(CompanionStrikeKind::Assist, lastContext_);
	return true;
}

bool Companion::AddCharge()
{
	if (!UsesCharge())
	{
		return false;
	}
	sinceDefend_ = 0.0f;
	// 演出が始まったかは次の Update で分かる。それまでの一瞬だけ縛れてしまうのを防ぐ
	lastContext_.bindHold = true;
	if (charge_ >= GetChargeMax())
	{
		return false;
	}
	++charge_;
	return charge_ >= GetChargeMax();
}

bool Companion::IsBindReady() const
{
	return tuning_ && UsesCharge() && !lastContext_.bindHold && charge_ >= GetChargeMax() && sinceDefend_ <= tuning_->bindWindowSec && lastContext_.bossCanBind;
}

bool Companion::IsBindWaiting() const
{
	return tuning_ && UsesCharge() && lastContext_.bindHold && charge_ >= GetChargeMax() && sinceDefend_ <= tuning_->bindWindowSec;
}

float Companion::GetBindWindowRemaining() const
{
	return IsBindReady() ? (std::max)(tuning_->bindWindowSec - sinceDefend_, 0.0f) : 0.0f;
}

void Companion::ResolveBind(bool bound)
{
	if (!bound)
	{
		// 着く前に移行や撃破へ入った。使わなかったことにする
		charge_ = UsesCharge() ? GetChargeMax() : 0;
		state_ = CompanionState::Return;
		return;
	}
	state_ = CompanionState::Bind;
	bindSec_ = 0.0f;
	bindWarned_ = false;
	sinceStrike_ = 0.0f;
}

void Companion::PoseUnion(const Vector3& position, float yaw, float scale, float charge)
{
	state_ = CompanionState::Union;
	position_ = position;
	unionYaw_ = yaw;
	unionScale_ = scale;
	unionCharge_ = charge;
}

void Companion::EndUnion()
{
	if (state_ == CompanionState::Union)
	{
		state_ = CompanionState::Return;
		body_.PlayEmote(CompanionEmote::Joy);
	}
}

void Companion::UpdateBind(float dt, const CompanionContext& context)
{
	if (!context.bossBound)
	{
		// 核を斬りきった・時間切れ・移行・撃破。どれも弾けて戻って喜ぶ
		shockCenter_ = { position_.x, kRingHeight, position_.z };
		shockRadius_ = kBindBurstRadius;
		sinceShock_ = 0.0f;
		sinceStrike_ = 0.0f;
		strikeRemaining_ = tuning_->strikeHoldSec;
		state_ = CompanionState::Strike;
		body_.PlayEmote(CompanionEmote::Joy);
		SoundBoard::GetInstance().Play("companion_assist", 1.0f, kBindEndSemitones);
		return;
	}
	const float strain = context.bindRemainingSec <= tuning_->bindWarnSec ? 1.0f : kBindStrain;
	const Vector3 jitter = { std::sin(bindSec_ * kBindJitterSpeed) * kBindJitter * strain, 0.0f, 0.0f };
	SmoothTo(ComputeBindTarget(context) + jitter, tuning_->guardSharpness, dt);
	if (!bindWarned_ && context.bindRemainingSec <= tuning_->bindWarnSec)
	{
		bindWarned_ = true;
		sinceCheer_ = 0.0f;
		SoundBoard::GetInstance().Play("companion_assist", 1.0f, kBindWarnSemitones);
	}
}

Vector3 Companion::ComputeBindTarget(const CompanionContext& context)
{
	Vector3 forward;
	Vector3 right;
	ForwardRight(context.bossYaw, forward, right);
	return Vector3{ context.bossPosition.x, kBindHeight, context.bossPosition.z } + forward * kBindForward;
}

Vector3 Companion::ComputeBindArm(const CompanionContext& context, float side)
{
	Vector3 forward;
	Vector3 right;
	ForwardRight(context.bossYaw, forward, right);
	return Vector3{ context.bossPosition.x, kBindArmHeight, context.bossPosition.z } + right * (kBindArmSide * side);
}

void Companion::UpdateBindRings()
{
	const bool shown = state_ == CompanionState::Bind;
	for (size_t i = 0; i < bindRings_.size(); ++i)
	{
		KCE::GameObject* ring = bindRings_[i];
		if (!ring)
		{
			continue;
		}
		ring->SetVisible(shown);
		if (!shown)
		{
			continue;
		}
		// 大きく開いた輪が、腕へ締まる
		const float close = std::pow(1.0f - std::clamp(bindSec_ / kBindCloseSec, 0.0f, 1.0f), kFlashFadePower);
		const float size = kBindRingScale * (1.0f + (kBindOpenScale - 1.0f) * close);
		const float side = i == 0 ? 1.0f : -1.0f;
		ring->SetPosition(ComputeBindArm(lastContext_, side));
		// 輪を立てて、腕を通す向きにする
		ring->SetRotation({ kTwoPi * 0.25f, lastContext_.bossYaw + kTwoPi * 0.25f, 0.0f });
		ring->SetScale({ size, size, size });
		const Vector4 color = GetBindColor(bindWarned_, bindSec_);
		ring->SetColor({ color.x * kBindRingTint.x, color.y * kBindRingTint.y, color.z * kBindRingTint.z, 1.0f });
	}
}

bool Companion::ConsumeStrike(CompanionStrike& outStrike)
{
	if (!hasStrike_)
	{
		return false;
	}
	outStrike = strike_;
	hasStrike_ = false;
	return true;
}

float Companion::GetCooldownRatio() const
{
	if (!tuning_ || tuning_->assistCooldownSec <= 0.0f)
	{
		return 0.0f;
	}
	return std::clamp(cooldownRemaining_ / tuning_->assistCooldownSec, 0.0f, 1.0f);
}

void Companion::BeginBrace()
{
	state_ = CompanionState::Brace;
	braceRemaining_ = tuning_->counterDelaySec;
}

void Companion::BeginDash(CompanionStrikeKind kind, const CompanionContext& context)
{
	dashKind_ = kind;
	dashDamage_ = kind == CompanionStrikeKind::Bind ? 0 : kind == CompanionStrikeKind::Assist ? tuning_->assistDamage : pendingDamage_;

	Vector3 forward;
	Vector3 right;
	ForwardRight(context.playerYaw, forward, right);
	if (kind == CompanionStrikeKind::Bind)
	{
		dashTarget_ = ComputeBindTarget(context);
	}
	else if (context.hasEnemy)
	{
		dashTarget_ = context.enemyPosition;
	}
	else
	{
		// 敵がいなければ主人公の前方へ（支援のときだけ。反撃は飛ばない）
		dashTarget_ = context.playerPosition + forward * tuning_->assistFallbackDistance;
		dashTarget_.y = kDashFallbackHeight;
	}
	dashDirection_ = NormalizeXZ(dashTarget_ - position_, forward);
	state_ = CompanionState::Dash;
}

void Companion::EmitStrike(const CompanionContext& context)
{
	(void)context;
	strike_.kind = dashKind_;
	strike_.center = position_;
	strike_.radius = dashKind_ == CompanionStrikeKind::Assist ? tuning_->assistRadius : tuning_->counterRadius;
	strike_.damage = dashDamage_;
	strike_.direction = dashDirection_;
	hasStrike_ = true;
	if (dashKind_ == CompanionStrikeKind::Bind)
	{
		// このまま取り付く。返事は ResolveBind で受ける
		state_ = CompanionState::Return;
		return;
	}

	// 衝撃波の輪と攻撃の光
	shockCenter_ = { position_.x, kRingHeight, position_.z };
	shockRadius_ = strike_.radius;
	sinceShock_ = 0.0f;
	sinceStrike_ = 0.0f;

	strikeRemaining_ = tuning_->strikeHoldSec;
	state_ = CompanionState::Strike;
}

void Companion::SmoothTo(const Vector3& target, float sharpness, float dt)
{
	if (sharpness <= 0.0f)
	{
		position_ = target;
		return;
	}
	if (dt <= kMinDelta)
	{
		// ヒットストップ中は動かさない
		return;
	}
	const float t = 1.0f - std::exp(-sharpness * dt);
	position_ += (target - position_) * t;
}

bool Companion::MoveTowards(const Vector3& target, float speed, float dt)
{
	const Vector3 diff = target - position_;
	const float distance = diff.Length();
	const float step = speed * dt;
	if (distance <= step || distance < kDirectionEpsilon)
	{
		position_ = target;
		return true;
	}
	position_ += diff * (step / distance);
	return false;
}

void Companion::ClampToArena()
{
	position_.x = std::clamp(position_.x, -arenaLimit_, arenaLimit_);
	position_.z = std::clamp(position_.z, -arenaLimit_, arenaLimit_);
	position_.y = (std::max)(position_.y, kBodySize);
}

void Companion::UpdateCombatSide(float dt, const CompanionContext& context)
{
	if (!IsCombat(context))
	{
		return;
	}
	Vector3 viewForward;
	Vector3 viewRight;
	ForwardRight(context.viewYaw, viewForward, viewRight);
	const Vector3 toEnemy = context.enemyPosition - context.playerPosition;
	const float lateral = toEnemy.x * viewRight.x + toEnemy.z * viewRight.z;
	// 敵がはっきり左右に寄ったときだけ移る（真ん中あたりで行ったり来たりしない）
	// 倒した瞬間は狙う相手が替わる。少し待ってから移れば、はじける体の前を横切らない
	const float wanted = lateral > 0.0f ? -1.0f : 1.0f;
	const bool wants = context.hasEnemy && std::abs(lateral) > tuning_->combatSideSwitchMeters && wanted != combatSide_;
	sideWaitSec_ = wants ? sideWaitSec_ + dt : 0.0f;
	if (sideWaitSec_ >= kSideSwitchWaitSec)
	{
		combatSide_ = wanted;
		sideWaitSec_ = 0.0f;
	}
	// 壁際で外にはみ出す側は使わない（壁で押し戻されて、自機に重なる）
	const auto isInside = [&](float side)
	{
		const Vector3 p = context.playerPosition + viewRight * (side * tuning_->combatSideMeters);
		return std::abs(p.x) <= arenaLimit_ && std::abs(p.z) <= arenaLimit_;
	};
	if (!isInside(combatSide_) && isInside(-combatSide_))
	{
		combatSide_ = -combatSide_;
	}
	combatSideBlend_ += (combatSide_ - combatSideBlend_) * (1.0f - std::exp(-tuning_->combatSideSharpness * dt));
}

Vector3 Companion::ComputeCombatTarget(const CompanionContext& context) const
{
	Vector3 viewForward;
	Vector3 viewRight;
	ForwardRight(context.viewYaw, viewForward, viewRight);
	const Vector3 ground = { context.playerPosition.x, 0.0f, context.playerPosition.z };
	const float dip = kSideSwitchDip * (1.0f - std::abs(combatSideBlend_));
	const float height = tuning_->combatHeight + std::sin(bobPhase_) * tuning_->bobAmplitude - dip;
	return ground - viewForward * tuning_->combatBackMeters + viewRight * (combatSideBlend_ * tuning_->combatSideMeters)
		+ Vector3{ 0.0f, height, 0.0f };
}

Vector3 Companion::ComputeEndingTarget(const CompanionContext& context) const
{
	Vector3 forward;
	Vector3 right;
	ForwardRight(context.playerYaw, forward, right);
	const float bob = tuning_ ? std::sin(bobPhase_) * tuning_->bobAmplitude : 0.0f;
	const Vector3 ground = { context.playerPosition.x, 0.0f, context.playerPosition.z };
	return ground + right * kEndingSide + forward * kEndingFront + Vector3{ 0.0f, kEndingHeight + kEndingRise * endingGlow_ + bob, 0.0f };
}

Vector3 Companion::ComputeFollowTarget(const CompanionContext& context) const
{
	if (ending_)
	{
		return ComputeEndingTarget(context);
	}
	if (tuning_ && IsCombat(context))
	{
		return ComputeCombatTarget(context);
	}
	Vector3 forward;
	Vector3 right;
	ForwardRight(context.playerYaw, forward, right);
	const Vector3 ground = { context.playerPosition.x, 0.0f, context.playerPosition.z };
	const float bob = tuning_ ? std::sin(bobPhase_) * tuning_->bobAmplitude : 0.0f;
	const float distance = tuning_ ? tuning_->followDistance : 0.0f;
	const float side = tuning_ ? tuning_->followSideMeters : 0.0f;
	const float height = tuning_ ? tuning_->followHeight : 0.0f;
	return ground - forward * distance + right * side + Vector3{ 0.0f, height + bob, 0.0f };
}

Vector3 Companion::ComputeGuardCenter(const CompanionContext& context) const
{
	Vector3 forward;
	Vector3 right;
	ForwardRight(context.playerYaw, forward, right);
	const Vector3 ground = { context.playerPosition.x, 0.0f, context.playerPosition.z };
	const float bob = std::sin(bobPhase_) * tuning_->bobAmplitude;
	const float height = (std::max)(tuning_->guardHeight + bob, kGuardRingRadius + kGuardRingClearance);
	return ground + forward * tuning_->guardDistance + Vector3{ 0.0f, height, 0.0f };
}

Vector3 Companion::ComputeGuardTarget(const CompanionContext& context) const
{
	const Vector3 center = ComputeGuardCenter(context);
	if (!IsCombat(context))
	{
		return center;
	}
	// 魔法陣は前に出したまま、体だけ自機の脇に付く
	Vector3 viewForward;
	Vector3 viewRight;
	ForwardRight(context.viewYaw, viewForward, viewRight);
	const Vector3 beside = context.playerPosition + viewRight * (combatSideBlend_ * tuning_->guardSideMeters);
	return { beside.x, center.y, beside.z };
}

float Companion::GetBoltCharge() const
{
	if (!tuning_ || tuning_->boltIntervalSec <= 0.0f || tuning_->boltChargeSec <= 0.0f || boltFlying_ || state_ != CompanionState::Follow
		|| !lastContext_.hasEnemy || (lastContext_.enemyPosition - position_).Length() > tuning_->boltRange)
	{
		return 0.0f;
	}
	return std::clamp(1.0f - boltWait_ / tuning_->boltChargeSec, 0.0f, 1.0f);
}

CompanionMotion Companion::SelectMotion() const
{
	const bool assist = dashKind_ != CompanionStrikeKind::Counter;
	switch (state_)
	{
	case CompanionState::Guard:
		return CompanionMotion::Guard;
	case CompanionState::Brace:
		return CompanionMotion::Brace;
	case CompanionState::Dash:
		return assist ? CompanionMotion::AssistDash : CompanionMotion::CounterDash;
	case CompanionState::Strike:
		return assist ? CompanionMotion::AssistStrike : CompanionMotion::CounterStrike;
	case CompanionState::Bind:
		return CompanionMotion::Brace;
	case CompanionState::Union:
		return unionCharge_ >= 0.0f ? CompanionMotion::UnionReady : CompanionMotion::UnionSlash;
	case CompanionState::Follow:
	case CompanionState::Return:
		break;
	}
	return GetBoltCharge() > 0.0f ? CompanionMotion::BoltCharge : CompanionMotion::Idle;
}

void Companion::ApplyVisual(float realDt)
{
	// 状態ごとの基本色と大きさ
	Vector4 color = kFollowColor;
	float scale = 1.0f;
	switch (state_)
	{
	case CompanionState::Follow:
	case CompanionState::Return:
		break;
	case CompanionState::Guard:
	case CompanionState::Brace:
		color = kGuardColor;
		scale = kGuardScale;
		break;
	case CompanionState::Dash:
		color = kDashColor;
		scale = kDashScale;
		break;
	case CompanionState::Strike:
		color = kDashColor;
		scale = kStrikeScale;
		break;
	case CompanionState::Bind:
		color = GetBindColor(bindWarned_, bindSec_);
		scale = kBindBodyScale;
		break;
	case CompanionState::Union:
		color = kUnionColor;
		scale = unionScale_;
		break;
	}

	// 戦闘中は抑える。飛び込みと攻撃の瞬間だけはそのまま光らせる
	if (state_ != CompanionState::Dash && state_ != CompanionState::Strike && state_ != CompanionState::Bind && state_ != CompanionState::Union)
	{
		color = Scaled(color, bodyScale_);
	}

	// ボス戦で呼べる間は、全身が輝く
	color = Mix(color, kChargedColor, chargeGlow_);
	scale *= 1.0f + kChargedSwell * chargeGlow_;

	// 受け止め・攻撃・支援が使える合図の光（なめらかに戻る）。いちばん強いものを使う
	const auto flash = [](float since, float duration)
	{
		return since < duration ? std::pow(1.0f - since / duration, kFlashFadePower) : 0.0f;
	};
	const float flashMix = (std::max)({ flash(sinceReact_, kReactFlashSec), flash(sinceStrike_, kStrikeFlashSec), flash(sinceReady_, kReadyFlashSec), flash(sinceCheer_, kCheerFlashSec) });
	if (flashMix > 0.0f)
	{
		color = Mix(color, { kFlashRgb.x, kFlashRgb.y, kFlashRgb.z, 1.0f }, flashMix);
		scale *= 1.0f + flashMix * 0.5f;
	}
	// 吸い込んだ力で光る
	color = Scaled(color, 1.0f + kEndingGlowGain * endingGlow_);
	scale *= 1.0f + kEndingGlowSwell * endingGlow_;
	const float size = kBodySize * scale;

	CompanionBodyInput body;
	body.position = position_;
	body.size = size;
	body.color = color;
	body.motion = SelectMotion();
	body.calm = !lastContext_.hasEnemy;
	body.charge = state_ == CompanionState::Brace && tuning_ && tuning_->counterDelaySec > 0.0f
		? std::clamp(1.0f - braceRemaining_ / tuning_->counterDelaySec, 0.0f, 1.0f) : GetBoltCharge();
	if (state_ == CompanionState::Bind)
	{
		body.charge = bindWarned_ ? 1.0f : kBindStrain;
	}
	// 突撃中は進む向き、撃つ前後は敵の向き、ほかは主人公と同じ向き
	body.yaw = facingYaw_;
	if (state_ == CompanionState::Dash || state_ == CompanionState::Strike)
	{
		body.yaw = std::atan2(dashDirection_.x, dashDirection_.z);
	}
	else if (state_ == CompanionState::Bind)
	{
		// 踏ん張る顔が見えるように、ボスを背にする
		body.yaw = lastContext_.bossYaw;
	}
	else if (state_ == CompanionState::Union)
	{
		body.yaw = unionYaw_;
		body.charge = (std::max)(unionCharge_, 0.0f);
	}
	else if (lastContext_.hasEnemy && (body.motion == CompanionMotion::BoltCharge || boltFlying_))
	{
		const Vector3 toEnemy = lastContext_.enemyPosition - position_;
		body.yaw = std::atan2(toEnemy.x, toEnemy.z);
	}
	body_.Update(realDt, body);
	UpdateBindRings();
	if (halo_)
	{
		halo_->SetPosition(position_ + body_.GetOffset() - Vector3{ 0.0f, size * kHaloDrop, 0.0f });
		halo_->SetRotation({ std::sin(bobPhase_) * kHaloTilt, haloAngle_, 0.0f });
		const float haloSize = size * kHaloScale * (state_ == CompanionState::Union ? kUnionHaloRatio : 1.0f);
		halo_->SetScale({ haloSize, haloSize, haloSize });
		// 大きいと金色が目立って、パリィの輪に見える。縛りの輪と同じ色にする
		halo_->SetColor(state_ == CompanionState::Union ? Vector4{ kBindColor.x * kBindRingTint.x, kBindColor.y * kBindRingTint.y, kBindColor.z * kBindRingTint.z, 1.0f } : color);
	}
}

void Companion::HideVisual()
{
	// 粒のエフェクトも残るので、まとめて床の下へ送る
	const Vector3 away = { position_.x, kHiddenHeight, position_.z };
	body_.MoveTo(away);
	if (halo_)
	{
		halo_->SetPosition(away);
	}
	for (KCE::GameObject* ring : bindRings_)
	{
		if (ring)
		{
			ring->SetVisible(false);
		}
	}
	if (aura_)
	{
		aura_->SetPosition(away);
	}
	if (bolt_)
	{
		bolt_->SetPosition(away);
	}
}

void Companion::DrawLines() const
{
	if (!tuning_)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	Vector3 forward;
	Vector3 right;
	ForwardRight(facingYaw_, forward, right);

	// まわりを漂う光の粒
	for (int i = 0; i < kMoteCount; ++i)
	{
		const float angle = haloAngle_ + kTwoPi * static_cast<float>(i) / static_cast<float>(kMoteCount);
		const float height = std::sin(angle * 2.0f + bobPhase_) * kBodySize;
		const Vector3 mote = position_ + Vector3{ std::cos(angle) * kMoteRadius, height, std::sin(angle) * kMoteRadius };
		lines->DrawLine(mote, mote + Vector3{ 0.0f, kMoteLength, 0.0f }, Scaled(i % 2 == 0 ? kMoteColor : kMoteGemColor, lightScale_));
	}
	// 溜めた力があふれる光の筋
	for (int i = 0; endingGlow_ > 0.0f && i < kEndingRayCount; ++i)
	{
		const float angle = haloAngle_ + kTwoPi * static_cast<float>(i) / static_cast<float>(kEndingRayCount);
		const float flicker = 0.5f + 0.5f * std::sin(angle * 5.0f + bobPhase_ * 3.0f); // 筋ごとに長さを変える（見た目だけの係数）
		const Vector3 dir = right * std::cos(angle) + Vector3{ 0.0f, std::sin(angle), 0.0f };
		lines->DrawLine(position_ + dir * kEndingRayStart, position_ + dir * (kEndingRayStart + kEndingRayLength * endingGlow_ * flicker), Scaled(kEndingRayColor, (std::min)(endingGlow_, 1.0f)));
	}
	// 呼べる間の輝き
	for (int i = 0; chargeGlow_ > kDirectionEpsilon && i < kChargeRayCount; ++i)
	{
		const float angle = haloAngle_ + kTwoPi * static_cast<float>(i) / static_cast<float>(kChargeRayCount);
		const float flicker = 0.5f + 0.5f * std::sin(angle * 5.0f + bobPhase_ * 3.0f); // 筋ごとに長さを変える（見た目だけの係数）
		const Vector3 dir = right * std::cos(angle) + Vector3{ 0.0f, std::sin(angle), 0.0f };
		lines->DrawLine(position_ + dir * kChargeRayStart, position_ + dir * (kChargeRayStart + kChargeRayLength * flicker), Scaled(kBindColor, chargeGlow_));
	}
	// 両腕の輪まで張った光の糸
	for (int arm = 0; state_ == CompanionState::Bind && arm < static_cast<int>(bindRings_.size()); ++arm)
	{
		const Vector3 end = ComputeBindArm(lastContext_, arm == 0 ? 1.0f : -1.0f);
		for (int i = 0; i < kBindThreadCount; ++i)
		{
			const float offset = kBindThreadGap * static_cast<float>(i - kBindThreadCount / 2);
			lines->DrawLine(position_ + Vector3{ 0.0f, offset, 0.0f }, end + Vector3{ 0.0f, offset, 0.0f }, GetBindColor(bindWarned_, bindSec_));
		}
	}
	// 光の弾の尾
	if (boltFlying_)
	{
		const Vector3 back = NormalizeXZ(position_ - boltPosition_, forward) * kBoltTailLength;
		for (int i = -1; i <= 1; ++i)
		{
			const Vector3 head = boltPosition_ + Vector3{ 0.0f, kBoltTailWidth * static_cast<float>(i), 0.0f };
			lines->DrawLine(head, head + back, kMoteColor);
		}
	}
	// 突撃の尾
	if (state_ == CompanionState::Dash)
	{
		for (int i = 0; i < kTailCount; ++i)
		{
			const float offset = static_cast<float>(i - kTailCount / 2) / static_cast<float>(kTailCount / 2);
			const Vector3 head = position_ + right * (offset * kTailSpread);
			lines->DrawLine(head, head - dashDirection_ * (kTailLength * (1.0f - 0.6f * std::abs(offset))), i % 2 == 0 ? kMoteColor : kMoteGemColor);
		}
	}

	// ガードの輪（盾のように主人公の前で正面を向く）
	if (state_ == CompanionState::Guard || state_ == CompanionState::Brace)
	{
		DrawMagicCircle(ComputeGuardCenter(lastContext_), right, kGuardRingRadius, kGuardRingColor);
	}
	// 受け止めの輪（PARRY! に添える。広がりながら消える）
	if (sinceReact_ < kReactRingSec)
	{
		const float t = sinceReact_ / kReactRingSec;
		DrawShieldRing(reactCenter_, right, kReactRingStartRadius + kReactRingGrow * t, Scaled(kReactRingColor, 1.0f - t));
	}
	// 衝撃波の輪（攻撃の地点から、当たり範囲まで広がる）
	for (int ring = 0; ring < kShockRingCount; ++ring)
	{
		const float age = sinceShock_ - kShockRingDelaySec * static_cast<float>(ring);
		if (age < 0.0f || age >= kShockSec)
		{
			continue;
		}
		const float t = age / kShockSec;
		const float radius = shockRadius_ * (kShockStartRatio + (1.0f - kShockStartRatio) * t);
		DrawCircleXZ(shockCenter_, radius, Scaled(kShockRingColor, 1.0f - t));
	}
	// 当たり範囲の縁から光の柱を立てる
	if (sinceShock_ < kShockSec)
	{
		const float t = sinceShock_ / kShockSec;
		for (int i = 0; i < kShockPillarCount; ++i)
		{
			const float angle = kTwoPi * static_cast<float>(i) / static_cast<float>(kShockPillarCount);
			const Vector3 base = shockCenter_ + Vector3{ std::cos(angle) * shockRadius_, 0.0f, std::sin(angle) * shockRadius_ };
			lines->DrawLine(base, base + Vector3{ 0.0f, kShockPillarHeight * (1.0f - t), 0.0f }, Scaled(kShockRingColor, 1.0f - t));
		}
	}

	if (!tuning_->showDebug)
	{
		return;
	}
	// 追従の目標位置（十字）
	const Vector3 c = lastFollowTarget_;
	lines->DrawLine({ c.x - kDebugCrossSize, c.y, c.z }, { c.x + kDebugCrossSize, c.y, c.z }, kDebugTargetColor);
	lines->DrawLine({ c.x, c.y - kDebugCrossSize, c.z }, { c.x, c.y + kDebugCrossSize, c.z }, kDebugTargetColor);
	lines->DrawLine({ c.x, c.y, c.z - kDebugCrossSize }, { c.x, c.y, c.z + kDebugCrossSize }, kDebugTargetColor);
	// 飛ぶ先への線
	if (state_ == CompanionState::Dash)
	{
		lines->DrawLine(position_, dashTarget_, kDebugLineColor);
		DrawCircleXZ({ dashTarget_.x, kRingHeight, dashTarget_.z }, kStrikeTriggerMeters, kDebugLineColor);
	}
}
