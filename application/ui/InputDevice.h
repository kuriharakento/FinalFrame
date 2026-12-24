#pragma once
#include <cmath>

#include "input/GameInput.h"
#include "input/Input.h"

/**
 * @brief 最後に触ったのがパッドかキーボード・マウスかを返す（ボタン表示の切り替え用）。
 * @param current 今の値。何も触っていなければ、そのまま返す
 */
inline bool UpdateUsingGamepad(bool current)
{
	constexpr float kStickDeadzone = 0.3f;
	constexpr DWORD kPadButtons[] = {
		XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y,
		XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER, XINPUT_GAMEPAD_START, XINPUT_GAMEPAD_BACK,
	};
	constexpr BYTE kKeys[] = { DIK_W, DIK_A, DIK_S, DIK_D, DIK_J, DIK_K, DIK_E, DIK_F, DIK_Q, DIK_R, DIK_SPACE, DIK_LSHIFT, DIK_TAB, DIK_UP, DIK_DOWN, DIK_LEFT, DIK_RIGHT };

	const KCE::Input* input = KCE::Input::GetInstance();
	const DWORD padIndex = KCE::GameInput::GetInstance()->GetGamepadIndex();
	const bool connected = input->IsConnected(padIndex);
	if (connected)
	{
		const KCE::Vector2 stick = input->GetLeftStick(padIndex);
		bool pad = std::sqrt(stick.x * stick.x + stick.y * stick.y) > kStickDeadzone;
		for (const DWORD button : kPadButtons)
		{
			pad = pad || input->IsButtonPressed(padIndex, button);
		}
		if (pad)
		{
			return true;
		}
	}
	for (const BYTE key : kKeys)
	{
		if (input->PushKey(key))
		{
			return false;
		}
	}
	return connected && current;
}
