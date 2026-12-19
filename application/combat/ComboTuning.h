#pragma once
#include <array>
#include <string>

#include "scene/play/arena/ArenaTuning.h"

/**
 * @brief コンボ1段ぶんの調整値。時間は秒（プレイヤーの時計。ヒットストップ中は進まない）。
 */
struct ComboStepTuning
{
	// 予備動作。構えて溜める時間。判定はまだ出ない
	float anticipationSec = 0.1f;
	// 判定が出ている時間
	float activeSec = 0.1f;
	// 後隙。判定が消えてから動けるようになるまで
	float recoverySec = 0.2f;
	// 後隙が始まってから、次の段へつなげられるようになるまでの時間（recoverySec 以下にする）
	float chainStartSec = 0.1f;
	// 判定の球の半径（m）
	float hitRadius = 1.1f;
	// 判定の中心を、体の前へ出す距離（m）
	float hitForwardOffset = 1.0f;
	// 判定の中心の高さ（足元から。m）
	float hitHeight = 0.9f;
	// 判定が出ているあいだに前進する距離（m）
	float advanceDistance = 0.8f;
	// 与えるダメージ
	int damage = 10;
	// ヒット演出の強さ（0〜1）。段が進むほど強くする
	float intensity = 0.4f;
	// ヒット演出のプロファイル名（weak / medium / strong）
	std::string hitProfile = "weak";
};

/**
 * @brief 近接コンボの調整値。JSON は Resources/json/arena/combo.json。
 *
 * - JSON の項目名は step1_anticipationSec のように、段の番号を頭に付ける
 */
class ComboTuning : public ArenaTuningBase
{
public:
	// コンボの段数
	static constexpr size_t kStepCount = 3;

	ComboTuning();

	std::array<ComboStepTuning, kStepCount> steps;
	// 入力バッファ。攻撃ボタンを、動けるようになる少し前に押しても、この時間は覚えておく（秒）
	float inputBufferSec = 0.25f;
	// プレイヤーの最大 HP
	int playerMaxHp = 100;
	// 被弾後の無敵時間（秒）
	float playerInvincibleSec = 0.6f;
	// 判定の範囲を線で描くか（デバッグ表示）
	bool showHitbox = true;
};
