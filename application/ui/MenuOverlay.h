#pragma once
#include <array>
#include <initializer_list>

#include "HudCanvas.h"

namespace KCE
{
class SceneManager;
}

/**
 * @brief 上下入力を「1回倒したら1つ動く」に直す（キー・十字キー・スティック）。
 */
class MenuCursor
{
public:
	/**
	 * @brief 入力を読んで、選んでいる番号を動かす。1フレームに1回呼ぶ。
	 * @param cursor 選んでいる番号
	 * @param count 項目の数（1以上）
	 * @return 動いたら true
	 */
	bool Update(int& cursor, int count);

private:
	// 前フレームにスティックを倒していた向き（-1:下 / 0:なし / 1:上）
	int lastStick_ = 0;
};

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

	void Close() { open_ = false; }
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
	const char* title_ = nullptr;
	bool showControls_ = false;
	std::array<const char*, kMaxItems> items_{};
	KCE::Vector4 accent_{};
	int itemCount_ = 0;
	int cursor_ = 0;
	float age_ = 0.0f;
	float inputDelaySec_ = 0.0f;
	bool open_ = false;
};
