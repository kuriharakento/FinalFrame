#include "PlayerModel.h"
#include <array>
#include <fstream>
#include <nlohmann/json.hpp>
#include "engine/base/PathManager.h"
#include "manager/graphics/LineManager.h"

#include <algorithm>
#include <cmath>

#include "math/Vector4.h"
#include "base/Logger.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/render/SkinnedModelRendererComponent.h"
#include "gameobject/manager/GameObjectManager.h"

namespace
{
using KCE::Vector3;

// Mixamo の素材は git に入らないので、作っていない環境では仮の人型を使う
constexpr const char* kFallbackModelName = "player_dummy";

// 剣の軌跡。残る長さ（クリップの秒）・色・刃のどこに線を引くか（0 が根元、1 が先端）
constexpr float kTrailLengthSec = 0.22f;
constexpr KCE::Vector3 kTrailColor = { 0.3f, 1.0f, 1.0f };
constexpr std::array<float, 8> kTrailRatios = { 0.45f, 0.55f, 0.65f, 0.73f, 0.8f, 0.87f, 0.94f, 1.0f };

constexpr const char* kIdleClip = "idle";
constexpr const char* kRunClip = "run";
constexpr const char* kAttackClips[ComboTuning::kStepCount] = { "attack1", "attack2", "attack3" };
constexpr const char* kDodgeClip = "dodge";
constexpr const char* kParryClip = "parry";
constexpr const char* kHitClip = "hit";

// 走りの速さの下限。動き始めに足が止まって見えるのを防ぐ
constexpr float kMinRunPlaybackSpeed = 0.5f;
// 0 で割らないための下限
constexpr float kMinDivisor = 0.001f;

float Lerp(float start, float end, float progress)
{
	return start + (end - start) * std::clamp(progress, 0.0f, 1.0f);
}
} // namespace

PlayerModelTuning::PlayerModelTuning()
{
	Register("useModel", &useModel);
	Register("modelName", &modelName);
	Register("modelScale", &modelScale);

	Register("locomotionFadeSec", &locomotionFadeSec);
	Register("attackFadeSec", &attackFadeSec);
	Register("dodgeFadeSec", &dodgeFadeSec);
	Register("parryFadeSec", &parryFadeSec);
	Register("hitFadeSec", &hitFadeSec);

	Register("runReferenceSpeed", &runReferenceSpeed);
	Register("runStartSpeed", &runStartSpeed);
	Register("hitSec", &hitSec);

	Register("attackAnticipationEnd", &attackAnticipationEnd);
	Register("attackActiveEnd", &attackActiveEnd);
	Register("attackClipEnd", &attackClipEnd);
	Register("dodgeMoveEnd", &dodgeMoveEnd);
	Register("dodgeClipEnd", &dodgeClipEnd);
	Register("parryStanceEnd", &parryStanceEnd);
	Register("parryClipEnd", &parryClipEnd);
}

void PlayerModel::Initialize(KCE::GameObjectManager* manager, KCE::GameObject* player, KCE::GameObject* nose, float feetOffset, const std::string& tuningPath)
{
	Finalize();
	tuning_.Load(tuningPath);
	if (!manager || !player)
	{
		return;
	}
	player_ = player;
	nose_ = nose;
	feetOffset_ = feetOffset;

	model_ = manager->CreateChild(player_, "Model");
	if (!model_)
	{
		return;
	}
	// 子の立方体は使わない。描くのはコンポーネントのモデルだけ
	model_->SetBodyVisible(false);

	auto* renderer = model_->AddComponent<KCE::GameObjectComponent::SkinnedModelRendererComponent>();
	const std::string candidates[] = { tuning_.modelName, kFallbackModelName };
	for (const std::string& candidate : candidates)
	{
		if (!renderer)
		{
			break;
		}
		renderer->SetModel(candidate);
		KCE::SkinnedObject3d* skinned = renderer->GetSkinnedObject3d();
		if (skinned && skinned->GetModel())
		{
			renderer_ = renderer;
			// 1体しかいないので共有の得が無い。時刻が30fpsに丸められて、動きが粗くなるのも避ける
			skinned->GetAnimator()->SetPoseSharingEnabled(false);
			LoadTrail(candidate);
			break;
		}
	}
	if (!renderer_)
	{
		KCE::Logger::Log("PlayerModel: モデルを読めなかったので立方体のまま動かす: " + tuning_.modelName + "\n", KCE::Logger::LogLevel::Warning);
	}
	ApplyVisibility();
}

void PlayerModel::LoadTrail(const std::string& modelName)
{
	for (auto& samples : trail_)
	{
		samples.clear();
	}
	std::ifstream input(KCE::PathManager::ResolveApplicationResource("models/" + modelName + "/trail.json"));
	if (!input)
	{
		return;
	}
	try
	{
		const nlohmann::json json = nlohmann::json::parse(input);
		trailSamplesPerSec_ = json.value("samplesPerSec", trailSamplesPerSec_);
		for (size_t i = 0; i < trail_.size(); ++i)
		{
			trail_[i] = json.at("clips").at(kAttackClips[i]).get<std::vector<std::array<float, 6>>>();
		}
	}
	catch (const std::exception& e)
	{
		KCE::Logger::Log("PlayerModel: 剣の軌跡を読めない: " + std::string(e.what()) + "\n", KCE::Logger::LogLevel::Warning);
	}
}

void PlayerModel::DrawSlashTrail() const
{
	if (!player_ || !tuning_.useModel || motion_ != Motion::Attack || variant_ >= trail_.size() || trail_[variant_].empty())
	{
		return;
	}
	// 振り始めから、消えきるまでの間だけ出す
	const float start = tuning_.attackAnticipationEnd;
	if (clipTime_ <= start || clipTime_ >= tuning_.attackActiveEnd + kTrailLengthSec)
	{
		return;
	}
	const auto& samples = trail_[variant_];
	const size_t last = (std::min)(samples.size() - 1, static_cast<size_t>(clipTime_ * trailSamplesPerSec_));
	const size_t first = (std::min)(last, static_cast<size_t>((std::max)(start, clipTime_ - kTrailLengthSec) * trailSamplesPerSec_));

	const Vector3 position = player_->GetPosition();
	const float yaw = player_->GetRotation().y;
	const float sinYaw = std::sin(yaw);
	const float cosYaw = std::cos(yaw);
	// 剣の根元(0)と先端(1)の間の点を、ワールドに直す
	const auto pointAt = [&](size_t index, float ratio)
	{
		const std::array<float, 6>& s = samples[index];
		const float x = Lerp(s[0], s[3], ratio) * tuning_.modelScale;
		const float y = Lerp(s[1], s[4], ratio) * tuning_.modelScale;
		const float z = Lerp(s[2], s[5], ratio) * tuning_.modelScale;
		return Vector3{ position.x + x * cosYaw + z * sinYaw, position.y - feetOffset_ + y, position.z - x * sinYaw + z * cosYaw };
	};

	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	for (size_t i = first; i < last; ++i)
	{
		// 古いところほど暗くする
		const float fade = static_cast<float>(i - first + 1) / static_cast<float>(last - first);
		const KCE::Vector4 color = { kTrailColor.x * fade, kTrailColor.y * fade, kTrailColor.z * fade, 1.0f };
		for (const float ratio : kTrailRatios)
		{
			lines->DrawLine(pointAt(i, ratio), pointAt(i + 1, ratio), color);
		}
		lines->DrawLine(pointAt(i + 1, kTrailRatios.front()), pointAt(i + 1, 1.0f), color);
	}
}

void PlayerModel::Finalize()
{
	player_ = nullptr;
	nose_ = nullptr;
	model_ = nullptr;
	renderer_ = nullptr;
	hitRemaining_ = 0.0f;
	motion_ = Motion::None;
	variant_ = 0;
	phaseIndex_ = 0;
}

void PlayerModel::PlayHit()
{
	if (!renderer_)
	{
		return;
	}
	hitRemaining_ = tuning_.hitSec;
	renderer_->RestartAnimation(kHitClip, false, tuning_.hitFadeSec);
	renderer_->SetSpeed(1.0f);
	motion_ = Motion::Hit;
}

void PlayerModel::Update(float dt, const PlayerCombat& combat, const PlayerDodge& dodge, const PlayerParry& parry, float moveSpeed)
{
	if (!renderer_)
	{
		return;
	}
	ApplyVisibility();
	ApplyTransform();
	hitRemaining_ = (std::max)(0.0f, hitRemaining_ - dt);

	if (parry.IsBusy())
	{
		const bool stance = parry.IsStance();
		const float progress = parry.GetPhaseProgress();
		const float clipTime = stance
			? Lerp(0.0f, tuning_.parryStanceEnd, progress)
			: Lerp(tuning_.parryStanceEnd, tuning_.parryClipEnd, progress);
		UpdatePhased(Motion::Parry, kParryClip, 0, stance ? 0 : 1, clipTime, tuning_.parryFadeSec);
	}
	else if (dodge.IsBusy())
	{
		const bool moving = dodge.GetPhase() == DodgePhase::Dodge;
		const float progress = dodge.GetPhaseProgress();
		const float clipTime = moving
			? Lerp(0.0f, tuning_.dodgeMoveEnd, progress)
			: Lerp(tuning_.dodgeMoveEnd, tuning_.dodgeClipEnd, progress);
		UpdatePhased(Motion::Dodge, kDodgeClip, 0, moving ? 0 : 1, clipTime, tuning_.dodgeFadeSec);
	}
	else if (combat.IsBusy())
	{
		const AttackPhase phase = combat.GetPhase();
		const float progress = combat.GetPhaseProgress();
		float clipTime = Lerp(0.0f, tuning_.attackAnticipationEnd, progress);
		if (phase == AttackPhase::Active)
		{
			clipTime = Lerp(tuning_.attackAnticipationEnd, tuning_.attackActiveEnd, progress);
		}
		else if (phase == AttackPhase::Recovery)
		{
			clipTime = Lerp(tuning_.attackActiveEnd, tuning_.attackClipEnd, progress);
		}
		const size_t step = (std::min)(combat.GetStepIndex(), ComboTuning::kStepCount - 1);
		UpdatePhased(Motion::Attack, kAttackClips[step], step, static_cast<int>(phase), clipTime, tuning_.attackFadeSec);
	}
	else if (hitRemaining_ <= 0.0f)
	{
		UpdateLocomotion(moveSpeed);
	}
}

void PlayerModel::ApplyVisibility()
{
	const bool showModel = tuning_.useModel && renderer_;
	player_->SetBodyVisible(!showModel);
	if (nose_)
	{
		nose_->SetVisible(!showModel);
	}
	model_->SetVisible(showModel);
}

void PlayerModel::ApplyTransform()
{
	const Vector3 parentScale = player_->GetScale();
	const float inverseX = 1.0f / (std::max)(parentScale.x, kMinDivisor);
	const float inverseY = 1.0f / (std::max)(parentScale.y, kMinDivisor);
	const float inverseZ = 1.0f / (std::max)(parentScale.z, kMinDivisor);
	model_->SetPosition({ 0.0f, -feetOffset_ * inverseY, 0.0f });
	model_->SetScale({ tuning_.modelScale * inverseX, tuning_.modelScale * inverseY, tuning_.modelScale * inverseZ });
	// 被弾の光や、回避中の色も、プレイヤーに付いたものをそのまま映す
	renderer_->SetColor(player_->GetColor());
}

void PlayerModel::UpdateLocomotion(float moveSpeed)
{
	const bool running = moveSpeed > tuning_.runStartSpeed;
	renderer_->SetAnimation(running ? kRunClip : kIdleClip, true, tuning_.locomotionFadeSec);
	renderer_->SetSpeed(running
		? (std::max)(kMinRunPlaybackSpeed, moveSpeed / (std::max)(tuning_.runReferenceSpeed, kMinDivisor))
		: 1.0f);
	motion_ = Motion::Locomotion;
}

void PlayerModel::UpdatePhased(Motion motion, const char* clipName, size_t variant, int phaseIndex, float clipTime, float fadeSec)
{
	const bool started = motion_ != motion || variant_ != variant || phaseIndex < phaseIndex_;
	if (started)
	{
		renderer_->RestartAnimation(clipName, false, fadeSec);
		// 時刻はこっちで決めるので、自動では進めない
		renderer_->SetSpeed(0.0f);
		hitRemaining_ = 0.0f;
	}
	clipTime_ = clipTime;
	motion_ = motion;
	variant_ = variant;
	phaseIndex_ = phaseIndex;
	renderer_->GetSkinnedObject3d()->GetAnimator()->SetCurrentTime(clipTime);
}
