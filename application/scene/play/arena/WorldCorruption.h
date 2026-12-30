#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "ArenaTuning.h"
#include "StageField.h"
#include "math/MatrixFunc.h"
#include "math/Vector3.h"

namespace KCE
{
class GameObject;
class GameObjectManager;
class LightManager;
class PostProcessManager;
} // namespace KCE

/**
 * @brief 世界の壊れ具合の調整値。JSON は Resources/json/arena/stage/corruption.json。
 *
 * - どれも「壊れ具合 1」のときの値。0 では何も効かず、ステージの JSON の見た目がそのまま出る
 * - 金（パリィ）・赤（回避）・シアン（自機）と混ざらないように、汚染の色は紫に寄せる
 */
class WorldCorruptionTuning : public ArenaTuningBase
{
public:
	WorldCorruptionTuning();

	// 戦闘を始めたときの壊れ具合
	float startAmount = 1.0f;

	// --- 暗さ ---
	// 環境光と主光に掛ける色
	KCE::Vector3 ambientScale = { 0.36f, 0.34f, 0.46f };
	KCE::Vector3 sunScale = { 0.2f, 0.22f, 0.38f };
	// 燭台の明かりと、床の魔法陣の線に掛ける倍率
	float torchScale = 0.7f;
	float lineScale = 0.5f;
	KCE::Vector3 fogColor = { 0.03f, 0.022f, 0.065f };
	float fogDensityScale = 1.2f;
	// 空にかける霧の量。1 を超えると、夕焼けの色がほとんど消える
	float fogSkyAmount = 1.06f;
	// 水晶は汚染されて紫に光る
	KCE::Vector3 crystalColor = { 0.9f, 0.25f, 2.2f };
	KCE::Vector3 crystalLightColor = { 0.55f, 0.2f, 1.0f };
	// 自機のまわりをうっすら照らす光。暗くても、自機・敵・床の端を見失わないため
	KCE::Vector3 guideLightColor = { 0.72f, 0.78f, 1.0f };
	float guideLightIntensity = 0.5f;
	float guideLightRadius = 13.0f;
	float guideLightHeight = 5.0f;
	// 敵の手前に置く光。暗い色の敵が、背景に溶けないようにする
	KCE::Vector3 enemyLightColor = { 0.85f, 0.85f, 1.0f };
	float enemyLightIntensity = 1.5f;
	float enemyLightRadius = 4.5f;

	// --- 第2形態（ボスの色味をこれに置き換える）---
	KCE::Vector3 phase2LightTint = { 0.8f, 0.5f, 0.9f };
	KCE::Vector3 phase2FogColor = { 0.075f, 0.012f, 0.1f };
	// ひび・粒・空の乱れを強める倍率
	float phase2Boost = 1.7f;

	// --- ひび ---
	KCE::Vector3 crackColor = { 0.95f, 0.2f, 2.4f };
	// 戦う場所の床・その外側の床・柱や木
	float crackInside = 0.22f;
	float crackOutside = 0.8f;
	float crackPillar = 1.0f;
	// 光がひびを流れる速さと、流れていない所の明るさ
	float crackFlowSpeed = 1.6f;
	float crackRest = 0.35f;

	// --- 欠けた粒 ---
	KCE::Vector3 holeColor = { 0.012f, 0.008f, 0.025f };
	KCE::Vector3 glowBlockColor = { 0.8f, 0.22f, 2.0f };
	float blockRiseHeight = 3.2f;
	float blockCycleSec = 7.0f;

	// --- 景色のずれ ---
	float shiftIntervalSec = 1.4f;
	float shiftSec = 0.22f;
	float shiftDistance = 0.45f;

	// --- 空の乱れ ---
	KCE::Vector3 skyColor = { 0.3f, 0.09f, 0.7f };
	KCE::Vector3 skyDarkColor = { 0.006f, 0.004f, 0.014f };
	float skyStepSec = 0.9f;

	// --- ブルーム（強い光だけにじませる）---
	float bloomIntensity = 1.05f;
	float bloomThreshold = 1.0f;
	float bloomRadius = 0.74f;
};

/** @brief 暗い中でも見せたい敵1体 */
struct LitEnemy
{
	KCE::Vector3 position;
	// 体の大きさの倍率（雑魚が 1）。光を離す距離と届く距離に掛ける
	float size = 1.0f;
};

/**
 * @brief 世界の壊れ具合を 0〜1 の1つの値で動かす。1 が壊れた暗い世界、0 が直った明るい世界。
 *
 * - 暗さは StageGrade で StageField に渡す。ここで持つのは、ひび・欠けた粒・景色のずれ・空の乱れ・ブルーム
 * - 途中の値では、ひびが縮み、粒が元の場所へ戻りながら減っていく
 * - 共有のブルームを触るので、Finalize で元に戻す
 * - 毎フレームの確保はしない。単一スレッド（メインスレッド）から使う
 */
class WorldCorruption
{
public:
	/**
	 * @brief ひびと粒を作る。StageField::Initialize の後に呼ぶ。
	 * @param manager 所有者（GameObjectManager）
	 * @param lightManager 非所有。シーンより長く生きる
	 * @param postProcess ブルームを変える先。非所有。シーンより長く生きる。nullptr なら触らない
	 * @param stage 壊す景色。呼び出しの間だけ使う
	 * @param arenaHalfSize 戦える範囲の半幅（m）
	 */
	void Initialize(KCE::GameObjectManager* manager, KCE::LightManager* lightManager, KCE::PostProcessManager* postProcess, const StageField& stage, float arenaHalfSize);

	/** @brief ブルームとライトを元に戻す */
	void Finalize();

	/** @brief 壊れ具合を決める（0〜1）。毎フレーム呼んでよい */
	void SetAmount(float amount);
	/** @brief 空の乱れの板を出すか。欠けた空の絵があるフィールドでは出さない。Initialize の前に呼ぶ */
	void SetSkyPlatesEnabled(bool enabled) { skyPlatesEnabled_ = enabled; }
	float GetAmount() const { return amount_; }

	/**
	 * @brief ボスの第2形態の重みを渡して、ステージに掛ける色味を受け取る。
	 * @param weight 0〜1
	 * @param lightTint 入出力。壊れ具合のぶんだけ、第2形態用の色に置き換える
	 * @param fogColor 入出力。同じ
	 */
	void ApplyPhase2(float weight, KCE::Vector3& lightTint, KCE::Vector3& fogColor);

	/** @brief 敵を照らす光を置き直す。今いる敵を全部渡す。毎フレーム呼ぶ（Update より前） */
	void SetEnemies(const LitEnemy* enemies, size_t count);

	/** @brief 今の壊れ具合で、ステージの光と霧をどう変えるか */
	StageGrade GetGrade() const;

	/**
	 * @brief 1フレーム進める。
	 * @param playerPosition 明かりと空を付いてこさせる位置
	 * @param dt 経過秒（実時間）
	 */
	void Update(const KCE::Vector3& playerPosition, float dt);

	/**
	 * @brief ひびと、欠けた所の縁を線で描く（Draw3D で呼ぶ）。
	 *
	 * 線は物の描画と同じ1フレーム分の領域を使う。本数が多いので、画面の外の分は省いてあふれを防ぐ
	 * @param viewProjection 今のカメラのビュー射影行列
	 */
	void DrawLines(const KCE::Matrix4x4& viewProjection) const;

	/** @brief ImGui（壊れ具合・調整値・Save/Load） */
	void DrawImGui();

private:
	/** @brief ひびの場所。明るさを分ける */
	enum class VeinKind
	{
		Inside,
		Outside,
		Pillar,
	};

	/** @brief ひびの折れ線の点。side は太さの向き */
	struct VeinPoint
	{
		KCE::Vector3 position;
		KCE::Vector3 side;
	};

	/** @brief ひび1本。points_ の範囲を指す */
	struct Vein
	{
		size_t begin = 0;
		size_t count = 0;
		VeinKind kind = VeinKind::Outside;
		float phase = 0.0f;
	};

	enum class BlockKind
	{
		Hole,  // 欠けた跡。動かない
		Float, // 欠けて浮いた、元の色の粒
		Glow,  // 汚染されて光る粒
	};

	/** @brief 粒1つ */
	struct Block
	{
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		BlockKind kind = BlockKind::Hole;
		KCE::Vector3 anchor;
		// 面の外向き
		KCE::Vector3 outward;
		float size = 0.2f;
		// 小さいほど、壊れ具合が低いうちから出る（0〜1）
		float order = 0.0f;
		float phase = 0.0f;
	};

	/** @brief ずらす景色1つ */
	struct Backdrop
	{
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 home;
	};

	/** @brief ずれている最中の景色 */
	struct Shift
	{
		int target = -1;
		float age = 0.0f;
		KCE::Vector3 side;
	};

	/** @brief 空の乱れの板1枚。プレイヤーに付いてくる */
	struct SkyPlate
	{
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 offset;
		KCE::Vector3 along;
		KCE::Vector3 scale;
		float order = 0.0f;
		int seed = 0;
	};

	void BuildFloorVeins(float arenaHalfSize);
	void BuildBackdrop(const StageField& stage);
	void BuildSky();
	void AddVein(VeinKind kind, const KCE::Vector3& start, float heading, int segments, int branches);
	void AddBlock(BlockKind kind, const KCE::Vector3& anchor, const KCE::Vector3& outward, float size, const KCE::Vector4& color);
	KCE::GameObject* MakeBox(const std::string& name, const KCE::Vector4& color, bool emissive);
	void UpdateBlocks();
	void UpdateShifts(float dt);
	void UpdateSky(const KCE::Vector3& playerPosition);
	void UpdateBloom();
	void ApplyColors();
	/** @brief その粒の出ぐあい（0〜1） */
	float VisibleRatio(float order) const;
	float Boost() const;
	float Rand01();
	float RandRange(float lo, float hi) { return lo + (hi - lo) * Rand01(); }

	static constexpr size_t kMaxShifts = 2;
	// 敵を照らす光の数。点光源はステージの分と合わせて 32 個までしか描けない
	static constexpr size_t kMaxEnemyLights = 8;

	WorldCorruptionTuning tuning_;
	float amount_ = 0.0f;
	float phase2_ = 0.0f;
	float time_ = 0.0f;
	uint32_t seed_ = 1;
	bool ready_ = false;

	// 所有しない。どれもシーンより長く生きる
	KCE::GameObjectManager* manager_ = nullptr;
	KCE::LightManager* lightManager_ = nullptr;
	KCE::PostProcessManager* postProcess_ = nullptr;

	// 作るときだけ確保して、あとは使い回す
	std::vector<VeinPoint> points_;
	std::vector<Vein> veins_;
	std::vector<Block> blocks_;
	std::vector<Backdrop> backdrops_;
	std::vector<SkyPlate> sky_;
	std::array<Shift, kMaxShifts> shifts_{};
	// 名前は毎フレーム作らないように持っておく
	std::array<std::string, kMaxEnemyLights> enemyLightNames_;
	std::array<LitEnemy, kMaxEnemyLights> enemies_{};
	size_t enemyCount_ = 0;
	float shiftTimer_ = 0.0f;
	// 0 になったあと、1回だけ片付けるための印
	// 空の乱れの板を作るか（SetSkyPlatesEnabled）
	bool skyPlatesEnabled_ = true;
	bool shown_ = false;

	// 触る前のブルーム
	float prevBloomIntensity_ = 0.0f;
	float prevBloomThreshold_ = 0.0f;
	float prevBloomRadius_ = 0.0f;
	bool hasPrevBloom_ = false;
};
