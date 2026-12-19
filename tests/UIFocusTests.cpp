#include "ui/UIFocus.h"
#include <cassert>

using namespace KCE;

int main()
{
	// 2 列 x 3 行のボタン。番号は左上から右へ、下へ（0 1 / 2 3 / 4 5）
	UIFocusCandidate grid[6];
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 2; ++column)
		{
			grid[row * 2 + column].area = { 100.0f + column * 200.0f, 100.0f + row * 100.0f, 150.0f, 60.0f };
		}
	}

	// フォーカスが無いときは、向きによらず最初の有効な部品
	assert(FindNextFocus(grid, 6, -1, UINavigation::Down) == 0);
	assert(FindNextFocus(grid, 6, -1, UINavigation::Left) == 0);
	grid[0].enabled = false;
	assert(FindNextFocus(grid, 6, -1, UINavigation::None) == 1);
	grid[0].enabled = true;

	// 4 方向。真横・真下が選ばれる
	assert(FindNextFocus(grid, 6, 0, UINavigation::Right) == 1);
	assert(FindNextFocus(grid, 6, 0, UINavigation::Down) == 2);
	assert(FindNextFocus(grid, 6, 3, UINavigation::Left) == 2);
	assert(FindNextFocus(grid, 6, 3, UINavigation::Up) == 1);
	assert(FindNextFocus(grid, 6, 2, UINavigation::Down) == 4);

	// 端では動かない
	assert(FindNextFocus(grid, 6, 0, UINavigation::Up) == 0);
	assert(FindNextFocus(grid, 6, 0, UINavigation::Left) == 0);
	assert(FindNextFocus(grid, 6, 5, UINavigation::Down) == 5);
	assert(FindNextFocus(grid, 6, 5, UINavigation::Right) == 5);

	// 方向なしは、今のまま
	assert(FindNextFocus(grid, 6, 3, UINavigation::None) == 3);

	// 無効な部品は飛ばす。真下が無効なら、その先へ
	grid[2].enabled = false;
	assert(FindNextFocus(grid, 6, 0, UINavigation::Down) == 4 || FindNextFocus(grid, 6, 0, UINavigation::Down) == 3);
	// 斜めより真下を選ぶ（0 の真下は 2 だが無効 → 4 のほうが、斜めの 3 より真っ直ぐ先にある）
	assert(FindNextFocus(grid, 6, 0, UINavigation::Down) == 4);
	grid[2].enabled = true;

	// 今のフォーカスが無効になったら、最初の有効な部品へ
	grid[3].enabled = false;
	assert(FindNextFocus(grid, 6, 3, UINavigation::Down) == 0);
	grid[3].enabled = true;

	// 範囲外の番号、空の一覧
	assert(FindNextFocus(grid, 6, 99, UINavigation::Down) == 0);
	assert(FindNextFocus(nullptr, 0, -1, UINavigation::Down) == -1);
	for (auto& item : grid) { item.enabled = false; }
	assert(FindNextFocus(grid, 6, -1, UINavigation::Down) == -1);
	return 0;
}
