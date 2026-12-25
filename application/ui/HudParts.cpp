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
constexpr float kVineStep = 32.0f;
constexpr float kVinePiece = 14.0f;
constexpr float kVineTurn = 0.4f;
constexpr float kVineBlend = 0.18f;
constexpr float kVineLeaf = 28.0f;
constexpr float kVineLeafAngle = 0.8f;
constexpr float kNodeSize = 7.0f;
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

void Vine(HudShapeBatch& shapes, const Vector2* points, int count, float grow01, float alpha)
{
	float total = 0.0f;
	for (int i = 1; i < count; ++i)
	{
		total += (points[i] - points[i - 1]).Length();
	}
	if (total <= 0.0f || grow01 <= 0.0f)
	{
		return;
	}
	const auto colorAt = [](float t) { return Mix(kCyan, kVine, Progress(t, kVineTurn - kVineBlend, kVineTurn + kVineBlend)); };
	// 影 → 茎 → 葉の順に重ねる
	for (int pass = 0; pass < 3; ++pass)
	{
		float walked = 0.0f;
		float nextNode = kVineStep * kHalf;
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
				shapes.Line(at(0.0f), at(reach), kVineWidth + kVineShade, WithAlpha(kInk, alpha));
			}
			else if (pass == 1)
			{
				for (float s = 0.0f; s < reach; s += kVinePiece)
				{
					// つなぎ目が切れないように、少し重ねる
					shapes.Line(at(s), at((std::min)(s + kVinePiece + 1.0f, reach)), kVineWidth, WithAlpha(colorAt((walked + s) / total), alpha));
				}
			}
			else
			{
				const float heading = std::atan2(along.y, along.x);
				for (; nextNode < walked + reach; nextNode += kVineStep, ++node)
				{
					const Vector2 p = at(nextNode - walked);
					const float side = node % 2 == 0 ? 1.0f : -1.0f;
					if (nextNode / total < kVineTurn)
					{
						// 根元は回路。端子の四角だけ付ける
						const Pose pose = { p, 1.0f, heading };
						const Vector2 end = pose.At(kNodeSize, side * kNodeSize * 2.0f);
						shapes.Line(p, end, kVineWidth * kHalf, WithAlpha(kCyan, alpha));
						const Vector2 box[] = { { end.x - kNodeSize * kHalf, end.y - kNodeSize * kHalf }, { end.x + kNodeSize * kHalf, end.y - kNodeSize * kHalf },
							{ end.x + kNodeSize * kHalf, end.y + kNodeSize * kHalf }, { end.x - kNodeSize * kHalf, end.y + kNodeSize * kHalf } };
						shapes.Polygon(box, 4, WithAlpha(kCyan, alpha));
					}
					else
					{
						// 伸びた所から順に開く
						const float open = EaseBack(Progress(total * grow01 - nextNode, 0.0f, kVineStep * 2.0f));
						Leaf(shapes, { p, open, heading + side * kVineLeafAngle }, kVineLeaf, alpha);
					}
				}
			}
			walked += length;
		}
	}
}
} // namespace HudParts
