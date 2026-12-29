#include "SpaceRift.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string>

#include "graphics/3d/Object3d.h"
#include "manager/graphics/LineManager.h"
#include "manager/graphics/ModelManager.h"
#include "manager/scene/LightManager.h"
#include "ui/LoadPump.h"

namespace
{
using KCE::Matrix4x4;
using KCE::Vector3;
using KCE::Vector4;

constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;

// モデル。景色は RiftView の並び、ほかは Layer の並び（LayerView は景色に差し替える）
constexpr const char* kViewModels[] = { "rift/rift_ruins", "rift/rift_forest", "rift/rift_net" };
constexpr const char* kLayerModels[] = {
	"cue/cue_disc", "cue/cue_disc", "rift/rift_fill", "rift/rift_fill", "rift/rift_fill",
	"rift/rift_fracture", nullptr, "rift/rift_crack", "rift/rift_edge", "rift/rift_edge", "rift/rift_edge",
};
constexpr char kLightName[] = "SpaceRift_Light";

// 裂け目の大きさ（m）。下の端は床すれすれ
constexpr float kHalfWidth = 1.35f;
constexpr float kHalfHeight = 2.35f;
constexpr float kCenterHeight = 2.3f;

// 開き方。まず縦に細く裂けて、それから横へ開く
constexpr float kSlitSec = 0.28f;
constexpr float kWidenSec = 0.42f;
constexpr float kSlitWidth = 0.05f;
constexpr float kOvershoot = 0.22f;
constexpr float kCloseSec = 0.35f;

// 揺れ
constexpr float kBreathHz = 0.8f;
constexpr float kBreathDepth = 0.025f;
constexpr float kEdgeJitter = 0.045f;
constexpr float kEdgeJitterHz = 7.0f;

// 色（1 より大きいと光る）
constexpr Vector4 kEdgeColor = { 2.6f, 3.4f, 4.2f, 1.0f };
constexpr Vector4 kEdgeCoolColor = { 0.1f, 1.8f, 3.4f, 0.75f };
constexpr Vector4 kEdgeWarmColor = { 2.4f, 0.2f, 2.8f, 0.75f };
constexpr Vector4 kCrackColor = { 1.4f, 2.0f, 2.6f, 0.3f };
constexpr Vector4 kFractureColor = { 1.2f, 1.8f, 3.6f, 0.8f };
constexpr Vector4 kGlowColor = { 0.35f, 0.45f, 1.6f, 0.035f };
constexpr Vector4 kPoolColor = { 0.2f, 0.8f, 1.6f, 0.09f };
constexpr Vector4 kViewColor = { 1.15f, 1.15f, 1.15f, 1.0f };
constexpr Vector4 kLightColor = { 0.45f, 0.65f, 1.0f, 1.0f };
constexpr float kLightIntensity = 1.8f;
constexpr float kLightRadius = 9.0f;
constexpr float kLightFront = 1.2f;
constexpr float kPoolRadius = 1.9f;
constexpr float kPoolLift = 0.025f;

// 流れる光
constexpr int kStreakCount = 56;
constexpr float kStreakFar = 5.5f;
constexpr float kStreakSpeed = 0.45f;
constexpr float kStreakLength = 0.09f;
constexpr float kStreakTurn = 1.6f;
constexpr float kStreakFront = 3.2f;
constexpr Vector4 kStreakColor = { 0.5f, 1.8f, 2.8f, 1.0f };

/** @brief 番号から決まる 0〜1 のばらつき。毎フレーム同じ値になる */
float Hash01(int index, float salt)
{
	const float v = std::sin(static_cast<float>(index) * 12.9898f + salt * 78.233f) * 43758.547f;
	return v - std::floor(v);
}

float Smooth(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

Vector4 Faded(const Vector4& color, float alpha)
{
	return { color.x, color.y, color.z, color.w * alpha };
}

/** @brief 右・上・前の軸（長さが大きさ）と位置から行列を作る */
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

SpaceRift::SpaceRift() = default;
SpaceRift::~SpaceRift() = default;

void SpaceRift::Initialize(KCE::Object3dCommon* common, KCE::LightManager* lights, RiftView view)
{
	static_assert(std::size(kLayerModels) == LayerCount, "kLayerModels と Layer の数が違う");
	lights_ = lights;
	visible_ = false;
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	for (size_t i = 0; i < layers_.size(); ++i)
	{
		const char* name = i == LayerView ? kViewModels[static_cast<size_t>(view)] : kLayerModels[i];
		layers_[i].reset();
		models->LoadModel(name, ".obj");
		if (!common || !models->FindModel(name))
		{
			continue;
		}
		layers_[i] = std::make_unique<KCE::Object3d>();
		layers_[i]->Initialize(common);
		LoadPump::Tick();
		layers_[i]->SetModel(std::string(name));
		layers_[i]->SetEnableLighting(false);
		layers_[i]->SetRenderQueue(KCE::RenderQueue::Transparent);
	}
	if (lights_)
	{
		lights_->AddPointLight(kLightName);
		lights_->SetPointLightColor(kLightName, kLightColor);
		lights_->SetPointLightRadius(kLightName, kLightRadius);
		lights_->SetPointLightIntensity(kLightName, 0.0f);
	}
}

void SpaceRift::Finalize()
{
	if (lights_)
	{
		lights_->RemovePointLight(kLightName);
		lights_ = nullptr;
	}
	visible_ = false;
}

void SpaceRift::Open(const Vector3& ground, float yaw, bool inward)
{
	ground_ = ground;
	yaw_ = yaw;
	inward_ = inward;
	visible_ = true;
	closing_ = false;
	age_ = 0.0f;
	pull_ = 1.0f;
	openX_ = 0.0f;
	openY_ = 0.0f;
	// 描く前に面を置いておく。置かないと、最初の1コマだけ変な所に出る
	Update(0.0f);
}

void SpaceRift::Close()
{
	if (visible_ && !closing_)
	{
		closing_ = true;
		age_ = 0.0f;
	}
}

void SpaceRift::Hide()
{
	visible_ = false;
	if (lights_)
	{
		lights_->SetPointLightIntensity(kLightName, 0.0f);
	}
}

Vector3 SpaceRift::GetCenter() const
{
	return { ground_.x, ground_.y + kCenterHeight, ground_.z };
}

Vector3 SpaceRift::GetFront() const
{
	return { std::sin(yaw_), 0.0f, std::cos(yaw_) };
}

void SpaceRift::Update(float dt)
{
	if (!visible_)
	{
		return;
	}
	age_ += dt;
	time_ += dt;
	flow_ += dt * pull_;
	if (closing_)
	{
		// 横から閉じて、細い線になって消える
		const float t = age_ / kCloseSec;
		if (t >= 1.0f)
		{
			visible_ = false;
		}
		openX_ = (std::max)(1.0f - Smooth(t * 1.4f), kSlitWidth);
		openY_ = 1.0f - Smooth((t - 0.5f) * 2.0f);
	}
	else
	{
		openY_ = Smooth(age_ / kSlitSec);
		const float widen = std::clamp((age_ - kSlitSec) / kWidenSec, 0.0f, 1.0f);
		// 行き過ぎてから戻る
		openX_ = kSlitWidth + (1.0f - kSlitWidth) * Smooth(widen) + std::sin(widen * std::numbers::pi_v<float>) * kOvershoot;
	}

	const float glow = visible_ ? (std::min)(openX_, 1.0f) * openY_ : 0.0f;
	if (lights_)
	{
		const Vector3 front = GetFront();
		lights_->SetPointLightPosition(kLightName, GetCenter() + front * kLightFront);
		lights_->SetPointLightIntensity(kLightName, kLightIntensity * glow * pull_);
	}

	const float breath = 1.0f + std::sin(time_ * kTwoPi * kBreathHz) * kBreathDepth;
	// 縁の色ずれ。ときどき大きくずれて、壊れた映像に見せる
	const float jitter = kEdgeJitter * (0.5f + Hash01(static_cast<int>(time_ * kEdgeJitterHz), 1.0f));
	PlacePool(LayerPoolOuter, kPoolRadius * breath * glow, kPoolLift, Faded(kPoolColor, 0.5f));
	PlacePool(LayerPoolInner, kPoolRadius * 0.6f * breath * glow, kPoolLift * 1.3f, kPoolColor);
	PlaceFace(LayerGlowOuter, 1.42f * breath, 0.0f, Faded(kGlowColor, 0.6f));
	PlaceFace(LayerGlowMiddle, 1.27f * breath, 0.0f, kGlowColor);
	PlaceFace(LayerGlowInner, 1.13f * breath, 0.0f, Faded(kGlowColor, 1.8f));
	PlaceFace(LayerFracture, 1.0f, jitter * 0.5f, kFractureColor);
	PlaceFace(LayerView, 1.0f, 0.0f, kViewColor);
	PlaceFace(LayerCrack, 1.0f, 0.0f, kCrackColor);
	PlaceFace(LayerEdgeCool, 1.01f, -jitter, kEdgeCoolColor);
	PlaceFace(LayerEdgeWarm, 1.01f, jitter, kEdgeWarmColor);
	PlaceFace(LayerEdge, 1.0f, 0.0f, kEdgeColor);
}

void SpaceRift::PlaceFace(Layer layer, float scale, float shiftX, const Vector4& color)
{
	if (!layers_[layer])
	{
		return;
	}
	// 表から見て右。こうしないと景色が裏返る
	const Vector3 right = { -std::cos(yaw_), 0.0f, std::sin(yaw_) };
	const Vector3 center = GetCenter() + right * shiftX;
	layers_[layer]->UpdateMatrixWithWorld(MakeWorld(right * (kHalfWidth * openX_ * scale), { 0.0f, kHalfHeight * openY_ * scale, 0.0f }, GetFront(), center));
	layers_[layer]->SetColor(color);
}

void SpaceRift::PlacePool(Layer layer, float radius, float lift, const Vector4& color)
{
	if (!layers_[layer])
	{
		return;
	}
	const Vector3 center = ground_ + GetFront() * (kPoolRadius * 0.3f);
	layers_[layer]->UpdateMatrixWithWorld(MakeWorld({ radius, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, radius }, { center.x, ground_.y + lift, center.z }));
	layers_[layer]->SetColor(color);
}

void SpaceRift::DrawSurfaces() const
{
	if (!visible_)
	{
		return;
	}
	for (const std::unique_ptr<KCE::Object3d>& layer : layers_)
	{
		if (layer)
		{
			layer->Draw();
		}
	}
}

void SpaceRift::DrawLines() const
{
	if (!visible_)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const Vector3 center = GetCenter();
	const Vector3 front = GetFront();
	const Vector3 right = { -front.z, 0.0f, front.x };
	const float strength = openY_ * (std::min)(openX_, 1.0f);
	// 渦を巻きながら、裂け目へ集まる（または吹き出す）光の筋。t は 0 が裂け目、1 が遠く
	const auto pointAt = [&](int i, float t)
	{
		const float angle = Hash01(i, 2.0f) * kTwoPi + (1.0f - t) * kStreakTurn;
		const float radius = 0.3f + t * kStreakFar * (0.6f + 0.4f * Hash01(i, 3.0f));
		Vector3 p = center + right * (std::cos(angle) * radius) + Vector3{ 0.0f, std::sin(angle) * radius * 0.7f, 0.0f } + front * (t * kStreakFront);
		p.y = (std::max)(p.y, ground_.y + 0.05f);
		return p;
	};
	for (int i = 0; i < kStreakCount; ++i)
	{
		const float phase = Hash01(i, 4.0f) + flow_ * kStreakSpeed * (0.7f + 0.6f * Hash01(i, 5.0f));
		const float cycle = phase - std::floor(phase);
		const float t = inward_ ? 1.0f - cycle : cycle;
		const float fade = std::sin(cycle * std::numbers::pi_v<float>) * strength;
		const Vector4 color = { kStreakColor.x * fade, kStreakColor.y * fade, kStreakColor.z * fade, 1.0f };
		lines->DrawLine(pointAt(i, t), pointAt(i, (std::min)(t + kStreakLength * pull_, 1.0f)), color);
	}
}
