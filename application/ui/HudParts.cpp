#include "HudParts.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace HudParts
{
namespace
{
using KCE::Vector2;
using KCE::Vector4;

constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float kHalf = 0.5f;
// 行き過ぎの強さ
constexpr float kBackAmount = 2.2f;
// 葉の幅（長さに対する割合）と、いちばん太い所
constexpr float kLeafWidth = 0.27f;
constexpr float kLeafBelly = 0.45f;
// 花びらの、根元の隙間、いちばん太い所、先の肩
constexpr float kPetalRoot = 0.12f;
constexpr float kPetalBelly = 0.62f;
constexpr float kPetalShoulder = 0.93f;
constexpr float kPetalShoulderWidth = 0.35f;
// ボタンの縁の太さ（半径に対する割合）と地の濃さ
constexpr float kButtonEdge = 0.12f;
constexpr float kButtonAlpha = 0.99f;
// 目盛りの数と、円の縁からの距離
constexpr int kTickCount = 32;
constexpr float kTickInner = 9.0f;
constexpr float kTickOuter = 25.0f;
constexpr float kTickOuterDead = 15.0f;
constexpr float kTickWidth = 7.0f;
// 葉や明るい背景の上でも読めるように、目盛りの下に敷く暗い円
constexpr float kTickBase = 31.0f;
constexpr float kTickBaseAlpha = 0.88f;
// つるの太さ、葉と回路の間隔、回路から葉に変わる所
constexpr float kVineWidth = 5.0f;
constexpr float kVineShade = 5.0f;
constexpr float kVinePiece = 14.0f;
constexpr float kVineTurn = 0.4f;
constexpr float kVineBlend = 0.18f;
constexpr float kVineLeaf = 28.0f;
constexpr float kVineLeafAngle = 0.8f;
constexpr float kNodeSize = 7.0f;
// 花びらの幅（長さに対する割合）、線だけの花びらの数と濃さ、真ん中の四角
constexpr int kFlowerPetals = 5;
constexpr int kFlowerWirePetals = 2;
constexpr float kFlowerPetalWidth = 0.42f;
constexpr float kFlowerWireFill = 0.22f;
constexpr float kFlowerWireWidth = 2.2f;
constexpr float kFlowerCore = 0.4f;
constexpr float kTerminalLine = 0.24f;
} // namespace

Vector4 Mix(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

float Progress(float t, float a, float b)
{
	return b > a ? std::clamp((t - a) / (b - a), 0.0f, 1.0f) : (t >= b ? 1.0f : 0.0f);
}

float EaseOut(float t)
{
	const float rest = 1.0f - std::clamp(t, 0.0f, 1.0f);
	return 1.0f - rest * rest * rest;
}

float EaseBack(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f) - 1.0f;
	return 1.0f + (kBackAmount + 1.0f) * x * x * x + kBackAmount * x * x;
}

float Noise(int index, int channel)
{
	// 数式由来。よくある sin のばらつき
	const float v = std::sin(static_cast<float>(index) * 12.9898f + static_cast<float>(channel) * 78.233f) * 43758.547f;
	return v - std::floor(v);
}

Vector2 Pose::At(float x, float y) const
{
	const float c = std::cos(rotation) * scale;
	const float s = std::sin(rotation) * scale;
	return { center.x + x * c - y * s, center.y + x * s + y * c };
}

int Clip(const Vector2* points, int count, const Vector2& normal, float limit, Vector2* out)
{
	int n = 0;
	for (int i = 0; i < count && n < HudShapeBatch::kMaxPoints; ++i)
	{
		const Vector2& p = points[i];
		const Vector2& q = points[(i + 1) % count];
		const float a = p.x * normal.x + p.y * normal.y - limit;
		const float b = q.x * normal.x + q.y * normal.y - limit;
		if (a <= 0.0f)
		{
			out[n++] = p;
		}
		if ((a < 0.0f && b > 0.0f) || (a > 0.0f && b < 0.0f))
		{
			if (n < HudShapeBatch::kMaxPoints)
			{
				const float t = a / (a - b);
				out[n++] = { p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t };
			}
		}
	}
	return n;
}

void Leaf(HudShapeBatch& shapes, const Pose& pose, float length, float alpha)
{
	const Vector2 root = pose.At(0.0f, 0.0f);
	const Vector2 tip = pose.At(length, 0.0f);
	const Vector2 up = pose.At(length * kLeafBelly, -length * kLeafWidth);
	const Vector2 down = pose.At(length * kLeafBelly, length * kLeafWidth);
	// 半分ずつ明るさを変えて、折れた面に見せる
	const Vector2 whole[] = { root, up, tip, down };
	shapes.Polygon(whole, 4, WithAlpha(kLeafMid, alpha));
	const Vector2 lit[] = { root, up, tip };
	shapes.Polygon(lit, 3, WithAlpha(kLeafLight, alpha));
}

void Petal(HudShapeBatch& shapes, const Pose& pose, float length, float width, const Vector4& light, const Vector4& dark, float alpha)
{
	const Vector2 root = pose.At(length * kPetalRoot, 0.0f);
	const Vector2 tip = pose.At(length, 0.0f);
	const Vector2 whole[] = { root, pose.At(length * kPetalBelly, -width), pose.At(length * kPetalShoulder, -width * kPetalShoulderWidth), tip,
		pose.At(length * kPetalShoulder, width * kPetalShoulderWidth), pose.At(length * kPetalBelly, width) };
	shapes.Polygon(whole, 6, WithAlpha(dark, alpha));
	const Vector2 lit[] = { root, whole[1], whole[2], tip };
	shapes.Polygon(lit, 4, WithAlpha(light, alpha));
}

void Button(HudShapeBatch& shapes, const Vector2& center, float radius, const Vector4& color)
{
	shapes.Disc(center, radius, WithAlpha(kInk, kButtonAlpha * color.w));
	shapes.Ring(center, radius, radius * kButtonEdge, color);
}

void Ticks(HudShapeBatch& shapes, const Vector2& center, float radius, float scale, float remain01, const Vector4& from, const Vector4& to)
{
	shapes.Disc(center, (radius + kTickBase) * scale, WithAlpha(kInk, kTickBaseAlpha * from.w));
	for (int i = 0; i < kTickCount; ++i)
	{
		const float t = static_cast<float>(i) / static_cast<float>(kTickCount);
		const float angle = kTwoPi * t;
		const Vector2 direction = { std::sin(angle), -std::cos(angle) };
		const bool alive = t < remain01;
		const float inner = (radius + kTickInner) * scale;
		const float outer = (radius + (alive ? kTickOuter : kTickOuterDead)) * scale;
		shapes.Line({ center.x + direction.x * inner, center.y + direction.y * inner }, { center.x + direction.x * outer, center.y + direction.y * outer },
			kTickWidth * scale, alive ? Mix(from, to, t) : WithAlpha(kDim, kHalf * from.w));
	}
}

void Vine(HudShapeBatch& shapes, const Vector2* points, int count, float grow01, float alpha, const VineStyle& style)
{
	const float step = style.step * style.scale;
	const float stem = kVineWidth * style.scale;
	const float nodeSize = kNodeSize * style.scale;
	float total = 0.0f;
	for (int i = 1; i < count; ++i)
	{
		total += (points[i] - points[i - 1]).Length();
	}
	if (total <= 0.0f || grow01 <= 0.0f)
	{
		return;
	}
	const Vector4 circuit = Mix(kCyan, kInk, style.dim01);
	const auto colorAt = [&](float t) { return Mix(circuit, kVine, Progress(t, kVineTurn - kVineBlend, kVineTurn + kVineBlend) * std::clamp(style.leaf01, 0.0f, 1.0f)); };
	// 影 → 茎 → 葉の順に重ねる
	for (int pass = 0; pass < 3; ++pass)
	{
		float walked = 0.0f;
		float nextNode = step * kHalf;
		int node = 0;
		for (int i = 1; i < count; ++i)
		{
			const Vector2 d = points[i] - points[i - 1];
			const float length = d.Length();
			if (length <= 0.0f)
			{
				continue;
			}
			const Vector2 along = d / length;
			const float reach = (std::min)(length, total * grow01 - walked);
			if (reach <= 0.0f)
			{
				break;
			}
			const auto at = [&](float s) { return Vector2{ points[i - 1].x + along.x * s, points[i - 1].y + along.y * s }; };
			if (pass == 0)
			{
				shapes.Line(at(0.0f), at(reach), stem + kVineShade, WithAlpha(kInk, alpha));
			}
			else if (pass == 1)
			{
				for (float s = 0.0f; s < reach; s += kVinePiece)
				{
					// つなぎ目が切れないように、少し重ねる
					shapes.Line(at(s), at((std::min)(s + kVinePiece + 1.0f, reach)), stem, WithAlpha(colorAt((walked + s) / total), alpha));
				}
			}
			else
			{
				const float heading = std::atan2(along.y, along.x);
				for (; nextNode < walked + reach; nextNode += step, ++node)
				{
					const Vector2 p = at(nextNode - walked);
					const float side = node % 2 == 0 ? 1.0f : -1.0f;
					if (nextNode / total < kVineTurn)
					{
						// 根元は回路。端子の四角だけ付ける
						const Pose pose = { p, 1.0f, heading };
						const Vector2 end = pose.At(nodeSize, side * nodeSize * 2.0f);
						shapes.Line(p, end, stem * kHalf, WithAlpha(circuit, alpha));
						Crumb(shapes, end, nodeSize, WithAlpha(circuit, alpha));
					}
					else
					{
						// 伸びた所から順に開く
						const float open = EaseBack(Progress(total * grow01 - nextNode, 0.0f, step * 2.0f)) * style.leaf01;
						Leaf(shapes, { p, open, heading + side * kVineLeafAngle }, kVineLeaf * style.scale, alpha);
					}
				}
			}
			walked += length;
		}
	}
}

Vector2 PointOnPath(const Vector2* points, int count, float t)
{
	float total = 0.0f;
	for (int i = 1; i < count; ++i)
	{
		total += (points[i] - points[i - 1]).Length();
	}
	float rest = total * std::clamp(t, 0.0f, 1.0f);
	for (int i = 1; i < count; ++i)
	{
		const Vector2 d = points[i] - points[i - 1];
		const float length = d.Length();
		if (rest <= length && length > 0.0f)
		{
			return { points[i - 1].x + d.x * rest / length, points[i - 1].y + d.y * rest / length };
		}
		rest -= length;
	}
	return points[count - 1];
}

void Terminal(HudShapeBatch& shapes, const Vector2& center, float size, float alpha)
{
	Crumb(shapes, center, size, WithAlpha(kCyan, alpha));
	Crumb(shapes, center, size * (1.0f - kTerminalLine * 2.0f), WithAlpha(kInk, alpha));
}

void Flower(HudShapeBatch& shapes, const Pose& pose, float radius, const Vector4& light, const Vector4& dark, float alpha)
{
	if (pose.scale <= 0.0f)
	{
		return;
	}
	for (int i = 0; i < kFlowerPetals; ++i)
	{
		const Pose petal = { pose.center, pose.scale, pose.rotation + kTwoPi * static_cast<float>(i) / static_cast<float>(kFlowerPetals) };
		const float width = radius * kFlowerPetalWidth;
		if (i >= kFlowerWirePetals)
		{
			Petal(shapes, petal, radius, width, light, dark, alpha);
			continue;
		}
		const Vector2 outline[] = { petal.At(0.0f, 0.0f), petal.At(radius * kPetalBelly, -width), petal.At(radius, 0.0f), petal.At(radius * kPetalBelly, width) };
		shapes.Polygon(outline, 4, WithAlpha(kCyan, alpha * kFlowerWireFill));
		for (int k = 0; k < 4; ++k)
		{
			shapes.Line(outline[k], outline[(k + 1) % 4], kFlowerWireWidth, WithAlpha(kCyan, alpha));
		}
	}
	Crumb(shapes, pose.center, radius * pose.scale * kFlowerCore, WithAlpha(kWhite, alpha));
}

void Crumb(HudShapeBatch& shapes, const Vector2& center, float size, const Vector4& color)
{
	const float half = size * kHalf;
	const Vector2 box[] = { { center.x - half, center.y - half }, { center.x + half, center.y - half }, { center.x + half, center.y + half }, { center.x - half, center.y + half } };
	shapes.Polygon(box, 4, color);
}
} // namespace HudParts
