#pragma once
#include <array>

/**
 * @brief 武器1本ぶんの違い。攻撃の数値も見た目も JSON とモデルにあって、ここは読む先だけ。
 */
struct WeaponDef
{
	// 設定画面に出す名前
	const char* label;
	// 攻撃の間・判定・威力・吹き飛び（ComboTuning）
	const char* comboPath;
	// モデル名と剣の軌跡の見た目（PlayerModelTuning）
	const char* modelPath;
};

// GameSettings の weapon と同じ並び。先頭が初期値
inline constexpr std::array<WeaponDef, 2> kWeapons = { {
	{ "刀", "json/arena/combo.json", "json/arena/player_model.json" },
	{ "大剣（試作）", "json/arena/combo_greatsword.json", "json/arena/player_model_greatsword.json" },
} };
