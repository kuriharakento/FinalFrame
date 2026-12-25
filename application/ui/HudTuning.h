#pragma once
#include "scene/play/arena/ArenaTuning.h"
#include "math/Vector3.h"

/**
 * @brief HUD の調整値。位置・大きさ・色・遅れゲージの速さ・低体力のしきい値など。
 *
 * - 座標は 1920x1080 の仮想画面の px。アンカー（画面の端）からの距離で置くので、解像度が変わっても同じ割合で出る
 * - 色は RGB（0〜1）。地は墨色、体力は生成り、差し色は青（コンボ・崩し・支援）と赤（危険）だけ
 * - 形はまっすぐな矩形。slant を 0 より大きくすると斜めになる
 * - JSON は Resources/json/ui/hud_tuning.json（項目が無ければ既定値）
 */
class HudTuning : public ArenaTuningBase
{
public:
	HudTuning();

	// ---- 配色 ----
	// 体力と枠の文字（生成り）、青（コンボ・崩し・支援）、赤（危険・ボス）
	KCE::Vector3 bone = { 0.92f, 0.9f, 0.84f };
	KCE::Vector3 cyan = { 0.45f, 0.82f, 0.88f };
	KCE::Vector3 danger = { 0.86f, 0.27f, 0.22f };
	// 地の墨色、ゲージの溝、細い枠
	KCE::Vector3 ink = { 0.005f, 0.005f, 0.007f };
	KCE::Vector3 graphite = { 0.03f, 0.03f, 0.035f };
	KCE::Vector3 edge = { 0.55f, 0.54f, 0.5f };

	// ---- プレイヤー（左下） ----
	// 体力バーの左上が、画面の左下から離れる距離
	float playerMarginX = 84.0f;
	float playerMarginY = 108.0f;
	float playerBarWidth = 510.0f;
	float playerBarHeight = 40.0f;
	float playerBarSlant = 10.0f;
	// 割れたかけらが消えるまでと、つるが縫い終わるまで・消えるまで（秒）
	float playerShardSec = 0.8f;
	float playerHealGrowSec = 0.45f;
	float playerHealSec = 1.8f;
	// チュートリアルの帯が出ている間、上へよける距離
	float playerTutorialLift = 180.0f;
	float hpTextFontSize = 68.0f;
	// 白い残りが動き出すまでの待ち（秒）と、縮む速さ（割合/秒）
	float trailDelaySec = 0.45f;
	float trailSpeed = 0.8f;
	// 体力がこの割合を切ると点滅する
	float lowHpRatio = 0.3f;
	float lowHpBlinkHz = 3.0f;
	// 被弾でバーが光る長さ（秒）
	float hitFlashSec = 0.3f;

	// ---- ボス（上部中央） ----
	float bossBarTop = 70.0f;
	float bossBarWidth = 880.0f;
	float bossBarHeight = 23.0f;
	float bossBarSlant = 10.0f;
	// 1回でこの割合より多く減ったら噛みちぎる。こぼれた粒が消えるまでの秒
	float bossBiteRatio = 0.015f;
	float bossCrumbSec = 0.55f;
	float bossGaugeHeight = 6.0f;
	float bossGaugeSlant = 0.0f;
	float bossNameFontSize = 28.0f;
	// 崩しゲージがこの割合以上で、白く光る
	float staggerNearRatio = 0.8f;

	// ---- コンボ（左寄り） ----
	float comboMarginX = 90.0f;
	float comboYRatio = 0.4f;
	int comboMinShow = 2;
	float comboTimeoutSec = 2.0f;
	float comboBaseFontSize = 68.0f;
	float comboGrowPerHit = 3.0f;
	float comboMaxFontSize = 108.0f;
	float comboPopScale = 0.22f;
	float comboPopSec = 0.2f;
	// 数字の黒い縁取りの太さ（px）
	float comboOutline = 2.0f;

	// ---- チュートリアルの指示（下寄りの帯） ----
	// 帯の下端が画面の下から離れる距離
	float tutorialBottom = 70.0f;
	float tutorialPanelWidth = 1100.0f;
	float tutorialPanelHeight = 170.0f;
	float tutorialSlant = 0.0f;
	float tutorialPanelAlpha = 0.93f;
	float tutorialTextFontSize = 38.0f;
	// 手順の番号（"1/7"）。帯の端に小さく
	float tutorialStepFontSize = 20.0f;
	// キー・ボタンのアイコンの高さ
	float keyHeight = 48.0f;
	float tutorialDotSize = 14.0f;
	float tutorialDotGap = 14.0f;
	float tutorialSlide = 40.0f;
	// 成功・手順の切り替えで光る長さ（秒）
	float tutorialGlowSec = 0.5f;

	// ---- スキップの長押しゲージ（帯の上） ----
	float skipBarBottom = 270.0f;
	float skipBarWidth = 360.0f;
	float skipBarHeight = 10.0f;
	float skipHintFontSize = 22.0f;
	float skipHintAlpha = 0.7f;

	// ---- お供との合わせ技 ----
	// お供の印。体力バーの右端からの距離と、葉の大きさ
	float dockGap = 60.0f;
	float dockBudScale = 1.0f;
	// 合図の場所。ボスからの距離と、動ける範囲（コンボ・反撃の札・ボスの体力を避ける）
	float callOffsetX = 330.0f;
	float callOffsetY = 40.0f;
	float callMinX = 540.0f;
	float callMaxX = 1310.0f;
	float callMinY = 370.0f;
	float callMaxY = 640.0f;
	// ボスについていく速さ。大きいほどぴったり
	float callFollow = 8.0f;
	// ボタンの半径と文字の大きさ
	float callRadius = 71.0f;
	float callFontSize = 72.0f;
	float coreFontSize = 64.0f;
	// 回路が走りきるまでと、ボタンが出てから葉が開くまで（秒）
	float callCircuitSec = 0.13f;
	float callLeafDelaySec = 0.16f;
	// 残りがこの秒を切ったら白く点滅
	float callBlinkSec = 1.0f;
	// 核を砕いた時の花。半径、咲いている秒、散って消えるまでの秒
	float flowerRadius = 240.0f;
	float flowerHoldSec = 0.42f;
	// 花の上の端を、画面の上からこれだけ離す
	float flowerTop = 150.0f;
	float flowerScatterSec = 1.0f;
	// 「核 破壊」の大きさ、花からの距離、出ている秒
	float breakFontSize = 84.0f;
	float breakTextOffsetX = 430.0f;
	float breakTextSec = 1.1f;

	// ---- 必殺技（右下） ----
	// 画面の右下からの距離と大きさ
	float bladeRight = 300.0f;
	float bladeBottom = 108.0f;
	float bladeScale = 1.0f;
	float skillFontSize = 24.0f;
};
