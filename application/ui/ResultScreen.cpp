#include "ResultScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "HudGlyphs.h"
#include "HudParts.h"
#include "InputDevice.h"
#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "input/GameInput.h"
#include "time/TimeManager.h"

namespace
{
using namespace HudParts;
using KCE::GlyphRole;
using KCE::TextAlign;
using KCE::Vector2;
using KCE::Vector4;

constexpr float kWidth = HudCanvas::kScreenWidth;
constexpr float kHeight = HudCanvas::kScreenHeight;
constexpr float kHalf = 0.5f;
constexpr float kTextLineRatio = 1.2f;
// 進行の秒: 回路が走りきる、板が埋まる、見出し、戦績の1行目と間隔、数え上げ、評価、葉と花、選択肢、決定を受け付ける
constexpr float kRunSec = 0.35f;
constexpr float kFillDelay = 0.25f;
constexpr float kFillSec = 0.16f;
constexpr float kFillStagger = 0.22f;
constexpr float kHeadlineDelay = 0.6f;
constexpr float kRowsDelay = 0.8f;
constexpr float kRowStagger = 0.12f;
constexpr float kRowInSec = 0.12f;
constexpr float kCountSec = 0.35f;
constexpr float kRankDelay = 1.9f;
constexpr float kRankInSec = 0.09f;
constexpr float kBloomDelay = 0.1f;
constexpr float kBloomSec = 0.2f;
constexpr float kBloomStagger = 0.05f;
constexpr float kNextDelay = 0.3f;
constexpr float kBurstSec = 0.4f;
constexpr float kChoiceDelay = 2.5f;
constexpr float kChoiceSec = 0.2f;
constexpr float kInputDelay = 1.0f;
// ---- 板 ----
constexpr float kBoardLeft = 70.0f;
constexpr float kBoardTop = 75.0f;
constexpr float kBoardBottom = 1007.0f;
constexpr float kBoardCut = 28.0f;
constexpr float kBoardWire = 664.0f;
constexpr int kBoardRows = 23;
constexpr KCE::Vector4 kBoardColor = { 0.0095f, 0.0290f, 0.0750f, 0.985f };
constexpr KCE::Vector4 kLabel = { 0.485f, 0.552f, 0.791f, 1.0f };
/** @brief 板の右端。row の行までは、ここまで板が残っている */
struct BoardEdge
{
	int row;
	float right;
};
constexpr BoardEdge kEdgeClear[] = { { 3, 640.0f }, { 5, 600.0f }, { 9, 616.0f }, { 16, 640.0f }, { 19, 606.0f }, { 23, 630.0f } };
constexpr BoardEdge kEdgeBroken[] = { { 2, 520.0f }, { 4, 640.0f }, { 6, 596.0f }, { 9, 640.0f }, { 12, 604.0f }, { 15, 640.0f }, { 18, 612.0f }, { 20, 640.0f }, { 23, 566.0f } };
constexpr int kBoardCrumbs = 34;
constexpr float kBoardCrumbLeft = 612.0f;
constexpr float kBoardCrumbReach = 96.0f;
constexpr float kBoardCrumbSize = 8.0f;
constexpr float kBoardCrumbRange = 20.0f;
constexpr int kBoardCrumbCyanEvery = 5;
constexpr float kDash = 14.0f;
constexpr float kDashGap = 7.0f;
constexpr float kWireWidth = 3.0f;
constexpr float kScanAlpha = 0.07f;
// ---- つる。根元は板の左下、先は左上 ----
constexpr Vector2 kVineLeft[] = { { 40.0f, 1052.0f }, { 40.0f, 879.0f }, { 84.0f, 832.0f }, { 84.0f, 643.0f }, { 48.0f, 604.0f }, { 48.0f, 354.0f },
	{ 92.0f, 307.0f }, { 92.0f, 118.0f }, { 136.0f, 71.0f }, { 330.0f, 71.0f }, { 366.0f, 36.0f }, { 470.0f, 36.0f } };
constexpr Vector2 kVineRight[] = { { 660.0f, 1052.0f }, { 660.0f, 921.0f }, { 624.0f, 883.0f }, { 624.0f, 750.0f }, { 656.0f, 716.0f } };
constexpr float kVineScale = 1.5f;
constexpr float kVineStep = 38.0f;
constexpr float kTerminalSize = 22.0f;
/** @brief つるの途中に咲く花。t はつるの長さに対する割合 */
struct VineFlower
{
	float t;
	float radius;
	const Vector4& light;
	const Vector4& dark;
};
constexpr VineFlower kFlowers[] = { { 0.16f, 32.0f, kPetalLight, kPetalDark }, { 0.42f, 36.0f, kPollenLight, kWarm }, { 0.68f, 32.0f, kPetalLight, kPetalDark }, { 0.995f, 42.0f, kPollenLight, kPollenDark } };
constexpr float kFlowerTurn = 9.0f;
constexpr float kRightFlower = 34.0f;
// ---- 中身 ----
constexpr float kLeftX = 136.0f;
constexpr float kRightX = 566.0f;
constexpr float kHeadlineY = 146.0f;
constexpr float kHeadlineSize = 34.0f;
constexpr float kDifficultyY = 200.0f;
constexpr float kSmallSize = 24.0f;
constexpr Vector2 kRankOrigin = { 118.0f, 560.0f };
constexpr float kRankSize = 372.0f;
constexpr float kRankScale = 0.9f;
constexpr float kNextX = 398.0f;
constexpr float kNextY = 356.0f;
constexpr float kNextSize = 28.0f;
constexpr float kNextNumberY = 508.0f;
constexpr float kNextNumberSize = 126.0f;
constexpr float kNextPercentSize = 62.0f;
constexpr float kNextNoteY = 532.0f;
constexpr float kTopRankY = 416.0f;
constexpr float kRuleY = 616.0f;
constexpr float kRowsY = 640.0f;
constexpr float kRowPitch = 47.0f;
constexpr float kRowLabelSize = 28.0f;
constexpr float kRowValueSize = 38.0f;
constexpr float kRowSlide = 40.0f;
// ---- 敗北 ----
constexpr float kDefeatDim = 0.55f;
constexpr Vector4 kDefeatShade = { 0.020f, 0.0f, 0.006f, 1.0f };
constexpr float kDefeatHeadlineSize = 52.0f;
constexpr float kDefeatHeadlineY = 160.0f;
constexpr float kReachedLabelY = 280.0f;
constexpr float kReachedY = 316.0f;
constexpr float kReachedSize = 92.0f;
constexpr float kSurvivedY = 470.0f;
constexpr float kDefeatRowsDelay = 0.8f;
// 次にやること。条件を上、ボタンと動きを下に大きく置く
constexpr float kTipLeadY = 648.0f;
constexpr float kTipLeadSize = 64.0f;
constexpr float kTipActionY = 745.0f;
constexpr float kTipActionSize = 100.0f;
constexpr float kTipIconHeight = 80.0f;
constexpr float kTipIconGap = 24.0f;
constexpr float kDeadVine = 0.62f;
constexpr float kDeadFlickerHz = 18.0f;
constexpr float kDeadFlickerSec = 1.1f;
constexpr float kDeadAlpha = 0.45f;
// ---- 選択肢 ----
constexpr float kChoiceY = 902.0f;
constexpr float kChoiceHeight = 64.0f;
constexpr float kChoiceSlant = 10.0f;
constexpr float kChoiceX[] = { 122.0f, 372.0f };
constexpr float kChoiceWidth[] = { 240.0f, 206.0f };
constexpr float kChoiceSize = 30.0f;
constexpr float kHintY = 1030.0f;
constexpr float kHintSize = 22.0f;
constexpr float kHintIconHeight = 36.0f;
constexpr float kHintGap = 8.0f;
constexpr float kHintTextWidth = 84.0f;
constexpr float kStickThreshold = 0.6f;
constexpr float kPercentScale = 100.0f;
constexpr int kSecPerMinute = 60;

// ---- 評価の決め方 ----
// 半分は防御の成功率。残りを速さと被ダメージで分ける
constexpr float kDefensePoints = 50.0f;
constexpr float kTimePoints = 25.0f;
constexpr float kDamagePoints = 25.0f;
// この秒までは満点。同じ秒だけ過ぎると 0 点
constexpr float kParSec = 180.0f;
// 合計でこれだけ受けると 0 点
constexpr float kDamageLimit = 100.0f;
/** @brief 評価の文字と、そこに届く点 */
struct RankLine
{
	char rank;
	float score;
};
constexpr RankLine kRanks[] = { { 'S', 90.0f }, { 'A', 75.0f }, { 'B', 55.0f }, { 'C', 0.0f } };

/** @brief 折れ線の長さに対して、t まで点線を引く */
void DashedPath(HudShapeBatch& shapes, const Vector2* points, int count, float t, const Vector4& color)
{
	float total = 0.0f;
	for (int i = 1; i < count; ++i)
	{
		total += (points[i] - points[i - 1]).Length();
	}
	float rest = total * t;
	for (int i = 1; i < count && rest > 0.0f; ++i)
	{
		const Vector2 d = points[i] - points[i - 1];
		const float length = d.Length();
		const float reach = (std::min)(rest, length) / length;
		shapes.DashedLine(points[i - 1], { points[i - 1].x + d.x * reach, points[i - 1].y + d.y * reach }, kWireWidth, kDash, kDashGap, color);
		rest -= length;
	}
}
} // namespace

void ResultScreen::Open(const ResultStats& stats)
{
	stats_ = stats;
	age_ = 0.0f;
	cursor_ = 0;
	motion_.Reset(cursor_);
	open_ = true;
	// 早送りで来た時に、負けの音が残らないように
	SoundBoard::GetInstance().Stop(SoundNames::kPlayerDown);
	SoundBoard::GetInstance().Play(stats.cleared ? "boss_defeat" : "boss_down");
}

int ResultScreen::Update()
{
	if (!open_)
	{
		return -1;
	}
	const float previous = age_;
	const float dt = KCE::RealClock().GetDeltaTime();
	age_ += dt;
	// 評価が叩きつけられる瞬間の音
	if (stats_.cleared && previous < kRankDelay && age_ >= kRankDelay)
	{
		SoundBoard::GetInstance().Play("boss_shatter");
	}

	KCE::GameInput* input = KCE::GameInput::GetInstance();
	int decided = -1;
	if (age_ >= kInputDelay)
	{
		// 左右でも上下でも選べる
		const float stickX = input->GetMoveVector().x;
		if (input->IsTriggered(KCE::GameAction::MoveLeft) || stickX < -kStickThreshold) { cursor_ = 0; }
		else if (input->IsTriggered(KCE::GameAction::MoveRight) || stickX > kStickThreshold) { cursor_ = 1; }
		else { menuCursor_.Update(cursor_, 2); }
		if (input->IsTriggered(KCE::GameAction::Select))
		{
			// 演出の途中なら、まず最後まで飛ばす
			if (age_ < kChoiceDelay)
			{
				age_ = kChoiceDelay + 1.0f;
			}
			else
			{
				SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
				decided = cursor_;
			}
		}
	}
	motion_.Update(cursor_, dt);
	if (decided >= 0)
	{
		motion_.Flash();
	}

	usingGamepad_ = UpdateUsingGamepad(usingGamepad_);
	canvas_.Begin();
	if (stats_.cleared)
	{
		SubmitClear();
	}
	else
	{
		SubmitDefeat();
	}
	return decided;
}

void ResultScreen::Draw()
{
	if (open_)
	{
		canvas_.Draw();
	}
}

float ResultScreen::DefenseRate() const
{
	const int success = stats_.parryCount + stats_.justDodgeCount;
	const int total = success + stats_.hitsTaken;
	return total > 0 ? static_cast<float>(success) / static_cast<float>(total) : 0.0f;
}

float ResultScreen::Score(float (&parts)[3]) const
{
	parts[0] = DefenseRate();
	parts[1] = 1.0f - std::clamp((stats_.playSec - kParSec) / kParSec, 0.0f, 1.0f);
	parts[2] = 1.0f - std::clamp(static_cast<float>(stats_.damageTaken) / kDamageLimit, 0.0f, 1.0f);
	return kDefensePoints * parts[0] + kTimePoints * parts[1] + kDamagePoints * parts[2];
}

char ResultScreen::Rank(float score) const
{
	for (const RankLine& line : kRanks)
	{
		if (score >= line.score)
		{
			return line.rank;
		}
	}
	return std::end(kRanks)[-1].rank;
}

void ResultScreen::SubmitBoard(float burst01, bool broken)
{
	HudShapeBatch& shapes = canvas_.Shapes();
	const float rowHeight = (kBoardBottom - kBoardTop) / static_cast<float>(kBoardRows);
	const BoardEdge* edge = broken ? kEdgeBroken : kEdgeClear;
	for (int i = 0; i < kBoardRows; ++i)
	{
		while (i >= edge->row)
		{
			++edge;
		}
		// 行ごとにばらばらの速さで、左から埋まる
		const float delay = kFillDelay + kFillStagger * Noise(i, 0);
		const float fill = EaseOut(Progress(age_, delay, delay + kFillSec));
		if (fill <= 0.0f)
		{
			continue;
		}
		const float top = kBoardTop + rowHeight * static_cast<float>(i);
		const float bottom = top + rowHeight;
		const float right = kBoardLeft + (edge->right - kBoardLeft) * fill;
		// 左の上下の角は、斜めに落とす
		const float cutTop = i == 0 ? kBoardCut : 0.0f;
		const float cutBottom = i == kBoardRows - 1 ? kBoardCut : 0.0f;
		const Vector2 quad[] = { { kBoardLeft + cutTop, top }, { right, top }, { right, bottom }, { kBoardLeft + cutBottom, bottom } };
		shapes.Polygon(quad, 4, kBoardColor);
		shapes.Line({ kBoardLeft + kDashGap, bottom }, { right, bottom }, kWireWidth * kHalf, WithAlpha(kCyan, kScanAlpha));
	}
	// 本来の形。先に回路が走る
	const Vector2 outline[] = { { kBoardLeft, kBoardBottom - kBoardCut }, { kBoardLeft, kBoardTop + kBoardCut }, { kBoardLeft + kBoardCut, kBoardTop }, { kBoardWire, kBoardTop },
		{ kBoardWire, kBoardBottom - kBoardCut }, { kBoardWire - kBoardCut, kBoardBottom }, { kBoardLeft + kBoardCut, kBoardBottom }, { kBoardLeft, kBoardBottom - kBoardCut } };
	DashedPath(shapes, outline, static_cast<int>(std::size(outline)), Progress(age_, 0.0f, kRunSec), WithAlpha(kCyan, broken ? kDeadAlpha : 1.0f));
	const float fly = EaseOut(burst01);
	for (int i = 0; i < kBoardCrumbs && burst01 > 0.0f; ++i)
	{
		const float spill = Noise(i, 1);
		const float y = kBoardTop + (kBoardBottom - kBoardTop) * Noise(i, 2);
		const Vector4& color = i % kBoardCrumbCyanEvery == 0 && !broken ? kCyan : kBoardColor;
		Crumb(shapes, { kBoardCrumbLeft + kBoardCrumbReach * spill * fly, y }, kBoardCrumbSize + kBoardCrumbRange * Noise(i, 3), WithAlpha(color, 1.0f - spill * kHalf));
	}
}

void ResultScreen::SubmitRank()
{
	float parts[3];
	const float score = Score(parts);
	const char rank = Rank(score);
	const float in = Progress(age_, kRankDelay - kRankInSec, kRankDelay);
	if (in <= 0.0f)
	{
		return;
	}
	HudShapeBatch& shapes = canvas_.Shapes();
	const HudGlyph& glyph = HudGlyphs::Rank(rank);
	const float size = kRankSize * (1.0f + kRankScale * (1.0f - in));
	const float grow = (size - kRankSize) * kHalf;
	shapes.Glyph(glyph, { kRankOrigin.x - grow * glyph.advance, kRankOrigin.y + grow }, size, WithAlpha(Mix(kWhite, kBone, Progress(age_, kRankDelay, kRankDelay + kBloomSec)), in));

	const float next = EaseOut(Progress(age_, kRankDelay + kNextDelay, kRankDelay + kNextDelay + kRowInSec));
	canvas_.SetAlpha(next);
	if (rank == kRanks[0].rank)
	{
		canvas_.Text("これより上は無い", kRightX, kTopRankY, kSmallSize, kLabel, TextAlign::Right, false);
	}
	else
	{
		// 1つ上の評価まで、あと何点か。点は100点満点なので、そのまま%で出す
		const RankLine* above = kRanks;
		while ((above + 1)->rank != rank)
		{
			++above;
		}
		char text[24];
		std::snprintf(text, sizeof(text), "%cまで あと", above->rank);
		canvas_.Text(text, kNextX, kNextY, kNextSize, kLabel, TextAlign::Left, false);
		const int left = (std::max)(static_cast<int>(std::ceil(above->score - score)), 1);
		float x = kNextX;
		constexpr int kTen = 10;
		if (left >= kTen)
		{
			const HudGlyph& tens = HudGlyphs::Digit(left / kTen);
			shapes.Glyph(tens, { x, kNextNumberY }, kNextNumberSize, kBone);
			x += tens.advance * kNextNumberSize;
		}
		const HudGlyph& ones = HudGlyphs::Digit(left % kTen);
		shapes.Glyph(ones, { x, kNextNumberY }, kNextNumberSize, kBone);
		x += ones.advance * kNextNumberSize;
		shapes.Glyph(HudGlyphs::Percent(), { x, kNextNumberY }, kNextPercentSize, kBone);

		// いちばん点を落とした所を、次の目標にする
		constexpr const char* kGoals[] = { "パリィを増やす", "もっと速く倒す", "攻撃を受けない" };
		constexpr float kPoints[] = { kDefensePoints, kTimePoints, kDamagePoints };
		int worst = 0;
		for (int i = 1; i < static_cast<int>(std::size(kPoints)); ++i)
		{
			if (kPoints[i] * (1.0f - parts[i]) > kPoints[worst] * (1.0f - parts[worst]))
			{
				worst = i;
			}
		}
		canvas_.Text(kGoals[worst], kNextX, kNextNoteY, kSmallSize, kLabel, TextAlign::Left, false);
	}
	canvas_.SetAlpha(1.0f);
}

void ResultScreen::SubmitClear()
{
	const float bloom = age_ - kRankDelay - kBloomDelay;
	SubmitBoard(Progress(age_, kRankDelay, kRankDelay + kBurstSec), false);

	canvas_.SetAlpha(Progress(age_, kHeadlineDelay, kHeadlineDelay + kRowInSec));
	canvas_.Text("世界の続きを、取り戻した。", kLeftX, kHeadlineY, kHeadlineSize, kBone, TextAlign::Left, false, 0.0f, GlyphRole::Heading);
	canvas_.Text(stats_.easyMode ? "難しさ：やさしい" : "難しさ：ふつう", kLeftX, kDifficultyY, kSmallSize, kLabel, TextAlign::Left, false);
	canvas_.SetAlpha(1.0f);
	SubmitRank();

	const float rule = EaseOut(Progress(age_, kRowsDelay - kRowInSec, kRowsDelay));
	canvas_.Shapes().Line({ kLeftX, kRuleY }, { kLeftX + (kRightX - kLeftX) * rule, kRuleY }, kWireWidth, WithAlpha(kCyan, kHalf));
	const char* labels[] = { "クリアタイム", "パリィ", "ジャスト回避", "防御の成功率", "受けたダメージ" };
	constexpr int kDefenseRow = 3;
	const int values[] = { static_cast<int>(stats_.playSec), stats_.parryCount, stats_.justDodgeCount,
		static_cast<int>(std::lround(DefenseRate() * kPercentScale)), stats_.damageTaken };
	for (int i = 0; i < static_cast<int>(std::size(labels)); ++i)
	{
		const float delay = kRowsDelay + kRowStagger * static_cast<float>(i);
		const float appear = EaseOut(Progress(age_, delay, delay + kRowInSec));
		if (appear <= 0.0f)
		{
			continue;
		}
		const int shown = static_cast<int>(std::lround(static_cast<float>(values[i]) * Progress(age_, delay, delay + kCountSec)));
		char value[24];
		if (i == 0)
		{
			std::snprintf(value, sizeof(value), "%d:%02d", shown / kSecPerMinute, shown % kSecPerMinute);
		}
		else
		{
			std::snprintf(value, sizeof(value), i == kDefenseRow ? "%d%%" : "%d", shown);
		}
		const float x = kLeftX - (1.0f - appear) * kRowSlide;
		const float y = kRowsY + kRowPitch * static_cast<float>(i);
		canvas_.SetAlpha(appear);
		canvas_.Text(labels[i], x, y + (kRowValueSize - kRowLabelSize) * kTextLineRatio * kHalf, kRowLabelSize, kLabel, TextAlign::Left, false);
		canvas_.Text(value, kRightX, y, kRowValueSize, kBone, TextAlign::Right, false, 0.0f, GlyphRole::Number);
	}
	canvas_.SetAlpha(1.0f);

	// 回路は板と一緒に走りきって、評価が出るまで止まる。出た瞬間に、葉と花が下から順に開く
	HudShapeBatch& shapes = canvas_.Shapes();
	const float run = EaseOut(Progress(age_, 0.0f, kRunSec));
	const float leaf = bloom > 0.0f ? EaseBack(Progress(bloom, 0.0f, kBloomSec)) : 0.0f;
	const VineStyle style = { kVineScale, leaf, kVineStep };
	constexpr int kLeftCount = static_cast<int>(std::size(kVineLeft));
	constexpr int kRightCount = static_cast<int>(std::size(kVineRight));
	Vine(shapes, kVineLeft, kLeftCount, run, 1.0f, style);
	Vine(shapes, kVineRight, kRightCount, run, 1.0f, style);
	Terminal(shapes, kVineLeft[0], kTerminalSize);
	Terminal(shapes, kVineRight[0], kTerminalSize);
	if (bloom > 0.0f)
	{
		int order = 0;
		for (const VineFlower& flower : kFlowers)
		{
			const float delay = kBloomStagger * static_cast<float>(++order);
			Flower(shapes, { PointOnPath(kVineLeft, kLeftCount, flower.t), EaseBack(Progress(bloom, delay, delay + kBloomSec)) * (bloom > delay ? 1.0f : 0.0f), flower.t * kFlowerTurn }, flower.radius, flower.light, flower.dark);
		}
		Flower(shapes, { kVineRight[kRightCount - 1], leaf, kFlowerTurn }, kRightFlower, kPetalLight, kPetalDark);
	}
	SubmitChoices(Progress(age_, kChoiceDelay, kChoiceDelay + kChoiceSec));
}

void ResultScreen::SubmitDefeat()
{
	canvas_.Rect(0.0f, 0.0f, kWidth, kHeight, WithAlpha(kDefeatShade, kDefeatDim * Progress(age_, 0.0f, kRunSec)));
	SubmitBoard(Progress(age_, kFillDelay, kFillDelay + kBurstSec), true);

	// 回路は途中まで走って、消えかける。葉は出ない
	const bool flicker = age_ < kDeadFlickerSec && Noise(static_cast<int>(age_ * kDeadFlickerHz), 0) < kHalf;
	const float dead = age_ < kRunSec ? 1.0f : flicker ? kDeadAlpha * kHalf : kDeadAlpha;
	const float run = kDeadVine * EaseOut(Progress(age_, 0.0f, kRunSec));
	HudShapeBatch& shapes = canvas_.Shapes();
	Vine(shapes, kVineLeft, static_cast<int>(std::size(kVineLeft)), run, 1.0f, { kVineScale, 0.0f, kVineStep, 1.0f - dead });
	Terminal(shapes, kVineLeft[0], kTerminalSize, dead);

	canvas_.SetAlpha(Progress(age_, kHeadlineDelay, kHeadlineDelay + kRowInSec));
	canvas_.Text("接続が途切れた", kLeftX, kDefeatHeadlineY, kDefeatHeadlineSize, kBone, TextAlign::Left, false, 0.0f, GlyphRole::Heading);
	canvas_.SetAlpha(Progress(age_, kDefeatRowsDelay, kDefeatRowsDelay + kRowInSec));
	canvas_.Text("たどり着いた所", kLeftX, kReachedLabelY, kNextSize, kLabel, TextAlign::Left, false);
	canvas_.Text(stats_.reached, kLeftX, kReachedY, kReachedSize, kBone, TextAlign::Left, false, 0.0f, GlyphRole::Heading);
	char text[16];
	const int sec = static_cast<int>(stats_.playSec);
	std::snprintf(text, sizeof(text), "%d:%02d", sec / kSecPerMinute, sec % kSecPerMinute);
	canvas_.Text("戦った時間", kLeftX, kSurvivedY + (kRowValueSize - kRowLabelSize) * kTextLineRatio * kHalf, kRowLabelSize, kLabel, TextAlign::Left, false);
	canvas_.Text(text, kRightX, kSurvivedY, kRowValueSize, kBone, TextAlign::Right, false, 0.0f, GlyphRole::Number);
	shapes.Line({ kLeftX, kRuleY }, { kRightX, kRuleY }, kWireWidth, WithAlpha(kCyan, kHalf * kHalf));

	// 次に試すこと。最後に受けた攻撃に合わせて1つだけ。色は、戦いの合図と同じ
	const bool red = stats_.lastHitRed;
	const InputIcon icon = red ? (usingGamepad_ ? InputIcon::PadA : InputIcon::KeySpace) : (usingGamepad_ ? InputIcon::PadB : InputIcon::KeyK);
	const Vector4& color = red ? kRed : kPollenDark;
	canvas_.Text(red ? "赤は" : "金に光ったら", kLeftX, kTipLeadY, kTipLeadSize, color, TextAlign::Left, false, 0.0f, GlyphRole::Heading);
	const float iconY = kTipActionY + (kTipActionSize * kTextLineRatio - kTipIconHeight) * kHalf;
	const float textX = kLeftX + canvas_.Icon(icon, kLeftX, iconY, kTipIconHeight) + kTipIconGap;
	canvas_.Text(red ? "回避" : "パリィ", textX, kTipActionY, kTipActionSize, color, TextAlign::Left, false, kRightX - textX, GlyphRole::Heading);
	canvas_.SetAlpha(1.0f);
	SubmitChoices(Progress(age_, kInputDelay, kInputDelay + kChoiceSec));
}

void ResultScreen::SubmitChoices(float appear)
{
	if (appear <= 0.0f)
	{
		return;
	}
	const char* labels[] = { "もう一度", "タイトルへ" };
	canvas_.SetAlpha(appear);
	// 選んでいる板は、2つの場所の間を滑る
	const float at = motion_.GetPosition();
	const float x = kChoiceX[0] + (kChoiceX[1] - kChoiceX[0]) * at;
	const float width = kChoiceWidth[0] + (kChoiceWidth[1] - kChoiceWidth[0]) * at;
	const Vector2 band[] = { { x + kChoiceSlant, kChoiceY }, { x + width, kChoiceY }, { x + width - kChoiceSlant, kChoiceY + kChoiceHeight }, { x, kChoiceY + kChoiceHeight } };
	canvas_.Shapes().Polygon(band, 4, Mix(kBone, kWhite, motion_.GetFlash()));
	for (int i = 0; i < static_cast<int>(std::size(labels)); ++i)
	{
		canvas_.Text(labels[i], kChoiceX[i] + kChoiceWidth[i] * kHalf, kChoiceY + (kChoiceHeight - kChoiceSize * kTextLineRatio) * kHalf, kChoiceSize,
			Mix(kLabel, kInk, motion_.GetWeight(i)), TextAlign::Center, false, 0.0f, GlyphRole::Heading);
	}
	float hintX = kLeftX;
	const float iconY = kHintY - (kHintIconHeight - kHintSize * kTextLineRatio) * kHalf;
	const auto icon = [&](InputIcon id) { hintX += canvas_.Icon(id, hintX, iconY, kHintIconHeight) + kHintGap; };
	if (usingGamepad_)
	{
		icon(InputIcon::PadDpad);
	}
	else
	{
		icon(InputIcon::KeyA);
		icon(InputIcon::KeyD);
	}
	canvas_.Text("選ぶ", hintX, kHintY, kHintSize, kBone, TextAlign::Left);
	hintX += kHintTextWidth;
	icon(usingGamepad_ ? InputIcon::PadA : InputIcon::KeySpace);
	canvas_.Text("決定", hintX, kHintY, kHintSize, kBone, TextAlign::Left);
	canvas_.SetAlpha(1.0f);
}
