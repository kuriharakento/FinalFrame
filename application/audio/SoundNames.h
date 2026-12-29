#pragma once

/**
 * @brief コードから鳴らす音の名前。中身（ファイル・音量など）は json/audio/sounds.json に書く。
 *
 * 命中・パリィ・ボスの演出の音は、ここではなく hit/ の JSON の soundName で指定する。
 */
namespace SoundNames
{
// --- プレイヤー ---
inline constexpr char kSwingLight[] = "swing_light";
inline constexpr char kSwingHeavy[] = "swing_heavy";
inline constexpr char kDodge[] = "dodge";
inline constexpr char kPlayerHurt[] = "player_hurt";
inline constexpr char kPlayerDown[] = "player_down";

// --- 必殺技 ---
inline constexpr char kUltReady[] = "ult_ready";
inline constexpr char kUltSlash[] = "ult_slash";
inline constexpr char kUltStrike[] = "ult_strike";
inline constexpr char kUltBurst[] = "ult_burst";

// --- 敵 ---
inline constexpr char kAttackCue[] = "attack_cue";
inline constexpr char kEnemySlam[] = "enemy_slam";
inline constexpr char kEnemySlash[] = "enemy_slash";
inline constexpr char kEnemyDash[] = "enemy_dash";
inline constexpr char kEnemyShot[] = "enemy_shot";
inline constexpr char kEnemyImpact[] = "enemy_impact";
inline constexpr char kEnemyDown[] = "enemy_down";
inline constexpr char kBossAppear[] = "boss_appear";

// --- お供 ---
inline constexpr char kCompanionAssist[] = "companion_assist";

// --- UI・チュートリアル ---
inline constexpr char kUiSelect[] = "ui_select";
inline constexpr char kUiDecide[] = "ui_decide";
inline constexpr char kTutorialSuccess[] = "tutorial_success";

// --- ループ ---
inline constexpr char kAmbientField[] = "amb_field";
inline constexpr char kBgmBattle[] = "bgm_battle";
inline constexpr char kBgmBoss[] = "bgm_boss";
} // namespace SoundNames
