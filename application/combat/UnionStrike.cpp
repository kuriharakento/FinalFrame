#include "combat/UnionStrike.h"
#include "feedback/EffectLayers.h"
#include "ui/LoadPump.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "base/Camera.h"
#include "combat/BossTuning.h"
#include "combat/EnemyModel.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "graphics/3d/Object3d.h"
#include "manager/scene/LightManager.h"

using KCE::Vector3;
using KCE::Vector4;

namespace
{
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kMinDuration = 1e-4f;
constexpr float kFinished = 1000.0f;
constexpr Vector3 kUp = { 0.0f, 1.0f, 0.0f };

// 立ち位置。ボスから手前（カメラ側）への距離と、画面の左右（m）。自機は左から右へ、お供は右から左へ抜ける
constexpr float kPlayerFront = 2.75f;
constexpr float kPlayerReadySide = -1.7f;
constexpr float kPlayerEndSide = 1.15f;
constexpr float kCompanionFront = 2.5f;
constexpr float kCompanionReadySide = 1.95f;
constexpr float kCompanionEndSide = -1.95f;
// お供の浮く高さ（床から。m）。構えで振りかぶって、斬りながら下りる
constexpr float kCompanionReadyHeight = 1.95f;
constexpr float kCompanionEndHeight = 1.35f;
// 位置に着くまでの、構えの長さに対する割合。残りは止まって溜めを見せる
constexpr float kSettleRatio = 0.62f;
// 交差して抜けるまでの秒
constexpr float kCrossSec = 0.13f;
// お供の向き。ボスを見たまま、この分だけカメラへ顔を向ける（0 でボス、1 でカメラ）
constexpr float kCompanionFaceCamera = 0.6f;
// 巨大化で、一度大きくなりすぎてから落ち着く量
constexpr float kGrowOvershoot = 0.18f;
// 動ける範囲の端から、体の分だけ内側に置く（m）
constexpr float kPlayerMargin = 0.5f;
constexpr float kCameraMargin = 0.4f;

// カメラ。見る高さ（床から。m）と、手前へ寄せて見る量（m）
constexpr float kLookHeight = 1.75f;
constexpr float kLookFront = 0.7f;
constexpr float kBlendInSec = 0.2f;
// 構えの間に近づく割合と、斬った瞬間に引く割合
constexpr float kPushIn = 0.09f;
constexpr float kKickBack = 0.07f;
// 斬った瞬間の揺れ。大きさ（m）・速さ（ラジアン/秒）・おさまる速さ
constexpr float kShakeMeters = 0.16f;
constexpr float kShakeSpeed = 95.0f;
constexpr float kShakeDecay = 11.0f;
// カメラを横へ回り込ませる候補（ラジアン）。壁ぎわで後ろに置けないときに使う
constexpr float kCameraAngles[] = { 0.35f, -0.35f, 0.8f, -0.8f, 1.25f, -1.25f };
constexpr float kMinCameraRatio = 0.92f;

// 斬撃。中心の高さ（床から。m）・ボスから手前への距離・半分の長さと太さ（m）・傾き（度）
constexpr char kSlashModel[] = "union/slash";
constexpr float kSlashHeight = 1.9f;
constexpr float kSlashFront = 1.95f;
constexpr float kPlayerSlashLength = 4.6f;
constexpr float kPlayerSlashWidth = 0.2f;
constexpr float kPlayerSlashDegrees = -33.0f;
constexpr float kClawSlashLength = 4.0f;
constexpr float kClawSlashWidth = 0.13f;
constexpr float kClawSlashDegrees = 40.0f;
constexpr int kClawCount = 3;
constexpr float kClawGap = 0.72f;
constexpr float kClawDelaySec = 0.02f;
constexpr float kCoreWidthRatio = 0.4f;
constexpr float kSlashGrowSec = 0.07f;
constexpr float kSlashHoldSec = 0.12f;
constexpr float kSlashThinSec = 0.26f;
// 色。自機は白、お供は若草色。金（パリィ）と水色（必殺技）は使わない
constexpr Vector3 kPlayerSlashColor = { 1.0f, 1.25f, 1.15f };
constexpr Vector3 kClawSlashColor = { 0.25f, 1.5f, 0.4f };
constexpr Vector3 kSlashCoreColor = { 1.9f, 2.1f, 1.9f };
// お供が持つ光の刃。半分の長さと太さ（m）、体からの離れ（m）、構えと振り切りの傾き（度）
constexpr float kBladeLength = 1.1f;
constexpr float kBladeWidth = 0.17f;
constexpr float kBladeOffset = 1.4f;
constexpr float kBladeReadyDegrees = 42.0f;
constexpr float kBladeEndDegrees = 215.0f;

// 花。咲く輪の内側と外側の半径（m）、大きさ、外へ広がる遅れ・開く秒・しぼむ秒
constexpr const char* kFlowerModels[] = { "awaken/flower_a", "awaken/flower_b" };
constexpr char kPetalModel[] = "awaken/petal";
constexpr float kFlowerInner = 1.1f;
constexpr float kFlowerOuter = 3.3f;
// 低いカメラの前に草が立って体を隠さないように、手前側はここまで（m）
constexpr float kFlowerFront = 1.5f;
constexpr float kFlowerMinSize = 0.85f;
constexpr float kFlowerMaxSize = 1.35f;
constexpr float kFlowerSpreadSec = 0.16f;
constexpr float kFlowerOpenSec = 0.16f;
constexpr float kFlowerCloseSec = 0.22f;
constexpr float kFlowerOvershoot = 0.3f;
constexpr Vector4 kFlowerColor = { 1.35f, 1.35f, 1.3f, 1.0f };
constexpr Vector4 kPetalColor = { 1.45f, 0.95f, 1.1f, 1.0f };
constexpr float kGoldenAngle = 2.3999632f;
// 花びら。大きさ・飛ぶ速さ（m/s）・落ちる速さ・空気の抵抗・回る速さ
constexpr float kPetalSize = 0.32f;
constexpr float kPetalOutSpeed = 6.5f;
constexpr float kPetalUpSpeed = 5.5f;
constexpr float kPetalGravity = 7.0f;
constexpr float kPetalDrag = 2.2f;
constexpr float kPetalSpin = 7.0f;

// 明かり。構えの間はお供、斬ったあとはボスを照らす
constexpr char kLightName[] = "UnionStrikeLight";
constexpr Vector4 kLightColor = { 0.72f, 1.0f, 0.74f, 1.0f };
constexpr float kLightDecay = 1.2f;
constexpr float kLightRadius = 13.0f;
constexpr float kLightHeight = 2.6f;
constexpr float kReadyLight = 1.1f;
constexpr float kCutLight = 6.5f;
constexpr float kLightFade = 4.5f;
// 鳴き声の高さ（半音）。大きい間は低い
constexpr float kBigVoiceSemitones = -7.0f;

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

/** @brief 出だしが速く、だんだん止まる */
float EaseOut(float t)
{
	const float x = 1.0f - std::clamp(t, 0.0f, 1.0f);
	return 1.0f - x * x * x;
}

/** @brief 0 から 1 へ、少し行き過ぎてから落ち着く */
float Pop(float t, float overshoot)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return EaseOut(x) + overshoot * std::sin(x * std::numbers::pi_v<float>);
}

KCE::Matrix4x4 MakeWorld(const Vector3& x, const Vector3& y, const Vector3& z, const Vector3& position)
{
	KCE::Matrix4x4 m{};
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

float YawTo(const Vector3& from, const Vector3& to)
{
	return std::atan2(to.x - from.x, to.z - from.z);
}
} // namespace

UnionStrike::UnionStrike() = default;
UnionStrike::~UnionStrike() = default;

void UnionStrike::Initialize(KCE::GameObjectManager* manager, KCE::Object3dCommon* common, KCE::LightManager* lights, const BossTuning* tuning)
{
	tuning_ = tuning;
	lights_ = lights;
	const auto create = [manager](const char* model) -> KCE::GameObject*
	{
		KCE::GameObject* object = manager ? manager->CreateGameObject("UnionStrike_Bloom") : nullptr;
		LoadPump::Tick();
		if (!object)
		{
			return nullptr;
		}
		ApplyModel(*object, model);
		if (KCE::IRenderable3d* renderable = object->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
		object->SetColor(kFlowerColor);
		object->SetVisible(false);
		return object;
	};
	for (size_t i = 0; i < flowers_.size(); ++i)
	{
		flowers_[i].object = create(kFlowerModels[i % std::size(kFlowerModels)]);
	}
	for (Petal& petal : petals_)
	{
		petal.object = create(kPetalModel);
		if (petal.object)
		{
			petal.object->SetColor(kPetalColor);
		}
	}

	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	models->LoadModel(kSlashModel, ".obj");
	for (std::unique_ptr<KCE::Object3d>& slash : slashes_)
	{
		if (!common || !models->FindModel(kSlashModel))
		{
			break;
		}
		slash = std::make_unique<KCE::Object3d>();
		slash->Initialize(common);
		LoadPump::Tick();
		slash->SetModel(std::string(kSlashModel));
		slash->SetEnableLighting(false);
		slash->SetRenderQueue(KCE::RenderQueue::Transparent);
	}
	if (lights_)
	{
		lights_->AddPointLight(kLightName);
		lights_->SetPointLightColor(kLightName, kLightColor);
		lights_->SetPointLightDecay(kLightName, kLightDecay);
		lights_->SetPointLightRadius(kLightName, kLightRadius);
		lights_->SetPointLightIntensity(kLightName, 0.0f);
	}
}

void UnionStrike::Finalize()
{
	Stop();
	if (lights_)
	{
		lights_->RemovePointLight(kLightName);
	}
	lights_ = nullptr;
	tuning_ = nullptr;
	flowers_ = {};
	petals_ = {};
	for (std::unique_ptr<KCE::Object3d>& slash : slashes_)
	{
		slash.reset();
	}
}

Vector3 UnionStrike::ClampToStage(const Vector3& position, float margin) const
{
	const float limit = stageHalfSize_ - margin;
	return { std::clamp(position.x, -limit, limit), position.y, std::clamp(position.z, -limit, limit) };
}

Vector3 UnionStrike::PickCameraSide(const Vector3& toPlayer, float cameraYaw) const
{
	const auto rotate = [&toPlayer](float angle)
	{
		return Vector3{ toPlayer.x * std::cos(angle) + toPlayer.z * std::sin(angle), 0.0f, toPlayer.z * std::cos(angle) - toPlayer.x * std::sin(angle) };
	};
	const float distance = tuning_->unionCameraDistance;
	// 今のカメラに近い側から試す
	const Vector3 now = { -std::sin(cameraYaw), 0.0f, -std::cos(cameraYaw) };
	const float sign = rotate(kCameraAngles[0]).x * now.x + rotate(kCameraAngles[0]).z * now.z >= rotate(-kCameraAngles[0]).x * now.x + rotate(-kCameraAngles[0]).z * now.z ? 1.0f : -1.0f;
	Vector3 best = toPlayer;
	float bestRoom = 0.0f;
	for (const float angle : kCameraAngles)
	{
		const Vector3 side = rotate(angle * sign);
		// 壁で縮まずに、どれだけ離れられるか
		const Vector3 placed = ClampToStage(boss_ + side * distance, kCameraMargin) - boss_;
		const float room = (placed.x * side.x + placed.z * side.z) / distance;
		if (room >= kMinCameraRatio)
		{
			return side;
		}
		if (room > bestRoom)
		{
			bestRoom = room;
			best = side;
		}
	}
	return best;
}

void UnionStrike::Start(const Vector3& player, const Vector3& companion, const Vector3& boss, float cameraYaw, float stageHalfSize)
{
	if (!tuning_)
	{
		return;
	}
	Stop();
	stage_ = Stage::Ready;
	time_ = 0.0f;
	sinceCut_ = kFinished;
	impact_ = false;
	stageHalfSize_ = stageHalfSize;
	boss_ = { boss.x, 0.0f, boss.z };

	Vector3 toPlayer = { player.x - boss.x, 0.0f, player.z - boss.z };
	const float distance = toPlayer.Length();
	toPlayer = distance > kMinDuration ? toPlayer / distance : Vector3{ 0.0f, 0.0f, -1.0f };
	const Vector3 side = PickCameraSide(toPlayer, cameraYaw);
	view_ = side * -1.0f;
	right_ = { view_.z, 0.0f, -view_.x };
	cameraFocus_ = boss_ + side * kLookFront;

	const Vector3 ground = { 0.0f, player.y, 0.0f };
	playerFrom_ = player;
	playerReady_ = ClampToStage(boss_ + side * kPlayerFront + right_ * kPlayerReadySide + ground, kPlayerMargin);
	playerEnd_ = ClampToStage(boss_ + side * kPlayerFront + right_ * kPlayerEndSide + ground, kPlayerMargin);
	companionFrom_ = companion;
	companionReady_ = boss_ + side * kCompanionFront + right_ * kCompanionReadySide + kUp * kCompanionReadyHeight;
	companionEnd_ = boss_ + side * kCompanionFront + right_ * kCompanionEndSide + kUp * kCompanionEndHeight;
	companionScale_ = 1.0f;
	UpdateActors();
	SoundBoard::GetInstance().Play("companion_assist", 1.0f, kBigVoiceSemitones);
}

void UnionStrike::Stop()
{
	stage_ = Stage::None;
	sinceCut_ = kFinished;
	impact_ = false;
	blooming_ = false;
	slashUsed_ = 0;
	for (Flower& flower : flowers_)
	{
		if (flower.object)
		{
			flower.object->SetVisible(false);
		}
	}
	for (Petal& petal : petals_)
	{
		if (petal.object)
		{
			petal.object->SetVisible(false);
		}
	}
	if (lights_)
	{
		lights_->SetPointLightIntensity(kLightName, 0.0f);
	}
}

bool UnionStrike::ConsumeImpact()
{
	const bool value = impact_;
	impact_ = false;
	return value;
}

float UnionStrike::GetPlayerMotion() const
{
	return stage_ == Stage::Ready ? std::clamp(time_ / (std::max)(tuning_->unionReadySec * kSettleRatio, kMinDuration), 0.0f, 1.0f)
		: 1.0f + std::clamp(sinceCut_ / kCrossSec, 0.0f, 1.0f);
}

float UnionStrike::GetCompanionCharge() const
{
	return stage_ == Stage::Ready ? Smooth(time_ / (std::max)(tuning_->unionReadySec, kMinDuration)) : -1.0f;
}

float UnionStrike::Rand01()
{
	constexpr unsigned int kMul = 1664525u;
	constexpr unsigned int kAdd = 1013904223u;
	constexpr float kToUnit = 1.0f / 4294967296.0f;
	seed_ = seed_ * kMul + kAdd;
	return static_cast<float>(seed_) * kToUnit;
}

void UnionStrike::EnterCut()
{
	stage_ = Stage::Cut;
	sinceCut_ = 0.0f;
	impact_ = true;
	bloomCenter_ = boss_;
	EffectLayers::GetInstance().PlayUnion(boss_, view_);
	SoundBoard::GetInstance().Play(SoundNames::kSwingHeavy);
	SoundBoard::GetInstance().Play("hit_strong");
	SoundBoard::GetInstance().Play("companion_assist", 1.0f);

	blooming_ = true;
	for (size_t i = 0; i < flowers_.size(); ++i)
	{
		Flower& flower = flowers_[i];
		// 渦の並びで、むらなく輪に散らす
		const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(flowers_.size());
		const float radius = kFlowerInner + (kFlowerOuter - kFlowerInner) * std::sqrt(t);
		const float angle = static_cast<float>(i) * kGoldenAngle;
		Vector3 offset = { std::cos(angle) * radius, 0.0f, std::sin(angle) * radius };
		const float front = -(offset.x * view_.x + offset.z * view_.z);
		if (front > kFlowerFront)
		{
			// はみ出した分は、奥へ折り返す
			offset += view_ * (front * 2.0f);
		}
		flower.position = bloomCenter_ + offset;
		flower.size = kFlowerMinSize + (kFlowerMaxSize - kFlowerMinSize) * Rand01();
		flower.delay = kFlowerSpreadSec * t;
		if (flower.object)
		{
			flower.object->SetPosition(flower.position);
			flower.object->SetRotation({ 0.0f, Rand01() * kTwoPi, 0.0f });
		}
	}
	for (Petal& petal : petals_)
	{
		const float angle = Rand01() * kTwoPi;
		const float out = kPetalOutSpeed * (0.35f + 0.65f * Rand01()); // 速さをばらけさせる（見た目だけの係数）
		petal.position = bloomCenter_ + kUp * kSlashHeight;
		petal.velocity = { std::cos(angle) * out, kPetalUpSpeed * Rand01(), std::sin(angle) * out };
		petal.rotation = { Rand01() * kTwoPi, Rand01() * kTwoPi, 0.0f };
	}
}

void UnionStrike::Update(float realDt, const Vector3& boss)
{
	if (stage_ == Stage::None && !blooming_)
	{
		return;
	}
	time_ += realDt;
	sinceCut_ = (std::min)(sinceCut_ + realDt, kFinished);
	if (stage_ == Stage::Ready && time_ >= tuning_->unionReadySec)
	{
		time_ -= tuning_->unionReadySec;
		EnterCut();
	}
	if (stage_ == Stage::Cut && time_ >= tuning_->unionCutSec)
	{
		stage_ = Stage::Return;
		time_ -= tuning_->unionCutSec;
	}
	if (stage_ == Stage::Return && time_ >= tuning_->unionReturnSec)
	{
		stage_ = Stage::None;
	}
	if (stage_ != Stage::Ready)
	{
		boss_ = { boss.x, 0.0f, boss.z };
	}
	UpdateActors();
	UpdateBloom(realDt);
	UpdateLight();
}

float UnionStrike::CompanionYaw() const
{
	const Vector3 toBoss = { boss_.x - companion_.x, 0.0f, boss_.z - companion_.z };
	const float length = (std::max)(toBoss.Length(), kMinDuration);
	const Vector3 facing = toBoss * ((1.0f - kCompanionFaceCamera) / length) - view_ * kCompanionFaceCamera;
	return std::atan2(facing.x, facing.z);
}

void UnionStrike::UpdateActors()
{
	if (stage_ == Stage::Ready)
	{
		const float move = EaseOut(time_ / (std::max)(tuning_->unionReadySec * kSettleRatio, kMinDuration));
		player_ = playerFrom_ + (playerReady_ - playerFrom_) * move;
		playerYaw_ = YawTo(player_, boss_);
		companion_ = companionFrom_ + (companionReady_ - companionFrom_) * move;
		companionYaw_ = CompanionYaw();
		companionScale_ = 1.0f + (tuning_->unionCompanionScale - 1.0f) * Pop(time_ / (std::max)(tuning_->unionReadySec * kSettleRatio, kMinDuration), kGrowOvershoot);
		return;
	}
	if (stage_ != Stage::Cut)
	{
		return;
	}
	const float cross = EaseOut(sinceCut_ / kCrossSec);
	player_ = playerReady_ + (playerEnd_ - playerReady_) * cross;
	playerYaw_ = YawTo(player_, boss_);
	companion_ = companionReady_ + (companionEnd_ - companionReady_) * cross;
	companionYaw_ = CompanionYaw();
	// 振り切った形を見せてから、元の大きさへ縮む
	const float rest = (std::max)(tuning_->unionCutSec - kCrossSec, kMinDuration);
	const float shrink = Smooth((sinceCut_ - kCrossSec) / rest * 2.0f - 1.0f); // 後ろの半分で縮む
	companionScale_ = tuning_->unionCompanionScale + (1.0f - tuning_->unionCompanionScale) * shrink;
}

void UnionStrike::UpdateBloom(float realDt)
{
	if (!blooming_)
	{
		return;
	}
	const float closeAt = tuning_->unionFlowerSec;
	bool any = false;
	for (Flower& flower : flowers_)
	{
		const float open = Pop((sinceCut_ - flower.delay) / kFlowerOpenSec, kFlowerOvershoot);
		const float size = flower.size * open * (1.0f - Smooth((sinceCut_ - flower.delay - closeAt) / kFlowerCloseSec));
		const bool visible = size > kMinDuration;
		any = any || visible || sinceCut_ < closeAt;
		if (flower.object)
		{
			flower.object->SetVisible(visible);
			flower.object->SetScale({ size, size, size });
		}
	}
	const float petalSize = kPetalSize * (1.0f - Smooth((sinceCut_ - closeAt) / kFlowerCloseSec));
	for (Petal& petal : petals_)
	{
		petal.velocity = petal.velocity * std::exp(-kPetalDrag * realDt);
		petal.velocity.y -= kPetalGravity * realDt;
		petal.position += petal.velocity * realDt;
		petal.position.y = (std::max)(petal.position.y, 0.0f);
		petal.rotation.x += kPetalSpin * realDt;
		petal.rotation.y += kPetalSpin * realDt;
		if (petal.object)
		{
			petal.object->SetVisible(petalSize > kMinDuration);
			petal.object->SetPosition(petal.position);
			petal.object->SetRotation(petal.rotation);
			petal.object->SetScale({ petalSize, petalSize, petalSize });
		}
	}
	blooming_ = any;
}

void UnionStrike::UpdateLight() const
{
	if (!lights_)
	{
		return;
	}
	const bool ready = stage_ == Stage::Ready;
	const Vector3 center = ready ? companion_ : boss_ - view_ * kSlashFront;
	lights_->SetPointLightPosition(kLightName, { center.x, kLightHeight, center.z });
	lights_->SetPointLightIntensity(kLightName, ready ? kReadyLight * GetCompanionCharge() : kCutLight * std::exp(-kLightFade * sinceCut_));
}

void UnionStrike::ApplyCamera(KCE::Camera* camera) const
{
	if (!camera || stage_ == Stage::None)
	{
		return;
	}
	const float push = stage_ == Stage::Ready ? kPushIn * Smooth(time_ / (std::max)(tuning_->unionReadySec, kMinDuration)) : kPushIn - kKickBack * EaseOut(sinceCut_ / kCrossSec);
	Vector3 position = ClampToStage(cameraFocus_ - view_ * (tuning_->unionCameraDistance * (1.0f - push)), kCameraMargin);
	position.y = tuning_->unionCameraHeight;
	const Vector3 look = cameraFocus_ + kUp * kLookHeight - position;
	const float flat = std::sqrt(look.x * look.x + look.z * look.z);
	const KCE::Quaternion rotation = KCE::Quaternion::FromEuler({ std::atan2(-look.y, flat), std::atan2(look.x, look.z), 0.0f });
	if (stage_ != Stage::Ready)
	{
		const float shake = kShakeMeters * std::exp(-kShakeDecay * sinceCut_);
		position += right_ * (shake * std::sin(sinceCut_ * kShakeSpeed)) + kUp * (shake * std::cos(sinceCut_ * kShakeSpeed * 0.8f)); // 縦横で周期をずらす
	}

	const float weight = stage_ == Stage::Ready ? Smooth(time_ / kBlendInSec) : stage_ == Stage::Return ? 1.0f - Smooth(time_ / (std::max)(tuning_->unionReturnSec, kMinDuration)) : 1.0f;
	const Vector3 from = camera->GetTranslate();
	camera->SetRotateQuaternion(KCE::Quaternion::Slerp(camera->GetRotateQuaternion(), rotation, weight));
	camera->SetTranslate(from + (position - from) * weight);
	camera->SetFovY(camera->GetFovY() + (tuning_->unionCameraFov * kDegToRad - camera->GetFovY()) * weight);
}

void UnionStrike::BuildSurfaces()
{
	slashUsed_ = 0;
	if (IsLocking())
	{
		BuildBlade();
	}
	if (sinceCut_ >= kSlashGrowSec + kSlashHoldSec + kSlashThinSec + kClawDelaySec * kClawCount)
	{
		return;
	}
	const Vector3 center = bloomCenter_ - view_ * kSlashFront + kUp * kSlashHeight;
	const auto push = [&](const Vector3& position, float degrees, float length, float width, float age, const Vector3& color)
	{
		if (age < 0.0f || slashUsed_ + 1 >= slashes_.size() || !slashes_[slashUsed_ + 1])
		{
			return;
		}
		const float angle = degrees * kDegToRad;
		const Vector3 along = right_ * std::cos(angle) + kUp * std::sin(angle);
		const Vector3 across = right_ * -std::sin(angle) + kUp * std::cos(angle);
		const float grow = EaseOut(age / kSlashGrowSec);
		const float thin = 1.0f - Smooth((age - kSlashGrowSec - kSlashHoldSec) / kSlashThinSec);
		const auto place = [&](float widthScale, const Vector3& tint, float lift)
		{
			KCE::Object3d& object = *slashes_[slashUsed_++];
			object.UpdateMatrixWithWorld(MakeWorld(along * (length * grow), view_, across * (width * widthScale * thin), position - view_ * lift));
			// 半端な透明度は描画で捨てられるので、消えるときは細くするだけ
			object.SetColor({ tint.x, tint.y, tint.z, 1.0f });
		};
		place(1.0f, color, 0.0f);
		// 芯は少し手前に置いて、必ず上に重ねる
		place(kCoreWidthRatio, kSlashCoreColor, 0.03f);
	};
	push(center, kPlayerSlashDegrees, kPlayerSlashLength, kPlayerSlashWidth, sinceCut_, kPlayerSlashColor);
	for (int i = 0; i < kClawCount; ++i)
	{
		// 爪の3本を、斬る向きと直角に並べる。真ん中を一番長く
		const float row = static_cast<float>(i - kClawCount / 2);
		const float angle = kClawSlashDegrees * kDegToRad;
		const Vector3 offset = (right_ * -std::sin(angle) + kUp * std::cos(angle)) * (row * kClawGap);
		push(center + offset, kClawSlashDegrees, kClawSlashLength * (1.0f - 0.18f * std::abs(row)), kClawSlashWidth, sinceCut_ - kClawDelaySec * static_cast<float>(i), kClawSlashColor);
	}
}

void UnionStrike::BuildBlade()
{
	if (slashes_.size() < kBladeSlots || !slashes_[kBladeSlots - 1])
	{
		return;
	}
	const float swing = stage_ == Stage::Ready ? 0.0f : EaseOut(sinceCut_ / kCrossSec);
	const float angle = (kBladeReadyDegrees + (kBladeEndDegrees - kBladeReadyDegrees) * swing) * kDegToRad;
	const Vector3 along = right_ * std::cos(angle) + kUp * std::sin(angle);
	const Vector3 across = right_ * -std::sin(angle) + kUp * std::cos(angle);
	// 体の大きさに合わせて伸び縮みする
	const float size = std::clamp((companionScale_ - 1.0f) / (std::max)(tuning_->unionCompanionScale - 1.0f, kMinDuration), 0.0f, 1.0f);
	const Vector3 position = companion_ + along * (kBladeOffset * size) - view_ * 0.5f; // 体より手前に出す
	const float widths[] = { 1.0f, kCoreWidthRatio };
	const Vector3 colors[] = { kClawSlashColor, kSlashCoreColor };
	for (size_t i = 0; i < kBladeSlots; ++i)
	{
		KCE::Object3d& object = *slashes_[slashUsed_++];
		object.UpdateMatrixWithWorld(MakeWorld(along * (kBladeLength * size), view_, across * (kBladeWidth * widths[i] * size), position - view_ * (0.03f * static_cast<float>(i)))); // 芯を上に重ねる
		object.SetColor({ colors[i].x, colors[i].y, colors[i].z, 1.0f });
	}
}

void UnionStrike::DrawSurfaces() const
{
	for (size_t i = 0; i < slashUsed_; ++i)
	{
		slashes_[i]->Draw();
	}
}
