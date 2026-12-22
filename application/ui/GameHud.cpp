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

const Vector4 kWhite = { 1.0f, 1.0f, 1.0f, 1.0f };

// ---- バーの作り（黒い縁 → 明るい細い縁 → 灰色の枠 → 塗り） ----
// 外側の黒い縁の太さ（px）
constexpr float kBlackRim = 2.0f;
// 塗りと枠の間の隙間（px）
constexpr float kFillGap = 2.0f;
constexpr float kPlayerBorder = 1.5f;
// 上半分のハイライトの濃さ
constexpr float kHighlightAlpha = 0.22f;
constexpr float kFlashStrength = 0.75f;
constexpr float kLowBlinkDepth = 0.35f;
constexpr float kTrailAlpha = 0.9f;
// 低体力のとき、塗りを赤に寄せる割合
constexpr float kLowRedMix = 0.85f;

// ---- プレイヤー ----
constexpr const char* kFaceLetter = "P";
constexpr float kFaceLetterFontSize = 40.0f;
constexpr float kFaceInnerBorder = 3.0f;
constexpr float kPlayerRowGap = 10.0f;
constexpr float kPlayerTextGap = 6.0f;
constexpr float kBarOffsetY = 6.0f;
constexpr float kSubMarkWidth = 3.0f;
constexpr float kSubMarkExtra = 6.0f;
constexpr float kSubBorder = 1.0f;
constexpr float kAssistDimScale = 0.5f;

// ---- ボス ----
constexpr const char* kBossName = "バグの親玉";
constexpr const char* kBossPhase2Label = "PHASE 2";
constexpr float kBossAppearSec = 0.35f;
constexpr float kBossGap = 10.0f;
constexpr float kBossMarkerWidth = 3.0f;
constexpr float kBossNameGap = 10.0f;
constexpr float kBossDownFontSize = 34.0f;
constexpr float kBossDownBlinkHz = 3.0f;
constexpr float kBossDownBlinkBase = 0.6f;
constexpr float kBossDownBlinkAmp = 0.4f;
constexpr float kBossPhaseLabelFontSize = 22.0f;
constexpr float kStaggerNearBlinkHz = 4.0f;
// 崩しゲージの幅（体力バーに対する割合）
constexpr float kStaggerWidthRatio = 0.7f;

// ---- コンボ ----
constexpr float kComboFadeSec = 0.4f;
constexpr float kComboLabelRatio = 0.3f;
constexpr const char* kComboLabel = "HITS";
constexpr float kComboLabelGap = 12.0f;
constexpr float kComboUnderlineHeight = 6.0f;
constexpr float kComboUnderlineSlant = 6.0f;
constexpr float kComboUnderlineGap = 4.0f;
constexpr float kComboTextOutlineBold = 1.0f;

// ---- チュートリアル ----
constexpr float kPanelAccentWidth = 16.0f;
constexpr float kPanelTextInsetX = 40.0f;
constexpr float kPanelTextTop = 22.0f;
constexpr float kPanelRowBottom = 20.0f;
constexpr float kPanelRightMargin = 60.0f;
constexpr float kPanelEdge = 2.0f;
constexpr float kStepLabelInset = 20.0f;
constexpr float kStepLabelTop = 10.0f;
constexpr float kGlowStrength = 0.35f;
constexpr float kDotSlant = 5.0f;
constexpr float kDotRightMargin = 40.0f;
constexpr float kSkipLabelGap = 6.0f;
constexpr float kSkipLabelFontSize = 22.0f;
constexpr float kSkipSlant = 8.0f;
constexpr float kScreenMargin = 40.0f;
constexpr float kGlyphWidthRatio = 0.68f;
constexpr float kKeyPadX = 14.0f;
constexpr float kKeyMinWidth = 40.0f;
constexpr float kKeyGap = 12.0f;
constexpr float kKeyEdge = 2.0f;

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

/** @brief 斜めの面の位置と大きさ */
struct Slant
{
	float x;
	float y;
	float w;
	float h;
	float slant;
};

/**
 * @brief 斜めの面を、縁から d だけ内側（d が負なら外側）に縮めた（広げた）面を返す。傾きの角度は保つ。
 */
Slant Inset(const Slant& s, float d)
{
	return { s.x + d + s.slant * d / s.h, s.y + d, s.w - d * 2.0f, s.h - d * 2.0f, s.slant * (s.h - d * 2.0f) / s.h };
}

void Fill(HudCanvas& canvas, const Slant& s, const Vector4& color)
{
	canvas.Parallelogram(s.x, s.y, s.w, s.h, s.slant, color);
}

/**
 * @brief 黒い縁・明るい細い縁・灰色の枠を重ねた、斜めの面を描く。塗りの領域を返す。
 * @param border 明るい縁の太さ
 */
Slant DrawSlantFrame(HudCanvas& canvas, const Slant& s, float border, const Vector4& rim, const Vector4& edge, const Vector4& base)
{
	Fill(canvas, Inset(s, -kBlackRim), rim);
	Fill(canvas, s, edge);
	Fill(canvas, Inset(s, border), base);
	return Inset(s, border + kFillGap);
}

/**
 * @brief 斜めのゲージを1本描く（枠 + 白い残り + グラデーションの塗り + 光り）。
 * @return 塗りの領域（目印を置くときに使う）
 */
Slant DrawSlantBar(HudCanvas& canvas, const Slant& s, float border, const Vector4& rim, const Vector4& edge, const Vector4& base,
	float fill, float trail, const Vector4& left, const Vector4& right, float flash01)
{
	const Slant inner = DrawSlantFrame(canvas, s, border, rim, edge, base);
	canvas.Parallelogram(inner.x, inner.y, inner.w * std::clamp(trail, 0.0f, 1.0f), inner.h, inner.slant, { 1.0f, 1.0f, 1.0f, kTrailAlpha });
	canvas.ParallelogramGradient(inner.x, inner.y, inner.w, inner.h, inner.slant, inner.w * std::clamp(fill, 0.0f, 1.0f), left, right);
	// 上半分のハイライト（1段の帯で十分）
	canvas.Parallelogram(inner.x + inner.slant * kHalf, inner.y, inner.w * std::clamp(fill, 0.0f, 1.0f), inner.h * kHalf, inner.slant * kHalf, { 1.0f, 1.0f, 1.0f, kHighlightAlpha });
	if (flash01 > 0.0f)
	{
		Fill(canvas, inner, { 1.0f, 1.0f, 1.0f, flash01 * kFlashStrength });
	}
	return inner;
}

/** @brief キー名の文字の幅の見積もり（TextSprite から幅は取れないので文字数で出す） */
float EstimateTextWidth(const char* text, float fontSize)
{
	return static_cast<float>(std::strlen(text)) * fontSize * kGlyphWidthRatio;
}

/**
 * @brief キーの絵（斜めの小さな面にキー名）を1つ描く。
 * @param accent 縁の色（キーボードはシアン、パッドの丸ボタンは黄緑）
 * @return 描いたキーの幅（斜めのはみ出しを含む）
 */
float DrawKey(HudCanvas& canvas, float x, float y, float height, float slant, float fontSize, const char* label, float minWidth,
	const Vector4& rim, const Vector4& accent, const Vector4& base)
{
	const float width = (std::max)(EstimateTextWidth(label, fontSize) + kKeyPadX * 2.0f, minWidth);
	const Slant s = { x, y, width, height, slant };
	DrawSlantFrame(canvas, s, kKeyEdge, rim, accent, base);
	canvas.Text(label, x + (width + slant) * kHalf, y + (height - fontSize) * kHalf, fontSize, kWhite, TextAlign::Center, false, 0.0f, true);
	return width + slant;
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
// プレイヤー（左上: 顔の枠 + 体力バー + 副バー + 数字）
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

	const Vector4 ink = ColorOf(tuning_.ink);
	const Vector4 edge = ColorOf(tuning_.edge);
	const Vector4 graphite = ColorOf(tuning_.graphite);
	const Vector4 lime = ColorOf(tuning_.lime);

	// 塗りの色。左が濃い緑、右が明るい黄緑。低体力は赤に寄って点滅する
	Vector4 left = ColorOf(tuning_.limeDark);
	Vector4 right = lime;
	const bool low = ratio <= tuning_.lowHpRatio;
	if (low)
	{
		float blink = 1.0f;
		if (tuning_.lowHpBlinkHz > 0.0f)
		{
			blink = 1.0f - kLowBlinkDepth * (kHalf + kHalf * std::sin(time_ * tuning_.lowHpBlinkHz * kTwoPi));
		}
		left = Scaled(Lerp(left, ColorOf(tuning_.dangerDark), kLowRedMix), blink);
		right = Scaled(Lerp(right, ColorOf(tuning_.danger), kLowRedMix), blink);
	}

	const KCE::Vector2 origin = HudCanvas::Resolve(HudAnchor::TopLeft, tuning_.playerMarginX, tuning_.playerMarginY);
	// 顔の枠（色付きの面と頭文字）。左端
	const Slant face = { origin.x, origin.y, tuning_.faceSize, tuning_.faceSize, tuning_.faceSlant };
	const Slant faceInner = DrawSlantFrame(canvas_, face, kFaceInnerBorder, ink, edge, graphite);
	Fill(canvas_, faceInner, Scaled(lime, kHalf));
	canvas_.Text(kFaceLetter, face.x + (face.w + face.slant) * kHalf, face.y + (face.h - kFaceLetterFontSize) * kHalf, kFaceLetterFontSize, ink, TextAlign::Center, false, 0.0f, true);

	// 体力バー
	const float barX = origin.x + tuning_.faceSize + tuning_.faceSlant + kPlayerRowGap;
	const float barY = origin.y + kBarOffsetY;
	const float flash01 = tuning_.hitFlashSec > 0.0f ? playerFlash_ / tuning_.hitFlashSec : 0.0f;
	DrawSlantBar(canvas_, { barX, barY, tuning_.playerBarWidth, tuning_.playerBarHeight, tuning_.playerBarSlant }, kPlayerBorder,
		ink, edge, graphite, playerBar_.fill, playerBar_.trail, left, right, flash01);

	// 数字は小さく、バーの下
	char text[32];
	std::snprintf(text, sizeof(text), "%d / %d", (std::max)(player.hp, 0), player.maxHp);
	const float rowY = barY + tuning_.playerBarHeight + kPlayerRowGap;
	canvas_.Text(text, barX, rowY + tuning_.subBarHeight + kPlayerTextGap, tuning_.hpTextFontSize, kWhite, TextAlign::Left, true, 0.0f, true);
}

// ------------------------------------------------------------
// お供の支援（プレイヤーの副バー）
// ------------------------------------------------------------
void GameHud::SubmitAssist(const HudAssistState& assist)
{
	if (!assist.visible)
	{
		return;
	}
	const bool ready = assist.remainingSec <= 0.0f;
	const Vector4 ink = ColorOf(tuning_.ink);
	const Vector4 edge = ColorOf(tuning_.edge);
	const Vector4 cyan = ColorOf(tuning_.cyan);
	const Vector4 color = ready ? cyan : Scaled(cyan, kAssistDimScale);

	const KCE::Vector2 origin = HudCanvas::Resolve(HudAnchor::TopLeft, tuning_.playerMarginX, tuning_.playerMarginY);
	const float barX = origin.x + tuning_.faceSize + tuning_.faceSlant + kPlayerRowGap;
	const float y = origin.y + kBarOffsetY + tuning_.playerBarHeight + kPlayerRowGap;
	const float fill = ready ? 1.0f : 1.0f - std::clamp(assist.remain01, 0.0f, 1.0f);

	// 細いグレーの副バー。満タンで READY。中央に小さなマーク
	const Slant bar = { barX, y, tuning_.subBarWidth, tuning_.subBarHeight, tuning_.subBarSlant };
	const Slant inner = DrawSlantFrame(canvas_, bar, kSubBorder, ink, edge, ColorOf(tuning_.graphite));
	canvas_.Parallelogram(inner.x, inner.y, inner.w * fill, inner.h, inner.slant, color);
	canvas_.Parallelogram(barX + (tuning_.subBarWidth - kSubMarkWidth) * kHalf, y - kSubMarkExtra * kHalf, kSubMarkWidth, tuning_.subBarHeight + kSubMarkExtra, tuning_.subBarSlant, kWhite);

	// 状態の文字（バーの右端）
	char text[32];
	if (ready)
	{
		std::snprintf(text, sizeof(text), "Q / Y  READY");
	}
	else
	{
		std::snprintf(text, sizeof(text), "Q / Y  %.1f s", assist.remainingSec);
	}
	canvas_.Text(text, barX + tuning_.subBarWidth + tuning_.subBarSlant, y + tuning_.subBarHeight + kPlayerTextGap, tuning_.assistFontSize, color, TextAlign::Right, true, 0.0f, true);
}

// ------------------------------------------------------------
// ボス（上部中央）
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

	const Vector4 ink = ColorOf(tuning_.ink);
	const Vector4 graphite = ColorOf(tuning_.graphite);
	// フェーズ2は縁が赤くて太い
	const Vector4 edge = boss.phase2 ? ColorOf(tuning_.danger) : ColorOf(tuning_.edge);
	const float border = boss.phase2 ? tuning_.bossBorderPhase2 : tuning_.bossBorder;
	const float width = tuning_.bossBarWidth;
	const float x0 = (HudCanvas::kScreenWidth - width - tuning_.bossBarSlant) * kHalf;
	const float y0 = tuning_.bossBarTop;

	// 名前（白）とフェーズ
	canvas_.Text(kBossName, x0 + tuning_.bossBarSlant, y0 - tuning_.bossNameFontSize - kBossNameGap, tuning_.bossNameFontSize, kWhite, TextAlign::Left, true, 0.0f, true);
	if (boss.phase2)
	{
		canvas_.Text(kBossPhase2Label, x0 + width + tuning_.bossBarSlant, y0 - kBossPhaseLabelFontSize - kBossNameGap, kBossPhaseLabelFontSize, ColorOf(tuning_.danger), TextAlign::Right, true, 0.0f, true);
	}

	// 体力バー（濃い赤紫から赤）
	const Slant inner = DrawSlantBar(canvas_, { x0, y0, width, tuning_.bossBarHeight, tuning_.bossBarSlant }, border, ink, edge, graphite,
		bossBar_.fill, bossBar_.trail, ColorOf(tuning_.dangerDark), ColorOf(tuning_.danger), 0.0f);
	if (!boss.phase2)
	{
		// フェーズ移行の位置の目印
		canvas_.Parallelogram(inner.x + inner.w * boss.phase2HpRatio - kBossMarkerWidth * kHalf, inner.y, kBossMarkerWidth, inner.h, inner.slant, kWhite);
	}

	// 崩しゲージ（細い副バー）。ダウン中は残りの時間が減る。満タン近くは白く点滅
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
	const float gaugeWidth = width * kStaggerWidthRatio;
	const Slant gauge = { x0 + tuning_.bossBarSlant * kHalf, gy, gaugeWidth, tuning_.bossGaugeHeight, tuning_.bossGaugeSlant };
	const Slant gaugeInner = DrawSlantFrame(canvas_, gauge, kSubBorder, ink, edge, graphite);
	canvas_.Parallelogram(gaugeInner.x, gaugeInner.y, gaugeInner.w * std::clamp(gaugeFill, 0.0f, 1.0f), gaugeInner.h, gaugeInner.slant, gaugeColor);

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
// コンボ（左寄り）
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

	const KCE::Vector2 pos = HudCanvas::Resolve(HudAnchor::TopLeft, tuning_.comboMarginX, HudCanvas::kScreenHeight * tuning_.comboYRatio);
	const Vector4 cyan = ColorOf(tuning_.cyan);
	char number[16];
	std::snprintf(number, sizeof(number), "%d", comboCount_);
	// 大きい数字（シアン、濃い縁取り、太く）。下に斜めの線、右に小さなラベル
	canvas_.Text(number, pos.x, pos.y, size, cyan, TextAlign::Left, false, 0.0f, true, tuning_.comboOutline);
	const float numberWidth = EstimateTextWidth(number, size);
	canvas_.Parallelogram(pos.x, pos.y + size + kComboUnderlineGap, numberWidth, kComboUnderlineHeight, kComboUnderlineSlant, cyan);
	canvas_.Text(kComboLabel, pos.x + numberWidth + kComboLabelGap, pos.y + size * kHalf, size * kComboLabelRatio, kWhite, TextAlign::Left, false, 0.0f, true, tuning_.comboOutline * kHalf);
	canvas_.SetAlpha(1.0f);
}

// ------------------------------------------------------------
// チュートリアルの指示（下寄りの斜めの帯）とスキップ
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

	const Vector4 ink = ColorOf(tuning_.ink);
	const Vector4 edge = ColorOf(tuning_.edge);
	const Vector4 lime = ColorOf(tuning_.lime);
	const Vector4 cyan = ColorOf(tuning_.cyan);
	const Vector4 graphite = ColorOf(tuning_.graphite);
	const float width = tuning_.tutorialPanelWidth;
	const float height = tuning_.tutorialPanelHeight;
	const float slant = tuning_.tutorialSlant;
	const float px = (HudCanvas::kScreenWidth - width - slant) * kHalf - slide;
	const float py = HudCanvas::kScreenHeight - tuning_.tutorialBottom - height;

	// 黒に近い灰の斜めの帯。細い明るい縁、左に黄緑の斜めの差し色。光る間は白い光が走る
	const Slant band = { px, py, width, height, slant };
	Fill(canvas_, Inset(band, -kBlackRim), ink);
	Fill(canvas_, band, edge);
	Fill(canvas_, Inset(band, kPanelEdge), { graphite.x * kHalf, graphite.y * kHalf, graphite.z * kHalf, tuning_.tutorialPanelAlpha });
	canvas_.Parallelogram(px, py, kPanelAccentWidth, height, slant, lime);
	const float glow01 = tuning_.tutorialGlowSec > 0.0f ? 1.0f - tutorialGlow_ / tuning_.tutorialGlowSec : 0.0f;
	if (glow01 > 0.0f)
	{
		Fill(canvas_, band, { 1.0f, 1.0f, 1.0f, glow01 * kGlowStrength });
	}

	// 手順の番号は帯の右上に小さく。指示の文は大きく太く、幅に合わせて折り返す
	char label[16];
	std::snprintf(label, sizeof(label), "%d/%d", tutorial.stepIndex + 1, tutorial.stepCount);
	canvas_.Text(label, px + width + slant - kStepLabelInset, py + kStepLabelTop, tuning_.tutorialStepFontSize, ColorOf(tuning_.edge, kHalf), TextAlign::Right, false);
	const float tx = px + slant + kPanelTextInsetX;
	const float textWidth = width - slant - kPanelTextInsetX - kPanelRightMargin;
	canvas_.Text(tutorial.text, tx, py + kPanelTextTop, tuning_.tutorialTextFontSize, kWhite, TextAlign::Left, true, textWidth, true);

	// 下の段: 左にキー（斜めの小さな面）、右に進み具合の斜めの四角
	const float rowY = py + height - kPanelRowBottom - tuning_.keyHeight;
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
			// パッドの A / X / B / LB（2文字まで）は、正方形に近いボタンで黄緑の縁
			const bool button = tutorial.usingGamepad && std::strlen(labels[i]) <= 2;
			kx += DrawKey(canvas_, kx, rowY, tuning_.keyHeight, tuning_.keySlant, tuning_.keyFontSize, labels[i],
				button ? tuning_.keyHeight : kKeyMinWidth, ink, button ? lime : cyan, graphite) + kKeyGap;
		}
		break;
	}
	if (tutorial.requiredCount > 1)
	{
		const float dot = tuning_.tutorialDotSize;
		const float gap = tuning_.tutorialDotGap;
		const float total = (dot + kDotSlant) * static_cast<float>(tutorial.requiredCount) + gap * static_cast<float>(tutorial.requiredCount - 1);
		float dx = px + width - kDotRightMargin - total;
		const float dy = rowY + (tuning_.keyHeight - dot) * kHalf;
		for (int i = 0; i < tutorial.requiredCount; ++i)
		{
			// 済みは黄緑（成功の間は白）の塗り、まだは線だけ
			const Slant d = { dx, dy, dot, dot, kDotSlant };
			if (i < tutorial.progress)
			{
				Fill(canvas_, d, tutorial.holding ? kWhite : lime);
			}
			else
			{
				DrawSlantFrame(canvas_, d, kKeyEdge * kHalf, ink, ColorOf(tuning_.edge, kHalf), graphite);
			}
			dx += dot + kDotSlant + gap;
		}
	}
	canvas_.SetAlpha(1.0f);

	// スキップ。長押しのゲージ（押している間だけ・帯の上）と、いつも薄く出す案内
	if (tutorial.skip01 > 0.0f)
	{
		const float bx = (HudCanvas::kScreenWidth - tuning_.skipBarWidth) * kHalf;
		const float by = HudCanvas::kScreenHeight - tuning_.skipBarBottom;
		canvas_.Text("SKIP", HudCanvas::kScreenWidth * kHalf, by - kSkipLabelFontSize - kSkipLabelGap, kSkipLabelFontSize, kWhite, TextAlign::Center, true, 0.0f, true);
		const Slant bar = { bx, by, tuning_.skipBarWidth, tuning_.skipBarHeight, kSkipSlant };
		const Slant inner = DrawSlantFrame(canvas_, bar, kSubBorder, ink, edge, graphite);
		canvas_.Parallelogram(inner.x, inner.y, inner.w * std::clamp(tutorial.skip01, 0.0f, 1.0f), inner.h, inner.slant, lime);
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
