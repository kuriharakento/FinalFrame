#include "TutorialScene.h"
#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

#include "base/Camera.h"
#include "camera/FollowCameraController.h"
#include "base/Logger.h"
#include "combat/CombatDebugDraw.h"
#include "engine/base/PathManager.h"
#include "engine/scene/factory/SceneFactory.h"
#include "feedback/GameClockNames.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/component/action/common/StatusComponent.h"
#include "gameobject/manager/GameObjectManager.h"
#include "input/GameInput.h"
#include "input/Input.h"
#include "manager/graphics/LineManager.h"
#include "manager/scene/CameraManager.h"
#include "scene/manager/SceneManager.h"
#include "scene/play/PlaySettings.h"
#include "ui/InputDevice.h"
#include "time/TimeManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "manager/editor/DebugUIManager.h"
#endif

REGISTER_SCENE(TutorialScene);

namespace
{
using KCE::Vector3;
using KCE::Vector4;

// 出口を抜けたあとに移るシーン名。将来ステージ1になったらここだけ変える
constexpr char kNextSceneName[] = "Arena";
constexpr char kRetrySceneName[] = "Tutorial";
constexpr char kTitleSceneName[] = "Title";
constexpr KCE::Vector4 kPauseColor = { 0.35f, 0.95f, 1.0f, 1.0f };

// JSON
constexpr char kTuningPath[] = "json/tutorial/tutorial_tuning.json";
constexpr char kStepsPath[] = "json/tutorial/tutorial_steps.json";
constexpr char kMoveTuningPath[] = "json/arena/player_move.json";
constexpr char kCameraTuningPath[] = "json/arena/follow_camera.json";
constexpr char kComboPath[] = "json/arena/combo.json";
constexpr char kDodgePath[] = "json/arena/dodge.json";
constexpr char kParryPath[] = "json/arena/parry_easy.json";
constexpr char kAttackCuePath[] = "json/arena/attack_cue.json";
constexpr char kJustDodgeHitPath[] = "json/arena/hit/just_dodge.json";
constexpr char kParryHitPath[] = "json/arena/hit/parry.json";
constexpr char kParryEarlyHitPath[] = "json/arena/hit/parry_early.json";
constexpr char kHitPaths[3][40] = {
	"json/arena/hit/weak.json",
	"json/arena/hit/medium.json",
	"json/arena/hit/strong.json",
};
// ヒット演出のプロファイル名（コンボ・敵の JSON の hitProfile と合わせる）。kHitPaths と同じ並び
constexpr const char* kHitProfileNames[3] = { "weak", "medium", "strong" };

// 数値
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kStopSpeedEpsilon = 0.05f;
constexpr float kInputEpsilon = 0.01f;
constexpr float kMinDelta = 1e-5f;

// 反撃の1発目で、敵がこれより遠ければ突きで追う（m）
constexpr float kCounterChaseMeters = 2.6f;

// 部屋
constexpr float kFloorThickness = 0.2f;
constexpr Vector4 kFloorColor = { 0.022f, 0.027f, 0.036f, 1.0f };
// プレイヤーの開始位置（出口の反対側の壁から）
constexpr float kPlayerStartFromWall = 2.5f;

// プレイヤー
constexpr char kPlayerModelPath[] = "json/arena/player_model.json";
constexpr Vector3 kPlayerScale = { 0.5f, 0.9f, 0.5f };
constexpr Vector4 kPlayerColor = { 0.9f, 0.9f, 1.0f, 1.0f };
constexpr Vector3 kNoseLocalPosition = { 0.0f, 0.2f, 1.2f };
constexpr Vector3 kNoseLocalScale = { 0.4f, 0.3f, 0.5f };
constexpr Vector4 kNoseColor = { 1.0f, 0.4f, 0.2f, 1.0f };
constexpr float kPlayerRadius = 0.5f;
// 構えの盾を出す、主人公からの距離（m）
constexpr float kGuardShieldDistance = 0.9f;
// 盾の中心を体の中心から上げる高さ（m）。下の端が床に沈まない
constexpr float kGuardShieldLift = 0.7f;
constexpr float kPlayerAirResistance = 0.92f;
constexpr Vector3 kAnticipationScaleDelta = { 0.12f, -0.18f, -0.12f };
constexpr Vector3 kActiveScaleRatio = { 0.8f, 0.85f, 1.7f };
constexpr Vector4 kPlayerStrikeColor = { 2.5f, 2.5f, 1.6f, 1.0f };
constexpr Vector4 kPlayerDodgeColor = { 0.4f, 2.0f, 3.0f, 1.0f };
constexpr Vector3 kDodgeScaleRatio = { 0.7f, 0.8f, 1.6f };
constexpr Vector4 kPlayerParryColor = { 2.2f, 2.6f, 3.2f, 1.0f };
constexpr Vector3 kParryScaleRatio = { 1.3f, 0.75f, 0.9f };
constexpr Vector4 kPlayerWhiffColor = { 0.35f, 0.35f, 0.5f, 1.0f };

// 敵
constexpr float kSpawnCandidateRatio = 0.55f;
constexpr float kPreferredSpawnDistance = 5.5f;
// カメラの後ろになる候補を後回しにする重み（m）。攻撃の光が見えない所から始めない
constexpr float kBehindCameraPenalty = 20.0f;
constexpr float kDodgeThreatRange = 4.5f;
constexpr float kHpBarHeight = 2.4f;
constexpr float kHpBarWidth = 1.0f;
constexpr Vector4 kHpBarBackColor = { 0.1f, 0.1f, 0.1f, 1.0f };
constexpr Vector4 kEnemyHpColor = { 1.4f, 0.3f, 0.3f, 1.0f };
constexpr Vector4 kHitboxAnticipationColor = { 0.3f, 0.5f, 0.6f, 1.0f };
constexpr Vector4 kHitboxActiveColor = { 1.5f, 1.8f, 0.4f, 1.0f };
constexpr float kCounterIntensityBonus = 0.3f;
// 金と赤が混ざる手順で、出す順番（防いだ回数で進む）。間違えたら同じ色をもう一度
constexpr TutorialEnemyKind kMixedOrder[] = { TutorialEnemyKind::Rusher, TutorialEnemyKind::Soldier, TutorialEnemyKind::Soldier, TutorialEnemyKind::Rusher };

// 間違えたときの短い文。赤にパリィは本編と同じ文
constexpr char kHintRedParried[] = "赤はパリィできない。よけろ";
constexpr char kHintRedLate[] = "赤の光で、横へ回避";
constexpr char kHintRedHurt[] = "赤の光は回避";
constexpr char kHintGoldEarly[] = "金の光が出てからパリィ";
constexpr char kHintGoldHurt[] = "金の光はパリィ";
// 押してからこの秒数までに攻撃を受けたら、その操作が間違いだったとみなす（実時間）
constexpr float kMistakeMemorySec = 2.0f;

// 輪
constexpr float kRingHeight = 0.05f;
constexpr int kRingSegments = 32;
constexpr float kBurstRingSec = 0.45f;
constexpr float kBurstRingStartRadius = 0.8f;
constexpr float kBurstRingGrow = 4.0f;
constexpr float kCounterRingRadius = 1.4f;
constexpr Vector4 kBurstRingColor = { 0.5f, 3.0f, 4.0f, 1.0f };
constexpr Vector4 kCounterRingColor = { 4.0f, 3.0f, 0.6f, 1.0f };
constexpr float kParryRingRadius = 1.1f;
constexpr float kParryBurstSec = 0.35f;
constexpr float kParryBurstStartRadius = 0.6f;
constexpr float kParryBurstGrow = 3.0f;
constexpr Vector4 kParryStanceRingColor = { 1.6f, 2.2f, 3.2f, 1.0f };
constexpr Vector4 kParryBurstRingColor = { 4.0f, 3.6f, 2.4f, 1.0f };

// 光る床と出口
constexpr Vector4 kGoalColor = { 0.6f, 3.0f, 1.2f, 1.0f };
constexpr float kGoalPulseHz = 1.6f;
constexpr float kGoalPulseDepth = 0.25f;
constexpr float kGoalBeamHeight = 3.0f;
constexpr int kGoalBeamCount = 4;
constexpr float kGoalInnerRatio = 0.5f;
constexpr float kGoalBeamBrightness = 0.5f;
// 空間のゆがみ。床の端からこれだけ内側に開く（m）
constexpr float kRiftWallMargin = 1.2f;
// カメラの正面がふさがっているときに、左右へずらして探す角度の刻みと回数
constexpr float kRiftSearchStep = 25.0f * kDegToRad;
constexpr int kRiftSearchCount = 7;
constexpr float kRiftGlowRadius = 3.5f;
// 道しるべの矢印
constexpr Vector4 kGuideColor = { 0.4f, 2.4f, 3.4f, 1.0f };
constexpr float kGuideSpacing = 0.8f;
constexpr float kGuideSize = 0.28f;
constexpr float kGuideSpeed = 1.6f;
constexpr float kGuideMargin = 0.9f;
// 吸い込み。自機が裂け目の裏へ消えて、カメラがあとを追って飛び込む
constexpr float kSuctionSec = 1.25f;
constexpr float kSuctionBodySec = 0.6f;
constexpr float kSuctionBehind = 1.2f;
constexpr float kSuctionBodyScale = 0.35f;
constexpr float kSuctionPull = 5.0f;
constexpr float kSuctionRunSpeed = 6.0f;
constexpr float kSuctionCameraDelay = 0.1f;
constexpr float kSuctionCameraFront = 0.7f;
constexpr float kSuctionFovAdd = 0.35f;
constexpr float kSuctionFadeSec = 0.16f;
constexpr Vector4 kCurtainColor = { 0.0f, 0.0f, 0.0f, 1.0f };
constexpr float kGoalFlashSec = 0.6f;

// 成功の演出
constexpr float kBurstSec = 0.7f;
constexpr float kBurstSmallRadius = 2.5f;
constexpr float kBurstBigRadius = 5.0f;
constexpr float kBurstInnerRatio = 0.7f;
constexpr float kBurstInnerBrightness = 0.6f;

// 画面表示（基準の高さ 1080 に対する倍率で拡縮する）
constexpr float kHudReferenceHeight = 1080.0f;
constexpr float kHudMargin = 40.0f;
constexpr float kHudPadding = 18.0f;
constexpr float kHudStepFontSize = 20.0f;
constexpr float kHudTextFontSize = 34.0f;
constexpr float kHudChipFontSize = 22.0f;
constexpr float kHudProgressFontSize = 32.0f;
constexpr float kHudChipPadX = 10.0f;
constexpr float kHudChipPadY = 4.0f;
constexpr float kHudChipGap = 8.0f;
constexpr float kHudLineGap = 8.0f;
constexpr float kHudAccentWidth = 6.0f;
constexpr float kHudRounding = 8.0f;
constexpr float kHudSlideDistance = 28.0f;
constexpr float kHudShadowOffset = 2.0f;
constexpr float kHudShowSec = 0.9f;
constexpr float kHudSkipHintFontSize = 20.0f;
constexpr float kHudSkipBarWidth = 360.0f;
constexpr float kHudSkipBarHeight = 14.0f;
constexpr float kHudSkipBarY = 0.9f;
constexpr float kHudSkipLabelFontSize = 24.0f;
constexpr float kHudSkipLabelGap = 1.4f;
constexpr float kHudSkipHintAlpha = 0.6f;

// 入力の判定

// ボタン表示。手順の action に対応するキー・ボタンの名前（nullptr で終わり）
struct ActionHint
{
	const char* action;
	const char* keyboard[4];
	const char* pad[3];
};
constexpr ActionHint kActionHints[] = {
	{ "move", { "W", "A", "S", "D" }, { "L-STICK" } },
	{ "attack", { "J", "CLICK" }, { "X" } },
	{ "dodge", { "SPACE", "SHIFT" }, { "A" } },
	{ "parry", { "K", "R-CLICK" }, { "B", "LB" } },
};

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

/** @brief 角度（ラジアン）の差を -π〜π に丸める */
float WrapAngle(float angle)
{
	while (angle > std::numbers::pi_v<float>) { angle -= kTwoPi; }
	while (angle < -std::numbers::pi_v<float>) { angle += kTwoPi; }
	return angle;
}

/** @brief XZ 平面の距離 */
float DistanceXZ(const Vector3& a, const Vector3& b)
{
	const float dx = a.x - b.x;
	const float dz = a.z - b.z;
	return std::sqrt(dx * dx + dz * dz);
}

/** @brief XZ 平面で、点から線分までの距離 */
float DistanceToSegmentXZ(const Vector3& p, const Vector3& a, const Vector3& b)
{
	const Vector3 ab = { b.x - a.x, 0.0f, b.z - a.z };
	const float lengthSq = ab.LengthSquared();
	const float t = lengthSq > kMinDelta ? std::clamp(((p.x - a.x) * ab.x + (p.z - a.z) * ab.z) / lengthSq, 0.0f, 1.0f) : 0.0f;
	return DistanceXZ(p, a + ab * t);
}

/** @brief 0〜1 を、出だしと終わりがゆっくりの 0〜1 にする */
float Smooth(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

/** @brief 色の rgb を倍率で暗く（明るく）する（HDR の色を fade で消すのに使う） */
Vector4 Scaled(const Vector4& color, float k)
{
	return { color.x * k, color.y * k, color.z * k, 1.0f };
}

/** @brief 手順の演出名から、輪の色を決める */
Vector4 EffectColor(const std::string& effect)
{
	if (effect == "rift_glow") { return { 0.5f, 1.6f, 4.0f, 1.0f }; }
	if (effect == "floor_glow") { return { 0.6f, 3.0f, 1.2f, 1.0f }; }
	if (effect == "shatter") { return { 4.0f, 3.0f, 0.6f, 1.0f }; }
	if (effect == "afterimage") { return { 0.3f, 1.6f, 2.4f, 1.0f }; }
	if (effect == "slow") { return { 0.5f, 3.0f, 4.0f, 1.0f }; }
	if (effect == "sparks") { return { 4.0f, 3.6f, 2.4f, 1.0f }; }
	return { 0.5f, 3.0f, 4.0f, 1.0f };
}

/** @brief ヒット演出のプロファイル名を番号にする。見つからなければ 0（弱） */
size_t ResolveHitProfile(const std::string& name)
{
	for (size_t i = 0; i < std::size(kHitProfileNames); ++i)
	{
		if (name == kHitProfileNames[i])
		{
			return i;
		}
	}
	return 0;
}
} // namespace

// 旧 ImGui の指示パネルとスキップ表示を出すか。新しい HUD（GameHud）に置き換えたので既定は出さない
constexpr bool kUseLegacyPanel = false;

// ------------------------------------------------------------
// 初期化・終了
// ------------------------------------------------------------
void TutorialScene::Initialize()
{
	// 調整値と手順を読む（無ければ既定値のまま）
	tuning_.Load(kTuningPath);
	director_.SetDefaultSteps();
	director_.LoadSteps(kStepsPath);
	moveTuning_.Load(kMoveTuningPath);
	cameraTuning_.Load(kCameraTuningPath);

	auto* manager = KCE::GameObjectManager::GetInstance();
	manager->EnsureSharedResources(sceneManager_->GetObject3dCommon(), sceneManager_->GetLightManager());
	const float half = tuning_.roomHalfSize;

	// 床
	if (KCE::GameObject* floor = manager->CreateGameObject("Tutorial_Floor"))
	{
		floor->SetPosition({ 0.0f, -kFloorThickness * 0.5f, 0.0f });
		floor->SetScale({ half, kFloorThickness * 0.5f, half });
		floor->SetColor(kFloorColor);
	}
	room_.Initialize(sceneManager_->GetLightManager(), half);
	rift_.Initialize(sceneManager_->GetObject3dCommon(), sceneManager_->GetLightManager(), PlaySettings::forestField ? RiftView::Forest : RiftView::Ruins);
	curtain_.Initialize(sceneManager_);

	// プレイヤー。出口の反対側の壁の近くから始める
	const Vector3 startPosition = { 0.0f, kPlayerScale.y, -half + kPlayerStartFromWall };
	player_ = manager->CreateGameObject("Tutorial_Player");
	if (player_)
	{
		// ヒットストップで攻撃側だけ止められるように、プレイヤー専用の時計で動かす（子の鼻も従う）
		player_->SetClock(GameClockNames::kPlayer);
		player_->SetPosition(startPosition);
		player_->SetScale(kPlayerScale);
		player_->SetColor(kPlayerColor);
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
		// 闘技場と同じ人型にする
		playerModel_.Initialize(manager, player_, nose, kPlayerScale.y, kPlayerModelPath);
	}

	// ヒット演出のプロファイル（無ければ既定値のまま）
	for (size_t i = 0; i < kHitProfileCount; ++i)
	{
		LoadHitFeedbackProfile(kHitPaths[i], hitProfiles_[i]);
		PreloadHitEffects(hitProfiles_[i]);
	}
	LoadHitFeedbackProfile(kJustDodgeHitPath, justDodgeProfile_);
	LoadHitFeedbackProfile(kParryHitPath, parryProfile_);
	LoadHitFeedbackProfile(kParryEarlyHitPath, parryEarlyProfile_);
	PreloadHitEffects(parryProfile_);
	PreloadHitEffects(parryEarlyProfile_);
	success_.Initialize(manager, &playerModel_);

	// コンボ・回避・パリィ。調整値はアリーナと同じ JSON
	comboTuning_.Load(kComboPath);
	combat_.SetTuning(&comboTuning_);
	combat_.Reset();
	if (playerStatus_)
	{
		playerStatus_->SetMaxHp(comboTuning_.playerMaxHp);
		playerStatus_->SetHp(comboTuning_.playerMaxHp);
	}
	dodgeTuning_.Load(kDodgePath);
	dodge_.SetTuning(&dodgeTuning_);
	dodge_.Reset();
	justDodge_.SetTuning(&dodgeTuning_);
	justDodge_.Reset();
	parryTuning_.Load(kParryPath);
	parry_.SetTuning(&parryTuning_);
	parry_.Reset();

	// 敵。枠は先に作って使い回す。元の値は、的にして戻すときのために覚える
	soldiers_.Initialize(manager, &hitPlayer_, half - kPlayerRadius);
	rushers_.Initialize(manager, &hitPlayer_, half - kPlayerRadius);
	separation_.Initialize();
	baseDetectRange_ = soldiers_.GetTuning().detectRange;
	baseAttackRange_ = soldiers_.GetTuning().attackRange;

	// カメラを最初から追従位置に置く（初回に遠くから飛んでこないように）
	camera_ = sceneManager_->GetCameraManager()->GetPrimaryCamera();
	attackCue_.GetTuning().Load(kAttackCuePath);
	attackCue_.Initialize(player_->GetObject3dCommon());
	attackCue_.SetCamera(camera_);
	hitPlayer_.SetCamera(camera_);
	hitPlayer_.SetPostProcess(sceneManager_->GetPostProcessManager());
	playerYaw_ = cameraTuning_.yawDegrees * kDegToRad;
	cameraController_.Initialize(cameraTuning_, startPosition, half);
	if (camera_)
	{
		UpdateFollowCamera(0.0f);
	}

	// 入力の表示は、つながっているのがパッドならパッドから始める
	usingGamepad_ = KCE::Input::GetInstance()->IsConnected(KCE::GameInput::GetInstance()->GetGamepadIndex());

	hud_.Initialize(GetSceneManager());
	menu_.Initialize(GetSceneManager());
	// 練習の部屋なので、曲は流さず環境音だけ
	combatAudio_.Initialize({ &combat_, &dodge_, &soldiers_, &rushers_ }, false);

#ifdef USE_IMGUI
	KCE::DebugUIManager::GetInstance()->RegisterGameSection(this, "チュートリアル", [this]() { this->DrawDebugImGui(); });
#endif
}

void TutorialScene::OnFinalize()
{
	// ImGui の登録は BaseScene のデストラクタが外す。ゲームオブジェクトは SceneManager が片付ける
	// 振動・スローを止める（時計はシーンより長く生きる）
	hitPlayer_.Reset();
	room_.Finalize();
	rift_.Finalize();
	hitPlayer_.SetCamera(nullptr);
	hitPlayer_.SetPostProcess(nullptr);
	justDodge_.Reset();
	dodge_.Reset();
	parry_.Reset();
	soldiers_.Finalize();
	rushers_.Finalize();
	combatAudio_.Finalize();
	// ポーズ中に抜けても、時計が止まったままにならないように
	menu_.Close();
	KCE::TimeManager::GetInstance().Resume(KCE::TimeManager::GetInstance().GameClock());
	combat_.Reset();
	playerStatus_ = nullptr;
	physics_ = nullptr;
	success_.Finalize();
	playerModel_.Finalize();
	player_ = nullptr;
	camera_ = nullptr;
}

// ------------------------------------------------------------
// 毎フレーム
// ------------------------------------------------------------
void TutorialScene::CommonUpdate()
{
	if (!player_ || !physics_)
	{
		return;
	}
	if (UpdateMenu())
	{
		return;
	}
	const float dt = player_->GetDeltaTime();
	const float realDt = KCE::RealClock().GetDeltaTime();
	sceneTime_ += realDt;
	sinceDodgeInput_ += realDt;
	sinceParryInput_ += realDt;
	calledOut_ = false;

	ApplyTrainingTuning();
	UpdateEnemies(realDt);

	room_.Update(realDt, camera_ ? camera_->GetTranslate() : player_->GetPosition());
	rift_.Update(realDt);
	// 吸い込まれている間は操作を受け付けない
	if (!IsSucked())
	{
		UpdatePlayerDodge(dt);
		UpdatePlayerParry(dt);
		UpdatePlayerCombat(dt);
		UpdatePlayerMove(dt);
	}
	UpdateFollowCamera(dt);
	UpdateSuction(realDt);
	soldiers_.Update(player_->GetPosition());
	rushers_.Update(player_->GetPosition());
	separation_.Begin();
	separation_.Add(soldiers_);
	separation_.Add(rushers_);
	separation_.Solve(player_, dodge_.IsBusy() || IsSucked(), tuning_.roomHalfSize - kPlayerRadius, dt);

	// 敵の攻撃が当たる前に、パリィとジャスト回避を判定する（成立したら、その攻撃は無かったことになる）
	ProcessParry();
	ProcessJustDodge();
	ProcessPlayerAttackHits();
	ProcessEnemyAttackHits();
	TrackDodge();
	HealPlayer();
	ApplyPlayerPose();
	const KCE::Vector3 moveVelocity = physics_->GetMovementVelocity();
	playerModel_.SetHeavySwing(success_.IsCounterReady());
	playerModel_.Update(dt, combat_, dodge_, parry_, IsSucked() ? kSuctionRunSpeed : std::sqrt(moveVelocity.x * moveVelocity.x + moveVelocity.z * moveVelocity.z));

	// スローと反撃の窓は実時間で進める
	justDodge_.Update();
	const float slowRange = (std::max)(1.0f - dodgeTuning_.enemySlowScale, kInputEpsilon);
	const Vector3 position = player_->GetPosition();
	success_.MarkEnemies(soldiers_, rushers_, nullptr, nullptr);
	success_.Update(realDt, { position.x, position.y - kPlayerScale.y, position.z },
		justDodge_.IsSlowActive() ? (1.0f - justDodge_.GetEnemyScale()) / slowRange : 0.0f, IsCounterActive());
	parry_.UpdateRealTime(realDt);
	// フラッシュの戻りは、色を決める処理より後ろで進める
	hitPlayer_.Update();
	combatAudio_.Update(GetCueLead());

	UpdateStageEvents();
	UpdateProgress(realDt);
	UpdateInputDevice();
	UpdateHud();
}

void TutorialScene::ApplyTrainingTuning()
{
	const TutorialStepDef* step = director_.GetCurrent();
	NoiseSoldierTuning& soldier = soldiers_.GetTuning();
	if (step && step->enemyKind == TutorialEnemyKind::Dummy)
	{
		// 的: 追わない・殴らない（予兆に入らない）。HP は調整値
		soldier.detectRange = 0.0f;
		soldier.attackRange = -1.0f;
		soldier.moveSpeed = 0.0f;
		soldier.maxHp = tuning_.dummyHp;
	}
	else
	{
		// 訓練用の敵: 予兆が長く、攻撃が弱く、動きが遅い
		soldier.detectRange = baseDetectRange_;
		soldier.attackRange = baseAttackRange_;
		soldier.moveSpeed = tuning_.trainMoveSpeed;
		soldier.telegraphSec = tuning_.trainTelegraphSec;
		soldier.attackRecoverySec = tuning_.trainRecoverySec;
		soldier.damage = tuning_.trainDamage;
	}

	// 突進型は、出始めの距離と突進の長さも部屋に合わせる。パリィできないのは本編のまま
	RushEnemyTuning& rusher = rushers_.GetTuning();
	rusher.telegraphRange = tuning_.trainRushRange;
	rusher.telegraphSec = tuning_.trainTelegraphSec;
	rusher.telegraphLockSec = tuning_.trainRushLockSec;
	rusher.rushDistance = tuning_.trainRushDistance;
	rusher.damage = tuning_.trainDamage;

	// 窓を甘くする
	dodgeTuning_.justBeforeSec = tuning_.trainJustBeforeSec;
	dodgeTuning_.justAfterSec = tuning_.trainJustAfterSec;
	parryTuning_.windowBeforeSec = tuning_.trainParryBeforeSec;
	parryTuning_.windowAfterSec = tuning_.trainParryAfterSec;
	parryTuning_.stanceSec = tuning_.trainParryStanceSec;

	// デバッグ線は ImGui のスイッチに従う（初見の人に判定の線を見せない）
	comboTuning_.showHitbox = showDebugLines_;
	dodgeTuning_.showJustWindow = showDebugLines_;
	parryTuning_.showParryWindow = showDebugLines_;
}

TutorialEnemyKind TutorialScene::GetWantedEnemyKind() const
{
	const TutorialStepDef* step = director_.GetCurrent();
	if (!step)
	{
		return TutorialEnemyKind::None;
	}
	if (step->enemyKind != TutorialEnemyKind::Mixed)
	{
		return step->enemyKind;
	}
	// 終わったあとの成功の間は、最後の敵のまま
	if (director_.IsHolding())
	{
		return spawnedKind_;
	}
	return kMixedOrder[static_cast<size_t>(director_.GetProgress()) % std::size(kMixedOrder)];
}

void TutorialScene::ClearEnemies()
{
	soldiers_.ClearAll();
	rushers_.ClearAll();
}

void TutorialScene::UpdateEnemies(float realDt)
{
	const TutorialEnemyKind kind = GetWantedEnemyKind();
	if (director_.ConsumeStepChanged())
	{
		// 種類が変わったら入れ替える（同じ種類が続くなら、そのまま。反撃の手順で敵が残るように）
		if (kind != spawnedKind_ || forceEnemyClear_)
		{
			ClearEnemies();
			// 攻撃してくる敵は、指示を読む間を置いてから出す
			respawnTimer_ = kind == TutorialEnemyKind::Dummy ? tuning_.respawnDelaySec : 0.0f;
		}
		spawnedKind_ = kind;
		forceEnemyClear_ = false;
		mixedSwapTimer_ = 0.0f;
	}
	else if (kind != spawnedKind_)
	{
		// 混ざる手順の途中。防いだ手ごたえを見せてから、次の色の敵に替える
		mixedSwapTimer_ += realDt;
		if (mixedSwapTimer_ < tuning_.mixedSwapSec)
		{
			return;
		}
		ClearEnemies();
		spawnedKind_ = kind;
		respawnTimer_ = tuning_.respawnDelaySec;
		mixedSwapTimer_ = 0.0f;
	}
	if (kind == TutorialEnemyKind::None)
	{
		return;
	}
	// 足りなくなったら、少し間を置いて補充する
	if (soldiers_.GetAliveCount() + rushers_.GetAliveCount() > 0)
	{
		respawnTimer_ = 0.0f;
		return;
	}
	respawnTimer_ += realDt;
	if (respawnTimer_ >= tuning_.respawnDelaySec)
	{
		SpawnEnemy();
		respawnTimer_ = 0.0f;
	}
}

void TutorialScene::SpawnEnemy()
{
	// 四隅寄りの4点のうち、プレイヤーから見て「ほどよい距離」の点に出す（遠すぎて待たされない・近すぎて不意打ちにならない）
	const float c = tuning_.roomHalfSize * kSpawnCandidateRatio;
	const Vector3 candidates[4] = { { -c, 0.0f, -c }, { c, 0.0f, -c }, { c, 0.0f, c }, { -c, 0.0f, c } };
	const Vector3 p = player_->GetPosition();
	Vector3 best = candidates[0];
	float bestScore = FLT_MAX;
	const float yaw = cameraController_.GetYawRadians(cameraTuning_);
	for (const Vector3& candidate : candidates)
	{
		const bool behind = (candidate.x - p.x) * std::sin(yaw) + (candidate.z - p.z) * std::cos(yaw) < 0.0f;
		const float score = std::fabs(DistanceXZ(p, candidate) - kPreferredSpawnDistance) + (behind ? kBehindCameraPenalty : 0.0f);
		if (score < bestScore)
		{
			bestScore = score;
			best = candidate;
		}
	}
	if (spawnedKind_ == TutorialEnemyKind::Rusher)
	{
		rushers_.Spawn(best);
	}
	else
	{
		soldiers_.Spawn(best);
	}
}

void TutorialScene::HealPlayer()
{
	if (!playerStatus_)
	{
		return;
	}
	const int maxHp = playerStatus_->GetMaxHp();
	if (static_cast<float>(playerStatus_->GetHp()) < static_cast<float>(maxHp) * tuning_.healBelowRatio)
	{
		playerStatus_->SetHp(maxHp);
		playerStatus_->SetAlive(true);
	}
}

// ------------------------------------------------------------
// 移動・カメラ
// ------------------------------------------------------------
void TutorialScene::UpdatePlayerMove(float dt)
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

	// 加速・減速。今の向きと逆に近いほど加速を強めて切り返しを効かせる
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
	// 速度ベクトルを目標へ直線で近づける（斜めで曲がらない）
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

	// 攻撃・回避・構えの間は、入力ではなくそれぞれの動きで動く
	const bool attacking = combat_.IsBusy();
	if (attacking)
	{
		velocity = combat_.GetAdvanceVelocity();
	}
	const bool dodging = dodge_.IsBusy();
	if (dodging)
	{
		velocity = dodge_.GetVelocity();
	}
	const bool parrying = parry_.IsBusy();
	if (parrying)
	{
		velocity = { 0.0f, 0.0f, 0.0f };
	}

	// 部屋の外に出る分を削る。PhysicsComponent は後で pos += vel*dt するので、ここで先に絞る
	if (dt > kMinDelta)
	{
		const Vector3 pos = player_->GetPosition();
		const float limit = tuning_.roomHalfSize - kPlayerRadius;
		const Vector3 external = physics_->GetExternalVelocity();
		velocity.x = std::clamp(velocity.x, (-limit - pos.x) / dt - external.x, (limit - pos.x) / dt - external.x);
		velocity.z = std::clamp(velocity.z, (-limit - pos.z) / dt - external.z, (limit - pos.z) / dt - external.z);
	}
	physics_->SetMovementVelocity(velocity);

	// 向き。動いているときだけ、進行方向へ回す
	const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
	if (!attacking && !dodging && !parrying && speed > kStopSpeedEpsilon)
	{
		const float targetYaw = std::atan2(velocity.x, velocity.z);
		const float diff = WrapAngle(targetYaw - playerYaw_);
		const float maxTurn = moveTuning_.turnSpeedDegPerSec * kDegToRad * dt;
		playerYaw_ = WrapAngle(playerYaw_ + std::clamp(diff, -maxTurn, maxTurn));
		player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	}
}

void TutorialScene::UpdateFollowCamera(float dt)
{
	if (!camera_ || !player_)
	{
		return;
	}
	// いちばん近い敵を画面に収める。説明の板や自分の後ろに隠さない
	CameraFocus focus;
	float nearest = 0.0f;
	const auto consider = [&](bool alive, const Vector3& position)
	{
		const float distance = (position - player_->GetPosition()).Length();
		if (alive && (!focus.active || distance < nearest))
		{
			focus = { true, position, false };
			nearest = distance;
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
	cameraController_.SetFocus(focus);
	// 回転の入力は実時間、プレイヤーへの追従の遅れはゲームの dt（ヒットストップ中は 0）で進める
	cameraController_.Update(cameraTuning_, camera_, player_->GetPosition(), playerYaw_, dt, KCE::RealClock().GetDeltaTime(),
		KCE::GameInput::GetInstance()->GetMoveVector());
	success_.ApplyCamera(camera_);
}

// ------------------------------------------------------------
// 攻撃
// ------------------------------------------------------------
void TutorialScene::UpdatePlayerCombat(float dt)
{
	const float yaw = cameraController_.GetYawRadians(cameraTuning_);
	const Vector3 forward = { std::sin(yaw), 0.0f, std::cos(yaw) };
	const Vector3 right = { std::cos(yaw), 0.0f, -std::sin(yaw) };
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	const KCE::Vector2 move = input->GetMoveVector();
	const Vector3 wish = right * move.x + forward * move.y;

	// 吹き飛ばした敵には、反撃の1発目で踏み込めるようにする
	const Vector3 position = player_->GetPosition();
	for (size_t i = 0; success_.IsCounterReady() && i < soldiers_.GetSoldierCount(); ++i)
	{
		const NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		const Vector3 to = { soldier.GetPosition().x - position.x, 0.0f, soldier.GetPosition().z - position.z };
		const float distance = to.Length();
		if (soldier.IsAlive() && distance > kCounterChaseMeters && distance <= comboTuning_.thrustAimRange)
		{
			combat_.OpenThrustWindow();
			combat_.SetThrustAim(to / distance, distance - comboTuning_.thrustStopDistance);
			break;
		}
	}
	combat_.Update(dt, input->IsTriggered(KCE::GameAction::Attack), wish, playerYaw_);

	// 攻撃中の向きはコンボが決める
	if (combat_.IsBusy())
	{
		playerYaw_ = combat_.GetYaw();
		player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	}
}

void TutorialScene::ApplyPlayerPose()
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

	// 色は段階が変わったときだけ書く（被弾フラッシュの戻り先を毎フレーム書き換えないため）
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

	const bool invincible = dodge_.IsInvincible();
	if (invincible != lastDodgeInvincible_)
	{
		player_->SetColor(invincible ? kPlayerDodgeColor : kPlayerColor);
		lastDodgeInvincible_ = invincible;
	}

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

void TutorialScene::ProcessPlayerAttackHits()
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
	// 反撃の窓の間は、ダメージが増えてヒット演出も強くなる
	const int damage = static_cast<int>(std::lround(static_cast<float>(step.damage) * GetCounterMultiplier()));
	const float intensity = (std::min)(1.0f, step.intensity + (IsCounterActive() ? kCounterIntensityBonus : 0.0f));
	const Vector3 slashDirection = playerModel_.GetSlashDirection();
	const Vector3 recoilDirection = combat_.GetDirection() + slashDirection;
	// 当たった敵にヒット演出を出して、出来事を知らせる。反撃の窓の間の命中は、反撃としても数える
	const auto onHit = [&](KCE::GameObject* target, float bodyRadius)
	{
		HitContext context;
		context.attacker = player_;
		context.target = target;
		context.direction = combat_.GetDirection();
		context.intensity = intensity;
		// 本編と同じ手ごたえにする
		context.hitStopSec = step.hitStopSec;
		context.impactScale = step.impactScale;
		context.slashDirection = slashDirection;
		context.slashLength = step.slashLength;
		context.slashSec = comboTuning_.slashMarkSec;
		// 成功のあとの最初の1発は、専用の大きな斬りにする
		if (success_.IsCounterReady())
		{
			const SuccessFeedback::Target enemy = { target, target->GetPosition(), bodyRadius };
			context.hitStopSec = success_.PlayCounter(enemy, SuccessFeedback::GetContactPoint(enemy, combat_.GetDirection()), slashDirection);
			context.impactScale *= success_.GetTuning().counterShakeScale;
		}
		hitPlayer_.Play(hitProfiles_[ResolveHitProfile(step.hitProfile)], context);
		hud_.NotifyPlayerHit();
		director_.Notify(TutorialEvent::AttackHit);
		if (IsCounterActive())
		{
			director_.Notify(TutorialEvent::CounterHit);
		}
	};
	// 世界ごと斬った一撃は、当てた敵を大きくのけぞらせる（見た目だけ）
	const auto reel = [&](auto& enemy)
	{
		if (success_.ConsumeWorldCut())
		{
			enemy.StartReaction(success_.MakeBreak(SuccessFeedback::Break::Cut, recoilDirection));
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

		// ダメージを先に入れる（色の基準を戻したあとにフラッシュが始まるように）
		if (soldier.TakeHit(enemyTuning, damage) == NoiseSoldier::HitResult::Ignored)
		{
			continue;
		}
		soldier.StartRecoil(recoilDirection, step.recoilScale * success_.GetRecoilScale());
		onHit(soldier.GetGameObject(), enemyTuning.bodyRadius);
		reel(soldier);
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
		if (rusher.TakeHit(rushTuning, damage) != RushEnemy::HitResult::Ignored)
		{
			rusher.StartRecoil(recoilDirection, step.recoilScale * success_.GetRecoilScale());
			onHit(rusher.GetGameObject(), rushTuning.bodyRadius);
			reel(rusher);
		}
	}
}

void TutorialScene::ProcessEnemyAttackHits()
{
	const auto applyHit = [this](KCE::GameObject* attacker, const Vector3& direction, int damage, const std::string& profileName, float intensity, bool red)
	{
		// 回避の無敵中は当たらない（ジャスト回避の判定は ProcessJustDodge が先に済ませている）
		if (dodge_.IsInvincible())
		{
			return;
		}
		if (!playerStatus_ || !playerStatus_->ApplyDamage(damage))
		{
			return;
		}
		playerStatus_->SetInvincibleTimer(comboTuning_.playerInvincibleSec);

		// 殴られたら攻撃も回避も構えも中断。回避は「成功」に数えない
		dodgeHurt_ = true;
		success_.BreakStreak();
		combat_.Reset();
		dodge_.Reset();
		parry_.Interrupt();
		playerModel_.PlayHit();

		HitContext context;
		context.attacker = attacker;
		context.target = player_;
		context.direction = direction;
		context.intensity = intensity;
		hitPlayer_.Play(hitProfiles_[ResolveHitProfile(profileName)], context);
		SoundBoard::GetInstance().Play(SoundNames::kPlayerHurt);
		ShowHurtHint(red);
	};

	const NoiseSoldierTuning& enemyTuning = soldiers_.GetTuning();
	for (size_t k = 0; k < soldiers_.GetPlayerHitCount(); ++k)
	{
		size_t soldierIndex = 0;
		Vector3 direction;
		soldiers_.GetPlayerHit(k, soldierIndex, direction);
		applyHit(soldiers_.GetSoldier(soldierIndex).GetGameObject(), direction, enemyTuning.damage, enemyTuning.hitProfile, enemyTuning.hitIntensity, false);
	}
	const RushEnemyTuning& rushTuning = rushers_.GetTuning();
	for (size_t k = 0; k < rushers_.GetPlayerHitCount(); ++k)
	{
		size_t rusherIndex = 0;
		Vector3 direction;
		rushers_.GetPlayerHit(k, rusherIndex, direction);
		applyHit(rushers_.GetRusher(rusherIndex).GetGameObject(), direction, rushTuning.damage, rushTuning.hitProfile, rushTuning.hitIntensity, true);
	}
}

void TutorialScene::ShowHurtHint(bool red)
{
	const bool parried = sinceParryInput_ < kMistakeMemorySec;
	if (red)
	{
		const bool dodged = sinceDodgeInput_ < kMistakeMemorySec;
		hud_.ShowMessage(parried ? kHintRedParried : dodged ? kHintRedLate : kHintRedHurt);
		return;
	}
	hud_.ShowMessage(parried ? kHintGoldEarly : kHintGoldHurt);
}

// ------------------------------------------------------------
// 回避・ジャスト回避
// ------------------------------------------------------------
void TutorialScene::UpdatePlayerDodge(float dt)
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
		const float yaw = cameraController_.GetYawRadians(cameraTuning_);
		const KCE::Vector2 move = input->GetMoveVector();
		const Vector3 wish = Vector3{ std::cos(yaw), 0.0f, -std::sin(yaw) } * move.x + Vector3{ std::sin(yaw), 0.0f, std::cos(yaw) } * move.y;
		const float length = std::sqrt(wish.x * wish.x + wish.z * wish.z);
		if (length > kInputEpsilon)
		{
			direction = { wish.x / length, 0.0f, wish.z / length };
		}
		combat_.Reset();
		parry_.Cancel();
		dodge_.Start(direction);
		dodgeFrom_ = player_->GetPosition();
		dodgeFromYaw_ = playerYaw_;
		// 回避を始めたとき、敵の攻撃が近くにあったか（予兆を見て避けたことになるか）
		dodgeThreat_ = IsEnemyThreatNear();
		dodgeThreatRed_ = rushers_.GetAliveCount() > 0;
		dodgeHurt_ = false;
		sinceDodgeInput_ = 0.0f;
	}

	// 回避中は攻撃を始めない（入力は覚えておくので、キャンセルできる時に出る）
	combat_.SetStartBlocked(dodge_.IsBusy());
	if (dodge_.IsBusy())
	{
		playerYaw_ = dodge_.GetYaw();
		player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	}
}

void TutorialScene::TrackDodge()
{
	if (!dodgeThreat_)
	{
		return;
	}
	if (dodgeHurt_)
	{
		dodgeThreat_ = false;
		return;
	}
	// 回避したあと、その攻撃が終わるまで殴られなければ「回避した」。突進は光のあとに走ってくるので、終わりまで見る
	if (dodge_.GetPhase() != DodgePhase::Dodge && !IsEnemyThreatNear())
	{
		NotifyDodged();
	}
}

void TutorialScene::NotifyDodged()
{
	dodgeThreat_ = false;
	if (dodgeThreatRed_)
	{
		director_.Notify(TutorialEvent::Dodge);
		director_.Notify(TutorialEvent::Defend);
	}
	else if (IsParryTraining())
	{
		hud_.ShowMessage(kHintGoldHurt);
	}
}

bool TutorialScene::IsParryTraining() const
{
	const TutorialStepDef* step = director_.GetCurrent();
	return step && !director_.IsHolding() && (step->eventKind == TutorialEvent::Parry || step->eventKind == TutorialEvent::Defend);
}

bool TutorialScene::IsEnemyThreatNear() const
{
	const Vector3 p = player_->GetPosition();
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		const NoiseSoldier& soldier = soldiers_.GetSoldier(i);
		if (soldier.IsAttacking() && DistanceXZ(p, soldier.GetPosition()) <= kDodgeThreatRange)
		{
			return true;
		}
	}
	// 突進は遠くから届くので、距離は見ない
	float timeToActive = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		if (rushers_.GetRusher(i).GetThreat(rushers_.GetTuning(), timeToActive, a, b, radius))
		{
			return true;
		}
	}
	return false;
}

void TutorialScene::ProcessJustDodge()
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
		if (!success || DistanceXZ(p, position) < DistanceXZ(p, target.position))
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
		if (DistanceXZ(p, center) > radius + margin)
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
		if (!rusher.GetThreat(rushTuning, timeToActive, a, b, radius)
			|| timeToActive > dodgeTuning_.justBeforeSec || timeToActive < -dodgeTuning_.justAfterSec
			|| DistanceToSegmentXZ(p, a, b) > radius + margin)
		{
			continue;
		}
		rusher.NegateCurrentAttack();
		rusher.StartReaction(success_.MakeBreak(SuccessFeedback::Break::Whiff, dodgeFrom_ - rusher.GetPosition()));
		succeed(rusher.GetGameObject(), rusher.GetPosition(), rushTuning.bodyRadius);
	}

	if (success)
	{
		TriggerJustDodge(target);
	}
}

void TutorialScene::TriggerJustDodge(const SuccessFeedback::Target& target)
{
	justDodge_.Trigger();
	success_.PlayJustDodge(target, dodgeFrom_, dodgeFromYaw_);
	// 金の練習中に避けたときは、褒めずに「金の光はパリィ」だけを出す
	if (dodgeThreatRed_ || !IsParryTraining())
	{
		hud_.ShowSuccess("JUST DODGE");
		calledOut_ = true;
	}

	// 画面: FOV を一瞬寄せる（戻りは Camera 側）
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

	// 出来事を知らせる。ジャスト回避は「回避した」にも数える
	director_.Notify(TutorialEvent::JustDodge);
	if (dodgeThreat_)
	{
		NotifyDodged();
	}
}

bool TutorialScene::IsCounterActive() const
{
	return justDodge_.IsCounterActive() || parry_.IsCounterActive();
}

float TutorialScene::GetCounterMultiplier() const
{
	return (std::max)(justDodge_.GetDamageMultiplier(), parry_.GetDamageMultiplier());
}

float TutorialScene::GetCounterRatio() const
{
	return (std::max)(justDodge_.GetCounterRatio(), parry_.GetCounterRatio());
}

float TutorialScene::GetCounterRemainingSec() const
{
	return (std::max)(justDodge_.GetCounterRatio() * dodgeTuning_.counterWindowSec, parry_.GetCounterRemaining());
}

// ------------------------------------------------------------
// パリィ
// ------------------------------------------------------------
AttackCueLead TutorialScene::GetCueLead() const
{
	return { parryTuning_.cueLeadSec, (std::max)(parryTuning_.windowBeforeSec, dodgeTuning_.justBeforeSec) };
}

void TutorialScene::UpdatePlayerParry(float dt)
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	parry_.Update(dt);

	// 構えの開始。攻撃の途中でも打ち切って構える。回避中は出せない
	if (input->IsTriggered(KCE::GameAction::Parry) && parry_.CanStart() && !dodge_.IsBusy())
	{
		combat_.Reset();
		parry_.Start();
		sinceParryInput_ = 0.0f;
		if (player_)
		{
			const float yaw = player_->GetRotation().y;
			PlayEffect("guard_shield", player_->GetPosition() + Vector3{ std::sin(yaw) * kGuardShieldDistance, kGuardShieldLift, std::cos(yaw) * kGuardShieldDistance });
		}
	}

	// 構え・後隙の間と回避中は、攻撃を始めない（入力は覚えておくので、動けるようになったら出る）
	combat_.SetStartBlocked(dodge_.IsBusy() || parry_.IsBusy());
}

void TutorialScene::ProcessParry()
{
	// パリィは構えの最中だけ成り立つ
	if (!player_ || !parry_.IsStance())
	{
		return;
	}
	const Vector3 p = player_->GetPosition();
	const float margin = kPlayerRadius + parryTuning_.rangeMarginMeters;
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
		if (timeToActive > parryTuning_.windowBeforeSec || timeToActive < -parryTuning_.windowAfterSec)
		{
			continue;
		}
		if (DistanceXZ(p, center) > radius + margin)
		{
			continue;
		}
		// プレイヤーから敵への水平の向き
		Vector3 d = { soldier.GetPosition().x - p.x, 0.0f, soldier.GetPosition().z - p.z };
		const float length = std::sqrt(d.x * d.x + d.z * d.z);
		d = length < kInputEpsilon ? Vector3{ 0.0f, 0.0f, 0.0f } : Vector3{ d.x / length, 0.0f, d.z / length };

		// 先に崩してから演出を出す（フラッシュの戻り先の色が崩れ色になるように）
		const bool perfect = timeToActive <= parryTuning_.perfectBeforeSec - parry_.GetStanceElapsed();
		soldier.ApplyParryBreak(parryTuning_.soldierStaggerSec);
		soldier.StartReaction(success_.MakeBreak(perfect ? SuccessFeedback::Break::Launch : SuccessFeedback::Break::Deflect, d));
		TriggerParrySuccess({ soldier.GetGameObject(), soldier.GetPosition(), soldierTuning.bodyRadius }, d, perfect);
	}
}

void TutorialScene::TriggerParrySuccess(const SuccessFeedback::Target& target, const Vector3& direction, bool perfect)
{
	// 構えを後隙へ。反撃の窓が開く
	parry_.OnSuccess();
	hud_.ShowSuccess(perfect ? "PERFECT PARRY" : "PARRY");
	calledOut_ = true;

	// 強いヒットストップ・白いフラッシュ・シェイク・振動
	HitContext context;
	context.attacker = target.object ? player_ : nullptr;
	context.target = target.object;
	context.position = SuccessFeedback::GetContactPoint(target, direction);
	context.hasPosition = true;
	context.direction = direction;
	context.intensity = parryTuning_.feedbackIntensity * (perfect ? 1.0f : parryTuning_.earlyFeedbackScale);
	const Vector3 position = player_->GetPosition();
	context.hitStopSec = success_.PlayParry(target, context.position, direction, perfect, { position.x, position.y - kPlayerScale.y, position.z });
	context.semitones = success_.GetSemitones();
	hitPlayer_.Play(perfect ? parryProfile_ : parryEarlyProfile_, context);

	director_.Notify(TutorialEvent::Parry);
	director_.Notify(TutorialEvent::Defend);
}

// ------------------------------------------------------------
// 手順・出口・演出
// ------------------------------------------------------------
void TutorialScene::UpdateStageEvents()
{
	// 吸い込みが始まったら、もう調べない
	if (!player_ || IsSucked())
	{
		return;
	}
	const TutorialStepDef* step = director_.GetCurrent();
	if (!step || director_.IsHolding())
	{
		return;
	}
	const Vector3 p = player_->GetPosition();
	if (step->eventKind == TutorialEvent::MoveReach)
	{
		if (DistanceXZ(p, { step->x, 0.0f, step->z }) <= tuning_.moveGoalRadius)
		{
			director_.Notify(TutorialEvent::MoveReach);
		}
	}
	else if (step->eventKind == TutorialEvent::ExitEnter)
	{
		if (!rift_.IsVisible())
		{
			OpenRift();
		}
		else if (DistanceXZ(p, rift_.GetCenter()) <= tuning_.riftEnterRadius)
		{
			director_.Notify(TutorialEvent::ExitEnter);
			suctionAge_ = 0.0f;
			suctionFrom_ = p;
			suctionCameraFrom_ = camera_ ? camera_->GetTranslate() : p;
			dodge_.Reset();
			parry_.Reset();
			combat_.Reset();
			physics_->SetMovementVelocity({ 0.0f, 0.0f, 0.0f });
			SoundBoard::GetInstance().Play(SoundNames::kDodge);
		}
	}
}

void TutorialScene::OpenRift()
{
	// いま見ている方向に開く。床からはみ出すなら、左右へ少しずつずらして入る所を探す
	const Vector3 p = player_->GetPosition();
	const float view = cameraController_.GetYawRadians(cameraTuning_);
	const float limit = tuning_.roomHalfSize - kRiftWallMargin;
	Vector3 ground = { 0.0f, 0.0f, 0.0f };
	for (int i = 0; i <= kRiftSearchCount * 2; ++i)
	{
		const float side = i % 2 == 0 ? 1.0f : -1.0f;
		const float yaw = view + side * kRiftSearchStep * static_cast<float>((i + 1) / 2);
		ground = { p.x + std::sin(yaw) * tuning_.riftDistance, 0.0f, p.z + std::cos(yaw) * tuning_.riftDistance };
		if (std::fabs(ground.x) <= limit && std::fabs(ground.z) <= limit)
		{
			break;
		}
	}
	ground.x = std::clamp(ground.x, -limit, limit);
	ground.z = std::clamp(ground.z, -limit, limit);
	rift_.Open(ground, std::atan2(p.x - ground.x, p.z - ground.z), true);
	SoundBoard::GetInstance().Play(SoundNames::kCompanionAssist);
}

void TutorialScene::UpdateSuction(float realDt)
{
	if (!IsSucked())
	{
		return;
	}
	suctionAge_ += realDt;
	const Vector3 center = rift_.GetCenter();
	const Vector3 front = rift_.GetFront();

	// 自機。だんだん速く、浮きながら縮んで、裂け目の裏へ消える
	const float body = std::clamp(suctionAge_ / kSuctionBodySec, 0.0f, 1.0f);
	const float pulled = body * body;
	const Vector3 bodyGoal = { center.x - front.x * kSuctionBehind, center.y - kPlayerScale.y * 0.5f, center.z - front.z * kSuctionBehind };
	player_->SetPosition(suctionFrom_ + (bodyGoal - suctionFrom_) * pulled);
	playerYaw_ = std::atan2(-front.x, -front.z);
	player_->SetRotation({ 0.0f, playerYaw_, 0.0f });
	playerModel_.GetTuning().modelScale = 1.0f + (kSuctionBodyScale - 1.0f) * pulled;
	rift_.SetPull(1.0f + (kSuctionPull - 1.0f) * Smooth(suctionAge_ / kSuctionSec));

	// カメラ。少し遅れて、裂け目の正面へ回り込みながら飛び込む
	if (camera_)
	{
		const float t = std::clamp((suctionAge_ - kSuctionCameraDelay) / (kSuctionSec - kSuctionCameraDelay), 0.0f, 1.0f);
		const float move = t * t;
		const Vector3 goal = center + front * kSuctionCameraFront;
		const Vector3 position = suctionCameraFrom_ + (goal - suctionCameraFrom_) * move;
		const Vector3 lookFrom = { suctionFrom_.x, cameraTuning_.lookAtHeight, suctionFrom_.z };
		const Vector3 lookGoal = center - front;
		const Vector3 direction = lookFrom + (lookGoal - lookFrom) * Smooth(t * 2.0f) - position;
		const float flat = std::sqrt(direction.x * direction.x + direction.z * direction.z);
		camera_->SetTranslate(position);
		camera_->SetRotate({ std::atan2(-direction.y, flat), std::atan2(direction.x, direction.z), 0.0f });
		camera_->SetFovY(cameraTuning_.fovDegrees * kDegToRad + kSuctionFovAdd * move);
	}
}

void TutorialScene::UpdateProgress(float realDt)
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	director_.UpdateSkip(input->IsPressed(KCE::GameAction::Skip), realDt, tuning_.skipHoldSec);
	director_.Update(realDt, tuning_.successHoldSec);

	// 成功の演出
	const TutorialStepDef* success = nullptr;
	if (director_.ConsumeSuccess(success) && success)
	{
		PlaySuccessEffect(*success);
		SoundBoard::GetInstance().Play(SoundNames::kTutorialSuccess);
	}

	// 演出の時間を進める
	successTextAge_ += realDt;
	goalFlashAge_ += realDt;
	for (Burst& burst : bursts_)
	{
		if (burst.active)
		{
			burst.age += realDt;
			if (burst.age >= burst.duration)
			{
				burst.active = false;
			}
		}
	}

	// 吸い込まれきったら本編へ（遷移は1回だけ）
	if (suctionAge_ >= kSuctionSec && !leaving_)
	{
		leaving_ = true;
		// チュートリアルから来たら、必ず本編
		PlaySettings::arenaSandbox = false;
		sceneManager_->ChangeScene(kNextSceneName);
	}
}

bool TutorialScene::UpdateMenu()
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	KCE::TimeManager& time = KCE::TimeManager::GetInstance();
	if (!menu_.IsOpen())
	{
		if (leaving_ || IsSucked() || !input->IsTriggered(KCE::GameAction::Pause))
		{
			return false;
		}
		menu_.Open("PAUSE", { "つづける", "最初から", "チュートリアルを飛ばす", "タイトルへ" }, kPauseColor);
		menu_.ShowControls();
		menu_.ShowSettings();
		time.Pause(time.GameClock());
		input->StopVibration();
		return true;
	}

	const int decided = menu_.Update();
	if (decided == 0 || input->IsTriggered(KCE::GameAction::Pause))
	{
		menu_.Close();
		time.Resume(time.GameClock());
	}
	else if (decided == 1)
	{
		sceneManager_->ChangeScene(kRetrySceneName);
	}
	else if (decided == 2)
	{
		PlaySettings::arenaSandbox = false;
		sceneManager_->ChangeScene(kNextSceneName);
	}
	else if (decided == 3)
	{
		sceneManager_->ChangeScene(kTitleSceneName);
	}
	return true;
}

void TutorialScene::PlaySuccessEffect(const TutorialStepDef& step)
{
	const auto addBurst = [this](const Vector3& center, float maxRadius, const Vector4& color)
	{
		Burst& burst = bursts_[nextBurst_];
		nextBurst_ = (nextBurst_ + 1) % bursts_.size();
		burst.active = true;
		burst.center = { center.x, kRingHeight, center.z };
		burst.age = 0.0f;
		burst.duration = kBurstSec;
		burst.maxRadius = maxRadius;
		burst.color = color;
	};
	const Vector4 color = EffectColor(step.effect);
	const Vector3 playerPos = player_ ? player_->GetPosition() : Vector3{ 0.0f, 0.0f, 0.0f };
	if (step.effect == "floor_glow")
	{
		// 光る床がぱっと光る
		addBurst({ step.x, 0.0f, step.z }, kBurstBigRadius, color);
		goalFlashAge_ = 0.0f;
	}
	else if (step.effect == "rift_glow")
	{
		addBurst({ rift_.GetCenter().x, 0.0f, rift_.GetCenter().z }, kRiftGlowRadius, color);
	}
	else
	{
		addBurst(playerPos, step.effect == "shatter" || step.effect == "sparks" ? kBurstBigRadius : kBurstSmallRadius, color);
	}

	// 成功の文字
	strcpy_s(successText_.data(), successText_.size(), step.successText.c_str());
	successTextAge_ = 0.0f;
	if (!calledOut_ && !step.successText.empty())
	{
		hud_.ShowMessage(successText_.data());
	}
}

void TutorialScene::UpdateInputDevice()
{
	usingGamepad_ = UpdateUsingGamepad(usingGamepad_);
}

// ------------------------------------------------------------
// 描画
// ------------------------------------------------------------
void TutorialScene::DrawTransparent(KCE::CameraManager* camera)
{
	// 床の範囲と合図の光。半透明の設定が済んでいる最初に描く
	attackCue_.DrawSurfaces();
	rift_.DrawSurfaces();
	BaseScene::DrawTransparent(camera);
}

void TutorialScene::Draw3D()
{
	room_.DrawLines();
	rift_.DrawLines();
	DrawGoalLines();
	DrawCombatLines();
	// 金は「光ってから押せばぎりぎり」、赤はジャスト回避の窓の始まりに出す。窓は練習用の値に差し替わっている
	attackCue_.SetLead(GetCueLead());
	attackCue_.BeginDraw();
	// 成功した瞬間は、予告の光を消して成功だけを見せる
	if (!success_.HidesCues())
	{
		soldiers_.DrawCue(attackCue_);
		rushers_.DrawCue(attackCue_);
	}
	DrawJustDodgeLines();
	DrawParryLines();
	playerModel_.DrawSlashTrail();
	hitPlayer_.Draw3D();
	DrawBurstLines();
}

void TutorialScene::DrawGoalLines() const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const TutorialStepDef* step = director_.GetCurrent();
	const float pulse = 1.0f + kGoalPulseDepth * std::sin(sceneTime_ * kTwoPi * kGoalPulseHz);

	// 光る床。移動の手順の間、脈打つ輪と光の柱を出す
	if (step && step->eventKind == TutorialEvent::MoveReach)
	{
		const Vector3 center = { step->x, kRingHeight, step->z };
		DrawCircleXZ(center, tuning_.moveGoalRadius * pulse, Scaled(kGoalColor, pulse));
		DrawCircleXZ(center, tuning_.moveGoalRadius * kGoalInnerRatio * pulse, Scaled(kGoalColor, pulse));
		for (int i = 0; i < kGoalBeamCount; ++i)
		{
			const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kGoalBeamCount);
			const float x = step->x + std::cos(a) * tuning_.moveGoalRadius;
			const float z = step->z + std::sin(a) * tuning_.moveGoalRadius;
			lines->DrawLine({ x, kRingHeight, z }, { x, kGoalBeamHeight, z }, Scaled(kGoalColor, kGoalBeamBrightness * pulse));
		}
	}
	else if (goalFlashAge_ < kGoalFlashSec && step)
	{
		const float fade = 1.0f - goalFlashAge_ / kGoalFlashSec;
		DrawCircleXZ({ step->x, kRingHeight, step->z }, tuning_.moveGoalRadius, Scaled(kGoalColor, fade));
	}

	// 空間のゆがみへの道しるべ。足元から裂け目へ、矢印が流れていく
	if (player_ && rift_.IsVisible() && !IsSucked())
	{
		const Vector3 from = { player_->GetPosition().x, kRingHeight, player_->GetPosition().z };
		const Vector3 to = { rift_.GetCenter().x, kRingHeight, rift_.GetCenter().z };
		const float length = DistanceXZ(from, to);
		if (length <= kGuideMargin)
		{
			return;
		}
		const Vector3 forward = (to - from) * (1.0f / length);
		const Vector3 side = { forward.z, 0.0f, -forward.x };
		for (float d = kGuideMargin + std::fmod(sceneTime_ * kGuideSpeed, kGuideSpacing); d < length; d += kGuideSpacing)
		{
			const Vector3 tip = from + forward * d;
			const Vector4 color = Scaled(kGuideColor, std::sin(d / length * std::numbers::pi_v<float>));
			lines->DrawLine(tip, tip - forward * kGuideSize + side * kGuideSize, color);
			lines->DrawLine(tip, tip - forward * kGuideSize - side * kGuideSize, color);
		}
	}
}

void TutorialScene::DrawCombatLines() const
{
	// 攻撃の判定範囲（デバッグ）。予備動作は暗く、判定中は明るく
	if (showDebugLines_ && player_ && (combat_.GetPhase() == AttackPhase::Anticipation || combat_.GetPhase() == AttackPhase::Active))
	{
		Vector3 center;
		float radius = 0.0f;
		combat_.GetHitSphere(player_->GetPosition(), center, radius);
		CombatDebug::DrawWireSphere(center, radius, combat_.IsHitActive() ? kHitboxActiveColor : kHitboxAnticipationColor);
	}
	if (showDebugLines_)
	{
		soldiers_.DrawDebug();
	}

	// 頭上の HP バー
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const auto drawBar = [lines](const Vector3& position, int hp, int maxHp)
	{
		const float ratio = maxHp > 0 ? std::clamp(static_cast<float>(hp) / static_cast<float>(maxHp), 0.0f, 1.0f) : 0.0f;
		const float left = position.x - kHpBarWidth * 0.5f;
		const Vector3 a = { left, kHpBarHeight, position.z };
		lines->DrawLine(a, { left + kHpBarWidth, kHpBarHeight, position.z }, kHpBarBackColor);
		if (ratio > 0.0f)
		{
			lines->DrawLine(a, { left + kHpBarWidth * ratio, kHpBarHeight, position.z }, kEnemyHpColor);
		}
	};
	for (size_t i = 0; i < soldiers_.GetSoldierCount(); ++i)
	{
		const NoiseSoldier& s = soldiers_.GetSoldier(i);
		if (s.IsAlive())
		{
			drawBar(s.GetPosition(), s.GetHp(), soldiers_.GetTuning().maxHp);
		}
	}
	for (size_t i = 0; i < rushers_.GetRusherCount(); ++i)
	{
		const RushEnemy& r = rushers_.GetRusher(i);
		if (r.IsAlive())
		{
			drawBar(r.GetPosition(), r.GetHp(), rushers_.GetTuning().maxHp);
		}
	}
}

void TutorialScene::DrawJustDodgeLines() const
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
		DrawCircleXZ(ground, kBurstRingStartRadius + kBurstRingGrow * t, Scaled(kBurstRingColor, 1.0f - t));
	}
	// 反撃の窓の残り。足元の金色の弧が縮んでいく
	if (IsCounterActive())
	{
		DrawCircleXZ(ground, kCounterRingRadius, kCounterRingColor, GetCounterRatio());
	}
}

void TutorialScene::DrawParryLines() const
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
		DrawCircleXZ(ground, kParryBurstStartRadius + kParryBurstGrow * t, Scaled(kParryBurstRingColor, 1.0f - t));
	}
	// 構えの輪。残り時間のぶん弧が縮む
	if (parry_.IsStance())
	{
		DrawCircleXZ(ground, kParryRingRadius, kParryStanceRingColor, 1.0f - parry_.GetPhaseProgress());
	}
}

void TutorialScene::DrawBurstLines() const
{
	for (const Burst& burst : bursts_)
	{
		if (!burst.active)
		{
			continue;
		}
		// 広がりながら消える。二重にして太く見せる
		const float t = burst.age / burst.duration;
		const float fade = 1.0f - t;
		const float radius = burst.maxRadius * t;
		DrawCircleXZ(burst.center, radius, Scaled(burst.color, fade));
		DrawCircleXZ(burst.center, radius * kBurstInnerRatio, Scaled(burst.color, fade * kBurstInnerBrightness));
	}
}

void TutorialScene::Draw2D()
{
	// メニュー中は、HUD も ImGui で出している文字も隠す
	if (menu_.IsOpen())
	{
		menu_.Draw();
		return;
	}
	if (IsSucked())
	{
		const float dark = (suctionAge_ - (kSuctionSec - kSuctionFadeSec)) / kSuctionFadeSec;
		curtain_.Begin();
		curtain_.Cover(kCurtainColor, std::clamp(dark, 0.0f, 1.0f));
		curtain_.Draw();
		return;
	}
	hud_.Draw();
	DrawTutorialHud();
	// 閉じた直後は、消えていくメニューがまだ残っている
	menu_.Draw();
}

void TutorialScene::DrawTutorialHud() const
{
#ifdef USE_IMGUI
	ImDrawList* list = ImGui::GetForegroundDrawList();
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImFont* font = ImGui::GetFont();
	const float s = viewport->Size.y / kHudReferenceHeight;
	const auto color = [](int r, int g, int b, float a)
	{
		return IM_COL32(r, g, b, static_cast<int>(255.0f * std::clamp(a, 0.0f, 1.0f)));
	};
	// 影つきの文字
	const auto drawText = [&](const ImVec2& pos, float size, ImU32 col, const char* text)
	{
		list->AddText(font, size, { pos.x + kHudShadowOffset * s, pos.y + kHudShadowOffset * s }, IM_COL32(0, 0, 0, 200), text);
		list->AddText(font, size, pos, col, text);
	};
	const auto drawCentered = [&](const char* text, float size, float yRatio, ImU32 col)
	{
		const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
		drawText({ viewport->Pos.x + (viewport->Size.x - textSize.x) * 0.5f, viewport->Pos.y + viewport->Size.y * yRatio }, size, col, text);
	};
	// ボタンの表示（角丸の枠に名前を入れる）。幅を返す
	const auto drawChip = [&](const ImVec2& pos, const char* label, float alpha)
	{
		const float size = kHudChipFontSize * s;
		const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, label);
		const float padX = kHudChipPadX * s;
		const float padY = kHudChipPadY * s;
		const ImVec2 maxPos = { pos.x + textSize.x + padX * 2.0f, pos.y + textSize.y + padY * 2.0f };
		list->AddRectFilled(pos, maxPos, color(30, 40, 60, 0.9f * alpha), kHudRounding * s * 0.5f);
		list->AddRect(pos, maxPos, color(140, 230, 255, alpha), kHudRounding * s * 0.5f, 0, 2.0f * s);
		list->AddText(font, size, { pos.x + padX, pos.y + padY }, color(255, 255, 255, alpha), label);
		return maxPos.x - pos.x;
	};

	const TutorialStepDef* step = director_.GetCurrent();
	if (kUseLegacyPanel && step && !director_.IsFinished())
	{
		// 指示の出入り。出だしは0から濃くなり、成功したあとは終わりに向けて薄くなる（少し横へ滑る）
		const float fadeSec = (std::max)(tuning_.textFadeSec, 0.01f);
		float alpha = std::clamp(director_.GetStepElapsed() / fadeSec, 0.0f, 1.0f);
		if (director_.IsHolding())
		{
			alpha = (std::min)(alpha, 1.0f - std::clamp((director_.GetHoldElapsed() - (tuning_.successHoldSec - fadeSec)) / fadeSec, 0.0f, 1.0f));
		}
		const float slide = (1.0f - alpha) * kHudSlideDistance * s;

		// 進み具合の文字を先に作って、幅を測る
		char stepLabel[32];
		snprintf(stepLabel, sizeof(stepLabel), "STEP %d / %d", static_cast<int>(director_.GetIndex()) + 1, static_cast<int>(director_.GetStepCount()));
		char progress[24] = {};
		if (step->count > 1)
		{
			snprintf(progress, sizeof(progress), "%d / %d", (std::min)(director_.GetProgress(), step->count), step->count);
		}

		// ボタン表示の並び（使っているデバイスに合わせる）
		const char* const* labels = nullptr;
		size_t labelCount = 0;
		for (const ActionHint& hint : kActionHints)
		{
			if (step->action == hint.action)
			{
				labels = usingGamepad_ ? hint.pad : hint.keyboard;
				labelCount = usingGamepad_ ? std::size(hint.pad) : std::size(hint.keyboard);
				break;
			}
		}
		float chipsWidth = 0.0f;
		size_t shown = 0;
		for (size_t i = 0; labels && i < labelCount && labels[i]; ++i)
		{
			const ImVec2 labelSize = font->CalcTextSizeA(kHudChipFontSize * s, FLT_MAX, 0.0f, labels[i]);
			chipsWidth += labelSize.x + kHudChipPadX * s * 2.0f + (shown > 0 ? kHudChipGap * s : 0.0f);
			++shown;
		}
		const ImVec2 progressSize = font->CalcTextSizeA(kHudProgressFontSize * s, FLT_MAX, 0.0f, progress);
		const ImVec2 textSize = font->CalcTextSizeA(kHudTextFontSize * s, FLT_MAX, 0.0f, step->text.c_str());
		const float chipHeight = kHudChipFontSize * s + kHudChipPadY * s * 2.0f;
		const float stepHeight = kHudStepFontSize * s;
		const float pad = kHudPadding * s;
		const bool hasRow = shown > 0 || progress[0] != '\0';
		const float rowWidth = chipsWidth + (progress[0] ? progressSize.x + kHudChipGap * 2.0f * s : 0.0f);
		const float panelWidth = (std::max)(textSize.x, rowWidth) + pad * 2.0f + kHudAccentWidth * s;
		const float panelHeight = pad * 2.0f + stepHeight + kHudLineGap * s + textSize.y + (hasRow ? kHudLineGap * s + chipHeight : 0.0f);

		const ImVec2 origin = { viewport->Pos.x + kHudMargin * s - slide, viewport->Pos.y + kHudMargin * s };
		list->AddRectFilled(origin, { origin.x + panelWidth, origin.y + panelHeight }, color(8, 14, 28, 0.78f * alpha), kHudRounding * s);
		list->AddRectFilled(origin, { origin.x + kHudAccentWidth * s, origin.y + panelHeight }, color(120, 255, 255, alpha), kHudRounding * s);

		ImVec2 cursor = { origin.x + kHudAccentWidth * s + pad, origin.y + pad };
		list->AddText(font, kHudStepFontSize * s, cursor, color(120, 200, 230, alpha), stepLabel);
		cursor.y += stepHeight + kHudLineGap * s;
		drawText(cursor, kHudTextFontSize * s, color(255, 255, 255, alpha), step->text.c_str());
		cursor.y += textSize.y + kHudLineGap * s;
		float x = cursor.x;
		for (size_t i = 0; labels && i < labelCount && labels[i]; ++i)
		{
			x += drawChip({ x, cursor.y }, labels[i], alpha) + kHudChipGap * s;
		}
		if (progress[0])
		{
			// 回数は金色で。成功の間は緑にする
			const ImU32 progressColor = director_.IsHolding() ? color(140, 255, 180, alpha) : color(255, 220, 90, alpha);
			drawText({ x + kHudChipGap * s, cursor.y + (chipHeight - progressSize.y) * 0.5f }, kHudProgressFontSize * s, progressColor, progress);
		}
	}

	// スキップ。長押しのゲージ（押している間だけ）と、いつも薄く出す案内
	const float skip = director_.GetSkipProgress();
	if (kUseLegacyPanel && skip > 0.0f)
	{
		const float barWidth = kHudSkipBarWidth * s;
		const float barHeight = kHudSkipBarHeight * s;
		const float x = viewport->Pos.x + (viewport->Size.x - barWidth) * 0.5f;
		const float y = viewport->Pos.y + viewport->Size.y * kHudSkipBarY;
		drawCentered("SKIP", kHudSkipLabelFontSize * s, kHudSkipBarY - (kHudSkipLabelFontSize * s * kHudSkipLabelGap) / viewport->Size.y, color(255, 255, 255, 1.0f));
		list->AddRectFilled({ x, y }, { x + barWidth, y + barHeight }, color(20, 24, 36, 0.85f), barHeight * 0.5f);
		list->AddRectFilled({ x, y }, { x + barWidth * skip, y + barHeight }, color(120, 255, 255, 1.0f), barHeight * 0.5f);
	}
	if (kUseLegacyPanel && !director_.IsExitStep() && !director_.IsFinished())
	{
		const char* hint = usingGamepad_ ? "BACK 長押しでスキップ" : "Tab 長押しでスキップ";
		const ImVec2 hintSize = font->CalcTextSizeA(kHudSkipHintFontSize * s, FLT_MAX, 0.0f, hint);
		list->AddText(font, kHudSkipHintFontSize * s,
			{ viewport->Pos.x + viewport->Size.x - hintSize.x - kHudMargin * s, viewport->Pos.y + viewport->Size.y - hintSize.y - kHudMargin * s },
			color(200, 220, 240, kHudSkipHintAlpha), hint);
	}
#endif
}

// ------------------------------------------------------------
// ImGui
// ------------------------------------------------------------
void TutorialScene::DrawDebugImGui()
{
#ifdef USE_IMGUI
	// 今の様子と、手順の操作
	const TutorialStepDef* step = director_.GetCurrent();
	if (step)
	{
		ImGui::Text("手順 %d / %d: %s  [%s]", static_cast<int>(director_.GetIndex()) + 1, static_cast<int>(director_.GetStepCount()), step->id.c_str(), step->event.c_str());
		ImGui::Text("回数 %d / %d%s", director_.GetProgress(), step->count, director_.IsHolding() ? "（成功の間）" : "");
	}
	ImGui::Text("敵 %d 体 / 入力表示: %s", static_cast<int>(soldiers_.GetAliveCount()), usingGamepad_ ? "パッド" : "キーボード");
	if (ImGui::Button("最初からやり直す"))
	{
		director_.Reset();
		forceEnemyClear_ = true;
		leaving_ = false;
	}
	ImGui::SameLine();
	if (ImGui::Button("出口へスキップ"))
	{
		director_.SkipToExit();
		forceEnemyClear_ = true;
	}
	ImGui::Checkbox("判定の線を出す（デバッグ）", &showDebugLines_);

	if (ImGui::CollapsingHeader("手順を飛ぶ"))
	{
		for (size_t i = 0; i < director_.GetStepCount(); ++i)
		{
			const TutorialStepDef& def = director_.GetStep(i);
			char label[96];
			snprintf(label, sizeof(label), "%d: %s##jump%d", static_cast<int>(i) + 1, def.id.c_str(), static_cast<int>(i));
			if (ImGui::Button(label))
			{
				director_.JumpTo(i);
				forceEnemyClear_ = true;
			}
		}
	}

	if (ImGui::CollapsingHeader("手順の表"))
	{
		if (ImGui::Button("Save##steps"))
		{
			director_.SaveSteps();
		}
		ImGui::SameLine();
		if (ImGui::Button("Load##steps"))
		{
			director_.LoadSteps(kStepsPath);
			forceEnemyClear_ = true;
		}
		ImGui::SameLine();
		ImGui::TextDisabled("%s", kStepsPath);
		ImGui::TextDisabled("event: move / attack / dodge / just_dodge / counter / parry / defend / exit");
		ImGui::TextDisabled("enemy: none / dummy / soldier / rusher / mixed   action: move / attack / dodge / parry / defend");

		// 文字列の項目は一時バッファで編集する（ImGui の画面だけ。ゲーム中の確保ではない）
		const auto editString = [](const char* label, std::string& value)
		{
			char buffer[128];
			strcpy_s(buffer, sizeof(buffer), value.c_str());
			if (ImGui::InputText(label, buffer, sizeof(buffer)))
			{
				value = buffer;
				return true;
			}
			return false;
		};
		bool changed = false;
		std::vector<TutorialStepDef>& steps = director_.GetStepsEditable();
		for (size_t i = 0; i < steps.size(); ++i)
		{
			TutorialStepDef& def = steps[i];
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::TreeNode("step", "%d: %s", static_cast<int>(i) + 1, def.id.c_str()))
			{
				changed |= editString("id", def.id);
				changed |= editString("text", def.text);
				changed |= editString("successText", def.successText);
				changed |= editString("action", def.action);
				changed |= editString("event", def.event);
				changed |= ImGui::InputInt("count", &def.count);
				changed |= editString("effect", def.effect);
				changed |= editString("enemy", def.enemy);
				changed |= ImGui::DragFloat("x", &def.x, 0.1f);
				changed |= ImGui::DragFloat("z", &def.z, 0.1f);
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		if (changed)
		{
			director_.ResolveAll();
		}
	}

	if (ImGui::CollapsingHeader("HUD（体力・コンボ・指示パネル）"))
	{
		ImGui::PushID("hud");
		hud_.DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("敵の攻撃の合図（「！」・縮む輪・足元の範囲）"))
	{
		ImGui::PushID("attackCue");
		attackCue_.GetTuning().DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("成功の演出（パリィ・ジャスト回避・反撃の1発目）"))
	{
		ImGui::PushID("success");
		success_.GetTuning().DrawTuningImGui();
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("調整値（部屋・訓練用の敵・窓・スキップ）"))
	{
		tuning_.DrawTuningImGui();
	}
#endif
}

void TutorialScene::UpdateHud()
{
	HudFrame frame;
	if (playerStatus_)
	{
		frame.player.visible = true;
		frame.player.hp = playerStatus_->GetHp();
		frame.player.maxHp = (std::max)(playerStatus_->GetMaxHp(), 1);
	}
	const TutorialStepDef* step = director_.GetCurrent();
	if (step && !director_.IsFinished())
	{
		HudTutorialState& t = frame.tutorial;
		t.visible = true;
		t.text = step->text.c_str();
		t.action = step->action.c_str();
		t.stepIndex = static_cast<int>(director_.GetIndex());
		t.stepCount = static_cast<int>(director_.GetStepCount());
		t.requiredCount = step->count;
		t.progress = director_.GetProgress();
		t.holding = director_.IsHolding();
		t.stepElapsed = director_.GetStepElapsed();
		t.holdElapsed = director_.GetHoldElapsed();
		t.fadeSec = tuning_.textFadeSec;
		t.holdSec = tuning_.successHoldSec;
		t.skip01 = director_.GetSkipProgress();
		t.showSkipHint = !director_.IsExitStep();
		t.usingGamepad = usingGamepad_;
	}
	// 攻撃が来ていたら「今！」を出す（敵は遅くしない。練習の予兆はもともと長い）。指示は敵の光の色に合わせる
	const bool canAct = !dodge_.IsBusy() && !parry_.IsBusy();
	const auto isNow = [lead = GetCueLead()](float timeToActive, bool parryable)
	{
		return timeToActive > 0.0f && timeToActive <= lead.Get(parryable);
	};
	float timeToActive = 0.0f;
	Vector3 a;
	Vector3 b;
	float radius = 0.0f;
	for (size_t i = 0; canAct && i < soldiers_.GetSoldierCount(); ++i)
	{
		if (soldiers_.GetSoldier(i).GetThreat(soldiers_.GetTuning(), timeToActive, a, radius) && isNow(timeToActive, true))
		{
			frame.defendCue = DefendCue::Parry;
		}
	}
	for (size_t i = 0; canAct && i < rushers_.GetRusherCount(); ++i)
	{
		if (rushers_.GetRusher(i).GetThreat(rushers_.GetTuning(), timeToActive, a, b, radius) && isNow(timeToActive, false))
		{
			frame.defendCue = DefendCue::Dodge;
		}
	}
	frame.counter = { IsCounterActive(), GetCounterMultiplier(), GetCounterRemainingSec() };
	hud_.Update(frame);
}
