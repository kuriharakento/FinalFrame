#pragma once
#include "math/Vector3.h"

namespace KCE
{
class Camera;
}

/**
 * @brief ボスを倒した後のクリア演出の段取り。時刻からカメラ・お供の光・世界の直り具合・光の線を決める。
 *
 * - 流れ: 寄りで破片と暗さを吸い込む → 一瞬静かになる → 放つ → 一気に引いてステージ全体を見せる → 二人の背中へ戻る
 * - 時間は「演出が始まってからの秒」だけで決める。飛ばしたときは kEndSec を渡せば最後の姿になる
 * - 字幕は json/sequence/arena_clear.json（長さもそちらを合わせる）
 */
class ClearShow
{
public:
	static constexpr float kAbsorbStartSec = 0.3f;
	static constexpr float kAbsorbEndSec = 3.1f;
	static constexpr float kReleaseSec = 3.8f;
	static constexpr float kRestoredSec = 6.6f;
	static constexpr float kEndSec = 10.0f;

	/** @brief 撃破した場所から、カメラの向き（水平の角度。ラジアン）を決める。端と角ではステージの向こうを見る */
	static float ChooseViewYaw(const KCE::Vector3& playerPosition);

	/**
	 * @brief 演出を始める。
	 * @param playerPosition 撃破した時の自機の位置
	 * @param viewYaw ChooseViewYaw の向き
	 */
	void Start(const KCE::Vector3& playerPosition, float viewYaw);

	/** @brief この秒の自機の向き（ラジアン）。始めはカメラ向き、引いている間に世界のほうへ振り向く */
	float GetPlayerYaw(float sec) const;
	/** @brief 吸い込みの進み（0〜1） */
	static float GetAbsorb(float sec);
	/** @brief 世界の直り具合（0〜1） */
	static float GetRestore(float sec);
	/** @brief お供の光の強さ。吸うたびに脈打つ */
	static float GetGlow(float sec);

	/** @brief この秒のカメラの姿勢を書く */
	void ApplyCamera(float sec, KCE::Camera& camera) const;

	/** @brief 吸い込まれる暗さと、放つ光の線を描く。Draw3D で呼ぶ（確保はしない） */
	void DrawLines(float sec, const KCE::Vector3& companionPosition) const;

private:
	struct Pose
	{
		KCE::Vector3 position;
		KCE::Vector3 target;
		float fov = 0.0f;
	};

	KCE::Vector3 player_;
	// カメラの前と右（水平の単位ベクトル）
	KCE::Vector3 forward_;
	KCE::Vector3 right_;
	float viewYaw_ = 0.0f;
};
