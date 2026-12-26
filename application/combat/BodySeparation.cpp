#include "BodySeparation.h"

#include <algorithm>
#include <cmath>

#include "BossEncounter.h"
#include "NoiseSoldier.h"
#include "RushEnemy.h"
#include "ShooterEnemy.h"
#include "gameobject/base/GameObject.h"

namespace
{
using KCE::Vector3;

// 調整値の置き場（application/Resources からの相対）
constexpr char kTuningPath[] = "json/arena/body_separation.json";
// 向きの長さがほぼ 0 とみなす値
constexpr float kDirectionEpsilon = 0.001f;
// 雑魚が動く割合
constexpr float kFullYield = 1.0f;

/** @brief from から to への重なりの深さ。重なっていれば正。outDirection は水平の単位ベクトル */
float GetOverlap(const Vector3& from, const Vector3& to, float minDistance, Vector3& outDirection)
{
	const Vector3 d = { to.x - from.x, 0.0f, to.z - from.z };
	const float distance = d.Length();
	// ぴったり重なったら、決まった向きへ逃がす
	outDirection = distance > kDirectionEpsilon ? d / distance : Vector3{ 1.0f, 0.0f, 0.0f };
	return minDistance - distance;
}

/** @brief 範囲の中で動かす。返り値は direction の向きに実際に動けた距離（m） */
float MoveInside(KCE::GameObject& object, const Vector3& direction, float distance, float limit)
{
	const Vector3 before = object.GetPosition();
	Vector3 after = before;
	after.x = std::clamp(before.x + direction.x * distance, -limit, limit);
	after.z = std::clamp(before.z + direction.z * distance, -limit, limit);
	object.SetPosition(after);
	return (after.x - before.x) * direction.x + (after.z - before.z) * direction.z;
}
} // namespace

BodySeparationTuning::BodySeparationTuning()
{
	Register("playerRadius", &playerRadius);
	Register("pushSpeed", &pushSpeed);
	Register("bossYield", &bossYield);
}

void BodySeparation::Initialize()
{
	static_assert(NoiseSoldierField::kMaxSoldiers + RushEnemyField::kMaxRushers + ShooterEnemyField::kMaxShooters + 1 <= kMaxBodies, "敵の枠を増やしたら kMaxBodies も増やす");
	tuning_.Load(kTuningPath);
	count_ = 0;
}

void BodySeparation::AddBody(KCE::GameObject* object, float radius, float yield, float edgeMargin)
{
	if (object && count_ < bodies_.size())
	{
		bodies_[count_++] = { object, radius, yield, edgeMargin };
	}
}

void BodySeparation::Add(const NoiseSoldierField& field)
{
	for (size_t i = 0; i < field.GetSoldierCount(); ++i)
	{
		const NoiseSoldier& soldier = field.GetSoldier(i);
		if (soldier.IsAlive())
		{
			AddBody(soldier.GetGameObject(), field.GetTuning().bodyRadius, kFullYield);
		}
	}
}

void BodySeparation::Add(const RushEnemyField& field)
{
	for (size_t i = 0; i < field.GetRusherCount(); ++i)
	{
		const RushEnemy& rusher = field.GetRusher(i);
		if (rusher.IsAlive() && rusher.GetState() != RushEnemy::State::Rush)
		{
			AddBody(rusher.GetGameObject(), field.GetTuning().bodyRadius, kFullYield);
		}
	}
}

void BodySeparation::Add(const ShooterEnemyField& field)
{
	for (size_t i = 0; i < field.GetShooterCount(); ++i)
	{
		const ShooterEnemy& shooter = field.GetShooter(i);
		if (shooter.IsAlive())
		{
			AddBody(shooter.GetGameObject(), field.GetTuning().bodyRadius, kFullYield);
		}
	}
}

void BodySeparation::Add(BossEncounter& encounter)
{
	const Boss& boss = encounter.GetBoss();
	if (!boss.IsAlive())
	{
		return;
	}
	const BossAttackDef* attack = boss.GetCurrentAttack();
	const bool rushing = boss.GetState() == Boss::State::Attack && attack && attack->type == BossAttackType::Rush;
	if (!rushing)
	{
		// 倒れている体や演出中の体が、歩いて押されて滑るのは変なので動かさない
		const bool planted = boss.IsCollapsed() || boss.IsBound() || boss.GetState() == Boss::State::PhaseShift;
		AddBody(boss.GetGameObject(), encounter.GetTuning().bodyRadius, planted ? 0.0f : std::clamp(tuning_.bossYield, 0.0f, kFullYield), Boss::kEdgeMargin);
	}
}

void BodySeparation::Solve(KCE::GameObject* player, bool playerPassing, float limit, float dt)
{
	const float maxStep = tuning_.pushSpeed * dt;
	Vector3 direction;

	// 敵同士。動きやすさの比で分ける
	for (size_t i = 0; i < count_; ++i)
	{
		for (size_t j = i + 1; j < count_; ++j)
		{
			Body& a = bodies_[i];
			Body& b = bodies_[j];
			const float overlap = GetOverlap(a.object->GetPosition(), b.object->GetPosition(), a.radius + b.radius, direction);
			const float totalYield = a.yield + b.yield;
			if (overlap <= 0.0f || totalYield <= 0.0f)
			{
				continue;
			}
			const float step = (std::min)(overlap, maxStep) / totalYield;
			MoveInside(*a.object, direction, -step * a.yield, limit - a.edgeMargin);
			MoveInside(*b.object, direction, step * b.yield, limit - b.edgeMargin);
		}
	}

	if (!player || playerPassing)
	{
		return;
	}
	// プレイヤーとの重なりは最後に離す（敵同士の押し合いで、体に入ったままにしない）
	for (size_t i = 0; i < count_; ++i)
	{
		Body& body = bodies_[i];
		const float overlap = GetOverlap(player->GetPosition(), body.object->GetPosition(), tuning_.playerRadius + body.radius, direction);
		if (overlap <= 0.0f)
		{
			continue;
		}
		const float step = (std::min)(overlap, maxStep);
		const float moved = MoveInside(*body.object, direction, step * body.yield, limit - body.edgeMargin);
		// 敵が動かなかった分（ボスの重さ・壁）は、プレイヤーが下がる
		if (step - moved > kDirectionEpsilon)
		{
			MoveInside(*player, direction, moved - step, limit);
		}
	}
}
