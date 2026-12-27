#pragma once
#include <initializer_list>

#include "UiTheme.h"
#include "combat/PlayerSkills.h"

/**
 * @brief 操作の一覧を、キー・ボタンの絵で並べる（ポーズ画面）。割り当て（GameInput）を変えたら、ここも直す。
 * @param x 左上の X
 * @param y 左上の Y
 */
inline void DrawControls(HudCanvas& canvas, float x, float y)
{
	constexpr float kRowPitch = 68.0f;
	constexpr float kIconHeight = 52.0f;
	constexpr float kIconGap = 8.0f;
	constexpr float kKeyX = 360.0f;
	constexpr float kKeyWidth = 260.0f;
	constexpr float kPadX = 640.0f;
	constexpr float kPadWidth = 220.0f;
	constexpr float kFontSize = 28.0f;
	constexpr float kHeadSize = 22.0f;
	canvas.Text("キーボード", x + kKeyX + kKeyWidth * 0.5f, y - 40.0f, kHeadSize, UiTheme::kBoneDim, KCE::TextAlign::Center, false);
	canvas.Text("パッド", x + kPadX + kPadWidth * 0.5f, y - 40.0f, kHeadSize, UiTheme::kBoneDim, KCE::TextAlign::Center, false);

	// 絵を、列の中央にそろえて横に並べる
	const auto icons = [&](float center, float top, std::initializer_list<InputIcon> list)
	{
		float total = -kIconGap;
		for (const InputIcon icon : list)
		{
			total += InputIconWidth(icon, kIconHeight) + kIconGap;
		}
		float left = center - total * 0.5f;
		for (const InputIcon icon : list)
		{
			left += canvas.Icon(icon, left, top, kIconHeight) + kIconGap;
		}
	};
	float top = y;
	const auto row = [&](const char* action, bool skill, std::initializer_list<InputIcon> keyboard, std::initializer_list<InputIcon> pad)
	{
		canvas.Text(action, x, top + 10.0f, kFontSize, skill ? UiTheme::kGold : UiTheme::kBone, KCE::TextAlign::Left, false);
		icons(x + kKeyX + kKeyWidth * 0.5f, top, keyboard);
		icons(x + kPadX + kPadWidth * 0.5f, top, pad);
		canvas.Rect(x, top + kRowPitch - 8.0f, kPadX + kPadWidth, 1.0f, { 1.0f, 1.0f, 1.0f, 0.1f });
		top += kRowPitch;
	};
	using enum InputIcon;
	row("移動", false, { KeyW, KeyA, KeyS, KeyD }, { PadStickL });
	row("攻撃", false, { KeyJ, MouseLeft }, { PadX });
	row("回避", false, { KeySpace }, { PadA });
	row("パリィ", false, { KeyK, MouseRight }, { PadB });
	row("抜刀突進", true, { KeyE }, { PadRB });
	row(kUltimateName, true, { KeyF }, { PadStickL3 });
	row("お供の拘束", true, { KeyQ }, { PadY });
	row("視点を戻す", false, { KeyR }, { PadStickR3 });
}
