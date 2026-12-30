#pragma once
#include <algorithm>
#include <cmath>

#include "gameobject/base/GameObject.h"
#include "EnemyModel.h"
#include "math/MatrixFunc.h"
#include "time/TimeManager.h"

/**
 * @brief 雑魚の体の動き。ポーズ違いのモデルと、傾き・上下・伸び縮みで状態と重さを見せる。
 *
 * X・Z の位置は判定に使うので動かさない。
 */
namespace EnemyMotion
{
/** @brief 見せたい動きの種類 */
enum class Kind
{
	Idle,    // ゆっくり揺れる
	Walk,    // 踏みしめて歩く
	Windup,  // 体を引いて溜める
	Strike,  // 伸びて叩き込む
	Recover, // 振り抜いた重さで沈んで、ゆっくり起きる
	Crouch,  // 突進前に沈み込む
	Rush,    // 突進中
	Stagger, // 突進後によろける
	Stunned, // はじかれてのけぞる
	Death,   // 浮き上がって回りながら砕ける
};

// 傾き（ラジアン）・高さ（m）・速さ（1秒あたりの位相）・秒
inline constexpr float kWalkRate = 8.5f;
inline constexpr float kWalkHop = 0.14f;
inline constexpr float kWalkRoll = 0.12f;
inline constexpr float kWalkLean = 0.16f;
inline constexpr float kWalkSquash = 0.10f; // 着地のつぶれ
inline constexpr float kIdleRate = 2.4f;
inline constexpr float kIdleHop = 0.05f;
inline constexpr float kWindupPoseAt = 0.15f; // この進み具合で構えのモデルにする
inline constexpr float kWindupLean = -0.24f;
inline constexpr float kWindupTwist = -0.35f;
inline constexpr float kWindupShake = 0.07f;
inline constexpr float kShakeRate = 55.0f;
inline constexpr float kStrikeLean = 0.32f;
inline constexpr float kStrikeTwist = 0.2f;
inline constexpr float kStrikeStretch = 0.35f; // 踏み込みの瞬間に前へ伸びる量
inline constexpr float kStrikeSquash = 0.10f;
inline constexpr float kStrikeSettleSec = 0.12f;
inline constexpr float kRecoverHoldRatio = 0.25f; // 振り抜いた姿勢で止まる割合
inline constexpr float kRiseAt = 0.75f;           // ここから体を起こす
inline constexpr float kRecoverLean = 0.18f;
inline constexpr float kRecoverSquash = 0.14f;
inline constexpr float kRecoverBounceSec = 0.25f;
inline constexpr float kCrouchLean = 0.14f;
inline constexpr float kCrouchRockRate = 22.0f;
inline constexpr float kCrouchRock = 0.09f;
inline constexpr float kRushLean = 0.12f;
inline constexpr float kRushRollRate = 30.0f;
inline constexpr float kRushRoll = 0.05f;
inline constexpr float kStaggerSec = 0.9f; // よろけが収まるまで
inline constexpr float kStaggerRate = 11.0f;
inline constexpr float kStaggerPitch = 0.35f;
inline constexpr float kStaggerRoll = 0.3f;
inline constexpr float kStaggerTwist = 0.25f;
inline constexpr float kStaggerSquash = 0.22f;
inline constexpr float kStunLean = -0.55f;
inline constexpr float kStunSec = 0.35f;
inline constexpr float kStunSquash = 0.2f;
inline constexpr float kStunWiden = 0.25f;
inline constexpr float kDeathLean = -1.3f;
inline constexpr float kDeathLift = 1.1f;
inline constexpr float kDeathSpin = 16.0f;
inline constexpr float kHalfPi = 1.5708f;

/**
 * @brief 向き（Y 回転）を基準に、姿勢・高さ・大きさ・ポーズを上書きする。
 * @param clock 敵ごとの通算秒
 * @param stateTime 今の状態に入ってからの秒
 * @param progress 溜め・硬直・死亡の進み具合（0〜1）
 * @param baseHeight 立っているときの中心の高さ
 * @param baseScale 立っているときの大きさ
 * @param poses この敵のモデルの組
 */
inline void Apply(KCE::GameObject& object, Kind kind, float clock, float stateTime, float progress, float baseHeight, const KCE::Vector3& baseScale, float yaw, const EnemyPoses& poses)
{
	float pitch = 0.0f;
	float roll = 0.0f;
	float twist = 0.0f;
	float lift = 0.0f;
	const char* pose = poses.base;
	// 立っている大きさに倍率を掛ける。足元が浮き沈みしないように高さも合わせる
	const auto deform = [&](float x, float y, float z)
	{
		object.SetScale({ baseScale.x * x, baseScale.y * y, baseScale.z * z });
		lift += baseScale.y * (y - 1.0f);
	};
	switch (kind)
	{
	case Kind::Idle:
		lift = std::sin(clock * kIdleRate) * kIdleHop;
		object.SetScale(baseScale);
		break;
	case Kind::Walk:
	{
		const float step = std::abs(std::sin(clock * kWalkRate));
		const float land = (1.0f - step) * (1.0f - step) * (1.0f - step);
		deform(1.0f + kWalkSquash * land, 1.0f - kWalkSquash * land, 1.0f + kWalkSquash * land);
		lift += step * kWalkHop;
		roll = std::sin(clock * kWalkRate) * kWalkRoll;
		pitch = kWalkLean;
		break;
	}
	case Kind::Windup:
	{
		// 先にぐっと引いて、残りは溜めて震える。大きさは呼び出し側の予兆のまま
		const float pull = 1.0f - (1.0f - progress) * (1.0f - progress) * (1.0f - progress);
		pose = progress >= kWindupPoseAt ? poses.windup : poses.base;
		pitch = kWindupLean * pull;
		twist = kWindupTwist * pull;
		roll = std::sin(clock * kShakeRate) * kWindupShake * progress * progress;
		break;
	}
	case Kind::Strike:
	{
		const float k = 1.0f - std::clamp(stateTime / kStrikeSettleSec, 0.0f, 1.0f);
		pose = poses.strike;
		pitch = kStrikeLean;
		twist = kStrikeTwist;
		// 判定の高さを変えないよう、位置は合わせない
		object.SetScale({ baseScale.x, baseScale.y * (1.0f - kStrikeSquash * k), baseScale.z * (1.0f + kStrikeStretch * k) });
		break;
	}
	case Kind::Recover:
	{
		const float rise = std::clamp((progress - kRiseAt) / (1.0f - kRiseAt), 0.0f, 1.0f);
		const float bounce = 1.0f - std::clamp(stateTime / kRecoverBounceSec, 0.0f, 1.0f);
		const float heavy = (1.0f - rise) * (kRecoverSquash * (0.5f + 0.5f * bounce));
		pose = progress < kRecoverHoldRatio ? poses.strike : (rise < 0.5f ? poses.recover : poses.base);
		pitch = kRecoverLean * (1.0f - rise);
		deform(1.0f + heavy, 1.0f - heavy, 1.0f + heavy);
		break;
	}
	case Kind::Crouch:
		pose = progress >= kWindupPoseAt ? poses.windup : poses.base;
		pitch = kCrouchLean * progress;
		// 後ろ足で地面をかくように揺れる
		roll = std::sin(clock * kCrouchRockRate) * kCrouchRock * progress;
		break;
	case Kind::Rush:
		pose = poses.strike;
		pitch = kRushLean;
		roll = std::sin(clock * kRushRollRate) * kRushRoll;
		break;
	case Kind::Stagger:
	{
		// 勢いを殺しきれず前につんのめって、揺れながら収まる
		const float k = 1.0f - std::clamp(stateTime / kStaggerSec, 0.0f, 1.0f);
		const float rise = std::clamp((progress - kRiseAt) / (1.0f - kRiseAt), 0.0f, 1.0f);
		const float wave = std::cos(stateTime * kStaggerRate);
		pose = rise < 0.5f ? poses.recover : poses.base;
		pitch = kStaggerPitch * k * wave + kRecoverLean * (1.0f - rise);
		roll = std::sin(stateTime * kStaggerRate) * kStaggerRoll * k;
		twist = std::sin(stateTime * kStaggerRate * 0.5f) * kStaggerTwist * k;
		const float squash = kStaggerSquash * k * std::abs(wave);
		deform(1.0f + squash, 1.0f - squash, 1.0f + squash);
		break;
	}
	case Kind::Stunned:
	{
		const float k = 1.0f - std::clamp(stateTime / kStunSec, 0.0f, 1.0f);
		pose = k > 0.0f ? poses.base : poses.recover;
		pitch = kStunLean * k;
		roll = std::sin(clock * kShakeRate) * kWindupShake * k;
		object.SetScale({ baseScale.x * (1.0f + kStunWiden * k), baseScale.y * (1.0f - kStunSquash * k), baseScale.z * (1.0f + kStunWiden * k) });
		break;
	}
	case Kind::Death:
		pitch = kDeathLean * progress;
		lift = kDeathLift * std::sin(progress * kHalfPi);
		twist = stateTime * kDeathSpin;
		object.SetScale({ baseScale.x * (1.0f - 0.6f * progress), baseScale.y * (1.0f + 0.7f * progress), baseScale.z * (1.0f - 0.6f * progress) });
		break;
	}
	SwapEnemyPose(object, pose);
	KCE::Vector3 position = object.GetPosition();
	position.y = baseHeight + lift;
	object.SetPosition(position);
	object.SetRotation({ pitch, yaw + twist, roll });
}

/** @brief 斬られたときの、のけぞりの調整値。敵ごとの JSON に recoil〜 の名前で出す */
struct RecoilTuning
{
	// いちばん傾いたときの角度（度）
	float degrees = 28.0f;
	// つぶれる割合（0.2 で高さ 0.8 倍）
	float squash = 0.2f;
	// 戻りきるまで（秒。敵の時計）
	float sec = 0.34f;
	// 構えと攻撃の最中に掛ける割合。予兆を読めるように弱める
	float guardedRatio = 0.35f;
};

/** @brief 崩れている間に見せるモデル */
enum class ReactionPose
{
	None,   // 今の状態のまま
	ArmsUp, // 腕を跳ね上げられた
	Swung,  // 振り抜いた
};

/**
 * @brief パリィや空振りで体が崩れる動き1回分。
 *
 * 崩れるまでは実時間、保って戻るまでは敵の時計。止めの間も途中の動きが見えて、スローの間は崩れたまま残る。
 */
struct Reaction
{
	ReactionPose pose = ReactionPose::None;
	// 倒れる向き（ワールド）と角度、体のひねり（ラジアン）
	KCE::Vector3 direction = { 0.0f, 0.0f, 1.0f };
	float radians = 0.0f;
	float twist = 0.0f;
	// 崩れきるまで・保つ・戻る（秒）
	float riseSec = 0.1f;
	float holdSec = 0.0f;
	float returnSec = 0.4f;
	// 崩れる途中で伸びる割合と、浮く高さ（m）
	float stretch = 0.0f;
	float lift = 0.0f;
	// 吹き飛び。滑る距離（m）・宙にいる秒・いちばん高い所（m）・後ろへ回る数。airSec が 0 なら飛ばない
	float launchMeters = 0.0f;
	float airSec = 0.0f;
	float airHeight = 0.0f;
	float flips = 0.0f;
	// 倒れても飛び続ける
	bool carryDead = false;
};

// 崩れから戻るときの揺り返し（ラジアン）と、モデルを元に戻す所（戻りの割合）
inline constexpr float kReactionSwing = 4.4f;
inline constexpr float kReactionPoseEnd = 0.35f;
// 崩れている間の細かい震え（ラジアン）
inline constexpr float kReactionShake = 0.035f;
// 吹き飛んで着地したあとも滑る時間（宙にいる秒に対する割合）
inline constexpr float kLaunchSlideRatio = 1.5f;

// 傾ききるまで（秒。実時間）。ヒットストップ中に傾く動きが見えるようにする
inline constexpr float kRecoilRiseSec = 0.035f;
// 戻る間の揺れ（ラジアン）。最後に少しだけ反対へ振れる
inline constexpr float kRecoilSwing = 4.2f;
// つぶれた分を横へ広げる割合
inline constexpr float kRecoilWiden = 0.6f;
// 斬られた側へ体をひねる角度（ラジアン）。強さの倍率を掛ける
inline constexpr float kRecoilTwist = 0.38f;

/**
 * @brief 斬られた向きへ体を傾けて、少しつぶして戻す。見た目だけで、位置と状態には触らない。
 *
 * 傾き始めは実時間、戻りは敵の時計。ヒットストップの間は傾いたまま止まって見える。
 */
class Recoil
{
public:
	/**
	 * @brief 始める。続けて斬られたら頭からやり直す。
	 * @param direction 傾く向き（ワールド。水平成分だけ使う）
	 * @param strength 強さの倍率
	 */
	void Start(const KCE::Vector3& direction, float strength)
	{
		const float length = std::sqrt(direction.x * direction.x + direction.z * direction.z);
		if (length <= kMinLength)
		{
			return;
		}
		direction_ = { direction.x / length, 0.0f, direction.z / length };
		strength_ = strength;
		realAge_ = 0.0f;
		age_ = 0.0f;
		active_ = true;
	}

	void Reset()
	{
		active_ = false;
		reacting_ = false;
	}

	/** @brief 体を大きく崩す。斬られたときの傾きとは別に重なる */
	void StartReaction(const Reaction& reaction)
	{
		const float length = std::sqrt(reaction.direction.x * reaction.direction.x + reaction.direction.z * reaction.direction.z);
		if (length <= kMinLength)
		{
			return;
		}
		reaction_ = reaction;
		reaction_.direction = { reaction.direction.x / length, 0.0f, reaction.direction.z / length };
		reactionRealAge_ = 0.0f;
		reactionAge_ = 0.0f;
		launched_ = 0.0f;
		lifted_ = 0.0f;
		reacting_ = true;
	}

	/** @brief 倒れたときに呼ぶ。斬られた傾きは消して、倒れても続く吹き飛びだけ残す */
	void ResetForDeath()
	{
		active_ = false;
		reacting_ = reacting_ && reaction_.carryDead;
	}

	/** @brief 倒れてから砕けるまでの秒。倒れても飛ぶ吹き飛びの間は、宙にいる分だけ延ばす */
	float HoldDeath(float deathSec) const
	{
		return reacting_ && reaction_.carryDead ? (std::max)(deathSec, reaction_.airSec) : deathSec;
	}

	/**
	 * @brief 倒れた体を、吹き飛びの続きの分だけ動かす。向きと大きさは触らない。
	 * @details Apply を呼ばない倒れ方（中心へ縮むなど）のために、前のフレームからの差だけ足す
	 */
	void ApplyFlight(KCE::GameObject& object)
	{
		if (!reacting_ || !reaction_.carryDead || reaction_.airSec <= 0.0f)
		{
			return;
		}
		reactionAge_ += object.GetDeltaTime();
		const float slide = 1.0f - (std::min)(reactionAge_ / (reaction_.airSec * kLaunchSlideRatio), 1.0f);
		const float moved = reaction_.launchMeters * (1.0f - slide * slide);
		const float air = (std::min)(reactionAge_ / reaction_.airSec, 1.0f);
		const float height = reaction_.airHeight * 4.0f * air * (1.0f - air);
		KCE::Vector3 position = object.GetPosition() + reaction_.direction * (moved - launched_);
		position.y += height - lifted_;
		launched_ = moved;
		lifted_ = height;
		object.SetPosition(position);
	}

	/** @brief 崩れている間に見せたいモデル。None なら今の状態のまま */
	ReactionPose GetPose() const { return reacting_ && GetReturn01() < kReactionPoseEnd ? reaction_.pose : ReactionPose::None; }

	/**
	 * @brief 姿勢と大きさを決めた後に重ねる。毎フレーム1回。
	 * @param guarded 構えか攻撃の最中なら true
	 */
	void Apply(KCE::GameObject& object, const RecoilTuning& tuning, bool guarded)
	{
		// 大きさを毎フレーム決めない状態もある。前に重ねた分が残っていたら、先に戻す
		const KCE::Vector3 current = object.GetScale();
		if (written_ && current.x == writtenScale_.x && current.y == writtenScale_.y && current.z == writtenScale_.z)
		{
			object.SetScale(sourceScale_);
		}
		written_ = false;
		KCE::Vector3 ratio = { 1.0f, 1.0f, 1.0f };
		if (reacting_)
		{
			ApplyReaction(object, guarded, ratio);
		}
		if (active_)
		{
			ApplyRecoil(object, tuning, guarded, ratio);
		}
		if (reacting_ || active_)
		{
			sourceScale_ = object.GetScale();
			writtenScale_ = { sourceScale_.x * ratio.x, sourceScale_.y * ratio.y, sourceScale_.z * ratio.z };
			object.SetScale(writtenScale_);
			written_ = true;
		}
	}

private:
	static constexpr float kMinLength = 1e-4f;

	/** @brief 斬られたときの傾き。つぶれは ratio に掛ける */
	void ApplyRecoil(KCE::GameObject& object, const RecoilTuning& tuning, bool guarded, KCE::Vector3& ratio)
	{
		realAge_ += KCE::RealClock().GetDeltaTime();
		age_ += object.GetDeltaTime();
		// 重い斬りほど、長くのけぞる
		const float t = age_ / (std::max)(tuning.sec * (std::max)(strength_, 1.0f), kMinLength);
		if (t >= 1.0f)
		{
			active_ = false;
			return;
		}
		const float amount = (std::min)(realAge_ / kRecoilRiseSec, 1.0f) * strength_ * (guarded ? tuning.guardedRatio : 1.0f);
		const float fade = (1.0f - t) * (1.0f - t);
		constexpr float kDegToRad = 3.14159265f / 180.0f;
		// 刃が抜けた側へ、肩から持っていかれる
		KCE::Vector3 rotation = object.GetRotation();
		const float across = direction_.x * std::cos(rotation.y) - direction_.z * std::sin(rotation.y);
		rotation.y += kRecoilTwist * across * amount * fade;
		object.SetRotation(rotation);
		Tilt(object, direction_, tuning.degrees * kDegToRad * amount * fade * std::cos(t * kRecoilSwing));

		const float squash = tuning.squash * amount * fade;
		ratio = { ratio.x * (1.0f + squash * kRecoilWiden), ratio.y * (1.0f - squash), ratio.z * (1.0f + squash * kRecoilWiden) };
	}

	/** @brief 戻りの進み（0〜1）。まだ保っているなら 0 */
	float GetReturn01() const
	{
		return std::clamp((reactionAge_ - reaction_.holdSec) / (std::max)(reaction_.returnSec, kMinLength), 0.0f, 1.0f);
	}

	/** @brief 大きな崩れ。伸びは ratio に掛ける */
	void ApplyReaction(KCE::GameObject& object, bool guarded, KCE::Vector3& ratio)
	{
		reactionRealAge_ += KCE::RealClock().GetDeltaTime();
		reactionAge_ += object.GetDeltaTime();
		const float back = GetReturn01();
		if (back >= 1.0f)
		{
			reacting_ = false;
			return;
		}
		// 最初に速く崩れて、最後は揺り返しながら起きる
		const float rise = (std::min)(reactionRealAge_ / (std::max)(reaction_.riseSec, kMinLength), 1.0f);
		const float up = 1.0f - (1.0f - rise) * (1.0f - rise) * (1.0f - rise);
		const float fall = (1.0f - back) * (1.0f - back) * std::cos(back * kReactionSwing);
		const float amount = up * fall;
		const float shake = kReactionShake * std::sin(reactionRealAge_ * kShakeRate) * (1.0f - back) * up;

		KCE::Vector3 rotation = object.GetRotation();
		rotation.y += reaction_.twist * amount + shake;
		object.SetRotation(rotation);
		Tilt(object, reaction_.direction, reaction_.radians * amount);
		ApplyLaunch(object);
		// 予兆の間は、高さを敵が自分で決めている
		if (!guarded && reaction_.lift > 0.0f)
		{
			KCE::Vector3 position = object.GetPosition();
			position.y += reaction_.lift * (std::max)(amount, 0.0f);
			object.SetPosition(position);
		}
		// 崩れる途中だけ引き伸ばして、モデルが切り替わる瞬間を動きに混ぜる
		const float smear = reaction_.stretch * std::sin(rise * kHalfPi * 2.0f);
		ratio = { ratio.x * (1.0f - smear * 0.4f), ratio.y * (1.0f + smear), ratio.z * (1.0f - smear * 0.4f) };
	}

	/** @brief 吹き飛び。最初に速く飛んで、着地してから少し滑る。端から出た分は、敵の更新が次のフレームで戻す */
	void ApplyLaunch(KCE::GameObject& object)
	{
		if (reaction_.airSec <= 0.0f)
		{
			return;
		}
		const float slide = 1.0f - (std::min)(reactionAge_ / (reaction_.airSec * kLaunchSlideRatio), 1.0f);
		const float moved = reaction_.launchMeters * (1.0f - slide * slide);
		KCE::Vector3 position = object.GetPosition() + reaction_.direction * (moved - launched_);
		launched_ = moved;
		const float air = (std::min)(reactionAge_ / reaction_.airSec, 1.0f);
		position.y += reaction_.airHeight * 4.0f * air * (1.0f - air);
		object.SetPosition(position);
		Tilt(object, reaction_.direction, reaction_.flips * kHalfPi * 4.0f * air);
	}

	/** @brief 今の姿勢を、ワールドの傾く向きへ倒す。回転は X→Y→Z の順なので、行列で重ねてから角度に戻す */
	static void Tilt(KCE::GameObject& object, const KCE::Vector3& direction, float radians)
	{
		const KCE::Vector3 rotation = object.GetRotation();
		KCE::Matrix4x4 m = KCE::MakeRotateMatrix(rotation);
		// 上（+Y）を direction へ倒す軸
		const KCE::Vector3 axis = { direction.z, 0.0f, -direction.x };
		const float c = std::cos(radians);
		const float s = std::sin(radians);
		for (int row = 0; row < 3; ++row)
		{
			const KCE::Vector3 v = { m.m[row][0], m.m[row][1], m.m[row][2] };
			const float along = (axis.x * v.x + axis.z * v.z) * (1.0f - c);
			m.m[row][0] = v.x * c - axis.z * v.y * s + axis.x * along;
			m.m[row][1] = v.y * c + (axis.z * v.x - axis.x * v.z) * s;
			m.m[row][2] = v.z * c + axis.x * v.y * s + axis.z * along;
		}
		// 同じ姿勢の表し方は2通りある。元の Y 回転に近いほうを選ぶ
		const float side = std::cos(rotation.y) >= 0.0f ? 1.0f : -1.0f;
		const float cosY = std::sqrt(m.m[0][0] * m.m[0][0] + m.m[0][1] * m.m[0][1]);
		if (cosY <= kMinLength)
		{
			return;
		}
		object.SetRotation({ std::atan2(side * m.m[1][2], side * m.m[2][2]), std::atan2(-m.m[0][2], side * cosY), std::atan2(side * m.m[0][1], side * m.m[0][0]) });
	}

	bool active_ = false;
	KCE::Vector3 direction_ = { 0.0f, 0.0f, 1.0f };
	float strength_ = 1.0f;
	// 傾き始めからの秒（実時間）と、戻りの秒（敵の時計）
	float realAge_ = 0.0f;
	float age_ = 0.0f;
	// 大きな崩れと、始まってからの秒（実時間・敵の時計）
	Reaction reaction_;
	bool reacting_ = false;
	float reactionRealAge_ = 0.0f;
	float reactionAge_ = 0.0f;
	// 吹き飛びで、もう動いた距離（m）
	float launched_ = 0.0f;
	// 倒れた体に足している高さ（m）
	float lifted_ = 0.0f;
	// 重ねる前と後の大きさ
	bool written_ = false;
	KCE::Vector3 sourceScale_ = { 1.0f, 1.0f, 1.0f };
	KCE::Vector3 writtenScale_ = { 1.0f, 1.0f, 1.0f };
};

/** @brief 雑魚が崩れている間、合うモデルに差し替える。Recoil::Apply の後に呼ぶ */
inline void ApplyReactionPose(KCE::GameObject& object, ReactionPose pose, const EnemyPoses& poses)
{
	if (pose != ReactionPose::None)
	{
		SwapEnemyPose(object, pose == ReactionPose::ArmsUp ? poses.windup : poses.strike);
	}
}
} // namespace EnemyMotion
