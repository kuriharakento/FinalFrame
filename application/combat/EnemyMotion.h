#pragma once
#include <algorithm>
#include <cmath>

#include "gameobject/base/GameObject.h"

/**
 * @brief 雑魚の体の動き。モデルは1枚なので、傾き・上下・伸び縮みで状態を見せる。
 */
namespace EnemyMotion
{
/** @brief 見せたい動きの種類 */
enum class Kind
{
	Idle,   // ゆっくり揺れる
	Walk,   // 跳ねながら前のめり
	Windup, // のけぞって溜める
	Strike, // 前へ叩き込む
	Stunned,// はじかれてのけぞる
	Death,  // 浮き上がって回りながら砕ける
};

// 傾き（ラジアン）・高さ（m）・速さ（1秒あたりの位相）
inline constexpr float kWalkRate = 10.0f;
inline constexpr float kWalkHop = 0.16f;
inline constexpr float kWalkRoll = 0.14f;
inline constexpr float kWalkLean = 0.18f;
inline constexpr float kIdleRate = 2.4f;
inline constexpr float kIdleHop = 0.05f;
inline constexpr float kWindupLean = -0.42f;
inline constexpr float kWindupShake = 0.07f;
inline constexpr float kShakeRate = 55.0f;
inline constexpr float kStrikeLean = 0.6f;
inline constexpr float kStunLean = -0.55f;
inline constexpr float kStunSec = 0.35f;
inline constexpr float kDeathLean = -1.3f;
inline constexpr float kDeathLift = 1.1f;
inline constexpr float kDeathSpin = 16.0f;

/**
 * @brief 向き（Y 回転）はそのままに、姿勢と高さを上書きする。
 * @param clock 敵ごとの通算秒
 * @param stateTime 今の状態に入ってからの秒
 * @param progress 溜め・死亡の進み具合（0〜1）
 * @param baseHeight 立っているときの中心の高さ
 * @param baseScale 立っているときの大きさ（のけぞり・死亡だけ伸び縮みさせる）
 */
inline void Apply(KCE::GameObject& object, Kind kind, float clock, float stateTime, float progress, float baseHeight, const KCE::Vector3& baseScale, float yaw)
{
	float pitch = 0.0f;
	float roll = 0.0f;
	float spin = 0.0f;
	float lift = 0.0f;
	switch (kind)
	{
	case Kind::Idle:
		lift = std::sin(clock * kIdleRate) * kIdleHop;
		break;
	case Kind::Walk:
		lift = std::abs(std::sin(clock * kWalkRate)) * kWalkHop;
		roll = std::sin(clock * kWalkRate) * kWalkRoll;
		pitch = kWalkLean;
		break;
	case Kind::Windup:
		pitch = kWindupLean * progress;
		roll = std::sin(clock * kShakeRate) * kWindupShake * progress;
		break;
	case Kind::Strike:
		pitch = kStrikeLean;
		break;
	case Kind::Stunned:
	{
		const float k = 1.0f - std::clamp(stateTime / kStunSec, 0.0f, 1.0f);
		pitch = kStunLean * k;
		roll = std::sin(clock * kShakeRate) * kWindupShake * k;
		object.SetScale({ baseScale.x * (1.0f + 0.25f * k), baseScale.y * (1.0f - 0.2f * k), baseScale.z * (1.0f + 0.25f * k) });
		break;
	}
	case Kind::Death:
		pitch = kDeathLean * progress;
		lift = kDeathLift * std::sin(progress * 1.57f);
		spin = stateTime * kDeathSpin;
		object.SetScale({ baseScale.x * (1.0f - 0.6f * progress), baseScale.y * (1.0f + 0.7f * progress), baseScale.z * (1.0f - 0.6f * progress) });
		break;
	}
	KCE::Vector3 position = object.GetPosition();
	position.y = baseHeight + lift;
	object.SetPosition(position);
	object.SetRotation({ pitch, yaw + spin, roll });
}
} // namespace EnemyMotion
