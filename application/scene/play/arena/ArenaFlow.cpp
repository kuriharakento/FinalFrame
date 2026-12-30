#include "ArenaFlow.h"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

#include "base/Logger.h"
#include "engine/base/PathManager.h"

ArenaFlowTuning::ArenaFlowTuning()
{
	Register("introSec", &introSec);
	Register("intervalSec", &intervalSec);
	Register("clearDelaySec", &clearDelaySec);
	Register("defeatDelaySec", &defeatDelaySec);
	Register("healBetweenWaves", &healBetweenWaves);
	Register("healBetweenGroups", &healBetweenGroups);
	Register("groupIntervalSec", &groupIntervalSec);
	// 表が読めなくても進めるように
	for (int wave = 1; wave <= static_cast<int>(kWaveCount); ++wave)
	{
		groups.push_back({ wave, 3 });
	}
}

bool ArenaFlowTuning::LoadGroups(const std::string& relativePath)
{
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(relativePath));
	const nlohmann::json json = input ? nlohmann::json::parse(input, nullptr, false) : nlohmann::json();
	if (!json.is_object() || !json.contains("groups") || !json["groups"].is_array() || json["groups"].empty())
	{
		KCE::Logger::Log("ArenaFlowTuning: " + relativePath + " を読めません（今の組のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	std::vector<ArenaWave> loaded;
	for (const nlohmann::json& item : json["groups"])
	{
		ArenaWave group;
		group.wave = std::clamp(item.value("wave", 1), 1, static_cast<int>(kWaveCount));
		group.soldiers = item.value("soldiers", 0);
		group.shields = item.value("shields", 0);
		group.rushers = item.value("rushers", 0);
		group.shooters = item.value("shooters", 0);
		group.tip = item.value("tip", std::string());
		loaded.push_back(std::move(group));
	}
	groups = std::move(loaded);
	return true;
}

void ArenaFlow::Start(const ArenaFlowTuning* tuning)
{
	tuning_ = tuning;
	state_ = State::Waiting;
	timer_ = tuning_ ? tuning_->introSec : 0.0f;
	nextGroup_ = 0;
}

ArenaFlowEvent ArenaFlow::Update(float dt, size_t aliveEnemies, bool playerDown, bool bossDefeated)
{
	ArenaFlowEvent event;
	if (!tuning_ || state_ == State::Done)
	{
		return event;
	}
	// 敗北はいつでも起きる（クリアが決まった後は除く）
	if (playerDown && state_ != State::Losing && state_ != State::Clearing)
	{
		state_ = State::Losing;
		timer_ = tuning_->defeatDelaySec;
	}

	timer_ = (std::max)(timer_ - dt, 0.0f);
	switch (state_)
	{
	case State::Waiting:
		if (timer_ > 0.0f)
		{
			break;
		}
		if (nextGroup_ < tuning_->groups.size())
		{
			event.type = ArenaFlowEvent::Type::SpawnWave;
			event.wave = &tuning_->groups[nextGroup_];
			event.number = event.wave->wave;
			event.firstOfWave = nextGroup_ == 0 || tuning_->groups[nextGroup_ - 1].wave != event.number;
			++nextGroup_;
			state_ = State::Fighting;
		}
		else
		{
			event.type = ArenaFlowEvent::Type::SpawnBoss;
			state_ = State::Boss;
		}
		break;
	case State::Fighting:
		if (aliveEnemies == 0)
		{
			state_ = State::Waiting;
			const bool last = nextGroup_ >= tuning_->groups.size();
			const int cleared = tuning_->groups[nextGroup_ - 1].wave;
			const bool sameWave = !last && tuning_->groups[nextGroup_].wave == cleared;
			timer_ = sameWave ? tuning_->groupIntervalSec : tuning_->intervalSec;
			if (!sameWave && !last)
			{
				event.type = ArenaFlowEvent::Type::WaveCleared;
				event.number = cleared;
			}
		}
		break;
	case State::Boss:
		if (bossDefeated)
		{
			state_ = State::Clearing;
			timer_ = tuning_->clearDelaySec;
		}
		break;
	case State::Clearing:
		if (timer_ <= 0.0f)
		{
			event.type = ArenaFlowEvent::Type::Cleared;
			state_ = State::Done;
		}
		break;
	case State::Losing:
		if (timer_ <= 0.0f)
		{
			event.type = ArenaFlowEvent::Type::Defeated;
			state_ = State::Done;
		}
		break;
	case State::Done:
		break;
	}
	return event;
}
