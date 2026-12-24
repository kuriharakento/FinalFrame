#include "TitleScene.h"

// scene
#include "engine/scene/manager/SceneManager.h"
#include "engine/scene/factory/SceneFactory.h"
#include "input/GameInput.h"
#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"
#include "base/Camera.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "manager/scene/CameraManager.h"
#include "scene/play/PlaySettings.h"
#include "ui/InputDevice.h"
#include "time/TimeManager.h"
#include "ui/UiTheme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

REGISTER_SCENE(TitleScene);

namespace
{
using KCE::TextAlign;
using KCE::Vector4;

// 遷移先のシーン名
constexpr char kTutorialSceneName[] = "Tutorial";
constexpr char kArenaSceneName[] = "Arena";

// メニューの項目名（kMenuCount 個）
constexpr const char* kMenuLabels[] = { "はじめから", "戦闘から", "自由訓練", "フィールド：遺跡", "設定", "クレジット" };
constexpr char kForestLabel[] = "フィールド：森";
constexpr char kTitleSceneName[] = "TitleScene";
constexpr int kMenuTutorial = 0;
constexpr int kMenuArenaSandbox = 2;
constexpr int kMenuField = 3;
constexpr int kMenuSettings = 4;
constexpr int kMenuCredits = 5;
// 選んでいる項目の説明
constexpr const char* kMenuNotes[] = {
	"操作の練習から本編へ進む",
	"練習を飛ばして、本編の戦闘から始める",
	"敵を好きに出して試す",
	"戦う場所を切り替える",
	"難しさ・音量・カメラ・振動を変える",
	"使わせてもらった素材",
};

// 使った素材。application/Resources/audio/CREDITS.md と合わせる
constexpr const char* kCreditsText =
	"キャラクターとモーション  Mixamo (Adobe)\n"
	"戦闘の曲  HydroGene  \"JRPG Epic Rock Battle Theme #1\"  (CC0)\n"
	"ボスの曲  Alex McCulloch  \"Boss Battle (loop)\"  (CC0)\n"
	"効果音  StarNinjas / artisticdude / Kenney  (CC0)";
constexpr float kCreditsX = 170.0f;
constexpr float kCreditsTitleY = 260.0f;
constexpr float kCreditsY = 400.0f;
constexpr float kCreditsFontSize = 28.0f;
constexpr float kRowTitleFontSize = 56.0f;

// 決定してから切り替えるまでの秒（暗転の時間）
constexpr float kLeaveSec = 0.35f;
// 登場の秒と遅れ
constexpr float kAppearSec = 0.5f;
constexpr float kTitleDelaySec = 0.1f;
constexpr float kMenuDelaySec = 0.4f;
constexpr float kMenuStaggerSec = 0.06f;
constexpr float kSlideDistance = 48.0f;

constexpr float kLeftX = 170.0f;
constexpr float kTitleY = 220.0f;
constexpr float kTitleFontSize = 128.0f;
constexpr float kRuleY = 380.0f;
constexpr float kRuleWidth = 72.0f;
constexpr float kRuleHeight = 4.0f;
constexpr float kSubTitleY = 406.0f;
constexpr float kSubTitleFontSize = 30.0f;
constexpr float kMenuTopY = 500.0f;
constexpr float kMenuHeight = 66.0f;
constexpr float kMenuWidth = 520.0f;
constexpr float kNoteY = 904.0f;
constexpr float kNoteFontSize = 22.0f;
constexpr float kHintFontSize = 22.0f;
constexpr float kHintY = 966.0f;
constexpr float kFooterLineY = 944.0f;

// 画面の四隅の枠と、左上のコマ番号
constexpr float kCornerMargin = 56.0f;
constexpr float kCornerLength = 48.0f;
constexpr float kCornerThickness = 3.0f;
constexpr float kFrameLabelX = 96.0f;
constexpr float kFrameLabelY = 80.0f;
constexpr float kFrameLabelFontSize = 22.0f;
constexpr float kFramesPerSec = 24.0f;
// 背景の3D。主人公の周りをゆっくり回るカメラ（ラジアン毎秒・距離・高さ・注目点の高さ・主人公を右へ寄せる量）
constexpr float kOrbitSpeed = 0.05f;
constexpr float kOrbitStart = 0.6f;
constexpr float kOrbitDistance = 5.2f;
constexpr float kOrbitHeight = 1.7f;
constexpr float kOrbitLookHeight = 1.2f;
constexpr float kOrbitShift = 1.7f;
// お供はロゴの下、メニューと主人公の間に浮かせる（ロゴと重ねない）。主人公からの横の距離と高さ
constexpr float kTitleCompanionSide = 1.05f;
constexpr float kTitleCompanionHeight = 0.78f;
// 主人公はカメラから少し斜めを向く
constexpr float kHeroYawOffset = 0.45f;
constexpr float kHeroHalfHeight = 0.9f;
constexpr KCE::Vector3 kHeroScale = { 0.5f, kHeroHalfHeight, 0.5f };
constexpr float kBackdropHalfSize = 22.5f;
constexpr char kPlayerModelPath[] = "json/arena/player_model.json";
constexpr char kCompanionPath[] = "json/arena/companion.json";
// 左の帯（濃さを段で落とす）
constexpr float kShadeWidth = 1100.0f;
constexpr int kShadeSteps = 110;
constexpr float kShadeAlpha = 0.86f;
// 上下の帯（映画の画角）
constexpr float kBarHeight = 72.0f;
// 題字の色ずれ。出だしと、ときどきの乱れ
constexpr float kGlitchPixels = 14.0f;
constexpr float kGlitchIntroSec = 0.8f;
constexpr float kGlitchPeriodSec = 3.7f;
constexpr float kGlitchBurstSec = 0.16f;
constexpr int kGlitchBars = 5;
// 画面をなめる走査線の周期と太さ
constexpr float kScanPeriodSec = 4.5f;
constexpr float kScanHeight = 3.0f;
// 決定した瞬間の白い光の長さ
constexpr float kFlashSec = 0.18f;

float Ease(float time, float delay)
{
	const float t = std::clamp((time - delay) / kAppearSec, 0.0f, 1.0f);
	const float inv = 1.0f - t;
	return 1.0f - inv * inv * inv;
}
} // namespace

void TitleScene::Initialize()
{
	canvas_.Initialize(GetSceneManager());
	cursor_ = PlaySettings::titleCursor;
	time_ = 0.0f;
	decided_ = -1.0f;
	credits_ = false;
	settings_.Close();
	BuildBackdrop();
}

void TitleScene::OnFinalize()
{
	stageField_.Finalize();
	playerModel_.Finalize();
	companion_.Finalize();
	hero_ = nullptr;
	camera_ = nullptr;
}

void TitleScene::BuildBackdrop()
{
	auto* manager = KCE::GameObjectManager::GetInstance();
	manager->EnsureSharedResources(sceneManager_->GetObject3dCommon(), sceneManager_->GetLightManager());
	stageField_.Initialize(manager, sceneManager_->GetLightManager(), nullptr, kBackdropHalfSize, PlaySettings::GetStageFieldPath());
	hero_ = manager->CreateGameObject("Title_Hero");
	if (hero_)
	{
		hero_->SetPosition({ 0.0f, kHeroHalfHeight, 0.0f });
		hero_->SetScale(kHeroScale);
		playerModel_.Initialize(manager, hero_, nullptr, kHeroHalfHeight, kPlayerModelPath);
	}
	companionTuning_.Load(kCompanionPath);
	companionTuning_.followSideMeters = kTitleCompanionSide;
	companionTuning_.followHeight = kTitleCompanionHeight;
	companion_.Initialize(manager, &companionTuning_, kBackdropHalfSize);
	companion_.Reset({ 0.0f, kHeroHalfHeight, 0.0f });
	camera_ = sceneManager_->GetCameraManager()->GetPrimaryCamera();
	UpdateBackdrop(0.0f);
}

void TitleScene::UpdateBackdrop(float dt)
{
	const KCE::Vector3 heroPosition = { 0.0f, kHeroHalfHeight, 0.0f };
	const float angle = kOrbitStart + time_ * kOrbitSpeed;
	stageField_.Update(heroPosition, dt);
	if (hero_)
	{
		const float heroYaw = angle + kHeroYawOffset;
		hero_->SetRotation({ 0.0f, heroYaw, 0.0f });
		playerModel_.Update(dt, idleCombat_, idleDodge_, idleParry_, 0.0f);
		CompanionContext context;
		context.playerPosition = heroPosition;
		context.playerYaw = heroYaw;
		companion_.Update(dt, context);
		companion_.UpdateRealTime(dt);
	}
	if (camera_)
	{
		// 左にメニューを置くので、注目点を左へずらして主人公を右に映す
		const KCE::Vector3 right = { -std::cos(angle), 0.0f, std::sin(angle) };
		const KCE::Vector3 look = KCE::Vector3{ 0.0f, kOrbitLookHeight, 0.0f } - right * kOrbitShift;
		const KCE::Vector3 position = look + KCE::Vector3{ std::sin(angle) * kOrbitDistance, kOrbitHeight - kOrbitLookHeight, std::cos(angle) * kOrbitDistance };
		const KCE::Vector3 direction = look - position;
		const float flat = std::sqrt(direction.x * direction.x + direction.z * direction.z);
		camera_->SetTranslate(position);
		camera_->SetRotate({ std::atan2(-direction.y, flat), std::atan2(direction.x, direction.z), 0.0f });
	}
}

void TitleScene::CommonUpdate()
{
	const float dt = KCE::RealClock().GetDeltaTime();
	time_ += dt;
	UpdateBackdrop(dt);

	if (decided_ >= 0.0f)
	{
		// 暗くなりきってから切り替える
		const bool wasLeaving = decided_ < kLeaveSec;
		decided_ += dt;
		if (wasLeaving && decided_ >= kLeaveSec)
		{
			PlaySettings::arenaSandbox = cursor_ == kMenuArenaSandbox;
			sceneManager_->ChangeScene(cursor_ == kMenuTutorial ? kTutorialSceneName : kArenaSceneName);
		}
	}
	else if (settings_.IsOpen())
	{
		if (KCE::GameInput::GetInstance()->IsTriggered(KCE::GameAction::Pause))
		{
			SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
			settings_.Close();
		}
		else
		{
			settings_.Update();
		}
	}
	else if (credits_)
	{
		KCE::GameInput* input = KCE::GameInput::GetInstance();
		if (input->IsTriggered(KCE::GameAction::Select) || input->IsTriggered(KCE::GameAction::Pause))
		{
			SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
			credits_ = false;
		}
	}
	else
	{
		menuCursor_.Update(cursor_, kMenuCount);
		PlaySettings::titleCursor = cursor_;
		if (KCE::GameInput::GetInstance()->IsTriggered(KCE::GameAction::Select))
		{
			SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
			if (cursor_ == kMenuField)
			{
				// 作り直して、背景ごと切り替える
				PlaySettings::forestField = !PlaySettings::forestField;
				sceneManager_->ChangeScene(kTitleSceneName);
			}
			else if (cursor_ == kMenuSettings)
			{
				settings_.Open();
			}
			else if (cursor_ == kMenuCredits)
			{
				credits_ = true;
			}
			else
			{
				decided_ = 0.0f;
			}
		}
	}
	Submit();
}

void TitleScene::Submit()
{
	const float width = HudCanvas::kScreenWidth;
	const float height = HudCanvas::kScreenHeight;
	const Vector4 bone = UiTheme::kBone;

	canvas_.Begin();
	if (settings_.IsOpen())
	{
		settings_.Submit(canvas_);
		return;
	}
	if (credits_)
	{
		SubmitCredits();
		return;
	}
	const Vector4 ink = UiTheme::kInk;
	// 左を暗くして文字を読めるようにする
	const float step = kShadeWidth / static_cast<float>(kShadeSteps);
	for (int i = 0; i < kShadeSteps; ++i)
	{
		const float fade = 1.0f - static_cast<float>(i) / kShadeSteps;
		canvas_.Rect(step * static_cast<float>(i), 0.0f, step, height, { ink.x, ink.y, ink.z, kShadeAlpha * (std::min)(1.0f, fade * 1.5f) });
	}
	// 上下の帯は、出だしで外から入ってくる
	const float bar = kBarHeight * Ease(time_, 0.0f);
	canvas_.Rect(0.0f, 0.0f, width, bar, ink);
	canvas_.Rect(0.0f, height - bar, width, bar, ink);
	const float scan = std::fmod(time_, kScanPeriodSec) / kScanPeriodSec;
	canvas_.Rect(0.0f, scan * height, width, kScanHeight, { UiTheme::kAccent.x, UiTheme::kAccent.y, UiTheme::kAccent.z, 0.16f });

	canvas_.SetAlpha(1.0f);
	UiTheme::Corners(canvas_, kCornerMargin, kCornerMargin, width - kCornerMargin * 2.0f, height - kCornerMargin * 2.0f,
		kCornerLength, kCornerThickness, UiTheme::kBoneDim);
	char frame[32];
	std::snprintf(frame, sizeof(frame), "FRAME %06d", static_cast<int>(time_ * kFramesPerSec));
	canvas_.Text(frame, kFrameLabelX, kFrameLabelY, kFrameLabelFontSize, UiTheme::kBoneDim, TextAlign::Left, false);

	const float title = Ease(time_, kTitleDelaySec);
	canvas_.SetAlpha(title);
	canvas_.SetOffset((title - 1.0f) * kSlideDistance, 0.0f);
	// 乱れている間は、色を左右にずらして重ね、帯を走らせる
	const float cycle = std::fmod(time_, kGlitchPeriodSec);
	const float glitch = time_ < kGlitchIntroSec ? 1.0f - time_ / kGlitchIntroSec : (cycle < kGlitchBurstSec ? 0.6f : 0.0f);
	if (glitch > 0.0f)
	{
		const float shift = kGlitchPixels * glitch * (static_cast<int>(time_ * 30.0f) % 2 == 0 ? 1.0f : -1.0f);
		canvas_.Text("FINAL FRAME", kLeftX - shift, kTitleY, kTitleFontSize, { 0.2f, 0.95f, 1.0f, 0.7f }, TextAlign::Left, false, 0.0f, true);
		canvas_.Text("FINAL FRAME", kLeftX + shift, kTitleY, kTitleFontSize, { 1.0f, 0.2f, 0.7f, 0.7f }, TextAlign::Left, false, 0.0f, true);
		for (int i = 0; i < kGlitchBars; ++i)
		{
			const float seed = std::fmod(std::floor(time_ * 24.0f) * 0.37f + static_cast<float>(i) * 0.61f, 1.0f);
			canvas_.Rect(kLeftX + seed * kMenuWidth - shift * 3.0f, kTitleY + std::fmod(seed * 7.3f, 1.0f) * kTitleFontSize, 90.0f + seed * 220.0f, 4.0f,
				{ 0.4f, 0.95f, 1.0f, 0.6f * glitch });
		}
	}
	canvas_.Text("FINAL FRAME", kLeftX, kTitleY, kTitleFontSize, bone, TextAlign::Left, false, 0.0f, true);
	canvas_.Rect(kLeftX, kRuleY, kRuleWidth, kRuleHeight, UiTheme::kGold);
	canvas_.Text("電脳に封じられた魔法の世界", kLeftX, kSubTitleY, kSubTitleFontSize, bone, TextAlign::Left, false);

	for (int i = 0; i < kMenuCount; ++i)
	{
		const float appear = Ease(time_, kMenuDelaySec + kMenuStaggerSec * static_cast<float>(i));
		canvas_.SetAlpha(appear);
		canvas_.SetOffset((appear - 1.0f) * kSlideDistance, 0.0f);
		UiTheme::MenuRow(canvas_, i == kMenuField && PlaySettings::forestField ? kForestLabel : kMenuLabels[i], kLeftX, kMenuTopY + kMenuHeight * static_cast<float>(i), kMenuWidth, i == cursor_);
	}

	canvas_.SetOffset(0.0f, 0.0f);
	canvas_.SetAlpha(Ease(time_, kMenuDelaySec));
	canvas_.Text(kMenuNotes[cursor_], kLeftX, kNoteY, kNoteFontSize, UiTheme::kBoneDim, TextAlign::Left, false);
	canvas_.Rect(kLeftX, kFooterLineY, width - kLeftX * 2.0f, 1.0f, { bone.x, bone.y, bone.z, 0.2f });
	// 選ぶ・決めるの案内（使っている機器のアイコン）
	constexpr float kHintIconHeight = 40.0f;
	constexpr float kHintIconGap = 8.0f;
	constexpr float kHintSelectWidth = 90.0f;
	const float iconY = kHintY - (kHintIconHeight - kHintFontSize) * 0.5f;
	usingGamepad_ = UpdateUsingGamepad(usingGamepad_);
	float hintX = kLeftX;
	if (usingGamepad_)
	{
		hintX += canvas_.Icon(InputIcon::PadDpad, hintX, iconY, kHintIconHeight) + kHintIconGap;
		hintX += canvas_.Icon(InputIcon::PadStickL, hintX, iconY, kHintIconHeight) + kHintIconGap;
	}
	else
	{
		hintX += canvas_.Icon(InputIcon::KeyW, hintX, iconY, kHintIconHeight) + kHintIconGap;
		hintX += canvas_.Icon(InputIcon::KeyS, hintX, iconY, kHintIconHeight) + kHintIconGap;
	}
	canvas_.Text("選ぶ", hintX, kHintY, kHintFontSize, UiTheme::kBoneDim, TextAlign::Left, false);
	hintX += kHintSelectWidth;
	hintX += canvas_.Icon(usingGamepad_ ? InputIcon::PadA : InputIcon::KeySpace, hintX, iconY, kHintIconHeight) + kHintIconGap;
	canvas_.Text("決定", hintX, kHintY, kHintFontSize, UiTheme::kBoneDim, TextAlign::Left, false);

	if (decided_ >= 0.0f && decided_ < kFlashSec)
	{
		canvas_.SetAlpha(1.0f - decided_ / kFlashSec);
		canvas_.Rect(0.0f, 0.0f, width, height, { 0.7f, 0.95f, 1.0f, 0.8f });
	}
	if (decided_ >= 0.0f)
	{
		// 文字ごと暗転して、読み込みで止まる間は真っ暗な1コマを残す
		canvas_.Cover(UiTheme::kInk, decided_ / kLeaveSec);
	}
	else
	{
		canvas_.Cover(UiTheme::kInk, 1.0f - Ease(time_, 0.0f));
	}
}

void TitleScene::SubmitCredits()
{
	const float width = HudCanvas::kScreenWidth;
	const float height = HudCanvas::kScreenHeight;
	canvas_.Rect(0.0f, 0.0f, width, height, UiTheme::kInk);
	UiTheme::Corners(canvas_, kCornerMargin, kCornerMargin, width - kCornerMargin * 2.0f, height - kCornerMargin * 2.0f,
		kCornerLength, kCornerThickness, UiTheme::kBoneDim);
	canvas_.Text("クレジット", kCreditsX, kCreditsTitleY, kRowTitleFontSize, UiTheme::kBone, TextAlign::Left, false, 0.0f, true);
	canvas_.Rect(kCreditsX, kRuleY, kRuleWidth, kRuleHeight, UiTheme::kGold);
	canvas_.Text(kCreditsText, kCreditsX, kCreditsY, kCreditsFontSize, UiTheme::kBone, TextAlign::Left, false);
	canvas_.Text("SPACE / A で戻る", kCreditsX, kHintY, kHintFontSize, UiTheme::kBoneDim, TextAlign::Left, false);
}

void TitleScene::Draw3D()
{
	stageField_.DrawLines();
	companion_.DrawLines();
}

void TitleScene::Draw2D()
{
	canvas_.Draw();
}
