#pragma once
#include <string_view>

/**
 * @brief アプリが足す時計の名前。MyGame の起動時に TimeManager::CreateClock で作る。
 *
 * - どちらも Game の子。ヒットストップは「攻撃側だけ」「被弾側だけ」を別々に止めるために分けている
 * - GameObject には SetClock(名前) で割り当てる。子オブジェクトは親の時計に従う
 */
namespace GameClockNames
{
// プレイヤー側（攻撃側）の時計
inline constexpr std::string_view kPlayer = "Player";
// 敵・的（被弾側）の時計
inline constexpr std::string_view kEnemy = "Enemy";
} // namespace GameClockNames
