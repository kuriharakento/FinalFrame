#include "Boss.h"
#include "EnemyModel.h"
#include "MotionTempo.h"
#include "ui/LoadPump.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "CombatDebugDraw.h"
#include "feedback/AttackCue.h"
#include "feedback/GameClockNames.h"
#include "feedback/HitFeedbackPlayer.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/manager/GameObjectManager.h"
#include "manager/graphics/LineManager.h"
#include "math/MatrixFunc.h"

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 体（仮のキューブ。通常の敵より大きい）。scale は半分の大きさ。足元が y=0 になるように置く
constexpr Vector3 kBodyScale = { 1.4f, 1.8f, 1.4f };
// 体の傾き（ラジアン）。溜め・叩き込み・崩れ
// 構えの傾き（正で前のめり）。突進は低く前へ、叩きつけと波は反り返る
constexpr float kRushWindupLean = 0.42f;
constexpr float kSlamWindupLean = -0.3f;
constexpr float kComboWindupLean = -0.12f;
constexpr float kWaveWindupLean = -0.34f;
// 構えの形へ入り切るまでの割合（予兆の長さに対して）。早めに形を決めて、残りは止めて見せる
constexpr float kPoseSettleRatio = 0.35f;
// 打った直後に、打ち終わりのポーズを見せる秒。連撃はこの後また構えに戻る
constexpr float kStrikePoseSec = 0.24f;
// 合図の光を出す高さ（体の中心から。m）と、光の大きさの倍率
constexpr float kCueLift = 0.5f;
constexpr float kCueScale = 2.1f;
constexpr float kBossStrikeLean = 0.35f;
// 色。フェーズ1は紫、フェーズ2は赤み。破片など、体の外の演出もこれに合わせる
constexpr Vector4 kPhase1Color = { 0.55f, 0.1f, 0.9f, 1.0f };
constexpr Vector4 kPhase2Color = { 0.95f, 0.08f, 0.3f, 1.0f };
// 体に掛ける色。モデルが自分の色を持つので薄く染めるだけ。残りは HDR で光らせる
constexpr Vector4 kPhase1Tint = { 1.0f, 0.95f, 1.1f, 1.0f };
// 素材が紫で照明も紫に寄るので、青はほぼ残さない（赤紫に見える）。緑を上げると角が金色になり、パリィの合図と紛れる
constexpr Vector4 kPhase2Tint = { 3.4f, 0.45f, 0.06f, 1.0f };
// 被弾の光の色味。素材の紫が勝って色が飛ばないように、今の色へ寄せる
constexpr Vector3 kFlashTintPhase2 = { 2.0f, 1.3f, 0.25f };
// 口の奥と目の光。隙とダウンの間は消えかけて、叩けることを見せる
constexpr Vector4 kMawPhase1Color = { 3.6f, 0.1f, 1.9f, 1.0f };
constexpr Vector4 kMawPhase2Color = { 5.0f, 0.9f, 0.08f, 1.0f };
constexpr float kMawWeakRatio = 0.12f;
// 縛られている間。核だけが目立つように、体と口は沈める
constexpr float kBoundDim = 0.45f;
// 核の色。金（パリィ）と赤（回避）を避けて、白にする
constexpr Vector4 kCoreColor = { 6.5f, 7.0f, 7.0f, 1.0f };
constexpr Vector4 kCoreGlowColor = { 1.3f, 1.5f, 1.5f, 1.0f };
// 核の位置と大きさ（親の単位。前が +Z）
constexpr Vector3 kCoreOffset = { 0.0f, 0.12f, 0.62f };
constexpr Vector3 kCoreScale = { 0.8f, 0.3f, 0.8f };
// 核が出てくる秒、脈の速さと大きさ、回る速さ、減ったときに縮む割合
constexpr float kCorePopSec = 0.18f;
constexpr float kCorePulseHz = 3.0f;
constexpr float kCorePulse = 0.12f;
constexpr float kCoreSpin = 2.5f;
constexpr float kCoreShrink = 0.4f;
// 縛りに抵抗する震え。解ける前ほど大きい
constexpr float kBoundShakeAmp = 0.03f;
constexpr float kBoundShakeLate = 0.05f;
constexpr float kBoundShakeHz = 38.0f;
constexpr float kBoundLean = -0.2f;
// 体の色はフェーズだけで決める（通常は紫、第2形態は赤）。
// 攻撃と隙とちらつきは、色味を変えずに明るさだけで見せる
constexpr float kAttackBrighten = 1.8f;
constexpr float kRecoverDim = 0.7f;
constexpr float kFlickerBrighten = 1.35f;
// 崩れている間は、色味を変えずに暗くするだけ。形が読めるようにする
constexpr float kCollapseDim = 0.62f;
// 赤い溜めの間の硬い体。鉄色のモデルに差し替えるので、色はほぼ掛けない（金はパリィの色なので使わない）
constexpr Vector4 kHardTint = { 1.0f, 1.0f, 1.05f, 1.0f };
// 固まった瞬間の明るさ
constexpr float kHardFlashBrighten = 3.0f;
constexpr Vector4 kPartColorHard = { 1.6f, 1.7f, 1.8f, 1.0f };
constexpr Vector4 kShiftFlashColor = { 6.0f, 0.9f, 0.1f, 1.0f };
constexpr Vector4 kDefeatedColor = { 4.0f, 4.0f, 4.5f, 1.0f };
// 第2形態で倒れたときは、赤のままこの倍率で明るくする
constexpr float kDefeatedBrighten = 1.8f;
// ノックバックの減り方（1フレームあたりの残り率）。重いボスなので強めに止める
constexpr float kAirResistance = 0.85f;
// プレイヤーの体の半径（m）
constexpr float kPlayerBodyRadius = 0.5f;
constexpr float kDirectionEpsilon = 0.001f;
constexpr float kMinDuration = 1e-4f;
constexpr float kMinScale = 0.1f;
// 地面の線を少し浮かせる（Z ファイト防止）
constexpr float kLineLift = 0.03f;
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;

// Idle の動き。下がるときと横歩きは、寄るときより遅い
constexpr float kBackoffRatio = 0.6f;
constexpr float kStrafeRatio = 0.85f;
// 前後へ動くときに、横歩きを弱める割合
constexpr float kStrafeFade = 0.7f;
// 連続攻撃: 次の打撃のこの秒数前から向きを固定する。踏み込みは打撃の中心がこの割合より近ければ止める
constexpr float kComboAimLockSec = 0.15f;
constexpr float kComboLungeStopRatio = 0.6f;
// 判定が過ぎたあとも、脅威として返す秒数（ジャスト回避・パリィの「後ろ側の窓」を拾うため）
constexpr float kThreatLingerSec = 0.2f;
// 予兆の変形。種類ごとの最大の量
constexpr float kRushWiden = 0.25f;
constexpr float kRushShrink = 0.3f;
// これ以上飛ぶと、顔と合図の光が画面上の体力バーに隠れる
constexpr float kSlamRise = 0.9f;
constexpr float kSlamStretch = 0.15f;
constexpr float kComboShakeAmp = 0.1f;
constexpr float kComboShakeHz = 50.0f;
constexpr float kWaveWiden = 0.15f;
// --- 緩急つきの技の形（見た目だけ）。当たる瞬間はどれも変えない ---
// 溜めた形から打つ形へ、一気に変わる秒
constexpr float kReleaseSec = 0.12f;
// 落ちながら腕を振り下ろす所（落下の割合）
constexpr float kArmsDownAt = 0.5f;
// 隙に落ち着いたときの形
constexpr Vector3 kRecoverRatio = { 1.0f, 0.92f, 1.0f };
// この割合より崩れた形の間は、打ち終わりの腕のままにする
constexpr float kKeepPoseRatio = 0.5f;

// 叩きつけ。予兆の割合で、沈み切る所と、振り上げ切る所
constexpr float kSlamCrouchEnd = 0.2f;
constexpr float kSlamRaiseEnd = 0.55f;
// 沈み込みの深さ（振り上げの量に対して）と、縦のつぶれ
constexpr float kSlamCrouchDepth = 0.6f;
constexpr float kSlamCrouchSquash = 0.28f;
// めり込みの一番深い形と、そこから判定中の形へ戻り始める秒・戻り切る秒
constexpr Vector3 kSlamCrushRatio = { 1.5f, 0.5f, 1.5f };
constexpr float kSlamCrushHoldSec = 0.16f;
constexpr float kSlamCrushEndSec = 0.35f;
// 隙に入ってから、つぶれた形で止まる秒と、起き上がる秒
constexpr float kSlamStuckSec = 0.35f;
constexpr float kSlamGetUpSec = 0.7f;

// 突進。先に少し伸びてから低く構え、出る直前にさらに縮む
constexpr float kRushRiseEnd = 0.2f;
constexpr float kRushSinkEnd = 0.55f;
constexpr float kRushRiseDepth = 0.4f;
constexpr float kRushTighten = 0.3f;
// 飛び出した瞬間の一番伸びた形と、普段の突進の形へ戻る秒
constexpr Vector3 kRushBurstRatio = { 0.55f, 0.6f, 2.4f };
constexpr float kRushBurstSec = 0.2f;
// 止まるときの踏ん張り。形・反り・形へ入る秒・保つ秒・戻る秒
constexpr Vector3 kRushBrakeRatio = { 1.2f, 0.75f, 1.15f };
constexpr float kRushBrakeLean = -0.3f;
constexpr float kRushBrakeInSec = 0.1f;
constexpr float kRushBrakeHoldSec = 0.3f;
constexpr float kRushBrakeOutSec = 0.55f;
// 止まるまでに滑る距離（m）と秒。判定はもう無い
constexpr float kRushSlideDistance = 1.6f;
constexpr float kRushSlideSec = 0.4f;

// 連撃。腕を引く形（縦・奥行き・反り）と、引き切る割合
constexpr float kComboDrawTall = 0.08f;
constexpr float kComboDrawShort = 0.18f;
constexpr float kComboDrawLean = -0.28f;
constexpr float kComboDrawEnd = 0.6f;
// 次の打撃のどれだけ前から腕を引くか・いつ打ち出すか（秒）
constexpr float kComboRedrawSec = 0.24f;
constexpr float kComboReleaseSec = 0.07f;
// 打った形。止める秒と、戻る秒
constexpr Vector3 kComboHitRatio = { 0.95f, 0.88f, 1.8f };
constexpr float kComboHitLean = 0.42f;
constexpr float kComboHitHoldSec = 0.1f;
constexpr float kComboHitOutSec = 0.16f;
// 打ち終わりの形で止まる秒と、戻る秒
constexpr Vector3 kComboEndRatio = { 1.08f, 0.84f, 1.15f };
constexpr float kComboEndHoldSec = 0.3f;
constexpr float kComboEndOutSec = 0.5f;

// 波。息を吸い切る割合・膨らむ量・吐いた形・止める秒・戻る秒
constexpr float kWaveInhaleEnd = 0.7f;
constexpr float kWaveInhaleWide = 0.24f;
constexpr float kWaveInhaleTall = 0.08f;
constexpr Vector3 kWaveExhaleRatio = { 0.82f, 0.85f, 1.75f };
constexpr float kWaveExhaleHoldSec = 0.18f;
constexpr float kWaveExhaleOutSec = 0.45f;

// 歩き出しと止まり方の重さ（m/s^2）と、進む向きへの傾き（ラジアン）
constexpr float kMoveAcceleration = 5.0f;
constexpr float kMoveDeceleration = 7.0f;
constexpr float kMoveLean = 0.12f;
// 判定中の見た目
constexpr Vector3 kRushScaleRatio = { 0.7f, 0.7f, 1.8f };
constexpr Vector3 kSlamScaleRatio = { 1.3f, 0.7f, 1.3f };
constexpr float kStrikePulseSec = 0.18f;
constexpr float kStrikePulseStretch = 0.8f;
constexpr float kRiseBlinkHz = 22.0f;

// --- 崩れ（ダウンと、核が砕けたあと） ---
// のけぞる秒。核が砕けたときは長く、大きく飛ぶ
constexpr float kDownHurlSec = 0.32f;
constexpr float kBrokenHurlSec = 0.62f;
constexpr float kDownHurlLean = -0.5f;
constexpr float kBrokenHurlLean = -1.0f;
constexpr float kDownHurlLift = 0.2f;
constexpr float kBrokenHurlLift = 0.75f;
// のけぞり切るまで（秒）と、伸びる割合
constexpr float kHurlInSec = 0.14f;
constexpr float kHurlStretch = 0.14f;
// 前へ落ちる秒と、落ちたあとの前のめり・沈み（m）
constexpr float kFallSec = 0.34f;
constexpr float kFallLean = 0.82f;
constexpr float kFallSink = -0.95f;
// 床に落ちた瞬間のつぶれと、戻る秒
constexpr float kLandSquash = 0.24f;
constexpr float kLandWiden = 0.2f;
constexpr float kLandSec = 0.3f;
constexpr float kDownLandPower = 0.7f;
constexpr float kBrokenLandPower = 1.0f;
// もがき。起きようとして崩れる周期（秒）と、持ち上がる量（m）・起きる角度・横の揺れ・ひねり・震え
constexpr float kStruggleSec = 1.15f;
constexpr float kStruggleLift = 0.6f;
constexpr float kStruggleLean = 0.62f;
constexpr float kStruggleRoll = 0.3f;
constexpr float kStruggleTwist = 0.25f;
constexpr float kStruggleShake = 0.025f;
constexpr float kStruggleShakeHz = 11.0f;
// 起き上がり。手をつく所、押し上げ切る所（起き上がりの割合）、起きた勢いの反り
constexpr float kBraceEnd = 0.35f;
constexpr float kPushEnd = 0.78f;
constexpr float kBraceLean = 0.95f;
constexpr float kRiseOvershoot = -0.22f;
// 核が砕けたあとの起き上がりにかける秒
constexpr float kBrokenRiseSec = 1.3f;
// 移行へつなぐとき、沈んだ体を起こす秒
constexpr float kShiftRiseSec = 0.4f;
// 崩れの最中に移行の境目を越えても、体力はここまでしか減らさない（境目に対する割合）
constexpr float kQueuedShiftHpFloor = 0.85f;
// 移行の脈動
constexpr float kShiftPulse = 0.25f;
constexpr float kShiftPulseHz = 6.0f;
// 待機の揺れ
constexpr float kIdleBobAmp = 0.03f;
constexpr float kIdleBobHz = 6.0f;
// 歩き。1歩の長さ（m）、踏み込みの前後での速さの差、踏んだときの沈み（m）とつぶれ、左右の揺れ
constexpr float kStrideLength = 1.5f;
constexpr float kGaitSurge = 0.65f;
constexpr float kGaitDip = 0.16f;
constexpr float kGaitSquash = 0.07f;
constexpr float kGaitRoll = 0.09f;
// 間合いから遠いほど急ぐ（倍率）
constexpr float kApproachBoost = 1.35f;
// 間合いとの差がこれを超えたら跳び退く（m）。跳ぶ高さ（m）と、着地の強さ
constexpr float kBackstepMinGap = 2.2f;
constexpr float kBackstepHop = 0.9f;
constexpr float kBackstepLean = 0.3f;
constexpr float kBackstepLandPower = 0.35f;
// 跳び退く・弾かれる向きの候補（まっすぐ後ろからの角度。ラジアン）
constexpr float kBackstepAngles[] = { 0.0f, 0.6f, -0.6f, 1.2f, -1.2f, 1.7f, -1.7f, 2.2f, -2.2f };
constexpr float kBackstepMaxAngle = 2.3f;
// 弾かれて飛ぶ向きは、大きくは変えない
constexpr float kKnockMaxAngle = 1.3f;
// 端までの距離のこの割合より外では、中へ戻る向きにだけ跳ぶ・回り込む
constexpr float kCenterRatio = 0.55f;
// 溜めに入ってよい、向きのずれ（cos）
constexpr float kAimReadyDot = 0.85f;
// 第2形態の素立ちの前のめりと、溜めのひねり・横の傾き（ラジアン）
constexpr float kPhase2IdleLean = 0.16f;
constexpr float kPhase2WindupTwist = 0.38f;
constexpr float kPhase2WindupRoll = 0.15f;
// つなぎ技の叩きつけは、飛びかかりながら出す。近づき切る距離（m）と、最高の速さ（m/s）
constexpr float kLeapStopDistance = 2.6f;
constexpr float kLeapMaxSpeed = 16.0f;
// 撃破待ちの震え
constexpr float kDefeatedShakeAmp = 0.06f;
constexpr float kDefeatedShakeHz = 60.0f;

// バグの見た目: ずれ・ちらつきを更新する頻度（回/秒）、パーツのずれの量（親の単位）、ちらつく確率
constexpr float kGlitchHz = 14.0f;
constexpr float kPartJitter = 0.05f;
constexpr float kPartVanishChance = 0.08f;
constexpr float kFlickerChancePhase1 = 0.10f;
constexpr float kFlickerChancePhase2 = 0.20f;
constexpr float kGlitchIntensityPhase2 = 1.8f;
constexpr float kFlickerBodyWiden = 0.06f;
// 背中のかけら（親の単位。前が +Z）。体の後ろに散らして、自機と予兆を隠さない
constexpr Vector3 kCloudCenter = { 0.0f, 0.3f, -0.8f };
constexpr float kCloudRadiusX = 1.25f;
constexpr float kCloudRadiusY = 0.85f;
constexpr float kCloudUneven = 0.45f;
constexpr float kPartSizeMin = 0.13f;
constexpr float kPartSizeMax = 0.3f;
// 漂う速さ（ラジアン毎秒）。かけらごとに違う
constexpr float kDriftSpeedPhase1 = 0.3f;
constexpr float kDriftSpeedPhase2 = 0.8f;
// 第2形態の溜め。左右へ扇に開いて、翼のように見せる
constexpr float kFanInnerX = 1.15f;
constexpr float kFanStepX = 0.3f;
constexpr float kFanBaseY = 0.25f;
constexpr float kFanStepY = 0.42f;
constexpr float kFanBaseRoll = 0.35f;
constexpr float kFanStepRoll = 0.28f;
constexpr float kFanStretch = 1.9f;
constexpr float kFanJitterScale = 0.3f;
// 崩れている間は床に散らばる（m）
constexpr float kScatterRadius = 2.7f;
constexpr float kScatterHeight = 0.16f;
// 並べ方が変わったときに付いていく速さ
constexpr float kPartFollow = 7.0f;
constexpr Vector4 kPartColorA = { 0.9f, 0.4f, 2.2f, 1.0f };
constexpr Vector4 kPartColorB = { 1.4f, 0.6f, 2.0f, 1.0f };
constexpr Vector4 kPartColorDown = { 0.45f, 0.3f, 0.7f, 1.0f };
// 合図の赤と紛れないように、赤紫へ寄せる
constexpr Vector4 kPartColorPhase2 = { 2.6f, 0.5f, 1.7f, 1.0f };

// 波（地面を走る板）
constexpr float kWaveHeight = 0.45f;
constexpr float kWaveHalfHeight = 0.35f;
constexpr float kWaveHalfLength = 0.7f;
constexpr Vector3 kHiddenPosition = { 0.0f, -100.0f, 0.0f };

constexpr int kCircleSegments = 40;
constexpr float kDownRingExtra = 1.2f;
constexpr Vector4 kDownRingColor = { 1.0f, 2.4f, 3.2f, 1.0f };
constexpr Vector4 kRiseRingColor = { 3.0f, 2.8f, 3.4f, 1.0f };
constexpr Vector4 kHitboxColor = { 2.0f, 1.8f, 0.4f, 1.0f };

// 技の構えのポーズ（体と口）。並びは BossAttackType と同じ
struct BossPose
{
	const char* body;
	const char* maw;
	// 赤い溜めで固まった体
	const char* hard;
};
constexpr BossPose kBasePose = { "enemy/boss", "enemy/boss_maw", "enemy/boss_hard" };
constexpr BossPose kProwlPose = { "enemy/boss_prowl", "enemy/boss_maw_prowl", "enemy/boss_hard" };
constexpr BossPose kDownPose = { "enemy/boss_down", "enemy/boss_maw_down", "enemy/boss_hard" };
constexpr BossPose kBracePose = { "enemy/boss_brace", "enemy/boss_maw_brace", "enemy/boss_hard" };
constexpr const char* kFragmentModels[] = { "boss_fragment_a", "boss_fragment_b" };
constexpr BossPose kStrikePose = { "enemy/boss_strike", "enemy/boss_maw_strike", "enemy/boss_strike_hard" };

BossPose GetWindupPose(BossAttackType type)
{
	switch (type)
	{
	case BossAttackType::Rush: return { "enemy/boss_rush", "enemy/boss_maw_rush", "enemy/boss_rush_hard" };
	case BossAttackType::Slam: return { "enemy/boss_slam", "enemy/boss_maw_slam", "enemy/boss_slam_hard" };
	case BossAttackType::Combo: return { "enemy/boss_combo", "enemy/boss_maw_combo", "enemy/boss_combo_hard" };
	case BossAttackType::Wave: return { "enemy/boss_wave", "enemy/boss_maw_wave", "enemy/boss_wave_hard" };
	}
	return kBasePose;
}

float GetWindupLean(BossAttackType type)
{
	switch (type)
	{
	case BossAttackType::Rush: return kRushWindupLean;
	case BossAttackType::Slam: return kSlamWindupLean;
	case BossAttackType::Combo: return kComboWindupLean;
	case BossAttackType::Wave: return kWaveWindupLean;
	}
	return 0.0f;
}

Vector3 LerpScale(const Vector3& a, const Vector3& b, float t)
{
	return a + (b - a) * t;
}

Vector4 Lerp(const Vector4& a, const Vector4& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

Vector4 Scale(const Vector4& c, float k)
{
	return { c.x * k, c.y * k, c.z * k, c.w };
}

// 整数から 0〜1 を作るハッシュ（ずれ・ちらつきを毎回同じ並びで再現するため）
float Hash01(unsigned int value)
{
	value ^= value >> 16;
	value *= 0x7feb352du;
	value ^= value >> 15;
	value *= 0x846ca68bu;
	value ^= value >> 16;
	return static_cast<float>(value & 0xFFFFu) / 65535.0f;
}

// 地面（XZ 平面）に円を線で描く
void DrawCircleXZ(const Vector3& center, float radius, const Vector4& color)
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float step = kTwoPi / static_cast<float>(kCircleSegments);
	for (int i = 0; i < kCircleSegments; ++i)
	{
		const float a0 = step * static_cast<float>(i);
		const float a1 = step * static_cast<float>(i + 1);
		lines->DrawLine({ center.x + std::cos(a0) * radius, kLineLift, center.z + std::sin(a0) * radius },
			{ center.x + std::cos(a1) * radius, kLineLift, center.z + std::sin(a1) * radius }, color);
	}
}

// 水平のベクトルを Y 軸まわりに回す
Vector3 RotateY(const Vector3& v, float radians)
{
	const float c = std::cos(radians);
	const float s = std::sin(radians);
	return { v.x * c + v.z * s, 0.0f, -v.x * s + v.z * c };
}

float DistanceXZ(const Vector3& a, const Vector3& b)
{
	const float dx = a.x - b.x;
	const float dz = a.z - b.z;
	return std::sqrt(dx * dx + dz * dz);
}

// 点と線分の水平の距離
float DistanceToSegmentXZ(const Vector3& p, const Vector3& a, const Vector3& b)
{
	const float abx = b.x - a.x;
	const float abz = b.z - a.z;
	const float lengthSq = abx * abx + abz * abz;
	const float t = lengthSq > kDirectionEpsilon * kDirectionEpsilon ? std::clamp(((p.x - a.x) * abx + (p.z - a.z) * abz) / lengthSq, 0.0f, 1.0f) : 0.0f;
	return DistanceXZ(p, { a.x + abx * t, 0.0f, a.z + abz * t });
}
} // namespace

// ------------------------------------------------------------
// 生成・出し入れ
// ------------------------------------------------------------
void Boss::Create(KCE::GameObjectManager* manager, const BossTuning* tuning, const BossAttackTable* table)
{
	tuning_ = tuning;
	table_ = table;
	object_ = manager->CreateGameObject("Boss");
	if (!object_)
	{
		return;
	}
	object_->SetClock(GameClockNames::kEnemy);
	ApplyEnemyModel(*object_, "boss");
	object_->SetScale(kBodyScale);
	object_->SetColor(kPhase1Tint);
	physics_ = object_->AddComponent<KCE::GameObjectComponent::PhysicsComponent>();
	if (physics_)
	{
		physics_->SetUseGravity(false);
		physics_->SetExternalAirResistance(kAirResistance);
	}

	// 口の奥と目。体の色の演出に埋もれないように、別に光らせる
	maw_ = manager->CreateChild(object_, "BossMaw");
	if (maw_)
	{
		ApplyEnemyModel(*maw_, "boss_maw");
		maw_->GetRenderable3d()->SetEnableLighting(false);
		maw_->SetColor(kMawPhase1Color);
		maw_->SetVisible(false);
	}

	core_ = manager->CreateChild(object_, "BossCore");
	if (core_)
	{
		ApplyModel(*core_, "debris/shard");
		if (KCE::IRenderable3d* renderable = core_->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
		core_->SetPosition(kCoreOffset);
		core_->SetColor(kCoreColor);
		core_->SetVisible(false);
	}

	// 戦闘中に読み込みが走らないよう、EnemyModel.h に無いポーズも先に読んでおく
	for (const BossPose& pose : { kProwlPose, kDownPose, kBracePose })
	{
		KCE::ModelManager::GetInstance()->LoadModel(pose.body, ".obj");
		KCE::ModelManager::GetInstance()->LoadModel(pose.maw, ".obj");
	}

	// 背中のかけら。本体の子（時計も本体に従う）
	for (size_t i = 0; i < parts_.size(); ++i)
	{
		parts_[i].object = manager->CreateChild(object_, "BossPart_" + std::to_string(i));
		LoadPump::Tick();
		if (parts_[i].object)
		{
			ApplyEnemyModel(*parts_[i].object, kFragmentModels[i % std::size(kFragmentModels)]);
			parts_[i].object->SetPosition(kCloudCenter);
			parts_[i].object->SetColor(kPartColorA);
			parts_[i].object->SetVisible(false);
		}
	}

	// 波の枠。固定数を使い回す
	for (size_t i = 0; i < waves_.size(); ++i)
	{
		Wave& w = waves_[i];
		w.object = manager->CreateGameObject("BossWave_" + std::to_string(i));
		LoadPump::Tick();
		if (w.object)
		{
			w.object->SetClock(GameClockNames::kEnemy);
			w.object->SetPosition(kHiddenPosition);
			w.object->SetVisible(false);
		}
	}

	// 空き枠は隠して、更新も止める
	object_->SetVisible(false);
	object_->SetUpdateEnabled(false);
	state_ = State::Inactive;
}

void Boss::Spawn(const Vector3& position)
{
	if (!object_ || !tuning_)
	{
		return;
	}
	object_->SetPosition({ position.x, kBodyScale.y, position.z });
	object_->SetRotation({ 0.0f, 0.0f, 0.0f });
	object_->SetScale(kBodyScale);
	object_->SetColor(kPhase1Tint);
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
	for (Wave& w : waves_)
	{
		DeactivateWave(w);
	}
	hp_ = tuning_->maxHp;
	stagger_ = 0.0f;
	sinceStaggerGain_ = 0.0f;
	phase2_ = false;
	phaseShiftDone_ = false;
	facing_ = { 0.0f, 0.0f, -1.0f };
	currentAttack_ = -1;
	lastAttack_ = -1;
	moveVelocity_ = { 0.0f, 0.0f, 0.0f };
	pendingHitCount_ = 0;
	pendingPhaseShift_ = false;
	pendingDown_ = false;
	pendingCoreBreak_ = false;
	coreHp_ = 0;
	glitchClock_ = 0.0f;
	recoil_.Reset();
	shiftQueued_ = false;
	shiftFromCollapse_ = false;
	chainNext_ = -1;
	chaining_ = false;
	chainFirstReturned_ = false;
	slideSec_ = 0.0f;
	unusedTurns_.fill(0);
	walkPhase_ = 0.0f;
	sinceLand_ = 1000.0f;
	for (Part& p : parts_)
	{
		p.position = kCloudCenter;
		if (p.object)
		{
			p.object->SetVisible(true);
		}
	}
	if (maw_)
	{
		maw_->SetVisible(true);
	}
	object_->SetVisible(true);
	object_->SetUpdateEnabled(true);
	EnterIdle();
}

void Boss::HideBody()
{
	if (!object_)
	{
		return;
	}
	object_->SetVisible(false);
	if (maw_)
	{
		maw_->SetVisible(false);
	}
	if (core_)
	{
		core_->SetVisible(false);
	}
	for (Part& p : parts_)
	{
		if (p.object)
		{
			p.object->SetVisible(false);
		}
	}
	for (Wave& w : waves_)
	{
		DeactivateWave(w);
	}
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void Boss::Despawn(HitFeedbackPlayer& feedback)
{
	if (!object_)
	{
		return;
	}
	// 隠す前にフラッシュを止める（保持ポインタを残さない）
	feedback.CancelTarget(object_);
	HideBody();
	object_->SetUpdateEnabled(false);
	pendingHitCount_ = 0;
	state_ = State::Inactive;
}

void Boss::DeactivateWave(Wave& wave)
{
	wave.active = false;
	if (wave.object)
	{
		wave.object->SetVisible(false);
		wave.object->SetPosition(kHiddenPosition);
	}
}

Vector3 Boss::GetPosition() const
{
	return object_ ? object_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
}

Vector4 Boss::GetPhaseColor() const
{
	return phase2_ ? kPhase2Color : kPhase1Color;
}

float Boss::Rand01()
{
	constexpr unsigned int kMul = 1664525u;
	constexpr unsigned int kAdd = 1013904223u;
	constexpr float kToUnit = 1.0f / 4294967296.0f;
	seed_ = seed_ * kMul + kAdd;
	return static_cast<float>(seed_) * kToUnit;
}

bool Boss::IsRiseWarning() const
{
	return state_ == State::Down && tuning_ && timer_ >= tuning_->downSec - tuning_->riseWarnSec;
}

const BossAttackDef* Boss::GetCurrentAttack() const
{
	if ((state_ != State::Telegraph && state_ != State::Attack) || !table_ || currentAttack_ < 0 || static_cast<size_t>(currentAttack_) >= table_->GetCount())
	{
		return nullptr;
	}
	return &table_->Get(static_cast<size_t>(currentAttack_));
}

float Boss::TelegraphProgress() const
{
	const BossAttackDef* def = GetCurrentAttack();
	if (state_ != State::Telegraph || !def)
	{
		return 0.0f;
	}
	return std::clamp(timer_ / (std::max)(telegraphSec_, kMinDuration), 0.0f, 1.0f);
}

bool Boss::IsHardened() const
{
	const BossAttackDef* def = GetCurrentAttack();
	return state_ == State::Telegraph && def && !def->parryable && tuning_->hardenEnabled && !strikeNegated_[0];
}

// ------------------------------------------------------------
// 状態の入り口
// ------------------------------------------------------------
void Boss::FaceToward(const Vector3& direction)
{
	facing_ = direction;
	object_->SetRotation({ 0.0f, std::atan2(direction.x, direction.z), 0.0f });
}

void Boss::TurnToward(const Vector3& direction, float maxRadians)
{
	const float now = std::atan2(facing_.x, facing_.z);
	const float gap = std::remainder(std::atan2(direction.x, direction.z) - now, kTwoPi);
	const float yaw = now + std::clamp(gap, -maxRadians, maxRadians);
	FaceToward({ std::sin(yaw), 0.0f, std::cos(yaw) });
}

float Boss::GetAimTurnDegrees(const BossAttackDef& def) const
{
	return def.aimTurnDegrees > 0.0f ? def.aimTurnDegrees : tuning_->aimTurnSpeedDegrees;
}

void Boss::StartSlide(const Vector3& direction, float distance, float sec)
{
	slideDirection_ = direction;
	slideDistance_ = distance;
	slideSec_ = (std::max)(sec, kMinDuration);
	slideTimer_ = 0.0f;
}

void Boss::StartCollapseSlide(float maxDistance, float sec)
{
	const float distance = toPlayer_.Length();
	const Vector3 away = distance > kDirectionEpsilon ? toPlayer_ * (-1.0f / distance) : facing_ * -1.0f;
	const float gap = tuning_->collapseDistance - distance;
	if (gap < 0.0f)
	{
		StartSlide(away * -1.0f, (std::min)(-gap, maxDistance), sec);
		return;
	}
	const float slide = (std::min)(gap, maxDistance);
	StartSlide(PickSlideDirection(away, slide, limit_, kKnockMaxAngle), slide, sec);
}

void Boss::Land(float power)
{
	++landCount_;
	landPower_ = power;
	sinceLand_ = 0.0f;
}

float Boss::GetCollapseLandSec() const
{
	return (state_ == State::Broken ? kBrokenHurlSec : kDownHurlSec) + kFallSec;
}

float Boss::GetCollapseRiseStart() const
{
	const float total = state_ == State::Broken ? tuning_->coreBreakSec : tuning_->downSec;
	const float rise = state_ == State::Broken ? kBrokenRiseSec : tuning_->riseWarnSec;
	return (std::max)(total - rise, GetCollapseLandSec());
}

void Boss::EnterIdle()
{
	chaining_ = false;
	chainNext_ = -1;
	// 崩れの途中で縛られるなどして、移行がまだなら、ここで入る
	if (shiftQueued_)
	{
		EnterPhaseShift();
		return;
	}
	state_ = State::Idle;
	timer_ = 0.0f;
	currentAttack_ = -1;
	parryBroken_ = false;
	const float lo = (std::min)(tuning_->idleSecMin, tuning_->idleSecMax);
	const float hi = (std::max)(tuning_->idleSecMin, tuning_->idleSecMax);
	idleWaitSec_ = lo + (hi - lo) * Rand01();
	strafeSign_ = Rand01() < 0.5f ? -1.0f : 1.0f;
	const Vector3 pos = object_->GetPosition();
	if ((std::max)(std::abs(pos.x), std::abs(pos.z)) > limit_ * kCenterRatio)
	{
		// 端に寄っていたら、中へ戻る側へ回り込む
		strafeSign_ = toPlayer_.z * pos.x - toPlayer_.x * pos.z > 0.0f ? -1.0f : 1.0f;
	}
	backstepping_ = false;
	backstepped_ = false;
	// 先に技を決めて、その間合いへ歩く。今の距離で選ぶと、張り付かれたときに遠い技が一生出ない
	plannedAttack_ = table_->GetCount() > 0 ? SelectAttack(-1.0f) : 0;
}

void Boss::EnterTelegraph(size_t attackIndex)
{
	if (!table_ || attackIndex >= table_->GetCount())
	{
		EnterIdle();
		return;
	}
	state_ = State::Telegraph;
	timer_ = 0.0f;
	currentAttack_ = static_cast<int>(attackIndex);
	lastAttack_ = currentAttack_;
	telegraphSec_ = table_->Get(attackIndex).telegraphSec;
	if (chaining_)
	{
		// 1つ目を返してからでも、色を見て返せる長さを残す（フェーズ2の速さの分を戻しておく）
		telegraphSec_ = (std::max)(telegraphSec_, tuning_->chainWindupSec * (std::max)(tuning_->phase2SpeedScale, kMinScale));
	}
	for (int& turns : unusedTurns_)
	{
		++turns;
	}
	if (attackIndex < unusedTurns_.size())
	{
		unusedTurns_[attackIndex] = 0;
	}
	strikePassed_.fill(false);
	strikeNegated_.fill(false);
	sinceStrike_ = 1000.0f;
	parryBroken_ = false;
}

void Boss::EnterAttack()
{
	state_ = State::Attack;
	timer_ = 0.0f;
	rushStart_ = object_->GetPosition();
	sinceStrike_ = 1000.0f;
	const BossAttackDef* def = GetCurrentAttack();
	if (def && def->type == BossAttackType::Wave)
	{
		LaunchWaves(*def);
	}
}

void Boss::EnterRecover(float recoverSec, bool parryBroken)
{
	state_ = State::Recover;
	timer_ = 0.0f;
	recoverSec_ = (std::max)(recoverSec, 0.0f);
	parryBroken_ = parryBroken;
	chaining_ = false;
}

int Boss::FindFollowUp(const BossAttackDef& def) const
{
	return phase2_ && !chaining_ && !def.followUpPhase2.empty() ? table_->FindIndex(def.followUpPhase2) : -1;
}

void Boss::FinishAttack(const BossAttackDef& def)
{
	attackEndSec_ = timer_;
	// 途中の打撃は数えない。最後の1発を返せたかで決める
	const bool returned = strikeNegated_[GetStrikeCount(def) - 1];
	if (chaining_ && returned && chainFirstReturned_)
	{
		// 両方返せた。必ずダウン
		EnterDown();
		return;
	}
	const int next = FindFollowUp(def);
	EnterRecover(next >= 0 ? tuning_->chainGapSec : def.recoverySec, false);
	chainNext_ = next;
	chainFirstReturned_ = returned;
}

void Boss::CancelAttackState()
{
	chainNext_ = -1;
	chaining_ = false;
	strikeNegated_.fill(true);
	for (Wave& w : waves_)
	{
		DeactivateWave(w);
	}
	pendingHitCount_ = 0;
}

void Boss::EnterDown()
{
	if (state_ == State::Inactive || state_ == State::Defeated || IsCollapsed() || state_ == State::PhaseShift)
	{
		return;
	}
	CancelAttackState();
	recoil_.Reset();
	collapseLanded_ = false;
	state_ = State::Down;
	timer_ = 0.0f;
	stagger_ = 0.0f;
	pendingDown_ = true;
}

void Boss::EnterBroken()
{
	CancelAttackState();
	recoil_.Reset();
	currentAttack_ = -1;
	collapseLanded_ = false;
	state_ = State::Broken;
	timer_ = 0.0f;
	stagger_ = 0.0f;
	StartCollapseSlide(tuning_->coreBreakSlide, GetCollapseLandSec());
}

void Boss::AimCollapse(const Vector3& playerPosition)
{
	if (state_ != State::Broken)
	{
		return;
	}
	const Vector3 position = GetPosition();
	toPlayer_ = { playerPosition.x - position.x, 0.0f, playerPosition.z - position.z };
	StartCollapseSlide(tuning_->coreBreakSlide, GetCollapseLandSec());
}

bool Boss::CanBeBound() const
{
	return IsAlive() && state_ != State::PhaseShift && state_ != State::Bound && state_ != State::Broken;
}

bool Boss::StartBind()
{
	if (!CanBeBound() || !tuning_)
	{
		return false;
	}
	CancelAttackState();
	recoil_.Reset();
	currentAttack_ = -1;
	slideSec_ = 0.0f;
	state_ = State::Bound;
	timer_ = 0.0f;
	parryBroken_ = false;
	coreHp_ = (std::max)(tuning_->coreHp, 1);
	// 核が自機から見えるように、正面を向かせる
	const float distance = toPlayer_.Length();
	if (distance > kDirectionEpsilon)
	{
		FaceToward(toPlayer_ / distance);
	}
	return true;
}

float Boss::GetBindRemainingSec() const
{
	return state_ == State::Bound && tuning_ ? (std::max)(tuning_->bindSec - timer_, 0.0f) : 0.0f;
}

float Boss::GetCoreRatio() const
{
	return tuning_ ? std::clamp(static_cast<float>(coreHp_) / static_cast<float>((std::max)(tuning_->coreHp, 1)), 0.0f, 1.0f) : 0.0f;
}

Vector3 Boss::GetCorePosition() const
{
	const Vector3 pos = GetPosition();
	return pos + facing_ * (kCoreOffset.z * kBodyScale.z) + Vector3{ 0.0f, kCoreOffset.y * kBodyScale.y, 0.0f };
}

void Boss::EnterPhaseShift()
{
	if (state_ == State::Inactive || state_ == State::Defeated || state_ == State::PhaseShift)
	{
		return;
	}
	CancelAttackState();
	shiftFromCollapse_ = IsCollapsed();
	shiftQueued_ = false;
	slideSec_ = 0.0f;
	state_ = State::PhaseShift;
	timer_ = 0.0f;
	stagger_ = 0.0f;
	phaseShiftDone_ = true;
	pendingPhaseShift_ = true;
}

void Boss::StartAttackNow(size_t index)
{
	if (state_ == State::Idle || state_ == State::Recover)
	{
		EnterTelegraph(index);
	}
}

void Boss::ForceDown()
{
	EnterDown();
}

void Boss::ForcePhaseShift()
{
	if (!phase2_ && !phaseShiftDone_)
	{
		EnterPhaseShift();
	}
}

void Boss::SetHp(int hp)
{
	if (tuning_ && state_ != State::Inactive && state_ != State::Defeated)
	{
		hp_ = std::clamp(hp, 1, tuning_->maxHp);
	}
}

// ------------------------------------------------------------
// 攻撃の選び方
// ------------------------------------------------------------
size_t Boss::SelectAttack(float distance)
{
	const size_t count = (std::min)(table_->GetCount(), BossAttackTable::kMaxAttacks);
	if (forcedAttack_ >= 0 && static_cast<size_t>(forcedAttack_) < count)
	{
		return static_cast<size_t>(forcedAttack_);
	}
	const float hpRatio = tuning_->maxHp > 0 ? static_cast<float>(hp_) / static_cast<float>(tuning_->maxHp) : 0.0f;

	std::array<float, BossAttackTable::kMaxAttacks> weights{};
	// 条件を守った選び方 → 守れる行が無ければ、条件を無視して重みだけで選ぶ
	for (int pass = 0; pass < 2; ++pass)
	{
		float total = 0.0f;
		for (size_t i = 0; i < count; ++i)
		{
			const BossAttackDef& d = table_->Get(i);
			float w = phase2_ ? d.weightPhase2 : d.weight;
			w = (std::max)(w, 0.0f);
			// 出していない技ほど選ばれやすくする
			w *= static_cast<float>(1 + unusedTurns_[i]);
			if (pass == 0)
			{
				if (distance >= 0.0f && (distance < d.minDistance || (d.maxDistance > 0.0f && distance > d.maxDistance)))
				{
					w = 0.0f;
				}
				if (hpRatio < d.minHpRatio || hpRatio > d.maxHpRatio)
				{
					w = 0.0f;
				}
				if (d.avoidRepeat && static_cast<int>(i) == lastAttack_ && count > 1)
				{
					w = 0.0f;
				}
			}
			weights[i] = w;
			total += w;
		}
		if (total <= 0.0f)
		{
			continue;
		}
		float pick = Rand01() * total;
		for (size_t i = 0; i < count; ++i)
		{
			if (weights[i] <= 0.0f)
			{
				continue;
			}
			if (pick < weights[i])
			{
				return i;
			}
			pick -= weights[i];
		}
		// 丸め誤差で抜けたら、最後の有効な行
		for (size_t i = count; i > 0; --i)
		{
			if (weights[i - 1] > 0.0f)
			{
				return i - 1;
			}
		}
	}
	return 0;
}

// ------------------------------------------------------------
// ダメージ・崩し
// ------------------------------------------------------------
Boss::HitResult Boss::TakeHit(int damage, float attackMultiplier)
{
	if (!IsAlive() || !tuning_)
	{
		return HitResult::Ignored;
	}
	// 反撃とダウンが重なっても掛け合わせない。一気に溶けるのを防ぐ
	const float multiplier = state_ == State::Down ? (std::max)(attackMultiplier, tuning_->downDamageMultiplier) : attackMultiplier;
	int applied = (std::max)(static_cast<int>(std::lround(static_cast<float>(damage) * multiplier)), 0);
	bool coreBroken = false;
	if (state_ == State::Bound)
	{
		coreHp_ -= applied;
		if (coreHp_ <= 0)
		{
			coreBroken = true;
			pendingCoreBreak_ = true;
			applied += tuning_->coreBreakDamage;
		}
	}
	// 境目で必ず止めてフェーズ移行へ。大きな一撃やダウン中の連打で、第2形態を飛ばせないようにする
	if (!phaseShiftDone_)
	{
		const int border = (std::max)(static_cast<int>(std::lround(static_cast<float>(tuning_->maxHp) * tuning_->phase2HpRatio)), 1);
		const bool parryOpen = state_ == State::Recover && parryBroken_ && chainNext_ < 0;
		if (hp_ - applied <= border && (coreBroken || IsCollapsed() || state_ == State::Bound || parryOpen))
		{
			// 核を斬り切るところと、崩れを見せきってから移る。その間に削りすぎて、第2形態が短くならないようにする
			const int lowest = (std::max)(static_cast<int>(std::lround(static_cast<float>(border) * kQueuedShiftHpFloor)), 1);
			hp_ = (std::min)(hp_, (std::max)(hp_ - applied, lowest));
			shiftQueued_ = true;
			if (coreBroken)
			{
				EnterBroken();
			}
			return HitResult::Hurt;
		}
		if (hp_ - applied <= border)
		{
			hp_ = (std::min)(hp_, border);
			EnterPhaseShift();
			return HitResult::Hurt;
		}
	}
	hp_ = (std::max)(hp_ - applied, 0);
	if (hp_ <= 0)
	{
		Defeat();
		return HitResult::Killed;
	}
	if (coreBroken)
	{
		EnterBroken();
	}
	return HitResult::Hurt;
}

void Boss::Defeat()
{
	hp_ = 0;
	CancelAttackState();
	// 撃破の演出を優先する
	pendingCoreBreak_ = false;
	state_ = State::Defeated;
	timer_ = 0.0f;
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void Boss::AddStagger(float amount)
{
	if (!tuning_ || amount <= 0.0f)
	{
		return;
	}
	if (!IsAlive() || IsCollapsed() || state_ == State::Bound || state_ == State::PhaseShift)
	{
		return;
	}
	stagger_ = (std::min)(stagger_ + amount, tuning_->staggerMax);
	sinceStaggerGain_ = 0.0f;
	if (stagger_ >= tuning_->staggerMax)
	{
		EnterDown();
	}
}

// ------------------------------------------------------------
// ジャスト回避・パリィの口
// ------------------------------------------------------------
size_t Boss::GetStrikeCount(const BossAttackDef& def) const
{
	if (def.type == BossAttackType::Combo)
	{
		return static_cast<size_t>(std::clamp(def.hitCount, 1, static_cast<int>(kMaxStrikes)));
	}
	return 1;
}

Vector3 Boss::GetStrikeCenter(const BossAttackDef& def) const
{
	const Vector3 pos = object_->GetPosition();
	return { pos.x + facing_.x * def.range, 0.0f, pos.z + facing_.z * def.range };
}

size_t Boss::GetCurrentStrike() const
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def)
	{
		return kMaxStrikes;
	}
	const size_t count = GetStrikeCount(*def);
	if (state_ != State::Attack || def->type != BossAttackType::Combo)
	{
		return 0;
	}
	// 連続攻撃: 避けられておらず、時間が過ぎてから間もない（または未来の）最初の打撃
	for (size_t k = 0; k < count; ++k)
	{
		const float untilStrike = static_cast<float>(k) * def->hitIntervalSec - timer_;
		if (!strikeNegated_[k] && untilStrike > -kThreatLingerSec)
		{
			return k;
		}
	}
	return count;
}

bool Boss::GetThreat(float& outTimeToActive, Vector3& outA, Vector3& outB, float& outRadius) const
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def || !object_)
	{
		return false;
	}
	const size_t strike = GetCurrentStrike();
	if (strike >= GetStrikeCount(*def) || strikeNegated_[strike])
	{
		return false;
	}
	const Vector3 pos = object_->GetPosition();
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const Vector3 origin = { pos.x, 0.0f, pos.z };

	// 判定が出るまでの秒（敵の時計。フェーズ2の倍率ぶん実際の秒は短い）
	if (state_ == State::Telegraph)
	{
		outTimeToActive = (telegraphSec_ - timer_) / sm;
	}
	else if (def->type == BossAttackType::Combo)
	{
		outTimeToActive = (static_cast<float>(strike) * def->hitIntervalSec - timer_) / sm;
	}
	else
	{
		outTimeToActive = -timer_ / sm;
	}

	if (def->type == BossAttackType::Wave)
	{
		// 波は、出た瞬間ではなく体に届く瞬間で測る。合図と避ける時が、見た目と揃う
		if (state_ == State::Telegraph)
		{
			const float gap = toPlayer_.Length() - tuning_->bodyRadius - def->width - kPlayerBodyRadius;
			outTimeToActive += (std::max)(gap, 0.0f) / (std::max)(def->speed * sm, kMinDuration);
		}
		else if (!GetWaveArrival(outTimeToActive))
		{
			return false;
		}
	}

	switch (def->type)
	{
	case BossAttackType::Rush:
	{
		const Vector3 start = state_ == State::Attack ? rushStart_ : pos;
		outA = origin;
		outB = { start.x + facing_.x * def->range, 0.0f, start.z + facing_.z * def->range };
		outRadius = def->width;
		break;
	}
	case BossAttackType::Slam:
		outA = origin;
		outB = origin;
		outRadius = def->range;
		break;
	case BossAttackType::Combo:
		outA = GetStrikeCenter(*def);
		outB = outA;
		outRadius = def->width;
		break;
	case BossAttackType::Wave:
		// 真ん中の1本だけを脅威にする（扇の両脇の波は、避けた攻撃として一緒に消える）
		outA = origin;
		outB = { pos.x + facing_.x * def->range, 0.0f, pos.z + facing_.z * def->range };
		outRadius = def->width;
		break;
	}
	return true;
}

float Boss::GetTimeToContact(float timeToActive, float distance) const
{
	const BossAttackDef* def = GetCurrentAttack();
	// もうぶつかった後なら、走り出しからの秒のまま（後から受けたことにしない）
	if (!def || def->type != BossAttackType::Rush || def->speed <= 0.0f || strikePassed_[0])
	{
		return timeToActive;
	}
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const float travel = (std::max)(distance - def->width - kPlayerBodyRadius, 0.0f) / (def->speed * sm);
	return (std::max)(timeToActive, 0.0f) + travel;
}

float Boss::GetTimeToPlayer(float timeToActive) const
{
	if (state_ == State::Attack && toPlayer_.x * facing_.x + toPlayer_.z * facing_.z <= 0.0f)
	{
		return timeToActive;
	}
	return GetTimeToContact(timeToActive, std::sqrt(toPlayer_.x * toPlayer_.x + toPlayer_.z * toPlayer_.z));
}

bool Boss::IsThreatInReach(const Vector3& playerPosition, float margin) const
{
	float timeToActive = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	return GetThreat(timeToActive, a, b, radius) && DistanceToSegmentXZ(playerPosition, a, b) <= radius + margin;
}

bool Boss::CanShowSignal(float parryMargin) const
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def || !def->parryable)
	{
		return def != nullptr;
	}
	float timeToActive = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	if (!GetThreat(timeToActive, a, b, radius))
	{
		return false;
	}
	// 突進は遠くから来るので parryReach は見ない。届く頃には必ず近くにいる
	const Vector3 lunge = facing_ * GetRemainingLunge(*def, timeToActive);
	return DistanceToSegmentXZ(playerPosition_, a + lunge, b + lunge) <= radius + parryMargin;
}

float Boss::GetRemainingLunge(const BossAttackDef& def, float timeToActive) const
{
	if (def.type != BossAttackType::Combo || state_ != State::Attack || timeToActive <= 0.0f)
	{
		return 0.0f;
	}
	// UpdateAttack の踏み込みの速さを、打つ瞬間まで足し合わせたもの
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const float remain = (std::min)(timeToActive * sm, def.hitIntervalSec);
	const float eased = 2.0f * remain - remain * remain / (std::max)(def.hitIntervalSec, kMinDuration);
	const float travel = def.speed * MotionTempo::Mix(remain, eased, tuning_->comboTempo);
	const float distance = std::sqrt(toPlayer_.x * toPlayer_.x + toPlayer_.z * toPlayer_.z);
	return std::clamp(travel, 0.0f, (std::max)(distance - def.range * kComboLungeStopRatio - tuning_->bodyRadius, 0.0f));
}

void Boss::NegateCurrentStrike()
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def)
	{
		return;
	}
	const size_t strike = GetCurrentStrike();
	if (strike >= GetStrikeCount(*def))
	{
		return;
	}
	strikeNegated_[strike] = true;
	// 一発で終わる技は、もう誰もいない所へすぐ振り切らせる。溜めたまま待つと、避けた手ごたえが遅れる
	if (state_ == State::Telegraph && (def->type == BossAttackType::Slam || def->type == BossAttackType::Rush))
	{
		timer_ = telegraphSec_;
	}
	// 同じフレームに出た当たりを取り消す
	for (size_t i = 0; i < pendingHitCount_;)
	{
		if (pendingHits_[i].attackIndex == static_cast<size_t>(currentAttack_) && pendingHits_[i].strikeIndex == strike)
		{
			pendingHits_[i] = pendingHits_[pendingHitCount_ - 1];
			--pendingHitCount_;
		}
		else
		{
			++i;
		}
	}
	if (def->type == BossAttackType::Wave)
	{
		for (Wave& w : waves_)
		{
			// 目の前で消さずに、すり抜けさせる
			w.harmless = w.harmless || w.attackIndex == static_cast<size_t>(currentAttack_);
		}
	}
}

bool Boss::ApplyParryBreak()
{
	const BossAttackDef* def = GetCurrentAttack();
	if (!def || !def->parryable)
	{
		return false;
	}
	const float length = toPlayer_.Length();
	const Vector3 away = length > kDirectionEpsilon ? toPlayer_ * (-1.0f / length) : facing_ * -1.0f;
	const size_t strike = GetCurrentStrike();
	if (strike + 1 < GetStrikeCount(*def))
	{
		// 連続攻撃の途中。その打撃だけ潰して、小さく下がってから続ける
		NegateCurrentStrike();
		if (state_ == State::Telegraph)
		{
			EnterAttack();
		}
		// 弾いた瞬間を打撃の時刻にする。次までの間が、早く受けても縮まない
		timer_ = (std::max)(timer_, static_cast<float>(strike) * def->hitIntervalSec);
		strikePassed_[strike] = true;
		sinceStrike_ = 0.0f;
		StartSlide(away, tuning_->parryKnockMidDistance, tuning_->parryKnockSec);
		return true;
	}
	const int next = FindFollowUp(*def);
	const float recover = next >= 0 ? tuning_->chainGapSec : def->parryRecoverSec;
	CancelAttackState();
	EnterRecover(recover, true);
	chainNext_ = next;
	chainFirstReturned_ = true;
	if (next >= 0)
	{
		// まだ続きが来る。間合いを空けて、次の溜めを見せる
		StartSlide(PickSlideDirection(away, tuning_->parryKnockDistance, limit_, kKnockMaxAngle), tuning_->parryKnockDistance, tuning_->parryKnockSec);
	}
	else
	{
		StartCollapseSlide(tuning_->parryKnockDistance, tuning_->parryKnockSec);
	}
	if (physics_)
	{
		physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	}
	return true;
}

bool Boss::PopPlayerHit(PlayerHit& outHit)
{
	if (pendingHitCount_ == 0)
	{
		return false;
	}
	--pendingHitCount_;
	outHit = pendingHits_[pendingHitCount_];
	return true;
}

bool Boss::ConsumePhaseShift()
{
	const bool value = pendingPhaseShift_;
	pendingPhaseShift_ = false;
	return value;
}

bool Boss::ConsumeCoreBreak()
{
	const bool value = pendingCoreBreak_;
	pendingCoreBreak_ = false;
	return value;
}

bool Boss::ConsumeDown()
{
	const bool value = pendingDown_;
	pendingDown_ = false;
	return value;
}

void Boss::PushHit(const Vector3& direction, size_t attackIndex, size_t strikeIndex)
{
	if (pendingHitCount_ >= kMaxPendingHits)
	{
		return;
	}
	pendingHits_[pendingHitCount_++] = { direction, attackIndex, strikeIndex };
}

// ------------------------------------------------------------
// 波
// ------------------------------------------------------------
void Boss::LaunchWaves(const BossAttackDef& def)
{
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const size_t count = (std::min)(static_cast<size_t>((std::max)(def.hitCount, 1)), kMaxWaves);
	const Vector3 pos = object_->GetPosition();
	for (size_t i = 0; i < count; ++i)
	{
		// 扇状に並べる（真ん中が facing_）
		const float offset = (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * def.fanAngleDeg * kDegToRad;
		const Vector3 dir = RotateY(facing_, offset);
		for (Wave& w : waves_)
		{
			if (w.active || !w.object)
			{
				continue;
			}
			w.active = true;
			w.harmless = strikeNegated_[0];
			w.direction = dir;
			w.position = { pos.x + dir.x * tuning_->bodyRadius, kWaveHeight, pos.z + dir.z * tuning_->bodyRadius };
			w.traveled = 0.0f;
			w.speed = def.speed * sm;
			w.range = def.range;
			w.width = def.width;
			w.attackIndex = static_cast<size_t>(currentAttack_);
			w.object->SetPosition(w.position);
			w.object->SetRotation({ 0.0f, std::atan2(dir.x, dir.z), 0.0f });
			w.object->SetScale({ def.width, kWaveHalfHeight, kWaveHalfLength });
			// 見た目は EnemyAttackFx が描く。この箱は位置だけ持つ
			break;
		}
	}
}

void Boss::UpdateWaves(float rawDt)
{
	for (Wave& w : waves_)
	{
		if (!w.active)
		{
			continue;
		}
		const float step = w.speed * rawDt;
		w.position = { w.position.x + w.direction.x * step, kWaveHeight, w.position.z + w.direction.z * step };
		w.traveled += step;
		if (w.object)
		{
			w.object->SetPosition(w.position);
		}
		// プレイヤーに届いたら当たり（その波は消える）
		if (!w.harmless && DistanceXZ(w.position, playerPosition_) <= w.width + kPlayerBodyRadius)
		{
			const Vector3 dir = w.direction;
			PushHit(dir, w.attackIndex, 0);
			DeactivateWave(w);
			continue;
		}
		if (w.traveled >= w.range)
		{
			DeactivateWave(w);
		}
	}
}

bool Boss::GetWaveArrival(float& outSec) const
{
	bool found = false;
	for (const Wave& w : waves_)
	{
		const Vector3 gap = playerPosition_ - w.position;
		// 通り過ぎた波と、横へ外れた波は数えない
		const float ahead = gap.x * w.direction.x + gap.z * w.direction.z;
		const float side = std::abs(gap.x * w.direction.z - gap.z * w.direction.x);
		if (!w.active || w.harmless || ahead <= 0.0f || side > w.width + kPlayerBodyRadius)
		{
			continue;
		}
		const float sec = (std::max)(ahead - w.width - kPlayerBodyRadius, 0.0f) / (std::max)(w.speed, kMinDuration);
		outSec = found ? (std::min)(outSec, sec) : sec;
		found = true;
	}
	return found;
}

bool Boss::IsMidChain() const
{
	if (chainNext_ >= 0 || chaining_)
	{
		return true;
	}
	const BossAttackDef* def = GetCurrentAttack();
	return state_ == State::Attack && def && GetStrikeCount(*def) > 1;
}

size_t Boss::GetPassedStrikeCount() const
{
	return static_cast<size_t>(std::count(strikePassed_.begin(), strikePassed_.end(), true));
}

bool Boss::GetWave(size_t index, Vector3& outPosition, Vector3& outDirection, float& outWidth) const
{
	if (index >= waves_.size() || !waves_[index].active)
	{
		return false;
	}
	outPosition = waves_[index].position;
	outDirection = waves_[index].direction;
	outWidth = waves_[index].width;
	return true;
}

// ------------------------------------------------------------
// 更新
// ------------------------------------------------------------
void Boss::UpdateAttack(const BossAttackDef& def, float distance, const Vector3& direction, Vector3& outMove)
{
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const Vector3 pos = object_->GetPosition();
	const size_t attackIndex = static_cast<size_t>(currentAttack_);
	switch (def.type)
	{
	case BossAttackType::Rush:
	{
		const float rushSec = def.range / (std::max)(def.speed, kMinDuration);
		if (timer_ < rushSec)
		{
			outMove = facing_ * (def.speed * sm);
			// 判定は体の球。1回の突進で1回だけ
			if (!strikePassed_[0] && !strikeNegated_[0] && distance <= def.width + kPlayerBodyRadius)
			{
				strikePassed_[0] = true;
				PushHit(facing_, attackIndex, 0);
			}
		}
		else
		{
			FinishAttack(def);
		}
		break;
	}
	case BossAttackType::Slam:
		// 出た瞬間の1回だけ円の中を見る。そのあと衝撃の見せ時間
		if (!strikePassed_[0])
		{
			strikePassed_[0] = true;
			sinceStrike_ = 0.0f;
			if (!strikeNegated_[0] && distance <= def.range + kPlayerBodyRadius)
			{
				PushHit(direction, attackIndex, 0);
			}
		}
		if (timer_ >= def.activeSec)
		{
			FinishAttack(def);
		}
		break;
	case BossAttackType::Combo:
	{
		const size_t count = GetStrikeCount(def);
		for (size_t k = 0; k < count; ++k)
		{
			if (strikePassed_[k] || timer_ < static_cast<float>(k) * def.hitIntervalSec)
			{
				continue;
			}
			strikePassed_[k] = true;
			sinceStrike_ = 0.0f;
			if (!strikeNegated_[k] && DistanceXZ(GetStrikeCenter(def), playerPosition_) <= def.width + kPlayerBodyRadius)
			{
				PushHit(direction, attackIndex, k);
			}
		}
		// 次の打撃へ向かう。直前までは向きを合わせて踏み込む
		size_t next = count;
		for (size_t k = 0; k < count; ++k)
		{
			if (!strikePassed_[k])
			{
				next = k;
				break;
			}
		}
		if (next < count)
		{
			const float nextTime = static_cast<float>(next) * def.hitIntervalSec;
			if (timer_ < nextTime - kComboAimLockSec)
			{
				TurnToward(direction, GetAimTurnDegrees(def) * kDegToRad * sm * object_->GetDeltaTime());
			}
			if (distance > def.range * kComboLungeStopRatio + tuning_->bodyRadius)
			{
				// 溜めてから踏み込む。1回分の距離は変わらない（平均が 1 倍）
				const float approach = std::clamp(1.0f - (nextTime - timer_) / (std::max)(def.hitIntervalSec, kMinDuration), 0.0f, 1.0f);
				outMove = facing_ * (def.speed * sm * MotionTempo::Mix(1.0f, 2.0f * approach, tuning_->comboTempo));
			}
		}
		else if (timer_ >= static_cast<float>(count - 1) * def.hitIntervalSec + def.activeSec)
		{
			FinishAttack(def);
		}
		break;
	}
	case BossAttackType::Wave:
	{
		// 届くまでは技の途中。届いたか外れたら終わる
		float arrival = 0.0f;
		if (timer_ >= def.activeSec && !GetWaveArrival(arrival))
		{
			FinishAttack(def);
		}
		break;
	}
	}
	(void)pos;
}

void Boss::Update(const Vector3& playerPosition, float arenaLimit)
{
	if (state_ == State::Inactive || !object_ || !tuning_ || !table_)
	{
		return;
	}
	playerPosition_ = playerPosition;
	const float rawDt = object_->GetDeltaTime();
	glitchClock_ += rawDt;
	UpdateWaves(rawDt);

	if (state_ == State::Defeated)
	{
		if (physics_)
		{
			physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
		}
		ApplyVisual();
		return;
	}

	// フェーズ2は移動・攻撃・隙が速い。ダウンと縛りと移行と、パリィで崩れた隙は表の秒どおり
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	const float dt = rawDt * sm;
	const bool parryOpen = state_ == State::Recover && parryBroken_ && chainNext_ < 0;
	const bool realTimed = IsCollapsed() || state_ == State::Bound || state_ == State::PhaseShift || parryOpen;
	timer_ += realTimed ? rawDt : dt;

	// アリーナの外へ出ていたら戻す
	Vector3 pos = object_->GetPosition();
	limit_ = arenaLimit - kEdgeMargin;
	const float limit = limit_;
	pos.x = std::clamp(pos.x, -limit, limit);
	pos.z = std::clamp(pos.z, -limit, limit);
	object_->SetPosition(pos);

	const Vector3 toPlayer = { playerPosition.x - pos.x, 0.0f, playerPosition.z - pos.z };
	toPlayer_ = { toPlayer.x, 0.0f, toPlayer.z };
	const float distance = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
	const Vector3 direction = distance > kDirectionEpsilon ? Vector3{ toPlayer.x / distance, 0.0f, toPlayer.z / distance } : facing_;

	// 崩しゲージは、しばらく溜まらないと少しずつ減る
	if (!IsCollapsed() && state_ != State::Bound && state_ != State::PhaseShift)
	{
		sinceStaggerGain_ += rawDt;
		if (stagger_ > 0.0f && sinceStaggerGain_ > tuning_->staggerDecayDelaySec)
		{
			stagger_ = (std::max)(stagger_ - tuning_->staggerDecayPerSec * rawDt, 0.0f);
		}
	}

	Vector3 move = { 0.0f, 0.0f, 0.0f };
	switch (state_)
	{
	case State::Idle:
	{
		UpdateIdle(distance, direction, dt, sm, move);
		break;
	}
	case State::Telegraph:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			EnterIdle();
			break;
		}
		// 最後の lockSec だけ向きを固定する。それまではプレイヤーを追って向く
		if (timer_ < telegraphSec_ - def->lockSec)
		{
			TurnToward(direction, GetAimTurnDegrees(*def) * kDegToRad * dt);
			const float untilLock = (telegraphSec_ - def->lockSec - timer_) / sm;
			if (chaining_ && def->type == BossAttackType::Slam && TelegraphProgress() > kSlamCrouchEnd && distance > kLeapStopDistance)
			{
				// 弾かれて離れた分を、飛びかかって詰める
				move = direction * (std::min)((distance - kLeapStopDistance) * 2.0f / (std::max)(untilLock, kReleaseSec), kLeapMaxSpeed);
			}
		}
		if (timer_ >= telegraphSec_)
		{
			EnterAttack();
		}
		break;
	}
	case State::Attack:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			EnterIdle();
			break;
		}
		UpdateAttack(*def, distance, direction, move);
		break;
	}
	case State::Recover:
		if (!parryBroken_ && timer_ < kRushSlideSec && lastAttack_ >= 0 && table_->Get(static_cast<size_t>(lastAttack_)).type == BossAttackType::Rush)
		{
			// 突進はすぐに止まれない。減速しながら滑る
			const float slide = 2.0f * kRushSlideDistance / kRushSlideSec * (1.0f - timer_ / kRushSlideSec);
			move = facing_ * (slide * sm * std::clamp(tuning_->rushTempo, 0.0f, 1.0f));
		}
		if (timer_ >= recoverSec_)
		{
			if (chainNext_ >= 0)
			{
				const size_t next = static_cast<size_t>(chainNext_);
				chainNext_ = -1;
				chaining_ = true;
				EnterTelegraph(next);
			}
			else
			{
				EnterIdle();
			}
		}
		break;
	case State::Down:
	case State::Broken:
		if (!collapseLanded_ && timer_ >= GetCollapseLandSec())
		{
			collapseLanded_ = true;
			Land(state_ == State::Broken ? kBrokenLandPower : kDownLandPower);
		}
		if (shiftQueued_ && timer_ >= GetCollapseRiseStart())
		{
			EnterPhaseShift();
		}
		else if (timer_ >= (state_ == State::Broken ? tuning_->coreBreakSec : tuning_->downSec))
		{
			EnterIdle();
		}
		break;
	case State::Bound:
		if (timer_ >= tuning_->bindSec)
		{
			EnterRecover(tuning_->bindRecoverSec, true);
		}
		break;
	case State::PhaseShift:
		FaceToward(direction);
		if (timer_ >= tuning_->phaseShiftSec)
		{
			phase2_ = true;
			EnterIdle();
		}
		break;
	case State::Inactive:
	case State::Defeated:
		break;
	}

	sinceStrike_ += rawDt;
	sinceLand_ += rawDt;
	// 歩きは重そうに動き出して、滑ってから止まる。技の移動には掛けない
	if (state_ == State::Idle || (state_ == State::Telegraph && !chaining_))
	{
		const Vector3 diff = move - moveVelocity_;
		const float gap = diff.Length();
		const float rate = move.LengthSquared() > moveVelocity_.LengthSquared() ? kMoveAcceleration : kMoveDeceleration;
		const float step = rate * sm * rawDt;
		moveVelocity_ = gap <= step ? move : moveVelocity_ + diff * (step / gap);
		move = LerpScale(move, moveVelocity_, std::clamp(tuning_->moveTempo, 0.0f, 1.0f));
	}
	else
	{
		moveVelocity_ = { 0.0f, 0.0f, 0.0f };
	}
	if (state_ == State::Idle)
	{
		// 踏み込むたびに進む。平均の速さは変えない
		walkPhase_ += moveVelocity_.Length() * rawDt * std::numbers::pi_v<float> / kStrideLength;
		move *= 1.0f - kGaitSurge * std::cos(walkPhase_ * 2.0f);
	}
	if (slideTimer_ < slideSec_)
	{
		// 最初が速く、だんだん止まる
		move += slideDirection_ * (2.0f * slideDistance_ / slideSec_ * (1.0f - slideTimer_ / slideSec_));
		slideTimer_ += rawDt;
	}
	// 端を越える向きへは進ませない
	const Vector3 ahead = pos + move * rawDt;
	move.x = std::abs(ahead.x) > limit && ahead.x * move.x > 0.0f ? 0.0f : move.x;
	move.z = std::abs(ahead.z) > limit && ahead.z * move.z > 0.0f ? 0.0f : move.z;
	if (physics_)
	{
		physics_->SetMovementVelocity(move);
	}
	ApplyVisual();
}

Vector3 Boss::PickSlideDirection(const Vector3& away, float distance, float allowed, float maxAngle) const
{
	const Vector3 pos = object_->GetPosition();
	Vector3 best = away;
	float bestReach = (std::numeric_limits<float>::max)();
	for (const float angle : kBackstepAngles)
	{
		if (std::abs(angle) > maxAngle)
		{
			break;
		}
		const Vector3 dir = RotateY(away, angle);
		const Vector3 end = pos + dir * distance;
		const float reach = (std::max)(std::abs(end.x), std::abs(end.z));
		if (reach <= allowed)
		{
			return dir;
		}
		if (reach < bestReach)
		{
			bestReach = reach;
			best = dir;
		}
	}
	return best;
}

void Boss::UpdateIdle(float distance, const Vector3& direction, float dt, float speedScale, Vector3& outMove)
{
	if (table_->GetCount() == 0)
	{
		return;
	}
	TurnToward(direction, tuning_->turnSpeedDegrees * kDegToRad * dt);
	if (backstepping_)
	{
		if (slideTimer_ >= slideSec_)
		{
			backstepping_ = false;
			Land(kBackstepLandPower);
		}
		return;
	}

	const BossAttackDef& plan = table_->Get(plannedAttack_ < table_->GetCount() ? plannedAttack_ : 0);
	const float ideal = plan.idealDistance > 0.0f ? plan.idealDistance : tuning_->preferredDistance;
	const bool waited = timer_ >= idleWaitSec_;
	const bool aimed = facing_.x * direction.x + facing_.z * direction.z >= kAimReadyDot;
	// 横や背中にいる相手には、向き直ってから跳び退く。回り込んだ得を消さない
	if (waited && aimed && !backstepped_ && ideal - distance > kBackstepMinGap)
	{
		// 遠い技を出したいのに張り付かれている。跳び退いて間合いを作る
		backstepped_ = true;
		backstepping_ = true;
		const float step = (std::min)(ideal - distance, tuning_->backstepDistance);
		// 角に追い込まれないように、今より外へは出ない
		const Vector3 pos = object_->GetPosition();
		const float allowed = (std::max)(limit_ * kCenterRatio, (std::max)(std::abs(pos.x), std::abs(pos.z)));
		StartSlide(PickSlideDirection(direction * -1.0f, step, allowed, kBackstepMaxAngle), step, tuning_->backstepSec);
		return;
	}

	// 間合いから外れているほど前後へ、近いほど横へ回り込む
	const float radial = std::clamp((distance - ideal) / (std::max)(tuning_->distanceTolerance, kMinDuration), -1.0f, 1.0f);
	const Vector3 side = { direction.z, 0.0f, -direction.x };
	const float speed = tuning_->moveSpeed * speedScale;
	const float radialSpeed = radial > 0.0f ? kApproachBoost : kBackoffRatio;
	outMove = direction * (radial * radialSpeed * speed) + side * (strafeSign_ * (1.0f - std::abs(radial) * kStrafeFade) * speed * kStrafeRatio);

	const bool inRange = (distance >= plan.minDistance || backstepped_) && (plan.maxDistance <= 0.0f || distance <= plan.maxDistance);
	if (waited && aimed && inRange)
	{
		EnterTelegraph(plannedAttack_);
	}
	else if (timer_ >= idleWaitSec_ + tuning_->idleExtraSec)
	{
		EnterTelegraph(SelectAttack(distance));
	}
}

// ------------------------------------------------------------
// 見た目
// ------------------------------------------------------------
void Boss::ApplyVisual()
{
	Vector3 scale = kBodyScale;
	float lift = 0.0f;
	Vector4 color = phase2_ ? kPhase2Tint : kPhase1Tint;
	const unsigned int step = static_cast<unsigned int>(glitchClock_ * kGlitchHz);
	const float intensity = phase2_ ? kGlitchIntensityPhase2 : 1.0f;
	bool allowFlicker = true;
	const float tempo = GetAttackTempo();
	const TempoShape shape = IsCollapsed() ? MakeCollapseShape() : tempo > 0.0f ? MakeTempoShape() : TempoShape{};

	switch (state_)
	{
	case State::Idle:
	{
		// 踏んだ瞬間に沈んで、間で持ち上がる
		const float walk = std::clamp(moveVelocity_.Length() / (std::max)(tuning_->moveSpeed, kMinDuration), 0.0f, 1.0f);
		const float step01 = 0.5f + 0.5f * std::cos(walkPhase_ * 2.0f);
		scale.y *= 1.0f + kIdleBobAmp * std::sin(glitchClock_ * kIdleBobHz) * (1.0f - walk) - kGaitSquash * step01 * walk;
		lift = -kGaitDip * step01 * walk;
		if (backstepping_)
		{
			lift = kBackstepHop * std::sin(std::numbers::pi_v<float> * std::clamp(slideTimer_ / slideSec_, 0.0f, 1.0f));
		}
	}
		break;
	case State::Telegraph:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			break;
		}
		// 体は染めない（色は合図の光と床に任せる）。早めに形を決めて、残りは止めて見せる
		const float t = GetWindupAmount();
		switch (def->type)
		{
		case BossAttackType::Rush:
			// 縮んで横へ広がる（溜め）
			scale = { scale.x * (1.0f + kRushWiden * t), scale.y * (1.0f - kRushShrink * t), scale.z * (1.0f + kRushWiden * t) };
			break;
		case BossAttackType::Slam:
			// 伸び上がって浮く（振りかぶり）
			scale = { scale.x * (1.0f - 0.1f * t), scale.y * (1.0f + kSlamStretch * t), scale.z * (1.0f - 0.1f * t) };
			lift = kSlamRise * t;
			break;
		case BossAttackType::Combo:
			// 小刻みに震えながら前へ膨らむ
			scale = { scale.x * (1.0f + kComboShakeAmp * t * std::sin(glitchClock_ * kComboShakeHz)), scale.y, scale.z * (1.0f + 0.2f * t) };
			break;
		case BossAttackType::Wave:
			// 息を吸って膨らむ
			scale = { scale.x * (1.0f + kWaveWiden * t), scale.y, scale.z * (1.0f + kWaveWiden * t) };
			break;
		}
		break;
	}
	case State::Attack:
	{
		const BossAttackDef* def = GetCurrentAttack();
		if (!def)
		{
			break;
		}
		const float pulse = 1.0f - std::clamp(sinceStrike_ / kStrikePulseSec, 0.0f, 1.0f);
		switch (def->type)
		{
		case BossAttackType::Rush:
			scale = { scale.x * kRushScaleRatio.x, scale.y * kRushScaleRatio.y, scale.z * kRushScaleRatio.z };
			color = Scale(color, kAttackBrighten);
			break;
		case BossAttackType::Slam:
			scale = { scale.x * kSlamScaleRatio.x, scale.y * kSlamScaleRatio.y, scale.z * kSlamScaleRatio.z };
			color = Scale(color, kAttackBrighten);
			break;
		case BossAttackType::Combo:
			// 打撃のたびに前へ伸びて、すぐ戻る
			scale.z *= 1.0f + kStrikePulseStretch * pulse;
			color = Lerp(color, Scale(color, kAttackBrighten), pulse);
			break;
		case BossAttackType::Wave:
			scale = { scale.x * 0.9f, scale.y, scale.z * (1.0f + kStrikePulseStretch * pulse) };
			color = Scale(color, kAttackBrighten);
			break;
		}
		break;
	}
	case State::Recover:
		color = Scale(color, kRecoverDim);
		scale.y *= 0.92f;
		break;
	case State::Down:
	case State::Broken:
		scale = { scale.x * shape.ratio.x, scale.y * shape.ratio.y, scale.z * shape.ratio.z };
		lift = shape.lift;
		color = Scale(color, MotionTempo::Mix(kCollapseDim, 1.0f, MotionTempo::Smooth(timer_ - GetCollapseRiseStart())));
		allowFlicker = false;
		break;
	case State::Bound:
	{
		// 腕を縫い止められたまま、振りほどこうと震える
		const float late = std::clamp(timer_ / (std::max)(tuning_->bindSec, kMinDuration), 0.0f, 1.0f);
		scale.x *= 1.0f + (kBoundShakeAmp + kBoundShakeLate * late * late) * std::sin(glitchClock_ * kBoundShakeHz);
		color = Scale(color, kBoundDim);
		allowFlicker = false;
		break;
	}
	case State::PhaseShift:
	{
		const float t = std::clamp(timer_ / (std::max)(tuning_->phaseShiftSec, kMinDuration), 0.0f, 1.0f);
		// 赤熱して、フェーズ2の色へ落ち着いていく。脈動しながら膨らむ
		const float pulse = 1.0f + kShiftPulse * std::sin(glitchClock_ * kShiftPulseHz * kTwoPi) * (1.0f - t);
		scale = { scale.x * pulse, scale.y * pulse, scale.z * pulse };
		color = Lerp(kShiftFlashColor, kPhase2Tint, t);
		if (shiftFromCollapse_)
		{
			// 沈んだ所から、跳ね起きる
			lift = kFallSink * (1.0f - MotionTempo::EaseOut(timer_ / kShiftRiseSec));
		}
		allowFlicker = false;
		break;
	}
	case State::Defeated:
		color = phase2_ ? Scale(kPhase2Tint, kDefeatedBrighten) : kDefeatedColor;
		scale.x *= 1.0f + kDefeatedShakeAmp * std::sin(glitchClock_ * kDefeatedShakeHz);
		scale.z *= 1.0f + kDefeatedShakeAmp * std::cos(glitchClock_ * kDefeatedShakeHz);
		allowFlicker = false;
		break;
	case State::Inactive:
		return;
	}

	// 赤い溜めは体が固まる。一瞬光って鉄色になり、バグのちらつきも止まる
	if (IsHardened())
	{
		const float flash = 1.0f - std::clamp(timer_ / (std::max)(tuning_->hardenFlashSec, kMinDuration), 0.0f, 1.0f);
		color = Scale(kHardTint, 1.0f + (kHardFlashBrighten - 1.0f) * flash);
		allowFlicker = false;
	}

	// 緩急つきの技は、形を丸ごと差し替える
	const Vector3 shaped = { kBodyScale.x * shape.ratio.x, kBodyScale.y * shape.ratio.y, kBodyScale.z * shape.ratio.z };
	scale = LerpScale(scale, shaped, tempo);
	lift = MotionTempo::Mix(lift, shape.lift, tempo);

	// バグっぽさ: ときどき明るくちらつき、体が横へずれて太る
	if (allowFlicker && Hash01(step * 13u + 5u) < (phase2_ ? kFlickerChancePhase2 : kFlickerChancePhase1))
	{
		color = Scale(color, kFlickerBrighten);
		scale.x *= 1.0f + kFlickerBodyWiden;
	}

	// 床に落ちた直後のつぶれ
	const float land = landPower_ * (1.0f - MotionTempo::Smooth(sinceLand_ / kLandSec));
	scale = { scale.x * (1.0f + kLandWiden * land), scale.y * (1.0f - kLandSquash * land), scale.z * (1.0f + kLandWiden * land) };

	const Vector3 pos = object_->GetPosition();
	// 傾きで、溜め・叩き込み・崩れを大きく見せる
	float lean = 0.0f;
	float roll = 0.0f;
	float twist = 0.0f;
	if (state_ == State::Telegraph)
	{
		if (const BossAttackDef* def = GetCurrentAttack())
		{
			lean = GetWindupLean(def->type) * GetWindupAmount();
		}
	}
	else if (state_ == State::Attack)
	{
		lean = kBossStrikeLean;
	}
	else if (IsCollapsed())
	{
		lean = shape.lean;
		roll = shape.roll;
		twist = shape.twist;
	}
	else if (state_ == State::Bound)
	{
		lean = kBoundLean;
	}
	else if (state_ == State::Idle)
	{
		// 進む向きへ体を傾ける。急に止まらず、傾きも遅れて戻る
		const Vector3 side = { facing_.z, 0.0f, -facing_.x };
		const float maxSpeed = (std::max)(tuning_->moveSpeed, kMinDuration);
		roll = kGaitRoll * std::sin(walkPhase_) * std::clamp(moveVelocity_.Length() / maxSpeed, 0.0f, 1.0f) - kMoveLean * Vector3::Dot(moveVelocity_, side) / maxSpeed;
		lean = kMoveLean * MotionTempo::Mix(0.0f, Vector3::Dot(moveVelocity_, facing_) / (std::max)(tuning_->moveSpeed, kMinDuration), tuning_->moveTempo);
	}
	if (state_ == State::Idle)
	{
		lean += (phase2_ ? kPhase2IdleLean : 0.0f) + (backstepping_ ? kBackstepLean : 0.0f);
	}
	lean = MotionTempo::Mix(lean, shape.lean, tempo);
	if (phase2_ && state_ == State::Telegraph)
	{
		// 第2形態は体をひねって溜める。打つ直前にほどける
		const float coil = GetWindupAmount() * (1.0f - MotionTempo::EaseIn(1.0f - (telegraphSec_ - timer_) / kReleaseSec)) * strafeSign_;
		twist = kPhase2WindupTwist * coil;
		roll = kPhase2WindupRoll * coil;
	}
	// のけぞりが Y 回転も書き換えるので、向きは facing_ から作り直す
	object_->SetRotation({ lean, std::atan2(facing_.x, facing_.z) + twist, roll });
	object_->SetScale(scale);
	object_->SetPosition({ pos.x, scale.y + lift, pos.z });
	object_->SetColor(color);
	// 移行と撃破は専用の動きがあるので重ねない
	if (state_ == State::PhaseShift || state_ == State::Defeated)
	{
		recoil_.Reset();
	}
	recoil_.Apply(*object_, tuning_->recoil, state_ == State::Telegraph || state_ == State::Attack);

	UpdatePose();
	UpdateMawColor();
	UpdateCore();

	// かけら: 背中に漂う。位置がガタつき、ときどき消える
	for (size_t i = 0; i < parts_.size(); ++i)
	{
		UpdatePartVisual(parts_[i], i, step, intensity);
	}
}

float Boss::GetAttackTempo() const
{
	// 隙の間は「今の技」が無いので、最後に出した技で見る。弾かれたときは専用の崩れ方に任せる
	const bool attacking = state_ == State::Telegraph || state_ == State::Attack || (state_ == State::Recover && !parryBroken_);
	if (!attacking || !table_ || !tuning_ || lastAttack_ < 0 || static_cast<size_t>(lastAttack_) >= table_->GetCount())
	{
		return 0.0f;
	}
	float tempo = 0.0f;
	switch (table_->Get(static_cast<size_t>(lastAttack_)).type)
	{
	case BossAttackType::Rush: tempo = tuning_->rushTempo; break;
	case BossAttackType::Slam: tempo = tuning_->slamTempo; break;
	case BossAttackType::Combo: tempo = tuning_->comboTempo; break;
	case BossAttackType::Wave: tempo = tuning_->waveTempo; break;
	}
	return std::clamp(tempo, 0.0f, 1.0f);
}

Boss::TempoShape Boss::MakeTempoShape() const
{
	const BossAttackDef& def = table_->Get(static_cast<size_t>(lastAttack_));
	const float progress = TelegraphProgress();
	// 予兆の最後に、溜めた形から打つ形へ一気に変わる割合
	const float release = state_ == State::Telegraph ? MotionTempo::EaseIn(1.0f - (telegraphSec_ - timer_) / kReleaseSec) : 0.0f;
	switch (def.type)
	{
	case BossAttackType::Rush: return MakeRushShape(progress);
	case BossAttackType::Slam: return MakeSlamShape(progress, release);
	case BossAttackType::Combo: return MakeComboShape(def, progress, release);
	case BossAttackType::Wave: return MakeWaveShape(progress, release);
	}
	return {};
}

Boss::TempoShape Boss::MakeCollapseShape() const
{
	const bool broken = state_ == State::Broken;
	const float hurlSec = broken ? kBrokenHurlSec : kDownHurlSec;
	const float hurlLean = broken ? kBrokenHurlLean : kDownHurlLean;
	const float landSec = GetCollapseLandSec();
	const float riseStart = GetCollapseRiseStart();
	TempoShape shape;
	if (timer_ < hurlSec)
	{
		// 腕を跳ね上げられて、のけぞりながら飛ぶ
		const float in = MotionTempo::EaseOut(timer_ / kHurlInSec);
		const float stretch = kHurlStretch * in * (1.0f - timer_ / hurlSec);
		shape.ratio = { 1.0f - stretch, 1.0f + stretch, 1.0f - stretch };
		shape.lean = hurlLean * in;
		shape.lift = (broken ? kBrokenHurlLift : kDownHurlLift) * std::sin(std::numbers::pi_v<float> * timer_ / hurlSec);
		shape.pose = TempoPose::Windup;
		return shape;
	}
	if (timer_ < landSec)
	{
		// 支えを失って、前へ膝から落ちる
		const float t = (timer_ - hurlSec) / kFallSec;
		const float fall = t * t;
		shape.lean = MotionTempo::Mix(hurlLean, kFallLean, fall);
		shape.lift = kFallSink * fall;
		shape.pose = TempoPose::Down;
		return shape;
	}

	// もがく。起きようとしては崩れるのを繰り返す。左右を入れ替えて、同じ動きに見せない
	const float since = timer_ - landSec;
	const float phase = std::numbers::pi_v<float> * since / kStruggleSec;
	const float wave = std::sin(phase);
	const float push = std::pow(std::abs(wave), 1.5f);
	const float hand = wave >= 0.0f ? 1.0f : -1.0f;
	const float shake = std::sin(since * kStruggleShakeHz * kTwoPi) * kStruggleShake * push;
	const float rise = std::clamp((timer_ - riseStart) / (std::max)((broken ? kBrokenRiseSec : tuning_->riseWarnSec), kMinDuration), 0.0f, 1.0f);
	const float calm = 1.0f - MotionTempo::Smooth(rise / kBraceEnd);
	shape.lean = kFallLean - kStruggleLean * push * calm;
	shape.lift = kFallSink + kStruggleLift * push * calm;
	shape.roll = (kStruggleRoll * push * hand + shake) * calm;
	shape.twist = kStruggleTwist * push * hand * calm;
	shape.pose = push * calm > kKeepPoseRatio ? TempoPose::Brace : TempoPose::Down;
	if (rise > 0.0f)
	{
		// 手をついて、ぐっと押し上げて、勢いで少し反ってから戻る
		const float brace = MotionTempo::Smooth(rise / kBraceEnd);
		const float up = MotionTempo::Smooth((rise - kBraceEnd) / (kPushEnd - kBraceEnd));
		const float settle = MotionTempo::Smooth((rise - kPushEnd) / (1.0f - kPushEnd));
		shape.lean = MotionTempo::Mix(MotionTempo::Mix(shape.lean, kBraceLean, brace), kRiseOvershoot * (1.0f - settle), up);
		shape.lift = MotionTempo::Mix(shape.lift, 0.0f, up);
		shape.roll += std::sin(timer_ * kStruggleShakeHz * kTwoPi) * kStruggleShake * brace * (1.0f - up);
		shape.pose = up < kKeepPoseRatio ? TempoPose::Brace : TempoPose::Base;
	}
	return shape;
}

Boss::TempoShape Boss::MakeRushShape(float progress) const
{
	TempoShape shape;
	shape.pose = TempoPose::Windup;
	if (state_ == State::Telegraph)
	{
		// 少し伸びてから、低く構えて止まる。出る直前にもう一段縮む
		float sink = -kRushRiseDepth * MotionTempo::Smooth(progress / kRushRiseEnd);
		if (progress >= kRushRiseEnd)
		{
			sink = -kRushRiseDepth + (1.0f + kRushRiseDepth) * MotionTempo::EaseOut((progress - kRushRiseEnd) / (kRushSinkEnd - kRushRiseEnd));
			sink += kRushTighten * MotionTempo::EaseIn((progress - kRushSinkEnd) / (1.0f - kRushSinkEnd));
		}
		else
		{
			shape.pose = TempoPose::Base;
		}
		shape.ratio = { 1.0f + kRushWiden * sink, 1.0f - kRushShrink * sink, 1.0f + kRushWiden * sink };
		shape.lean = kRushWindupLean * sink;
	}
	else if (state_ == State::Attack)
	{
		// 飛び出した瞬間が一番長い
		shape.ratio = LerpScale(kRushBurstRatio, kRushScaleRatio, MotionTempo::EaseOut(timer_ / kRushBurstSec));
		shape.lean = kBossStrikeLean;
	}
	else
	{
		// 体を反らして踏ん張り、滑りながら止まる
		const float in = MotionTempo::EaseOut(timer_ / kRushBrakeInSec);
		const float out = MotionTempo::Smooth((timer_ - kRushBrakeHoldSec) / kRushBrakeOutSec);
		shape.ratio = LerpScale(LerpScale(kRushScaleRatio, kRushBrakeRatio, in), kRecoverRatio, out);
		shape.lean = MotionTempo::Mix(kBossStrikeLean, kRushBrakeLean, in) * (1.0f - out);
		shape.pose = out < kKeepPoseRatio ? TempoPose::Windup : TempoPose::Base;
	}
	return shape;
}

Boss::TempoShape Boss::MakeSlamShape(float progress, float release) const
{
	TempoShape shape;
	shape.pose = TempoPose::Strike;
	shape.lean = kBossStrikeLean;
	if (state_ == State::Telegraph)
	{
		// 沈んで力を溜めてから、伸び上がって頂点で止まる
		float raise = -kSlamCrouchDepth * MotionTempo::Smooth(progress / kSlamCrouchEnd);
		shape.pose = TempoPose::Base;
		if (progress >= kSlamCrouchEnd)
		{
			raise = -kSlamCrouchDepth + (1.0f + kSlamCrouchDepth) * MotionTempo::EaseOut((progress - kSlamCrouchEnd) / (kSlamRaiseEnd - kSlamCrouchEnd));
			shape.pose = TempoPose::Windup;
		}
		// 当たる瞬間に地面へ着くように、一気に落とす
		shape.lean = MotionTempo::Mix(kSlamWindupLean * raise, kBossStrikeLean, release);
		raise *= 1.0f - release;
		if (timer_ >= telegraphSec_ - kReleaseSec * (1.0f - kArmsDownAt))
		{
			shape.pose = TempoPose::Strike;
		}
		const float up = (std::max)(raise, 0.0f);
		const float down = (std::max)(-raise, 0.0f);
		shape.ratio = { 1.0f - 0.1f * raise, 1.0f + kSlamStretch * up - kSlamCrouchSquash * down, 1.0f - 0.1f * raise };
		shape.lift = kSlamRise * up;
	}
	else if (state_ == State::Attack)
	{
		const float back = MotionTempo::Smooth((timer_ - kSlamCrushHoldSec) / (kSlamCrushEndSec - kSlamCrushHoldSec));
		shape.ratio = LerpScale(kSlamCrushRatio, kSlamScaleRatio, back);
	}
	else
	{
		// めり込んだ形で止まってから、重そうに起き上がる
		const float up = MotionTempo::Smooth((timer_ - kSlamStuckSec) / kSlamGetUpSec);
		shape.ratio = LerpScale(kSlamScaleRatio, kRecoverRatio, up);
		shape.lean = kBossStrikeLean * (1.0f - up);
		shape.pose = up < kKeepPoseRatio ? TempoPose::Strike : TempoPose::Base;
	}
	return shape;
}

Boss::TempoShape Boss::MakeComboShape(const BossAttackDef& def, float progress, float release) const
{
	TempoShape shape;
	shape.pose = TempoPose::Windup;
	if (state_ == State::Recover)
	{
		// 振り抜いた形で止まってから戻る
		const float out = MotionTempo::Smooth((timer_ - kComboEndHoldSec) / kComboEndOutSec);
		shape.ratio = LerpScale(kComboEndRatio, kRecoverRatio, out);
		shape.lean = kBossStrikeLean * (1.0f - out);
		shape.pose = out < kKeepPoseRatio ? TempoPose::Strike : TempoPose::Base;
		return shape;
	}

	// 腕を引いた量と、打った形の残り
	float draw = 0.0f;
	float hit = 0.0f;
	if (state_ == State::Telegraph)
	{
		draw = MotionTempo::EaseOut(progress / kComboDrawEnd) * (1.0f - release);
	}
	else
	{
		hit = 1.0f - MotionTempo::Smooth((sinceStrike_ - kComboHitHoldSec) / kComboHitOutSec);
		const size_t next = GetCurrentStrike();
		if (next < GetStrikeCount(def))
		{
			// 次の打撃の前に腕を引き直して、直前に打ち出す
			const float untilHit = static_cast<float>(next) * def.hitIntervalSec - timer_;
			draw = MotionTempo::EaseOut((kComboRedrawSec - untilHit) / (kComboRedrawSec - kComboReleaseSec)) * std::clamp(untilHit / kComboReleaseSec, 0.0f, 1.0f);
		}
		else
		{
			// 最後の一発は、隙に入るまで振り抜いたまま
			shape.pose = TempoPose::Strike;
			shape.ratio = kComboEndRatio;
			shape.lean = kBossStrikeLean;
		}
	}
	shape.ratio = LerpScale(shape.ratio, kComboHitRatio, hit);
	shape.ratio.x *= 1.0f + kComboShakeAmp * draw * std::sin(glitchClock_ * kComboShakeHz);
	shape.ratio.y *= 1.0f + kComboDrawTall * draw;
	shape.ratio.z *= 1.0f - kComboDrawShort * draw;
	shape.lean = MotionTempo::Mix(shape.lean, kComboHitLean, hit) + kComboDrawLean * draw;
	if (hit > kKeepPoseRatio)
	{
		shape.pose = TempoPose::Strike;
	}
	return shape;
}

Boss::TempoShape Boss::MakeWaveShape(float progress, float release) const
{
	TempoShape shape;
	shape.pose = TempoPose::Windup;
	if (state_ == State::Telegraph)
	{
		// ゆっくり息を吸って、膨らんだまま止まる
		const float inhale = MotionTempo::Smooth(progress / kWaveInhaleEnd);
		const Vector3 full = { 1.0f + kWaveInhaleWide * inhale, 1.0f + kWaveInhaleTall * inhale, 1.0f + kWaveInhaleWide * inhale };
		shape.ratio = LerpScale(full, kWaveExhaleRatio, release);
		shape.lean = MotionTempo::Mix(kWaveWindupLean * inhale, kBossStrikeLean, release);
		return shape;
	}
	// 一気に吐き切った形で止まって、しぼむ
	const float since = state_ == State::Attack ? timer_ : attackEndSec_ + timer_;
	const float out = MotionTempo::Smooth((since - kWaveExhaleHoldSec) / kWaveExhaleOutSec);
	shape.ratio = LerpScale(kWaveExhaleRatio, kRecoverRatio, out);
	shape.lean = kBossStrikeLean * (1.0f - out);
	shape.pose = out < kKeepPoseRatio ? TempoPose::Windup : TempoPose::Base;
	return shape;
}

float Boss::GetWindupAmount() const
{
	const float t = std::clamp(TelegraphProgress() / kPoseSettleRatio, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

void Boss::UpdatePose()
{
	const BossPose& stand = phase2_ ? kProwlPose : kBasePose;
	BossPose pose = stand;
	const BossAttackDef* def = GetCurrentAttack();
	if (def && state_ == State::Telegraph)
	{
		pose = GetWindupPose(def->type);
	}
	else if (def && state_ == State::Attack)
	{
		// 突進と波は、構えのまま突っ込む・吐く。連撃は打つたびに腕を振って、また構える
		const bool swing = def->type == BossAttackType::Slam || (def->type == BossAttackType::Combo && sinceStrike_ < kStrikePoseSec);
		pose = swing ? kStrikePose : GetWindupPose(def->type);
	}
	else if (state_ == State::Bound)
	{
		// 腕を左右に開かされて、口が開いた形
		pose = GetWindupPose(BossAttackType::Wave);
	}
	if (GetAttackTempo() > 0.0f)
	{
		const TempoPose arms = MakeTempoShape().pose;
		pose = arms == TempoPose::Strike ? kStrikePose
			: arms == TempoPose::Windup ? GetWindupPose(table_->Get(static_cast<size_t>(lastAttack_)).type)
			: stand;
	}
	if (IsCollapsed())
	{
		switch (MakeCollapseShape().pose)
		{
		case TempoPose::Down: pose = kDownPose; break;
		case TempoPose::Brace: pose = kBracePose; break;
		case TempoPose::Windup: pose = GetWindupPose(BossAttackType::Slam); break;
		default: pose = stand; break;
		}
	}
	// 崩れている間は、弾かれた腕か、振り抜いた腕を見せる
	const EnemyMotion::ReactionPose reaction = recoil_.GetPose();
	if (reaction != EnemyMotion::ReactionPose::None)
	{
		pose = reaction == EnemyMotion::ReactionPose::ArmsUp ? GetWindupPose(BossAttackType::Slam) : kStrikePose;
	}
	SwapEnemyPose(*object_, IsHardened() ? pose.hard : pose.body);
	if (maw_)
	{
		SwapEnemyPose(*maw_, pose.maw);
		maw_->GetRenderable3d()->SetEnableLighting(false);
	}
}

void Boss::UpdateMawColor()
{
	if (!maw_)
	{
		return;
	}
	Vector4 color = phase2_ || state_ == State::PhaseShift ? kMawPhase2Color : kMawPhase1Color;
	switch (state_)
	{
	case State::Attack:
		color = Scale(color, kAttackBrighten);
		break;
	case State::Recover:
		color = Scale(color, kMawWeakRatio);
		break;
	case State::Down:
	case State::Broken:
	{
		// 消えかけた目が、起きるときに瞬きながら灯り直す
		const float wake = std::clamp((timer_ - GetCollapseRiseStart()) / (std::max)(tuning_->riseWarnSec, kMinDuration), 0.0f, 1.0f);
		const bool lit = std::sin(timer_ * kRiseBlinkHz) > 1.0f - 2.0f * wake;
		color = Scale(color, lit ? 1.0f : kMawWeakRatio);
		break;
	}
	case State::Bound:
		// 核の光が口の中に回る
		color = kCoreGlowColor;
		break;
	default:
		break;
	}
	maw_->SetColor(color);
}

void Boss::UpdateCore()
{
	if (!core_)
	{
		return;
	}
	const bool shown = state_ == State::Bound;
	core_->SetVisible(shown);
	if (!shown)
	{
		return;
	}
	const float pop = MotionTempo::EaseOut(timer_ / kCorePopSec);
	const float rest = GetCoreRatio();
	const float pulse = 1.0f + kCorePulse * std::sin(glitchClock_ * kCorePulseHz * kTwoPi);
	core_->SetScale(kCoreScale * (pop * pulse * (1.0f - kCoreShrink * (1.0f - rest))));
	core_->SetRotation({ 0.0f, glitchClock_ * kCoreSpin, 0.0f });
}

void Boss::UpdatePartVisual(Part& part, size_t index, unsigned int step, float intensity)
{
	if (!part.object)
	{
		return;
	}
	const unsigned int key = step * 31u + static_cast<unsigned int>(index) * 7u;
	const Vector3 jitter = {
		(Hash01(key + 1u) - 0.5f) * 2.0f * kPartJitter * intensity,
		(Hash01(key + 2u) - 0.5f) * 2.0f * kPartJitter * intensity,
		(Hash01(key + 3u) - 0.5f) * 2.0f * kPartJitter * intensity,
	};
	// かけらごとの決まった違い
	const unsigned int own = static_cast<unsigned int>(index) * 97u;
	const float order = kTwoPi * static_cast<float>(index) / static_cast<float>(kPartCount);
	const float size = kPartSizeMin + (kPartSizeMax - kPartSizeMin) * Hash01(own + 1u);
	const bool fan = phase2_ && (state_ == State::Telegraph || chaining_);
	Vector3 target;
	float roll = 0.0f;
	float stretch = 1.0f;
	if (IsCollapsed() && timer_ >= GetCollapseLandSec() && timer_ < GetCollapseRiseStart())
	{
		// 力を失って床に散らばる。体が傾いていても床に置く
		const Vector3 body = object_->GetPosition();
		const Vector3 bodyScale = object_->GetScale();
		const float radius = kScatterRadius * (1.0f - kCloudUneven * Hash01(own + 2u));
		const Vector3 world = { std::sin(order) * radius, kScatterHeight - body.y, std::cos(order) * radius };
		const KCE::Matrix4x4 m = KCE::MakeRotateMatrix(object_->GetRotation());
		const auto along = [&](int row, float scale) { return (world.x * m.m[row][0] + world.y * m.m[row][1] + world.z * m.m[row][2]) / (std::max)(scale, kMinScale); };
		target = { along(0, bodyScale.x), along(1, bodyScale.y), along(2, bodyScale.z) };
		roll = order;
	}
	else if (fan)
	{
		const float hand = index % 2 == 0 ? 1.0f : -1.0f;
		const float rank = static_cast<float>(index / 2);
		target = { hand * (kFanInnerX + kFanStepX * rank), kFanBaseY + kFanStepY * rank, kCloudCenter.z };
		roll = -hand * (kFanBaseRoll + kFanStepRoll * (static_cast<float>(kPartCount / 2 - 1) - rank));
		stretch = kFanStretch;
	}
	else
	{
		const float drift = glitchClock_ * (phase2_ ? kDriftSpeedPhase2 : kDriftSpeedPhase1) * (0.5f + Hash01(own + 3u));
		const float radius = 1.0f - kCloudUneven * Hash01(own + 4u);
		target = { kCloudCenter.x + std::sin(order + drift) * kCloudRadiusX * radius, kCloudCenter.y + std::cos(order + drift) * kCloudRadiusY * radius, kCloudCenter.z };
		roll = order + drift;
	}
	const float follow = 1.0f - std::exp(-kPartFollow * object_->GetDeltaTime());
	part.position += (target - part.position) * follow;
	part.roll += std::remainder(roll - part.roll, kTwoPi) * follow;
	part.stretch += (stretch - part.stretch) * follow;
	part.object->SetPosition(part.position + jitter * (fan ? kFanJitterScale : 1.0f));
	part.object->SetRotation({ 0.0f, 0.0f, part.roll });
	// 親は縦長なので、縦を詰めて元の形に戻す
	part.object->SetScale({ size, size * part.stretch * kBodyScale.x / kBodyScale.y, size });
	const bool visible = state_ != State::Inactive && Hash01(key + 5u) > kPartVanishChance * intensity;
	part.object->SetVisible(visible);
	if (IsCollapsed())
	{
		part.object->SetColor(kPartColorDown);
	}
	else if (IsHardened())
	{
		part.object->SetColor(kPartColorHard);
	}
	else if (phase2_ || state_ == State::PhaseShift)
	{
		part.object->SetColor(kPartColorPhase2);
	}
	else
	{
		part.object->SetColor((index % 2 == 0) ? kPartColorA : kPartColorB);
	}
}

Vector3 Boss::GetFlashTint() const
{
	// 移行の演出中も、体はもう赤い
	return phase2_ || state_ == State::PhaseShift ? kFlashTintPhase2 : Vector3{ 1.0f, 1.0f, 1.0f };
}

const char* Boss::GetStateName() const
{
	switch (state_)
	{
	case State::Inactive: return "Inactive";
	case State::Idle: return "Idle";
	case State::Telegraph: return "Telegraph";
	case State::Attack: return "Attack";
	case State::Recover: return "Recover";
	case State::Down: return "Down";
	case State::Bound: return "Bound";
	case State::Broken: return "Broken";
	case State::PhaseShift: return "PhaseShift";
	case State::Defeated: return "Defeated";
	}
	return "?";
}

// ------------------------------------------------------------
// 地面の表示
// ------------------------------------------------------------
void Boss::DrawCue(const AttackCue& cue) const
{
	if (!cue.GetTuning().enabled || !object_)
	{
		return;
	}
	// 避けられた・パリィされた打撃は GetThreat が false を返すので、出ない
	float timeToHit = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	const BossAttackDef* def = GetCurrentAttack();
	if (!def || !GetThreat(timeToHit, a, b, radius))
	{
		return;
	}
	// 光と輪は届く瞬間に合わせる。突進は走り出したあとも、届くまでは出しておく
	const float timeToPlayer = GetTimeToPlayer(timeToHit);
	if (timeToPlayer <= 0.0f)
	{
		return;
	}
	// 届かない連撃でも金に光ると、構えが空振りする。床の範囲だけ残す
	const bool reachable = CanShowSignal(cue.GetLead().parryMarginMeters);
	const Vector3 pos = object_->GetPosition();
	const Vector3 origin = { pos.x, 0.0f, pos.z };
	// 光は顔の高さに出す（叩きつけで浮いても付いていく）
	const Vector3 mark = { pos.x, pos.y + kCueLift - cue.GetTuning().glowHeight, pos.z };
	const float sm = phase2_ ? (std::max)(tuning_->phase2SpeedScale, kMinScale) : 1.0f;
	// 予兆の進み。最初の打撃は予兆の長さ、連続攻撃の2発目以降は打撃の間隔で測る
	const float total = (state_ == State::Telegraph ? telegraphSec_ : def->hitIntervalSec) / sm;
	const float progress = 1.0f - timeToHit / (std::max)(total, kMinDuration);

	switch (def->type)
	{
	case BossAttackType::Rush:
		if (timeToHit > 0.0f)
		{
			cue.DrawLaneArea(origin, facing_, def->range, def->width, progress, def->parryable);
		}
		cue.DrawSignal(this, mark, origin, tuning_->bodyRadius, timeToPlayer, def->parryable, kCueScale, reachable);
		break;
	case BossAttackType::Slam:
		cue.DrawCircleArea(origin, def->range, progress, def->parryable);
		cue.DrawSignal(this, mark, origin, tuning_->bodyRadius, timeToHit, def->parryable, kCueScale, reachable);
		break;
	case BossAttackType::Combo:
		cue.DrawCircleArea(a, def->width, progress, def->parryable);
		cue.DrawSignal(this, mark, a, def->width, timeToHit, def->parryable, kCueScale, reachable);
		break;
	case BossAttackType::Wave:
	{
		const size_t count = (std::min)(static_cast<size_t>((std::max)(def->hitCount, 1)), kMaxWaves);
		for (size_t i = 0; i < count; ++i)
		{
			const float offset = (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * def->fanAngleDeg * kDegToRad;
			cue.DrawLaneArea(origin, RotateY(facing_, offset), def->range, def->width, progress, def->parryable);
		}
		cue.DrawSignal(this, mark, origin, tuning_->bodyRadius, timeToHit, def->parryable, kCueScale, reachable);
		break;
	}
	}
}

void Boss::DrawLines(bool showHitbox) const
{
	if (!object_ || state_ == State::Inactive)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const Vector3 pos = object_->GetPosition();
	const BossAttackDef* def = GetCurrentAttack();

	// ダウン中は足元に輪。復帰の予兆では暖色の輪が脈打つ
	if (state_ == State::Down)
	{
		const bool warn = IsRiseWarning();
		const float pulse = warn ? 0.5f + 0.5f * std::sin(glitchClock_ * kRiseBlinkHz) : 1.0f;
		DrawCircleXZ(pos, tuning_->bodyRadius + kDownRingExtra, Scale(warn ? kRiseRingColor : kDownRingColor, pulse));
	}

	if (showHitbox)
	{
		CombatDebug::DrawWireSphere(pos, tuning_->bodyRadius, kHitboxColor);
		if (def && state_ == State::Attack && def->type == BossAttackType::Rush)
		{
			CombatDebug::DrawWireSphere(pos, def->width, kHitboxColor);
		}
		for (const Wave& w : waves_)
		{
			if (w.active)
			{
				CombatDebug::DrawWireSphere(w.position, w.width, kHitboxColor);
			}
		}
	}
}
