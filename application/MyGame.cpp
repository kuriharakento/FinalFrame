#include "MyGame.h"

#include <future>
#include <chrono>
#include <filesystem>
#include <windows.h>
#include <Psapi.h>
#include "manager/graphics/ModelManager.h"
#include "manager/graphics/TextureManager.h"
#include "base/Logger.h"
#include "effects/particle/ParticleManager.h"
#include "externals/imgui/imgui_internal.h"
#include "manager/editor/DebugUIManager.h"
#include "manager/editor/ConsoleLog.h"
#include "manager/graphics/LineManager.h"
#include "input/Input.h"
#include "input/GameInput.h"
#include "input/SensorInput.h"
#include "audio/Audio.h"
#include "audio/SoundBoard.h"
#include "settings/GameSettings.h"
#include "ui/BootScreen.h"
#include "ui/GameFonts.h"
#include "ui/LoadPump.h"
#include "ui/RiftPassage.h"

#include "base/PathManager.h"
#include "editor/EditorContext.h"
#include "editor/SceneViewContext.h"
#include "editor/UIEditor.h"
#include "level/LevelManager.h"
#include "manager/graphics/ResourceManifest.h"
#include "gameobject/component/collision/GameObjectCollisionManager.h"
#include "gameobject/manager/GameObjectManager.h"
#include "time/TimeManager.h"
#include "feedback/FrameCut.h"
#include "feedback/GameClockNames.h"
#include "feedback/EffectLayers.h"
#include "feedback/EnemyShield.h"
#include "feedback/ParryCrystals.h"
#include "feedback/SuccessLook.h"

namespace KCE
{
namespace
{
// この環境変数があると、確認用の起動とみなす。普段の起動では付けない
constexpr const wchar_t* kBackgroundLaunchVariable = L"FF_BACKGROUND";

/** @brief メインではないモニターを1つ見つけたら、作業領域（タスクバーを除いた範囲）を渡して探すのをやめる */
BOOL CALLBACK FindSubMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM result)
{
	MONITORINFO info{};
	info.cbSize = sizeof(info);
	if (!GetMonitorInfo(monitor, &info) || (info.dwFlags & MONITORINFOF_PRIMARY) != 0)
	{
		return TRUE;
	}
	*reinterpret_cast<RECT*>(result) = info.rcWork;
	return FALSE;
}

/**
 * @brief ウィンドウを作る瞬間に割り込んで、サブモニターに、前面を奪わずに出す。
 *
 * - 最大化で出すと、遊んでいる全画面のゲームから前面を奪って最小化させる。最大化は止めて、同じ広さで静かに置く
 * - サブモニターが無ければ、メインの邪魔をしないように出さない
 */
LRESULT CALLBACK BackgroundLaunchHook(int code, WPARAM wparam, LPARAM lparam)
{
	if (code == HCBT_ACTIVATE)
	{
		return 1;
	}
	if (code == HCBT_CREATEWND)
	{
		CREATESTRUCT* create = reinterpret_cast<CBT_CREATEWND*>(lparam)->lpcs;
		RECT work{};
		EnumDisplayMonitors(nullptr, nullptr, FindSubMonitor, reinterpret_cast<LPARAM>(&work));
		if (!create->hwndParent && !IsRectEmpty(&work))
		{
			create->x = work.left;
			create->y = work.top;
		}
	}
	if (code == HCBT_MINMAX)
	{
		const HWND window = reinterpret_cast<HWND>(wparam);
		RECT work{};
		EnumDisplayMonitors(nullptr, nullptr, FindSubMonitor, reinterpret_cast<LPARAM>(&work));
		if (!IsRectEmpty(&work))
		{
			SetWindowLongPtr(window, GWL_EXSTYLE, GetWindowLongPtr(window, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
			SetWindowPos(window, HWND_BOTTOM, work.left, work.top, work.right - work.left, work.bottom - work.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
		}
		return 1;
	}
	return CallNextHookEx(nullptr, code, wparam, lparam);
}
} // namespace

///=============================================================================
///						初期化・終了処理
///=============================================================================

void MyGame::Initialize()
{
	// アプリケーションリソースルートの設定
	PathManager::SetApplicationResourceRoot("application/Resources");

	// 確認用の起動は、作業中の画面と入力を奪わないようサブモニターに出す
	const bool isBackgroundLaunch = GetEnvironmentVariableW(kBackgroundLaunchVariable, nullptr, 0) > 0;
	const HHOOK launchHook = isBackgroundLaunch ? SetWindowsHookEx(WH_CBT, BackgroundLaunchHook, nullptr, GetCurrentThreadId()) : nullptr;

	// フレームワークの初期化。ウィンドウが出てから最初の絵までは、暗い画面と題名を見せる
	BootScreen::Begin();
	Framework::Initialize();
	BootScreen::End();

	// 起動が済んだら外す。確認用のウィンドウは、クリックしても前面に出ない
	if (launchHook)
	{
		UnhookWindowsHookEx(launchHook);
	}

	// 輪郭線は敵の雑魚だけに引く（EnemyModel.h）。暗い床から体を離す色で、予兆の金と赤には寄せない
	constexpr float kEnemyOutlineWidth = 2.5f;
	constexpr Vector3 kEnemyOutlineColor = { 0.55f, 0.72f, 1.0f };
	outlineRenderer_->GetSettings().width = kEnemyOutlineWidth;
	outlineRenderer_->GetSettings().color = kEnemyOutlineColor;

	// ゲーム固有の時計。攻撃側と被弾側を別々にヒットストップするため、起動時に作っておく（どのシーンからも名前で使える）
	TimeManager::GetInstance().CreateClock(std::string(GameClockNames::kPlayer));
	TimeManager::GetInstance().CreateClock(std::string(GameClockNames::kEnemy));

	// 影の範囲をカメラのファークリップ(100m)に合わせる。広すぎると遠いカスケードが粗くなって影が消える
	constexpr float kShadowNearPlane = 0.1f;
	constexpr float kShadowFarPlane = 100.0f;
	SetShadowRange(kShadowNearPlane, kShadowFarPlane);

	// 自作コントローラー（マイコン）からの受信を始める。ポートは Settings の「システム > センサー入力」で変えられる
	SensorInput::GetInstance()->Connect("COM3");

	// テクスチャとモデルを読んでる間にワーカーで回す。
	jobSystem_->Submit([]() {});

	// シーンコンテキストの作成
	SceneContext context;
	context = {
		spriteCommon_.get(),
		objectCommon_.get(),
		cameraManager_.get(),
		lightManager_.get(),
		postProcessManager_.get(),
		skybox_.get(),
		shadowMapManager_.get(),
		this,
		depthOfFieldRenderer_.get(),
		volumetricLightRenderer_.get(),
		planarReflection_.get(),
		text3DRenderer_.get(),
	};
	context.dxCommon = dxCommon_.get();
	context.srvManager = srvManager_.get();
	context.sprites = spriteLayer_.get();
	context.glyphAtlas = glyphAtlas_.get();
	context.textSpritePipeline = textSpritePipeline_.get();

	// モデルとテクスチャは、読み込み表（Resources/json/resources.json）から読む。表は Project ウィンドウで編集できる
	ResourceManifest::GetInstance()->Initialize();
	ResourceManifest::GetInstance()->LoadAll(jobSystem_.get());

	// 
	jobSystem_->WaitIdle();

	// GPUの完了待ちをしてから中間リソースを解放
	dxCommon_->ExecuteAndWait();
	TextureManager::GetInstance()->ClearIntermediateResources();

	// 必殺で止めた世界を斬るパス。ポストプロセスより前に置いて、斬り口をブルームで光らせる
	GetRenderPipeline()->InsertPassAfter("DepthOfField", std::make_unique<FrameCutPass>());
	// パリィと回避の成功の色と魔法陣。FrameCut より前に描く
	GetRenderPipeline()->InsertPassAfter("DepthOfField", std::make_unique<SuccessLookPass>());
	// 斬りと撃破の、層を重ねた演出。成功の色より前に描く
	GetRenderPipeline()->InsertPassAfter("DepthOfField", std::make_unique<EffectLayersPass>());
	// パリィで飛び散る結晶。剣の光や粒が結晶と正しく重なるように、半透明より前に描く
	GetRenderPipeline()->InsertPassAfter("Skybox", std::make_unique<ParryCrystalPass>());
	// 盾持ちの敵の盾。体の後ろ側に隠れる面があるので、奥行きを読んで描く
	GetRenderPipeline()->InsertPassAfter("ParryCrystals", std::make_unique<EnemyShieldPass>());

	// アクション入力の初期化。シーンの初期化でロックを掛けられるよう先にやる
	GameInput::GetInstance()->Initialize();

	// ステージの管理。シーンの初期化でステージを読めるよう先にやる
	LevelManager::GetInstance()->Initialize(context);
	// UI エディタ（UI レイアウトの編集）。文字の資源が要るので、context が揃ってから
	UIEditor::GetInstance()->Initialize(context);

	// 当たり判定の準備は1回だけ。コライダーの掃除は、シーンの切り替えのたびに SceneManager が行う
	GameObjectCollisionManager::GetInstance()->Initialize();

	// 音の一覧を読む。最初のシーンから鳴らせるよう先にやる
	SoundBoard::GetInstance().Initialize();
	// 保存してある設定を反映する（音量は音の一覧を読んだ後）
	GameSettings::GetInstance().Load();

	// ゲームの初期化処理
	sceneManager_->Initialize(context);

	// Skyboxの初期化
	skybox_->Initialize(dxCommon_.get(), "./Resources/skybox.dds");

	// シーン描画用レンダーテクスチャ（ポストプロセス後）の初期化
	constexpr float kClearColorValue = 0.1f;  // 暗いグレー
	Vector4 clearColor = { kClearColorValue, kClearColorValue, kClearColorValue, 1.0f };
	sceneRenderTexture_ = std::make_unique<RenderTexture>();
	sceneRenderTexture_->Initialize(
		dxCommon_.get(),
		srvManager_.get(),
		winApp_->GetClientWidth(),
		winApp_->GetClientHeight(),
		DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
		clearColor
	);

#ifdef USE_IMGUI
	RegisterEditorCommands();
#endif

	// 場面の準備と片付けの合間に、ゆがみの絵を1枚出す
	LoadPump::SetPresenter([this](RiftPassage& passage)
	{
		srvManager_->PreDraw();
#ifdef USE_IMGUI
		// エディタを出している間は Scene の枠の中へ描いて、ほかの窓は前のフレームの絵を出し続ける
		if (!gameViewOnly_)
		{
			sceneRenderTexture_->BeginRender();
			Draw2DSetting();
			passage.Draw();
			sceneRenderTexture_->EndRender();

			dxCommon_->PreDraw();
			if (imguiManager_->DrawPreviousFrame(sceneRenderTexture_->GetOpaqueGPUHandle().ptr))
			{
				dxCommon_->PostDraw();
				return;
			}
		}
#endif
		dxCommon_->PreDraw();
		Draw2DSetting();
		passage.Draw();
		dxCommon_->PostDraw();
	});
}

GameConfig MyGame::CreateGameConfig() const
{
	GameConfig config;
	config.windowTitle = L"電脳蝕界";
	config.startSceneName = "TitleScene";
	config.glyphFonts = GameFonts::Create();
	return config;
}

void MyGame::Finalize()
{
	LoadPump::SetPresenter({});
	// ゲームの終了処理
	sceneManager_.reset();

	// シーンがステージを使い終わってから片付ける
	UIEditor::GetInstance()->Finalize();
	LevelManager::GetInstance()->Finalize();
	ResourceManifest::GetInstance()->Finalize();

	// DebugUIManager が消える前に、アクション入力のデバッグ表示を外す
	GameInput::GetInstance()->Finalize();
	// 音は Audio と DebugUIManager が消える前に片付ける
	SoundBoard::GetInstance().Finalize();

	// フレームワークの終了処理
	Framework::Finalize();
}

///=============================================================================
///						更新処理
///=============================================================================

void MyGame::Update()
{
	renderProfiler_->BeginCpuFrame(
		dxCommon_->GetExecutePresentMilliseconds(),
		dxCommon_->GetGpuWaitMilliseconds(),
		dxCommon_->GetFpsWaitMilliseconds(),
		dxCommon_->HasCpuTiming());
	renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::Update);
	renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::FrameworkUpdate);
	// フレームワークの更新処理
	Framework::Update();
	renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::FrameworkUpdate);

	// デバッグカメラで見回している間は、同じキーでプレイヤーが動かないようにする
	if (IsDebugCameraEnabled())
	{
		GameInput::GetInstance()->Lock(InputLockReason::DebugCamera);
	}
	else
	{
		GameInput::GetInstance()->Unlock(InputLockReason::DebugCamera);
	}

	// KCE::Input の更新後に、アクションの状態を作る
	GameInput::GetInstance()->Update();

	// パフォーマンス情報の表示
	Framework::ShowPerformanceInfo();

	// ゲームの更新処理
	renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::SceneUpdate);
	LevelManager::GetInstance()->Update();
	sceneManager_->Update();
	// Project ウィンドウで頼まれたリソースの解放を、描画命令を積む前のここで行う
	LevelManager::GetInstance()->ProcessPendingUnloads(dxCommon_.get());
	ResourceManifest::GetInstance()->ProcessPendingReleases(dxCommon_.get());
	// GameObject の更新と当たり判定は、シーンを問わず、シーンの更新の直後に1回ずつ行う
	GameObjectCollisionManager::GetInstance()->UpdatePreviousPositions();
	GameObjectManager::GetInstance()->Update();
	GameObjectCollisionManager::GetInstance()->CheckCollisions();
	renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::SceneUpdate);

	// BGM・環境音のフェードを進める。スローの間も同じ速さで進める
	SoundBoard::GetInstance().Update(RealClock().GetDeltaTime());

	// パーティクルマネージャーの更新
	// GPU パーティクルのシミュレーションはここで積まれる
	renderProfiler_->BeginPass(mainView_->GetName().c_str(), "ParticleCompute");
	ParticleManager::GetInstance()->Update(cameraManager_.get());
	renderProfiler_->EndPass();
	renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::Update);
}

void MyGame::OnResize(uint32_t width, uint32_t height)
{
	if (sceneRenderTexture_)
	{
		sceneRenderTexture_->Resize(width, height);
	}
}

///=============================================================================
///						描画処理
///=============================================================================

void MyGame::Draw()
{
	srvManager_->PreDraw();

	// 描画順は engine 側の RenderPipeline に集約されている。
	// パスを足すときは Framework::GetRenderPipeline() から差し込むこと。
#ifdef USE_IMGUI
	HandleGameViewToggle();
	if (gameViewOnly_)
	{
		// ゲーム画面だけを出す。Release と同じくバックバッファへ直接描き、
		// ImGui は組み立てだけ終えて描かない（どこかのウィンドウが残って出ることもない）
		renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::RenderCommands);
		// ゲーム画面だけの表示は、本編どおり（Scene ビューの切り替えは効かせない）
		Framework::SetMainViewEffects(true, true);
		Framework::ExecuteRenderPipeline(nullptr);
		renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::RenderCommands);

		// マウスとギズモの基準をウィンドウ全体に合わせる
		POINT clientOrigin = { 0, 0 };
		ClientToScreen(winApp_->GetHwnd(), &clientOrigin);
		const float clientWidth = static_cast<float>(winApp_->GetClientWidth());
		const float clientHeight = static_cast<float>(winApp_->GetClientHeight());
		Input::GetInstance()->SetMouseCorrection({ 0.0f, 0.0f }, { clientWidth, clientHeight });
		SceneViewRect fullRect;
		fullRect.x = static_cast<float>(clientOrigin.x);
		fullRect.y = static_cast<float>(clientOrigin.y);
		fullRect.width = clientWidth;
		fullRect.height = clientHeight;
		SceneViewContext::GetInstance()->SetViewportRect(fullRect);
		SceneViewContext::GetInstance()->SetCamera(cameraManager_->GetActiveCamera());
		// ImGui のウィンドウが無いので、マウスは常にゲームへ渡す
		SceneViewContext::GetInstance()->SetHovered(true);

		renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::ImGui);
		imguiManager_->End();
		renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::ImGui);
		dxCommon_->SetCpuTimingEnabled(renderProfiler_->IsEnabled());
		dxCommon_->PostDraw();
		return;
	}

	// エディタではシーンをImGuiのウィンドウに表示するため、
	// バックバッファではなくレンダーターゲットへ出力する。
	renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::RenderCommands);
	Framework::SetMainViewEffects(sceneViewPostEffects_, sceneViewSprites2D_);
	Framework::ExecuteRenderPipeline(sceneRenderTexture_.get());
	renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::RenderCommands);

	// バックバッファのクリア
	dxCommon_->PreDraw();

	// メインメニューバー
	renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::ImGui);
	DebugUIManager* debugUIManager = DebugUIManager::GetInstance();

	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("表示"))
		{
			debugUIManager->DrawWindowMenu();
			ImGui::Separator();
			if (ImGui::BeginMenu("UIの大きさ"))
			{
				float currentScale = debugUIManager->GetUIScale();
				float scales[] = { 0.50f, 0.75f, 1.00f, 1.25f, 1.50f, 1.75f, 2.00f };
				for (float s : scales)
				{
					char label[32];
					sprintf_s(label, "%d%%", static_cast<int>(s * 100.0f));
					bool selected = (currentScale == s);
					if (ImGui::MenuItem(label, nullptr, &selected))
					{
						debugUIManager->SetUIScale(s);
					}
				}
				ImGui::EndMenu();
			}

			ImGui::Separator();
			if (ImGui::MenuItem("レイアウトをリセット"))
			{
				ResetLayout();
			}

			ImGui::EndMenu();
		}

		DrawLayoutMenu();

		// エンジンやシーンが登録したメニュー（「シーン」など）と、その確認の小窓
		debugUIManager->DrawMainMenus();

		// ImGui を全部消して、ゲーム画面だけを確認する。F11 でも切り替わる
		if (ImGui::MenuItem("ゲーム画面 (F11)"))
		{
			gameViewOnly_ = true;
		}

		// デバッグカメラのオン・オフ。F9 でも切り替わる
		const bool debugCameraEnabled = IsDebugCameraEnabled();
		if (ImGui::MenuItem(debugCameraEnabled ? "デバッグカメラ: ON (F9)###DebugCamera" : "デバッグカメラ: OFF (F9)###DebugCamera"))
		{
			debugCamera_->SetEnabled(!debugCameraEnabled);
		}

		// メニューバー中央にエンジン名を表示
		float menuBarWidth = ImGui::GetWindowWidth();
		float textWidth = ImGui::CalcTextSize("KentoCompoEngine").x;
		ImGui::SameLine((menuBarWidth - textWidth) * 0.5f);
		ImGui::TextUnformatted("KentoCompoEngine");

		// 右端にPerformance（FPSとメモリ使用率）を表示
		float fps = ImGui::GetIO().Framerate;
		PROCESS_MEMORY_COUNTERS memInfo;
		GetProcessMemoryInfo(GetCurrentProcess(), &memInfo, sizeof(memInfo));
		float memUsage = memInfo.WorkingSetSize / (1024.0f * 1024.0f);

		char perfBuf[64];
		sprintf_s(perfBuf, "FPS: %.2f | Mem: %.2f MB", fps, memUsage);
		float perfTextWidth = ImGui::CalcTextSize(perfBuf).x;
		ImGui::SameLine(menuBarWidth - perfTextWidth - 20.0f);
		ImGui::TextUnformatted(perfBuf);

		ImGui::EndMainMenuBar();
	}

	// imgui.ini が無い初回起動は、初期レイアウトにする
	static bool layoutChecked = false;
	if (!layoutChecked)
	{
		layoutChecked = true;
		if (!std::filesystem::exists("imgui.ini"))
		{
			ResetLayout();
		}
	}

	HandleLayoutShortcuts();

	// 前のフレームで選ばれたレイアウトを、ドッキングスペースや各ウィンドウより先に適用する
	ApplyPendingLayoutLoad();

	// ImGui ドッキングスペースの作成
	ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGuiID dockspace_id = ImGui::DockSpaceOverViewport(0, viewport, ImGuiDockNodeFlags_None);

	// 初期レイアウトのファイルが無いときは、コードでドッキングレイアウトを組む
	// 初期レイアウトの後に最初に見せるタブの数。選択タブはフォーカスに合わせて切り替わるので、1フレームに1つずつ当てる
	constexpr int kTabFocusSteps = 2;
	static int pendingTabFocusSteps = 0;
	if (debugUIManager->IsLayoutResetRequested())
	{
		constexpr float kBottomAreaRatio = 0.28f;
		constexpr float kLeftAreaRatio = 0.15f;
		// 右の列はタブが多いので、狭いとタブ名が途中で切れて見分けられない。少し広めに取る
		constexpr float kRightAreaRatio = 0.30f;
		constexpr float kRightBottomRatio = 0.50f;
		debugUIManager->ClearLayoutResetRequest();

		ImGui::DockBuilderRemoveNode(dockspace_id); // 既存レイアウト削除
		ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace); // 空ノード追加
		ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->Size);

		ImGuiID dock_main_id = dockspace_id;
		ImGuiID dock_id_bottom = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Down, kBottomAreaRatio, nullptr, &dock_main_id);
		ImGuiID dock_id_left = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Left, kLeftAreaRatio, nullptr, &dock_main_id);
		ImGuiID dock_id_right = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Right, kRightAreaRatio, nullptr, &dock_main_id);
		ImGuiID dock_id_right_bottom = ImGui::DockBuilderSplitNode(dock_id_right, ImGuiDir_Down, kRightBottomRatio, nullptr, &dock_id_right);

		const auto dockWindows = [debugUIManager](EditorDock location, ImGuiID dockId)
		{
			for (const auto& name : debugUIManager->GetDockWindowNames(location))
			{
				ImGui::DockBuilderDockWindow(name.c_str(), dockId);
			}
		};
		dockWindows(EditorDock::Left, dock_id_left);
		ImGui::DockBuilderDockWindow("Scene###Scene", dock_main_id);
		dockWindows(EditorDock::Right, dock_id_right);
		dockWindows(EditorDock::RightBottom, dock_id_right_bottom);
		dockWindows(EditorDock::Bottom, dock_id_bottom);
		// Console は ConsoleLog が自分で描いていて登録一覧に入らないので、ここで下の段に入れる
		ImGui::DockBuilderDockWindow("###Console", dock_id_bottom);
		ImGui::DockBuilderFinish(dockspace_id);
		pendingTabFocusSteps = kTabFocusSteps;
	}

	// シーンウィンドウ。絵をなるべく大きく見せるため、ウィンドウの内側の余白をなくす
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("Scene###Scene", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleVar();

	// 再生の操作（Unity 風）。中央に「再生・一時停止・コマ送り」のアイコンボタンを並べる。
	// 編集モード（ゲーム時間が止まる）と再生モードは、シーケンサの切り替えと同じ状態。
	// アイコンは線で描く（フォントに記号が無くても出る）
	{
		KCE::EditorContext* editorContext = KCE::EditorContext::GetInstance();
		const bool isPlaying = editorContext->IsPlayMode();
		constexpr float kIconButtonSize = 26.0f;
		constexpr float kIconGap = 4.0f;
		enum class Icon { Play, Pause, Step };
		// アイコンのボタン。押されたら真。active は今の状態（押し込んだ見た目）、disabled は押せない（薄い）
		const auto iconButton = [kIconButtonSize](const char* id, Icon icon, bool active, bool disabled, const char* tooltip) -> bool
		{
			const ImVec2 size(kIconButtonSize, kIconButtonSize);
			const ImVec2 pos = ImGui::GetCursorScreenPos();
			ImGui::PushID(id);
			ImGui::BeginDisabled(disabled);
			const bool clicked = ImGui::InvisibleButton("##icon", size);
			ImGui::EndDisabled();
			const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
			ImGui::PopID();

			ImDrawList* draw = ImGui::GetWindowDrawList();
			ImU32 background = ImGui::GetColorU32(ImGuiCol_Button);
			if (active) { background = ImGui::GetColorU32(ImGuiCol_ButtonActive); }
			else if (hovered && !disabled) { background = ImGui::GetColorU32(ImGuiCol_ButtonHovered); }
			draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), background, 4.0f);

			const ImU32 color = ImGui::GetColorU32(disabled ? ImGuiCol_TextDisabled : ImGuiCol_Text);
			const float cx = pos.x + size.x * 0.5f;
			const float cy = pos.y + size.y * 0.5f;
			const float r = size.x * 0.28f;
			switch (icon)
			{
			case Icon::Play:
				draw->AddTriangleFilled(ImVec2(cx - r * 0.7f, cy - r), ImVec2(cx - r * 0.7f, cy + r), ImVec2(cx + r, cy), color);
				break;
			case Icon::Pause:
				draw->AddRectFilled(ImVec2(cx - r, cy - r), ImVec2(cx - r * 0.25f, cy + r), color);
				draw->AddRectFilled(ImVec2(cx + r * 0.25f, cy - r), ImVec2(cx + r, cy + r), color);
				break;
			case Icon::Step:
				draw->AddTriangleFilled(ImVec2(cx - r, cy - r), ImVec2(cx - r, cy + r), ImVec2(cx + r * 0.4f, cy), color);
				draw->AddRectFilled(ImVec2(cx + r * 0.55f, cy - r), ImVec2(cx + r, cy + r), color);
				break;
			}
			if (hovered && tooltip)
			{
				ImGui::SetTooltip("%s", tooltip);
			}
			return clicked;
		};

		// 余白をなくしているので、タブの下の縁にボタンが食い込まないよう、上を少し空ける。アイコンは窓の真ん中に置く
		const float iconsWidth = kIconButtonSize * 3.0f + kIconGap * 2.0f;
		ImGui::SetCursorPos(ImVec2((std::max)((ImGui::GetWindowWidth() - iconsWidth) * 0.5f, 4.0f), ImGui::GetCursorPosY() + 4.0f));
		const float toolbarY = ImGui::GetCursorPosY();
		if (iconButton("play", Icon::Play, isPlaying, false, "再生（ゲームを動かす）") && !isPlaying)
		{
			editorContext->SetMode(KCE::EditorMode::Play);
		}
		ImGui::SameLine(0.0f, kIconGap);
		if (iconButton("pause", Icon::Pause, !isPlaying, false, "一時停止（ゲーム時間を止めて、編集モードにする）") && isPlaying)
		{
			editorContext->SetMode(KCE::EditorMode::Edit);
		}
		ImGui::SameLine(0.0f, kIconGap);
		// コマ送りは、止まっているときだけ使える
		if (iconButton("step", Icon::Step, false, isPlaying, "コマ送り（止まっているとき、1フレームだけ進める）"))
		{
			editorContext->RequestStepFrame();
		}

		// 絵に含めるもの。デバッグカメラで動かすとき、エフェクトやスプライトが気を散らすなら切る。右端に置く
		const ImGuiStyle& style = ImGui::GetStyle();
		const auto checkboxWidth = [&style](const char* label) { return ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize(label).x; };
		const float checksWidth = checkboxWidth("ポストエフェクト") + style.ItemSpacing.x + checkboxWidth("2D");
		const float checksX = (std::max)(ImGui::GetWindowWidth() - checksWidth - 8.0f, (ImGui::GetWindowWidth() + iconsWidth) * 0.5f + 12.0f);
		ImGui::SameLine(checksX);
		ImGui::SetCursorPosY(toolbarY + (kIconButtonSize - ImGui::GetFrameHeight()) * 0.5f);
		ImGui::Checkbox("ポストエフェクト###ScenePost", &sceneViewPostEffects_);
		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("オフにすると、ブルームやビネットなどを掛けずに映す（トーンマップは残る）。\nカメラのプレビュー窓のポストエフェクトも、同じフレームでは省かれる");
		}
		ImGui::SameLine();
		ImGui::Checkbox("2D###SceneSprites", &sceneViewSprites2D_);
		if (ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("オフにすると、スプライト・文字などの 2D を描かない");
		}
		// ツールバーと絵の間に少し空ける
		ImGui::SetCursorPosY(toolbarY + kIconButtonSize + 4.0f);
	}
	// ゲーム画面の縦横比を保ったまま、パネルに収まる一番大きい大きさで真ん中に貼る。
	// シーンはウィンドウと同じ大きさのテクスチャに描いているので、パネルの形に引き伸ばすと絵がゆがむ
	const ImVec2 available = ImGui::GetContentRegionAvail();
	const float textureAspect = static_cast<float>(winApp_->GetClientWidth()) / (std::max)(static_cast<float>(winApp_->GetClientHeight()), 1.0f);
	ImVec2 viewportSize = available;
	if (available.x > 0.0f && available.y > 0.0f)
	{
		if (available.x / available.y > textureAspect)
		{
			viewportSize.x = available.y * textureAspect;
		}
		else
		{
			viewportSize.y = available.x / textureAspect;
		}
		const ImVec2 cursor = ImGui::GetCursorPos();
		ImGui::SetCursorPos(ImVec2(cursor.x + (available.x - viewportSize.x) * 0.5f, cursor.y + (available.y - viewportSize.y) * 0.5f));
	}
	ImGui::Image((ImTextureID)sceneRenderTexture_->GetOpaqueGPUHandle().ptr, viewportSize);

	// シーンウィンドウの描画領域に合わせてマウス入力を補正する
	ImVec2 imagePos = ImGui::GetItemRectMin();
	ImVec2 imageSize = ImGui::GetItemRectSize();

	POINT clientOrigin = { 0, 0 };
	ClientToScreen(winApp_->GetHwnd(), &clientOrigin);

	KCE::Vector2 offset = { imagePos.x - clientOrigin.x, imagePos.y - clientOrigin.y };
	KCE::Vector2 size = { imageSize.x, imageSize.y };
	Input::GetInstance()->SetMouseCorrection(offset, size);

	// ギズモを重ねて描けるよう、シーン画像の矩形と描画カメラをエンジン側へ渡す
	SceneViewRect sceneViewRect;
	sceneViewRect.x = imagePos.x;
	sceneViewRect.y = imagePos.y;
	sceneViewRect.width = imageSize.x;
	sceneViewRect.height = imageSize.y;
	SceneViewContext::GetInstance()->SetViewportRect(sceneViewRect);
	SceneViewContext::GetInstance()->SetCamera(cameraManager_->GetActiveCamera());
	// シーン画像も ImGui のウィンドウの中なので、上にあるだけで ImGui がマウスを使っている扱いになる。
	// 画像の上かどうかを渡しておき、Input がそこではマウスをゲームへ渡せるようにする（直前の項目はシーン画像）
	SceneViewContext::GetInstance()->SetHovered(ImGui::IsItemHovered());

	// 登録されたSceneエリアのデバッグUIを描画する
	debugUIManager->DrawSceneOverlays();

	ImGui::End();

	// 登録UIはそれぞれ独立ウィンドウとして描く。
	debugUIManager->Draw();

	if (debugUIManager->IsShowConsole())
	{
		bool open = debugUIManager->IsShowConsole();
		ConsoleLog::GetInstance()->Draw(&open);
		debugUIManager->SetShowConsole(open);
	}
	if (pendingTabFocusSteps > 0)
	{
		// 全ウィンドウを作った後なら、ドッキング先の選択タブも確実に切り替わる。
		// ただし同じフレームで2回フォーカスすると後の方しか効かないので、フレームを分ける
		if (pendingTabFocusSteps == kTabFocusSteps)
		{
			// 右上は選んだ物を編集する流れが多いので、Inspector を最初に見せる
			ImGui::SetWindowFocus("###Inspector");
		}
		else
		{
			ImGui::SetWindowFocus("###Console");
		}
		--pendingTabFocusSteps;
	}



#else
	// バックバッファへ直接出力する。
	// クリアのタイミングもパイプライン内のパスが面倒を見る。
	renderProfiler_->BeginCpuSection(RenderProfiler::CpuSection::RenderCommands);
	Framework::ExecuteRenderPipeline(nullptr);
	renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::RenderCommands);
#endif

	imguiManager_->End();
#ifdef USE_IMGUI
	renderProfiler_->BeginPass(mainView_->GetName().c_str(), "ImGui");
	imguiManager_->Draw();
	renderProfiler_->EndPass();
#else
	imguiManager_->Draw();
#endif
	renderProfiler_->EndCpuSection(RenderProfiler::CpuSection::ImGui);
	dxCommon_->SetCpuTimingEnabled(renderProfiler_->IsEnabled());
	dxCommon_->PostDraw();
}

#ifdef USE_IMGUI
void MyGame::HandleGameViewToggle()
{
	// 文字を打っている間は取らない。ほかのショートカットとそろえる
	if (ImGui::GetIO().WantTextInput)
	{
		return;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_F11, false))
	{
		gameViewOnly_ = !gameViewOnly_;
	}
}

namespace
{
// 保存したレイアウトを置くフォルダ（imgui.ini と同じく作業ディレクトリ基準）
constexpr const char* kLayoutDirectory = "layouts";
// 初期レイアウト。「レイアウト」メニューで default という名前で保存すると差し替わる
constexpr const char* kDefaultLayoutPath = "layouts/default.ini";
// Ctrl+1〜9 で切り替えられる数
constexpr size_t kLayoutShortcutCount = 9;

/** @brief 保存済みのレイアウト。default を先頭にして、残りは名前順（番号が入れ替わりにくいように）。 */
std::vector<std::filesystem::path> FindLayouts()
{
	std::vector<std::filesystem::path> layouts;
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(kLayoutDirectory, ec))
	{
		if (entry.is_regular_file() && entry.path().extension() == ".ini")
		{
			layouts.push_back(entry.path());
		}
	}
	std::sort(layouts.begin(), layouts.end(), [](const std::filesystem::path& a, const std::filesystem::path& b)
	{
		const bool isDefaultA = a.stem() == "default";
		const bool isDefaultB = b.stem() == "default";
		return isDefaultA != isDefaultB ? isDefaultA : a < b;
	});
	return layouts;
}

// ImGui はファイルの場所を UTF-8 で受け取る。string() のままだと、日本語の名前が読み書きできない
std::string ToUtf8(const std::filesystem::path& path)
{
	const std::u8string utf8 = path.u8string();
	return std::string(utf8.begin(), utf8.end());
}
}

void MyGame::ResetLayout()
{
	if (std::filesystem::exists(kDefaultLayoutPath))
	{
		pendingLayoutPath_ = kDefaultLayoutPath;
	}
	else
	{
		DebugUIManager::GetInstance()->RequestLayoutReset();
	}
}

void MyGame::DrawLayoutMenu()
{
	if (!ImGui::BeginMenu("レイアウト"))
	{
		return;
	}

	// 保存済みのレイアウト。選ぶだけで切り替わる
	const std::vector<std::filesystem::path> layouts = FindLayouts();
	for (size_t i = 0; i < layouts.size(); ++i)
	{
		char shortcut[16] = {};
		if (i < kLayoutShortcutCount)
		{
			sprintf_s(shortcut, "Ctrl+%zu", i + 1);
		}
		if (ImGui::MenuItem(ToUtf8(layouts[i].stem()).c_str(), shortcut))
		{
			// 読み込みはウィンドウを描く前に行う必要があるので、適用は予約しておく
			pendingLayoutPath_ = ToUtf8(layouts[i]);
		}
	}
	if (layouts.empty())
	{
		ImGui::TextDisabled("保存されたレイアウトはありません");
	}

	ImGui::Separator();

	// 名前を付けて今のレイアウトを保存する
	ImGui::SetNextItemWidth(160.0f);
	const bool enterPressed = ImGui::InputTextWithHint("##LayoutName", "新しいレイアウト名", layoutNameBuf_, sizeof(layoutNameBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::SameLine();
	if ((ImGui::Button("保存") || enterPressed) && layoutNameBuf_[0] != '\0')
	{
		std::filesystem::create_directories(kLayoutDirectory);
		const std::filesystem::path path = std::filesystem::path(kLayoutDirectory) / std::filesystem::path(reinterpret_cast<const char8_t*>((std::string(layoutNameBuf_) + ".ini").c_str()));
		ImGui::SaveIniSettingsToDisk(ToUtf8(path).c_str());
		layoutNameBuf_[0] = '\0';
	}

	if (ImGui::BeginMenu("今の配置で上書き", !layouts.empty()))
	{
		for (const auto& layout : layouts)
		{
			if (ImGui::MenuItem(ToUtf8(layout.stem()).c_str()))
			{
				ImGui::SaveIniSettingsToDisk(ToUtf8(layout).c_str());
			}
		}
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("削除", !layouts.empty()))
	{
		for (const auto& layout : layouts)
		{
			if (ImGui::MenuItem(ToUtf8(layout.stem()).c_str()))
			{
				std::error_code ec;
				std::filesystem::remove(layout, ec);
			}
		}
		ImGui::EndMenu();
	}

	ImGui::EndMenu();
}

void MyGame::RegisterEditorCommands()
{
	DebugUIManager::GetInstance()->RegisterCommands(this, [this](std::vector<KCE::EditorCommand>& commands)
	{
		KCE::EditorContext* editorContext = KCE::EditorContext::GetInstance();
		commands.push_back({ "操作", editorContext->IsPlayMode() ? "一時停止" : "再生", [editorContext]()
		{
			editorContext->SetMode(editorContext->IsPlayMode() ? KCE::EditorMode::Edit : KCE::EditorMode::Play);
		} });
		commands.push_back({ "表示", "ゲーム画面だけにする (F11)", [this]() { gameViewOnly_ = true; } });
		commands.push_back({ "表示", "デバッグカメラの切り替え (F9)", [this]() { debugCamera_->SetEnabled(!IsDebugCameraEnabled()); } });
		commands.push_back({ "レイアウト", "初期レイアウトに戻す", [this]() { ResetLayout(); } });
		for (const std::filesystem::path& layout : FindLayouts())
		{
			const std::string path = ToUtf8(layout);
			commands.push_back({ "レイアウト", ToUtf8(layout.stem()), [this, path]() { pendingLayoutPath_ = path; } });
		}
	});
}

void MyGame::HandleLayoutShortcuts()
{
	for (size_t i = 0; i < kLayoutShortcutCount; ++i)
	{
		const ImGuiKeyChord chord = ImGuiMod_Ctrl | static_cast<ImGuiKey>(ImGuiKey_1 + i);
		if (!ImGui::Shortcut(chord, ImGuiInputFlags_RouteGlobal))
		{
			continue;
		}
		const std::vector<std::filesystem::path> layouts = FindLayouts();
		if (i < layouts.size())
		{
			pendingLayoutPath_ = ToUtf8(layouts[i]);
		}
	}
}

void MyGame::ApplyPendingLayoutLoad()
{
	if (pendingLayoutPath_.empty())
	{
		return;
	}
	ImGui::LoadIniSettingsFromDisk(pendingLayoutPath_.c_str());
	pendingLayoutPath_.clear();
}
#endif
} // namespace KCE
