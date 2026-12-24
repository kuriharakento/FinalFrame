#pragma once
#include <array>
#include <cstddef>

/**
 * @brief キー・ボタンの絵。画像は tools/make_input_icons.ps1 で作る。
 */
enum class InputIcon
{
	KeyW, KeyA, KeyS, KeyD, KeyJ, KeyK, KeyE, KeyF, KeyQ, KeyR,
	KeySpace, KeyShift, KeyTab,
	MouseLeft, MouseRight,
	PadA, PadB, PadX, PadY, PadLB, PadRB,
	PadStickL, PadStickL3, PadStickR3, PadBack, PadDpad,
	// 並びの終わり（絵ではない）
	Count,
};

/** @brief 絵のファイルと、横 ÷ 縦 */
struct InputIconInfo
{
	const char* path;
	float aspect;
};

inline constexpr float kSquareIcon = 1.0f;
inline constexpr float kWideIcon = 2.0f;
inline constexpr float kShoulderIcon = 1.5f;

// InputIcon と同じ並び
inline constexpr std::array<InputIconInfo, static_cast<size_t>(InputIcon::Count)> kInputIcons = { {
	{ "textures/input/key_w.png", kSquareIcon },
	{ "textures/input/key_a.png", kSquareIcon },
	{ "textures/input/key_s.png", kSquareIcon },
	{ "textures/input/key_d.png", kSquareIcon },
	{ "textures/input/key_j.png", kSquareIcon },
	{ "textures/input/key_k.png", kSquareIcon },
	{ "textures/input/key_e.png", kSquareIcon },
	{ "textures/input/key_f.png", kSquareIcon },
	{ "textures/input/key_q.png", kSquareIcon },
	{ "textures/input/key_r.png", kSquareIcon },
	{ "textures/input/key_space.png", kWideIcon },
	{ "textures/input/key_shift.png", kWideIcon },
	{ "textures/input/key_tab.png", kWideIcon },
	{ "textures/input/mouse_left.png", kSquareIcon },
	{ "textures/input/mouse_right.png", kSquareIcon },
	{ "textures/input/pad_a.png", kSquareIcon },
	{ "textures/input/pad_b.png", kSquareIcon },
	{ "textures/input/pad_x.png", kSquareIcon },
	{ "textures/input/pad_y.png", kSquareIcon },
	{ "textures/input/pad_lb.png", kShoulderIcon },
	{ "textures/input/pad_rb.png", kShoulderIcon },
	{ "textures/input/pad_stick_l.png", kSquareIcon },
	{ "textures/input/pad_stick_l3.png", kSquareIcon },
	{ "textures/input/pad_stick_r3.png", kSquareIcon },
	{ "textures/input/pad_back.png", kSquareIcon },
	{ "textures/input/pad_dpad.png", kSquareIcon },
} };

/** @brief 指定した高さで描いたときの幅 */
inline float InputIconWidth(InputIcon icon, float height)
{
	return height * kInputIcons[static_cast<size_t>(icon)].aspect;
}
