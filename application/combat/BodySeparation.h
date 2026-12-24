#pragma once
#include <array>
#include <cstddef>

#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class GameObject;
} // namespace KCE
class BossEncounter;
class NoiseSoldierField;
class RushEnemyField;
class ShooterEnemyField;

/**
 * @brief 体の押し離しの調整値。JSON は Resources/json/arena/body_separation.json。敵の半径は各敵の bodyRadius を使う。
 */
class BodySeparationTuning : public ArenaTuningBase
{
public:
	BodySeparationTuning();

	// プレイヤーの体の半径（m）。武器や腕が触れて見えないように、当たり判定の 0.5 より少し広くする
	float playerRadius = 0.7f;
	// 押し離す速さの上限（m/s）。深く重なっても瞬間移動に見えないようにする
	float pushSpeed = 10.0f;
	// ボスが動く割合（0〜1）。残りはプレイヤーが動く。雑魚は全部自分が動く。ダウン中とフェーズ移行中のボスは動かない
	float bossYield = 0.2f;
};

/**
 * @brief 敵とプレイヤー、敵同士の体の重なりを、床の平面の上で離す。
 *
 * - 毎フレーム Begin → Add → Solve の順に呼ぶ。確保はしない
 * - 突進中の敵は入れない（手前で止めると当たらなくなる）
 * - 雑魚は自分がどく。壁で下がれない分だけ、プレイヤーが下がる
 */
class BodySeparation
{
public:
	/** @brief 調整値を読む（シーンの初期化で1回） */
	void Initialize();

	/** @brief 前のフレームの体を忘れる */
	void Begin() { count_ = 0; }

	/** @brief 生きている敵を加える */
	void Add(const NoiseSoldierField& field);
	void Add(const RushEnemyField& field);
	void Add(const ShooterEnemyField& field);
	void Add(BossEncounter& encounter);

	/**
	 * @brief 重なりを離す。
	 * @param player プレイヤー。所有しない
	 * @param playerPassing 敵をすり抜けている最中か（回避・スキル）。true なら敵同士だけ離す
	 * @param limit 動ける範囲の端（中心から。m）
	 * @param dt プレイヤーの時計の経過秒。敵だけのスロー中も、いつもの速さで離すため
	 */
	void Solve(KCE::GameObject* player, bool playerPassing, float limit, float dt);

	BodySeparationTuning& GetTuning() { return tuning_; }

private:
	/** @brief 離す対象1体 */
	struct Body
	{
		// 所有は GameObjectManager。Begin から Solve までの間だけ使う
		KCE::GameObject* object = nullptr;
		float radius = 0.0f;
		// 動く割合（0〜1）
		float yield = 1.0f;
		// 範囲の端から空ける距離（m）
		float edgeMargin = 0.0f;
	};
	// ノイズ兵・突進型・射撃型の枠とボスが、全部入る数
	static constexpr size_t kMaxBodies = 32;

	void AddBody(KCE::GameObject* object, float radius, float yield, float edgeMargin = 0.0f);

	BodySeparationTuning tuning_;
	std::array<Body, kMaxBodies> bodies_{};
	size_t count_ = 0;
};
