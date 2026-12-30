#pragma once
#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "math/Vector3.h"

class AttackCue;
struct AttackCueLead;
class BossAttackTable;
class ComboTuning;
class DodgeTuning;
class NoiseSoldierTuning;
class ParryTuning;
class RushEnemyTuning;
struct BossAttackDef;

/**
 * @brief 攻撃エディタが編集する対象。全部 ArenaScene が持っているもの。
 *
 * - 生ポインタは全部、所有しない。ArenaScene が持ち主で、エディタも ArenaScene が持つので寿命は同じ
 * - 編集は実体を直接書き換える。だから、ドラッグした値はそのまま実行中のゲームに反映される
 */
struct AttackEditorContext
{
	ComboTuning* combo = nullptr;
	BossAttackTable* bossTable = nullptr;
	NoiseSoldierTuning* soldier = nullptr;
	RushEnemyTuning* rusher = nullptr;
	// 読むだけ（パリィ・ジャスト回避の窓を、時間軸に重ねて出す用）
	const ParryTuning* parry = nullptr;
	const DodgeTuning* dodge = nullptr;
	// 合図・範囲の描画を借りる。プレビューで使う
	const AttackCue* cue = nullptr;
};

/**
 * @brief プレイヤーと敵の攻撃を、時間軸で作って調整する ImGui エディタ。
 *
 * - 対象: コンボの各段、ボスの攻撃の表、ノイズ兵の殴り、突進型の突進
 * - 時間軸: 予兆（構え）→ 判定 → 隙（戻り）の帯を、境目のドラッグで伸ばし縮みできる
 * - 敵の攻撃には、合図・パリィ窓・ジャスト回避窓を重ねて出す（数値は parry.json / dodge.json から）
 * - 保存は既存の JSON にそのまま書く（形式は変えない）
 * - 閉じているあいだは何もしない（ImGui も線も出さない）
 * - Undo などの保存用の状態は JSON 1つにまとめる。取るのはクリックした瞬間だけ（毎フレームではない）
 */
class AttackEditor
{
public:
	/** @brief 編集対象をつなぐ。ArenaScene の初期化のあとに呼ぶ */
	void SetContext(const AttackEditorContext& context) { context_ = context; }

	/** @brief 編集対象を別のファイルから読み直したときに呼ぶ。Undo と「元の値」を、今の値から取り直す */
	void Rebase();

	/** @brief Settings の中から呼ぶ。開くチェックボックスと、開いていればエディタのウィンドウを出す */
	void DrawImGui();

	/**
	 * @brief 選んだ攻撃の範囲を、シーンの線で描く。閉じているときや、プレビューを切っているときは何もしない。
	 * @param playerPosition プレイヤーの位置（コンボの判定の基準・敵の攻撃の向き先）
	 * @param playerYaw プレイヤーの向き（Y 回転、ラジアン）
	 * @param dummyPosition ダミーの的の位置。敵の攻撃は、ここから出す
	 */
	void DrawPreview(const KCE::Vector3& playerPosition, float playerYaw, const KCE::Vector3& dummyPosition) const;

private:
	/** @brief 一覧の1行が指すもの */
	enum class Kind
	{
		ComboStep,
		Boss,
		Soldier,
		Rusher,
	};

	struct Selection
	{
		Kind kind = Kind::ComboStep;
		size_t index = 0;
	};

	/** @brief 時間軸の帯1本 */
	struct Band
	{
		const char* label = "";
		unsigned int color = 0;
		float length = 0.0f;
	};

	// 判定の印を出す最大数（連続攻撃の打撃数）
	static constexpr size_t kMaxHitMarkers = 8;

	/** @brief 時間軸に出すものを、選んだ攻撃から組んだもの。毎回作り直す（確保しない） */
	struct Timeline
	{
		std::array<Band, 3> bands{};
		float total = 0.0f;
		// 敵の攻撃か（合図・窓を重ねる）
		bool enemy = false;
		// 向きを固定する時刻。無ければ負
		float lockTime = -1.0f;
		// 次の段へつなげられる時刻（コンボのみ）。無ければ負
		float chainTime = -1.0f;
		// 打撃が当たる時刻（敵のみ）
		std::array<float, kMaxHitMarkers> hits{};
		size_t hitCount = 0;
		bool parryable = true;
		bool dodgeable = true;
	};

	static constexpr size_t kNameLength = 64;

	// --- 選択・一覧 ---
	size_t EntryCount() const;
	Selection GetSelection(size_t entry) const;
	void FormatEntryLabel(size_t entry, char* buffer, size_t length) const;
	void ClampSelection();

	// --- 時間軸 ---
	bool BuildTimeline(const Selection& selection, Timeline& out) const;
	void SetBandLength(const Selection& selection, size_t band, float length);
	AttackCueLead GetLead() const;

	// --- 状態（Undo・元の値・見比べ） ---
	nlohmann::json Capture() const;
	void Restore(const nlohmann::json& state);
	void PushUndo(const nlohmann::json& state);
	void Undo();
	bool SaveAll();
	void RefreshProfileNames();

	// --- ImGui ---
	void DrawBody();
	void DrawToolbar();
	void DrawList();
	void DrawTimeline();
	void DrawPlayback(float total);
	void DrawProperties();
	void DrawComboProperties(size_t step);
	void DrawBossProperties(size_t index);
	void DrawSoldierProperties();
	void DrawRusherProperties();
	bool DrawProfileCombo(const char* label, std::string& name);

	AttackEditorContext context_;

	bool open_ = false;
	// シーン上に範囲を線で出すか
	bool previewEnabled_ = true;
	// 一覧の何行目を選んでいるか
	size_t selected_ = 0;

	// --- 再生 ---
	float cursor_ = 0.0f;
	bool playing_ = false;
	bool loop_ = true;
	float playSpeed_ = 1.0f;

	// --- Undo・元の値・見比べ ---
	std::vector<nlohmann::json> undo_;
	// クリックした瞬間の状態。ウィジェットが掴まれたら、これが Undo に積まれる
	nlohmann::json pending_;
	bool hasPending_ = false;
	bool prevAnyActive_ = false;
	// 開いたとき・Save したときの状態（「元の値」）
	nlohmann::json baseline_;
	bool hasBaseline_ = false;
	// 見比べ用に覚えておいた状態
	nlohmann::json stored_;
	bool hasStored_ = false;
	// 前回の Save のあとに編集したか
	bool edited_ = false;
	std::string message_;

	// ヒット演出のプロファイル名（Resources/json/arena/hit/ の *.json）
	std::vector<std::string> profileNames_;
	// 名前の入力欄。InputText 用に固定長（編集中は実体と同期しない）
	std::array<char, kNameLength> nameBuffer_{};
	bool nameActive_ = false;
};
