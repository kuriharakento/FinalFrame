#include "BehaviorRunner.h"

#include <algorithm>

namespace
{
// 0 割りを避ける秒の下限（NoiseSoldier の予兆の計算と同じ値。ずれると1フレーム違ってくる）
constexpr float kMinDuration = 1e-4f;
} // namespace

void BehaviorRunner::Start(const BehaviorGraph& graph)
{
	Stop();
	if (!graph.IsValid())
	{
		return;
	}
	graph_ = &graph;
	Enter(graph.GetStart());
	hasPrevious_ = false;
}

void BehaviorRunner::Stop()
{
	*this = BehaviorRunner{};
}

void BehaviorRunner::Enter(size_t node)
{
	previous_ = current_;
	hasPrevious_ = true;
	current_ = node;
	elapsed_ = 0.0f;
	phase_ = graph_->GetNode(node).type == BehaviorNodeType::Attack ? BehaviorAttackPhase::Telegraph : BehaviorAttackPhase::None;
}

float BehaviorRunner::Resolve(const BehaviorValue& value, const BehaviorContext& context) const
{
	if (value.param == BehaviorValue::kLiteral)
	{
		return value.literal;
	}
	if (value.param == BehaviorValue::kEventSec)
	{
		return eventSec_;
	}
	const size_t i = static_cast<size_t>(value.param);
	return i < context.params.size() ? context.params[i] : 0.0f;
}

bool BehaviorRunner::IsMet(const BehaviorEdge& edge, const BehaviorContext& context, bool timerDone, bool attackDone) const
{
	switch (edge.condition)
	{
	case BehaviorConditionType::Always:
		return true;
	case BehaviorConditionType::Distance:
		return (!edge.hasMin || context.distance >= Resolve(edge.minDistance, context)) && (!edge.hasMax || context.distance <= Resolve(edge.maxDistance, context));
	case BehaviorConditionType::TimerDone:
		return timerDone;
	case BehaviorConditionType::AttackDone:
		return attackDone;
	case BehaviorConditionType::Count:
		break;
	}
	return false;
}

BehaviorStep BehaviorRunner::Update(const BehaviorContext& context, float dt)
{
	BehaviorStep step;
	if (!graph_)
	{
		return step;
	}
	elapsed_ += dt;
	const BehaviorNode& node = graph_->GetNode(current_);

	// 攻撃の区間。判定と隙は同じ時計で数える（調整値を途中で変えても、その場で追いつく）
	bool telegraphDone = false;
	bool attackDone = false;
	if (node.type == BehaviorNodeType::Attack)
	{
		const size_t attack = static_cast<size_t>(node.attack);
		const BehaviorAttackTiming timing = attack < context.attacks.size() ? context.attacks[attack] : BehaviorAttackTiming{};
		if (phase_ == BehaviorAttackPhase::Telegraph)
		{
			telegraphDone = elapsed_ / (std::max)(timing.telegraphSec, kMinDuration) >= 1.0f;
		}
		else
		{
			phase_ = elapsed_ < timing.activeSec ? BehaviorAttackPhase::Strike : BehaviorAttackPhase::Recovery;
			attackDone = phase_ == BehaviorAttackPhase::Recovery && elapsed_ >= timing.activeSec + timing.recoverySec;
		}
	}

	step.type = node.type;
	step.phase = phase_;
	step.speed = node.type == BehaviorNodeType::Approach ? Resolve(node.speed, context) : 0.0f;
	step.timerDone = node.hasSeconds && elapsed_ >= Resolve(node.seconds, context);

	for (size_t i = 0; i < graph_->GetEdgeCount(); ++i)
	{
		const BehaviorEdge& edge = graph_->GetEdge(i);
		if (edge.from == current_ && IsMet(edge, context, step.timerDone, attackDone))
		{
			Enter(edge.to);
			step.nodeChanged = true;
			return step;
		}
	}
	if (telegraphDone)
	{
		phase_ = BehaviorAttackPhase::Strike;
		elapsed_ = 0.0f;
		step.strikeStarted = true;
	}
	return step;
}

bool BehaviorRunner::RaiseEvent(BehaviorEvent event, float eventSec)
{
	if (!graph_)
	{
		return false;
	}
	for (size_t i = 0; i < graph_->GetInterruptCount(); ++i)
	{
		const BehaviorInterrupt& interrupt = graph_->GetInterrupt(i);
		if (interrupt.event == event && (interrupt.fromMask & (1u << current_)) != 0)
		{
			eventSec_ = eventSec;
			Enter(interrupt.to);
			return true;
		}
	}
	return false;
}
