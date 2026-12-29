#pragma once
#include <array>
#include <cstddef>
#include <string>

#include "combat/behavior/BehaviorRunner.h"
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
 * @brief ノイズ兵の調整値。JSON は Resources/json/arena/noise_soldier.json。
 */
class NoiseSoldierTuning : public ArenaTuningBase
{
public:
	NoiseSoldierTuning();

	// 最大 HP
	int maxHp = 45;
	// 追いかける速さ（m/s）
	float moveSpeed = 3.0f;
	// この距離より近ければ追い始める（m）
	float detectRange = 40.0f;
	// この距離まで近づいたら予兆に入る（m）
	float attackRange = 2.2f;
	// 予兆の長さ（秒）。この間に色と大きさが変わる
	float telegraphSec = 0.6f;
	// 予兆の終わりでどれだけ膨らむか（0.3 で 1.3 倍）
	float telegraphScaleUp = 0.3f;
	// 殴りの判定が出ている時間（秒）
	float attackActiveSec = 0.12f;
	// 殴ったあとの隙（秒）
	float attackRecoverySec = 0.6f;
	// 判定の球の中心を前へ出す距離（m）
	float attackReach = 1.2f;
	// 判定の球の半径（m）
	float attackRadius = 1.0f;
	// 殴りのあいだに前へ出る距離（m）
	float lungeDistance = 0.8f;
	// プレイヤーとの間合い（中心の距離。m）。踏み込みはここで止まり、近すぎたら殴ったあとの隙で下がる。
	// attackReach + attackRadius より短くしておく（長いと殴りが届かない）
	float standDistance = 1.8f;
	// 近接ザコ（ノイズ兵と突進型）の振りかぶりを空ける秒と、当たる時刻を空ける秒
	float meleeStartGapSec = 0.5f;
	float meleeImpactGapSec = 1.1f;
	// 順番待ちの間に保つ距離（m）と、横歩きの速さ（m/s）
	float waitDistance = 2.8f;
	float waitStrafeSpeed = 1.3f;
	// プレイヤーへのダメージ
	int damage = 10;
	// プレイヤーに当てたときのヒット演出（プロファイル名と強さ）
	std::string hitProfile = "weak";
	float hitIntensity = 0.5f;
	// やられ（のけぞり）の長さ（秒）
	float hitStunSec = 0.35f;
	// 倒れてから砕けるまでの間（秒）。フラッシュやノックバックを見せる時間
	float deathDelaySec = 0.15f;
	// 体の当たり判定の半径（m）。プレイヤーの攻撃の球と重なるかを見る
	float bodyRadius = 0.7f;
	// 攻撃してくる最中に斬られた時の、削りの倍率
	float guardDamageScale = 0.6f;
	// パリィで崩れた後、この秒数は斬りの削りを増やす（秒。敵の時計）と、その倍率
	float brokenSec = 3.0f;
	float brokenDamageScale = 1.6f;
	// 盾が割れるまで斬る回数（パリィなら1回で砕ける）
	int shieldHits = 8;
	// 倒れたときに散る破片の数
	int debrisCount = 8;
	// 行動グラフ（json/arena/behavior/noise_soldier.json）で動かすか。false は旧実装。切り替えは次に出す敵から効く
	bool useBehaviorGraph = false;
	// 斬られたときの、のけぞり（見た目だけ）
	EnemyMotion::RecoilTuning recoil;
};

/**
 * @brief ノイズ兵（雑魚）1体。Field が持つ固定枠の1つで、倒れたら隠して再利用する。
 *
 * 状態: Idle → Chase → Telegraph → Attack → Chase …、被弾で Hit、HP 0 で Dead（砕けて Inactive）。
 * 時計は Enemy。位置の更新は PhysicsComponent（移動速度＋ノックバックの外部速度）。
 */
class NoiseSoldier
{
public:
	enum class State
	{
		Inactive, // 枠が空き（隠れている）
		Idle,
		Chase,
		Telegraph,
		Attack,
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
	 * @param manager 所有者（GameObjectManager）。ここで作った物はシーンの切り替えで片付く
	 * @param index 枠の番号（名前に使う）
	 */
	void Create(KCE::GameObjectManager* manager, size_t index);

	/**
	 * @brief 出す。HP・色・大きさを初期化する。
	 * @param graph 動かす行動グラフ。所有しない（倒れて枠が空くまで生きている前提）。nullptr なら旧実装で動く
	 */
	void Spawn(const NoiseSoldierTuning& tuning, const KCE::Vector3& position, const BehaviorGraph* graph = nullptr);

	/**
	 * @brief 斬られた向きへ、のけぞらせる（見た目だけ。状態は変えない）。
	 * @param direction 傾く向き（ワールド）
	 * @param strength 強さの倍率
	 */
	void StartRecoil(const KCE::Vector3& direction, float strength) { recoil_.Start(direction, strength); }
	/** @brief パリィや空振りで、体を大きく崩す（見た目だけ。状態は変えない） */
	void StartReaction(const EnemyMotion::Reaction& reaction) { recoil_.StartReaction(reaction); }

	/**
	 * @brief 振りかぶりの順番待ちを使う。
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
	void Update(const NoiseSoldierTuning& tuning, const KCE::Vector3& playerPosition, float arenaLimit);

	/**
	 * @brief ダメージを与える。
	 * @return 結果。Killed なら Dead（砕けるまでの間）に入る
	 */
	HitResult TakeHit(const NoiseSoldierTuning& tuning, int damage);

	/**
	 * @brief 殴りがプレイヤーに届いたか。1回読んだら消える。
	 * @param outDirection 敵からプレイヤーへの向き（水平の単位ベクトル）
	 */
	bool ConsumePlayerHit(KCE::Vector3& outDirection);

	/**
	 * @brief 砕ける合図。1回読んだら消える。
	 * @param outPosition 砕けた位置
	 */
	bool ConsumeShatter(KCE::Vector3& outPosition);

	/**
	 * @brief 崩れている間、体が一段欠ける合図。1回読んだら消える。
	 * @param outPosition 欠けた所（今の体の上端）
	 */
	bool ConsumeCrumble(KCE::Vector3& outPosition);

	State GetState() const { return state_; }
	bool IsAlive() const { return state_ != State::Inactive && state_ != State::Dead; }
	bool IsActive() const { return state_ != State::Inactive; }
	/** @brief 予兆か殴りが当たる最中で、斬っても硬いか。パリィで崩れた後と、避けられた攻撃は硬くない */
	bool IsGuarding(const NoiseSoldierTuning& tuning) const
	{
		return brokenTimer_ <= 0.0f && !attackNegated_ && (state_ == State::Telegraph || (state_ == State::Attack && timer_ < tuning.attackActiveSec));
	}
	/** @brief 通常の斬りのダメージを、硬い・崩れているに合わせて増減する。スキルには使わない */
	int ScaleSlashDamage(const NoiseSoldierTuning& tuning, int damage) const;
	/** @brief 近くの味方がパリィされて、短くよろける。盾は残る */
	void Flinch(float sec);
	/** @brief 攻撃の予兆か殴りの最中か（デバッグ表示用） */
	bool IsAttacking() const { return state_ == State::Telegraph || state_ == State::Attack; }
	KCE::GameObject* GetGameObject() const { return object_; }
	KCE::Vector3 GetPosition() const;
	int GetHp() const;
	/** @brief 行動グラフの実行側（デバッグ表示用）。旧実装で動いているときは IsRunning が false */
	const BehaviorRunner& GetBehaviorRunner() const { return runner_; }
	/** @brief 殴りの判定球（デバッグ表示用）。予兆・殴りの最中だけ true */
	bool GetAttackSphere(const NoiseSoldierTuning& tuning, KCE::Vector3& outCenter, float& outRadius) const;
	/**
	 * @brief 今の攻撃の脅威（ジャスト回避の判定用）。
	 * @param outTimeToActive 判定が出るまでの秒（敵の時計）。予兆中は正、殴りの判定中は 0 以下
	 * @param outCenter 判定の球の中心
	 * @param outRadius 判定の球の半径
	 * @return 予兆か殴りの判定中で、まだ避けられていなければ true
	 */
	bool GetThreat(const NoiseSoldierTuning& tuning, float& outTimeToActive, KCE::Vector3& outCenter, float& outRadius) const;

	/** @brief 今の攻撃を「避けられた」ことにする。この攻撃は当たらなくなり、GetThreat も false を返す */
	void NegateCurrentAttack();

	/**
	 * @brief パリィされて大きく崩れる。通常ののけぞりより長い間 Hit で止まる。
	 * @param stunSec のけぞりの長さ（秒。敵の時計）。この間に叩いても、のけぞりは延びない
	 */
	void ApplyParryBreak(float stunSec);

	/** @brief 盾を持つ。盾がある間は通常攻撃が効かない。パリィ・拘束・スキルで砕ける */
	void RaiseShield() { shielded_ = true; }
	void BreakShield()
	{
		if (shielded_)
		{
			shieldBreakAge_ = 0.0f;
		}
		shielded_ = false;
	}
	/** @brief 盾で弾いた。direction は弾いた相手のいる向き（ワールド）。斬り続けると、いつかは割れる */
	void HitShield(const KCE::Vector3& direction)
	{
		shieldHitDirection_ = direction;
		shieldHitAge_ = 0.0f;
		if (--shieldHitsLeft_ <= 0)
		{
			BreakShield();
		}
	}
	/** @brief 盾か、砕けた盾の破片が見えるなら描く側へ渡す */
	void SubmitShield(const KCE::Vector3& playerFeet) const;
	bool IsShielded() const { return shielded_; }

	/** @brief 今の状態名（ImGui 用） */
	const char* GetStateName() const;

	/** @brief 倒れたときの破片の色に使う、基本色 */
	static KCE::Vector4 GetBaseColor();

	/**
	 * @brief 自機が隠れないように、中心から radius より近ければ step だけ外へずらす。殴った瞬間の明るい色も戻す。
	 */
	void GiveRoom(const KCE::Vector3& center, float radius, float step);

private:
	void EnterState(State next);
	/** @brief 状態を進める */
	void UpdateState(const NoiseSoldierTuning& tuning, const KCE::Vector3& playerPosition, float arenaLimit);
	/** @brief 状態に合わせて体を動かす */
	void ApplyMotion(const NoiseSoldierTuning& tuning);
	/** @brief 倒れた体を、上から欠けて沈む形にする。progress は 0〜1 */
	void ApplyCrumble(float progress);
	/** @brief 倒れた体を、はじける直前まで溜める（層を重ねた演出のとき） */
	void ApplyImplode(float progress);
	// 順番待ち。持ち主はシーン。シーンの間は生きている
	MeleePacer* pacer_ = nullptr;
	float strafeSign_ = 1.0f;
	// 体の動きに使う通算秒
	float motionClock_ = 0.0f;
	// 斬られたときの傾き
	EnemyMotion::Recoil recoil_;
	bool shielded_ = false;
	// 盾が割れるまでの、斬れる回数
	int shieldHitsLeft_ = 0;
	// 盾が弾いてから・砕けてからの秒（敵の時計）。負なら何も起きていない
	float shieldHitAge_ = -1.0f;
	float shieldBreakAge_ = -1.0f;
	KCE::Vector3 shieldHitDirection_{};
	void FaceToward(const KCE::Vector3& direction);
	/** @brief 踏み込みの速さ（m/s）。プレイヤーの手前で止まる速さまでに抑える */
	float GetLungeSpeed(const NoiseSoldierTuning& tuning, float distance, const KCE::Vector3& direction, float dt) const;
	/** @brief 近すぎるときに、間合いまで下がる速度（m/s） */
	KCE::Vector3 GetStepBackVelocity(const NoiseSoldierTuning& tuning, float distance, const KCE::Vector3& direction, float dt) const;
	/** @brief グラフの今のノードを、周り（GetThreat・AttackCue など）が見る State に直す */
	State GetGraphState() const;
	/** @brief グラフで1フレーム動かす。返り値は移動の速度（m/s） */
	KCE::Vector3 UpdateByGraph(const NoiseSoldierTuning& tuning, const KCE::Vector3& playerPosition, float dt, float distance, const KCE::Vector3& direction);

	// 本体。所有は GameObjectManager。シーンの間は生きている（枠を使い回すので Destroy しない）
	KCE::GameObject* object_ = nullptr;
	// 物理。所有は object_
	KCE::GameObjectComponent::PhysicsComponent* physics_ = nullptr;
	// HP。所有は object_
	KCE::GameObjectComponent::StatusComponent* status_ = nullptr;

	State state_ = State::Inactive;
	// 今の状態に入ってからの経過秒（敵の時計）
	float timer_ = 0.0f;
	// 向き（水平の単位ベクトル）。予兆に入ったときに決めて、殴りまで固定する
	KCE::Vector3 facing_ = { 0.0f, 0.0f, 1.0f };
	bool attackHitChecked_ = false;
	// 避けられた攻撃か（GetThreat を止める。予兆に入るたびに戻す）
	bool attackNegated_ = false;
	bool pendingPlayerHit_ = false;
	KCE::Vector3 pendingHitDirection_ = { 0.0f, 0.0f, 1.0f };
	bool pendingShatter_ = false;
	// 崩れの、今の段と、欠けた合図
	int crumbleStep_ = 0;
	bool pendingCrumble_ = false;
	// パリィで崩れているときののけぞりの長さ（秒）。0 なら通常の hitStunSec
	float parryStunSec_ = 0.0f;
	// パリィで崩れて、削りが増える残り秒。brokenHoldSec_ は出た時に調整値から写す
	float brokenTimer_ = 0.0f;
	float brokenHoldSec_ = 0.0f;
	// 行動グラフの実行側。動いている間は、state_ をこちらに合わせる
	BehaviorRunner runner_;
};

/**
 * @brief ノイズ兵の置き場。固定数の枠と、砕けたときの破片の枠を持つ。
 *
 * - 毎フレームの確保はしない。足りなければスポーンを断る
 * - 体の重なりは BodySeparation がシーン側でまとめて離す
 * - 時計は敵の Enemy を使う。破片も同じ
 */
class NoiseSoldierField
{
public:
	// 同時に出せる敵の数。プレイヤーの「当てた」記録（32 ビット）に収まる数にする
	static constexpr size_t kMaxSoldiers = 8;
	// 同時に飛ぶ破片の数
	static constexpr size_t kMaxDebris = 48;

	/** @brief 近接ザコの順番待ちを配る。pacer は所有しない。このクラスより長く生きる前提。Initialize の後に呼ぶ */
	void SetPacer(MeleePacer* pacer);

	/** @brief 枠を作る（シーンの初期化で1回）。feedback は所有しない。このクラスより長く生きる前提 */
	void Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, float arenaLimit);

	/** @brief 参照を手放す（シーン終了時）。GameObject はマネージャーが片付ける */
	void Finalize();

	/** @brief 1体出す。空きがなければ false */
	bool Spawn(const KCE::Vector3& position);

	/** @brief every 体に1体、盾を持たせる。0 で持たせない */
	void SetShieldEvery(int every) { shieldEvery_ = every; spawnCount_ = 0; }
	/** @brief 盾を線で描く */
	void DrawShields() const;

	/** @brief 全部消す（破片も）。フラッシュも止める */
	void ClearAll();

	/** @brief 1フレーム進める。プレイヤーに届いた殴りは GetPlayerHit で読む */
	void Update(const KCE::Vector3& playerPosition);

	size_t GetSoldierCount() const { return soldiers_.size(); }
	NoiseSoldier& GetSoldier(size_t index) { return soldiers_[index]; }
	const NoiseSoldier& GetSoldier(size_t index) const { return soldiers_[index]; }
	size_t GetAliveCount() const;

	/** @brief このフレームにプレイヤーへ届いた殴りの数 */
	size_t GetPlayerHitCount() const { return playerHitCount_; }
	/** @brief プレイヤーへ届いた殴り。soldierIndex はどの敵か、direction は敵→プレイヤー */
	void GetPlayerHit(size_t i, size_t& outSoldierIndex, KCE::Vector3& outDirection) const;

	NoiseSoldierTuning& GetTuning() { return tuning_; }
	const NoiseSoldierTuning& GetTuning() const { return tuning_; }

	/** @brief 行動グラフの切り替え・読み直し・今のノードの表示（ImGui） */
	void DrawBehaviorImGui();

	/** @brief 予兆・殴りの判定球を線で描く */
	void DrawDebug() const;

	/** @brief 予兆中の殴りの「今だ」の合図・縮む輪・足元の範囲を描く。cue は所有しない */
	void DrawCue(const AttackCue& cue) const;

private:
	/** @brief 破片1つ。GameObject は使い回す */
	struct Debris
	{
		bool active = false;
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 velocity = { 0.0f, 0.0f, 0.0f };
		KCE::Vector3 rotation = { 0.0f, 0.0f, 0.0f };
		KCE::Vector3 spin = { 0.0f, 0.0f, 0.0f };
		float life = 0.0f;
		float lifeMax = 1.0f;
		// 縮む前の大きさ
		KCE::Vector3 scale = { 0.2f, 0.2f, 0.2f };
		// 横に流れる帯か。違えば、落ちて跳ねる欠片
		bool strip = false;
	};

	/**
	 * @brief 破片を散らす。
	 * @param position 中心
	 * @param count 数
	 * @param spreadY 上下に散らす幅（m。中心から）
	 */
	void SpawnDebris(const KCE::Vector3& position, int count, float spreadY);
	void UpdateDebris();
	/** @brief グラフを読み直す。中身が差し替わるので、グラフで動いている敵は先に消す */
	void ReloadBehaviorGraph();

	NoiseSoldierTuning tuning_;
	// 全員で共有する行動グラフ。使えないときは旧実装で動かす
	BehaviorGraph behaviorGraph_;
	std::array<NoiseSoldier, kMaxSoldiers> soldiers_{};
	std::array<Debris, kMaxDebris> debris_{};

	// 順番待ち。所有しない（シーンのメンバ）。ここで毎フレーム進める
	MeleePacer* pacer_ = nullptr;
	// ヒット演出の実行側。所有しない（シーンのメンバ）。フラッシュを止めるのに使う
	HitFeedbackPlayer* feedback_ = nullptr;
	float arenaLimit_ = 14.0f;
	int shieldEvery_ = 0;
	// 直近の更新で受けた自機の足元。盾の描画に使う
	KCE::Vector3 playerFeet_{};
	int spawnCount_ = 0;
	// 破片の出方に変化を付けるための連番（乱数の代わり。毎回同じ並びで再現しやすい）
	unsigned int debrisSeed_ = 0;

	std::array<size_t, kMaxSoldiers> hitSoldier_{};
	std::array<KCE::Vector3, kMaxSoldiers> hitDirection_{};
	size_t playerHitCount_ = 0;
};
