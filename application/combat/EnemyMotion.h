#pragma once
#include <algorithm>
#include <cmath>

#include "gameobject/base/GameObject.h"
#include "EnemyModel.h"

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
} // namespace EnemyMotion
