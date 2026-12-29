#include "ClearShow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "base/Camera.h"
#include "manager/graphics/LineManager.h"

using KCE::Vector3;
using KCE::Vector4;

namespace
{
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTwoPi = kPi * 2.0f;
// 自機がステージの中心からこれより離れていたら、中心のほうを向いて撮る（m）
constexpr float kEdgeRadius = 8.0f;
// 自機を正面から少し斜めに向ける角度（ラジアン）
constexpr float kFaceTurn = 0.3f;

// カメラの区切りの秒。寄り → 溜め → 放つ → 引ききる → 止め → 二人のそばへ戻りきる
constexpr float kPushEndSec = 3.1f;
constexpr float kPullStartSec = 4.2f;
constexpr float kPullEndSec = 5.6f;
constexpr float kHoldEndSec = 7.4f;
constexpr float kReturnEndSec = 9.4f;
// 寄り。自機からの後ろ・右・高さ（m）と画角（ラジアン）
constexpr Vector3 kNearStart = { 1.0f, 1.55f, 3.8f };
constexpr Vector3 kNearPush = { 0.55f, 1.3f, 3.0f };
constexpr float kNearStartFov = 0.82f;
constexpr float kNearPushFov = 0.74f;
constexpr float kInhaleFov = 0.70f;
constexpr float kNearTargetHeight = 1.35f;
// 放つ時はお供が浮いて膨らむ。頭が切れないように、見る点を上げる量（m）
constexpr float kReleaseTargetLift = 0.3f;
// 寄りで見る点を、自機からお供の側へ寄せる量（m。カメラの右がマイナス）
constexpr float kNearTargetSide = -0.35f;
// 全景。ステージの中心からの後ろと高さ、見る点の奥行きと高さ（m）
constexpr float kWideBack = 58.0f;
constexpr float kWideHeight = 27.0f;
constexpr float kWideDriftBack = 54.0f;
constexpr float kWideDriftHeight = 25.0f;
constexpr float kWideTargetForward = 8.0f;
constexpr float kWideTargetHeight = 1.0f;
constexpr float kWideFov = 1.0f;
// 締め。戻った花畑を背に、二人の顔が見える位置へ寄る
// 結果の板が画面の左を覆うので、二人は右寄りに置く。高さは花に体が隠れないぶん
constexpr Vector3 kEndOffset = { 1.2f, 2.2f, 4.4f };
constexpr float kEndTargetSide = -1.8f;
constexpr float kEndTargetHeight = 1.1f;
constexpr float kEndFov = 0.85f;

// お供の光。吸っている間の脈の速さ（回/秒）と伸び、放つ前の縮んだ光、放った瞬間の光、残る光
constexpr float kPulseRate = 1.5f;
constexpr float kPulseAccel = 0.45f;
constexpr float kPulseGain = 0.45f;
constexpr float kHoldGlow = 0.65f;
constexpr float kBurstGlow = 1.4f;
constexpr float kRestGlow = 0.3f;
constexpr float kBurstFadeSec = 1.4f;

// 吸い込まれる暗さの筋
constexpr int kStreakCount = 56;
constexpr float kStreakRadiusMin = 4.0f;
constexpr float kStreakRadiusMax = 11.0f;
constexpr float kStreakRate = 0.9f;
constexpr float kStreakLength = 0.13f;
constexpr float kStreakSwirl = 2.2f;
constexpr Vector3 kDarkColor = { 1.3f, 0.25f, 2.2f };
constexpr Vector3 kLightColor = { 1.0f, 3.2f, 2.6f };
constexpr Vector3 kWhiteColor = { 3.6f, 4.2f, 4.0f };
// 床を内へ縮む暗い輪の本数と始まりの半径
constexpr int kInRingCount = 3;
constexpr float kInRingRadius = 10.0f;
constexpr int kRingSegments = 64;
// 放った光の柱。高さと太さ（m）、束ねる本数、消えるまでの秒
constexpr float kPillarHeight = 40.0f;
constexpr float kPillarRadius = 0.45f;
constexpr int kPillarLines = 28;
constexpr float kPillarSec = 2.6f;
// お供から広がる輪。本数、間隔（秒）、広がる速さ（m/s）、消えるまでの秒
constexpr int kBurstRingCount = 3;
constexpr float kBurstRingGapSec = 0.14f;
constexpr float kBurstRingSpeed = 16.0f;
constexpr float kBurstRingSec = 0.9f;
// 線は半透明にできないので、色を落としきると黒い線になる。明るさはここで止めて、残りがわずかになったら描かない
constexpr float kLineMinLight = 0.45f;
constexpr float kLineEndLeft = 0.08f;

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

float Range(float sec, float from, float to)
{
	return std::clamp((sec - from) / (to - from), 0.0f, 1.0f);
}

Vector3 Mix(const Vector3& a, const Vector3& b, float t)
{
	return a + (b - a) * t;
}

Vector4 Color(const Vector3& c, float k)
{
	return { c.x * k, c.y * k, c.z * k, 1.0f };
}

void Circle(const Vector3& center, const Vector3& axisX, const Vector3& axisY, float radius, const Vector4& color)
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	Vector3 from = center + axisX * radius;
	for (int i = 1; i <= kRingSegments; ++i)
	{
		const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kRingSegments);
		const Vector3 to = center + axisX * (std::cos(a) * radius) + axisY * (std::sin(a) * radius);
		lines->DrawLine(from, to, color);
		from = to;
	}
}
} // namespace

float ClearShow::ChooseViewYaw(const Vector3& playerPosition)
{
	const float distance = std::sqrt(playerPosition.x * playerPosition.x + playerPosition.z * playerPosition.z);
	if (distance <= kEdgeRadius)
	{
		return 0.0f;
	}
	// 中心のほうを向く。ただし手前（-Z）は向かない。引いたカメラが奥の大樹に入るため
	const float x = -playerPosition.x / distance;
	const float z = -playerPosition.z / distance;
	if (z >= 0.0f)
	{
		return std::atan2(x, z);
	}
	return x >= 0.0f ? kPi * 0.5f : -kPi * 0.5f;
}

void ClearShow::Start(const Vector3& playerPosition, float viewYaw)
{
	player_ = { playerPosition.x, 0.0f, playerPosition.z };
	viewYaw_ = viewYaw;
	forward_ = { std::sin(viewYaw), 0.0f, std::cos(viewYaw) };
	right_ = { std::cos(viewYaw), 0.0f, -std::sin(viewYaw) };
}

float ClearShow::GetPlayerYaw() const
{
	return viewYaw_ + kPi + kFaceTurn;
}

float ClearShow::GetAbsorb(float sec)
{
	return Range(sec, kAbsorbStartSec, kAbsorbEndSec);
}

float ClearShow::GetRestore(float sec)
{
	return Range(sec, kReleaseSec, kRestoredSec);
}

float ClearShow::GetGlow(float sec)
{
	if (sec >= kReleaseSec)
	{
		const float fade = Smooth(Range(sec, kReleaseSec, kReleaseSec + kBurstFadeSec));
		return kBurstGlow + (kRestGlow - kBurstGlow) * fade;
	}
	const float absorb = GetAbsorb(sec);
	// だんだん速く脈打つ
	const float beat = (std::max)(0.0f, std::sin(kTwoPi * (kPulseRate * sec + kPulseAccel * sec * sec)));
	const float taking = absorb * absorb + kPulseGain * beat * beat * beat * beat * (absorb > 0.0f ? 1.0f : 0.0f);
	// 吸いきったら、ぎゅっと縮んで静かになる
	const float calm = Smooth(Range(sec, kAbsorbEndSec, kAbsorbEndSec + 0.25f));
	return taking + (kHoldGlow - taking) * calm;
}

void ClearShow::ApplyCamera(float sec, KCE::Camera& camera) const
{
	const auto closeUp = [this](const Vector3& offset, float fov)
	{
		return Pose{ player_ + right_ * offset.x + Vector3{ 0.0f, offset.y, 0.0f } - forward_ * offset.z,
			player_ + right_ * kNearTargetSide + Vector3{ 0.0f, kNearTargetHeight, 0.0f }, fov };
	};
	Pose release = closeUp(kNearPush, kInhaleFov);
	release.target.y += kReleaseTargetLift;
	const auto wide = [this](float back, float height)
	{
		return Pose{ Vector3{ 0.0f, height, 0.0f } - forward_ * back,
			forward_ * kWideTargetForward + Vector3{ 0.0f, kWideTargetHeight, 0.0f }, kWideFov };
	};
	Pose end = closeUp(kEndOffset, kEndFov);
	end.target = player_ + right_ * kEndTargetSide + Vector3{ 0.0f, kEndTargetHeight, 0.0f };
	const auto blend = [](const Pose& a, const Pose& b, float t)
	{
		return Pose{ Mix(a.position, b.position, t), Mix(a.target, b.target, t), a.fov + (b.fov - a.fov) * t };
	};

	Pose pose;
	if (sec < kPushEndSec)
	{
		pose = blend(closeUp(kNearStart, kNearStartFov), closeUp(kNearPush, kNearPushFov), Smooth(sec / kPushEndSec));
	}
	else if (sec < kPullStartSec)
	{
		// 放った直後の一拍は寄ったまま。合図と、押される体を見せる
		pose = blend(closeUp(kNearPush, kNearPushFov), release, Smooth(Range(sec, kPushEndSec, kReleaseSec)));
	}
	else if (sec < kPullEndSec)
	{
		// 出だしで勢いよく離れて、ふわっと止まる
		const float rest = 1.0f - Range(sec, kPullStartSec, kPullEndSec);
		pose = blend(release, wide(kWideBack, kWideHeight), 1.0f - rest * rest * rest);
	}
	else if (sec < kHoldEndSec)
	{
		pose = blend(wide(kWideBack, kWideHeight), wide(kWideDriftBack, kWideDriftHeight), Range(sec, kPullEndSec, kHoldEndSec));
	}
	else
	{
		pose = blend(wide(kWideDriftBack, kWideDriftHeight), end, Smooth(Smooth(Range(sec, kHoldEndSec, kReturnEndSec))));
	}

	const Vector3 look = pose.target - pose.position;
	camera.SetTranslate(pose.position);
	camera.SetRotate({ std::atan2(-look.y, std::sqrt(look.x * look.x + look.z * look.z)), std::atan2(look.x, look.z), 0.0f });
	camera.SetFovY(pose.fov);
}

void ClearShow::DrawLines(float sec, const Vector3& companionPosition) const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const Vector3 up = { 0.0f, 1.0f, 0.0f };
	const Vector3 axisX = { 1.0f, 0.0f, 0.0f };
	const Vector3 axisZ = { 0.0f, 0.0f, 1.0f };

	// 周りの暗さが、床と空気からお供へ引き寄せられる
	if (sec >= kAbsorbStartSec && sec < kAbsorbEndSec + 0.2f)
	{
		const float power = Smooth(Range(sec, kAbsorbStartSec, kAbsorbStartSec + 0.6f)) * (1.0f - Range(sec, kAbsorbEndSec - 0.1f, kAbsorbEndSec + 0.2f));
		for (int i = 0; i < kStreakCount; ++i)
		{
			const float seed = std::fmod(static_cast<float>(i) * 0.6180339f, 1.0f); // 黄金比でばらけさせる
			const float angle = seed * kTwoPi;
			const float radius = kStreakRadiusMin + (kStreakRadiusMax - kStreakRadiusMin) * std::fmod(seed * 7.0f, 1.0f);
			const Vector3 from = player_ + Vector3{ std::cos(angle) * radius, std::fmod(seed * 13.0f, 1.0f) * 1.2f, std::sin(angle) * radius };
			const float u = std::fmod(sec * kStreakRate * (1.0f + seed) + seed * 3.0f, 1.0f);
			const auto point = [&](float t)
			{
				const float pull = t * t;
				const Vector3 offset = from - companionPosition;
				const float c = std::cos(kStreakSwirl * pull);
				const float s = std::sin(kStreakSwirl * pull);
				return companionPosition + Vector3{ offset.x * c - offset.z * s, offset.y, offset.x * s + offset.z * c } * (1.0f - pull);
			};
			lines->DrawLine(point((std::max)(0.0f, u - kStreakLength)), point(u), Color(Mix(kDarkColor, kLightColor, u * u), power));
		}
		for (int i = 0; i < kInRingCount; ++i)
		{
			const float u = std::fmod(sec * kStreakRate + static_cast<float>(i) / static_cast<float>(kInRingCount), 1.0f);
			Circle({ companionPosition.x, 0.08f, companionPosition.z }, axisX, axisZ, kInRingRadius * (1.0f - u * u) + 0.2f, Color(kDarkColor, power * u * 0.7f));
		}
	}

	// ためこんで静かになる。小さな輪がすぼまる
	if (sec >= kAbsorbEndSec && sec < kReleaseSec)
	{
		const float u = Range(sec, kAbsorbEndSec, kReleaseSec);
		Circle(companionPosition, right_, up, 1.6f - 1.2f * Smooth(u), Color(kWhiteColor, 0.3f + 0.7f * u));
	}

	if (sec < kReleaseSec)
	{
		return;
	}
	const float after = sec - kReleaseSec;
	// 放った光の柱。遠くからも、どこで放ったかが分かる
	const float left = 1.0f - Smooth(after / kPillarSec);
	if (left > kLineEndLeft)
	{
		const float height = kPillarHeight * Smooth(after / 0.25f);
		const float light = kLineMinLight + (1.0f - kLineMinLight) * left;
		const int count = static_cast<int>(std::ceil(static_cast<float>(kPillarLines) * left));
		for (int i = 0; i < count; ++i)
		{
			const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kPillarLines) + after * 2.0f;
			const float r = kPillarRadius * (i % 3 == 0 ? 1.8f : 1.0f) * left;
			const Vector3 base = companionPosition + Vector3{ std::cos(a) * r, 0.0f, std::sin(a) * r };
			lines->DrawLine(base, base + up * (height * (0.55f + 0.45f * std::fmod(static_cast<float>(i) * 0.6180339f, 1.0f))),
				Color(i % 2 == 0 ? kWhiteColor : kLightColor, light));
		}
	}
	for (int i = 0; i < kBurstRingCount; ++i)
	{
		const float t = after - kBurstRingGapSec * static_cast<float>(i);
		if (t <= 0.0f || t >= kBurstRingSec * (1.0f - kLineEndLeft))
		{
			continue;
		}
		const float fade = 1.0f - t / kBurstRingSec;
		const float radius = kBurstRingSpeed * t;
		const Vector4 color = Color(i == 0 ? kWhiteColor : kLightColor, (std::max)(fade, kLineMinLight));
		Circle(companionPosition, axisX, axisZ, radius, color);
		Circle(companionPosition, right_, up, radius * 0.5f, color);
	}
}
