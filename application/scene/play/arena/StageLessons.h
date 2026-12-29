#pragma once
#include "ArenaTuning.h"
#include "ui/HudState.h"

/** @brief 合図の表示の選び方（設定画面の「合図の表示」） */
enum class CueMode
{
	Auto, // 最初は出して、できるようになったら小さくする
	Show,
	Hide,
};

/** @brief 第一ステージの教え方の調整値（json/arena/stage_lessons.json） */
class StageLessonsTuning : public ArenaTuningBase
{
public:
	StageLessonsTuning();

	// この回数防いだら、合図を小さくする
	int compactAfterSuccess = 3;
	// この回数続けて受けたら、大きい合図へ戻す
	int fullAfterHits = 2;
	// 初めての金と赤は、敵をこの倍率まで遅くする
	float firstSlowScale = 0.3f;
	// 遅くしている時間の上限（秒。実時間）
	float firstSlowMaxSec = 1.6f;
	// ボス戦の案内を続けて出す時の間隔（秒。実時間）
	float tipGapSec = 3.5f;
};

/**
 * @brief 第一ステージで、戦いながら1つずつ覚えてもらうための段取り。
 *
 * - 合図の大きさ、初回だけのスロー、ボス戦で初めて使える物の案内を決める
 * - 敵も画面も触らない。シーンが聞いて使う
 */
class StageLessons
{
public:
	/** @brief 最初の状態に戻す。調整値もここで読む */
	void Reset();

	/** @brief パリィかジャスト回避が成功した */
	void OnDefended();
	/** @brief 攻撃を受けた */
	void OnHit();

	/** @brief 今出す合図。設定が「出さない」なら None */
	DefendCue Filter(DefendCue cue, CueMode mode) const;
	/** @brief 合図を小さくするか */
	bool IsCompact(CueMode mode) const;

	/**
	 * @brief 敵の時計に掛ける倍率。初めての金と赤だけ 1 より小さい。
	 * @param cue いまの合図
	 * @param realDt 実時間の秒
	 */
	float UpdateSlow(DefendCue cue, float realDt);

	/**
	 * @brief ボス戦で、初めて使えるようになった物の案内。
	 * @return 出す文（文字列リテラル）。無ければ nullptr
	 */
	const char* UpdateBossTip(bool fighting, bool canBind, bool bound, bool canFinal, float realDt);

private:
	StageLessonsTuning tuning_;
	int successes_ = 0;
	int hitsInRow_ = 0;
	// 金と赤の初回スロー。used は始めたか、slowing は今遅くしている色
	bool parrySlowUsed_ = false;
	bool dodgeSlowUsed_ = false;
	DefendCue slowing_ = DefendCue::None;
	float slowSec_ = 0.0f;
	bool bindTaught_ = false;
	bool coreTaught_ = false;
	bool finalTaught_ = false;
	float tipWait_ = 0.0f;
};
