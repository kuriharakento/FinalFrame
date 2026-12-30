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
	// 体の動きに使うコンボの段（1〜3）。分岐だけ JSON に出す
	int motionStep = 1;
	// 当てたときに、自機と敵が止まる時間（秒。実時間）。強さの影響は受けない
	float hitStopSec = 0.05f;
	// 当てた相手だけ、さらに止める秒
	float targetHoldSec = 0.0f;
	// 当てた相手が光る長さに掛ける倍率
	float flashScale = 1.0f;
	// 火花とカメラの揺れに掛ける倍率
	float impactScale = 1.0f;
	// 敵ののけぞりに掛ける倍率
	float recoilScale = 1.0f;
	// 当たった所に残す、斬った向きの線の長さ（m）
	float slashLength = 2.4f;
	// 動きの緩急の強さ。0 で一定の速さ、1 で「構えて止まる・一瞬で振る・振り切って止まる」。技の長さと判定は変えない
	float tempo = 0.0f;
	// 当てたザコを吹き飛ばす距離（m）。0 なら飛ばさない（下の launch〜 は使わない）
	float launchMeters = 0.0f;
	// 宙にいる秒、いちばん高い所（m）、後ろへ回る数
	float launchSec = 0.0f;
	float launchHeight = 0.0f;
	float launchFlips = 0.0f;
	// 飛ばす向きに混ぜる横の割合。-1 で攻撃の向きの左、1 で右、0 なら自機から離れる向き
	float launchSide = 0.0f;
	// 飛ばした相手が動けない秒（敵の時計）。振りかぶりや突進も中断させる
	float launchStunSec = 0.0f;
	// 振りと命中の音の高さ（半音）。下げると重く聞こえる
	float soundSemitones = 0.0f;
	// 振り下ろした所の床を割る半径（m）。0 なら割らない。敵に当たらなくても出る
	float groundRadius = 0.0f;
	// この段を当てたときに、必殺技のゲージとボスの崩しが増える量の倍率。段が多い武器は下げて、1周の量を揃える
	float gaugeScale = 1.0f;
};

/**
 * @brief 近接コンボの調整値。JSON は Resources/json/arena/combo.json。
 *
 * - JSON の項目名は step1_anticipationSec のように、段の番号（分岐は sweep / thrust）を頭に付ける
 */
class ComboTuning : public ArenaTuningBase
{
public:
	// 持てる段数の上限。実際の段数は武器ごとの stepCount
	static constexpr size_t kMaxStepCount = 5;
	// 分岐。段のうしろに並べる
	static constexpr size_t kSweep = kMaxStepCount;      // 2段目のあと、間を空けて押す。囲まれたときの締め
	static constexpr size_t kThrust = kMaxStepCount + 1; // 回避直後に押す。離れた相手に詰める入り。2段目につながる
	static constexpr size_t kMoveCount = kMaxStepCount + 2;

	ComboTuning();

	/** @brief この武器のコンボの段数（1〜kMaxStepCount）。最後の段が締め */
	size_t GetStepCount() const { return static_cast<size_t>(stepCount < 1 ? 1 : stepCount > static_cast<int>(kMaxStepCount) ? static_cast<int>(kMaxStepCount) : stepCount); }

	// コンボの段数
	int stepCount = 3;
	// 段と分岐
	std::array<ComboStepTuning, kMoveCount> steps;
	// 2段目の判定が消えてから、薙ぎ払いを受け付ける時間の始まりと終わり（秒）。始まりは2段目の後隙に合わせる
	float sweepStartSec = 0.24f;
	float sweepEndSec = 0.85f;
	// 回避が終わってから、突きを受け付ける時間（秒）
	float thrustWindowSec = 0.25f;
	// 突きが相手へ向く距離（m）と、入力の向きから探す角度（片側。度）
	float thrustAimRange = 7.5f;
	float thrustAimDegrees = 50.0f;
	// 突きが相手の手前で止まる距離（m）
	float thrustStopDistance = 1.2f;
	// 入力バッファ。攻撃ボタンを、動けるようになる少し前に押しても、この時間は覚えておく（秒）
	float inputBufferSec = 0.25f;
	// プレイヤーの最大 HP
	int playerMaxHp = 100;
	// 被弾後の無敵時間（秒）
	float playerInvincibleSec = 0.6f;
	// 斬った向きの線が消えるまで（秒。実時間）
	float slashMarkSec = 0.16f;
	// 締めを当てたときのカメラの寄り（視野角の差。度。負で寄る）と、戻りきるまで（秒）
	float finisherZoomFovDegrees = -5.0f;
	float finisherZoomSec = 0.35f;
	// 判定の範囲を線で描くか（デバッグ表示）
	bool showHitbox = true;
};
