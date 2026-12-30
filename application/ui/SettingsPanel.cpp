#include "SettingsPanel.h"

#include <algorithm>
#include <cstdio>

#include "InputDevice.h"
#include "UiTheme.h"

#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "combat/Weapon.h"
#include "input/GameInput.h"
#include "settings/GameSettings.h"
#include "time/TimeManager.h"

namespace
{
using KCE::GlyphRole;
using KCE::TextAlign;
using KCE::Vector4;

enum Row
{
	kRowDifficulty,
	kRowCue,
	kRowWeapon,
	kRowBgm,
	kRowSe,
	kRowSensitivity,
	kRowInvertY,
	kRowVibration,
	kRowBack,
	kRowCount,
};
constexpr const char* kRowLabels[kRowCount] = { "難しさ", "合図の表示", "武器", "BGM の音量", "効果音の音量", "カメラの感度", "視点の上下反転", "パッドの振動", "もどる" };

// CueMode の番号の順
constexpr const char* kCueModeLabels[GameSettings::kCueModeCount] = { "自動", "出す", "出さない" };

// スティックを倒したとみなすしきい値
constexpr float kStickThreshold = 0.6f;

// 開く演出の秒。行は少しずつずらして出し、最後の行がこの秒で出きる
constexpr float kOpenSec = 0.2f;
constexpr float kRowStaggerSec = 0.02f;
constexpr float kRowAppearSec = kOpenSec - kRowStaggerSec * static_cast<float>(kRowCount - 1);
// 行が入ってくる距離
constexpr float kRowSlideDistance = 40.0f;
// 0 にすると HudCanvas が文字を飛ばして、文字の枠の割り当てが毎フレームずれる。見えない濃さで置いておく
constexpr float kMinRowAlpha = 0.001f;

// 背景の暗さ。ポーズの暗さから始めて、開いた瞬間に後ろが明るく見えるのを防ぐ
constexpr float kDimStartAlpha = 0.55f;
constexpr float kDimAlpha = 0.9f;
constexpr float kLeftX = 170.0f;
constexpr float kTitleY = 170.0f;
constexpr float kTitleFontSize = 76.0f;
constexpr float kRuleY = 280.0f;
constexpr float kRuleWidth = 72.0f;
constexpr float kRuleHeight = 4.0f;
constexpr float kRowTopY = 360.0f;
constexpr float kRowPitch = 61.0f;
constexpr float kRowWidth = 480.0f;
constexpr float kValueX = 720.0f;
constexpr float kGaugeStep = 30.0f;
constexpr float kGaugeWidth = 22.0f;
constexpr float kGaugeHeight = 28.0f;
constexpr float kValueTextX = 1060.0f;
constexpr float kValueFontSize = 30.0f;
// 文字の行の高さは、大きさのおよそこの倍
constexpr float kTextLineRatio = 1.2f;
// 行の名前と、値の真ん中をそろえる
constexpr float kValueInsetY = UiTheme::kRowTextInsetY + (UiTheme::kRowFontSize - kValueFontSize) * kTextLineRatio * 0.5f;
constexpr float kHintY = 940.0f;
constexpr float kHintFontSize = 22.0f;
constexpr float kHintIconHeight = 40.0f;
constexpr float kHintIconGap = 8.0f;
constexpr float kHintTextGap = 28.0f;

/** @brief delay 秒から sec 秒かけて 0→1。終わりがゆっくりになる */
float Appear(float age, float delay, float sec)
{
	const float rest = 1.0f - std::clamp((age - delay) / sec, 0.0f, 1.0f);
	return 1.0f - rest * rest;
}

void DrawGauge(HudCanvas& canvas, int value, int maxValue, float y, const Vector4& color)
{
	for (int i = 0; i < maxValue; ++i)
	{
		canvas.Rect(kValueX + kGaugeStep * static_cast<float>(i), y + (UiTheme::kRowHeight - kGaugeHeight) * 0.5f,
			kGaugeWidth, kGaugeHeight, i < value ? color : Vector4{ color.x, color.y, color.z, 0.15f });
	}
	char text[8];
	std::snprintf(text, sizeof(text), "%d", value);
	canvas.Text(text, kValueTextX, y + kValueInsetY, kValueFontSize, color, TextAlign::Left, false, 0.0f, GlyphRole::Number);
}
} // namespace

void SettingsPanel::Open()
{
	cursor_ = 0;
	menuCursor_ = MenuCursor{};
	motion_.Reset(cursor_);
	age_ = 0.0f;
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
	const float dt = KCE::RealClock().GetDeltaTime();
	age_ += dt;
	motion_.Update(cursor_, dt);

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

	// 決定で切り替わる行だけ光らせる（音量などは決定では動かない）
	if (select && (cursor_ == kRowDifficulty || cursor_ == kRowCue || cursor_ == kRowWeapon || cursor_ == kRowInvertY || cursor_ == kRowVibration))
	{
		motion_.Flash();
	}

	GameSettings& settings = GameSettings::GetInstance();
	const GameSettings::Values before = settings.Get();
	GameSettings::Values values = before;
	switch (cursor_)
	{
	case kRowDifficulty: values.easyMode = (change != 0 || select) ? !values.easyMode : values.easyMode; break;
	case kRowCue:
	{
		const int step = change != 0 ? change : (select ? 1 : 0);
		values.cueMode = (values.cueMode + step + GameSettings::kCueModeCount) % GameSettings::kCueModeCount;
		break;
	}
	case kRowWeapon:
	{
		// 決定は次の武器、左右はその向きへ。端まで行ったら回る
		const int count = static_cast<int>(kWeapons.size());
		values.weapon = (values.weapon + (change != 0 ? change : select ? 1 : 0) + count) % count;
		break;
	}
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
		|| after.vibration != before.vibration || after.easyMode != before.easyMode || after.cueMode != before.cueMode || after.weapon != before.weapon)
	{
		settings.Save();
		// 変えた後の音量で鳴らすので、効果音の大きさを耳で確かめられる
		SoundBoard::GetInstance().Play(SoundNames::kUiSelect);
	}
}

void SettingsPanel::Submit(HudCanvas& canvas, float visible)
{
	const Vector4 ink = UiTheme::kInk;
	const float open = Appear(age_, 0.0f, kOpenSec);
	const float frameAlpha = (std::max)(kMinRowAlpha, open * visible);
	canvas.SetAlpha(visible);
	canvas.SetOffset(0.0f, 0.0f);
	canvas.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, HudCanvas::kScreenHeight, { ink.x, ink.y, ink.z, kDimStartAlpha + (kDimAlpha - kDimStartAlpha) * open });
	canvas.SetAlpha(frameAlpha);
	canvas.Text("設定", kLeftX, kTitleY, kTitleFontSize, UiTheme::kBone, TextAlign::Left, false, 0.0f, GlyphRole::Heading);
	canvas.Rect(kLeftX, kRuleY, kRuleWidth * open, kRuleHeight, UiTheme::kGold);

	const GameSettings::Values& values = GameSettings::GetInstance().Get();
	// 以降に置く物を、row 行目の出方に合わせる
	const auto followRow = [&](int row)
	{
		const float appear = Appear(age_, kRowStaggerSec * static_cast<float>(row), kRowAppearSec);
		canvas.SetAlpha((std::max)(kMinRowAlpha, appear * visible));
		canvas.SetOffset((appear - 1.0f) * kRowSlideDistance, 0.0f);
	};
	followRow(cursor_);
	DrawMenuBand(canvas, kLeftX, kRowTopY, kRowPitch, kRowWidth, motion_);
	for (int i = 0; i < kRowCount; ++i)
	{
		followRow(i);
		const float y = kRowTopY + kRowPitch * static_cast<float>(i);
		DrawMenuRow(canvas, kRowLabels[i], kLeftX, y, kRowWidth, motion_.GetWeight(i));
		const Vector4 color = i == cursor_ ? UiTheme::kGold : UiTheme::kBone;
		const float textY = y + kValueInsetY;
		switch (i)
		{
		case kRowDifficulty: canvas.Text(values.easyMode ? "やさしい（受付が長い）" : "ふつう", kValueX, textY, kValueFontSize, color, TextAlign::Left, false); break;
		case kRowCue: canvas.Text(kCueModeLabels[values.cueMode], kValueX, textY, kValueFontSize, color, TextAlign::Left, false); break;
		case kRowWeapon: canvas.Text(kWeapons[static_cast<size_t>(values.weapon)].label, kValueX, textY, kValueFontSize, color, TextAlign::Left, false); break;
		case kRowBgm: DrawGauge(canvas, values.bgmVolume, GameSettings::kMaxVolume, y, color); break;
		case kRowSe: DrawGauge(canvas, values.seVolume, GameSettings::kMaxVolume, y, color); break;
		case kRowSensitivity: DrawGauge(canvas, values.cameraSensitivity, GameSettings::kMaxSensitivity, y, color); break;
		case kRowInvertY: canvas.Text(values.invertCameraY ? "オン" : "オフ", kValueX, textY, kValueFontSize, color, TextAlign::Left, false); break;
		case kRowVibration: canvas.Text(values.vibration ? "オン" : "オフ", kValueX, textY, kValueFontSize, color, TextAlign::Left, false); break;
		default: break;
		}
	}

	// 操作の案内（使っている機器のアイコン）
	canvas.SetAlpha(frameAlpha);
	canvas.SetOffset(0.0f, 0.0f);
	const float iconY = kHintY - (kHintIconHeight - kHintFontSize * kTextLineRatio) * 0.5f;
	float x = kLeftX;
	const auto icon = [&](InputIcon id) { x += canvas.Icon(id, x, iconY, kHintIconHeight) + kHintIconGap; };
	const auto label = [&](const char* text)
	{
		canvas.Text(text, x, kHintY, kHintFontSize, UiTheme::kBoneDim, TextAlign::Left, false);
		x += canvas.MeasureText(text, kHintFontSize) + kHintTextGap;
	};
	if (usingGamepad_)
	{
		icon(InputIcon::PadDpad);
		icon(InputIcon::PadStickL);
		label("選ぶ・変える");
		icon(InputIcon::PadB);
	}
	else
	{
		icon(InputIcon::KeyW);
		icon(InputIcon::KeyA);
		icon(InputIcon::KeyS);
		icon(InputIcon::KeyD);
		label("選ぶ・変える");
		icon(InputIcon::KeyK);
	}
	label("もどる");
}
