#pragma once
#include <array>
#include <cstddef>

#include "BossAttackTable.h"
#include "BossTuning.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

namespace KCE
{
class GameObject;
class GameObjectManager;
namespace GameObjectComponent
{
class PhysicsComponent;
} // namespace GameObjectComponent
} // namespace KCE
class HitFeedbackPlayer;
class AttackCue;

/**
 * @brief ボス「コマ喰い」1体。状態機械と攻撃の実行だけを持つ。演出・HUD・ダメージの受け渡しは BossEncounter。
 *
 * 状態: Idle → Telegraph（予兆）→ Attack（判定）→ Recover（隙）→ Idle …
 *       お供に縛られて Bound（口が開いて核が出る）→ Recover。核が砕けたら Broken（大崩れ）→ Idle。
 *       崩しゲージが満タンで Down（長い隙＋大ダメージ）→ Idle。体力が半分以下で PhaseShift → フェーズ2。HP 0 で Defeated。
 *
 * - 攻撃の中身は BossAttackTable（JSON の表）。ここには「種類ごとの動かし方」だけがある
 * - 時計は Enemy。フェーズ2は phase2SpeedScale で、移動・攻撃・隙が速くなる（ダウンと移行は実時間の秒どおり）
 * - ジャスト回避・パリィの口は RushEnemy と同じ形（GetThreat / NegateCurrentStrike / ApplyParryBreak）
 * - 毎フレームの確保はしない。波（衝撃波）は固定数を使い回す
 */
class Boss
{
public:
	// 体が大きいので、アリーナの端からこれだけ内側までしか行かない（m）
	static constexpr float kEdgeMargin = 1.0f;

	enum class State
	{
		Inactive,
		Idle,
		Telegraph,  // 予兆
		Attack,     // 判定が出る
		Recover,    // 隙
		Down,       // 崩れた状態（崩しゲージ満タン）
		Bound,      // お供に縛られて、核が出ている
		Broken,     // 核が砕けて、吹き飛んで崩れている
		PhaseShift, // フェーズ2へ移る演出
		Defeated,   // HP 0。あとの演出は BossEncounter
	};

	enum class HitResult
	{
		Ignored,
		Hurt,
		Killed,
	};

	/** @brief プレイヤーに届いた攻撃1件 */
	struct PlayerHit
	{
		// ボスからプレイヤーへの向き（水平の単位ベクトル）
		KCE::Vector3 direction = { 0.0f, 0.0f, 1.0f };
		// 表の行の番号（ダメージ・演出は表から読む）
		size_t attackIndex = 0;
		// 何打目か（連続攻撃のため）
		size_t strikeIndex = 0;
	};

	// 同時に飛ぶ波の数
	static constexpr size_t kMaxWaves = 8;
	// 1回の攻撃の打撃の最大数（連続攻撃の hitCount の上限）
	static constexpr size_t kMaxStrikes = 8;
	// 1フレームに溜められるプレイヤーへの当たりの数
	static constexpr size_t kMaxPendingHits = 8;
	// 背中に浮く、欠けたデータのかけらの数
	static constexpr size_t kPartCount = 8;

	/**
	 * @brief GameObject と部品を作る（シーンの初期化で1回）。
	 * @param manager 所有者（GameObjectManager）
	 * @param tuning 調整値。所有しない（BossEncounter が持つ。このボスより長く生きる）
	 * @param table 攻撃の表。所有しない（同上）
	 */
	void Create(KCE::GameObjectManager* manager, const BossTuning* tuning, const BossAttackTable* table);

	/** @brief 出す。HP・ゲージ・フェーズを初期化する */
	void Spawn(const KCE::Vector3& position);

	/**
	 * @brief 斬られた向きへ、のけぞらせる（見た目だけ。状態は変えない）。
	 * @param direction 傾く向き（ワールド）
	 * @param strength 強さの倍率
	 */
	void StartRecoil(const KCE::Vector3& direction, float strength) { recoil_.Start(direction, strength); }
	/** @brief パリィや空振りで、体を大きく崩す（見た目だけ。状態は変えない） */
	void StartReaction(const EnemyMotion::Reaction& reaction)
	{
		// 崩れている間は専用の動きがある。立った姿勢へ引き戻さない
		if (!IsCollapsed())
		{
			recoil_.StartReaction(reaction);
		}
	}

	/** @brief 隠して枠を空ける。フラッシュ中なら先に止める */
	void Despawn(HitFeedbackPlayer& feedback);

	/** @brief 体と波を隠す（砕けた直後用）。状態は変えない */
	void HideBody();

	/**
	 * @brief 1フレーム進める。
	 * @param playerPosition プレイヤーの位置
	 * @param arenaLimit アリーナの端（中心から。m）
	 */
	void Update(const KCE::Vector3& playerPosition, float arenaLimit);

	/**
	 * @brief ダメージを与える。ダウン中は倍率が掛かる。体力が半分まで減ったら必ずフェーズ移行へ入る。
	 *        縛られている間と、崩れている間（核が砕けた瞬間も）は、もがくところまで見せてから移る。
	 * @param damage 素のダメージ（倍率を掛ける前）
	 * @param attackMultiplier 反撃の窓などの倍率。ダウンの倍率とは掛け合わせず、大きいほうだけ使う
	 */
	HitResult TakeHit(int damage, float attackMultiplier = 1.0f);

	/** @brief 今、お供が縛れるか（生きていて、移行の最中でも縛られている最中でもない） */
	bool CanBeBound() const;
	/**
	 * @brief お供に縛られる。攻撃も隙も打ち切って、口を開けて核を出す。
	 * @return 縛れたら true
	 */
	bool StartBind();
	/** @brief 核が砕けた合図。1回読んだら消える */
	bool ConsumeCoreBreak();
	/**
	 * @brief 核を砕かれて飛ぶ先を、今の立ち位置で決め直す。砕けている間だけ効く。
	 * @param playerPosition 自機の位置
	 */
	void AimCollapse(const KCE::Vector3& playerPosition);

	/** @brief 崩しゲージを足す。ダウン・縛り・移行・撃破の最中は無視。満タンになったらダウンへ入る */
	void AddStagger(float amount);

	/**
	 * @brief 今の攻撃の脅威（ジャスト回避・パリィの判定用）。RushEnemy::GetThreat と同じ形。
	 * @param outTimeToActive 判定が出るまでの秒（敵の時計）。予兆中は正、判定中は 0 以下
	 * @param outA 判定の線分の始点（水平）。円なら中心
	 * @param outB 判定の線分の終点。円なら始点と同じ
	 * @param outRadius 線分からの判定の半径
	 * @return 予兆か判定の最中で、まだ避けられていなければ true
	 */
	bool GetThreat(float& outTimeToActive, KCE::Vector3& outA, KCE::Vector3& outB, float& outRadius) const;
	/**
	 * @brief 突進が相手の体に届くまでの秒（敵の時計）。突進は走り出しではなく、ぶつかる瞬間でパリィを測る。
	 * @param timeToActive GetThreat で得た、走り出すまでの秒
	 * @param distance 相手までの水平の距離（m）
	 * @return 突進以外は timeToActive をそのまま返す
	 */
	float GetTimeToContact(float timeToActive, float distance) const;
	/**
	 * @brief プレイヤーに届くまでの秒（敵の時計）。合図はパリィの判定と同じこの時刻に合わせる。
	 * @param timeToActive GetThreat で得た秒
	 * @return 突進がもうプレイヤーを通り過ぎていたら timeToActive をそのまま返す
	 */
	float GetTimeToPlayer(float timeToActive) const;

	/**
	 * @brief 今の打撃が、余白つきでプレイヤーに今届く位置か。パリィの成立の判定に使う。
	 * @param playerPosition プレイヤーの位置
	 * @param margin 範囲に足す余白（m）
	 * @return 脅威が無ければ false
	 */
	bool IsThreatInReach(const KCE::Vector3& playerPosition, float margin) const;
	/**
	 * @brief 「今だ」の合図（光・輪・音）を出してよいか。金はパリィが届くときだけ、赤はいつでも。
	 *        連撃は踏み込んだ先で見る（踏み込みの途中で光ると、押すのが間に合わない）。
	 * @param parryMargin パリィが届く余白（m）
	 */
	bool CanShowSignal(float parryMargin) const;

	/** @brief 今の攻撃の表の行。攻撃中でなければ nullptr（所有しない。表が生きている間だけ有効） */
	const BossAttackDef* GetCurrentAttack() const;

	/** @brief 今の打撃を「避けられた」ことにする。当たらなくなり、GetThreat は次の打撃を返す（無ければ false） */
	void NegateCurrentStrike();

	/**
	 * @brief パリィで後ろへ弾かれる。攻撃を止めて、表の parryRecoverSec の長い隙へ入る。
	 *        連続攻撃の途中の打撃なら、小さく弾かれるだけで続ける（IsParryBroken は false のまま）。
	 * @return 弾けたら true。予兆・判定中以外は false
	 */
	bool ApplyParryBreak();

	/** @brief テスト用: 次から毎回この行を出す。-1 で通常の選び方に戻す */
	void SetForcedAttack(int index) { forcedAttack_ = index; }
	int GetForcedAttack() const { return forcedAttack_; }
	/** @brief テスト用: 今すぐこの攻撃の予兆に入る（Idle・Recover のときだけ） */
	void StartAttackNow(size_t index);
	/** @brief HP を 0 にして倒す。フェーズ移行も飛ばす（TakeHit と、撃破演出のテスト用） */
	void Defeat();
	/** @brief テスト用: 今すぐダウンへ */
	void ForceDown();
	/** @brief テスト用: 今すぐフェーズ2への移行へ（フェーズ2済みなら何もしない） */
	void ForcePhaseShift();
	/** @brief テスト用: HP を直接決める（1〜maxHp に丸める。撃破はしない） */
	void SetHp(int hp);
	/** @brief テスト用: 崩しゲージを満タンにする */
	void FillStagger() { AddStagger(tuning_ ? tuning_->staggerMax : 0.0f); }

	/** @brief プレイヤーに届いた攻撃を1件取り出す。無ければ false */
	bool PopPlayerHit(PlayerHit& outHit);
	/** @brief フェーズ移行に入った合図。1回読んだら消える */
	bool ConsumePhaseShift();
	/** @brief ダウンに入った合図。1回読んだら消える */
	bool ConsumeDown();

	State GetState() const { return state_; }
	const char* GetStateName() const;
	bool IsActive() const { return state_ != State::Inactive; }
	/** @brief 攻撃を受けられるか（出ていて、まだ倒れていない） */
	bool IsAlive() const { return state_ != State::Inactive && state_ != State::Defeated; }
	bool IsDefeated() const { return state_ == State::Defeated; }
	bool IsDown() const { return state_ == State::Down; }
	bool IsBound() const { return state_ == State::Bound; }
	/** @brief 体が崩れて、床に倒れているか（ダウンか、核が砕けたあと） */
	bool IsCollapsed() const { return state_ == State::Down || state_ == State::Broken; }
	/** @brief 連続攻撃か、つなぎ技の途中か（最後の一撃がまだ残っている）。最初の予兆は含まない */
	bool IsMidChain() const;
	/** @brief つなぎ技の2つ目を出している最中か */
	bool IsChaining() const { return chaining_; }
	/** @brief 重い体が床に落ちた回数。増えたら土ぼこりを出す（EnemyAttackFx が見る） */
	unsigned int GetLandCount() const { return landCount_; }
	/** @brief 最後に床へ落ちたときの強さ（0〜1） */
	float GetLandPower() const { return landPower_; }
	/** @brief 縛りが解けるまでの秒（敵の時計）。縛られていなければ 0 */
	float GetBindRemainingSec() const;
	/** @brief 核の残り（1 → 0）。砕けた後は、次に縛るまで 0 のまま */
	float GetCoreRatio() const;
	/** @brief 核の位置（ワールド）。縛られている間だけ意味がある */
	KCE::Vector3 GetCorePosition() const;
	/** @brief 赤い技の溜めで体が硬いか。普通の攻撃は弾かれる。もう避けられた技なら硬くない */
	bool IsHardened() const;
	/** @brief ダウン中で、復帰の予兆（色の変化）の区間か */
	bool IsRiseWarning() const;
	/** @brief ダウンに入ってからの秒（ダウン中のみ。それ以外は 0） */
	float GetDownElapsed() const { return state_ == State::Down ? timer_ : 0.0f; }
	bool IsPhase2() const { return phase2_; }
	/** @brief 被弾の光に掛ける色。今の色（紫・赤・ダウンの青）のまま明るく見せる */
	KCE::Vector3 GetFlashTint() const;
	int GetHp() const { return hp_; }
	int GetMaxHp() const { return tuning_ ? tuning_->maxHp : 0; }
	float GetStagger() const { return stagger_; }
	KCE::GameObject* GetGameObject() const { return object_; }
	KCE::Vector3 GetPosition() const;
	/** @brief 向き（水平の単位ベクトル） */
	const KCE::Vector3& GetFacing() const { return facing_; }
	/** @brief 今の隙が、パリィで崩されたものか */
	bool IsParryBroken() const { return parryBroken_; }
	/** @brief 予兆の進み（0〜1）。予兆中でなければ 0 */
	float GetTelegraphProgress() const { return TelegraphProgress(); }
	/** @brief 今の攻撃で、もう打ち終わった打撃の数 */
	size_t GetPassedStrikeCount() const;
	/** @brief 体の半径（m） */
	float GetBodyRadius() const { return tuning_ ? tuning_->bodyRadius : 0.0f; }
	/**
	 * @brief 飛んでいる波を読む（見た目は EnemyAttackFx が描く）。
	 * @param index 枠の番号（0〜kMaxWaves-1）
	 * @return 飛んでいなければ false
	 */
	bool GetWave(size_t index, KCE::Vector3& outPosition, KCE::Vector3& outDirection, float& outWidth) const;
	/** @brief 今のフェーズの基本色 */
	KCE::Vector4 GetPhaseColor() const;

	/**
	 * @brief 予兆の地面の表示と、判定のデバッグ表示を線で描く。予兆はゲームの見た目なので常に描く。
	 * @param showHitbox true なら、体と判定の球も描く
	 */
	void DrawLines(bool showHitbox) const;

	/**
	 * @brief 次の打撃の「今だ」の合図・縮む輪・足元の範囲を描く。連続攻撃は打撃ごと、波は扇の全部。
	 * @param cue 描く部品。所有しない
	 */
	void DrawCue(const AttackCue& cue) const;

private:
	/** @brief 飛んでいる波1本。GameObject は使い回す */
	struct Wave
	{
		bool active = false;
		// 所有は GameObjectManager。シーンの間は生きている（枠を使い回すので Destroy しない）
		KCE::GameObject* object = nullptr;
		KCE::Vector3 position = { 0.0f, 0.0f, 0.0f };
		KCE::Vector3 direction = { 0.0f, 0.0f, 1.0f };
		float traveled = 0.0f;
		float speed = 0.0f;
		float range = 0.0f;
		float width = 1.0f;
		size_t attackIndex = 0;
		// 避けられた波。通り過ぎるだけで当たらない
		bool harmless = false;
	};

	/** @brief 背中に浮くかけら。本体の子。バグっぽく位置がずれる */
	struct Part
	{
		// 所有は GameObjectManager（本体の子。寿命は本体と同じ）
		KCE::GameObject* object = nullptr;
		// 置き場所と角度（親の単位）。並べ方が変わったら遅れて付いていく
		KCE::Vector3 position = { 0.0f, 0.0f, 0.0f };
		float roll = 0.0f;
		float stretch = 1.0f;
	};

	void EnterIdle();
	void EnterTelegraph(size_t attackIndex);
	void EnterAttack();
	void EnterRecover(float recoverSec, bool parryBroken);
	void EnterDown();
	/** @brief 核が砕けた。吹き飛んで大きく崩れる */
	void EnterBroken();
	void EnterPhaseShift();
	void FaceToward(const KCE::Vector3& direction);
	/** @brief 1フレームに回れる角度だけ、direction へ向き直る */
	void TurnToward(const KCE::Vector3& direction, float maxRadians);
	void CancelAttackState();
	/** @brief この技が自機を追って回る速さ（度/秒） */
	float GetAimTurnDegrees(const BossAttackDef& def) const;
	/**
	 * @brief 次の技を選ぶ。しばらく出していない技ほど選ばれやすい。
	 * @param distance プレイヤーまでの距離（m）。負なら距離の条件を見ない（間合いは後から取る）
	 */
	size_t SelectAttack(float distance);
	/** @brief 技を打ち終わった。つなぎ技か、ダウンか、普通の隙へ分ける */
	void FinishAttack(const BossAttackDef& def);
	/** @brief この技の後に続ける技の番号。無ければ -1 */
	int FindFollowUp(const BossAttackDef& def) const;
	/** @brief 後ろなどへ滑らせる。壁の手前で止まる */
	void StartSlide(const KCE::Vector3& direction, float distance, float sec);
	/**
	 * @brief 崩れた体を、自機のすぐ前へ落とす。近ければ押し離して、離れていれば引き寄せる。
	 * @param maxDistance 滑る距離の上限（m）
	 * @param sec 滑り終わるまでの秒
	 */
	void StartCollapseSlide(float maxDistance, float sec);
	/** @brief 次の技の間合いへ歩く。取れたら溜めに入る */
	void UpdateIdle(float distance, const KCE::Vector3& direction, float dt, float speedScale, KCE::Vector3& outMove);
	/**
	 * @brief 滑らせる向きを選ぶ。まっすぐ行くと壁に当たるなら、斜めや横へずらす。
	 * @param away 本来の向き
	 * @param allowed 中心からここまでなら出てよい（m）
	 * @param maxAngle ずらしてよい角度（ラジアン）
	 */
	KCE::Vector3 PickSlideDirection(const KCE::Vector3& away, float distance, float allowed, float maxAngle) const;
	void Land(float power);
	/** @brief 飛んでいる波が届くまでの秒。まだ届く波が無ければ false */
	bool GetWaveArrival(float& outSec) const;
	/** @brief 崩れが始まってから床に落ちるまで・起き始めるまでの秒 */
	float GetCollapseLandSec() const;
	float GetCollapseRiseStart() const;
	size_t GetCurrentStrike() const;
	size_t GetStrikeCount(const BossAttackDef& def) const;
	KCE::Vector3 GetStrikeCenter(const BossAttackDef& def) const;
	/** @brief 連撃の次の打撃までに、あとどれだけ踏み込むか（m） */
	float GetRemainingLunge(const BossAttackDef& def, float timeToActive) const;
	void LaunchWaves(const BossAttackDef& def);
	void UpdateWaves(float rawDt);
	void DeactivateWave(Wave& wave);
	void UpdatePartVisual(Part& part, size_t index, unsigned int step, float intensity);
	void PushHit(const KCE::Vector3& direction, size_t attackIndex, size_t strikeIndex);
	void UpdateAttack(const BossAttackDef& def, float distance, const KCE::Vector3& direction, KCE::Vector3& outMove);
	void ApplyVisual();
	void UpdateMawColor();
	/** @brief 核の出し入れと脈動 */
	void UpdateCore();
	/** @brief 技ごとの構えと打ち終わりのモデルに差し替える */
	void UpdatePose();
	/** @brief 緩急つきの技で使う腕の形 */
	enum class TempoPose
	{
		Base,   // 普段
		Windup, // 技ごとの構え
		Strike, // 打ち終わり
		Down,   // 腕を投げ出して崩れた
		Brace,  // 手をついて起きる
	};
	/** @brief 緩急つきの技の体の形。毎フレーム、状態と時間から作る */
	struct TempoShape
	{
		// 普段の体に掛ける大きさ
		KCE::Vector3 ratio = { 1.0f, 1.0f, 1.0f };
		// 浮く高さ（m）
		float lift = 0.0f;
		// 体の傾き（ラジアン。正で前のめり）
		float lean = 0.0f;
		// 横の傾きと、体のひねり（ラジアン）
		float roll = 0.0f;
		float twist = 0.0f;
		TempoPose pose = TempoPose::Base;
	};
	/** @brief 今の技の緩急の強さ（0〜1）。技の外と、弾かれた後は 0 */
	float GetAttackTempo() const;
	/** @brief 緩急つきの形を作る。GetAttackTempo が 0 より大きいときだけ呼ぶ */
	TempoShape MakeTempoShape() const;
	/** @brief 崩れの形。のけぞる → 膝をつく → もがく → 手をついて起きる */
	TempoShape MakeCollapseShape() const;
	TempoShape MakeRushShape(float progress) const;
	TempoShape MakeSlamShape(float progress, float release) const;
	TempoShape MakeComboShape(const BossAttackDef& def, float progress, float release) const;
	TempoShape MakeWaveShape(float progress, float release) const;
	/** @brief 構えの形への入り具合（0〜1）。予兆の前半で決まる */
	float GetWindupAmount() const;
	float TelegraphProgress() const;
	float Rand01();

	const BossTuning* tuning_ = nullptr;
	const BossAttackTable* table_ = nullptr;

	// 本体。所有は GameObjectManager。シーンの間は生きている（枠を使い回すので Destroy しない）
	KCE::GameObject* object_ = nullptr;
	// 物理。所有は object_
	KCE::GameObjectComponent::PhysicsComponent* physics_ = nullptr;
	std::array<Part, kPartCount> parts_{};
	// 口の奥と目の光。所有は GameObjectManager（本体の子。寿命は本体と同じ）
	KCE::GameObject* maw_ = nullptr;
	// 縛られたときだけ見える核。所有は GameObjectManager（本体の子。寿命は本体と同じ）
	KCE::GameObject* core_ = nullptr;
	std::array<Wave, kMaxWaves> waves_{};

	State state_ = State::Inactive;
	// 今の状態に入ってからの経過秒（敵の時計。Down・Bound・Broken・PhaseShift 以外はフェーズ2の倍率つき）
	float timer_ = 0.0f;
	int hp_ = 0;
	float stagger_ = 0.0f;
	float sinceStaggerGain_ = 0.0f;
	bool phase2_ = false;
	// フェーズ移行を済ませたか（一度きり）
	bool phaseShiftDone_ = false;
	KCE::Vector3 facing_ = { 0.0f, 0.0f, 1.0f };
	KCE::Vector3 playerPosition_ = { 0.0f, 0.0f, 0.0f };

	// 崩れ終わったら（もがく所まで見せたら）フェーズ移行へ入る
	bool shiftQueued_ = false;
	// 崩れた姿勢から移行へ入ったか（沈んだ体を起こしてつなぐ）
	bool shiftFromCollapse_ = false;

	// つなぎ技。次に出す技（無ければ -1）、2つ目を出している最中か、1つ目を返せたか
	int chainNext_ = -1;
	bool chaining_ = false;
	bool chainFirstReturned_ = false;

	// 滑り（パリィ・大崩れ・跳び退き）。時間は敵の時計
	KCE::Vector3 slideDirection_ = { 0.0f, 0.0f, 0.0f };
	float slideDistance_ = 0.0f;
	float slideSec_ = 0.0f;
	float slideTimer_ = 0.0f;
	// 跳び退いている最中か、この待ちの間にもう跳んだか
	bool backstepping_ = false;
	bool backstepped_ = false;
	// 体の中心が行ける端（m）。Update で受け取る
	float limit_ = 0.0f;
	// 次に出すつもりの技と、技ごとの「出していない回数」
	size_t plannedAttack_ = 0;
	std::array<int, BossAttackTable::kMaxAttacks> unusedTurns_{};
	// 歩幅の位相（ラジアン）
	float walkPhase_ = 0.0f;
	// 床に落ちた回数と強さ、それからの秒
	unsigned int landCount_ = 0;
	float landPower_ = 0.0f;
	float sinceLand_ = 1000.0f;
	bool collapseLanded_ = false;

	// 今の予兆の長さ（秒）。つなぎ技だけ表より長くなる
	float telegraphSec_ = 1.0f;
	// 判定の区間が終わったときの経過秒（波は届くまで延びる）
	float attackEndSec_ = 0.0f;

	// 今の攻撃（表の行の番号）と、直前の攻撃
	int currentAttack_ = -1;
	int lastAttack_ = -1;
	// 歩きの今の速度。重さを付けるために、狙いの速度へ遅れて近づける
	KCE::Vector3 moveVelocity_ = { 0.0f, 0.0f, 0.0f };
	int forcedAttack_ = -1;
	// 打撃ごとの記録。passed = 時間が過ぎた、negated = 避けられた・パリィされた
	std::array<bool, kMaxStrikes> strikePassed_{};
	// プレイヤーへの水平のずれ（Update で毎フレーム取り直す）
	KCE::Vector3 toPlayer_ = { 0.0f, 0.0f, 0.0f };
	std::array<bool, kMaxStrikes> strikeNegated_{};
	// 直近の打撃からの秒（見た目のパルス用）
	float sinceStrike_ = 1000.0f;
	// 突進を始めた位置
	KCE::Vector3 rushStart_ = { 0.0f, 0.0f, 0.0f };
	// 隙が、パリィで崩された長いものか
	bool parryBroken_ = false;
	float recoverSec_ = 0.0f;
	// Idle の待ち（秒）と、横歩きの向き（+1 / -1）
	float idleWaitSec_ = 1.0f;
	float strafeSign_ = 1.0f;

	// 見た目のずれ・ちらつき用の時計（敵の時計の秒）と、乱数の種
	float glitchClock_ = 0.0f;
	// 斬られたときの傾き
	EnemyMotion::Recoil recoil_;
	unsigned int seed_ = 12345u;

	std::array<PlayerHit, kMaxPendingHits> pendingHits_{};
	size_t pendingHitCount_ = 0;
	bool pendingPhaseShift_ = false;
	bool pendingDown_ = false;
	bool pendingCoreBreak_ = false;
	// 核の残り
	int coreHp_ = 0;
};
