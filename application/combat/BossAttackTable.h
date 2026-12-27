#pragma once
#include <array>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

/**
 * @brief ボスの攻撃の種類。判定の形と動き方が変わる。
 */
enum class BossAttackType
{
	Rush,  // 直線に高速で突っ込む。range = 突進の距離、width = 判定の半径、speed = 速さ
	Slam,  // 周囲への円形の範囲攻撃。range = 円の半径。判定は出た瞬間の1回
	Combo, // 連続の打撃。range = 打撃の中心までの前方距離、width = 打撃の半径、hitCount 回、hitIntervalSec 間隔、speed = 踏み込みの速さ
	Wave,  // 地面を走る波。range = 飛ぶ距離、width = 波の幅（半径）、speed = 波の速さ、hitCount 本を fanAngleDeg 間隔で扇状に出す
};

NLOHMANN_JSON_SERIALIZE_ENUM(BossAttackType, {
	{ BossAttackType::Rush, "Rush" },
	{ BossAttackType::Slam, "Slam" },
	{ BossAttackType::Combo, "Combo" },
	{ BossAttackType::Wave, "Wave" },
})

/**
 * @brief ボスの攻撃1つぶんの定義（表の1行）。JSON にそのまま出し入れする。
 *
 * - 攻撃は「予兆 → 判定 → 隙」の3区間。時間は全部ボスの時計の秒（フェーズ2では速くなる）
 * - 選ばれ方は weight（重み）と、距離・体力の割合・直前と同じかの条件で決まる
 * - JSON に無い項目は、ここの初期値のまま
 */
struct BossAttackDef
{
	// 名前（ImGui・ログ・エディタ用）
	std::string name = "attack";
	BossAttackType type = BossAttackType::Rush;

	// --- 3区間の時間 ---
	// 予兆の長さ（秒）。体の変形・色・地面の表示でひと目で分かる区間
	float telegraphSec = 1.0f;
	// 予兆の最後のこの秒数は、向きを固定する（それまではプレイヤーを追って向く）
	float lockSec = 0.3f;
	// 予兆中と連撃の間に、自機を追って回る速さ（度/秒）。0 なら boss.json の aimTurnSpeedDegrees。
	// 遅いほど、横や背中へ回った相手に当たらない
	float aimTurnDegrees = 0.0f;
	// 判定の区間の長さ（秒）。Slam は衝撃の見せ時間、Wave は発射の余韻、Combo は最後の打撃の余韻。Rush は range / speed、判定の長さは range / speed で決まる
	float activeSec = 0.3f;
	// 隙の長さ（秒）。ここが反撃のチャンス
	float recoverySec = 1.6f;

	// --- 形（type で意味が変わる。BossAttackType の説明を見る） ---
	float range = 10.0f;
	float width = 1.5f;
	float speed = 20.0f;
	int hitCount = 1;
	float hitIntervalSec = 0.5f;
	float fanAngleDeg = 0.0f;

	// --- プレイヤーへの当たり ---
	int damage = 20;
	// ヒット演出のプロファイル名（weak / medium / strong）と強さ
	std::string hitProfile = "strong";
	float hitIntensity = 0.8f;

	// --- パリィ・ジャスト回避 ---
	// パリィできるか。false にすると構えても受けられない（緩急を付ける用）
	bool parryable = true;
	// ジャスト回避の対象にするか
	bool justDodgeable = true;
	// パリィで崩したときの隙の長さ（秒）。recoverySec より長くする
	float parryRecoverSec = 2.5f;
	// パリィできるのは、ボスの体からこの距離以内にいるときだけ（m）。0 なら制限なし
	float parryReach = 0.0f;

	// --- 選ばれ方 ---
	// 重み。フェーズ1 / フェーズ2。0 なら選ばれない
	float weight = 1.0f;
	float weightPhase2 = 1.0f;
	// プレイヤーまでの距離の条件（m）。minDistance 以上、maxDistance 以下。maxDistance が 0 以下なら上限なし
	float minDistance = 0.0f;
	float maxDistance = 0.0f;
	// ボスの体力の割合の条件（0〜1）。min 以上、max 以下
	float minHpRatio = 0.0f;
	float maxHpRatio = 1.0f;
	// true なら、直前に出した攻撃と同じものは選ばない
	bool avoidRepeat = true;
	// この技を出す前に取る間合い（m）。0 なら preferredDistance
	float idealDistance = 0.0f;
	// フェーズ2だけ、この技の直後に続ける技の名前。空なら続けない
	std::string followUpPhase2;

	// 予兆の色（HDR。A は使わない）
	std::array<float, 4> telegraphColor = { 4.0f, 0.5f, 0.3f, 1.0f };
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(BossAttackDef,
	name, type, telegraphSec, lockSec, aimTurnDegrees, activeSec, recoverySec,
	range, width, speed, hitCount, hitIntervalSec, fanAngleDeg,
	damage, hitProfile, hitIntensity,
	parryable, justDodgeable, parryRecoverSec, parryReach,
	weight, weightPhase2, minDistance, maxDistance, minHpRatio, maxHpRatio, avoidRepeat,
	idealDistance, followUpPhase2,
	telegraphColor)

/**
 * @brief ボスの攻撃パターンの表。JSON は Resources/json/arena/boss_attacks.json（{ "attacks": [ ... ] }）。
 *
 * - コードに攻撃を埋めず、ここに行を足すだけで攻撃が増える（将来のエディタはこの JSON を編集する）
 * - 行数は kMaxAttacks まで。配列は最初に確保して、あとは増やさない（毎フレームの確保をしない）
 * - 読み書きは ArenaTuning と同じく PathManager で解決したパスで自前で行う
 */
class BossAttackTable
{
public:
	// 表の最大行数
	static constexpr size_t kMaxAttacks = 16;

	BossAttackTable();

	/**
	 * @brief JSON から表を読む。ファイルが無い・壊れているときは今の表のまま。
	 * @param relativePath application/Resources からの相対パス
	 * @return 読めたら true
	 */
	bool Load(const std::string& relativePath);

	/** @brief 今の表を Load / 前回の Save のパスに書く */
	bool Save() const;

	/** @brief 初期の4種（突進・叩きつけ・連続攻撃・衝撃波）に戻す */
	void ResetToDefault();

	size_t GetCount() const { return attacks_.size(); }
	const BossAttackDef& Get(size_t index) const { return attacks_[index]; }
	BossAttackDef& Get(size_t index) { return attacks_[index]; }

	/** @brief 表の全行（エディタの保存・復元用） */
	const std::vector<BossAttackDef>& GetAll() const { return attacks_; }

	/** @brief 表の全行を置き換える。kMaxAttacks を超えた分は捨てる（エディタの Undo 用） */
	void SetAll(const std::vector<BossAttackDef>& attacks);

	/**
	 * @brief 行を挿入する。
	 * @param index 入れる位置（範囲外なら末尾）
	 * @return 入ったら true。kMaxAttacks に達していたら false
	 */
	bool Insert(size_t index, const BossAttackDef& def);

	/** @brief 行を消す。範囲外なら何もしない */
	void Remove(size_t index);

	/**
	 * @brief 名前から行の番号を探す。
	 * @return 見つからなければ -1
	 */
	int FindIndex(const std::string& name) const;

	/** @brief ImGui に表の編集 UI と Save / Load ボタンを描く */
	void DrawImGui();

private:
	std::vector<BossAttackDef> attacks_;
	// 保存先（application/Resources からの相対）
	std::string path_;
};
