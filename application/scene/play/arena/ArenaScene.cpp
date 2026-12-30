#include "ArenaScene.h"
#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "ui/LoadPump.h"
#include "combat/Weapon.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "base/Camera.h"
#include "base/CpuScope.h"
#include "camera/FollowCameraController.h"
#include "base/Logger.h"
#include "engine/base/PathManager.h"
#include "engine/scene/factory/SceneFactory.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/component/action/common/StatusComponent.h"
#include "combat/CombatDebugDraw.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/Skybox.h"
#include "input/GameInput.h"
#include "input/Input.h"
#include "feedback/EffectLayers.h"
#include "feedback/GameClockNames.h"
#include "graphics/3d/IRenderable3d.h"
#include <cfloat>
#include <cstdio>
#include <cstring>
#include "manager/graphics/LineManager.h"
#include "manager/scene/CameraManager.h"
#include "scene/manager/SceneManager.h"
#include "sequencer/runtime/CutsceneManager.h"
#include "scene/play/PlaySettings.h"
#include "sequencer/runtime/CutsceneManager.h"
#include "settings/GameSettings.h"
#include "time/TimeManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "manager/editor/DebugUIManager.h"
#endif

REGISTER_SCENE(ArenaScene);

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// アリーナの一辺（m）。調整値。以前は 30m。見た目の広さを約 2 倍（面積 2.25 倍）にするため 1.5 倍の 45m にした
constexpr float kArenaBaseSize = 30.0f;
constexpr float kArenaSize = 45.0f;
constexpr float kArenaHalfSize = kArenaSize * 0.5f;
// 絵を描いた空に残す霧の割合。地平線が少しなじむ程度
constexpr float kPaintedSkyFogScale = 0.15f;
// 直り具合がここまでは欠けを埋めるだけで、そこから色が直る
constexpr float kSkyHoleFillRatio = 0.3f;
// 以前の広さに対する倍率。固定の出現距離などをこれに比例させる
constexpr float kArenaScale = kArenaSize / kArenaBaseSize;
// グリッド線の間隔（m）。kArenaSize を割り切れる値にする
constexpr float kGridSpacing = 1.5f;
// グリッド線を床より少し浮かせる（Z ファイト防止）
constexpr float kGridLift = 0.01f;
// 外周の線の高さ。床の線より上にもう1周して、端を見やすくする
constexpr float kBorderTopHeight = 0.6f;

// 床（キューブを薄く潰す）。上面が y=0 になるように置く
constexpr float kFloorThickness = 0.2f;
constexpr Vector3 kFloorScale = { kArenaHalfSize, kFloorThickness * 0.5f, kArenaHalfSize };
constexpr Vector3 kFloorPosition = { 0.0f, -kFloorThickness * 0.5f, 0.0f };
constexpr Vector4 kFloorColor = { 0.02f, 0.03f, 0.06f, 1.0f };

// 線の色。HDR（1 超え）にしておけばブルームで光る
constexpr Vector4 kGridColor = { 0.05f, 0.35f, 0.5f, 1.0f };
constexpr Vector4 kBorderColor = { 0.2f, 1.2f, 1.6f, 1.0f };

// プレイヤー（仮のキューブ）。足元が y=0 になるように置く
constexpr Vector3 kPlayerScale = { 0.5f, 0.9f, 0.5f };
constexpr Vector3 kPlayerStartPosition = { 0.0f, kPlayerScale.y, 0.0f };
constexpr Vector3 kCompanionWaitPosition = { 0.0f, 0.0f, -200.0f };
constexpr Vector4 kPlayerColor = { 0.9f, 0.9f, 1.0f, 1.0f };
// 前が分かるように付ける鼻（子のキューブ）。親のスケールがかかる前提のローカル値
constexpr Vector3 kNoseLocalPosition = { 0.0f, 0.2f, 1.2f };
constexpr Vector3 kNoseLocalScale = { 0.4f, 0.3f, 0.5f };
constexpr Vector4 kNoseColor = { 1.0f, 0.4f, 0.2f, 1.0f };
// 壁にめり込まない余白（プレイヤーの半径）
constexpr float kPlayerRadius = 0.5f;
// カメラの相手: 前のコマからこの距離までなら同じ敵。乗り換えは、これだけ近い敵が来たとき（m）
constexpr float kFocusSameEnemyMeters = 2.5f;
constexpr float kFocusSwitchMeters = 1.5f;
// 雑魚の真ん中がこれより近ければ、囲まれているとみなす（m）
constexpr float kFinalCrowdedMeters = 1.5f;
// 重ねる演出を、相手の体に合わせて大きくする上限
constexpr float kMaxLayerScale = 1.7f;
// 抜刀突進の斬り口の長さ（m）
constexpr float kDashSlashLength = 4.0f;
// 構えの盾を出す、主人公からの距離（m）
constexpr float kGuardShieldDistance = 0.9f;
// 盾の中心を体の中心から上げる高さ（m）。下の端が床に沈まない
constexpr float kGuardShieldLift = 0.7f;

// 速度がほぼ 0 とみなす値（m/s）。この下では向きを変えない
constexpr float kStopSpeedEpsilon = 0.05f;
// 入力がほぼ無いとみなす長さ
constexpr float kInputEpsilon = 0.01f;

// カメラの追従の下限 dt。止まったフレーム（dt=0）で割らないための保険
constexpr float kMinDelta = 1e-5f;
// 角度の変換
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;

// 調整値の置き場（application/Resources からの相対）
constexpr char kMoveTuningPath[] = "json/arena/player_move.json";
constexpr char kCameraTuningPath[] = "json/arena/follow_camera.json";
constexpr char kShakePaths[3][40] = {
	"json/arena/shake/weak.json",
	"json/arena/shake/medium.json",
	"json/arena/shake/strong.json",
};
constexpr const char* kShakeLabels[3] = { "1: 弱", "2: 中", "3: 強" };
constexpr char kHitPaths[5][40] = {
	"json/arena/hit/weak.json",
	"json/arena/hit/medium.json",
	"json/arena/hit/strong.json",
};
constexpr const char* kHitLabels[5] = { "4: 弱", "5: 中", "6: 強", "大剣: 薙ぎ", "大剣: 叩きつけ" };
// ヒット演出のプロファイル名（コンボ・敵の JSON の hitProfile と合わせる）。kHitPaths と同じ並び
constexpr const char* kHitProfileNames[5] = { "weak", "medium", "strong", "great_swing", "great_slam" };
// 吹き飛ばした相手の崩れ方。傾き（度）、傾ききる秒、着地のあと寝ている秒、起きる秒、伸びる割合
constexpr float kLaunchLeanDegrees = 40.0f;
constexpr float kLaunchRiseSec = 0.08f;
constexpr float kLaunchDownSec = 0.2f;
constexpr float kLaunchReturnSec = 0.35f;
constexpr float kLaunchStretch = 0.25f;
// 叩きつけの色（自機の青緑）と、床に残る傷の長さ（割る半径に対する倍率）、交差させる角度（ラジアン）
constexpr Vector3 kGroundImpactColor = { 0.4f, 2.6f, 3.4f };
constexpr float kGroundScarLength = 1.8f;
constexpr float kGroundScarSpread = 0.7f;

// 攻撃中のプレイヤーの見た目（scale は基本の大きさへの倍率）。予備動作は沈んで縮み、判定中は前へ伸びる
constexpr Vector3 kAnticipationScaleDelta = { 0.12f, -0.18f, -0.12f };
constexpr Vector3 kActiveScaleRatio = { 0.8f, 0.85f, 1.7f };
constexpr Vector4 kPlayerStrikeColor = { 2.5f, 2.5f, 1.6f, 1.0f };
// プレイヤー・敵の頭上に出す HP バー
constexpr float kHpBarHeight = 2.4f;
constexpr float kHpBarWidth = 1.0f;
constexpr Vector4 kHpBarBackColor = { 0.1f, 0.1f, 0.1f, 1.0f };
constexpr Vector4 kPlayerHpColor = { 0.2f, 1.2f, 0.4f, 1.0f };
constexpr Vector4 kEnemyHpColor = { 1.4f, 0.3f, 0.3f, 1.0f };
// 判定の線の色。予備動作は暗く、判定中は明るく
constexpr Vector4 kHitboxAnticipationColor = { 0.3f, 0.5f, 0.6f, 1.0f };
constexpr Vector4 kHitboxActiveColor = { 1.5f, 1.8f, 0.4f, 1.0f };
// スポーンの輪。プレイヤーからの距離と、並びを散らす角度（黄金角）
constexpr float kSpawnRingRadius = 8.0f * kArenaScale;
constexpr float kGoldenAngle = 2.3999632f;
// 起動時に出しておく敵の数
constexpr int kInitialSoldierCount = 2;

// 本編の進行（ウェーブ・結果）
constexpr char kWavesPath[] = "json/arena/waves.json";
constexpr char kWaveGroupsPath[] = "json/arena/wave_groups.json";
constexpr char kArenaSceneName[] = "Arena";
constexpr char kTitleSceneName[] = "Title";
constexpr const char* kWaveLabels[] = { "第一波", "第二波", "第三波", "第四波", "第五波" };
constexpr KCE::Vector4 kPauseColor = { 0.35f, 0.95f, 1.0f, 1.0f };
constexpr KCE::Vector4 kClearColor = { 1.0f, 0.82f, 0.35f, 1.0f };
constexpr KCE::Vector4 kDefeatColor = { 1.0f, 0.35f, 0.4f, 1.0f };
// 結果が出た直後の連打で飛ばさないための秒
constexpr float kResultInputDelaySec = 0.8f;
constexpr int kSecondsPerMinute = 60;
// N キーで一度に出す数
constexpr int kBurstSoldierCount = 3;
// プレイヤーのノックバックの減り方（敵と同じ。床が無く滑りすぎるため）
constexpr float kPlayerAirResistance = 0.92f;

// 的（仮のキューブ）。プレイヤーの前方に置く。足元が y=0
constexpr Vector3 kTargetScale = { 0.7f, 0.9f, 0.7f };
constexpr Vector3 kTargetStartPosition = { 0.0f, kTargetScale.y, 6.0f };
constexpr Vector4 kTargetColor = { 0.9f, 0.25f, 0.2f, 1.0f };
// 的のノックバックの減り方（1フレームあたりの速度の残り率）。床との当たりが無く空中扱いなので、既定の 0.98 だと滑りすぎる
constexpr float kTargetAirResistance = 0.92f;

// 回避・ジャスト回避の調整値と演出の置き場（application/Resources からの相対）
constexpr char kDodgePath[] = "json/arena/dodge.json";
constexpr char kJustDodgeHitPath[] = "json/arena/hit/just_dodge.json";
// 回避中（無敵の間）のプレイヤーの色と、体の伸び。前へ細長く伸びる
constexpr Vector4 kPlayerDodgeColor = { 0.4f, 2.0f, 3.0f, 1.0f };
constexpr Vector3 kDodgeScaleRatio = { 0.7f, 0.8f, 1.6f };
// 残像。通った跡に細い光の筋を引き、寿命のあいだに細く薄くなって消える
constexpr float kGhostIntervalSec = 0.035f;
constexpr float kGhostLifeSec = 0.28f;
constexpr float kGhostAlpha = 0.8f;
constexpr Vector4 kGhostColor = { 0.3f, 1.6f, 2.4f, 1.0f };
constexpr Vector3 kGhostHiddenPosition = { 0.0f, -100.0f, 0.0f };
// これより間が空いたら、前の筋とはつながない
constexpr float kGhostBreakSec = 0.1f;
// これより短い移動では筋を引かない（m）
constexpr float kGhostMinLength = 0.05f;
/** @brief 1本の筋の通り道。体の中心から右への距離、足元からの高さ、太さの半分（m） */
struct GhostStreak
{
	float side;
	float height;
	float halfWidth;
};
constexpr GhostStreak kGhostStreaks[] = {
	{ 0.05f, 1.35f, 0.018f },
	{ -0.30f, 1.10f, 0.026f },
	{ 0.32f, 0.85f, 0.022f },
	{ -0.18f, 0.55f, 0.016f },
	{ 0.16f, 0.25f, 0.024f },
};
// ジャスト回避の演出。成立の輪（広がって消える）と、反撃の窓の輪（残りの割合ぶんの弧）
constexpr float kBurstRingSec = 0.45f;
constexpr float kBurstRingStartRadius = 0.8f;
constexpr float kBurstRingGrow = 4.0f;
constexpr float kCounterRingRadius = 1.4f;
constexpr float kRingHeight = 0.05f;
constexpr int kRingSegments = 32;
constexpr Vector4 kBurstRingColor = { 0.5f, 3.0f, 4.0f, 1.0f };
constexpr Vector4 kCounterRingColor = { 4.0f, 3.0f, 0.6f, 1.0f };
// 反撃の窓の間、プレイヤーの攻撃のヒット演出の強さに足す分
constexpr float kCounterIntensityBonus = 0.3f;
// ジャスト回避の窓の可視化。窓は開いているが遠い / 窓の中で近いが無敵ではない / 無敵が重なっている（成立）
constexpr Vector4 kWindowFarColor = { 2.0f, 1.2f, 0.3f, 1.0f };
constexpr Vector4 kWindowNearColor = { 0.4f, 3.0f, 0.6f, 1.0f };
constexpr Vector4 kWindowReadyColor = { 0.5f, 3.0f, 4.0f, 1.0f };
// 成立を表示する秒数と、反撃の表示の大きさ（ImGui のフォント px）
constexpr float kHudShowSec = 0.9f;
// パリィの調整値と演出の置き場（application/Resources からの相対）
constexpr char kParryPath[] = "json/arena/parry.json";
constexpr char kParryEasyPath[] = "json/arena/parry_easy.json";
constexpr char kParryHitPath[] = "json/arena/hit/parry.json";
constexpr char kParryEarlyHitPath[] = "json/arena/hit/parry_early.json";
// 負けの演出。膝をつく光を出す秒、光の大きさ、お供が駆け寄る速さ（m/s）と自機の横に空ける距離（m）
constexpr float kDefeatKneelSec = 0.85f;
constexpr float kDefeatBurstSize = 1.3f;
constexpr float kDefeatCompanionSpeed = 4.0f;
constexpr float kDefeatCompanionGap = 2.0f;
// 倒れる所を見るカメラ: 寄る秒、自機からの後ろと上の距離（m）
constexpr float kDefeatCameraSec = 0.9f;
constexpr float kDefeatCameraBack = 2.8f;
constexpr float kDefeatCameraHeight = 4.4f;
// 倒れる時に空ける間: 敵との距離、ボスとの距離（m）、下がる速さ（m/s）
constexpr float kDefeatEnemyRoom = 3.2f;
constexpr float kDefeatBossRoom = 4.0f;
constexpr float kDefeatRetreatSpeed = 9.0f;
// ボスを向こう側に置く時に、カメラを回す上限（ラジアン）
constexpr float kDefeatOrbit = 1.1f;
// 被弾の後に空ける間: 続ける秒、敵との距離（m）、下がる速さ（m/s）。体の動きが敵に埋もれないようにする
constexpr float kHurtRoomSec = 0.22f;
constexpr float kHurtRoom = 2.1f;
constexpr float kHurtRoomSpeed = 8.0f;
// 被弾の光は控えめにして、体の動きを見せる
constexpr float kHurtFxRatio = 0.45f;
constexpr char kAttackCuePath[] = "json/arena/attack_cue.json";
// 戦闘中の床の線の明るさ。攻撃の範囲と混ざらないように下げる
constexpr float kFightLineBrightness = 0.3f;
// ステージ1のフィールドの調整値（ステージ2、3は JSON を差し替える）
// 構え（受け止める姿勢）。低く横に広がる。HDR の白青で光る
constexpr Vector4 kPlayerParryColor = { 2.2f, 2.6f, 3.2f, 1.0f };
constexpr Vector3 kParryScaleRatio = { 1.3f, 0.75f, 0.9f };
// 外したときの後隙の色。くすんだ色にして「隙だらけ」と分かるようにする
constexpr Vector4 kPlayerWhiffColor = { 0.35f, 0.35f, 0.5f, 1.0f };
// 構えの輪（足元。残りの割合ぶんの弧）と、成立の輪（広がって消える）
constexpr float kParryRingRadius = 1.1f;
constexpr float kParryBurstSec = 0.35f;
constexpr float kParryBurstStartRadius = 0.6f;
constexpr float kParryBurstGrow = 3.0f;
constexpr Vector4 kParryStanceRingColor = { 1.6f, 2.2f, 3.2f, 1.0f };
constexpr Vector4 kParryBurstRingColor = { 4.0f, 3.6f, 2.4f, 1.0f };
// パリィの窓の可視化。窓は開いているが遠い / 窓の中で近いが構えていない / 構えが重なっている（成立）
constexpr Vector4 kParryWindowFarColor = { 1.4f, 0.6f, 1.8f, 1.0f };
constexpr Vector4 kParryWindowNearColor = { 3.0f, 2.6f, 0.5f, 1.0f };
constexpr Vector4 kParryWindowReadyColor = { 3.5f, 3.5f, 3.5f, 1.0f };
// お供の調整値と演出の置き場（application/Resources からの相対）
constexpr char kCompanionPath[] = "json/arena/companion.json";
constexpr char kCompanionHitPath[] = "json/arena/hit/companion.json";
// お供がアリーナの壁から離れる余白（m）
constexpr float kCompanionWallMargin = 0.5f;
// 支援スキルの表示（画面の下寄り。高さの割合）と大きさ（ImGui のフォント px）
constexpr float kHudAssistY = 0.88f;
constexpr float kHudAssistFontSize = 24.0f;
// 突進型のスポーン位置（プレイヤーからの距離。遠くから突進してくる）
constexpr float kRusherSpawnRadius = 12.0f * kArenaScale;
// 突進型の HP バーの色
constexpr Vector4 kRusherHpColor = { 1.4f, 0.5f, 0.2f, 1.0f };
// 射撃型のスポーン位置（プレイヤーからの距離）と HP バーの色
constexpr float kShooterSpawnRadius = 10.0f * kArenaScale;
constexpr Vector4 kShooterHpColor = { 0.6f, 1.4f, 0.3f, 1.0f };
// プレイヤーの「当てた」記録の番号。ノイズ兵・突進型・射撃型の枠のあとに、ボスを1つ続ける
constexpr size_t kShooterHitIndex = NoiseSoldierField::kMaxSoldiers + RushEnemyField::kMaxRushers;
constexpr size_t kBossHitIndex = kShooterHitIndex + ShooterEnemyField::kMaxShooters;

// 薙ぎ払いを出せる合図の輪（足元）
constexpr float kSweepReadyRadius = 1.25f;
constexpr Vector4 kSweepReadyColor = { 0.4f, 2.2f, 3.2f, 1.0f };
// 薙ぎ払いの斬り跡。体のまわりを1周する帯を、同心の弧で塗る
constexpr int kSweepLanes = 44;
// 帯の外側。判定の半径に、当たる敵の体の厚みを足したくらいまで広げる
constexpr float kSweepOuterRatio = 1.25f;
constexpr int kSweepSegments = 28;
constexpr float kSweepInnerRatio = 0.45f;
constexpr float kSweepTailRadians = 4.2f;
// 斬り跡の出始めの長さ（1周に対する割合）。当たった瞬間のヒットストップで、軌跡が見えるようにする
constexpr float kSweepStartRatio = 0.6f;
constexpr float kSweepHeight = 0.95f;
constexpr float kSweepTilt = 0.18f;
constexpr Vector4 kSlashDeepColor = { 0.15f, 0.5f, 2.0f, 1.0f };
constexpr Vector4 kSlashEdgeColor = { 4.0f, 5.5f, 6.0f, 1.0f };
// 反撃の1発目で、敵がこれより遠ければ突きで追う（m）
constexpr float kCounterChaseMeters = 2.6f;
// 突きの跡。後ろへ伸びる線の束
constexpr int kThrustLines = 22;
constexpr float kThrustSpread = 0.51f;
constexpr float kThrustHeight = 1.0f;
// 後隙のうち、斬り跡が消えきるまでの割合
constexpr float kSlashFadeRatio = 0.55f;
// 斬った向きの線を出す高さの上限（m）。背の高いボスでも、剣の届く所に出す
constexpr float kMaxSlashMarkHeight = 2.0f;
// 斬り跡を出す深さ（体の半径に対する比）。小さいほど敵の中心寄りで、自機に重ならない
constexpr float kSlashMarkDepth = 0.6f;
// のけぞる向きに混ぜる、押した向きの割合（刃の向きを 1 とする）
constexpr float kRecoilPushRatio = 0.8f;
// ボスののけぞりの上限。大きく動かさず、反応は斬り跡と光で見せる
constexpr float kBossMaxRecoil = 0.9f;

/**
 * @brief XZ 平面で、点から線分までの距離。
 */
float DistanceToSegmentXZ(const Vector3& p, const Vector3& a, const Vector3& b)
{
	const float abx = b.x - a.x;
	const float abz = b.z - a.z;
	const float lengthSq = abx * abx + abz * abz;
	float t = 0.0f;
	if (lengthSq > 1e-6f)
	{
		t = std::clamp(((p.x - a.x) * abx + (p.z - a.z) * abz) / lengthSq, 0.0f, 1.0f);
	}
	const float dx = p.x - (a.x + abx * t);
	const float dz = p.z - (a.z + abz * t);
	return std::sqrt(dx * dx + dz * dz);
}

/**
 * @brief 地面（XZ 平面）に円（または弧）を線で描く。
 * @param arcRatio 0〜1。1 で一周、0.5 で半周（0 度から回る）
 */
void DrawCircleXZ(const Vector3& center, float radius, const Vector4& color, float arcRatio = 1.0f)
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float step = kTwoPi / static_cast<float>(kRingSegments);
	const int count = static_cast<int>(std::ceil(static_cast<float>(kRingSegments) * std::clamp(arcRatio, 0.0f, 1.0f)));
	for (int i = 0; i < count; ++i)
	{
		const float a0 = step * static_cast<float>(i);
		const float a1 = (std::min)(step * static_cast<float>(i + 1), kTwoPi * arcRatio);
		lines->DrawLine({ center.x + std::cos(a0) * radius, center.y, center.z + std::sin(a0) * radius },
			{ center.x + std::cos(a1) * radius, center.y, center.z + std::sin(a1) * radius }, color);
	}
}

/**
 * @brief 値を目標へ、最大 maxDelta だけ近づける。
 */
float MoveToward(float current, float target, float maxDelta)
{
	if (std::fabs(target - current) <= maxDelta)
	{
		return target;
	}
	return current + (target > current ? maxDelta : -maxDelta);
}

/**
 * @brief 角度（ラジアン）の差を -π〜π に丸める。
 */
float WrapAngle(float angle)
{
	while (angle > std::numbers::pi_v<float>) { angle -= kTwoPi; }
	while (angle < -std::numbers::pi_v<float>) { angle += kTwoPi; }
	return angle;
}
} // namespace

// 旧 ImGui の支援表示を出すか。新しい HUD（GameHud）に置き換えたので既定は出さない
constexpr bool kUseLegacyAssistHud = false;
// お供を呼ぶ合図を寄せる、ボスの体の高さ（m）
constexpr float kBossHudHeight = 1.8f;

void ArenaScene::Initialize()
{
	// 準備のどこが重いかをプロファイラで見られるようにする。段が変わるたびに付け替える
	std::optional<KCE::CpuScope> stage;
	stage.emplace(KCE::ScopeName("Arena:ステージ"));
	// 絵を出しながら準備するので、入れ物は最初に作る
	passage_.Initialize(sceneManager_);
	if (passage_.IsArriving())
	{
		LoadPump::Begin(passage_);
	}

	// 調整値を読む（無ければ既定値のまま）
	moveTuning_.Load(kMoveTuningPath);
	cameraTuning_.Load(kCameraTuningPath);
	for (size_t i = 0; i < shakeProfiles_.size(); ++i)
	{
		KCE::LoadShakeProfile(KCE::PathManager::ResolveApplicationResource(kShakePaths[i]).string(), shakeProfiles_[i]);
	}

	auto* manager = KCE::GameObjectManager::GetInstance();
	manager->EnsureSharedResources(sceneManager_->GetObject3dCommon(), sceneManager_->GetLightManager());

	// 床
	KCE::GameObject* floor = manager->CreateGameObject("Arena_Floor");
	if (floor)
	{
		floor->SetPosition(kFloorPosition);
		floor->SetScale(kFloorScale);
		floor->SetColor(kFloorColor);
	}
	// ステージのフィールド（石畳・魔法陣・周囲の飾り・ライト・霧）
	LoadPump::Tick();
	stageField_.Initialize(manager, sceneManager_->GetLightManager(), floor, kArenaHalfSize, PlaySettings::GetStageFieldPath());
	LoadPump::Tick();
	// 欠けた空を描いた絵があるなら、板の乱れは重ねない
	corruption_.SetSkyPlatesEnabled(PlaySettings::GetStageSky() == nullptr);
	corruption_.Initialize(manager, sceneManager_->GetLightManager(), sceneManager_->GetPostProcessManager(), stageField_, kArenaHalfSize);
	LoadPump::Tick();
	swordLight_.Initialize(sceneManager_->GetLightManager());
	// 専用の空があるフィールドは、壊れた空と直った空に差し替える
	if (const PlaySettings::StageSky* sky = PlaySettings::GetStageSky())
	{
		sceneManager_->GetSkybox()->SetTexture(sky->broken);
		sceneManager_->GetSkybox()->SetBlendTexture(sky->filled);
		skyHolesFilled_ = false;
		stageField_.SetSkyFogScale(kPaintedSkyFogScale);
	}

	// プレイヤー
	stage.emplace(KCE::ScopeName("Arena:プレイヤー"));
	player_ = manager->CreateGameObject("Arena_Player");
	if (player_)
	{
		// ヒットストップで攻撃側だけ止められるように、プレイヤー専用の時計で動かす（子の鼻も従う）
		player_->SetClock(GameClockNames::kPlayer);
		player_->SetPosition(kPlayerStartPosition);
		player_->SetScale(kPlayerScale);
		player_->SetColor(kPlayerColor);

		// 重力は使わない（床との当たりは持たず、高さは固定）
		physics_ = player_->AddComponent<KCE::GameObjectComponent::PhysicsComponent>();
		if (physics_)
		{
			physics_->SetUseGravity(false);
			physics_->SetExternalAirResistance(kPlayerAirResistance);
		}
		playerStatus_ = player_->AddComponent<KCE::GameObjectComponent::StatusComponent>();

		KCE::GameObject* nose = manager->CreateChild(player_, "Nose");
		if (nose)
		{
			nose->SetPosition(kNoseLocalPosition);
			nose->SetScale(kNoseLocalScale);
			nose->SetColor(kNoseColor);
		}
		weapon_ = GameSettings::GetInstance().Get().weapon;
		playerModel_.Initialize(manager, player_, nose, kPlayerScale.y, kWeapons[static_cast<size_t>(weapon_)].modelPath);
	}

	// 的。Enemy の時計で動く。重力なし・ノックバックは PhysicsComponent の外部速度
	target_ = manager->CreateGameObject("Arena_Target");
	if (target_)
	{
		target_->SetClock(GameClockNames::kEnemy);
		target_->SetScale(kTargetScale);
		target_->SetColor(kTargetColor);
		targetPhysics_ = target_->AddComponent<KCE::GameObjectComponent::PhysicsComponent>();
		if (targetPhysics_)
		{
			targetPhysics_->SetUseGravity(false);
			targetPhysics_->SetExternalAirResistance(kTargetAirResistance);
		}
		ResetTarget();
	}

	// ヒット演出の調整値を読む（無ければ既定値のまま）
	stage.emplace(KCE::ScopeName("Arena:演出の読み込み"));
	for (size_t i = 0; i < kHitProfileCount; ++i)
	{
		strcpy_s(hitPaths_[i].data(), kHitPathLength, kHitPaths[i]);
		LoadHitFeedbackProfile(kHitPaths[i], hitProfiles_[i]);
		PreloadHitEffects(hitProfiles_[i]);
	}

	// コンボと敵。調整値は JSON、敵・破片は固定枠を先に作って使い回す
	comboTuning_.Load(kWeapons[static_cast<size_t>(weapon_)].comboPath);
	combat_.SetTuning(&comboTuning_);
	combat_.Reset();
	if (playerStatus_)
	{
		playerStatus_->SetMaxHp(comboTuning_.playerMaxHp);
		playerStatus_->SetHp(comboTuning_.playerMaxHp);
	}
	stage.emplace(KCE::ScopeName("Arena:敵"));
	soldiers_.Initialize(manager, &hitPlayer_, kArenaHalfSize - kPlayerRadius);
	// 本編は進行が敵を出す。確認用は最初から何体か置く
	sandbox_ = PlaySettings::arenaSandbox;
	// 的は確認用。本編には置かない
	if (target_)
	{
		target_->SetVisible(sandbox_);
	}
	if (sandbox_)
	{
		SpawnSoldiers(kInitialSoldierCount);
	}
	LoadPump::Tick();
	stage.emplace(KCE::ScopeName("Arena:進行と演出"));
	flowTuning_.Load(kWavesPath);
	flowTuning_.LoadGroups(kWaveGroupsPath);
	flow_.Start(&flowTuning_);
	lessons_.Reset();
	defeat_.Reset();
	cinematics_.Initialize(sceneManager_);
	if (passage_.IsArriving())
	{
		cinematics_.DisableOpeningCover();
	}
	LoadPump::Tick();
	telegraph_.Initialize(sceneManager_->GetObject3dCommon(), sceneManager_);
	clearResultPending_ = false;
	LoadPump::Tick();
	entrance_.Initialize(sceneManager_->GetObject3dCommon(), sceneManager_->GetLightManager());
	entrance_.SetPostProcess(sceneManager_->GetPostProcessManager());
	bossDefeated_ = false;
	endingPending_ = false;
	endingPosePending_ = false;
	endingSec_ = -1.0f;
	boss_.SetHoldDebris(!sandbox_);
	if (!sandbox_)
	{
		LoadPump::Tick();
		stageField_.PrepareAwakening();
	}
	if (!sandbox_)
	{
		const bool quick = PlaySettings::quickEntrance;
		CinematicShot intro;
		intro.file = quick ? "arena_retry.json" : "arena_intro.json";
		intro.cut = true;
		cinematics_.Request(intro);
		entrance_.Start(kPlayerStartPosition, quick);
	}
	PlaySettings::quickEntrance = false;
	LoadPump::Tick();
	stage.emplace(KCE::ScopeName("Arena:残り"));
	resultScreen_.Initialize(sceneManager_);
	parryCount_ = 0;
	justDodgeCount_ = 0;
	damageTaken_ = 0;
	hitsTaken_ = 0;
	reachedLabel_ = "開始直後";
	playSec_ = 0.0f;
	menuKind_ = MenuKind::None;
	rushers_.Initialize(manager, &hitPlayer_, kArenaHalfSize - kPlayerRadius);
	// 近接ザコの振りかぶりをずらす
	soldiers_.SetPacer(&meleePacer_);
	rushers_.SetPacer(&meleePacer_);
	shooters_.Initialize(manager, &hitPlayer_, kArenaHalfSize - kPlayerRadius);
	separation_.Initialize();

	// 回避とジャスト回避。調整値と演出のプロファイルを読む（無ければ既定値のまま）
	dodgeTuning_.Load(kDodgePath);
	dodge_.SetTuning(&dodgeTuning_);
	dodge_.Reset();
	justDodge_.SetTuning(&dodgeTuning_);
	justDodge_.Reset();
	strcpy_s(justDodgePath_.data(), kJustDodgePathLength, kJustDodgeHitPath);
	LoadHitFeedbackProfile(kJustDodgeHitPath, justDodgeProfile_);

	// パリィ。調整値と演出のプロファイルを読む（無ければ既定値のまま）
	easyMode_ = GameSettings::GetInstance().Get().easyMode;
	usedEasyMode_ = easyMode_;
	parryTuning_.Load(easyMode_ ? kParryEasyPath : kParryPath);
	parry_.SetTuning(&parryTuning_);
	parry_.Reset();
	strcpy_s(parryPath_.data(), kParryPathLength, kParryHitPath);
	LoadHitFeedbackProfile(kParryHitPath, parryProfile_);
	LoadHitFeedbackProfile(kParryEarlyHitPath, parryEarlyProfile_);
	PreloadHitEffects(parryProfile_);
	PreloadHitEffects(parryEarlyProfile_);
	LoadPump::Tick();
	success_.Initialize(manager, &playerModel_);

	// スキル
	skillTuning_.Load("json/arena/skills.json");
	skills_.SetTuning(&skillTuning_);
	finalShow_.SetTuning(&skillTuning_);
	skills_.Reset();

	// お供。調整値と演出のプロファイルを読む（無ければ既定値のまま）
	LoadPump::Tick();
	companionTuning_.Load(kCompanionPath);
	strcpy_s(companionPath_.data(), kCompanionPathLength, kCompanionHitPath);
	LoadHitFeedbackProfile(kCompanionHitPath, companionProfile_);
	companion_.Initialize(manager, &companionTuning_, kArenaHalfSize - kCompanionWallMargin);
	// 入場の間は、見えない遠くで待たせる（まとう光が、出てくる前の床に残らないように）
	companion_.Reset(entrance_.IsActive() ? kCompanionWaitPosition : kPlayerStartPosition);

	// 残像の枠。Forward・ライト無しで HDR の色を出して、薄く（アルファ）して使う
	for (size_t i = 0; i < ghosts_.size(); ++i)
	{
		Ghost& g = ghosts_[i];
		g.object = manager->CreateGameObject("DodgeGhost_" + std::to_string(i));
		if (!g.object)
		{
			continue;
		}
		g.object->SetPosition(kGhostHiddenPosition);
		g.object->SetColor(kGhostColor);
		if (KCE::IRenderable3d* renderable = g.object->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetRenderQueue(KCE::RenderQueue::Transparent);
			renderable->SetEnableLighting(false);
		}
		g.object->SetVisible(false);
		g.object->SetUpdateEnabled(false);
	}

	// カメラを最初から追従位置に置く（初回に遠くから飛んでこないように）
	camera_ = sceneManager_->GetCameraManager()->GetPrimaryCamera();
	hitPlayer_.SetCamera(camera_);
	attackCue_.GetTuning().Load(kAttackCuePath);
	attackCue_.Initialize(player_->GetObject3dCommon());
	attackCue_.SetCamera(camera_);
	hitPlayer_.SetPostProcess(sceneManager_->GetPostProcessManager());
	LoadPump::Tick();
	boss_.Initialize(manager, &hitPlayer_, camera_, player_, kArenaHalfSize - kPlayerRadius);
	LoadPump::Tick();
	union_.Initialize(manager, player_->GetObject3dCommon(), sceneManager_->GetLightManager(), &boss_.GetTuning());
	LoadPump::Tick();
	attackFx_.Initialize(player_->GetObject3dCommon(), camera_, { &soldiers_, &rushers_, &shooters_, &boss_.GetBoss() });
	playerYaw_ = cameraTuning_.yawDegrees * kDegToRad;
	cameraController_.Initialize(cameraTuning_, kPlayerStartPosition, kArenaHalfSize);
	if (camera_)
	{
		UpdateFollowCamera(0.0f);
	}

	LoadPump::Tick();
	hud_.Initialize(GetSceneManager());
	LoadPump::Tick();
	menu_.Initialize(GetSceneManager());
	LoadPump::Tick();
	combatAudio_.Initialize({ &combat_, &dodge_, &soldiers_, &rushers_, &boss_, &companion_, &shooters_ }, true);

	// 攻撃エディタの編集対象をつなぐ（どれもこのシーンが持っているもの）
	attackEditor_.SetContext({ &comboTuning_, &boss_.GetAttackTable(), &soldiers_.GetTuning(), &rushers_.GetTuning(), &parryTuning_, &dodgeTuning_, &attackCue_ });

#ifdef USE_IMGUI
	KCE::DebugUIManager::GetInstance()->RegisterGameSection(this, "アリーナ", [this]() { this->DrawDebugImGui(); });
#endif
	LoadPump::End();
}

void ArenaScene::OnFinalize()
{
	// ImGui の登録は BaseScene のデストラクタが外す。ゲームオブジェクトは SceneManager が片付ける
	// 振動・スローを止める（フラッシュ対象はもう無いかもしれないので触らない）
	swordLight_.Finalize();
	corruption_.Finalize();
	stageField_.Finalize();
	sceneManager_->GetSkybox()->ResetTexture();
	cinematics_.Stop();
	attackFx_.Finalize();
	union_.Finalize();
	entrance_.Finalize();
	// 必殺の途中で抜けても、敵の時計が止まったままにならないように
	KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, 1.0f);
	finalShow_.Stop();
	skills_.Reset();
	combatAudio_.Finalize();
	// ポーズ中に抜けても、時計が止まったままにならないように（時計はシーンより長く生きる）
	menu_.Close();
	KCE::TimeManager::GetInstance().Resume(KCE::TimeManager::GetInstance().GameClock());
	hitPlayer_.Reset();
	hitPlayer_.SetCamera(nullptr);
	hitPlayer_.SetPostProcess(nullptr);
	// ボスの撃破演出のスローも戻す（時計はシーンより長く生きる）
	boss_.Finalize();
	// 敵の時計のスローを必ず戻す（時計はシーンより長く生きる）
	justDodge_.Reset();
	dodge_.Reset();
	parry_.Reset();
	companion_.Finalize();
	success_.Finalize();
	playerModel_.Finalize();
	ghosts_ = {};
	nextGhost_ = 0;
	soldiers_.Finalize();
	rushers_.Finalize();
	shooters_.Finalize();
	combat_.Reset();
	playerStatus_ = nullptr;
	targetPhysics_ = nullptr;
	target_ = nullptr;
	physics_ = nullptr;
	player_ = nullptr;
	camera_ = nullptr;

	// 出ていく途中なら、絵を動かしながら片付ける
	if (passage_.IsGone())
	{
		LoadPump::Begin(passage_);
		LoadPump::ReleaseSceneObjects();
		LoadPump::End();
	}
}

void ArenaScene::CommonUpdate()
{
	if (!player_ || !physics_)
	{
		return;
	}
	passage_.Update(KCE::RealClock().GetDeltaTime());
	// 出ていく絵の間は、何も進めない
	if (passage_.IsLeaving())
	{
		return;
	}
	if (UpdateMenu())
	{
		return;
	}
	ApplyDifficulty();
	// 設定で武器を持ち替えた
	if (GameSettings::GetInstance().Get().weapon != weapon_)
	{
		ApplyWeapon();
	}
	// ボスの登場の間は、戦闘と操作を止める
	if (boss_.IsIntroPlaying())
	{
		UpdateBossIntro();
		return;
	}
	// 負けが決まったら、戦闘と操作は止めて、倒れる所だけ進める
	if (defeat_.IsActive())
	{
		UpdateDefeat();
		return;
	}
	const float dt = player_->GetDeltaTime();
	cinematics_.Update();
	if (!sandbox_)
	{
		UpdateFlow(dt);
	}
	// 合体攻撃で斬っている間は、自機をそちらが動かす
	// クリア演出の間は操作を受け付けない（動くと、演出のカメラから自機が外れる）
	if (!union_.IsLocking() && endingSec_ < 0.0f)
	{
		UpdatePlayerSkills(dt);
		// スキル中は、ほかの操作を受け付けない
		if (!skills_.IsBusy())
		{
			UpdatePlayerDodge(dt);
			UpdatePlayerParry(dt);
			UpdatePlayerCombat(dt);
		}
		UpdatePlayerMove(dt);
	}
	UpdateFollowCamera(dt);
	if (endingSec_ >= 0.0f)
	{
		UpdateEnding(dt);
		// 演出のカメラの目の前を、粒が塞がないように
		stageField_.SetViewPosition(sceneManager_->GetCameraManager()->GetActiveCamera()->GetTranslate());
	}
	UpdateWorldLook();
	// 数字キーや敵を出すキーは、確認用のアリーナだけ
	if (sandbox_)
	{
		UpdateShakeDebug();
		UpdateHitDebug();
		UpdateEnemyDebug();
	}
	UpdateGhosts(dt);
	soldiers_.Update(player_->GetPosition());
	rushers_.Update(player_->GetPosition());
	shooters_.Update(player_->GetPosition());
	boss_.Update(player_->GetPosition());
	// 当たりは各敵の更新で見終わっているので、そのあとで体を離す
	separation_.Begin();
	separation_.Add(soldiers_);
	separation_.Add(rushers_);
	separation_.Add(shooters_);
	separation_.Add(boss_);
	// クリア演出の間は、残った敵にも押させない
	if (endingSec_ < 0.0f)
	{
		separation_.Solve(player_, dodge_.IsBusy() || skills_.IsBusy() || union_.IsLocking(), kArenaHalfSize - kPlayerRadius, dt);
	}
	// 敵の攻撃が当たる前に、ジャスト回避を判定する（成立したら、その攻撃は無かったことになる）
	ProcessParry();
	ProcessJustDodge();
	ProcessPlayerAttackHits();
	ProcessEnemyAttackHits();
	// 体力が尽きた後は、跳ね返した弾やお供で敵を倒さない
	if (!defeat_.IsActive())
	{
		ProcessReflectedBolts();
	}
	if (hurtRoomSec_ > 0.0f && !defeat_.IsActive())
	{
		// ヒットストップ中は dt が 0 なので、止めが解けてから下がる
		hurtRoomSec_ -= dt;
		GiveEnemiesRoom(kHurtRoom, kHurtRoomSpeed * dt);
	}
	// パリィで崩れた攻撃を途切れさせるので、判定が全部済んでから見る
	attackFx_.Update(success_.GetHushSec());
	// 必殺で止まっている間は、お供も止める
	if (skills_.GetPhase() != PlayerSkills::Phase::Final && !defeat_.IsActive())
	{
		UpdateCompanion(dt);
	}
	UpdateUnion(KCE::RealClock().GetDeltaTime());
	UpdateEntrance();
	// ボスの撃破が始まったら、ジャスト回避のスローは止める（撃破演出が時計の倍率を持つ）
	if (boss_.ConsumeCinematicStart())
	{
		justDodge_.Reset();
		success_.Reset();
		union_.Stop();
	}
	ApplyPlayerPose();
	// スローと反撃の窓は実時間で進める
	justDodge_.Update();
	const float slowRange = (std::max)(1.0f - dodgeTuning_.enemySlowScale, kInputEpsilon);
	const Vector3 position = player_->GetPosition();
	success_.MarkEnemies(soldiers_, rushers_, &shooters_, &boss_);
	success_.MarkCompanion(companion_.GetPosition());
	success_.Update(KCE::RealClock().GetDeltaTime(), { position.x, position.y - kPlayerScale.y, position.z },
		justDodge_.IsSlowActive() ? (1.0f - justDodge_.GetEnemyScale()) / slowRange : 0.0f, IsCounterActive());
	// 撃破演出のスローは、ジャスト回避の更新のあとで倍率を上書きする
	boss_.UpdateRealTime();
	companion_.UpdateRealTime(KCE::RealClock().GetDeltaTime());
	parry_.UpdateRealTime(KCE::RealClock().GetDeltaTime());
	UpdateDefendAssist();
	// 必殺と合体攻撃の時間停止は、ほかのスローより後で掛ける
	if (skills_.GetPhase() == PlayerSkills::Phase::Final || union_.IsFreezing())
	{
		KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, 0.0f);
	}
	else if (finalShow_.IsReturning() && !boss_.IsCinematicPlaying())
	{
		// 画面が見えるようになるまで、敵はゆっくり動かす。ボスの見せ場が始まったら、時計はそちらに任せる
		const float back = finalShow_.GetReturn01();
		KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, skillTuning_.finalEnemySlow + (1.0f - skillTuning_.finalEnemySlow) * back * back);
	}
	// お供は引きのカメラの前に来るので、HUD と一緒に隠す
	if (finalShow_.IsHudHidden())
	{
		companion_.HideVisual();
	}
	// ボスの見せ場のスローは、いちばん後で上書きする
	boss_.ApplyCinematic();
	ApplyBossMood();
	// フラッシュの戻りは、色を決める処理（ApplyPlayerPose と敵の更新）より後ろで進める
	hitPlayer_.Update();
	// 人型はプレイヤーの大きさと色を写すので、どちらも決まった後に回す
	const Vector3 moveVelocity = physics_->GetMovementVelocity();
	if (endingSec_ >= 0.0f)
	{
		playerModel_.UpdateVictory(endingSec_);
	}
	else
	{
		playerModel_.SetHeavySwing(success_.IsCounterReady());
		playerModel_.Update(dt, combat_, dodge_, parry_, std::sqrt(moveVelocity.x * moveVelocity.x + moveVelocity.z * moveVelocity.z));
	}
	UpdateSwordLight();
	combatAudio_.Update(GetCueLead());
	UpdateHud();
}

void ArenaScene::UpdateBossIntro()
{
	// 必殺の戻りと重なっても、止めた絵が残らないように
	finalShow_.Stop();
	success_.Reset();
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	if (input->IsTriggered(KCE::GameAction::Primary) || input->IsTriggered(KCE::GameAction::Attack) || input->IsTriggered(KCE::GameAction::Dodge))
	{
		boss_.SkipIntro();
	}
	UpdateFollowCamera(0.0f);
	ApplyBossMood();
	const bool fighting = soldiers_.GetAliveCount() + rushers_.GetAliveCount() + shooters_.GetAliveCount() > 0 || boss_.GetBoss().IsAlive();
	stageField_.SetLineBrightness(fighting ? kFightLineBrightness : 1.0f);
	UpdateWorldLook();
	// 時計は止まっているので、向きと見た目だけが整う
	boss_.Update(player_->GetPosition());
	boss_.UpdateRealTime();
	boss_.ApplyCinematic();
	hitPlayer_.Update();
	UpdateHud();
}

void ArenaScene::ApplyBossMood()
{
	if (camera_)
	{
		stageField_.SetViewPosition(camera_->GetTranslate());
	}
	const BossShowcase& showcase = boss_.GetShowcase();
	Vector3 lightTint = showcase.GetTuning().moodLightTint;
	Vector3 fogColor = showcase.GetTuning().moodFogColor;
	corruption_.ApplyPhase2(showcase.GetMoodWeight(), lightTint, fogColor);
	stageField_.SetMood(lightTint, fogColor, showcase.GetMoodWeight());
}

void ArenaScene::UpdateWorldLook()
{
	const float realDt = KCE::RealClock().GetDeltaTime();
	// 暗い中で敵を見失わないように、いる敵を照らしてもらう
	constexpr float kBossLightSize = 2.0f;
	std::array<LitEnemy, NoiseSoldierField::kMaxSoldiers + RushEnemyField::kMaxRushers + ShooterEnemyField::kMaxShooters + 1> enemies;
	size_t count = 0;
	if (boss_.GetBoss().IsAlive())
	{
		enemies[count++] = { boss_.GetBoss().GetPosition(), kBossLightSize };
	}
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		if (soldiers_.GetSoldier(i).IsAlive())
		{
			enemies[count++] = { soldiers_.GetSoldier(i).GetPosition() };
		}
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		if (rushers_.GetRusher(i).IsAlive())
		{
			enemies[count++] = { rushers_.GetRusher(i).GetPosition() };
		}
	}
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		if (shooters_.GetShooter(i).IsAlive())
		{
			enemies[count++] = { shooters_.GetShooter(i).GetPosition() };
		}
	}
	corruption_.SetEnemies(enemies.data(), count);
	stageField_.SetGrade(corruption_.GetGrade());
	stageField_.Update(player_->GetPosition(), realDt);
	corruption_.Update(player_->GetPosition(), realDt);
	UpdateSky();
}

void ArenaScene::UpdateSky()
{
	KCE::Skybox* skybox = sceneManager_->GetSkybox();
	const float restored = 1.0f - corruption_.GetAmount();
	const PlaySettings::StageSky* sky = PlaySettings::GetStageSky();
	if (!sky)
	{
		skybox->SetBlend(restored);
		return;
	}
	// 先に欠けを埋めてから色を直す。一度に混ぜると、欠けの紫の縁が薄い四角になって残る
	const bool filled = restored >= kSkyHoleFillRatio;
	if (filled != skyHolesFilled_)
	{
		skyHolesFilled_ = filled;
		skybox->SetTexture(filled ? sky->filled : sky->broken);
		skybox->SetBlendTexture(filled ? sky->restored : sky->filled);
	}
	skybox->SetBlend(filled ? (restored - kSkyHoleFillRatio) / (1.0f - kSkyHoleFillRatio) : restored / kSkyHoleFillRatio);
}

void ArenaScene::UpdateSwordLight()
{
	// 剣の先寄りに光を置く
	constexpr float kBladeRatio = 0.7f;
	// 軌跡のデータが無い人型のときの、体の前の位置
	constexpr float kFallbackForward = 1.0f;
	SwordLightInput input;
	input.swinging = combat_.IsHitActive();
	input.move = combat_.GetMoveIndex();
	const unsigned int hitMask = combat_.GetHitMask();
	input.hit = (hitMask & ~lastHitMask_) != 0;
	lastHitMask_ = hitMask;
	if (!playerModel_.GetSwordPoint(kBladeRatio, input.position))
	{
		input.position = player_->GetPosition() + combat_.GetDirection() * kFallbackForward;
	}
	input.strength = corruption_.GetAmount();
	swordLight_.Update(input, KCE::RealClock().GetDeltaTime());
}

void ArenaScene::ApplyDifficulty()
{
	const bool easy = GameSettings::GetInstance().Get().easyMode;
	if (easy == easyMode_)
	{
		return;
	}
	easyMode_ = easy;
	usedEasyMode_ = usedEasyMode_ || easy;
	parryTuning_.Load(easyMode_ ? kParryEasyPath : kParryPath);
}

bool ArenaScene::UpdateMenu()
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	if (menuKind_ == MenuKind::None)
	{
		if (!input->IsTriggered(KCE::GameAction::Pause))
		{
			return false;
		}
		OpenPause();
		return true;
	}

	if (menuKind_ == MenuKind::Result)
	{
		const int choice = resultScreen_.Update();
		if (choice >= 0)
		{
			PlaySettings::quickEntrance = choice == 0;
			passage_.Leave(choice == 0 ? kArenaSceneName : kTitleSceneName);
		}
		return true;
	}

	const int decided = menu_.Update();
	const bool closeByPause = menuKind_ == MenuKind::Pause && input->IsTriggered(KCE::GameAction::Pause);
	if (menuKind_ == MenuKind::Pause && (decided == 0 || closeByPause))
	{
		menu_.Close();
		menuKind_ = MenuKind::None;
		KCE::TimeManager::GetInstance().Resume(KCE::TimeManager::GetInstance().GameClock());
	}
	else if (decided >= 0)
	{
		// ポーズは 1: やり直す / 2: タイトル
		const int retry = 1;
		PlaySettings::quickEntrance = decided == retry;
		passage_.Leave(decided == retry ? kArenaSceneName : kTitleSceneName);
	}
	return true;
}

void ArenaScene::OpenPause()
{
	menuKind_ = MenuKind::Pause;
	menu_.Open("ポーズ", { "つづける", "やり直す", "タイトルへ" }, kPauseColor);
	menu_.ShowControls();
	menu_.ShowSettings();
	KCE::TimeManager::GetInstance().Pause(KCE::TimeManager::GetInstance().GameClock());
	KCE::GameInput::GetInstance()->StopVibration();
}

void ArenaScene::OpenResult(bool cleared)
{
	menuKind_ = MenuKind::Result;
	success_.Reset();
	resultScreen_.Open({ cleared, playSec_, parryCount_, justDodgeCount_, damageTaken_, hitsTaken_, usedEasyMode_, reachedLabel_, lastHitRed_ });
	KCE::TimeManager::GetInstance().Pause(KCE::TimeManager::GetInstance().GameClock());
	KCE::GameInput::GetInstance()->StopVibration();
}

void ArenaScene::UpdateEntrance()
{
	const bool wasActive = entrance_.IsActive();
	// スキップは、カメラが戻り始めた時点で終わりとみなす
	const bool playing = cinematics_.IsBusy() && KCE::CutsceneManager::GetInstance()->GetState() != KCE::CutsceneManager::State::BlendingOut;
	entrance_.Update(playing, KCE::RealClock().GetDeltaTime());
	if (!wasActive)
	{
		return;
	}
	player_->SetPosition(entrance_.GetPlayerPosition());
	// 入った瞬間に移動を押していても、向きがずれないように
	playerYaw_ = cameraController_.GetYawRadians(cameraTuning_);
	player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	if (entrance_.HoldsCompanion())
	{
		companion_.SetPosition(entrance_.GetCompanionPosition());
	}
	if (entrance_.ConsumeLeap())
	{
		playerModel_.PlayLeap(entrance_.GetLeapSec());
		SoundBoard::GetInstance().Play(SoundNames::kDodge);
	}
}

void ArenaScene::UpdateFlow(float dt)
{
	// 演出の間は、進行も経過時間も止める
	if (endingPosePending_)
	{
		// カメラが切り替わるのは次のフレーム。それまで並べ直さない（前のカメラに一瞬映ってしまう）
		PoseEnding();
	}
	if (cinematics_.IsBusy())
	{
		return;
	}
	if (clearResultPending_)
	{
		clearResultPending_ = false;
		// 飛ばされても、世界は動きだした後の姿にしておく
		UpdateEnding((std::max)(0.0f, ClearShow::kEndSec - endingSec_));
		UpdateWorldLook();
		OpenResult(true);
		return;
	}
	if (endingPending_)
	{
		// 撃破の画が見せ終わるまで待つ。カメラが戻り始めたら画を切り替える
		if (KCE::CutsceneManager::GetInstance()->GetState() != KCE::CutsceneManager::State::Playing)
		{
			StartEnding();
		}
		return;
	}
	// ヒットストップやスローの影響を受けない時間で測る
	playSec_ += KCE::RealClock().GetDeltaTime();
	const bool down = playerStatus_ && playerStatus_->GetHp() <= 0;
	const size_t alive = soldiers_.GetAliveCount() + rushers_.GetAliveCount() + shooters_.GetAliveCount();
	const ArenaFlowEvent event = flow_.Update(dt, alive, down, boss_.GetBoss().IsDefeated());
	const int coming = flow_.GetComingGroup();
	if (coming >= 0 && !telegraph_.IsPlanned())
	{
		PlanWave(flowTuning_.groups[static_cast<size_t>(coming)]);
	}
	telegraph_.Update(dt, camera_);
	switch (event.type)
	{
	case ArenaFlowEvent::Type::SpawnWave:
		soldiers_.SetShieldEvery(0);
		SpawnSoldiers(event.wave->soldiers);
		soldiers_.SetShieldEvery(1);
		SpawnSoldiers(event.wave->shields);
		soldiers_.SetShieldEvery(0);
		for (int i = 0; i < event.wave->rushers; ++i)
		{
			SpawnRusher();
		}
		for (int i = 0; i < event.wave->shooters; ++i)
		{
			SpawnShooter();
		}
		reachedLabel_ = kWaveLabels[(std::min)(static_cast<size_t>(event.number - 1), std::size(kWaveLabels) - 1)];
		if (event.firstOfWave)
		{
			hud_.ShowCallout(reachedLabel_);
		}
		// その組で覚えることは上に大きく出す。ウェーブ最初の組の分は、前のウェーブを倒した時に出し終えている
		if (!event.firstOfWave && !event.wave->tip.empty())
		{
			hud_.ShowCallout(event.wave->tip.c_str());
		}
		// 次の組やウェーブが来る時に少し戻す。最初の組は満タンなので何もしない
		if (playerStatus_)
		{
			const int heal = event.firstOfWave ? flowTuning_.healBetweenWaves : flowTuning_.healBetweenGroups;
			playerStatus_->SetHp((std::min)(playerStatus_->GetHp() + heal, playerStatus_->GetMaxHp()));
		}
		break;
	case ArenaFlowEvent::Type::SpawnBoss:
		reachedLabel_ = "ボス";
		boss_.Spawn(player_->GetPosition());
		break;
	case ArenaFlowEvent::Type::WaveCleared:
		companion_.PlayEmote(CompanionEmote::Victory);
		success_.QuitCyber();
		// 敵の予告と重ならないように、次のウェーブで覚えることは敵が出る前に見せる
		if (coming >= 0 && !flowTuning_.groups[static_cast<size_t>(coming)].tip.empty())
		{
			hud_.ShowCallout(flowTuning_.groups[static_cast<size_t>(coming)].tip.c_str());
		}
		// 次が最後のウェーブなら、ボスが近いと伝える。操作は止めずに、台詞だけ流す
		telegraph_.Say(event.number + 1 >= static_cast<int>(ArenaFlowTuning::kWaveCount) ? "次で最後の群れだ。元のバグは、もう近い。" : "まだいる。元のバグは、この奥だ。");
		break;
	case ArenaFlowEvent::Type::Cleared:
		endingPending_ = true;
		break;
	case ArenaFlowEvent::Type::Defeated:
		telegraph_.Clear();
		OpenResult(false);
		break;
	case ArenaFlowEvent::Type::None:
		break;
	}
}

void ArenaScene::StartDefeat()
{
	if (defeat_.IsActive())
	{
		return;
	}
	defeat_.Start();
	justDodge_.Reset();
	success_.Reset();
	union_.Stop();
	finalShow_.Stop();
	telegraph_.Clear();
	defendCue_ = DefendCue::None;
	assistSlowing_ = false;
	KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, 0.0f);
	companion_.PlayEmote(CompanionEmote::Surprise);
	combatAudio_.StartDefeat();

	// ボスが近ければ、自機の向こう側に来るようにカメラを回す（敵は下がるので、回すのはボスだけ）
	defeatOrbit_ = 0.0f;
	const float viewYaw = camera_ ? camera_->GetRotate().y : playerYaw_;
	const Vector3 position = player_->GetPosition();
	if (boss_.GetBoss().IsAlive())
	{
		const Vector3 to = boss_.GetBoss().GetPosition() - position;
		if (std::sqrt(to.x * to.x + to.z * to.z) < kDefeatBossRoom)
		{
			defeatOrbit_ = std::clamp(std::remainder(std::atan2(to.x, to.z) - viewYaw, kTwoPi), -kDefeatOrbit, kDefeatOrbit);
		}
	}
	const Vector3 companion = companion_.GetPosition();
	const float yaw = viewYaw + defeatOrbit_;
	defeatSide_ = (companion.x - position.x) * std::cos(yaw) - (companion.z - position.z) * std::sin(yaw) < 0.0f ? -1.0f : 1.0f;
}

void ArenaScene::GiveEnemiesRoom(float radius, float step)
{
	const Vector3 center = player_->GetPosition();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		soldiers_.GetSoldier(i).GiveRoom(center, radius, step);
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		rushers_.GetRusher(i).GiveRoom(center, radius, step);
	}
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		shooters_.GetShooter(i).GiveRoom(center, radius, step);
	}
}

void ArenaScene::UpdateDefeat()
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	const float realDt = KCE::RealClock().GetDeltaTime();
	const float before = defeat_.GetElapsed();
	const bool skip = input->IsTriggered(KCE::GameAction::Primary) || input->IsTriggered(KCE::GameAction::Attack) || input->IsTriggered(KCE::GameAction::Dodge);
	const bool done = defeat_.Update(realDt, flowTuning_.defeatDelaySec, skip);
	const float elapsed = defeat_.GetElapsed();
	// 相打ちで敵が全部倒れていたら、倒れる動きだけは最後まで見せる。生きている敵がいれば全部止める
	const bool allDown = soldiers_.GetAliveCount() + rushers_.GetAliveCount() + shooters_.GetAliveCount() == 0 && !boss_.GetBoss().IsAlive();
	KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, allDown && elapsed >= DefeatShow::kStopSec ? 1.0f : 0.0f);
	if (allDown)
	{
		soldiers_.Update(player_->GetPosition());
		rushers_.Update(player_->GetPosition());
		shooters_.Update(player_->GetPosition());
	}

	// 止めの間は押されたまま固まって、そのあと足を止める
	Vector3 position = player_->GetPosition();
	physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	if (elapsed >= DefeatShow::kStopSec)
	{
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
	// 近くの敵は後ろへ下がる。ボスは動かせないので、自機のほうが離れる
	if (elapsed >= DefeatShow::kStopSec)
	{
		GiveEnemiesRoom(kDefeatEnemyRoom, kDefeatRetreatSpeed * realDt);
		if (boss_.GetBoss().IsAlive())
		{
			const Vector3 boss = boss_.GetBoss().GetPosition();
			const Vector3 away = { position.x - boss.x, 0.0f, position.z - boss.z };
			const float distance = away.Length();
			if (distance < kDefeatBossRoom && distance > kInputEpsilon)
			{
				const float move = (std::min)(kDefeatRetreatSpeed * realDt, kDefeatBossRoom - distance) / distance;
				constexpr float kLimit = kArenaHalfSize - kPlayerRadius;
				position.x = std::clamp(position.x + away.x * move, -kLimit, kLimit);
				position.z = std::clamp(position.z + away.z * move, -kLimit, kLimit);
				player_->SetPosition(position);
			}
		}
	}
	// 信号が切れる光は、崩れ始めと、膝をつく所で出す
	const Vector3 chest = { position.x, position.y, position.z };
	if ((before < DefeatShow::kStopSec && elapsed >= DefeatShow::kStopSec) || (before < kDefeatKneelSec && elapsed >= kDefeatKneelSec))
	{
		hitPlayer_.Burst(chest, kDefeatBurstSize, CyberBurst::Tone::Hit);
	}
	// お供は駆け寄る。倒れた自機に重ならないように、画面で見て横に付く
	const Vector3 companion = companion_.GetPosition();
	const float viewYaw = camera_ ? camera_->GetRotate().y : playerYaw_;
	const float side = defeatSide_ * kDefeatCompanionGap;
	const Vector3 to = { position.x + std::cos(viewYaw) * side - companion.x, 0.0f, position.z - std::sin(viewYaw) * side - companion.z };
	const float distance = to.Length();
	if (elapsed >= DefeatShow::kStopSec && distance > kInputEpsilon)
	{
		const float step = (std::min)(kDefeatCompanionSpeed * realDt, distance);
		companion_.SetPosition(companion + to * (step / distance));
	}
	companion_.UpdateRealTime(realDt);

	UpdateFollowCamera(realDt);
	// 敵の体に隠れないように、倒れる自機へ寄って上から見下ろす
	if (camera_)
	{
		const float t = std::clamp((elapsed - DefeatShow::kStopSec) / kDefeatCameraSec, 0.0f, 1.0f);
		const float w = t * t * (3.0f - 2.0f * t);
		const Vector3 rotate = camera_->GetRotate();
		const Vector3 from = camera_->GetTranslate();
		const float yaw = rotate.y + defeatOrbit_ * w;
		const Vector3 to = { position.x - std::sin(yaw) * kDefeatCameraBack, position.y + kDefeatCameraHeight, position.z - std::cos(yaw) * kDefeatCameraBack };
		const float pitch = std::atan2(kDefeatCameraHeight, kDefeatCameraBack);
		camera_->SetTranslate(from + (to - from) * w);
		camera_->SetRotate({ rotate.x + (pitch - rotate.x) * w, yaw, rotate.z });
	}
	UpdateWorldLook();
	hitPlayer_.Update();
	// 止めの間は、当たった姿勢のまま
	if (elapsed >= DefeatShow::kStopSec)
	{
		playerModel_.PoseDefeat(elapsed - DefeatShow::kStopSec);
	}
	UpdateHud();
	if (done)
	{
		OpenResult(false);
	}
}

void ArenaScene::StartEnding()
{
	endingPending_ = false;
	clearResultPending_ = true;
	success_.Reset();

	// 撃破した場所で、カメラの向きを決める。カメラは clearShow_ が毎フレーム動かす
	const Vector3 position = player_->GetPosition();
	endingPosition_ = position;
	const float viewYaw = ClearShow::ChooseViewYaw(position);
	clearShow_.Start(position, viewYaw);
	CinematicShot shot;
	shot.file = "arena_clear.json";
	shot.useOrigin = true;
	shot.origin = { position.x, 0.0f, position.z };
	shot.yaw = viewYaw;
	shot.cut = true;
	shot.holdCamera = true;
	cinematics_.Request(shot);
	cinematics_.Update();
	endingYaw_ = viewYaw;
	endingPosePending_ = true;
	physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
}

void ArenaScene::PoseEnding()
{
	endingPosePending_ = false;
	endingSec_ = 0.0f;
	// 切り替わりを待つ間にも動けるので、カメラを決めた位置へ戻して、残っている勢いを消す
	const Vector3 position = endingPosition_;
	player_->SetPosition(position);
	physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	skills_.Reset();

	// 途中の動きは止めて、カメラのほうを向く
	combat_.Reset();
	dodge_.Reset();
	parry_.Reset();
	playerYaw_ = WrapAngle(clearShow_.GetPlayerYaw());
	player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	playerModel_.ResetScarf();
	companion_.StartEnding(position, playerYaw_);
	boss_.ArrangeDebris(position, endingYaw_);
	// 輪はお供を中心に広がる
	stageField_.StartAwakening(companion_.GetEndingPosition());
}

void ArenaScene::UpdateEnding(float dt)
{
	const float before = endingSec_;
	endingSec_ += dt;
	playerYaw_ = WrapAngle(clearShow_.GetPlayerYaw());
	player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	boss_.AbsorbDebris(companion_.GetEndingPosition(), ClearShow::GetAbsorb(endingSec_));
	companion_.SetEndingGlow(ClearShow::GetGlow(endingSec_));
	// 世界の直り具合はこの1つの値だけ。壊れた暗い見た目も、同じ値で薄れていく
	const float restored = ClearShow::GetRestore(endingSec_);
	corruption_.SetAmount((std::min)(corruption_.GetAmount(), 1.0f - restored));
	stageField_.SetGrade(corruption_.GetGrade());
	stageField_.SetRestoreProgress(restored);
	// 空も同じ値で、壊れた絵から直った絵へ
	UpdateSky();
	if (KCE::Camera* active = sceneManager_->GetCameraManager()->GetActiveCamera())
	{
		clearShow_.ApplyCamera(endingSec_, *active);
	}
	// 飛ばしたときは鳴かせない
	if (before < ClearShow::kReleaseSec && endingSec_ >= ClearShow::kReleaseSec && endingSec_ < ClearShow::kRestoredSec)
	{
		companion_.PlayEmote(CompanionEmote::Victory);
	}
}

void ArenaScene::UpdatePlayerMove(float dt)
{
	const float yaw = cameraController_.GetYawRadians(cameraTuning_);
	// カメラ基準の前と右（XZ 平面）
	const Vector3 forward = { std::sin(yaw), 0.0f, std::cos(yaw) };
	const Vector3 right = { std::cos(yaw), 0.0f, -std::sin(yaw) };

	const KCE::Vector2 input = KCE::GameInput::GetInstance()->GetMoveVector();
	const Vector3 wish = right * input.x + forward * input.y;
	const bool hasInput = std::sqrt(input.x * input.x + input.y * input.y) > kInputEpsilon;
	const Vector3 target = hasInput ? wish * moveTuning_.maxSpeed : Vector3{ 0.0f, 0.0f, 0.0f };

	Vector3 velocity = physics_->GetMovementVelocity();

	// 加速・減速。入力なしなら減速、あるなら加速（今の向きと逆に近いほど加速を強めて切り返しを効かせる）
	float rate = moveTuning_.deceleration;
	if (hasInput)
	{
		rate = moveTuning_.acceleration;
		const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
		if (speed > kStopSpeedEpsilon)
		{
			const float dot = (velocity.x * target.x + velocity.z * target.z) / (speed * moveTuning_.maxSpeed);
			if (dot < 0.0f)
			{
				rate *= moveTuning_.reverseAccelerationScale;
			}
		}
	}
	// 軸ごとではなく、速度ベクトルを目標へ直線で近づける（斜めで曲がらない）
	const float diffX = target.x - velocity.x;
	const float diffZ = target.z - velocity.z;
	const float diffLength = std::sqrt(diffX * diffX + diffZ * diffZ);
	const float step = rate * dt;
	if (diffLength <= step || diffLength <= 0.0f)
	{
		velocity.x = target.x;
		velocity.z = target.z;
	}
	else
	{
		velocity.x += diffX / diffLength * step;
		velocity.z += diffZ / diffLength * step;
	}
	velocity.y = 0.0f;

	// 攻撃中は入力で動けない。判定が出ている間だけ、コンボ側が決めた前進になる
	const bool attacking = combat_.IsBusy();
	if (attacking)
	{
		velocity = combat_.GetAdvanceVelocity();
	}
	// 回避中は、入力ではなく回避の速度で動く（後隙は 0）
	const bool dodging = dodge_.IsBusy();
	if (dodging)
	{
		velocity = dodge_.GetVelocity();
	}
	// 構えと、その後隙の間は動けない（ノックバックの外部速度は別なので、被弾すれば押される）
	const bool parrying = parry_.IsBusy();
	if (parrying)
	{
		velocity = { 0.0f, 0.0f, 0.0f };
	}

	const bool usingSkill = skills_.IsBusy();
	if (usingSkill)
	{
		velocity = skills_.GetDashVelocity();
	}

	// アリーナの外に出る分を削る。PhysicsComponent は後で pos += vel*dt するので、ここで先に絞る
	// ノックバック（外部速度）も位置を進めるので、その分を引いた範囲に収める
	if (dt > kMinDelta)
	{
		const Vector3 pos = player_->GetPosition();
		constexpr float kLimit = kArenaHalfSize - kPlayerRadius;
		const Vector3 external = physics_->GetExternalVelocity();
		velocity.x = std::clamp(velocity.x, (-kLimit - pos.x) / dt - external.x, (kLimit - pos.x) / dt - external.x);
		velocity.z = std::clamp(velocity.z, (-kLimit - pos.z) / dt - external.z, (kLimit - pos.z) / dt - external.z);
	}
	physics_->SetMovementVelocity(velocity);

	// 向き。動いているときだけ、進行方向へ回す
	const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
	if (!attacking && !dodging && !parrying && !usingSkill && speed > kStopSpeedEpsilon)
	{
		const float targetYaw = std::atan2(velocity.x, velocity.z);
		const float diff = WrapAngle(targetYaw - playerYaw_);
		const float maxTurn = moveTuning_.turnSpeedDegPerSec * kDegToRad * dt;
		playerYaw_ = WrapAngle(playerYaw_ + std::clamp(diff, -maxTurn, maxTurn));
		player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	}
}

void ArenaScene::UpdateFollowCamera(float dt)
{
	if (!camera_ || !player_)
	{
		return;
	}
	UpdateCameraFocus();
	cameraController_.ClearThreats();
	const auto threat = [&](const auto& enemy)
	{
		if (enemy.IsAlive())
		{
			cameraController_.AddThreat(enemy.GetPosition());
		}
	};
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		threat(soldiers_.GetSoldier(i));
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		threat(rushers_.GetRusher(i));
	}
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		threat(shooters_.GetShooter(i));
	}
	// 回転の入力は実時間、プレイヤーへの追従の遅れはゲームの dt（ヒットストップ中は 0）で進める
	cameraController_.Update(cameraTuning_, camera_, player_->GetPosition(), playerYaw_, dt, KCE::RealClock().GetDeltaTime(),
		KCE::GameInput::GetInstance()->GetMoveVector());
	success_.ApplyCamera(camera_);
	union_.ApplyCamera(camera_);
	finalShow_.ApplyCamera(camera_);
}

void ArenaScene::UpdateCameraFocus()
{
	if (boss_.CanBeHit())
	{
		cameraFocus_ = { true, boss_.GetBoss().GetPosition(), true };
		cameraController_.SetFocus(cameraFocus_);
		return;
	}
	Vector3 nearest;
	if (!FindNearestEnemy(nearest))
	{
		cameraFocus_ = {};
		cameraController_.SetFocus(cameraFocus_);
		return;
	}
	// 前に見ていた相手がまだいれば、はっきり近い敵が来るまで見続ける（左右に振れるのを防ぐ）
	Vector3 kept = nearest;
	if (cameraFocus_.active && !cameraFocus_.boss)
	{
		float bestSq = kFocusSameEnemyMeters * kFocusSameEnemyMeters;
		const auto consider = [&](bool alive, const Vector3& position)
		{
			const Vector3 d = position - cameraFocus_.position;
			const float distSq = d.x * d.x + d.z * d.z;
			if (alive && distSq < bestSq)
			{
				bestSq = distSq;
				kept = position;
			}
		};
		for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
		{
			consider(soldiers_.GetSoldier(i).IsAlive(), soldiers_.GetSoldier(i).GetPosition());
		}
		for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
		{
			consider(rushers_.GetRusher(i).IsAlive(), rushers_.GetRusher(i).GetPosition());
		}
		for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
		{
			consider(shooters_.GetShooter(i).IsAlive(), shooters_.GetShooter(i).GetPosition());
		}
	}
	const Vector3 p = player_->GetPosition();
	const bool switchTarget = (nearest - p).Length() + kFocusSwitchMeters < (kept - p).Length();
	cameraFocus_ = { true, switchTarget ? nearest : kept, false };
	cameraController_.SetFocus(cameraFocus_);
}

void ArenaScene::UpdateShakeDebug()
{
	const KCE::Input* input = KCE::Input::GetInstance();
	if (input->TriggerKey(DIK_1)) { TriggerShake(0); }
	if (input->TriggerKey(DIK_2)) { TriggerShake(1); }
	if (input->TriggerKey(DIK_3)) { TriggerShake(2); }
}

void ArenaScene::TriggerShake(size_t index)
{
	if (!camera_)
	{
		return;
	}
	// 押すたびに読み直す（JSON を編集して保存すれば、再起動なしで試せる）
	KCE::LoadShakeProfile(KCE::PathManager::ResolveApplicationResource(kShakePaths[index]).string(), shakeProfiles_[index]);
	camera_->StartShake(shakeProfiles_[index]);
}

void ArenaScene::UpdateHitDebug()
{
	const KCE::Input* input = KCE::Input::GetInstance();
	if (input->TriggerKey(DIK_4)) { TriggerHit(0); }
	if (input->TriggerKey(DIK_5)) { TriggerHit(1); }
	if (input->TriggerKey(DIK_6)) { TriggerHit(2); }
}

void ArenaScene::TriggerHit(size_t index)
{
	if (!player_ || !target_)
	{
		return;
	}
	// プレイヤーから的へ向かう向き（水平）。重なっていたらカメラの前方向
	Vector3 direction = target_->GetPosition() - player_->GetPosition();
	direction.y = 0.0f;
	const float length = std::sqrt(direction.x * direction.x + direction.z * direction.z);
	if (length > kInputEpsilon)
	{
		direction = { direction.x / length, 0.0f, direction.z / length };
	}
	else
	{
		const float yaw = cameraController_.GetYawRadians(cameraTuning_);
		direction = { std::sin(yaw), 0.0f, std::cos(yaw) };
	}

	HitContext context;
	context.attacker = player_;
	context.target = target_;
	context.direction = direction;
	context.intensity = hitIntensity_;
	hitPlayer_.Play(hitProfiles_[index], context);
}

void ArenaScene::ResetTarget()
{
	if (!target_)
	{
		return;
	}
	target_->SetPosition(kTargetStartPosition);
	if (targetPhysics_)
	{
		targetPhysics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
	}
}

void ArenaScene::UpdatePlayerCombat(float dt)
{
	// 移動入力をカメラ基準のワールド方向にする（UpdatePlayerMove と同じ）
	const float yaw = cameraController_.GetYawRadians(cameraTuning_);
	const Vector3 forward = { std::sin(yaw), 0.0f, std::cos(yaw) };
	const Vector3 right = { std::cos(yaw), 0.0f, -std::sin(yaw) };
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	const KCE::Vector2 move = input->GetMoveVector();
	const Vector3 wish = right * move.x + forward * move.y;

	// 回避の間は、突きの受付を開け続ける。吹き飛ばした敵にも、反撃の1発目で踏み込めるようにする
	Vector3 nearest;
	const bool chases = success_.IsCounterReady() && FindNearestEnemy(nearest) && (nearest - player_->GetPosition()).Length() > kCounterChaseMeters;
	if (dodge_.IsBusy() || chases)
	{
		combat_.OpenThrustWindow();
	}
	if (combat_.IsThrustReady())
	{
		AimThrust(wish);
	}
	combat_.Update(dt, input->IsTriggered(KCE::GameAction::Attack), wish, playerYaw_);

	// 攻撃中の向きはコンボが決める（移動入力があればその向き、なければ今の向き）
	if (combat_.IsBusy())
	{
		playerYaw_ = combat_.GetYaw();
		player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	}
}

void ArenaScene::AimThrust(const Vector3& wish)
{
	const Vector3 p = player_->GetPosition();
	const float length = std::sqrt(wish.x * wish.x + wish.z * wish.z);
	const auto inRange = [&](const Vector3& target) { return (target - p).Length() <= comboTuning_.thrustAimRange; };
	Vector3 target;
	// 入力の向きに近い敵が先。いなければ、いちばん近い敵
	bool found = length > kInputEpsilon
		&& FindNearestEnemy(target, { wish.x / length, 0.0f, wish.z / length }, std::cos(comboTuning_.thrustAimDegrees * kDegToRad)) && inRange(target);
	found = found || (FindNearestEnemy(target) && inRange(target));
	const Vector3 toTarget = { target.x - p.x, 0.0f, target.z - p.z };
	const float distance = toTarget.Length();
	if (!found || distance <= kInputEpsilon)
	{
		combat_.SetThrustAim({ 0.0f, 0.0f, 0.0f }, 0.0f);
		return;
	}
	combat_.SetThrustAim(toTarget / distance, distance - comboTuning_.thrustStopDistance);
}

void ArenaScene::ApplyPlayerPose()
{
	const AttackPhase phase = combat_.GetPhase();
	const float p = combat_.GetPhaseProgress();
	Vector3 ratio = { 1.0f, 1.0f, 1.0f };
	switch (phase)
	{
	case AttackPhase::Anticipation:
		// 沈んで溜める
		ratio = { 1.0f + kAnticipationScaleDelta.x * p, 1.0f + kAnticipationScaleDelta.y * p, 1.0f + kAnticipationScaleDelta.z * p };
		break;
	case AttackPhase::Active:
		ratio = kActiveScaleRatio;
		break;
	case AttackPhase::Recovery:
		// 伸びた姿から元へ戻る
		ratio = { kActiveScaleRatio.x + (1.0f - kActiveScaleRatio.x) * p, kActiveScaleRatio.y + (1.0f - kActiveScaleRatio.y) * p, kActiveScaleRatio.z + (1.0f - kActiveScaleRatio.z) * p };
		break;
	case AttackPhase::Idle:
		break;
	}
	// 回避中は前へ細長く伸びて、後隙で戻る
	if (dodge_.IsBusy())
	{
		const float dp = dodge_.GetPhaseProgress();
		const float k = dodge_.GetPhase() == DodgePhase::Dodge ? 0.0f : dp;
		ratio = { kDodgeScaleRatio.x + (1.0f - kDodgeScaleRatio.x) * k, kDodgeScaleRatio.y + (1.0f - kDodgeScaleRatio.y) * k, kDodgeScaleRatio.z + (1.0f - kDodgeScaleRatio.z) * k };
	}
	// 構えは低く広がる。後隙で元へ戻る
	if (parry_.IsBusy())
	{
		const float k = parry_.IsStance() ? 0.0f : parry_.GetPhaseProgress();
		ratio = { kParryScaleRatio.x + (1.0f - kParryScaleRatio.x) * k, kParryScaleRatio.y + (1.0f - kParryScaleRatio.y) * k, kParryScaleRatio.z + (1.0f - kParryScaleRatio.z) * k };
	}
	player_->SetScale({ kPlayerScale.x * ratio.x, kPlayerScale.y * ratio.y, kPlayerScale.z * ratio.z });

	// パリィの色。段階が変わったときだけ書く（被弾フラッシュの戻り先を毎フレーム書き換えないため）
	const ParryPhase parryPhase = parry_.GetPhase();
	const bool parryWhiff = parry_.IsWhiffRecovery();
	if (parryPhase != lastParryPhase_ || parryWhiff != lastParryWhiff_)
	{
		if (parryPhase == ParryPhase::Stance)
		{
			player_->SetColor(kPlayerParryColor);
		}
		else if (parryPhase == ParryPhase::Recovery)
		{
			player_->SetColor(parryWhiff ? kPlayerWhiffColor : kPlayerColor);
		}
		else
		{
			player_->SetColor(kPlayerColor);
		}
		lastParryPhase_ = parryPhase;
		lastParryWhiff_ = parryWhiff;
	}

	// 無敵の間は色を変える。切り替わったときだけ書く（被弾フラッシュの戻り先を毎フレーム書き換えないため）
	const bool invincible = dodge_.IsInvincible();
	if (invincible != lastDodgeInvincible_)
	{
		player_->SetColor(invincible ? kPlayerDodgeColor : kPlayerColor);
		lastDodgeInvincible_ = invincible;
	}

	// 色は段階が変わったときだけ切り替える（被弾フラッシュの戻り先を毎フレーム書き換えないため）
	if (phase != lastPhase_)
	{
		if (phase == AttackPhase::Active)
		{
			player_->SetColor(kPlayerStrikeColor);
		}
		else if (lastPhase_ == AttackPhase::Active)
		{
			player_->SetColor(kPlayerColor);
		}
		lastPhase_ = phase;
	}
}

Vector3 ArenaScene::GetSlashDirection() const
{
	if (combat_.GetMoveIndex() == ComboTuning::kSweep)
	{
		// 薙ぎ払いは借りた動きではなく、描いている弧に合わせて真横
		return { std::cos(combat_.GetYaw()), 0.0f, -std::sin(combat_.GetYaw()) };
	}
	return playerModel_.GetSlashDirection();
}

Vector3 ArenaScene::GetPushDirection(const Vector3& enemyPosition) const
{
	const Vector3 p = player_->GetPosition();
	const Vector3 to = { enemyPosition.x - p.x, 0.0f, enemyPosition.z - p.z };
	const float length = to.Length();
	return length > kInputEpsilon ? to / length : combat_.GetDirection();
}

namespace
{
/** @brief 飛ばす相手の動きを止める。パリィの崩しを借りる */
void BreakForLaunch(NoiseSoldier& soldier, float sec)
{
	soldier.ApplyParryBreak(sec);
	// パリィの色は残さない（金はパリィ専用）
	soldier.GetGameObject()->SetColor(NoiseSoldier::GetBaseColor());
}
void BreakForLaunch(RushEnemy& rusher, float sec) { rusher.ApplyParryBreak(sec); }
void BreakForLaunch(ShooterEnemy& shooter, float sec) { shooter.ApplyParryBreak(sec); }
} // namespace

void ArenaScene::ApplyWeapon()
{
	weapon_ = GameSettings::GetInstance().Get().weapon;
	const WeaponDef& weapon = kWeapons[static_cast<size_t>(weapon_)];
	// 振っている途中で数値が変わらないように、攻撃は切る
	combat_.Reset();
	comboTuning_.Load(weapon.comboPath);
	playerModel_.ChangeWeapon(weapon.modelPath);
	// 編集対象が入れ替わったので、戻す先も取り直す
	attackEditor_.Rebase();
}

void ArenaScene::PlayGroundImpact(const ComboStepTuning& step)
{
	const Vector3 forward = combat_.GetDirection();
	const float yaw = combat_.GetYaw();
	const Vector3 at = { player_->GetPosition().x + forward.x * step.hitForwardOffset, 0.05f, player_->GetPosition().z + forward.z * step.hitForwardOffset };
	EffectLayers& layers = EffectLayers::GetInstance();
	layers.PlaySlam(at, step.groundRadius, kGroundImpactColor);
	// 刃が食い込んだ線と、そこから走る割れ
	for (const float turn : { 0.0f, -kGroundScarSpread, kGroundScarSpread })
	{
		layers.PlayScar(at, { std::sin(yaw + turn), 0.0f, std::cos(yaw + turn) }, step.groundRadius * (turn == 0.0f ? kGroundScarLength : 1.0f), kGroundImpactColor);
	}
	// 当たらなくても、揺れと重い音は出す
	HitContext context;
	context.attacker = nullptr;
	context.direction = forward;
	context.position = at;
	context.hasPosition = true;
	context.semitones = step.soundSemitones;
	hitPlayer_.Play(hitProfiles_[ResolveHitProfile(step.hitProfile)], context);
}

template <class Enemy>
void ArenaScene::LaunchEnemy(Enemy& enemy, const Vector3& pushDirection, bool lethal)
{
	const ComboStepTuning& step = combat_.GetStep();
	if (step.launchMeters <= 0.0f)
	{
		return;
	}
	if (!lethal)
	{
		BreakForLaunch(enemy, step.launchStunSec);
	}
	const Vector3 right = { combat_.GetDirection().z, 0.0f, -combat_.GetDirection().x };
	const float side = std::clamp(step.launchSide, -1.0f, 1.0f);
	EnemyMotion::Reaction reaction;
	reaction.pose = EnemyMotion::ReactionPose::ArmsUp;
	reaction.direction = pushDirection * (1.0f - std::abs(side)) + right * side;
	reaction.radians = kLaunchLeanDegrees * kDegToRad;
	reaction.riseSec = kLaunchRiseSec;
	reaction.holdSec = step.launchSec + kLaunchDownSec;
	reaction.returnSec = kLaunchReturnSec;
	reaction.stretch = kLaunchStretch;
	reaction.launchMeters = step.launchMeters;
	reaction.airSec = step.launchSec;
	reaction.airHeight = step.launchHeight;
	reaction.flips = step.launchFlips;
	reaction.carryDead = true;
	enemy.StartReaction(reaction);
}

void ArenaScene::ProcessPlayerAttackHits()
{
	if (!combat_.IsHitActive())
	{
		return;
	}
	Vector3 center;
	float radius = 0.0f;
	combat_.GetHitSphere(player_->GetPosition(), center, radius);
	const ComboStepTuning& step = combat_.GetStep();
	const NoiseSoldierTuning& enemyTuning = soldiers_.GetTuning();
	if (step.groundRadius > 0.0f && combat_.ConsumeGroundImpact())
	{
		PlayGroundImpact(step);
	}
	// 反撃の窓の間は、ダメージが増えてヒット演出も強くなる
	// ジャスト回避とパリィの反撃の窓が重なっていたら、強いほうの倍率を使う（掛け合わせない）
	const int damage = static_cast<int>(std::lround(static_cast<float>(step.damage) * GetCounterMultiplier()));
	const float intensity = (std::min)(1.0f, step.intensity + (IsCounterActive() ? kCounterIntensityBonus : 0.0f));

	// 当てた相手ごとの演出。カメラの揺れと寄りは、1振りで何体に当てても最初の1回だけ
	const Vector3 slashDirection = GetSlashDirection();
	const auto makeContext = [&](KCE::GameObject* enemy, const Vector3& enemyPosition, float bodyRadius)
	{
		HitContext context;
		context.attacker = player_;
		context.target = enemy;
		context.direction = combat_.GetDirection();
		context.intensity = intensity;
		context.hitStopSec = step.hitStopSec;
		context.targetHoldSec = step.targetHoldSec;
		context.flashSecScale = step.flashScale;
		context.impactScale = step.impactScale;
		context.slashDirection = slashDirection;
		context.slashLength = step.slashLength;
		context.slashSec = comboTuning_.slashMarkSec;
		context.semitones = step.soundSemitones;
		context.bodyScale = std::clamp(bodyRadius / enemyTuning.bodyRadius, 1.0f, kMaxLayerScale);
		context.position = enemyPosition - GetPushDirection(enemyPosition) * (bodyRadius * kSlashMarkDepth);
		context.position.y = (std::min)(enemyPosition.y, kMaxSlashMarkHeight);
		context.hasPosition = true;
		context.shakesCamera = combat_.ConsumeCameraImpact();
		if (context.shakesCamera && camera_ && combat_.GetMoveIndex() == ComboTuning::kStepCount - 1)
		{
			camera_->StartZoom(comboTuning_.finisherZoomFovDegrees * kDegToRad, comboTuning_.finisherZoomSec);
		}
		// 成功のあとの最初の1発は、専用の大きな斬りにする
		if (success_.IsCounterReady())
		{
			context.hitStopSec = success_.PlayCounter({ enemy, enemyPosition, bodyRadius }, context.position, slashDirection);
			context.impactScale *= success_.GetTuning().counterShakeScale;
		}
		return context;
	};
	// 押した向きに、刃の通った横向きを混ぜて傾ける
	const auto recoilDirection = [&](const Vector3& enemyPosition) { return GetPushDirection(enemyPosition) * kRecoilPushRatio + slashDirection; };
	// 世界ごと斬った一撃は、当てた敵を大きくのけぞらせる（見た目だけ）
	const auto reel = [&](auto& enemy)
	{
		if (success_.ConsumeWorldCut())
		{
			enemy.StartReaction(success_.MakeBreak(SuccessFeedback::Break::Cut, recoilDirection(enemy.GetPosition())));
		}
	};

	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		if (!soldier.IsAlive() || combat_.HasHit(i))
		{
			continue;
		}
		// 球と球の重なり。判定の球の中心と、敵の体の中心の距離で見る
		const Vector3 diff = soldier.GetPosition() - center;
		const float reach = radius + enemyTuning.bodyRadius;
		if (diff.LengthSquared() > reach * reach)
		{
			continue;
		}
		combat_.MarkHit(i);

		if (soldier.IsShielded())
		{
			// 盾には通らない。はじかれた光を出す
			soldier.HitShield(player_->GetPosition() - soldier.GetPosition());
			SoundBoard::GetInstance().Play(SoundNames::kSwingLight);
			continue;
		}

		// ダメージを先に入れる（色の基準を戻したあとにフラッシュが始まるように）。反撃の窓の間は強くなる
		const NoiseSoldier::HitResult result = soldier.TakeHit(enemyTuning, soldier.ScaleSlashDamage(enemyTuning, damage));
		if (result == NoiseSoldier::HitResult::Ignored)
		{
			continue;
		}
		soldier.StartRecoil(recoilDirection(soldier.GetPosition()), step.recoilScale * success_.GetRecoilScale());
		LaunchEnemy(soldier, GetPushDirection(soldier.GetPosition()), result == NoiseSoldier::HitResult::Killed);
		const HitContext context = makeContext(soldier.GetGameObject(), soldier.GetPosition(), enemyTuning.bodyRadius);
		reel(soldier);
		hitPlayer_.Play(hitProfiles_[ResolveHitProfile(step.hitProfile)], context);
		hud_.NotifyPlayerHit();
		skills_.AddGauge(skillTuning_.gainHit);
	}

	// 突進型。当てた記録の番号は、ノイズ兵の枠のあとに続ける
	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		RushEnemy& rusher = rushers_.GetRusher(i);
		const size_t hitIndex = NoiseSoldierField::kMaxSoldiers + i;
		if (!rusher.IsAlive() || combat_.HasHit(hitIndex))
		{
			continue;
		}
		const Vector3 diff = rusher.GetPosition() - center;
		const float reach = radius + rushTuning.bodyRadius;
		if (diff.LengthSquared() > reach * reach)
		{
			continue;
		}
		combat_.MarkHit(hitIndex);
		const RushEnemy::HitResult result = rusher.TakeHit(rushTuning, rusher.ScaleSlashDamage(rushTuning, damage));
		if (result == RushEnemy::HitResult::Ignored)
		{
			continue;
		}
		rusher.StartRecoil(recoilDirection(rusher.GetPosition()), step.recoilScale * success_.GetRecoilScale());
		LaunchEnemy(rusher, GetPushDirection(rusher.GetPosition()), result == RushEnemy::HitResult::Killed);
		const HitContext context = makeContext(rusher.GetGameObject(), rusher.GetPosition(), rushTuning.bodyRadius);
		reel(rusher);
		hitPlayer_.Play(hitProfiles_[ResolveHitProfile(step.hitProfile)], context);
		hud_.NotifyPlayerHit();
		skills_.AddGauge(skillTuning_.gainHit);
	}

	// 射撃型。当てた記録の番号は、突進型の枠のあとに続ける
	const ShooterEnemyTuning& shooterTuning = shooters_.GetTuning();
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		ShooterEnemy& shooter = shooters_.GetShooter(i);
		const float reach = radius + shooterTuning.bodyRadius;
		if (!shooter.IsAlive() || combat_.HasHit(kShooterHitIndex + i) || (shooter.GetPosition() - center).LengthSquared() > reach * reach)
		{
			continue;
		}
		combat_.MarkHit(kShooterHitIndex + i);
		const ShooterEnemy::HitResult result = shooter.TakeHit(shooterTuning, damage);
		if (result == ShooterEnemy::HitResult::Ignored)
		{
			continue;
		}
		shooter.StartRecoil(recoilDirection(shooter.GetPosition()), step.recoilScale * success_.GetRecoilScale());
		LaunchEnemy(shooter, GetPushDirection(shooter.GetPosition()), result == ShooterEnemy::HitResult::Killed);
		const HitContext context = makeContext(shooter.GetGameObject(), shooter.GetPosition(), shooterTuning.bodyRadius);
		reel(shooter);
		hitPlayer_.Play(hitProfiles_[ResolveHitProfile(step.hitProfile)], context);
		hud_.NotifyPlayerHit();
		skills_.AddGauge(skillTuning_.gainHit);
	}

	// ボス。当てた記録の番号は、射撃型の枠のあとに続ける
	if (boss_.CanBeHit() && !combat_.HasHit(kBossHitIndex) && boss_.OverlapsSphere(center, radius))
	{
		combat_.MarkHit(kBossHitIndex);
		const Vector3 bossPosition = boss_.GetBoss().GetPosition();
		if (boss_.GetBoss().IsHardened())
		{
			// 赤い溜めの硬い体には通らない。反撃の1発目も使わせず、ゲージも連続ヒットも増やさない
			HitContext context;
			context.attacker = player_;
			context.direction = combat_.GetDirection();
			context.position = bossPosition - GetPushDirection(bossPosition) * (boss_.GetTuning().bodyRadius * kSlashMarkDepth);
			context.position.y = (std::min)(bossPosition.y, kMaxSlashMarkHeight);
			context.hasPosition = true;
			context.shakesCamera = combat_.ConsumeCameraImpact();
			boss_.PlayDeflect(context, recoilDirection(bossPosition), (std::min)(step.recoilScale, kBossMaxRecoil));
			return;
		}
		boss_.GetBoss().StartRecoil(recoilDirection(bossPosition), (std::min)(step.recoilScale, kBossMaxRecoil) * success_.GetRecoilScale());
		const HitContext context = makeContext(boss_.GetBoss().GetGameObject(), bossPosition, boss_.GetTuning().bodyRadius);
		reel(boss_.GetBoss());
		boss_.ApplyPlayerHit(step.damage, GetCounterMultiplier(), IsCounterActive(), context, hitProfiles_[ResolveHitProfile(step.hitProfile)]);
		hud_.NotifyPlayerHit();
		skills_.AddGauge(skillTuning_.gainHit);
	}
}

void ArenaScene::ProcessEnemyAttackHits()
{
	// 1件ぶんの被弾。回避の無敵中は当たらない（ジャスト回避の判定は ProcessJustDodge が先に済ませている）
	const auto applyHit = [this](KCE::GameObject* attacker, const Vector3& direction, int damage, const std::string& profileName, float intensity, bool parryable)
	{
		// ボスを倒した後は当たらない（相打ちは勝ちにする）
		if (dodge_.IsInvincible() || skills_.IsBusy() || finalShow_.IsActive() || union_.IsActive() || (!sandbox_ && boss_.GetBoss().IsDefeated()))
		{
			return;
		}
		if (!playerStatus_ || !playerStatus_->ApplyDamage(damage))
		{
			// 無敵中・倒れ済みは当たらなかったことにする
			return;
		}
		playerStatus_->SetInvincibleTimer(comboTuning_.playerInvincibleSec);
		damageTaken_ += damage;
		++hitsTaken_;
		lastHitRed_ = !parryable;
		success_.BreakStreak();
		hud_.ResetCombo();
		lessons_.OnHit();

		// 殴られたら攻撃も回避も中断。見た目も戻す
		combat_.Reset();
		dodge_.Reset();
		// 構えの最中の被弾は通常の被弾（ガードではない）。構えも後隙も打ち切る
		parry_.Interrupt();
		companion_.PlayEmote(CompanionEmote::Surprise);

		HitContext context;
		context.attacker = attacker;
		context.target = player_;
		context.direction = direction;
		context.intensity = intensity;
		// 手応えはダメージの大きさで変える。重い一撃ほど、長く止まって大きく下がる
		const PlayerHurt hurt = playerModel_.GetTuning().GetHurt(damage);
		context.hitStopSec = hurt.hitStopSec;
		context.impactScale = hurt.shakeScale;
		hitPlayer_.Play(hitProfiles_[ResolveHitProfile(profileName)], context);
		Vector3 push = { direction.x, 0.0f, direction.z };
		const float pushLength = push.Length();
		push = pushLength > kInputEpsilon ? push * (1.0f / pushLength) : Vector3{ -std::sin(playerYaw_), 0.0f, -std::cos(playerYaw_) };
		if (physics_)
		{
			physics_->SetExternalVelocity(push * hurt.slideSpeed);
		}
		playerModel_.PlayHit(push, playerYaw_, hurt);
		attackFx_.EmitPlayerHit(player_->GetPosition(), direction, intensity * kHurtFxRatio);
		hurtRoomSec_ = kHurtRoomSec;
		SoundBoard::GetInstance().Play(SoundNames::kPlayerHurt);

		if (playerStatus_->GetHp() <= 0 && !playerDownLogged_)
		{
			playerDownLogged_ = true;
			KCE::Logger::Log("ArenaScene: プレイヤーの HP が 0 になった（H キーで全回復）\n", KCE::Logger::LogLevel::Warning);
		}
		// 確認用のアリーナは倒れない（H で戻せる）
		if (playerStatus_->GetHp() <= 0 && !sandbox_)
		{
			StartDefeat();
		}
	};

	const NoiseSoldierTuning& enemyTuning = soldiers_.GetTuning();
	for (size_t k = 0; k < soldiers_.GetPlayerHitCount(); ++k)
	{
		size_t soldierIndex = 0;
		Vector3 direction;
		soldiers_.GetPlayerHit(k, soldierIndex, direction);
		applyHit(soldiers_.GetSoldier(soldierIndex).GetGameObject(), direction, enemyTuning.damage, enemyTuning.hitProfile, enemyTuning.hitIntensity, true);
	}
	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t k = 0; k < rushers_.GetPlayerHitCount(); ++k)
	{
		size_t rusherIndex = 0;
		Vector3 direction;
		rushers_.GetPlayerHit(k, rusherIndex, direction);
		applyHit(rushers_.GetRusher(rusherIndex).GetGameObject(), direction, rushTuning.damage, rushTuning.hitProfile, rushTuning.hitIntensity, false);
	}
	const ShooterEnemyTuning& shooterTuning = shooters_.GetTuning();
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		ShooterEnemy& shooter = shooters_.GetShooter(i);
		Vector3 direction;
		if (shooter.ConsumePlayerHit(direction))
		{
			// 撃った敵は遠くにいるので、攻撃側は渡さない（遠くの敵まで止めない）
			applyHit(nullptr, direction, shooterTuning.damage, shooterTuning.hitProfile, shooterTuning.hitIntensity, true);
		}
	}
	// ボスの攻撃（ダメージ・演出は攻撃の表から）
	Vector3 bossDirection;
	const BossAttackDef* bossAttack = nullptr;
	while (boss_.PopPlayerHit(bossDirection, bossAttack))
	{
		applyHit(boss_.GetBoss().GetGameObject(), bossDirection, bossAttack->damage, bossAttack->hitProfile, bossAttack->hitIntensity, bossAttack->parryable);
	}
}

void ArenaScene::ProcessReflectedBolts()
{
	const ShooterEnemyTuning& tuning = shooters_.GetTuning();
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		ShooterEnemy& shooter = shooters_.GetShooter(i);
		HitContext context;
		int damage = 0;
		if (!shooter.ConsumeReflectHit(context.direction, damage) || shooter.TakeHit(tuning, damage) == ShooterEnemy::HitResult::Ignored)
		{
			continue;
		}
		// 早めの構えで倒しきれなかったときも、崩して詰める間を作る
		shooter.ApplyParryBreak(parryTuning_.earlySoldierStaggerSec);
		context.target = shooter.GetGameObject();
		hitPlayer_.Play(hitProfiles_[ResolveHitProfile(tuning.reflectHitProfile)], context);
		hud_.NotifyPlayerHit();
	}
}

Vector3 ArenaScene::ComputeMoveWish() const
{
	const float yaw = cameraController_.GetYawRadians(cameraTuning_);
	const Vector3 forward = { std::sin(yaw), 0.0f, std::cos(yaw) };
	const Vector3 right = { std::cos(yaw), 0.0f, -std::sin(yaw) };
	const KCE::Vector2 move = KCE::GameInput::GetInstance()->GetMoveVector();
	return right * move.x + forward * move.y;
}

void ArenaScene::UpdatePlayerDodge(float dt)
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	dodge_.Update(dt);

	// 攻撃へのキャンセル。反撃の窓の間は、いつでもすぐ攻撃へつなげられる
	const bool counter = IsCounterActive();
	const bool attackWanted = input->IsTriggered(KCE::GameAction::Attack) || combat_.HasBufferedInput();
	if (dodge_.IsBusy() && attackWanted && dodge_.CanCancelToAttack(counter))
	{
		dodge_.CancelByAttack();
	}

	// 回避の開始。攻撃や構えの途中でも、打ち切って回避を優先する
	if (input->IsTriggered(KCE::GameAction::Dodge) && dodge_.CanStart())
	{
		// 向き: 移動入力があればその向き、なければ今の向き
		Vector3 direction = { std::sin(playerYaw_), 0.0f, std::cos(playerYaw_) };
		const Vector3 wish = ComputeMoveWish();
		const float length = std::sqrt(wish.x * wish.x + wish.z * wish.z);
		if (length > kInputEpsilon)
		{
			direction = { wish.x / length, 0.0f, wish.z / length };
		}
		combat_.Reset();
		parry_.Cancel();
		dodge_.Start(direction);
		// 被弾で滑っている途中でも、回避は入力した向きへそのまま出す
		physics_->SetExternalVelocity({ 0.0f, 0.0f, 0.0f });
		dodgeFrom_ = player_->GetPosition();
		dodgeFromYaw_ = playerYaw_;
		ghostTimer_ = 0.0f;
		SpawnGhost();
	}

	// 回避中は攻撃を始めない（入力は覚えておくので、キャンセルできる時に出る）
	combat_.SetStartBlocked(dodge_.IsBusy());
	if (dodge_.IsBusy())
	{
		playerYaw_ = dodge_.GetYaw();
		player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	}
}

void ArenaScene::SpawnGhost()
{
	// スキルの突進は毎フレーム呼ぶので、間隔はここで守る
	if (!player_ || ghostTimer_ > 0.0f)
	{
		return;
	}
	const Vector3 to = player_->GetPosition();
	const Vector3 from = ghostFrom_;
	const bool connected = ghostGapSec_ <= kGhostBreakSec;
	ghostFrom_ = to;
	ghostGapSec_ = 0.0f;
	ghostTimer_ = kGhostIntervalSec;

	const float dx = to.x - from.x;
	const float dz = to.z - from.z;
	const float length = std::sqrt(dx * dx + dz * dz);
	if (!connected || length < kGhostMinLength)
	{
		return;
	}

	// 前に置いた所から今の所までを、高さの違う数本でつなぐ
	const Vector3 right = { dz / length, 0.0f, -dx / length };
	const float yaw = std::atan2(dx, dz);
	const float footY = to.y - kPlayerScale.y;
	for (const GhostStreak& streak : kGhostStreaks)
	{
		Ghost& g = ghosts_[nextGhost_];
		nextGhost_ = (nextGhost_ + 1) % ghosts_.size();
		if (!g.object)
		{
			continue;
		}
		g.active = true;
		g.life = 0.0f;
		g.baseScale = { streak.halfWidth, streak.halfWidth, length * 0.5f };
		g.object->SetPosition({ (from.x + to.x) * 0.5f + right.x * streak.side, footY + streak.height, (from.z + to.z) * 0.5f + right.z * streak.side });
		g.object->SetRotation({ 0.0f, yaw, 0.0f });
		g.object->SetScale(g.baseScale);
		g.object->SetColor({ kGhostColor.x, kGhostColor.y, kGhostColor.z, kGhostAlpha });
		g.object->SetVisible(true);
	}
}

void ArenaScene::UpdateGhosts(float dt)
{
	// 回避中だけ、一定間隔で足す（間隔は SpawnGhost が守る）
	ghostTimer_ = (std::max)(0.0f, ghostTimer_ - dt);
	ghostGapSec_ += dt;
	if (dodge_.GetPhase() == DodgePhase::Dodge)
	{
		SpawnGhost();
	}
	for (Ghost& g : ghosts_)
	{
		if (!g.active || !g.object)
		{
			continue;
		}
		g.life += dt;
		const float t = g.life / kGhostLifeSec;
		if (t >= 1.0f)
		{
			g.active = false;
			g.object->SetVisible(false);
			g.object->SetPosition(kGhostHiddenPosition);
			continue;
		}
		// 長さは変えずに細くする。継ぎ目が切れないようにするため
		const float fade = 1.0f - t;
		g.object->SetColor({ kGhostColor.x, kGhostColor.y, kGhostColor.z, kGhostAlpha * fade });
		g.object->SetScale({ g.baseScale.x * fade, g.baseScale.y * fade, g.baseScale.z });
	}
}

void ArenaScene::ProcessJustDodge()
{
	// ジャスト回避は、無敵の最中だけ成り立つ
	if (!player_ || !dodge_.IsInvincible())
	{
		return;
	}
	const Vector3 p = player_->GetPosition();
	const float margin = kPlayerRadius + dodgeTuning_.justMarginMeters;
	bool success = false;
	SuccessFeedback::Target target;
	const auto succeed = [&](KCE::GameObject* object, const Vector3& position, float bodyRadius)
	{
		// 何体も同時にかわしたら、いちばん近い敵の空振りを見せる
		if (!success || DistanceToSegmentXZ(p, position, position) < DistanceToSegmentXZ(p, target.position, target.position))
		{
			target = { object, position, bodyRadius };
		}
		success = true;
	};

	const NoiseSoldierTuning& soldierTuning = soldiers_.GetTuning();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		float timeToActive = 0.0f;
		Vector3 center;
		float radius = 0.0f;
		if (!soldier.GetThreat(soldierTuning, timeToActive, center, radius))
		{
			continue;
		}
		// 窓: 判定が出る justBeforeSec 前から、出てから justAfterSec 後まで
		if (timeToActive > dodgeTuning_.justBeforeSec || timeToActive < -dodgeTuning_.justAfterSec)
		{
			continue;
		}
		if (DistanceToSegmentXZ(p, center, center) > radius + margin)
		{
			continue;
		}
		soldier.NegateCurrentAttack();
		soldier.StartReaction(success_.MakeBreak(SuccessFeedback::Break::Whiff, dodgeFrom_ - soldier.GetPosition()));
		succeed(soldier.GetGameObject(), soldier.GetPosition(), soldierTuning.bodyRadius);
	}

	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		RushEnemy& rusher = rushers_.GetRusher(i);
		float timeToActive = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (!rusher.GetThreat(rushTuning, timeToActive, a, b, radius))
		{
			continue;
		}
		if (timeToActive > dodgeTuning_.justBeforeSec || timeToActive < -dodgeTuning_.justAfterSec)
		{
			continue;
		}
		if (DistanceToSegmentXZ(p, a, b) > radius + margin)
		{
			continue;
		}
		rusher.NegateCurrentAttack();
		rusher.StartReaction(success_.MakeBreak(SuccessFeedback::Break::Whiff, dodgeFrom_ - rusher.GetPosition()));
		succeed(rusher.GetGameObject(), rusher.GetPosition(), rushTuning.bodyRadius);
	}

	const ShooterEnemyTuning& shooterTuning = shooters_.GetTuning();
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		ShooterEnemy& shooter = shooters_.GetShooter(i);
		float timeToContact = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (!shooter.GetThreat(shooterTuning, timeToContact, a, b, radius) || timeToContact > dodgeTuning_.justBeforeSec
			|| DistanceToSegmentXZ(p, a, b) > radius + margin)
		{
			continue;
		}
		// 弾は体から離れているので、撃った敵は崩さない
		shooter.NegateCurrentAttack();
		succeed(nullptr, a, shooterTuning.bodyRadius);
	}

	// ボス。表の justDodgeable が false の攻撃は対象外
	if (boss_.ProcessJustDodge(p, margin, dodgeTuning_.justBeforeSec, dodgeTuning_.justAfterSec))
	{
		Boss& boss = boss_.GetBoss();
		boss.StartReaction(success_.MakeBreak(SuccessFeedback::Break::Whiff, dodgeFrom_ - boss.GetPosition()));
		succeed(boss.GetGameObject(), boss.GetPosition(), boss_.GetTuning().bodyRadius);
	}

	if (success)
	{
		TriggerJustDodge(target);
	}
}

void ArenaScene::TriggerJustDodge(const SuccessFeedback::Target& target)
{
	justDodge_.Trigger();
	++justDodgeCount_;
	lessons_.OnDefended();
	skills_.AddGauge(skillTuning_.gainJustDodge);
	hud_.ShowSuccess("見切った");
	success_.PlayJustDodge(target, dodgeFrom_, dodgeFromYaw_);

	// 画面: FOV を一瞬寄せる（戻りは Camera 側）。ポストエフェクトは触らない
	if (camera_ && dodgeTuning_.zoomFovDegrees != 0.0f && dodgeTuning_.zoomDurationSec > 0.0f)
	{
		camera_->StartZoom(dodgeTuning_.zoomFovDegrees * kDegToRad, dodgeTuning_.zoomDurationSec);
	}

	// 振動・軽いシェイク。相手も自分も指定しないので、ヒットストップ・フラッシュ・ノックバックは出ない
	HitContext context;
	context.intensity = dodgeTuning_.feedbackIntensity;
	context.position = player_->GetPosition();
	context.hasPosition = true;
	context.semitones = success_.GetSemitones();
	hitPlayer_.Play(justDodgeProfile_, context);

	// お供が反撃の窓の開始に合わせて援護する
	companion_.OnJustDodge();
	NotifyCompanionSuccess();
}

void ArenaScene::NotifyCompanionSuccess()
{
	const bool filled = companion_.AddCharge();
	if (filled || success_.IsStreak())
	{
		companion_.Cheer(success_.GetSemitones());
	}
}

bool ArenaScene::IsCounterActive() const
{
	return justDodge_.IsCounterActive() || parry_.IsCounterActive();
}

float ArenaScene::GetCounterMultiplier() const
{
	return (std::max)(justDodge_.GetDamageMultiplier(), parry_.GetDamageMultiplier());
}

float ArenaScene::GetCounterRemainingSec() const
{
	return (std::max)(justDodge_.GetCounterRatio() * dodgeTuning_.counterWindowSec, parry_.GetCounterRemaining());
}

float ArenaScene::GetCounterRatio() const
{
	return (std::max)(justDodge_.GetCounterRatio(), parry_.GetCounterRatio());
}

AttackCueLead ArenaScene::GetCueLead() const
{
	return { parryTuning_.cueLeadSec, (std::max)(parryTuning_.windowBeforeSec, dodgeTuning_.justBeforeSec), kPlayerRadius + parryTuning_.rangeMarginMeters };
}

void ArenaScene::UpdatePlayerParry(float dt)
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	parry_.Update(dt);

	// 構えの開始。攻撃の途中でも打ち切って構える。回避中は出せない
	if (input->IsTriggered(KCE::GameAction::Parry) && parry_.CanStart() && !dodge_.IsBusy())
	{
		combat_.Reset();
		parry_.Start();
		if (player_)
		{
			const float yaw = player_->GetRotation().y;
			PlayEffect("guard_shield", player_->GetPosition() + Vector3{ std::sin(yaw) * kGuardShieldDistance, kGuardShieldLift, std::cos(yaw) * kGuardShieldDistance });
		}
	}

	// 構え・後隙の間と回避中は、攻撃を始めない（入力は覚えておくので、動けるようになったら出る）
	combat_.SetStartBlocked(dodge_.IsBusy() || parry_.IsBusy());
}

void ArenaScene::ProcessParry()
{
	// パリィは構えの最中だけ成り立つ
	if (!player_ || !parry_.IsStance())
	{
		return;
	}
	const Vector3 p = player_->GetPosition();
	const float margin = kPlayerRadius + parryTuning_.rangeMarginMeters;
	const auto inWindow = [this](float timeToActive)
	{
		return timeToActive <= parryTuning_.windowBeforeSec && timeToActive >= -parryTuning_.windowAfterSec;
	};
	// 構えた瞬間がどれだけぎりぎりだったかで報酬を分ける。成立すると構えの経過が消えるので、先に取っておく
	const float perfectBeforeSec = parryTuning_.perfectBeforeSec - parry_.GetStanceElapsed();
	// プレイヤーから敵への水平の向き
	const auto directionTo = [&p](const Vector3& enemyPosition)
	{
		Vector3 d = { enemyPosition.x - p.x, 0.0f, enemyPosition.z - p.z };
		const float length = std::sqrt(d.x * d.x + d.z * d.z);
		if (length < kInputEpsilon)
		{
			return Vector3{ 0.0f, 0.0f, 0.0f };
		}
		return Vector3{ d.x / length, 0.0f, d.z / length };
	};

	const NoiseSoldierTuning& soldierTuning = soldiers_.GetTuning();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		float timeToActive = 0.0f;
		Vector3 center;
		float radius = 0.0f;
		if (!soldier.GetThreat(soldierTuning, timeToActive, center, radius) || !inWindow(timeToActive))
		{
			continue;
		}
		if (DistanceToSegmentXZ(p, center, center) > radius + margin)
		{
			continue;
		}
		// 先に崩してから演出を出す（フラッシュの戻り先の色が崩れ色になるように）
		const bool perfect = timeToActive <= perfectBeforeSec;
		soldier.ApplyParryBreak(perfect ? parryTuning_.soldierStaggerSec : parryTuning_.earlySoldierStaggerSec);
		const Vector3 direction = directionTo(soldier.GetPosition());
		soldier.StartReaction(success_.MakeBreak(perfect ? SuccessFeedback::Break::Launch : SuccessFeedback::Break::Deflect, direction));
		FlinchNeighbors(soldier.GetPosition());
		TriggerParrySuccess({ soldier.GetGameObject(), soldier.GetPosition(), soldierTuning.bodyRadius }, direction, perfect);
	}

	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		RushEnemy& rusher = rushers_.GetRusher(i);
		float timeToActive = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (!rushTuning.parryable || !rusher.GetThreat(rushTuning, timeToActive, a, b, radius) || !inWindow(timeToActive))
		{
			continue;
		}
		// 通り道の上にいて、しかも敵の体の近くにいるときだけ（遠くから構えても受けられない）
		if (DistanceToSegmentXZ(p, a, b) > radius + margin || DistanceToSegmentXZ(p, a, a) > parryTuning_.rusherReachMeters)
		{
			continue;
		}
		const bool perfect = timeToActive <= perfectBeforeSec;
		rusher.ApplyParryBreak(perfect ? parryTuning_.rusherRecoverySec : parryTuning_.earlyRusherRecoverySec);
		const Vector3 direction = directionTo(rusher.GetPosition());
		rusher.StartReaction(success_.MakeBreak(perfect ? SuccessFeedback::Break::Launch : SuccessFeedback::Break::Deflect, direction));
		FlinchNeighbors(rusher.GetPosition());
		TriggerParrySuccess({ rusher.GetGameObject(), rusher.GetPosition(), rushTuning.bodyRadius }, direction, perfect);
	}

	// 射撃型。飛んでいる弾だけ受けられる。時間は撃った瞬間ではなく、弾が届く瞬間で測る
	const ShooterEnemyTuning& shooterTuning = shooters_.GetTuning();
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		ShooterEnemy& shooter = shooters_.GetShooter(i);
		float timeToContact = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (!shooterTuning.parryable || shooter.GetBoltState() != ShooterEnemy::BoltState::Incoming
			|| !shooter.GetThreat(shooterTuning, timeToContact, a, b, radius) || !inWindow(timeToContact) || DistanceToSegmentXZ(p, a, b) > radius + margin)
		{
			continue;
		}
		const bool perfect = timeToContact <= perfectBeforeSec;
		const Vector3 contact = shooter.GetBoltPosition();
		shooter.ReflectBolt(shooterTuning, perfect);
		TriggerParrySuccess({ nullptr, contact, shooterTuning.bodyRadius }, directionTo(contact), perfect, &contact);
	}

	// ボス。表の parryable が false の攻撃は受けられない。成立すると崩しゲージが溜まる
	Vector3 bossDirection;
	KCE::GameObject* bossObject = nullptr;
	bool bossPerfect = false;
	if (boss_.ProcessParry(p, margin, parryTuning_.windowBeforeSec, parryTuning_.windowAfterSec, perfectBeforeSec,
		parryTuning_.earlyBossStaggerScale, bossDirection, bossObject, bossPerfect))
	{
		Boss& boss = boss_.GetBoss();
		// 連続攻撃の途中の打撃は、小さく弾くだけ
		boss.StartReaction(success_.MakeBreak(bossPerfect && boss.IsParryBroken() ? SuccessFeedback::Break::Blow : SuccessFeedback::Break::Deflect, bossDirection));
		TriggerParrySuccess({ bossObject, boss.GetPosition(), boss_.GetTuning().bodyRadius }, bossDirection, bossPerfect);
	}
}

void ArenaScene::FlinchNeighbors(const Vector3& center)
{
	const float radius = parryTuning_.neighborRadius;
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		if ((soldier.GetPosition() - center).LengthSquared() <= radius * radius)
		{
			soldier.Flinch(parryTuning_.neighborStaggerSec);
		}
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		RushEnemy& rusher = rushers_.GetRusher(i);
		if ((rusher.GetPosition() - center).LengthSquared() <= radius * radius)
		{
			rusher.Flinch(parryTuning_.neighborStaggerSec);
		}
	}
}

bool ArenaScene::HasFollowingParry() const
{
	const Vector3 p = player_->GetPosition();
	const float margin = kPlayerRadius + parryTuning_.rangeMarginMeters;
	const auto soon = [this](float timeToActive)
	{
		return timeToActive >= -parryTuning_.windowAfterSec && timeToActive <= success_.GetTuning().chainFollowSec;
	};
	float timeToActive = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		if (soldiers_.GetSoldier(i).GetThreat(soldiers_.GetTuning(), timeToActive, a, radius) && soon(timeToActive) && DistanceToSegmentXZ(p, a, a) <= radius + margin)
		{
			return true;
		}
	}
	for (size_t i = 0; rushers_.GetTuning().parryable && i < rushers_.GetRusherCount(); ++i)
	{
		if (rushers_.GetRusher(i).GetThreat(rushers_.GetTuning(), timeToActive, a, b, radius) && soon(timeToActive)
			&& DistanceToSegmentXZ(p, a, b) <= radius + margin && DistanceToSegmentXZ(p, a, a) <= parryTuning_.rusherReachMeters)
		{
			return true;
		}
	}
	for (size_t i = 0; shooters_.GetTuning().parryable && i < shooters_.GetShooterCount(); ++i)
	{
		const ShooterEnemy& shooter = shooters_.GetShooter(i);
		if (shooter.GetBoltState() == ShooterEnemy::BoltState::Incoming && shooter.GetThreat(shooters_.GetTuning(), timeToActive, a, b, radius)
			&& soon(timeToActive) && DistanceToSegmentXZ(p, a, b) <= radius + margin)
		{
			return true;
		}
	}
	const Boss& boss = boss_.GetBoss();
	const BossAttackDef* attack = boss.GetCurrentAttack();
	return attack && attack->parryable && boss.GetThreat(timeToActive, a, b, radius) && soon(boss.GetTimeToPlayer(timeToActive)) && boss.IsThreatInReach(p, margin);
}

void ArenaScene::TriggerParrySuccess(const SuccessFeedback::Target& target, const Vector3& direction, bool perfect, const Vector3* contactPosition)
{
	// 構えを後隙へ。反撃の窓が開く（重なったら始め直し）
	parry_.OnSuccess(perfect);
	++parryCount_;
	lessons_.OnDefended();
	skills_.AddGauge(skillTuning_.gainParry * (perfect ? 1.0f : parryTuning_.earlyGaugeScale));
	hud_.ShowSuccess(perfect ? "完璧" : "弾いた");
	const Vector3 contact = contactPosition ? *contactPosition : SuccessFeedback::GetContactPoint(target, direction);

	// 強いヒットストップ・白いフラッシュ・シェイク・振動。攻撃側はプレイヤー、被弾側は受け止めた敵
	HitContext context;
	context.attacker = target.object || contactPosition ? player_ : nullptr;
	context.position = contact;
	context.hasPosition = true;
	context.target = target.object;
	context.direction = direction;
	context.intensity = parryTuning_.feedbackIntensity * (perfect ? 1.0f : parryTuning_.earlyFeedbackScale);
	const Vector3 position = player_->GetPosition();
	context.hitStopSec = success_.PlayParry(target, contact, direction, perfect, { position.x, position.y - kPlayerScale.y, position.z }, !HasFollowingParry());
	context.semitones = success_.GetSemitones();
	hitPlayer_.Play(perfect ? parryProfile_ : parryEarlyProfile_, context);

	// ぎりぎりのときだけ、お供も一緒に受け止めて連携の反撃へ入る
	if (perfect)
	{
		companion_.OnParrySuccess();
	}
	NotifyCompanionSuccess();
}

void ArenaScene::DrawParryLines() const
{
	if (!player_)
	{
		return;
	}
	const Vector3 pos = player_->GetPosition();
	const Vector3 ground = { pos.x, kRingHeight, pos.z };

	// 成立の輪。広がりながら消える
	const float since = parry_.GetSinceSuccess();
	if (since < kParryBurstSec)
	{
		const float t = since / kParryBurstSec;
		const float fade = 1.0f - t;
		DrawCircleXZ(ground, kParryBurstStartRadius + kParryBurstGrow * t, { kParryBurstRingColor.x * fade, kParryBurstRingColor.y * fade, kParryBurstRingColor.z * fade, 1.0f });
	}
	// 構えの輪。残り時間のぶん弧が縮む（空振りで消えるまでの目安）
	if (parry_.IsStance())
	{
		DrawCircleXZ(ground, kParryRingRadius, kParryStanceRingColor, 1.0f - parry_.GetPhaseProgress());
	}

	// 窓の可視化（デバッグ）。窓が開いている敵の攻撃を、プレイヤーの状況で色分けする
	if (!parryTuning_.showParryWindow || !sandbox_)
	{
		return;
	}
	const bool stance = parry_.IsStance();
	const float margin = kPlayerRadius + parryTuning_.rangeMarginMeters;
	const auto windowColor = [&](bool inRange)
	{
		if (!inRange)
		{
			return kParryWindowFarColor;
		}
		return stance ? kParryWindowReadyColor : kParryWindowNearColor;
	};
	const auto inWindow = [&](float timeToActive)
	{
		return timeToActive <= parryTuning_.windowBeforeSec && timeToActive >= -parryTuning_.windowAfterSec;
	};

	const NoiseSoldierTuning& soldierTuning = soldiers_.GetTuning();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		float timeToActive = 0.0f;
		Vector3 center;
		float radius = 0.0f;
		if (soldiers_.GetSoldier(i).GetThreat(soldierTuning, timeToActive, center, radius) && inWindow(timeToActive))
		{
			const bool inRange = DistanceToSegmentXZ(pos, center, center) <= radius + margin;
			// ジャスト回避の窓の線（外側）と重ならないよう、少し内側の半径で描く
			CombatDebug::DrawWireSphere(center, radius + kPlayerRadius, windowColor(inRange));
		}
	}
	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		float timeToActive = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (rushTuning.parryable && rushers_.GetRusher(i).GetThreat(rushTuning, timeToActive, a, b, radius) && inWindow(timeToActive))
		{
			const bool inRange = DistanceToSegmentXZ(pos, a, b) <= radius + margin && DistanceToSegmentXZ(pos, a, a) <= parryTuning_.rusherReachMeters;
			const Vector4 color = windowColor(inRange);
			// 受けられる範囲: 敵の体からの距離の輪
			DrawCircleXZ({ a.x, kRingHeight, a.z }, parryTuning_.rusherReachMeters, color);
		}
	}
}

bool ArenaScene::FindNearestEnemy(Vector3& outPosition, const Vector3& facing, float minDot) const
{
	const Vector3 p = player_->GetPosition();
	float bestSq = FLT_MAX;
	bool found = false;
	const auto consider = [&](const Vector3& enemyPosition)
	{
		const float dx = enemyPosition.x - p.x;
		const float dz = enemyPosition.z - p.z;
		const float distSq = dx * dx + dz * dz;
		const bool inAngle = minDot <= -1.0f || dx * facing.x + dz * facing.z >= std::sqrt(distSq) * minDot;
		if (inAngle && distSq < bestSq)
		{
			bestSq = distSq;
			outPosition = enemyPosition;
			found = true;
		}
	};
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		if (soldiers_.GetSoldier(i).IsAlive())
		{
			consider(soldiers_.GetSoldier(i).GetPosition());
		}
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		if (rushers_.GetRusher(i).IsAlive())
		{
			consider(rushers_.GetRusher(i).GetPosition());
		}
	}
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		if (shooters_.GetShooter(i).IsAlive())
		{
			consider(shooters_.GetShooter(i).GetPosition());
		}
	}
	if (boss_.CanBeHit())
	{
		consider(boss_.GetBoss().GetPosition());
	}
	return found;
}

void ArenaScene::UpdateDefendAssist()
{
	const Vector3 p = player_->GetPosition();
	const float margin = kPlayerRadius + parryTuning_.rangeMarginMeters;
	// 敵の光と同じ時刻に出す
	const AttackCueLead lead = GetCueLead();
	// 赤（回避だけ）と金が重なったら、赤の指示を優先する
	bool gold = false;
	bool red = false;
	const auto consider = [&](bool parryable, float timeToActive, const Vector3& a, const Vector3& b, float radius)
	{
		if (timeToActive <= lead.Get(parryable) && timeToActive > 0.0f && DistanceToSegmentXZ(p, a, b) <= radius + margin)
		{
			(parryable ? gold : red) = true;
		}
	};
	float timeToActive = 0.0f;
	float radius = 0.0f;
	Vector3 a;
	Vector3 b;
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		if (soldiers_.GetSoldier(i).GetThreat(soldiers_.GetTuning(), timeToActive, a, radius))
		{
			consider(true, timeToActive, a, a, radius);
		}
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		if (rushers_.GetRusher(i).GetThreat(rushers_.GetTuning(), timeToActive, a, b, radius))
		{
			consider(rushers_.GetTuning().parryable, timeToActive, a, b, radius);
		}
	}
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		if (shooters_.GetShooter(i).GetThreat(shooters_.GetTuning(), timeToActive, a, b, radius))
		{
			consider(shooters_.GetTuning().parryable, timeToActive, a, b, radius);
		}
	}
	if (boss_.GetBoss().IsAlive() && boss_.GetBoss().GetThreat(timeToActive, a, b, radius))
	{
		const BossAttackDef* def = boss_.GetBoss().GetCurrentAttack();
		const bool parryable = def && def->parryable;
		// 連撃は踏み込んだ先で届くかを見る。光と同じ条件にして、文字だけ遅れないようにする
		const bool reachable = parryable && boss_.GetBoss().CanShowSignal(margin);
		consider(parryable, boss_.GetBoss().GetTimeToPlayer(timeToActive), reachable ? p : a, reachable ? p : b, radius);
	}
	const bool canAct = !dodge_.IsBusy() && !parry_.IsBusy() && !skills_.IsBusy();
	// 負けた後は、指示もスローの切り替えもしない
	if (defeat_.IsActive())
	{
		defendCue_ = DefendCue::None;
		return;
	}
	defendCue_ = !canAct ? DefendCue::None : red ? DefendCue::Dodge : gold ? DefendCue::Parry : DefendCue::None;
	// ほかのスロー（反撃の窓・撃破・必殺）が掛かっていないときだけ触る
	// 「やさしい」のスローと、初めての攻撃のスローは、遅いほうを使う
	const float scale = (std::min)(defendCue_ != DefendCue::None ? parryTuning_.cueSlowScale : 1.0f,
		lessons_.UpdateSlow(defendCue_, KCE::RealClock().GetDeltaTime()));
	const bool slow = !IsCounterActive() && scale < 1.0f;
	if (slow || assistSlowing_)
	{
		assistSlowing_ = slow;
		if (slow || !IsCounterActive())
		{
			KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, slow ? scale : 1.0f);
		}
	}
	const Boss& boss = boss_.GetBoss();
	if (const char* tip = lessons_.UpdateBossTip(boss.IsAlive(), companion_.IsBindReady(), boss.IsBound(), skills_.CanFinal(), KCE::RealClock().GetDeltaTime()))
	{
		hud_.ShowCallout(tip);
	}
}

void ArenaScene::UpdatePlayerSkills(float dt)
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	const float realDt = KCE::RealClock().GetDeltaTime();
	const bool returning = finalShow_.IsReturning();
	const bool finalPhase = skills_.GetPhase() == PlayerSkills::Phase::Final;
	finalShow_.Update(realDt);
	if (returning && !finalShow_.IsActive() && !boss_.IsCinematicPlaying())
	{
		KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, 1.0f);
	}
	if (skills_.Update(dt, realDt))
	{
		// 斬り終えて、ダメージがまとめて当たる
		KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, 1.0f);
		const bool bossAlive = boss_.CanBeHit();
		DamageSphere(player_->GetPosition(), skillTuning_.finalRadius, skillTuning_.finalDamage, false);
		finalShow_.Shatter(bossAlive && boss_.GetBoss().IsDefeated());
		EffectLayers::GetInstance().PlayUltimate(finalShow_.GetTarget(), finalShow_.GetForward());
		TriggerShake(shakeProfiles_.size() - 1);
		return;
	}
	if (finalPhase)
	{
		playerModel_.PoseFinal(finalShow_.GetMotion(), false);
		return;
	}
	if (skills_.GetPhase() == PlayerSkills::Phase::Dash)
	{
		DamageSphere(player_->GetPosition(), skillTuning_.dashRadius, skillTuning_.dashDamage, true);
		SpawnGhost();
		return;
	}

	const bool wantFinal = input->IsTriggered(KCE::GameAction::SkillFinal) && skills_.CanFinal()
		&& !finalShow_.IsActive() && !cinematics_.IsBusy() && !boss_.IsCinematicPlaying();
	const bool wantDash = input->IsTriggered(KCE::GameAction::SkillDash) && skills_.CanDash();
	if (!wantFinal && !wantDash)
	{
		return;
	}
	if (wantFinal && StartFinalFrame())
	{
		return;
	}
	if (!wantDash)
	{
		return;
	}
	// 攻撃や構えの途中でも、打ち切ってスキルを出す
	combat_.Reset();
	dodge_.Reset();
	parry_.Cancel();
	combat_.SetStartBlocked(false);

	// 突進の向き: 移動入力があればその向き。なければ近くの敵、敵もいなければ今の向き
	Vector3 direction = { std::sin(playerYaw_), 0.0f, std::cos(playerYaw_) };
	const KCE::Vector2 move = input->GetMoveVector();
	Vector3 target;
	if (std::sqrt(move.x * move.x + move.y * move.y) > kInputEpsilon)
	{
		const float yaw = cameraController_.GetYawRadians(cameraTuning_);
		direction = Vector3{ std::cos(yaw), 0.0f, -std::sin(yaw) } * move.x + Vector3{ std::sin(yaw), 0.0f, std::cos(yaw) } * move.y;
	}
	else if (FindNearestEnemy(target) && (target - player_->GetPosition()).Length() <= skillTuning_.dashAimRange)
	{
		direction = target - player_->GetPosition();
	}
	direction.y = 0.0f;
	const float length = direction.Length();
	if (length <= kInputEpsilon)
	{
		return;
	}
	direction = direction / length;
	playerYaw_ = std::atan2(direction.x, direction.z);
	player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	skills_.StartDash(player_->GetPosition(), direction);
	EffectLayers::GetInstance().PlayDash(player_->GetPosition(), direction, skillTuning_.dashDistance, skillTuning_.dashSec);
	SoundBoard::GetInstance().Play(SoundNames::kSwingHeavy);
	playerModel_.PlaySkill(skillTuning_.dashSec);
}

bool ArenaScene::StartFinalFrame()
{
	// ボスがいればボスを、いなければ届く雑魚の真ん中を斬る
	const Vector3 p = player_->GetPosition();
	Vector3 sum = { 0.0f, 0.0f, 0.0f };
	int count = 0;
	const auto add = [&](bool alive, const Vector3& position)
	{
		if (alive && (position - p).LengthSquared() <= skillTuning_.finalRadius * skillTuning_.finalRadius)
		{
			sum += position;
			++count;
		}
	};
	const auto addSmall = [&](const auto& consider)
	{
		for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
		{
			consider(soldiers_.GetSoldier(i).IsAlive(), soldiers_.GetSoldier(i).GetPosition());
		}
		for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
		{
			consider(rushers_.GetRusher(i).IsAlive(), rushers_.GetRusher(i).GetPosition());
		}
		for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
		{
			consider(shooters_.GetShooter(i).IsAlive(), shooters_.GetShooter(i).GetPosition());
		}
	};
	add(boss_.CanBeHit(), boss_.GetBoss().GetPosition());
	const bool crowd = count == 0;
	if (crowd)
	{
		addSmall(add);
	}
	if (count == 0)
	{
		hud_.ShowCallout("敵が遠い");
		return false;
	}
	Vector3 focus = sum / static_cast<float>(count);
	Vector3 direction = { focus.x - p.x, 0.0f, focus.z - p.z };
	if (crowd || direction.Length() < kFinalCrowdedMeters)
	{
		// 群れの真ん中は誰もいない所になる（囲まれていると自分の足元）。いちばん近い敵を見る
		FindNearestEnemy(focus);
		direction = { focus.x - p.x, 0.0f, focus.z - p.z };
	}
	if (direction.Length() > kInputEpsilon)
	{
		playerYaw_ = std::atan2(direction.x, direction.z);
		player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	}
	// カメラは、壁と敵が邪魔にならない側に置く
	const Vector3 sideways = { std::cos(playerYaw_), 0.0f, -std::sin(playerYaw_) };
	const auto roomAt = [&](float side)
	{
		const Vector3 camera = p + sideways * (side * skillTuning_.finalCloseSide);
		float room = kArenaHalfSize - (std::max)(std::fabs(camera.x), std::fabs(camera.z));
		addSmall([&](bool alive, const Vector3& position)
		{
			if (alive)
			{
				room = (std::min)(room, (position - camera).Length());
			}
		});
		return room;
	};
	const float side = roomAt(1.0f) >= roomAt(-1.0f) ? 1.0f : -1.0f;

	// 攻撃や構えの途中でも、打ち切って出す
	combat_.Reset();
	dodge_.Reset();
	parry_.Cancel();
	combat_.SetStartBlocked(false);
	justDodge_.Reset();
	success_.Reset();
	skills_.StartFinal();
	playerModel_.PoseFinal(0.0f, true);
	union_.Stop();
	finalShow_.Start(p, focus, side, kArenaHalfSize, crowd);
	return true;
}

void ArenaScene::DamageSphere(const Vector3& center, float radius, int damage, bool once)
{
	const HitFeedbackProfile& profile = hitProfiles_[ResolveHitProfile("strong")];
	const auto makeContext = [this, &center, once](KCE::GameObject* target, const Vector3& position)
	{
		HitContext context;
		context.attacker = nullptr;
		context.target = target;
		Vector3 d = { position.x - center.x, 0.0f, position.z - center.z };
		const float length = d.Length();
		context.direction = length > kInputEpsilon ? d / length : Vector3{ std::sin(playerYaw_), 0.0f, std::cos(playerYaw_) };
		context.intensity = 1.0f;
		if (once)
		{
			// 突進は、駆け抜けた向きに斬る
			context.slashDirection = { std::sin(playerYaw_), 0.0f, std::cos(playerYaw_) };
			context.slashLength = kDashSlashLength;
			context.slashSec = comboTuning_.slashMarkSec;
		}
		return context;
	};
	const auto inside = [&center](const Vector3& position, float reach)
	{
		return (position - center).LengthSquared() <= reach * reach;
	};

	const NoiseSoldierTuning& soldierTuning = soldiers_.GetTuning();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		if (!soldier.IsAlive() || (once && skills_.HasHit(i)) || !inside(soldier.GetPosition(), radius + soldierTuning.bodyRadius))
		{
			continue;
		}
		skills_.MarkHit(i);
		soldier.BreakShield();
		const HitContext context = makeContext(soldier.GetGameObject(), soldier.GetPosition());
		if (soldier.TakeHit(soldierTuning, damage) != NoiseSoldier::HitResult::Ignored)
		{
			hitPlayer_.Play(profile, context);
		}
	}
	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		RushEnemy& rusher = rushers_.GetRusher(i);
		const size_t index = NoiseSoldierField::kMaxSoldiers + i;
		if (!rusher.IsAlive() || (once && skills_.HasHit(index)) || !inside(rusher.GetPosition(), radius + rushTuning.bodyRadius))
		{
			continue;
		}
		skills_.MarkHit(index);
		const HitContext context = makeContext(rusher.GetGameObject(), rusher.GetPosition());
		if (rusher.TakeHit(rushTuning, damage) != RushEnemy::HitResult::Ignored)
		{
			hitPlayer_.Play(profile, context);
		}
	}
	const ShooterEnemyTuning& shooterTuning = shooters_.GetTuning();
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		ShooterEnemy& shooter = shooters_.GetShooter(i);
		const size_t index = kShooterHitIndex + i;
		if (!shooter.IsAlive() || (once && skills_.HasHit(index)) || !inside(shooter.GetPosition(), radius + shooterTuning.bodyRadius))
		{
			continue;
		}
		skills_.MarkHit(index);
		const HitContext context = makeContext(shooter.GetGameObject(), shooter.GetPosition());
		if (shooter.TakeHit(shooterTuning, damage) != ShooterEnemy::HitResult::Ignored)
		{
			hitPlayer_.Play(profile, context);
		}
	}
	if (boss_.CanBeHit() && !(once && skills_.HasHit(kBossHitIndex)) && boss_.OverlapsSphere(center, radius))
	{
		skills_.MarkHit(kBossHitIndex);
		boss_.ApplyOtherHit(damage, makeContext(nullptr, boss_.GetBoss().GetPosition()), profile);
	}
}

void ArenaScene::UpdateCompanion(float dt)
{
	// 支援スキルの入力。まだ呼べないときや動作中は受け付けない（companion_ が断る）
	if (KCE::GameInput::GetInstance()->IsTriggered(KCE::GameAction::Assist))
	{
		companion_.RequestAssist();
	}

	CompanionContext context;
	context.playerPosition = player_->GetPosition();
	context.playerYaw = playerYaw_;
	context.guarding = parry_.IsStance();
	context.hasEnemy = FindNearestEnemy(context.enemyPosition);
	context.hasView = true;
	context.viewYaw = cameraController_.GetYawRadians(cameraTuning_);
	const Boss& boss = boss_.GetBoss();
	context.bossFight = boss.IsAlive();
	context.bossCanBind = boss.CanBeBound();
	context.bossBound = boss.IsBound();
	context.bindHold = success_.IsParryShowing() || boss.IsMidChain();
	context.bindRemainingSec = boss.GetBindRemainingSec();
	context.bossPosition = boss.GetPosition();
	context.bossYaw = std::atan2(boss.GetFacing().x, boss.GetFacing().z);
	companion_.Update(dt, context);

	// 攻撃の知らせがあれば、範囲内の敵に当てる
	CompanionStrike strike;
	while (companion_.ConsumeStrike(strike))
	{
		ProcessCompanionStrike(strike);
	}
}

void ArenaScene::UpdateUnion(float realDt)
{
	Boss& boss = boss_.GetBoss();
	const bool wasLocking = union_.IsLocking();
	union_.Update(realDt, boss.GetPosition());
	if (boss_.ConsumeCoreBreak() && boss_.GetTuning().unionEnabled && !boss_.IsCinematicPlaying())
	{
		combat_.Reset();
		dodge_.Reset();
		parry_.Cancel();
		combat_.SetStartBlocked(false);
		playerModel_.PoseFinal(0.0f, true);
		union_.Start(player_->GetPosition(), companion_.GetPosition(), boss.GetPosition(), cameraController_.GetYawRadians(cameraTuning_), kArenaHalfSize);
	}
	if (union_.ConsumeImpact())
	{
		// ここで初めてボスが飛ぶ。斬り抜けた自機の目の前に落とす
		KCE::TimeManager::GetInstance().SetTimeScale(GameClockNames::kEnemy, 1.0f);
		boss_.PlayCoreBreak();
		boss.AimCollapse(union_.GetPlayerEnd());
	}
	if (!union_.IsLocking())
	{
		if (wasLocking)
		{
			companion_.EndUnion();
		}
		return;
	}
	playerYaw_ = union_.GetPlayerYaw();
	player_->SetPosition(union_.GetPlayerPosition());
	player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
	playerModel_.PoseFinal(union_.GetPlayerMotion(), false);
	companion_.PoseUnion(union_.GetCompanionPosition(), union_.GetCompanionYaw(), union_.GetCompanionScale(), union_.GetCompanionCharge());
}

void ArenaScene::ProcessCompanionStrike(const CompanionStrike& strike)
{
	if (strike.kind == CompanionStrikeKind::Bind)
	{
		const bool bound = boss_.StartBind();
		companion_.ResolveBind(bound);
		if (bound)
		{
			// スローが残ると、縛りの長さが返し方で変わってしまう
			justDodge_.EndSlow();
			// お供が飛び込んだ向きに、世界を割る
			const Vector3 core = boss_.GetBoss().GetCorePosition();
			success_.PlayBindCut(core, { strike.direction.x, 0.0f, strike.direction.z });
		}
		return;
	}
	const bool isAssist = strike.kind == CompanionStrikeKind::Assist;
	const bool isBolt = strike.kind == CompanionStrikeKind::Bolt;
	const bool isCounter = !isAssist;
	// 連携の反撃は hit/companion.json、支援は assistHitProfile の名前で選ぶ。光の弾は軽い当たり。反撃の窓の倍率は掛けない（別に数える）
	const HitFeedbackProfile& profile = isAssist ? hitProfiles_[ResolveHitProfile(companionTuning_.assistHitProfile)]
		: isBolt ? hitProfiles_[ResolveHitProfile("weak")] : companionProfile_;
	const float intensity = isAssist ? companionTuning_.assistHitIntensity : companionTuning_.counterFeedbackIntensity;

	// 敵への向き（水平）。取れなければ飛んできた向き
	const auto directionFrom = [&strike](const Vector3& enemyPosition)
	{
		Vector3 d = { enemyPosition.x - strike.center.x, 0.0f, enemyPosition.z - strike.center.z };
		const float length = std::sqrt(d.x * d.x + d.z * d.z);
		if (length < kInputEpsilon)
		{
			return strike.direction;
		}
		return Vector3{ d.x / length, 0.0f, d.z / length };
	};

	const NoiseSoldierTuning& soldierTuning = soldiers_.GetTuning();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		if (!soldier.IsAlive())
		{
			continue;
		}
		const float reach = strike.radius + soldierTuning.bodyRadius;
		if ((soldier.GetPosition() - strike.center).LengthSquared() > reach * reach)
		{
			continue;
		}
		// 位置を先に取る（ダメージで砕けても向きが取れるように）
		const Vector3 direction = directionFrom(soldier.GetPosition());
		if (soldier.TakeHit(soldierTuning, strike.damage) == NoiseSoldier::HitResult::Ignored)
		{
			continue;
		}
		// 支援の衝撃波は、生き残った敵もひるませる
		if (!isCounter && soldier.IsAlive())
		{
			soldier.ApplyParryBreak(companionTuning_.assistStaggerSec);
			skills_.AddBind(soldier.GetGameObject(), companionTuning_.assistStaggerSec);
		}
		HitContext context;
		context.attacker = nullptr;
		context.target = soldier.GetGameObject();
		context.direction = direction;
		context.intensity = intensity;
		hitPlayer_.Play(profile, context);
	}

	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		RushEnemy& rusher = rushers_.GetRusher(i);
		if (!rusher.IsAlive())
		{
			continue;
		}
		const float reach = strike.radius + rushTuning.bodyRadius;
		if ((rusher.GetPosition() - strike.center).LengthSquared() > reach * reach)
		{
			continue;
		}
		const Vector3 direction = directionFrom(rusher.GetPosition());
		if (rusher.TakeHit(rushTuning, strike.damage) == RushEnemy::HitResult::Ignored)
		{
			continue;
		}
		if (!isCounter && rusher.IsAlive())
		{
			rusher.ApplyParryBreak(companionTuning_.assistStaggerSec);
			skills_.AddBind(rusher.GetGameObject(), companionTuning_.assistStaggerSec);
		}
		HitContext context;
		context.attacker = nullptr;
		context.target = rusher.GetGameObject();
		context.direction = direction;
		context.intensity = intensity;
		hitPlayer_.Play(profile, context);
	}

	const ShooterEnemyTuning& shooterTuning = shooters_.GetTuning();
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		ShooterEnemy& shooter = shooters_.GetShooter(i);
		const float reach = strike.radius + shooterTuning.bodyRadius;
		if (!shooter.IsAlive() || (shooter.GetPosition() - strike.center).LengthSquared() > reach * reach)
		{
			continue;
		}
		const Vector3 direction = directionFrom(shooter.GetPosition());
		if (shooter.TakeHit(shooterTuning, strike.damage) == ShooterEnemy::HitResult::Ignored)
		{
			continue;
		}
		if (!isCounter && shooter.IsAlive())
		{
			shooter.ApplyParryBreak(companionTuning_.assistStaggerSec);
			skills_.AddBind(shooter.GetGameObject(), companionTuning_.assistStaggerSec);
		}
		HitContext context;
		context.attacker = nullptr;
		context.target = shooter.GetGameObject();
		context.direction = direction;
		context.intensity = intensity;
		hitPlayer_.Play(profile, context);
	}

	// ボス。反撃の窓の倍率は掛けない。崩しゲージも溜めない（崩しはパリィと反撃の窓の役目）
	if (boss_.CanBeHit() && boss_.OverlapsSphere(strike.center, strike.radius))
	{
		HitContext context;
		context.attacker = nullptr;
		context.direction = directionFrom(boss_.GetBoss().GetPosition());
		context.intensity = intensity;
		boss_.ApplyOtherHit(strike.damage, context, profile);
		// 普通の支援ではボスは縛れない。代わりに崩しを溜める
		if (isAssist)
		{
			boss_.GetBoss().AddStagger(companionTuning_.assistBossStagger);
		}
	}
}

void ArenaScene::UpdateEnemyDebug()
{
	const KCE::Input* input = KCE::Input::GetInstance();
	if (input->TriggerKey(DIK_B)) { SpawnSoldiers(1); }
	if (input->TriggerKey(DIK_N)) { SpawnSoldiers(kBurstSoldierCount); }
	if (input->TriggerKey(DIK_V)) { SpawnRusher(); }
	if (input->TriggerKey(DIK_M)) { SpawnShooter(); }
	// K はパリィに使うので、全消しは C に移した
	if (input->TriggerKey(DIK_C)) { soldiers_.ClearAll(); rushers_.ClearAll(); shooters_.ClearAll(); boss_.Despawn(); }
	// G でボスをスポーン（いたら置き換え）
	if (input->TriggerKey(DIK_G) && player_) { boss_.Spawn(player_->GetPosition()); }
	// 敵がいなくても、パリィの演出だけ試せる
	if (input->TriggerKey(DIK_P) && player_) { TriggerParrySuccess({ nullptr, player_->GetPosition() }, { 0.0f, 0.0f, 0.0f }, true); }
	if (input->TriggerKey(DIK_H) && playerStatus_)
	{
		playerStatus_->SetMaxHp(comboTuning_.playerMaxHp);
		playerStatus_->SetHp(comboTuning_.playerMaxHp);
		playerStatus_->SetAlive(true);
		playerDownLogged_ = false;
	}
}

void ArenaScene::PlanWave(const ArenaWave& wave)
{
	// 順番は SpawnWave で出す順（雑魚 → 突進型 → 射撃型）にそろえる
	telegraph_.BeginPlan();
	const Vector3 center = player_ ? player_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
	constexpr float kLimit = kArenaHalfSize - kPlayerRadius;
	size_t order = spawnCounter_;
	const auto add = [&](int count, float radius)
	{
		for (int i = 0; i < count; ++i)
		{
			const float angle = kGoldenAngle * static_cast<float>(order++);
			telegraph_.Add({ std::clamp(center.x + std::sin(angle) * radius, -kLimit, kLimit), 0.0f, std::clamp(center.z + std::cos(angle) * radius, -kLimit, kLimit) });
		}
	};
	add(wave.soldiers + wave.shields, kSpawnRingRadius);
	add(wave.rushers, kRusherSpawnRadius);
	add(wave.shooters, kShooterSpawnRadius);
}

Vector3 ArenaScene::NextSpawnPosition(float radius)
{
	const Vector3 center = player_ ? player_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
	const float angle = kGoldenAngle * static_cast<float>(spawnCounter_++);
	Vector3 position = { center.x + std::sin(angle) * radius, 0.0f, center.z + std::cos(angle) * radius };
	telegraph_.TakePosition(position);
	return position;
}

void ArenaScene::SpawnSoldiers(int count)
{
	for (int i = 0; i < count; ++i)
	{
		if (!soldiers_.Spawn(NextSpawnPosition(kSpawnRingRadius)))
		{
			break;
		}
	}
}

void ArenaScene::SpawnRusher()
{
	rushers_.Spawn(NextSpawnPosition(kRusherSpawnRadius));
}

void ArenaScene::SpawnShooter()
{
	shooters_.Spawn(NextSpawnPosition(kShooterSpawnRadius));
}

size_t ArenaScene::ResolveHitProfile(const std::string& name) const
{
	for (size_t i = 0; i < kHitProfileCount; ++i)
	{
		if (name == kHitProfileNames[i])
		{
			return i;
		}
	}
	return 0;
}

void ArenaScene::DrawCombatLines() const
{
	// 判定の線は確認用のアリーナだけ
	const bool showHitbox = comboTuning_.showHitbox && sandbox_;
	// 攻撃の判定範囲。予備動作は暗く、判定中は明るく
	if (showHitbox && player_ && (combat_.GetPhase() == AttackPhase::Anticipation || combat_.GetPhase() == AttackPhase::Active))
	{
		Vector3 center;
		float radius = 0.0f;
		combat_.GetHitSphere(player_->GetPosition(), center, radius);
		CombatDebug::DrawWireSphere(center, radius, combat_.IsHitActive() ? kHitboxActiveColor : kHitboxAnticipationColor);
	}
	if (showHitbox)
	{
		soldiers_.DrawDebug();
	}
	// 突進の予兆の線はゲームの見た目なので常に描く
	if (showHitbox)
	{
		rushers_.DrawHitboxes();
	}
	shooters_.DrawBolts(showHitbox);
	boss_.DrawLines(showHitbox);
	if (player_ && target_)
	{
		attackEditor_.DrawPreview(player_->GetPosition(), playerYaw_, target_->GetPosition());
	}

	// 頭上の HP バー
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const auto drawBar = [lines](const Vector3& position, int hp, int maxHp, const Vector4& color)
	{
		const float ratio = maxHp > 0 ? std::clamp(static_cast<float>(hp) / static_cast<float>(maxHp), 0.0f, 1.0f) : 0.0f;
		const float left = position.x - kHpBarWidth * 0.5f;
		const Vector3 a = { left, kHpBarHeight, position.z };
		lines->DrawLine(a, { left + kHpBarWidth, kHpBarHeight, position.z }, kHpBarBackColor);
		if (ratio > 0.0f)
		{
			lines->DrawLine(a, { left + kHpBarWidth * ratio, kHpBarHeight, position.z }, color);
		}
	};
	if (player_ && playerStatus_ && !bossDefeated_)
	{
		drawBar(player_->GetPosition(), playerStatus_->GetHp(), playerStatus_->GetMaxHp(), kPlayerHpColor);
	}
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		const NoiseSoldier& s = soldiers_.GetSoldier(i);
		if (s.IsAlive())
		{
			drawBar(s.GetPosition(), s.GetHp(), soldiers_.GetTuning().maxHp, kEnemyHpColor);
		}
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		const RushEnemy& r = rushers_.GetRusher(i);
		if (r.IsAlive())
		{
			drawBar(r.GetPosition(), r.GetHp(), rushers_.GetTuning().maxHp, kRusherHpColor);
		}
	}
	for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
	{
		const ShooterEnemy& s = shooters_.GetShooter(i);
		if (s.IsAlive())
		{
			drawBar(s.GetPosition(), s.GetHp(), shooters_.GetTuning().maxHp, kShooterHpColor);
		}
	}
}

void ArenaScene::DrawComboBranchLines() const
{
	if (!player_)
	{
		return;
	}
	const Vector3 pos = player_->GetPosition();
	if (combat_.IsSweepReady() && !combat_.IsBusy())
	{
		DrawCircleXZ({ pos.x, kRingHeight, pos.z }, kSweepReadyRadius, kSweepReadyColor);
	}

	const size_t move = combat_.GetMoveIndex();
	const bool active = combat_.IsHitActive();
	if ((move != ComboTuning::kSweep && move != ComboTuning::kThrust) || (!active && combat_.GetPhase() != AttackPhase::Recovery))
	{
		return;
	}
	// 判定の間に伸びて、後隙で薄れる
	const float grow = active ? combat_.GetPhaseProgress() : 1.0f;
	const float fade = active ? 1.0f : 1.0f - combat_.GetPhaseProgress() / kSlashFadeRatio;
	if (fade <= 0.0f)
	{
		return;
	}
	const auto colorAt = [fade](float edge, float tail)
	{
		const float k = fade * tail;
		return Vector4{ (kSlashDeepColor.x + (kSlashEdgeColor.x - kSlashDeepColor.x) * edge) * k, (kSlashDeepColor.y + (kSlashEdgeColor.y - kSlashDeepColor.y) * edge) * k,
			(kSlashDeepColor.z + (kSlashEdgeColor.z - kSlashDeepColor.z) * edge) * k, 1.0f };
	};
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const ComboStepTuning& step = combat_.GetStep();
	if (move == ComboTuning::kSweep)
	{
		const float swept = kTwoPi * (kSweepStartRatio + (1.0f - kSweepStartRatio) * grow);
		const float head = combat_.GetYaw() + swept;
		const float length = (std::min)(kSweepTailRadians, swept);
		const auto pointAt = [&](float angle, float radius)
		{
			return Vector3{ pos.x + std::sin(angle) * radius, kSweepHeight + std::sin(angle - combat_.GetYaw()) * radius * kSweepTilt, pos.z + std::cos(angle) * radius };
		};
		for (int lane = 0; lane < kSweepLanes; ++lane)
		{
			const float depth = static_cast<float>(lane) / static_cast<float>(kSweepLanes - 1);
			const float radius = step.hitRadius * (kSweepInnerRatio + (kSweepOuterRatio - kSweepInnerRatio) * depth);
			for (int i = 0; i < kSweepSegments; ++i)
			{
				const float back0 = static_cast<float>(i) / static_cast<float>(kSweepSegments);
				const float back1 = static_cast<float>(i + 1) / static_cast<float>(kSweepSegments);
				// 刃先に近いほど明るく、尾へ向かって暗くする
				lines->DrawLine(pointAt(head - length * back0, radius), pointAt(head - length * back1, radius), colorAt(depth * depth * depth, 1.0f - back0));
			}
		}
		return;
	}
	const Vector3 direction = combat_.GetDirection();
	const Vector3 side = { direction.z, 0.0f, -direction.x };
	const Vector3 tip = Vector3{ pos.x, kThrustHeight, pos.z } + direction * (step.hitForwardOffset + step.hitRadius);
	for (int i = 0; i < kThrustLines; ++i)
	{
		const float angle = kTwoPi * static_cast<float>(i) / static_cast<float>(kThrustLines);
		const float spread = kThrustSpread * (i % 2 == 0 ? 1.0f : 0.5f);
		const Vector3 tail = tip - direction * (step.advanceDistance * grow + step.hitForwardOffset) + side * (std::cos(angle) * spread) + Vector3{ 0.0f, std::sin(angle) * spread, 0.0f };
		lines->DrawLine(tail, tip, colorAt(i % 2 == 0 ? 0.3f : 1.0f, 1.0f));
	}
}

void ArenaScene::DrawAttackCues()
{
	// 必殺の時間停止では合図も止まったまま残るので、見せ場の間は出さない
	if (skills_.GetPhase() == PlayerSkills::Phase::Final || success_.HidesCues())
	{
		return;
	}
	// 金は「光ってから押せばぎりぎり」、赤はジャスト回避の窓の始まりに出す
	attackCue_.SetLead(GetCueLead());
	soldiers_.DrawCue(attackCue_);
	rushers_.DrawCue(attackCue_);
	if (player_)
	{
		shooters_.DrawCue(attackCue_, player_->GetPosition());
	}
	boss_.DrawCue(attackCue_);
}

void ArenaScene::DrawTransparent(KCE::CameraManager* camera)
{
	// 床の範囲と合図の光。半透明の設定が済んでいる最初に描く
	// 攻撃のエフェクトを先に描いて、合図を必ず上に重ねる
	attackFx_.DrawSurfaces();
	union_.DrawSurfaces();
	attackCue_.DrawSurfaces();
	entrance_.DrawSurfaces();
	telegraph_.DrawSurfaces();
	BaseScene::DrawTransparent(camera);
}

void ArenaScene::Draw3D()
{
	// 攻撃エディタのプレビューも面を並べるので、いちばん先に空にする
	attackCue_.BeginDraw();
	// 負けた後は、敵の予告も攻撃の形も出さない
	if (!defeat_.IsActive())
	{
		attackFx_.BuildSurfaces();
	}
	union_.BuildSurfaces();
	DrawArenaLines();
	entrance_.DrawLines();
	telegraph_.DrawLines();
	// 必殺の間は、敵の体力バーと予兆も出さない
	if (skills_.GetPhase() != PlayerSkills::Phase::Final)
	{
		DrawCombatLines();
	}
	if (!defeat_.IsActive())
	{
		DrawAttackCues();
		DrawComboBranchLines();
		DrawJustDodgeLines();
		DrawParryLines();
	}
	if (!finalShow_.IsHudHidden())
	{
		companion_.DrawLines();
	}
	if (endingSec_ >= 0.0f)
	{
		clearShow_.DrawLines(endingSec_, companion_.GetEndingPosition());
	}
	soldiers_.DrawShields();
	skills_.DrawLines();
	playerModel_.DrawSlashTrail();
	playerModel_.DrawDamageLines();
	hitPlayer_.Draw3D();
}

void ArenaScene::Draw2D()
{
	// 体力・ボス・支援・コンボの HUD（旧 ImGui のボス表示は BossEncounter::DrawHud。呼ばなくなった）
	// メニューと結果の後ろには出さない
	if (!cinematics_.Draw() && menuKind_ == MenuKind::None)
	{
		hud_.Draw();
		telegraph_.Draw2D();
	}
	menu_.Draw();
	resultScreen_.Draw();
	passage_.Draw();

#ifdef USE_IMGUI
	// 支援スキルの状態（Q / Y）。旧表示。新しい HUD に置き換えたので既定は出さない
	if (kUseLegacyAssistHud)
	{
		ImDrawList* assistList = ImGui::GetForegroundDrawList();
		const ImGuiViewport* assistViewport = ImGui::GetMainViewport();
		ImFont* assistFont = ImGui::GetFont();
		char assistText[48];
		const bool ready = companion_.GetCooldownRemaining() <= 0.0f;
		if (ready)
		{
			snprintf(assistText, sizeof(assistText), "ASSIST [Q / Y]  READY");
		}
		else
		{
			snprintf(assistText, sizeof(assistText), "ASSIST [Q / Y]  %.1fs", companion_.GetCooldownRemaining());
		}
		const ImVec2 assistSize = assistFont->CalcTextSizeA(kHudAssistFontSize, FLT_MAX, 0.0f, assistText);
		const ImVec2 assistPos = { assistViewport->Pos.x + (assistViewport->Size.x - assistSize.x) * 0.5f, assistViewport->Pos.y + assistViewport->Size.y * kHudAssistY };
		assistList->AddText(assistFont, kHudAssistFontSize, { assistPos.x + 2.0f, assistPos.y + 2.0f }, IM_COL32(0, 0, 0, 200), assistText);
		assistList->AddText(assistFont, kHudAssistFontSize, assistPos, ready ? IM_COL32(140, 230, 255, 255) : IM_COL32(150, 150, 170, 255), assistText);
	}

#endif
}

void ArenaScene::DrawJustDodgeLines() const
{
	if (!player_)
	{
		return;
	}
	const Vector3 pos = player_->GetPosition();
	const Vector3 ground = { pos.x, kRingHeight, pos.z };

	// 成立の輪。広がりながら消える
	const float since = justDodge_.GetSinceTrigger();
	if (since < kBurstRingSec)
	{
		const float t = since / kBurstRingSec;
		const float fade = 1.0f - t;
		DrawCircleXZ(ground, kBurstRingStartRadius + kBurstRingGrow * t, { kBurstRingColor.x * fade, kBurstRingColor.y * fade, kBurstRingColor.z * fade, 1.0f });
	}
	// 反撃の窓の残り。足元の金色の弧が縮んでいく
	if (IsCounterActive())
	{
		DrawCircleXZ(ground, kCounterRingRadius, kCounterRingColor, GetCounterRatio());
	}

	// 窓の可視化（デバッグ）。窓が開いている敵の攻撃を、プレイヤーの状況で色分けする
	if (!dodgeTuning_.showJustWindow || !sandbox_)
	{
		return;
	}
	const bool invincible = dodge_.IsInvincible();
	const float margin = kPlayerRadius + dodgeTuning_.justMarginMeters;
	const auto windowColor = [&](float distance, float radius)
	{
		if (distance > radius + margin)
		{
			return kWindowFarColor;
		}
		return invincible ? kWindowReadyColor : kWindowNearColor;
	};
	const auto inWindow = [&](float timeToActive)
	{
		return timeToActive <= dodgeTuning_.justBeforeSec && timeToActive >= -dodgeTuning_.justAfterSec;
	};

	const NoiseSoldierTuning& soldierTuning = soldiers_.GetTuning();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		float timeToActive = 0.0f;
		Vector3 center;
		float radius = 0.0f;
		if (soldiers_.GetSoldier(i).GetThreat(soldierTuning, timeToActive, center, radius) && inWindow(timeToActive))
		{
			const float distance = DistanceToSegmentXZ(pos, center, center);
			// 攻撃の球より一回り大きく描いて、デバッグの判定線と重ならないようにする
			CombatDebug::DrawWireSphere(center, radius + margin, windowColor(distance, radius));
		}
	}
	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		float timeToActive = 0.0f;
		Vector3 a;
		Vector3 b;
		float radius = 0.0f;
		if (rushers_.GetRusher(i).GetThreat(rushTuning, timeToActive, a, b, radius) && inWindow(timeToActive))
		{
			const Vector4 color = windowColor(DistanceToSegmentXZ(pos, a, b), radius);
			// 突進の通り道の両側（幅 = 半径 + 余白）を線で描く
			KCE::LineManager* lines = KCE::LineManager::GetInstance();
			const float dx = b.x - a.x;
			const float dz = b.z - a.z;
			const float length = std::sqrt(dx * dx + dz * dz);
			if (length > kInputEpsilon)
			{
				const float sx = dz / length * (radius + margin);
				const float sz = -dx / length * (radius + margin);
				lines->DrawLine({ a.x + sx, kRingHeight, a.z + sz }, { b.x + sx, kRingHeight, b.z + sz }, color);
				lines->DrawLine({ a.x - sx, kRingHeight, a.z - sz }, { b.x - sx, kRingHeight, b.z - sz }, color);
			}
		}
	}
}

void ArenaScene::DrawArenaLines() const
{
	// ステージの飾りが有効なら、魔法陣と縁の線に置き換える
	if (stageField_.IsEnabled())
	{
		stageField_.DrawLines();
		corruption_.DrawLines(sceneManager_->GetCameraManager()->GetActiveCamera()->GetViewProjectionMatrix());
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	// グリッド（XZ 平面）
	for (float v = -kArenaHalfSize; v <= kArenaHalfSize + 0.001f; v += kGridSpacing)
	{
		lines->DrawLine({ -kArenaHalfSize, kGridLift, v }, { kArenaHalfSize, kGridLift, v }, kGridColor);
		lines->DrawLine({ v, kGridLift, -kArenaHalfSize }, { v, kGridLift, kArenaHalfSize }, kGridColor);
	}
	// 外周を下と上の2周で囲う
	const Vector3 corners[4] = {
		{ -kArenaHalfSize, 0.0f, -kArenaHalfSize }, { kArenaHalfSize, 0.0f, -kArenaHalfSize },
		{ kArenaHalfSize, 0.0f, kArenaHalfSize }, { -kArenaHalfSize, 0.0f, kArenaHalfSize },
	};
	for (int i = 0; i < 4; ++i)
	{
		Vector3 a = corners[i];
		Vector3 b = corners[(i + 1) % 4];
		a.y = b.y = kGridLift;
		lines->DrawLine(a, b, kBorderColor);
		a.y = b.y = kBorderTopHeight;
		lines->DrawLine(a, b, kBorderColor);
		lines->DrawLine({ a.x, kGridLift, a.z }, { a.x, kBorderTopHeight, a.z }, kBorderColor);
	}
}

void ArenaScene::DrawDebugImGui()
{
#ifdef USE_IMGUI
	ImGui::TextUnformatted("移動: WASD / 矢印 / 左スティック   シェイク: 数字キー 1〜3   ヒット演出: 数字キー 4〜6");
	ImGui::TextUnformatted("攻撃: J / マウス左 / パッド X   敵: B=1体 N=3体 V=突進型 M=射撃型 G=ボス C=全消し H=プレイヤー全回復");
	ImGui::TextUnformatted("回避: スペース / 左シフト / パッド A（敵の攻撃の直前に避けるとジャスト回避）");
	ImGui::TextUnformatted("パリィ: K / マウス右 / パッド B・LB（敵の攻撃の窓に構えを重ねる）   P=パリィの演出テスト");
	ImGui::TextUnformatted("お供の支援: Q / パッド Y（最寄りの敵へ飛んで衝撃波。クールダウンあり）");
	// Release はポーズの設定画面で持ち替える。ここは確認用
	if (ImGui::BeginCombo("武器", kWeapons[static_cast<size_t>(weapon_)].label))
	{
		for (size_t i = 0; i < kWeapons.size(); ++i)
		{
			if (ImGui::Selectable(kWeapons[i].label, static_cast<int>(i) == weapon_))
			{
				GameSettings::Values values = GameSettings::GetInstance().Get();
				values.weapon = static_cast<int>(i);
				GameSettings::GetInstance().Set(values);
			}
		}
		ImGui::EndCombo();
	}
	attackEditor_.DrawImGui();
	if (ImGui::CollapsingHeader("ステージ1のフィールド"))
	{
		ImGui::PushID("stageField");
		stageField_.DrawImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("世界の壊れ具合"))
	{
		ImGui::PushID("corruption");
		corruption_.DrawImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("剣の光"))
	{
		ImGui::PushID("swordLight");
		swordLight_.GetTuning().DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("戦闘（コンボ・ノイズ兵）", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (playerStatus_)
		{
			ImGui::Text("プレイヤー HP: %d / %d%s", playerStatus_->GetHp(), playerStatus_->GetMaxHp(), playerStatus_->IsAlive() ? "" : "   ** HP 0 **");
		}
		static constexpr const char* kPhaseNames[] = { "Idle", "Anticipation", "Active", "Recovery" };
		ImGui::Text("攻撃: %s  段 %d  敵 %d 体", kPhaseNames[static_cast<int>(combat_.GetPhase())], static_cast<int>(combat_.GetMoveIndex()) + 1, static_cast<int>(soldiers_.GetAliveCount()));
		if (ImGui::Button("敵を1体出す")) { SpawnSoldiers(1); }
		ImGui::SameLine();
		if (ImGui::Button("3体")) { SpawnSoldiers(kBurstSoldierCount); }
		ImGui::SameLine();
		if (ImGui::Button("突進型")) { SpawnRusher(); }
		ImGui::SameLine();
		if (ImGui::Button("射撃型")) { SpawnShooter(); }
		ImGui::SameLine();
		if (ImGui::Button("全部消す（C）")) { soldiers_.ClearAll(); rushers_.ClearAll(); shooters_.ClearAll(); }
		ImGui::SameLine();
		if (ImGui::Button("HP全回復") && playerStatus_)
		{
			playerStatus_->SetHp(comboTuning_.playerMaxHp);
			playerStatus_->SetAlive(true);
			playerDownLogged_ = false;
		}
		for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
		{
			const NoiseSoldier& s = soldiers_.GetSoldier(i);
			if (s.IsActive())
			{
				ImGui::Text("  敵%d: %s  HP %d", static_cast<int>(i), s.GetStateName(), s.GetHp());
			}
		}
		for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
		{
			const RushEnemy& r = rushers_.GetRusher(i);
			if (r.IsActive())
			{
				ImGui::Text("  突進%d: %s  HP %d", static_cast<int>(i), r.GetStateName(), r.GetHp());
			}
		}
		for (size_t i = 0; i < shooters_.GetShooterCount(); ++i)
		{
			const ShooterEnemy& s = shooters_.GetShooter(i);
			if (s.IsActive())
			{
				ImGui::Text("  射撃%d: %s  HP %d", static_cast<int>(i), s.GetStateName(), s.GetHp());
			}
		}
		boss_.DrawImGui();
		if (ImGui::TreeNode("コンボの調整値"))
		{
			ImGui::PushID("combo");
			comboTuning_.DrawTuningImGui();
			ImGui::PopID();
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("ノイズ兵の調整値"))
		{
			ImGui::PushID("soldier");
			soldiers_.GetTuning().DrawTuningImGui();
			ImGui::PopID();
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("スキルの調整値（ゲージ・抜刀突進・必殺技）"))
		{
			skillTuning_.DrawTuningImGui();
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("体の押し離しの調整値"))
		{
			ImGui::PushID("separation");
			separation_.GetTuning().DrawTuningImGui();
			ImGui::PopID();
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("ノイズ兵の行動グラフ"))
		{
			ImGui::PushID("soldierBehavior");
			soldiers_.DrawBehaviorImGui();
			ImGui::PopID();
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("突進型の調整値"))
		{
			ImGui::PushID("rusher");
			rushers_.GetTuning().DrawTuningImGui();
			ImGui::PopID();
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("射撃型の調整値"))
		{
			ImGui::PushID("shooter");
			shooters_.GetTuning().DrawTuningImGui();
			ImGui::PopID();
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("パリィの調整値"))
		{
			static constexpr const char* kParryPhaseNames[] = { "Idle", "Stance", "Recovery" };
			ImGui::Text("パリィ: %s%s  進み %.2f", kParryPhaseNames[static_cast<int>(parry_.GetPhase())], parry_.IsWhiffRecovery() ? "（空振り）" : "", parry_.GetPhaseProgress());
			ImGui::Text("反撃の窓: パリィ %.2f 秒（x%.1f） / 全体の倍率 x%.1f", parry_.GetCounterRemaining(), parry_.GetDamageMultiplier(), GetCounterMultiplier());
			if (ImGui::Button("パリィを発動（テスト。P キーも同じ）") && player_)
			{
				TriggerParrySuccess({ nullptr, player_->GetPosition() }, { 0.0f, 0.0f, 0.0f }, true);
			}
			ImGui::SameLine();
			if (ImGui::Button("構えを解く"))
			{
				parry_.Reset();
			}
			ImGui::PushID("parry");
			parryTuning_.DrawTuningImGui();
			ImGui::PopID();
			if (ImGui::TreeNode("パリィの演出（ヒットストップ・フラッシュ・シェイク・振動。JSON: hit/parry.json）"))
			{
				if (ImGui::Button("Save"))
				{
					SaveHitFeedbackProfile(parryPath_.data(), parryProfile_);
				}
				ImGui::SameLine();
				if (ImGui::Button("Load"))
				{
					LoadHitFeedbackProfile(parryPath_.data(), parryProfile_);
				}
				ImGui::InputText("パス", parryPath_.data(), kParryPathLength);
				DrawHitFeedbackProfileImGui(parryProfile_);
				ImGui::TreePop();
			}
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("お供の調整値"))
		{
			static constexpr const char* kCompanionStateNames[] = { "Follow", "Guard", "Brace", "Dash", "Strike", "Return", "Bind" };
			ImGui::Text("お供: %s", kCompanionStateNames[static_cast<int>(companion_.GetState())]);
			ImGui::ProgressBar(1.0f - companion_.GetCooldownRatio(), ImVec2(-1.0f, 0.0f), companion_.GetCooldownRemaining() > 0.0f ? "支援クールダウン" : "支援 READY");
			ImGui::Text("支援クールダウン残り %.1f 秒", companion_.GetCooldownRemaining());
			ImGui::Text("ボス戦のたまり %d / %d%s", companion_.GetCharge(), companion_.GetChargeMax(), companion_.IsBindReady() ? "（縛れる）" : "");
			if (ImGui::Button("支援を発動（テスト。Q キーも同じ）"))
			{
				companion_.RequestAssist();
			}
			ImGui::SameLine();
			if (ImGui::Button("クールダウンをリセット"))
			{
				companion_.ResetCooldown();
			}
			if (ImGui::Button("パリィ連携を発動（テスト）"))
			{
				companion_.OnParrySuccess();
			}
			ImGui::SameLine();
			if (ImGui::Button("お供を主人公のそばへ戻す") && player_)
			{
				companion_.Reset(player_->GetPosition());
			}
			if (ImGui::Button("喜ぶ")) { companion_.PlayEmote(CompanionEmote::Joy); }
			ImGui::SameLine();
			if (ImGui::Button("驚く")) { companion_.PlayEmote(CompanionEmote::Surprise); }
			ImGui::SameLine();
			if (ImGui::Button("宙返り")) { companion_.PlayEmote(CompanionEmote::Victory); }
			ImGui::PushID("companion");
			companionTuning_.DrawTuningImGui();
			ImGui::PopID();
			if (ImGui::TreeNode("連携の反撃の演出（JSON: hit/companion.json。支援は weak / medium / strong から選ぶ）"))
			{
				if (ImGui::Button("Save"))
				{
					SaveHitFeedbackProfile(companionPath_.data(), companionProfile_);
				}
				ImGui::SameLine();
				if (ImGui::Button("Load"))
				{
					LoadHitFeedbackProfile(companionPath_.data(), companionProfile_);
				}
				ImGui::InputText("パス", companionPath_.data(), kCompanionPathLength);
				DrawHitFeedbackProfileImGui(companionProfile_);
				ImGui::TreePop();
			}
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("成功の演出（パリィ・ジャスト回避・反撃の1発目）"))
		{
			success_.GetTuning().DrawTuningImGui();
			if (ImGui::TreeNode("早めのパリィ（JSON: hit/parry_early.json）"))
			{
				if (ImGui::Button("Save"))
				{
					SaveHitFeedbackProfile(kParryEarlyHitPath, parryEarlyProfile_);
				}
				ImGui::SameLine();
				if (ImGui::Button("Load"))
				{
					LoadHitFeedbackProfile(kParryEarlyHitPath, parryEarlyProfile_);
				}
				DrawHitFeedbackProfileImGui(parryEarlyProfile_);
				ImGui::TreePop();
			}
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("回避・ジャスト回避の調整値"))
		{
			static constexpr const char* kDodgePhaseNames[] = { "Idle", "Dodge", "Recovery" };
			ImGui::Text("回避: %s  無敵: %s  クールダウン残り %.2f", kDodgePhaseNames[static_cast<int>(dodge_.GetPhase())], dodge_.IsInvincible() ? "ON" : "off", dodge_.GetCooldown());
			ImGui::Text("敵の時計の倍率 %.2f  スロー %s  反撃の窓 %.2f 秒（ダメージ x%.1f）", justDodge_.GetEnemyScale(), justDodge_.IsSlowActive() ? "中" : "なし", justDodge_.GetCounterRatio() * dodgeTuning_.counterWindowSec, justDodge_.GetDamageMultiplier());
			if (ImGui::Button("ジャスト回避を発動（テスト）") && player_)
			{
				dodgeFrom_ = player_->GetPosition();
				dodgeFromYaw_ = playerYaw_;
				TriggerJustDodge({ nullptr, dodgeFrom_, kPlayerRadius });
			}
			ImGui::SameLine();
			if (ImGui::Button("スローと反撃を止める"))
			{
				justDodge_.Reset();
			}
			ImGui::PushID("dodge");
			dodgeTuning_.DrawTuningImGui();
			ImGui::PopID();
			if (ImGui::TreeNode("ジャスト回避の演出（振動・シェイク。JSON: hit/just_dodge.json）"))
			{
				if (ImGui::Button("Save"))
				{
					SaveHitFeedbackProfile(justDodgePath_.data(), justDodgeProfile_);
				}
				ImGui::SameLine();
				if (ImGui::Button("Load"))
				{
					LoadHitFeedbackProfile(justDodgePath_.data(), justDodgeProfile_);
				}
				ImGui::InputText("パス", justDodgePath_.data(), kJustDodgePathLength);
				DrawHitFeedbackProfileImGui(justDodgeProfile_);
				ImGui::TreePop();
			}
			ImGui::TreePop();
		}
	}
	if (ImGui::CollapsingHeader("プレイヤーの人型モデル（切り替えの秒数・速さ）"))
	{
		ImGui::PushID("playerModel");
		if (!playerModel_.IsAvailable())
		{
			ImGui::TextUnformatted("モデルを読めていないので、立方体のまま動いている");
		}
		playerModel_.GetTuning().DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("本編の進行（ウェーブ）"))
	{
		ImGui::PushID("flow");
		flowTuning_.DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("プレイヤーの移動", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::PushID("move");
		moveTuning_.DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("敵の攻撃の合図（「！」・縮む輪・足元の範囲）"))
	{
		ImGui::PushID("attackCue");
		attackCue_.GetTuning().DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("敵の攻撃のエフェクト"))
	{
		ImGui::PushID("attackFx");
		attackFx_.GetTuning().DrawTuningImGui();
		bool layered = EffectLayers::GetInstance().IsEnabled();
		if (ImGui::Checkbox("層を重ねた演出（切ると前の演出）", &layered))
		{
			EffectLayers::GetInstance().SetEnabled(layered);
		}
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("HUD（体力・ボス・支援・コンボ）"))
	{
		ImGui::PushID("hud");
		hud_.DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("三人称カメラ", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::PushID("camera");
		cameraTuning_.DrawTuningImGui();
		ImGui::Text("今の yaw: %.1f 度 / pitch: %.1f 度", cameraController_.GetYawDegrees(cameraTuning_), cameraController_.GetPitchDegrees(cameraTuning_));
		if (ImGui::Button("カメラを背後へ戻す"))
		{
			cameraController_.RequestReset();
		}
		ImGui::TextUnformatted("回す: 右スティック / Z X T F / F1・F2 でマウスカメラ。戻す: R / R3");
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("シェイク（JSON を編集して保存 → ボタンで再読込して再生）"))
	{
		for (size_t i = 0; i < shakeProfiles_.size(); ++i)
		{
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Button(kShakeLabels[i]))
			{
				TriggerShake(i);
			}
			ImGui::SameLine();
			const KCE::ShakeProfile& p = shakeProfiles_[i];
			ImGui::Text("位置 %.2f / 回転 %.2f / %.2f 秒 / %.0f Hz", p.positionIntensity, p.rotationIntensity, p.duration, p.frequency);
			ImGui::PopID();
		}
	}
	if (ImGui::CollapsingHeader("ヒット演出（4〜6 で的に撃つ）", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::SliderFloat("強さ(0〜1)", &hitIntensity_, 0.0f, 1.0f);
		if (ImGui::Button("的を戻す"))
		{
			ResetTarget();
		}
		ImGui::SameLine();
		ImGui::Text("動いているフラッシュ: %d", static_cast<int>(hitPlayer_.GetActiveFlashCount()));
		for (size_t i = 0; i < kHitProfileCount; ++i)
		{
			ImGui::PushID(static_cast<int>(100 + i));
			if (ImGui::TreeNode(kHitLabels[i]))
			{
				if (ImGui::Button("撃つ"))
				{
					TriggerHit(i);
				}
				ImGui::SameLine();
				if (ImGui::Button("Save"))
				{
					SaveHitFeedbackProfile(hitPaths_[i].data(), hitProfiles_[i]);
				}
				ImGui::SameLine();
				if (ImGui::Button("Load"))
				{
					LoadHitFeedbackProfile(hitPaths_[i].data(), hitProfiles_[i]);
				}
				// パスを書き換えて Load / Save すれば、別ファイルと Before/After を比べられる
				ImGui::InputText("パス", hitPaths_[i].data(), kHitPathLength);
				DrawHitFeedbackProfileImGui(hitProfiles_[i]);
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
	}
#endif
}

void ArenaScene::UpdateHud()
{
	HudFrame frame;
	if (playerStatus_)
	{
		frame.player.visible = true;
		frame.player.hp = playerStatus_->GetHp();
		frame.player.maxHp = (std::max)(playerStatus_->GetMaxHp(), 1);
	}
	boss_.FillHudState(frame.boss);
	if (camera_ && frame.boss.active)
	{
		GameHud::PlaceOnScreen(camera_->GetViewProjectionMatrix(), boss_.GetBoss().GetPosition() + Vector3{ 0.0f, kBossHudHeight, 0.0f }, frame.boss);
	}
	frame.cinematic = boss_.GetCinematicOverlay();
	frame.assist.visible = true;
	frame.assist.remainingSec = companion_.GetCooldownRemaining();
	frame.assist.remain01 = companion_.GetCooldownRatio();
	frame.assist.chargeMax = companion_.UsesCharge() ? companion_.GetChargeMax() : 0;
	frame.assist.charge = companion_.GetCharge();
	frame.assist.bindReady = companion_.IsBindReady();
	frame.assist.windowSec = companion_.GetBindWindowRemaining();
	frame.assist.window01 = companionTuning_.bindWindowSec > 0.0f ? frame.assist.windowSec / companionTuning_.bindWindowSec : 0.0f;
	// 最初は大きく出して、防げるようになったら小さくする（設定で出しっぱなし・出さないも選べる）
	const CueMode cueMode = static_cast<CueMode>(GameSettings::GetInstance().Get().cueMode);
	frame.defendCue = lessons_.Filter(defendCue_, cueMode);
	frame.defendCueCompact = lessons_.IsCompact(cueMode);
	frame.hidden = cinematics_.IsBusy();
	frame.defeat01 = defeat_.GetDark01();
	frame.defeated = defeat_.IsActive();
	frame.keepCombo = boss_.GetBoss().IsCollapsed();
	// とどめから結果画面までは、合間にも出さない
	bossDefeated_ = !sandbox_ && (bossDefeated_ || boss_.GetBoss().IsDefeated());
	frame.finished = bossDefeated_;
	frame.skill = { true, skills_.GetGauge01(), skills_.CanDash(), skills_.CanFinal() };
	frame.finalShow = { finalShow_.IsHudHidden(), finalShow_.GetTitleAlpha() };
	frame.counter = { IsCounterActive(), GetCounterMultiplier(), GetCounterRemainingSec() };
	frame.boss.quiet = frame.counter.active;
	hud_.Update(frame);
}
