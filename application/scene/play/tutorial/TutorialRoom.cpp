#include "TutorialRoom.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "manager/graphics/LineManager.h"
#include "manager/scene/LightManager.h"
#include "math/Vector4.h"
#include "sequencer/editor/SequencerEditor.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;

// 真ん中のスポットライト
constexpr char kSpotName[] = "TutorialRoom_Spot";
constexpr float kSpotHeight = 11.0f;
constexpr float kSpotIntensity = 5.0f;
constexpr float kSpotDistance = 22.0f;
constexpr float kSpotDecay = 1.0f;
// 床の端まで届かせる。明かりの外に敵が立たないように
constexpr float kSpotHalfAngle = 48.0f * kDegToRad;
constexpr float kSpotFalloffAngle = 30.0f * kDegToRad;
constexpr Vector4 kSpotColor = { 0.82f, 0.93f, 1.0f, 1.0f };
constexpr float kBeamIntensity = 0.03f;
// カメラが光の筋の中にいるときの濃さと、外から中へ切り替わる幅（m）
constexpr float kBeamInsideScale = 0.25f;
constexpr float kBeamInsideBlend = 3.0f;

// 光の外でも、自機と敵の形が分かるだけの明かり。左右から色を変えて縁を出す
constexpr float kFillIntensity = 0.9f;
constexpr Vector4 kFillColor = { 0.55f, 0.7f, 1.0f, 1.0f };
constexpr Vector4 kAmbientColor = { 0.5f, 0.6f, 0.9f, 1.0f };
constexpr Vector3 kFillDirection = { 0.25f, -0.6f, 0.76f };
struct SideLight
{
	const char* name;
	// 明かりの中心からの向き（1 で kSideDistance）
	float x;
	float z;
	Vector4 color;
};
constexpr SideLight kSideLights[] = {
	{ "TutorialRoom_SideA", -1.1f, 1.1f, { 0.2f, 0.8f, 1.0f, 1.0f } },
	{ "TutorialRoom_SideB", 1.1f, 1.1f, { 0.55f, 0.4f, 1.0f, 1.0f } },
	{ "TutorialRoom_SideC", 1.1f, -1.1f, { 0.2f, 0.8f, 1.0f, 1.0f } },
	{ "TutorialRoom_SideD", -1.1f, -1.1f, { 0.55f, 0.4f, 1.0f, 1.0f } },
};
constexpr float kSideDistance = 9.0f;
constexpr float kCenterFollow = 2.5f;
constexpr float kSideHeight = 3.0f;
constexpr float kSideIntensity = 3.0f;
constexpr float kSideRadius = 20.0f;
// 敵を追う明かり。カメラ側の上から当てて、手前の面と縁を出す
constexpr char kSubjectName[] = "TutorialRoom_Subject";
constexpr Vector4 kSubjectColor = { 0.95f, 0.9f, 1.0f, 1.0f };
constexpr float kSubjectIntensity = 1.6f;
constexpr float kSubjectRadius = 7.0f;
constexpr float kSubjectHeight = 3.2f;
constexpr float kSubjectTowardView = 2.0f;
constexpr float kSubjectFollow = 10.0f;

// 床の線。真ん中ほど明るくて、外へ向かって闇に溶ける
constexpr float kGridSpacing = 1.5f;
constexpr float kGridLift = 0.01f;
constexpr Vector3 kGridColor = { 0.06f, 0.42f, 0.6f };
constexpr float kGridEdgeBrightness = 0.3f;
constexpr float kGridFadeRadius = 14.0f;
constexpr Vector3 kBorderColor = { 0.25f, 1.5f, 2.1f };

// 下に広がる、うっすら見える網
constexpr float kNetHeight = -9.0f;
constexpr float kNetSpacing = 9.0f;
constexpr int kNetCount = 6;
constexpr int kNetSegments = 12;
constexpr Vector3 kNetColor = { 0.05f, 0.27f, 0.45f };

// 部屋の外の夜の色
constexpr Vector3 kSkyColor = { 0.004f, 0.009f, 0.022f };

// 遠くの遺跡。戦闘の世界の設計図として、線だけで描く。敵より目立たない明るさにする
constexpr int kRuinCount = 18;
constexpr float kRuinNear = 3.0f;
constexpr float kRuinFar = 12.0f;
constexpr float kRuinBottom = -9.0f;
constexpr float kRuinTopLow = 1.0f;
constexpr float kRuinTopHigh = 7.0f;
constexpr float kRuinRadius = 1.1f;
constexpr int kRuinSides = 6;
constexpr float kRuinRing = 2.2f;
// 折れた上端のぎざぎざと、柱の下と上の張り出し
constexpr float kRuinJag = 1.8f;
constexpr float kRuinCapScale = 1.35f;
constexpr Vector3 kRuinColor = { 0.1f, 0.42f, 0.62f };
constexpr Vector3 kRuinFrontColor = { 0.3f, 0.2f, 0.62f };
// 何本おきに門にするか。2本の柱と、上の弓なり
constexpr int kGateEvery = 6;
constexpr float kGateHalfWidth = 3.4f;
constexpr float kGateTop = 4.0f;
constexpr int kGateSegments = 10;
// 浮いた石
constexpr int kSlabCount = 16;
constexpr float kSlabNear = 9.0f;
constexpr float kSlabFar = 18.0f;
constexpr float kSlabLow = -4.0f;
constexpr float kSlabHigh = 4.0f;
constexpr float kSlabMinSize = 0.6f;
constexpr float kSlabMaxSize = 2.0f;
constexpr float kSlabThickness = 0.35f;
constexpr float kSlabBob = 0.35f;
constexpr float kSlabBobSpeed = 0.7f;

// 遠くを流れるデータ
constexpr int kPacketCount = 90;
constexpr float kPacketNear = 15.0f;
constexpr float kPacketFar = 42.0f;
constexpr float kPacketTravel = 45.0f;
constexpr float kPacketLow = -8.0f;
constexpr float kPacketHigh = 13.0f;
constexpr float kPacketMinSpeed = 3.0f;
constexpr float kPacketMaxSpeed = 12.0f;
constexpr float kPacketMinLength = 0.5f;
constexpr float kPacketMaxLength = 2.6f;
constexpr int kPacketTailSegments = 4;
constexpr float kPacketBrightness = 1.5f;
constexpr Vector3 kPacketColors[] = { { 0.15f, 0.8f, 1.1f }, { 0.2f, 0.45f, 1.2f }, { 0.7f, 0.35f, 1.1f } };

/** @brief 番号から決まる 0〜1 のばらつき。毎フレーム同じ値になる */
float Hash01(int index, float salt)
{
	const float v = std::sin(static_cast<float>(index) * 12.9898f + salt * 78.233f) * 43758.547f;
	return v - std::floor(v);
}

Vector4 Scaled(const Vector3& color, float k)
{
	return { color.x * k, color.y * k, color.z * k, 1.0f };
}

KCE::BindingContext* GetAtmosphere()
{
	return KCE::SequencerEditor::HasInstance() ? &KCE::SequencerEditor::GetInstance()->GetPlayer().GetBindingContext() : nullptr;
}
} // namespace

void TutorialRoom::Initialize(KCE::LightManager* lights, float halfSize)
{
	lights_ = lights;
	halfSize_ = halfSize;
	time_ = 0.0f;
	if (!lights_)
	{
		return;
	}
	prevDirectional_ = lights_->GetDirectionalLight();
	KCE::DirectionalLight fill = prevDirectional_;
	fill.color = kFillColor;
	fill.direction = kFillDirection;
	fill.intensity = kFillIntensity;
	fill.ambient = kAmbientColor;
	lights_->SetDirectionalLight(fill);

	lights_->AddSpotLight(kSpotName);
	lights_->SetSpotLightPosition(kSpotName, { 0.0f, kSpotHeight, 0.0f });
	lights_->SetSpotLightDirection(kSpotName, { 0.0f, -1.0f, 0.0f });
	lights_->SetSpotLightColor(kSpotName, kSpotColor);
	lights_->SetSpotLightIntensity(kSpotName, kSpotIntensity);
	lights_->SetSpotLightDistance(kSpotName, kSpotDistance);
	lights_->SetSpotLightDecay(kSpotName, kSpotDecay);
	lights_->SetSpotLightCosAngle(kSpotName, std::cos(kSpotHalfAngle));
	lights_->SetSpotLightCosFalloffStart(kSpotName, std::cos(kSpotFalloffAngle));
	for (const SideLight& side : kSideLights)
	{
		lights_->AddPointLight(side.name);
		lights_->SetPointLightPosition(side.name, { side.x * kSideDistance, kSideHeight, side.z * kSideDistance });
		lights_->SetPointLightColor(side.name, side.color);
		lights_->SetPointLightIntensity(side.name, kSideIntensity);
		lights_->SetPointLightRadius(side.name, kSideRadius);
	}
	lights_->AddPointLight(kSubjectName);
	lights_->SetPointLightColor(kSubjectName, kSubjectColor);
	lights_->SetPointLightIntensity(kSubjectName, kSubjectIntensity);
	lights_->SetPointLightRadius(kSubjectName, kSubjectRadius);

	KCE::BindingContext* atmosphere = GetAtmosphere();
	if (KCE::FogRenderer* fog = atmosphere ? atmosphere->GetFogRenderer() : nullptr)
	{
		// 空だけを夜の色に塗る。床や敵には霧をかけない
		prevFog_ = fog->GetSettings();
		KCE::FogRenderer::Settings& s = fog->GetSettings();
		s.enabled = true;
		s.color = kSkyColor;
		s.density = 0.0f;
		s.skyAmount = 1.0f;
		s.maxOpacity = 1.0f;
	}
	if (KCE::BeamRenderer* beam = atmosphere ? atmosphere->GetBeamRenderer() : nullptr)
	{
		prevBeam_ = beam->GetSettings();
		beam->GetSettings().enabled = true;
		beam->GetSettings().intensity = kBeamIntensity;
		// 筋は床で止める。床の下まで突き抜けて見えないように
		beam->GetSettings().lengthScale = kSpotHeight / kSpotDistance;
		beam->SetBeamEnabled(kSpotName, true);
	}
}

void TutorialRoom::Finalize()
{
	if (!lights_)
	{
		return;
	}
	lights_->SetDirectionalLight(prevDirectional_);
	lights_->RemoveSpotLight(kSpotName);
	for (const SideLight& side : kSideLights)
	{
		lights_->RemovePointLight(side.name);
	}
	lights_->RemovePointLight(kSubjectName);
	KCE::BindingContext* atmosphere = GetAtmosphere();
	if (KCE::FogRenderer* fog = atmosphere ? atmosphere->GetFogRenderer() : nullptr)
	{
		fog->GetSettings() = prevFog_;
	}
	if (KCE::BeamRenderer* beam = atmosphere ? atmosphere->GetBeamRenderer() : nullptr)
	{
		beam->SetBeamEnabled(kSpotName, false);
		beam->GetSettings() = prevBeam_;
	}
	lights_ = nullptr;
}

void TutorialRoom::Update(float dt, const Vector3& viewPosition, const Vector3& player, const Vector3& subject)
{
	time_ += dt;
	subject_ += (subject - subject_) * (1.0f - std::exp(-kSubjectFollow * dt));
	const Vector3 middle = (player + subject) * 0.5f;
	center_ += (Vector3{ middle.x, 0.0f, middle.z } - center_) * (1.0f - std::exp(-kCenterFollow * dt));
	if (lights_)
	{
		lights_->SetSpotLightPosition(kSpotName, { center_.x, kSpotHeight, center_.z });
		for (const SideLight& side : kSideLights)
		{
			lights_->SetPointLightPosition(side.name, { center_.x + side.x * kSideDistance, kSideHeight, center_.z + side.z * kSideDistance });
		}
		const Vector3 toView = { viewPosition.x - subject_.x, 0.0f, viewPosition.z - subject_.z };
		const float length = toView.Length();
		const float side = length > 0.0f ? kSubjectTowardView / length : 0.0f;
		lights_->SetPointLightPosition(kSubjectName, { subject_.x + toView.x * side, kSubjectHeight, subject_.z + toView.z * side });
	}
	KCE::BindingContext* atmosphere = GetAtmosphere();
	if (KCE::BeamRenderer* beam = atmosphere ? atmosphere->GetBeamRenderer() : nullptr)
	{
		const float radius = (kSpotHeight - viewPosition.y) * std::tan(kSpotHalfAngle);
		const float away = std::hypot(viewPosition.x - center_.x, viewPosition.z - center_.z) - radius;
		beam->SetBeamScale(kSpotName, std::clamp(away / kBeamInsideBlend, kBeamInsideScale, 1.0f));
	}
}

void TutorialRoom::DrawLines() const
{
	DrawFloor();
	DrawFarNet();
	DrawRuins();
	DrawPackets();
}

void TutorialRoom::DrawFloor() const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const int count = static_cast<int>(std::floor(halfSize_ / kGridSpacing));
	const auto colorAt = [this](float x, float z)
	{
		const float rate = std::clamp(std::hypot(x - center_.x, z - center_.z) / kGridFadeRadius, 0.0f, 1.0f);
		return Scaled(kGridColor, 1.0f + (kGridEdgeBrightness - 1.0f) * rate);
	};
	for (int i = -count; i <= count; ++i)
	{
		const float v = static_cast<float>(i) * kGridSpacing;
		for (int k = -count; k < count; ++k)
		{
			const float a = static_cast<float>(k) * kGridSpacing;
			const float middle = a + kGridSpacing * 0.5f;
			lines->DrawLine({ a, kGridLift, v }, { a + kGridSpacing, kGridLift, v }, colorAt(middle, v));
			lines->DrawLine({ v, kGridLift, a }, { v, kGridLift, a + kGridSpacing }, colorAt(v, middle));
		}
	}
	// 床の端。ここから先は行けない、と分かるだけの明るさ
	const Vector3 corners[] = { { -halfSize_, kGridLift, -halfSize_ }, { halfSize_, kGridLift, -halfSize_ }, { halfSize_, kGridLift, halfSize_ }, { -halfSize_, kGridLift, halfSize_ } };
	for (size_t i = 0; i < std::size(corners); ++i)
	{
		lines->DrawLine(corners[i], corners[(i + 1) % std::size(corners)], Scaled(kBorderColor, 1.0f));
	}
}

void TutorialRoom::DrawFarNet() const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float reach = kNetSpacing * static_cast<float>(kNetCount);
	const float length = reach * 2.0f / static_cast<float>(kNetSegments);
	for (int i = -kNetCount; i <= kNetCount; ++i)
	{
		const float v = static_cast<float>(i) * kNetSpacing;
		for (int k = 0; k < kNetSegments; ++k)
		{
			const float a = -reach + length * static_cast<float>(k);
			const float middle = a + length * 0.5f;
			// 遠いほど闇に溶ける
			const float fade = 1.0f - std::sqrt(v * v + middle * middle) / reach;
			if (fade > 0.0f)
			{
				lines->DrawLine({ a, kNetHeight, v }, { a + length, kNetHeight, v }, Scaled(kNetColor, fade));
				lines->DrawLine({ v, kNetHeight, a }, { v, kNetHeight, a + length }, Scaled(kNetColor, fade));
			}
		}
	}
}

void TutorialRoom::DrawRuins() const
{
	constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	// 折れた柱。下ほど闇に溶ける
	const auto column = [&](const Vector3& at, float top, float jag, int seed, const Vector3& color)
	{
		const auto corner = [&](int k, float y, float scale)
		{
			const float a = kTwoPi * static_cast<float>(k % kRuinSides) / static_cast<float>(kRuinSides);
			return Vector3{ at.x + std::cos(a) * kRuinRadius * scale, y, at.z + std::sin(a) * kRuinRadius * scale };
		};
		const auto topAt = [&](int k) { return top - jag * Hash01(seed * kRuinSides + k % kRuinSides, 11.0f); };
		const auto shade = [&](float y) { return Scaled(color, std::clamp((y - kRuinBottom) / (top - kRuinBottom), 0.0f, 1.0f)); };
		for (int k = 0; k < kRuinSides; ++k)
		{
			for (float y = kRuinBottom; y < topAt(k); y += kRuinRing)
			{
				const float next = (std::min)(y + kRuinRing, topAt(k));
				lines->DrawLine(corner(k, y, 1.0f), corner(k, next, 1.0f), shade(next));
				if (y + kRuinRing < (std::min)(topAt(k), topAt(k + 1)))
				{
					lines->DrawLine(corner(k, next, 1.0f), corner(k + 1, next, 1.0f), shade(next));
				}
			}
			lines->DrawLine(corner(k, topAt(k), 1.0f), corner(k + 1, topAt(k + 1), 1.0f), shade(top));
		}
		if (jag <= 0.0f)
		{
			for (int k = 0; k < kRuinSides; ++k)
			{
				lines->DrawLine(corner(k, top, kRuinCapScale), corner(k + 1, top, kRuinCapScale), shade(top));
			}
		}
	};
	for (int i = 0; i < kRuinCount; ++i)
	{
		const float angle = kTwoPi * (static_cast<float>(i) + 0.5f * Hash01(i, 21.0f)) / static_cast<float>(kRuinCount);
		const float away = halfSize_ + kRuinNear + (kRuinFar - kRuinNear) * Hash01(i, 22.0f);
		const Vector3 at = { std::cos(angle) * away, 0.0f, std::sin(angle) * away };
		const Vector3& color = i % 3 == 0 ? kRuinFrontColor : kRuinColor;
		if (i % kGateEvery != 0)
		{
			column(at, kRuinTopLow + (kRuinTopHigh - kRuinTopLow) * Hash01(i, 23.0f), kRuinJag, i, color);
			continue;
		}
		const Vector3 side = { -std::sin(angle) * kGateHalfWidth, 0.0f, std::cos(angle) * kGateHalfWidth };
		column(at + side, kGateTop, 0.0f, i, color);
		column(at - side, kGateTop, 0.0f, i, color);
		for (const float scale : { 1.0f, kRuinCapScale })
		{
			Vector3 from = at + side * scale + Vector3{ 0.0f, kGateTop, 0.0f };
			for (int k = 1; k <= kGateSegments; ++k)
			{
				const float a = std::numbers::pi_v<float> * static_cast<float>(k) / static_cast<float>(kGateSegments);
				const Vector3 to = at + side * (std::cos(a) * scale) + Vector3{ 0.0f, kGateTop + std::sin(a) * kGateHalfWidth * scale, 0.0f };
				lines->DrawLine(from, to, Scaled(color, 1.0f));
				from = to;
			}
		}
	}
	// 浮いた石の板。ゆっくり上下する
	for (int i = 0; i < kSlabCount; ++i)
	{
		const float angle = kTwoPi * (static_cast<float>(i) + Hash01(i, 31.0f)) / static_cast<float>(kSlabCount);
		const float away = halfSize_ + kSlabNear + (kSlabFar - kSlabNear) * Hash01(i, 32.0f);
		const float y = kSlabLow + (kSlabHigh - kSlabLow) * Hash01(i, 33.0f) + kSlabBob * std::sin(time_ * kSlabBobSpeed + static_cast<float>(i));
		const float size = kSlabMinSize + (kSlabMaxSize - kSlabMinSize) * Hash01(i, 34.0f);
		const float turn = kTwoPi * Hash01(i, 35.0f);
		const auto corner = [&](int k, float height)
		{
			const float a = turn + kTwoPi * 0.25f * static_cast<float>(k);
			return Vector3{ std::cos(angle) * away + std::cos(a) * size, y + height, std::sin(angle) * away + std::sin(a) * size };
		};
		for (int k = 0; k < 4; ++k)
		{
			lines->DrawLine(corner(k, 0.0f), corner(k + 1, 0.0f), Scaled(kRuinColor, 1.0f));
			lines->DrawLine(corner(k, -kSlabThickness), corner(k + 1, -kSlabThickness), Scaled(kRuinColor, 0.5f));
			lines->DrawLine(corner(k, 0.0f), corner(k, -kSlabThickness), Scaled(kRuinColor, 0.5f));
		}
	}
}

void TutorialRoom::DrawPackets() const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	for (int i = 0; i < kPacketCount; ++i)
	{
		// 4方向のどこかを、まっすぐ横切る
		const float side = Hash01(i, 1.0f) < 0.5f ? -1.0f : 1.0f;
		const bool alongX = Hash01(i, 2.0f) < 0.5f;
		const float away = side * (kPacketNear + (kPacketFar - kPacketNear) * Hash01(i, 3.0f));
		const float height = kPacketLow + (kPacketHigh - kPacketLow) * Hash01(i, 4.0f);
		const float speed = kPacketMinSpeed + (kPacketMaxSpeed - kPacketMinSpeed) * Hash01(i, 5.0f);
		const float length = kPacketMinLength + (kPacketMaxLength - kPacketMinLength) * Hash01(i, 6.0f);
		const float heading = Hash01(i, 7.0f) < 0.5f ? -1.0f : 1.0f;
		const float cycle = std::fmod(Hash01(i, 8.0f) + time_ * speed / (kPacketTravel * 2.0f), 1.0f);
		const float head = heading * (cycle * 2.0f - 1.0f) * kPacketTravel;
		// 端で急に消えないように、出入りは薄くする
		const float fade = std::sin(cycle * std::numbers::pi_v<float>) * kPacketBrightness;
		const Vector3& color = kPacketColors[i % static_cast<int>(std::size(kPacketColors))];
		const float step = heading * length / static_cast<float>(kPacketTailSegments);
		for (int k = 0; k < kPacketTailSegments; ++k)
		{
			const float a = head - step * static_cast<float>(k);
			const float b = a - step;
			const float tail = 1.0f - static_cast<float>(k) / static_cast<float>(kPacketTailSegments);
			const Vector3 from = alongX ? Vector3{ a, height, away } : Vector3{ away, height, a };
			const Vector3 to = alongX ? Vector3{ b, height, away } : Vector3{ away, height, b };
			lines->DrawLine(from, to, Scaled(color, fade * tail * tail));
		}
	}
}
