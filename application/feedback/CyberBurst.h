#pragma once
#include <array>
#include <cstddef>

#include "math/Vector3.h"

namespace KCE
{
class Camera;
class GameObject;
} // namespace KCE

/**
 * @brief 当たった瞬間の、サイバーな線の演出（閃光の筋・グリッチの帯・斬った向きの太い線）。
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
		Hard,  // 白と鉄の灰色（硬い体に弾かれた）
		Bind,  // 白と若草色（お供の縛り）
	};

	/**
	 * @brief 演出を1つ出す。空きが無ければ、いちばん古いものを使い回す。
	 * @param position 中心（ワールド）
	 * @param direction 当てた向き。ゼロなら全方向に散る
	 * @param size 大きさの倍率（1 が中攻撃）
	 * @param tone 色の組み合わせ
	 */
	void Emit(const KCE::Vector3& position, const KCE::Vector3& direction, float size, Tone tone);

	/**
	 * @brief 斬った向きの太い光の線を1本残す。空きが無ければ、いちばん古いものを使い回す。
	 * @param position 線の中心（ワールド）
	 * @param direction 刃が通った向き。ほぼゼロなら出さない
	 * @param length 線の長さ（m）。0 なら出さない
	 * @param sec 消えるまでの秒。0 なら出さない
	 * @param target 斬り跡を追わせる相手。所有しない。消す・隠す前に Detach を呼ぶ
	 * @details 線が消えたあと、相手の体に切れ目が少し残る。長い線ほど太く、切れ目も長く残る
	 */
	void EmitSlash(const KCE::Vector3& position, const KCE::Vector3& direction, float length, float sec, const KCE::GameObject* target = nullptr);

	/** @brief target を追うのをやめる。切れ目はその場に残る */
	void Detach(const KCE::GameObject* target);

	/** @brief 経過を進める。毎フレーム1回 */
	void Update(float realDt);

	/**
	 * @brief 線を積む。Draw3D で呼ぶ。
	 * @param camera 画面に正対させる向きを取る。nullptr なら何もしない
	 */
	void Draw(const KCE::Camera* camera) const;

	/** @brief 全部消す */
	void Clear() { bursts_ = {}; slashes_ = {}; }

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

	/** @brief 斬った向きの線1本 */
	struct Slash
	{
		KCE::Vector3 position{};
		KCE::Vector3 direction{};
		float length = 0.0f;
		float age = 0.0f;
		float duration = 0.0f;
		// 線が消えたあと、切れ目が残る秒
		float markSec = 0.0f;
		// 追う相手と、出したときの相手の位置。target は所有しない（GameObjectManager が持つ。Detach で外れる）
		const KCE::GameObject* target = nullptr;
		KCE::Vector3 targetOrigin{};
	};

	/** @brief 斬った向きの線を積む */
	void DrawSlashes(const KCE::Vector3& cameraPosition) const;

	static constexpr size_t kMaxSlashes = 8;
	std::array<Slash, kMaxSlashes> slashes_{};

	static constexpr size_t kMaxBursts = 16;
	std::array<Burst, kMaxBursts> bursts_{};
	int nextSeed_ = 1;
};
