#pragma once
#include "MenuCursor.h"

class HudCanvas;

/**
 * @brief 設定画面。タイトルとポーズから開く。
 *
 * - 自分の描画の入れ物は持たない。開いている間は、呼ぶ側の HudCanvas にこれだけを置く
 *   （HudCanvas は文字が矩形より手前に出るので、下の画面の文字と一緒には置けない）
 * - 値は GameSettings に入れて、変えるたびに保存する
 */
class SettingsPanel
{
public:
	void Open();
	void Close() { open_ = false; }
	bool IsOpen() const { return open_; }

	/** @brief 入力を読む。開いている間だけ呼ぶ。「もどる」かパリィのボタンで閉じる */
	void Update();

	/**
	 * @brief 画面を canvas に置く。Begin の後に呼ぶ。
	 * @param visible 全体の不透明度（呼ぶ側が画面ごと消すとき用）
	 */
	void Submit(HudCanvas& canvas, float visible = 1.0f);

private:
	MenuCursor menuCursor_;
	MenuMotion motion_;
	int cursor_ = 0;
	// 開いてからの秒（実時間）
	float age_ = 0.0f;
	// 前フレームにスティックを左右へ倒していた向き（-1:左 / 0:なし / 1:右）
	int lastStickX_ = 0;
	// 最後に触ったのがパッドか（アイコンの切り替え用）
	bool usingGamepad_ = false;
	bool open_ = false;
};
