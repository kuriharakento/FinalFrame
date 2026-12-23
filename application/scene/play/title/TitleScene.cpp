#include "TitleScene.h"

// scene
#include "engine/scene/manager/SceneManager.h"
#include "engine/scene/factory/SceneFactory.h"
#include "input/GameInput.h"
#include "audio/SoundBoard.h"
#include "audio/SoundNames.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

REGISTER_SCENE(TitleScene);

namespace
{
// 遷移先のシーン名
constexpr char kTutorialSceneName[] = "Tutorial";
constexpr char kArenaSceneName[] = "Arena";

// メニューの項目名（kMenuCount 個）
constexpr const char* kMenuLabels[] = { "はじめから", "アリーナ（デバッグ）" };

// スティックを上下に倒したとみなすしきい値
constexpr float kStickThreshold = 0.6f;

// 画面表示（基準の高さ 1080 に対する倍率で拡縮する）
constexpr float kHudReferenceHeight = 1080.0f;
constexpr float kTitleFontSize = 96.0f;
constexpr float kTitleY = 0.22f;
constexpr float kMenuFontSize = 44.0f;
constexpr float kMenuTopY = 0.5f;
constexpr float kMenuLineHeight = 80.0f;
constexpr float kHintFontSize = 22.0f;
constexpr float kHintBottomMargin = 60.0f;
constexpr float kCursorGap = 28.0f;
constexpr float kShadowOffset = 2.0f;
} // namespace

void TitleScene::Initialize()
{
}

void TitleScene::OnFinalize()
{
}

void TitleScene::CommonUpdate()
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();

	// 上下で選ぶ。キー・十字キーは押した瞬間、スティックは倒した瞬間だけ動かす
	int move = 0;
	if (input->IsTriggered(KCE::GameAction::MoveForward)) { move = -1; }
	if (input->IsTriggered(KCE::GameAction::MoveBack)) { move = 1; }
	const float stickY = input->GetMoveVector().y;
	int stickDirection = 0;
	if (stickY > kStickThreshold) { stickDirection = 1; }
	if (stickY < -kStickThreshold) { stickDirection = -1; }
	if (stickDirection != 0 && stickDirection != lastStickDirection_)
	{
		// 上に倒したら項目は前へ（番号は減る）
		move = -stickDirection;
	}
	lastStickDirection_ = stickDirection;
	cursor_ = (cursor_ + move + kMenuCount) % kMenuCount;
	if (move != 0)
	{
		SoundBoard::GetInstance().Play(SoundNames::kUiSelect);
	}

	// 決定。はじめから = チュートリアル、アリーナ（デバッグ）= これまで通り
	if (input->IsTriggered(KCE::GameAction::Select))
	{
		SoundBoard::GetInstance().Play(SoundNames::kUiDecide);
		sceneManager_->ChangeScene(cursor_ == 0 ? kTutorialSceneName : kArenaSceneName);
	}
}

void TitleScene::Draw3D()
{
}

void TitleScene::Draw2D()
{
#ifdef USE_IMGUI
	// 画面文字は ImGui の前景に出す（アリーナの HUD と同じ流儀）
	ImDrawList* list = ImGui::GetForegroundDrawList();
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImFont* font = ImGui::GetFont();
	const float s = viewport->Size.y / kHudReferenceHeight;
	const auto drawCentered = [&](const char* text, float size, float y, ImU32 color)
	{
		const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
		const ImVec2 pos = { viewport->Pos.x + (viewport->Size.x - textSize.x) * 0.5f, y };
		// 影を1枚敷いて読みやすくする
		list->AddText(font, size, { pos.x + kShadowOffset * s, pos.y + kShadowOffset * s }, IM_COL32(0, 0, 0, 200), text);
		list->AddText(font, size, pos, color, text);
		return textSize;
	};

	drawCentered("FINAL FRAME", kTitleFontSize * s, viewport->Pos.y + viewport->Size.y * kTitleY, IM_COL32(120, 255, 255, 255));
	for (int i = 0; i < kMenuCount; ++i)
	{
		const bool selected = i == cursor_;
		const float y = viewport->Pos.y + viewport->Size.y * kMenuTopY + kMenuLineHeight * s * static_cast<float>(i);
		const ImVec2 size = drawCentered(kMenuLabels[i], kMenuFontSize * s, y, selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(130, 150, 170, 255));
		if (selected)
		{
			// 選んでいる項目の左に矢印を出す
			const float x = viewport->Pos.x + (viewport->Size.x - size.x) * 0.5f - kCursorGap * s - kMenuFontSize * s * 0.5f;
			list->AddText(font, kMenuFontSize * s, { x, y }, IM_COL32(255, 220, 90, 255), ">");
		}
	}
	drawCentered("W / S・十字キー・スティックで選ぶ    SPACE / A で決定", kHintFontSize * s,
		viewport->Pos.y + viewport->Size.y - kHintBottomMargin * s, IM_COL32(180, 200, 220, 200));
#endif
}
