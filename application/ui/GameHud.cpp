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

// ---- 共通の色 ----
const Vector4 kFrameColor = { 0.0f, 0.0f, 0.0f, 0.85f };
const Vector4 kBarBackColor = { 0.1f, 0.11f, 0.14f, 0.9f };
const Vector4 kTrailColor = { 1.0f, 1.0f, 1.0f, 0.9f };
const Vector4 kTextColor = { 1.0f, 1.0f, 1.0f, 1.0f };
const Vector4 kPanelColor = { 0.03f, 0.055f, 0.11f, 1.0f };
const Vector4 kDotEmptyColor = { 0.3f, 0.34f, 0.42f, 0.9f };
const Vector4 kHintTextColor = { 0.78f, 0.86f, 0.94f, 1.0f };
const Vector4 kSkipBarBackColor = { 0.08f, 0.09f, 0.14f, 0.85f };

// ---- プレイヤー ----
// 被弾のフラッシュの最大の白さ
constexpr float kFlashStrength = 0.75f;
// 低体力の点滅の明るさの幅（1 - これ 〜 1）
constexpr float kLowBlinkDepth = 0.35f;
constexpr float kHpTextFontSize = 22.0f;
constexpr float kHpTextGap = 6.0f;
// 体力の数字が消えても枠が出るように、割合の下限を掛けない（0 でも枠は出す）
constexpr float kEpsilon = 0.0001f;

// ---- ボス ----
constexpr const char* kBossName = "バグの親玉";
constexpr const char* kBossPhase2Label = "PHASE 2";
constexpr float kBossAppearSec = 0.35f;
// フェーズ2の枠は太くする
constexpr float kPhase2BorderScale = 1.8f;
constexpr float kBossGap = 8.0f;
constexpr float kBossMarkerWidth = 4.0f;
constexpr float kBossNameGap = 10.0f;
constexpr float kBossDownFontSize = 34.0f;
constexpr float kBossDownBlinkHz = 3.0f;
constexpr float kBossDownBlinkBase = 0.6f;
constexpr float kBossDownBlinkAmp = 0.4f;
constexpr float kBossPhaseLabelFontSize = 24.0f;
constexpr Vector3 kRiseWarningColor = { 1.0f, 0.6f, 0.25f };
constexpr Vector3 kDownTextColor = { 0.52f, 0.92f, 1.0f };

// ---- お供 ----
constexpr float kAssistTextGap = 8.0f;

// ---- コンボ ----
constexpr float kComboFadeSec = 0.4f;
constexpr float kComboHitLabelRatio = 0.4f;
constexpr const char* kComboHitLabel = "HIT";

// ---- チュートリアル ----
constexpr float kPanelPadding = 24.0f;
constexpr float kPanelAccentWidth = 8.0f;
constexpr float kPanelLineGap = 8.0f;
constexpr float kGlowStrength = 0.5f;
constexpr float kSkipLabelGap = 6.0f;
constexpr float kSkipLabelFontSize = 22.0f;
constexpr float kScreenMargin = 40.0f;

/** @brief 操作の種類ごとのボタン表示（キーボード / パッド） */
struct ActionLabel
{
	const char* action;
	const char* keyboard;
	const char* pad;
};
constexpr ActionLabel kActionLabels[] = {
	{ "move", "[W] [A] [S] [D]", "[L-STICK]" },
	{ "attack", "[J]  [CLICK]", "[X]" },
	{ "dodge", "[SPACE]  [SHIFT]", "[A]" },
	{ "parry", "[K]  [R-CLICK]", "[B]  [LB]" },
};

Vector4 ColorOf(const Vector3& rgb, float alpha = 1.0f)
{
	return { rgb.x, rgb.y, rgb.z, alpha };
}

Vector4 Scaled(const Vector4& color, float scale)
{
	return { color.x * scale, color.y * scale, color.z * scale, color.w };
}

/**
 * @brief 枠・背景・白い残り・本体・光りの順に重ねて、ゲージを1本描く。
 */
void DrawBar(HudCanvas& canvas, float x, float y, float width, float height, float border,
	float fill, float trail, const Vector4& fillColor, float flash01, const Vector4& frameColor)
{
	canvas.Rect(x - border, y - border, width + border * 2.0f, height + border * 2.0f, frameColor);
	canvas.Rect(x, y, width, height, kBarBackColor);
	canvas.Rect(x, y, width * std::clamp(trail, 0.0f, 1.0f), height, kTrailColor);
	canvas.Rect(x, y, width * std::clamp(fill, 0.0f, 1.0f), height, fillColor);
	if (flash01 > 0.0f)
	{
		canvas.Rect(x, y, width, height, { 1.0f, 1.0f, 1.0f, flash01 * kFlashStrength });
	}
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

	// 低体力で色が変わって、点滅する
	const bool low = ratio <= tuning_.lowHpRatio;
	Vector4 color = ColorOf(low ? tuning_.playerLowHpColor : tuning_.playerHpColor);
	if (low && tuning_.lowHpBlinkHz > 0.0f)
	{
		const float wave = kHalf + kHalf * std::sin(time_ * tuning_.lowHpBlinkHz * kTwoPi);
		color = Scaled(color, 1.0f - kLowBlinkDepth * wave);
	}

	const KCE::Vector2 origin = HudCanvas::Resolve(HudAnchor::BottomLeft, tuning_.playerBarMarginX, -tuning_.playerBarMarginY - tuning_.playerBarHeight);
	const float flash01 = tuning_.hitFlashSec > 0.0f ? playerFlash_ / tuning_.hitFlashSec : 0.0f;
	DrawBar(canvas_, origin.x, origin.y, tuning_.playerBarWidth, tuning_.playerBarHeight, tuning_.barBorder,
		playerBar_.fill, playerBar_.trail, color, flash01, kFrameColor);

	char text[32];
	std::snprintf(text, sizeof(text), "HP  %d / %d", (std::max)(player.hp, 0), player.maxHp);
	canvas_.Text(text, origin.x, origin.y - kHpTextFontSize - kHpTextGap, kHpTextFontSize, kTextColor);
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
	const Vector4 color = ColorOf(ready ? tuning_.assistReadyColor : tuning_.assistCooldownColor);

	// 溜まっていくバー（満タンで READY）。READY の間はゆっくり脈打つ
	const float fill = ready ? 1.0f : 1.0f - std::clamp(assist.remain01, 0.0f, 1.0f);
	canvas_.Rect(origin.x - tuning_.barBorder, origin.y - tuning_.barBorder, tuning_.assistBarWidth + tuning_.barBorder * 2.0f,
		tuning_.assistBarHeight + tuning_.barBorder * 2.0f, kFrameColor);
	canvas_.Rect(origin.x, origin.y, tuning_.assistBarWidth, tuning_.assistBarHeight, kBarBackColor);
	canvas_.Rect(origin.x, origin.y, tuning_.assistBarWidth * fill, tuning_.assistBarHeight, color);

	char text[48];
	if (ready)
	{
		std::snprintf(text, sizeof(text), "支援 [Q / Y]  READY");
	}
	else
	{
		std::snprintf(text, sizeof(text), "支援 [Q / Y]  %.1f s", assist.remainingSec);
	}
	canvas_.Text(text, origin.x, origin.y - tuning_.assistFontSize - kAssistTextGap, tuning_.assistFontSize, color);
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
	const Vector4 phaseColor = ColorOf(boss.phase2 ? tuning_.bossPhase2Color : tuning_.bossPhase1Color);
	// フェーズ2は枠が太くて、枠の色もフェーズの色になる
	const float border = tuning_.barBorder * (boss.phase2 ? kPhase2BorderScale : 1.0f);
	const Vector4 frameColor = boss.phase2 ? Vector4{ phaseColor.x, phaseColor.y, phaseColor.z, 1.0f } : kFrameColor;

	// 名前とフェーズ
	canvas_.Text(kBossName, x0, y0 - tuning_.bossNameFontSize - kBossNameGap, tuning_.bossNameFontSize, boss.phase2 ? Vector4{ 1.0f, 0.55f, 0.7f, 1.0f } : Vector4{ 0.88f, 0.65f, 1.0f, 1.0f });
	if (boss.phase2)
	{
		canvas_.Text(kBossPhase2Label, x0 + width, y0 - kBossPhaseLabelFontSize - kBossNameGap, kBossPhaseLabelFontSize, phaseColor, TextAlign::Right);
	}

	// 体力バー。フェーズ移行の位置に目印
	DrawBar(canvas_, x0, y0, width, tuning_.bossBarHeight, border, bossBar_.fill, bossBar_.trail, phaseColor, 0.0f, frameColor);
	if (!boss.phase2)
	{
		canvas_.Rect(x0 + width * boss.phase2HpRatio - kBossMarkerWidth * kHalf, y0, kBossMarkerWidth, tuning_.bossBarHeight, { 1.0f, 1.0f, 1.0f, 0.8f });
	}

	// 崩しゲージ。ダウン中は残りの時間が減っていく
	const float gy = y0 + tuning_.bossBarHeight + kBossGap;
	float gaugeFill = 0.0f;
	Vector4 gaugeColor = ColorOf(tuning_.staggerColor);
	if (boss.down)
	{
		gaugeFill = boss.downRemain01;
		gaugeColor = ColorOf(boss.riseWarning ? kRiseWarningColor : kDownTextColor);
	}
	else
	{
		gaugeFill = boss.stagger01;
		if (boss.stagger01 >= tuning_.staggerNearRatio)
		{
			gaugeColor = ColorOf(tuning_.staggerNearColor);
		}
	}
	canvas_.Rect(x0 - tuning_.barBorder, gy - tuning_.barBorder, width + tuning_.barBorder * 2.0f, tuning_.bossGaugeHeight + tuning_.barBorder * 2.0f, kFrameColor);
	canvas_.Rect(x0, gy, width, tuning_.bossGaugeHeight, kBarBackColor);
	canvas_.Rect(x0, gy, width * std::clamp(gaugeFill, 0.0f, 1.0f), tuning_.bossGaugeHeight, gaugeColor);

	if (boss.down)
	{
		// DOWN! の点滅。復帰の予兆の間は暖色
		const float blink = kBossDownBlinkBase + kBossDownBlinkAmp * std::sin(boss.downElapsed * kBossDownBlinkHz * kTwoPi);
		const Vector4 textColor = ColorOf(boss.riseWarning ? kRiseWarningColor : kDownTextColor, blink);
		canvas_.Text(boss.riseWarning ? "RECOVERING..." : "DOWN!", HudCanvas::kScreenWidth * kHalf, gy + tuning_.bossGaugeHeight + kBossGap, kBossDownFontSize, textColor, TextAlign::Center);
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
	canvas_.Text(number, pos.x, pos.y, size, ColorOf(tuning_.comboColor), TextAlign::Right);
	canvas_.Text(kComboHitLabel, pos.x, pos.y + size, size * kComboHitLabelRatio, kTextColor, TextAlign::Right);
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
	// 成功（回数が増えた / 成功の間に入った）で光る。手順が変わった直後は光らせない
	if (tutorial.stepIndex == prevTutorialStep_ &&
		((tutorial.holding && !prevTutorialHolding_) || tutorial.progress > prevTutorialProgress_))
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

	const float width = tuning_.tutorialPanelWidth;
	const float height = tuning_.tutorialPanelHeight;
	const float px = (HudCanvas::kScreenWidth - width) * kHalf - slide;
	const float py = tuning_.tutorialPanelTop;

	// 半透明のパネルと、左の帯。成功の瞬間は全体が光る
	canvas_.Rect(px, py, width, height, { kPanelColor.x, kPanelColor.y, kPanelColor.z, tuning_.tutorialPanelAlpha });
	canvas_.Rect(px, py, kPanelAccentWidth, height, ColorOf(tuning_.tutorialAccentColor));
	const float glow01 = tuning_.tutorialGlowSec > 0.0f ? 1.0f - tutorialGlow_ / tuning_.tutorialGlowSec : 0.0f;
	if (glow01 > 0.0f)
	{
		canvas_.Rect(px, py, width, height, ColorOf(tuning_.tutorialSuccessColor, glow01 * kGlowStrength));
	}

	// 手順の番号と、指示の文
	const float tx = px + kPanelAccentWidth + kPanelPadding;
	float ty = py + kPanelPadding;
	char label[32];
	std::snprintf(label, sizeof(label), "STEP %d / %d", tutorial.stepIndex + 1, tutorial.stepCount);
	canvas_.Text(label, tx, ty, tuning_.tutorialStepFontSize, ColorOf(tuning_.tutorialAccentColor));
	ty += tuning_.tutorialStepFontSize + kPanelLineGap;
	canvas_.Text(tutorial.text, tx, ty, tuning_.tutorialTextFontSize, kTextColor);

	// 下の段: 左にボタン表示（使っているデバイスに合わせる）、右に進み具合の四角
	const float rowY = py + height - kPanelPadding - tuning_.tutorialHintFontSize;
	for (const ActionLabel& entry : kActionLabels)
	{
		if (std::strcmp(tutorial.action, entry.action) == 0)
		{
			canvas_.Text(tutorial.usingGamepad ? entry.pad : entry.keyboard, tx, rowY, tuning_.tutorialHintFontSize, kHintTextColor);
			break;
		}
	}
	if (tutorial.requiredCount > 1)
	{
		const float dot = tuning_.tutorialDotSize;
		const float gap = tuning_.tutorialDotGap;
		const float total = dot * static_cast<float>(tutorial.requiredCount) + gap * static_cast<float>(tutorial.requiredCount - 1);
		float dx = px + width - kPanelPadding - total;
		const float dy = rowY + (tuning_.tutorialHintFontSize - dot) * kHalf;
		const Vector4 doneColor = ColorOf(tutorial.holding ? tuning_.tutorialSuccessColor : tuning_.comboColor);
		for (int i = 0; i < tutorial.requiredCount; ++i)
		{
			canvas_.Rect(dx, dy, dot, dot, i < tutorial.progress ? doneColor : kDotEmptyColor);
			dx += dot + gap;
		}
	}
	canvas_.SetAlpha(1.0f);

	// スキップ。長押しのゲージ（押している間だけ）と、いつも薄く出す案内
	if (tutorial.skip01 > 0.0f)
	{
		const KCE::Vector2 bar = HudCanvas::Resolve(HudAnchor::BottomCenter, -tuning_.skipBarWidth * kHalf, -tuning_.skipBarBottom);
		canvas_.Text("SKIP", HudCanvas::kScreenWidth * kHalf, bar.y - kSkipLabelFontSize - kSkipLabelGap, kSkipLabelFontSize, kTextColor, TextAlign::Center);
		canvas_.Rect(bar.x, bar.y, tuning_.skipBarWidth, tuning_.skipBarHeight, kSkipBarBackColor);
		canvas_.Rect(bar.x, bar.y, tuning_.skipBarWidth * std::clamp(tutorial.skip01, 0.0f, 1.0f), tuning_.skipBarHeight, ColorOf(tuning_.tutorialAccentColor));
	}
	if (tutorial.showSkipHint)
	{
		const KCE::Vector2 pos = HudCanvas::Resolve(HudAnchor::BottomRight, -kScreenMargin, -kScreenMargin - tuning_.skipHintFontSize);
		canvas_.Text(tutorial.usingGamepad ? "Start 長押しでスキップ" : "Tab 長押しでスキップ", pos.x, pos.y, tuning_.skipHintFontSize,
			{ kHintTextColor.x, kHintTextColor.y, kHintTextColor.z, tuning_.skipHintAlpha }, TextAlign::Right);
	}
}

void GameHud::DrawTuningImGui()
{
	tuning_.DrawTuningImGui();
}
