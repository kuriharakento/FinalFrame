// 旧実装とグラフのノイズ兵に同じ入力を流して、毎フレームの結果がビット単位で同じかを調べる。
// 色は描画部品が要るので、ここでは比べられない。
#include "combat/NoiseSoldier.h"
#include "engine/base/PathManager.h"
#include "engine/time/TimeManager.h"
#include "feedback/GameClockNames.h"
#include "feedback/HitFeedbackPlayer.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "gameobject/manager/GameObjectManager.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>

namespace
{
using KCE::Vector3;

constexpr int kFrames = 200000;
constexpr float kArenaLimit = 14.0f;
// ループは数マイクロ秒で回るので、時計の倍率で 1/60 秒くらいまで伸ばす
constexpr float kTargetDt = 1.0f / 60.0f;

/** @brief 1フレームの結果。全部そのまま比べる */
struct Snapshot
{
	int state = 0;
	int hp = 0;
	int threat = 0;
	int playerHit = 0;
	int shatter = 0;
	float timeToActive = 0.0f;
	float radius = 0.0f;
	Vector3 center = {};
	Vector3 hitDirection = {};
	Vector3 position = {};
	Vector3 rotation = {};
	Vector3 scale = {};
	Vector3 velocity = {};
};

Snapshot Take(NoiseSoldier& s, const NoiseSoldierTuning& tuning)
{
	Snapshot out;
	out.state = static_cast<int>(s.GetState());
	out.hp = s.GetHp();
	out.threat = s.GetThreat(tuning, out.timeToActive, out.center, out.radius) ? 1 : 0;
	out.playerHit = s.ConsumePlayerHit(out.hitDirection) ? 1 : 0;
	Vector3 shatterPosition;
	out.shatter = s.ConsumeShatter(shatterPosition) ? 1 : 0;
	const KCE::GameObject* object = s.GetGameObject();
	out.position = object->GetPosition();
	out.rotation = object->GetRotation();
	out.scale = object->GetScale();
	out.velocity = object->GetComponent<KCE::GameObjectComponent::PhysicsComponent>()->GetMovementVelocity();
	return out;
}

// エンジンのシングルトンの片付けは、描画なしだと順番が揃わず落ちるので、飛ばして終わる
[[noreturn]] void Finish(int code)
{
	std::fflush(stdout);
	std::_Exit(code);
}
} // namespace

int main(int argc, char** argv)
{
	if (argc != 2)
	{
		return 1;
	}
	KCE::PathManager::SetApplicationResourceRoot(argv[1]);
	KCE::TimeManager& time = KCE::TimeManager::GetInstance();
	time.CreateClock(std::string(GameClockNames::kEnemy));
	KCE::GameObjectManager* manager = KCE::GameObjectManager::GetInstance();
	const auto feedback = std::make_unique<HitFeedbackPlayer>();

	// Field 経由で、旧とグラフの2組を作る（JSON の読み込みと切り替えも本物を通す）
	const auto oldField = std::make_unique<NoiseSoldierField>();
	const auto newField = std::make_unique<NoiseSoldierField>();
	oldField->Initialize(manager, feedback.get(), kArenaLimit);
	newField->Initialize(manager, feedback.get(), kArenaLimit);
	oldField->GetTuning().useBehaviorGraph = false;
	newField->GetTuning().useBehaviorGraph = true;
	const Vector3 origin = { 5.0f, 0.0f, 5.0f };
	oldField->Spawn(origin);
	newField->Spawn(origin);
	NoiseSoldier& a = oldField->GetSoldier(0);
	NoiseSoldier& b = newField->GetSoldier(0);
	if (a.GetBehaviorRunner().IsRunning() || !b.GetBehaviorRunner().IsRunning())
	{
		std::printf("FAILED: 切り替えが効いていない（旧 %s / グラフ %s）\n", a.GetStateName(), b.GetStateName());
		Finish(1);
	}

	std::mt19937 random(20261223u);
	const auto unit = [&] { return std::uniform_real_distribution<float>(0.0f, 1.0f)(random); };
	Vector3 player = { 0.0f, 0.0f, 0.0f };
	std::array<int, 7> stateFrames{};
	int hits = 0;
	int kills = 0;
	int parries = 0;
	int negated = 0;
	for (int frame = 0; frame < kFrames; ++frame)
	{
		// 時計。たまにヒットストップ（0）、長いフレームも混ぜる
		const float real = (std::max)(time.GetRealDeltaTime(KCE::ClockId{}), 1e-7f);
		const float target = unit() < 0.05f ? 0.0f : kTargetDt * (0.3f + unit() * 2.0f);
		time.SetTimeScale(GameClockNames::kEnemy, (std::min)(target / real, 1e5f));
		time.Update();

		// プレイヤーはうろうろしつつ、敵のほうへ寄っていく
		const Vector3 enemy = a.GetPosition();
		player.x += (unit() - 0.5f) * 0.4f + (enemy.x - player.x) * 0.01f;
		player.z += (unit() - 0.5f) * 0.4f + (enemy.z - player.z) * 0.01f;
		if (unit() < 0.002f)
		{
			player = { (unit() - 0.5f) * 100.0f, 0.0f, (unit() - 0.5f) * 100.0f };
		}
		// 調整値が途中で変わる（攻撃エディタ・チュートリアルの的）
		if (unit() < 0.003f)
		{
			const bool dummy = unit() < 0.2f;
			for (NoiseSoldierField* field : { oldField.get(), newField.get() })
			{
				field->GetTuning().detectRange = dummy ? 0.0f : 40.0f;
				field->GetTuning().attackRange = dummy ? -1.0f : 2.2f;
				field->GetTuning().moveSpeed = dummy ? 0.0f : 3.0f;
			}
			const float telegraph = unit() < 0.1f ? 0.0f : 0.2f + unit() * 1.5f;
			const float active = unit() * 0.4f;
			const float recovery = unit();
			for (NoiseSoldierField* field : { oldField.get(), newField.get() })
			{
				field->GetTuning().telegraphSec = telegraph;
				field->GetTuning().attackActiveSec = active;
				field->GetTuning().attackRecoverySec = recovery;
			}
		}

		// 外からの口。シーンと同じで、どのフレームでも来る
		const float action = unit();
		int resultA = -1;
		int resultB = -1;
		if (action < 0.008f)
		{
			const int damage = 5 + static_cast<int>(unit() * 15.0f);
			resultA = static_cast<int>(a.TakeHit(oldField->GetTuning(), damage));
			resultB = static_cast<int>(b.TakeHit(newField->GetTuning(), damage));
			const Vector3 knock = { (unit() - 0.5f) * 20.0f, 0.0f, (unit() - 0.5f) * 20.0f };
			for (NoiseSoldier* s : { &a, &b })
			{
				s->GetGameObject()->GetComponent<KCE::GameObjectComponent::PhysicsComponent>()->SetExternalVelocity(knock);
			}
		}
		else if (action < 0.03f && a.IsAttacking())
		{
			// 0 秒は「通常ののけぞり」になる端の場合
			const float stun = unit() < 0.1f ? 0.0f : unit() * 2.0f;
			a.ApplyParryBreak(stun);
			b.ApplyParryBreak(stun);
			++parries;
		}
		else if (action < 0.05f && a.IsAttacking())
		{
			a.NegateCurrentAttack();
			b.NegateCurrentAttack();
			++negated;
		}

		a.Update(oldField->GetTuning(), player, kArenaLimit);
		b.Update(newField->GetTuning(), player, kArenaLimit);
		const Snapshot sa = Take(a, oldField->GetTuning());
		const Snapshot sb = Take(b, newField->GetTuning());
		if (resultA != resultB || std::memcmp(&sa, &sb, sizeof(Snapshot)) != 0)
		{
			std::printf("FAILED: frame %d  %s / %s  pos (%f,%f) / (%f,%f)\n", frame, a.GetStateName(), b.GetStateName(), sa.position.x, sa.position.z, sb.position.x, sb.position.z);
			Finish(1);
		}
		++stateFrames[static_cast<size_t>(sa.state)];
		hits += sa.playerHit;
		if (sa.shatter)
		{
			++kills;
			a.Despawn(*feedback);
			b.Despawn(*feedback);
			oldField->Spawn(origin);
			newField->Spawn(origin);
		}
		a.GetGameObject()->Update();
		b.GetGameObject()->Update();
	}
	std::printf("frames %d  hits %d  kills %d  parries %d  negated %d\n", kFrames, hits, kills, parries, negated);
	for (size_t i = 0; i < stateFrames.size(); ++i)
	{
		std::printf("  state %d: %d frames\n", static_cast<int>(i), stateFrames[i]);
	}
	// どれか1つでも通っていなければ、比べたことにならない
	for (size_t i = 1; i < stateFrames.size(); ++i)
	{
		if (stateFrames[i] == 0)
		{
			std::puts("FAILED: 通っていない状態がある");
			Finish(1);
		}
	}
	if (hits == 0 || kills == 0 || parries == 0 || negated == 0)
	{
		std::puts("FAILED: 起きていない出来事がある");
		Finish(1);
	}
	std::puts("NoiseSoldierBehaviorTests: PASS");
	Finish(0);
}
