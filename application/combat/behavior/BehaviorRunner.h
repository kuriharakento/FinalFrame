#pragma once
#include <cstddef>
#include <span>

#include "BehaviorGraph.h"

/** @brief 攻撃の時間（秒）。敵の調整値から毎フレーム渡す（グラフには書かない） */
struct BehaviorAttackTiming
{
	float telegraphSec = 0.0f;
	float activeSec = 0.0f;
	float recoverySec = 0.0f;
};

/**
 * @brief 条件とノードが読む値。敵が毎フレーム作って渡す。
 *
 * 並びは、読み込みで渡した BehaviorBindings と同じにする。
 */
struct BehaviorContext
{
	// プレイヤーまでの水平の距離（m）
	float distance = 0.0f;
	std::span<const float> params;
	std::span<const BehaviorAttackTiming> attacks;
};

/** @brief Attack ノードの中の区間 */
enum class BehaviorAttackPhase : std::uint8_t
{
	None, // Attack ノードではない
	Telegraph,
	Strike,
	Recovery,
};

/** @brief 1フレームの結果。敵は「このフレームにすること」をやってから、切り替わりを反映する */
struct BehaviorStep
{
	// このフレームに動いていたノード（切り替わる前）の種類と区間
	BehaviorNodeType type = BehaviorNodeType::Wait;
	BehaviorAttackPhase phase = BehaviorAttackPhase::None;
	// Approach の速さ（m/s）
	float speed = 0.0f;
	// ノードの seconds が過ぎたか
	bool timerDone = false;
	// 別のノードへ移ったか（同じノードへ入り直した場合も true）
	bool nodeChanged = false;
	// 予兆が終わって、判定に入ったか（nodeChanged と同時には立たない）
	bool strikeStarted = false;
};

/**
 * @brief 行動グラフを動かす。敵1体に1つ。
 *
 * - 覚えるのは、今のノード・経過秒・攻撃の区間だけ。確保も文字列比較もしない
 * - 移るのは1フレームに1回まで。線は JSON に書いた順に見て、最初に成り立ったものを通る
 * - 移動・見た目・判定は持たない。敵が BehaviorStep を見て動く
 */
class BehaviorRunner
{
public:
	/**
	 * @brief start のノードから動かし始める。
	 * @param graph 有効なグラフ。所有しない。Stop するまで生きていて、中身も変わらない前提
	 */
	void Start(const BehaviorGraph& graph);

	/** @brief 止める。グラフへの参照も手放す */
	void Stop();

	bool IsRunning() const { return graph_ != nullptr; }

	/**
	 * @brief 1フレーム進める。IsRunning のときだけ呼ぶ。
	 * @param context 条件が読む値
	 * @param dt 経過秒（敵の時計。ヒットストップ中は 0）
	 */
	BehaviorStep Update(const BehaviorContext& context, float dt);

	/**
	 * @brief 合図を届ける。受ける割り込みがあれば、その場で移る。
	 * @param eventSec 合図に付ける秒（$eventSec で読む）
	 * @return 移ったら true。今のノードが受けないなら false
	 */
	bool RaiseEvent(BehaviorEvent event, float eventSec = 0.0f);

	/** @brief 今のノードの番号 */
	size_t GetCurrentNodeIndex() const { return current_; }
	/** @brief 今のノード。動いていなければ nullptr（所有しない） */
	const BehaviorNode* GetCurrentNode() const { return graph_ ? &graph_->GetNode(current_) : nullptr; }
	/** @brief 1つ前のノード。まだ移っていなければ nullptr（所有しない） */
	const BehaviorNode* GetPreviousNode() const { return graph_ && hasPrevious_ ? &graph_->GetNode(previous_) : nullptr; }
	BehaviorAttackPhase GetPhase() const { return phase_; }
	/** @brief 今のノードに入ってからの秒。Attack は、予兆の始まりと判定の始まりで 0 に戻る */
	float GetElapsed() const { return elapsed_; }

private:
	void Enter(size_t node);
	float Resolve(const BehaviorValue& value, const BehaviorContext& context) const;
	bool IsMet(const BehaviorEdge& edge, const BehaviorContext& context, bool timerDone, bool attackDone) const;

	// 動かしているグラフ。所有しない（敵の Field が持つ。Field は Start した敵より長く生きる）
	const BehaviorGraph* graph_ = nullptr;
	size_t current_ = 0;
	size_t previous_ = 0;
	bool hasPrevious_ = false;
	float elapsed_ = 0.0f;
	BehaviorAttackPhase phase_ = BehaviorAttackPhase::None;
	// 最後に届いた合図の秒
	float eventSec_ = 0.0f;
};
