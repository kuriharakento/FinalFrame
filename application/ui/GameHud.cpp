#include "GameHud.h"
#include "HudParts.h"
#include "UiTheme.h"
#include "InputDevice.h"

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
using KCE::Vector2;
using KCE::Vector3;
using KCE::Vector4;

constexpr float kMaxDt = 0.1f;
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float kHalf = 0.5f;
constexpr float kEpsilon = 0.0001f;

const Vector4 kWhite = { 1.0f, 1.0f, 1.0f, 1.0f };
constexpr const char* kSkipHintText = "長押しでスキップ";
// 使えないスキルのアイコンの濃さ
constexpr float kIconDim = 0.5f;
// 細い線の太さ、枠の薄さ、ゲージの地の濃さ
constexpr float kHairline = 1.0f;
constexpr float kEdgeFade = 0.55f;
constexpr float kPlateAlpha = 0.82f;
// チュートリアルの板の四隅の枠（板から外へ出す量と長さ）
constexpr float kCornerOut = 10.0f;
constexpr float kCornerLength = 34.0f;


// ---- プレイヤー ----
constexpr float kPlayerRowGap = 10.0f;
// 体力の数字の縁取りと、バーとの間
constexpr float kHpOutline = 3.0f;
constexpr float kHpTextGap = 2.0f;
// チュートリアルの帯をよける速さ
constexpr float kLiftSpeed = 8.0f;

// ---- ボス ----
constexpr const char* kBossName = "コマ喰い";
constexpr const char* kBossPhase2Label = "PHASE 2";
constexpr float kBossAppearSec = 0.35f;
constexpr float kBossGap = 10.0f;
constexpr float kBossNameGap = 10.0f;
// 名札。名前と体力バーを調整値より大きくして、左に赤い「BOSS」の札を付ける
constexpr const char* kBossTag = "BOSS";
constexpr float kBossNameScale = 1.5f;
constexpr float kBossBarScale = 1.45f;
constexpr float kBossTopShift = 26.0f;
constexpr float kBossTagWidth = 104.0f;
constexpr float kBossTagFontSize = 28.0f;
constexpr float kBossTagGap = 18.0f;
constexpr float kBossNameOutline = 3.0f;
constexpr float kBossDownGap = 16.0f;
constexpr float kBossPhasePlateWidth = 136.0f;
constexpr float kBossPhasePlateHeight = 34.0f;
// ダウンの札。地を塗りつぶして、明るい背景でも読めるようにする
constexpr float kBossDownFontSize = 46.0f;
constexpr float kBossDownPlateWidth = 300.0f;
constexpr float kBossRisePlateWidth = 440.0f;
constexpr float kBossDownPlateHeight = 64.0f;
// 文字の行の高さは、大きさのおよそこの倍。札の真ん中に置くために使う
constexpr float kTextLineRatio = 1.2f;
constexpr float kBossDownBlinkHz = 3.0f;
constexpr float kBossDownBlinkBase = 0.88f;
constexpr float kBossDownBlinkAmp = 0.12f;
constexpr float kBossPhaseLabelFontSize = 22.0f;
constexpr float kStaggerNearBlinkHz = 4.0f;
// 崩しゲージの幅（体力バーに対する割合）
constexpr float kStaggerWidthRatio = 0.7f;

// ---- 画面の演出 ----
// 開始のワイプ: 抜けるまでの秒・板の枚数・板の傾き・板ごとの遅れ
constexpr float kWipeSec = 0.55f;
// HUD が滑り込む秒と距離
constexpr float kSlideInSec = 0.45f;
constexpr float kSlideInDistance = 520.0f;
// 被弾の揺れ幅（px）と速さ、画面端の赤みの太さと濃さ
constexpr float kShakePixels = 14.0f;
constexpr float kShakeHz = 28.0f;
constexpr float kEdgeWidth = 36.0f;
constexpr float kEdgeAlpha = 0.45f;
constexpr int kEdgeSteps = 4;
// ボスの見せ場: 上下の帯の高さ、見出しの帯の位置と大きさ
constexpr float kLetterboxHeight = 120.0f;
constexpr float kTitleBandY = 700.0f;
constexpr float kTitleBandHeight = 170.0f;
constexpr float kTitleFontSize = 88.0f;
constexpr float kTitleSubFontSize = 28.0f;
constexpr float kSkipHintInset = 56.0f;
constexpr const char* kIntroSkipText = "攻撃 / 回避でスキップ";
// 必殺の題字。右端の位置と、下に引く線、ずらして重ねる影
constexpr float kFinalTitleRight = 1800.0f;
constexpr float kFinalTitleY = 800.0f;
constexpr float kFinalTitleFontSize = 116.0f;
constexpr float kFinalLineTop = 142.0f;
constexpr float kFinalLineWidth = 660.0f;
constexpr float kFinalLineHeight = 6.0f;
constexpr float kFinalLineParts[] = { 400.0f, 120.0f, 56.0f, 24.0f, 12.0f };
constexpr float kFinalLineGap = 12.0f;
constexpr float kFinalGhostShift = 9.0f;
constexpr Vector4 kFinalCyan = { 0.10f, 0.85f, 1.0f, 1.0f };
// 中央の大きな文字
constexpr float kCalloutSec = 0.7f;
// 上の短い文と、反撃の窓の表示。中央に出すと自機と重なる
constexpr float kMessageSec = 1.4f;
constexpr float kMessageY = 170.0f;
constexpr float kMessageFontSize = 46.0f;
// 反撃の札。敵と光が集まる中央を避けて、コンボの反対側（右）に出す
constexpr float kCounterRight = 90.0f;
constexpr float kCounterY = 432.0f;
constexpr float kCounterWidth = 330.0f;
constexpr float kCounterHeadHeight = 52.0f;
constexpr float kCounterBodyHeight = 84.0f;
constexpr float kCounterInset = 18.0f;
constexpr float kCounterFontSize = 36.0f;
constexpr float kCounterValueFontSize = 54.0f;
constexpr float kCounterTimeFontSize = 32.0f;
constexpr float kCounterBarHeight = 8.0f;
constexpr float kCounterPlateAlpha = 0.9f;
// 残り時間の線が、いっぱいになる秒
constexpr float kCounterBarFullSec = 3.0f;
// 防御に成功した名前。札の上の端からの距離
constexpr float kSuccessSec = 0.8f;
constexpr float kSuccessFontSize = 30.0f;
constexpr float kSuccessLift = 44.0f;
constexpr float kCalloutInSec = 0.12f;
constexpr float kCalloutFontSize = 72.0f;
constexpr float kCalloutPopScale = 0.6f;
constexpr float kCalloutY = 250.0f;
constexpr float kCalloutRise = 30.0f;

/** @brief 0→1 を、最初速く後でゆっくりにする */
float EaseOut(float t)
{
	const float rest = 1.0f - std::clamp(t, 0.0f, 1.0f);
	return 1.0f - rest * rest * rest;
}

/** @brief 札の中で、文字を縦の真ん中に置く Y */
float CenterTextY(float y, float height, float fontSize)
{
	return y + (height - fontSize * kTextLineRatio) * kHalf;
}

// ---- コンボ ----
constexpr float kComboFadeSec = 0.4f;
constexpr float kComboLabelRatio = 0.3f;
constexpr const char* kComboLabel = "HITS";
constexpr float kComboLabelGap = 12.0f;
constexpr float kComboUnderlineGap = 4.0f;

// ---- チュートリアル ----
constexpr float kPanelTextInsetX = 40.0f;
constexpr float kPanelTextTop = 22.0f;
constexpr float kPanelRowBottom = 20.0f;
constexpr float kPanelRightMargin = 60.0f;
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
// UTF-8 の先頭バイトがこれ以上なら全角とみなす。続きのバイトは 0x80〜0xBF
constexpr unsigned char kUtf8LeadMin = 0xC0;
constexpr unsigned char kAsciiEnd = 0x80;
constexpr float kKeyGap = 12.0f;

/** @brief 操作の種類ごとのボタン表示（キーボード / パッド）。余りは Count で埋める */
struct ActionKeys
{
	const char* action;
	InputIcon keyboard[5];
	InputIcon pad[3];
};
constexpr InputIcon kNone = InputIcon::Count;
constexpr ActionKeys kActionKeys[] = {
	{ "move", { InputIcon::KeyW, InputIcon::KeyA, InputIcon::KeyS, InputIcon::KeyD, kNone }, { InputIcon::PadStickL, kNone, kNone } },
	{ "attack", { InputIcon::KeyJ, InputIcon::MouseLeft, kNone, kNone, kNone }, { InputIcon::PadX, kNone, kNone } },
	{ "dodge", { InputIcon::KeySpace, InputIcon::KeyShift, kNone, kNone, kNone }, { InputIcon::PadA, kNone, kNone } },
	{ "parry", { InputIcon::KeyK, InputIcon::MouseRight, kNone, kNone, kNone }, { InputIcon::PadB, InputIcon::PadLB, kNone } },
	{ "defend", { InputIcon::KeyK, InputIcon::KeySpace, kNone, kNone, kNone }, { InputIcon::PadB, InputIcon::PadA, kNone } },
};

Vector4 ColorOf(const Vector3& rgb, float alpha = 1.0f)
{
	return { rgb.x, rgb.y, rgb.z, alpha };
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
 * @brief 細い枠と地を重ねた面を描く。塗りの領域を返す。
 * @param border 枠の太さ
 */
Slant DrawSlantFrame(HudCanvas& canvas, const Slant& s, float border, const Vector4& edge, const Vector4& base)
{
	Fill(canvas, Inset(s, -border), edge);
	Fill(canvas, s, base);
	return s;
}

/** @brief キー名の文字の幅の見積もり（TextSprite から幅は取れないので文字数で出す） */
float EstimateTextWidth(const char* text, float fontSize)
{
	float em = 0.0f;
	for (const char* c = text; *c != '\0'; ++c)
	{
		const unsigned char byte = static_cast<unsigned char>(*c);
		if (byte < kAsciiEnd)
		{
			em += kGlyphWidthRatio;
		}
		else if (byte >= kUtf8LeadMin)
		{
			em += 1.0f;
		}
	}
	return em * fontSize;
}

} // namespace

bool GameHud::Initialize(KCE::SceneManager* sceneManager)
{
	tuning_.Load("json/ui/hud_tuning.json");
	gauges_.Reset();
	bond_.Reset();
	if (!canvas_.Initialize(sceneManager))
	{
		return false;
	}
	return canvas_.EnableShapes();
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
	usingGamepad_ = UpdateUsingGamepad(usingGamepad_);

	canvas_.Begin();
	enterTime_ = frame.hidden || frame.finalShow.active || frame.cinematic.letterbox01 > 0.0f ? 0.0f : enterTime_ + dt;
	// 見せ場の間は、普段の HUD を出さない（文字は帯より手前に出てしまう）
	if (frame.cinematic.letterbox01 > 0.0f || frame.finished)
	{
		bond_.Reset();
		SubmitCinematic(frame.cinematic);
		return;
	}
	if (frame.finalShow.active)
	{
		bond_.Reset();
		SubmitFinal(frame.finalShow);
		return;
	}
	SubmitDamageEdge();
	// 開始直後は、体力まわりを左から滑り込ませる。被弾したら揺らす
	const float enter = EaseOut(enterTime_ / kSlideInSec);
	const float hurt = tuning_.hitFlashSec > 0.0f ? playerFlash_ / tuning_.hitFlashSec : 0.0f;
	const float slide = (1.0f - enter) * kSlideInDistance;
	const float shake = std::sin(time_ * kShakeHz * kTwoPi) * kShakePixels * hurt;
	canvas_.SetOffset(shake - slide, 0.0f);
	// チュートリアルの帯が出ている間は、体力を上へよける
	const float lift = frame.tutorial.visible ? tuning_.playerTutorialLift : 0.0f;
	playerLift_ += (lift - playerLift_) * (time_ < kWipeSec ? 1.0f : (std::min)(kLiftSpeed * dt, 1.0f));
	const KCE::Vector2 playerOrigin = HudCanvas::Resolve(HudAnchor::BottomLeft, tuning_.playerMarginX, -tuning_.playerMarginY - playerLift_);
	SubmitPlayer(frame.player, playerOrigin, dt);
	// 右下の必殺技は、右から入る
	canvas_.SetOffset(shake + slide, 0.0f);
	SubmitSkill(frame.skill);
	canvas_.SetOffset(shake - slide, 0.0f);
	if (frame.defendCue != DefendCue::None)
	{
		SubmitDefendPrompt(frame);
	}
	canvas_.SetOffset(0.0f, 0.0f);
	SubmitBoss(frame.boss, dt);
	const KCE::Vector2 dock = { playerOrigin.x - slide + tuning_.playerBarWidth + tuning_.playerBarSlant + tuning_.dockGap, playerOrigin.y + tuning_.playerBarHeight * kHalf };
	bond_.Update(canvas_, tuning_, frame.assist, frame.boss, dock, usingGamepad_, dt);
	SubmitCombo(dt);
	// 文字は矩形より手前に出るので、ワイプが抜けるまでは指示を出さない
	if (time_ >= kWipeSec)
	{
		SubmitTutorial(frame.tutorial, dt);
	}
	SubmitCallout(dt);
	SubmitSuccess(dt);
	SubmitMessage(dt);
	SubmitCounter(frame.counter);
	SubmitWipe();
	SubmitCinematic(frame.cinematic);
}

void GameHud::ShowCallout(const char* text, float sec)
{
	calloutText_ = text;
	callout_ = 0.0f;
	calloutSec_ = sec > 0.0f ? sec : kCalloutSec;
}

void GameHud::SubmitWipe()
{
	if (time_ >= kWipeSec)
	{
		return;
	}
	canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, HudCanvas::kScreenHeight, ColorOf(tuning_.ink, 1.0f - EaseOut(time_ / kWipeSec)));
}

void GameHud::SubmitDamageEdge()
{
	const float hurt = tuning_.hitFlashSec > 0.0f ? playerFlash_ / tuning_.hitFlashSec : 0.0f;
	if (hurt <= 0.0f)
	{
		return;
	}
	// 内側ほど薄い帯を重ねて、ぼかしたように見せる
	for (int i = 1; i <= kEdgeSteps; ++i)
	{
		const float width = kEdgeWidth * static_cast<float>(i);
		const Vector4 color = ColorOf(tuning_.danger, kEdgeAlpha * hurt / static_cast<float>(kEdgeSteps));
		canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, width, color);
		canvas_.Rect(0.0f, HudCanvas::kScreenHeight - width, HudCanvas::kScreenWidth, width, color);
		canvas_.Rect(0.0f, width, width, HudCanvas::kScreenHeight - width * 2.0f, color);
		canvas_.Rect(HudCanvas::kScreenWidth - width, width, width, HudCanvas::kScreenHeight - width * 2.0f, color);
	}
}

void GameHud::SubmitCinematic(const HudCinematicState& cinematic)
{
	canvas_.SetOffset(0.0f, 0.0f);
	canvas_.SetAlpha(1.0f);
	if (cinematic.flash01 > 0.0f)
	{
		canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, HudCanvas::kScreenHeight, ColorOf(tuning_.bone, cinematic.flash01));
	}
	if (cinematic.letterbox01 <= 0.0f)
	{
		return;
	}
	const float bar = kLetterboxHeight * cinematic.letterbox01;
	canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, bar, ColorOf(tuning_.ink, 1.0f));
	canvas_.Rect(0.0f, HudCanvas::kScreenHeight - bar, HudCanvas::kScreenWidth, bar, ColorOf(tuning_.ink, 1.0f));
	if (cinematic.titleAlpha > 0.0f)
	{
		canvas_.SetAlpha(cinematic.titleAlpha);
		canvas_.Rect(0.0f, kTitleBandY, HudCanvas::kScreenWidth, kTitleBandHeight, ColorOf(tuning_.ink, 0.7f));
		canvas_.Rect(0.0f, kTitleBandY, HudCanvas::kScreenWidth, kHairline, ColorOf(tuning_.danger));
		canvas_.Rect(0.0f, kTitleBandY + kTitleBandHeight - kHairline, HudCanvas::kScreenWidth, kHairline, ColorOf(tuning_.danger));
		canvas_.Text(cinematic.subTitle, HudCanvas::kScreenWidth * kHalf, kTitleBandY + kPlayerRowGap, kTitleSubFontSize, ColorOf(tuning_.danger), TextAlign::Center, false);
		canvas_.Text(cinematic.title, HudCanvas::kScreenWidth * kHalf, kTitleBandY + kTitleSubFontSize + kPlayerRowGap * 2.0f, kTitleFontSize,
			ColorOf(tuning_.bone), TextAlign::Center, false, 0.0f, true);
		canvas_.SetAlpha(1.0f);
	}
	if (cinematic.showSkipHint)
	{
		canvas_.Text(kIntroSkipText, HudCanvas::kScreenWidth - kSkipHintInset, HudCanvas::kScreenHeight - kSkipHintInset, kTitleSubFontSize,
			ColorOf(tuning_.bone), TextAlign::Right, false);
	}
}

void GameHud::SubmitFinal(const HudFinalState& state)
{
	// 前の「PERFECT」などが、見せ場の後に出てこないように捨てる
	calloutText_ = nullptr;
	successText_ = nullptr;
	messageText_ = nullptr;
	canvas_.SetOffset(0.0f, 0.0f);
	canvas_.SetAlpha(1.0f);
	if (state.titleAlpha <= 0.0f)
	{
		return;
	}
	// 自機は左、敵は中央より右に映るので、空いている右下に置く
	canvas_.SetAlpha(state.titleAlpha);
	// 自機の色の影をずらして重ねて、信号がぶれたように見せる
	canvas_.Text("FINAL FRAME", kFinalTitleRight - kFinalGhostShift, kFinalTitleY, kFinalTitleFontSize, kFinalCyan, TextAlign::Right, false, 0.0f, true);
	canvas_.Text("FINAL FRAME", kFinalTitleRight, kFinalTitleY, kFinalTitleFontSize, ColorOf(tuning_.bone), TextAlign::Right, false, 0.0f, true, tuning_.comboOutline);
	// 下線は、右へ行くほど短く途切れるデータの帯
	float x = kFinalTitleRight - kFinalLineWidth;
	for (const float width : kFinalLineParts)
	{
		canvas_.Rect(x, kFinalTitleY + kFinalLineTop, width, kFinalLineHeight, kFinalCyan);
		x += width + kFinalLineGap;
	}
	canvas_.SetAlpha(1.0f);
}

void GameHud::SubmitCallout(float dt)
{
	if (!calloutText_ || callout_ >= calloutSec_)
	{
		return;
	}
	callout_ += dt;
	// 大きく出て縮み、少し上がりながら消える
	const float pop = 1.0f - EaseOut(callout_ / kCalloutInSec);
	const float life = callout_ / calloutSec_;
	canvas_.SetAlpha(std::clamp((1.0f - life) * 2.0f, 0.0f, 1.0f));
	canvas_.Text(calloutText_, HudCanvas::kScreenWidth * kHalf, kCalloutY - kCalloutRise * life, kCalloutFontSize * (1.0f + kCalloutPopScale * pop),
		ColorOf(tuning_.bone), TextAlign::Center, false, 0.0f, true, tuning_.comboOutline);
	canvas_.SetAlpha(1.0f);
}

void GameHud::ShowSuccess(const char* text)
{
	successText_ = text;
	success_ = 0.0f;
	// 敵に重なる中央の文は、成功した瞬間に引っ込める
	calloutText_ = nullptr;
}

void GameHud::SubmitSuccess(float dt)
{
	if (!successText_ || success_ >= kSuccessSec)
	{
		return;
	}
	success_ += dt;
	canvas_.SetAlpha(std::clamp((1.0f - success_ / kSuccessSec) * 2.0f, 0.0f, 1.0f));
	canvas_.Text(successText_, HudCanvas::kScreenWidth - kCounterRight, kCounterY - kSuccessLift, kSuccessFontSize,
		ColorOf(tuning_.bone), TextAlign::Right, false, 0.0f, true, tuning_.comboOutline);
	canvas_.SetAlpha(1.0f);
}

void GameHud::ShowMessage(const char* text)
{
	messageText_ = text;
	message_ = 0.0f;
}

void GameHud::SubmitMessage(float dt)
{
	if (!messageText_ || message_ >= kMessageSec)
	{
		return;
	}
	message_ += dt;
	// 後半で薄くする
	canvas_.SetAlpha(std::clamp((1.0f - message_ / kMessageSec) * 2.0f, 0.0f, 1.0f));
	canvas_.Text(messageText_, HudCanvas::kScreenWidth * kHalf, kMessageY, kMessageFontSize,
		ColorOf(tuning_.bone), TextAlign::Center, true, 0.0f, true, tuning_.comboOutline);
	canvas_.SetAlpha(1.0f);
}

void GameHud::SubmitCounter(const HudCounterState& counter)
{
	if (!counter.active)
	{
		return;
	}
	const float x = HudCanvas::kScreenWidth - kCounterRight - kCounterWidth;
	const float bodyY = kCounterY + kCounterHeadHeight;
	// 金の見出しに墨の文字。下の墨の面に、倍率と残り時間
	canvas_.Rect(x, kCounterY, kCounterWidth, kCounterHeadHeight, UiTheme::kGold);
	canvas_.Rect(x, bodyY, kCounterWidth, kCounterBodyHeight, ColorOf(tuning_.ink, kCounterPlateAlpha));
	canvas_.Rect(x, bodyY + kCounterBodyHeight - kCounterBarHeight, kCounterWidth * std::clamp(counter.remainingSec / kCounterBarFullSec, 0.0f, 1.0f),
		kCounterBarHeight, UiTheme::kGold);
	canvas_.Text("COUNTER", x + kCounterInset, CenterTextY(kCounterY, kCounterHeadHeight, kCounterFontSize), kCounterFontSize, UiTheme::kInk, TextAlign::Left, false, 0.0f, true);
	char text[16];
	std::snprintf(text, sizeof(text), "x%.1f", counter.multiplier);
	const float valueHeight = kCounterBodyHeight - kCounterBarHeight;
	canvas_.Text(text, x + kCounterInset, CenterTextY(bodyY, valueHeight, kCounterValueFontSize), kCounterValueFontSize, UiTheme::kGold, TextAlign::Left, false, 0.0f, true);
	std::snprintf(text, sizeof(text), "%.1fs", counter.remainingSec);
	canvas_.Text(text, x + kCounterWidth - kCounterInset, CenterTextY(bodyY, valueHeight, kCounterTimeFontSize), kCounterTimeFontSize, UiTheme::kBone, TextAlign::Right, false, 0.0f, true);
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
// プレイヤー（左下: 数字 + 割れる体力バー）
// ------------------------------------------------------------
void GameHud::SubmitPlayer(const HudPlayerState& player, const KCE::Vector2& origin, float dt)
{
	if (!player.visible)
	{
		prevPlayerHp_ = -1;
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

	const bool low = ratio <= tuning_.lowHpRatio;
	const float blink = low ? kHalf + kHalf * std::sin(time_ * tuning_.lowHpBlinkHz * kTwoPi) : 0.0f;
	gauges_.UpdatePlayer(tuning_, player.hp, player.maxHp, dt);
	gauges_.DrawPlayer(canvas_, tuning_, origin, low, blink);

	char text[16];
	std::snprintf(text, sizeof(text), "%d", (std::max)(player.hp, 0));
	canvas_.Text(text, origin.x, origin.y - tuning_.hpTextFontSize * kTextLineRatio - kHpTextGap, tuning_.hpTextFontSize, HudParts::kBone, TextAlign::Left, false, 0.0f, true, kHpOutline);
}

// ------------------------------------------------------------
// 必殺技と突進（右下。剣の形がたまる）
// ------------------------------------------------------------
void GameHud::SubmitSkill(const HudSkillState& skill)
{
	if (!skill.visible)
	{
		return;
	}
	// 突進に足りるたまり
	constexpr float kDashMark = 0.3f;
	constexpr Vector2 kButtonOffset = { -6.0f, 26.0f };
	constexpr float kButtonRadius = 30.0f;
	constexpr float kLetterRatio = 1.1f;
	constexpr float kPadIconHeight = 60.0f;
	constexpr float kLabelGap = 12.0f;
	constexpr float kDashIconHeight = 36.0f;
	constexpr float kLabelOutline = 2.0f;
	// 名前は刃に重ならないように、ボタンの下
	constexpr float kFinalLabelTop = 6.0f;
	const Vector2 hilt = HudCanvas::Resolve(HudAnchor::BottomRight, -tuning_.bladeRight, -tuning_.bladeBottom);
	const float scale = tuning_.bladeScale;
	gauges_.DrawBlade(canvas_, hilt, scale, skill.gauge01, kDashMark, skill.finalReady, time_);

	const Vector2 button = { hilt.x + kButtonOffset.x * scale, hilt.y + kButtonOffset.y * scale };
	const float radius = kButtonRadius * scale;
	const Vector4 buttonColor = skill.finalReady ? HudParts::kBone : HudParts::kDim;
	if (usingGamepad_)
	{
		const float height = kPadIconHeight * scale;
		canvas_.Icon(InputIcon::PadStickL3, button.x - height * kHalf, button.y - height * kHalf, height, skill.finalReady ? 1.0f : kIconDim);
	}
	else
	{
		HudParts::Button(canvas_.Shapes(), button, radius, buttonColor);
		const float size = radius * kLetterRatio;
		canvas_.Text("F", button.x, CenterTextY(button.y - radius, radius * 2.0f, size), size, buttonColor, TextAlign::Center, false, 0.0f, true);
	}
	const float textY = CenterTextY(button.y - radius, radius * 2.0f, tuning_.skillFontSize);
	if (skill.finalReady)
	{
		canvas_.Text("ファイナルフレーム", button.x - radius, button.y + radius + kFinalLabelTop, tuning_.skillFontSize, HudParts::kCyan, TextAlign::Left, false, 0.0f, true, kLabelOutline);
	}
	// 突進は、剣の左に小さく
	constexpr const char* kDashText = "抜刀突進";
	const float dashRight = button.x - radius - kLabelGap;
	const float dashWidth = EstimateTextWidth(kDashText, tuning_.skillFontSize);
	const InputIcon dashIcon = usingGamepad_ ? InputIcon::PadRB : InputIcon::KeyE;
	canvas_.Text(kDashText, dashRight, textY, tuning_.skillFontSize, skill.dashReady ? HudParts::kBone : UiTheme::kBoneDim, TextAlign::Right, false, 0.0f, skill.dashReady, kLabelOutline);
	canvas_.Icon(dashIcon, dashRight - dashWidth - kLabelGap - InputIconWidth(dashIcon, kDashIconHeight), button.y - kDashIconHeight * kHalf, kDashIconHeight, skill.dashReady ? 1.0f : kIconDim);
}

// ------------------------------------------------------------
// 「今！」の合図。押すキーを大きく出して、脈打たせる
// ------------------------------------------------------------
void GameHud::SubmitDefendPrompt(const HudFrame& frame)
{
	// チュートリアルの板があるときは、その上へ逃がす。自機と床の光に重ならないように右へずらす
	const float kCenterY = frame.tutorial.visible ? 690.0f : 800.0f;
	constexpr float kIconHeight = 64.0f;
	constexpr float kSlotWidth = 152.0f;
	constexpr float kIconGap = 8.0f;
	constexpr float kNowFontSize = 48.0f;
	// 文字の下端と、キーの絵の間
	constexpr float kNowGap = 36.0f;
	constexpr float kLabelFontSize = 26.0f;
	constexpr float kPulseHz = 6.0f;
	const float pulse = 0.5f + 0.5f * std::sin(time_ * kPulseHz * kTwoPi);
	constexpr float kTutorialShiftX = 330.0f;
	const float x = HudCanvas::kScreenWidth * kHalf + (frame.tutorial.visible ? kTutorialShiftX : 0.0f);
	const float grow = 8.0f * pulse;
	// 予兆と同じ色。金はパリィ、赤は回避
	const Vector4 kParryColor = { 1.0f, 0.74f, 0.2f, 1.0f };
	const Vector4 kDodgeColor = { 1.0f, 0.32f, 0.26f, 1.0f };
	const bool parry = frame.defendCue == DefendCue::Parry;
	// 何度も成功したら、絵だけにして敵を見てもらう
	const bool compact = frame.defendCueCompact;
	if (!compact)
	{
		canvas_.Text("今！", x, kCenterY - kNowFontSize - kNowGap, kNowFontSize + grow, parry ? kParryColor : kDodgeColor, TextAlign::Center, false, 0.0f, true, 3.0f);
	}
	// 絵の後ろを脈打たせて、下に何が起きるかを書く
	const auto key = [&](float center, InputIcon first, InputIcon second, const char* action, const Vector4& color)
	{
		const float height = kIconHeight + grow;
		float width = InputIconWidth(first, height);
		if (second != InputIcon::Count)
		{
			width += kIconGap + InputIconWidth(second, height);
		}
		canvas_.Rect(center - kSlotWidth * kHalf - grow, kCenterY - grow, kSlotWidth + grow * 2.0f, kIconHeight + grow * 2.0f, { color.x, color.y, color.z, 0.35f });
		const float left = center - width * kHalf;
		const float top = kCenterY - grow * kHalf;
		const float firstWidth = canvas_.Icon(first, left, top, height);
		if (second != InputIcon::Count)
		{
			canvas_.Icon(second, left + firstWidth + kIconGap, top, height);
		}
		if (!compact)
		{
			canvas_.Text(action, center, kCenterY + kIconHeight + 14.0f, kLabelFontSize, UiTheme::kBone, TextAlign::Center, true, 0.0f, true);
		}
	};
	if (parry)
	{
		key(x, usingGamepad_ ? InputIcon::PadB : InputIcon::KeyK, usingGamepad_ ? InputIcon::Count : InputIcon::MouseRight, "パリィ", kParryColor);
	}
	else
	{
		key(x, usingGamepad_ ? InputIcon::PadA : InputIcon::KeySpace, InputIcon::Count, "回避", kDodgeColor);
	}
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
		gauges_.ResetBoss();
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
	gauges_.UpdateBoss(tuning_, hpRatio, dt);

	const Vector4 bone = ColorOf(tuning_.bone);
	const Vector4 graphite = ColorOf(tuning_.graphite, kPlateAlpha);
	// フェーズ2は枠が赤くなる
	const Vector4 edge = boss.phase2 ? ColorOf(tuning_.danger) : ColorOf(tuning_.edge, kEdgeFade);
	const float width = tuning_.bossBarWidth;
	const float x0 = (HudCanvas::kScreenWidth - width - tuning_.bossBarSlant) * kHalf;
	const float y0 = tuning_.bossBarTop + kBossTopShift;
	const float barHeight = tuning_.bossBarHeight * kBossBarScale;
	const float nameSize = tuning_.bossNameFontSize * kBossNameScale;
	const float nameTop = y0 - nameSize - kBossNameGap;

	canvas_.Rect(x0, nameTop, kBossTagWidth, nameSize, ColorOf(tuning_.danger));
	canvas_.Text(kBossTag, x0 + kBossTagWidth * kHalf, CenterTextY(nameTop, nameSize, kBossTagFontSize), kBossTagFontSize, UiTheme::kInk, TextAlign::Center, false, 0.0f, true);
	canvas_.Text(kBossName, x0 + kBossTagWidth + kBossTagGap, CenterTextY(nameTop, nameSize, nameSize), nameSize, bone, TextAlign::Left, false, 0.0f, true, kBossNameOutline);
	if (boss.phase2)
	{
		const float phaseX = x0 + width - kBossPhasePlateWidth;
		const float phaseY = nameTop + (nameSize - kBossPhasePlateHeight) * kHalf;
		canvas_.Rect(phaseX, phaseY, kBossPhasePlateWidth, kBossPhasePlateHeight, bone);
		canvas_.Text(kBossPhase2Label, phaseX + kBossPhasePlateWidth * kHalf, CenterTextY(phaseY, kBossPhasePlateHeight, kBossPhaseLabelFontSize), kBossPhaseLabelFontSize, UiTheme::kInk, TextAlign::Center, false, 0.0f, true);
	}

	// 体力バー。目印はフェーズ移行の位置
	gauges_.DrawBoss(canvas_, tuning_, { x0, y0 }, width, barHeight, tuning_.bossBarSlant, bossBar_.trail, boss.phase2 ? -1.0f : boss.phase2HpRatio);

	// 崩しゲージ（細い副バー）。ダウン中は残りの時間が減る。満タン近くは白く点滅
	const float gy = y0 + barHeight + kBossGap;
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
	const Slant gaugeInner = DrawSlantFrame(canvas_, gauge, kHairline, edge, graphite);
	canvas_.Parallelogram(gaugeInner.x, gaugeInner.y, gaugeInner.w * std::clamp(gaugeFill, 0.0f, 1.0f), gaugeInner.h, gaugeInner.slant, gaugeColor);

	if (boss.down)
	{
		// DOWN! の札。地の色だけ軽く点滅させて、文字は常に読めるようにする。復帰の予兆の間は赤
		const float blink = kBossDownBlinkBase + kBossDownBlinkAmp * std::sin(boss.downElapsed * kBossDownBlinkHz * kTwoPi);
		const float plateWidth = boss.riseWarning ? kBossRisePlateWidth : kBossDownPlateWidth;
		const float downY = gy + tuning_.bossGaugeHeight + kBossDownGap + kBossGap;
		canvas_.Rect((HudCanvas::kScreenWidth - plateWidth) * kHalf, downY, plateWidth, kBossDownPlateHeight, ColorOf(boss.riseWarning ? tuning_.danger : tuning_.cyan, blink));
		canvas_.Text(boss.riseWarning ? "RECOVERING..." : "DOWN!", HudCanvas::kScreenWidth * kHalf, CenterTextY(downY, kBossDownPlateHeight, kBossDownFontSize), kBossDownFontSize, UiTheme::kInk, TextAlign::Center, false, 0.0f, true);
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
	const Vector4 bone = ColorOf(tuning_.bone);
	char number[16];
	std::snprintf(number, sizeof(number), "%d", comboCount_);
	// 大きい数字（生成り）。下に青の細い線、右に小さなラベル
	canvas_.Text(number, pos.x, pos.y, size, bone, TextAlign::Left, false, 0.0f, true, tuning_.comboOutline);
	const float numberWidth = EstimateTextWidth(number, size);
	canvas_.Parallelogram(pos.x, pos.y + size + kComboUnderlineGap, numberWidth, kHairline * 2.0f, 0.0f, ColorOf(tuning_.cyan));
	canvas_.Text(kComboLabel, pos.x + numberWidth + kComboLabelGap, pos.y + size * kHalf, size * kComboLabelRatio, bone, TextAlign::Left, false, 0.0f, true, tuning_.comboOutline * kHalf);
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

	const Vector4 bone = ColorOf(tuning_.bone);
	const Vector4 cyan = ColorOf(tuning_.cyan);
	const Vector4 graphite = ColorOf(tuning_.graphite);
	const float width = tuning_.tutorialPanelWidth;
	const float height = tuning_.tutorialPanelHeight;
	const float slant = tuning_.tutorialSlant;
	const float px = (HudCanvas::kScreenWidth - width - slant) * kHalf - slide;
	const float py = HudCanvas::kScreenHeight - tuning_.tutorialBottom - height;

	// 墨色の板と四隅の枠。成功の瞬間は白く光る
	canvas_.Rect(px, py, width, height, ColorOf(tuning_.ink, tuning_.tutorialPanelAlpha));
	UiTheme::Corners(canvas_, px - kCornerOut, py - kCornerOut, width + kCornerOut * 2.0f, height + kCornerOut * 2.0f, kCornerLength, kHairline * 2.0f, ColorOf(tuning_.edge));
	const float glow01 = tuning_.tutorialGlowSec > 0.0f ? 1.0f - tutorialGlow_ / tuning_.tutorialGlowSec : 0.0f;
	if (glow01 > 0.0f)
	{
		canvas_.Rect(px, py, width, height, { 1.0f, 1.0f, 1.0f, glow01 * kGlowStrength });
	}

	// 手順の番号は帯の右上に小さく。指示の文は大きく太く、幅に合わせて折り返す
	char label[16];
	std::snprintf(label, sizeof(label), "%d/%d", tutorial.stepIndex + 1, tutorial.stepCount);
	canvas_.Text(label, px + width + slant - kStepLabelInset, py + kStepLabelTop, tuning_.tutorialStepFontSize, ColorOf(tuning_.edge, kHalf), TextAlign::Right, false);
	const float tx = px + slant + kPanelTextInsetX;
	const float textWidth = width - slant - kPanelTextInsetX - kPanelRightMargin;
	canvas_.Text(tutorial.text, tx, py + kPanelTextTop, tuning_.tutorialTextFontSize, bone, TextAlign::Left, false, textWidth, false);

	// 下の段: 左にキー（斜めの小さな面）、右に進み具合の斜めの四角
	const float rowY = py + height - kPanelRowBottom - tuning_.keyHeight;
	for (const ActionKeys& entry : kActionKeys)
	{
		if (std::strcmp(tutorial.action, entry.action) != 0)
		{
			continue;
		}
		const InputIcon* icons = tutorial.usingGamepad ? entry.pad : entry.keyboard;
		float kx = tx;
		for (size_t i = 0; icons[i] != kNone; ++i)
		{
			kx += canvas_.Icon(icons[i], kx, rowY, tuning_.keyHeight) + kKeyGap;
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
			// 済みは青（成功の間は生成り）の塗り、まだは線だけ
			const Slant d = { dx, dy, dot, dot, kDotSlant };
			if (i < tutorial.progress)
			{
				Fill(canvas_, d, tutorial.holding ? bone : cyan);
			}
			else
			{
				DrawSlantFrame(canvas_, d, kHairline, ColorOf(tuning_.edge), graphite);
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
		const Slant inner = DrawSlantFrame(canvas_, bar, kHairline, ColorOf(tuning_.edge), graphite);
		canvas_.Parallelogram(inner.x, inner.y, inner.w * std::clamp(tutorial.skip01, 0.0f, 1.0f), inner.h, inner.slant, bone);
	}
	if (tutorial.showSkipHint)
	{
		const KCE::Vector2 pos = HudCanvas::Resolve(HudAnchor::BottomRight, -kScreenMargin, -kScreenMargin - tuning_.skipHintFontSize);
		constexpr float kSkipIconScale = 1.8f;
		constexpr float kSkipIconGap = 10.0f;
		const InputIcon icon = tutorial.usingGamepad ? InputIcon::PadBack : InputIcon::KeyTab;
		const float iconHeight = tuning_.skipHintFontSize * kSkipIconScale;
		const float textWidth = EstimateTextWidth(kSkipHintText, tuning_.skipHintFontSize);
		canvas_.Text(kSkipHintText, pos.x, pos.y, tuning_.skipHintFontSize, { 1.0f, 1.0f, 1.0f, tuning_.skipHintAlpha }, TextAlign::Right);
		canvas_.Icon(icon, pos.x - textWidth - kSkipIconGap - InputIconWidth(icon, iconHeight), pos.y + (tuning_.skipHintFontSize - iconHeight) * kHalf, iconHeight, tuning_.skipHintAlpha);
	}
}

void GameHud::DrawTuningImGui()
{
	tuning_.DrawTuningImGui();
}

void GameHud::PlaceOnScreen(const KCE::Matrix4x4& viewProjection, const KCE::Vector3& world, HudBossState& out)
{
	constexpr float kMinDepth = 0.05f;
	// 画面の外でも、このくらいまでの距離に収める（合図を端に寄せるため）
	constexpr float kMaxNdc = 3.0f;
	const KCE::Matrix4x4& m = viewProjection;
	const float x = world.x * m.m[0][0] + world.y * m.m[1][0] + world.z * m.m[2][0] + m.m[3][0];
	const float y = world.x * m.m[0][1] + world.y * m.m[1][1] + world.z * m.m[2][1] + m.m[3][1];
	const float w = world.x * m.m[0][3] + world.y * m.m[1][3] + world.z * m.m[2][3] + m.m[3][3];
	// カメラの後ろにいる時は、いる側の端の外とみなす
	const float ndcX = w > kMinDepth ? std::clamp(x / w, -kMaxNdc, kMaxNdc) : (x < 0.0f ? -kMaxNdc : kMaxNdc);
	const float ndcY = w > kMinDepth ? std::clamp(y / w, -kMaxNdc, kMaxNdc) : 0.0f;
	out.screenX = (ndcX * kHalf + kHalf) * HudCanvas::kScreenWidth;
	out.screenY = (kHalf - ndcY * kHalf) * HudCanvas::kScreenHeight;
}
