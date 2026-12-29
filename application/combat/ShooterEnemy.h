#pragma once
#include <array>
#include <cstddef>
#include <string>

#include "math/Vector3.h"
#include "math/Vector4.h"
#include "EnemyMotion.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class GameObject;
class GameObjectManager;
namespace GameObjectComponent
{
class PhysicsComponent;
class StatusComponent;
} // namespace GameObjectComponent
} // namespace KCE
class HitFeedbackPlayer;
class AttackCue;

/**
 * @brief 射撃型の敵の調整値。JSON は Resources/json/arena/shooter_enemy.json。
 */
class ShooterEnemyTuning : public ArenaTuningBase
{
public:
	ShooterEnemyTuning();

	// 最大 HP。近づければすぐ倒せるように低くする
	int maxHp = 22;
	// 近づく・下がる速さ（m/s）。プレイヤーより遅くして、追いつけるようにする
	float moveSpeed = 2.2f;
	// 横へ流れる速さ（m/s）
	float strafeSpeed = 0.9f;
	// この距離まで近づいたら撃つ（m）
	float fireRange = 12.0f;
	// これより近づかれたら下がる（m）
	float retreatRange = 5.0f;
	// 予兆の長さ（秒）
	float telegraphSec = 0.95f;
	// 予兆の最後のこの秒数は、向きを固定する
	float telegraphLockSec = 0.15f;
	// 撃ったあとの隙（秒）
	float recoverySec = 0.8f;
	// 隙が終わってから、次の予兆まで（秒）
	float cooldownSec = 1.8f;
	// 弾の速さ（m/s）・届く距離（m）・半径（m）
	float boltSpeed = 13.0f;
	float boltRange = 18.0f;
	float boltRadius = 0.35f;
	// プレイヤーへのダメージ
	int damage = 8;
	// パリィで撃ち返せるか（金の合図）
	bool parryable = true;
	// プレイヤーに当てたときのヒット演出（プロファイル名と強さ）
	std::string hitProfile = "weak";
	float hitIntensity = 0.6f;
	// 撃ち返した弾の速さ（m/s）とダメージ。早めの構えだと弱い
	float reflectSpeed = 26.0f;
	int reflectDamage = 40;
	int earlyReflectDamage = 12;
	// 撃ち返した弾を当てたときのヒット演出
	std::string reflectHitProfile = "strong";
	// やられ（のけぞり）の長さ（秒）。予兆の最中でも止まる
	float hitStunSec = 0.45f;
	// 倒れてから消えるまでの間（秒）
	float deathDelaySec = 0.45f;
	// 体の当たり判定の半径（m）
	float bodyRadius = 0.75f;
	// 斬られたときの、のけぞり（見た目だけ）
	EnemyMotion::RecoilTuning recoil;
};

/**
 * @brief 射撃型の敵1体と、その弾1つ。ShooterEnemyField が持つ固定枠で、倒れたら隠して再利用する。
 *
 * 状態: Idle → Move → Telegraph → Recover → Move …、被弾で Hit、HP 0 で Dead。
 * - 弾は1体に1つ。飛んでいる間は次を撃たない。撃った敵が倒れたら弾も消える
 * - 脅威（GetThreat）の時間は、撃つ瞬間ではなく弾がプレイヤーに届く瞬間で測る
 * - 時計は Enemy。弾も同じ
 */
class ShooterEnemy
{
public:
	enum class State
	{
		Inactive, // 枠が空き（隠れている）
		Idle,
		Move, // 間合いを取りながら、次を撃つまで待つ
		Telegraph,
		Recover,
		Hit,
		Dead,
	};

	enum class BoltState
	{
		None,
		Incoming,  // プレイヤーへ飛んでいる
		Reflected, // 撃ち返されて、撃った敵へ戻っている
	};

	/** @brief 被弾の結果 */
	enum class HitResult
	{
		Ignored, // 無効（もう倒れている・枠が空き）
		Hurt,
		Killed,
	};

	/**
	 * @brief GameObject と部品を作る（シーンの初期化で1回）。
	 * @param manager 所有者（GameObjectManager）
	 * @param index 枠の番号（名前と、撃つ間合いをずらすのに使う）
	 */
	void Create(KCE::GameObjectManager* manager, size_t index);

	/** @brief 出す。HP・色・大きさを初期化する */
	void Spawn(const ShooterEnemyTuning& tuning, const KCE::Vector3& position);

	/**
	 * @brief 斬られた向きへ、のけぞらせる（見た目だけ。状態は変えない）。
	 * @param direction 傾く向き（ワールド）
	 * @param strength 強さの倍率
	 */
	void StartRecoil(const KCE::Vector3& direction, float strength) { recoil_.Start(direction, strength); }
	/** @brief パリィや空振りで、体を大きく崩す（見た目だけ。状態は変えない） */
	void StartReaction(const EnemyMotion::Reaction& reaction) { recoil_.StartReaction(reaction); }

	/** @brief 弾ごと隠して枠を空ける。フラッシュ中なら先に止める */
	void Despawn(HitFeedbackPlayer& feedback);

	/**
	 * @brief 体と弾を1フレーム進める。
	 * @param arenaLimit アリーナの端（中心から。m）。ここを越えないように押し戻す
	 */
	void Update(const ShooterEnemyTuning& tuning, const KCE::Vector3& playerPosition, float arenaLimit);

	/** @brief ダメージを与える。Killed なら Dead に入る */
	HitResult TakeHit(const ShooterEnemyTuning& tuning, int damage);

	/**
	 * @brief 弾がプレイヤーに届いたか。1回読んだら消える。
	 * @param outDirection 弾の向き（水平の単位ベクトル）
	 */
	bool ConsumePlayerHit(KCE::Vector3& outDirection);

	/**
	 * @brief 撃ち返した弾が、この敵に戻って当たったか。1回読んだら消える。
	 * @param outDirection 弾の向き（水平の単位ベクトル）
	 * @param outDamage 与えるダメージ
	 */
	bool ConsumeReflectHit(KCE::Vector3& outDirection, int& outDamage);

	/** @brief 倒れて消える合図。1回読んだら消える */
	bool ConsumeVanish();

	/**
	 * @brief 今の攻撃の脅威（ジャスト回避・パリィ・合図用）。値は直前の Update のもの。
	 * @param outTimeToContact 弾がプレイヤーに届くまでの秒（敵の時計）
	 * @param outA 弾（撃つ前は砲口）の位置（水平）
	 * @param outB 弾が消える位置（水平）
	 * @param outRadius 弾の半径
	 * @return 予兆中か、弾がまだプレイヤーを通り過ぎていなければ true
	 */
	bool GetThreat(const ShooterEnemyTuning& tuning, float& outTimeToContact, KCE::Vector3& outA, KCE::Vector3& outB, float& outRadius) const;

	/** @brief 今の攻撃を「避けられた」ことにする。弾は素通りして、GetThreat も false を返す */
	void NegateCurrentAttack();

	/** @brief 飛んでいる弾を撃ち返す。同じフレームに出た当たりも取り消す */
	void ReflectBolt(const ShooterEnemyTuning& tuning, bool perfect);

	/**
	 * @brief 大きく崩れる。撃つのを止めて、通常より長くのけぞる。
	 * @param stunSec のけぞりの長さ（秒。敵の時計）
	 */
	void ApplyParryBreak(float stunSec);

	State GetState() const { return state_; }
	bool IsAlive() const { return state_ != State::Inactive && state_ != State::Dead; }
	bool IsActive() const { return state_ != State::Inactive; }
	bool IsTelegraphing() const { return state_ == State::Telegraph; }
	/** @brief 予兆の進み具合（0〜1） */
	float GetTelegraphProgress(const ShooterEnemyTuning& tuning) const;
	KCE::GameObject* GetGameObject() const { return object_; }
	KCE::Vector3 GetPosition() const;
	int GetHp() const;
	/** @brief 今の状態名（ImGui 用） */
	const char* GetStateName() const;

	BoltState GetBoltState() const { return boltState_; }
	const KCE::Vector3& GetBoltPosition() const { return boltPosition_; }
	const KCE::Vector3& GetBoltDirection() const { return boltDirection_; }
	KCE::GameObject* GetBoltObject() const { return bolt_; }

	/**
	 * @brief 自機が隠れないように、中心から radius より近ければ step だけ外へずらす。殴った瞬間の明るい色も戻す。
	 */
	void GiveRoom(const KCE::Vector3& center, float radius, float step);

private:
	void EnterState(State next);
	/** @brief 状態を進める */
	void UpdateState(const ShooterEnemyTuning& tuning, const KCE::Vector3& playerPosition, float arenaLimit);
	/** @brief 状態に合わせて体を動かす */
	void ApplyMotion(const ShooterEnemyTuning& tuning);
	void UpdateBolt(const ShooterEnemyTuning& tuning, const KCE::Vector3& playerPosition);
	/** @brief 弾がプレイヤーに届くまでの秒を測り直す */
	void UpdateTimeToContact(const ShooterEnemyTuning& tuning, const KCE::Vector3& playerPosition);
	void Fire();
	void HideBolt();
	void FaceToward(const KCE::Vector3& direction);
	void StopMoving();
	/** @brief 砲口の位置 */
	KCE::Vector3 GetMuzzle() const;

	// 本体。所有は GameObjectManager。シーンの間は生きている（枠を使い回すので Destroy しない）
	KCE::GameObject* object_ = nullptr;
	// 弾。所有と寿命は object_ と同じ
	KCE::GameObject* bolt_ = nullptr;
	// 物理。所有は object_
	KCE::GameObjectComponent::PhysicsComponent* physics_ = nullptr;
	// HP。所有は object_
	KCE::GameObjectComponent::StatusComponent* status_ = nullptr;

	State state_ = State::Inactive;
	// 今の状態に入ってからの経過秒（敵の時計）
	float timer_ = 0.0f;
	float motionClock_ = 0.0f;
	// 斬られたときの傾き
	EnemyMotion::Recoil recoil_;
	// 次の予兆までの残り秒
	float cooldown_ = 0.0f;
	// 横へ流れる向き（1 か -1）と、撃つ時刻をずらす枠の番号
	float strafeSign_ = 1.0f;
	size_t index_ = 0;
	KCE::Vector3 facing_ = { 0.0f, 0.0f, 1.0f };
	// 崩れているときののけぞりの長さ（秒）。0 なら通常の hitStunSec
	float parryStunSec_ = 0.0f;
	bool pendingVanish_ = false;

	BoltState boltState_ = BoltState::None;
	KCE::Vector3 boltPosition_ = { 0.0f, 0.0f, 0.0f };
	KCE::Vector3 boltDirection_ = { 0.0f, 0.0f, 1.0f };
	// 飛んだ距離（m）
	float boltTravel_ = 0.0f;
	int boltReflectDamage_ = 0;
	// 今の攻撃が避けられたか
	bool attackNegated_ = false;
	// 弾がプレイヤーを通り過ぎたか
	bool boltPassed_ = false;
	float timeToContact_ = 0.0f;
	bool pendingPlayerHit_ = false;
	bool pendingReflectHit_ = false;
};

/**
 * @brief 射撃型の置き場。固定数の枠を持つ。毎フレームの確保はしない。足りなければスポーンを断る。
 */
class ShooterEnemyField
{
public:
	// 同時に出せる数
	static constexpr size_t kMaxShooters = 4;

	/** @brief 枠を作る（シーンの初期化で1回）。feedback は所有しない。このクラスより長く生きる前提 */
	void Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, float arenaLimit);

	/** @brief 参照を手放す（シーン終了時）。GameObject はマネージャーが片付ける */
	void Finalize();

	/** @brief 1体出す。空きがなければ false */
	bool Spawn(const KCE::Vector3& position);

	/** @brief 全部消す。フラッシュも止める */
	void ClearAll();

	/** @brief 1フレーム進める */
	void Update(const KCE::Vector3& playerPosition);

	size_t GetShooterCount() const { return shooters_.size(); }
	ShooterEnemy& GetShooter(size_t index) { return shooters_[index]; }
	const ShooterEnemy& GetShooter(size_t index) const { return shooters_[index]; }
	size_t GetAliveCount() const;

	ShooterEnemyTuning& GetTuning() { return tuning_; }
	const ShooterEnemyTuning& GetTuning() const { return tuning_; }

	/**
	 * @brief 弾の尾を描く。ゲームの見た目なので常に描く。
	 * @param showHitbox true なら、弾の判定の球も描く（デバッグ）
	 */
	void DrawBolts(bool showHitbox) const;

	/**
	 * @brief 弾の通り道と、「今だ」の合図・縮む輪を描く。cue は所有しない。
	 * @param playerPosition プレイヤーの位置。輪はここへ縮む
	 */
	void DrawCue(const AttackCue& cue, const KCE::Vector3& playerPosition) const;

private:
	ShooterEnemyTuning tuning_;
	std::array<ShooterEnemy, kMaxShooters> shooters_{};

	// ヒット演出の実行側。所有しない（シーンのメンバ）。フラッシュを止めるのに使う
	HitFeedbackPlayer* feedback_ = nullptr;
	float arenaLimit_ = 14.0f;
};
