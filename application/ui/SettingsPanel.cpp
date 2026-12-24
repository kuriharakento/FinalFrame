#include "SettingsPanel.h"

#include <cstdio>

#include "InputDevice.h"
#include "UiTheme.h"

#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "input/GameInput.h"
#include "settings/GameSettings.h"

namespace
{
using KCE::TextAlign;
using KCE::Vector4;

enum Row
{
	kRowBgm,
	kRowSe,
	kRowSensitivity,
	kRowInvertY,
	kRowVibration,
	kRowBack,
	kRowCount,
};
constexpr const char* kRowLabels[kRowCount] = { "BGM の音量", "効果音の音量", "カメラの感度", "視点の上下反転", "パッドの振動", "もどる" };

// スティックを倒したとみなすしきい値
constexpr float kStickThreshold = 0.6f;

constexpr float kDimAlpha = 0.9f;
constexpr float kLeftX = 170.0f;
constexpr float kTitleY = 170.0f;
constexpr float kTitleFontSize = 76.0f;
constexpr float kRuleY = 280.0f;
constexpr float kRuleWidth = 72.0f;
constexpr float kRuleHeight = 4.0f;
constexpr float kRowTopY = 360.0f;
constexpr float kRowPitch = 76.0f;
constexpr float kRowWidth = 480.0f;
constexpr float kValueX = 720.0f;
constexpr float kGaugeStep = 30.0f;
constexpr float kGaugeWidth = 22.0f;
constexpr float kGaugeHeight = 28.0f;
constexpr float kValueTextX = 1060.0f;
constexpr float kValueFontSize = 30.0f;
constexpr float kHintY = 940.0f;
constexpr float kHintFontSize = 22.0f;
constexpr float kHintIconHeight = 40.0f;
constexpr float kHintIconGap = 8.0f;
constexpr float kHintTextWidth = 130.0f;

void DrawGauge(HudCanvas& canvas, int value, int maxValue, float y, const Vector4& color)
{
	for (int i = 0; i < maxValue; ++i)
	{
		canvas.Rect(kValueX + kGaugeStep * static_cast<float>(i), y + (UiTheme::kRowHeight - kGaugeHeight) * 0.5f,
			kGaugeWidth, kGaugeHeight, i < value ? color : Vector4{ color.x, color.y, color.z, 0.15f });
	}
	char text[8];
	std::snprintf(text, sizeof(text), "%d", value);
	canvas.Text(text, kValueTextX, y + UiTheme::kRowTextInsetY, kValueFontSize, color, TextAlign::Left, false);
}
} // namespace

void SettingsPanel::Open()
{
	cursor_ = 0;
	menuCursor_ = MenuCursor{};
	// 倒したままのスティックで値が動かないようにする
	const float stickX = KCE::GameInput::GetInstance()->GetMoveVector().x;
	lastStickX_ = stickX > kStickThreshold ? 1 : (stickX < -kStickThreshold ? -1 : 0);
	open_ = true;
}

void SettingsPanel::Update()
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	usingGamepad_ = UpdateUsingGamepad(usingGamepad_);
	menuCursor_.Update(cursor_, kRowCount);

	int change = 0;
	if (input->IsTriggered(KCE::GameAction::MoveLeft)) { change = -1; }
	if (input->IsTriggered(KCE::GameAction::MoveRight)) { change = 1; }
	const float stickX = input->GetMoveVector().x;
	const int stick = stickX > kStickThreshold ? 1 : (stickX < -kStickThreshold ? -1 : 0);
	if (stick != 0 && stick != lastStickX_)
	{
		change = stick;
	}
	lastStickX_ = stick;

	const bool select = input->IsTriggered(KCE::GameAction::Select);
	if (input->IsTriggered(KCE::GameAction::Parry) || (select && cursor_ == kRowBack))
	{
		SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
		Close();
		return;
	}

	GameSettings& settings = GameSettings::GetInstance();
	const GameSettings::Values before = settings.Get();
	GameSettings::Values values = before;
	switch (cursor_)
	{
	case kRowBgm: values.bgmVolume += change; break;
	case kRowSe: values.seVolume += change; break;
	case kRowSensitivity: values.cameraSensitivity += change; break;
	case kRowInvertY: values.invertCameraY = (change != 0 || select) ? !values.invertCameraY : values.invertCameraY; break;
	case kRowVibration: values.vibration = (change != 0 || select) ? !values.vibration : values.vibration; break;
	default: break;
	}
	settings.Set(values);
	const GameSettings::Values& after = settings.Get();
	// 端で押し続けた分は、値が変わらないので書かない
	if (after.bgmVolume != before.bgmVolume || after.seVolume != before.seVolume
		|| after.cameraSensitivity != before.cameraSensitivity || after.invertCameraY != before.invertCameraY
		|| after.vibration != before.vibration)
	{
		settings.Save();
		// 変えた後の音量で鳴らすので、効果音の大きさを耳で確かめられる
		SoundBoard::GetInstance().Play(SoundNames::kUiSelect);
	}
}

void SettingsPanel::Submit(HudCanvas& canvas)
{
	const Vector4 ink = UiTheme::kInk;
	canvas.SetAlpha(1.0f);
	canvas.SetOffset(0.0f, 0.0f);
	canvas.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, HudCanvas::kScreenHeight, { ink.x, ink.y, ink.z, kDimAlpha });
	canvas.Text("設定", kLeftX, kTitleY, kTitleFontSize, UiTheme::kBone, TextAlign::Left, false, 0.0f, true);
	canvas.Rect(kLeftX, kRuleY, kRuleWidth, kRuleHeight, UiTheme::kGold);

	const GameSettings::Values& values = GameSettings::GetInstance().Get();
	for (int i = 0; i < kRowCount; ++i)
	{
		const float y = kRowTopY + kRowPitch * static_cast<float>(i);
		UiTheme::MenuRow(canvas, kRowLabels[i], kLeftX, y, kRowWidth, i == cursor_);
		const Vector4 color = i == cursor_ ? UiTheme::kGold : UiTheme::kBone;
		const float textY = y + UiTheme::kRowTextInsetY;
		switch (i)
		{
		case kRowBgm: DrawGauge(canvas, values.bgmVolume, GameSettings::kMaxVolume, y, color); break;
		case kRowSe: DrawGauge(canvas, values.seVolume, GameSettings::kMaxVolume, y, color); break;
		case kRowSensitivity: DrawGauge(canvas, values.cameraSensitivity, GameSettings::kMaxSensitivity, y, color); break;
		case kRowInvertY: canvas.Text(values.invertCameraY ? "オン" : "オフ", kValueX, textY, kValueFontSize, color, TextAlign::Left, false); break;
		case kRowVibration: canvas.Text(values.vibration ? "オン" : "オフ", kValueX, textY, kValueFontSize, color, TextAlign::Left, false); break;
		default: break;
		}
	}

	// 操作の案内（使っている機器のアイコン）
	const float iconY = kHintY - (kHintIconHeight - kHintFontSize) * 0.5f;
	float x = kLeftX;
	const auto icon = [&](InputIcon id) { x += canvas.Icon(id, x, iconY, kHintIconHeight) + kHintIconGap; };
	const auto label = [&](const char* text)
	{
		canvas.Text(text, x, kHintY, kHintFontSize, UiTheme::kBoneDim, TextAlign::Left, false);
		x += kHintTextWidth;
	};
	if (usingGamepad_)
	{
		icon(InputIcon::PadDpad);
		icon(InputIcon::PadStickL);
		label("選ぶ・変える");
		x += kHintIconGap;
		icon(InputIcon::PadB);
	}
	else
	{
		icon(InputIcon::KeyW);
		icon(InputIcon::KeyA);
		icon(InputIcon::KeyS);
		icon(InputIcon::KeyD);
		label("選ぶ・変える");
		x += kHintIconGap;
		icon(InputIcon::KeyK);
	}
	label("もどる");
}
