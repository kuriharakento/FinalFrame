#pragma once
#include <array>
#include <cstddef>

#include "math/Vector3.h"

namespace KCE
{
class Camera;
} // namespace KCE

/**
 * @brief 当たった瞬間の、サイバーな線の演出（閃光の筋・グリッチの帯）。
 *
 * - 色は 1 を大きく超える HDR にして、ブルームでにじませる
 * - 形はすべて乱数の種から毎フレーム作り直すので、持つのは発生位置と経過だけ。毎フレームの確保はしない
 * - 時間は実時間（ヒットストップ中も動く）
 */
class CyberBurst
{
public:
	/** @brief 色の組み合わせ */
	enum class Tone
	{
		Hit,   // 青の芯と紫がかった赤の影（自機の攻撃）
		Guard, // 金と青（パリィ。お供の守り）
		Break, // 赤と白（ボスの崩し・撃破）
	};

	/**
	 * @brief 演出を1つ出す。空きが無ければ、いちばん古いものを使い回す。
	 * @param position 中心（ワールド）
	 * @param direction 当てた向き。ゼロなら全方向に散る
	 * @param size 大きさの倍率（1 が中攻撃）
	 * @param tone 色の組み合わせ
	 */
	void Emit(const KCE::Vector3& position, const KCE::Vector3& direction, float size, Tone tone);

	/** @brief 経過を進める。毎フレーム1回 */
	void Update(float realDt);

	/**
	 * @brief 線を積む。Draw3D で呼ぶ。
	 * @param camera 画面に正対させる向きを取る。nullptr なら何もしない
	 */
	void Draw(const KCE::Camera* camera) const;

	/** @brief 全部消す */
	void Clear() { bursts_ = {}; }

private:
	struct Burst
	{
		KCE::Vector3 position{};
		KCE::Vector3 direction{};
		float size = 1.0f;
		float age = 0.0f;
		float duration = 0.0f;
		int seed = 0;
		Tone tone = Tone::Hit;
	};

	static constexpr size_t kMaxBursts = 16;
	std::array<Burst, kMaxBursts> bursts_{};
	int nextSeed_ = 1;
};
