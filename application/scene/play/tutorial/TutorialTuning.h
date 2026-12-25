#pragma once
#include "scene/play/arena/ArenaTuning.h"

/**
 * @brief チュートリアルの調整値。JSON は Resources/json/tutorial/tutorial_tuning.json。
 *
 * - 手順の表は別ファイル（tutorial_steps.json）。ここは「部屋・訓練用の敵・窓の甘さ・演出の長さ」
 * - 訓練用の値は、TutorialScene が毎フレーム敵・回避・パリィの調整値へ上書きして使う（アリーナの JSON は書き換えない）
 */
class TutorialTuning : public ArenaTuningBase
{
public:
	TutorialTuning();

	// --- 部屋 ---
	// 部屋の一辺の半分（m）。26 で 52m 四方。ボスを押し込んでも、端が戦いに入ってこない広さ
	float roomHalfSize = 26.0f;
	// 光る床に着いたとみなす半径（m）
	float moveGoalRadius = 1.0f;
	// 空間のゆがみが、自機からどれだけ離れて開くか（m）
	float riftDistance = 6.0f;
	// ここまで近づいたら吸い込まれる（m）
	float riftEnterRadius = 1.4f;
	// カメラの距離と高さ（m）。敵が自機の後ろに隠れないように、本編より上から見る
	float cameraDistance = 8.2f;
	float cameraHeight = 4.4f;
	// 敵を出す距離（m）と、カメラの正面から横へずらす角度（度）
	float spawnDistance = 5.0f;
	float spawnAngleDegrees = 28.0f;
	// お供が自機から画面の外側へ離れる距離と、高さ（m）
	float companionSide = 2.7f;
	float companionHeight = 1.8f;
	// 出口が開いている間の、カメラと注視点の高さ（m）
	float riftCameraHeight = 3.6f;
	float riftLookAtHeight = 2.3f;

	// --- 進行 ---
	// 成功の間（秒。実時間）。この間に成功の演出を見せて、次の手順へ進む
	float successHoldSec = 1.0f;
	// 指示の文が出入りするフェードの長さ（秒。実時間）
	float textFadeSec = 0.35f;
	// スキップ（Tab / Start）の長押しの長さ（秒。実時間）
	float skipHoldSec = 1.0f;

	// --- 訓練用の敵（ノイズ兵） ---
	// 予兆の長さ（秒）。本編より長くして、見てから動けるようにする
	float trainTelegraphSec = 1.3f;
	// 殴ったあとの隙（秒）。長めにして、次の攻撃までに余裕を作る
	float trainRecoverySec = 1.2f;
	// プレイヤーへのダメージ。弱く
	int trainDamage = 3;
	// 追いかける速さ（m/s）。遅く
	float trainMoveSpeed = 1.8f;
	// 突進型が予兆に入る距離（m）と、突進の長さ（m）。部屋が狭いので本編より短くして、反撃が届く所で止める
	float trainRushRange = 5.5f;
	float trainRushDistance = 7.5f;
	// 突進型が、当たる何秒前から向きを固定するか。合図の光より早くして、光を見て横へ避ければ必ず外れるようにする
	float trainRushLockSec = 0.9f;
	// 金と赤が混ざる手順で、正しく防いでから次の色の敵に替えるまで（秒。実時間）
	float mixedSwapSec = 1.0f;
	// 的（動かない敵）の HP
	int dummyHp = 60;
	// 敵・的が倒れてから、補充するまでの間（秒。実時間）
	float respawnDelaySec = 1.0f;

	// --- 練習用のボス（縛る・核を斬る・必殺技） ---
	// 弾ける突進の予兆の長さ（秒）
	float bossTelegraphSec = 1.7f;
	// 次の突進までの待ち（秒）
	float bossIdleSec = 1.0f;
	// 弾かれたあとの隙（秒）。縛るまでの間を作る
	float bossParryRecoverSec = 4.5f;
	// お供を呼べる時間と、縛っている長さ（秒）
	float bossBindWindowSec = 4.0f;
	float bossBindSec = 6.0f;
	// 核が砕けてから起き上がるまで（秒）。必殺技を押すまで待つ
	float bossBrokenSec = 12.0f;

	// --- 続けて失敗したときの助け ---
	// この回数続けて失敗したら、予兆を長くする。その倍率
	int helpSlowFails = 2;
	float helpTelegraphScale = 1.5f;
	// この回数続けて失敗したら、押す瞬間に敵を止めて待つ。止めるのは当たる何秒前か（敵の時計）
	int helpWaitFails = 3;
	float helpWaitLeadSec = 0.15f;

	// --- 窓の甘さ（訓練用。アリーナの dodge.json / parry.json を上書き） ---
	// ジャスト回避: 判定が出る何秒前から（敵の時計）
	float trainJustBeforeSec = 0.35f;
	// ジャスト回避: 判定が出てから何秒後まで（敵の時計）
	float trainJustAfterSec = 0.15f;
	// パリィ: 判定が出る何秒前から（敵の時計）
	float trainParryBeforeSec = 0.35f;
	// パリィ: 判定が出てから何秒後まで（敵の時計）
	float trainParryAfterSec = 0.15f;
	// パリィの構えの長さ（秒）。長めにして、タイミングを合わせやすくする
	float trainParryStanceSec = 0.45f;

	// --- プレイヤー ---
	// HP がこの割合を切ったら、全回復する（チュートリアルでは倒れない）
	float healBelowRatio = 0.4f;
};
