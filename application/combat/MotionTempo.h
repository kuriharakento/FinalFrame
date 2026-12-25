#pragma once
#include <algorithm>

/**
 * @brief 動きの緩急の曲線。進み具合（0〜1）を渡すと、緩急を付けた進み具合を返す。
 *
 * 見た目と前進にだけ使う。判定や受付の時間は変えない。
 */
namespace MotionTempo
{
// 構えに入り切る割合。残りは止めて見せる
inline constexpr float kSettleRatio = 0.65f;
// 振り切った形で止まる割合
inline constexpr float kHoldRatio = 0.35f;

/** @brief 最初が速く、終わりで緩む */
inline float EaseOut(float t)
{
	const float rest = 1.0f - std::clamp(t, 0.0f, 1.0f);
	return 1.0f - rest * rest * rest;
}

/** @brief 最初が遅く、終わりで一気に速くなる */
inline float EaseIn(float t)
{
	const float p = std::clamp(t, 0.0f, 1.0f);
	return p * p * p;
}

/** @brief ゆっくり動き出して、ゆっくり止まる */
inline float Smooth(float t)
{
	const float p = std::clamp(t, 0.0f, 1.0f);
	return p * p * (3.0f - 2.0f * p);
}

/** @brief 早めに構えの形へ入って、そのまま止まる */
inline float SettleAndHold(float t) { return EaseOut(t / kSettleRatio); }

/** @brief 振り切った形で止まってから、ゆるく戻る */
inline float HoldAndRelease(float t) { return Smooth((t - kHoldRatio) / (1.0f - kHoldRatio)); }

/** @brief 緩急の強さで混ぜる。0 で元の動き、1 で緩急つき */
inline float Mix(float plain, float shaped, float tempo) { return plain + (shaped - plain) * std::clamp(tempo, 0.0f, 1.0f); }
} // namespace MotionTempo
