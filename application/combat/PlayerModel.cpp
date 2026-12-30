#include "PlayerModel.h"
#include "MotionTempo.h"
#include <array>
#include <fstream>
#include <nlohmann/json.hpp>
#include "engine/base/PathManager.h"
#include "feedback/EffectLayers.h"
#include "manager/graphics/LineManager.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>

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

// 剣の軌跡を、刃のどこまで外へ出すか（0 が根元、1 が先端）
constexpr float kTrailOuterRatio = 1.08f;
// 叩きつけの弧の形（m）。頭上の始まり、床の終わり、帯の内側を寄せる持ち手の位置
constexpr float kPi = 3.14159265f;
constexpr float kSlamTopRight = 1.2f;
constexpr float kSlamTopForward = -0.2f;
constexpr float kSlamEndRight = -1.6f;
constexpr float kSlamFloorHeight = 0.08f;
constexpr float kSlamPivotRight = 0.3f;
constexpr float kSlamPivotHeight = 0.7f;
constexpr float kSlamPivotForward = 0.2f;
// 締めの溜め: 剣へ集まる線の本数、届く距離（m）、線の長さ（距離に対する比）、集まり直す回数
constexpr int kChargeLines = 40;
// 横からの当たりとみなす割合。これより正面寄りは、ひねる向きを交互にする
constexpr float kSideHit = 0.35f;
// のけぞりの角度に対する、ひねりと肩落ちの割合。ひざの沈み（高さの割合）
constexpr float kTwistRatio = 1.1f;
constexpr float kShoulderRatio = 0.65f;
constexpr float kKneeDip = 0.2f;
// 足の滑った跡: 本数、幅、長さ、床からの高さ（m）
constexpr int kSkidLines = 7;
constexpr float kSkidWidth = 0.7f;
constexpr float kSkidLength = 1.5f;
constexpr float kSkidHeight = 0.05f;
// 負けの動き: クリップ名、流す速さ、止める秒、切り替え秒
constexpr const char* kDeathClip = "death";
constexpr float kDeathSpeed = 1.7f;
constexpr float kDeathEndSec = 2.35f;
constexpr float kDeathFadeSec = 0.12f;
// 乱れ: 1秒の回数、起きる割合、横のずれ（m）、光り方
constexpr float kGlitchHz = 18.0f;
constexpr float kGlitchChance = 0.3f;
constexpr float kGlitchShift = 0.35f;
constexpr float kGlitchBright = 2.6f;
// 力が抜けて暗くなる秒と、残る明るさ、青みの倍率
constexpr float kPowerDownSec = 1.3f;
constexpr float kDeadBrightness = 0.2f;
constexpr float kDeadBlue = 1.3f;
// 切れ端: 数、1秒の回数、散る幅・体の高さ・上がる高さ・半分の長さ（m）、薄れ始める秒
constexpr int kShreds = 70;
constexpr float kShredRate = 1.6f;
constexpr float kShredSpread = 0.8f;
constexpr float kShredBody = 1.2f;
constexpr float kShredRise = 0.9f;
constexpr float kShredLength = 0.28f;
// 1本を太く見せるために重ねる本数と間隔（m）
constexpr int kShredLayers = 3;
constexpr float kShredThickness = 0.012f;
constexpr float kShredFadeSec = 1.0f;
constexpr float kChargeReach = 1.5f;
constexpr float kChargeStreak = 0.4f;
constexpr float kChargePulses = 2.0f;
// 刃にまとう光: 本数と、広がる幅（m）
constexpr int kChargeBladeLanes = 17;
constexpr float kChargeBladeWidth = 0.13f;
constexpr KCE::Vector3 kChargeColor = { 1.2f, 4.5f, 6.5f };
// 線を詰めて面に見せる本数と、記録点の間を割る数
constexpr int kTrailLaneCount = 110;
constexpr int kTrailSubdivisions = 3;
// 弧を広げるときの中心の高さ（足元から。m）
constexpr float kTrailPivotHeight = 1.0f;
// 外側は白っぽい芯、真ん中はシアン、内側は深い青。色の層で厚みを出す
constexpr KCE::Vector3 kTrailCoreColor = { 4.5f, 6.0f, 6.5f };
constexpr KCE::Vector3 kTrailMidColor = { 0.25f, 2.6f, 4.0f };
constexpr KCE::Vector3 kTrailDeepColor = { 0.15f, 0.2f, 1.4f };
// 刃先の外にずらして出す、赤紫の色ずれの縁
constexpr KCE::Vector3 kTrailSplitColor = { 3.6f, 0.2f, 2.4f };
constexpr float kTrailSplitRatio = 0.05f;
constexpr int kTrailSplitLanes = 4;
// コマごとに縁を飛ばすグリッチの間隔（秒）と、飛ぶ量
constexpr float kTrailGlitchStepSec = 0.035f;
constexpr float kTrailGlitchRatio = 0.12f;
constexpr float kTrailCoreStart = 0.86f;
// ちぎれ方。内側の線ほど早く切れる。筋の抜けもここで決める
constexpr float kTrailTearMin = 0.25f;
constexpr float kTrailGapRate = 0.12f;
// 弧から飛び散る破片
constexpr int kShardCount = 36;
constexpr float kShardSpeed = 2.4f;
constexpr float kShardLength = 0.22f;

// 毎フレーム同じ形になる 0〜1 の乱数（軌跡がちらつかないように）
float Hash01(int seed)
{
	const float value = std::sin(static_cast<float>(seed) * 12.9898f) * 43758.5453f;
	return value - std::floor(value);
}

constexpr const char* kIdleClip = "idle";
constexpr const char* kRunClip = "run";
constexpr const char* kAttackClips[ComboTuning::kMaxStepCount] = { "attack1", "attack2", "attack3", "attack4", "attack5" };
constexpr const char* kDodgeClip = "dodge";
constexpr const char* kParryClip = "parry";
constexpr const char* kHitClip = "hit";

// クリアの動き。1段目の攻撃のクリップを、ゆっくり流して使う。お供が力を溜めると剣を掲げて、放つ瞬間に足元へ下ろす
constexpr const char* kVictoryClip = "attack1";
constexpr const char* kClearClip = "clear";
constexpr float kVictoryFadeSec = 0.3f;
struct VictoryKey
{
	// 演出が始まってからの秒と、そこで見せるクリップの時刻
	float sec;
	float clipTime;
};
constexpr VictoryKey kVictoryKeys[] = { { 2.4f, 0.0f }, { 3.2f, 0.1f }, { 3.4f, 0.13f }, { 3.65f, 0.36f }, { 4.3f, 0.42f }, { 5.8f, 1.0f } };

// 緩急つきの攻撃で、構えのどこから振り出すか（構えの割合）と、当たる瞬間にどこまで振っているか（振りの割合）
constexpr float kSwingStartRatio = 0.7f;
constexpr float kSwingAtHit = 0.45f;
// 残像に使う、回避のクリップの時刻（秒）。踏み出しかけの形
constexpr float kAfterimageClipTime = 0.06f;

// 走りの速さの下限。動き始めに足が止まって見えるのを防ぐ
constexpr float kMinRunPlaybackSpeed = 0.5f;
// 必殺を振り抜いた姿を残す秒
constexpr float kFinalPoseHoldSec = 0.12f;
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
	Register("hurtLightDamage", &hurtLightDamage);
	Register("hurtHeavyDamage", &hurtHeavyDamage);
	Register("hurtLeanLight", &hurtLeanLight);
	Register("hurtLeanHeavy", &hurtLeanHeavy);
	Register("hurtSecLight", &hurtSecLight);
	Register("hurtSecHeavy", &hurtSecHeavy);
	Register("hurtStopLight", &hurtStopLight);
	Register("hurtStopHeavy", &hurtStopHeavy);
	Register("hurtSlideLight", &hurtSlideLight);
	Register("hurtSlideHeavy", &hurtSlideHeavy);
	Register("hurtShakeLight", &hurtShakeLight);
	Register("hurtShakeHeavy", &hurtShakeHeavy);

	Register("attackAnticipationEnd", &attackAnticipationEnd);
	Register("attackActiveEnd", &attackActiveEnd);
	Register("attackClipEnd", &attackClipEnd);
	Register("dodgeMoveEnd", &dodgeMoveEnd);
	Register("dodgeClipEnd", &dodgeClipEnd);
	Register("parryStanceEnd", &parryStanceEnd);
	Register("parryClipEnd", &parryClipEnd);
	Register("slashScale", &slashScale);
	Register("trailInnerRatio", &trailInnerRatio);
	Register("trailLengthSec", &trailLengthSec);
	Register("trailSpread1", &trailSpread1);
	Register("trailSpread2", &trailSpread2);
	Register("trailSpread3", &trailSpread3);
	Register("trailGlow1", &trailGlow1);
	Register("trailGlow2", &trailGlow2);
	Register("trailGlow3", &trailGlow3);
	Register("slamArcHeight", &slamArcHeight);
	Register("slamArcReach", &slamArcReach);
	Register("slamArcBulge", &slamArcBulge);
	Register("slamArcThickness", &slamArcThickness);
	Register("slamArcFall", &slamArcFall);

	Register("scarfGravity", &scarf.gravity);
	Register("scarfBackPush", &scarf.backPush);
	Register("scarfDrag", &scarf.drag);
	Register("scarfSway", &scarf.sway);
}

PlayerHurt PlayerModelTuning::GetHurt(int damage) const
{
	const float span = static_cast<float>((std::max)(hurtHeavyDamage - hurtLightDamage, 1));
	const float t = std::clamp(static_cast<float>(damage - hurtLightDamage) / span, 0.0f, 1.0f);
	const auto mix = [t](float light, float heavy) { return light + (heavy - light) * t; };
	PlayerHurt hurt;
	hurt.slideSpeed = mix(hurtSlideLight, hurtSlideHeavy);
	hurt.hitStopSec = mix(hurtStopLight, hurtStopHeavy);
	hurt.shakeScale = mix(hurtShakeLight, hurtShakeHeavy);
	hurt.lean = mix(hurtLeanLight, hurtLeanHeavy) * std::numbers::pi_v<float> / 180.0f;
	hurt.sec = mix(hurtSecLight, hurtSecHeavy);
	return hurt;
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
			// クリア専用の動きがあるかは、アニメーションの名前が入っているかで見る
			std::ifstream gltf(KCE::PathManager::ResolveApplicationResource("models/" + candidate + "/" + candidate + ".gltf"));
			const std::string text{ std::istreambuf_iterator<char>(gltf), std::istreambuf_iterator<char>() };
			hasClearClip_ = text.find(std::string("\"name\": \"") + kClearClip + "\"") != std::string::npos;
			// 骨の行列が決まった後に動かすので、人型より後に足す
			auto* gear = model_->AddComponent<PlayerGear>();
			gear_ = gear->Build(renderer_) ? gear : nullptr;
			afterimage_ = manager->CreateGameObject("PlayerAfterimage");
			if (afterimage_)
			{
				afterimage_->SetBodyVisible(false);
				afterimageRenderer_ = afterimage_->AddComponent<KCE::GameObjectComponent::SkinnedModelRendererComponent>();
				afterimageRenderer_->SetModel(candidate);
				afterimageRenderer_->SetCastShadow(false);
				afterimageRenderer_->GetSkinnedObject3d()->GetAnimator()->SetPoseSharingEnabled(false);
				afterimageRenderer_->GetSkinnedObject3d()->SetEnableLighting(false);
				HideAfterimage();
			}
			break;
		}
	}
	if (!renderer_)
	{
		KCE::Logger::Log("PlayerModel: モデルを読めなかったので立方体のまま動かす: " + tuning_.modelName + "\n", KCE::Logger::LogLevel::Warning);
	}
	ApplyVisibility();
}

void PlayerModel::ChangeWeapon(const std::string& tuningPath)
{
	tuning_.Load(tuningPath);
	if (!renderer_)
	{
		return;
	}
	// 大きい剣のモデルは各自で作る。無い環境では、体はそのままにする
	if (!std::filesystem::exists(KCE::PathManager::ResolveApplicationResource("models/" + tuning_.modelName + "/" + tuning_.modelName + ".gltf")))
	{
		KCE::Logger::Log("PlayerModel: 武器のモデルが無い: " + tuning_.modelName + "\n", KCE::Logger::LogLevel::Warning);
		return;
	}
	renderer_->SetModel(tuning_.modelName);
	renderer_->RestartAnimation(kIdleClip);
	renderer_->GetSkinnedObject3d()->GetAnimator()->SetPoseSharingEnabled(false);
	if (afterimageRenderer_)
	{
		afterimageRenderer_->SetModel(tuning_.modelName);
		afterimageRenderer_->GetSkinnedObject3d()->GetAnimator()->SetPoseSharingEnabled(false);
		HideAfterimage();
	}
	LoadTrail(tuning_.modelName);
	motion_ = Motion::None;
	hitRemaining_ = 0.0f;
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
			// 段数の少ない武器は、後ろの段の軌跡を持たない
			if (json.at("clips").contains(kAttackClips[i]))
			{
				trail_[i] = json.at("clips").at(kAttackClips[i]).get<std::vector<std::array<float, 6>>>();
			}
		}
	}
	catch (const std::exception& e)
	{
		KCE::Logger::Log("PlayerModel: 剣の軌跡を読めない: " + std::string(e.what()) + "\n", KCE::Logger::LogLevel::Warning);
	}
}

void PlayerModel::ShowAfterimage(const Vector3& position, float yaw, const KCE::Vector4& color)
{
	if (!afterimageRenderer_)
	{
		return;
	}
	afterimage_->SetPosition({ position.x, position.y - feetOffset_, position.z });
	afterimage_->SetRotation({ 0.0f, yaw, 0.0f });
	afterimage_->SetScale({ tuning_.modelScale, tuning_.modelScale, tuning_.modelScale });
	afterimageRenderer_->RestartAnimation(kDodgeClip);
	afterimageRenderer_->SetSpeed(0.0f);
	afterimageRenderer_->GetSkinnedObject3d()->GetAnimator()->SetCurrentTime(kAfterimageClipTime);
	afterimageRenderer_->SetColor(color);
	afterimage_->SetUpdateEnabled(true);
	afterimage_->SetVisible(true);
}

void PlayerModel::HideAfterimage()
{
	if (afterimage_)
	{
		afterimage_->SetVisible(false);
		afterimage_->SetUpdateEnabled(false);
	}
}

bool PlayerModel::GetSwordPoint(float ratio, Vector3& out) const
{
	if (!player_ || motion_ != Motion::Attack || variant_ >= trail_.size() || trail_[variant_].empty())
	{
		return false;
	}
	const auto& samples = trail_[variant_];
	const std::array<float, 6>& s = samples[(std::min)(samples.size() - 1, static_cast<size_t>(clipTime_ * trailSamplesPerSec_))];
	const float x = Lerp(s[0], s[3], ratio) * tuning_.modelScale;
	const float y = Lerp(s[1], s[4], ratio) * tuning_.modelScale;
	const float z = Lerp(s[2], s[5], ratio) * tuning_.modelScale;
	const Vector3 position = player_->GetPosition();
	const float yaw = player_->GetRotation().y;
	out = { position.x + x * std::cos(yaw) + z * std::sin(yaw), position.y - feetOffset_ + y, position.z - x * std::sin(yaw) + z * std::cos(yaw) };
	return true;
}

void PlayerModel::DrawSlashTrail() const
{
	if (!player_ || !tuning_.useModel || motion_ != Motion::Attack || thrusting_ || variant_ >= trail_.size() || trail_[variant_].empty())
	{
		return;
	}
	if (clipTime_ <= tuning_.attackAnticipationEnd)
	{
		if (variant_ + 1 == stepCount_)
		{
			DrawCharge(clipTime_ / (std::max)(tuning_.attackAnticipationEnd, kMinDivisor));
		}
		return;
	}
	const float spreads[] = { tuning_.trailSpread1, tuning_.trailSpread2, tuning_.trailSpread3 };
	const float glows[] = { tuning_.trailGlow1, tuning_.trailGlow2, tuning_.trailGlow3 };
	// 軌跡の太さは 軽い・中・締め の3つ。段が増えても、締め以外は締めの太さにしない
	const size_t weight = variant_ + 1 >= stepCount_ ? std::size(spreads) - 1 : (std::min)(variant_, std::size(spreads) - 2);
	const float stepScale = 1.0f + (tuning_.slashScale - 1.0f) * spreads[weight];
	const float glow = glows[weight];
	const float trailLength = (std::max)(tuning_.trailLengthSec, kMinDivisor);
	// 振り始めから、消えきるまでの間だけ出す
	const float start = tuning_.attackAnticipationEnd;
	if (clipTime_ <= start || clipTime_ >= tuning_.attackActiveEnd + trailLength)
	{
		return;
	}
	const auto& samples = trail_[variant_];
	const size_t last = (std::min)(samples.size() - 1, static_cast<size_t>(clipTime_ * trailSamplesPerSec_));
	const size_t first = (std::min)(last, static_cast<size_t>((std::max)(start, clipTime_ - trailLength) * trailSamplesPerSec_));

	const Vector3 position = player_->GetPosition();
	const float yaw = player_->GetRotation().y;
	const float sinYaw = std::sin(yaw);
	const float cosYaw = std::cos(yaw);
	// 剣の根元(0)と先端(1)の間の点を、ワールドに直す
	const auto pointAt = [&](size_t index, float ratio)
	{
		const std::array<float, 6>& s = samples[index];
		// 根元は剣に付けたまま、刃先へ向かって外へ広げる
		const float spread = tuning_.modelScale * Lerp(1.0f, stepScale, ratio);
		const float x = Lerp(s[0], s[3], ratio) * spread;
		const float y = kTrailPivotHeight + (Lerp(s[1], s[4], ratio) - kTrailPivotHeight) * spread;
		const float z = Lerp(s[2], s[5], ratio) * spread;
		return Vector3{ position.x + x * cosYaw + z * sinYaw, position.y - feetOffset_ + y, position.z - x * sinYaw + z * cosYaw };
	};

	if (last <= first)
	{
		return;
	}

	// 振り終わったあとは全体を細らせて消す
	const float after = (std::max)(0.0f, clipTime_ - tuning_.attackActiveEnd) / trailLength;
	const float strength = std::clamp(1.0f - after, 0.0f, 1.0f);
	if (EffectLayers::GetInstance().IsEnabled() && variant_ + 1 == stepCount_ && tuning_.slamArcHeight > 0.0f)
	{
		const float fall = std::clamp((clipTime_ - start) / (std::max)(tuning_.slamArcFall, kMinDivisor), 0.0f, 1.0f);
		// 自機から見た座標（右, 上, 前）をワールドに直す
		const auto toWorld = [&](float x, float y, float z)
		{
			return Vector3{ position.x + x * cosYaw + z * sinYaw, position.y - feetOffset_ + y, position.z - x * sinYaw + z * cosYaw };
		};
		EffectLayers::Arc arc;
		arc.dissolve = 1.0f - strength;
		arc.weight = 1.0f;
		for (size_t i = 0; i <= EffectLayers::kArcSteps; ++i)
		{
			const float along = static_cast<float>(i) / static_cast<float>(EffectLayers::kArcSteps);
			// t は 0 が頭上、1 が床。落ちている途中は、今の所まで描く
			const float t = along * fall;
			const float angle = t * kPi * 0.5f;
			const float x = Lerp(kSlamTopRight, kSlamEndRight, t) + tuning_.slamArcBulge * std::sin(t * kPi);
			const float y = kSlamFloorHeight + (tuning_.slamArcHeight - kSlamFloorHeight) * std::cos(angle);
			const float z = Lerp(kSlamTopForward, tuning_.slamArcReach, std::sin(angle));
			// 内側は持ち手の方へ寄せる。尾は細く、先は太く
			const float inward = tuning_.slamArcThickness * std::sqrt(along);
			arc.outer[i] = toWorld(x, y, z);
			arc.inner[i] = toWorld(Lerp(x, kSlamPivotRight, inward), Lerp(y, kSlamPivotHeight, inward), Lerp(z, kSlamPivotForward, inward));
		}
		EffectLayers::GetInstance().SetArc(arc);
		return;
	}
	if (EffectLayers::GetInstance().IsEnabled())
	{
		// 記録点を曲線でつないで、1枚の面にする。後ろほど内側を削って三日月にする
		const auto curveAt = [&](float along, float ratio)
		{
			const float position01 = static_cast<float>(first) + along * static_cast<float>(last - first);
			const size_t index = (std::min)(static_cast<size_t>(position01), last - 1);
			const float t = position01 - static_cast<float>(index);
			const Vector3 p0 = pointAt((std::max)(index, first + 1) - 1, ratio);
			const Vector3 p1 = pointAt(index, ratio);
			const Vector3 p2 = pointAt(index + 1, ratio);
			const Vector3 p3 = pointAt((std::min)(index + 2, last), ratio);
			// Catmull-Rom 補間の式
			return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * (t * t) + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * (t * t * t)) * 0.5f;
		};
		EffectLayers::Arc arc;
		arc.dissolve = 1.0f - strength;
		arc.weight = static_cast<float>(weight) / static_cast<float>(std::size(spreads) - 1);
		for (size_t i = 0; i <= EffectLayers::kArcSteps; ++i)
		{
			const float along = static_cast<float>(i) / static_cast<float>(EffectLayers::kArcSteps);
			arc.outer[i] = curveAt(along, kTrailOuterRatio);
			arc.inner[i] = curveAt(along, Lerp(kTrailOuterRatio, tuning_.trailInnerRatio, std::sqrt(along)));
		}
		EffectLayers::GetInstance().SetArc(arc);
		return;
	}
	const int steps = static_cast<int>(last - first) * kTrailSubdivisions;
	// 記録点の間をつないで、弧の上の点を出す（along は 0 が古い側、1 が今）
	const auto arcAt = [&](float along, float ratio)
	{
		const float position01 = static_cast<float>(first) + along * static_cast<float>(last - first);
		const size_t index = (std::min)(static_cast<size_t>(position01), last - 1);
		const Vector3 from = pointAt(index, ratio);
		const Vector3 to = pointAt(index + 1, ratio);
		const float t = position01 - static_cast<float>(index);
		return Vector3{ Lerp(from.x, to.x, t), Lerp(from.y, to.y, t), Lerp(from.z, to.z, t) };
	};
	const auto mix = [](const Vector3& a, const Vector3& b, float t)
	{
		return Vector3{ Lerp(a.x, b.x, t), Lerp(a.y, b.y, t), Lerp(a.z, b.z, t) };
	};

	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	for (int lane = 0; lane < kTrailLaneCount; ++lane)
	{
		// depth は 0 が内側、1 が刃先
		const float depth = static_cast<float>(lane) / static_cast<float>(kTrailLaneCount - 1);
		const bool core = depth >= kTrailCoreStart;
		if (!core && Hash01(lane) < kTrailGapRate)
		{
			continue;
		}
		const float ratio = Lerp(tuning_.trailInnerRatio, kTrailOuterRatio, depth);
		const Vector3 base = core ? mix(kTrailMidColor, kTrailCoreColor, (depth - kTrailCoreStart) / (1.0f - kTrailCoreStart))
			: mix(kTrailDeepColor, kTrailMidColor, depth / kTrailCoreStart);
		// 内側の線ほど尾が短いので、後ろがギザギザにちぎれて見える
		const float tear = Lerp(kTrailTearMin, 1.0f, depth * 0.6f + Hash01(lane + kTrailLaneCount) * 0.4f);
		const float tail = 1.0f - tear * strength;
		for (int i = 0; i < steps; ++i)
		{
			const float along0 = static_cast<float>(i) / static_cast<float>(steps);
			const float along1 = static_cast<float>(i + 1) / static_cast<float>(steps);
			if (along1 <= tail)
			{
				continue;
			}
			const float fade = std::clamp((along1 - tail) / (std::max)(1.0f - tail, kMinDivisor), 0.0f, 1.0f) * strength * glow;
			lines->DrawLine(arcAt(along0, ratio), arcAt(along1, ratio), { base.x * fade, base.y * fade, base.z * fade, 1.0f });
		}
	}

	// 赤紫の縁。ところどころ外へ飛んで、映像が乱れたように見せる
	const int glitchStep = static_cast<int>(clipTime_ / kTrailGlitchStepSec);
	for (int lane = 0; lane < kTrailSplitLanes; ++lane)
	{
		const float base = kTrailOuterRatio + kTrailSplitRatio + static_cast<float>(lane) * 0.008f;
		for (int i = 0; i < steps; ++i)
		{
			const float along0 = static_cast<float>(i) / static_cast<float>(steps);
			const float along1 = static_cast<float>(i + 1) / static_cast<float>(steps);
			const float ratio = base + (Hash01(glitchStep * 31 + i / 3) > 0.85f ? kTrailGlitchRatio : 0.0f);
			const float fade = along1 * along1 * strength;
			lines->DrawLine(arcAt(along0, ratio), arcAt(along1, ratio),
				{ kTrailSplitColor.x * fade, kTrailSplitColor.y * fade, kTrailSplitColor.z * fade, 1.0f });
		}
	}

	// 破片は弧の外へ流れていく
	for (int shard = 0; shard < kShardCount; ++shard)
	{
		const float along = Hash01(shard * 3 + 1);
		const float drift = (Hash01(shard * 3 + 2) + after) * kShardSpeed * (1.0f - along) * 0.25f;
		const float ratio = kTrailOuterRatio + drift;
		const float length = kShardLength * Hash01(shard * 3 + 3) * strength;
		const float fade = along * strength;
		const Vector3 color = mix(kTrailMidColor, kTrailCoreColor, Hash01(shard));
		lines->DrawLine(arcAt(along, ratio), arcAt((std::max)(0.0f, along - length), ratio + drift * 0.2f),
			{ color.x * fade, color.y * fade, color.z * fade, 1.0f });
	}
}

void PlayerModel::DrawCharge(float progress) const
{
	Vector3 root;
	Vector3 tip;
	if (!GetSwordPoint(0.2f, root) || !GetSwordPoint(1.0f, tip))
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float power = std::clamp(progress, 0.0f, 1.0f);
	// 刃を包む光。溜まるほど太く明るく
	for (int lane = 0; lane < kChargeBladeLanes; ++lane)
	{
		const float across = 2.0f * static_cast<float>(lane) / static_cast<float>(kChargeBladeLanes - 1) - 1.0f;
		const Vector3 offset = { 0.0f, across * kChargeBladeWidth * power, 0.0f };
		const float fade = power * (1.0f - std::abs(across) * 0.5f);
		lines->DrawLine(root + offset, tip + offset * 0.3f, { kChargeColor.x * fade, kChargeColor.y * fade, kChargeColor.z * fade, 1.0f });
	}
	// まわりから刃へ吸い込まれる線
	const Vector3 blade = tip - root;
	for (int i = 0; i < kChargeLines; ++i)
	{
		const float phase = power * kChargePulses + Hash01(i * 5 + 1);
		const float rest = 1.0f - (phase - std::floor(phase));
		const Vector3 goal = root + blade * Hash01(i * 5 + 2);
		const Vector3 way = Vector3{ Hash01(i * 5 + 3) - 0.5f, Hash01(i * 5 + 4) - 0.5f, Hash01(i * 5 + 5) - 0.5f }.Normalize();
		const float reach = kChargeReach * rest;
		const float fade = power * (1.0f - rest * 0.6f);
		lines->DrawLine(goal + way * reach, goal + way * (reach * (1.0f - kChargeStreak)), { kChargeColor.x * fade, kChargeColor.y * fade, kChargeColor.z * fade, 1.0f });
	}
}

Vector3 PlayerModel::GetSlashDirection() const
{
	const float yaw = player_ ? player_->GetRotation().y : 0.0f;
	float side = 1.0f;
	float up = 0.0f;
	if (variant_ < trail_.size() && !trail_[variant_].empty())
	{
		// 判定の始まりと終わりの刃先を結ぶ
		const auto& samples = trail_[variant_];
		const auto sampleAt = [&](float sec) { return samples[(std::min)(samples.size() - 1, static_cast<size_t>(sec * trailSamplesPerSec_))]; };
		const std::array<float, 6> from = sampleAt(tuning_.attackAnticipationEnd);
		const std::array<float, 6> to = sampleAt(tuning_.attackActiveEnd);
		const float length = std::hypot(to[3] - from[3], to[4] - from[4]);
		if (length > kMinDivisor)
		{
			side = (to[3] - from[3]) / length;
			up = (to[4] - from[4]) / length;
		}
	}
	return { side * std::cos(yaw), up, -side * std::sin(yaw) };
}

void PlayerModel::Finalize()
{
	player_ = nullptr;
	nose_ = nullptr;
	model_ = nullptr;
	renderer_ = nullptr;
	gear_ = nullptr;
	afterimage_ = nullptr;
	afterimageRenderer_ = nullptr;
	heavyNext_ = false;
	heavySwing_ = false;
	hitRemaining_ = 0.0f;
	motion_ = Motion::None;
	variant_ = 0;
	phaseIndex_ = 0;
}

void PlayerModel::ResetScarf()
{
	if (gear_)
	{
		gear_->ResetScarf();
	}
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

void PlayerModel::PlayHit(const KCE::Vector3& pushDirection, float playerYaw, const PlayerHurt& hurt)
{
	if (!renderer_)
	{
		return;
	}
	PlayHit();
	// 重いほど、やられの姿勢も長く見せる
	hitRemaining_ = (std::max)(hurt.sec, tuning_.hitSec);
	leanSec_ = leanRemaining_ = hurt.sec;
	const float forward = pushDirection.x * std::sin(playerYaw) + pushDirection.z * std::cos(playerYaw);
	const float right = pushDirection.x * std::cos(playerYaw) - pushDirection.z * std::sin(playerYaw);
	leanPitch_ = hurt.lean * forward;
	leanRoll_ = -hurt.lean * right;
	// 前後の傾きは後ろのカメラからは奥行きになって見えないので、肩を落として体をねじる
	const float facing = std::abs(forward);
	const float side = std::abs(right) > kSideHit ? (right > 0.0f ? 1.0f : -1.0f) : twistSide_;
	twistSide_ = -twistSide_;
	leanYaw_ = side * hurt.lean * kTwistRatio * facing;
	leanRoll_ -= side * hurt.lean * kShoulderRatio * facing;
	slideDirection_ = pushDirection;
}

void PlayerModel::PlaySkill(float sec)
{
	if (!renderer_ || sec <= 0.0f)
	{
		return;
	}
	hitRemaining_ = sec;
	renderer_->RestartAnimation(kAttackClips[stepCount_ - 1], false, tuning_.attackFadeSec);
	renderer_->SetSpeed(tuning_.attackClipEnd / sec);
	motion_ = Motion::Hit;
}

void PlayerModel::PlayLeap(float sec)
{
	if (!renderer_ || sec <= 0.0f)
	{
		return;
	}
	hitRemaining_ = sec;
	renderer_->RestartAnimation(kDodgeClip, false, tuning_.dodgeFadeSec);
	renderer_->SetSpeed(tuning_.dodgeClipEnd / sec);
	motion_ = Motion::Hit;
}

void PlayerModel::PoseFinal(float motion, bool restart)
{
	if (!renderer_)
	{
		return;
	}
	if (restart)
	{
		renderer_->RestartAnimation(kAttackClips[stepCount_ - 1], false, tuning_.locomotionFadeSec);
		// 時刻はこっちで決めるので、自動では進めない
		renderer_->SetSpeed(0.0f);
		motion_ = Motion::Hit;
	}
	// 呼ばれなくなったら、少し残してから普段の動きへ戻る
	hitRemaining_ = kFinalPoseHoldSec;
	clipTime_ = motion < 1.0f ? Lerp(0.0f, tuning_.attackAnticipationEnd, motion)
		: Lerp(tuning_.attackAnticipationEnd, tuning_.attackActiveEnd, motion - 1.0f);
	renderer_->GetSkinnedObject3d()->GetAnimator()->SetCurrentTime(clipTime_);
}

void PlayerModel::Update(float dt, const PlayerCombat& combat, const PlayerDodge& dodge, const PlayerParry& parry, float moveSpeed)
{
	if (!renderer_)
	{
		return;
	}
	stepCount_ = combat.GetStepCount();
	ApplyVisibility();
	ApplyTransform();
	hitRemaining_ = (std::max)(0.0f, hitRemaining_ - dt);
	leanRemaining_ = (std::max)(0.0f, leanRemaining_ - dt);
	// 次の操作を始めたら、のけぞりは引きずらない
	if (parry.IsBusy() || dodge.IsBusy() || combat.IsBusy())
	{
		leanRemaining_ = 0.0f;
	}
	ApplyLean();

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
		// 緩急: 構えて止まる → 一瞬で振る → 振り切って止まってから戻る。
		// 当たりは判定の出始めに出るので、そこで刃が敵に届いているように、構えの終わりから振り出しておく
		const float swingLength = tuning_.attackActiveEnd - tuning_.attackAnticipationEnd;
		float shapedTime = tuning_.attackAnticipationEnd * MotionTempo::SettleAndHold(progress / kSwingStartRatio);
		if (phase == AttackPhase::Active)
		{
			shapedTime = tuning_.attackAnticipationEnd + swingLength * Lerp(kSwingAtHit, 1.0f, MotionTempo::EaseOut(progress));
		}
		else if (phase == AttackPhase::Recovery)
		{
			shapedTime = Lerp(tuning_.attackActiveEnd, tuning_.attackClipEnd, MotionTempo::HoldAndRelease(progress));
		}
		else if (progress > kSwingStartRatio)
		{
			shapedTime += swingLength * kSwingAtHit * MotionTempo::EaseIn((progress - kSwingStartRatio) / (1.0f - kSwingStartRatio));
		}
		clipTime = MotionTempo::Mix(clipTime, shapedTime, combat.GetStep().tempo);
		if (phase == AttackPhase::Anticipation)
		{
			heavySwing_ = heavyNext_;
		}
		thrusting_ = combat.GetMoveIndex() == ComboTuning::kThrust;
		const size_t step = heavySwing_ ? stepCount_ - 1 : (std::min)(combat.GetStepIndex(), stepCount_ - 1);
		UpdatePhased(Motion::Attack, kAttackClips[step], step, static_cast<int>(phase), clipTime, tuning_.attackFadeSec);
	}
	else if (hitRemaining_ <= 0.0f)
	{
		UpdateLocomotion(moveSpeed);
	}
}

void PlayerModel::UpdateVictory(float elapsedSec)
{
	if (!renderer_)
	{
		return;
	}
	ApplyVisibility();
	ApplyTransform();
	hitRemaining_ = 0.0f;
	leanRemaining_ = 0.0f;
	ApplyLean();
	if (hasClearClip_)
	{
		UpdatePhased(Motion::Victory, kClearClip, 0, 0, elapsedSec, kVictoryFadeSec);
		return;
	}
	if (elapsedSec < kVictoryKeys[0].sec)
	{
		UpdateLocomotion(0.0f);
		return;
	}
	float clipTime = kVictoryKeys[std::size(kVictoryKeys) - 1].clipTime;
	for (size_t i = 1; i < std::size(kVictoryKeys); ++i)
	{
		const VictoryKey& from = kVictoryKeys[i - 1];
		const VictoryKey& to = kVictoryKeys[i];
		if (elapsedSec < to.sec)
		{
			clipTime = Lerp(from.clipTime, to.clipTime, (elapsedSec - from.sec) / (to.sec - from.sec));
			break;
		}
	}
	UpdatePhased(Motion::Victory, kVictoryClip, 0, 0, clipTime, kVictoryFadeSec);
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
	if (gear_)
	{
		gear_->SetColor(player_->GetColor());
		gear_->SetScarfTuning(tuning_.scarf);
	}
}

void PlayerModel::ApplyLean()
{
	// 出だしは一気に傾いて、なめらかに戻る
	const float rest = leanSec_ > 0.0f ? leanRemaining_ / leanSec_ : 0.0f;
	const float k = rest * rest * (3.0f - 2.0f * rest);
	model_->SetRotation({ leanPitch_ * k, leanYaw_ * k, leanRoll_ * k });
	if (k > 0.0f)
	{
		// 親の縦横比が違うまま子を傾けると体が歪むので、傾けている間は親を等倍にする
		player_->SetScale({ 1.0f, 1.0f, 1.0f });
		model_->SetPosition({ 0.0f, -feetOffset_, 0.0f });
		// 当たった衝撃で、一瞬ひざが沈む
		const float dip = 1.0f - kKneeDip * k * k;
		model_->SetScale({ tuning_.modelScale, tuning_.modelScale * dip, tuning_.modelScale });
	}
}

void PlayerModel::PoseDefeat(float elapsedSec)
{
	if (!renderer_)
	{
		return;
	}
	defeatSec_ = elapsedSec;
	hitRemaining_ = 0.0f;
	leanRemaining_ = 0.0f;
	player_->SetScale({ 1.0f, 1.0f, 1.0f });
	ApplyVisibility();
	ApplyTransform();
	model_->SetRotation({ 0.0f, 0.0f, 0.0f });
	UpdatePhased(Motion::Defeat, kDeathClip, 0, 0, (std::min)(elapsedSec * kDeathSpeed, kDeathEndSec), kDeathFadeSec);

	// 信号が切れる: ときどき横にずれて、ちらつきながら暗くなる
	const int tick = static_cast<int>(elapsedSec * kGlitchHz);
	const bool glitch = Hash01(tick * 7 + 3) < kGlitchChance;
	const float shift = glitch ? (Hash01(tick * 7 + 4) - 0.5f) * kGlitchShift : 0.0f;
	model_->SetPosition({ shift, -feetOffset_, 0.0f });
	const float power = 1.0f - (1.0f - kDeadBrightness) * std::clamp(elapsedSec / kPowerDownSec, 0.0f, 1.0f);
	const float light = power * (glitch ? kGlitchBright : 1.0f);
	const KCE::Vector4 color = { light, light, light * kDeadBlue, 1.0f };
	renderer_->SetColor(color);
	if (gear_)
	{
		gear_->SetColor(color);
	}
}

void PlayerModel::DrawDamageLines() const
{
	if (!renderer_)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const Vector3 center = player_->GetPosition();
	const float floor = center.y - feetOffset_ + kSkidHeight;
	if (leanRemaining_ > 0.0f)
	{
		// 足元に、滑ってきた跡を引く
		const float rest = leanRemaining_ / leanSec_;
		const Vector3 across = { slideDirection_.z, 0.0f, -slideDirection_.x };
		for (int i = 0; i < kSkidLines; ++i)
		{
			const float offset = (static_cast<float>(i) / static_cast<float>(kSkidLines - 1) - 0.5f) * kSkidWidth;
			const float length = kSkidLength * rest * (0.5f + Hash01(i * 3 + 1));
			const Vector3 start = { center.x + across.x * offset, floor, center.z + across.z * offset };
			lines->DrawLine(start, start - slideDirection_ * length, { kChargeColor.x * rest, kChargeColor.y * rest, kChargeColor.z * rest, 1.0f });
		}
	}
	if (defeatSec_ < 0.0f)
	{
		return;
	}
	// 欠けた体が、横長の切れ端になって上へ抜けていく
	const float fade = 1.0f - std::clamp((defeatSec_ - kShredFadeSec) / kShredFadeSec, 0.0f, 0.7f);
	for (int i = 0; i < kShreds; ++i)
	{
		const float life = defeatSec_ * kShredRate + Hash01(i * 5 + 1);
		const float phase = life - std::floor(life);
		const int seed = i * 5 + static_cast<int>(life) * 97;
		const Vector3 at = { center.x + (Hash01(seed + 2) - 0.5f) * kShredSpread, floor + Hash01(seed + 3) * kShredBody + phase * kShredRise, center.z + (Hash01(seed + 4) - 0.5f) * kShredSpread };
		const float half = kShredLength * (1.0f - phase) * (0.3f + Hash01(seed + 5));
		const KCE::Vector3& base = i % 4 == 0 ? kTrailSplitColor : kChargeColor;
		const float light = fade * (1.0f - phase);
		for (int layer = 0; layer < kShredLayers; ++layer)
		{
			const float y = at.y + static_cast<float>(layer) * kShredThickness;
			lines->DrawLine({ at.x - half, y, at.z }, { at.x + half, y, at.z }, { base.x * light, base.y * light, base.z * light, 1.0f });
		}
	}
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
