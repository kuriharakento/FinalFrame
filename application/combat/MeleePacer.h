#pragma once

/**
 * @brief 近接ザコの振りかぶりをずらす順番待ち。全部の近接ザコで1つを共有する。
 *
 * - 振りかぶりの出だしと、当たる時刻の両方を空ける（突進は当たるまでが長いので）
 * - 時間は敵の時計。ヒットストップやスローと一緒に伸びる
 */
class MeleePacer
{
public:
	/**
	 * @brief 1フレーム進める。
	 * @param dt 敵の時計の経過秒
	 * @param startGapSec 振りかぶりの出だしを空ける秒
	 * @param impactGapSec 当たる時刻を空ける秒
	 */
	void Update(float dt, float startGapSec, float impactGapSec)
	{
		startGapSec_ = startGapSec;
		impactGapSec_ = impactGapSec;
		sinceStart_ += dt;
		untilImpact_ -= dt;
	}

	/** @brief 当たるまで impactSec の攻撃を、今始めてよいか */
	bool CanStart(float impactSec) const { return sinceStart_ >= startGapSec_ && impactSec >= untilImpact_ + impactGapSec_; }

	/** @brief 攻撃を始めたことを覚える */
	void Start(float impactSec)
	{
		sinceStart_ = 0.0f;
		untilImpact_ = impactSec;
	}

	void Reset()
	{
		sinceStart_ = 1000.0f;
		untilImpact_ = -1000.0f;
	}

private:
	float startGapSec_ = 0.0f;
	float impactGapSec_ = 0.0f;
	// 直近の振りかぶりからの秒と、それが当たるまでの秒（過ぎたら負）
	float sinceStart_ = 1000.0f;
	float untilImpact_ = -1000.0f;
};
