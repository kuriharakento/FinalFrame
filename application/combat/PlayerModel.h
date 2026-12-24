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
	 * @brief 今の状態に合うアニメーションへ切り替える。プレイヤーの大きさと色が決まった後に呼ぶ。
	 * @param dt プレイヤーの時計の経過秒
	 * @param moveSpeed 移動の速さ（m/s）
	 */
	void Update(float dt, const PlayerCombat& combat, const PlayerDodge& dodge, const PlayerParry& parry, float moveSpeed);

	/** @brief 被弾の動きを頭から出す。続けて当たっても毎回出し直す */
	void PlayHit();

	/** @brief 攻撃の動きを、指定の秒で1回振り切る（スキル用。終わるまで移動の動きに戻さない） */
	void PlaySkill(float sec);

	/** @brief 攻撃中なら、剣の通った跡を光の線で描く。軌跡のデータが無ければ何もしない */
	void DrawSlashTrail() const;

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
	};

	/** @brief モデルと一緒に作った剣の軌跡（trail.json）を読む。無くても動く */
	void LoadTrail(const std::string& modelName);

	/** @brief 人型と立方体の、見せるほうを切り替える */
	void ApplyVisibility();

	/** @brief プレイヤーの伸び縮みを打ち消して、足元に立たせる。色は合わせる */
	void ApplyTransform();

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

	float feetOffset_ = 0.0f;
	float hitRemaining_ = 0.0f;
	// 直前の動き。新しく始まったかを見分ける
	Motion motion_ = Motion::None;
	size_t variant_ = 0;
	int phaseIndex_ = 0;
	// 今見せているクリップの時刻（秒）
	float clipTime_ = 0.0f;

	// 段ごとの剣の軌跡。1サンプルは 根元xyz・先端xyz（モデル基準）。読み込みは Initialize だけ
	std::array<std::vector<std::array<float, 6>>, ComboTuning::kStepCount> trail_;
	float trailSamplesPerSec_ = 60.0f;
};
