#pragma once

/**
 * @brief シーンをまたいで渡す遊び方の指定。タイトルで決めて、アリーナが読む。
 */
namespace PlaySettings
{
// true ならアリーナは敵を自由に出せる確認用。false ならウェーブ → ボス → 結果の本編
inline bool arenaSandbox = false;
// true ならフィールドは森、false なら遺跡
inline bool forestField = false;
// 「もう一度」で入り直すとき、入場の演出を短くするか。アリーナが読んだら false に戻す
inline bool quickEntrance = false;
// タイトルで選んでいた行（タイトルを作り直しても戻れるように覚える）
inline int titleCursor = 0;

/** @brief 選んでいるフィールドの調整値（Resources からの相対パス） */
inline const char* GetStageFieldPath()
{
	return forestField ? "json/arena/stage/forest.json" : "json/arena/stage/stage1.json";
}

/** @brief フィールド専用の空（resources.json に登録した DDS） */
struct StageSky
{
	const char* broken;
	const char* filled; // 壊れた色のまま、欠けだけ埋めた空
	const char* restored;
};

/** @brief 選んでいるフィールドの空。nullptr なら共通の空のまま */
inline const StageSky* GetStageSky()
{
	static constexpr StageSky kRuins = { "./Resources/textures/sky/ruins_broken.dds", "./Resources/textures/sky/ruins_filled.dds", "./Resources/textures/sky/ruins_restored.dds" };
	return forestField ? nullptr : &kRuins;
}
} // namespace PlaySettings
