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
using KCE::GlyphRole;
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
// 細い線の太さ
constexpr float kHairline = 1.0f;


// ---- プレイヤー ----
constexpr float kPlayerRowGap = 10.0f;
// 体力の数字の縁取りと、バーとの間
constexpr float kHpOutline = 3.0f;
constexpr float kHpTextGap = 2.0f;

// ---- ボス ----
constexpr const char* kBossName = "コマ喰い";
constexpr const char* kBossPhase2Label = "暴走";
constexpr const char* kBossDownLabel = "体勢が崩れた";
constexpr const char* kBossRiseLabel = "起き上がる";
constexpr float kBossAppearSec = 0.35f;
constexpr float kBossGap = 18.0f;
constexpr float kBossNameGap = 10.0f;
// 名前と体力バーは調整値より大きくする
constexpr float kBossNameScale = 1.5f;
constexpr float kBossBarScale = 1.45f;
constexpr float kBossTopShift = 26.0f;
constexpr float kBossNameOutline = 3.0f;
// 第2形態の名札。名前の右に、同じ下端で小さく
constexpr float kBossPhaseGap = 22.0f;
constexpr float kBossPhaseFontSize = 44.0f;
// 崩しの線。体力バーの下に細く。右の空きに、崩れた時の短い文を置く
constexpr float kBossStateFontSize = 40.0f;
constexpr float kStaggerDash = 10.0f;
constexpr float kStaggerDashGap = 8.0f;
constexpr float kStaggerWireWidth = 2.0f;
constexpr float kStaggerWireAlpha = 0.45f;
constexpr float kStaggerShade = 6.0f;
constexpr float kStaggerShadeAlpha = 0.7f;
// 文字の行の高さは、大きさのおよそこの倍。札の真ん中に置くために使う
constexpr float kTextLineRatio = 1.2f;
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
constexpr float kEdgeAlpha = 0.85f;
// 被弾の縁: 暗い赤。色が出始める・濃くなりきる距離（中央 0、端の真ん中が 1）
constexpr KCE::Vector3 kEdgeColor = { 0.3f, 0.0f, 0.01f };
constexpr float kEdgeInner = 0.9f;
constexpr float kEdgeOuter = 1.32f;
// 防ぐ指示: 画面の中央から左へ寄せる量、下地の幅と濃さと斜め
constexpr float kPromptOffsetX = 340.0f;
constexpr float kPromptPanelWidth = 260.0f;
constexpr float kPromptPanelAlpha = 0.82f;
constexpr float kPromptPanelSlant = 18.0f;
// 負けの暗さ: 中央と端の濃さ
constexpr float kDefeatCenterAlpha = 0.3f;
constexpr float kDefeatEdgeAlpha = 0.92f;
// ボスの見せ場: 上下の帯の高さ、見出しの帯の位置と大きさ
constexpr float kLetterboxHeight = 120.0f;
constexpr float kTitleBandY = 700.0f;
constexpr float kTitleBandHeight = 170.0f;
constexpr float kTitleFontSize = 88.0f;
constexpr float kTitleSubFontSize = 28.0f;
// 見出しの上の赤い小見出し。帯の中で、題字と重ならない大きさ
constexpr float kTitleRedFontSize = 44.0f;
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
// 敵の群れや警告の短い文。敵と自機に重ならないよう、画面の上に小さく出す
constexpr float kCalloutSec = 1.3f;
// 上の短い文と、反撃の窓の表示。中央に出すと自機と重なる
constexpr float kMessageSec = 1.4f;
constexpr float kMessageY = 170.0f;
constexpr float kMessageFontSize = 46.0f;
// 反撃の合図。敵と光が集まる中央を避けて、コンボの反対側（右）に出す
constexpr float kCounterRight = 84.0f;
constexpr float kCounterY = 432.0f;
constexpr float kCounterWidth = 320.0f;
constexpr float kCounterFontSize = 44.0f;
constexpr float kCounterValueFontSize = 70.0f;
constexpr float kCounterLineTop = 96.0f;
constexpr float kCounterLineWidth = 6.0f;
constexpr float kCounterOutline = 2.0f;
constexpr float kCounterDash = 10.0f;
constexpr float kCounterDashGap = 8.0f;
constexpr float kCounterWireWidth = 2.0f;
constexpr float kCounterWireAlpha = 0.5f;
// 残り時間の線が、いっぱいになる秒
constexpr float kCounterBarFullSec = 3.0f;
// 防御に成功した名前。札の上の端からの距離
constexpr float kSuccessSec = 0.8f;
constexpr float kSuccessFontSize = 56.0f;
constexpr float kSuccessLift = 76.0f;
// 回路が左右へ走りきるまで、止まる間、文字が出きるまで、消え始めるまで（秒）
constexpr float kCalloutRunSec = 0.12f;
constexpr float kCalloutHoldSec = 0.05f;
constexpr float kCalloutInSec = 0.08f;
constexpr float kCalloutFadeSec = 0.25f;
constexpr float kCalloutFontSize = 42.0f;
constexpr float kCalloutPopScale = 0.25f;
constexpr float kCalloutY = 196.0f;
constexpr float kCalloutGap = 26.0f;
constexpr float kCalloutLine = 170.0f;
constexpr float kCalloutLineWidth = 4.0f;
constexpr float kCalloutNode = 10.0f;
constexpr float kCalloutOutline = 2.0f;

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
constexpr float kComboLabelRatio = 0.5f;
constexpr const char* kComboLabel = "連撃";
constexpr float kComboLabelGap = 12.0f;
constexpr float kComboUnderlineGap = 12.0f;

// ---- チュートリアル ----
constexpr float kKeyGap = 12.0f;
constexpr float kKeyTextGap = 30.0f;
constexpr float kGuideOutline = 4.0f;
constexpr float kSubOutline = 3.0f;
constexpr float kGuideWire = 4.0f;
constexpr float kGuideNode = 16.0f;
// 回路の線が、文の幅から左右へはみ出す長さと、いちばん短いときの半分の長さ
constexpr float kGuideWireOut = 70.0f;
constexpr float kGuideWireMin = 300.0f;
// 文が開くときの、大きさの行き過ぎ
constexpr float kGuidePop = 0.25f;
// 葉の開く向き（真上から左右へ。ラジアン）と、増えた瞬間のはずみ
constexpr float kLeafSpread = 0.62f;
constexpr float kLeafPopSec = 0.3f;
constexpr float kLeafPop = 0.9f;
// 残りの回数と、間違えたときの文が線から離れる距離
constexpr float kGuideSubGap = 26.0f;
constexpr float kGuideFlowerRadius = 46.0f;
constexpr float kGuideFlowerTurn = 0.9f;
constexpr float kGuideSuccessScale = 1.25f;
// 成功の光の上でも読める太さ
constexpr float kGuideSuccessOutline = 7.0f;
constexpr float kGuideWave = 260.0f;
// 「今！」の大きさ・脈打つ量・速さ・線の太さと、予兆と同じ色
constexpr float kGuideNowScale = 1.45f;
constexpr float kGuideNowPulse = 0.08f;
constexpr float kGuideWaitingPulse = 0.22f;
constexpr float kGuideNowHz = 6.0f;
constexpr float kGuideNowWire = 12.0f;
constexpr Vector4 kGuideParryColor = { 1.0f, 0.74f, 0.2f, 1.0f };
constexpr Vector4 kGuideDodgeColor = { 1.0f, 0.32f, 0.26f, 1.0f };
constexpr float kGuideWaveWidth = 10.0f;
// ---- 行き先の目印 ----
constexpr float kMarkerInsetX = 120.0f;
constexpr float kMarkerInsetTop = 250.0f;
constexpr float kMarkerInsetBottom = 260.0f;
constexpr float kMarkerSize = 30.0f;
constexpr float kMarkerBob = 8.0f;
constexpr float kMarkerHz = 1.6f;
constexpr float kMarkerFontSize = 40.0f;
constexpr float kMarkerEdge = 5.0f;
// ---- スキップの案内 ----
constexpr float kSkipLineGap = 12.0f;
constexpr float kSkipLineWidth = 6.0f;
constexpr float kScreenMargin = 40.0f;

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
	{ "bind", { InputIcon::KeyQ, kNone, kNone, kNone, kNone }, { InputIcon::PadY, kNone, kNone } },
	{ "dash", { InputIcon::KeyE, kNone, kNone, kNone, kNone }, { InputIcon::PadRB, kNone, kNone } },
	{ "final", { InputIcon::KeyF, kNone, kNone, kNone, kNone }, { InputIcon::PadStickL3, kNone, kNone } },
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
	if (frame.defeated)
	{
		bond_.Reset();
		SubmitDefeat(frame);
		return;
	}
	SubmitDamageEdge();
	// 開始直後は、体力まわりを左から滑り込ませる。被弾したら揺らす
	const float enter = EaseOut(enterTime_ / kSlideInSec);
	const float hurt = tuning_.hitFlashSec > 0.0f ? playerFlash_ / tuning_.hitFlashSec : 0.0f;
	const float slide = (1.0f - enter) * kSlideInDistance;
	const float shake = std::sin(time_ * kShakeHz * kTwoPi) * kShakePixels * hurt;
	canvas_.SetOffset(shake - slide, 0.0f);
	const KCE::Vector2 playerOrigin = HudCanvas::Resolve(HudAnchor::BottomLeft, tuning_.playerMarginX, -tuning_.playerMarginY);
	SubmitPlayer(frame.player, playerOrigin, dt);
	// 右下の必殺技は、右から入る
	canvas_.SetOffset(shake + slide, 0.0f);
	SubmitSkill(frame.skill);
	canvas_.SetOffset(shake - slide, 0.0f);
	// チュートリアルでは、上の指示の所に出す（SubmitTutorial）
	if (frame.defendCue != DefendCue::None && !frame.tutorial.visible)
	{
		SubmitDefendPrompt(frame);
	}
	canvas_.SetOffset(0.0f, 0.0f);
	SubmitBoss(frame.boss, dt);
	const KCE::Vector2 dock = { playerOrigin.x - slide + tuning_.playerBarWidth + tuning_.playerBarSlant + tuning_.dockGap, playerOrigin.y + tuning_.playerBarHeight * kHalf };
	bond_.Update(canvas_, tuning_, frame.assist, frame.boss, dock, usingGamepad_, dt);
	SubmitCombo(dt, frame.keepCombo);
	// 文字は矩形より手前に出るので、ワイプが抜けるまでは指示を出さない
	if (time_ >= kWipeSec)
	{
		SubmitTutorial(frame, dt);
		SubmitGuide(frame.guide);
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

void GameHud::SubmitDefeat(const HudFrame& frame)
{
	canvas_.SetOffset(0.0f, 0.0f);
	const float dark = frame.defeat01;
	canvas_.Shapes().Shade(ColorOf(tuning_.ink, kDefeatCenterAlpha * dark), ColorOf(tuning_.ink, kDefeatEdgeAlpha * dark));
	SubmitDamageEdge();
}

void GameHud::SubmitDamageEdge()
{
	const float hurt = tuning_.hitFlashSec > 0.0f ? playerFlash_ / tuning_.hitFlashSec : 0.0f;
	if (hurt <= 0.0f)
	{
		return;
	}
	// 中央は空けて、端へ行くほど濃くする
	canvas_.Shapes().Shade(ColorOf(kEdgeColor, 0.0f), ColorOf(kEdgeColor, kEdgeAlpha * hurt), kEdgeInner, kEdgeOuter);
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
		canvas_.Text(cinematic.subTitle, HudCanvas::kScreenWidth * kHalf, kTitleBandY + kPlayerRowGap, kTitleRedFontSize, ColorOf(tuning_.danger), TextAlign::Center, false, 0.0f, HudCanvas::DisplayRole(cinematic.subTitle));
		canvas_.Text(cinematic.title, HudCanvas::kScreenWidth * kHalf, kTitleBandY + kTitleRedFontSize + kPlayerRowGap * 2.0f, kTitleFontSize,
			ColorOf(tuning_.bone), TextAlign::Center, false, 0.0f, HudCanvas::DisplayRole(cinematic.title));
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
	nextCallout_ = nullptr;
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
	canvas_.Text(kUltimateName, kFinalTitleRight - kFinalGhostShift, kFinalTitleY, kFinalTitleFontSize, kFinalCyan, TextAlign::Right, false, 0.0f, GlyphRole::Heading);
	canvas_.Text(kUltimateName, kFinalTitleRight, kFinalTitleY, kFinalTitleFontSize, ColorOf(tuning_.bone), TextAlign::Right, false, 0.0f, GlyphRole::Heading, tuning_.comboOutline);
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
		if (!nextCallout_)
		{
			return;
		}
		ShowCallout(nextCallout_);
		nextCallout_ = nullptr;
	}
	callout_ += dt;
	// 真ん中から左右へ回路が走る → 一瞬止まる → 文字がパッと出る
	const float center = HudCanvas::kScreenWidth * kHalf;
	const float run = EaseOut(callout_ / kCalloutRunSec);
	const float in = std::clamp((callout_ - kCalloutRunSec - kCalloutHoldSec) / kCalloutInSec, 0.0f, 1.0f);
	const float fade = std::clamp((calloutSec_ - callout_) / kCalloutFadeSec, 0.0f, 1.0f);
	const float lineY = kCalloutY + kCalloutFontSize * kTextLineRatio * kHalf;
	const float inner = canvas_.MeasureText(calloutText_, kCalloutFontSize, HudCanvas::DisplayRole(calloutText_)) * kHalf + kCalloutGap;
	canvas_.SetAlpha(fade);
	for (const float side : { -1.0f, 1.0f })
	{
		const Vector2 end = { center + side * (inner + kCalloutLine) * run, lineY };
		const Vector2 start = { center + side * inner * in, lineY };
		canvas_.Shapes().Line(start, end, kCalloutLineWidth + kHairline * 2.0f, HudParts::kInk);
		canvas_.Shapes().Line(start, end, kCalloutLineWidth, HudParts::kCyan);
		HudParts::Terminal(canvas_.Shapes(), end, kCalloutNode);
	}
	canvas_.SetAlpha(fade * in);
	const float size = kCalloutFontSize * (1.0f + kCalloutPopScale * (1.0f - in));
	canvas_.Text(calloutText_, center, CenterTextY(kCalloutY, kCalloutFontSize * kTextLineRatio, size), size,
		HudParts::kBone, TextAlign::Center, false, 0.0f, HudCanvas::DisplayRole(calloutText_), kCalloutOutline);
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
		ColorOf(tuning_.bone), TextAlign::Right, false, 0.0f, HudCanvas::DisplayRole(successText_), tuning_.comboOutline);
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
		ColorOf(tuning_.bone), TextAlign::Center, true, 0.0f, HudCanvas::DisplayRole(messageText_), tuning_.comboOutline);
	canvas_.SetAlpha(1.0f);
}

void GameHud::SubmitCounter(const HudCounterState& counter)
{
	if (!counter.active)
	{
		return;
	}
	// 板は敷かない。文字と、減っていく水色の線だけにする（金はパリィの合図専用）
	const float right = HudCanvas::kScreenWidth - kCounterRight;
	const float left = right - kCounterWidth;
	const float valueY = kCounterY + (kCounterValueFontSize - kCounterFontSize);
	canvas_.Text("反撃", left, valueY, kCounterFontSize, HudParts::kBone, TextAlign::Left, false, 0.0f, GlyphRole::Heading, kCounterOutline);
	char text[16];
	std::snprintf(text, sizeof(text), "%.1f倍", counter.multiplier);
	canvas_.Text(text, right, kCounterY, kCounterValueFontSize, HudParts::kBone, TextAlign::Right, false, 0.0f, GlyphRole::Number, kCounterOutline);
	const float lineY = kCounterY + kCounterLineTop;
	const float remain = std::clamp(counter.remainingSec / kCounterBarFullSec, 0.0f, 1.0f);
	canvas_.Shapes().DashedLine({ left, lineY }, { right, lineY }, kCounterWireWidth, kCounterDash, kCounterDashGap, HudParts::WithAlpha(HudParts::kCyan, kCounterWireAlpha));
	canvas_.Shapes().Line({ right - kCounterWidth * remain, lineY }, { right, lineY }, kCounterLineWidth, HudParts::kCyan);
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
	canvas_.Text(text, origin.x, origin.y - tuning_.hpTextFontSize * kTextLineRatio - kHpTextGap, tuning_.hpTextFontSize, HudParts::kBone, TextAlign::Left, false, 0.0f, GlyphRole::Number, kHpOutline);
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
	constexpr float kButtonRadius = 36.0f;
	constexpr float kLetterRatio = 1.1f;
	constexpr float kPadIconHeight = 72.0f;
	constexpr float kLabelGap = 12.0f;
	constexpr float kDashIconHeight = 48.0f;
	constexpr float kLabelOutline = 3.0f;
	// 名前は刃に重ならないように、突進の行の下に右をそろえて置く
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
		canvas_.Text("F", button.x, CenterTextY(button.y - radius, radius * 2.0f, size), size, buttonColor, TextAlign::Center, false, 0.0f, GlyphRole::Number);
	}
	const float textY = CenterTextY(button.y - radius, radius * 2.0f, tuning_.skillFontSize);
	if (skill.finalReady)
	{
		canvas_.Text(skill.finalName, button.x - radius - kLabelGap, textY + tuning_.skillFontSize * kTextLineRatio + kFinalLabelTop, tuning_.skillFontSize, HudParts::kCyan, TextAlign::Right, false, 0.0f, GlyphRole::Body, kLabelOutline);
	}
	// 突進は、剣の左に小さく
	constexpr const char* kDashText = "抜刀突進";
	const float dashRight = button.x - radius - kLabelGap;
	const float dashWidth = canvas_.MeasureText(kDashText, tuning_.skillFontSize);
	const InputIcon dashIcon = usingGamepad_ ? InputIcon::PadRB : InputIcon::KeyE;
	canvas_.Text(kDashText, dashRight, textY, tuning_.skillFontSize, skill.dashReady ? HudParts::kBone : UiTheme::kBoneDim, TextAlign::Right, false, 0.0f, GlyphRole::Body, kLabelOutline);
	canvas_.Icon(dashIcon, dashRight - dashWidth - kLabelGap - InputIconWidth(dashIcon, kDashIconHeight), button.y - kDashIconHeight * kHalf, kDashIconHeight, skill.dashReady ? 1.0f : kIconDim);
}

// ------------------------------------------------------------
// 「今！」の合図。押すキーを大きく出して、脈打たせる
// ------------------------------------------------------------
void GameHud::SubmitDefendPrompt(const HudFrame& frame)
{
	constexpr float kCenterY = 790.0f;
	constexpr float kIconHeight = 64.0f;
	constexpr float kSlotWidth = 152.0f;
	constexpr float kIconGap = 8.0f;
	constexpr float kNowFontSize = 60.0f;
	constexpr float kNowOutline = 4.0f;
	// 文字の下端と、キーの絵の間
	constexpr float kNowGap = 36.0f;
	constexpr float kLabelFontSize = 26.0f;
	constexpr float kPulseHz = 6.0f;
	const float pulse = 0.5f + 0.5f * std::sin(time_ * kPulseHz * kTwoPi);
	// 自機の足元と金の床に重ならないように、左に寄せて暗い下地を敷く
	const float x = HudCanvas::kScreenWidth * kHalf - kPromptOffsetX;
	const float grow = 8.0f * pulse;
	// 予兆と同じ色。金はパリィ、赤は回避
	const Vector4 kParryColor = { 1.0f, 0.74f, 0.2f, 1.0f };
	const Vector4 kDodgeColor = { 1.0f, 0.32f, 0.26f, 1.0f };
	const bool parry = frame.defendCue == DefendCue::Parry;
	// 何度も成功したら、絵だけにして敵を見てもらう
	const bool compact = frame.defendCueCompact;
	const float panelTop = compact ? kCenterY - 16.0f : kCenterY - kNowFontSize - kNowGap - 14.0f;
	const float panelBottom = kCenterY + kIconHeight + (compact ? 16.0f : 52.0f);
	canvas_.Parallelogram(x - kPromptPanelWidth * kHalf, panelTop, kPromptPanelWidth, panelBottom - panelTop, kPromptPanelSlant, ColorOf(tuning_.ink, kPromptPanelAlpha));
	if (!compact)
	{
		canvas_.Text("今！", x, kCenterY - kNowFontSize - kNowGap, kNowFontSize + grow, parry ? kParryColor : kDodgeColor, TextAlign::Center, false, 0.0f, GlyphRole::Heading, kNowOutline);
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
			canvas_.Text(action, center, kCenterY + kIconHeight + 14.0f, kLabelFontSize, UiTheme::kBone, TextAlign::Center, true);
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
	if (!boss.active || !boss.showBar)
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

	const float width = tuning_.bossBarWidth;
	const float x0 = (HudCanvas::kScreenWidth - width - tuning_.bossBarSlant) * kHalf;
	const float y0 = tuning_.bossBarTop + kBossTopShift;
	const float barHeight = tuning_.bossBarHeight * kBossBarScale;
	const float nameSize = tuning_.bossNameFontSize * kBossNameScale;
	const float nameTop = y0 - nameSize - kBossNameGap;

	const float nameX = x0 + tuning_.bossBarSlant;
	const float nameY = CenterTextY(nameTop, nameSize, nameSize);
	canvas_.Text(kBossName, nameX, nameY, nameSize, HudParts::kBone, TextAlign::Left, false, 0.0f, GlyphRole::Heading, kBossNameOutline);
	if (boss.phase2)
	{
		const float phaseX = nameX + canvas_.MeasureText(kBossName, nameSize, GlyphRole::Heading) + kBossPhaseGap;
		canvas_.Text(kBossPhase2Label, phaseX, nameY + nameSize - kBossPhaseFontSize, kBossPhaseFontSize, HudParts::kRed, TextAlign::Left, false, 0.0f, GlyphRole::Heading, kBossNameOutline);
	}

	// 体力バー。目印はフェーズ移行の位置
	gauges_.DrawBoss(canvas_, tuning_, { x0, y0 }, width, barHeight, tuning_.bossBarSlant, bossBar_.trail, boss.phase2 ? -1.0f : boss.phase2HpRatio);

	// 崩しの線。たまっている時だけ出す。崩れている間は、残りの時間が減っていく
	if (boss.down || boss.stagger01 > 0.0f)
	{
		HudShapeBatch& shapes = canvas_.Shapes();
		const float lineY = y0 + barHeight + kBossGap;
		const float right = x0 + width * kStaggerWidthRatio;
		Vector4 color = HudParts::kCyan;
		if (boss.down)
		{
			color = boss.riseWarning ? HudParts::kRed : HudParts::kBone;
		}
		else if (boss.stagger01 >= tuning_.staggerNearRatio)
		{
			color = Lerp(HudParts::kCyan, kWhite, kHalf + kHalf * std::sin(time_ * kStaggerNearBlinkHz * kTwoPi));
		}
		const float fill = std::clamp(boss.down ? boss.downRemain01 : boss.stagger01, 0.0f, 1.0f);
		shapes.Line({ x0, lineY }, { right, lineY }, tuning_.bossGaugeHeight + kStaggerShade, HudParts::WithAlpha(HudParts::kInk, kStaggerShadeAlpha));
		shapes.DashedLine({ x0, lineY }, { right, lineY }, kStaggerWireWidth, kStaggerDash, kStaggerDashGap, HudParts::WithAlpha(HudParts::kCyan, kStaggerWireAlpha));
		shapes.Line({ x0, lineY }, { x0 + (right - x0) * fill, lineY }, tuning_.bossGaugeHeight, color);
		if (boss.down)
		{
			canvas_.Text(boss.riseWarning ? kBossRiseLabel : kBossDownLabel, x0 + width, lineY - kBossStateFontSize * kTextLineRatio * kHalf, kBossStateFontSize, color, TextAlign::Right, false, 0.0f, GlyphRole::Heading, kBossNameOutline);
		}
	}
	canvas_.SetAlpha(1.0f);
}

// ------------------------------------------------------------
// コンボ（左寄り）
// ------------------------------------------------------------
void GameHud::SubmitCombo(float dt, bool keep)
{
	if (comboTimer_ > 0.0f && !keep)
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
	// 大きい数字（生成り）。右に小さなラベル、下に両方を通す青の細い線
	canvas_.Text(number, pos.x, pos.y, size, bone, TextAlign::Left, false, 0.0f, GlyphRole::Number, tuning_.comboOutline);
	const float numberWidth = canvas_.MeasureText(number, size, GlyphRole::Number);
	const float labelSize = size * kComboLabelRatio;
	const float underlineWidth = numberWidth + kComboLabelGap + canvas_.MeasureText(kComboLabel, labelSize, GlyphRole::Heading);
	canvas_.Parallelogram(pos.x, pos.y + size + kComboUnderlineGap, underlineWidth, kHairline * 2.0f, 0.0f, ColorOf(tuning_.cyan));
	canvas_.Text(kComboLabel, pos.x + numberWidth + kComboLabelGap, pos.y + size - labelSize, labelSize, bone, TextAlign::Left, false, 0.0f, GlyphRole::Heading, tuning_.comboOutline * kHalf);
	canvas_.SetAlpha(1.0f);
}

// ------------------------------------------------------------
// チュートリアルの指示（画面の上）・行き先の目印・スキップ
// ------------------------------------------------------------
void GameHud::SubmitTutorial(const HudFrame& frame, float dt)
{
	const HudTutorialState& tutorial = frame.tutorial;
	if (!tutorial.visible)
	{
		prevTutorialStep_ = -1;
		return;
	}
	// 指示が変わったら、回路を走らせるところからやり直す。回数が増えたら、その葉をはずませる
	if (tutorial.stepIndex != prevTutorialStep_ || tutorial.phase != prevTutorialPhase_)
	{
		tutorialAge_ = 0.0f;
	}
	if (tutorial.progress != prevTutorialProgress_)
	{
		tutorialLeafAge_ = 0.0f;
	}
	prevTutorialStep_ = tutorial.stepIndex;
	prevTutorialPhase_ = tutorial.phase;
	prevTutorialProgress_ = tutorial.progress;
	tutorialAge_ += dt;
	tutorialLeafAge_ += dt;

	HudShapeBatch& shapes = canvas_.Shapes();
	const float center = HudCanvas::kScreenWidth * kHalf;
	const float top = tuning_.tutorialTop;
	const float lineY = top + tuning_.keyHeight + tuning_.tutorialWireGap;
	const bool success = tutorial.holding && tutorial.successText[0] != '\0';
	const float fadeSec = (std::max)(tutorial.fadeSec, kEpsilon);
	const float alpha = tutorial.holding ? 1.0f - std::clamp((tutorial.holdElapsed - (tutorial.holdSec - fadeSec)) / fadeSec, 0.0f, 1.0f) : 1.0f;
	const float run = tutorial.holding ? 1.0f : EaseOut(tutorialAge_ / (std::max)(tuning_.tutorialRunSec, kEpsilon));
	const float open = tutorial.holding ? tutorial.holdElapsed / (std::max)(tuning_.tutorialBloomSec, kEpsilon)
		: (tutorialAge_ - tuning_.tutorialRunSec) / (std::max)(tuning_.tutorialOpenSec, kEpsilon);
	const float open01 = std::clamp(open, 0.0f, 1.0f);

	// 防ぐ瞬間は、文と入れ替えて「今！」と押すキーを大きく出す。自機・敵・予告の光に重ならないのは、ここだけ
	const bool now = !success && !tutorial.holding && frame.defendCue != DefendCue::None;
	const bool parry = frame.defendCue == DefendCue::Parry;
	const char* action = !now ? tutorial.action : parry ? "parry" : "dodge";
	const InputIcon* icons = nullptr;
	for (const ActionKeys& entry : kActionKeys)
	{
		if (!success && std::strcmp(action, entry.action) == 0)
		{
			icons = tutorial.usingGamepad ? entry.pad : entry.keyboard;
		}
	}
	const char* text = success ? tutorial.successText : now ? "今！" : tutorial.text;
	const GlyphRole role = HudCanvas::DisplayRole(text);
	const float beat = 0.5f + 0.5f * std::sin(time_ * kGuideNowHz * kTwoPi);
	const float nowScale = now ? kGuideNowScale + (frame.defendCueWaiting ? kGuideWaitingPulse : kGuideNowPulse) * beat : 1.0f;
	const float fontSize = tuning_.tutorialTextFontSize * (success ? kGuideSuccessScale : nowScale);
	const float keyHeight = tuning_.keyHeight * (now ? 1.0f + (nowScale - 1.0f) * kHalf : 1.0f);
	const float keyTop = top - (keyHeight - tuning_.keyHeight) * kHalf;
	const Vector4 wireColor = !now ? HudParts::kCyan : parry ? kGuideParryColor : kGuideDodgeColor;
	float iconWidth = 0.0f;
	for (size_t i = 0; icons && icons[i] != kNone; ++i)
	{
		iconWidth += InputIconWidth(icons[i], keyHeight) + (i > 0 ? kKeyGap : 0.0f);
	}
	const float head = icons ? iconWidth + kKeyTextGap : 0.0f;
	const float textWidth = canvas_.MeasureText(text, fontSize, role);
	const float width = head + textWidth;
	const float half = (std::max)(width * kHalf + kGuideWireOut, kGuideWireMin);

	// 真ん中から左右へ回路が走る。成功したら、つるに変わって葉が開く
	canvas_.SetAlpha(alpha);
	for (const float side : { -1.0f, 1.0f })
	{
		const Vector2 path[] = { { center, lineY }, { center + side * half * run, lineY } };
		if (success)
		{
			HudParts::Vine(shapes, path, static_cast<int>(std::size(path)), 1.0f, 1.0f, { 1.0f, HudParts::EaseBack(open01) });
			continue;
		}
		shapes.Line(path[0], path[1], kGuideWire + kHairline * 2.0f, HudParts::kInk);
		shapes.Line(path[0], path[1], now ? kGuideNowWire : kGuideWire, wireColor);
		HudParts::Terminal(shapes, path[1], kGuideNode);
	}

	// 回数の印。済んだら葉が開く
	const int required = (std::max)(tutorial.requiredCount, 1);
	if (!success && run >= 1.0f)
	{
		const float first = center - tuning_.tutorialNodeGap * static_cast<float>(required - 1) * kHalf;
		for (int i = 0; i < required; ++i)
		{
			const Vector2 at = { first + tuning_.tutorialNodeGap * static_cast<float>(i), lineY };
			if (i >= tutorial.progress)
			{
				HudParts::Terminal(shapes, at, kGuideNode * 1.5f);
				continue;
			}
			const float pop = i == tutorial.progress - 1 ? kLeafPop * (1.0f - std::clamp(tutorialLeafAge_ / kLeafPopSec, 0.0f, 1.0f)) : 0.0f;
			for (const float side : { -1.0f, 1.0f })
			{
				HudParts::Leaf(shapes, { at, 1.0f + pop, -std::numbers::pi_v<float> * kHalf + side * kLeafSpread }, tuning_.tutorialLeafLength);
			}
			shapes.Disc(at, kGuideNode * kHalf, HudParts::kVine);
		}
	}

	// 文とキーの絵。少し大きく開いてから収まる
	canvas_.SetAlpha(now ? 1.0f : alpha * open01);
	const float size = fontSize * (1.0f + (now ? 0.0f : kGuidePop * (1.0f - EaseOut(open01))));
	const float left = center - width * kHalf;
	const float textY = CenterTextY(top, tuning_.keyHeight, size);
	float kx = left;
	for (size_t i = 0; icons && icons[i] != kNone; ++i)
	{
		kx += canvas_.Icon(icons[i], kx, keyTop, keyHeight) + kKeyGap;
	}
	canvas_.Text(text, left + head + textWidth * kHalf, textY, size, now ? wireColor : HudParts::kBone, TextAlign::Center, false, 0.0f, role, success ? kGuideSuccessOutline : kGuideOutline);
	if (success)
	{
		// 言葉の左右に花を咲かせて、輪を広げる
		for (const float side : { -1.0f, 1.0f })
		{
			const HudParts::Pose pose = { { center + side * (width * kHalf + kGuideWireOut), top + tuning_.keyHeight * kHalf }, HudParts::EaseBack(open01), kGuideFlowerTurn * open01 * side };
			HudParts::Flower(shapes, pose, kGuideFlowerRadius, HudParts::kPetalLight, HudParts::kPetalDark);
		}
		const float wave = std::clamp(open * kHalf, 0.0f, 1.0f);
		shapes.Ring({ center, top + tuning_.keyHeight * kHalf }, kGuideWave * EaseOut(wave), kGuideWaveWidth * (1.0f - wave), HudParts::WithAlpha(HudParts::kBone, 1.0f - wave));
	}

	// 線の下。間違えたらその理由、なければ残りの回数
	const float subY = lineY + kGuideSubGap;
	if (!success && tutorial.hint[0] != '\0')
	{
		canvas_.Text(tutorial.hint, center, subY, tuning_.tutorialHintFontSize, HudParts::kBone, TextAlign::Center, false, 0.0f, HudCanvas::DisplayRole(tutorial.hint), kSubOutline);
	}
	else if (!success && required > 1 && tutorial.progress < required)
	{
		char left01[24];
		std::snprintf(left01, sizeof(left01), "あと%d回", required - tutorial.progress);
		canvas_.Text(left01, center, subY, tuning_.tutorialSubFontSize, HudParts::kBone, TextAlign::Center, false, 0.0f, GlyphRole::Body, kSubOutline);
	}
	canvas_.SetAlpha(1.0f);

	// スキップ。押している間は、案内の下の線が伸びる
	if (tutorial.showSkipHint)
	{
		const KCE::Vector2 pos = HudCanvas::Resolve(HudAnchor::TopRight, -kScreenMargin, kScreenMargin);
		constexpr float kSkipIconScale = 1.8f;
		constexpr float kSkipIconGap = 10.0f;
		const InputIcon icon = tutorial.usingGamepad ? InputIcon::PadBack : InputIcon::KeyTab;
		const float iconHeight = tuning_.skipHintFontSize * kSkipIconScale;
		const float hintWidth = canvas_.MeasureText(kSkipHintText, tuning_.skipHintFontSize);
		const float iconLeft = pos.x - hintWidth - kSkipIconGap - InputIconWidth(icon, iconHeight);
		const bool pressing = tutorial.skip01 > 0.0f;
		const float hintAlpha = pressing ? 1.0f : tuning_.skipHintAlpha;
		canvas_.Text(kSkipHintText, pos.x, pos.y, tuning_.skipHintFontSize, { 1.0f, 1.0f, 1.0f, hintAlpha }, TextAlign::Right);
		canvas_.Icon(icon, iconLeft, pos.y + (tuning_.skipHintFontSize - iconHeight) * kHalf, iconHeight, hintAlpha);
		if (pressing)
		{
			const float y = pos.y + tuning_.skipHintFontSize + kSkipLineGap;
			shapes.Line({ iconLeft, y }, { pos.x, y }, kSkipLineWidth, HudParts::kInk);
			shapes.Line({ iconLeft, y }, { iconLeft + (pos.x - iconLeft) * std::clamp(tutorial.skip01, 0.0f, 1.0f), y }, kSkipLineWidth, HudParts::kCyan);
		}
	}
}

void GameHud::SubmitGuide(const HudGuideState& guide)
{
	if (!guide.active)
	{
		return;
	}
	// 画面の中なら真上で下を指す。外なら端に寄せて、その方向を指す
	const Vector2 at = { std::clamp(guide.screenX, kMarkerInsetX, HudCanvas::kScreenWidth - kMarkerInsetX),
		std::clamp(guide.screenY, kMarkerInsetTop, HudCanvas::kScreenHeight - kMarkerInsetBottom) };
	const bool outside = guide.screenX != at.x;
	const Vector2 toward = outside ? Vector2{ guide.screenX > at.x ? 1.0f : -1.0f, 0.0f } : Vector2{ 0.0f, 1.0f };
	const float bob = kMarkerBob * std::sin(time_ * kMarkerHz * kTwoPi);
	const auto arrow = [&](float size, const Vector4& color)
	{
		const Vector2 tip = { at.x + toward.x * (size + bob), at.y + toward.y * (size + bob) };
		const Vector2 back = { at.x - toward.x * (size * kHalf - bob), at.y - toward.y * (size * kHalf - bob) };
		const Vector2 points[] = { tip, { back.x - toward.y * size, back.y + toward.x * size }, { back.x + toward.y * size, back.y - toward.x * size } };
		canvas_.Shapes().Polygon(points, static_cast<int>(std::size(points)), color);
	};
	arrow(kMarkerSize + kMarkerEdge, HudParts::kInk);
	arrow(kMarkerSize, HudParts::kCyan);
	if (guide.label[0] != '\0')
	{
		canvas_.Text(guide.label, at.x, at.y - kMarkerSize - kMarkerFontSize * kTextLineRatio, kMarkerFontSize, HudParts::kBone, TextAlign::Center, false, 0.0f,
			HudCanvas::DisplayRole(guide.label), kGuideOutline);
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
