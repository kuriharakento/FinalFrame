#pragma once
#include <array>
#include <string>
#include <vector>

#include "PlayerCombat.h"
#include "PlayerDodge.h"
#include "PlayerGear.h"
#include "PlayerParry.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class GameObject;
class GameObjectManager;
namespace GameObjectComponent
{
class SkinnedModelRendererComponent;
}
} // namespace KCE

/** @brief 被弾1回の手応え。ダメージの大きさで決まる */
struct PlayerHurt
{
	// 後ろへ滑る初速（m/s）
	float slideSpeed = 0.0f;
	float hitStopSec = 0.0f;
	// カメラの揺れの倍率
	float shakeScale = 1.0f;
	// のけぞる角度（ラジアン）と秒
	float lean = 0.0f;
	float sec = 0.0f;
};

/**
 * @brief プレイヤーの人型モデルの調整値。JSON は Resources/json/arena/player_model.json。
 *
 * - 区切りは「クリップの中の秒」。コンボや回避の長さを変えても、動きのほうが伸び縮みして合う
 */
class PlayerModelTuning : public ArenaTuningBase
{
public:
	PlayerModelTuning();

	// 人型で表示するか。切ると今までの立方体に戻る
	bool useModel = true;
	// Resources/models/<名前>/<名前>.gltf。シーンに入るときに読む
	std::string modelName = "player_mixamo";
	// モデルの大きさの倍率
	float modelScale = 1.0f;

	// 切り替えにかける秒数。攻撃・回避・パリィは長くすると反応が鈍く感じる
	float locomotionFadeSec = 0.15f;
	float attackFadeSec = 0.05f;
	float dodgeFadeSec = 0.03f;
	float parryFadeSec = 0.03f;
	float hitFadeSec = 0.03f;

	// 走りのクリップを等速で流すときの移動速度（m/s）。足が滑って見えたらここを合わせる
	float runReferenceSpeed = 4.4f;
	// これより遅ければ待機にする（m/s）
	float runStartSpeed = 0.4f;
	// 被弾の動きを見せる秒数。先に攻撃や回避をしたら、そっちを優先する
	float hitSec = 0.35f;

	// 被弾の反応。このダメージ以下が軽い、以上が重い。間はなめらかにつなぐ
	int hurtLightDamage = 8;
	int hurtHeavyDamage = 30;
	// のけぞる角度（度）と秒
	float hurtLeanLight = 16.0f;
	float hurtLeanHeavy = 40.0f;
	float hurtSecLight = 0.26f;
	float hurtSecHeavy = 0.55f;
	// ヒットストップの秒
	float hurtStopLight = 0.07f;
	float hurtStopHeavy = 0.15f;
	// 後ろへ滑る初速（m/s）
	float hurtSlideLight = 5.0f;
	float hurtSlideHeavy = 16.0f;
	// 揺れの倍率。弱い攻撃はプロファイルの揺れが小さいので大きめに掛ける
	float hurtShakeLight = 3.0f;
	float hurtShakeHeavy = 1.5f;

	/** @brief ダメージに合う手応えを返す */
	PlayerHurt GetHurt(int damage) const;

	// 攻撃のクリップで、構えが終わる秒・判定が終わる秒・全体の長さ
	float attackAnticipationEnd = 0.2f;
	float attackActiveEnd = 0.4f;
	float attackClipEnd = 1.0f;
	// 回避のクリップで、移動が終わる秒・全体の長さ
	float dodgeMoveEnd = 0.7f;
	float dodgeClipEnd = 1.0f;
	// パリィのクリップで、構えが終わる秒・全体の長さ
	float parryStanceEnd = 0.5f;
	float parryClipEnd = 1.0f;
	// 剣の軌跡の大きさ。刃先に近いほど外へ広げる（1 で剣の長さどおり）
	float slashScale = 1.6f;
	// 軌跡の帯の内側の端（刃の根元が 0、先端が 1）。小さいほど太い
	float trailInnerRatio = 0.3f;
	// 軌跡が残る長さ（クリップの秒）
	float trailLengthSec = 0.22f;
	// 段ごとの、弧の広がり（slashScale で足す分への倍率）と明るさ
	float trailSpread1 = 0.45f;
	float trailSpread2 = 1.0f;
	float trailSpread3 = 2.1f;
	float trailGlow1 = 0.65f;
	float trailGlow2 = 0.9f;
	float trailGlow3 = 1.25f;
	// 締めの叩きつけ専用の弧（m）。刃の通り道の代わりに、頭上から床まで落ちる太い弧を描く。高さ 0 なら使わない
	float slamArcHeight = 0.0f;
	// 前へ届く距離と、横へふくらむ幅（後ろのカメラから面で見せる）
	float slamArcReach = 0.0f;
	float slamArcBulge = 0.0f;
	// 帯の太さ（0〜1。外の縁から持ち手の側へ、どこまで塗るか）
	float slamArcThickness = 0.0f;
	// 頭上から床へ落ちきるまでのクリップの時間
	float slamArcFall = 0.0f;

	// 首のマフラーの揺れ方
	PlayerScarfTuning scarf;
};

/**
 * @brief プレイヤーの人型の見た目。状態を読んで、合うアニメーションを流すだけ。
 *
 * - 当たりや移動は今までどおりプレイヤーの GameObject が持つ。ここは立方体を隠して、子に人型を置く
 * - クリップ名は idle / run / attack1〜3 / dodge / parry / hit
 * - モデルを読めなかったら、立方体のまま動く
 */
class PlayerModel
{
public:
	/**
	 * @brief 人型を作って、プレイヤーの子に付ける。
	 * @param manager GameObject の管理元
	 * @param player プレイヤー
	 * @param nose 立方体の向きを示す鼻。人型のときは隠す。無ければ nullptr
	 * @param feetOffset プレイヤーの中心から足元までの高さ（m）
	 * @param tuningPath 調整値の JSON（application/Resources からの相対）
	 */
	void Initialize(KCE::GameObjectManager* manager, KCE::GameObject* player, KCE::GameObject* nose, float feetOffset, const std::string& tuningPath);

	/** @brief 参照を手放す。GameObject は管理元が片付ける */
	void Finalize();

	/**
	 * @brief 持つ武器を変える。モデル・剣の軌跡・見た目の調整値を読み直す。GameObject は作り直さない。
	 * @param tuningPath 武器の player_model の JSON。モデルが作られていなければ、見た目は今のまま
	 */
	void ChangeWeapon(const std::string& tuningPath);

	/**
	 * @brief 今の状態に合うアニメーションへ切り替える。プレイヤーの大きさと色が決まった後に呼ぶ。
	 * @param dt プレイヤーの時計の経過秒
	 * @param moveSpeed 移動の速さ（m/s）
	 */
	void Update(float dt, const PlayerCombat& combat, const PlayerDodge& dodge, const PlayerParry& parry, float moveSpeed);

	/** @brief 画の切り替えで急に向きを変えたとき、マフラーが体に巻き付かないように垂らし直す */
	void ResetScarf();

	/** @brief 被弾の動きを頭から出す。続けて当たっても毎回出し直す */
	void PlayHit();

	/**
	 * @brief 被弾の動きに、押された向きへののけぞりを足す。攻撃・回避・パリィを始めたら戻す。
	 * @param pushDirection 押される向き（ワールド・水平の単位ベクトル）
	 * @param playerYaw 自機の向き（ラジアン）
	 */
	void PlayHit(const KCE::Vector3& pushDirection, float playerYaw, const PlayerHurt& hurt);

	/** @brief 攻撃の動きを、指定の秒で1回振り切る（スキル用。終わるまで移動の動きに戻さない） */
	void PlaySkill(float sec);

	/** @brief 飛び込んで着地する動きを、指定の秒で1回見せる（入場の演出用） */
	void PlayLeap(float sec);

	/**
	 * @brief 必殺の構えと振り抜きを、進みに合わせて見せる。見せている間は毎フレーム、Update の前に呼ぶ。
	 * @param motion 0〜1 が構え、1〜2 が振り抜き
	 * @param restart 始めの1回だけ true
	 */
	void PoseFinal(float motion, bool restart);

	/**
	 * @brief クリアの動き。演出の間は Update の代わりに毎フレーム呼ぶ。
	 *
	 * - 専用の clear クリップ（tools/make_player_clear.py で足す）があれば、演出の秒そのままで流す
	 * - 無ければ、攻撃1段目を時刻だけ変えて使う
	 * @param elapsedSec 演出が始まってからの秒
	 */
	void UpdateVictory(float elapsedSec);

	/**
	 * @brief 負けの動き。膝から崩れて、信号が切れるように乱れて暗くなる。負けた後は Update の代わりに毎フレーム呼ぶ。
	 * @param elapsedSec 崩れ始めてからの秒
	 */
	void PoseDefeat(float elapsedSec);

	/** @brief 被弾で足が滑る線と、負けの信号の乱れを描く。Draw3D で呼ぶ */
	void DrawDamageLines() const;

	/**
	 * @brief 避ける前にいた所に、体の形の残像を置く（ジャスト回避用）。1つだけ。
	 * @param position 自機の中心の位置
	 * @param yaw 向き（ラジアン）
	 */
	void ShowAfterimage(const KCE::Vector3& position, float yaw, const KCE::Vector4& color);
	void HideAfterimage();

	/** @brief 次に始める攻撃を、いちばん大きな振りで見せるか（反撃の1発目用。判定や威力は変えない） */
	void SetHeavySwing(bool heavy) { heavyNext_ = heavy; }

	/** @brief 攻撃中なら、剣の通った跡を光の線で描く。軌跡のデータが無ければ何もしない */
	void DrawSlashTrail() const;

private:
	/** @brief 締めの振りの溜め。剣に光が集まる。progress は構えの進み（0〜1） */
	void DrawCharge(float progress) const;

public:

	/**
	 * @brief 今の攻撃の動きで、刃が画面の上を通る向き（ワールド。奥行きは見ない）。
	 * @return 長さ1の向き。軌跡のデータが無ければ、自機から見て右
	 */
	KCE::Vector3 GetSlashDirection() const;

	/**
	 * @brief 攻撃中の剣の位置を求める（剣の光を置く所）。
	 * @param ratio 根元が 0、先端が 1
	 * @param out ワールドの位置
	 * @return 攻撃中で、軌跡のデータがあれば true
	 */
	bool GetSwordPoint(float ratio, KCE::Vector3& out) const;

	PlayerModelTuning& GetTuning() { return tuning_; }

	/** @brief モデルを読めているか */
	bool IsAvailable() const { return renderer_ != nullptr; }

private:
	enum class Motion
	{
		None,
		Locomotion,
		Attack,
		Dodge,
		Parry,
		Hit,
		Victory,
		Defeat,
	};

	/** @brief モデルと一緒に作った剣の軌跡（trail.json）を読む。無くても動く */
	void LoadTrail(const std::string& modelName);

	/** @brief 人型と立方体の、見せるほうを切り替える */
	void ApplyVisibility();

	/** @brief プレイヤーの伸び縮みを打ち消して、足元に立たせる。色は合わせる */
	void ApplyTransform();

	/** @brief 被弾ののけぞりを、人型の傾きに反映する */
	void ApplyLean();

	/** @brief 待機と走り。移動の速さに合わせて流す */
	void UpdateLocomotion(float moveSpeed);

	/**
	 * @brief 段階のある動き。段階の進みに合わせて、クリップの時刻を直接決める。
	 * @param motion 動きの種類
	 * @param clipName クリップ名
	 * @param variant 同じ種類の中の番号（攻撃の段）
	 * @param phaseIndex 今の段階。前より戻っていたら、新しく始まったとみなす
	 * @param clipTime 今見せるクリップの時刻（秒）
	 * @param fadeSec 切り替えの秒数
	 */
	void UpdatePhased(Motion motion, const char* clipName, size_t variant, int phaseIndex, float clipTime, float fadeSec);

	PlayerModelTuning tuning_;

	// どれも GameObjectManager が所有する。シーンが終わるまで生きていて、Finalize で手放す
	KCE::GameObject* player_ = nullptr;
	KCE::GameObject* nose_ = nullptr;
	KCE::GameObject* model_ = nullptr;
	// model_ が所有するコンポーネント。モデルを読めなかったら nullptr
	KCE::GameObjectComponent::SkinnedModelRendererComponent* renderer_ = nullptr;
	// バイザーやマフラー。model_ が所有する。付ける骨が無いモデルなら nullptr
	PlayerGear* gear_ = nullptr;

	// 残像。GameObjectManager が所有する。シーンが終わるまで生きていて、Finalize で手放す
	KCE::GameObject* afterimage_ = nullptr;
	KCE::GameObjectComponent::SkinnedModelRendererComponent* afterimageRenderer_ = nullptr;
	// 次の攻撃と、今の攻撃を大きな振りで見せるか
	bool heavyNext_ = false;
	bool heavySwing_ = false;
	// 突きの間は剣の軌跡を出さない。扇形が出ると、突きじゃなく斬りに見える
	bool thrusting_ = false;
	// 専用のクリアの動きがモデルに入っているか
	bool hasClearClip_ = false;

	float feetOffset_ = 0.0f;
	float hitRemaining_ = 0.0f;
	// のけぞりの残り秒と長さ、いちばん傾いたときの角度（自機から見た前後と左右。ラジアン）
	float leanRemaining_ = 0.0f;
	float leanSec_ = 0.0f;
	float leanPitch_ = 0.0f;
	float leanRoll_ = 0.0f;
	// 正面や背中から受けた時も後ろから分かるように足す、体のひねり（ラジアン）と、次にひねる向き
	float leanYaw_ = 0.0f;
	float twistSide_ = 1.0f;
	// 足が滑る向き（ワールド）
	KCE::Vector3 slideDirection_{};
	// 負けてからの秒。負けていなければ負の値
	float defeatSec_ = -1.0f;
	// 直前の動き。新しく始まったかを見分ける
	Motion motion_ = Motion::None;
	size_t variant_ = 0;
	// 今の武器のコンボの段数。最後の段が締め
	size_t stepCount_ = 3;
	int phaseIndex_ = 0;
	// 今見せているクリップの時刻（秒）
	float clipTime_ = 0.0f;

	// 段ごとの剣の軌跡。1サンプルは 根元xyz・先端xyz（モデル基準）。読み込みは Initialize だけ
	std::array<std::vector<std::array<float, 6>>, ComboTuning::kMaxStepCount> trail_;
	float trailSamplesPerSec_ = 60.0f;
};
