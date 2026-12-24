#include "PlayerGear.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "gameobject/base/GameObject.h"
#include "gameobject/component/render/SkinnedModelRendererComponent.h"
#include "graphics/3d/Object3d.h"
#include "graphics/3d/Object3dCommon.h"
#include "manager/graphics/ModelManager.h"

namespace
{
using KCE::Matrix4x4;
using KCE::Vector3;
using KCE::Vector4;

/** @brief 骨に付けるモデル。glow はライトを受けずに光る */
struct RigidDef
{
	const char* model;
	const char* bone;
	bool glow;
};
constexpr RigidDef kRigidDefs[] = {
	{ "player_gear/head", "mixamorig:Head", false },
	{ "player_gear/head_glow", "mixamorig:Head", true },
	{ "player_gear/chest", "mixamorig:Spine2", false },
	{ "player_gear/chest_glow", "mixamorig:Spine2", true },
	{ "player_gear/hips", "mixamorig:Hips", false },
	{ "player_gear/shoulder_l", "mixamorig:LeftArm", false },
	{ "player_gear/shoulder_l_glow", "mixamorig:LeftArm", true },
	{ "player_gear/shoulder_r", "mixamorig:RightArm", false },
	{ "player_gear/forearm_l", "mixamorig:LeftForeArm", false },
	{ "player_gear/forearm_l_glow", "mixamorig:LeftForeArm", true },
	{ "player_gear/forearm_r", "mixamorig:RightForeArm", false },
	{ "player_gear/thigh_l", "mixamorig:LeftUpLeg", false },
	{ "player_gear/thigh_l_glow", "mixamorig:LeftUpLeg", true },
	{ "player_gear/thigh_r", "mixamorig:RightUpLeg", false },
	{ "player_gear/thigh_r_glow", "mixamorig:RightUpLeg", true },
	{ "player_gear/shin_l", "mixamorig:LeftLeg", false },
	{ "player_gear/shin_l_glow", "mixamorig:LeftLeg", true },
	{ "player_gear/shin_r", "mixamorig:RightLeg", false },
	{ "player_gear/shin_r_glow", "mixamorig:RightLeg", true },
};
constexpr const char* kScarfModel = "player_gear/scarf";
constexpr const char* kChestBone = "mixamorig:Spine2";
constexpr const char* kHipsBone = "mixamorig:Hips";

// 光る部分の色（HDR）
constexpr Vector3 kGlowColor = { 0.35f, 3.2f, 3.8f };
// 判定中などの明るい色を、光る部分と布には掛けすぎない（白く飛んで形が見えなくなる）
constexpr float kTintMax = 1.4f;

// マフラーの付け根と、体のよけ方。どれも基本姿勢の座標（m。前が +Z、キャラの左が -X）
constexpr Vector3 kTailRoots[] = { { -0.055f, 1.50f, -0.17f }, { 0.045f, 1.50f, -0.17f } };
constexpr Vector3 kBodyTop = { 0.0f, 1.42f, -0.03f };
constexpr Vector3 kBodyBottom = { 0.0f, 0.86f, 0.0f };
constexpr float kBodyRadius = 0.21f;
constexpr float kFloorClearance = 0.04f;
// 2本の長さを変えて、左右対称の飾りに見えないようにする
constexpr float kTailLengths[] = { 1.05f, 0.78f };
constexpr float kWidthRoot = 0.15f;
constexpr float kWidthTip = 0.10f;
constexpr float kThickness = 0.012f;
// 節のつなぎ目が開かないように、少し重ねる
constexpr float kSegmentOverlap = 1.12f;
// 出始めの垂れ方（後ろへの傾き）
constexpr float kRestBack = 0.35f;

constexpr float kMaxStep = 1.0f / 30.0f;
constexpr int kConstraintIterations = 8;
// 1コマでこれより動いたら、なびかせずに置き直す（m）
constexpr float kTeleportDistance = 1.5f;
constexpr float kMinLength = 1e-4f;
// ゆらぎの速さ（ラジアン毎秒）、先へ行くほどの遅れ、2本の間のずれ
constexpr float kSwayRate = 2.3f;
constexpr float kSwayPhasePerPoint = 0.55f;
constexpr float kSwayPhasePerTail = 1.7f;

Vector3 TransformPoint(const Vector3& v, const Matrix4x4& m)
{
	return { v.x * m.m[0][0] + v.y * m.m[1][0] + v.z * m.m[2][0] + m.m[3][0],
		v.x * m.m[0][1] + v.y * m.m[1][1] + v.z * m.m[2][1] + m.m[3][1],
		v.x * m.m[0][2] + v.y * m.m[1][2] + v.z * m.m[2][2] + m.m[3][2] };
}

Vector3 Row(const Matrix4x4& m, int row)
{
	return { m.m[row][0], m.m[row][1], m.m[row][2] };
}

float Length(const Vector3& v)
{
	return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

/** @brief 長さ1にする。短すぎるときは fallback を返す */
Vector3 SafeNormalize(const Vector3& v, const Vector3& fallback)
{
	const float length = Length(v);
	return length > kMinLength ? v * (1.0f / length) : fallback;
}

/** @brief 線分のまわりの筒の外へ押し出す */
void PushOutOfBody(Vector3& point, const Vector3& top, const Vector3& bottom, float radius, const Vector3& back)
{
	const Vector3 axis = bottom - top;
	const float lengthSq = (std::max)(Vector3::Dot(axis, axis), kMinLength);
	const float t = std::clamp(Vector3::Dot(point - top, axis) / lengthSq, 0.0f, 1.0f);
	const Vector3 closest = top + axis * t;
	const Vector3 offset = point - closest;
	if (Length(offset) < radius)
	{
		point = closest + SafeNormalize(offset, back) * radius;
	}
}
} // namespace

// ------------------------------------------------------------
// パーツ1つ
// ------------------------------------------------------------
PlayerGearPart::PlayerGearPart() = default;
PlayerGearPart::~PlayerGearPart() = default;

void PlayerGearPart::Awake()
{
	KCE::GameObject* owner = GetOwner();
	KCE::Object3dCommon* common = owner ? owner->GetObject3dCommon() : nullptr;
	if (!common)
	{
		return;
	}
	object_ = std::make_unique<KCE::Object3d>();
	object_->Initialize(common, common->GetDefaultCamera());
	// 人型と同じ描き方にそろえる
	object_->SetRenderingType(KCE::RenderingType::Forward);
	if (KCE::LightManager* lightManager = owner->GetLightManager())
	{
		object_->SetLightManager(lightManager);
	}
}

void PlayerGearPart::SetModel(const char* path, bool lit)
{
	if (!object_)
	{
		return;
	}
	object_->SetModel(path);
	object_->SetEnableLighting(lit);
	castShadow_ = lit;
	object_->SetCastShadow(lit);
}

void PlayerGearPart::SetColor(const Vector4& color)
{
	if (object_)
	{
		object_->SetColor(color);
	}
}

KCE::IRenderable3d* PlayerGearPart::GetRenderable3d() const
{
	return object_ && object_->GetModel() ? object_.get() : nullptr;
}

void PlayerGearPart::UpdateRenderTransform()
{
	if (object_)
	{
		object_->UpdateMatrixWithWorld(world_, nullptr);
	}
}

// ------------------------------------------------------------
// まとめ役
// ------------------------------------------------------------
bool PlayerGear::Build(KCE::GameObjectComponent::SkinnedModelRendererComponent* body)
{
	KCE::GameObject* owner = GetOwner();
	KCE::SkinnedObject3d* skinned = body ? body->GetSkinnedObject3d() : nullptr;
	if (!owner || !skinned || !skinned->GetModel())
	{
		return false;
	}
	const KCE::Skeleton& skeleton = skinned->GetModel()->GetModelData().skeleton;
	chestBone_ = skeleton.GetBoneIndex(kChestBone);
	hipsBone_ = skeleton.GetBoneIndex(kHipsBone);
	if (chestBone_ < 0 || hipsBone_ < 0)
	{
		return false;
	}
	body_ = body;

	static_assert(std::size(kRigidDefs) <= kMaxRigidParts);
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	for (const RigidDef& def : kRigidDefs)
	{
		const int bone = skeleton.GetBoneIndex(def.bone);
		if (bone < 0)
		{
			continue;
		}
		models->LoadModel(def.model, ".obj");
		auto* part = owner->AddComponent<PlayerGearPart>();
		part->SetModel(def.model, !def.glow);
		rigid_[rigidCount_++] = { part, bone, def.glow };
	}

	models->LoadModel(kScarfModel, ".obj");
	for (Tail& tail : tails_)
	{
		for (PlayerGearPart*& part : tail.parts)
		{
			part = owner->AddComponent<PlayerGearPart>();
			part->SetModel(kScarfModel, true);
		}
	}
	return true;
}

void PlayerGear::SetColor(const Vector4& color)
{
	const Vector4 soft = { (std::min)(color.x, kTintMax), (std::min)(color.y, kTintMax), (std::min)(color.z, kTintMax), color.w };
	const Vector4 glow = { kGlowColor.x * soft.x, kGlowColor.y * soft.y, kGlowColor.z * soft.z, color.w };
	for (size_t i = 0; i < rigidCount_; ++i)
	{
		rigid_[i].part->SetColor(rigid_[i].glow ? glow : color);
	}
	for (Tail& tail : tails_)
	{
		for (PlayerGearPart* part : tail.parts)
		{
			if (part)
			{
				part->SetColor(soft);
			}
		}
	}
}

void PlayerGear::Update()
{
	pendingDelta_ += GetDeltaTime();
}

void PlayerGear::UpdateRenderTransform()
{
	KCE::SkinnedObject3d* skinned = body_ ? body_->GetSkinnedObject3d() : nullptr;
	if (!skinned)
	{
		return;
	}
	const std::vector<Matrix4x4>& bones = skinned->GetAnimator()->GetFinalBoneMatrices();
	if ((std::max)(chestBone_, hipsBone_) >= static_cast<int>(bones.size()))
	{
		return;
	}
	const Matrix4x4 world = skinned->GetWorldMatrix();
	for (size_t i = 0; i < rigidCount_; ++i)
	{
		rigid_[i].part->SetWorld(bones[rigid_[i].boneIndex] * world);
	}
	UpdateScarf(bones[chestBone_] * world, bones[hipsBone_] * world, world.m[3][1], Length(Row(world, 1)));
}

void PlayerGear::UpdateScarf(const Matrix4x4& chest, const Matrix4x4& hips, float feetY, float scale)
{
	const float dt = std::clamp(pendingDelta_, 0.0f, kMaxStep);
	pendingDelta_ = 0.0f;
	swayClock_ += dt;

	const Vector3 right = SafeNormalize(Row(chest, 0), { 1.0f, 0.0f, 0.0f });
	const Vector3 forward = Row(chest, 2);
	// 前かがみや前転でも、水平の後ろへなびかせる
	const Vector3 back = SafeNormalize({ -forward.x, 0.0f, -forward.z }, { 0.0f, 0.0f, -1.0f });
	const Vector3 bodyTop = TransformPoint(kBodyTop, chest);
	const Vector3 bodyBottom = TransformPoint(kBodyBottom, hips);
	const float keep = std::exp(-scarf_.drag * dt);
	const float stepRatio = lastStep_ > 0.0f ? dt / lastStep_ : 0.0f;

	for (size_t t = 0; t < tails_.size(); ++t)
	{
		Tail& tail = tails_[t];
		const Vector3 root = TransformPoint(kTailRoots[t], chest);
		const float segment = kTailLengths[t] * scale / static_cast<float>(kSegmentCount);

		if (needsReset_ || Length(root - tail.points[0]) > kTeleportDistance)
		{
			const Vector3 hang = SafeNormalize(back * kRestBack + Vector3{ 0.0f, -1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f });
			for (size_t i = 0; i < kPointCount; ++i)
			{
				tail.points[i] = root + hang * (segment * static_cast<float>(i));
				tail.previous[i] = tail.points[i];
			}
		}

		tail.points[0] = root;
		tail.previous[0] = root;
		if (dt > 0.0f)
		{
			for (size_t i = 1; i < kPointCount; ++i)
			{
				const float phase = swayClock_ * kSwayRate - static_cast<float>(i) * kSwayPhasePerPoint + static_cast<float>(t) * kSwayPhasePerTail;
				const Vector3 force = back * (scarf_.backPush + scarf_.sway * std::sin(phase * 1.7f) * 0.5f) + right * (scarf_.sway * std::sin(phase)) +
					Vector3{ 0.0f, -scarf_.gravity, 0.0f };
				const Vector3 current = tail.points[i];
				tail.points[i] = current + (current - tail.previous[i]) * (keep * stepRatio) + force * (dt * dt);
				tail.previous[i] = current;
			}
			for (int iteration = 0; iteration < kConstraintIterations; ++iteration)
			{
				for (size_t i = 1; i < kPointCount; ++i)
				{
					Vector3& a = tail.points[i - 1];
					Vector3& b = tail.points[i];
					const Vector3 delta = b - a;
					const float length = (std::max)(Length(delta), kMinLength);
					const Vector3 fix = delta * ((length - segment) / length);
					// 付け根は動かさない
					if (i == 1)
					{
						b = b - fix;
					}
					else
					{
						a = a + fix * 0.5f;
						b = b - fix * 0.5f;
					}
				}
				for (size_t i = 1; i < kPointCount; ++i)
				{
					PushOutOfBody(tail.points[i], bodyTop, bodyBottom, kBodyRadius * scale, back);
					tail.points[i].y = (std::max)(tail.points[i].y, feetY + kFloorClearance);
				}
			}
		}

		for (size_t i = 0; i < kSegmentCount; ++i)
		{
			const Vector3 delta = tail.points[i + 1] - tail.points[i];
			const Vector3 along = SafeNormalize(delta, { 0.0f, -1.0f, 0.0f });
			// 幅は体の横向きに合わせる。ねじれを出さないため
			const Vector3 side = SafeNormalize(right - along * Vector3::Dot(right, along), back);
			const Vector3 normal = Vector3::Cross(along, side);
			const float ratio = static_cast<float>(i) / static_cast<float>(kSegmentCount - 1);
			const Vector3 x = side * ((kWidthRoot + (kWidthTip - kWidthRoot) * ratio) * scale);
			const Vector3 y = normal * (kThickness * scale);
			const Vector3 z = along * (Length(delta) * kSegmentOverlap);
			const Vector3& p = tail.points[i];
			Matrix4x4 world = KCE::MakeIdentity4x4();
			const Vector3 rows[] = { x, y, z, p };
			for (int row = 0; row < 4; ++row)
			{
				world.m[row][0] = rows[row].x;
				world.m[row][1] = rows[row].y;
				world.m[row][2] = rows[row].z;
			}
			tail.parts[i]->SetWorld(world);
		}
	}
	if (dt > 0.0f)
	{
		lastStep_ = dt;
	}
	needsReset_ = false;
}
