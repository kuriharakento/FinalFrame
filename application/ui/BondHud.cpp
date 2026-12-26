#include "BondHud.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>

#include "HudParts.h"

namespace
{
using namespace HudParts;
using KCE::GlyphRole;
using KCE::TextAlign;
using KCE::Vector2;
using KCE::Vector4;

constexpr float kHalf = 0.5f;
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float kDone = 1000.0f;
// 文字の行の高さは、大きさのおよそこの倍
constexpr float kTextLineRatio = 1.2f;

// ---- お供の印 ----
constexpr float kDockRadius = 29.0f;
constexpr float kDockEdge = 3.5f;
constexpr float kDockAway = 0.45f;
constexpr float kBudLength = 32.0f;
constexpr float kBudX = 18.0f;
constexpr float kBudY = -27.0f;
constexpr float kBudAngle = 0.63f;
constexpr float kBudPop = 0.8f;
constexpr float kBudPopRate = 7.0f;
constexpr float kBudWire = 16.0f;
constexpr float kBudWireOpen = 0.4f;
constexpr float kBudWireWidth = 2.5f;
constexpr int kBudCount = 2;
// 印の中の顔（耳の生えた頭と、足元の輪）
constexpr Vector2 kFaceLeft[] = { { -10.0f, -17.0f }, { -4.0f, -6.0f }, { 0.0f, 9.0f }, { -9.0f, 0.0f } };
constexpr Vector2 kFaceRight[] = { { 10.0f, -17.0f }, { 4.0f, -6.0f }, { 0.0f, 9.0f }, { 9.0f, 0.0f } };
constexpr Vector2 kFaceMiddle[] = { { -5.0f, -6.0f }, { 5.0f, -6.0f }, { 0.0f, 9.0f } };
constexpr float kHaloWidth = 20.0f;
constexpr float kHaloHeight = 6.0f;
constexpr float kHaloY = 8.0f;
constexpr int kHaloSegments = 14;
constexpr float kHaloLine = 3.0f;
constexpr float kDockKeySize = 34.0f;
constexpr float kDockKeyGap = 14.0f;

// ---- 縛れる合図 ----
constexpr float kCircuitWidth = 8.0f;
constexpr float kCircuitGlow = 26.0f;
constexpr float kCircuitGlowAlpha = 0.25f;
constexpr float kCircuitRise = 130.0f;
constexpr float kCircuitFadeStart = 0.07f;
constexpr float kCircuitFadeEnd = 0.3f;
constexpr float kNodeSize = 16.0f;
constexpr float kButtonOpenSec = 0.18f;
constexpr float kLeafOpenSec = 0.18f;
constexpr float kTextDelaySec = 0.12f;
constexpr float kTextInSec = 0.08f;
constexpr int kLeafCount = 6;
constexpr float kLeafReach = 2.2f;
constexpr float kLeafTurn = 0.5f;
constexpr float kPulseAmount = 0.05f;
constexpr float kPulseHz = 3.5f;
constexpr float kButtonGlow = 60.0f;
constexpr float kButtonGlowAlpha = 0.35f;
constexpr float kWaveReach = 190.0f;
constexpr float kWaveWidth = 12.0f;
constexpr float kWaveSec = 0.35f;
constexpr float kLetterRatio = 1.12f;
constexpr float kTextGap = 0.62f;
constexpr float kOutlineRatio = 0.07f;
constexpr float kBlinkHz = 6.0f;
// 押してから縛るまでの待ちの上限と、縮み具合
constexpr float kPressedMaxSec = 0.9f;
constexpr float kPressedShrinkSec = 0.1f;
constexpr float kPressedScale = 0.82f;
constexpr float kMissedSec = 0.3f;
constexpr float kMissedDrop = 90.0f;

// ---- 核 ----
constexpr float kCorePopScale = 1.35f;
constexpr float kCoreHoldSec = 0.08f;
constexpr float kCoreSettleSec = 0.18f;
constexpr float kCoreEdge = 8.0f;
constexpr float kCoreReach = 0.7f;
constexpr float kCoreWire = 3.0f;
constexpr float kCoreGlow = 16.0f;
constexpr float kCoreGlowAlpha = 0.35f;
// ひし形が小さくなっても、ひびが線として見える太さ
constexpr float kCrackMinScale = 0.5f;
// 核が残っている間は、点にならずひし形に見える大きさ
constexpr float kCoreMinScale = 0.3f;
constexpr float kCoreHitSec = 0.2f;
constexpr float kCoreHitShake = 16.0f;
constexpr float kCoreHitScale = 0.18f;
constexpr float kCoreHitHz = 14.0f;
constexpr float kCrackFirst = 0.8f;
constexpr float kCrackSecond = 0.5f;
constexpr float kCrackWidth = 5.0f;
constexpr Vector2 kCrackA[] = { { -0.13f, -0.83f }, { 0.09f, -0.26f }, { -0.2f, 0.09f }, { 0.11f, 0.74f } };
constexpr Vector2 kCrackB[] = { { 0.74f, -0.11f }, { 0.17f, 0.04f }, { -0.2f, 0.09f }, { -0.7f, 0.26f } };
constexpr float kCoreWaveReach = 240.0f;
constexpr float kCoreWaveWidth = 22.0f;
constexpr float kCoreWaveSec = 0.3f;

// ---- 核が砕けた ----
// 花の形は、葉の長さを 1 とした割合
constexpr int kOuterCount = 8;
constexpr int kInnerCount = 6;
constexpr int kWirePetals = 3;
constexpr float kFlowerLeafWidth = 0.1f;
constexpr float kPetalLength = 0.83f;
constexpr float kPetalWidth = 0.19f;
constexpr float kPollenLength = 0.5f;
constexpr float kPollenWidth = 0.13f;
constexpr float kFlowerCore = 0.09f;
constexpr float kFlowerOpenSec = 0.16f;
constexpr float kPetalDelaySec = 0.04f;
constexpr float kPollenDelaySec = 0.08f;
constexpr float kFlowerTilt = -0.24f;
constexpr float kFlowerTurn = 0.7f;
constexpr float kWirePetalAlpha = 0.45f;
constexpr int kRayCount = 18;
constexpr float kRaySec = 0.4f;
constexpr float kRayStart = 0.3f;
constexpr float kRayReach = 1.4f;
constexpr float kRayLength = 0.3f;
constexpr float kRayWidth = 8.0f;
constexpr int kScatterCount = 72;
constexpr float kScatterReach = 1.75f;
constexpr float kScatterSquash = 0.7f;
constexpr float kScatterDrift = 50.0f;
constexpr float kScatterFall = 190.0f;
constexpr float kScatterSize = 14.0f;
constexpr float kScatterSizeRange = 26.0f;
constexpr float kScatterShrink = 0.6f;
constexpr float kScatterSpin = 4.5f;
constexpr float kScatterFade = 0.55f;
constexpr float kBreakTextInSec = 0.05f;
constexpr float kBreakTextFadeSec = 0.3f;
constexpr float kBreakTextMargin = 240.0f;

float CenterTextY(float centerY, float fontSize)
{
	return centerY - fontSize * kTextLineRatio * kHalf;
}

/** @brief 0〜1 の速い点滅。白く光らせる用 */
bool IsBlinkOn(float time)
{
	return std::sin(time * kBlinkHz * kTwoPi) > 0.0f;
}
} // namespace

void BondHud::Reset()
{
	phase_ = Phase::Idle;
	age_ = 0.0f;
	lastCore_ = 1.0f;
	sinceHit_ = kDone;
}

void BondHud::ChangePhase(Phase phase)
{
	phase_ = phase;
	age_ = 0.0f;
}

void BondHud::UpdatePhase(const HudTuning& tuning, const HudAssistState& assist, const HudBossState& boss)
{
	if (!boss.active)
	{
		if (phase_ != Phase::Idle)
		{
			Reset();
		}
		return;
	}
	if (boss.bound)
	{
		if (phase_ != Phase::Core)
		{
			ChangePhase(Phase::Core);
			lastCore_ = 1.0f;
			sinceHit_ = kDone;
		}
		if (boss.core01 < lastCore_)
		{
			sinceHit_ = 0.0f;
		}
		lastCore_ = boss.core01;
		return;
	}
	switch (phase_)
	{
	case Phase::Core:
		ChangePhase(boss.core01 <= 0.0f && !boss.breakInWorld ? Phase::Break : Phase::Idle);
		break;
	case Phase::Call:
		if (!assist.bindReady)
		{
			ChangePhase(assist.charge < assist.chargeMax ? Phase::Pressed : Phase::Missed);
		}
		break;
	case Phase::Pressed:
		if (age_ >= kPressedMaxSec)
		{
			ChangePhase(Phase::Idle);
		}
		break;
	case Phase::Missed:
		if (age_ >= kMissedSec)
		{
			ChangePhase(Phase::Idle);
		}
		break;
	case Phase::Break:
		if (age_ >= tuning.flowerHoldSec + tuning.flowerScatterSec)
		{
			ChangePhase(Phase::Idle);
		}
		break;
	case Phase::Idle:
		break;
	}
	if (assist.bindReady && phase_ != Phase::Call)
	{
		ChangePhase(Phase::Call);
	}
}

void BondHud::UpdatePosition(const HudTuning& tuning, const HudBossState& boss, float dt)
{
	const Vector2 anchor = { boss.screenX, boss.screenY };
	if (phase_ == Phase::Idle || phase_ == Phase::Break)
	{
		// 花は核があった所に置いたままにする
		return;
	}
	// 花がボスの体力に重ならない高さまで下げて、横も画面に収める
	core_ = { std::clamp(anchor.x, tuning.flowerRadius, HudCanvas::kScreenWidth - tuning.flowerRadius), (std::max)(anchor.y, tuning.flowerRadius + tuning.flowerTop) };
	const auto targetX = [&](float side) { return std::clamp(anchor.x + side * tuning.callOffsetX, tuning.callMinX, tuning.callMaxX); };
	const bool first = phase_ == Phase::Call && age_ <= 0.0f;
	// 端に寄ってボスと重なるなら、反対側へ回す
	if (first)
	{
		side_ = -1.0f;
	}
	const float room = std::fabs(targetX(side_) - anchor.x);
	if (room < tuning.callOffsetX * kHalf && std::fabs(targetX(-side_) - anchor.x) > room)
	{
		side_ = -side_;
	}
	const Vector2 target = { targetX(side_), std::clamp(anchor.y + tuning.callOffsetY, tuning.callMinY, tuning.callMaxY) };
	const float follow = first ? 1.0f : 1.0f - std::exp(-tuning.callFollow * dt);
	position_ = { position_.x + (target.x - position_.x) * follow, position_.y + (target.y - position_.y) * follow };
}

void BondHud::Update(HudCanvas& canvas, const HudTuning& tuning, const HudAssistState& assist, const HudBossState& boss, const Vector2& dock, bool usingGamepad, float dt)
{
	time_ += dt;
	age_ += dt;
	sinceHit_ += dt;
	sinceBud_ += dt;
	UpdatePhase(tuning, assist, boss);
	UpdatePosition(tuning, boss, dt);

	const int buds = assist.chargeMax > 0 ? (std::min)(assist.charge * kBudCount / assist.chargeMax, kBudCount) : (assist.remain01 <= 0.0f ? kBudCount : assist.remain01 <= kHalf ? 1 : 0);
	if (buds > openBuds_)
	{
		sinceBud_ = 0.0f;
	}
	openBuds_ = buds;
	if (assist.visible)
	{
		DrawDock(canvas, tuning, assist, dock, usingGamepad);
	}
	switch (phase_)
	{
	case Phase::Call:
		DrawCircuit(canvas, tuning, dock);
		DrawCall(canvas, tuning, assist, usingGamepad);
		break;
	case Phase::Pressed:
	case Phase::Missed:
		DrawCall(canvas, tuning, assist, usingGamepad);
		break;
	case Phase::Core:
		DrawCore(canvas, tuning, boss);
		break;
	case Phase::Break:
		DrawBreak(canvas, tuning);
		break;
	case Phase::Idle:
		break;
	}
}

void BondHud::DrawDock(HudCanvas& canvas, const HudTuning& tuning, const HudAssistState& assist, const Vector2& dock, bool usingGamepad) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const bool charging = assist.chargeMax > 0;
	// 縛っている間は、お供が出かけている
	const bool away = phase_ == Phase::Core || phase_ == Phase::Pressed;
	const float alpha = away ? kDockAway : 1.0f;
	const bool awake = openBuds_ > 0 && !away;
	shapes.Disc(dock, kDockRadius, WithAlpha(kInk, kDockAway + kHalf * alpha));
	shapes.Ring(dock, kDockRadius, kDockEdge, WithAlpha(awake && charging ? kVine : kDim, alpha));
	if (!charging)
	{
		// ボス戦以外は、輪が一周したら呼べる
		shapes.Ring(dock, kDockRadius, kDockEdge, kVine, 1.0f - std::clamp(assist.remain01, 0.0f, 1.0f));
	}

	const Pose face = { dock, 1.0f, 0.0f };
	const Vector4 skin = WithAlpha(awake ? kWarm : kDim, alpha);
	const auto place = [&](const auto& source, const Vector4& color)
	{
		std::array<Vector2, std::size(kFaceLeft)> points;
		const int count = static_cast<int>(std::size(source));
		for (int i = 0; i < count; ++i)
		{
			points[i] = face.At(source[i].x, source[i].y);
		}
		shapes.Polygon(points.data(), count, color);
	};
	place(kFaceLeft, skin);
	place(kFaceRight, skin);
	place(kFaceMiddle, skin);
	for (int i = 0; i < kHaloSegments; ++i)
	{
		const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kHaloSegments);
		const float b = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(kHaloSegments);
		shapes.Line(face.At(std::cos(a) * kHaloWidth, kHaloY + std::sin(a) * kHaloHeight), face.At(std::cos(b) * kHaloWidth, kHaloY + std::sin(b) * kHaloHeight), kHaloLine, skin);
	}

	// 耳のつぼみ。閉じている間は、設計図の線だけ
	for (int i = 0; i < kBudCount; ++i)
	{
		const float side = i == 0 ? -1.0f : 1.0f;
		const Vector2 root = { dock.x + kBudX * side, dock.y + kBudY };
		const float angle = -std::numbers::pi_v<float> * kHalf + kBudAngle * side;
		if (i < openBuds_ && !away)
		{
			const bool newest = i == openBuds_ - 1 || openBuds_ == kBudCount;
			const float pop = newest ? kBudPop * std::exp(-sinceBud_ * kBudPopRate) : 0.0f;
			Leaf(shapes, { root, (1.0f + pop) * tuning.dockBudScale, angle }, kBudLength);
		}
		else
		{
			for (const float open : { -kBudWireOpen, kBudWireOpen })
			{
				shapes.DashedLine(root, { root.x + std::cos(angle + open) * kBudWire, root.y + std::sin(angle + open) * kBudWire }, kBudWireWidth, 5.0f, 4.0f, WithAlpha(kCyan, alpha));
			}
		}
	}
	// 縛る合図が出ていない時は、呼べるボタンを印の横に小さく出す
	const bool callable = charging ? assist.charge >= assist.chargeMax : assist.remain01 <= 0.0f;
	if (callable && phase_ == Phase::Idle)
	{
		canvas.Icon(usingGamepad ? InputIcon::PadY : InputIcon::KeyQ, dock.x + kDockRadius + kDockKeyGap, dock.y - kDockKeySize * kHalf, kDockKeySize);
	}
}

void BondHud::DrawCircuit(HudCanvas& canvas, const HudTuning& tuning, const Vector2& dock) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const float fade = 1.0f - Progress(age_, tuning.callCircuitSec + kCircuitFadeStart, tuning.callCircuitSec + kCircuitFadeEnd);
	if (fade <= 0.0f)
	{
		return;
	}
	const float turnY = dock.y - kDockRadius - kCircuitRise;
	const Vector2 points[] = { { dock.x, dock.y - kDockRadius }, { dock.x, turnY }, { position_.x, turnY }, { position_.x, position_.y + tuning.callRadius } };
	float total = 0.0f;
	for (size_t i = 1; i < std::size(points); ++i)
	{
		total += (points[i] - points[i - 1]).Length();
	}
	float rest = total * Progress(age_, 0.0f, tuning.callCircuitSec);
	for (size_t i = 1; i < std::size(points) && rest > 0.0f; ++i)
	{
		const Vector2 d = points[i] - points[i - 1];
		const float length = d.Length();
		if (length <= 0.0f)
		{
			continue;
		}
		const float reach = (std::min)(rest, length);
		const Vector2 end = points[i - 1] + d * (reach / length);
		shapes.Line(points[i - 1], end, kCircuitGlow, WithAlpha(kCyan, fade * kCircuitGlowAlpha));
		shapes.Line(points[i - 1], end, kCircuitWidth, WithAlpha(kCyan, fade));
		// 先頭と角に、回路の端子
		const Vector2 box[] = { { end.x - kNodeSize * kHalf, end.y - kNodeSize * kHalf }, { end.x + kNodeSize * kHalf, end.y - kNodeSize * kHalf },
			{ end.x + kNodeSize * kHalf, end.y + kNodeSize * kHalf }, { end.x - kNodeSize * kHalf, end.y + kNodeSize * kHalf } };
		shapes.Polygon(box, static_cast<int>(std::size(box)), WithAlpha(kWhite, fade));
		rest -= length;
	}
}

void BondHud::DrawCall(HudCanvas& canvas, const HudTuning& tuning, const HudAssistState& assist, bool usingGamepad) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const bool pressed = phase_ == Phase::Pressed;
	const bool missed = phase_ == Phase::Missed;
	// 押した後は、開ききった形から縮む
	const float t = pressed || missed ? kDone : age_ - tuning.callCircuitSec;
	if (t <= 0.0f)
	{
		return;
	}
	const float lost = missed ? Progress(age_, 0.0f, kMissedSec) : 0.0f;
	const float alpha = 1.0f - lost;
	const float squeeze = pressed ? 1.0f - (1.0f - kPressedScale) * Progress(age_, 0.0f, kPressedShrinkSec) : 1.0f;
	const float scale = EaseBack(Progress(t, 0.0f, kButtonOpenSec)) * squeeze;
	const float leafOpen = EaseBack(Progress(t, tuning.callLeafDelaySec, tuning.callLeafDelaySec + kLeafOpenSec));
	const float radius = tuning.callRadius;
	const Vector2 center = position_;

	// 開いた瞬間だけ広がる輪
	const float wave = Progress(t, 0.0f, kWaveSec);
	if (wave < 1.0f)
	{
		shapes.Ring(center, radius + kWaveReach * EaseOut(wave), kWaveWidth * (1.0f - wave), WithAlpha(kCyan, 1.0f - wave));
	}
	for (int i = 0; i < kLeafCount; ++i)
	{
		// 間に合わなければ、葉がしおれて落ちる
		const float angle = kTwoPi * static_cast<float>(i) / static_cast<float>(kLeafCount) + kLeafTurn + lost * (Noise(i, 0) - kHalf);
		const float drop = kMissedDrop * lost * lost * (kHalf + Noise(i, 1));
		Leaf(shapes, { { center.x, center.y + drop }, scale * leafOpen, angle }, radius * kLeafReach, alpha);
	}
	const float beat = pressed || missed ? 0.0f : kPulseAmount * std::sin(t * kPulseHz * kTwoPi) * leafOpen;
	const float size = radius * scale * (1.0f + beat);
	shapes.DiscGlow(center, size, kButtonGlow * scale, WithAlpha(pressed ? kVine : kWarm, kButtonGlowAlpha * alpha));
	const bool hurry = !pressed && !missed && assist.windowSec <= tuning.callBlinkSec && IsBlinkOn(time_);
	const float remain = pressed ? 1.0f : assist.window01;
	Ticks(shapes, center, radius, scale, missed ? 0.0f : remain, WithAlpha(hurry ? kWhite : kCyan, alpha), WithAlpha(hurry ? kWhite : kVine, alpha));
	Button(shapes, center, size, WithAlpha(pressed ? kVine : kWarm, alpha));
	canvas.SetAlpha(alpha);
	const float letter = size * kLetterRatio;
	canvas.Text(usingGamepad ? "Y" : "Q", center.x, CenterTextY(center.y, letter), letter, pressed ? kVine : kWarm, TextAlign::Center, false, 0.0f, GlyphRole::Number);
	if (!pressed && !missed)
	{
		canvas.SetAlpha(Progress(t, kTextDelaySec, kTextDelaySec + kTextInSec));
		canvas.Text("縛れ", center.x, center.y + radius * (1.0f + kTextGap), tuning.callFontSize, kBone, TextAlign::Center, false, 0.0f, GlyphRole::Heading, tuning.callFontSize * kOutlineRatio);
	}
	canvas.SetAlpha(1.0f);
}

void BondHud::DrawCore(HudCanvas& canvas, const HudTuning& tuning, const HudBossState& boss) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const float hit = 1.0f - Progress(sinceHit_, 0.0f, kCoreHitSec);
	const float settle = EaseBack(Progress(age_, kCoreHoldSec, kCoreHoldSec + kCoreSettleSec));
	const float scale = (kCorePopScale + (1.0f - kCorePopScale) * settle) * (1.0f + kCoreHitScale * hit);
	const float radius = tuning.callRadius;
	const Vector2 center = { position_.x + kCoreHitShake * hit * std::sin(time_ * kCoreHitHz * kTwoPi), position_.y };
	const bool blink = boss.bindRemainingSec <= tuning.callBlinkSec && IsBlinkOn(time_);
	const float wave = Progress(age_, 0.0f, kCoreWaveSec);
	if (wave < 1.0f)
	{
		shapes.Ring(center, radius + kCoreWaveReach * EaseOut(wave), kCoreWaveWidth * (1.0f - wave), WithAlpha(kWhite, 1.0f - wave));
	}
	Ticks(shapes, center, radius, scale, boss.bindRemain01, blink ? kWhite : kCyan, blink ? kWhite : kVine);
	shapes.Ring(center, radius * scale, kCoreEdge * scale, blink ? kWhite : kVine);

	// 元の大きさは設計図の線で残して、中身のひし形が縮む
	const float full = radius * kCoreReach * scale;
	const float rest = full * std::lerp(kCoreMinScale, 1.0f, std::sqrt(std::clamp(boss.core01, 0.0f, 1.0f)));
	const Pose wire = { center, full, 0.0f };
	const Pose body = { center, rest, 0.0f };
	const Vector2 frame[] = { wire.At(0.0f, -1.0f), wire.At(1.0f, 0.0f), wire.At(0.0f, 1.0f), wire.At(-1.0f, 0.0f) };
	for (size_t i = 0; i < std::size(frame); ++i)
	{
		shapes.DashedLine(frame[i], frame[(i + 1) % std::size(frame)], kCoreWire, 10.0f, 6.0f, kCyan);
	}
	const Vector2 gem[] = { body.At(0.0f, -1.0f), body.At(1.0f, 0.0f), body.At(0.0f, 1.0f), body.At(-1.0f, 0.0f) };
	shapes.Glow(gem, static_cast<int>(std::size(gem)), WithAlpha(kCyan, kCoreGlowAlpha), kCoreGlow * scale);
	shapes.Polygon(gem, static_cast<int>(std::size(gem)), kWhite);
	const auto crack = [&](const auto& points)
	{
		for (size_t i = 1; i < std::size(points); ++i)
		{
			shapes.Line(body.At(points[i - 1].x, points[i - 1].y), body.At(points[i].x, points[i].y), kCrackWidth * (std::max)(rest / full, kCrackMinScale) * scale, kInk);
		}
	};
	if (boss.core01 < kCrackFirst)
	{
		crack(kCrackA);
	}
	if (boss.core01 < kCrackSecond)
	{
		crack(kCrackB);
	}
	canvas.SetAlpha(Progress(age_, kTextDelaySec, kTextDelaySec + kTextInSec));
	canvas.Text("核を斬れ", center.x, position_.y + radius * (1.0f + kTextGap), tuning.coreFontSize, blink ? kWhite : kBone, TextAlign::Center, false, 0.0f, GlyphRole::Heading, tuning.coreFontSize * kOutlineRatio);
	canvas.SetAlpha(1.0f);
}

void BondHud::DrawBreak(HudCanvas& canvas, const HudTuning& tuning) const
{
	HudShapeBatch& shapes = canvas.Shapes();
	const float size = tuning.flowerRadius;
	const float rays = Progress(age_, 0.0f, kRaySec);
	if (rays < 1.0f)
	{
		for (int i = 0; i < kRayCount; ++i)
		{
			const float angle = kTwoPi * static_cast<float>(i) / static_cast<float>(kRayCount);
			const Vector2 direction = { std::cos(angle), std::sin(angle) };
			const float from = size * (kRayStart + kRayReach * EaseOut(rays));
			const float to = from + size * kRayLength * (1.0f - rays);
			shapes.Line({ core_.x + direction.x * from, core_.y + direction.y * from }, { core_.x + direction.x * to, core_.y + direction.y * to }, kRayWidth, i % 3 == 0 ? kCyan : kVine);
		}
	}
	if (age_ < tuning.flowerHoldSec)
	{
		const float turn = kFlowerTilt + age_ * kFlowerTurn;
		const float leaf = EaseBack(Progress(age_, 0.0f, kFlowerOpenSec));
		const float petal = EaseBack(Progress(age_, kPetalDelaySec, kPetalDelaySec + kFlowerOpenSec));
		const float pollen = EaseBack(Progress(age_, kPollenDelaySec, kPollenDelaySec + kFlowerOpenSec));
		constexpr float kOuterStep = kTwoPi / static_cast<float>(kOuterCount);
		constexpr float kInnerStep = kTwoPi / static_cast<float>(kInnerCount);
		for (int i = 0; i < kOuterCount; ++i)
		{
			Petal(shapes, { core_, leaf, turn + kOuterStep * (static_cast<float>(i) + kHalf) }, size, size * kFlowerLeafWidth, kLeafLight, kLeafDark);
		}
		for (int i = 0; i < kOuterCount; ++i)
		{
			// 一部はまだ設計図のまま。データから実体になる途中
			const bool wire = i < kWirePetals;
			const Pose pose = { core_, petal, turn + kOuterStep * static_cast<float>(i) };
			Petal(shapes, pose, size * kPetalLength, size * kPetalWidth, kPetalLight, kPetalDark, wire ? kWirePetalAlpha : 1.0f);
			if (wire)
			{
				const Vector2 tip = pose.At(size * kPetalLength, 0.0f);
				for (const float side : { -1.0f, 1.0f })
				{
					const Vector2 belly = pose.At(size * kPetalLength * kHalf, size * kPetalWidth * side);
					shapes.DashedLine(core_, belly, kCoreWire, 12.0f, 6.0f, kCyan);
					shapes.DashedLine(belly, tip, kCoreWire, 12.0f, 6.0f, kCyan);
				}
			}
		}
		for (int i = 0; i < kInnerCount; ++i)
		{
			Petal(shapes, { core_, pollen, turn + kInnerStep * (static_cast<float>(i) + kHalf) }, size * kPollenLength, size * kPollenWidth, kPollenLight, kPollenDark);
		}
		const Pose seed = { core_, pollen * size * kFlowerCore, 0.0f };
		const Vector2 gem[] = { seed.At(0.0f, -1.0f), seed.At(1.0f, 0.0f), seed.At(0.0f, 1.0f), seed.At(-1.0f, 0.0f) };
		shapes.Glow(gem, static_cast<int>(std::size(gem)), kWhite, kCoreGlow);
		shapes.Polygon(gem, static_cast<int>(std::size(gem)), kWhite);
	}
	else
	{
		const float fly = Progress(age_, tuning.flowerHoldSec, tuning.flowerHoldSec + tuning.flowerScatterSec);
		const float fade = 1.0f - Progress(fly, kScatterFade, 1.0f);
		const Vector4 colors[] = { kPetalLight, kPollenDark, kSky, kPollenLight };
		for (int i = 0; i < kScatterCount; ++i)
		{
			const float angle = Noise(i, 0) * kTwoPi;
			const float reach = size * (0.15f + kScatterReach * Noise(i, 1) * EaseOut(fly));
			const Vector2 at = { core_.x + std::cos(angle) * reach + fly * kScatterDrift, core_.y + std::sin(angle) * reach * kScatterSquash + fly * fly * kScatterFall };
			const float piece = (kScatterSize + kScatterSizeRange * Noise(i, 2)) * (1.0f - fly * kScatterShrink);
			const Pose pose = { at, piece, angle + fly * kScatterSpin };
			if (i % 3 == 0)
			{
				Leaf(shapes, pose, 1.4f, fade);
				continue;
			}
			const Vector2 flake[] = { pose.At(0.0f, -1.0f), pose.At(0.6f, 0.0f), pose.At(0.0f, 0.7f), pose.At(-0.6f, 0.0f) };
			shapes.Polygon(flake, static_cast<int>(std::size(flake)), WithAlpha(colors[i % std::size(colors)], fade));
		}
	}
	// 文字は花と敵を避けて横に出す
	const float textX = std::clamp(core_.x + side_ * tuning.breakTextOffsetX, kBreakTextMargin, HudCanvas::kScreenWidth - kBreakTextMargin);
	canvas.SetAlpha(Progress(age_, 0.0f, kBreakTextInSec) * (1.0f - Progress(age_, tuning.breakTextSec - kBreakTextFadeSec, tuning.breakTextSec)));
	canvas.Text("核 破壊", textX, CenterTextY(core_.y, tuning.breakFontSize), tuning.breakFontSize, kBone, TextAlign::Center, false, 0.0f, GlyphRole::Heading, tuning.breakFontSize * kOutlineRatio);
	canvas.SetAlpha(1.0f);
}
