#include "BossAttackTable.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "base/Logger.h"
#include "engine/base/PathManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
// JSON のインデント幅
constexpr int kJsonIndent = 2;
// 表を入れる JSON のキー
constexpr char kAttacksKey[] = "attacks";

// 初期の4種の値（JSON が無いときの表。調整はここではなく JSON でやる）
BossAttackDef MakeRush()
{
	BossAttackDef d;
	d.name = "rush";
	d.type = BossAttackType::Rush;
	d.telegraphSec = 1.1f;
	d.lockSec = 0.35f;
	d.recoverySec = 1.4f;
	d.range = 14.0f;
	d.width = 1.3f;
	d.speed = 26.0f;
	d.damage = 25;
	d.parryRecoverSec = 2.5f;
	d.parryReach = 4.0f;
	d.weight = 3.0f;
	d.weightPhase2 = 3.0f;
	d.minDistance = 6.0f;
	d.telegraphColor = { 4.0f, 2.0f, 0.3f, 1.0f };
	return d;
}

BossAttackDef MakeSlam()
{
	BossAttackDef d;
	d.name = "slam";
	d.type = BossAttackType::Slam;
	d.telegraphSec = 1.3f;
	d.activeSec = 0.35f;
	d.recoverySec = 1.5f;
	d.range = 5.5f;
	d.damage = 30;
	d.parryable = false;
	d.weight = 2.0f;
	d.weightPhase2 = 3.0f;
	d.maxDistance = 8.0f;
	d.telegraphColor = { 4.0f, 0.4f, 0.25f, 1.0f };
	return d;
}

BossAttackDef MakeCombo()
{
	BossAttackDef d;
	d.name = "combo";
	d.type = BossAttackType::Combo;
	d.telegraphSec = 0.8f;
	d.recoverySec = 1.2f;
	d.range = 2.2f;
	d.width = 1.8f;
	d.speed = 5.0f;
	d.hitCount = 3;
	d.hitIntervalSec = 0.55f;
	d.damage = 15;
	d.hitProfile = "medium";
	d.hitIntensity = 0.7f;
	d.parryRecoverSec = 2.5f;
	d.weight = 3.0f;
	d.weightPhase2 = 2.0f;
	d.maxDistance = 7.0f;
	d.telegraphColor = { 4.0f, 2.0f, 0.3f, 1.0f };
	return d;
}

BossAttackDef MakeWave()
{
	BossAttackDef d;
	d.name = "wave";
	d.type = BossAttackType::Wave;
	d.parryable = false;
	d.telegraphSec = 1.0f;
	d.activeSec = 0.25f;
	d.recoverySec = 1.1f;
	d.range = 18.0f;
	d.width = 1.0f;
	d.speed = 14.0f;
	d.hitCount = 3;
	d.fanAngleDeg = 22.0f;
	d.damage = 18;
	d.parryReach = 5.0f;
	d.weight = 2.0f;
	d.weightPhase2 = 3.0f;
	d.minDistance = 5.0f;
	d.telegraphColor = { 4.0f, 0.4f, 0.25f, 1.0f };
	return d;
}
} // namespace

BossAttackTable::BossAttackTable()
{
	// 先に確保して、あとは増やさない
	attacks_.reserve(kMaxAttacks);
	ResetToDefault();
}

void BossAttackTable::ResetToDefault()
{
	attacks_.clear();
	attacks_.push_back(MakeRush());
	attacks_.push_back(MakeSlam());
	attacks_.push_back(MakeCombo());
	attacks_.push_back(MakeWave());
}

bool BossAttackTable::Load(const std::string& relativePath)
{
	path_ = relativePath;
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(path_));
	if (!input)
	{
		KCE::Logger::Log("BossAttackTable: " + path_ + " を開けません（今の表のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	const nlohmann::json json = nlohmann::json::parse(input, nullptr, false);
	if (json.is_discarded())
	{
		KCE::Logger::Log("BossAttackTable: " + path_ + " を読めません（今の表のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	// { "attacks": [ ... ] } か、配列だけのどちらでも読む
	const nlohmann::json* array = nullptr;
	if (json.is_array())
	{
		array = &json;
	}
	else if (json.is_object() && json.contains(kAttacksKey) && json[kAttacksKey].is_array())
	{
		array = &json[kAttacksKey];
	}
	if (!array || array->empty())
	{
		KCE::Logger::Log("BossAttackTable: " + path_ + " に攻撃の配列がありません（今の表のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	attacks_.clear();
	for (const nlohmann::json& element : *array)
	{
		if (attacks_.size() >= kMaxAttacks)
		{
			KCE::Logger::Log("BossAttackTable: 行が多すぎるので後ろは捨てます\n", KCE::Logger::LogLevel::Warning);
			break;
		}
		BossAttackDef def;
		if (element.is_object())
		{
			element.get_to(def);
		}
		attacks_.push_back(def);
	}
	return true;
}

bool BossAttackTable::Save() const
{
	if (path_.empty())
	{
		return false;
	}
	const auto fullPath = KCE::PathManager::ResolveApplicationResource(path_);
	std::error_code error;
	std::filesystem::create_directories(fullPath.parent_path(), error);
	nlohmann::json json;
	json[kAttacksKey] = attacks_;
	std::ofstream output(fullPath);
	output << json.dump(kJsonIndent) << '\n';
	output.close();
	if (!output)
	{
		KCE::Logger::Log("BossAttackTable: " + fullPath.string() + " を書き出せません\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void BossAttackTable::SetAll(const std::vector<BossAttackDef>& attacks)
{
	attacks_.assign(attacks.begin(), attacks.begin() + (std::min)(attacks.size(), kMaxAttacks));
}

bool BossAttackTable::Insert(size_t index, const BossAttackDef& def)
{
	if (attacks_.size() >= kMaxAttacks)
	{
		return false;
	}
	attacks_.insert(attacks_.begin() + (std::min)(index, attacks_.size()), def);
	return true;
}

void BossAttackTable::Remove(size_t index)
{
	if (index < attacks_.size())
	{
		attacks_.erase(attacks_.begin() + index);
	}
}

int BossAttackTable::FindIndex(const std::string& name) const
{
	for (size_t i = 0; i < attacks_.size(); ++i)
	{
		if (attacks_[i].name == name)
		{
			return static_cast<int>(i);
		}
	}
	return -1;
}

void BossAttackTable::DrawImGui()
{
#ifdef USE_IMGUI
	if (ImGui::Button("Save"))
	{
		Save();
	}
	ImGui::SameLine();
	if (ImGui::Button("Load"))
	{
		Load(path_);
	}
	ImGui::SameLine();
	if (ImGui::Button("初期の4種に戻す"))
	{
		ResetToDefault();
	}
	ImGui::SameLine();
	ImGui::TextDisabled("%s", path_.c_str());

	static constexpr const char* kTypeNames[] = { "Rush", "Slam", "Combo", "Wave" };
	for (size_t i = 0; i < attacks_.size(); ++i)
	{
		BossAttackDef& d = attacks_[i];
		ImGui::PushID(static_cast<int>(i));
		const std::string label = std::to_string(i) + ": " + d.name + " [" + kTypeNames[static_cast<int>(d.type)] + "]  重み " + std::to_string(d.weight).substr(0, 4) + " / " + std::to_string(d.weightPhase2).substr(0, 4);
		if (ImGui::TreeNode("row", "%s", label.c_str()))
		{
			int type = static_cast<int>(d.type);
			if (ImGui::Combo("type", &type, kTypeNames, 4))
			{
				d.type = static_cast<BossAttackType>(type);
			}
			ImGui::DragFloat("予兆 telegraphSec", &d.telegraphSec, 0.01f, 0.05f, 5.0f);
			ImGui::DragFloat("向き固定 lockSec", &d.lockSec, 0.01f, 0.0f, 5.0f);
			ImGui::DragFloat("追う速さ aimTurnDegrees (0=共通)", &d.aimTurnDegrees, 1.0f, 0.0f, 720.0f);
			ImGui::DragFloat("判定区間 activeSec", &d.activeSec, 0.01f, 0.0f, 5.0f);
			ImGui::DragFloat("隙 recoverySec", &d.recoverySec, 0.01f, 0.0f, 8.0f);
			ImGui::DragFloat("range", &d.range, 0.05f, 0.0f, 40.0f);
			ImGui::DragFloat("width", &d.width, 0.05f, 0.1f, 20.0f);
			ImGui::DragFloat("speed", &d.speed, 0.1f, 0.0f, 80.0f);
			ImGui::DragInt("hitCount", &d.hitCount, 0.1f, 1, 8);
			ImGui::DragFloat("hitIntervalSec", &d.hitIntervalSec, 0.01f, 0.05f, 3.0f);
			ImGui::DragFloat("fanAngleDeg", &d.fanAngleDeg, 0.5f, 0.0f, 90.0f);
			ImGui::DragInt("damage", &d.damage, 0.5f, 0, 200);
			static constexpr const char* kProfileNames[] = { "weak", "medium", "strong" };
			int profile = 2;
			for (int p = 0; p < 3; ++p)
			{
				if (d.hitProfile == kProfileNames[p])
				{
					profile = p;
				}
			}
			if (ImGui::Combo("hitProfile", &profile, kProfileNames, 3))
			{
				d.hitProfile = kProfileNames[profile];
			}
			ImGui::DragFloat("hitIntensity", &d.hitIntensity, 0.01f, 0.0f, 1.0f);
			ImGui::Checkbox("parryable", &d.parryable);
			ImGui::SameLine();
			ImGui::Checkbox("justDodgeable", &d.justDodgeable);
			ImGui::DragFloat("parryRecoverSec", &d.parryRecoverSec, 0.01f, 0.0f, 10.0f);
			ImGui::DragFloat("parryReach", &d.parryReach, 0.05f, 0.0f, 40.0f);
			ImGui::DragFloat("weight", &d.weight, 0.05f, 0.0f, 20.0f);
			ImGui::DragFloat("weightPhase2", &d.weightPhase2, 0.05f, 0.0f, 20.0f);
			ImGui::DragFloat("minDistance", &d.minDistance, 0.1f, 0.0f, 40.0f);
			ImGui::DragFloat("maxDistance (0=上限なし)", &d.maxDistance, 0.1f, 0.0f, 40.0f);
			ImGui::DragFloat("minHpRatio", &d.minHpRatio, 0.01f, 0.0f, 1.0f);
			ImGui::DragFloat("maxHpRatio", &d.maxHpRatio, 0.01f, 0.0f, 1.0f);
			ImGui::Checkbox("avoidRepeat", &d.avoidRepeat);
			ImGui::DragFloat("間合い idealDistance", &d.idealDistance, 0.1f, 0.0f, 20.0f);
			if (ImGui::BeginCombo("フェーズ2で続ける技", d.followUpPhase2.empty() ? "なし" : d.followUpPhase2.c_str()))
			{
				if (ImGui::Selectable("なし", d.followUpPhase2.empty()))
				{
					d.followUpPhase2.clear();
				}
				for (const BossAttackDef& other : attacks_)
				{
					if (ImGui::Selectable(other.name.c_str(), other.name == d.followUpPhase2))
					{
						d.followUpPhase2 = other.name;
					}
				}
				ImGui::EndCombo();
			}
			ImGui::ColorEdit3("telegraphColor", d.telegraphColor.data(), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
#endif
}
