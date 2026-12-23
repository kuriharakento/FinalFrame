#include "BehaviorGraph.h"

#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

#include "base/Logger.h"
#include "engine/base/PathManager.h"

namespace
{
// 読める JSON の版
constexpr int kVersion = 1;
// 調整値の名前の頭に付ける印
constexpr char kParamPrefix = '$';
// 合図と一緒に届いた秒を読む名前
constexpr std::string_view kEventSecName = "eventSec";

// JSON での名前。並びは enum と同じ
constexpr std::array<const char*, static_cast<size_t>(BehaviorNodeType::Count)> kNodeTypeNames = { "Wait", "Approach", "Attack", "HitStun", "Die" };
constexpr std::array<const char*, static_cast<size_t>(BehaviorConditionType::Count)> kConditionNames = { "Always", "Distance", "TimerDone", "AttackDone" };
constexpr std::array<const char*, static_cast<size_t>(BehaviorEvent::Count)> kEventNames = { "Hurt", "Killed", "Parried" };

template<typename Names>
int IndexOf(const Names& names, std::string_view name)
{
	for (size_t i = 0; i < names.size(); ++i)
	{
		if (name == names[i])
		{
			return static_cast<int>(i);
		}
	}
	return -1;
}

// 文字列の項目を読む。無い・型が違うなら空
std::string ReadString(const nlohmann::json& json, const char* key)
{
	if (!json.is_object())
	{
		return {};
	}
	const auto it = json.find(key);
	return it != json.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

// 配列の項目を探す。無い・型が違うなら nullptr
const nlohmann::json* FindArray(const nlohmann::json& json, const char* key)
{
	const auto it = json.find(key);
	return it != json.end() && it->is_array() ? &*it : nullptr;
}
} // namespace

const char* BehaviorGraph::GetTypeName(BehaviorNodeType type)
{
	const size_t i = static_cast<size_t>(type);
	return i < kNodeTypeNames.size() ? kNodeTypeNames[i] : "?";
}

bool BehaviorGraph::Load(const std::string& relativePath, const BehaviorBindings& bindings)
{
	bool ok = false;
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(relativePath));
	if (!input)
	{
		*this = BehaviorGraph{};
		Fail("ファイルを開けない");
	}
	else
	{
		// 壊れた JSON は例外にせず、discarded（object でない）として受ける
		ok = Build(nlohmann::json::parse(input, nullptr, false), bindings);
	}
	if (!ok)
	{
		KCE::Logger::Log("BehaviorGraph: " + relativePath + " は使えません（旧実装で動かす）: " + error_ + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	WarnSuspicious();
	return true;
}

bool BehaviorGraph::Build(const nlohmann::json& json, const BehaviorBindings& bindings)
{
	*this = BehaviorGraph{};
	valid_ = Parse(json, bindings) && Validate();
	return valid_;
}

bool BehaviorGraph::Fail(const std::string& reason)
{
	error_ = reason;
	return false;
}

int BehaviorGraph::FindNode(std::string_view id) const
{
	for (size_t i = 0; i < nodeCount_; ++i)
	{
		if (nodes_[i].id == id)
		{
			return static_cast<int>(i);
		}
	}
	return -1;
}

bool BehaviorGraph::Parse(const nlohmann::json& json, const BehaviorBindings& bindings)
{
	if (!json.is_object())
	{
		return Fail("JSON として読めない");
	}
	const auto version = json.find("version");
	if (version == json.end() || !version->is_number_integer() || *version != kVersion)
	{
		return Fail("version が 1 ではない");
	}

	// 線がノードの名前を引くので、ノードを先に全部読む
	const nlohmann::json* nodes = FindArray(json, "nodes");
	if (!nodes || nodes->empty())
	{
		return Fail("nodes が無い");
	}
	for (const nlohmann::json& node : *nodes)
	{
		if (!ParseNode(node, bindings))
		{
			return false;
		}
	}
	if (const nlohmann::json* edges = FindArray(json, "edges"))
	{
		for (const nlohmann::json& edge : *edges)
		{
			if (!ParseEdge(edge, bindings))
			{
				return false;
			}
		}
	}
	if (const nlohmann::json* interrupts = FindArray(json, "interrupts"))
	{
		for (const nlohmann::json& interrupt : *interrupts)
		{
			if (!ParseInterrupt(interrupt))
			{
				return false;
			}
		}
	}

	const std::string startId = ReadString(json, "start");
	const int start = FindNode(startId);
	if (start < 0)
	{
		return Fail("start のノードが無い: " + startId);
	}
	start_ = static_cast<size_t>(start);
	return true;
}

bool BehaviorGraph::ParseValue(const nlohmann::json& json, const char* key, const BehaviorBindings& bindings, BehaviorValue& out, bool& outFound)
{
	const auto it = json.find(key);
	outFound = it != json.end();
	if (!outFound)
	{
		return true;
	}
	if (it->is_number())
	{
		out.literal = it->get<float>();
		out.param = BehaviorValue::kLiteral;
		return std::isfinite(out.literal) ? true : Fail(std::string(key) + " の数が大きすぎる");
	}
	if (it->is_string())
	{
		const std::string text = it->get<std::string>();
		if (!text.empty() && text.front() == kParamPrefix)
		{
			const std::string_view name = std::string_view(text).substr(1);
			out.param = name == kEventSecName ? BehaviorValue::kEventSec : IndexOf(bindings.params, name);
			if (out.param != BehaviorValue::kLiteral)
			{
				return true;
			}
		}
		return Fail(std::string(key) + " の名前が分からない: " + text);
	}
	return Fail(std::string(key) + " は数か \"$名前\" で書く");
}

bool BehaviorGraph::ParseNode(const nlohmann::json& json, const BehaviorBindings& bindings)
{
	if (nodeCount_ >= kMaxNodes)
	{
		return Fail("ノードが多すぎる（上限 " + std::to_string(kMaxNodes) + "）");
	}
	BehaviorNode node;
	node.id = ReadString(json, "id");
	if (node.id.empty())
	{
		return Fail("id の無いノードがある");
	}
	if (FindNode(node.id) >= 0)
	{
		return Fail("ノードの id が重なっている: " + node.id);
	}
	const std::string typeName = ReadString(json, "type");
	const int type = IndexOf(kNodeTypeNames, typeName);
	if (type < 0)
	{
		return Fail("ノード " + node.id + " の type が分からない: " + typeName);
	}
	node.type = static_cast<BehaviorNodeType>(type);

	bool hasSpeed = false;
	if (!ParseValue(json, "seconds", bindings, node.seconds, node.hasSeconds) || !ParseValue(json, "speed", bindings, node.speed, hasSpeed))
	{
		return Fail("ノード " + node.id + ": " + error_);
	}
	if ((node.type == BehaviorNodeType::HitStun || node.type == BehaviorNodeType::Die) && !node.hasSeconds)
	{
		return Fail("ノード " + node.id + " に seconds が要る");
	}
	if (node.type == BehaviorNodeType::Approach && !hasSpeed)
	{
		return Fail("ノード " + node.id + " に speed が要る");
	}
	if (node.type == BehaviorNodeType::Attack)
	{
		const std::string attackName = ReadString(json, "attack");
		node.attack = IndexOf(bindings.attacks, attackName);
		if (node.attack < 0)
		{
			return Fail("ノード " + node.id + " の攻撃が無い: " + attackName);
		}
	}

	// 置き場所は見た目だけなので、無くても・おかしくても気にしない
	const auto editor = json.find("editor");
	if (editor != json.end() && editor->is_object())
	{
		const auto x = editor->find("x");
		const auto y = editor->find("y");
		node.editorX = x != editor->end() && x->is_number() ? x->get<float>() : 0.0f;
		node.editorY = y != editor->end() && y->is_number() ? y->get<float>() : 0.0f;
	}
	nodes_[nodeCount_++] = std::move(node);
	return true;
}

bool BehaviorGraph::ParseEdge(const nlohmann::json& json, const BehaviorBindings& bindings)
{
	if (edgeCount_ >= kMaxEdges)
	{
		return Fail("線が多すぎる（上限 " + std::to_string(kMaxEdges) + "）");
	}
	const std::string fromId = ReadString(json, "from");
	const std::string toId = ReadString(json, "to");
	const std::string label = "線 " + fromId + " → " + toId;
	const int from = FindNode(fromId);
	const int to = FindNode(toId);
	if (from < 0 || to < 0)
	{
		return Fail(label + " のノードが無い");
	}
	BehaviorEdge edge;
	edge.from = static_cast<std::uint8_t>(from);
	edge.to = static_cast<std::uint8_t>(to);

	const auto when = json.find("when");
	if (when != json.end())
	{
		const std::string typeName = ReadString(*when, "type");
		const int type = IndexOf(kConditionNames, typeName);
		if (type < 0)
		{
			return Fail(label + " の条件が分からない: " + typeName);
		}
		edge.condition = static_cast<BehaviorConditionType>(type);
		if (edge.condition == BehaviorConditionType::Distance)
		{
			if (!ParseValue(*when, "min", bindings, edge.minDistance, edge.hasMin) || !ParseValue(*when, "max", bindings, edge.maxDistance, edge.hasMax))
			{
				return Fail(label + ": " + error_);
			}
			if (!edge.hasMin && !edge.hasMax)
			{
				return Fail(label + " の Distance に min か max が要る");
			}
		}
	}
	edges_[edgeCount_++] = edge;
	return true;
}

bool BehaviorGraph::ParseInterrupt(const nlohmann::json& json)
{
	if (interruptCount_ >= kMaxInterrupts)
	{
		return Fail("割り込みが多すぎる（上限 " + std::to_string(kMaxInterrupts) + "）");
	}
	const std::string toId = ReadString(json, "to");
	const std::string label = "割り込み → " + toId;
	const int to = FindNode(toId);
	if (to < 0)
	{
		return Fail(label + " のノードが無い");
	}
	const auto when = json.find("when");
	const std::string eventName = when != json.end() ? ReadString(*when, "type") : std::string{};
	const int event = IndexOf(kEventNames, eventName);
	if (event < 0)
	{
		return Fail(label + " の合図が分からない: " + eventName);
	}
	BehaviorInterrupt interrupt;
	interrupt.to = static_cast<std::uint8_t>(to);
	interrupt.event = static_cast<BehaviorEvent>(event);

	// from は "any" か、ノードの id の配列
	const auto from = json.find("from");
	if (from != json.end() && from->is_string() && *from == "any")
	{
		for (size_t i = 0; i < nodeCount_; ++i)
		{
			// 倒れたあとは、もう何も受けない
			interrupt.fromMask |= nodes_[i].type != BehaviorNodeType::Die ? 1u << i : 0u;
		}
	}
	else if (from != json.end() && from->is_array())
	{
		for (const nlohmann::json& id : *from)
		{
			const int node = id.is_string() ? FindNode(id.get<std::string>()) : -1;
			if (node < 0)
			{
				return Fail(label + " の from に無いノードがある");
			}
			if (nodes_[static_cast<size_t>(node)].type == BehaviorNodeType::Die)
			{
				return Fail(label + " の from に Die は入れられない");
			}
			interrupt.fromMask |= 1u << node;
		}
	}
	else
	{
		return Fail(label + " の from は \"any\" か id の配列で書く");
	}
	interrupts_[interruptCount_++] = interrupt;
	return true;
}

bool BehaviorGraph::Validate()
{
	if (nodes_[start_].type == BehaviorNodeType::Die)
	{
		return Fail("start が Die になっている");
	}
	for (size_t i = 0; i < edgeCount_; ++i)
	{
		const BehaviorEdge& edge = edges_[i];
		const BehaviorNode& from = nodes_[edge.from];
		const std::string label = "線 " + from.id + " → " + nodes_[edge.to].id;
		if (from.type == BehaviorNodeType::Die)
		{
			return Fail(label + ": Die からは出られない");
		}
		if (edge.condition == BehaviorConditionType::TimerDone && !from.hasSeconds)
		{
			return Fail(label + ": TimerDone には、元のノードの seconds が要る");
		}
		if (edge.condition == BehaviorConditionType::AttackDone && from.type != BehaviorNodeType::Attack)
		{
			return Fail(label + ": AttackDone は Attack からだけ使える");
		}
	}

	// HP 0 の敵が動き続けないように、生きているノード全部から Die へ行けることを求める
	for (size_t i = 0; i < nodeCount_; ++i)
	{
		if (nodes_[i].type == BehaviorNodeType::Die)
		{
			continue;
		}
		bool handled = false;
		for (size_t k = 0; k < interruptCount_ && !handled; ++k)
		{
			const BehaviorInterrupt& interrupt = interrupts_[k];
			if (interrupt.event == BehaviorEvent::Killed && (interrupt.fromMask & (1u << i)) != 0)
			{
				// 先に書いた割り込みが勝つので、最初の1つの行き先だけを見る
				if (nodes_[interrupt.to].type != BehaviorNodeType::Die)
				{
					return Fail("Killed の行き先が Die ではない: " + nodes_[i].id);
				}
				handled = true;
			}
		}
		if (!handled)
		{
			return Fail("Killed の割り込みが無いノードがある: " + nodes_[i].id);
		}
	}
	for (size_t k = 0; k < interruptCount_; ++k)
	{
		if (interrupts_[k].event != BehaviorEvent::Killed && nodes_[interrupts_[k].to].type == BehaviorNodeType::Die)
		{
			return Fail("Die へ行けるのは Killed だけ");
		}
	}
	for (size_t i = 0; i < edgeCount_; ++i)
	{
		if (nodes_[edges_[i].to].type == BehaviorNodeType::Die)
		{
			return Fail("Die へは線でつなげない（Killed の割り込みを使う）");
		}
	}
	return true;
}

void BehaviorGraph::WarnSuspicious() const
{
	// どこからも来ないノード・出口の無いノード。動きはするので、知らせるだけ
	for (size_t i = 0; i < nodeCount_; ++i)
	{
		bool reachable = i == start_;
		bool hasExit = nodes_[i].type == BehaviorNodeType::Die;
		for (size_t k = 0; k < edgeCount_; ++k)
		{
			reachable = reachable || (edges_[k].to == i && edges_[k].from != i);
			hasExit = hasExit || edges_[k].from == i;
		}
		for (size_t k = 0; k < interruptCount_; ++k)
		{
			reachable = reachable || interrupts_[k].to == i;
		}
		if (!reachable)
		{
			KCE::Logger::Log("BehaviorGraph: どこからも来ないノード: " + nodes_[i].id + "\n", KCE::Logger::LogLevel::Warning);
		}
		if (!hasExit)
		{
			KCE::Logger::Log("BehaviorGraph: 出る線の無いノード: " + nodes_[i].id + "\n", KCE::Logger::LogLevel::Warning);
		}
	}
}
