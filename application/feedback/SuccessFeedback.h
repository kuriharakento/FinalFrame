#pragma once
#include <array>
#include <cstddef>

#include "combat/EnemyMotion.h"
#include "math/Vector3.h"
#include "math/Vector4.h"
#include "scene/play/arena/ArenaTuning.h"

class PlayerModel;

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
	float perfectStopSec = 0.2f;
	float counterStopSec = 0.15f;
	// 続けて成功したとみなす間隔と、2回目からの止めに掛ける割合
	float chainSec = 1.2f;
	float chainStopScale = 0.45f;
	// 成功してから、残っている予告の光を出さない秒
	float cueHideSec = 0.3f;
	// 音の「止め」。BGM を下げる割合と秒
	float duckVolume = 0.25f;
	float duckSec = 0.35f;

	// ---- 連続成功 ----
	// この秒の間に次を成功させれば、連続として数える
	float streakSec = 8.0f;
	// 1回ごとに上がる音の高さ（半音）と亀裂の本数。上がるのは3回目まで
	float streakSemitones = 2.0f;
	float streakCracks = 2.0f;

	// ---- 世界の色 ----
	float justBlue = 0.92f;
	float justBlueInSec = 0.06f;
	float justBlueOutSec = 0.3f;
	float perfectDark = 0.9f;
	float perfectDarkHoldSec = 0.2f;
	float perfectDarkOutSec = 0.28f;
	// 青い世界が割れて広がる速さ（画面の高さ/秒）
	float waveSpeed = 5.5f;
	float popSec = 0.28f;
	// 画面の端だけの色ずれ
	float edgeChroma = 0.03f;
	float edgeChromaSec = 0.16f;

	// ---- 金の亀裂 ----
	float crackLength = 3.4f;
	float crackGrowSec = 0.09f;
	float crackFadeSec = 0.4f;
	float crackCount = 7.0f;
	// 反撃まで敵の体に残る濃さ
	float crackBody = 0.75f;
	// 早めのパリィの、小さい火花の長さと秒
	float earlySparkLength = 0.8f;
	float earlySparkSec = 0.16f;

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
	float whiffDegrees = 40.0f;
	float whiffTwistDegrees = 16.0f;
	float whiffHoldSec = 0.18f;
	float whiffReturnSec = 0.6f;
};

/**
 * @brief パリィと回避に成功した瞬間の演出。アリーナとチュートリアルで同じ物を使う。
 *
 * - 持つもの: 世界の色と亀裂（SuccessLook へ渡す）、カメラの上乗せ、砕ける残像と破片、止めの長さ、連続の数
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
		Whiff,   // ジャスト回避。空振りで前へつんのめる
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
	 * @return 自機と敵を止める秒
	 */
	float PlayParry(const Target& target, const KCE::Vector3& contact, const KCE::Vector3& direction, bool perfect);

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

	/** @brief 連続で成功しているか（2回目から） */
	bool IsStreak() const { return streak_ > 1; }
	/** @brief 攻撃を受けた。連続の数を戻す */
	void BreakStreak() { streak_ = 0; }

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
	/** @brief 今の成功の音を、どれだけ高くするか（半音） */
	float GetSemitones() const;

	SuccessFeedbackTuning& GetTuning() { return tuning_; }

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
	void UpdateLook(float realDt, const KCE::Vector3& playerFeet, float slow01, bool counterActive);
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

	// 亀裂の付いた相手と、相手から見た当たった点
	Target target_;
	KCE::Vector3 contactOffset_{};
	KCE::Vector3 contact_{};
	// それぞれの演出が始まってからの秒。大きい値なら終わっている
	float parryAge_ = 1000.0f;
	bool parryPerfect_ = false;
	float slashAge_ = 1000.0f;
	KCE::Vector3 slashDirection_ = { 1.0f, 0.0f, 0.0f };
	bool cracked_ = false;
	// ジャスト回避の青。成立してから、スローか反撃で消えるまで
	bool blueActive_ = false;
	float blue_ = 0.0f;
	// 青が割れ始めてからの秒。負なら割れていない
	float waveAge_ = -1.0f;
	// 残像が砕けるまでの残り。負なら出ていない
	float afterimage_ = -1.0f;
	KCE::Vector3 afterimagePosition_{};

	Shot shot_ = Shot::None;
	float shotAge_ = 0.0f;
	KCE::Vector3 shotFocus_{};
	KCE::Vector3 shotDirection_{};
};
