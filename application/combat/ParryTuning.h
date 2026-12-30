#pragma once
#include "scene/play/arena/ArenaTuning.h"

/**
 * @brief パリィの調整値。JSON は「ふつう」が Resources/json/arena/parry.json、「やさしい」とチュートリアルが parry_easy.json。
 *
 * - 構えと後隙の時間はプレイヤーの時計の秒（ヒットストップ中は進まない）
 * - 窓（敵の攻撃の判定が出る前後）は敵の時計の秒。ジャスト回避の窓と同じ測り方
 * - 反撃の窓は実時間
 */
class ParryTuning : public ArenaTuningBase
{
public:
	ParryTuning();

	// --- 構え ---
	// 構えの長さ（秒）。この間に敵の攻撃の窓が重なればパリィ成立
	float stanceSec = 0.42f;
	// 外したときの後隙（秒）。構えが空振りで終わったあと、この間は動けず、次のパリィも出せない
	float whiffRecoverySec = 0.45f;
	// 成立したときの後隙（秒）。短くして、すぐ反撃に移れるようにする
	float successRecoverySec = 0.10f;

	// --- 窓（敵の時計） ---
	// 敵の判定が出る何秒前から、構えが重なればパリィにするか
	float windowBeforeSec = 0.20f;
	// 敵の判定が出てから何秒後まで、パリィにするか
	float windowAfterSec = 0.10f;
	// 構えた瞬間が、判定の出る何秒前以内なら「ぎりぎり」にするか。これより早い構えは、成立しても報酬が小さい
	float perfectBeforeSec = 0.46f;
	// 金の合図（光・音・ボタン表示）を、判定の出る何秒前に出すか。perfectBeforeSec より少し短くして、
	// 「光ってから押せば必ずぎりぎり」にする。差の分は、光と同時に押したときの余裕
	float cueLeadSec = 0.40f;
	// 攻撃の範囲から、プレイヤーがこの距離以内にいればパリィの対象にする余白（m）。構えは動けないので小さめ
	float rangeMarginMeters = 0.6f;
	// 突進型は通り道が長いので、構えたまま遠くからは受けられないようにする。突進型の体からこの距離以内（m）
	float rusherReachMeters = 4.0f;
	// 受け止められる攻撃が来ている間の、敵の時間の速さ（1 で補助なし）
	float cueSlowScale = 0.55f;

	// --- 成立したときの敵の崩れ ---
	// ノイズ兵ののけぞりの長さ（秒。敵の時計）
	float soldierStaggerSec = 1.6f;
	// 突進型の隙の長さ（秒。敵の時計）。通常の隙（rush_enemy.json の recoverySec）より長くする
	float rusherRecoverySec = 2.6f;

	// --- 反撃の窓 ---
	// 反撃の窓（秒。実時間）。この間、プレイヤーの攻撃が強くなる
	float counterWindowSec = 3.0f;
	// 反撃の窓の間のダメージ倍率。ジャスト回避の反撃と重なったら、強いほうを使う
	float counterDamageMultiplier = 2.2f;

	// --- 早めに構えて成立したとき（小さな報酬） ---
	// ノイズ兵と突進型が崩れる長さ（秒。敵の時計）
	float earlySoldierStaggerSec = 0.8f;
	float earlyRusherRecoverySec = 1.8f;
	// 反撃の窓（秒。実時間）と、その間のダメージ倍率
	float earlyCounterWindowSec = 1.5f;
	float earlyCounterDamageMultiplier = 1.3f;
	// ボスの崩しゲージ・スキルのゲージ・演出の強さに掛ける倍率
	float earlyBossStaggerScale = 0.4f;
	float earlyGaugeScale = 0.4f;
	float earlyFeedbackScale = 0.5f;

	// --- 周りへの影響 ---
	// パリィした敵から、この距離（m）までの近接の敵が、この秒だけよろける
	float neighborRadius = 3.5f;
	float neighborStaggerSec = 0.6f;

	// --- 演出・デバッグ ---
	// パリィの演出の強さ（0〜1）。ヒット演出のプロファイル hit/parry.json に掛かる
	float feedbackIntensity = 1.0f;
	// パリィの窓を線で描くか（デバッグ表示）
	bool showParryWindow = true;
};
