#pragma once
#include <array>
#include <initializer_list>

#include "HudCanvas.h"
#include "MenuCursor.h"
#include "SettingsPanel.h"

namespace KCE
{
class SceneManager;
}

/**
 * @brief ゲームの上にかぶせる選択メニュー（ポーズ・クリア・ゲームオーバー）。
 *
 * - HUD とは別の HudCanvas を持つ。HUD の文字より手前に出したいので、HUD の後に Draw する
 * - 時間は実時間。ゲームの時計を止めていても動く
 */
class MenuOverlay
{
public:
	static constexpr int kMaxItems = 4;

	/** @brief 描画の入れ物を作る。シーンの Initialize で1回 */
	bool Initialize(KCE::SceneManager* sceneManager);

	/**
	 * @brief メニューを開く。
	 * @param title 大きな見出し。文字列リテラルを渡す（ポインタを持ち続ける）
	 * @param items 項目（kMaxItems まで）。これも文字列リテラル
	 * @param accent 見出しと選択中の帯の色
	 * @param inputDelaySec 開いてから決定を受け付けるまでの秒（連打で飛ばさないように）
	 */
	void Open(const char* title, std::initializer_list<const char*> items, const KCE::Vector4& accent, float inputDelaySec = 0.0f);

	/**
	 * @brief 右側に操作の一覧を出す。Open の後に呼ぶ
	 */
	void ShowControls() { showControls_ = true; }

	/**
	 * @brief 最後の項目の上に「設定」を足す。Open の後に呼ぶ。
	 * @details 「設定」の開け閉めはここで済ませる。Update の戻り値は Open に渡した並びの番号のまま
	 */
	void ShowSettings();

	void Close()
	{
		open_ = false;
		settings_.Close();
	}
	bool IsOpen() const { return open_; }

	/**
	 * @brief 入力と演出を進める。開いている間だけ呼ぶ。
	 * @return 決定した項目の番号。まだなら -1
	 */
	int Update();

	/** @brief Draw2D で呼ぶ。閉じていれば何もしない */
	void Draw();

private:
	void Submit();

	HudCanvas canvas_;
	MenuCursor menuCursor_;
	SettingsPanel settings_;
	// 「設定」の行番号。無ければ -1
	int settingsIndex_ = -1;
	const char* title_ = nullptr;
	bool showControls_ = false;
	// 「設定」の分を1つ多く持つ
	std::array<const char*, kMaxItems + 1> items_{};
	KCE::Vector4 accent_{};
	int itemCount_ = 0;
	int cursor_ = 0;
	float age_ = 0.0f;
	float inputDelaySec_ = 0.0f;
	bool open_ = false;
};
