#include "CyberBurst.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "base/Camera.h"
#include "gameobject/base/GameObject.h"
#include "manager/graphics/LineManager.h"
#include "math/Vector4.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float kBaseSec = 0.36f;
// 大きい演出ほど長く残す
constexpr float kSecPerSize = 0.08f;

// 閃光の筋: 本数・届く距離・長さ・太く見せる線のずらし幅
constexpr int kStreakCount = 18;
constexpr float kStreakReach = 1.7f;
constexpr float kStreakLength = 0.9f;
constexpr float kStreakWidth = 0.012f;
// 当てた向きへの偏り
constexpr float kStreakBias = 0.8f;
// グリッチの帯。コマ落ちのように、一定の間隔で位置を飛ばす
constexpr int kBarCount = 7;
constexpr float kBarSpread = 0.9f;
constexpr float kBarLength = 1.3f;
constexpr float kBarThickness = 0.02f;
constexpr float kGlitchStepSec = 0.035f;
// 大きい演出だけに出る、立ちのぼる光の柱
constexpr float kColumnMinSize = 1.6f;
constexpr int kColumnCount = 10;
constexpr float kColumnRadius = 0.9f;
constexpr float kColumnHeight = 1.8f;

// 斬った向きの線。真ん中が太く、両端が細い。線を並べて面に見せる
constexpr int kSlashLanes = 36;
// 太さ（長さに対する比）。短い線は細く、長い線は太くして、段の重さを分ける
constexpr float kSlashThinRatio = 0.026f;
constexpr float kSlashThickRatio = 0.052f;
constexpr float kSlashThinLength = 2.0f;
constexpr float kSlashThickLength = 4.8f;
// 体に残る切れ目: 残る秒（軽い・重い）、長さ（線に対する比）と上限、太さ、本数
constexpr float kMarkMinSec = 0.16f;
constexpr float kMarkMaxSec = 0.42f;
constexpr float kMarkLengthRatio = 0.3f;
constexpr float kMarkMaxHalf = 0.95f;
constexpr float kMarkHalfWidth = 0.05f;
constexpr int kMarkLanes = 9;
// 切れ目の上下がずれる量（m）と、横へ飛ぶかけら
constexpr float kMarkShift = 0.16f;
constexpr int kMarkChips = 8;
constexpr float kMarkChipReach = 0.45f;
constexpr Vector3 kMarkCoreColor = { 4.0f, 5.5f, 6.0f };
constexpr Vector3 kMarkEdgeColor = { 3.8f, 0.25f, 2.8f };
// ここより内側は白い芯、外側はシアンの縁
constexpr float kSlashCoreRatio = 0.55f;
// 伸びきるまでと、細り始めるまで（消えるまでの時間に対する割合）
constexpr float kSlashGrowRatio = 0.2f;
constexpr float kSlashShrinkAt = 0.35f;
constexpr float kSlashStartLength = 0.45f;
// 体に埋もれないよう、カメラ側へずらす距離（m）
constexpr float kSlashLift = 0.6f;
constexpr Vector3 kSlashCoreColor = { 7.0f, 7.5f, 8.0f };
constexpr Vector3 kSlashEdgeColor = { 0.4f, 3.0f, 4.6f };

struct Palette
{
	Vector3 core;
	Vector3 main;
	Vector3 echo;
};

Palette PaletteOf(CyberBurst::Tone tone)
{
	switch (tone)
	{
	case CyberBurst::Tone::Guard: return { { 7.0f, 6.5f, 5.0f }, { 4.5f, 3.0f, 0.7f }, { 0.3f, 2.8f, 4.2f } };
	case CyberBurst::Tone::Break: return { { 7.0f, 6.0f, 6.0f }, { 5.0f, 0.5f, 0.5f }, { 3.5f, 0.2f, 2.6f } };
	case CyberBurst::Tone::Hard: return { { 7.0f, 7.0f, 7.0f }, { 2.6f, 2.8f, 3.0f }, { 0.9f, 1.0f, 1.2f } };
	case CyberBurst::Tone::Bind: return { { 6.0f, 7.0f, 6.5f }, { 0.8f, 4.5f, 1.8f }, { 0.3f, 1.8f, 1.0f } };
	default: return { { 5.0f, 7.0f, 7.5f }, { 0.3f, 3.2f, 4.8f }, { 4.0f, 0.3f, 2.8f } };
	}
}

float Hash01(int seed)
{
	const float value = std::sin(static_cast<float>(seed) * 12.9898f) * 43758.5453f;
	return value - std::floor(value);
}

void Line(const Vector3& from, const Vector3& to, const Vector3& color, float fade)
{
	KCE::LineManager::GetInstance()->DrawLine(from, to, { color.x * fade, color.y * fade, color.z * fade, 1.0f });
}
} // namespace

void CyberBurst::Emit(const Vector3& position, const Vector3& direction, float size, Tone tone)
{
	Burst* slot = &bursts_[0];
	for (Burst& burst : bursts_)
	{
		if (burst.age >= burst.duration)
		{
			slot = &burst;
			break;
		}
		if (burst.age > slot->age)
		{
			slot = &burst;
		}
	}
	nextSeed_ = (nextSeed_ + 97) % 10007;
	// 向きは長さ1にそろえる（大きさが違うと偏りが暴れる）
	const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
	const Vector3 unit = length > 0.0001f ? direction * (1.0f / length) : Vector3{};
	*slot = { position, unit, size, 0.0f, kBaseSec + kSecPerSize * size, nextSeed_, tone };
}

void CyberBurst::EmitSlash(const Vector3& position, const Vector3& direction, float length, float sec, const KCE::GameObject* target)
{
	const float size = direction.Length();
	if (length <= 0.0f || sec <= 0.0f || size <= 0.0001f)
	{
		return;
	}
	Slash* slot = &slashes_[0];
	for (Slash& slash : slashes_)
	{
		if (slash.age >= slash.duration + slash.markSec)
		{
			slot = &slash;
			break;
		}
		if (slash.age > slot->age)
		{
			slot = &slash;
		}
	}
	const float weight = std::clamp((length - kSlashThinLength) / (kSlashThickLength - kSlashThinLength), 0.0f, 1.0f);
	*slot = { position, direction * (1.0f / size), length, 0.0f, sec, kMarkMinSec + (kMarkMaxSec - kMarkMinSec) * weight,
		target, target ? target->GetPosition() : Vector3{} };
}

void CyberBurst::Detach(const KCE::GameObject* target)
{
	for (Slash& slash : slashes_)
	{
		if (slash.target == target && target)
		{
			slash.position = slash.position + (target->GetPosition() - slash.targetOrigin);
			slash.target = nullptr;
		}
	}
}

void CyberBurst::Update(float realDt)
{
	for (Slash& slash : slashes_)
	{
		if (slash.age < slash.duration + slash.markSec)
		{
			slash.age += realDt;
		}
	}
	for (Burst& burst : bursts_)
	{
		if (burst.age < burst.duration)
		{
			burst.age += realDt;
		}
	}
}

void CyberBurst::Draw(const KCE::Camera* camera) const
{
	if (!camera)
	{
		return;
	}
	const auto& world = camera->GetWorldMatrix();
	const Vector3 right = { world.m[0][0], world.m[0][1], world.m[0][2] };
	const Vector3 up = { world.m[1][0], world.m[1][1], world.m[1][2] };
	DrawSlashes(camera->GetTranslate());
	for (const Burst& burst : bursts_)
	{
		if (burst.age >= burst.duration)
		{
			continue;
		}
		const float t = burst.age / burst.duration;
		const float out = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
		const float fade = 1.0f - t * t;
		const float size = burst.size;
		const Palette palette = PaletteOf(burst.tone);

		// 閃光の筋。根元から離れながら短くなる
		for (int i = 0; i < kStreakCount; ++i)
		{
			const int seed = burst.seed + i * 5;
			const float angle = kTwoPi * (static_cast<float>(i) + Hash01(seed)) / kStreakCount;
			Vector3 dir = right * std::cos(angle) + up * std::sin(angle) + burst.direction * (kStreakBias * Hash01(seed + 1));
			const float head = (0.3f + Hash01(seed + 2)) * kStreakReach * size * out;
			const float tail = (std::max)(0.0f, head - kStreakLength * size * (1.0f - t) * (0.4f + Hash01(seed + 3)));
			const Vector3& color = t < 0.25f ? palette.core : (i % 4 == 0 ? palette.echo : palette.main);
			const Vector3 side = right * (-std::sin(angle) * kStreakWidth * size) + up * (std::cos(angle) * kStreakWidth * size);
			for (int w = -1; w <= 1; ++w)
			{
				const Vector3 offset = side * static_cast<float>(w);
				Line(burst.position + dir * tail + offset, burst.position + dir * head, color, fade);
			}
		}

		// グリッチの帯。コマごとに高さと長さが飛ぶ
		const int step = static_cast<int>(burst.age / kGlitchStepSec);
		for (int i = 0; i < kBarCount; ++i)
		{
			const int seed = burst.seed + 500 + i * 11 + step * 13;
			const float y = (Hash01(seed) - 0.5f) * 2.0f * kBarSpread * size;
			const float x = (Hash01(seed + 1) - 0.5f) * kBarSpread * size;
			const float length = kBarLength * size * Hash01(seed + 2) * (1.0f - t);
			const Vector3 start = burst.position + up * y + right * (x - length * 0.5f);
			const Vector3& color = i % 2 == 0 ? palette.main : palette.echo;
			Line(start, start + right * length, color, fade);
			Line(start + up * kBarThickness, start + up * kBarThickness + right * length, color, fade);
		}

		if (size >= kColumnMinSize)
		{
			for (int i = 0; i < kColumnCount; ++i)
			{
				const int seed = burst.seed + 800 + i * 3;
				const float angle = kTwoPi * (static_cast<float>(i) + Hash01(seed)) / kColumnCount;
				const Vector3 base = burst.position + Vector3{ std::cos(angle) * kColumnRadius * size * out, -0.6f, std::sin(angle) * kColumnRadius * size * out };
				const Vector3 rise = { 0.0f, kColumnHeight * size * t, 0.0f };
				Line(base + rise * 0.4f, base + rise, palette.main, fade);
			}
		}
	}
}

void CyberBurst::DrawSlashes(const Vector3& cameraPosition) const
{
	for (const Slash& slash : slashes_)
	{
		if (slash.age >= slash.duration + slash.markSec)
		{
			continue;
		}
		const Vector3 position = slash.target ? slash.position + (slash.target->GetPosition() - slash.targetOrigin) : slash.position;
		const Vector3 toCamera = (cameraPosition - position).Normalize();
		// 太さは、画面に正対する向きに付ける
		const Vector3 side = { slash.direction.y * toCamera.z - slash.direction.z * toCamera.y,
			slash.direction.z * toCamera.x - slash.direction.x * toCamera.z,
			slash.direction.x * toCamera.y - slash.direction.y * toCamera.x };
		const Vector3 center = position + toCamera * kSlashLift;

		// 体に残る切れ目。真ん中で2つに割れて、ずれが戻りながら消える
		const float mark = std::clamp(slash.age / (slash.duration + slash.markSec), 0.0f, 1.0f);
		const float markFade = 1.0f - mark * mark;
		const float markHalf = (std::min)(slash.length * kMarkLengthRatio, kMarkMaxHalf);
		const float shift = kMarkShift * (1.0f - mark) * (slash.length / kSlashThickLength);
		for (int lane = 0; lane < kMarkLanes; ++lane)
		{
			const float across = 2.0f * static_cast<float>(lane) / static_cast<float>(kMarkLanes - 1) - 1.0f;
			const Vector3 offset = side * (across * kMarkHalfWidth * markFade);
			const Vector3& color = std::abs(across) < kSlashCoreRatio ? kMarkCoreColor : kMarkEdgeColor;
			const float reach = markHalf * (1.0f - std::abs(across) * 0.3f);
			Line(center + offset + side * shift - slash.direction * reach, center + offset + side * shift, color, markFade);
			Line(center + offset - side * shift, center + offset - side * shift + slash.direction * reach, color, markFade);
		}
		for (int i = 0; i < kMarkChips; ++i)
		{
			const float along = (2.0f * Hash01(i * 7 + 1) - 1.0f) * markHalf;
			const float way = i % 2 == 0 ? 1.0f : -1.0f;
			const Vector3 root = center + slash.direction * along + side * (way * (shift + kMarkChipReach * mark * Hash01(i * 7 + 2)));
			Line(root, root + slash.direction * (0.18f * Hash01(i * 7 + 3) * markFade), kMarkEdgeColor, markFade);
		}

		if (slash.age >= slash.duration)
		{
			continue;
		}
		const float t = slash.age / slash.duration;
		const float grow = (std::min)(t / kSlashGrowRatio, 1.0f);
		const float thin = 1.0f - (std::max)(t - kSlashShrinkAt, 0.0f) / (1.0f - kSlashShrinkAt);
		const float halfLength = slash.length * 0.5f * (kSlashStartLength + (1.0f - kSlashStartLength) * grow);
		const float weight = std::clamp((slash.length - kSlashThinLength) / (kSlashThickLength - kSlashThinLength), 0.0f, 1.0f);
		const float halfWidth = slash.length * (kSlashThinRatio + (kSlashThickRatio - kSlashThinRatio) * weight) * thin;
		for (int lane = 0; lane < kSlashLanes; ++lane)
		{
			const float across = 2.0f * static_cast<float>(lane) / static_cast<float>(kSlashLanes - 1) - 1.0f;
			const float reach = halfLength * std::sqrt(1.0f - std::abs(across));
			const Vector3 middle = center + side * (across * halfWidth);
			const Vector3& color = std::abs(across) < kSlashCoreRatio ? kSlashCoreColor : kSlashEdgeColor;
			Line(middle - slash.direction * reach, middle + slash.direction * reach, color, thin);
		}
	}
}
