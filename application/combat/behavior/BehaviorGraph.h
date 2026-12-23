#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

/** @brief ノードの種類。JSON の type と同じ名前 */
enum class BehaviorNodeType : std::uint8_t
{
	Wait,     // その場で待つ。seconds が無ければ、線の条件が成り立つまでずっと
	Approach, // プレイヤーへ近づく（speed）
	Attack,   // 予兆 → 判定 → 隙の1セット（attack の名前で中身を引く）
	HitStun,  // のけぞり（seconds）
	Die,      // 倒れた（seconds 経ったら砕ける）。ここからはどこへも行かない
	Count,
};

/** @brief 線の条件の種類 */
enum class BehaviorConditionType : std::uint8_t
{
	Always,     // いつでも（when を書かなかったとき）
	Distance,   // プレイヤーまでの距離が min 以上 max 以下
	TimerDone,  // ノードの seconds が過ぎた
	AttackDone, // Attack ノードの隙まで終わった
	Count,
};

/** @brief 外から届く合図。割り込みの条件になる */
enum class BehaviorEvent : std::uint8_t
{
	Hurt,    // 被弾した（まだ生きている）
	Killed,  // HP が 0 になった
	Parried, // パリィされた。のけぞりの秒が一緒に届く（$eventSec で読む）
	Count,
};

/**
 * @brief JSON の数値。そのままの数か、敵の調整値の名前（"$moveSpeed" など）。
 *
 * 名前は読み込み時に番号へ直しておく。実行中は文字列を見ない。
 */
struct BehaviorValue
{
	// 数で書かれた
	static constexpr int kLiteral = -1;
	// "$eventSec"。最後に届いた合図の秒
	static constexpr int kEventSec = -2;

	float literal = 0.0f;
	// 0 以上なら BehaviorBindings::params の番号
	int param = kLiteral;
};

/** @brief 行動の箱1つ */
struct BehaviorNode
{
	std::string id;
	BehaviorNodeType type = BehaviorNodeType::Wait;
	// 続く長さ（秒）。Wait / HitStun / Die で使う
	BehaviorValue seconds;
	bool hasSeconds = false;
	// 進む速さ（m/s）。Approach で使う
	BehaviorValue speed;
	// BehaviorBindings::attacks の番号。Attack で使う
	int attack = -1;
	// エディタでの置き場所。実行には使わない
	float editorX = 0.0f;
	float editorY = 0.0f;
};

/** @brief 線1本。from のノードにいて、条件が成り立ったら to へ移る */
struct BehaviorEdge
{
	std::uint8_t from = 0;
	std::uint8_t to = 0;
	BehaviorConditionType condition = BehaviorConditionType::Always;
	// Distance の範囲（端を含む）。書かなかった側は見ない
	BehaviorValue minDistance;
	BehaviorValue maxDistance;
	bool hasMin = false;
	bool hasMax = false;
};

/** @brief 割り込み。合図が届いた瞬間に、fromMask のノードから to へ飛ぶ */
struct BehaviorInterrupt
{
	// ノードの番号のビット（bit i = ノード i から受ける）
	std::uint32_t fromMask = 0;
	std::uint8_t to = 0;
	BehaviorEvent event = BehaviorEvent::Hurt;
};

/**
 * @brief 敵が「グラフから使ってよい名前」を教える表。読み込み時に、名前を番号へ直すのに使う。
 */
struct BehaviorBindings
{
	// 調整値の名前（JSON では頭に $ を付ける）
	std::span<const std::string_view> params;
	// 攻撃の名前
	std::span<const std::string_view> attacks;
};

/**
 * @brief 敵の行動のグラフ（データだけ）。JSON は Resources/json/arena/behavior/<敵>.json。
 *
 * - 実行中の状態は持たない。同じグラフを何体もの BehaviorRunner が一緒に読む
 * - 読み込みは全部調べてから差し替える。1つでもおかしければ、グラフは「無効」になる（落ちない）
 */
class BehaviorGraph
{
public:
	// ノードの上限。割り込みの fromMask（32 ビット）に収まる数
	static constexpr size_t kMaxNodes = 32;
	static constexpr size_t kMaxEdges = 64;
	static constexpr size_t kMaxInterrupts = 16;

	/**
	 * @brief ファイルから読む。失敗したらログを出して、無効にする。
	 * @param relativePath application/Resources からの相対パス
	 * @param bindings 敵が用意する名前の表
	 * @return 使えるグラフなら true
	 */
	bool Load(const std::string& relativePath, const BehaviorBindings& bindings);

	/**
	 * @brief JSON の中身から組み立てる。失敗したら無効にして、理由を GetError に残す。
	 * @return 使えるグラフなら true
	 */
	bool Build(const nlohmann::json& json, const BehaviorBindings& bindings);

	bool IsValid() const { return valid_; }
	/** @brief 無効になった理由。有効なら空 */
	const std::string& GetError() const { return error_; }

	size_t GetNodeCount() const { return nodeCount_; }
	size_t GetEdgeCount() const { return edgeCount_; }
	size_t GetInterruptCount() const { return interruptCount_; }
	const BehaviorNode& GetNode(size_t i) const { return nodes_[i]; }
	const BehaviorEdge& GetEdge(size_t i) const { return edges_[i]; }
	const BehaviorInterrupt& GetInterrupt(size_t i) const { return interrupts_[i]; }
	size_t GetStart() const { return start_; }

	/** @brief ノードの種類の名前（JSON の type と同じ） */
	static const char* GetTypeName(BehaviorNodeType type);

private:
	bool Parse(const nlohmann::json& json, const BehaviorBindings& bindings);
	bool ParseNode(const nlohmann::json& json, const BehaviorBindings& bindings);
	bool ParseEdge(const nlohmann::json& json, const BehaviorBindings& bindings);
	bool ParseInterrupt(const nlohmann::json& json);
	bool ParseValue(const nlohmann::json& json, const char* key, const BehaviorBindings& bindings, BehaviorValue& out, bool& outFound);
	bool Validate();
	void WarnSuspicious() const;
	int FindNode(std::string_view id) const;
	bool Fail(const std::string& reason);

	std::array<BehaviorNode, kMaxNodes> nodes_{};
	std::array<BehaviorEdge, kMaxEdges> edges_{};
	std::array<BehaviorInterrupt, kMaxInterrupts> interrupts_{};
	size_t nodeCount_ = 0;
	size_t edgeCount_ = 0;
	size_t interruptCount_ = 0;
	size_t start_ = 0;
	bool valid_ = false;
	std::string error_;
};
