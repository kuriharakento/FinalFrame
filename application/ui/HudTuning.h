#pragma once
#include "scene/play/arena/ArenaTuning.h"
#include "math/Vector3.h"

/**
 * @brief HUD の調整値。位置・大きさ・色・遅れゲージの速さ・低体力のしきい値など。
 *
 * - 座標は 1920x1080 の仮想画面の px。アンカー（画面の端）からの距離で置くので、解像度が変わっても同じ割合で出る
 * - 色は RGB（0〜1）。土台は黒系（ink / graphite / edge）で、差し色は黄緑・シアン・赤（危険）の3色だけ
 * - 形はすべて斜め（平行四辺形）。slant は上の辺が右へずれる量（px）
 * - JSON は Resources/json/ui/hud_tuning.json（項目が無ければ既定値）
 */
class HudTuning : public ArenaTuningBase
{
public:
	HudTuning();

	// ---- 配色 ----
	// 差し色。黄緑（味方・体力）、シアン（コンボ・崩し・支援）、赤（危険・ボス）
	KCE::Vector3 lime = { 0.78f, 1.0f, 0.2f };
	// 体力バーの左端の濃い緑
	KCE::Vector3 limeDark = { 0.1f, 0.62f, 0.22f };
	KCE::Vector3 cyan = { 0.2f, 0.9f, 1.0f };
	KCE::Vector3 danger = { 1.0f, 0.22f, 0.3f };
	// ボスのバーの左端の濃い赤紫
	KCE::Vector3 dangerDark = { 0.55f, 0.04f, 0.3f };
	// 土台（ほぼ黒）と、バーの枠の灰色、細い明るい縁
	KCE::Vector3 ink = { 0.03f, 0.03f, 0.04f };
	KCE::Vector3 graphite = { 0.13f, 0.14f, 0.16f };
	KCE::Vector3 edge = { 0.72f, 0.76f, 0.8f };

	// ---- プレイヤー（左上） ----
	float playerMarginX = 56.0f;
	float playerMarginY = 48.0f;
	float playerBarWidth = 440.0f;
	float playerBarHeight = 22.0f;
	float playerBarSlant = 12.0f;
	// 顔の枠の大きさ（正方形）
	float faceSize = 64.0f;
	float faceSlant = 14.0f;
	// 副バー（お供の支援のクールダウン）
	float subBarWidth = 330.0f;
	float subBarHeight = 8.0f;
	float subBarSlant = 6.0f;
	float hpTextFontSize = 22.0f;
	float assistFontSize = 18.0f;
	// 白い残りが動き出すまでの待ち（秒）と、縮む速さ（割合/秒）
	float trailDelaySec = 0.45f;
	float trailSpeed = 0.8f;
	// 体力がこの割合を切ると赤に寄って点滅する
	float lowHpRatio = 0.3f;
	float lowHpBlinkHz = 3.0f;
	// 被弾でバーが光る長さ（秒）
	float hitFlashSec = 0.3f;

	// ---- ボス（上部中央） ----
	float bossBarTop = 70.0f;
	float bossBarWidth = 820.0f;
	float bossBarHeight = 22.0f;
	float bossBarSlant = 14.0f;
	float bossGaugeHeight = 8.0f;
	float bossGaugeSlant = 6.0f;
	float bossNameFontSize = 32.0f;
	// 崩しゲージがこの割合以上で、白く光る
	float staggerNearRatio = 0.8f;
	// 枠の太さ（px）。フェーズ2で太くなる
	float bossBorder = 3.0f;
	float bossBorderPhase2 = 6.0f;

	// ---- コンボ（左寄り） ----
	float comboMarginX = 90.0f;
	float comboYRatio = 0.4f;
	int comboMinShow = 2;
	float comboTimeoutSec = 2.0f;
	float comboBaseFontSize = 80.0f;
	float comboGrowPerHit = 4.0f;
	float comboMaxFontSize = 150.0f;
	float comboPopScale = 0.35f;
	float comboPopSec = 0.2f;
	// 数字の黒い縁取りの太さ（px）
	float comboOutline = 4.0f;

	// ---- チュートリアルの指示（下寄りの斜めの帯） ----
	// 帯の下端が画面の下から離れる距離
	float tutorialBottom = 70.0f;
	float tutorialPanelWidth = 1100.0f;
	float tutorialPanelHeight = 170.0f;
	float tutorialSlant = 28.0f;
	float tutorialPanelAlpha = 0.93f;
	float tutorialTextFontSize = 44.0f;
	// 手順の番号（"1/7"）。帯の端に小さく
	float tutorialStepFontSize = 20.0f;
	float keyFontSize = 22.0f;
	float keyHeight = 38.0f;
	float keySlant = 8.0f;
	float tutorialDotSize = 18.0f;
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
};
