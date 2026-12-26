#include "ArenaTuning.h"

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "base/Logger.h"
#include "engine/base/PathManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
// JSON のインデント幅
constexpr int kJsonIndent = 2;
} // namespace

bool ArenaTuningBase::Load(const std::string& relativePath)
{
	path_ = relativePath;
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(path_));
	if (!input)
	{
		KCE::Logger::Log("ArenaTuning: " + path_ + " を開けません（今の値のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	const nlohmann::json json = nlohmann::json::parse(input, nullptr, false);
	if (json.is_discarded() || !json.is_object())
	{
		KCE::Logger::Log("ArenaTuning: " + path_ + " を読めません（今の値のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	// JSON に無い項目は今の値のまま残る
	Deserialize(json);
	return true;
}

bool ArenaTuningBase::Save() const
{
	if (path_.empty())
	{
		return false;
	}
	const auto fullPath = KCE::PathManager::ResolveApplicationResource(path_);
	std::error_code error;
	std::filesystem::create_directories(fullPath.parent_path(), error);
	std::ofstream output(fullPath);
	output << Serialize().dump(kJsonIndent) << '\n';
	output.close();
	if (!output)
	{
		KCE::Logger::Log("ArenaTuning: " + fullPath.string() + " を書き出せません\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void ArenaTuningBase::DrawTuningImGui()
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
	ImGui::TextDisabled("%s", path_.c_str());
	// 値の編集（登録した項目が表になる）
	DrawImGui();
#endif
}

PlayerMoveTuning::PlayerMoveTuning()
{
	Register("maxSpeed", &maxSpeed);
	Register("acceleration", &acceleration);
	Register("deceleration", &deceleration);
	Register("turnSpeedDegPerSec", &turnSpeedDegPerSec);
	Register("reverseAccelerationScale", &reverseAccelerationScale);
}

FollowCameraTuning::FollowCameraTuning()
{
	Register("distance", &distance);
	Register("height", &height);
	Register("lookAtHeight", &lookAtHeight);
	Register("followSharpness", &followSharpness);
	Register("yawDegrees", &yawDegrees);
	Register("fovDegrees", &fovDegrees);
	Register("padSensitivityDegPerSec", &padSensitivityDegPerSec);
	Register("mouseSensitivityDegPerPixel", &mouseSensitivityDegPerPixel);
	Register("invertYPad", &invertYPad);
	Register("invertYMouse", &invertYMouse);
	Register("pitchMinDegrees", &pitchMinDegrees);
	Register("pitchMaxDegrees", &pitchMaxDegrees);
	Register("rotationSmoothing", &rotationSmoothing);
	Register("padAcceleration", &padAcceleration);
	Register("padAccelerationScale", &padAccelerationScale);
	Register("padAccelerationTime", &padAccelerationTime);
	Register("autoRecenter", &autoRecenter);
	Register("autoRecenterSharpness", &autoRecenterSharpness);
	Register("resetSharpness", &resetSharpness);
	Register("cameraBoundaryMargin", &cameraBoundaryMargin);
	Register("focusEnabled", &focusEnabled);
	Register("focusAngleDegrees", &focusAngleDegrees);
	Register("focusSharpness", &focusSharpness);
	Register("focusMaxDegPerSec", &focusMaxDegPerSec);
	Register("focusInputDelaySec", &focusInputDelaySec);
	Register("focusRange", &focusRange);
	Register("focusShiftRatio", &focusShiftRatio);
	Register("focusShiftMax", &focusShiftMax);
	Register("bossDistanceScale", &bossDistanceScale);
	Register("nearDistanceScale", &nearDistanceScale);
	Register("farDistanceScale", &farDistanceScale);
	Register("crowdRange", &crowdRange);
	Register("crowdCount", &crowdCount);
	Register("threatScreenEdge", &threatScreenEdge);
	Register("zoomInSharpness", &zoomInSharpness);
	Register("zoomOutSharpness", &zoomOutSharpness);
	Register("zoomMaxPerSec", &zoomMaxPerSec);
	Register("focusBlendSharpness", &focusBlendSharpness);
}
