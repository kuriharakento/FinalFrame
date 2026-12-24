#pragma once

class HudCanvas;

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
 * @brief 選択の帯の動き。行から行への滑りと、決定したときの光を持つ。
 *
 * - 見た目だけ。どれを選んでいるかは、呼ぶ側の番号がすぐに変わる
 */
class MenuMotion
{
public:
	/** @brief 滑らせずに cursor の位置へ置く。画面を開くときに呼ぶ */
	void Reset(int cursor);

	/**
	 * @brief 進める。1フレームに1回呼ぶ。
	 * @param cursor 今選んでいる番号
	 * @param dt 実時間の経過秒
	 */
	void Update(int cursor, float dt);

	/** @brief 選んでいる行を光らせる。滑っている途中なら、行の位置まで飛ばす */
	void Flash();

	/** @brief 帯の位置（行の番号。滑っている間は小数） */
	float GetPosition() const;
	/** @brief その行に帯がどれだけ重なっているか（0〜1） */
	float GetWeight(int row) const;
	/** @brief 光の強さ（1 から 0 へ消える） */
	float GetFlash() const;

private:
	// 滑り始めの位置と、向かう行
	float from_ = 0.0f;
	int target_ = 0;
	// 滑りの進み（0〜1）
	float slide_ = 1.0f;
	// 光の残り秒
	float flashSec_ = 0.0f;
};

/**
 * @brief 選択の帯と、左の四角と、決定の光を置く。行の文字とは別に、1画面に1回呼ぶ。
 * @param y 0 行目の上端
 * @param pitch 行の間隔
 */
void DrawMenuBand(HudCanvas& canvas, float x, float y, float pitch, float width, const MenuMotion& motion);

/**
 * @brief 決定の光だけを置く。矩形のまわりへ広がりながら消える。
 * @param flash 光の強さ（MenuMotion::GetFlash）
 */
void DrawMenuFlash(HudCanvas& canvas, float x, float y, float width, float height, float flash);

/**
 * @brief 行の文字と罫線を置く。帯が重なるほど右へ寄り、文字が墨色になる。
 * @param selected 選んでいる行か（太字にする）
 * @param weight 帯の重なり（MenuMotion::GetWeight）
 */
void DrawMenuRow(HudCanvas& canvas, const char* label, float x, float y, float width, bool selected, float weight);
