#include "ArenaFlow.h"

#include <algorithm>

ArenaFlowTuning::ArenaFlowTuning()
{
	Register("introSec", &introSec);
	Register("intervalSec", &intervalSec);
	Register("clearDelaySec", &clearDelaySec);
	Register("defeatDelaySec", &defeatDelaySec);
	Register("healBetweenWaves", &healBetweenWaves);
	Register("shieldEvery", &shieldEvery);
	Register("wave1Soldiers", &wave1Soldiers);
	Register("wave1Rushers", &wave1Rushers);
	Register("wave1Shooters", &wave1Shooters);
	Register("wave2Soldiers", &wave2Soldiers);
	Register("wave2Rushers", &wave2Rushers);
	Register("wave2Shooters", &wave2Shooters);
	Register("wave3Soldiers", &wave3Soldiers);
	Register("wave3Rushers", &wave3Rushers);
	Register("wave3Shooters", &wave3Shooters);
}

ArenaWave ArenaFlowTuning::GetWave(size_t index) const
{
	const ArenaWave waves[kWaveCount] = {
		{ wave1Soldiers, wave1Rushers, wave1Shooters },
		{ wave2Soldiers, wave2Rushers, wave2Shooters },
		{ wave3Soldiers, wave3Rushers, wave3Shooters },
	};
	return waves[(std::min)(index, kWaveCount - 1)];
}

void ArenaFlow::Start(const ArenaFlowTuning* tuning)
{
	tuning_ = tuning;
	state_ = State::Waiting;
	timer_ = tuning_ ? tuning_->introSec : 0.0f;
	nextWave_ = 0;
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
		if (nextWave_ < ArenaFlowTuning::kWaveCount)
		{
			event.type = ArenaFlowEvent::Type::SpawnWave;
			event.wave = tuning_->GetWave(nextWave_);
			event.number = static_cast<int>(++nextWave_);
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
			timer_ = tuning_->intervalSec;
			if (nextWave_ < ArenaFlowTuning::kWaveCount)
			{
				event.type = ArenaFlowEvent::Type::WaveCleared;
				event.number = static_cast<int>(nextWave_);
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
