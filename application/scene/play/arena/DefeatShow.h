#pragma once
#include <algorithm>

/**
 * @brief 体力が尽きてから負けの画面までの時間を数える。
 *
 * - 短い止め → 暗くなりながら崩れる → 結果。絵を作るのはシーンと PlayerModel
 * - 時間は実時間（ヒットストップやスローの影響を受けない）
 */
class DefeatShow
{
public:
	// 当たった瞬間に止める秒
	static constexpr float kStopSec = 0.18f;

	void Reset() { active_ = false; elapsed_ = 0.0f; }
	void Start() { active_ = true; elapsed_ = 0.0f; }

	/**
	 * @brief 1フレーム進める。
	 * @param realDt 実時間の経過秒
	 * @param totalSec 結果を出すまでの秒
	 * @param skip 早送りのボタンが押された
	 * @return 結果を出す時になったら true
	 */
	bool Update(float realDt, float totalSec, bool skip)
	{
		elapsed_ += realDt;
		return elapsed_ >= totalSec || (skip && elapsed_ >= kSkipAfterSec);
	}

	bool IsActive() const { return active_; }
	float GetElapsed() const { return elapsed_; }
	/** @brief 画面の暗さ（0〜1）。止めの後から暗くなる */
	float GetDark01() const { return active_ ? std::clamp((elapsed_ - kStopSec * 0.5f) / kDarkSec, 0.0f, 1.0f) : 0.0f; }

private:
	// 暗くなりきるまでの秒
	static constexpr float kDarkSec = 0.9f;
	// 攻撃の連打で、倒れる前に飛ばしてしまわないための間
	static constexpr float kSkipAfterSec = 0.45f;

	bool active_ = false;
	float elapsed_ = 0.0f;
};
