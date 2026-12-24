#include "MenuOverlay.h"

#include <algorithm>

#include "ControlsHelp.h"
#include "UiTheme.h"

#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "input/GameInput.h"
#include "time/TimeManager.h"

namespace
{
using KCE::TextAlign;
using KCE::Vector4;

// スティックを倒したとみなすしきい値
constexpr float kStickThreshold = 0.6f;
// 開くときの演出の秒
constexpr float kOpenSec = 0.22f;
// 背景の暗さと、左に出る板
constexpr float kDimAlpha = 0.55f;
constexpr float kPanelWidth = 860.0f;
constexpr float kPanelAlpha = 0.95f;
constexpr float kLeftX = 140.0f;
constexpr float kTitleFontSize = 76.0f;
constexpr float kTitleY = 170.0f;
constexpr float kRuleY = 280.0f;
constexpr float kRuleWidth = 72.0f;
constexpr float kRuleHeight = 4.0f;
constexpr float kItemTopY = 430.0f;
constexpr float kItemHeight = 72.0f;
constexpr float kItemWidth = 500.0f;
// 開くときに板が入ってくる距離
constexpr float kSlideDistance = 120.0f;
constexpr float kControlsX = 950.0f;
constexpr float kControlsY = 250.0f;
constexpr float kCornerMargin = 56.0f;
constexpr float kCornerLength = 40.0f;
constexpr float kCornerThickness = 3.0f;
} // namespace

bool MenuCursor::Update(int& cursor, int count)
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	int move = 0;
	if (input->IsTriggered(KCE::GameAction::MoveForward)) { move = -1; }
	if (input->IsTriggered(KCE::GameAction::MoveBack)) { move = 1; }
	const float stickY = input->GetMoveVector().y;
	const int stick = stickY > kStickThreshold ? 1 : (stickY < -kStickThreshold ? -1 : 0);
	if (stick != 0 && stick != lastStick_)
	{
		// 上に倒したら前の項目へ（番号は減る）
		move = -stick;
	}
	lastStick_ = stick;
	if (move == 0 || count <= 0)
	{
		return false;
	}
	cursor = (cursor + move + count) % count;
	SoundBoard::GetInstance().Play(SoundNames::kUiSelect);
	return true;
}

bool MenuOverlay::Initialize(KCE::SceneManager* sceneManager)
{
	open_ = false;
	return canvas_.Initialize(sceneManager);
}

void MenuOverlay::Open(const char* title, std::initializer_list<const char*> items, const Vector4& accent, float inputDelaySec)
{
	title_ = title;
	settings_.Close();
	settingsIndex_ = -1;
	showControls_ = false;
	itemCount_ = 0;
	for (const char* item : items)
	{
		if (itemCount_ < kMaxItems)
		{
			items_[itemCount_++] = item;
		}
	}
	accent_ = accent;
	inputDelaySec_ = inputDelaySec;
	cursor_ = 0;
	age_ = 0.0f;
	open_ = true;
	Submit();
}

void MenuOverlay::ShowSettings()
{
	if (itemCount_ <= 0 || settingsIndex_ >= 0)
	{
		return;
	}
	settingsIndex_ = itemCount_ - 1;
	items_[itemCount_] = items_[settingsIndex_];
	items_[settingsIndex_] = "設定";
	++itemCount_;
	Submit();
}

int MenuOverlay::Update()
{
	if (!open_)
	{
		return -1;
	}
	const bool firstFrame = age_ <= 0.0f;
	age_ += KCE::RealClock().GetDeltaTime();
	if (settings_.IsOpen())
	{
		settings_.Update();
		Submit();
		return -1;
	}
	menuCursor_.Update(cursor_, itemCount_);
	int decided = -1;
	if (!firstFrame && age_ >= inputDelaySec_ && KCE::GameInput::GetInstance()->IsTriggered(KCE::GameAction::Select))
	{
		SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
		if (cursor_ == settingsIndex_)
		{
			settings_.Open();
		}
		else
		{
			// 「設定」より下の行は、足した分を引いて返す
			decided = settingsIndex_ >= 0 && cursor_ > settingsIndex_ ? cursor_ - 1 : cursor_;
		}
	}
	Submit();
	return decided;
}

void MenuOverlay::Draw()
{
	if (open_)
	{
		canvas_.Draw();
	}
}

void MenuOverlay::Submit()
{
	const float t = std::clamp(age_ / kOpenSec, 0.0f, 1.0f);
	// 終わりがゆっくりになる曲線
	const float ease = 1.0f - (1.0f - t) * (1.0f - t);
	const Vector4 ink = UiTheme::kInk;

	canvas_.Begin();
	if (settings_.IsOpen())
	{
		settings_.Submit(canvas_);
		return;
	}
	canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, HudCanvas::kScreenHeight, { ink.x, ink.y, ink.z, kDimAlpha * ease });
	canvas_.SetAlpha(ease);
	UiTheme::Corners(canvas_, kCornerMargin, kCornerMargin, HudCanvas::kScreenWidth - kCornerMargin * 2.0f,
		HudCanvas::kScreenHeight - kCornerMargin * 2.0f, kCornerLength, kCornerThickness, UiTheme::kBoneDim);
	canvas_.SetOffset((ease - 1.0f) * kSlideDistance, 0.0f);
	canvas_.Rect(0.0f, 0.0f, kPanelWidth, HudCanvas::kScreenHeight, { ink.x, ink.y, ink.z, kPanelAlpha });
	canvas_.Rect(kPanelWidth, 0.0f, 1.0f, HudCanvas::kScreenHeight, UiTheme::kBoneDim);
	canvas_.Text(title_, kLeftX, kTitleY, kTitleFontSize, UiTheme::kBone, TextAlign::Left, false, 0.0f, true);
	canvas_.Rect(kLeftX, kRuleY, kRuleWidth * ease, kRuleHeight, accent_);
	for (int i = 0; i < itemCount_; ++i)
	{
		UiTheme::MenuRow(canvas_, items_[i], kLeftX, kItemTopY + kItemHeight * static_cast<float>(i), kItemWidth, i == cursor_);
	}
	if (showControls_)
	{
		canvas_.SetOffset(0.0f, 0.0f);
		DrawControls(canvas_, kControlsX, kControlsY);
	}
}
