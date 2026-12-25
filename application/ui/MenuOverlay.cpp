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
using KCE::GlyphRole;
using KCE::TextAlign;
using KCE::Vector4;

// スティックを倒したとみなすしきい値
constexpr float kStickThreshold = 0.6f;
// 開くときの演出の秒
constexpr float kOpenSec = 0.22f;
// 閉じるときに消えるまでの秒
constexpr float kCloseSec = 0.15f;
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
// 帯が次の行へ滑る秒と、選んだ行の文字が右へ寄る量
constexpr float kCursorSlideSec = 0.1f;
constexpr float kSelectedShiftX = 8.0f;
// 決定の光: 長さ、広がる幅、濃さ
constexpr float kFlashSec = 0.12f;
constexpr float kFlashSpread = 14.0f;
constexpr float kFlashAlpha = 0.6f;
constexpr float kRuleAlpha = 0.14f;
constexpr Vector4 kFlashColor = { 1.0f, 1.0f, 1.0f, 1.0f };

/** @brief 終わりがゆっくりになる曲線 */
float EaseOut(float t)
{
	return 1.0f - (1.0f - t) * (1.0f - t);
}

Vector4 Mix(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

float RealNowSec()
{
	return KCE::TimeManager::GetInstance().GetContext(KCE::RealClock()).realGameTime;
}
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

void MenuMotion::Reset(int cursor)
{
	from_ = static_cast<float>(cursor);
	target_ = cursor;
	slide_ = 1.0f;
	flashSec_ = 0.0f;
}

void MenuMotion::Update(int cursor, float dt)
{
	if (cursor != target_)
	{
		// 滑っている途中で動かしても、今の位置から続ける
		from_ = GetPosition();
		target_ = cursor;
		slide_ = 0.0f;
	}
	slide_ = (std::min)(1.0f, slide_ + dt / kCursorSlideSec);
	flashSec_ = (std::max)(0.0f, flashSec_ - dt);
}

void MenuMotion::Flash()
{
	slide_ = 1.0f;
	flashSec_ = kFlashSec;
}

float MenuMotion::GetPosition() const
{
	return from_ + (static_cast<float>(target_) - from_) * EaseOut(slide_);
}

float MenuMotion::GetWeight(int row) const
{
	const float distance = GetPosition() - static_cast<float>(row);
	return std::clamp(1.0f - (distance < 0.0f ? -distance : distance), 0.0f, 1.0f);
}

float MenuMotion::GetFlash() const
{
	return flashSec_ / kFlashSec;
}

void DrawMenuFlash(HudCanvas& canvas, float x, float y, float width, float height, float flash)
{
	if (flash <= 0.0f)
	{
		return;
	}
	const float spread = kFlashSpread * (1.0f - flash);
	canvas.Rect(x - spread, y - spread, width + spread * 2.0f, height + spread * 2.0f,
		{ kFlashColor.x, kFlashColor.y, kFlashColor.z, kFlashAlpha * flash });
}

void DrawMenuBand(HudCanvas& canvas, float x, float y, float pitch, float width, const MenuMotion& motion)
{
	const float top = y + pitch * motion.GetPosition();
	DrawMenuFlash(canvas, x, top, width, UiTheme::kRowHeight, motion.GetFlash());
	canvas.Rect(x, top, width, UiTheme::kRowHeight, Mix(UiTheme::kBone, kFlashColor, motion.GetFlash()));
	canvas.Rect(x - UiTheme::kRowMarkGap - UiTheme::kRowMarkSize, top + (UiTheme::kRowHeight - UiTheme::kRowMarkSize) * 0.5f,
		UiTheme::kRowMarkSize, UiTheme::kRowMarkSize, UiTheme::kGold);
}

void DrawMenuRow(HudCanvas& canvas, const char* label, float x, float y, float width, float weight)
{
	const Vector4 bone = UiTheme::kBone;
	canvas.Rect(x, y + UiTheme::kRowHeight, width, 1.0f, { bone.x, bone.y, bone.z, kRuleAlpha * (1.0f - weight) });
	canvas.Text(label, x + UiTheme::kRowTextInsetX + kSelectedShiftX * weight, y + UiTheme::kRowTextInsetY, UiTheme::kRowFontSize,
		Mix(bone, UiTheme::kInk, weight), TextAlign::Left, false, 0.0f, GlyphRole::Heading);
}

bool MenuOverlay::Initialize(KCE::SceneManager* sceneManager)
{
	open_ = false;
	closing_ = false;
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
	motion_.Reset(cursor_);
	age_ = 0.0f;
	open_ = true;
	closing_ = false;
	Submit();
}

void MenuOverlay::Close()
{
	if (!open_)
	{
		return;
	}
	open_ = false;
	closing_ = true;
	closeStartSec_ = RealNowSec();
	// 設定から直接閉じたときも同じ絵のまま消したいので、settings_ は消え終わってから閉じる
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
	const float dt = KCE::RealClock().GetDeltaTime();
	age_ += dt;
	if (settings_.IsOpen())
	{
		settings_.Update();
		motion_.Update(cursor_, dt);
		Submit();
		return -1;
	}
	menuCursor_.Update(cursor_, itemCount_);
	motion_.Update(cursor_, dt);
	int decided = -1;
	if (!firstFrame && age_ >= inputDelaySec_ && KCE::GameInput::GetInstance()->IsTriggered(KCE::GameAction::Select))
	{
		SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
		motion_.Flash();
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
	if (closing_)
	{
		const float visible = 1.0f - (RealNowSec() - closeStartSec_) / kCloseSec;
		if (visible <= 0.0f)
		{
			closing_ = false;
			settings_.Close();
			return;
		}
		Submit(visible);
	}
	if (open_ || closing_)
	{
		canvas_.Draw();
	}
}

void MenuOverlay::Submit(float visible)
{
	const float t = std::clamp(age_ / kOpenSec, 0.0f, 1.0f);
	const float ease = EaseOut(t);
	const Vector4 ink = UiTheme::kInk;

	canvas_.Begin();
	if (settings_.IsOpen())
	{
		settings_.Submit(canvas_, visible);
		// 「設定」を決めた光は、下の画面が消えた後も同じ場所に残す
		canvas_.SetAlpha(visible);
		canvas_.SetOffset(0.0f, 0.0f);
		DrawMenuFlash(canvas_, kLeftX, kItemTopY + kItemHeight * motion_.GetPosition(), kItemWidth, UiTheme::kRowHeight, motion_.GetFlash());
		return;
	}
	canvas_.SetAlpha(visible);
	canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, HudCanvas::kScreenHeight, { ink.x, ink.y, ink.z, kDimAlpha * ease });
	canvas_.SetAlpha(ease * visible);
	UiTheme::Corners(canvas_, kCornerMargin, kCornerMargin, HudCanvas::kScreenWidth - kCornerMargin * 2.0f,
		HudCanvas::kScreenHeight - kCornerMargin * 2.0f, kCornerLength, kCornerThickness, UiTheme::kBoneDim);
	canvas_.SetOffset((ease - 1.0f) * kSlideDistance, 0.0f);
	canvas_.Rect(0.0f, 0.0f, kPanelWidth, HudCanvas::kScreenHeight, { ink.x, ink.y, ink.z, kPanelAlpha });
	canvas_.Rect(kPanelWidth, 0.0f, 1.0f, HudCanvas::kScreenHeight, UiTheme::kBoneDim);
	canvas_.Text(title_, kLeftX, kTitleY, kTitleFontSize, UiTheme::kBone, TextAlign::Left, false, 0.0f, HudCanvas::DisplayRole(title_));
	canvas_.Rect(kLeftX, kRuleY, kRuleWidth * ease, kRuleHeight, accent_);
	DrawMenuBand(canvas_, kLeftX, kItemTopY, kItemHeight, kItemWidth, motion_);
	for (int i = 0; i < itemCount_; ++i)
	{
		DrawMenuRow(canvas_, items_[i], kLeftX, kItemTopY + kItemHeight * static_cast<float>(i), kItemWidth, motion_.GetWeight(i));
	}
	if (showControls_)
	{
		canvas_.SetOffset(0.0f, 0.0f);
		DrawControls(canvas_, kControlsX, kControlsY);
	}
}
