#pragma once
#include "HitFeedbackProfile.h"

namespace KCE
{
class PostProcessManager;
} // namespace KCE

/**
 * @brief 画面の色が一瞬ずれて戻る「色収差パルス」を、CRT の後処理を借りて出す。
 *
 * - CRT の色収差は親スイッチ（crtEnabled）が要るので、パルスの間だけ CRT を一時的に有効にして、終わったら元に戻す
 * - 元の CRT が切れていたときは、走査線と歪みも一時的に切る（色収差だけが出るように）
 * - 元の CRT が有効で色収差も有効なら、その量にパルスを上乗せする
 * - 実時間で数える（ヒットストップ中も進む）。毎フレームの確保はしない
 * - パルス中に別の CRT 設定（ImGui など）を触っても、終了時に開始前の値へ戻る
 * - 単一スレッド（メインスレッド）から使う
 */
class ChromaticPulse
{
public:
	/**
	 * @brief 後処理を決める。
	 * @param postProcess 所有しない。Framework が持つのでシーンより長く生きる前提。nullptr ならパルスなし
	 * @details 切り替えるとき、動いているパルスは先に Reset で戻しておくこと
	 */
	void SetPostProcess(KCE::PostProcessManager* postProcess) { postProcess_ = postProcess; }

	/**
	 * @brief パルスを始める。
	 * @param peakOffset ずれの最大量（CRT の色収差オフセットと同じ単位）
	 * @param durationSec 秒数（実時間）
	 * @param curve 強さの変わり方
	 * @details すでに動いているときは、より強いほうの量と、より長いほうの時間を残して、始め直す
	 */
	void Start(float peakOffset, float durationSec, ChromaCurve curve);

	/**
	 * @brief パルスを進める。毎フレーム1回呼ぶ。
	 * @param realDeltaSec 実時間の経過秒
	 */
	void Update(float realDeltaSec);

	/** @brief 動いていれば止めて、CRT を開始前に戻す */
	void Reset();

	/** @brief パルス中か */
	bool IsActive() const { return active_; }

private:
	/** @brief 今の経過に合わせて、色収差の量を CRT へ書く */
	void Apply() const;
	/** @brief CRT を開始前の状態に戻す */
	void Restore();

	// 後処理。所有しない（Framework が持つ。シーンより長く生きる）
	KCE::PostProcessManager* postProcess_ = nullptr;

	bool active_ = false;
	float peak_ = 0.0f;
	float duration_ = 0.0f;
	float elapsed_ = 0.0f;
	ChromaCurve curve_ = ChromaCurve::EaseOut;

	// 開始前の CRT の状態。終わったらこれに戻す
	bool savedEnabled_ = false;
	int savedCrtEnabled_ = 0;
	int savedScanline_ = 0;
	int savedDistortion_ = 0;
	int savedChroma_ = 0;
	float savedOffset_ = 0.0f;
	// 開始前から CRT が効いていたか（効いていたなら走査線などはそのまま、色収差の量に上乗せする）
	bool crtWasLive_ = false;
};
