#pragma once
#include "scene/play/arena/ArenaTuning.h"
#include "math/Vector3.h"

/**
 * @brief HUD の調整値。位置・大きさ・色・遅れゲージの速さ・低体力のしきい値など。
 *
 * - 座標は 1920x1080 の仮想画面の px。アンカー（画面の端）からの距離で置くので、解像度が変わっても同じ割合で出る
 * - 色は RGB（0〜1）。アルファは部品ごとに決まっている
 * - JSON は Resources/json/ui/hud_tuning.json
 */
class HudTuning : public ArenaTuningBase
{
public:
	HudTuning();

	// ---- プレイヤーの体力バー（左下） ----
	// 画面の左端・下端からの距離
	float playerBarMarginX = 56.0f;
	float playerBarMarginY = 64.0f;
	float playerBarWidth = 520.0f;
	float playerBarHeight = 30.0f;
	// 枠の太さ
	float barBorder = 4.0f;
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
	KCE::Vector3 playerHpColor = { 0.35f, 0.9f, 0.5f };
	KCE::Vector3 playerLowHpColor = { 1.0f, 0.3f, 0.25f };

	// ---- ボス（上部中央） ----
	float bossBarTop = 70.0f;
	float bossBarWidth = 960.0f;
	float bossBarHeight = 26.0f;
	float bossGaugeHeight = 10.0f;
	float bossNameFontSize = 30.0f;
	// 崩しゲージがこの割合以上で色が変わる
	float staggerNearRatio = 0.8f;
	KCE::Vector3 bossPhase1Color = { 0.7f, 0.28f, 0.9f };
	KCE::Vector3 bossPhase2Color = { 0.92f, 0.2f, 0.4f };
	KCE::Vector3 staggerColor = { 0.35f, 0.78f, 1.0f };
	KCE::Vector3 staggerNearColor = { 1.0f, 0.82f, 0.28f };

	// ---- お供の支援（左下。体力バーの上） ----
	float assistOffsetY = 64.0f;
	float assistBarWidth = 220.0f;
	float assistBarHeight = 12.0f;
	float assistFontSize = 24.0f;
	KCE::Vector3 assistReadyColor = { 0.55f, 0.9f, 1.0f };
	KCE::Vector3 assistCooldownColor = { 0.5f, 0.5f, 0.62f };

	// ---- コンボのヒット数（右側） ----
	// 画面の右端からの距離と、上端からの位置（画面の高さに対する割合）
	float comboMarginX = 120.0f;
	float comboYRatio = 0.4f;
	// 何ヒットから出すか
	int comboMinShow = 2;
	// 最後に当ててから消えるまでの秒
	float comboTimeoutSec = 2.0f;
	float comboBaseFontSize = 56.0f;
	// 1ヒットごとに大きくなる量と、上限
	float comboGrowPerHit = 4.0f;
	float comboMaxFontSize = 120.0f;
	// 当てた瞬間に膨らむ倍率と、戻る秒
	float comboPopScale = 0.35f;
	float comboPopSec = 0.2f;
	KCE::Vector3 comboColor = { 1.0f, 0.85f, 0.3f };

	// ---- チュートリアルの指示パネル（上部中央） ----
	float tutorialPanelTop = 48.0f;
	float tutorialPanelWidth = 900.0f;
	float tutorialPanelHeight = 190.0f;
	float tutorialPanelAlpha = 0.65f;
	float tutorialTextFontSize = 40.0f;
	float tutorialStepFontSize = 22.0f;
	float tutorialHintFontSize = 26.0f;
	// 進み具合の四角の大きさと間隔
	float tutorialDotSize = 22.0f;
	float tutorialDotGap = 14.0f;
	// 指示が出入りするときの横の滑り（px）
	float tutorialSlide = 40.0f;
	// 成功で光る長さ（秒）
	float tutorialGlowSec = 0.5f;
	KCE::Vector3 tutorialAccentColor = { 0.47f, 1.0f, 1.0f };
	KCE::Vector3 tutorialSuccessColor = { 0.55f, 1.0f, 0.7f };

	// ---- スキップの長押しゲージ（下中央） ----
	float skipBarBottom = 150.0f;
	float skipBarWidth = 360.0f;
	float skipBarHeight = 14.0f;
	float skipHintFontSize = 22.0f;
	float skipHintAlpha = 0.6f;
};
