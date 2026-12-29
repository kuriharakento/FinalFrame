#pragma once

/**
 * @brief 遊ぶ人が変える設定（難しさ・音量・カメラ・振動）。json/settings/game_settings.json に残す。
 *
 * - 音量と感度は 0〜10 などの段で持つ（画面の表示と保存の値をそろえる）
 * - ファイルが無ければ既定値。メインスレッドからだけ使う
 */
class GameSettings
{
public:
	static constexpr int kMaxVolume = 10;
	static constexpr int kMinSensitivity = 1;
	static constexpr int kMaxSensitivity = 10;
	// この段が倍率 1（調整値そのまま）
	static constexpr int kDefaultSensitivity = 5;

	struct Values
	{
		int bgmVolume = kMaxVolume;
		int seVolume = kMaxVolume;
		int cameraSensitivity = kDefaultSensitivity;
		bool invertCameraY = false;
		bool vibration = true;
		// やさしい: パリィの受付が長く、「今！」の指示が出る。false で「ふつう」
		bool easyMode = false;
		// 使う武器（combat/Weapon.h の kWeapons の番号）
		int weapon = 0;
	};

	/** @brief アプリに1つだけの実体 */
	static GameSettings& GetInstance();

	/** @brief ファイルを読んで反映する。SoundBoard の初期化の後に呼ぶ */
	void Load();

	/** @brief 今の値をファイルに書く。書けなければログに出すだけ */
	void Save() const;

	const Values& Get() const { return values_; }

	/** @brief 値を差し替えて、範囲に収めて反映する。保存はしない */
	void Set(const Values& values);

	/** @brief カメラの回転の速さに掛ける倍率 */
	float GetCameraSensitivityScale() const;

private:
	GameSettings() = default;

	Values values_;
};
