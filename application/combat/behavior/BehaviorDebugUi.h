#pragma once

class BehaviorGraph;
class BehaviorRunner;

/** @brief 行動グラフのデバッグ表示（ImGui）。呼ぶ側でウィンドウを開いておく */
namespace BehaviorDebugUi
{
/** @brief グラフが使えるか、使えないなら理由を出す */
void DrawGraphStatus(const BehaviorGraph& graph);

/**
 * @brief 今動いているノードと経過秒を1行で出す。
 * @param name 敵の種類の名前
 * @param index 敵の番号
 */
void DrawRunner(const char* name, int index, const BehaviorRunner& runner);
} // namespace BehaviorDebugUi
