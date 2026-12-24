#include "AttackCue.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>

#include "base/Camera.h"
#include "effects/particle/ParticleManager.h"
#include "gameobject/base/GameObject.h"
#include "engine/base/PathManager.h"
#include "manager/graphics/LineManager.h"
#include "math/Vector4.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
// 床の線を浮かせる高さ（m）。床と重なってちらつくのを防ぐ
constexpr float kFillLift = 0.03f;
constexpr float kOutlineLift = 0.05f;
// 円を折れ線にする分割数
constexpr int kCircleSegments = 32;
// 輪の同心円の数（太さはこれを並べて出す）
constexpr int kRingLayers = 3;
// パーティクル定義の置き場（application/Resources からの相対）と拡張子
constexpr char kParticleDirectory[] = "json/arena/effects/";
constexpr char kParticleExtension[] = ".json";
// 初めて使うときに先に作っておくエフェクトの数
constexpr size_t kParticleWarmupCount = 4;
// 合図の終わりの透明度（始めは 1）
constexpr float kSignalEndAlpha = 0.25f;
// 体の発光に、攻撃の種類の色をどれだけ混ぜるか
constexpr float kBodyGlowKindMix = 0.75f;
// 三角の枠（頂点が上）。markSize に対する割合で、中心が 0。底辺の半分の幅、頂点と底辺の高さ
constexpr float kTriHalfWidth = 0.85f;
constexpr float kTriTop = 0.8f;
constexpr float kTriBottom = -0.62f;
// 枠を太く見せる重ね枚数と、その縮み幅。内側のシアンの縁の大きさ
constexpr int kFrameLayers = 3;
constexpr float kFrameLayerStep = 0.04f;
constexpr float kTriRimScale = 0.82f;
// 「！」の棒の下端と上端、点の位置。markSize に対する割合（中心が 0）
constexpr float kBarBottomRatio = -0.18f;
constexpr float kBarTopRatio = 0.42f;
constexpr float kDotRatio = -0.4f;
constexpr float kDotHalfRatio = 0.06f;
// 棒の線を並べる本数
constexpr int kBarLines = 3;
// 輪が縮み切る手前から、色が白に寄る
constexpr float kRingWhiteStart = 0.5f;
// 輪の透明度の下限（遠いとき）
constexpr float kRingMinAlpha = 0.35f;
// 塗りの透明度の、予兆の始めの割合
constexpr float kFillStartRatio = 0.5f;
// 塗りの線の間隔の下限（m）。線が増えすぎないように
constexpr float kMinHatchSpacing = 0.05f;
// 数値がほぼ 0 とみなす値
constexpr float kEpsilon = 1e-4f;

Vector4 Color(const Vector3& rgb, float alpha)
{
	return { rgb.x, rgb.y, rgb.z, alpha };
}

Vector3 Lerp3(const Vector3& a, const Vector3& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

// 床の水平な円
void DrawFloorCircle(const Vector3& center, float radius, float lift, const Vector4& color)
{
	if (radius <= kEpsilon)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float step = kTwoPi / static_cast<float>(kCircleSegments);
	for (int i = 0; i < kCircleSegments; ++i)
	{
		const float a0 = step * static_cast<float>(i);
		const float a1 = step * static_cast<float>(i + 1);
		lines->DrawLine({ center.x + std::cos(a0) * radius, lift, center.z + std::sin(a0) * radius },
			{ center.x + std::cos(a1) * radius, lift, center.z + std::sin(a1) * radius }, color);
	}
}
} // namespace

AttackCueTuning::AttackCueTuning()
{
	Register("enabled", &enabled);
	Register("signalEnabled", &signalEnabled);
	Register("ringEnabled", &ringEnabled);
	Register("areaEnabled", &areaEnabled);
	Register("signalSec", &signalSec);
	Register("markHeight", &markHeight);
	Register("markSize", &markSize);
	Register("markThickness", &markThickness);
	Register("bodyGlowEnabled", &bodyGlowEnabled);
	Register("bodyGlowSec", &bodyGlowSec);
	Register("bodyGlowStrength", &bodyGlowStrength);
	Register("bodyGlowColor", &bodyGlowColor);
	Register("glowEnabled", &glowEnabled);
	Register("glowParticle", &glowParticle);
	Register("glowHeight", &glowHeight);
	Register("frameColor", &frameColor);
	Register("markColor", &markColor);
	Register("accentColor", &accentColor);
	Register("dangerColor", &dangerColor);
	Register("parryColor", &parryColor);
	Register("glowParticleParry", &glowParticleParry);
	Register("ringSec", &ringSec);
	Register("ringStartExtra", &ringStartExtra);
	Register("ringThickness", &ringThickness);
	Register("areaHatchSpacing", &areaHatchSpacing);
	Register("areaFillAlpha", &areaFillAlpha);
	Register("areaOutlineAlpha", &areaOutlineAlpha);
}

void AttackCue::ApplyBodyGlow(KCE::GameObject* object, float timeToHit, bool parryable) const
{
	if (!object || !tuning_.enabled || !tuning_.bodyGlowEnabled || timeToHit <= 0.0f || timeToHit > leadSec_)
	{
		return;
	}
	// 窓の始まりで最大、bodyGlowSec かけて戻る
	const float u = std::clamp((leadSec_ - timeToHit) / (std::max)(tuning_.bodyGlowSec, kEpsilon), 0.0f, 1.0f);
	const float mix = tuning_.bodyGlowStrength * (1.0f - u);
	if (mix <= 0.0f)
	{
		return;
	}
	const Vector4 base = object->GetColor();
	// 白へ寄せつつ、種類の色を残す
	const Vector3 glow = Lerp3(tuning_.bodyGlowColor, KindColor(parryable), kBodyGlowKindMix);
	object->SetColor({ base.x + (glow.x - base.x) * mix, base.y + (glow.y - base.y) * mix, base.z + (glow.z - base.z) * mix, base.w });
}

void AttackCue::DrawSignal(const void* owner, const Vector3& markBase, const Vector3& ringCenter, float ringEndRadius, float timeToHit, bool parryable) const
{
	if (!tuning_.enabled || timeToHit <= 0.0f)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();

	// 縮む輪。当たる瞬間に、打撃の位置（ringEndRadius）へ縮み切る
	if (tuning_.ringEnabled && timeToHit <= tuning_.ringSec)
	{
		const float k = std::clamp(timeToHit / (std::max)(tuning_.ringSec, kEpsilon), 0.0f, 1.0f);
		const float radius = ringEndRadius + tuning_.ringStartExtra * k;
		// 縮み切るほど濃く、白に寄る
		const float alpha = 1.0f - (1.0f - kRingMinAlpha) * k;
		const float white = std::clamp((kRingWhiteStart - k) / kRingWhiteStart, 0.0f, 1.0f);
		const Vector3 rgb = Lerp3(KindColor(parryable), tuning_.markColor, white);
		for (int i = 0; i < kRingLayers; ++i)
		{
			const float offset = (static_cast<float>(i) - static_cast<float>(kRingLayers - 1) * 0.5f) * tuning_.ringThickness / static_cast<float>(kRingLayers - 1);
			DrawFloorCircle(ringCenter, radius + offset, kOutlineLift, Color(rgb, alpha));
		}
	}

	// 窓の前に戻ったら、光を出し済みの目印を外す（次の窓でまた出すため）
	if (timeToHit > leadSec_)
	{
		for (const void*& key : fired_)
		{
			if (key == owner)
			{
				key = nullptr;
			}
		}
		return;
	}

	// 光（パーティクル）。窓の始まりに、敵ごとに1回だけ
	const std::string& particle = parryable ? tuning_.glowParticleParry : tuning_.glowParticle;
	if (tuning_.glowEnabled && !particle.empty() && owner)
	{
		const void** freeSlot = nullptr;
		bool already = false;
		for (const void*& key : fired_)
		{
			if (key == owner)
			{
				already = true;
				break;
			}
			if (!key && !freeSlot)
			{
				freeSlot = &key;
			}
		}
		if (!already && freeSlot)
		{
			*freeSlot = owner;
			KCE::ParticleManager& particles = *KCE::ParticleManager::GetInstance();
			if (!particles.HasEffectDefinition(particle))
			{
				const std::filesystem::path file = KCE::PathManager::ResolveApplicationResource(std::string(kParticleDirectory) + particle + kParticleExtension);
				std::error_code error;
				if (std::filesystem::exists(file, error))
				{
					particles.LoadEffectDefinition(particle, file.string());
					particles.Warmup(particle, kParticleWarmupCount);
				}
			}
			if (particles.HasEffectDefinition(particle))
			{
				particles.Play(particle, { markBase.x, markBase.y + tuning_.glowHeight, markBase.z });
			}
		}
	}

	// 「！」は、窓の始まり（leadSec_）から signalSec のあいだだけ
	if (!tuning_.signalEnabled || timeToHit < leadSec_ - tuning_.signalSec)
	{
		return;
	}
	const float u = std::clamp((leadSec_ - timeToHit) / (std::max)(tuning_.signalSec, kEpsilon), 0.0f, 1.0f);
	const float alpha = 1.0f - (1.0f - kSignalEndAlpha) * u;

	// 画面に向いた右と上。カメラが無ければワールドの X と Y
	Vector3 right = { 1.0f, 0.0f, 0.0f };
	Vector3 up = { 0.0f, 1.0f, 0.0f };
	if (camera_)
	{
		const auto& world = camera_->GetWorldMatrix();
		right = { world.m[0][0], world.m[0][1], world.m[0][2] };
		up = { world.m[1][0], world.m[1][1], world.m[1][2] };
	}
	const Vector3 center = { markBase.x, markBase.y + tuning_.markHeight, markBase.z };
	const auto at = [&](float x, float y)
	{
		return Vector3{ center.x + right.x * x + up.x * y, center.y + right.y * x + up.y * y, center.z + right.z * x + up.z * y };
	};

	// 三角の枠（濃紺）。外側を太く、内側にシアンの細い縁。頂点が上
	const float size = tuning_.markSize;
	const float halfW = size * kTriHalfWidth;
	const float topY = size * kTriTop;
	const float botY = size * kTriBottom;
	// 色が見分けにくくても分かるように、青はひし形、赤は三角
	const auto triangle = [&](float scale, const Vector4& color)
	{
		const Vector3 p0 = at(0.0f, topY * scale);
		if (parryable)
		{
			const Vector3 right1 = at(halfW * scale, 0.0f);
			const Vector3 bottom1 = at(0.0f, -topY * scale);
			const Vector3 left1 = at(-halfW * scale, 0.0f);
			lines->DrawLine(p0, right1, color);
			lines->DrawLine(right1, bottom1, color);
			lines->DrawLine(bottom1, left1, color);
			lines->DrawLine(left1, p0, color);
			return;
		}
		const Vector3 p1 = at(halfW * scale, botY * scale);
		const Vector3 p2 = at(-halfW * scale, botY * scale);
		lines->DrawLine(p0, p1, color);
		lines->DrawLine(p1, p2, color);
		lines->DrawLine(p2, p0, color);
	};
	for (int i = 0; i < kFrameLayers; ++i)
	{
		triangle(1.0f - kFrameLayerStep * static_cast<float>(i), Color(tuning_.frameColor, alpha));
	}
	triangle(kTriRimScale, Color(KindColor(parryable), alpha));

	// 三角の中の「！」。棒は線を並べて太くする
	const float bottom = size * kBarBottomRatio;
	const float top = size * kBarTopRatio;
	const Vector4 mark = Color(tuning_.markColor, alpha);
	for (int i = 0; i < kBarLines; ++i)
	{
		const float x = (static_cast<float>(i) - static_cast<float>(kBarLines - 1) * 0.5f) * tuning_.markThickness / static_cast<float>(kBarLines - 1);
		lines->DrawLine(at(x, bottom), at(x, top), mark);
	}
	const float dotY = size * kDotRatio;
	const float dotHalf = size * kDotHalfRatio;
	lines->DrawLine(at(-dotHalf, dotY), at(dotHalf, dotY), mark);
	lines->DrawLine(at(0.0f, dotY - dotHalf), at(0.0f, dotY + dotHalf), mark);
	lines->DrawLine(at(-dotHalf, dotY - dotHalf), at(dotHalf, dotY + dotHalf), mark);
	lines->DrawLine(at(-dotHalf, dotY + dotHalf), at(dotHalf, dotY - dotHalf), mark);
}

void AttackCue::DrawCircleArea(const Vector3& center, float radius, float progress, bool parryable) const
{
	if (!IsAreaVisible() || radius <= kEpsilon)
	{
		return;
	}
	const float t = std::clamp(progress, 0.0f, 1.0f);
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	DrawFloorCircle(center, radius, kOutlineLift, Color(KindColor(parryable), tuning_.areaOutlineAlpha));

	// 中心から外へ、弦（横線）を並べて塗る
	const float fillRadius = radius * t;
	const float spacing = (std::max)(tuning_.areaHatchSpacing, kMinHatchSpacing);
	const Vector4 fill = Color(KindColor(parryable), tuning_.areaFillAlpha * (kFillStartRatio + (1.0f - kFillStartRatio) * t));
	for (float z = -fillRadius; z <= fillRadius; z += spacing)
	{
		const float halfX = std::sqrt((std::max)(fillRadius * fillRadius - z * z, 0.0f));
		lines->DrawLine({ center.x - halfX, kFillLift, center.z + z }, { center.x + halfX, kFillLift, center.z + z }, fill);
	}
}

void AttackCue::DrawLaneArea(const Vector3& start, const Vector3& direction, float length, float halfWidth, float progress, bool parryable) const
{
	if (!IsAreaVisible() || length <= kEpsilon || halfWidth <= kEpsilon)
	{
		return;
	}
	const float t = std::clamp(progress, 0.0f, 1.0f);
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const Vector3 side = { direction.z * halfWidth, 0.0f, -direction.x * halfWidth };
	const auto at = [&](float along, float sideSign, float lift)
	{
		return Vector3{ start.x + direction.x * along + side.x * sideSign, lift, start.z + direction.z * along + side.z * sideSign };
	};

	// 外周
	const Vector4 outline = Color(KindColor(parryable), tuning_.areaOutlineAlpha);
	lines->DrawLine(at(0.0f, -1.0f, kOutlineLift), at(length, -1.0f, kOutlineLift), outline);
	lines->DrawLine(at(0.0f, 1.0f, kOutlineLift), at(length, 1.0f, kOutlineLift), outline);
	lines->DrawLine(at(length, -1.0f, kOutlineLift), at(length, 1.0f, kOutlineLift), outline);
	lines->DrawLine(at(0.0f, -1.0f, kOutlineLift), at(0.0f, 1.0f, kOutlineLift), outline);

	// 始点から、横線を並べて塗る
	const float spacing = (std::max)(tuning_.areaHatchSpacing, kMinHatchSpacing);
	const Vector4 fill = Color(KindColor(parryable), tuning_.areaFillAlpha * (kFillStartRatio + (1.0f - kFillStartRatio) * t));
	const float fillLength = length * t;
	for (float along = 0.0f; along <= fillLength; along += spacing)
	{
		lines->DrawLine(at(along, -1.0f, kFillLift), at(along, 1.0f, kFillLift), fill);
	}
}
