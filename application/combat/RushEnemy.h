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
class MeleePacer;

/**
 * @brief 突進型の敵の調整値。JSON は Resources/json/arena/rush_enemy.json。
 */
class RushEnemyTuning : public ArenaTuningBase
{
public:
	RushEnemyTuning();

	// 最大 HP
	// 攻撃してくる最中に斬られた時の削りの倍率と、パリィで崩れた後の長さ（秒）と倍率
	float guardDamageScale = 0.6f;
	float brokenSec = 3.0f;
	float brokenDamageScale = 1.6f;
	int maxHp = 60;
	// 追いかける速さ（m/s）
	float moveSpeed = 3.5f;
	// この距離より近ければ追い始める（m）
	float detectRange = 40.0f;
	// この距離まで近づいたら予兆に入る（m）。遠くから突っ込んでくる
	float telegraphRange = 10.0f;
	// 予兆の長さ（秒）。この間に体が縮んで赤く光る
	float telegraphSec = 0.9f;
	// 予兆の最後のこの秒数は、向きを固定する（それまではプレイヤーを追って向く）
	float telegraphLockSec = 0.35f;
	// 予兆の終わりでどれだけ縮むか（高さ。0.4 で 0.6 倍）
	float telegraphShrink = 0.4f;
	// 突進の速さ（m/s）
	float rushSpeed = 22.0f;
	// 突進の距離（m）
	float rushDistance = 11.0f;
	// 突進の判定の半径（m。体の中心の球）
	float rushHitRadius = 1.0f;
	// 順番待ちの間の横歩きの速さ（m/s）
	float waitStrafeSpeed = 1.3f;
	// 突進後の隙（秒）。ここが反撃のチャンス
	float recoverySec = 1.6f;
	// プレイヤーへのダメージ
	int damage = 20;
	// パリィできるか。突進は回避だけ（赤い予兆）
	bool parryable = false;
	// プレイヤーに当てたときのヒット演出（プロファイル名と強さ）
	std::string hitProfile = "strong";
	float hitIntensity = 0.8f;
	// やられ（のけぞり）の長さ（秒）。予兆・追跡中だけ。突進中と隙は怯まない
	float hitStunSec = 0.25f;
	// 倒れてから消えるまでの間（秒）
	float deathDelaySec = 0.2f;
	// 体の当たり判定の半径（m）。プレイヤーの攻撃の球と重なるかを見る
	float bodyRadius = 0.8f;
	// 斬られたときの、のけぞり（見た目だけ）
	EnemyMotion::RecoilTuning recoil;
};

/**
 * @brief 突進型の敵1体。RushEnemyField が持つ固定枠の1つで、倒れたら隠して再利用する。
 *
 * 状態: Idle → Chase → Telegraph → Rush → Recover → Chase …、被弾で Hit（予兆・追跡中のみ）、HP 0 で Dead。
 * 時計は Enemy。位置の更新は PhysicsComponent（移動速度＋ノックバックの外部速度）。
 */
class RushEnemy
{
public:
	enum class State
	{
		Inactive, // 枠が空き（隠れている）
		Idle,
		Chase,
		Telegraph, // 予兆。突進の線が出る
		Rush,      // 直線に高速で突進。判定が出る
		Recover,   // 突進後の大きな隙
		Hit,
		Dead,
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
	 * @param index 枠の番号（名前に使う）
	 */
	void Create(KCE::GameObjectManager* manager, size_t index);

	/** @brief 出す。HP・色・大きさを初期化する */
	void Spawn(const RushEnemyTuning& tuning, const KCE::Vector3& position);

	/**
	 * @brief 斬られた向きへ、のけぞらせる（見た目だけ。状態は変えない）。
	 * @param direction 傾く向き（ワールド）
	 * @param strength 強さの倍率
	 */
	void StartRecoil(const KCE::Vector3& direction, float strength) { recoil_.Start(direction, strength); }
	/** @brief パリィや空振りで、体を大きく崩す（見た目だけ。状態は変えない） */
	void StartReaction(const EnemyMotion::Reaction& reaction) { recoil_.StartReaction(reaction); }

	/**
	 * @brief 突進の順番待ちを使う。
	 * @param pacer 所有しない（シーンのメンバ）。この敵より長く生きる前提。nullptr なら待たない
	 * @param strafeSign 待つ間に回る向き（1 か -1）
	 */
	void SetPacer(MeleePacer* pacer, float strafeSign)
	{
		pacer_ = pacer;
		strafeSign_ = strafeSign;
	}

	/** @brief 隠して枠を空ける。フラッシュ中なら先に止める */
	void Despawn(HitFeedbackPlayer& feedback);

	/**
	 * @brief 1フレーム進める。
	 * @param tuning 調整値
	 * @param playerPosition プレイヤーの位置
	 * @param arenaLimit アリーナの端（中心から。m）。ここを越えないように押し戻す
	 */
	void Update(const RushEnemyTuning& tuning, const KCE::Vector3& playerPosition, float arenaLimit);

	/**
	 * @brief ダメージを与える。
	 * @return 結果。Killed なら Dead に入る
	 */
	HitResult TakeHit(const RushEnemyTuning& tuning, int damage);

	/**
	 * @brief 突進がプレイヤーに届いたか。1回読んだら消える。
	 * @param outDirection 敵からプレイヤーへの向き（水平の単位ベクトル）
	 */
	bool ConsumePlayerHit(KCE::Vector3& outDirection);

	/** @brief 倒れて消える合図。1回読んだら消える */
	bool ConsumeVanish();

	/**
	 * @brief 今の攻撃の脅威（ジャスト回避の判定用）。
	 * @param outTimeToActive 判定が出るまでの秒（敵の時計）。予兆中は正、突進中は 0 以下
	 * @param outA 判定の線分の始点（水平）
	 * @param outB 判定の線分の終点（水平）。始点から突進の終わりまで
	 * @param outRadius 線分からの判定の半径
	 * @return 予兆か突進中で、まだ避けられていなければ true
	 */
	bool GetThreat(const RushEnemyTuning& tuning, float& outTimeToActive, KCE::Vector3& outA, KCE::Vector3& outB, float& outRadius) const;

	/** @brief 今の攻撃を「避けられた」ことにする。この攻撃は当たらなくなり、GetThreat も false を返す */
	void NegateCurrentAttack();

	/**
	 * @brief パリィされて大きく崩れる。攻撃を止めて、通常より長い隙（Recover）に入る。
	 * @param recoverSec 隙の長さ（秒。敵の時計）
	 */
	void ApplyParryBreak(float recoverSec);

	/** @brief 予兆か突進中で、斬っても硬いか */
	bool IsGuarding() const { return !IsBroken() && !attackNegated_ && (state_ == State::Telegraph || state_ == State::Rush); }
	/** @brief パリィで崩れて、削りが増えている最中か */
	bool IsBroken() const { return brokenTimer_ > 0.0f; }
	/** @brief 通常の斬りのダメージを、硬い・崩れているに合わせて増減する。スキルには使わない */
	int ScaleSlashDamage(const RushEnemyTuning& tuning, int damage) const;
	/** @brief 近くの味方がパリィされて、短くよろける */
	void Flinch(float sec);

	State GetState() const { return state_; }
	bool IsAlive() const { return state_ != State::Inactive && state_ != State::Dead; }
	bool IsActive() const { return state_ != State::Inactive; }
	/** @brief 隙の最中か（反撃のチャンス） */
	bool IsRecovering() const { return state_ == State::Recover; }
	/** @brief 今の隙が、パリィで崩されたものか */
	bool IsParryBroken() const { return parryRecoverSec_ > 0.0f; }
	KCE::GameObject* GetGameObject() const { return object_; }
	KCE::Vector3 GetPosition() const;
	int GetHp() const;
	/** @brief 今の状態名（ImGui 用） */
	const char* GetStateName() const;
	/** @brief 突進の線を描くか（予兆の最中） */
	bool IsTelegraphing() const { return state_ == State::Telegraph; }
	/** @brief 向き（水平の単位ベクトル） */
	const KCE::Vector3& GetFacing() const { return facing_; }
	/** @brief 予兆の進み具合（0〜1） */
	float GetTelegraphProgress(const RushEnemyTuning& tuning) const;

	/** @brief 倒れたときなどに戻す、基本色 */
	static KCE::Vector4 GetBaseColor();

	/**
	 * @brief 自機が隠れないように、中心から radius より近ければ step だけ外へずらす。殴った瞬間の明るい色も戻す。
	 */
	void GiveRoom(const KCE::Vector3& center, float radius, float step);

private:
	void EnterState(State next);
	/** @brief 状態を進める */
	void UpdateState(const RushEnemyTuning& tuning, const KCE::Vector3& playerPosition, float arenaLimit);
	/** @brief 状態に合わせて体を動かす */
	void ApplyMotion(const RushEnemyTuning& tuning);
	// 体の動きに使う通算秒
	float motionClock_ = 0.0f;
	// 斬られたときの傾き
	EnemyMotion::Recoil recoil_;
	void FaceToward(const KCE::Vector3& direction);

	// 本体。所有は GameObjectManager。シーンの間は生きている（枠を使い回すので Destroy しない）
	KCE::GameObject* object_ = nullptr;
	// 物理。所有は object_
	KCE::GameObjectComponent::PhysicsComponent* physics_ = nullptr;
	// HP。所有は object_
	KCE::GameObjectComponent::StatusComponent* status_ = nullptr;

	// 順番待ち。持ち主はシーン。シーンの間は生きている
	MeleePacer* pacer_ = nullptr;
	float strafeSign_ = 1.0f;
	State state_ = State::Inactive;
	// 今の状態に入ってからの経過秒（敵の時計）
	float timer_ = 0.0f;
	KCE::Vector3 facing_ = { 0.0f, 0.0f, 1.0f };
	// 突進を始めた位置（線分の始点）。突進中の脅威の線に使う
	KCE::Vector3 rushStart_ = { 0.0f, 0.0f, 0.0f };
	// 今の突進をもう判定したか（当たった・避けられた）
	bool attackHitChecked_ = false;
	// 避けられた攻撃か（GetThreat を止める）
	bool attackNegated_ = false;
	bool pendingPlayerHit_ = false;
	KCE::Vector3 pendingHitDirection_ = { 0.0f, 0.0f, 1.0f };
	bool pendingVanish_ = false;
	// パリィで崩れたときの隙の長さ（秒）。0 なら通常の recoverySec
	float parryRecoverSec_ = 0.0f;
	// よろけの長さ（秒）。0 なら通常の hitStunSec
	float flinchSec_ = 0.0f;
	// パリィで崩れて、削りが増える残り秒。brokenHoldSec_ は出た時に調整値から写す
	float brokenTimer_ = 0.0f;
	float brokenHoldSec_ = 0.0f;
};

/**
 * @brief 突進型の置き場。固定数の枠を持つ。毎フレームの確保はしない。足りなければスポーンを断る。
 */
class RushEnemyField
{
public:
	// 同時に出せる数
	static constexpr size_t kMaxRushers = 4;

	/** @brief 枠を作る（シーンの初期化で1回）。feedback は所有しない。このクラスより長く生きる前提 */
	void Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, float arenaLimit);

	/** @brief 順番待ちを配る。pacer は所有しない。このクラスより長く生きる前提。Initialize の後に呼ぶ */
	void SetPacer(MeleePacer* pacer);

	/** @brief 参照を手放す（シーン終了時）。GameObject はマネージャーが片付ける */
	void Finalize();

	/** @brief 1体出す。空きがなければ false */
	bool Spawn(const KCE::Vector3& position);

	/** @brief 全部消す。フラッシュも止める */
	void ClearAll();

	/** @brief 1フレーム進める。プレイヤーに届いた突進は GetPlayerHit で読む */
	void Update(const KCE::Vector3& playerPosition);

	size_t GetRusherCount() const { return rushers_.size(); }
	RushEnemy& GetRusher(size_t index) { return rushers_[index]; }
	const RushEnemy& GetRusher(size_t index) const { return rushers_[index]; }
	size_t GetAliveCount() const;

	/** @brief このフレームにプレイヤーへ届いた突進の数 */
	size_t GetPlayerHitCount() const { return playerHitCount_; }
	/** @brief プレイヤーへ届いた突進。rusherIndex はどの敵か、direction は敵→プレイヤー */
	void GetPlayerHit(size_t i, size_t& outRusherIndex, KCE::Vector3& outDirection) const;

	RushEnemyTuning& GetTuning() { return tuning_; }
	const RushEnemyTuning& GetTuning() const { return tuning_; }

	/** @brief 突進中の判定の球を描く（デバッグ） */
	void DrawHitboxes() const;

	/** @brief 予兆中の突進の「今だ」の合図・縮む輪・足元の範囲を描く。cue は所有しない */
	void DrawCue(const AttackCue& cue) const;

private:
	RushEnemyTuning tuning_;
	std::array<RushEnemy, kMaxRushers> rushers_{};

	// ヒット演出の実行側。所有しない（シーンのメンバ）。フラッシュを止めるのに使う
	HitFeedbackPlayer* feedback_ = nullptr;
	float arenaLimit_ = 14.0f;

	std::array<size_t, kMaxRushers> hitRusher_{};
	std::array<KCE::Vector3, kMaxRushers> hitDirection_{};
	size_t playerHitCount_ = 0;
};
