#include "SpaceRift.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "base/Camera.h"
#include "base/WinApp.h"
#include "graphics/3d/Object3dCommon.h"
#include "manager/effect/PostProcessManager.h"
#include "manager/graphics/LineManager.h"
#include "manager/scene/CameraManager.h"
#include "manager/scene/LightManager.h"
#include "ui/LoadPump.h"

namespace
{
using KCE::Matrix4x4;
using KCE::Vector2;
using KCE::Vector3;
using KCE::Vector4;

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTwoPi = kPi * 2.0f;
constexpr char kLightName[] = "SpaceRift_Light";

// 裂け目の大きさ（m）。下の端は床すれすれ
constexpr float kHalfWidth = 1.35f;
constexpr float kHalfHeight = 2.35f;
constexpr float kCenterHeight = 2.42f;

// 開き方。前ぶれの後に割れて、行き過ぎてから戻る
constexpr float kOmenSec = 0.22f;
constexpr float kTallSec = 0.1f;
constexpr float kWideSec = 0.34f;
constexpr float kOvershoot = 1.9f;
// 閉じ方。横から縮んで細い光になり、最後に縦も消える
constexpr float kCloseSec = 0.55f;
constexpr float kCloseNarrowEnd = 0.65f;
constexpr float kCloseShortStart = 0.7f;
constexpr float kViewSwapSec = 0.45f;
constexpr float kPassSec = 0.9f;

// 揺れ
constexpr float kBreathHz = 0.45f;
constexpr float kBreathDepth = 0.02f;

constexpr Vector4 kLightColor = { 0.45f, 0.75f, 1.0f, 1.0f };
constexpr float kLightIntensity = 1.8f;
constexpr float kBurstLight = 3.0f;
constexpr float kLightRadius = 9.0f;
constexpr float kLightFront = 1.2f;

constexpr UINT kQuadVertices = 6;
constexpr UINT kShardCount = 90;

// 空気の歪み。長さは画面の高さを 1 とする
constexpr float kOmenWarp = 0.022f;
constexpr float kBurstRing = 0.03f;
constexpr float kRingSpeed = 1.9f;
constexpr float kRingSec = 0.45f;
constexpr float kPassRing = 0.016f;

// 流れる光
constexpr int kStreakCount = 36;
constexpr float kStreakFar = 4.2f;
constexpr float kStreakSpeed = 0.45f;
constexpr float kStreakLength = 0.05f;
constexpr float kStreakTurn = 0.7f;
constexpr float kStreakFront = 3.0f;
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

/** @brief 0→1 を、少し行き過ぎてから戻す */
float EaseOutBack(float t)
{
	const float u = std::clamp(t, 0.0f, 1.0f) - 1.0f;
	return 1.0f + (kOvershoot + 1.0f) * u * u * u + kOvershoot * u * u;
}

/** @brief 画面の UV へ。カメラの後ろなら false */
bool ToScreenUv(const Matrix4x4& m, const Vector3& p, Vector2& uv)
{
	const float w = p.x * m.m[0][3] + p.y * m.m[1][3] + p.z * m.m[2][3] + m.m[3][3];
	if (w <= 0.1f)
	{
		return false;
	}
	const float x = p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0];
	const float y = p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1];
	uv = { x / w * 0.5f + 0.5f, 0.5f - y / w * 0.5f };
	return true;
}
/** @brief Object3d が描くのと同じカメラ。演出カメラに切り替わっても付いていく */
const KCE::Camera* FindCamera(const KCE::Object3dCommon* common)
{
	if (!common)
	{
		return nullptr;
	}
	KCE::CameraManager* manager = common->GetCameraManager();
	return manager ? manager->GetActiveCamera() : common->GetDefaultCamera();
}
} // namespace

SpaceRift::SpaceRift() = default;
SpaceRift::~SpaceRift() = default;

void SpaceRift::Initialize(KCE::Object3dCommon* common, KCE::LightManager* lights, RiftView view)
{
	common_ = common;
	lights_ = lights;
	view_ = view;
	previousView_ = view;
	viewBlend_ = 1.0f;
	visible_ = false;
	if (common_)
	{
		renderer_.Initialize(common_->GetDXCommon(), false);
		LoadPump::Tick();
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
	StopWarp();
	if (lights_)
	{
		lights_->RemovePointLight(kLightName);
		lights_ = nullptr;
	}
	postProcess_ = nullptr;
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
	passAge_ = -1.0f;
	pull_ = 1.0f;
	openX_ = 0.0f;
	openY_ = 0.0f;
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
	StopWarp();
	if (lights_)
	{
		lights_->SetPointLightIntensity(kLightName, 0.0f);
	}
}

void SpaceRift::SetView(RiftView view)
{
	if (view == view_)
	{
		return;
	}
	previousView_ = view_;
	view_ = view;
	viewBlend_ = visible_ ? 0.0f : 1.0f;
}

void SpaceRift::Pass()
{
	if (visible_)
	{
		passAge_ = 0.0f;
	}
}

bool SpaceRift::IsOpened() const
{
	return visible_ && !closing_ && age_ >= kOmenSec + kWideSec;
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
	viewBlend_ = (std::min)(viewBlend_ + dt / kViewSwapSec, 1.0f);
	if (passAge_ >= 0.0f)
	{
		passAge_ += dt;
		if (passAge_ > kPassSec)
		{
			passAge_ = -1.0f;
		}
	}
	if (closing_)
	{
		const float t = age_ / kCloseSec;
		if (t >= 1.0f)
		{
			Hide();
			return;
		}
		openX_ = 1.0f - Smooth(t / kCloseNarrowEnd);
		openY_ = 1.0f - Smooth((t - kCloseShortStart) / (1.0f - kCloseShortStart));
	}
	else
	{
		const float since = age_ - kOmenSec;
		openY_ = since < 0.0f ? 0.0f : Smooth(since / kTallSec);
		const float breath = since > kWideSec ? std::sin((since - kWideSec) * kTwoPi * kBreathHz) * kBreathDepth : 0.0f;
		openX_ = since < 0.0f ? 0.0f : EaseOutBack(since / kWideSec) + breath;
	}

	if (lights_)
	{
		const float since = closing_ ? 1.0f : age_ - kOmenSec;
		const float omen = since < 0.0f ? age_ / kOmenSec : 0.0f;
		const float burst = !closing_ && since >= 0.0f ? std::exp(-since * 7.0f) * kBurstLight : 0.0f;
		const float glow = std::clamp(openX_, 0.0f, 1.0f) * openY_;
		lights_->SetPointLightPosition(kLightName, GetCenter() + GetFront() * kLightFront);
		lights_->SetPointLightIntensity(kLightName, kLightIntensity * (glow * pull_ + omen * 0.6f) + burst);
	}
	UpdateWarp();
}

void SpaceRift::UpdateWarp()
{
	const KCE::Camera* camera = FindCamera(common_);
	if (!postProcess_ || !camera)
	{
		return;
	}
	const float since = age_ - kOmenSec;
	float lens = 0.0f;
	float ringRadius = 0.0f;
	float ring = 0.0f;
	if (!closing_ && since < 0.0f)
	{
		lens = kOmenWarp * Smooth(age_ / kOmenSec);
	}
	else if (!closing_ && since < kRingSec)
	{
		ringRadius = since * kRingSpeed;
		ring = kBurstRing * (1.0f - since / kRingSec);
	}
	else if (closing_)
	{
		lens = kOmenWarp * std::sin(std::clamp(age_ / kCloseSec, 0.0f, 1.0f) * kPi);
	}
	if (passAge_ >= 0.0f && passAge_ < kRingSec)
	{
		ringRadius = passAge_ * kRingSpeed;
		ring = kPassRing * (1.0f - passAge_ / kRingSec);
	}
	Vector2 center{};
	Vector2 top{};
	const Matrix4x4& viewProjection = camera->GetViewProjectionMatrix();
	if ((lens == 0.0f && ring == 0.0f)
		|| !ToScreenUv(viewProjection, GetCenter(), center)
		|| !ToScreenUv(viewProjection, GetCenter() + Vector3{ 0.0f, kHalfHeight, 0.0f }, top))
	{
		StopWarp();
		return;
	}
	const float radius = std::fabs(center.y - top.y);
	const float aspect = static_cast<float>(KCE::WinApp::kClientWidth) / static_cast<float>(KCE::WinApp::kClientHeight);
	postProcess_->SetSpaceWarp(center, radius, lens, ringRadius, ring, aspect);
	warping_ = true;
}

void SpaceRift::StopWarp()
{
	if (warping_ && postProcess_)
	{
		postProcess_->SetSpaceWarp({ 0.5f, 0.5f }, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
	}
	warping_ = false;
}

void SpaceRift::DrawSurfaces() const
{
	const KCE::Camera* camera = FindCamera(common_);
	if (!visible_ || !camera)
	{
		return;
	}
	const float since = age_ - kOmenSec;
	RiftRenderer::Constants c;
	c.viewProjection = camera->GetViewProjectionMatrix();
	c.center = GetCenter();
	c.time = time_;
	// 表から見て右。こうしないと景色が裏返る
	c.right = { -std::cos(yaw_), 0.0f, std::sin(yaw_) };
	c.front = GetFront();
	c.omen = !closing_ && since < 0.0f ? std::clamp(age_ / kOmenSec, 0.001f, 1.0f) : 0.0f;
	c.camera = camera->GetTranslate();
	c.openX = openX_;
	c.openY = openY_;
	// 閉じている間は、割れてから十分たったことにする
	c.burstAge = closing_ ? 100.0f + age_ : since;
	c.passAge = passAge_;
	c.gather = closing_ ? std::clamp(age_ / kCloseSec, 0.0f, 1.0f) : 0.0f;
	c.halfSize = { kHalfWidth, kHalfHeight };
	c.glow = pull_ > 1.0f ? 1.0f + (pull_ - 1.0f) * 0.2f : 1.0f;
	c.flow = inward_ ? 1.0f : -1.0f;
	c.viewBlend = viewBlend_;
	// 床の光 → 面 → 破片の順に重ねる
	c.mode = RiftRenderer::kModeFloor;
	renderer_.Draw(c, view_, previousView_, kQuadVertices);
	c.mode = RiftRenderer::kModeFace;
	renderer_.Draw(c, view_, previousView_, kQuadVertices);
	if (c.omen <= 0.0f)
	{
		c.mode = RiftRenderer::kModeShards;
		renderer_.Draw(c, view_, previousView_, 3, kShardCount);
	}
	common_->TransparentRenderingSetting();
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
	const float strength = openY_ * std::clamp(openX_, 0.0f, 1.0f);
	if (strength <= 0.0f)
	{
		return;
	}
	// 裂け目へ集まる（または吹き出す）短い光の粒。t は 0 が裂け目、1 が遠く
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
		const float fade = std::sin(cycle * kPi) * strength;
		const Vector4 color = { kStreakColor.x * fade, kStreakColor.y * fade, kStreakColor.z * fade, 1.0f };
		lines->DrawLine(pointAt(i, t), pointAt(i, (std::min)(t + kStreakLength * pull_, 1.0f)), color);
	}
}
