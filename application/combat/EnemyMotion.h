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

// 傾ききるまで（秒。実時間）。ヒットストップ中に傾く動きが見えるようにする
inline constexpr float kRecoilRiseSec = 0.035f;
// 戻る間の揺れ（ラジアン）。最後に少しだけ反対へ振れる
inline constexpr float kRecoilSwing = 4.2f;
// つぶれた分を横へ広げる割合
inline constexpr float kRecoilWiden = 0.6f;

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

	void Reset() { active_ = false; }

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
		if (!active_)
		{
			return;
		}
		realAge_ += KCE::RealClock().GetDeltaTime();
		age_ += object.GetDeltaTime();
		const float t = age_ / (std::max)(tuning.sec, kMinLength);
		if (t >= 1.0f)
		{
			active_ = false;
			return;
		}
		const float amount = (std::min)(realAge_ / kRecoilRiseSec, 1.0f) * strength_ * (guarded ? tuning.guardedRatio : 1.0f);
		const float fade = (1.0f - t) * (1.0f - t);
		constexpr float kDegToRad = 3.14159265f / 180.0f;
		Tilt(object, tuning.degrees * kDegToRad * amount * fade * std::cos(t * kRecoilSwing));

		const float squash = tuning.squash * amount * fade;
		sourceScale_ = object.GetScale();
		writtenScale_ = { sourceScale_.x * (1.0f + squash * kRecoilWiden), sourceScale_.y * (1.0f - squash), sourceScale_.z * (1.0f + squash * kRecoilWiden) };
		object.SetScale(writtenScale_);
		written_ = true;
	}

private:
	static constexpr float kMinLength = 1e-4f;

	/** @brief 今の姿勢を、ワールドの傾く向きへ倒す。回転は X→Y→Z の順なので、行列で重ねてから角度に戻す */
	void Tilt(KCE::GameObject& object, float radians) const
	{
		const KCE::Vector3 rotation = object.GetRotation();
		KCE::Matrix4x4 m = KCE::MakeRotateMatrix(rotation);
		// 上（+Y）を direction_ へ倒す軸
		const KCE::Vector3 axis = { direction_.z, 0.0f, -direction_.x };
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
	// 重ねる前と後の大きさ
	bool written_ = false;
	KCE::Vector3 sourceScale_ = { 1.0f, 1.0f, 1.0f };
	KCE::Vector3 writtenScale_ = { 1.0f, 1.0f, 1.0f };
};
} // namespace EnemyMotion
