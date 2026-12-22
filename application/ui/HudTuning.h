#pragma once
#include "scene/play/arena/ArenaTuning.h"
#include "math/Vector3.h"

/**
 * @brief HUD の調整値。位置・大きさ・色・遅れゲージの速さ・低体力のしきい値など。
 *
 * - 座標は 1920x1080 の仮想画面の px。アンカー（画面の端）からの距離で置くので、解像度が変わっても同じ割合で出る
 * - 色は RGB（0〜1）。アルファは部品ごとに決まっている
 * - 配色は電脳らしく、濃紺・シアン・白が基調。危険（低体力・フェーズ2）だけ赤
 * - JSON は Resources/json/ui/hud_tuning.json（項目が無ければ既定値）
 */
class HudTuning : public ArenaTuningBase
{
public:
	HudTuning();

	// ---- 共通の配色と線 ----
	KCE::Vector3 cyan = { 0.25f, 0.92f, 1.0f };
	KCE::Vector3 navy = { 0.02f, 0.04f, 0.10f };
	KCE::Vector3 danger = { 1.0f, 0.25f, 0.3f };
	KCE::Vector3 dim = { 0.4f, 0.55f, 0.68f };
	// 枠線の太さ（px）
	float lineThickness = 2.0f;

	// ---- プレイヤーの体力バー（左下） ----
	float playerBarMarginX = 56.0f;
	float playerBarMarginY = 64.0f;
	float playerBarWidth = 460.0f;
	float playerBarHeight = 14.0f;
	float hpTextFontSize = 18.0f;
	// 白い残りが動き出すまでの待ち（秒）
	float trailDelaySec = 0.45f;
	// 白い残りが縮む速さ（割合/秒）
	float trailSpeed = 0.8f;
	// 体力がこの割合を切ると低体力の色になる
	float lowHpRatio = 0.3f;
	// 低体力の点滅（Hz）。0 で点滅しない
	float lowHpBlinkHz = 3.0f;
	// 被弾でバーが光る長さ（秒）
	float hitFlashSec = 0.3f;

	// ---- ボス（上部中央） ----
	float bossBarTop = 78.0f;
	float bossBarWidth = 900.0f;
	float bossBarHeight = 16.0f;
	float bossGaugeHeight = 6.0f;
	float bossNameFontSize = 32.0f;
	// 崩しゲージがこの割合以上で、白く光る
	float staggerNearRatio = 0.8f;
	KCE::Vector3 bossPhase2Color = { 1.0f, 0.25f, 0.3f };

	// ---- お供の支援（左下。体力バーの上） ----
	float assistOffsetY = 70.0f;
	float assistBarWidth = 260.0f;
	float assistBarHeight = 6.0f;
	float assistFontSize = 22.0f;

	// ---- コンボのヒット数（右側） ----
	float comboMarginX = 120.0f;
	float comboYRatio = 0.4f;
	int comboMinShow = 2;
	float comboTimeoutSec = 2.0f;
	float comboBaseFontSize = 64.0f;
	float comboGrowPerHit = 4.0f;
	float comboMaxFontSize = 130.0f;
	float comboPopScale = 0.35f;
	float comboPopSec = 0.2f;

	// ---- チュートリアルの指示パネル（上部中央） ----
	float tutorialPanelTop = 48.0f;
	float tutorialPanelWidth = 960.0f;
	float tutorialPanelHeight = 230.0f;
	// ほぼ不透明にして、明るい空でも読めるようにする
	float tutorialPanelAlpha = 0.94f;
	float tutorialTextFontSize = 46.0f;
	// 手順の番号（"1/7"）。小さく薄く
	float tutorialStepFontSize = 20.0f;
	// キーの絵の文字の大きさと高さ
	float keyFontSize = 22.0f;
	float keyHeight = 40.0f;
	// 進み具合の四角の大きさと間隔
	float tutorialDotSize = 20.0f;
	float tutorialDotGap = 12.0f;
	// 指示が出入りするときの横の滑り（px）
	float tutorialSlide = 40.0f;
	// 成功・手順の切り替えで光る長さ（秒）
	float tutorialGlowSec = 0.5f;

	// ---- スキップの長押しゲージ（下中央） ----
	float skipBarBottom = 150.0f;
	float skipBarWidth = 360.0f;
	float skipBarHeight = 8.0f;
	float skipHintFontSize = 22.0f;
	float skipHintAlpha = 0.7f;
};
