#pragma once
#include <array>
#include <cstddef>

#include "math/Vector3.h"
#include "math/Vector4.h"

class CompanionTuning;

namespace KCE
{
class GameObject;
class GameObjectManager;
} // namespace KCE

/**
 * @brief お供の気持ちの動き。下にあるものほど優先する。
 */
enum class CompanionEmote
{
	None,
	Joy,      // 喜んで、回りながら跳ねる
	Surprise, // びっくりして、耳とひれを立てて飛び上がる
	Victory,  // 宙返り
};

/**
 * @brief 体の形を決める、いまの動作。
 */
enum class CompanionMotion
{
	Idle,          // 浮いている・付いていく
	BoltCharge,    // 光の弾を撃つ前に縮む
	Guard,         // ひれを広げて構える
	Brace,         // 受け止めて、縮んで震える
	CounterDash,   // 細く伸びて飛び込む
	AssistDash,    // きりもみで飛び込む
	CounterStrike, // 頭からぶつかる
	AssistStrike,  // ひれを広げて回る
	UnionReady,    // 体をひねって、ひれを振りかぶる
	UnionSlash,    // 回りながら、ひれで斬り下ろす
};

/**
 * @brief 体が毎フレーム受け取る、お供の状況。
 */
struct CompanionBodyInput
{
	KCE::Vector3 position = { 0.0f, 0.0f, 0.0f };
	// 向きたい方向（Y 回転、ラジアン）
	float yaw = 0.0f;
	// 体の大きさ（m）と色
	float size = 1.0f;
	KCE::Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	CompanionMotion motion = CompanionMotion::Idle;
	// 溜めの進み（0〜1）。BoltCharge と Brace で使う
	float charge = 0.0f;
	// 敵がいないか。いないときだけ、きょろきょろする
	bool calm = true;
};

/**
 * @brief お供の体の動き。体・目・耳・ひれ・尾を分けて動かす。
 *
 * - 動作ごとに「なりたい形」を決めて、ばねで追いかける。耳とひれと尾はゆるいばねなので、遅れて揺れる
 * - 見た目だけ。お供の位置（Companion::GetPosition）と技の速さには影響しない
 * - 時間は実時間。毎フレームの確保なし
 */
class CompanionBody
{
public:
	/**
	 * @brief 部品のオブジェクトを作る。
	 * @param manager オブジェクトの所有者。所有しない（シーンの間は生きている）
	 * @param tuning 調整値。所有しない。このクラスより長く生きる前提
	 */
	void Initialize(KCE::GameObjectManager* manager, const CompanionTuning* tuning);

	/** @brief 保持しているポインタを捨てる（オブジェクトは manager が片付ける） */
	void Finalize();

	/** @brief 動きを止めて、ふだんの形に戻す */
	void Reset();

	/**
	 * @brief 形を1フレーム進めて、部品に反映する。
	 * @param realDt 実時間の経過秒
	 * @param input お供の状況
	 */
	void Update(float realDt, const CompanionBodyInput& input);

	/**
	 * @brief 気持ちの動きを始める。
	 * @details 技の最中なら、喜びと宙返りは終わるまで待つ。驚きは待たずに捨てる
	 */
	void PlayEmote(CompanionEmote emote);

	/** @brief 体を部品ごと動かす（隠すとき用）。次の Update で元の場所に戻る */
	void MoveTo(const KCE::Vector3& position);

	/** @brief 光の弾を撃った。伸びて反動で揺れる */
	void PlayShot() { sinceShot_ = 0.0f; }

	/** @brief 跳ねや宙返りで、体が位置からずれている量（m） */
	const KCE::Vector3& GetOffset() const { return offset_; }

private:
	enum Part : size_t
	{
		kBody,
		kEyes,
		kEarRight,
		kEarLeft,
		kFinRight,
		kFinLeft,
		kTail,
		kPartCount,
	};
	// ばねで動かす値。角度は度
	enum Channel : size_t
	{
		kUp,        // 上下の伸び（1 でそのまま）
		kForward,   // 前後の伸び（1 でそのまま）
		kPitch,     // 前へのおじぎ
		kRoll,      // 横への傾き（+ で左）
		kEarPitch,  // 耳を前へ
		kEarRoll,   // 耳を左へ流す
		kEarSplay,  // 耳を外へ開く
		kFinSweep,  // ひれを後ろへ
		kFinLift,   // ひれを上へ
		kTailPitch, // 尾を後ろへ
		kTailRoll,  // 尾を右へ
		kChannelCount,
	};
	using Pose = std::array<float, kChannelCount>;

	/** @brief 待機と移動の形。息・揺れ・傾き・なびき */
	void AddIdlePose(Pose& pose) const;
	/** @brief 動作ごとの形を重ねる */
	void AddMotionPose(Pose& pose, const CompanionBodyInput& input) const;
	/** @brief 気持ちの動きを進めて、形・位置・回転を重ねる */
	void UpdateEmote(Pose& pose, float realDt);
	/** @brief まばたきと、きょろきょろを進める */
	void UpdateFidget(float realDt, bool canLook);
	/** @brief 位置の変化から、体の向きに合わせた速さを出す */
	void UpdateVelocity(float realDt, const CompanionBodyInput& input);
	/** @brief 決まった形を部品に反映する */
	void Apply(const CompanionBodyInput& input);

	// 調整値。所有しない（Companion と同じもの）
	const CompanionTuning* tuning_ = nullptr;
	// 部品。体の所有は GameObjectManager、ほかは体の子。シーンの間は生きている（Finalize で捨てる）
	std::array<KCE::GameObject*, kPartCount> parts_{};

	// ばねの値と速さ
	Pose pose_{};
	Pose poseSpeed_{};

	KCE::Vector3 lastPosition_ = { 0.0f, 0.0f, 0.0f };
	bool hasLastPosition_ = false;
	// 体から見た前と右の速さ（ふだん走る速さを 1 とした割合）
	float moveForward_ = 0.0f;
	float moveRight_ = 0.0f;
	float yaw_ = 0.0f;

	// 息と揺れの位相（ラジアン）
	float phase_ = 0.0f;
	// 震えときりもみに使う、動作が変わってからの経過秒
	float motionSec_ = 0.0f;
	CompanionMotion motion_ = CompanionMotion::Idle;
	// ぶつかった後の形。技が終わっても少し残す
	CompanionMotion strikeMotion_ = CompanionMotion::Idle;
	float sinceStrike_ = 1000.0f;
	float sinceShot_ = 1000.0f;

	CompanionEmote emote_ = CompanionEmote::None;
	CompanionEmote pendingEmote_ = CompanionEmote::None;
	float emoteSec_ = 0.0f;
	// 気持ちの動きと技の回転（ラジアン）と、位置のずれ
	float spinPitch_ = 0.0f;
	float spinYaw_ = 0.0f;
	KCE::Vector3 offset_ = { 0.0f, 0.0f, 0.0f };

	// 目の開き（1 でふつう）。まばたき・きょろきょろの残り秒と経過
	float eyeOpen_ = 1.0f;
	float blinkWait_ = 0.0f;
	float sinceBlink_ = 1000.0f;
	float lookWait_ = 0.0f;
	float sinceLook_ = 1000.0f;
	float lookYaw_ = 0.0f;
};
