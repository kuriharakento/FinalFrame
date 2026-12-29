#include "LoadPump.h"

#include <chrono>
#include <utility>
#include <vector>

#include "RiftPassage.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"

namespace
{
using Clock = std::chrono::steady_clock;
// 絵と絵の間。出すのに最大1コマ待つので、0.1秒より短くしておく
constexpr float kIntervalSec = 0.06f;
// まとめて壊す数。壊すのは1個 2ms 弱
constexpr size_t kReleaseBatch = 8;

std::function<void(RiftPassage&)> presenter;
// 所有しない（Begin から End の間だけ指す）
RiftPassage* active = nullptr;
Clock::time_point last;
}

namespace LoadPump
{
void SetPresenter(std::function<void(RiftPassage&)> present)
{
	presenter = std::move(present);
}

void Begin(RiftPassage& passage)
{
	active = &passage;
	last = Clock::now();
}

void Tick()
{
	if (!active || !presenter)
	{
		return;
	}
	const float elapsed = std::chrono::duration<float>(Clock::now() - last).count();
	if (elapsed < kIntervalSec)
	{
		return;
	}
	last = Clock::now();
	active->Drift(elapsed);
	presenter(*active);
}

void End()
{
	active = nullptr;
}

void ReleaseSceneObjects()
{
	if (!active)
	{
		return;
	}
	auto* manager = KCE::GameObjectManager::GetInstance();
	// Unregister が一覧を書き換えるので、先に写す
	const std::vector<KCE::GameObject*> objects = manager->GetGameObjects();
	size_t removed = 0;
	for (KCE::GameObject* object : objects)
	{
		if (object->IsPersistent())
		{
			continue;
		}
		manager->Unregister(object);
		if (++removed % kReleaseBatch == 0)
		{
			manager->FlushPendingDestroy();
			Tick();
		}
	}
	manager->FlushPendingDestroy();
}
}
