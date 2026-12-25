#pragma once
#include "HudCanvas.h"

/**
 * @brief UI 全体で揃える色と形。「映像の1コマ（フレーム）」がテーマ。
 *
 * - 形はまっすぐな矩形と細い罫線だけ（斜め・グラデ・発光は使わない）
 * - 地は墨色、文字は生成り。色はお供の金、サイバーの青、危険の赤だけ
 */
namespace UiTheme
{
// 線形色なので、画面に出ると指定より明るくなる。見た目で黒に近い灰（16 前後）になる値
inline constexpr KCE::Vector4 kInk = { 0.005f, 0.005f, 0.007f, 1.0f };
inline constexpr KCE::Vector4 kBone = { 0.92f, 0.9f, 0.84f, 1.0f };
inline constexpr KCE::Vector4 kBoneDim = { 0.55f, 0.54f, 0.5f, 1.0f };
inline constexpr KCE::Vector4 kAccent = { 0.45f, 0.82f, 0.88f, 1.0f };
inline constexpr KCE::Vector4 kGold = { 0.86f, 0.68f, 0.32f, 1.0f };
inline constexpr KCE::Vector4 kDanger = { 0.86f, 0.27f, 0.22f, 1.0f };

// 選んでいる行: 生成りの帯に墨の文字、左に金の四角
inline constexpr float kRowHeight = 56.0f;
inline constexpr float kRowFontSize = 32.0f;
inline constexpr float kRowTextInsetX = 28.0f;
inline constexpr float kRowTextInsetY = 9.0f;
inline constexpr float kRowMarkSize = 12.0f;
inline constexpr float kRowMarkGap = 16.0f;

/** @brief メニューの1行を置く */
inline void MenuRow(HudCanvas& canvas, const char* label, float x, float y, float width, bool selected)
{
	if (selected)
	{
		canvas.Rect(x, y, width, kRowHeight, kBone);
		canvas.Rect(x - kRowMarkGap - kRowMarkSize, y + (kRowHeight - kRowMarkSize) * 0.5f, kRowMarkSize, kRowMarkSize, kGold);
	}
	else
	{
		canvas.Rect(x, y + kRowHeight, width, 1.0f, { kBone.x, kBone.y, kBone.z, 0.14f });
	}
	canvas.Text(label, x + kRowTextInsetX, y + kRowTextInsetY, kRowFontSize, selected ? kInk : kBone, KCE::TextAlign::Left, false, 0.0f, KCE::GlyphRole::Heading);
}

/** @brief 四隅のかぎ括弧（ファインダーの枠） */
inline void Corners(HudCanvas& canvas, float x, float y, float width, float height, float length, float thickness, const KCE::Vector4& color)
{
	canvas.Rect(x, y, length, thickness, color);
	canvas.Rect(x, y, thickness, length, color);
	canvas.Rect(x + width - length, y, length, thickness, color);
	canvas.Rect(x + width - thickness, y, thickness, length, color);
	canvas.Rect(x, y + height - thickness, length, thickness, color);
	canvas.Rect(x, y + height - length, thickness, length, color);
	canvas.Rect(x + width - length, y + height - thickness, length, thickness, color);
	canvas.Rect(x + width - thickness, y + height - length, thickness, length, color);
}
} // namespace UiTheme
