#include "ResultScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <cstring>

#include "UiTheme.h"
#include "InputDevice.h"
#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "input/GameInput.h"
#include "time/TimeManager.h"

namespace
{
using KCE::TextAlign;
using KCE::Vector4;

constexpr float kWidth = HudCanvas::kScreenWidth;
constexpr float kHeight = HudCanvas::kScreenHeight;
constexpr float kCenterX = kWidth * 0.5f;
// 進行の秒: 閃光、見出し、戦績の1行目と行の間隔、数え上げ、評価、選択肢、決定を受け付ける
constexpr float kFlashSec = 0.45f;
constexpr float kHeadlineDelay = 0.25f;
constexpr float kLetterStagger = 0.06f;
constexpr float kLetterSec = 0.28f;
constexpr float kRowsDelay = 1.2f;
constexpr float kRowStagger = 0.22f;
constexpr float kCountSec = 0.45f;
constexpr float kRankDelay = 2.6f;
constexpr float kRankSec = 0.22f;
constexpr float kChoiceDelay = 3.0f;
constexpr float kInputDelay = 1.4f;
// 配置
constexpr float kHeadlineY = 120.0f;
constexpr float kHeadlineSize = 150.0f;
constexpr float kRowsX = 360.0f;
constexpr float kRowsWidth = 620.0f;
constexpr float kRowsY = 400.0f;
constexpr float kRowPitch = 84.0f;
constexpr float kRankX = 1400.0f;
constexpr float kRankY = 370.0f;
constexpr float kRankSize = 300.0f;
constexpr float kDifficultyY = 760.0f;
constexpr float kDifficultyFontSize = 28.0f;
constexpr float kChoiceY = 880.0f;
constexpr float kChoiceWidth = 360.0f;
constexpr float kChoiceHeight = 76.0f;
constexpr float kChoiceGap = 60.0f;
constexpr float kStickThreshold = 0.6f;

float Progress(float age, float delay, float sec)
{
	return std::clamp((age - delay) / sec, 0.0f, 1.0f);
}

float EaseOutCubic(float t)
{
	const float inv = 1.0f - t;
	return 1.0f - inv * inv * inv;
}

Vector4 Mix(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

/** @brief 同じ入力で同じ値になる 0〜1 の散らばり */
float Noise(float x)
{
	const float v = std::sin(x * 127.1f) * 43758.5453f;
	return v - std::floor(v);
}
} // namespace

void ResultScreen::Open(const ResultStats& stats)
{
	stats_ = stats;
	age_ = 0.0f;
	cursor_ = 0;
	motion_.Reset(cursor_);
	open_ = true;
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

void ResultScreen::SubmitHeadline(const char* text, float y, float size, const Vector4& color, float delay)
{
	const size_t length = std::strlen(text);
	const float advance = size * 0.66f;
	float x = kCenterX - advance * static_cast<float>(length - 1) * 0.5f;
	for (size_t i = 0; i < length; ++i, x += advance)
	{
		const float t = Progress(age_, delay + kLetterStagger * static_cast<float>(i), kLetterSec);
		if (t <= 0.0f || text[i] == ' ')
		{
			continue;
		}
		const char letter[2] = { text[i], '\0' };
		const float scale = 1.0f + (1.0f - EaseOutCubic(t)) * 1.2f;
		canvas_.SetAlpha(t);
		canvas_.Text(letter, x, y - (scale - 1.0f) * size * 0.5f, size * scale, color, TextAlign::Center, false, 0.0f, true);
	}
	canvas_.SetAlpha(1.0f);
}

float ResultScreen::DefenseRate() const
{
	const int success = stats_.parryCount + stats_.justDodgeCount;
	const int total = success + stats_.hitsTaken;
	return total > 0 ? static_cast<float>(success) / static_cast<float>(total) : 0.0f;
}

char ResultScreen::Rank() const
{
	// 半分は防御の成功率。残りを速さと被ダメージで分ける
	constexpr float kDefensePoints = 50.0f;
	constexpr float kTimePoints = 25.0f;
	constexpr float kDamagePoints = 25.0f;
	// この秒までは満点。同じ秒だけ過ぎると 0 点
	constexpr float kParSec = 180.0f;
	// 合計でこれだけ受けると 0 点
	constexpr float kDamageLimit = 100.0f;
	constexpr float kRankS = 90.0f;
	constexpr float kRankA = 75.0f;
	constexpr float kRankB = 55.0f;
	const float time = 1.0f - std::clamp((stats_.playSec - kParSec) / kParSec, 0.0f, 1.0f);
	const float damage = 1.0f - std::clamp(static_cast<float>(stats_.damageTaken) / kDamageLimit, 0.0f, 1.0f);
	const float score = kDefensePoints * DefenseRate() + kTimePoints * time + kDamagePoints * damage;
	return score >= kRankS ? 'S' : score >= kRankA ? 'A' : score >= kRankB ? 'B' : 'C';
}

void ResultScreen::SubmitClear()
{
	const float veil = Progress(age_, 0.0f, kRowsDelay);
	canvas_.Rect(0.0f, 0.0f, kWidth, kHeight, { 0.02f, 0.03f, 0.07f, 0.82f * veil });
	// 中央から左右へ伸びる金の帯
	const float band = EaseOutCubic(Progress(age_, kHeadlineDelay, 0.6f));
	canvas_.Rect(kCenterX - kCenterX * band, kHeadlineY - 20.0f, kWidth * band, 210.0f, { UiTheme::kGold.x, UiTheme::kGold.y, UiTheme::kGold.z, 0.14f });
	canvas_.Rect(kCenterX - kCenterX * band, kHeadlineY - 24.0f, kWidth * band, 4.0f, UiTheme::kGold);
	canvas_.Rect(kCenterX - kCenterX * band, kHeadlineY + 194.0f, kWidth * band, 4.0f, UiTheme::kGold);
	// 降り続ける光の粒
	for (int i = 0; i < 60; ++i)
	{
		const float seed = static_cast<float>(i);
		const float speed = 60.0f + Noise(seed + 0.3f) * 180.0f;
		const float y = std::fmod(Noise(seed + 0.7f) * kHeight + age_ * speed, kHeight);
		const float side = 3.0f + Noise(seed + 0.9f) * 6.0f;
		canvas_.Rect(Noise(seed) * kWidth, y, side, side, { 1.0f, 0.82f, 0.45f, 0.5f * veil });
	}
	SubmitHeadline("STAGE CLEAR", kHeadlineY, kHeadlineSize, UiTheme::kBone, kHeadlineDelay);

	const char* labels[] = { "クリアタイム", "パリィ", "ジャスト回避", "防御の成功率", "受けたダメージ" };
	constexpr int kDefenseRow = 3;
	constexpr float kPercent = 100.0f;
	const int values[] = { static_cast<int>(stats_.playSec), stats_.parryCount, stats_.justDodgeCount,
		static_cast<int>(std::lround(DefenseRate() * kPercent)), stats_.damageTaken };
	for (int i = 0; i < static_cast<int>(std::size(labels)); ++i)
	{
		const float delay = kRowsDelay + kRowStagger * static_cast<float>(i);
		const float appear = EaseOutCubic(Progress(age_, delay, 0.3f));
		if (appear <= 0.0f)
		{
			continue;
		}
		const int shown = static_cast<int>(std::lround(static_cast<float>(values[i]) * Progress(age_, delay, kCountSec)));
		char value[24];
		if (i == 0)
		{
			std::snprintf(value, sizeof(value), "%d:%02d", shown / 60, shown % 60);
		}
		else if (i == kDefenseRow)
		{
			std::snprintf(value, sizeof(value), "%d%%", shown);
		}
		else
		{
			std::snprintf(value, sizeof(value), "%d", shown);
		}
		const float x = kRowsX - (1.0f - appear) * 80.0f;
		const float y = kRowsY + kRowPitch * static_cast<float>(i);
		canvas_.SetAlpha(appear);
		canvas_.Text(labels[i], x, y + 14.0f, 32.0f, UiTheme::kBoneDim, TextAlign::Left, false);
		canvas_.Text(value, x + kRowsWidth, y, 56.0f, UiTheme::kBone, TextAlign::Right, false, 0.0f, true);
		canvas_.Rect(x, y + 68.0f, kRowsWidth, 2.0f, { 1.0f, 1.0f, 1.0f, 0.18f });
	}
	canvas_.SetAlpha(1.0f);

	const float rank = Progress(age_, kRankDelay, kRankSec);
	if (rank > 0.0f)
	{
		const char letter[2] = { Rank(), '\0' };
		const float scale = 1.0f + (1.0f - rank) * 2.0f;
		const float ring = Progress(age_, kRankDelay + kRankSec, 0.4f);
		if (ring > 0.0f && ring < 1.0f)
		{
			const float half = kRankSize * (0.5f + ring);
			UiTheme::Corners(canvas_, kRankX - half, kRankY + kRankSize * 0.55f - half, half * 2.0f, half * 2.0f, half * 0.4f, 6.0f,
				{ UiTheme::kGold.x, UiTheme::kGold.y, UiTheme::kGold.z, 1.0f - ring });
		}
		canvas_.Text("RANK", kRankX, kRankY - 10.0f, 36.0f, UiTheme::kGold, TextAlign::Center, false);
		canvas_.Text(letter, kRankX, kRankY + 20.0f - (scale - 1.0f) * kRankSize * 0.5f, kRankSize * scale, UiTheme::kGold, TextAlign::Center, false, 0.0f, true);
		canvas_.Text(stats_.easyMode ? "難しさ：やさしい" : "難しさ：ふつう", kRankX, kDifficultyY, kDifficultyFontSize, UiTheme::kBoneDim, TextAlign::Center, false);
	}
	SubmitChoices(Progress(age_, kChoiceDelay, 0.3f), UiTheme::kGold);

	// 最初の白い閃光
	const float flash = 1.0f - Progress(age_, 0.0f, kFlashSec);
	if (flash > 0.0f)
	{
		canvas_.Rect(0.0f, 0.0f, kWidth, kHeight, { 1.0f, 1.0f, 1.0f, flash });
	}
}

void ResultScreen::SubmitDefeat()
{
	const float sink = EaseOutCubic(Progress(age_, 0.0f, 1.1f));
	canvas_.Rect(0.0f, 0.0f, kWidth, kHeight, { 0.09f, 0.0f, 0.02f, 0.88f * sink });
	// 上下から黒が閉じてくる
	canvas_.Rect(0.0f, 0.0f, kWidth, 150.0f * sink, { 0.0f, 0.0f, 0.0f, 1.0f });
	canvas_.Rect(0.0f, kHeight - 150.0f * sink, kWidth, 150.0f * sink, { 0.0f, 0.0f, 0.0f, 1.0f });
	// 走るノイズの帯。最初は激しく、だんだん静かに
	const float frame = std::floor(age_ * 20.0f);
	const int bars = 6 + static_cast<int>((1.0f - Progress(age_, 0.0f, 2.0f)) * 30.0f);
	for (int i = 0; i < bars; ++i)
	{
		const float seed = frame * 13.0f + static_cast<float>(i);
		canvas_.Rect(Noise(seed) * kWidth - 200.0f, Noise(seed + 0.5f) * kHeight, 120.0f + Noise(seed + 0.2f) * 700.0f, 2.0f + Noise(seed + 0.8f) * 12.0f,
			{ UiTheme::kDanger.x, UiTheme::kDanger.y, UiTheme::kDanger.z, 0.35f });
	}

	const float headline = Progress(age_, 0.7f, 0.5f);
	if (headline > 0.0f)
	{
		// 出だしは消えかけの電灯のように点滅し、色がずれる
		const bool on = headline >= 1.0f || Noise(std::floor(age_ * 24.0f)) < headline;
		const float shift = (1.0f - Progress(age_, 0.7f, 1.6f)) * 26.0f + 3.0f;
		canvas_.SetAlpha(on ? 1.0f : 0.2f);
		canvas_.Text("SIGNAL LOST", kCenterX - shift, 300.0f, 150.0f, { 0.2f, 0.8f, 0.9f, 0.55f }, TextAlign::Center, false, 0.0f, true);
		canvas_.Text("SIGNAL LOST", kCenterX + shift, 300.0f, 150.0f, { 0.95f, 0.15f, 0.2f, 0.75f }, TextAlign::Center, false, 0.0f, true);
		canvas_.Text("SIGNAL LOST", kCenterX, 300.0f, 150.0f, UiTheme::kBone, TextAlign::Center, false, 0.0f, true);
		canvas_.SetAlpha(1.0f);
	}
	const float detail = Progress(age_, 1.6f, 0.5f);
	canvas_.SetAlpha(detail);
	canvas_.Text("接続が途切れた", kCenterX, 500.0f, 36.0f, UiTheme::kBoneDim, TextAlign::Center, false);
	char line[96];
	const int sec = static_cast<int>(stats_.playSec);
	std::snprintf(line, sizeof(line), "到達  %s      生存  %d:%02d", stats_.reached, sec / 60, sec % 60);
	canvas_.Text(line, kCenterX, 600.0f, 44.0f, UiTheme::kBone, TextAlign::Center, false, 0.0f, true);
	canvas_.Text("青い攻撃はパリィ、赤い攻撃は回避。盾はパリィで砕ける。", kCenterX, 670.0f, 28.0f, UiTheme::kGold, TextAlign::Center, false);
	constexpr float kTipIconHeight = 44.0f;
	constexpr float kTipY = 712.0f;
	canvas_.Icon(usingGamepad_ ? InputIcon::PadB : InputIcon::KeyK, kCenterX - 130.0f, kTipY, kTipIconHeight);
	canvas_.Text("パリィ", kCenterX - 50.0f, kTipY + 10.0f, 24.0f, UiTheme::kBone, TextAlign::Center, false);
	const InputIcon dodge = usingGamepad_ ? InputIcon::PadA : InputIcon::KeySpace;
	canvas_.Icon(dodge, kCenterX + 30.0f, kTipY, kTipIconHeight);
	canvas_.Text("回避", kCenterX + 60.0f + InputIconWidth(dodge, kTipIconHeight), kTipY + 10.0f, 24.0f, UiTheme::kBone, TextAlign::Center, false);
	canvas_.SetAlpha(1.0f);
	SubmitChoices(Progress(age_, kInputDelay, 0.3f), UiTheme::kDanger);
}

void ResultScreen::SubmitChoices(float appear, const Vector4& accent)
{
	if (appear <= 0.0f)
	{
		return;
	}
	const char* labels[] = { "もう一度", "タイトルへ" };
	canvas_.SetAlpha(appear);
	const auto choiceX = [](float position)
	{
		return kCenterX - kChoiceWidth - kChoiceGap * 0.5f + (kChoiceWidth + kChoiceGap) * position;
	};
	for (int i = 0; i < 2; ++i)
	{
		const float x = choiceX(static_cast<float>(i));
		const Vector4 color = Mix(UiTheme::kBone, UiTheme::kInk, motion_.GetWeight(i));
		canvas_.Rect(x, kChoiceY, kChoiceWidth, kChoiceHeight, { 1.0f, 1.0f, 1.0f, 0.1f });
		canvas_.Text(labels[i], x + kChoiceWidth * 0.5f, kChoiceY + 20.0f, 34.0f, color, TextAlign::Center, false, 0.0f, true);
	}
	// 選択の板は2つの枠の上を滑る（文字は必ず矩形より手前に出る）
	const float bandX = choiceX(motion_.GetPosition());
	DrawMenuFlash(canvas_, bandX, kChoiceY, kChoiceWidth, kChoiceHeight, motion_.GetFlash());
	canvas_.Rect(bandX, kChoiceY, kChoiceWidth, kChoiceHeight, Mix(accent, { 1.0f, 1.0f, 1.0f, 1.0f }, motion_.GetFlash()));
	constexpr float kHintIconHeight = 40.0f;
	constexpr float kHintY = kChoiceY + 100.0f;
	const float iconY = kHintY - 9.0f;
	if (usingGamepad_)
	{
		canvas_.Icon(InputIcon::PadDpad, kCenterX - 130.0f, iconY, kHintIconHeight);
		canvas_.Icon(InputIcon::PadA, kCenterX + 30.0f, iconY, kHintIconHeight);
	}
	else
	{
		canvas_.Icon(InputIcon::KeyA, kCenterX - 174.0f, iconY, kHintIconHeight);
		canvas_.Icon(InputIcon::KeyD, kCenterX - 130.0f, iconY, kHintIconHeight);
		canvas_.Icon(InputIcon::KeySpace, kCenterX - 10.0f, iconY, kHintIconHeight);
	}
	canvas_.Text("選ぶ", kCenterX - 55.0f, kHintY, 22.0f, UiTheme::kBoneDim, TextAlign::Center, false);
	canvas_.Text("決定", kCenterX + 115.0f, kHintY, 22.0f, UiTheme::kBoneDim, TextAlign::Center, false);
	canvas_.SetAlpha(1.0f);
}
