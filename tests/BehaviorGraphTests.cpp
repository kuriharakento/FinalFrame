#include "combat/behavior/BehaviorRunner.h"
#include "base/Logger.h"
#include "engine/base/PathManager.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>

// エンジン全体をリンクしないで済ませるための代わり
namespace KCE::Logger
{
void Log(const std::string& message, LogLevel)
{
	std::printf("[log] %s", message.c_str());
}
} // namespace KCE::Logger

namespace
{
constexpr std::array<std::string_view, 5> kParams = { "moveSpeed", "detectRange", "attackRange", "hitStunSec", "deathDelaySec" };
constexpr std::array<std::string_view, 1> kAttacks = { "punch" };
const BehaviorBindings kBindings = { kParams, kAttacks };

// assert は Release で消えるので、自前で落とす
void Check(bool ok, const char* what)
{
	if (!ok)
	{
		std::printf("FAILED: %s\n", what);
		std::exit(1);
	}
}

std::string NodeId(const BehaviorRunner& runner)
{
	return runner.GetCurrentNode() ? runner.GetCurrentNode()->id : "";
}

// 元の JSON を少し壊して、無効になる（落ちない）ことを見る
template<typename Edit>
void ExpectInvalid(const nlohmann::json& source, const char* what, Edit edit)
{
	nlohmann::json json = source;
	edit(json);
	BehaviorGraph graph;
	Check(!graph.Build(json, kBindings), what);
	Check(!graph.IsValid() && !graph.GetError().empty(), what);
	std::printf("ok: %s -> %s\n", what, graph.GetError().c_str());

	// 無効なグラフでは動き出さない（敵は旧実装へ回る）
	BehaviorRunner runner;
	runner.Start(graph);
	Check(!runner.IsRunning(), what);
}
} // namespace

int main(int argc, char** argv)
{
	Check(argc == 2, "usage: BehaviorGraphTests <application/Resources>");
	KCE::PathManager::SetApplicationResourceRoot(argv[1]);

	BehaviorGraph graph;
	Check(graph.Load("json/arena/behavior/noise_soldier.json", kBindings), "本物の JSON が読める");
	Check(graph.GetNodeCount() == 6 && graph.GetNode(1).editorX == 300.0f, "ノードの数と置き場所");

	// 遷移。待つ → 近づく → 予兆 → 判定 → 隙 → 近づく
	const std::array<BehaviorAttackTiming, 1> attacks = { { { 0.5f, 0.25f, 0.5f } } };
	const std::array<float, 5> params = { 3.0f, 40.0f, 2.0f, 0.25f, 0.125f };
	const float dt = 0.125f;
	BehaviorRunner runner;
	runner.Start(graph);
	const auto step = [&](float distance, float sec) { return runner.Update({ distance, params, attacks }, sec); };
	step(50.0f, dt);
	Check(NodeId(runner) == "idle", "遠いと待つ");
	Check(step(40.0f, dt).nodeChanged && NodeId(runner) == "chase", "detectRange ちょうどで追う");
	Check(step(3.0f, dt).speed == 3.0f, "速さは調整値から読む");
	Check(step(2.0f, dt).nodeChanged && runner.GetPhase() == BehaviorAttackPhase::Telegraph, "attackRange ちょうどで予兆");
	for (int i = 0; i < 3; ++i)
	{
		Check(!step(2.0f, dt).strikeStarted, "予兆の途中");
	}
	step(2.0f, 0.0f);
	Check(runner.GetElapsed() == 0.375f, "ヒットストップ中は進まない");
	Check(step(2.0f, dt).strikeStarted && runner.GetElapsed() == 0.0f, "予兆が終わって判定");
	Check(step(2.0f, dt).phase == BehaviorAttackPhase::Strike, "判定");
	Check(step(2.0f, dt).phase == BehaviorAttackPhase::Recovery, "隙");
	step(2.0f, 0.375f);
	Check(NodeId(runner) == "punch", "隙の途中");
	Check(step(2.0f, dt).nodeChanged && NodeId(runner) == "chase", "隙が終わって追う");

	// 割り込み。パリィ中は被弾で延びない
	Check(runner.RaiseEvent(BehaviorEvent::Hurt) && NodeId(runner) == "hit", "被弾");
	step(2.0f, dt);
	Check(runner.RaiseEvent(BehaviorEvent::Hurt) && runner.GetElapsed() == 0.0f, "のけぞり中の被弾は延びる");
	Check(runner.RaiseEvent(BehaviorEvent::Parried, 1.0f) && NodeId(runner) == "parried", "パリィ");
	step(2.0f, 0.875f);
	Check(!runner.RaiseEvent(BehaviorEvent::Hurt) && NodeId(runner) == "parried", "パリィ中の被弾は受けない");
	Check(step(2.0f, dt).nodeChanged && NodeId(runner) == "chase", "合図の秒で明ける");
	Check(runner.RaiseEvent(BehaviorEvent::Killed) && NodeId(runner) == "dead", "撃破");
	Check(!runner.RaiseEvent(BehaviorEvent::Hurt) && !runner.RaiseEvent(BehaviorEvent::Parried, 1.0f), "倒れたら何も受けない");
	Check(step(2.0f, dt).timerDone, "deathDelaySec で砕ける");

	// 壊れた JSON
	std::ifstream input(KCE::PathManager::ResolveApplicationResource("json/arena/behavior/noise_soldier.json"));
	const nlohmann::json source = nlohmann::json::parse(input);
	Check(!graph.Load("json/arena/behavior/no_such_file.json", kBindings) && !graph.IsValid(), "ファイルが無い");
	ExpectInvalid(source, "途中で切れた文字列", [](nlohmann::json& j) { j = nlohmann::json::parse("{ \"nodes\": [", nullptr, false); });
	ExpectInvalid(source, "配列だけ", [](nlohmann::json& j) { j = nlohmann::json::array(); });
	ExpectInvalid(source, "版が違う", [](nlohmann::json& j) { j["version"] = 2; });
	ExpectInvalid(source, "ノードが無い", [](nlohmann::json& j) { j.erase("nodes"); });
	ExpectInvalid(source, "ノードが文字列", [](nlohmann::json& j) { j["nodes"][0] = "idle"; });
	ExpectInvalid(source, "id が数", [](nlohmann::json& j) { j["nodes"][0]["id"] = 3; });
	ExpectInvalid(source, "id が重なる", [](nlohmann::json& j) { j["nodes"][1]["id"] = "idle"; });
	ExpectInvalid(source, "知らない type", [](nlohmann::json& j) { j["nodes"][0]["type"] = "Dance"; });
	ExpectInvalid(source, "知らない調整値", [](nlohmann::json& j) { j["nodes"][1]["speed"] = "$fast"; });
	ExpectInvalid(source, "大きすぎる数", [](nlohmann::json& j) { j["nodes"][1]["speed"] = 1e300; });
	ExpectInvalid(source, "知らない攻撃", [](nlohmann::json& j) { j["nodes"][2]["attack"] = "kick"; });
	ExpectInvalid(source, "無いノードへの線", [](nlohmann::json& j) { j["edges"][0]["to"] = "nowhere"; });
	ExpectInvalid(source, "条件が文字列", [](nlohmann::json& j) { j["edges"][0]["when"] = "Distance"; });
	ExpectInvalid(source, "無いノードへの割り込み", [](nlohmann::json& j) { j["interrupts"][0]["to"] = "nowhere"; });
	ExpectInvalid(source, "割り込みの from に無いノード", [](nlohmann::json& j) { j["interrupts"][2]["from"][0] = "nowhere"; });
	ExpectInvalid(source, "割り込みの from に Die", [](nlohmann::json& j) { j["interrupts"][2]["from"][0] = "dead"; });
	ExpectInvalid(source, "start が無い", [](nlohmann::json& j) { j.erase("start"); });
	ExpectInvalid(source, "Killed が無い", [](nlohmann::json& j) { j["interrupts"].erase(0); });
	ExpectInvalid(source, "Die から出る線", [](nlohmann::json& j) { j["edges"][0]["from"] = "dead"; });
	ExpectInvalid(source, "ノードが多すぎる", [](nlohmann::json& j) {
		for (size_t i = 0; i < BehaviorGraph::kMaxNodes; ++i)
		{
			j["nodes"].push_back({ { "id", "n" + std::to_string(i) }, { "type", "Wait" } });
		}
	});
	std::puts("BehaviorGraphTests: PASS");
	return 0;
}
