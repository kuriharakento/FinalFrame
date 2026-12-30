#include "BossEncounter.h"
#include "feedback/EffectLayers.h"
#include "EnemyModel.h"
#include "ui/LoadPump.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

#include "base/Camera.h"
#include "base/Logger.h"
#include "feedback/GameClockNames.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "manager/graphics/LineManager.h"
#include "time/TimeManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 調整値・攻撃の表・演出の置き場（application/Resources からの相対）
constexpr char kTuningPath[] = "json/arena/boss.json";
constexpr char kAttackTablePath[] = "json/arena/boss_attacks.json";
constexpr const char* kProfilePaths[] = {
	"json/arena/hit/boss_phase.json",
	"json/arena/hit/boss_down.json",
	"json/arena/hit/boss_defeat.json",
	"json/arena/hit/boss_defeat_burst.json",
	"json/arena/hit/boss_deflect.json",
	"json/arena/hit/boss_core_break.json",
};
constexpr const char* kProfileLabels[] = {
	"フェーズ移行（ヒットストップ・シェイク・フラッシュ）",
	"ダウンに入った瞬間",
	"撃破の瞬間（長いヒットストップ）",
	"砕ける瞬間（大きなシェイク）",
	"硬い体に弾かれた瞬間",
	"核が砕けた瞬間",
};

// スポーン: プレイヤーからアリーナの中心側へこの距離（m）。壁際には余白を取る
constexpr float kSpawnDistance = 10.0f;
constexpr float kSpawnMargin = 2.0f;
constexpr float kDirectionEpsilon = 0.001f;
constexpr float kMinDuration = 1e-4f;
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
// 体の球の高さ（体の中心。当たり判定は水平に近い球どうしで見る）
constexpr float kBodyCenterHeight = 1.8f;
// 砕ける体の色と、重ねる演出の大きさ（雑魚を 1 とする）
constexpr Vector3 kShatterColor = { 0.55f, 0.10f, 0.85f };
constexpr float kShatterLayerScale = 2.4f;
// フェーズ2と砕ける瞬間の閃光の大きさ（CyberBurst の倍率）
constexpr float kPhaseBurstSize = 2.5f;
constexpr float kShatterBurstSize = 4.0f;
// 縛った瞬間と、核が砕けた瞬間の閃光の大きさ
constexpr float kBindBurstSize = 1.6f;
constexpr float kCoreBurstSize = 3.0f;

// 破片（砕けたときに飛ぶ）。ノイズ兵より大きく、速く、長く残る
constexpr Vector3 kDebrisHiddenPosition = { 0.0f, -100.0f, 0.0f };
constexpr float kDebrisMinSize = 0.2f;
constexpr float kDebrisMaxSize = 0.55f;
constexpr float kDebrisMinLife = 1.0f;
constexpr float kDebrisMaxLife = 1.8f;
constexpr float kDebrisOutSpeedMin = 3.0f;
constexpr float kDebrisOutSpeedMax = 9.0f;
constexpr float kDebrisUpSpeedMin = 4.0f;
constexpr float kDebrisUpSpeedMax = 11.0f;
constexpr float kDebrisSpinMax = 12.0f;
/** @brief 破片の種類。形と動きの組。枠の番号で順に割り当てる */
struct DebrisKind
{
	const char* model;
	float size;    // 大きさの倍率
	float speed;   // 飛び出す速さの倍率
	float spin;    // 回る速さの倍率
	float gravity; // 落ちる加速（m/s^2）
	float bounce;  // 床で跳ねる強さ
};
constexpr DebrisKind kDebrisKinds[] = {
	{ "debris/shard", 1.3f, 1.3f, 1.4f, 18.0f, 0.2f },  // 尖った欠片。速く飛んで刺さるように止まる
	{ "debris/plate", 1.0f, 0.7f, 0.6f, 7.0f, 0.05f },  // 割れた装甲。ひらひら落ちる
	{ "debris/chunk", 0.6f, 0.9f, 0.8f, 20.0f, 0.45f }, // 塊。重く落ちて跳ねる
};
// 砕ける前の体の範囲（中心から。m）。1点から湧いて見えないように散らす
constexpr float kDebrisSpreadXZ = 0.9f;
constexpr float kDebrisSpreadY = 1.2f;
constexpr float kDebrisGroundFriction = 0.7f;
constexpr float kDebrisShrinkRatio = 0.4f;
constexpr float kDebrisBrighten = 1.8f;
// 破片の半分は、バグっぽいシアンにする
constexpr Vector4 kDebrisAltColor = { 0.3f, 2.6f, 3.2f, 1.0f };
// 宙で止める破片。飛び散ってから止まり始めるまでの秒（敵の時計）と、止まる強さ
constexpr float kHoldStartSec = 0.18f;
constexpr float kHoldSharpness = 7.0f;
// 並べ直すときの範囲。カメラの向きを中心にした左右の角度（ラジアン）、半径と高さ（m）
constexpr float kArrangeHalfAngle = 2.0f;
constexpr float kArrangeRadiusMin = 1.5f;
constexpr float kArrangeRadiusMax = 5.0f;
constexpr float kArrangeHeightMin = 0.4f;
constexpr float kArrangeHeightMax = 3.6f;
constexpr float kArrangeSizeScale = 0.75f;
// 1つが吸い込まれる長さ（全体に対する割合）と、渦を巻く角度（ラジアン）、尾の長さ（割合）
constexpr float kAbsorbSpan = 0.45f;
constexpr float kAbsorbSwirl = 2.6f;
constexpr float kAbsorbTail = 0.16f;
// 尾を太く見せるために重ねる線のずれ（m）
constexpr float kAbsorbTailOffsets[] = { -0.015f, 0.0f, 0.015f };
// 着くころの大きさの割合と、光に変わった色
constexpr float kAbsorbEndSize = 0.25f;
constexpr Vector4 kAbsorbColor = { 1.2f, 3.8f, 2.8f, 1.0f };

// HUD。画面に対する割合とピクセル
constexpr float kHudBarWidthRatio = 0.5f;
constexpr float kHudBarTopRatio = 0.04f;
constexpr float kHudBarHeight = 22.0f;
constexpr float kHudGaugeHeight = 10.0f;
constexpr float kHudGap = 6.0f;
constexpr float kHudNameFontSize = 20.0f;
constexpr float kHudDownFontSize = 44.0f;
constexpr float kHudDownYRatio = 0.14f;
constexpr float kHudOutline = 2.0f;
constexpr float kHudBlinkHz = 6.0f;
// 崩しゲージがこの割合を超えたら「もうすぐダウン」の色にする
constexpr float kHudGaugeNearRatio = 0.8f;
constexpr float kHudMarkerWidth = 2.0f;

// 点と線分（XZ）の距離
float DistanceToSegmentXZ(const Vector3& p, const Vector3& a, const Vector3& b)
{
	const float abx = b.x - a.x;
	const float abz = b.z - a.z;
	const float lengthSq = abx * abx + abz * abz;
	float t = 0.0f;
	if (lengthSq > 1e-6f)
	{
		t = std::clamp(((p.x - a.x) * abx + (p.z - a.z) * abz) / lengthSq, 0.0f, 1.0f);
	}
	const float dx = p.x - (a.x + abx * t);
	const float dz = p.z - (a.z + abz * t);
	return std::sqrt(dx * dx + dz * dz);
}

float Lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}
} // namespace

// ------------------------------------------------------------
// 初期化・後始末
// ------------------------------------------------------------
void BossEncounter::Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, KCE::Camera* camera, KCE::GameObject* player, float arenaLimit)
{
	feedback_ = feedback;
	camera_ = camera;
	player_ = player;
	arenaLimit_ = arenaLimit;

	tuning_.Load(kTuningPath);
	table_.Load(kAttackTablePath);
	for (size_t i = 0; i < kProfileCount; ++i)
	{
		strcpy_s(paths_[i].data(), kPathLength, kProfilePaths[i]);
		LoadHitFeedbackProfile(kProfilePaths[i], profiles_[i]);
	}

	boss_.Create(manager, &tuning_, &table_);
	showcase_.Initialize();

	for (size_t i = 0; i < debris_.size(); ++i)
	{
		Debris& d = debris_[i];
		d.object = manager->CreateGameObject("BossDebris_" + std::to_string(i));
		LoadPump::Tick();
		if (d.object)
		{
			d.object->SetClock(GameClockNames::kEnemy);
			ApplyModel(*d.object, kDebrisKinds[i % std::size(kDebrisKinds)].model);
			d.object->SetPosition(kDebrisHiddenPosition);
			d.object->SetVisible(false);
		}
	}
}

void BossEncounter::Finalize()
{
	// 時計はシーンより長く生きるので、スローを必ず戻す
	RestoreTimeScale();
	defeatPhase_ = DefeatPhase::None;
	cinematicStarted_ = false;
	bodyHidden_ = false;
	showcase_.Reset();
	// GameObject はマネージャーが片付ける。枠の中の参照だけ捨てる
	boss_ = Boss{};
	debris_ = {};
	feedback_ = nullptr;
	camera_ = nullptr;
	player_ = nullptr;
}

void BossEncounter::ApplySlowScale(float scale) const
{
	auto& time = KCE::TimeManager::GetInstance();
	time.SetTimeScale(GameClockNames::kEnemy, scale);
	time.SetTimeScale(GameClockNames::kPlayer, scale);
}

void BossEncounter::RestoreTimeScale()
{
	if (slowApplied_)
	{
		ApplySlowScale(1.0f);
		slowApplied_ = false;
	}
}

// ------------------------------------------------------------
// 出す・消す
// ------------------------------------------------------------
void BossEncounter::Spawn(const Vector3& playerPosition, bool playIntro, int forcedAttack)
{
	if (!feedback_)
	{
		return;
	}
	// いたら置き換える（撃破演出の最中でも止めて、破片も片付ける）
	Despawn();

	// プレイヤーからアリーナの中心側へ。中心にいるときは +Z 側
	Vector3 dir = { -playerPosition.x, 0.0f, -playerPosition.z };
	const float length = std::sqrt(dir.x * dir.x + dir.z * dir.z);
	dir = length > kDirectionEpsilon ? Vector3{ dir.x / length, 0.0f, dir.z / length } : Vector3{ 0.0f, 0.0f, 1.0f };
	const float limit = arenaLimit_ - kSpawnMargin;
	// 出てきた時に最初の一手を決めるので、先に渡しておく
	boss_.SetForcedAttack(forcedAttack);
	boss_.Spawn({ std::clamp(playerPosition.x + dir.x * kSpawnDistance, -limit, limit), 0.0f, std::clamp(playerPosition.z + dir.z * kSpawnDistance, -limit, limit) });
	bodyHidden_ = false;
	debugForcedAttack_ = -1;
	if (playIntro)
	{
		showcase_.StartIntro(boss_.GetPosition(), playerPosition);
		cinematicStarted_ = true;
	}
}

void BossEncounter::Despawn()
{
	RestoreTimeScale();
	defeatPhase_ = DefeatPhase::None;
	cinematicStarted_ = false;
	coreBroken_ = false;
	bodyHidden_ = false;
	showcase_.Reset();
	for (Debris& d : debris_)
	{
		if (d.active && d.object)
		{
			d.object->SetVisible(false);
			d.object->SetPosition(kDebrisHiddenPosition);
		}
		d.active = false;
	}
	debrisArranged_ = false;
	absorb_ = 0.0f;
	if (feedback_ && boss_.IsActive())
	{
		boss_.Despawn(*feedback_);
	}
}

// ------------------------------------------------------------
// 更新
// ------------------------------------------------------------
void BossEncounter::Update(const Vector3& playerPosition)
{
	boss_.Update(playerPosition, arenaLimit_);
	FlushEvents();
	UpdateDebris();
}

void BossEncounter::FlushEvents()
{
	if (boss_.ConsumePhaseShift())
	{
		PlayEventProfile(kProfilePhase, tuning_.eventFeedbackIntensity);
		if (player_)
		{
			showcase_.StartPhaseShift(boss_.GetPosition(), player_->GetPosition());
			cinematicStarted_ = true;
		}
		const Vector3 center = boss_.GetPosition();
		feedback_->Burst({ center.x, kBodyCenterHeight, center.z }, kPhaseBurstSize);
	}
	if (boss_.ConsumeCoreBreak())
	{
		coreBroken_ = true;
		// 合体攻撃があるときは、斬った瞬間に出す
		if (!tuning_.unionEnabled)
		{
			PlayCoreBreak();
		}
	}
	if (boss_.ConsumeDown())
	{
		PlayEventProfile(kProfileDown, tuning_.eventFeedbackIntensity);
	}
}

bool BossEncounter::ConsumeCoreBreak()
{
	const bool value = coreBroken_;
	coreBroken_ = false;
	return value;
}

void BossEncounter::PlayCoreBreak()
{
	PlayEventProfile(kProfileCoreBreak, tuning_.eventFeedbackIntensity);
	if (feedback_)
	{
		feedback_->Burst(boss_.GetCorePosition(), kCoreBurstSize, CyberBurst::Tone::Bind);
	}
}

void BossEncounter::PlayEventProfile(ProfileKind kind, float intensity)
{
	if (!feedback_)
	{
		return;
	}
	HitContext context;
	context.attacker = player_;
	context.target = boss_.GetGameObject();
	context.intensity = intensity;
	feedback_->Play(profiles_[kind], context);
}

bool BossEncounter::ConsumeCinematicStart()
{
	const bool value = cinematicStarted_;
	cinematicStarted_ = false;
	return value;
}

void BossEncounter::StartDefeat(const HitContext& context)
{
	defeatPhase_ = DefeatPhase::HitStop;
	defeatTimer_ = 0.0f;
	cinematicStarted_ = true;
	RestoreTimeScale();
	if (player_)
	{
		showcase_.StartFinish(boss_.GetPosition(), player_->GetPosition(), tuning_.defeatSlowDelaySec + tuning_.defeatSlowSec);
	}
	if (feedback_)
	{
		HitContext c = context;
		c.target = boss_.GetGameObject();
		c.intensity = tuning_.defeatFeedbackIntensity;
		// とどめの前の色（ダウンの青など）ではなく、倒れた体の色で光らせる
		c.flashTint = boss_.GetFlashTint();
		feedback_->Play(profiles_[kProfileDefeat], c);
	}
}

void BossEncounter::ApplyCinematic()
{
	// 撃破演出の最中は、そちらが時計の倍率を持つ
	if (defeatPhase_ == DefeatPhase::None)
	{
		float scale = 1.0f;
		if (showcase_.GetTimeScale(scale))
		{
			ApplySlowScale(scale);
			slowApplied_ = true;
		}
		else
		{
			RestoreTimeScale();
		}
	}
}

void BossEncounter::UpdateRealTime()
{
	showcase_.Update(KCE::RealClock().GetDeltaTime());
	if (defeatPhase_ == DefeatPhase::None)
	{
		return;
	}
	const float dt = KCE::RealClock().GetDeltaTime();
	defeatTimer_ += dt;
	const float slowScale = std::clamp(tuning_.defeatSlowScale, 0.01f, 1.0f);

	switch (defeatPhase_)
	{
	case DefeatPhase::HitStop:
		// ヒットストップの間は待つ。終わったらスローとズームへ
		if (defeatTimer_ >= tuning_.defeatSlowDelaySec)
		{
			defeatPhase_ = DefeatPhase::Slow;
			defeatTimer_ = 0.0f;
			ApplySlowScale(slowScale);
			slowApplied_ = true;
			if (camera_ && tuning_.defeatZoomFovDegrees != 0.0f && tuning_.defeatZoomSec > 0.0f)
			{
				camera_->StartZoom(tuning_.defeatZoomFovDegrees * kDegToRad, tuning_.defeatZoomSec);
			}
		}
		break;
	case DefeatPhase::Slow:
		// 他の演出が倍率を書き換えても、毎フレーム掛け直す
		ApplySlowScale(slowScale);
		if (defeatTimer_ >= tuning_.defeatSlowSec)
		{
			// 砕ける。体を隠して、破片を飛ばして、大きなシェイク
			const Vector3 center = boss_.GetPosition();
			boss_.HideBody();
			bodyHidden_ = true;
			SpawnDebris({ center.x, kBodyCenterHeight, center.z });
			showcase_.Shatter();
			if (feedback_)
			{
				HitContext c;
				c.intensity = tuning_.defeatFeedbackIntensity;
				feedback_->Play(profiles_[kProfileBurst], c);
				// 砕ける閃光を、高さを変えて重ねる
				feedback_->Burst({ center.x, kBodyCenterHeight, center.z }, kShatterBurstSize);
				EffectLayers::GetInstance().PlayDeath({ center.x, kBodyCenterHeight, center.z }, kShatterColor, kShatterLayerScale);
				feedback_->Burst({ center.x, kBodyCenterHeight * 2.0f, center.z }, kPhaseBurstSize);
			}
			defeatPhase_ = DefeatPhase::Shatter;
			defeatTimer_ = 0.0f;
		}
		break;
	case DefeatPhase::Shatter:
	{
		// スローが元の速さへ戻っていく
		const float u = std::clamp(defeatTimer_ / (std::max)(tuning_.defeatSlowReturnSec, kMinDuration), 0.0f, 1.0f);
		ApplySlowScale(Lerp(slowScale, 1.0f, u));
		if (u >= 1.0f)
		{
			RestoreTimeScale();
			defeatPhase_ = DefeatPhase::None;
			if (feedback_)
			{
				boss_.Despawn(*feedback_);
			}
		}
		break;
	}
	case DefeatPhase::None:
		break;
	}
}

// ------------------------------------------------------------
// プレイヤーの攻撃を受ける
// ------------------------------------------------------------
bool BossEncounter::OverlapsSphere(const Vector3& center, float radius) const
{
	if (!boss_.IsAlive())
	{
		return false;
	}
	// 高さの違い（プレイヤーの腰とボスの胸）で外れないように、水平だけで見る
	const Vector3 pos = boss_.GetPosition();
	const float dx = pos.x - center.x;
	const float dz = pos.z - center.z;
	const float reach = radius + tuning_.bodyRadius;
	return dx * dx + dz * dz <= reach * reach;
}

void BossEncounter::ApplyPlayerHit(int damage, float counterMultiplier, bool counterActive, HitContext context, const HitFeedbackProfile& profile, float gaugeScale)
{
	if (!feedback_ || !boss_.IsAlive())
	{
		return;
	}
	context.target = boss_.GetGameObject();
	context.flashTint = boss_.GetFlashTint();
	// 剣だけが核に深く入る。お供や必殺技の当たりには掛けない
	const float multiplier = boss_.IsBound() ? (std::max)(counterMultiplier, tuning_.coreDamageMultiplier) : counterMultiplier;
	const Boss::HitResult result = boss_.TakeHit(damage, multiplier);
	if (result == Boss::HitResult::Ignored)
	{
		return;
	}
	if (result == Boss::HitResult::Killed)
	{
		StartDefeat(context);
		return;
	}
	feedback_->Play(profile, context);
	// 反撃の窓の最中に当てると、崩しゲージが多く溜まる
	boss_.AddStagger((counterActive ? tuning_.staggerOnCounterHit : tuning_.staggerOnHit) * gaugeScale);
	FlushEvents();
}

void BossEncounter::PlayDeflect(HitContext context, const Vector3& recoilDirection, float recoilScale)
{
	if (!feedback_)
	{
		return;
	}
	boss_.StartRecoil(recoilDirection, recoilScale * tuning_.deflectRecoilScale);
	context.target = boss_.GetGameObject();
	context.intensity = tuning_.deflectFeedbackIntensity;
	feedback_->Play(profiles_[kProfileDeflect], context);
}

bool BossEncounter::StartBind()
{
	if (!feedback_ || !boss_.StartBind())
	{
		return false;
	}
	feedback_->Burst(boss_.GetCorePosition(), kBindBurstSize, CyberBurst::Tone::Bind);
	return true;
}

void BossEncounter::ApplyOtherHit(int damage, HitContext context, const HitFeedbackProfile& profile)
{
	if (!feedback_ || !boss_.IsAlive())
	{
		return;
	}
	context.target = boss_.GetGameObject();
	context.flashTint = boss_.GetFlashTint();
	const Boss::HitResult result = boss_.TakeHit(damage);
	if (result == Boss::HitResult::Ignored)
	{
		return;
	}
	if (result == Boss::HitResult::Killed)
	{
		StartDefeat(context);
		return;
	}
	feedback_->Play(profile, context);
	FlushEvents();
}

// ------------------------------------------------------------
// ジャスト回避・パリィ・被弾
// ------------------------------------------------------------
bool BossEncounter::ProcessJustDodge(const Vector3& playerPosition, float margin, float windowBeforeSec, float windowAfterSec)
{
	if (!boss_.IsAlive())
	{
		return false;
	}
	float timeToActive = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	if (!boss_.GetThreat(timeToActive, a, b, radius))
	{
		return false;
	}
	const BossAttackDef* def = boss_.GetCurrentAttack();
	if (!def || !def->justDodgeable)
	{
		return false;
	}
	if (timeToActive > windowBeforeSec || timeToActive < -windowAfterSec)
	{
		return false;
	}
	if (DistanceToSegmentXZ(playerPosition, a, b) > radius + margin)
	{
		return false;
	}
	boss_.NegateCurrentStrike();
	return true;
}

bool BossEncounter::ProcessParry(const Vector3& playerPosition, float margin, float windowBeforeSec, float windowAfterSec, float perfectBeforeSec,
	float earlyStaggerScale, Vector3& outDirection, KCE::GameObject*& outObject, bool& outPerfect)
{
	if (!boss_.IsAlive())
	{
		return false;
	}
	float timeToActive = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	if (!boss_.GetThreat(timeToActive, a, b, radius))
	{
		return false;
	}
	const BossAttackDef* def = boss_.GetCurrentAttack();
	// パリィできない攻撃（叩きつけなど）は、構えても受けられない
	if (!def || !def->parryable)
	{
		return false;
	}
	const Vector3 pos = boss_.GetPosition();
	const float dx = pos.x - playerPosition.x;
	const float dz = pos.z - playerPosition.z;
	const float distance = std::sqrt(dx * dx + dz * dz);
	timeToActive = boss_.GetTimeToContact(timeToActive, distance);
	if (timeToActive > windowBeforeSec || timeToActive < -windowAfterSec)
	{
		return false;
	}
	if (!boss_.IsThreatInReach(playerPosition, margin))
	{
		return false;
	}
	// 通り道が長い攻撃は、ボスの体の近くにいるときだけ受けられる
	if (def->parryReach > 0.0f && distance > def->parryReach)
	{
		return false;
	}
	if (!boss_.ApplyParryBreak())
	{
		return false;
	}
	// 崩しゲージ。満タンならそのままダウンへ入る
	outPerfect = timeToActive <= perfectBeforeSec;
	const float strikeScale = boss_.IsParryBroken() ? 1.0f : tuning_.staggerMidParryScale;
	boss_.AddStagger(tuning_.staggerOnParry * strikeScale * (outPerfect ? 1.0f : earlyStaggerScale));
	outDirection = distance > kDirectionEpsilon ? Vector3{ dx / distance, 0.0f, dz / distance } : Vector3{ 0.0f, 0.0f, 0.0f };
	outObject = boss_.GetGameObject();
	return true;
}

bool BossEncounter::PopPlayerHit(Vector3& outDirection, const BossAttackDef*& outDef)
{
	Boss::PlayerHit hit;
	if (!boss_.PopPlayerHit(hit) || hit.attackIndex >= table_.GetCount())
	{
		return false;
	}
	outDirection = hit.direction;
	outDef = &table_.Get(hit.attackIndex);
	return true;
}

// ------------------------------------------------------------
// 破片
// ------------------------------------------------------------
float BossEncounter::RandRange(float lo, float hi)
{
	constexpr unsigned int kMul = 1664525u;
	constexpr unsigned int kAdd = 1013904223u;
	constexpr float kToUnit = 1.0f / 4294967296.0f;
	debrisSeed_ = debrisSeed_ * kMul + kAdd;
	return lo + (hi - lo) * static_cast<float>(debrisSeed_) * kToUnit;
}

void BossEncounter::SpawnDebris(const Vector3& position)
{
	const Vector4 base = boss_.GetPhaseColor();
	const Vector4 color = { base.x * kDebrisBrighten, base.y * kDebrisBrighten, base.z * kDebrisBrighten, 1.0f };
	const float power = (std::max)(tuning_.defeatDebrisPower, 0.1f);
	int remaining = (std::min)(tuning_.defeatDebrisCount, static_cast<int>(kMaxDebris));
	int index = 0;
	for (size_t i = 0; i < debris_.size(); ++i)
	{
		Debris& d = debris_[i];
		const DebrisKind& kind = kDebrisKinds[i % std::size(kDebrisKinds)];
		if (remaining <= 0)
		{
			break;
		}
		if (d.active || !d.object)
		{
			continue;
		}
		const float angle = RandRange(0.0f, kTwoPi);
		const float outSpeed = RandRange(kDebrisOutSpeedMin, kDebrisOutSpeedMax) * power * kind.speed;
		d.velocity = { std::cos(angle) * outSpeed, RandRange(kDebrisUpSpeedMin, kDebrisUpSpeedMax) * power * kind.speed, std::sin(angle) * outSpeed };
		d.spin = { RandRange(-kDebrisSpinMax, kDebrisSpinMax), RandRange(-kDebrisSpinMax, kDebrisSpinMax), RandRange(-kDebrisSpinMax, kDebrisSpinMax) };
		d.spin = d.spin * kind.spin;
		d.rotation = d.spin;
		d.size = RandRange(kDebrisMinSize, kDebrisMaxSize) * kind.size;
		d.gravity = kind.gravity;
		d.bounce = kind.bounce;
		d.lifeMax = RandRange(kDebrisMinLife, kDebrisMaxLife);
		d.life = 0.0f;
		d.active = true;
		d.object->SetPosition(position + Vector3{ RandRange(-kDebrisSpreadXZ, kDebrisSpreadXZ), RandRange(-kDebrisSpreadY, kDebrisSpreadY), RandRange(-kDebrisSpreadXZ, kDebrisSpreadXZ) });
		d.object->SetRotation(d.rotation);
		d.object->SetScale({ d.size, d.size, d.size });
		d.object->SetColor((index % 2 == 0) ? color : kDebrisAltColor);
		d.object->SetVisible(true);
		++index;
		--remaining;
	}
}

void BossEncounter::ArrangeDebris(const Vector3& center, float viewYaw)
{
	debrisArranged_ = true;
	absorb_ = 0.0f;
	for (Debris& d : debris_)
	{
		if (!d.active || !d.object)
		{
			continue;
		}
		const float angle = viewYaw + RandRange(-kArrangeHalfAngle, kArrangeHalfAngle);
		const float radius = RandRange(kArrangeRadiusMin, kArrangeRadiusMax);
		d.start = { center.x + std::sin(angle) * radius, RandRange(kArrangeHeightMin, kArrangeHeightMax), center.z + std::cos(angle) * radius };
		d.tail = d.start;
		d.startColor = d.object->GetColor();
		d.size *= kArrangeSizeScale;
		d.object->SetPosition(d.start);
		d.object->SetScale({ d.size, d.size, d.size });
	}
}

void BossEncounter::AbsorbDebris(const Vector3& target, float progress)
{
	absorb_ = std::clamp(progress, 0.0f, 1.0f);
	// 始まりから u だけ進んだ位置。渦を巻きながら、だんだん速く寄る
	const auto pointAt = [&target](const Vector3& start, float u)
	{
		const float t = std::clamp(u, 0.0f, 1.0f);
		const float pull = t * t;
		const Vector3 offset = start - target;
		const float c = std::cos(kAbsorbSwirl * pull);
		const float s = std::sin(kAbsorbSwirl * pull);
		return target + Vector3{ offset.x * c - offset.z * s, offset.y, offset.x * s + offset.z * c } * (1.0f - pull);
	};
	for (size_t i = 0; i < debris_.size(); ++i)
	{
		Debris& d = debris_[i];
		if (!d.active || !d.object)
		{
			continue;
		}
		const float order = static_cast<float>(i) / static_cast<float>(debris_.size());
		const float u = (absorb_ - order * (1.0f - kAbsorbSpan)) / kAbsorbSpan;
		if (u >= 1.0f || absorb_ >= 1.0f)
		{
			d.active = false;
			d.object->SetVisible(false);
			d.object->SetPosition(kDebrisHiddenPosition);
			continue;
		}
		const float t = (std::max)(u, 0.0f);
		// 先に光へ変わってから、飛んでいく
		const float glow = std::sqrt(t);
		d.object->SetPosition(pointAt(d.start, u));
		d.tail = pointAt(d.start, u - kAbsorbTail);
		const float size = d.size * Lerp(1.0f, kAbsorbEndSize, glow);
		d.object->SetScale({ size, size, size });
		d.object->SetColor({ Lerp(d.startColor.x, kAbsorbColor.x, glow), Lerp(d.startColor.y, kAbsorbColor.y, glow), Lerp(d.startColor.z, kAbsorbColor.z, glow), 1.0f });
	}
}

void BossEncounter::UpdateDebris()
{
	// 並べ直した後は AbsorbDebris が動かす
	if (debrisArranged_)
	{
		return;
	}
	for (Debris& d : debris_)
	{
		if (!d.active || !d.object)
		{
			continue;
		}
		const float dt = d.object->GetDeltaTime();
		d.life += dt;
		if (holdDebris_ && d.life >= kHoldStartSec)
		{
			// 時間が止まったように、その場で固まる
			d.life = kHoldStartSec;
			const float keep = std::exp(-kHoldSharpness * dt);
			d.velocity = d.velocity * keep;
			d.spin = d.spin * keep;
			d.velocity.y += d.gravity * dt;
		}
		if (d.life >= d.lifeMax)
		{
			d.active = false;
			d.object->SetVisible(false);
			d.object->SetPosition(kDebrisHiddenPosition);
			continue;
		}
		d.velocity.y -= d.gravity * dt;
		Vector3 pos = d.object->GetPosition() + d.velocity * dt;
		if (pos.y < d.size)
		{
			// 床で跳ねる
			pos.y = d.size;
			d.velocity.y = -d.velocity.y * d.bounce;
			d.velocity.x *= kDebrisGroundFriction;
			d.velocity.z *= kDebrisGroundFriction;
			d.spin = d.spin * kDebrisGroundFriction;
		}
		d.object->SetPosition(pos);
		d.rotation += d.spin * dt;
		d.object->SetRotation(d.rotation);

		// 寿命の終わり際に縮む
		const float shrinkStart = d.lifeMax * (1.0f - kDebrisShrinkRatio);
		const float k = d.life > shrinkStart ? 1.0f - (d.life - shrinkStart) / (d.lifeMax - shrinkStart) : 1.0f;
		const float s = d.size * (std::max)(k, 0.0f);
		d.object->SetScale({ s, s, s });
	}
}

// ------------------------------------------------------------
// 表示
// ------------------------------------------------------------
void BossEncounter::DrawLines(bool showHitbox) const
{
	boss_.DrawLines(showHitbox);
	showcase_.DrawLines();
	// 吸い込まれる破片の、光の尾
	if (debrisArranged_ && absorb_ > 0.0f)
	{
		for (const Debris& d : debris_)
		{
			if (d.active && d.object)
			{
				for (const float offset : kAbsorbTailOffsets)
				{
					KCE::LineManager::GetInstance()->DrawLine(d.tail, d.object->GetPosition() + Vector3{ 0.0f, offset, 0.0f }, kAbsorbColor);
				}
			}
		}
	}
}

void BossEncounter::DrawCue(const AttackCue& cue) const
{
	boss_.DrawCue(cue);
}

void BossEncounter::DrawHud() const
{
#ifdef USE_IMGUI
	if (!boss_.IsActive() || bodyHidden_)
	{
		return;
	}
	ImDrawList* list = ImGui::GetForegroundDrawList();
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImFont* font = ImGui::GetFont();

	const float barW = viewport->Size.x * kHudBarWidthRatio;
	const float x0 = viewport->Pos.x + (viewport->Size.x - barW) * 0.5f;
	const float y0 = viewport->Pos.y + viewport->Size.y * kHudBarTopRatio;

	// 名前とフェーズ
	char name[32];
	snprintf(name, sizeof(name), boss_.IsPhase2() ? "BUG BOSS   PHASE 2" : "BUG BOSS");
	list->AddText(font, kHudNameFontSize, { x0 + 1.0f, y0 - kHudNameFontSize - 3.0f }, IM_COL32(0, 0, 0, 200), name);
	list->AddText(font, kHudNameFontSize, { x0, y0 - kHudNameFontSize - 4.0f }, boss_.IsPhase2() ? IM_COL32(255, 110, 150, 255) : IM_COL32(220, 150, 255, 255), name);

	// 体力バー。フェーズ移行の位置に目印
	const float hpRatio = boss_.GetMaxHp() > 0 ? std::clamp(static_cast<float>(boss_.GetHp()) / static_cast<float>(boss_.GetMaxHp()), 0.0f, 1.0f) : 0.0f;
	list->AddRectFilled({ x0 - kHudOutline, y0 - kHudOutline }, { x0 + barW + kHudOutline, y0 + kHudBarHeight + kHudOutline }, IM_COL32(0, 0, 0, 220));
	list->AddRectFilled({ x0, y0 }, { x0 + barW, y0 + kHudBarHeight }, IM_COL32(40, 20, 50, 255));
	if (hpRatio > 0.0f)
	{
		list->AddRectFilled({ x0, y0 }, { x0 + barW * hpRatio, y0 + kHudBarHeight }, boss_.IsPhase2() ? IM_COL32(235, 50, 100, 255) : IM_COL32(180, 70, 230, 255));
	}
	const float markerX = x0 + barW * tuning_.phase2HpRatio;
	list->AddRectFilled({ markerX - kHudMarkerWidth * 0.5f, y0 }, { markerX + kHudMarkerWidth * 0.5f, y0 + kHudBarHeight }, IM_COL32(255, 255, 255, 200));

	// 崩しゲージ。ダウン中は残りの時間が減っていく
	const float gy = y0 + kHudBarHeight + kHudGap;
	list->AddRectFilled({ x0 - kHudOutline, gy - kHudOutline }, { x0 + barW + kHudOutline, gy + kHudGaugeHeight + kHudOutline }, IM_COL32(0, 0, 0, 220));
	list->AddRectFilled({ x0, gy }, { x0 + barW, gy + kHudGaugeHeight }, IM_COL32(20, 30, 45, 255));
	if (boss_.IsDown())
	{
		const float downRatio = std::clamp(1.0f - boss_.GetDownElapsed() / (std::max)(tuning_.downSec, kMinDuration), 0.0f, 1.0f);
		list->AddRectFilled({ x0, gy }, { x0 + barW * downRatio, gy + kHudGaugeHeight }, boss_.IsRiseWarning() ? IM_COL32(255, 150, 60, 255) : IM_COL32(120, 230, 255, 255));

		// DOWN! 点滅。復帰の予兆の間は暖色
		const float blink = 0.6f + 0.4f * std::sin(boss_.GetDownElapsed() * kHudBlinkHz * kTwoPi);
		const char* text = boss_.IsRiseWarning() ? "RECOVERING..." : "DOWN!";
		const ImVec2 size = font->CalcTextSizeA(kHudDownFontSize, FLT_MAX, 0.0f, text);
		const ImVec2 pos = { viewport->Pos.x + (viewport->Size.x - size.x) * 0.5f, viewport->Pos.y + viewport->Size.y * kHudDownYRatio };
		const int alpha = static_cast<int>(255.0f * blink);
		list->AddText(font, kHudDownFontSize, { pos.x + 2.0f, pos.y + 2.0f }, IM_COL32(0, 0, 0, 200), text);
		list->AddText(font, kHudDownFontSize, pos, boss_.IsRiseWarning() ? IM_COL32(255, 160, 70, alpha) : IM_COL32(130, 235, 255, alpha), text);
	}
	else
	{
		const float gaugeRatio = tuning_.staggerMax > 0.0f ? std::clamp(boss_.GetStagger() / tuning_.staggerMax, 0.0f, 1.0f) : 0.0f;
		if (gaugeRatio > 0.0f)
		{
			list->AddRectFilled({ x0, gy }, { x0 + barW * gaugeRatio, gy + kHudGaugeHeight }, gaugeRatio >= kHudGaugeNearRatio ? IM_COL32(255, 210, 70, 255) : IM_COL32(90, 200, 255, 255));
		}
	}
#endif
}

void BossEncounter::FillHudState(HudBossState& out) const
{
	out = HudBossState{};
	if (!boss_.IsActive() || bodyHidden_)
	{
		return;
	}
	out.active = true;
	out.hp = boss_.GetHp();
	out.maxHp = (std::max)(boss_.GetMaxHp(), 1);
	out.phase2 = boss_.IsPhase2();
	out.phase2HpRatio = tuning_.phase2HpRatio;
	out.stagger01 = tuning_.staggerMax > 0.0f ? std::clamp(boss_.GetStagger() / tuning_.staggerMax, 0.0f, 1.0f) : 0.0f;
	out.down = boss_.IsDown();
	out.downElapsed = boss_.GetDownElapsed();
	out.downRemain01 = std::clamp(1.0f - boss_.GetDownElapsed() / (std::max)(tuning_.downSec, kMinDuration), 0.0f, 1.0f);
	out.riseWarning = boss_.IsRiseWarning();
	out.bound = boss_.IsBound();
	out.bindRemainingSec = boss_.GetBindRemainingSec();
	out.bindRemain01 = std::clamp(out.bindRemainingSec / (std::max)(tuning_.bindSec, kMinDuration), 0.0f, 1.0f);
	out.core01 = boss_.GetCoreRatio();
	out.breakInWorld = tuning_.unionEnabled;
}

void BossEncounter::DrawImGui()
{
#ifdef USE_IMGUI
	if (!ImGui::TreeNode("ボス（バグの親玉。G でスポーン）"))
	{
		return;
	}
	const bool active = boss_.IsActive();
	if (active)
	{
		ImGui::Text("状態: %s  フェーズ %d  HP %d / %d", boss_.GetStateName(), boss_.IsPhase2() ? 2 : 1, boss_.GetHp(), boss_.GetMaxHp());
		const BossAttackDef* def = boss_.GetCurrentAttack();
		ImGui::Text("攻撃: %s", def ? def->name.c_str() : "-");
		ImGui::ProgressBar(tuning_.staggerMax > 0.0f ? boss_.GetStagger() / tuning_.staggerMax : 0.0f, ImVec2(-1.0f, 0.0f), "崩しゲージ");
	}
	else
	{
		ImGui::TextDisabled("ボスはいない");
	}

	if (ImGui::Button("スポーン / リセット（G）") && player_)
	{
		Spawn(player_->GetPosition());
	}
	ImGui::SameLine();
	if (ImGui::Button("消す"))
	{
		Despawn();
	}
	if (active && boss_.IsAlive())
	{
		// 体力・崩し・フェーズの操作
		const int step = (std::max)(tuning_.maxHp / 6, 1);
		if (ImGui::Button("HP -")) { boss_.SetHp(boss_.GetHp() - step); }
		ImGui::SameLine();
		if (ImGui::Button("HP +")) { boss_.SetHp(boss_.GetHp() + step); }
		ImGui::SameLine();
		if (ImGui::Button("HP 全回復")) { boss_.SetHp(tuning_.maxHp); }
		ImGui::SameLine();
		if (ImGui::Button("HP を 1 に")) { boss_.SetHp(1); }
		if (ImGui::Button("崩しゲージ満タン")) { boss_.FillStagger(); FlushEvents(); }
		ImGui::SameLine();
		if (ImGui::Button("今すぐダウン")) { boss_.ForceDown(); FlushEvents(); }
		ImGui::SameLine();
		if (ImGui::Button("フェーズ2へ")) { boss_.ForcePhaseShift(); FlushEvents(); }
		ImGui::SameLine();
		if (ImGui::Button("撃破（演出テスト）"))
		{
			HitContext context;
			context.attacker = player_;
			context.intensity = 1.0f;
			if (boss_.IsAlive())
			{
				boss_.Defeat();
				StartDefeat(context);
			}
		}

		// 攻撃の強制と、今すぐ出す
		const size_t count = table_.GetCount();
		std::string items = "（通常の選び方）";
		items.push_back('\0');
		for (size_t i = 0; i < count; ++i)
		{
			items += table_.Get(i).name;
			items.push_back('\0');
		}
		items.push_back('\0');
		int forced = debugForcedAttack_ + 1;
		if (ImGui::Combo("攻撃を強制", &forced, items.c_str()))
		{
			debugForcedAttack_ = forced - 1;
			boss_.SetForcedAttack(debugForcedAttack_);
		}
		std::string startItems;
		for (size_t i = 0; i < count; ++i)
		{
			startItems += table_.Get(i).name;
			startItems.push_back('\0');
		}
		startItems.push_back('\0');
		debugStartAttack_ = std::clamp(debugStartAttack_, 0, (std::max)(static_cast<int>(count) - 1, 0));
		ImGui::Combo("今すぐ出す", &debugStartAttack_, startItems.c_str());
		ImGui::SameLine();
		if (ImGui::Button("出す（Idle・隙のとき）"))
		{
			boss_.StartAttackNow(static_cast<size_t>(debugStartAttack_));
		}
	}

	if (ImGui::TreeNode("ボスの調整値（boss.json）"))
	{
		ImGui::PushID("boss_tuning");
		tuning_.DrawTuningImGui();
		ImGui::PopID();
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("見せ場（boss_showcase.json）"))
	{
		ImGui::PushID("boss_showcase");
		showcase_.GetTuning().DrawTuningImGui();
		ImGui::PopID();
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("攻撃パターンの表（boss_attacks.json）"))
	{
		ImGui::PushID("boss_table");
		table_.DrawImGui();
		ImGui::PopID();
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("ボスの演出（ヒットストップ・フラッシュ・シェイク・振動）"))
	{
		for (size_t i = 0; i < kProfileCount; ++i)
		{
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::TreeNode(kProfileLabels[i]))
			{
				if (ImGui::Button("Save"))
				{
					SaveHitFeedbackProfile(paths_[i].data(), profiles_[i]);
				}
				ImGui::SameLine();
				if (ImGui::Button("Load"))
				{
					LoadHitFeedbackProfile(paths_[i].data(), profiles_[i]);
				}
				ImGui::InputText("パス", paths_[i].data(), kPathLength);
				DrawHitFeedbackProfileImGui(profiles_[i]);
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		ImGui::TreePop();
	}
	ImGui::TreePop();
#endif
}
