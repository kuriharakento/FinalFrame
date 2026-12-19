#pragma once
#include "framework/Framework.h"

namespace KCE
{
class MyGame : public Framework
{
public:
	//初期化
	void Initialize() override;

	//終了
	void Finalize() override;

	//毎フレーム
	void Update()override;

	//描画
	void Draw()override;

protected:
	//ウィンドウサイズ変更時のコールバック
	void OnResize(uint32_t width, uint32_t height) override;

	/** @brief このゲームの起動時の設定（ウィンドウのタイトル、最初のシーンなど） */
	GameConfig CreateGameConfig() const override;
private:
	// =========================
	//  エンジン設定定数
	// =========================

	// シャドウマップ
	static constexpr float kShadowNearPlane = 0.1f;
	static constexpr float kShadowFarPlane = 200.0f;

	// ImGui スタイル
	static constexpr float kImGuiWindowRounding = 0.0f;
	static constexpr float kImGuiWindowBorderSize = 0.0f;

	// =========================
	//  メンバ関数
	// =========================

#ifdef USE_IMGUI
	/** @brief F11 で、ゲーム画面だけの表示とエディタを切り替える */
	void HandleGameViewToggle();

	/** @brief 「レイアウト」メニュー。名前を付けて保存・読み込み・削除 */
	void DrawLayoutMenu();
	/** @brief コマンドパレットに、再生や表示の切り替えとレイアウトを並べる */
	void RegisterEditorCommands();
	/** @brief Ctrl+1〜9 で、メニューに並ぶ順のレイアウトへ切り替える */
	void HandleLayoutShortcuts();
	/** @brief 初期レイアウトへ戻す。layouts/default.ini があればそれを読む */
	void ResetLayout();
	/** @brief 予約されたレイアウトの読み込みを行う（ウィンドウを描く前に呼ぶ） */
	void ApplyPendingLayoutLoad();
#endif

private:
	// シーン描画用レンダーテクスチャ（ポストプロセス後）
	std::unique_ptr<RenderTexture> sceneRenderTexture_;
#ifdef USE_IMGUI
	// ImGui を全部消して、ゲーム画面だけをウィンドウいっぱいに出しているか
	bool gameViewOnly_ = false;
	// Scene ビューの絵に、ポストエフェクト・2D を含めるか（切ると、デバッグカメラを動かすとき気が散らない）
	bool sceneViewPostEffects_ = true;
	bool sceneViewSprites2D_ = true;
	// レイアウト保存用の名前入力欄
	char layoutNameBuf_[64] = {};
	// 次のフレームで読み込むレイアウトのファイルパス（空なら無し）
	std::string pendingLayoutPath_;
#endif
};
} // namespace KCE

