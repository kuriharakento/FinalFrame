#pragma once

/**
 * @brief 起動の読み込みの間、白い画面の代わりに暗い画面と題名を出す。
 *
 * - ウィンドウを作るのも出すのも engine の中なので、ウィンドウのメッセージに割り込んで GDI で描く
 * - 描いた絵は、ゲームの最初の絵が出るまで残る
 */
namespace BootScreen
{
/** @brief ウィンドウを作る前に呼ぶ */
void Begin();

/** @brief ウィンドウができた後に呼んで、割り込みを外す */
void End();
}
