#pragma once
#include <array>
#include <memory>
#include <vector>

#include "combat/NoiseSoldier.h"
#include "combat/RushEnemy.h"
#include "combat/ShooterEnemy.h"
#include "math/MatrixFunc.h"
#include "math/Vector3.h"
#include "math/Vector4.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class Camera;
class GameObject;
class Object3d;
class Object3dCommon;
} // namespace KCE
class Boss;
struct BossAttackDef;

/**
 * @brief 敵の攻撃エフェクトの調整値。JSON は Resources/json/arena/enemy_attack_fx.json。
 *
 * 大きさは当たり判定の値から決まるので、ここには無い。色は RGB（HDR で 1 を超えてよい）。秒は敵の時計。
 */
class EnemyAttackFxTuning : public ArenaTuningBase
{
public:
	EnemyAttackFxTuning();

	// 全体のオン/オフ（比較用）。ボスの波の刃だけは、見えない攻撃にならないように残す
	bool enabled = true;
	float brightness = 1.0f;

	// --- 色。合図の金・赤と、自機のシアンは避ける ---
	KCE::Vector3 bossColor = { 2.4f, 0.35f, 4.2f };
	KCE::Vector3 bossPhase2Color = { 4.2f, 0.15f, 1.7f };
	KCE::Vector3 mobColor = { 2.6f, 0.3f, 3.6f };
	// 斬撃の刃先と、当たった所の芯
	KCE::Vector3 coreColor = { 4.6f, 3.2f, 5.2f };
	// 第2形態で、破片の数と明るさに掛ける倍率
	float phase2Boost = 1.6f;

	// --- 溜め ---
	// 集まる粒の数（ボス）と、集まり始める距離（m）、明るさ
	int chargeCount = 16;
	float chargeRadius = 3.2f;
	float chargeBrightness = 0.55f;

	// --- 突進 ---
	float rushTrailLength = 5.0f;
	float rushGhostSpacing = 1.6f;
	float rushGhostSec = 0.28f;
	float rushGhostAlpha = 0.45f;
	int rushSkidShards = 16;
	float rushSkidSec = 0.7f;

	// --- 叩きつけ ---
	float slamRingSec = 0.32f;
	float slamWallHeight = 1.9f;
	float slamCrackSec = 1.1f;
	int slamShards = 26;
	float slamShakePosition = 0.4f;
	float slamShakeRotation = 1.2f;
	float slamShakeSec = 0.4f;

	// --- 連続攻撃 ---
	float clawSweepSec = 0.07f;
	float clawFadeSec = 0.2f;
	// 最後の一撃の、刃の太さと高さの倍率
	float clawFinalScale = 1.5f;

	// --- 波 ---
	float waveHeight = 2.0f;
	float waveTrailSpacing = 0.9f;
	float waveTrailSec = 0.35f;

	// --- 雑魚 ---
	float soldierSweepSec = 0.06f;
	float soldierFadeSec = 0.16f;
	int mobShards = 7;
	float boltTailLength = 2.2f;
};

/**
 * @brief エフェクトを出すために見張る敵。どれも所有しない（シーンのメンバ。EnemyAttackFx もシーンのメンバなので寿命は同じ）。
 *
 * そのシーンにいないものは nullptr のままでいい。
 */
struct EnemyAttackFxSources
{
	const NoiseSoldierField* soldiers = nullptr;
	const RushEnemyField* rushers = nullptr;
	const ShooterEnemyField* shooters = nullptr;
	const Boss* boss = nullptr;
};

/**
 * @brief 敵の攻撃そのもののエフェクト（溜め・攻撃の瞬間・跡）。
 *
 * - 敵のクラスはエフェクトのことを知らない。CombatAudio と同じで、状態の変わり目をここが見て出す
 * - 大きさは敵の調整値と攻撃の表から取る。判定を変えればエフェクトも付いてくる
 * - 進めるのは敵の時計。ヒットストップや必殺の時間停止で一緒に止まる
 * - 合図（AttackCue）より先に描く。合図が必ず上に重なるので隠れない
 * - 毎フレームの確保はしない（面は Initialize で作った枠を使い回す。足りない分は出さない）
 */
class EnemyAttackFx
{
public:
	EnemyAttackFx();
	~EnemyAttackFx();

	/**
	 * @brief 調整値を読んで、面の枠を作る。
	 * @param common 所有しない（エンジンが持つ）
	 * @param camera 揺らすカメラ。所有しない（CameraManager が持つ。シーンより長く生きる）。nullptr なら揺らさない
	 */
	void Initialize(KCE::Object3dCommon* common, KCE::Camera* camera, const EnemyAttackFxSources& sources);

	/** @brief 見張りをやめて、出ているものを全部消す（シーン終了時） */
	void Finalize();

	/**
	 * @brief 変わり目を見て出す。パリィなどの判定まで終わったあとに、1フレームに1回呼ぶ。
	 * @param hushSec 0 より大きければ、出した跡をこの秒（実時間）で消しきる。溜めや飛んでいる波は消さない
	 */
	void Update(float hushSec = 0.0f);

	/**
	 * @brief 敵の攻撃がプレイヤーに当たった瞬間の、裂ける傷と粒を出す。
	 * @param position プレイヤーの体の中心
	 * @param direction 攻撃の向き（水平の単位ベクトル）
	 * @param intensity 強さ（0〜1）
	 */
	void EmitPlayerHit(const KCE::Vector3& position, const KCE::Vector3& direction, float intensity);

	/** @brief 面を並べる。シーンの Draw3D で呼ぶ */
	void BuildSurfaces();

	/** @brief 並べた面を描く。シーンの DrawTransparent で、AttackCue::DrawSurfaces より先に呼ぶ */
	void DrawSurfaces() const;

	EnemyAttackFxTuning& GetTuning() { return tuning_; }

private:
	enum class Shape
	{
		Crack,   // 床のひび
		Streak,  // 尾を引く光
		Ring,    // 床の輪
		Wall,    // 立つ輪
		Fin,     // 前へ張り出した刃
		Arc,     // 斬撃の弧
		ArcCore, // 斬撃の刃先
		Box,     // 四角い粒
		Count,
	};
	static constexpr size_t kShapeCount = static_cast<size_t>(Shape::Count);

	enum class Motion
	{
		Fade,   // その場で消える
		Expand, // 広がりながら消える
		Sweep,  // 弧に沿って走る
	};

	/** @brief 出しっぱなしの面1枚。軸は大きさ込み */
	struct Surface
	{
		Shape shape = Shape::Crack;
		Motion motion = Motion::Fade;
		KCE::Vector3 position{};
		KCE::Vector3 axisX{};
		KCE::Vector3 axisY{};
		KCE::Vector3 axisZ{};
		KCE::Vector3 color{};
		float age = 0.0f;
		float duration = 0.0f;
		// Sweep で、弧を走り切るまでの秒
		float sweepSec = 0.0f;
		// 出した敵の目印。比べるだけ。nullptr なら、攻撃が途切れても残る
		const void* owner = nullptr;
	};

	/** @brief 四角い粒1つ */
	struct Shard
	{
		KCE::Vector3 position{};
		KCE::Vector3 velocity{};
		KCE::Vector3 color{};
		float size = 0.1f;
		float age = 0.0f;
		float duration = 0.0f;
		const void* owner = nullptr;
	};

	/** @brief 残像1つ。置いた時の行列をそのまま使う */
	struct Ghost
	{
		std::unique_ptr<KCE::Object3d> object;
		KCE::Matrix4x4 world{};
		KCE::Vector3 color{};
		float age = 0.0f;
		float duration = 0.0f;
		const void* owner = nullptr;
	};

	/** @brief 突進の見張り（ボスと突進型で共通） */
	struct RushWatch
	{
		bool active = false;
		KCE::Vector3 start{};
		float ghostDistance = 0.0f;
	};

	/** @brief 波か弾の、前フレームの様子 */
	struct ShotWatch
	{
		bool active = false;
		KCE::Vector3 position{};
		KCE::Vector3 direction{};
		// 最後に跡を置いてから進んだ距離（m）
		float trailDistance = 0.0f;
	};

	/** @brief 粒を散らす指定 */
	struct Burst
	{
		int count = 0;
		// 散り始める床の半径（m）
		float radius = 0.0f;
		float outSpeed = 0.0f;
		float upSpeed = 0.0f;
		float size = 0.1f;
		float duration = 0.4f;
		// 全部に足す速さ
		KCE::Vector3 push{};
	};

	// 波の枠の数。Boss::kMaxWaves と同じ（cpp で確かめる）
	static constexpr size_t kWaveCount = 8;
	static constexpr size_t kMaxSurfaces = 72;
	static constexpr size_t kMaxShards = 72;
	static constexpr size_t kBossGhostCount = 5;
	static constexpr size_t kRusherGhostCount = 6;

	struct Pool
	{
		std::vector<std::unique_ptr<KCE::Object3d>> objects;
		size_t used = 0;
	};

	void UpdateBoss();
	void UpdateSoldiers();
	void UpdateRushers();
	void UpdateShooters();

	void StartSlam(const KCE::Vector3& center, const BossAttackDef& def);
	void StartClaw(const Boss& boss, const BossAttackDef& def, size_t strike, bool last);
	void StartWave(const Boss& boss);
	/** @brief ボスの重い体が床に落ちた。土ぼこりとひびと揺れ */
	void StartLanding(const Boss& boss);
	/**
	 * @brief 突進の残像と、止まったときの火花を進める。
	 * @param rushing 今突進しているか
	 * @param braked 突進が最後まで走って止まったか（パリィで崩れたら false）
	 */
	void UpdateRush(RushWatch& watch, const KCE::GameObject& body, const KCE::Vector3& facing, float halfWidth, bool rushing, bool braked, bool isBoss, const KCE::Vector3& color);
	void UpdateWaves(const Boss& boss, bool canceled);

	void BuildBoss(const Boss& boss);
	void BuildMobCharges();
	void BuildRushTrail(const KCE::GameObject& body, const KCE::Vector3& start, const KCE::Vector3& facing, float halfWidth, float maxLength, const KCE::Vector3& color);
	/**
	 * @brief 溜めの粒を並べる。target へ吸い込まれる。
	 * @param progress 溜めの進み（0〜1）。最後は消して、合図の光に譲る
	 */
	void BuildCharge(const KCE::Vector3& target, float radius, int count, float size, float progress, const KCE::Vector3& color);

	/** @brief 面を1枚出す。空きが無ければ、いちばん終わりに近いものを使い回す */
	void Emit(const Surface& surface);
	/** @brief 床のひびが上限なら、いちばん古いものを早く消す */
	void LimitCracks();
	/** @brief 床に寝かせた円形の面を出す */
	void EmitFloor(Shape shape, Motion motion, const KCE::Vector3& center, float radius, float height, float duration, const KCE::Vector3& color, const void* owner);
	/** @brief 斬撃の弧を、刃先の光と重ねて出す */
	void EmitSlash(const KCE::Vector3& center, const KCE::Vector3& axisX, const KCE::Vector3& axisZ, float sweepSec, float fadeSec, const KCE::Vector3& color, const void* owner);
	void EmitShards(const KCE::Vector3& center, const Burst& burst, const KCE::Vector3& color, const void* owner);
	/** @brief その敵が出した、攻撃の途中のものを消す。床のひびなどの跡は残す */
	void Cancel(const void* owner);

	void Push(Shape shape, const KCE::Vector3& position, const KCE::Vector3& x, const KCE::Vector3& y, const KCE::Vector3& z, const KCE::Vector3& color, float alpha, float slide = 0.0f);
	void PushBox(const KCE::Vector3& position, float size, const KCE::Vector3& color, float alpha);
	const KCE::Vector3& BossColor(const Boss& boss) const;
	float Rand(float lo, float hi);

	EnemyAttackFxTuning tuning_;
	EnemyAttackFxSources sources_;
	// 所有しない（CameraManager）
	KCE::Camera* camera_ = nullptr;

	std::array<Pool, kShapeCount> pools_;
	std::array<Surface, kMaxSurfaces> surfaces_{};
	std::array<Shard, kMaxShards> shards_{};
	// 前半がボス、後半が突進型
	std::array<Ghost, kBossGhostCount + kRusherGhostCount> ghosts_{};

	// 溜めの粒などの動きに使う通算秒（敵の時計）
	float clock_ = 0.0f;
	unsigned int seed_ = 4321u;

	// 前フレームの様子
	size_t bossStrikes_ = 0;
	bool bossAttacking_ = false;
	unsigned int bossLands_ = 0;
	RushWatch bossRush_;
	std::array<ShotWatch, kWaveCount> waves_{};
	std::array<NoiseSoldier::State, NoiseSoldierField::kMaxSoldiers> soldierStates_{};
	std::array<RushWatch, RushEnemyField::kMaxRushers> rusherRushes_{};
	std::array<ShotWatch, ShooterEnemyField::kMaxShooters> bolts_{};
};
