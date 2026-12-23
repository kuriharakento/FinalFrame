#include "BehaviorDebugUi.h"

#include "BehaviorRunner.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
#ifdef USE_IMGUI
// 使えないグラフの文字の色
constexpr ImVec4 kErrorColor = { 1.0f, 0.4f, 0.3f, 1.0f };

const char* GetPhaseLabel(BehaviorAttackPhase phase)
{
	switch (phase)
	{
	case BehaviorAttackPhase::None: return "";
	case BehaviorAttackPhase::Telegraph: return "（予兆）";
	case BehaviorAttackPhase::Strike: return "（判定）";
	case BehaviorAttackPhase::Recovery: return "（隙）";
	}
	return "";
}
#endif
} // namespace

void BehaviorDebugUi::DrawGraphStatus([[maybe_unused]] const BehaviorGraph& graph)
{
#ifdef USE_IMGUI
	if (graph.IsValid())
	{
		ImGui::Text("グラフ: 使える（ノード %d  線 %d  割り込み %d）", static_cast<int>(graph.GetNodeCount()), static_cast<int>(graph.GetEdgeCount()), static_cast<int>(graph.GetInterruptCount()));
	}
	else
	{
		ImGui::TextColored(kErrorColor, "グラフ: 使えない（旧実装で動く）  %s", graph.GetError().c_str());
	}
#endif
}

void BehaviorDebugUi::DrawRunner([[maybe_unused]] const char* name, [[maybe_unused]] int index, [[maybe_unused]] const BehaviorRunner& runner)
{
#ifdef USE_IMGUI
	const BehaviorNode* node = runner.GetCurrentNode();
	if (!node)
	{
		ImGui::Text("  %s%d: 旧実装", name, index);
		return;
	}
	const BehaviorNode* previous = runner.GetPreviousNode();
	ImGui::Text("  %s%d: %s [%s]%s  %.2f 秒  （前: %s）", name, index, node->id.c_str(), BehaviorGraph::GetTypeName(node->type), GetPhaseLabel(runner.GetPhase()), runner.GetElapsed(), previous ? previous->id.c_str() : "-");
#endif
}
