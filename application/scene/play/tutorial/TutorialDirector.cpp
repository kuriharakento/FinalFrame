#include "TutorialDirector.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "base/Logger.h"
#include "engine/base/PathManager.h"

namespace
{
// JSON のインデント幅
constexpr int kJsonIndent = 2;

// 文字列と出来事の対応表。JSON の event はここの名前で書く
struct EventName
{
	const char* name;
	TutorialEvent event;
};
constexpr EventName kEventNames[] = {
	{ "move", TutorialEvent::MoveReach },
	{ "attack", TutorialEvent::AttackHit },
	{ "dodge", TutorialEvent::Dodge },
	{ "just_dodge", TutorialEvent::JustDodge },
	{ "counter", TutorialEvent::CounterHit },
	{ "parry", TutorialEvent::Parry },
	{ "defend", TutorialEvent::Defend },
	{ "dash", TutorialEvent::Dash },
	{ "core_break", TutorialEvent::CoreBreak },
	{ "final", TutorialEvent::FinalHit },
	{ "exit", TutorialEvent::ExitEnter },
};

/** @brief 既定の手順を1つ作る */
TutorialStepDef MakeStep(const char* id, const char* text, const char* successText, const char* action, const char* event, int count, const char* effect, const char* enemy, float x = 0.0f, float z = 0.0f)
{
	TutorialStepDef step;
	step.id = id;
	step.text = text;
	step.successText = successText;
	step.action = action;
	step.event = event;
	step.count = count;
	step.effect = effect;
	step.enemy = enemy;
	step.x = x;
	step.z = z;
	return step;
}
} // namespace

void TutorialDirector::SetDefaultSteps()
{
	steps_.clear();
	steps_.push_back(MakeStep("move", "光る輪まで走れ", "いい足だ", "move", "move", 1, "floor_glow", "none", 0.0f, 1.5f));
	steps_.push_back(MakeStep("attack", "斬れ", "よし", "attack", "attack", 3, "shatter", "dummy"));
	steps_.push_back(MakeStep("dash", "離れた敵へ突っ込め", "速い", "dash", "dash", 1, "shatter", "dummy"));
	steps_.push_back(MakeStep("dodge", "赤く光ったら回避", "かわした", "dodge", "dodge", 1, "afterimage", "rusher"));
	steps_.push_back(MakeStep("counter", "当たる寸前に回避", "見事", "dodge", "counter", 1, "slow", "rusher"));
	steps_.back().phases = { { "今だ、斬り返せ", "attack" } };
	steps_.push_back(MakeStep("parry", "金に光ったらパリィ", "その調子", "parry", "parry", 2, "sparks", "soldier"));
	steps_.push_back(MakeStep("mixed", "赤は回避、金はパリィ", "見切った", "defend", "defend", 2, "sparks", "mixed"));
	steps_.push_back(MakeStep("core", "金に光ったらパリィ", "核を砕いた", "parry", "core_break", 1, "sparks", "boss"));
	steps_.back().phases = { { "お供を呼んで縛れ", "bind" }, { "口の中の核を斬れ", "attack" } };
	steps_.push_back(MakeStep("final", "必殺技で決めろ", "準備はできた", "final", "final", 1, "shatter", "boss"));
	steps_.push_back(MakeStep("exit", "ゆがみへ飛び込め", "", "move", "exit", 1, "rift_glow", "none"));
	ResolveAll();
	Reset();
}

void TutorialDirector::Resolve(TutorialStepDef& step) const
{
	step.eventKind = TutorialEvent::AttackHit;
	for (const EventName& e : kEventNames)
	{
		if (step.event == e.name)
		{
			step.eventKind = e.event;
			break;
		}
	}
	if (step.enemy == "dummy")
	{
		step.enemyKind = TutorialEnemyKind::Dummy;
	}
	else if (step.enemy == "soldier")
	{
		step.enemyKind = TutorialEnemyKind::Soldier;
	}
	else if (step.enemy == "rusher")
	{
		step.enemyKind = TutorialEnemyKind::Rusher;
	}
	else if (step.enemy == "mixed")
	{
		step.enemyKind = TutorialEnemyKind::Mixed;
	}
	else if (step.enemy == "boss")
	{
		step.enemyKind = TutorialEnemyKind::Boss;
	}
	else
	{
		step.enemyKind = TutorialEnemyKind::None;
	}
	step.count = (std::max)(1, step.count);
}

void TutorialDirector::ResolveAll()
{
	for (TutorialStepDef& step : steps_)
	{
		Resolve(step);
	}
}

bool TutorialDirector::LoadSteps(const std::string& relativePath)
{
	path_ = relativePath;
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(path_));
	if (!input)
	{
		KCE::Logger::Log("TutorialDirector: " + path_ + " を開けません（今の手順のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	const nlohmann::json json = nlohmann::json::parse(input, nullptr, false);
	if (json.is_discarded() || !json.is_object() || !json.contains("steps") || !json["steps"].is_array())
	{
		KCE::Logger::Log("TutorialDirector: " + path_ + " を読めません（今の手順のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}

	std::vector<TutorialStepDef> loaded;
	for (const nlohmann::json& item : json["steps"])
	{
		if (!item.is_object())
		{
			continue;
		}
		TutorialStepDef step;
		step.id = item.value("id", std::string());
		step.text = item.value("text", std::string());
		step.successText = item.value("successText", std::string());
		step.action = item.value("action", std::string());
		if (item.contains("phases") && item["phases"].is_array())
		{
			for (const nlohmann::json& phase : item["phases"])
			{
				if (phase.is_object())
				{
					step.phases.push_back({ phase.value("text", std::string()), phase.value("action", std::string()) });
				}
			}
		}
		step.event = item.value("event", std::string("attack"));
		step.count = item.value("count", 1);
		step.effect = item.value("effect", std::string());
		step.enemy = item.value("enemy", std::string("none"));
		step.x = item.value("x", 0.0f);
		step.z = item.value("z", 0.0f);
		Resolve(step);
		loaded.push_back(std::move(step));
	}
	if (loaded.empty())
	{
		KCE::Logger::Log("TutorialDirector: " + path_ + " に手順がありません（今の手順のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	steps_ = std::move(loaded);
	Reset();
	return true;
}

bool TutorialDirector::SaveSteps() const
{
	if (path_.empty())
	{
		return false;
	}
	nlohmann::json steps = nlohmann::json::array();
	for (const TutorialStepDef& step : steps_)
	{
		nlohmann::json item;
		item["id"] = step.id;
		item["text"] = step.text;
		item["successText"] = step.successText;
		item["action"] = step.action;
		for (const TutorialPhaseDef& phase : step.phases)
		{
			item["phases"].push_back({ { "text", phase.text }, { "action", phase.action } });
		}
		item["event"] = step.event;
		item["count"] = step.count;
		item["effect"] = step.effect;
		item["enemy"] = step.enemy;
		item["x"] = step.x;
		item["z"] = step.z;
		steps.push_back(std::move(item));
	}
	nlohmann::json root;
	root["steps"] = std::move(steps);

	const auto fullPath = KCE::PathManager::ResolveApplicationResource(path_);
	std::error_code error;
	std::filesystem::create_directories(fullPath.parent_path(), error);
	std::ofstream output(fullPath);
	output << root.dump(kJsonIndent) << '\n';
	output.close();
	if (!output)
	{
		KCE::Logger::Log("TutorialDirector: " + fullPath.string() + " を書き出せません\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void TutorialDirector::EnterStep(size_t index)
{
	index_ = (std::min)(index, steps_.empty() ? size_t{ 0 } : steps_.size() - 1);
	progress_ = 0;
	failCount_ = 0;
	holding_ = false;
	holdTimer_ = 0.0f;
	stepTimer_ = 0.0f;
	stepChanged_ = true;
}

void TutorialDirector::Reset()
{
	finished_ = false;
	skipProgress_ = 0.0f;
	pendingSuccess_ = false;
	EnterStep(0);
}

void TutorialDirector::JumpTo(size_t index)
{
	finished_ = false;
	pendingSuccess_ = false;
	EnterStep(index);
}

void TutorialDirector::SkipToExit()
{
	size_t target = steps_.empty() ? 0 : steps_.size() - 1;
	for (size_t i = 0; i < steps_.size(); ++i)
	{
		if (steps_[i].eventKind == TutorialEvent::ExitEnter)
		{
			target = i;
			break;
		}
	}
	JumpTo(target);
}

const TutorialStepDef* TutorialDirector::GetCurrent() const
{
	return index_ < steps_.size() ? &steps_[index_] : nullptr;
}

bool TutorialDirector::IsExitStep() const
{
	const TutorialStepDef* step = GetCurrent();
	return step && step->eventKind == TutorialEvent::ExitEnter;
}

void TutorialDirector::Notify(TutorialEvent event)
{
	const TutorialStepDef* step = GetCurrent();
	if (!step || holding_ || finished_ || step->eventKind != event)
	{
		return;
	}
	++progress_;
	failCount_ = (std::max)(failCount_ - 1, 0);
	if (progress_ >= step->count)
	{
		holding_ = true;
		holdTimer_ = 0.0f;
		pendingSuccess_ = true;
		successIndex_ = index_;
	}
}

void TutorialDirector::NotifyFail()
{
	if (!holding_ && !finished_)
	{
		++failCount_;
	}
}

void TutorialDirector::Update(float realDt, float successHoldSec)
{
	stepTimer_ += realDt;
	if (!holding_)
	{
		return;
	}
	holdTimer_ += realDt;
	if (holdTimer_ < successHoldSec)
	{
		return;
	}
	// 成功の間が終わった。最後の手順なら終わり、そうでなければ次へ
	if (index_ + 1 >= steps_.size())
	{
		finished_ = true;
		holding_ = false;
		return;
	}
	EnterStep(index_ + 1);
}

void TutorialDirector::UpdateSkip(bool held, float realDt, float holdSec)
{
	if (finished_ || IsExitStep())
	{
		// 出口まで来ていれば、スキップはもう要らない
		skipProgress_ = 0.0f;
		return;
	}
	if (!held)
	{
		skipProgress_ = 0.0f;
		return;
	}
	skipProgress_ = holdSec <= 0.0f ? 1.0f : (std::min)(1.0f, skipProgress_ + realDt / holdSec);
	if (skipProgress_ >= 1.0f)
	{
		skipProgress_ = 0.0f;
		SkipToExit();
	}
}

bool TutorialDirector::ConsumeSuccess(const TutorialStepDef*& outStep)
{
	if (!pendingSuccess_ || successIndex_ >= steps_.size())
	{
		pendingSuccess_ = false;
		return false;
	}
	pendingSuccess_ = false;
	outStep = &steps_[successIndex_];
	return true;
}

bool TutorialDirector::ConsumeStepChanged()
{
	const bool changed = stepChanged_;
	stepChanged_ = false;
	return changed;
}

const char* TutorialDirector::GetEventName(TutorialEvent event)
{
	for (const EventName& e : kEventNames)
	{
		if (e.event == event)
		{
			return e.name;
		}
	}
	return "?";
}
