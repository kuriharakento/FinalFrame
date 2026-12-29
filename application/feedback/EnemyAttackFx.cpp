#include "EnemyAttackFx.h"
#include "EffectLayers.h"
#include "ui/LoadPump.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "base/Camera.h"
#include "base/ShakeProfile.h"
#include "combat/Boss.h"
#include "feedback/GameClockNames.h"
#include "gameobject/base/GameObject.h"
#include "graphics/3d/Object3d.h"
#include "manager/graphics/ModelManager.h"
#include "time/TimeManager.h"

namespace
{
using KCE::Matrix4x4;
using KCE::Vector3;

constexpr char kTuningPath[] = "json/arena/enemy_attack_fx.json";
// 形ごとのモデルと枠の数。並びは Shape と同じ
constexpr const char* kShapeModels[] = { "enemy_fx/fx_crack", "enemy_fx/fx_streak", "cue/cue_ring", "enemy_fx/fx_wall", "enemy_fx/fx_fin", "enemy_fx/fx_arc", "enemy_fx/fx_arc_core", "enemy_fx/fx_box" };
constexpr size_t kShapeCapacity[] = { 6, 44, 10, 8, 20, 14, 14, 96 };
constexpr char kBossGhostModel[] = "enemy/boss_rush";
constexpr char kRusherGhostModel[] = "enemy/rush_enemy_strike";

constexpr Vector3 kUp = { 0.0f, 1.0f, 0.0f };
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kEpsilon = 1e-4f;
// 床の高さ。魔法陣（0.02）より上、合図の範囲（0.03）より下に置く
constexpr float kFloorLift = 0.026f;
// 広がる物の、出始めの大きさ
constexpr float kExpandStart = 0.12f;
// ひびが開き切るまでと、消え始める時刻（寿命に対する割合）
constexpr float kCrackOpenRatio = 0.07f;
constexpr float kCrackFadeStart = 0.45f;
constexpr float kCrackStartScale = 0.4f;
// 床のひびはこの数まで。超えたら古いものを、残りこの秒にする
constexpr size_t kMaxCracks = 3;
constexpr float kCrackQuitSec = 0.2f;
// 斬撃の模様は、画像の左半分だけに描いてある
constexpr float kSlashTextureSpan = 0.5f;
// 粒の落ち方と、床での跳ね返り
constexpr float kShardGravity = 15.0f;
constexpr float kShardBounce = 0.35f;
constexpr float kShardFriction = 0.6f;

// 溜め: 粒が入れ替わる速さ（回/秒）、合図の光に譲り始める進み、粒の浮く高さの下限
constexpr float kChargeRate = 1.7f;
constexpr float kChargeFadeStart = 0.72f;
constexpr float kChargeFadeSpan = 0.12f;
constexpr float kChargeInRatio = 0.25f;
constexpr float kChargeMinHeight = 0.08f;
constexpr float kBossChargeSize = 0.09f;
constexpr float kMobChargeSize = 0.05f;
constexpr float kMobChargeRadius = 1.3f;
constexpr int kMobChargeCount = 6;
// ボスの溜めが集まる所（体の中心から。m）
constexpr float kSlamChargeLift = 1.7f;
constexpr float kClawChargeSide = 1.5f;
constexpr float kMouthForward = 1.1f;
constexpr float kMouthLift = 0.3f;

// 突進: 体の前の刃と、尾の高さ
constexpr float kRushFinHeight = 1.5f;
constexpr float kRusherFinHeight = 0.8f;
constexpr float kFinBulge = 0.55f;
constexpr float kRushTrailLift = 0.75f;
constexpr float kRushTrailAlpha = 0.85f;
constexpr float kSkidLength = 1.9f;
constexpr float kRusherShardRatio = 0.6f;

// 叩きつけ
constexpr float kSlamSecondWallScale = 0.62f;
constexpr float kSlamShardSize = 0.17f;

// 連続攻撃の弧: 傾き（ラジアン）、中心の高さ（m）、3本の爪の間隔（長さの比と高さ）
constexpr float kClawTilt = 0.62f;
constexpr float kClawFinalTilt = 0.95f;
constexpr float kClawHeight = 1.35f;
constexpr int kClawCount = 3;
constexpr float kClawShrink = 0.15f;
constexpr float kClawStack = 0.32f;
// 前を下げて、床の範囲へ振り下ろして見せる（m）
constexpr float kClawDrop = 0.55f;
// 床に残る爪の傷の間隔（m）と、横へ流れる割合
constexpr float kClawScarSpacing = 0.42f;
constexpr float kClawScarSlant = 0.7f;
constexpr int kClawDust = 4;
constexpr int kClawFinalDust = 9;
// 突進の土ぼこり。1歩ごとと、止まった時
constexpr int kRushDust = 2;
constexpr int kRushStopDust = 12;

// ノイズ兵の弧
constexpr float kSoldierTilt = 0.7f;
constexpr float kSoldierHeight = 1.05f;
constexpr float kSoldierDrop = 0.75f;

// 波の2枚目の刃（後ろへのずれと大きさ）と、模様が流れる速さ
constexpr float kWaveEchoBack = 0.45f;
constexpr float kWaveEchoScale = 0.7f;
constexpr float kWaveScroll = 2.4f;
constexpr float kScrollSteps = 24.0f;

// 弾の尾と、撃った瞬間・着弾の輪
constexpr float kBoltTailWidth = 0.32f;
constexpr float kShotRingRadius = 0.75f;
constexpr float kShotRingSec = 0.14f;

// プレイヤーに当たった瞬間
constexpr int kPlayerHitShards = 12;
constexpr int kPlayerHitDust = 5;
constexpr float kPlayerHitSlashLength = 1.5f;
constexpr float kPlayerHitSweepSec = 0.04f;
constexpr float kPlayerHitFadeSec = 0.16f;

/** @brief 整数から 0〜1 を作る。溜めの粒を毎回同じ並びにするため */
float Hash01(int value)
{
	const float wave = std::sin(static_cast<float>(value) * 12.9898f) * 43758.5453f;
	return wave - std::floor(wave);
}

float EaseOut(float t)
{
	const float rest = 1.0f - std::clamp(t, 0.0f, 1.0f);
	return 1.0f - rest * rest * rest;
}

/** @brief 水平の前から見た右 */
Vector3 SideOf(const Vector3& facing)
{
	return { facing.z, 0.0f, -facing.x };
}

Vector3 OnFloor(const Vector3& position)
{
	return { position.x, kFloorLift, position.z };
}

/** @brief 3つの軸と位置から、ワールド行列（行ベクトル）を組む */
Matrix4x4 MakeWorld(const Vector3& x, const Vector3& y, const Vector3& z, const Vector3& position)
{
	Matrix4x4 m{};
	const Vector3 rows[] = { x, y, z, position };
	for (int i = 0; i < 4; ++i)
	{
		m.m[i][0] = rows[i].x;
		m.m[i][1] = rows[i].y;
		m.m[i][2] = rows[i].z;
	}
	m.m[3][3] = 1.0f;
	return m;
}
} // namespace

EnemyAttackFxTuning::EnemyAttackFxTuning()
{
	Register("enabled", &enabled);
	Register("brightness", &brightness);
	Register("bossColor", &bossColor);
	Register("bossPhase2Color", &bossPhase2Color);
	Register("mobColor", &mobColor);
	Register("coreColor", &coreColor);
	Register("phase2Boost", &phase2Boost);
	Register("chargeCount", &chargeCount);
	Register("chargeRadius", &chargeRadius);
	Register("chargeBrightness", &chargeBrightness);
	Register("rushTrailLength", &rushTrailLength);
	Register("rushGhostSpacing", &rushGhostSpacing);
	Register("rushGhostSec", &rushGhostSec);
	Register("rushGhostAlpha", &rushGhostAlpha);
	Register("rushSkidShards", &rushSkidShards);
	Register("rushSkidSec", &rushSkidSec);
	Register("slamRingSec", &slamRingSec);
	Register("slamWallHeight", &slamWallHeight);
	Register("slamCrackSec", &slamCrackSec);
	Register("slamShards", &slamShards);
	Register("slamShakePosition", &slamShakePosition);
	Register("slamShakeRotation", &slamShakeRotation);
	Register("slamShakeSec", &slamShakeSec);
	Register("clawSweepSec", &clawSweepSec);
	Register("clawFadeSec", &clawFadeSec);
	Register("clawFinalScale", &clawFinalScale);
	Register("waveHeight", &waveHeight);
	Register("waveTrailSpacing", &waveTrailSpacing);
	Register("waveTrailSec", &waveTrailSec);
	Register("soldierSweepSec", &soldierSweepSec);
	Register("soldierFadeSec", &soldierFadeSec);
	Register("mobShards", &mobShards);
	Register("boltTailLength", &boltTailLength);
}

EnemyAttackFx::EnemyAttackFx() = default;
EnemyAttackFx::~EnemyAttackFx() = default;

// ------------------------------------------------------------
// 用意と片付け
// ------------------------------------------------------------
void EnemyAttackFx::Initialize(KCE::Object3dCommon* common, KCE::Camera* camera, const EnemyAttackFxSources& sources)
{
	static_assert(kWaveCount == Boss::kMaxWaves, "波の枠の数をそろえる");
	Finalize();
	tuning_.Load(kTuningPath);
	sources_ = sources;
	camera_ = camera;

	const auto create = [common](const char* model) -> std::unique_ptr<KCE::Object3d>
	{
		KCE::ModelManager* models = KCE::ModelManager::GetInstance();
		models->LoadModel(model, ".obj");
		if (!common || !models->FindModel(model))
		{
			return nullptr;
		}
		auto object = std::make_unique<KCE::Object3d>();
		object->Initialize(common);
		LoadPump::Tick();
		object->SetModel(std::string(model));
		object->SetEnableLighting(false);
		object->SetRenderQueue(KCE::RenderQueue::Transparent);
		return object;
	};
	for (size_t i = 0; i < kShapeCount; ++i)
	{
		pools_[i].objects.reserve(kShapeCapacity[i]);
		for (size_t k = 0; k < kShapeCapacity[i]; ++k)
		{
			std::unique_ptr<KCE::Object3d> object = create(kShapeModels[i]);
			if (!object)
			{
				break;
			}
			if (i == static_cast<size_t>(Shape::Arc) || i == static_cast<size_t>(Shape::ArcCore))
			{
				object->GetModel()->SetUVScale({ kSlashTextureSpan, 1.0f, 1.0f });
			}
			pools_[i].objects.push_back(std::move(object));
		}
	}
	for (size_t i = 0; i < ghosts_.size(); ++i)
	{
		const bool forBoss = i < kBossGhostCount;
		if (forBoss ? sources_.boss != nullptr : sources_.rushers != nullptr)
		{
			ghosts_[i].object = create(forBoss ? kBossGhostModel : kRusherGhostModel);
		}
	}
}

void EnemyAttackFx::Finalize()
{
	for (Pool& pool : pools_)
	{
		pool.objects.clear();
		pool.used = 0;
	}
	ghosts_ = {};
	surfaces_ = {};
	shards_ = {};
	bossStrikes_ = 0;
	bossAttacking_ = false;
	bossLands_ = 0;
	bossRush_ = {};
	waves_ = {};
	soldierStates_ = {};
	rusherRushes_ = {};
	bolts_ = {};
	sources_ = {};
	camera_ = nullptr;
}

// ------------------------------------------------------------
// 進める
// ------------------------------------------------------------
void EnemyAttackFx::Update(float hushSec)
{
	const float dt = KCE::TimeManager::GetInstance().GetDeltaTime(GameClockNames::kEnemy);
	clock_ += dt;
	// 早送りで消すときは、寿命の割合で進める。スローの間も実時間で消える
	const float hush = hushSec > 0.0f ? KCE::RealClock().GetDeltaTime() / hushSec : 0.0f;
	for (Surface& surface : surfaces_)
	{
		surface.age += dt + surface.duration * hush;
	}
	for (Ghost& ghost : ghosts_)
	{
		ghost.age += dt + ghost.duration * hush;
	}
	for (Shard& shard : shards_)
	{
		shard.age += dt + shard.duration * hush;
		if (shard.age >= shard.duration)
		{
			continue;
		}
		shard.velocity.y -= kShardGravity * dt;
		shard.position += shard.velocity * dt;
		if (shard.position.y < shard.size && shard.velocity.y < 0.0f)
		{
			shard.position.y = shard.size;
			shard.velocity = { shard.velocity.x * kShardFriction, -shard.velocity.y * kShardBounce, shard.velocity.z * kShardFriction };
		}
	}
	// 切っていても見張りは続ける。途中で入れたときに、古い状態から出ないように
	UpdateBoss();
	UpdateSoldiers();
	UpdateRushers();
	UpdateShooters();
}

const Vector3& EnemyAttackFx::BossColor(const Boss& boss) const
{
	return boss.IsPhase2() ? tuning_.bossPhase2Color : tuning_.bossColor;
}

void EnemyAttackFx::UpdateBoss()
{
	if (!sources_.boss || !sources_.boss->GetGameObject())
	{
		return;
	}
	const Boss& boss = *sources_.boss;
	const Boss::State state = boss.GetState();
	const bool attacking = state == Boss::State::Attack;
	const bool recovering = state == Boss::State::Recover;
	// 最後まで打ち切ったときだけ、隙へ普通に移る。それ以外は途中で止められた
	const bool canceled = !attacking && state != Boss::State::Idle && state != Boss::State::Telegraph && !(recovering && !boss.IsParryBroken());
	const BossAttackDef* def = boss.GetCurrentAttack();

	if (canceled && (bossAttacking_ || state == Boss::State::Inactive))
	{
		Cancel(&boss);
	}
	const size_t strikes = attacking ? boss.GetPassedStrikeCount() : 0;
	if (attacking && def)
	{
		if (!bossAttacking_ && def->type == BossAttackType::Wave)
		{
			StartWave(boss);
		}
		for (size_t k = bossStrikes_; k < strikes; ++k)
		{
			if (def->type == BossAttackType::Slam)
			{
				StartSlam(boss.GetPosition(), *def);
			}
			else if (def->type == BossAttackType::Combo)
			{
				StartClaw(boss, *def, k, k + 1 == static_cast<size_t>((std::max)(def->hitCount, 1)));
			}
		}
	}
	bossStrikes_ = strikes;
	bossAttacking_ = attacking;
	if (bossLands_ != boss.GetLandCount())
	{
		bossLands_ = boss.GetLandCount();
		StartLanding(boss);
	}

	const bool rushing = attacking && def && def->type == BossAttackType::Rush;
	UpdateRush(bossRush_, *boss.GetGameObject(), boss.GetFacing(), rushing ? def->width : boss.GetBodyRadius(), rushing, recovering && !boss.IsParryBroken(), true, BossColor(boss));
	UpdateWaves(boss, canceled);
}

void EnemyAttackFx::StartSlam(const Vector3& center, const BossAttackDef& def)
{
	const Boss& boss = *sources_.boss;
	const bool phase2 = boss.IsPhase2();
	const Vector3& color = BossColor(boss);
	// 判定は当たる瞬間に円の中を一度だけ。ひびも輪も、その円ぴったりで止める
	EmitFloor(Shape::Crack, Motion::Fade, center, def.range, 1.0f, tuning_.slamCrackSec, color, nullptr);
	EmitFloor(Shape::Wall, Motion::Expand, center, def.range, tuning_.slamWallHeight, tuning_.slamRingSec, color, &boss);
	EmitFloor(Shape::Ring, Motion::Expand, center, def.range, 1.0f, tuning_.slamRingSec, tuning_.coreColor, &boss);
	if (phase2)
	{
		EmitFloor(Shape::Wall, Motion::Expand, center, def.range * kSlamSecondWallScale, tuning_.slamWallHeight * tuning_.phase2Boost, tuning_.slamRingSec * tuning_.phase2Boost, color, &boss);
	}
	Burst burst;
	burst.count = static_cast<int>(static_cast<float>(tuning_.slamShards) * (phase2 ? tuning_.phase2Boost : 1.0f));
	burst.radius = def.range * 0.5f;
	burst.outSpeed = 3.0f;
	burst.upSpeed = 7.5f;
	burst.size = kSlamShardSize;
	burst.duration = 0.75f;
	EmitShards(center, burst, color, nullptr);

	if (tuning_.enabled && camera_ && tuning_.slamShakeSec > 0.0f)
	{
		KCE::ShakeProfile shake;
		shake.positionIntensity = tuning_.slamShakePosition;
		shake.rotationIntensity = tuning_.slamShakeRotation;
		shake.duration = tuning_.slamShakeSec;
		camera_->StartShake(shake);
	}
	EffectLayers::GetInstance().PlaySlam(center, def.range, color);
	SoundBoard::GetInstance().Play(SoundNames::kEnemySlam);
}

void EnemyAttackFx::StartLanding(const Boss& boss)
{
	const float power = boss.GetLandPower();
	const Vector3& color = BossColor(boss);
	const float radius = boss.GetBodyRadius() * (1.0f + power);
	EmitFloor(Shape::Crack, Motion::Fade, boss.GetPosition(), radius, 1.0f, tuning_.slamCrackSec * (1.0f + power), color, nullptr);
	Burst burst;
	burst.count = static_cast<int>(static_cast<float>(tuning_.slamShards) * power);
	burst.radius = radius * 0.7f;
	burst.outSpeed = 5.0f * power;
	burst.upSpeed = 5.0f * power;
	burst.size = kSlamShardSize;
	burst.duration = 0.6f;
	EmitShards(boss.GetPosition(), burst, color, nullptr);
	if (tuning_.enabled && camera_ && tuning_.slamShakeSec > 0.0f)
	{
		KCE::ShakeProfile shake;
		shake.positionIntensity = tuning_.slamShakePosition * power;
		shake.rotationIntensity = tuning_.slamShakeRotation * power;
		shake.duration = tuning_.slamShakeSec;
		camera_->StartShake(shake);
	}
	EffectLayers::GetInstance().PlaySlam(boss.GetPosition(), radius, color);
	SoundBoard::GetInstance().Play(SoundNames::kEnemySlam, power);
}

void EnemyAttackFx::StartClaw(const Boss& boss, const BossAttackDef& def, size_t strike, bool last)
{
	const Vector3& facing = boss.GetFacing();
	const Vector3 side = SideOf(facing);
	const Vector3& color = BossColor(boss);
	const Vector3 body = boss.GetPosition();
	const float length = def.range + def.width;
	const float weight = last ? tuning_.clawFinalScale : 1.0f;
	const float tilt = last ? kClawFinalTilt : kClawTilt;
	// 1発ごとに左右を入れ替える。最後は両手で、交差させる
	const float firstHand = strike % 2 == 0 ? 1.0f : -1.0f;
	const int hands = last ? 2 : 1;
	for (int h = 0; h < hands; ++h)
	{
		const float hand = h == 0 ? firstHand : -firstHand;
		// 弧は axisX の負から正へ走る。上から始めて、反対側の下で終わる
		const Vector3 across = side * (hand * std::cos(tilt)) - kUp * (std::sin(tilt) * weight);
		const Vector3 forward = facing - kUp * (kClawDrop / (std::max)(length, kEpsilon));
		for (int i = 0; i < kClawCount; ++i)
		{
			const float shrink = 1.0f - kClawShrink * static_cast<float>(i);
			const Vector3 center = { body.x, kClawHeight + kClawStack * weight * static_cast<float>(i - 1), body.z };
			EmitSlash(center, across * (def.width * shrink), forward * (length * shrink), tuning_.clawSweepSec, tuning_.clawFadeSec * weight, color, &boss);
		}
	}

	const Vector3 hitCenter = { body.x + facing.x * def.range, 0.0f, body.z + facing.z * def.range };
	Burst burst;
	burst.count = last ? tuning_.mobShards * 2 : tuning_.mobShards;
	burst.radius = def.width * 0.5f;
	burst.outSpeed = 2.5f;
	burst.upSpeed = last ? 5.5f : 3.0f;
	burst.duration = 0.4f;
	burst.push = side * (firstHand * 3.0f);
	EmitShards(hitCenter, burst, color, &boss);
	// 爪の数だけ、床に傷が残る
	for (int i = 0; i < kClawCount; ++i)
	{
		const Vector3 along = facing + side * (firstHand * kClawScarSlant);
		EffectLayers::GetInstance().PlayScar(hitCenter + side * (kClawScarSpacing * static_cast<float>(i - kClawCount / 2)), along, def.width * weight, color);
	}
	EffectLayers::GetInstance().PlaySkid(hitCenter, side * firstHand, def.width * 0.5f, last ? kClawFinalDust : kClawDust);
	if (last || boss.IsPhase2())
	{
		EmitFloor(Shape::Crack, Motion::Fade, hitCenter, def.width, 1.0f, tuning_.slamCrackSec * 0.5f, color, nullptr);
	}
	SoundBoard::GetInstance().Play(last ? SoundNames::kEnemySlam : SoundNames::kEnemySlash, last ? 0.6f : 1.0f);
}

void EnemyAttackFx::StartWave(const Boss& boss)
{
	const Vector3 body = boss.GetPosition();
	EmitFloor(Shape::Wall, Motion::Expand, body, boss.GetBodyRadius(), tuning_.waveHeight, tuning_.slamRingSec, BossColor(boss), &boss);
	SoundBoard::GetInstance().Play(SoundNames::kEnemySlash);
}

void EnemyAttackFx::UpdateRush(RushWatch& watch, const KCE::GameObject& body, const Vector3& facing, float halfWidth, bool rushing, bool braked, bool isBoss, const Vector3& color)
{
	const Vector3 position = body.GetPosition();
	const void* owner = &watch;
	if (rushing)
	{
		if (!watch.active)
		{
			watch.start = position;
			watch.ghostDistance = 0.0f;
			SoundBoard::GetInstance().Play(SoundNames::kEnemyDash);
		}
		const Vector3 moved = { position.x - watch.start.x, 0.0f, position.z - watch.start.z };
		const float distance = moved.Length();
		// 進んだ距離で残像を置く。速さを変えても間隔が崩れない
		if (distance >= watch.ghostDistance)
		{
			watch.ghostDistance = distance + (std::max)(tuning_.rushGhostSpacing, kEpsilon);
			const size_t first = isBoss ? 0 : kBossGhostCount;
			const size_t last = isBoss ? kBossGhostCount : ghosts_.size();
			size_t slot = first;
			for (size_t i = first; i < last; ++i)
			{
				if (ghosts_[i].duration - ghosts_[i].age < ghosts_[slot].duration - ghosts_[slot].age)
				{
					slot = i;
				}
			}
			Ghost& ghost = ghosts_[slot];
			ghost.world = body.GetWorldMatrix();
			ghost.color = color;
			ghost.age = 0.0f;
			ghost.duration = tuning_.rushGhostSec;
			ghost.owner = owner;

			EffectLayers::GetInstance().PlaySkid(position, facing * -1.0f, halfWidth, isBoss ? kRushDust * 2 : kRushDust);
			// 床をこする小さな火花
			Burst burst;
			burst.count = isBoss ? 3 : 1;
			burst.radius = halfWidth * 0.6f;
			burst.outSpeed = 1.5f;
			burst.upSpeed = 2.5f;
			burst.size = 0.07f;
			burst.duration = 0.3f;
			burst.push = facing * -3.0f;
			EmitShards(OnFloor(position), burst, color, owner);
		}
	}
	else if (watch.active)
	{
		if (braked)
		{
			// 踏ん張って止まる。床の擦り跡は後ろに、火花と土ぼこりは前に出る
			EffectLayers::GetInstance().PlaySkid(position, facing * 2.0f, halfWidth, isBoss ? kRushStopDust : kRushStopDust / 2);
			const Vector3 side = SideOf(facing);
			for (float hand : { -1.0f, 1.0f })
			{
				Surface scrape;
				scrape.shape = Shape::Streak;
				scrape.position = OnFloor(position + side * (hand * halfWidth * 0.45f) - facing * kSkidLength);
				scrape.axisX = side * (halfWidth * 0.3f);
				scrape.axisY = kUp;
				scrape.axisZ = facing * kSkidLength;
				scrape.color = color;
				scrape.duration = tuning_.rushSkidSec;
				Emit(scrape);
			}
			Burst burst;
			burst.count = static_cast<int>(static_cast<float>(tuning_.rushSkidShards) * (isBoss ? 1.0f : kRusherShardRatio));
			burst.radius = halfWidth * 0.6f;
			burst.outSpeed = 2.0f;
			burst.upSpeed = 4.0f;
			burst.size = isBoss ? 0.11f : 0.08f;
			burst.duration = 0.5f;
			burst.push = facing * 5.0f;
			EmitShards(OnFloor(position), burst, color, nullptr);
			SoundBoard::GetInstance().Play(SoundNames::kEnemyImpact);
		}
		else
		{
			Cancel(owner);
		}
	}
	watch.active = rushing;
}

void EnemyAttackFx::UpdateWaves(const Boss& boss, bool canceled)
{
	const Vector3& color = BossColor(boss);
	for (size_t i = 0; i < waves_.size(); ++i)
	{
		ShotWatch& watch = waves_[i];
		Vector3 position;
		Vector3 direction;
		float width = 0.0f;
		const bool active = boss.GetWave(i, position, direction, width);
		if (active)
		{
			if (!watch.active)
			{
				watch.position = position;
				watch.trailDistance = 0.0f;
			}
			watch.trailDistance += (position - watch.position).Length();
			watch.position = position;
			watch.direction = direction;
			if (watch.trailDistance >= tuning_.waveTrailSpacing)
			{
				watch.trailDistance = 0.0f;
				Surface trail;
				trail.shape = Shape::Streak;
				trail.position = OnFloor(position - direction * (tuning_.waveTrailSpacing * 0.5f));
				trail.axisX = SideOf(direction) * width;
				trail.axisY = kUp;
				trail.axisZ = direction * tuning_.waveTrailSpacing;
				trail.color = color * 0.6f;
				trail.duration = tuning_.waveTrailSec * (boss.IsPhase2() ? tuning_.phase2Boost : 1.0f);
				trail.owner = &boss;
				Emit(trail);
			}
		}
		else if (watch.active && !canceled)
		{
			// 当たったか、届く距離の端で崩れた
			Burst burst;
			burst.count = tuning_.mobShards;
			burst.radius = 0.8f;
			burst.outSpeed = 1.5f;
			burst.upSpeed = 3.5f;
			burst.push = watch.direction * 3.0f;
			EmitShards(watch.position, burst, color, &boss);
		}
		watch.active = active;
	}
}

void EnemyAttackFx::UpdateSoldiers()
{
	if (!sources_.soldiers)
	{
		return;
	}
	const NoiseSoldierTuning& enemy = sources_.soldiers->GetTuning();
	for (size_t i = 0; i < sources_.soldiers->GetSoldierCount(); ++i)
	{
		const NoiseSoldier& soldier = sources_.soldiers->GetSoldier(i);
		const NoiseSoldier::State state = soldier.GetState();
		const NoiseSoldier::State last = soldierStates_[i];
		soldierStates_[i] = state;
		if (state == last)
		{
			continue;
		}
		if (state == NoiseSoldier::State::Hit || state == NoiseSoldier::State::Dead || state == NoiseSoldier::State::Inactive)
		{
			Cancel(&soldier);
			continue;
		}
		Vector3 hitCenter;
		float radius = 0.0f;
		if (state != NoiseSoldier::State::Attack || !soldier.GetAttackSphere(enemy, hitCenter, radius))
		{
			continue;
		}
		const Vector3 body = soldier.GetPosition();
		const Vector3 facing = Vector3{ hitCenter.x - body.x, 0.0f, hitCenter.z - body.z }.Normalize();
		const float length = enemy.attackReach + radius;
		// 肩口から斜めに振り下ろす。弧は平らなので、面がカメラへ向く側の肩を選ぶ（逆だと線にしか見えない）
		const Vector3 side = SideOf(facing);
		const float shoulder = camera_ && Vector3::Dot(side, camera_->GetTranslate() - body) < 0.0f ? -1.0f : 1.0f;
		const Vector3 across = side * (shoulder * std::cos(kSoldierTilt)) - kUp * std::sin(kSoldierTilt);
		const Vector3 forward = facing - kUp * (kSoldierDrop / (std::max)(length, kEpsilon));
		EmitSlash({ body.x, kSoldierHeight, body.z }, across * radius, forward * length, tuning_.soldierSweepSec, tuning_.soldierFadeSec, tuning_.mobColor, &soldier);
		EmitFloor(Shape::Crack, Motion::Fade, hitCenter, radius, 1.0f, tuning_.soldierFadeSec * 2.0f, tuning_.mobColor, &soldier);
		Burst burst;
		burst.count = tuning_.mobShards;
		burst.radius = radius * 0.3f;
		burst.outSpeed = 2.5f;
		burst.upSpeed = 3.5f;
		burst.size = 0.06f;
		burst.duration = 0.3f;
		EmitShards(OnFloor(hitCenter), burst, tuning_.mobColor, &soldier);
		SoundBoard::GetInstance().Play(SoundNames::kEnemySlash, 0.7f);
	}
}

void EnemyAttackFx::UpdateRushers()
{
	if (!sources_.rushers)
	{
		return;
	}
	for (size_t i = 0; i < sources_.rushers->GetRusherCount(); ++i)
	{
		const RushEnemy& rusher = sources_.rushers->GetRusher(i);
		if (rusher.GetGameObject())
		{
			UpdateRush(rusherRushes_[i], *rusher.GetGameObject(), rusher.GetFacing(), sources_.rushers->GetTuning().rushHitRadius,
				rusher.GetState() == RushEnemy::State::Rush, rusher.IsRecovering() && !rusher.IsParryBroken(), false, tuning_.mobColor);
		}
	}
}

void EnemyAttackFx::UpdateShooters()
{
	if (!sources_.shooters)
	{
		return;
	}
	for (size_t i = 0; i < sources_.shooters->GetShooterCount(); ++i)
	{
		const ShooterEnemy& shooter = sources_.shooters->GetShooter(i);
		ShotWatch& watch = bolts_[i];
		const ShooterEnemy::BoltState bolt = shooter.GetBoltState();
		const bool active = bolt == ShooterEnemy::BoltState::Incoming;
		const bool started = active && !watch.active;
		// 撃ち返されたら自機側の弾になる。こちらの着弾は出さない
		const bool ended = !active && watch.active && bolt == ShooterEnemy::BoltState::None;
		if (active)
		{
			watch.position = shooter.GetBoltPosition();
			watch.direction = shooter.GetBoltDirection();
		}
		watch.active = active;
		if (!started && !ended)
		{
			continue;
		}
		// 弾の向きに正対した輪が開いて、粒が前か四方へ散る
		const Vector3 side = SideOf(watch.direction);
		Surface ring;
		ring.shape = Shape::Ring;
		ring.motion = Motion::Expand;
		ring.position = watch.position;
		ring.axisX = side * kShotRingRadius;
		ring.axisY = watch.direction;
		ring.axisZ = kUp * kShotRingRadius;
		ring.color = started ? tuning_.coreColor : tuning_.mobColor;
		ring.duration = kShotRingSec;
		ring.owner = &shooter;
		Emit(ring);
		Burst burst;
		burst.count = tuning_.mobShards;
		burst.radius = 0.1f;
		burst.outSpeed = started ? 1.5f : 3.0f;
		burst.upSpeed = 2.0f;
		burst.size = 0.06f;
		burst.duration = 0.3f;
		burst.push = watch.direction * (started ? 6.0f : -1.0f);
		EmitShards(watch.position, burst, tuning_.mobColor, &shooter);
		SoundBoard::GetInstance().Play(started ? SoundNames::kEnemyShot : SoundNames::kEnemyImpact, started ? 1.0f : 0.5f);
	}
}

void EnemyAttackFx::EmitPlayerHit(const Vector3& position, const Vector3& direction, float intensity)
{
	const Vector3& color = sources_.boss && sources_.boss->IsActive() ? BossColor(*sources_.boss) : tuning_.mobColor;
	const Vector3 side = SideOf(direction);
	EffectLayers::GetInstance().PlaySkid(position, direction, 0.5f, kPlayerHitDust);
	const float length = kPlayerHitSlashLength * (0.5f + 0.5f * intensity);
	// 体を裂く短い傷。攻撃の向きに抜ける
	const Vector3 across = (side - kUp) * (length * 0.7f);
	EmitSlash(position - direction * (length * 0.5f), across, direction * length + kUp * 0.3f, kPlayerHitSweepSec, kPlayerHitFadeSec, color, nullptr);
	Burst burst;
	burst.count = static_cast<int>(static_cast<float>(kPlayerHitShards) * (0.5f + 0.5f * intensity));
	burst.radius = 0.25f;
	burst.outSpeed = 2.5f;
	burst.upSpeed = 4.0f;
	burst.size = 0.08f;
	burst.duration = 0.45f;
	burst.push = direction * 4.0f;
	EmitShards(position, burst, color, nullptr);
}

// ------------------------------------------------------------
// 出す・消す
// ------------------------------------------------------------
void EnemyAttackFx::Emit(const Surface& surface)
{
	if (!tuning_.enabled)
	{
		return;
	}
	if (surface.shape == Shape::Crack)
	{
		LimitCracks();
	}
	Surface* slot = &surfaces_[0];
	for (Surface& candidate : surfaces_)
	{
		if (candidate.duration - candidate.age < slot->duration - slot->age)
		{
			slot = &candidate;
		}
	}
	*slot = surface;
}

void EnemyAttackFx::LimitCracks()
{
	size_t count = 0;
	Surface* oldest = nullptr;
	for (Surface& crack : surfaces_)
	{
		if (crack.shape != Shape::Crack || crack.duration - crack.age <= kCrackQuitSec)
		{
			continue;
		}
		++count;
		if (!oldest || crack.age > oldest->age)
		{
			oldest = &crack;
		}
	}
	// 急に消さず、消えかけの所まで時間を進める
	if (count >= kMaxCracks && oldest)
	{
		oldest->age = (std::max)(oldest->age, oldest->duration - kCrackQuitSec);
	}
}

void EnemyAttackFx::EmitFloor(Shape shape, Motion motion, const Vector3& center, float radius, float height, float duration, const Vector3& color, const void* owner)
{
	// 向きを毎回変えて、同じ模様に見えないようにする
	const float angle = Rand(0.0f, kTwoPi);
	Surface surface;
	surface.shape = shape;
	surface.motion = motion;
	surface.position = OnFloor(center);
	surface.axisX = Vector3{ std::cos(angle), 0.0f, -std::sin(angle) } * radius;
	surface.axisY = kUp * height;
	surface.axisZ = Vector3{ std::sin(angle), 0.0f, std::cos(angle) } * radius;
	surface.color = color;
	surface.duration = duration;
	surface.owner = owner;
	Emit(surface);
}

void EnemyAttackFx::EmitSlash(const Vector3& center, const Vector3& axisX, const Vector3& axisZ, float sweepSec, float fadeSec, const Vector3& color, const void* owner)
{
	Surface surface;
	surface.shape = Shape::Arc;
	surface.motion = Motion::Sweep;
	surface.position = center;
	surface.axisX = axisX;
	// 平らなので厚みの向きは見えない。逆行列が作れるように、面に垂直にしておく
	surface.axisY = Vector3{ axisZ.y * axisX.z - axisZ.z * axisX.y, axisZ.z * axisX.x - axisZ.x * axisX.z, axisZ.x * axisX.y - axisZ.y * axisX.x }.Normalize();
	surface.axisZ = axisZ;
	surface.color = color;
	surface.duration = sweepSec + fadeSec;
	surface.sweepSec = sweepSec;
	surface.owner = owner;
	Emit(surface);
	surface.shape = Shape::ArcCore;
	surface.color = tuning_.coreColor;
	Emit(surface);
}

void EnemyAttackFx::EmitShards(const Vector3& center, const Burst& burst, const Vector3& color, const void* owner)
{
	if (!tuning_.enabled)
	{
		return;
	}
	for (int i = 0; i < burst.count; ++i)
	{
		Shard* slot = &shards_[0];
		for (Shard& candidate : shards_)
		{
			if (candidate.duration - candidate.age < slot->duration - slot->age)
			{
				slot = &candidate;
			}
		}
		const float angle = Rand(0.0f, kTwoPi);
		const Vector3 out = { std::cos(angle), 0.0f, std::sin(angle) };
		slot->position = center + out * (burst.radius * Rand(0.2f, 1.0f));
		slot->position.y = (std::max)(slot->position.y, burst.size);
		slot->velocity = out * (burst.outSpeed * Rand(0.4f, 1.0f)) + burst.push * Rand(0.5f, 1.2f);
		slot->velocity.y += burst.upSpeed * Rand(0.35f, 1.0f);
		slot->color = i % 4 == 0 ? tuning_.coreColor : color;
		slot->size = burst.size * Rand(0.5f, 1.2f);
		slot->age = 0.0f;
		slot->duration = burst.duration * Rand(0.6f, 1.0f);
		slot->owner = owner;
	}
}

void EnemyAttackFx::Cancel(const void* owner)
{
	const auto stop = [owner](auto& items)
	{
		for (auto& item : items)
		{
			if (item.owner == owner)
			{
				item.duration = 0.0f;
				item.owner = nullptr;
			}
		}
	};
	stop(surfaces_);
	stop(shards_);
	stop(ghosts_);
}

float EnemyAttackFx::Rand(float lo, float hi)
{
	constexpr unsigned int kMul = 1664525u;
	constexpr unsigned int kAdd = 1013904223u;
	constexpr float kToUnit = 1.0f / 4294967296.0f;
	seed_ = seed_ * kMul + kAdd;
	return lo + (hi - lo) * static_cast<float>(seed_) * kToUnit;
}

// ------------------------------------------------------------
// 並べる
// ------------------------------------------------------------
void EnemyAttackFx::Push(Shape shape, const Vector3& position, const Vector3& x, const Vector3& y, const Vector3& z, const Vector3& color, float alpha, float slide)
{
	Pool& pool = pools_[static_cast<size_t>(shape)];
	if (pool.used >= pool.objects.size() || alpha <= 0.0f)
	{
		return;
	}
	// 強い演出の下では薄くする。波の刃（Fin）と尾（Streak）は、見えないと避けられないので引かない
	if (shape != Shape::Fin && shape != Shape::Streak)
	{
		alpha *= EffectLayers::GetInstance().GetStrength(position, EffectLayers::Tier::Warning, shape == Shape::Crack || shape == Shape::Box);
		// 避けた後は、自機の周りの破片とひび割れを引く。次の攻撃の輪や壁は引かない
		if (shape == Shape::Box || shape == Shape::Crack)
		{
			alpha *= EffectLayers::GetInstance().GetClear(position);
		}
	}
	KCE::Object3d& object = *pool.objects[pool.used++];
	object.UpdateMatrixWithWorld(MakeWorld(x, y, z, position));
	object.SetColor({ color.x * tuning_.brightness, color.y * tuning_.brightness, color.z * tuning_.brightness, (std::min)(alpha, 1.0f) });
	// 模様をずらすのは、弧と、流れる刃だけ
	if (shape == Shape::Arc || shape == Shape::ArcCore || shape == Shape::Fin)
	{
		object.GetModel()->SetUVTranslate({ slide, 0.0f, 0.0f });
	}
}

void EnemyAttackFx::PushBox(const Vector3& position, float size, const Vector3& color, float alpha)
{
	Push(Shape::Box, position, { size, 0.0f, 0.0f }, { 0.0f, size, 0.0f }, { 0.0f, 0.0f, size }, color, alpha);
}

void EnemyAttackFx::BuildSurfaces()
{
	for (Pool& pool : pools_)
	{
		pool.used = 0;
	}
	for (const Surface& surface : surfaces_)
	{
		if (surface.age >= surface.duration)
		{
			continue;
		}
		const float t = surface.age / surface.duration;
		switch (surface.motion)
		{
		case Motion::Fade:
		{
			// ひびは一気に開いて、しばらく残ってから消える。擦り跡は出た大きさのまま
			const float open = surface.shape == Shape::Crack ? kCrackStartScale + (1.0f - kCrackStartScale) * EaseOut(t / kCrackOpenRatio) : 1.0f;
			const float fade = 1.0f - std::clamp((t - kCrackFadeStart) / (1.0f - kCrackFadeStart), 0.0f, 1.0f);
			Push(surface.shape, surface.position, surface.axisX * open, surface.axisY, surface.axisZ * open, surface.color * (0.35f + 0.65f * (1.0f - t)), fade);
			break;
		}
		case Motion::Expand:
		{
			const float scale = kExpandStart + (1.0f - kExpandStart) * EaseOut(t);
			// 広がるほど低くなる。立たない輪は高さが見えないので同じ式でいい
			Push(surface.shape, surface.position, surface.axisX * scale, surface.axisY * (std::max)(1.0f - t * t, kEpsilon), surface.axisZ * scale, surface.color, 1.0f - t * t);
			break;
		}
		case Motion::Sweep:
		{
			const bool sweeping = surface.age < surface.sweepSec;
			const float tail = std::clamp((surface.age - surface.sweepSec) / (std::max)(surface.duration - surface.sweepSec, kEpsilon), 0.0f, 1.0f);
			// 模様を横へ送る。+span で弧の手前、0 で弧いっぱい、-span で先へ抜け切る
			const float slide = sweeping ? kSlashTextureSpan * (1.0f - surface.age / (std::max)(surface.sweepSec, kEpsilon)) : -kSlashTextureSpan * tail * tail;
			Push(surface.shape, surface.position, surface.axisX, surface.axisY, surface.axisZ, surface.color, 1.0f - tail * tail, slide);
			break;
		}
		}
	}
	for (const Shard& shard : shards_)
	{
		if (shard.age < shard.duration)
		{
			const float rest = 1.0f - shard.age / shard.duration;
			PushBox(shard.position, shard.size * std::sqrt(rest), shard.color, 1.0f);
		}
	}
	for (Ghost& ghost : ghosts_)
	{
		if (ghost.object && ghost.age < ghost.duration)
		{
			ghost.object->UpdateMatrixWithWorld(ghost.world);
			const float brightness = tuning_.brightness;
			ghost.object->SetColor({ ghost.color.x * brightness, ghost.color.y * brightness, ghost.color.z * brightness, tuning_.rushGhostAlpha * (1.0f - ghost.age / ghost.duration) });
		}
	}
	if (sources_.boss && sources_.boss->GetGameObject())
	{
		BuildBoss(*sources_.boss);
	}
	if (tuning_.enabled)
	{
		BuildMobCharges();
	}
}

void EnemyAttackFx::BuildBoss(const Boss& boss)
{
	const Vector3& color = BossColor(boss);
	const float scroll = std::floor(clock_ * kWaveScroll * kScrollSteps) / kScrollSteps;
	// 波の刃。先頭が判定の球の前端、横幅が球の幅にぴったり重なる
	for (size_t i = 0; i < kWaveCount; ++i)
	{
		Vector3 position;
		Vector3 direction;
		float width = 0.0f;
		if (!boss.GetWave(i, position, direction, width))
		{
			continue;
		}
		const Vector3 side = SideOf(direction);
		const Vector3 base = OnFloor(position) + direction * (width * (1.0f - kFinBulge));
		const float height = tuning_.waveHeight * (boss.IsPhase2() ? 1.0f + (tuning_.phase2Boost - 1.0f) * 0.5f : 1.0f);
		Push(Shape::Fin, base, side * width, kUp * height, direction * width, color, 1.0f, scroll);
		Push(Shape::Fin, base - direction * kWaveEchoBack, side * (width * kWaveEchoScale), kUp * (height * kWaveEchoScale), direction * width, tuning_.coreColor * 0.5f, 0.8f, -scroll);
	}
	if (!tuning_.enabled)
	{
		return;
	}

	const BossAttackDef* def = boss.GetCurrentAttack();
	if (bossRush_.active && def)
	{
		const Vector3 position = boss.GetPosition();
		const Vector3 base = OnFloor(position) + boss.GetFacing() * (def->width * (1.0f - kFinBulge));
		Push(Shape::Fin, base, SideOf(boss.GetFacing()) * def->width, kUp * kRushFinHeight, boss.GetFacing() * def->width, color, 0.9f, scroll);
		BuildRushTrail(*boss.GetGameObject(), bossRush_.start, boss.GetFacing(), def->width, tuning_.rushTrailLength * (boss.IsPhase2() ? tuning_.phase2Boost : 1.0f), color);
	}
	if (!def || boss.GetState() != Boss::State::Telegraph)
	{
		return;
	}

	// 溜め。技ごとに集まる所を変えて、構えと合わせて見分けられるようにする
	const Vector3 body = boss.GetPosition();
	const Vector3& facing = boss.GetFacing();
	const float progress = boss.GetTelegraphProgress();
	const int count = static_cast<int>(static_cast<float>(tuning_.chargeCount) * (boss.IsPhase2() ? tuning_.phase2Boost : 1.0f));
	switch (def->type)
	{
	case BossAttackType::Rush:
		BuildCharge(body, tuning_.chargeRadius, count, kBossChargeSize, progress, color);
		break;
	case BossAttackType::Slam:
		BuildCharge(body + kUp * kSlamChargeLift, tuning_.chargeRadius, count, kBossChargeSize, progress, color);
		break;
	case BossAttackType::Combo:
		for (float hand : { -1.0f, 1.0f })
		{
			BuildCharge(body + SideOf(facing) * (hand * kClawChargeSide), tuning_.chargeRadius * 0.4f, count / 2, kBossChargeSize, progress, color);
		}
		break;
	case BossAttackType::Wave:
		BuildCharge(body + facing * kMouthForward + kUp * kMouthLift, tuning_.chargeRadius * 0.8f, count, kBossChargeSize, progress, color);
		break;
	}
}

void EnemyAttackFx::BuildRushTrail(const KCE::GameObject& body, const Vector3& start, const Vector3& facing, float halfWidth, float maxLength, const Vector3& color)
{
	const Vector3 position = body.GetPosition();
	const Vector3 moved = { position.x - start.x, 0.0f, position.z - start.z };
	const float half = (std::min)(moved.Length(), maxLength) * 0.5f;
	if (half <= kEpsilon)
	{
		return;
	}
	const Vector3 side = SideOf(facing);
	const Vector3 center = Vector3{ position.x, 0.0f, position.z } - facing * half;
	// 床に1枚、体の左右に立てて2枚。どこから見ても尾に見える
	Push(Shape::Streak, OnFloor(center), side * halfWidth, kUp, facing * half, color * 0.7f, kRushTrailAlpha);
	for (float hand : { -1.0f, 1.0f })
	{
		const Vector3 wall = center + side * (hand * halfWidth * 0.55f) + kUp * (halfWidth * kRushTrailLift);
		Push(Shape::Streak, wall, kUp * (halfWidth * kRushTrailLift * 0.9f), side, facing * half, color, kRushTrailAlpha);
	}
}

void EnemyAttackFx::BuildMobCharges()
{
	const float scroll = std::floor(clock_ * kWaveScroll * kScrollSteps) / kScrollSteps;
	if (sources_.soldiers)
	{
		for (size_t i = 0; i < sources_.soldiers->GetSoldierCount(); ++i)
		{
			const NoiseSoldier& soldier = sources_.soldiers->GetSoldier(i);
			const NoiseSoldierTuning& enemy = sources_.soldiers->GetTuning();
			float timeToHit = 0.0f;
			Vector3 center;
			float radius = 0.0f;
			if (soldier.GetState() == NoiseSoldier::State::Telegraph && soldier.GetThreat(enemy, timeToHit, center, radius))
			{
				BuildCharge(soldier.GetPosition() + kUp, kMobChargeRadius, kMobChargeCount, kMobChargeSize, 1.0f - timeToHit / (std::max)(enemy.telegraphSec, kEpsilon), tuning_.mobColor);
			}
		}
	}
	if (sources_.rushers)
	{
		const RushEnemyTuning& enemy = sources_.rushers->GetTuning();
		for (size_t i = 0; i < sources_.rushers->GetRusherCount(); ++i)
		{
			const RushEnemy& rusher = sources_.rushers->GetRusher(i);
			if (rusher.IsTelegraphing())
			{
				BuildCharge(rusher.GetPosition(), kMobChargeRadius, kMobChargeCount, kMobChargeSize, rusher.GetTelegraphProgress(enemy), tuning_.mobColor);
			}
			else if (rusherRushes_[i].active)
			{
				const Vector3& facing = rusher.GetFacing();
				const Vector3 base = OnFloor(rusher.GetPosition()) + facing * (enemy.rushHitRadius * (1.0f - kFinBulge));
				Push(Shape::Fin, base, SideOf(facing) * enemy.rushHitRadius, kUp * kRusherFinHeight, facing * enemy.rushHitRadius, tuning_.mobColor, 0.9f, scroll);
				BuildRushTrail(*rusher.GetGameObject(), rusherRushes_[i].start, facing, enemy.rushHitRadius, tuning_.rushTrailLength, tuning_.mobColor);
			}
		}
	}
	if (sources_.shooters)
	{
		const ShooterEnemyTuning& enemy = sources_.shooters->GetTuning();
		for (size_t i = 0; i < sources_.shooters->GetShooterCount(); ++i)
		{
			const ShooterEnemy& shooter = sources_.shooters->GetShooter(i);
			float timeToHit = 0.0f;
			Vector3 muzzle;
			Vector3 end;
			float radius = 0.0f;
			if (shooter.IsTelegraphing() && shooter.GetThreat(enemy, timeToHit, muzzle, end, radius))
			{
				const float progress = shooter.GetTelegraphProgress(enemy);
				muzzle.y = shooter.GetPosition().y;
				BuildCharge(muzzle, kMobChargeRadius, kMobChargeCount, kMobChargeSize, progress, tuning_.mobColor);
				// 砲口で育つ光の塊。弾の大きさまで
				PushBox(muzzle, radius * 0.7f * progress, tuning_.mobColor, 0.9f);
			}
			if (bolts_[i].active)
			{
				const Vector3& direction = shooter.GetBoltDirection();
				const float half = tuning_.boltTailLength * 0.5f;
				const Vector3 center = shooter.GetBoltPosition() - direction * half;
				const Vector3 side = SideOf(direction);
				Push(Shape::Streak, center, side * kBoltTailWidth, kUp, direction * half, tuning_.mobColor, 0.9f);
				Push(Shape::Streak, center, kUp * kBoltTailWidth, side, direction * half, tuning_.mobColor, 0.9f);
			}
		}
	}
}

void EnemyAttackFx::BuildCharge(const Vector3& target, float radius, int count, float size, float progress, const Vector3& color)
{
	// 合図の光が出るころには消えておく
	const float fade = std::clamp((kChargeFadeStart + kChargeFadeSpan - progress) / kChargeFadeSpan, 0.0f, 1.0f);
	const float strength = std::clamp(progress / kChargeInRatio, 0.0f, 1.0f) * fade;
	if (strength <= 0.0f)
	{
		return;
	}
	for (int i = 0; i < count; ++i)
	{
		const float cycle = clock_ * kChargeRate + Hash01(i);
		const float t = cycle - std::floor(cycle);
		// 1周ごとに出る向きを変える
		const int key = i * 31 + static_cast<int>(cycle) * 7;
		const float angle = Hash01(key + 1) * kTwoPi;
		const Vector3 out = { std::cos(angle), Hash01(key + 2) * 1.2f - 0.5f, std::sin(angle) };
		Vector3 position = target + out * (radius * (1.0f - t * t));
		position.y = (std::max)(position.y, kChargeMinHeight);
		PushBox(position, size * strength * std::sin(t * kTwoPi * 0.5f), color * tuning_.chargeBrightness, 0.9f);
	}
}

void EnemyAttackFx::DrawSurfaces() const
{
	for (const Ghost& ghost : ghosts_)
	{
		if (ghost.object && ghost.age < ghost.duration)
		{
			ghost.object->Draw();
		}
	}
	for (const Pool& pool : pools_)
	{
		for (size_t i = 0; i < pool.used; ++i)
		{
			pool.objects[i]->Draw();
		}
	}
}
