#include "HudGauges.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "HudParts.h"

namespace
{
using namespace HudParts;
using KCE::Vector2;
using KCE::Vector4;

constexpr float kHalf = 0.5f;
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float kDone = 1000.0f;
constexpr float kFull = 0.999f;

// ---- 自分の体力 ----
constexpr int kCellCount = 20;
constexpr float kCellLine = 3.0f;
constexpr float kCellLineAlpha = 0.55f;
constexpr float kPlayerInset = 0.15f;
constexpr float kPlayerBackAlpha = 0.85f;
// 割れ口の形。縦の位置（割合）と、右端からの引っ込み（px）
constexpr float kCrackV[] = { 0.0f, 0.42f, 0.55f, 1.0f };
constexpr float kCrackX[] = { 0.0f, -15.0f, -3.0f, -20.0f };
// 点線
constexpr float kDash = 14.0f;
constexpr float kDashGap = 7.0f;
constexpr float kWireWidth = 2.5f;
constexpr float kWireAlpha = 0.6f;
constexpr float kWireFill = 0.06f;
// 落ちるかけら
constexpr float kShardStagger = 0.025f;
constexpr float kShardDrift = 220.0f;
constexpr float kShardPop = 190.0f;
constexpr float kShardGravity = 620.0f;
constexpr float kShardSpin = 9.0f;
// となりとくっついて見えないように、少し細くする
constexpr float kShardWidth = 0.82f;
constexpr float kShardColorSec = 0.18f;
// つるの形
constexpr float kVineRootX = 130.0f;
constexpr float kVineRootY = 18.0f;
constexpr float kVineBend = 34.0f;
constexpr float kVineLift = 10.0f;
constexpr float kVineTipLift = 30.0f;
constexpr float kVineTipX = 26.0f;
constexpr float kVineFadeSec = 0.35f;

// ---- ボスの体力 ----
constexpr float kBossPad = 3.0f;
constexpr float kBossBackAlpha = 0.72f;
constexpr int kBossCellCount = 16;
constexpr float kBossCellLine = 2.5f;
constexpr float kBossCellAlpha = 0.4f;
constexpr float kBossMarkWidth = 4.0f;
constexpr float kBossMarkOver = 7.0f;
constexpr float kBossTrailAlpha = 0.9f;
// 歯形。縦の位置（割合）と、右端からの出入り（px）
constexpr float kBiteV[] = { 0.0f, 0.2f, 0.32f, 0.5f, 0.65f, 0.82f, 1.0f };
constexpr float kBiteX[] = { 6.0f, -26.0f, -8.0f, -52.0f, -14.0f, -36.0f, 2.0f };
// 噛んだ瞬間は歯形が深い
constexpr float kBiteOpen = 0.8f;
constexpr float kBiteOpenSec = 0.16f;
constexpr int kCrumbCount = 26;
constexpr float kCrumbSize = 12.0f;
constexpr float kCrumbSizeRange = 18.0f;
constexpr float kCrumbSpread = 250.0f;
constexpr float kCrumbFall = 240.0f;
constexpr int kCrumbPaleEvery = 5;

// ---- 必殺技 ----
constexpr Vector2 kBlade[] = { { 0.0f, 0.0f }, { 34.0f, -58.0f }, { 214.0f, -196.0f }, { 80.0f, -20.0f }, { 40.0f, 12.0f } };
constexpr Vector2 kGuard[] = { { -20.0f, -46.0f }, { 56.0f, 30.0f }, { 44.0f, 42.0f }, { -32.0f, -34.0f } };
constexpr int kBladeCount = static_cast<int>(std::size(kBlade));
// 柄から切っ先への向きと長さ
constexpr Vector2 kBladeAxis = { 0.7374f, -0.6754f };
constexpr float kBladeLength = 290.0f;
constexpr float kBladeStep = 26.0f;
constexpr float kBladeLine = 4.0f;
constexpr float kBladeBackAlpha = 0.75f;
constexpr float kBladeGlow = 26.0f;
constexpr float kBladePulseHz = 1.6f;

/** @brief 縦の位置から、割れ口の引っ込みを出す */
float EdgeAt(const float* v, const float* x, int count, float at)
{
	for (int i = 1; i < count; ++i)
	{
		if (at <= v[i])
		{
			return x[i - 1] + (x[i] - x[i - 1]) * (at - v[i - 1]) / (v[i] - v[i - 1]);
		}
	}
	return x[count - 1];
}

/** @brief 斜めのバー。割合と縦の位置から、画面の点を出す */
struct Bar
{
	Vector2 origin;
	float width;
	float height;
	float slant;

	Vector2 At(float ratio, float v, float shift = 0.0f) const
	{
		return { origin.x + slant * (1.0f - v) + width * ratio + shift, origin.y + height * v };
	}
};

/** @brief 左端から ratio までを塗る。右端は edge の形に割れる */
void FillBroken(HudShapeBatch& shapes, const Bar& bar, float ratio, float top, float bottom, const float* edgeV, const float* edgeX, int edgeCount, float edgeScale, const Vector4& color)
{
	// 段のつなぎ目に細い隙間が出ないように、少し重ねる
	constexpr float kOverlap = 0.03f;
	for (int i = 1; i < edgeCount; ++i)
	{
		const float v0 = (std::max)(edgeV[i - 1], top);
		const float v1 = (std::min)(edgeV[i] + kOverlap, bottom);
		if (v1 <= v0)
		{
			continue;
		}
		const float limit = -bar.width * ratio;
		const float x0 = (std::max)(EdgeAt(edgeV, edgeX, edgeCount, v0) * edgeScale, limit);
		const float x1 = (std::max)(EdgeAt(edgeV, edgeX, edgeCount, (std::min)(v1, edgeV[i])) * edgeScale, limit);
		const Vector2 strip[] = { bar.At(0.0f, v0), bar.At(ratio, v0, x0), bar.At(ratio, v1, x1), bar.At(0.0f, v1) };
		shapes.Polygon(strip, 4, color);
	}
}

void FillRange(HudShapeBatch& shapes, const Bar& bar, float from, float to, float top, float bottom, const Vector4& color)
{
	const Vector2 quad[] = { bar.At(from, top), bar.At(to, top), bar.At(to, bottom), bar.At(from, bottom) };
	shapes.Polygon(quad, 4, color);
}
} // namespace

void HudGauges::Reset()
{
	for (Shard& shard : shards_)
	{
		shard.active = false;
	}
	prevHp_ = -1;
	healAge_ = kDone;
	ResetBoss();
}

void HudGauges::ResetBoss()
{
	bossKnown_ = false;
	biteAge_ = kDone;
}

void HudGauges::UpdatePlayer(const HudTuning& tuning, int hp, int maxHp, float dt)
{
	const float ratio = maxHp > 0 ? std::clamp(static_cast<float>(hp) / static_cast<float>(maxHp), 0.0f, 1.0f) : 0.0f;
	for (Shard& shard : shards_)
	{
		shard.age += dt;
		shard.active = shard.active && shard.age < tuning.playerShardSec;
	}
	healAge_ += dt;
	if (prevHp_ >= 0 && hp < prevHp_)
	{
		// 減った所を、目盛りごとに割る
		const int first = static_cast<int>(std::floor(ratio * kCellCount));
		const int last = (std::min)(static_cast<int>(std::ceil(playerRatio_ * kCellCount)), kCellCount);
		for (int i = first; i < last; ++i)
		{
			Shard& shard = shards_[nextShard_++ % kMaxShards];
			shard.from = (std::max)(ratio, static_cast<float>(i) / static_cast<float>(kCellCount));
			shard.to = (std::min)(playerRatio_, static_cast<float>(i + 1) / static_cast<float>(kCellCount));
			shard.age = -kShardStagger * static_cast<float>(i - first);
			shard.active = shard.to > shard.from;
		}
		healAge_ = kDone;
	}
	// 倒れてからのやり直しは、回復ではないので縫わない
	else if (prevHp_ > 0 && hp > prevHp_)
	{
		healFrom_ = playerRatio_;
		healAge_ = 0.0f;
	}
	prevHp_ = hp;
	playerRatio_ = ratio;
}

void HudGauges::DrawPlayer(HudCanvas& canvas, const HudTuning& tuning, const Vector2& origin, bool low, float blink01) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const Bar bar = { origin, tuning.playerBarWidth, tuning.playerBarHeight, tuning.playerBarSlant };
	const bool healing = healAge_ < tuning.playerHealSec;
	const float grow = EaseOut(Progress(healAge_, 0.0f, tuning.playerHealGrowSec));
	const float ratio = healing ? healFrom_ + (playerRatio_ - healFrom_) * grow : playerRatio_;
	const bool broken = ratio < kFull;

	// 失った所は、元の形が設計図の点線で残る
	if (broken)
	{
		const Vector4 wire = WithAlpha(kCyan, low ? kWireAlpha + (1.0f - kWireAlpha) * blink01 : kWireAlpha);
		FillRange(shapes, bar, ratio, 1.0f, 0.0f, 1.0f, WithAlpha(kInk, kHalf));
		FillRange(shapes, bar, ratio, 1.0f, 0.0f, 1.0f, WithAlpha(kCyan, kWireFill));
		shapes.DashedLine(bar.At(1.0f, 0.0f), bar.At(ratio, 0.0f), kWireWidth, kDash, kDashGap, wire);
		shapes.DashedLine(bar.At(1.0f, 0.0f), bar.At(1.0f, 1.0f), kWireWidth, kDash, kDashGap, wire);
		shapes.DashedLine(bar.At(1.0f, 1.0f), bar.At(ratio, 1.0f), kWireWidth, kDash, kDashGap, wire);
	}
	const float edge = broken ? 1.0f : 0.0f;
	if (ratio > 0.0f)
	{
		constexpr int kEdgeCount = static_cast<int>(std::size(kCrackV));
		FillBroken(shapes, bar, ratio, 0.0f, 1.0f, kCrackV, kCrackX, kEdgeCount, edge, WithAlpha(kInk, kPlayerBackAlpha));
		const Vector4 fill = low ? Mix(kBone, kBroken, blink01 * kHalf) : kBone;
		FillBroken(shapes, bar, ratio, kPlayerInset, 1.0f - kPlayerInset, kCrackV, kCrackX, kEdgeCount, edge, fill);
		for (int i = 1; i < kCellCount; ++i)
		{
			const float at = static_cast<float>(i) / static_cast<float>(kCellCount);
			if (at < ratio - 1.0f / static_cast<float>(kCellCount))
			{
				shapes.Line(bar.At(at, kPlayerInset), bar.At(at, 1.0f - kPlayerInset), kCellLine, WithAlpha(kInk, kCellLineAlpha));
			}
		}
	}

	for (size_t i = 0; i < kMaxShards; ++i)
	{
		const Shard& shard = shards_[i];
		if (!shard.active)
		{
			continue;
		}
		const float t = (std::max)(shard.age, 0.0f);
		const int seed = static_cast<int>(i);
		const Vector2 center = bar.At((shard.from + shard.to) * kHalf, kHalf);
		// 一度浮いてから、割れた順に落ちる
		const Pose pose = { { center.x + kShardDrift * t * (Noise(seed, 0) - kHalf), center.y - kShardPop * t * (kHalf + Noise(seed, 2)) + kShardGravity * t * t },
			1.0f, kShardSpin * t * (Noise(seed, 1) - kHalf) };
		const float halfWidth = (shard.to - shard.from) * bar.width * kHalf * kShardWidth;
		const float halfHeight = bar.height * (kHalf - kPlayerInset);
		const float lean = bar.slant * (kHalf - kPlayerInset);
		const Vector2 quad[] = { pose.At(-halfWidth + lean, -halfHeight), pose.At(halfWidth + lean, -halfHeight), pose.At(halfWidth - lean, halfHeight), pose.At(-halfWidth - lean, halfHeight) };
		const float fade = 1.0f - Progress(shard.age, tuning.playerShardSec * kHalf, tuning.playerShardSec);
		shapes.Polygon(quad, 4, WithAlpha(Mix(kWhite, kBroken, Progress(t, 0.0f, kShardColorSec)), fade));
	}

	if (healing)
	{
		const Vector2 start = bar.At(healFrom_, 0.0f);
		const Vector2 end = bar.At(playerRatio_, 0.0f);
		const float bottom = origin.y + bar.height + kVineRootY;
		const float rootX = (std::max)(start.x - kVineRootX, origin.x);
		const Vector2 points[] = { { rootX, bottom }, { (std::max)(start.x - kVineBend, rootX), bottom }, { start.x + kVineBend * kHalf, origin.y - kVineLift },
			{ (std::max)(end.x - kVineTipX, start.x + kVineBend), origin.y - kVineLift }, { (std::max)(end.x, start.x + kVineBend + kVineTipX), origin.y - kVineTipLift } };
		Vine(shapes, points, static_cast<int>(std::size(points)), grow, 1.0f - Progress(healAge_, tuning.playerHealSec - kVineFadeSec, tuning.playerHealSec));
	}
}

void HudGauges::UpdateBoss(const HudTuning& tuning, float ratio, float dt)
{
	biteAge_ += dt;
	if (bossKnown_ && bossRatio_ - ratio >= tuning.bossBiteRatio)
	{
		biteAge_ = 0.0f;
		biteWidth_ = bossRatio_ - ratio;
		++biteCount_;
	}
	bossRatio_ = std::clamp(ratio, 0.0f, 1.0f);
	bossKnown_ = true;
}

void HudGauges::DrawBoss(HudCanvas& canvas, const HudTuning& tuning, const Vector2& origin, float width, float height, float slant, float trail, float markRatio) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const Bar bar = { origin, width, height, slant };
	const Vector2 back[] = { { origin.x + slant - kBossPad, origin.y - kBossPad }, { origin.x + slant + width + kBossPad, origin.y - kBossPad },
		{ origin.x + width + kBossPad, origin.y + height + kBossPad }, { origin.x - kBossPad, origin.y + height + kBossPad } };
	shapes.Polygon(back, 4, WithAlpha(kInk, kBossBackAlpha));
	if (trail > bossRatio_)
	{
		FillRange(shapes, bar, bossRatio_, trail, 0.0f, 1.0f, WithAlpha(kBone, kBossTrailAlpha));
	}
	if (bossRatio_ > 0.0f)
	{
		const float open = bossRatio_ < kFull ? 1.0f + kBiteOpen * (1.0f - Progress(biteAge_, 0.0f, kBiteOpenSec)) : 0.0f;
		// 噛み口の奥を暗くして、歯形を見せる
		if (open > 0.0f)
		{
			const float bite = (std::min)(-kBiteX[3] * open / width, bossRatio_);
			FillRange(shapes, bar, bossRatio_ - bite, bossRatio_, 0.0f, 1.0f, kInk);
		}
		FillBroken(shapes, bar, bossRatio_, 0.0f, 1.0f, kBiteV, kBiteX, static_cast<int>(std::size(kBiteV)), open, kRed);
		for (int i = 1; i < kBossCellCount; ++i)
		{
			const float at = static_cast<float>(i) / static_cast<float>(kBossCellCount);
			if (at < bossRatio_ - 1.0f / static_cast<float>(kBossCellCount))
			{
				shapes.Line(bar.At(at, 0.0f), bar.At(at, 1.0f), kBossCellLine, WithAlpha(kInk, kBossCellAlpha));
			}
		}
	}
	if (markRatio >= 0.0f)
	{
		const float over = kBossMarkOver / height;
		shapes.Line(bar.At(markRatio, -over), bar.At(markRatio, 1.0f + over), kBossMarkWidth, kBone);
	}
	// 四角いデータがこぼれる。噛んだ瞬間だけ
	if (biteAge_ < tuning.bossCrumbSec)
	{
		const float t = biteAge_ / tuning.bossCrumbSec;
		const float shrink = 1.0f - t;
		for (int i = 0; i < kCrumbCount; ++i)
		{
			const int seed = i + biteCount_ * kCrumbCount;
			const float angle = Noise(seed, 0) * kTwoPi;
			const float reach = Noise(seed, 1) * kCrumbSpread * EaseOut(t);
			const float size = (kCrumbSize + Noise(seed, 2) * kCrumbSizeRange) * shrink;
			const Vector2 from = bar.At(bossRatio_ + biteWidth_ * Noise(seed, 3), kHalf);
			const float x = from.x + std::fabs(std::cos(angle)) * reach;
			const float y = from.y + std::sin(angle) * reach * kHalf + kCrumbFall * t * t;
			const Vector2 box[] = { { x, y }, { x + size, y }, { x + size, y + size }, { x, y + size } };
			shapes.Polygon(box, 4, i % kCrumbPaleEvery == 0 ? kBone : kRed);
		}
	}
}

void HudGauges::DrawBlade(HudCanvas& canvas, const Vector2& hilt, float scale, float gauge01, float markRatio, bool ready, float time) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const Pose pose = { hilt, scale, 0.0f };
	Vector2 blade[kBladeCount];
	for (int i = 0; i < kBladeCount; ++i)
	{
		blade[i] = pose.At(kBlade[i].x, kBlade[i].y);
	}
	const float base = hilt.x * kBladeAxis.x + hilt.y * kBladeAxis.y;
	if (ready)
	{
		const float pulse = kHalf + kHalf * std::sin(time * kBladePulseHz * kTwoPi);
		shapes.Glow(blade, kBladeCount, WithAlpha(kCyan, kHalf + kHalf * pulse), kBladeGlow * scale);
	}
	shapes.Polygon(blade, kBladeCount, WithAlpha(kInk, kBladeBackAlpha));

	// 刃に直角な線で切って、柄から順に埋める
	Vector2 cut[HudShapeBatch::kMaxPoints];
	Vector2 band[HudShapeBatch::kMaxPoints];
	const float length = kBladeLength * scale;
	const float filled = length * std::clamp(gauge01, 0.0f, 1.0f);
	const int cutCount = Clip(blade, kBladeCount, kBladeAxis, base + filled, cut);
	if (filled > 0.0f && cutCount >= 3)
	{
		shapes.Polygon(cut, cutCount, kCyan);
	}
	const auto stripe = [&](float at, float width, const Vector4& color)
	{
		const int count = Clip(blade, kBladeCount, kBladeAxis, base + at + width, cut);
		const int bandCount = count >= 3 ? Clip(cut, count, { -kBladeAxis.x, -kBladeAxis.y }, -(base + at), band) : 0;
		if (bandCount >= 3)
		{
			shapes.Polygon(band, bandCount, color);
		}
	};
	for (float at = kBladeStep * scale; at < filled; at += kBladeStep * scale)
	{
		stripe(at, kBladeLine * scale, WithAlpha(kInk, kHalf));
	}
	// 突進に足りる所
	stripe(length * markRatio, kBladeLine * scale, kBone);
	for (int i = 0; i < kBladeCount; ++i)
	{
		const Vector2& a = blade[i];
		const Vector2& b = blade[(i + 1) % kBladeCount];
		if (ready)
		{
			shapes.Line(a, b, kWireWidth, kBone);
		}
		else
		{
			shapes.DashedLine(a, b, kWireWidth, kDash, kDashGap, WithAlpha(kCyan, kWireAlpha));
		}
	}
	Vector2 guard[std::size(kGuard)];
	for (size_t i = 0; i < std::size(kGuard); ++i)
	{
		guard[i] = pose.At(kGuard[i].x, kGuard[i].y);
	}
	shapes.Polygon(guard, static_cast<int>(std::size(guard)), kBone);
}
