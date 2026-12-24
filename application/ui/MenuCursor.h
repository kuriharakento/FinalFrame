#pragma once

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
