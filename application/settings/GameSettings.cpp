#include "GameSettings.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "audio/SoundBoard.h"
#include "base/Logger.h"
#include "combat/Weapon.h"
#include "engine/base/PathManager.h"

namespace
{
constexpr char kSettingsPath[] = "json/settings/game_settings.json";
constexpr int kJsonIndent = 4;
} // namespace

GameSettings& GameSettings::GetInstance()
{
	static GameSettings instance;
	return instance;
}

void GameSettings::Load()
{
	Values values;
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(kSettingsPath));
	if (input)
	{
		try
		{
			const nlohmann::json json = nlohmann::json::parse(input);
			values.bgmVolume = json.value("bgmVolume", values.bgmVolume);
			values.seVolume = json.value("seVolume", values.seVolume);
			values.cameraSensitivity = json.value("cameraSensitivity", values.cameraSensitivity);
			values.invertCameraY = json.value("invertCameraY", values.invertCameraY);
			values.vibration = json.value("vibration", values.vibration);
			values.easyMode = json.value("easyMode", values.easyMode);
			values.cueMode = json.value("cueMode", values.cueMode);
			values.weapon = json.value("weapon", values.weapon);
		}
		catch (const nlohmann::json::exception& e)
		{
			values = Values{};
			KCE::Logger::Log(std::string("GameSettings: ") + kSettingsPath + " を読めません（既定値を使います）: " + e.what() + "\n",
				KCE::Logger::LogLevel::Warning);
		}
	}
	Set(values);
}

void GameSettings::Save() const
{
	nlohmann::ordered_json json;
	json["bgmVolume"] = values_.bgmVolume;
	json["seVolume"] = values_.seVolume;
	json["cameraSensitivity"] = values_.cameraSensitivity;
	json["invertCameraY"] = values_.invertCameraY;
	json["vibration"] = values_.vibration;
	json["easyMode"] = values_.easyMode;
	json["cueMode"] = values_.cueMode;
	json["weapon"] = values_.weapon;

	const auto path = KCE::PathManager::ResolveApplicationResource(kSettingsPath);
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	std::ofstream output(path);
	output << json.dump(kJsonIndent) << '\n';
	output.close();
	if (!output)
	{
		KCE::Logger::Log("GameSettings: " + path.string() + " を書き出せません\n", KCE::Logger::LogLevel::Error);
	}
}

void GameSettings::Set(const Values& values)
{
	values_ = values;
	values_.bgmVolume = std::clamp(values_.bgmVolume, 0, kMaxVolume);
	values_.seVolume = std::clamp(values_.seVolume, 0, kMaxVolume);
	values_.cameraSensitivity = std::clamp(values_.cameraSensitivity, kMinSensitivity, kMaxSensitivity);
	values_.cueMode = std::clamp(values_.cueMode, 0, kCueModeCount - 1);
	values_.weapon = std::clamp(values_.weapon, 0, static_cast<int>(kWeapons.size()) - 1);
	SoundBoard::GetInstance().SetUserVolume(static_cast<float>(values_.bgmVolume) / kMaxVolume,
		static_cast<float>(values_.seVolume) / kMaxVolume);
}

float GameSettings::GetCameraSensitivityScale() const
{
	return static_cast<float>(values_.cameraSensitivity) / kDefaultSensitivity;
}
