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
	// 部屋の一辺の半分（m）。7.5 で 15m 四方
	float roomHalfSize = 7.5f;
	// 光る床に着いたとみなす半径（m）
	float moveGoalRadius = 1.0f;
	// 空間のゆがみが、自機からどれだけ離れて開くか（m）
	float riftDistance = 5.0f;
	// ここまで近づいたら吸い込まれる（m）
	float riftEnterRadius = 1.4f;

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
