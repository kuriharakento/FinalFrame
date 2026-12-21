#include "ArenaTuning.h"

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "base/Logger.h"
#include "input/GameInput.h"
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
	Register("turnSpeedDegPerSec", &turnSpeedDegPerSec);
	Register("mouseDegPerPixel", &mouseDegPerPixel);
	Register("invertTurn", &invertTurn);
}

float AdvanceCameraYaw(const FollowCameraTuning& tuning, float yawRadians, float dt)
{
	constexpr float kDegToRadians = 3.14159265358979f / 180.0f;
	constexpr float kPi = 3.14159265358979f;
	constexpr float kTwoPi = 2.0f * kPi;

	KCE::GameInput* input = KCE::GameInput::GetInstance();
	// マウス視点の状態（ポーズ・F1）を反映してから読む
	input->UpdateMouseLook();
	// スティックと Q/E は「速さ × 時間」、マウスのドラッグは「移動量 × 感度」で、どちらも度で足す
	float deltaDegrees = input->GetCameraTurn() * tuning.turnSpeedDegPerSec * dt;
	deltaDegrees += input->GetCameraMouseDelta() * tuning.mouseDegPerPixel;
	if (tuning.invertTurn)
	{
		deltaDegrees = -deltaDegrees;
	}
	float yaw = yawRadians + deltaDegrees * kDegToRadians;
	// 回し続けても値が大きくならないよう、-π〜π に戻す
	while (yaw > kPi)
	{
		yaw -= kTwoPi;
	}
	while (yaw < -kPi)
	{
		yaw += kTwoPi;
	}
	return yaw;
}
