#include "GameHud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

#include "time/TimeManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
using KCE::TextAlign;
using KCE::Vector3;
using KCE::Vector4;

constexpr float kMaxDt = 0.1f;
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float kHalf = 0.5f;
constexpr float kEpsilon = 0.0001f;

// ---- 共通の色（濃紺・シアン・白が基調。シアンなどは HudTuning） ----
const Vector4 kWhite = { 1.0f, 1.0f, 1.0f, 1.0f };
const Vector4 kBarBackAlpha = { 0.0f, 0.0f, 0.0f, 0.88f };

// ゲージの塗りは、シアンから右端の白へ向かう段で作る
constexpr int kFillStrips = 8;
// 本体の上半分に重ねる白いハイライトの濃さと高さの割合
constexpr float kHighlightAlpha = 0.28f;
constexpr float kHighlightRatio = 0.4f;
// 枠と塗りの間の隙間（px）
constexpr float kInset = 2.0f;
// 被弾のフラッシュの最大の白さ
constexpr float kFlashStrength = 0.75f;
// 低体力の点滅の明るさの幅（1 - これ 〜 1）
constexpr float kLowBlinkDepth = 0.35f;
constexpr float kHpTextGap = 6.0f;

// ---- ボス ----
constexpr const char* kBossName = "バグの親玉";
constexpr const char* kBossPhase2Label = "PHASE 2";
constexpr float kBossAppearSec = 0.35f;
constexpr float kPhase2LineScale = 1.6f;
constexpr float kBossGap = 8.0f;
constexpr float kBossMarkerWidth = 3.0f;
constexpr float kBossNameGap = 8.0f;
constexpr float kBossDownFontSize = 34.0f;
constexpr float kBossDownBlinkHz = 3.0f;
constexpr float kBossDownBlinkBase = 0.6f;
constexpr float kBossDownBlinkAmp = 0.4f;
constexpr float kBossPhaseLabelFontSize = 22.0f;
constexpr float kStaggerNearBlinkHz = 4.0f;

// ---- お供 ----
constexpr float kAssistTextGap = 6.0f;
constexpr float kAssistKeyFontSize = 16.0f;
constexpr float kAssistKeyHeight = 24.0f;
constexpr float kAssistLabelWidth = 56.0f;
constexpr float kAssistKeyGap = 6.0f;

// ---- コンボ ----
constexpr float kComboFadeSec = 0.4f;
constexpr float kComboHitLabelRatio = 0.4f;
constexpr float kComboLineGap = 4.0f;
constexpr const char* kComboHitLabel = "HIT";

// ---- チュートリアル ----
constexpr float kPanelPadding = 28.0f;
constexpr float kPanelAccentWidth = 6.0f;
constexpr float kGlowStrength = 0.4f;
constexpr float kSkipLabelGap = 6.0f;
constexpr float kSkipLabelFontSize = 22.0f;
constexpr float kScreenMargin = 40.0f;
// 文字幅の見積もり（キーの絵の幅用）。英大文字の幅 ≒ 文字の大きさ × これ
constexpr float kGlyphWidthRatio = 0.68f;
constexpr float kKeyPadX = 12.0f;
constexpr float kKeyMinWidth = 40.0f;
constexpr float kKeyGap = 8.0f;
// 角を落とす大きさ（キーの高さに対する割合）。キーボードは小さく、パッドのボタンは大きく（丸ふう）
constexpr float kKeyChamfer = 0.18f;
constexpr float kPadChamfer = 0.34f;
// キーの下に敷く、立体感の濃い帯の高さ
constexpr float kKeyDepth = 4.0f;

/** @brief 操作の種類ごとのボタン表示（キーボード / パッド）。nullptr で終わる */
struct ActionKeys
{
	const char* action;
	const char* keyboard[5];
	const char* pad[4];
};
constexpr ActionKeys kActionKeys[] = {
	{ "move", { "W", "A", "S", "D", nullptr }, { "L-STICK", nullptr } },
	{ "attack", { "J", "CLICK", nullptr }, { "X", nullptr } },
	{ "dodge", { "SPACE", "SHIFT", nullptr }, { "A", nullptr } },
	{ "parry", { "K", "R-CLICK", nullptr }, { "B", "LB", nullptr } },
};

Vector4 ColorOf(const Vector3& rgb, float alpha = 1.0f)
{
	return { rgb.x, rgb.y, rgb.z, alpha };
}

Vector4 Scaled(const Vector4& color, float scale)
{
	return { color.x * scale, color.y * scale, color.z * scale, color.w };
}

Vector4 Lerp(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

/** @brief 枠線だけの四角（内側に太さを取る） */
void Outline(HudCanvas& canvas, float x, float y, float w, float h, float t, const Vector4& color)
{
	canvas.Rect(x, y, w, t, color);
	canvas.Rect(x, y + h - t, w, t, color);
	canvas.Rect(x, y + t, t, h - t * 2.0f, color);
	canvas.Rect(x + w - t, y + t, t, h - t * 2.0f, color);
}

/** @brief 四隅を c だけ落とした四角（矩形2枚の重ね。角丸ふう） */
void Chamfer(HudCanvas& canvas, float x, float y, float w, float h, float c, const Vector4& color)
{
	canvas.Rect(x + c, y, w - c * 2.0f, h, color);
	canvas.Rect(x, y + c, w, h - c * 2.0f, color);
}

/**
 * @brief 線の枠と、濃紺の台と、シアンから白への塗り（と白い残り）で、ゲージを1本描く。
 * @param accent 塗りの左端の色（右端は白。fillWhiteEnd が false なら全部この色）
 */
void DrawBar(HudCanvas& canvas, float x, float y, float width, float height, float line,
	float fill, float trail, const Vector4& accent, bool fillWhiteEnd, float flash01, const Vector4& lineColor, const Vector4& navy)
{
	canvas.Rect(x, y, width, height, navy);
	const float ix = x + kInset;
	const float iy = y + kInset;
	const float iw = width - kInset * 2.0f;
	const float ih = height - kInset * 2.0f;
	canvas.Rect(ix, iy, iw * std::clamp(trail, 0.0f, 1.0f), ih, kWhite);

	// 塗り。段ごとにシアン→白へ色を変える
	const float fillWidth = iw * std::clamp(fill, 0.0f, 1.0f);
	const float stripWidth = iw / static_cast<float>(kFillStrips);
	for (int i = 0; i < kFillStrips; ++i)
	{
		const float left = stripWidth * static_cast<float>(i);
		if (left >= fillWidth)
		{
			break;
		}
		const float t = fillWhiteEnd ? static_cast<float>(i) / static_cast<float>(kFillStrips - 1) : 0.0f;
		canvas.Rect(ix + left, iy, (std::min)(stripWidth, fillWidth - left) + (i + 1 < kFillStrips ? 1.0f : 0.0f), ih, Lerp(accent, kWhite, t * kHalf));
	}
	// 上半分のハイライト
	canvas.Rect(ix, iy, fillWidth, ih * kHighlightRatio, { 1.0f, 1.0f, 1.0f, kHighlightAlpha });
	if (flash01 > 0.0f)
	{
		canvas.Rect(ix, iy, iw, ih, { 1.0f, 1.0f, 1.0f, flash01 * kFlashStrength });
	}
	Outline(canvas, x, y, width, height, line, lineColor);
}

/** @brief キー名の文字の幅の見積もり（TextSprite から幅は取れないので文字数で出す） */
float EstimateTextWidth(const char* text, float fontSize)
{
	return static_cast<float>(std::strlen(text)) * fontSize * kGlyphWidthRatio;
}

/**
 * @brief キーの絵（角を落とした四角に、枠線とキー名）を1つ描く。
 * @param pad 真ならパッドのボタン（角を大きく落として丸ふうにする）
 * @return 描いたキーの幅
 */
float DrawKey(HudCanvas& canvas, float x, float y, float height, float fontSize, const char* label, bool pad, float line, const Vector4& cyan, const Vector4& navy)
{
	const float width = (std::max)(EstimateTextWidth(label, fontSize) + kKeyPadX * 2.0f, pad ? height : kKeyMinWidth);
	const float c = height * (pad ? kPadChamfer : kKeyChamfer);
	// 立体感の帯 → 枠線 → 台 の順に重ねる
	Chamfer(canvas, x, y + kKeyDepth, width, height, c, Scaled(cyan, kHalf));
	Chamfer(canvas, x, y, width, height, c, cyan);
	Chamfer(canvas, x + line, y + line, width - line * 2.0f, height - line * 2.0f, (std::max)(c - line, 0.0f), navy);
	canvas.Text(label, x + width * kHalf, y + (height - fontSize) * kHalf, fontSize, kWhite, TextAlign::Center, false);
	return width;
}
} // namespace

bool GameHud::Initialize(KCE::SceneManager* sceneManager)
{
	tuning_.Load("json/ui/hud_tuning.json");
	return canvas_.Initialize(sceneManager);
}

void GameHud::UpdateDelayBar(DelayBar& bar, float target, float dt) const
{
	target = std::clamp(target, 0.0f, 1.0f);
	if (!bar.initialized)
	{
		bar.fill = target;
		bar.trail = target;
		bar.hold = 0.0f;
		bar.initialized = true;
		return;
	}
	// 減ったら、白い残りは少し待ってから追いかける
	if (target < bar.fill - kEpsilon)
	{
		bar.hold = tuning_.trailDelaySec;
	}
	bar.fill = target;
	if (target >= bar.trail)
	{
		// 回復したら残りも一緒に伸びる
		bar.trail = target;
		bar.hold = 0.0f;
	}
	else if (bar.hold > 0.0f)
	{
		bar.hold -= dt;
	}
	else
	{
		bar.trail = (std::max)(target, bar.trail - tuning_.trailSpeed * dt);
	}
}

void GameHud::Update(const HudFrame& frame)
{
	const float dt = (std::min)(KCE::TimeManager::GetInstance().GetDeltaTime(KCE::UIClock()), kMaxDt);
	time_ += dt;

	canvas_.Begin();
	SubmitPlayer(frame.player, dt);
	SubmitAssist(frame.assist);
	SubmitBoss(frame.boss, dt);
	SubmitCombo(dt);
	SubmitTutorial(frame.tutorial, dt);
}

void GameHud::Draw()
{
	canvas_.Draw();
}

void GameHud::NotifyPlayerHit()
{
	// 時間切れで 0 に戻っていれば、1 から数え直す
	comboCount_ = comboTimer_ > 0.0f ? comboCount_ + 1 : 1;
	comboTimer_ = tuning_.comboTimeoutSec;
	comboPop_ = 0.0f;
}

void GameHud::ResetCombo()
{
	comboCount_ = 0;
	comboTimer_ = 0.0f;
}

// ------------------------------------------------------------
// プレイヤーの体力バー
// ------------------------------------------------------------
void GameHud::SubmitPlayer(const HudPlayerState& player, float dt)
{
	if (!player.visible)
	{
		prevPlayerHp_ = -1;
		playerBar_.initialized = false;
		return;
	}
	const float ratio = player.maxHp > 0 ? static_cast<float>(player.hp) / static_cast<float>(player.maxHp) : 0.0f;
	// 被弾（HP が減った）で光る。回復では光らない
	if (prevPlayerHp_ >= 0 && player.hp < prevPlayerHp_)
	{
		playerFlash_ = tuning_.hitFlashSec;
	}
	prevPlayerHp_ = player.hp;
	playerFlash_ = (std::max)(playerFlash_ - dt, 0.0f);
	UpdateDelayBar(playerBar_, ratio, dt);

	// 低体力は赤で点滅。そうでなければシアンから白
	const bool low = ratio <= tuning_.lowHpRatio;
	Vector4 accent = ColorOf(low ? tuning_.danger : tuning_.cyan);
	if (low && tuning_.lowHpBlinkHz > 0.0f)
	{
		const float wave = kHalf + kHalf * std::sin(time_ * tuning_.lowHpBlinkHz * kTwoPi);
		accent = Scaled(accent, 1.0f - kLowBlinkDepth * wave);
	}

	const KCE::Vector2 origin = HudCanvas::Resolve(HudAnchor::BottomLeft, tuning_.playerBarMarginX, -tuning_.playerBarMarginY - tuning_.playerBarHeight);
	const float flash01 = tuning_.hitFlashSec > 0.0f ? playerFlash_ / tuning_.hitFlashSec : 0.0f;
	DrawBar(canvas_, origin.x, origin.y, tuning_.playerBarWidth, tuning_.playerBarHeight, tuning_.lineThickness,
		playerBar_.fill, playerBar_.trail, accent, !low, flash01, ColorOf(low ? tuning_.danger : tuning_.cyan), ColorOf(tuning_.navy, kBarBackAlpha.w));

	// 数字は小さく、右端に
	char text[32];
	std::snprintf(text, sizeof(text), "%d / %d", (std::max)(player.hp, 0), player.maxHp);
	canvas_.Text(text, origin.x + tuning_.playerBarWidth, origin.y - tuning_.hpTextFontSize - kHpTextGap, tuning_.hpTextFontSize, kWhite, TextAlign::Right);
}

// ------------------------------------------------------------
// お供の支援
// ------------------------------------------------------------
void GameHud::SubmitAssist(const HudAssistState& assist)
{
	if (!assist.visible)
	{
		return;
	}
	const bool ready = assist.remainingSec <= 0.0f;
	const KCE::Vector2 origin = HudCanvas::Resolve(HudAnchor::BottomLeft, tuning_.playerBarMarginX,
		-tuning_.playerBarMarginY - tuning_.playerBarHeight - tuning_.assistOffsetY);
	const Vector4 cyan = ColorOf(tuning_.cyan);
	const Vector4 color = ready ? cyan : ColorOf(tuning_.dim);

	// 細い線のバー。溜まって満タンで READY
	const float fill = ready ? 1.0f : 1.0f - std::clamp(assist.remain01, 0.0f, 1.0f);
	canvas_.Rect(origin.x, origin.y, tuning_.assistBarWidth, tuning_.assistBarHeight, ColorOf(tuning_.navy, kBarBackAlpha.w));
	canvas_.Rect(origin.x + kInset, origin.y + kInset, (tuning_.assistBarWidth - kInset * 2.0f) * fill, tuning_.assistBarHeight - kInset * 2.0f, color);
	Outline(canvas_, origin.x, origin.y, tuning_.assistBarWidth, tuning_.assistBarHeight, 1.0f, color);

	// 「支援」+ キー（Q / Y）+ 状態
	const float textY = origin.y - tuning_.assistFontSize - kAssistTextGap;
	canvas_.Text("支援", origin.x, textY, tuning_.assistFontSize, kWhite);
	float kx = origin.x + kAssistLabelWidth;
	kx += DrawKey(canvas_, kx, textY + (tuning_.assistFontSize - kAssistKeyHeight) * kHalf, kAssistKeyHeight, kAssistKeyFontSize, "Q", false, 1.0f, color, ColorOf(tuning_.navy)) + kAssistKeyGap;
	DrawKey(canvas_, kx, textY + (tuning_.assistFontSize - kAssistKeyHeight) * kHalf, kAssistKeyHeight, kAssistKeyFontSize, "Y", true, 1.0f, color, ColorOf(tuning_.navy));
	char text[24];
	if (ready)
	{
		std::snprintf(text, sizeof(text), "READY");
	}
	else
	{
		std::snprintf(text, sizeof(text), "%.1f s", assist.remainingSec);
	}
	canvas_.Text(text, origin.x + tuning_.assistBarWidth, textY, tuning_.assistFontSize, color, TextAlign::Right);
}

// ------------------------------------------------------------
// ボス
// ------------------------------------------------------------
void GameHud::SubmitBoss(const HudBossState& boss, float dt)
{
	if (!boss.active)
	{
		bossWasActive_ = false;
		bossBar_.initialized = false;
		bossAppear_ = 0.0f;
		return;
	}
	if (!bossWasActive_)
	{
		bossWasActive_ = true;
		bossAppear_ = 0.0f;
	}
	bossAppear_ = (std::min)(bossAppear_ + dt, kBossAppearSec);
	canvas_.SetAlpha(bossAppear_ / kBossAppearSec);

	const float hpRatio = boss.maxHp > 0 ? static_cast<float>(boss.hp) / static_cast<float>(boss.maxHp) : 0.0f;
	UpdateDelayBar(bossBar_, hpRatio, dt);

	const float width = tuning_.bossBarWidth;
	const float x0 = (HudCanvas::kScreenWidth - width) * kHalf;
	const float y0 = tuning_.bossBarTop;
	const Vector4 navy = ColorOf(tuning_.navy, kBarBackAlpha.w);
	// フェーズ2は枠も塗りも赤で、線が太くなる
	const Vector4 phaseColor = ColorOf(boss.phase2 ? tuning_.bossPhase2Color : tuning_.cyan);
	const float line = tuning_.lineThickness * (boss.phase2 ? kPhase2LineScale : 1.0f);

	// 名前（白）とフェーズ
	canvas_.Text(kBossName, x0, y0 - tuning_.bossNameFontSize - kBossNameGap, tuning_.bossNameFontSize, kWhite, TextAlign::Left, true, 0.0f, true);
	if (boss.phase2)
	{
		canvas_.Text(kBossPhase2Label, x0 + width, y0 - kBossPhaseLabelFontSize - kBossNameGap, kBossPhaseLabelFontSize, phaseColor, TextAlign::Right);
	}

	// 体力バー。フェーズ移行の位置に目印
	DrawBar(canvas_, x0, y0, width, tuning_.bossBarHeight, line, bossBar_.fill, bossBar_.trail, phaseColor, !boss.phase2, 0.0f, phaseColor, navy);
	if (!boss.phase2)
	{
		canvas_.Rect(x0 + width * boss.phase2HpRatio - kBossMarkerWidth * kHalf, y0, kBossMarkerWidth, tuning_.bossBarHeight, { 1.0f, 1.0f, 1.0f, 0.9f });
	}

	// 崩しゲージ（細い線）。ダウン中は残りの時間が減っていく。満タン近くは白く点滅
	const float gy = y0 + tuning_.bossBarHeight + kBossGap;
	float gaugeFill = boss.stagger01;
	Vector4 gaugeColor = ColorOf(tuning_.cyan);
	if (boss.down)
	{
		gaugeFill = boss.downRemain01;
		gaugeColor = boss.riseWarning ? ColorOf(tuning_.danger) : kWhite;
	}
	else if (boss.stagger01 >= tuning_.staggerNearRatio)
	{
		const float blink = kHalf + kHalf * std::sin(time_ * kStaggerNearBlinkHz * kTwoPi);
		gaugeColor = Lerp(ColorOf(tuning_.cyan), kWhite, blink);
	}
	canvas_.Rect(x0, gy, width, tuning_.bossGaugeHeight, navy);
	canvas_.Rect(x0 + kInset, gy + kInset, (width - kInset * 2.0f) * std::clamp(gaugeFill, 0.0f, 1.0f), tuning_.bossGaugeHeight - kInset * 2.0f, gaugeColor);
	Outline(canvas_, x0, gy, width, tuning_.bossGaugeHeight, 1.0f, phaseColor);

	if (boss.down)
	{
		// DOWN! の点滅。復帰の予兆の間は赤
		const float blink = kBossDownBlinkBase + kBossDownBlinkAmp * std::sin(boss.downElapsed * kBossDownBlinkHz * kTwoPi);
		Vector4 textColor = boss.riseWarning ? ColorOf(tuning_.danger) : ColorOf(tuning_.cyan);
		textColor.w = blink;
		canvas_.Text(boss.riseWarning ? "RECOVERING..." : "DOWN!", HudCanvas::kScreenWidth * kHalf, gy + tuning_.bossGaugeHeight + kBossGap, kBossDownFontSize, textColor, TextAlign::Center, true, 0.0f, true);
	}
	canvas_.SetAlpha(1.0f);
}

// ------------------------------------------------------------
// コンボのヒット数
// ------------------------------------------------------------
void GameHud::SubmitCombo(float dt)
{
	if (comboTimer_ > 0.0f)
	{
		comboTimer_ -= dt;
		if (comboTimer_ <= 0.0f)
		{
			comboCount_ = 0;
		}
	}
	comboPop_ = (std::min)(comboPop_ + dt, tuning_.comboPopSec);
	if (comboCount_ < tuning_.comboMinShow)
	{
		return;
	}
	// 消える直前はフェードアウト
	canvas_.SetAlpha(std::clamp(comboTimer_ / kComboFadeSec, 0.0f, 1.0f));

	// 当てるほど大きく。当てた瞬間は膨らんで戻る
	const float popT = tuning_.comboPopSec > 0.0f ? 1.0f - comboPop_ / tuning_.comboPopSec : 0.0f;
	const float baseSize = (std::min)(tuning_.comboBaseFontSize + tuning_.comboGrowPerHit * static_cast<float>(comboCount_), tuning_.comboMaxFontSize);
	const float size = baseSize * (1.0f + tuning_.comboPopScale * popT);

	const KCE::Vector2 pos = HudCanvas::Resolve(HudAnchor::TopRight, -tuning_.comboMarginX, HudCanvas::kScreenHeight * tuning_.comboYRatio);
	char number[16];
	std::snprintf(number, sizeof(number), "%d", comboCount_);
	// 数字は白で太く、下にシアンの線と HIT
	canvas_.Text(number, pos.x, pos.y, size, kWhite, TextAlign::Right, true, 0.0f, true);
	const float labelSize = size * kComboHitLabelRatio;
	const float lineY = pos.y + size + kComboLineGap;
	const float lineWidth = EstimateTextWidth(number, size);
	canvas_.Rect(pos.x - lineWidth, lineY, lineWidth, tuning_.lineThickness, ColorOf(tuning_.cyan));
	canvas_.Text(kComboHitLabel, pos.x, lineY + kComboLineGap, labelSize, ColorOf(tuning_.cyan), TextAlign::Right, true, 0.0f, true);
	canvas_.SetAlpha(1.0f);
}

// ------------------------------------------------------------
// チュートリアルの指示パネルとスキップ
// ------------------------------------------------------------
void GameHud::SubmitTutorial(const HudTutorialState& tutorial, float dt)
{
	if (!tutorial.visible)
	{
		prevTutorialStep_ = -1;
		return;
	}
	// 手順が変わったとき・成功したとき（回数が増えた / 成功の間に入った）に一瞬光る
	if (tutorial.stepIndex != prevTutorialStep_ ||
		(tutorial.holding && !prevTutorialHolding_) || tutorial.progress > prevTutorialProgress_)
	{
		tutorialGlow_ = 0.0f;
	}
	prevTutorialStep_ = tutorial.stepIndex;
	prevTutorialProgress_ = tutorial.progress;
	prevTutorialHolding_ = tutorial.holding;
	tutorialGlow_ = (std::min)(tutorialGlow_ + dt, tuning_.tutorialGlowSec);

	// 出入り。出だしは0から濃くなり、成功のあとは終わりに向けて薄くなる（少し横へ滑る）
	const float fadeSec = (std::max)(tutorial.fadeSec, kEpsilon);
	float alpha = std::clamp(tutorial.stepElapsed / fadeSec, 0.0f, 1.0f);
	if (tutorial.holding)
	{
		alpha = (std::min)(alpha, 1.0f - std::clamp((tutorial.holdElapsed - (tutorial.holdSec - fadeSec)) / fadeSec, 0.0f, 1.0f));
	}
	const float slide = (1.0f - alpha) * tuning_.tutorialSlide;
	canvas_.SetAlpha(alpha);

	const Vector4 cyan = ColorOf(tuning_.cyan);
	const Vector4 navy = ColorOf(tuning_.navy);
	const float width = tuning_.tutorialPanelWidth;
	const float height = tuning_.tutorialPanelHeight;
	const float px = (HudCanvas::kScreenWidth - width) * kHalf - slide;
	const float py = tuning_.tutorialPanelTop;

	// ほぼ不透明の濃紺に、シアンの細い枠線と太い帯。光る間は白い光が走る
	canvas_.Rect(px, py, width, height, { navy.x, navy.y, navy.z, tuning_.tutorialPanelAlpha });
	Outline(canvas_, px, py, width, height, tuning_.lineThickness, cyan);
	canvas_.Rect(px, py, kPanelAccentWidth, height, cyan);
	const float glow01 = tuning_.tutorialGlowSec > 0.0f ? 1.0f - tutorialGlow_ / tuning_.tutorialGlowSec : 0.0f;
	if (glow01 > 0.0f)
	{
		canvas_.Rect(px, py, width, height, { 1.0f, 1.0f, 1.0f, glow01 * kGlowStrength });
	}

	// 手順の番号は右上に小さく薄く。指示の文は大きく太く、幅に合わせて折り返す
	char label[16];
	std::snprintf(label, sizeof(label), "%d/%d", tutorial.stepIndex + 1, tutorial.stepCount);
	canvas_.Text(label, px + width - kPanelPadding * kHalf, py + kPanelPadding * kHalf, tuning_.tutorialStepFontSize, ColorOf(tuning_.dim), TextAlign::Right, false);
	const float tx = px + kPanelAccentWidth + kPanelPadding;
	const float textWidth = width - kPanelAccentWidth - kPanelPadding * 2.0f;
	canvas_.Text(tutorial.text, tx, py + kPanelPadding, tuning_.tutorialTextFontSize, kWhite, TextAlign::Left, true, textWidth, true);

	// 下の段: 左にキーの絵（使っているデバイスに合わせる）、右に進み具合の四角
	const float rowY = py + height - kPanelPadding - tuning_.keyHeight;
	for (const ActionKeys& entry : kActionKeys)
	{
		if (std::strcmp(tutorial.action, entry.action) != 0)
		{
			continue;
		}
		const char* const* labels = tutorial.usingGamepad ? entry.pad : entry.keyboard;
		float kx = tx;
		for (size_t i = 0; labels[i]; ++i)
		{
			// パッドの A / X / B / LB は丸ふうのボタン。スティックなど長い名前は四角
			const bool button = tutorial.usingGamepad && std::strlen(labels[i]) <= 2;
			kx += DrawKey(canvas_, kx, rowY, tuning_.keyHeight, tuning_.keyFontSize, labels[i], button, tuning_.lineThickness, cyan, navy) + kKeyGap;
		}
		break;
	}
	if (tutorial.requiredCount > 1)
	{
		const float dot = tuning_.tutorialDotSize;
		const float gap = tuning_.tutorialDotGap;
		const float total = dot * static_cast<float>(tutorial.requiredCount) + gap * static_cast<float>(tutorial.requiredCount - 1);
		float dx = px + width - kPanelPadding - total;
		const float dy = rowY + (tuning_.keyHeight - dot) * kHalf;
		for (int i = 0; i < tutorial.requiredCount; ++i)
		{
			// 済みはシアンの塗り、まだは線だけ
			if (i < tutorial.progress)
			{
				canvas_.Rect(dx, dy, dot, dot, tutorial.holding ? kWhite : cyan);
			}
			else
			{
				Outline(canvas_, dx, dy, dot, dot, tuning_.lineThickness, ColorOf(tuning_.dim));
			}
			dx += dot + gap;
		}
	}
	canvas_.SetAlpha(1.0f);

	// スキップ。長押しのゲージ（押している間だけ）と、いつも薄く出す案内
	if (tutorial.skip01 > 0.0f)
	{
		const KCE::Vector2 bar = HudCanvas::Resolve(HudAnchor::BottomCenter, -tuning_.skipBarWidth * kHalf, -tuning_.skipBarBottom);
		canvas_.Text("SKIP", HudCanvas::kScreenWidth * kHalf, bar.y - kSkipLabelFontSize - kSkipLabelGap, kSkipLabelFontSize, kWhite, TextAlign::Center);
		canvas_.Rect(bar.x, bar.y, tuning_.skipBarWidth, tuning_.skipBarHeight, ColorOf(tuning_.navy, kBarBackAlpha.w));
		canvas_.Rect(bar.x + kInset, bar.y + kInset, (tuning_.skipBarWidth - kInset * 2.0f) * std::clamp(tutorial.skip01, 0.0f, 1.0f), tuning_.skipBarHeight - kInset * 2.0f, cyan);
		Outline(canvas_, bar.x, bar.y, tuning_.skipBarWidth, tuning_.skipBarHeight, 1.0f, cyan);
	}
	if (tutorial.showSkipHint)
	{
		const KCE::Vector2 pos = HudCanvas::Resolve(HudAnchor::BottomRight, -kScreenMargin, -kScreenMargin - tuning_.skipHintFontSize);
		canvas_.Text(tutorial.usingGamepad ? "Start 長押しでスキップ" : "Tab 長押しでスキップ", pos.x, pos.y, tuning_.skipHintFontSize,
			{ 1.0f, 1.0f, 1.0f, tuning_.skipHintAlpha }, TextAlign::Right);
	}
}

void GameHud::DrawTuningImGui()
{
	tuning_.DrawTuningImGui();
}
