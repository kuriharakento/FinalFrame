#pragma once
#include <cstddef>

#include "math/Vector3.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class LightManager;
} // namespace KCE

/**
 * @brief 剣の光の調整値。JSON は Resources/json/arena/sword_light.json。
 */
class SwordLightTuning : public ArenaTuningBase
{
public:
	SwordLightTuning();

	// 振りの光と、当たった瞬間の光の色
	KCE::Vector3 swingColor = { 0.45f, 0.8f, 1.0f };
	KCE::Vector3 hitColor = { 0.8f, 0.92f, 1.0f };
	// 技ごとの強さ
	float step1Intensity = 2.0f;
	float step2Intensity = 2.8f;
	float step3Intensity = 4.4f;
	float sweepIntensity = 4.2f;
	float thrustIntensity = 3.8f;
	// 光の届く距離（m）。強い技ほど広がる
	float radiusMin = 6.5f;
	float radiusMax = 11.0f;
	// 当たったときに、振りの強さへ足す倍率と、消えるまでの秒
	float hitBoost = 0.9f;
	float hitFadeSec = 0.2f;
	// 振りの光が立ち上がる秒と、消える秒
	float riseSec = 0.03f;
	float fadeSec = 0.16f;
	// 光の高さの下限（m）。低すぎると床の1点だけが光る
	float minHeight = 1.2f;
};

/** @brief SwordLight に渡す、このフレームの剣の様子 */
struct SwordLightInput
{
	// 判定が出ている最中か
	bool swinging = false;
	// 技の番号（ComboTuning::steps と同じ）
	size_t move = 0;
	// このフレームに新しく当たったか
	bool hit = false;
	// 剣の位置（ワールド）
	KCE::Vector3 position;
	// 全体の強さ（0〜1）。世界の壊れ具合を渡す
	float strength = 1.0f;
};

/**
 * @brief 剣を振るたびに、剣の位置の点光源を短く光らせる。
 *
 * - 実時間で消えるので、ヒットストップで止まっている間も残光が進む
 * - 点光源は1つだけ使い回す。毎フレームの確保はしない
 */
class SwordLight
{
public:
	/** @param lightManager 所有しない。シーンより長く生きる */
	void Initialize(KCE::LightManager* lightManager);
	void Finalize();
	/** @param realDt 経過秒（実時間） */
	void Update(const SwordLightInput& input, float realDt);
	SwordLightTuning& GetTuning() { return tuning_; }

private:
	float IntensityOf(size_t move) const;

	SwordLightTuning tuning_;
	// 所有しない。シーンより長く生きる
	KCE::LightManager* lightManager_ = nullptr;
	// 振りの光と、当たった光の残り（0〜1）
	float swing_ = 0.0f;
	float hit_ = 0.0f;
	// 最後に振った技の強さと場所。振り終わりの残光に使う
	float power_ = 0.0f;
	KCE::Vector3 position_;
};
