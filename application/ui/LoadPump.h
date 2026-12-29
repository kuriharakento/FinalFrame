#pragma once
#include <functional>

class RiftPassage;

/**
 * @brief 場面の準備と片付けの合間に、ゆがみの絵を1枚ずつ出す。
 *
 * - 物をたくさん作るループで Tick を呼ぶ。前の絵から少したっていたら1枚出す
 * - 全部メインスレッド。Begin していない間の Tick は何もしない
 */
namespace LoadPump
{
/**
 * @brief 1枚出す手順を登録する。MyGame が起動時に呼び、終了時に空を渡して外す
 */
void SetPresenter(std::function<void(RiftPassage&)> present);

/**
 * @brief ここから Tick で絵を出す
 * @param passage 所有しない。End まで生きていること（今の場面のメンバを渡す）
 */
void Begin(RiftPassage& passage);
void Tick();
void End();

/**
 * @brief 場面の GameObject を、絵を出しながら少しずつ片付ける
 * @details OnFinalize の最後で呼ぶ。GPU が前の絵を描き終わっていて、この後は誰も GameObject に触らないこと
 */
void ReleaseSceneObjects();
}
