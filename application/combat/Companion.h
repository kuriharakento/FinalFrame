#pragma once
#include <array>
#include <cstddef>

#include "CompanionBody.h"
#include "CompanionTuning.h"
#include "math/Vector3.h"

namespace KCE
{
class GameObject;
class GameObjectManager;
class ParticleEffect;
} // namespace KCE

/**
 * @brief お供の状態。
 */
enum class CompanionState
{
	Follow, // 主人公のそばに浮いて付いてくる。戦闘中は画面の外側にいる
	Guard,  // 主人公の前に出て、一緒に構える
	Brace,  // パリィ成立の直後。受け止めて溜める（このあと反撃へ飛ぶ）
	Dash,   // 敵（または前方）へ飛んでいる
	Strike, // 攻撃した直後。その場で光って止まる
	Return, // 主人公のそばへ戻る
	Bind,   // ボスを縛って、口をこじ開けている
	Union,  // 自機との合体攻撃。場所と大きさはシーンが決める
};

/**
 * @brief お供の攻撃の種類。ダメージの当て方と演出が変わる。
 */
enum class CompanionStrikeKind
{
	Counter, // パリィ・ジャスト回避からの連携の反撃（1体に1撃）
	Assist,  // 支援スキル（範囲の衝撃波）
	Bolt,    // ときどき撃つ光の弾
	Bind,    // ボスに取り付いた。ダメージは無い
};

/**
 * @brief お供が「ここで攻撃した」と出す知らせ。ダメージはシーンが当てる（敵を持っているのはシーンなので）。
 */
struct CompanionStrike
{
	CompanionStrikeKind kind = CompanionStrikeKind::Counter;
	// 攻撃の中心
	KCE::Vector3 center = { 0.0f, 0.0f, 0.0f };
	// 当たり範囲の半径（m）
	float radius = 0.0f;
	int damage = 0;
	// 飛んできた向き（水平の単位ベクトル）。敵への向きが取れないときの代わり
	KCE::Vector3 direction = { 0.0f, 0.0f, 1.0f };
};

/**
 * @brief お供が毎フレーム受け取る、まわりの状況。
 */
struct CompanionContext
{
	KCE::Vector3 playerPosition = { 0.0f, 0.0f, 0.0f };
	// 主人公の向き（Y 回転、ラジアン）
	float playerYaw = 0.0f;
	// 主人公がパリィの構え中か
	bool guarding = false;
	// 最寄りの敵がいるか。いるなら enemyPosition がその位置
	bool hasEnemy = false;
	KCE::Vector3 enemyPosition = { 0.0f, 0.0f, 0.0f };
	// カメラの向き（Y 回転、ラジアン）。hasView が false なら戦闘用の位置は使わない
	bool hasView = false;
	float viewYaw = 0.0f;
	// ボス戦か。支援を呼べる条件が、時間から成功の回数に変わる
	bool bossFight = false;
	// ボスを今縛れるか・もう縛っているか・縛りの残り秒
	bool bossCanBind = false;
	bool bossBound = false;
	// 縛りを待たせるか（パリィの演出か、ボスの連続攻撃の途中）。待った分は、縛れる時間を減らさない
	bool bindHold = false;
	float bindRemainingSec = 0.0f;
	// ボスの足元の位置と向き（Y 回転、ラジアン）
	KCE::Vector3 bossPosition = { 0.0f, 0.0f, 0.0f };
	float bossYaw = 0.0f;
};

/**
 * @brief お供（光の精霊）。複雑な AI は持たず、「呼ばれたら決まった動きをする」だけの状態機械。
 *
 * - 敵には狙われない・当たり判定を持たない。アリーナの外には出ない
 * - 呼び出しのきっかけは3つ: 構え（Guard）、パリィ成立（OnParrySuccess）、支援の入力（RequestAssist）
 * - ボス戦では、成功を2回ためると呼べる。返した直後に呼ぶとボスを縛る（Bind）。縛りの長さはボスが決める
 * - ダメージは自分では当てない。攻撃の瞬間に CompanionStrike を出すので、シーンが ConsumeStrike で受けて当てる
 * - 動きは Update(dt)（プレイヤーの時計）、クールダウン・見た目の経過・攻撃の後の引き上げは UpdateRealTime（実時間）で進める
 * - 毎フレームの確保なし
 */
class Companion
{
public:
	/**
	 * @brief 見た目のオブジェクトを作って、調整値を決める。
	 * @param manager オブジェクトの所有者。所有しない（シーンの間は生きている）
	 * @param tuning 調整値。所有しない。ArenaScene のメンバ。このクラスより長く生きる前提
	 * @param arenaLimit アリーナの中心からの許容距離（m）。この外へは出ない
	 */
	void Initialize(KCE::GameObjectManager* manager, const CompanionTuning* tuning, float arenaLimit);

	/** @brief シーンの終了時に呼ぶ。保持しているポインタを捨てる（オブジェクトは manager が片付ける） */
	void Finalize();

	/**
	 * @brief 状態を初期化して、主人公のそばに置く。
	 * @param playerPosition 主人公の位置
	 */
	void Reset(const KCE::Vector3& playerPosition);

	/** @brief 演出のために、位置を直接決める。Update の後に呼ぶ */
	void SetPosition(const KCE::Vector3& position);

	/**
	 * @brief 動きを1フレーム進める。
	 * @param dt プレイヤーの時計の経過秒
	 * @param context 主人公と最寄りの敵の状況
	 */
	void Update(float dt, const CompanionContext& context);

	/**
	 * @brief クールダウンと見た目の経過、攻撃の後の引き上げを進める。
	 * @param realDt 実時間の経過秒
	 */
	void UpdateRealTime(float realDt);

	/**
	 * @brief パリィが成立した。受け止めの演出を出して、反撃に入る。
	 * @details 反撃は Follow / Guard のときだけ始まる。演出（光と輪）は毎回出る
	 */
	void OnParrySuccess();

	/**
	 * @brief クリアの演出に入る。主人公の肩の横に並ぶ。Reset まで続く
	 * @param playerPosition 主人公の位置
	 * @param playerYaw 主人公の向き（Y 回転、ラジアン）
	 */
	void StartEnding(const KCE::Vector3& playerPosition, float playerYaw);
	/** @brief 吸い込んだ力の量（0〜1）。強いほど光って、少し昇る */
	void SetEndingGlow(float glow) { endingGlow_ = glow; }

	/** @brief 連続で成功したときに、光って鳴く。何度目かで声が高くなる */
	void Cheer(float semitones);
	/** @brief 体の位置。破片を吸い込む先に使う */
	const KCE::Vector3& GetEndingPosition() const { return position_; }

	/** @brief ジャスト回避が成立した。justDodgeSupport が true なら、短く援護の反撃を入れる */
	void OnJustDodge();

	/**
	 * @brief 支援スキルを呼ぶ。
	 * @details 返した直後にボスを縛るときだけは、反撃の途中でも割り込める。
	 *          縛りを待たせている間の早押しは覚えておいて、縛れるようになったら発動する
	 * @return 発動したら true。まだ呼べないときや、ほかの動きの最中は false（何も消費しない）
	 */
	bool RequestAssist();

	/**
	 * @brief パリィかジャスト回避の成功を1回ためる。ボス戦だけ。
	 * @return これで呼べるようになったら true
	 */
	bool AddCharge();

	/**
	 * @brief Bind の知らせの返事。縛れたら取り付いたまま踏ん張り、縛れなかったら、ためた分を返して戻る。
	 * @param bound ボスを縛れたか
	 */
	void ResolveBind(bool bound);

	/**
	 * @brief 合体攻撃の形にする。何をしていても打ち切る。演出の間は毎フレーム、UpdateRealTime の前に呼ぶ。
	 * @param yaw 向き（Y 回転、ラジアン）
	 * @param scale ふだんを 1 とした大きさ
	 * @param charge 構えの進み（0〜1）。負なら斬っている
	 */
	void PoseUnion(const KCE::Vector3& position, float yaw, float scale, float charge);
	/** @brief 合体攻撃が終わった。喜んで主人公のそばへ戻る */
	void EndUnion();

	/**
	 * @brief 攻撃の知らせを1つ受け取る。1回読んだら消える。
	 * @param outStrike 受け取り先
	 * @return 知らせがあれば true
	 */
	bool ConsumeStrike(CompanionStrike& outStrike);

	/**
	 * @brief 喜ぶ・驚く・宙返りの動きをさせる。見た目だけで、位置や技には影響しない。
	 * @details 演出から好きなときに呼んでよい。技の最中なら、喜びと宙返りは終わってから始まる
	 */
	void PlayEmote(CompanionEmote emote) { body_.PlayEmote(emote); }

	/** @brief クールダウンを即座に終わらせる（デバッグ用） */
	void ResetCooldown() { cooldownRemaining_ = 0.0f; }

	/**
	 * @brief このフレームだけ画面から外す。居場所は変えないので、次の更新で元に戻る。
	 *
	 * - 必殺技の画で、カメラの前をふさがないように使う
	 */
	void HideVisual();

	/** @brief 線の演出（ガードの輪・受け止めの輪・衝撃波）とデバッグ表示を描く */
	void DrawLines() const;

	CompanionState GetState() const { return state_; }
	KCE::Vector3 GetPosition() const { return position_; }
	/** @brief クールダウンの残り秒（実時間）。0 なら使える */
	float GetCooldownRemaining() const { return cooldownRemaining_; }
	/** @brief クールダウンの残り（0〜1。1 が使った直後） */
	float GetCooldownRatio() const;
	/** @brief 成功の回数でためる場面か（ボス戦） */
	bool UsesCharge() const { return lastContext_.bossFight; }
	int GetCharge() const { return charge_; }
	int GetChargeMax() const { return tuning_ ? tuning_->assistChargeMax : 0; }
	/** @brief 今呼べば、ボスを縛れるか */
	bool IsBindReady() const;
	/** @brief 待たせているだけで、もうすぐ縛れるか。この間に呼ぶと、縛れるようになった瞬間に飛ぶ */
	bool IsBindWaiting() const;
	/** @brief 縛れる時間の残り（秒。実時間）。縛れなければ 0 */
	float GetBindWindowRemaining() const;
	/** @brief 支援を発動した回数。音を鳴らすきっかけに使う */
	int GetAssistCount() const { return assistCount_; }

private:
	/** @brief 呼び出しを受けられる状態か（Follow か Guard） */
	bool IsIdleState() const { return state_ == CompanionState::Follow || state_ == CompanionState::Guard; }

	/** @brief 反撃の溜めに入る（Brace）。直前に目標を決める */
	void BeginBrace();
	/** @brief 敵（または前方）へ飛び始める */
	void BeginDash(CompanionStrikeKind kind, const CompanionContext& context);
	/** @brief 攻撃の知らせを出して、Strike に入る */
	void EmitStrike(const CompanionContext& context);

	/**
	 * @brief 攻撃の後の光（Strike）と戻り（Return）を進める。
	 * @details 実時間で進める。ボスの見せ場のスローに入っても、顔の前に残らない
	 */
	void UpdateRetreat(float realDt);

	/** @brief 縛りの間の動き。限界が近いと鳴く。ボスが解けたら弾けて戻る */
	void UpdateBind(float dt, const CompanionContext& context);
	/** @brief 縛るときに取り付く場所（ボスの上あごの前） */
	static KCE::Vector3 ComputeBindTarget(const CompanionContext& context);
	/** @brief ボスの腕の位置。side は 1 か -1 */
	static KCE::Vector3 ComputeBindArm(const CompanionContext& context, float side);
	/** @brief 縛りの輪を腕に合わせる。縛っていなければ隠す */
	void UpdateBindRings();

	/** @brief 位置を目標へ、指数でなめらかに近づける */
	void SmoothTo(const KCE::Vector3& target, float sharpness, float dt);
	/** @brief 位置を目標へ、一定の速さで近づける。着いたら true */
	bool MoveTowards(const KCE::Vector3& target, float speed, float dt);
	/** @brief アリーナの外に出ないように位置を収める */
	void ClampToArena();

	/** @brief クリアの演出の間の位置 */
	KCE::Vector3 ComputeEndingTarget(const CompanionContext& context) const;

	/** @brief 戦闘中か（敵がいて、カメラの向きが分かる）。倒した直後は、撃破の演出が終わるまで続ける */
	bool IsCombat(const CompanionContext& context) const { return (context.hasEnemy || combatHoldSec_ > 0.0f) && context.hasView; }
	/** @brief 戦闘中に左右どちらへ出るかを決めて、なめらかに寄せる */
	void UpdateCombatSide(float dt, const CompanionContext& context);
	/** @brief 戦闘中の待機位置。カメラから見て、狙っている敵の反対側 */
	KCE::Vector3 ComputeCombatTarget(const CompanionContext& context) const;

	/** @brief 主人公の斜め後ろの、浮いている位置（揺れを含む）。戦闘中は ComputeCombatTarget */
	KCE::Vector3 ComputeFollowTarget(const CompanionContext& context) const;
	/** @brief 魔法陣の中心。主人公の前で、床に沈まない高さ */
	KCE::Vector3 ComputeGuardCenter(const CompanionContext& context) const;
	/** @brief 構え中の体の位置。戦闘中は、カメラから見て自機の脇 */
	KCE::Vector3 ComputeGuardTarget(const CompanionContext& context) const;

	/** @brief 光の弾を撃つ・飛ばす・当てる */
	void UpdateBolt(float dt, const CompanionContext& context);

	/** @brief まとう光を付いてこさせる。戦闘に入ったら弱いほうに替える */
	void UpdateAura();

	/** @brief もうすぐ光の弾を撃つなら、溜めの進み（0〜1）。撃たないなら 0 */
	float GetBoltCharge() const;
	/** @brief 状態から、体の動作を選ぶ */
	CompanionMotion SelectMotion() const;

	/**
	 * @brief 見た目（位置・色・大きさ・体の形）をオブジェクトに反映する
	 * @param realDt 体の形を進める実時間の秒
	 */
	void ApplyVisual(float realDt);

	// 体。部品に分かれていて、形はここが決める
	CompanionBody body_;
	// 足元を回る輪。所有は GameObjectManager。シーンの間は生きている（Finalize で捨てる）
	KCE::GameObject* halo_ = nullptr;
	// ボスの両腕を縛る輪。所有は GameObjectManager。シーンの間は生きている（Finalize で捨てる）
	std::array<KCE::GameObject*, 2> bindRings_{};
	// 輪の回転（ラジアン。2π で巻き戻す）
	float haloAngle_ = 0.0f;
	// 調整値。所有しない（ArenaScene のメンバ）
	const CompanionTuning* tuning_ = nullptr;
	// アリーナの中心からの許容距離（m）
	float arenaLimit_ = 0.0f;

	CompanionState state_ = CompanionState::Follow;
	KCE::Vector3 position_ = { 0.0f, 0.0f, 0.0f };
	// 揺れの位相（ラジアン。2π で巻き戻す）
	float bobPhase_ = 0.0f;
	// 直近の主人公の向き（輪を向ける・デバッグ表示用）
	float facingYaw_ = 0.0f;
	// 直近の状況（呼び出しを受けた時点で、敵や主人公がどこにいるかを見るため）
	CompanionContext lastContext_;
	// 直近の follow / 構えの目標位置（デバッグ表示用）
	KCE::Vector3 lastFollowTarget_ = { 0.0f, 0.0f, 0.0f };

	// 戦闘中に出る側（1 で画面の右、-1 で左）と、そこへなめらかに寄せた値
	float combatSide_ = 1.0f;
	float combatSideBlend_ = 1.0f;
	// 敵がいなくなってから、戦闘用の位置に残る秒
	float combatHoldSec_ = 0.0f;
	// 反対側へ移りたい状態が続いた秒
	float sideWaitSec_ = 0.0f;
	// 光の粒の強さと体の明るさ（1 でふだんどおり。戦闘中は combatLightScale / combatBodyScale へ寄る）
	float lightScale_ = 1.0f;
	float bodyScale_ = 1.0f;

	// クリアの演出の間か。吸い込んだ力の量（0〜1）
	bool ending_ = false;
	float endingGlow_ = 0.0f;

	// 構えが終わったあと、前に残る残り秒（プレイヤーの時計）
	float guardHoldRemaining_ = 0.0f;
	// Brace の残り秒（プレイヤーの時計）と、反撃の種類・ダメージ
	float braceRemaining_ = 0.0f;
	CompanionStrikeKind pendingKind_ = CompanionStrikeKind::Counter;
	int pendingDamage_ = 0;
	// Dash の目標。敵が見えている間は更新し続ける。見えなければ最後の位置へ飛ぶ
	KCE::Vector3 dashTarget_ = { 0.0f, 0.0f, 0.0f };
	// Dash の攻撃の種類とダメージ
	CompanionStrikeKind dashKind_ = CompanionStrikeKind::Counter;
	int dashDamage_ = 0;
	// 飛び出した向き（水平の単位ベクトル）
	KCE::Vector3 dashDirection_ = { 0.0f, 0.0f, 1.0f };
	// ボス戦でためた成功の回数と、最後に成功してからの秒（実時間）
	int charge_ = 0;
	float sinceDefend_ = 1000.0f;
	// 縛りを待たせている間に、早押しされたか
	bool bindQueued_ = false;
	// たまっている間の輝き（0〜1）
	float chargeGlow_ = 0.0f;
	int assistCount_ = 0;
	// 縛ってからの秒（実時間）と、限界の合図をもう出したか
	float bindSec_ = 0.0f;
	bool bindWarned_ = false;
	// 合体攻撃の間の、向き・大きさの倍率・構えの進み
	float unionYaw_ = 0.0f;
	float unionScale_ = 1.0f;
	float unionCharge_ = 0.0f;
	// Strike で止まっている残り秒（実時間）
	float strikeRemaining_ = 0.0f;

	// 光の弾。撃つまでの残り秒、飛んでいるか、位置
	float boltWait_ = 0.0f;
	bool boltFlying_ = false;
	KCE::Vector3 boltPosition_ = { 0.0f, 0.0f, 0.0f };
	// まとう光と、光の弾。所有は ParticleManager。Finalize で手放すまで生きている
	KCE::ParticleEffect* aura_ = nullptr;
	KCE::ParticleEffect* bolt_ = nullptr;
	// aura_ が戦闘用の弱い光か
	bool auraCombat_ = false;

	// 攻撃の知らせ（1フレームに1つ）
	bool hasStrike_ = false;
	CompanionStrike strike_;

	// --- 実時間で進めるもの ---
	float cooldownRemaining_ = 0.0f;
	// 受け止めの光・輪の経過（大きいと終わり）
	float sinceReact_ = 1000.0f;
	// 連続成功で光ってからの秒（実時間）
	float sinceCheer_ = 1000.0f;
	// 受け止めの輪の中心
	KCE::Vector3 reactCenter_ = { 0.0f, 0.0f, 0.0f };
	// 支援がまた使えるようになった合図の光の経過
	float sinceReady_ = 1000.0f;
	// 衝撃波の輪の経過と中心・半径
	float sinceShock_ = 1000.0f;
	KCE::Vector3 shockCenter_ = { 0.0f, 0.0f, 0.0f };
	float shockRadius_ = 0.0f;
	// 攻撃の光の経過
	float sinceStrike_ = 1000.0f;
};
