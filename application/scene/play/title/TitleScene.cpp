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
#include "ui/HudGlyphs.h"
#include "ui/HudParts.h"
#include "ui/UiTheme.h"
#include "ui/LoadPump.h"

#include <algorithm>
#include <cmath>
#include <iterator>

REGISTER_SCENE(TitleScene);

namespace
{
using namespace HudParts;
using KCE::GlyphRole;
using KCE::TextAlign;
using KCE::Vector2;
using KCE::Vector4;

// 遷移先のシーン名
constexpr char kTutorialSceneName[] = "Tutorial";
constexpr char kArenaSceneName[] = "Arena";

// メニューの項目名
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
	"効果音  StarNinjas / artisticdude / Kenney  (CC0)\n"
	"題字と評価の文字  Noto Serif JP / Noto Sans JP  (c) Adobe  (SIL OFL 1.1)\n"
	"文字  Kaisei Tokumin / Zen Kaku Gothic New / Saira Condensed  (SIL OFL 1.1)";
constexpr float kCreditsX = 170.0f;
constexpr float kCreditsTitleY = 260.0f;
constexpr float kCreditsY = 400.0f;
constexpr float kCreditsFontSize = 28.0f;
constexpr float kRowTitleFontSize = 56.0f;
constexpr float kCreditsNodeSize = 18.0f;
constexpr float kCreditsLineWidth = 5.0f;
constexpr float kCreditsLineY = 366.0f;
constexpr float kCreditsLineLength = 420.0f;

// 登場の秒と遅れ
constexpr float kAppearSec = 0.5f;
constexpr float kMenuDelaySec = 0.95f;
constexpr float kMenuStaggerSec = 0.06f;
constexpr float kSlideDistance = 48.0f;
constexpr float kHalf = 0.5f;

// ---- 題字 ----
/** @brief 題字の1文字。左端とベースライン、1em の大きさ */
struct LogoGlyph
{
	HudGlyphs::Logo id;
	Vector2 origin;
	float size;
};
constexpr LogoGlyph kLogoWhite[] = {
	{ HudGlyphs::Logo::Den, { 1040.0f, 332.0f }, 176.0f },
	{ HudGlyphs::Logo::Nou, { 1218.0f, 332.0f }, 176.0f },
	{ HudGlyphs::Logo::Kai, { 1670.0f, 332.0f }, 176.0f },
};
// 本来そこにあった「世」。蝕に押しのけられて、上へずれる
constexpr LogoGlyph kLogoLost = { HudGlyphs::Logo::Se, { 1448.0f, 332.0f }, 176.0f };
constexpr Vector2 kLostPushed = { 1452.0f, 226.0f };
constexpr float kLostPushedSize = 190.0f;
constexpr LogoGlyph kLogoEater = { HudGlyphs::Logo::ShokuUpper, { 1398.0f, 345.0f }, 262.0f };
// 切れ目が開く前は、下の半分がこれだけ上にある
constexpr Vector2 kSlashClosed = { 5.0f, -7.0f };
constexpr Vector2 kRubyPosition = { 1046.0f, 112.0f };
constexpr float kRubyFontSize = 25.0f;
constexpr const char* kRuby = "で ん の う し ょ っ か い";
// 進行の秒: 線が走り始める、走りきる、蝕が当たる、切れ目が開く
constexpr float kTraceStart = 0.2f;
constexpr float kTraceEnd = 0.65f;
constexpr float kStrikeSec = 0.8f;
constexpr float kStrikeInSec = 0.09f;
constexpr float kStrikeScale = 0.7f;
constexpr float kPushSec = 0.16f;
constexpr float kSlashDelaySec = 0.14f;
constexpr float kSlashSec = 0.08f;
constexpr float kFillSec = 0.12f;
constexpr float kShakeSec = 0.28f;
constexpr float kShakeSize = 12.0f;
constexpr float kShakeHz = 26.0f;
constexpr float kWireWidth = 3.0f;
constexpr float kWireGlowWidth = 9.0f;
constexpr float kWireFillAlpha = 0.09f;
constexpr float kTwoPi = 6.2831853f;
// 文字の下に敷く、ぼけた影
constexpr float kLogoShadow = 9.0f;
constexpr float kLogoShadowAlpha = 0.6f;
constexpr float kLogoShadowDrop = 4.0f;
// 噛み口からこぼれたデータ。当たった瞬間に飛び散って、その場で止まる
constexpr int kCrumbCount = 28;
constexpr Vector2 kCrumbOrigin = { 1626.0f, 312.0f };
constexpr Vector2 kCrumbSpread = { 108.0f, 62.0f };
constexpr float kCrumbSize = 4.0f;
constexpr float kCrumbSizeRange = 13.0f;
constexpr float kCrumbDrop = 26.0f;
constexpr float kCrumbSec = 0.35f;
constexpr float kCrumbFade = 0.75f;

// ---- メニュー ----
// 縦に並ぶ大きい項目の数。残りは下の段に横に並べる
constexpr int kLargeCount = 4;
constexpr float kMenuX = 1190.0f;
constexpr float kMenuTopY = 556.0f;
constexpr float kMenuPitch = 70.0f;
constexpr float kMenuFontSize = 34.0f;
constexpr float kMenuSelectedFontSize = 50.0f;
constexpr float kSmallY = 868.0f;
constexpr float kSmallPitch = 190.0f;
constexpr float kSmallFontSize = 26.0f;
constexpr float kSmallSelectedFontSize = 32.0f;
constexpr float kNoteY = 936.0f;
constexpr float kNoteFontSize = 22.0f;
constexpr float kHintFontSize = 24.0f;
constexpr float kHintY = 996.0f;
constexpr float kHintIconHeight = 40.0f;
constexpr float kHintIconGap = 8.0f;
constexpr float kHintSelectWidth = 96.0f;
constexpr float kStickThreshold = 0.6f;
// 文字の行の高さは、大きさのおよそこの倍
constexpr float kTextLineRatio = 1.2f;
constexpr Vector4 kMenuDim = { 0.62f, 0.59f, 0.73f, 1.0f };
// 選んだ項目の左の芽。項目の真ん中の高さからの折れ線
constexpr Vector2 kSprout[] = { { -122.0f, 38.0f }, { -92.0f, 4.0f }, { -34.0f, 4.0f } };
constexpr float kSproutSmall = 0.62f;
constexpr float kSproutRunSec = 0.09f;
constexpr float kSproutHoldSec = 0.05f;
constexpr float kSproutOpenSec = 0.16f;
constexpr float kSproutStep = 22.0f;
constexpr float kSproutNode = 14.0f;
constexpr float kSproutFlower = 21.0f;
constexpr float kSproutFlowerTurn = 0.35f;

// 背景の3D。主人公の周りをゆっくり回るカメラ（ラジアン毎秒・距離・高さ・注目点の高さ・主人公を右へ寄せる量。負なら左）
constexpr float kOrbitSpeed = 0.05f;
constexpr float kOrbitStart = 0.6f;
constexpr float kOrbitDistance = 5.0f;
constexpr float kOrbitHeight = 1.7f;
constexpr float kOrbitLookHeight = 1.2f;
constexpr float kOrbitShift = -0.4f;
// お供は主人公の左奥に浮かせる（題字と重ねない）。主人公からの横・奥の距離と高さ
constexpr float kTitleCompanionSide = 0.8f;
constexpr float kTitleCompanionBack = 2.8f;
constexpr float kTitleCompanionHeight = 1.35f;
// 主人公はカメラから少し斜めを向く
constexpr float kHeroYawOffset = -0.4f;
constexpr float kHeroHalfHeight = 0.9f;
constexpr KCE::Vector3 kHeroScale = { 0.5f, kHeroHalfHeight, 0.5f };
constexpr float kBackdropHalfSize = 22.5f;
constexpr char kPlayerModelPath[] = "json/arena/player_model.json";
constexpr char kCompanionPath[] = "json/arena/companion.json";
// 右の暗がり（濃さを段で上げる）。始まりの位置と、いちばん濃くなる位置
constexpr float kShadeLeft = 820.0f;
constexpr float kShadeFull = 1650.0f;
constexpr int kShadeSteps = 90;
constexpr float kShadeAlpha = 0.86f;
constexpr Vector4 kShade = { 0.003f, 0.002f, 0.008f, 1.0f };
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
	// 絵を出しながら準備するので、入れ物は最初に作る
	passage_.Initialize(sceneManager_);
	if (passage_.IsArriving())
	{
		LoadPump::Begin(passage_);
	}

	canvas_.Initialize(GetSceneManager());
	canvas_.EnableShapes();
	cursor_ = PlaySettings::titleCursor;
	time_ = 0.0f;
	decided_ = -1.0f;
	selected_ = 0.0f;
	credits_ = false;
	settings_.Close();
	LoadPump::Tick();
	BuildBackdrop();
	LoadPump::End();
}

void TitleScene::OnFinalize()
{
	corruption_.Finalize();
	stageField_.Finalize();
	playerModel_.Finalize();
	companion_.Finalize();
	hero_ = nullptr;
	camera_ = nullptr;

	// 出ていく途中なら、絵を動かしながら片付ける
	if (passage_.IsGone())
	{
		LoadPump::Begin(passage_);
		LoadPump::ReleaseSceneObjects();
		LoadPump::End();
	}
}

void TitleScene::BuildBackdrop()
{
	auto* manager = KCE::GameObjectManager::GetInstance();
	manager->EnsureSharedResources(sceneManager_->GetObject3dCommon(), sceneManager_->GetLightManager());
	stageField_.Initialize(manager, sceneManager_->GetLightManager(), nullptr, kBackdropHalfSize, PlaySettings::GetStageFieldPath());
	// まだ直していない世界から始まる
	corruption_.Initialize(manager, sceneManager_->GetLightManager(), sceneManager_->GetPostProcessManager(), stageField_, kBackdropHalfSize);
	corruption_.SetAmount(1.0f);
	stageField_.SetGrade(corruption_.GetGrade());
	hero_ = manager->CreateGameObject("Title_Hero");
	if (hero_)
	{
		hero_->SetPosition({ 0.0f, kHeroHalfHeight, 0.0f });
		hero_->SetScale(kHeroScale);
		playerModel_.Initialize(manager, hero_, nullptr, kHeroHalfHeight, kPlayerModelPath);
	}
	companionTuning_.Load(kCompanionPath);
	companionTuning_.followSideMeters = kTitleCompanionSide;
	companionTuning_.followDistance = kTitleCompanionBack;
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
	corruption_.Update(heroPosition, dt);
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
		// 右に題字とメニューを置くので、注目点を右へずらして主人公を左に映す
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
	selected_ += dt;
	UpdateBackdrop(dt);
	passage_.Update(dt);

	if (decided_ >= 0.0f)
	{
		// 切り替えは passage_ が覆いきってからする
		decided_ += dt;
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
		UpdateMenu();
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
				PlaySettings::arenaSandbox = cursor_ == kMenuArenaSandbox;
				if (cursor_ == kMenuTutorial)
				{
					passage_.SetDestination(RiftView::Net);
				}
				passage_.Leave(cursor_ == kMenuTutorial ? kTutorialSceneName : kArenaSceneName);
			}
		}
	}
	Submit();
}

void TitleScene::UpdateMenu()
{
	const int before = cursor_;
	// 下の段は、上下ではまとめて1つの行とみなす
	int row = (std::min)(cursor_, kLargeCount);
	if (menuCursor_.Update(row, kLargeCount + 1))
	{
		cursor_ = row;
	}
	else if (cursor_ >= kLargeCount)
	{
		KCE::GameInput* input = KCE::GameInput::GetInstance();
		const float stick = input->GetMoveVector().x;
		if (input->IsTriggered(KCE::GameAction::MoveLeft) || stick < -kStickThreshold) { cursor_ = kMenuSettings; }
		if (input->IsTriggered(KCE::GameAction::MoveRight) || stick > kStickThreshold) { cursor_ = kMenuCredits; }
		if (cursor_ != before)
		{
			SoundBoard::GetInstance().Play(SoundNames::kUiSelect);
		}
	}
	if (cursor_ != before)
	{
		selected_ = 0.0f;
	}
}

void TitleScene::SubmitLogo()
{
	HudShapeBatch& shapes = canvas_.Shapes();
	const float trace = Progress(time_, kTraceStart, kTraceEnd);
	const float hit = time_ - kStrikeSec;
	const float shake = hit > 0.0f && hit < kShakeSec ? kShakeSize * (1.0f - hit / kShakeSec) * std::sin(hit * kShakeHz * kTwoPi) : 0.0f;
	canvas_.SetAlpha(1.0f);
	canvas_.SetOffset(shake, 0.0f);

	const auto wire = [&](HudGlyphs::Logo id, const Vector2& origin, float size)
	{
		shapes.GlyphWire(HudGlyphs::Get(id), origin, size, kWireWidth, kWireGlowWidth, kCyan, trace);
	};
	const auto solid = [&](HudGlyphs::Logo id, const Vector2& origin, float size, const Vector4& color)
	{
		const HudGlyph& glyph = HudGlyphs::Get(id);
		shapes.Glyph(glyph, { origin.x, origin.y + kLogoShadowDrop }, size, WithAlpha(kInk, kLogoShadowAlpha * color.w), kLogoShadow);
		shapes.Glyph(glyph, origin, size, color);
	};

	// 押しのけられた「世」。元の形の線だけが残る
	const float push = hit > 0.0f ? EaseBack(Progress(hit, 0.0f, kPushSec)) : 0.0f;
	const Vector2 lost = { kLogoLost.origin.x + (kLostPushed.x - kLogoLost.origin.x) * push, kLogoLost.origin.y + (kLostPushed.y - kLogoLost.origin.y) * push };
	const float lostSize = kLogoLost.size + (kLostPushedSize - kLogoLost.size) * push;
	if (hit > 0.0f)
	{
		shapes.Glyph(HudGlyphs::Get(kLogoLost.id), lost, lostSize, WithAlpha(kCyan, kWireFillAlpha));
	}
	wire(kLogoLost.id, lost, lostSize);

	// 粒は「界」の下に敷いて、字を読みやすく残す
	if (hit > 0.0f)
	{
		const float fly = EaseOut(Progress(hit, 0.0f, kCrumbSec));
		for (int i = 0; i < kCrumbCount; ++i)
		{
			const float spill = Noise(i, 0);
			const Vector2 p = { kCrumbOrigin.x + kCrumbSpread.x * spill * fly, kCrumbOrigin.y + (kCrumbSpread.y * Noise(i, 1) + kCrumbDrop * spill) * fly };
			Crumb(shapes, p, (kCrumbSize + kCrumbSizeRange * Noise(i, 2)) * (2.0f - fly), WithAlpha(kRed, 1.0f - kCrumbFade * spill));
		}
	}

	for (const LogoGlyph& glyph : kLogoWhite)
	{
		if (hit <= 0.0f)
		{
			wire(glyph.id, glyph.origin, glyph.size);
			continue;
		}
		solid(glyph.id, glyph.origin, glyph.size, Mix(kWhite, kBone, Progress(hit, 0.0f, kFillSec)));
	}
	const float in = Progress(hit, -kStrikeInSec, 0.0f);
	if (in > 0.0f)
	{
		// 大きい所から叩きつける。真ん中を動かさずに縮める
		const float scale = 1.0f + kStrikeScale * (1.0f - in);
		const float size = kLogoEater.size * scale;
		const Vector2 origin = { kLogoEater.origin.x - (size - kLogoEater.size) * kHalf, kLogoEater.origin.y + (size - kLogoEater.size) * kHalf };
		const Vector4 color = WithAlpha(Mix(kWhite, kRed, Progress(hit, 0.0f, kFillSec)), in);
		const float closed = 1.0f - EaseOut(Progress(hit, kSlashDelaySec, kSlashDelaySec + kSlashSec));
		solid(HudGlyphs::Logo::ShokuLower, { origin.x + kSlashClosed.x * closed, origin.y + kSlashClosed.y * closed }, size, color);
		solid(HudGlyphs::Logo::ShokuUpper, origin, size, color);
	}
	canvas_.SetAlpha(Progress(hit, 0.0f, kFillSec));
	canvas_.Text(kRuby, kRubyPosition.x, kRubyPosition.y, kRubyFontSize, kBone, TextAlign::Left, true, 0.0f, GlyphRole::Heading);
	canvas_.SetAlpha(1.0f);
	canvas_.SetOffset(0.0f, 0.0f);
}

void TitleScene::SubmitMenu()
{
	HudShapeBatch& shapes = canvas_.Shapes();
	for (int i = 0; i < static_cast<int>(std::size(kMenuLabels)); ++i)
	{
		const bool large = i < kLargeCount;
		const bool selected = i == cursor_;
		const float appear = Ease(time_, kMenuDelaySec + kMenuStaggerSec * static_cast<float>((std::min)(i, kLargeCount)));
		canvas_.SetAlpha(appear);
		canvas_.SetOffset((1.0f - appear) * kSlideDistance, 0.0f);
		const float x = large ? kMenuX : kMenuX + kSmallPitch * static_cast<float>(i - kLargeCount);
		// 選んだ項目は大きくなる。行の真ん中はそのまま
		const float middle = large ? kMenuTopY + kMenuPitch * (static_cast<float>(i) + kHalf) : kSmallY + kSmallSelectedFontSize * kHalf;
		const float normal = large ? kMenuFontSize : kSmallFontSize;
		const float grown = large ? kMenuSelectedFontSize : kSmallSelectedFontSize;
		const float size = selected ? normal + (grown - normal) * EaseOut(selected_ / kSproutRunSec) : normal;
		canvas_.Text(i == kMenuField && PlaySettings::forestField ? kForestLabel : kMenuLabels[i], x, middle - size * kTextLineRatio * kHalf, size,
			selected ? kBone : kMenuDim, TextAlign::Left, true, 0.0f, GlyphRole::Heading);
		if (!selected)
		{
			continue;
		}
		// 回路が走る → 一瞬止まる → 葉と花がパッと開く
		const float sproutTime = (std::min)(selected_, time_ - kMenuDelaySec - kAppearSec * kHalf);
		const float run = Progress(sproutTime, 0.0f, kSproutRunSec);
		const float open = EaseBack(Progress(sproutTime, kSproutRunSec + kSproutHoldSec, kSproutRunSec + kSproutHoldSec + kSproutOpenSec));
		if (run <= 0.0f)
		{
			continue;
		}
		const float scale = large ? 1.0f : kSproutSmall;
		Vector2 points[std::size(kSprout)];
		for (size_t k = 0; k < std::size(kSprout); ++k)
		{
			points[k] = { x + kSprout[k].x * scale, middle + kSprout[k].y * scale };
		}
		const int count = static_cast<int>(std::size(points));
		Vine(shapes, points, count, run, 1.0f, { scale, open > 0.0f ? open : 0.0f, kSproutStep });
		Terminal(shapes, points[0], kSproutNode * scale);
		if (open > 0.0f)
		{
			Flower(shapes, { points[count - 1], open, kSproutFlowerTurn }, kSproutFlower * scale, kPetalLight, kPetalDark);
		}
	}

	canvas_.SetOffset(0.0f, 0.0f);
	canvas_.SetAlpha(Ease(time_, kMenuDelaySec));
	canvas_.Text(kMenuNotes[cursor_], kMenuX, kNoteY, kNoteFontSize, kMenuDim, TextAlign::Left);
	// 選ぶ・決めるの案内（使っている機器のアイコン）
	const float iconY = kHintY - (kHintIconHeight - kHintFontSize * kTextLineRatio) * kHalf;
	usingGamepad_ = UpdateUsingGamepad(usingGamepad_);
	float hintX = kMenuX;
	for (const InputIcon icon : { usingGamepad_ ? InputIcon::PadDpad : InputIcon::KeyW, usingGamepad_ ? InputIcon::PadStickL : InputIcon::KeyS })
	{
		hintX += canvas_.Icon(icon, hintX, iconY, kHintIconHeight) + kHintIconGap;
	}
	canvas_.Text("選ぶ", hintX, kHintY, kHintFontSize, kMenuDim, TextAlign::Left);
	hintX += kHintSelectWidth;
	hintX += canvas_.Icon(usingGamepad_ ? InputIcon::PadA : InputIcon::KeySpace, hintX, iconY, kHintIconHeight) + kHintIconGap;
	canvas_.Text("決定", hintX, kHintY, kHintFontSize, kMenuDim, TextAlign::Left);
	canvas_.SetAlpha(1.0f);
}

void TitleScene::Submit()
{
	const float width = HudCanvas::kScreenWidth;
	const float height = HudCanvas::kScreenHeight;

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
	// 右を暗くして文字を読めるようにする
	const float step = (kShadeFull - kShadeLeft) / static_cast<float>(kShadeSteps);
	for (int i = 0; i < kShadeSteps; ++i)
	{
		// 端に境目が出ないように、終わりをなだらかにする
		canvas_.Rect(kShadeLeft + step * static_cast<float>(i), 0.0f, step, height, WithAlpha(kShade, kShadeAlpha * EaseOut(static_cast<float>(i) / static_cast<float>(kShadeSteps))));
	}
	canvas_.Rect(kShadeFull, 0.0f, width - kShadeFull, height, WithAlpha(kShade, kShadeAlpha));
	SubmitLogo();
	SubmitMenu();

	if (decided_ >= 0.0f && decided_ < kFlashSec)
	{
		canvas_.SetAlpha(1.0f - decided_ / kFlashSec);
		canvas_.Rect(0.0f, 0.0f, width, height, { 0.7f, 0.95f, 1.0f, 0.8f });
	}
	if (decided_ < 0.0f && !passage_.IsArriving())
	{
		canvas_.Cover(UiTheme::kInk, 1.0f - Ease(time_, 0.0f));
	}
}

void TitleScene::SubmitCredits()
{
	canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, HudCanvas::kScreenHeight, UiTheme::kInk);
	canvas_.Text("クレジット", kCreditsX, kCreditsTitleY, kRowTitleFontSize, kBone, TextAlign::Left, false, 0.0f, GlyphRole::Heading);
	const Vector2 from = { kCreditsX, kCreditsLineY };
	const Vector2 to = { kCreditsX + kCreditsLineLength, kCreditsLineY };
	canvas_.Shapes().Line(from, to, kCreditsLineWidth, kCyan);
	Terminal(canvas_.Shapes(), to, kCreditsNodeSize);
	canvas_.Text(kCreditsText, kCreditsX, kCreditsY, kCreditsFontSize, kBone, TextAlign::Left, false);
	const InputIcon icon = usingGamepad_ ? InputIcon::PadA : InputIcon::KeySpace;
	const float iconWidth = canvas_.Icon(icon, kCreditsX, kHintY - (kHintIconHeight - kHintFontSize * kTextLineRatio) * kHalf, kHintIconHeight);
	canvas_.Text("もどる", kCreditsX + iconWidth + kHintIconGap, kHintY, kHintFontSize, kMenuDim, TextAlign::Left, false);
}

void TitleScene::Draw3D()
{
	stageField_.DrawLines();
	if (camera_)
	{
		corruption_.DrawLines(camera_->GetViewProjectionMatrix());
	}
	companion_.DrawLines();
}

void TitleScene::Draw2D()
{
	canvas_.Draw();
	passage_.Draw();
}
