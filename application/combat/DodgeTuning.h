#pragma once
#include "scene/play/arena/ArenaTuning.h"

/**
 * @brief 回避とジャスト回避の調整値。JSON は Resources/json/arena/dodge.json。
 *
 * - 回避の時間はプレイヤーの時計の秒（ヒットストップ中は進まない）
 * - ジャスト回避の「窓」は敵の時計の秒（スロー中は窓も伸びる）。スローの長さは実時間
 */
class DodgeTuning : public ArenaTuningBase
{
public:
	DodgeTuning();

	// --- 回避（ステップ） ---
	// 進む距離（m）
	float dodgeDistance = 4.0f;
	// 回避の長さ（秒）。この間に距離を進む（出だしが速く、だんだん減速する）
	float dodgeSec = 0.22f;
	// 無敵の開始（回避の開始から。秒）
	float invincibleStartSec = 0.02f;
	// 無敵の終わり（回避の開始から。秒）。dodgeSec 以下にする
	float invincibleEndSec = 0.16f;
	// 後隙（秒）。回避が終わってから動けるようになるまで
	float recoverySec = 0.10f;
	// 連続回避のクールダウン（秒）。回避の後隙が終わってから、次の回避ができるまで
	float cooldownSec = 0.15f;
	// 回避から攻撃へキャンセルできるか
	bool cancelToAttack = true;
	// 攻撃へキャンセルできるようになる時間（回避の開始から。秒）
	float cancelStartSec = 0.12f;

	// --- ジャスト回避 ---
	// 敵の判定が出る何秒前から、無敵が重なればジャスト扱いにするか（秒。敵の時計）
	float justBeforeSec = 0.18f;
	// 敵の判定が出てから何秒後まで、ジャスト扱いにするか（秒。敵の時計）
	float justAfterSec = 0.08f;
	// 攻撃の範囲から、プレイヤーがこの距離以内にいれば「その攻撃を避けた」とみなす余白（m）。回避で動いた分を見込む
	float justMarginMeters = 2.0f;
	// スロー中の敵の時計の倍率（1 で何もしない）
	float enemySlowScale = 0.15f;
	// スロー中のプレイヤーの時計の倍率（1 でそのまま）
	float playerSlowScale = 1.0f;
	// スローを保つ秒数（実時間）
	float slowHoldSec = 1.2f;
	// スローから通常へ戻すのにかける秒数（実時間）
	float slowReturnSec = 0.8f;
	// 戻りのカーブの指数。1 で直線、大きいほど長くスローを保ってから一気に追いつく、1 未満は最初に早く戻る
	float slowReturnPower = 2.0f;
	// 画面のFOVズーム（度。マイナスでズームイン）。0 でズームしない
	float zoomFovDegrees = -6.0f;
	// FOVズームの長さ（秒）
	float zoomDurationSec = 0.5f;
	// 反撃の窓（秒。実時間）。この間、プレイヤーの攻撃が強くなる
	float counterWindowSec = 2.5f;
	// 反撃の窓の間のダメージ倍率
	float counterDamageMultiplier = 2.0f;
	// ジャスト回避の演出の強さ（0〜1）。ヒット演出のプロファイル just_dodge.json に掛かる
	float feedbackIntensity = 1.0f;
	// ジャスト回避の窓を線で描くか（デバッグ表示）
	bool showJustWindow = true;
};
