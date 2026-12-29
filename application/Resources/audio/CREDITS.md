# 音の出どころ

| ファイル | 素材 | 作者 | ライセンス |
|---|---|---|---|
| se/swing_light_01, 02 / swing_heavy_01 | 20 Sword Sound Effects (Attacks and Clashes) https://opengameart.org/content/20-sword-sound-effects-attacks-and-clashes | StarNinjas | CC0 |
| se/parry_*, just_dodge_01, hit_tail_01（重ねて加工） | VCSL (Versilian Community Sample Library) https://github.com/sgossner/VCSL | Versilian Studios ほか | CC0 |
| se/hit_low_02（重ねて加工。合成の低音も足した） | 同上 | Versilian Studios ほか | CC0 |
| se/hit_weak_*, hit_medium_*, hit_strong_*（重ねて加工。合成の低音も足した） | VCSL（同上）と RPG Sound Pack https://opengameart.org/content/rpg-sound-pack | Versilian Studios ほか / artisticdude | CC0 |
| se/hit_low_01, attack_cue, enemy_down, boss_appear / phase / down / defeat | Sci-fi Sounds https://kenney.nl/assets/sci-fi-sounds | Kenney | CC0 |
| se/boss_shatter, ui_select, ui_decide, tutorial_success | Interface Sounds https://kenney.nl/assets/interface-sounds | Kenney | CC0 |
| se/dodge, companion_assist, companion_counter | RPG Sound Pack https://opengameart.org/content/rpg-sound-pack | artisticdude | CC0 |
| bgm/bgm_battle.mp3 | JRPG Epic Rock Battle Theme #1 https://opengameart.org/content/jrpg-epic-rock-battle-theme-1 | HydroGene | CC0 |
| bgm/bgm_boss.mp3 | Boss Battle (loop) https://opengameart.org/content/boss-battle-loop | Alex McCulloch (Pro Sensory)。作者名をクレジットに入れてほしいとの依頼あり | CC0 |

## 加工と合成で作った音

`tools/audio/make_attack_se.py` が作る。材料は上の表の CC0 の wav と、スクリプト内の合成（サイン波・のこぎり波・矩形波・雑音）だけ。

| ファイル | 使った wav | 作り方 |
|---|---|---|
| se/enemy_slam_01 | hit_low_02, hit_medium_03 | 下がる低音に、低くした打撃、割れる雑音と石の粒、こもった地響きを重ねた |
| se/enemy_slash_01, 02 | swing_heavy_01 | 3本ずらした帯域の雑音を細かく刻み、低くした振りとのこぎり波を足して歪ませた |
| se/enemy_dash_01 | hit_low_01 | 蹴り出しの低音、上がっていくうなりと風、2歩目の踏み込み |
| se/ult_ready_01 | parry_tail_01（逆再生） | 駆け上がる矩形波と、吸い込む音 |
| se/ult_slash_01 | なし | 下がるのこぎり波、掛け合わせた波、短い高い雑音 |
| se/ult_strike_01 | hit_strong_01, parry_01 | 落ちる低音と下降音に、刻んだ電子の和音を重ねた |
| se/ult_burst_01 | boss_defeat_01 | 低い衝撃に、矩形波の粒を音階で散らした |
| se/player_down_01 | hit_strong_02, hit_low_02 | 重い当たり、途切れながら段になって下がる電子音、0.85秒に膝をつく低音 |

ここに無い wav は `tools/audio/make_placeholder_se.py` で合成した仮の音。
