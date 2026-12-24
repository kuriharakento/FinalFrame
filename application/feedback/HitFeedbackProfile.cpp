#include "HitFeedbackProfile.h"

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

#ifdef USE_IMGUI
// ImGui の操作量
constexpr float kDragSpeedSec = 0.005f;
constexpr float kDragSpeedMeter = 0.01f;
constexpr float kDragSpeedColor = 0.05f;
constexpr float kMaxHitStopSec = 0.5f;
constexpr float kMaxDurationSec = 3.0f;
constexpr float kMaxShakeMeter = 2.0f;
constexpr float kMaxShakeDegree = 20.0f;
constexpr float kMaxShakeHz = 60.0f;
constexpr float kMaxKnockbackSpeed = 40.0f;
constexpr float kMaxExponent = 4.0f;
constexpr int kMaxMotor = 65535;
constexpr const char* kFalloffNames[] = { "Linear", "EaseOutQuad", "Exponential" };
constexpr const char* kFlashFadeNames[] = { "Instant（急に戻す）", "Smooth（なめらか）" };
constexpr const char* kChromaCurveNames[] = { "EaseOut（最初が最大）", "Pulse（素早く立ち上がる）" };
constexpr float kMaxChromaOffset = 30.0f;
constexpr size_t kNameBufferSize = 64;
#endif

#ifdef USE_IMGUI
/** @brief 名前の文字列を ImGui で編集する（変えたときだけ書き戻す） */
void DrawNameInput(const char* label, std::string& name)
{
	char buffer[kNameBufferSize] = {};
	name.copy(buffer, kNameBufferSize - 1);
	if (ImGui::InputText(label, buffer, kNameBufferSize))
	{
		name = buffer;
	}
}
#endif
} // namespace

bool LoadHitFeedbackProfile(const std::string& relativePath, HitFeedbackProfile& out)
{
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(relativePath));
	if (!input)
	{
		KCE::Logger::Log("HitFeedbackProfile: " + relativePath + " を開けません（今の値のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	const nlohmann::json json = nlohmann::json::parse(input, nullptr, false);
	if (json.is_discarded() || !json.is_object())
	{
		KCE::Logger::Log("HitFeedbackProfile: " + relativePath + " を読めません（今の値のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	out = json.get<HitFeedbackProfile>();
	return true;
}

bool SaveHitFeedbackProfile(const std::string& relativePath, const HitFeedbackProfile& profile)
{
	const auto fullPath = KCE::PathManager::ResolveApplicationResource(relativePath);
	std::error_code error;
	std::filesystem::create_directories(fullPath.parent_path(), error);
	std::ofstream output(fullPath);
	output << nlohmann::json(profile).dump(kJsonIndent) << '\n';
	output.close();
	if (!output)
	{
		KCE::Logger::Log("HitFeedbackProfile: " + fullPath.string() + " を書き出せません\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void DrawHitFeedbackProfileImGui(HitFeedbackProfile& profile)
{
#ifdef USE_IMGUI
	ImGui::SeparatorText("ヒットストップ");
	ImGui::DragFloat("攻撃側(秒)", &profile.hitStopAttackerSec, kDragSpeedSec, 0.0f, kMaxHitStopSec, "%.3f");
	ImGui::DragFloat("被弾側(秒)", &profile.hitStopTargetSec, kDragSpeedSec, 0.0f, kMaxHitStopSec, "%.3f");

	ImGui::SeparatorText("スロー（Game 全体）");
	ImGui::DragFloat("倍率(1で無し)", &profile.slowScale, kDragSpeedSec, 0.0f, 1.0f, "%.2f");
	ImGui::DragFloat("スロー秒", &profile.slowDurationSec, kDragSpeedSec, 0.0f, kMaxDurationSec, "%.3f");

	ImGui::SeparatorText("シェイク（位置・回転が 0 なら無し）");
	KCE::ShakeProfile& shake = profile.shake;
	ImGui::DragFloat("位置(m)", &shake.positionIntensity, kDragSpeedMeter, 0.0f, kMaxShakeMeter, "%.3f");
	ImGui::DragFloat("回転(度)", &shake.rotationIntensity, kDragSpeedMeter, 0.0f, kMaxShakeDegree, "%.2f");
	ImGui::DragFloat("秒##shake", &shake.duration, kDragSpeedSec, 0.0f, kMaxDurationSec, "%.3f");
	ImGui::DragFloat("細かさ(Hz)", &shake.frequency, 0.5f, 1.0f, kMaxShakeHz, "%.1f");
	int falloff = static_cast<int>(shake.falloff);
	if (ImGui::Combo("減り方", &falloff, kFalloffNames, IM_ARRAYSIZE(kFalloffNames)))
	{
		shake.falloff = static_cast<KCE::ShakeFalloff>(falloff);
	}
	ImGui::DragFloat("向きの偏り", &shake.directionBias, kDragSpeedSec, 0.0f, 1.0f, "%.2f");
	ImGui::TextDisabled("時計: %s", shake.clock.c_str());

	ImGui::SeparatorText("ヒットフラッシュ");
	ImGui::ColorEdit4("色(HDR可)", profile.flashColor.data(), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
	ImGui::DragFloat("光る秒", &profile.flashDurationSec, kDragSpeedSec, 0.0f, kMaxDurationSec, "%.3f");
	int fade = static_cast<int>(profile.flashFade);
	if (ImGui::Combo("戻り方", &fade, kFlashFadeNames, IM_ARRAYSIZE(kFlashFadeNames)))
	{
		profile.flashFade = static_cast<HitFlashFade>(fade);
	}
	ImGui::Checkbox("実時間で戻す（ヒットストップ中も進む）", &profile.flashUsesRealClock);

	ImGui::SeparatorText("ノックバック");
	ImGui::DragFloat("水平(m/s)", &profile.knockbackSpeed, kDragSpeedColor, 0.0f, kMaxKnockbackSpeed, "%.2f");
	ImGui::DragFloat("上(m/s)", &profile.knockbackUpSpeed, kDragSpeedColor, 0.0f, kMaxKnockbackSpeed, "%.2f");

	ImGui::SeparatorText("振動");
	ImGui::SliderInt("左モーター", &profile.vibrationLeft, 0, kMaxMotor);
	ImGui::SliderInt("右モーター", &profile.vibrationRight, 0, kMaxMotor);
	ImGui::DragFloat("振動秒", &profile.vibrationDurationSec, kDragSpeedSec, 0.0f, kMaxDurationSec, "%.3f");

	ImGui::SeparatorText("パーティクル（json/arena/effects/<名前>.json。空なら出さない）");
	DrawNameInput("火花", profile.particleName);
	DrawNameInput("衝撃波の輪", profile.ringParticleName);

	ImGui::SeparatorText("色収差パルス（ずれ 0 なら出さない）");
	ImGui::DragFloat("ずれの最大量", &profile.chromaOffset, kDragSpeedColor, 0.0f, kMaxChromaOffset, "%.2f");
	ImGui::DragFloat("パルス秒", &profile.chromaDurationSec, kDragSpeedSec, 0.0f, kMaxDurationSec, "%.3f");
	int chromaCurve = static_cast<int>(profile.chromaCurve);
	if (ImGui::Combo("カーブ", &chromaCurve, kChromaCurveNames, IM_ARRAYSIZE(kChromaCurveNames)))
	{
		profile.chromaCurve = static_cast<ChromaCurve>(chromaCurve);
	}

	ImGui::SeparatorText("SE（json/audio/sounds.json の name。空なら鳴らさない）");
	DrawNameInput("音", profile.soundName);

	ImGui::SeparatorText("強さのスケール");
	ImGui::DragFloat("指数(1=線形)", &profile.intensityExponent, kDragSpeedSec, 0.1f, kMaxExponent, "%.2f");
#else
	(void)profile;
#endif
}
