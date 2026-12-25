#pragma once
#include <string>

#include "scene/play/arena/ArenaTuning.h"

/**
 * @brief お供（光の精霊）の調整値。JSON は Resources/json/arena/companion.json。
 *
 * - 動きの時間・速さはプレイヤーの時計の秒（ヒットストップ中は進まない）
 * - クールダウンと見た目の経過は実時間
 */
class CompanionTuning : public ArenaTuningBase
{
public:
	CompanionTuning();

	// --- 光の弾（放っておいても、お供が自分で撃つ） ---
	// 撃つ間隔（秒。プレイヤーの時計）。0 以下で撃たない
	float boltIntervalSec = 2.8f;
	// 届く距離（m）・飛ぶ速さ（m/秒）・当たりの半径（m）・ダメージ
	float boltRange = 10.0f;
	float boltSpeed = 20.0f;
	float boltRadius = 0.5f;
	int boltDamage = 4;

	// --- ふだんの追従 ---
	// 主人公の後ろへ離れる距離（m）
	float followDistance = 1.6f;
	// 主人公の右へずらす距離（m）。斜め後ろに見せる
	float followSideMeters = 0.9f;
	// 主人公の足元からの高さ（m）
	float followHeight = 1.9f;
	// 追従の速さ。大きいほど目標へ早く寄る（指数で近づける）
	float followSharpness = 6.0f;
	// ふわふわした上下の揺れの幅（m）
	float bobAmplitude = 0.15f;
	// 揺れの速さ（ラジアン/秒）
	float bobSpeed = 3.0f;

	// --- 戦闘中の追従（敵がいて、カメラの向きが分かるとき。カメラから見た左右と手前で決める） ---
	// 主人公から画面の外側へ離れる距離（m）。狙っている敵の反対側に出る
	float combatSideMeters = 2.2f;
	// 主人公からカメラ側へ下がる距離（m）
	float combatBackMeters = 0.4f;
	// 主人公の足元からの高さ（m）
	float combatHeight = 1.35f;
	// 敵が左右にこれだけずれたら、反対側へ移る（m）
	float combatSideSwitchMeters = 1.0f;
	// 左右に移る速さ。大きいほど早い（指数で近づける）
	float combatSideSharpness = 5.0f;
	// 戦闘中の光の粒の強さと、体の明るさ（ふだんを 1 とした割合）。体は暗くしすぎると床の色に紛れる
	float combatLightScale = 0.5f;
	float combatBodyScale = 0.72f;

	// --- パリィと一緒にガード ---
	// 構えている間、主人公の前へ出る距離（m）
	float guardDistance = 1.0f;
	// 戦闘中に構えている間、体が主人公の脇へ離れる距離（m）。敵の攻撃を隠さない
	float guardSideMeters = 1.6f;
	// 構えている間の高さ（m）
	float guardHeight = 1.1f;
	// 前へ出る速さ。追従より大きくして、構えに間に合わせる
	float guardSharpness = 20.0f;
	// 構えが終わったあとも前に残る時間（秒）
	float guardHoldSec = 0.35f;
	// 成立してから反撃へ飛び出すまでの溜め（秒）
	float counterDelaySec = 0.30f;
	// 連携の反撃のダメージ。反撃の窓の倍率は掛けない（別に数える）
	int counterDamage = 25;
	// 連携の反撃の当たり範囲の半径（m）。飛び込んだ先の敵に当てる
	float counterRadius = 1.4f;
	// 連携の反撃のヒット演出の強さ（0〜1）。演出は hit/companion.json
	float counterFeedbackIntensity = 1.0f;
	// ジャスト回避が成立したときも、お供が援護の反撃を入れるか
	bool justDodgeSupport = true;
	// ジャスト回避の援護のダメージ
	int justDodgeSupportDamage = 15;

	// --- 支援スキル ---
	// クールダウン（秒。実時間）。ボス戦では使わない
	float assistCooldownSec = 8.0f;
	// ボス戦で呼べるようになるまでの、パリィかジャスト回避の成功回数
	int assistChargeMax = 2;
	// 返してからこの秒数（実時間）以内に呼ぶと、ボスを縛る。過ぎたら普通の支援になる
	float bindWindowSec = 2.5f;
	// 縛りが解けるこの秒数前に鳴く（敵の時計）
	float bindWarnSec = 1.0f;
	// 飛ぶ速さ（m/s）
	float dashSpeed = 24.0f;
	// 衝撃波の半径（m）
	float assistRadius = 5.5f;
	// 衝撃波のダメージ
	int assistDamage = 45;
	// 衝撃波のヒット演出のプロファイル名（weak / medium / strong）と強さ
	std::string assistHitProfile = "strong";
	float assistHitIntensity = 1.0f;
	// 衝撃波を受けた敵がひるむ時間（秒）
	float assistStaggerSec = 1.2f;
	// ボスに当てたときに溜める崩しの量
	float assistBossStagger = 30.0f;
	// 敵がいないとき、主人公の前方へ飛ぶ距離（m）
	float assistFallbackDistance = 5.0f;
	// 攻撃したあと、その場で光って止まる時間（秒。実時間）
	float strikeHoldSec = 0.25f;
	// 攻撃のあと、主人公のそばへ戻る速さ（m/s。実時間）
	float returnSpeed = 14.0f;

	// --- 体の動き（見た目だけ。位置と技の速さは変わらない。時間は実時間の秒、角度は度） ---
	// 息の伸び縮みの割合と、速さ（ラジアン/秒）
	float breathAmount = 0.08f;
	float breathSpeed = 3.2f;
	// 待っている間の、耳・ひれ・尾の揺れ
	float earSwayDegrees = 22.0f;
	float finSwayDegrees = 22.0f;
	float tailSwayDegrees = 26.0f;
	// この速さ（m/秒）で動くと、体が leanDegrees 傾いて、耳とひれと尾が flowDegrees 後ろへ流れる
	float leanFullSpeed = 7.0f;
	float leanDegrees = 30.0f;
	float flowDegrees = 50.0f;
	// ばねの固さ（大きいほど早く追いつく）と、止まりやすさ（小さいほど揺れが残る）。体と、耳・ひれ・尾
	float bodySpring = 24.0f;
	float bodyDamping = 0.5f;
	float limbSpring = 15.0f;
	float limbDamping = 0.3f;
	// まばたきと、きょろきょろの間隔。きょろきょろで首を振る角度
	float blinkIntervalSec = 3.0f;
	float lookIntervalSec = 6.0f;
	float lookDegrees = 45.0f;
	// 技のときの形の強さ（1 でそのまま）。光の弾を撃つ前に縮む時間と、撃って伸びる時間。撃つ間隔は変わらない
	float actionAmount = 1.0f;
	float boltChargeSec = 0.4f;
	float shotSec = 0.35f;
	// 喜び・驚き・宙返りの長さと高さ（m）。宙返りの回数
	float joySec = 0.9f;
	float joyHeight = 0.5f;
	float surpriseSec = 0.7f;
	float surpriseHeight = 0.7f;
	float victorySec = 1.1f;
	float victoryHeight = 0.9f;
	float victoryFlips = 1.0f;

	// --- デバッグ ---
	// 目標位置・飛ぶ先の線を描くか
	bool showDebug = false;
};
