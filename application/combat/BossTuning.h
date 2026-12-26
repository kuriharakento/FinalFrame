#pragma once
#include "EnemyMotion.h"
#include "scene/play/arena/ArenaTuning.h"

/**
 * @brief ボスの調整値。JSON は Resources/json/arena/boss.json。攻撃の表は別ファイル（boss_attacks.json）。
 *
 * - 時間はボスの時計（Enemy）の秒。撃破演出の時間だけ実時間
 */
class BossTuning : public ArenaTuningBase
{
public:
	BossTuning();

	// --- 体 ---
	// 最大 HP
	int maxHp = 3000;
	// 体の当たり判定の半径（m）。プレイヤーの攻撃の球と重なるかを見る
	float bodyRadius = 1.7f;

	// --- Idle（間合いを取る・歩く） ---
	// 歩く速さ（m/s）
	float moveSpeed = 2.8f;
	// 好む間合い（m）。これより遠ければ寄り、近ければ下がり、ほどよければ横へ歩く
	float preferredDistance = 6.0f;
	// 間合いの許容幅（m）
	float distanceTolerance = 1.5f;
	// 次の攻撃までの待ち（秒）。この範囲でランダム
	float idleSecMin = 0.6f;
	float idleSecMax = 1.2f;
	// 向きを変える速さ（度/秒）。歩きの間と、技の溜めの間
	float turnSpeedDegrees = 170.0f;
	float aimTurnSpeedDegrees = 300.0f;
	// 遠い間合いの技を出す前の、跳び退き。最大の距離（m）と長さ（秒）
	float backstepDistance = 5.0f;
	float backstepSec = 0.55f;
	// 次の技の間合いに入れないとき、待ちの後にこれだけ粘ってから技を選び直す（秒）
	float idleExtraSec = 1.4f;

	// --- 崩し（スタッガー）ゲージ ---
	// 満タンの値。満タンでダウンする
	float staggerMax = 100.0f;
	// パリィ成立で溜まる量
	float staggerOnParry = 45.0f;
	// 連続攻撃の途中の打撃をパリィしたときに、溜まる量へ掛ける倍率
	float staggerMidParryScale = 0.35f;
	// ジャスト回避・パリィの反撃の窓の間に当てた攻撃1発で溜まる量
	float staggerOnCounterHit = 12.0f;
	// 普通の攻撃1発で溜まる量
	float staggerOnHit = 2.0f;
	// 最後にゲージが溜まってから、減り始めるまでの秒数
	float staggerDecayDelaySec = 3.0f;
	// 減る速さ（1 秒あたり）
	float staggerDecayPerSec = 6.0f;

	// --- ダウン ---
	// ダウンの長さ（秒）。ここが大ダメージのチャンス
	float downSec = 4.0f;
	// ダウンが明ける前、この秒数で手をついて起き上がる（復帰の予兆）
	float riseWarnSec = 1.2f;
	// ダウン中に受けるダメージの倍率。反撃の倍率とは掛け合わせず、大きいほうを使う
	float downDamageMultiplier = 1.5f;

	// --- お供の縛り（口が開いて核が出る） ---
	// 縛りが続く長さ（秒）と、解けたあとの隙（秒）
	float bindSec = 3.5f;
	float bindRecoverSec = 0.8f;
	// 核を斬ったときのダメージの倍率。反撃の倍率とは掛け合わせず、大きいほうを使う
	float coreDamageMultiplier = 6.0f;
	// 核がこれだけのダメージで砕ける。砕けた瞬間に足すダメージ
	int coreHp = 500;
	int coreBreakDamage = 150;
	// 核が砕けたあとの大崩れの長さ（秒）と、滑る距離の上限（m）
	float coreBreakSec = 5.0f;
	float coreBreakSlide = 3.4f;
	// 核が砕けたときとパリィで崩れたときに、自機からこれだけ離れた所へ落とす（中心から中心。m）。歩かずに斬れる距離にする
	float collapseDistance = 2.9f;

	// --- 核を砕いた瞬間の合体攻撃（時間は実時間） ---
	// 出すかどうか。切ると、核が砕けてそのまま崩れる
	bool unionEnabled = true;
	// 左右に分かれて構える秒、交差して斬って振り切った形を見せる秒、操作を返してカメラを戻す秒
	float unionReadySec = 0.42f;
	float unionCutSec = 0.45f;
	float unionReturnSec = 0.4f;
	// カメラ。ボスからの距離（m）・床からの高さ（m）・画角（度）
	float unionCameraDistance = 7.6f;
	float unionCameraHeight = 0.8f;
	float unionCameraFov = 50.0f;
	// お供の大きさ（ふだんの何倍か）と、花が咲いている秒
	float unionCompanionScale = 3.2f;
	float unionFlowerSec = 0.75f;

	// --- パリィで弾かれる ---
	// 後ろへ滑る距離（m）。技を止めたとき（つなぎ技が無ければ collapseDistance まで）と、連続攻撃の途中の打撃
	float parryKnockDistance = 3.0f;
	float parryKnockMidDistance = 0.9f;
	// 滑り終わるまで（秒）
	float parryKnockSec = 0.45f;

	// --- 赤い技の溜め（体が硬くなって、普通の攻撃を弾く） ---
	// 弾くかどうか。切ると、赤い溜めも普通に斬れる
	bool hardenEnabled = true;
	// 固まった瞬間の光が消えるまで（秒）
	float hardenFlashSec = 0.18f;
	// 弾いたときの、のけぞりに掛ける倍率（見た目だけ。通常の攻撃より小さくする）
	float deflectRecoilScale = 0.45f;
	// 弾いた演出（hit/boss_deflect.json）の強さ（0〜1）
	float deflectFeedbackIntensity = 1.0f;

	// --- フェーズ ---
	// 体力がこの割合以下になったら、フェーズ2へ入る
	float phase2HpRatio = 0.5f;
	// フェーズ2の速さ（移動・攻撃・隙の進みの倍率）
	float phase2SpeedScale = 1.3f;
	// フェーズ移行の演出の長さ（秒）。この間は攻撃しない
	float phaseShiftSec = 1.4f;
	// つなぎ技（表の followUpPhase2）。溜めの最短の長さ（秒。フェーズ2の速さは掛けない）と、溜めに入るまでの間
	float chainWindupSec = 1.25f;
	float chainGapSec = 0.55f;

	// --- 撃破演出（時間は実時間） ---
	// 倒した瞬間から、スローを始めるまで（秒）。長めのヒットストップ（hit/boss_defeat.json）がこの間に入る
	float defeatSlowDelaySec = 0.45f;
	// スローの倍率（Enemy と Player の時計。1 で何もしない）
	float defeatSlowScale = 0.15f;
	// スローで見せる長さ（秒）。この後に砕ける
	float defeatSlowSec = 1.6f;
	// 砕けたあと、スローが元の速さへ戻るまで（秒）
	float defeatSlowReturnSec = 0.8f;
	// FOV の寄り（度。負でズームイン）。スローの始まりに入れる
	float defeatZoomFovDegrees = -14.0f;
	// FOV の寄りの長さ（秒）。戻りはカメラ側
	float defeatZoomSec = 2.4f;
	// 砕けるときの破片の数（上限は BossEncounter::kMaxDebris）
	int defeatDebrisCount = 80;
	// 破片の飛ぶ強さの倍率
	float defeatDebrisPower = 1.0f;

	// --- ヒット演出の強さ ---
	// フェーズ移行・ダウンの演出の強さ（0〜1）
	float eventFeedbackIntensity = 1.0f;
	// 撃破の演出（hit/boss_defeat.json）の強さ（0〜1）
	float defeatFeedbackIntensity = 1.0f;

	// 斬られたときの、のけぞり（見た目だけ）
	EnemyMotion::RecoilTuning recoil = { 11.0f, 0.07f, 0.32f, 0.4f };

	// 動きの緩急の強さ。0 で今までの一定の動き、1 で「溜めて止まる・一気に出る・止まってから戻る」。当たる瞬間は変えない
	float rushTempo = 0.0f;
	float slamTempo = 0.0f;
	float comboTempo = 0.0f;
	float waveTempo = 0.0f;
	// 歩きの重さ。1 でゆっくり動き出して、滑って止まる
	float moveTempo = 0.0f;
};
