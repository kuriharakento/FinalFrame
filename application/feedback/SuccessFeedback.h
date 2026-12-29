#pragma once
#include <array>
#include <cstddef>

#include "combat/EnemyMotion.h"
#include "feedback/SuccessLook.h"
#include "math/Vector3.h"
#include "math/Vector4.h"
#include "scene/play/arena/ArenaTuning.h"

class BossEncounter;
class NoiseSoldierField;
class PlayerModel;
class RushEnemyField;
class ShooterEnemyField;

namespace KCE
{
class Camera;
class GameObject;
class GameObjectManager;
} // namespace KCE

/**
 * @brief パリィと回避に成功した瞬間の調整値。JSON は Resources/json/arena/success_feedback.json。
 *
 * - 秒はどれも実時間。敵の戻りの秒だけは敵の時計（スロー中はゆっくり戻る）
 * - 予告 < 成功 < 反撃 < 必殺技 の順に派手にする。必殺技を越えないように
 */
class SuccessFeedbackTuning : public ArenaTuningBase
{
public:
	SuccessFeedbackTuning();

	// ---- 止め（秒） ----
	float earlyStopSec = 0.06f;
	float justStopSec = 0.08f;
	float perfectStopSec = 0.12f;
	float counterStopSec = 0.15f;
	// 続けて成功したとみなす間隔と、2回目からの止めに掛ける割合
	float chainSec = 1.2f;
	float chainStopScale = 0.45f;
	// この秒の間に、次の弾ける攻撃が来るなら連続の途中。短い演出で済ませて、最後の1発で全部出す
	float chainFollowSec = 0.9f;
	// 成功してから、残っている予告の光を出さない秒
	float cueHideSec = 0.3f;
	// 音の「止め」。BGM を下げる割合と秒
	float duckVolume = 0.25f;
	float duckSec = 0.35f;

	// ---- 連続成功 ----
	// この秒の間に次を成功させれば、連続として数える
	float streakSec = 8.0f;
	// 1回ごとに上がる音の高さ（半音）。上がるのは3回目まで
	float streakSemitones = 2.0f;

	// ---- 世界の色 ----
	float perfectDark = 0.9f;
	float perfectDarkHoldSec = 0.5f;
	float perfectDarkOutSec = 0.35f;
	float popSec = 0.28f;

	// ---- パリィ。暗転 → 魔法陣と光の輪と結晶 ----
	// 完璧なパリィで、世界が落ちて輪郭だけが光る秒と、その間に当たった点へ寄る割合
	float nightSec = 0.095f;
	float nightZoom = 1.0f;
	// 完璧を 1 とした大きさ。連続の途中と、早め
	float chainSize = 0.42f;
	float earlySize = 0.2f;
	// 相手が小さい時のパリィの大きさ（ボスを 1）と、その体の半径（m）。間の相手は半径でつなぐ
	float parrySmallScale = 0.32f;
	float parrySmallRadius = 0.7f;
	// 足元の魔法陣の半径（m）と、消えるまでの秒
	float circleRadius = 10.5f;
	float circleSec = 0.95f;
	// ザコを弾いた時の、足元の魔法陣の半径（m）
	float smallCircleReach = 1.4f;
	// 飛び散る結晶の数
	int crystals = 150;
	// 体の輪郭が、はじけた後に残る秒
	float outlineSec = 0.42f;
	// 反撃まで敵の体に残る、魔法陣の跡の濃さ
	float bodyMark = 0.8f;
	// 画面の端だけの色ずれ
	float edgeChroma = 0.03f;
	float edgeChromaSec = 0.16f;

	// ---- ジャスト回避のゲートとサイバー空間 ----
	// 続けて成功したとき（chainSec）、ゲートと割れの秒に掛ける割合
	float chainWorldScale = 0.55f;
	// ゲートが足元から世界の端まで開く秒と、開ききる半径（m）
	float gateSec = 0.15f;
	float gateReach = 160.0f;
	// 自機を通り抜けて昇る輪。秒、半径と昇る高さ（m）、明るさ
	float gateRingSec = 0.3f;
	float gateRingRadius = 1.15f;
	float gateRingHeight = 2.6f;
	float gateRingGlow = 1.0f;
	// サイバー空間の濃さと、斬らずに時間が切れたときに戻る秒
	float cyberStrength = 1.0f;
	float cyberOutSec = 0.4f;
	// お供の縛りや第2形態に入ったとき、急いで元の色へ戻る秒
	float cyberQuitSec = 0.12f;
	// 別世界の間に、敵の攻撃の跡（輪・ひび・破片）を早送りで消す秒
	float cyberHushSec = 0.12f;
	// 床の格子の升（m）と明るさ、敵の縁取りの明るさ
	float cyberGridCell = 1.5f;
	float cyberGridGlow = 1.0f;
	float cyberOutline = 1.0f;
	// 斬る前の溜め。画面の端を暗くする濃さと、画面が寄る割合
	float cyberVignette = 0.6f;
	float cyberZoom = 0.07f;

	// ---- 世界を斬る（反撃の1発目） ----
	// 線が端から端まで走る秒、割れ始めるまでの秒、割れたまま見せる秒、画面の外へ開ききる秒
	float cutSweepSec = 0.05f;
	float cutLeadSec = 0.07f;
	float cutHoldSec = 0.14f;
	float cutOpenSec = 0.25f;
	// 斬った瞬間に、当たった所から広がる白い光の濃さと秒
	float cutFlash = 0.35f;
	float cutFlashSec = 0.07f;
	// 斬った瞬間に画面が寄る割合と、すき間から見える元の世界を明るくする割合
	float cutZoom = 0.05f;
	float cutReveal = 0.3f;
	// 見せている間のすき間と、横のずれ（画面の高さが 1）
	float cutGap = 0.075f;
	float cutSlide = 0.07f;
	// 線の傾きと、開きながら回る角度（度）
	float cutTiltDegrees = 7.0f;
	float cutTurnDegrees = 9.0f;
	float cutGlow = 1.0f;
	// お供の縛りで割れるとき。反撃の割れに掛ける秒の割合と、止める秒（縛りの残りは減らない）
	float bindCutScale = 0.75f;
	float bindCutStopSec = 0.08f;
	int bindCutShards = 24;

	// ---- 反撃の1発目 ----
	float slashLength = 3.6f;
	float slashWidth = 0.42f;
	float slashSec = 0.26f;
	int counterShards = 20;
	float counterRecoilScale = 2.6f;
	float counterShakeScale = 1.5f;

	// ---- ジャスト回避の残像 ----
	// 残像を見せてから、敵の攻撃が砕くまで
	float afterimageSec = 0.24f;
	int afterimageShards = 20;

	// ---- カメラ。どれも 0.5 秒以内に戻す ----
	float cameraReturnSec = 0.48f;
	float perfectPush = 0.2f;
	float perfectKickDegrees = 4.5f;
	float perfectRollDegrees = 3.5f;
	float justSide = 1.9f;
	float justDrop = 2.6f;
	float justPush = 0.24f;
	float counterFlowDegrees = 4.0f;
	float counterPush = 0.1f;

	// ---- 敵の崩れ方。角度（度）・ひねり（度）・保つ秒・戻る秒 ----
	float deflectDegrees = 25.0f;
	float deflectTwistDegrees = 48.0f;
	float deflectHoldSec = 0.05f;
	float deflectReturnSec = 0.4f;
	float blowDegrees = 46.0f;
	float blowTwistDegrees = 24.0f;
	float blowHoldSec = 0.45f;
	float blowReturnSec = 0.75f;
	float blowLift = 0.45f;
	// 雑魚の吹き飛び。距離（m）・宙にいる秒・高さ（m）・後ろへ回る数・倒れている秒
	float launchMeters = 4.8f;
	float launchAirSec = 0.46f;
	float launchHeight = 1.5f;
	float launchFlips = 1.0f;
	float launchDownSec = 0.4f;
	float whiffDegrees = 40.0f;
	float whiffTwistDegrees = 16.0f;
	float whiffHoldSec = 0.18f;
	float whiffReturnSec = 0.6f;
	// 世界ごと斬られたとき。見た目だけで、隙の長さは変えない
	float cutBlowDegrees = 58.0f;
	float cutBlowTwistDegrees = 42.0f;
	float cutBlowHoldSec = 0.16f;
	float cutBlowReturnSec = 0.6f;
	float cutBlowLift = 0.7f;
};

/**
 * @brief パリィと回避に成功した瞬間の演出。アリーナとチュートリアルで同じ物を使う。
 *
 * - 持つもの: 世界の色と魔法陣（SuccessLook へ渡す）、カメラの上乗せ、砕ける残像と破片、止めの長さ、連続の数
 * - 敵の時計の倍率には触らない。止めは TimeManager に任せるので、途中で消しても時間は戻る
 * - カメラは追従が決めた後に足すだけなので、Reset すれば次のフレームで元に戻る
 * - 毎フレームの確保はしない。メインスレッドからだけ使う
 */
class SuccessFeedback
{
public:
	/** @brief 相手の敵。弾を弾いたときなど、体が無ければ object は nullptr */
	struct Target
	{
		// 所有しない。GameObjectManager が持つ使い回しの枠で、シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 position{};
		float radius = 1.0f;
	};

	/** @brief 敵の崩れ方の種類 */
	enum class Break
	{
		Deflect, // 早めのパリィ。腕が弾かれる
		Blow,    // 完璧なパリィ。腕ごと大きくのけぞる
		Launch,  // 完璧なパリィを受けた雑魚。宙を回って吹き飛ぶ
		Whiff,   // ジャスト回避。空振りで前へつんのめる
		Cut,     // 世界ごと斬られた。いちばん大きくのけぞる
	};

	/**
	 * @brief 破片の枠を作って、調整値を読む。
	 * @param manager GameObject の管理元
	 * @param model 残像に使う自機の見た目。所有しない（シーンのメンバ）
	 */
	void Initialize(KCE::GameObjectManager* manager, PlayerModel* model);
	/** @brief 全部戻して参照を手放す（シーンの終了時） */
	void Finalize();
	/** @brief 今すぐ全部消す。必殺技・ボスの見せ場・結果画面に入るときに呼ぶ */
	void Reset();

	/** @brief 刃が当たった点。敵の体の手前の面で、胸の高さ */
	static KCE::Vector3 GetContactPoint(const Target& target, const KCE::Vector3& direction);

	/** @brief 敵に渡す崩れ方を作る。direction は倒れる向き（ワールド） */
	EnemyMotion::Reaction MakeBreak(Break kind, const KCE::Vector3& direction) const;

	/**
	 * @brief パリィ成立。
	 * @param target 弾いた相手
	 * @param contact 刃が当たった点
	 * @param direction 自機から敵への向き
	 * @param playerFeet 自機の足元。床の魔法陣はここに開く
	 * @param finale 連続攻撃の途中なら false。短い演出だけにする
	 * @return 自機と敵を止める秒
	 */
	float PlayParry(const Target& target, const KCE::Vector3& contact, const KCE::Vector3& direction, bool perfect, const KCE::Vector3& playerFeet, bool finale = true);

	/**
	 * @brief お供の縛りが決まった。サイバー空間にいたら、お供の力で世界を割って元の色へ戻す。
	 *
	 * 反撃がもう割っていたら何もしない。外にいるときも何もしない。
	 * @param core ボスの核。割れる線はここを通る
	 * @param axis 割れる向き（ワールド）
	 */
	void PlayBindCut(const KCE::Vector3& core, const KCE::Vector3& axis);

	/**
	 * @brief ジャスト回避の成立。自機と敵の時計を止める所までやる。
	 * @param from 避ける前にいた位置
	 * @param fromYaw 避ける前の向き（ラジアン）
	 */
	void PlayJustDodge(const Target& target, const KCE::Vector3& from, float fromYaw);

	/** @brief 次に当てる攻撃で、敵の傾きに掛ける倍率（反撃の1発目だけ大きい） */
	float GetRecoilScale() const { return counterReady_ ? tuning_.counterRecoilScale : 1.0f; }
	/** @brief 次に当てる攻撃が、反撃の1発目か */
	bool IsCounterReady() const { return counterReady_; }

	/**
	 * @brief 反撃の1発目。成功のごほうびをここで回収する。
	 * @return 自機と敵を止める秒
	 */
	float PlayCounter(const Target& target, const KCE::Vector3& contact, const KCE::Vector3& slashDirection);

	/** @brief 今の反撃が世界を斬ったか。当てた敵を大きくのけぞらせる合図で、1回読んだら消える */
	bool ConsumeWorldCut()
	{
		const bool value = cutHit_;
		cutHit_ = false;
		return value;
	}
	/** @brief 敵の攻撃の跡を消しきる秒。別世界の外では 0（消さない） */
	float GetHushSec() const { return cyberActive_ || cutAge_ >= 0.0f ? tuning_.cyberHushSec : 0.0f; }

	/** @brief 連続で成功しているか（2回目から） */
	bool IsStreak() const { return streak_ > 1; }
	/** @brief 攻撃を受けた。連続の数を戻して、サイバー空間からも静かに出す */
	void BreakStreak()
	{
		streak_ = 0;
		cyberActive_ = false;
	}
	/** @brief サイバー空間を割らずに急いで閉じる。連続の数は残す。縛りやカットシーンに入るときに呼ぶ */
	void QuitCyber()
	{
		quit_ = quit_ || cyberActive_;
		cyberActive_ = false;
	}

	/**
	 * @brief サイバー空間で縁取る敵を集める。Update の前に毎フレーム呼ぶ。
	 *
	 * ボスが縛られたか、見せ場（第2形態・撃破）に入っていたら、サイバー空間を割らずに急いで閉じる。
	 * @param shooters いないシーンでは nullptr
	 * @param boss いないシーンでは nullptr
	 */
	void MarkEnemies(const NoiseSoldierField& soldiers, const RushEnemyField& rushers, const ShooterEnemyField* shooters, const BossEncounter* boss);
	/** @brief サイバー空間でも色を残すお供の位置。いるシーンだけ、Update の前に呼ぶ */
	void MarkCompanion(const KCE::Vector3& position);

	/**
	 * @brief 1フレーム進める。
	 * @param realDt 実時間の経過秒
	 * @param playerFeet 自機の足元
	 * @param slow01 ジャスト回避のスローの効き（1 で効ききり、0 で元の速さ）
	 * @param counterActive 反撃の窓が開いているか
	 */
	void Update(float realDt, const KCE::Vector3& playerFeet, float slow01, bool counterActive);

	/** @brief 追従カメラが決めた後に上乗せする。毎フレーム1回 */
	void ApplyCamera(KCE::Camera* camera) const;

	/** @brief 予告の光を隠す間か */
	bool HidesCues() const { return sinceSuccess_ < tuning_.cueHideSec; }
	/** @brief 完璧なパリィの大きい演出（暗転・魔法陣・結晶）を、まだ見せている途中か。すぐ反撃しても、結晶が散るまでは途中とみなす */
	bool IsParryShowing() const { return parryPerfect_ && parryFinale_ && sinceSuccess_ < tuning_.nightSec + tuning_.circleSec; }
	/** @brief 今の成功の音を、どれだけ高くするか（半音） */
	float GetSemitones() const;

	SuccessFeedbackTuning& GetTuning() { return tuning_; }
	const SuccessFeedbackTuning& GetTuning() const { return tuning_; }

private:
	enum class Shot
	{
		None,
		Perfect,
		Just,
		Counter,
	};
	struct Shard
	{
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 velocity{};
		KCE::Vector3 spin{};
		KCE::Vector3 rotation{};
		KCE::Vector3 scale{};
		float life = 0.0f;
		float lifeMax = 0.0f;
	};
	static constexpr size_t kMaxShards = 60;

	/** @brief 成功した共通の処理。止めの短縮と連続の数を決めて、止める秒を返す */
	float BeginSuccess(float stopSec);
	void StartShot(Shot shot, const KCE::Vector3& focus, const KCE::Vector3& direction);
	/** @brief 色の違う破片を散らす。toward へ寄せて飛ばす */
	void SpawnShards(const KCE::Vector3& center, const KCE::Vector3& spread, const KCE::Vector3& toward, int count, const KCE::Vector4& color, const KCE::Vector4& accent);
	void UpdateShards(float realDt);
	/** @brief パリィの暗転・魔法陣・結晶を進める */
	void UpdateParry(bool counterActive, SuccessLook::Look& look);
	void UpdateLook(float realDt, const KCE::Vector3& playerFeet, float slow01, bool counterActive);
	/** @brief ゲート・サイバー空間・世界の割れを進める */
	void UpdateWorld(float realDt, float slow01, SuccessLook::Look& look);
	void MarkBody(const KCE::GameObject* object, const KCE::Vector3& position, float radius);
	void SetDuck(bool duck);

	SuccessFeedbackTuning tuning_;
	// 残像を出す先。所有しない（シーンのメンバで、このクラスと同じだけ生きる）
	PlayerModel* model_ = nullptr;
	std::array<Shard, kMaxShards> shards_{};
	size_t nextShard_ = 0;
	unsigned int seed_ = 1;

	float sinceSuccess_ = 1000.0f;
	int streak_ = 0;
	bool counterReady_ = false;
	bool ducked_ = false;

	// 成功した相手と、相手から見た当たった点
	Target target_;
	KCE::Vector3 contactOffset_{};
	KCE::Vector3 contact_{};
	// それぞれの演出が始まってからの秒。大きい値なら終わっている
	float parryAge_ = 1000.0f;
	bool parryPerfect_ = false;
	// 全部の演出を出すか。連続の途中なら false
	bool parryFinale_ = true;
	// はじける中心と、弾いた時の自機の足元。敵や自機が動いても、ここに残る
	KCE::Vector3 burst_{};
	KCE::Vector3 parryFeet_{};
	// 敵の体に残る跡の向きを、毎回変える
	float parrySeed_ = 0.0f;
	// 弾いた相手の大きさと重さで決まる、パリィの大きさ
	float parryScale_ = 1.0f;
	// 弾いた相手が大きいか
	bool parryGrand_ = true;
	// 直前に描いたカメラの位置。目の前の破片を縮めるのに使う
	mutable KCE::Vector3 eye_{};
	// 自機の周りを空ける度合いと、その中心
	float guard_ = 0.0f;
	// 世界を斬っている間の、自機を浮かせる度合い。割れが開くのに合わせて引く
	float cutGuard_ = 1.0f;
	KCE::Vector3 guardFeet_{};
	// 結晶をまだ飛ばしていないか。暗転が終わってから飛ばす
	bool crystalsPending_ = false;
	float slashAge_ = 1000.0f;
	KCE::Vector3 slashDirection_ = { 1.0f, 0.0f, 0.0f };
	// 敵の体に魔法陣の跡が残っているか
	bool marked_ = false;
	// サイバー空間にいるか。ジャスト回避から、反撃の1発目か窓の終わりか被弾まで
	bool cyberActive_ = false;
	float cyber_ = 0.0f;
	// 急いで閉じている途中か
	bool quit_ = false;
	// 反撃が世界を斬った合図
	bool cutHit_ = false;
	// ゲートを開く前の濃さ。続けて成功したら、もう中にいる
	float cyberBefore_ = 0.0f;
	float cyberTime_ = 0.0f;
	float gateAge_ = 1000.0f;
	float gateScale_ = 1.0f;
	// 世界を斬ってからの秒。負なら斬っていない
	float cutAge_ = -1.0f;
	float cutScale_ = 1.0f;
	// お供の縛りで割れたか。割れる線の通る点と向き（ワールド）
	bool cutLife_ = false;
	KCE::Vector3 cutOrigin_{};
	KCE::Vector3 cutAxis_ = { 1.0f, 0.0f, 0.0f };
	// 続けて成功したか（chainSec 以内）
	bool chained_ = false;
	std::array<KCE::Vector4, SuccessLook::kMaxBodies> bodies_{};
	size_t bodyCount_ = 0;
	KCE::Vector3 companion_{};
	bool hasCompanion_ = false;
	// 残像が砕けるまでの残り。負なら出ていない
	float afterimage_ = -1.0f;
	KCE::Vector3 afterimagePosition_{};

	Shot shot_ = Shot::None;
	float shotAge_ = 0.0f;
	KCE::Vector3 shotFocus_{};
	KCE::Vector3 shotDirection_{};
};
