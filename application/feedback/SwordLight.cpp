#include "SwordLight.h"

#include <algorithm>
#include <string>

#include "combat/ComboTuning.h"
#include "manager/scene/LightManager.h"

namespace
{
constexpr char kTuningPath[] = "json/arena/sword_light.json";
// 毎フレーム文字列を作らないように持っておく
const std::string kLightName = "Player_SwordLight";
constexpr float kDecay = 1.4f;
constexpr float kMinSec = 0.001f;
} // namespace

SwordLightTuning::SwordLightTuning()
{
	Register("swingColor", &swingColor);
	Register("hitColor", &hitColor);
	Register("step1Intensity", &step1Intensity);
	Register("step2Intensity", &step2Intensity);
	Register("step3Intensity", &step3Intensity);
	Register("sweepIntensity", &sweepIntensity);
	Register("thrustIntensity", &thrustIntensity);
	Register("radiusMin", &radiusMin);
	Register("radiusMax", &radiusMax);
	Register("hitBoost", &hitBoost);
	Register("hitFadeSec", &hitFadeSec);
	Register("riseSec", &riseSec);
	Register("fadeSec", &fadeSec);
	Register("minHeight", &minHeight);
}

void SwordLight::Initialize(KCE::LightManager* lightManager)
{
	lightManager_ = lightManager;
	tuning_.Load(kTuningPath);
	swing_ = 0.0f;
	hit_ = 0.0f;
	if (lightManager_)
	{
		lightManager_->AddPointLight(kLightName);
		lightManager_->SetPointLightDecay(kLightName, kDecay);
		lightManager_->SetPointLightIntensity(kLightName, 0.0f);
	}
}

void SwordLight::Finalize()
{
	if (lightManager_)
	{
		lightManager_->RemovePointLight(kLightName);
	}
	lightManager_ = nullptr;
}

float SwordLight::IntensityOf(size_t move) const
{
	const float table[] = { tuning_.step1Intensity, tuning_.step2Intensity, tuning_.step3Intensity, tuning_.sweepIntensity, tuning_.thrustIntensity };
	return table[(std::min)(move, std::size(table) - 1)];
}

void SwordLight::Update(const SwordLightInput& input, float realDt)
{
	if (!lightManager_)
	{
		return;
	}
	if (input.swinging)
	{
		swing_ = (std::min)(1.0f, swing_ + realDt / (std::max)(tuning_.riseSec, kMinSec));
		power_ = IntensityOf(input.move);
		position_ = input.position;
		position_.y = (std::max)(position_.y, tuning_.minHeight);
	}
	else
	{
		swing_ = (std::max)(0.0f, swing_ - realDt / (std::max)(tuning_.fadeSec, kMinSec));
	}
	hit_ = input.hit ? 1.0f : (std::max)(0.0f, hit_ - realDt / (std::max)(tuning_.hitFadeSec, kMinSec));

	const float strongest = (std::max)({ tuning_.step1Intensity, tuning_.step2Intensity, tuning_.step3Intensity, tuning_.sweepIntensity, tuning_.thrustIntensity, kMinSec });
	const float reach = power_ / strongest;
	const KCE::Vector3 color = tuning_.swingColor + (tuning_.hitColor - tuning_.swingColor) * hit_;
	lightManager_->SetPointLightPosition(kLightName, position_);
	lightManager_->SetPointLightColor(kLightName, { color.x, color.y, color.z, 1.0f });
	lightManager_->SetPointLightRadius(kLightName, tuning_.radiusMin + (tuning_.radiusMax - tuning_.radiusMin) * reach);
	lightManager_->SetPointLightIntensity(kLightName, power_ * (swing_ * swing_ + tuning_.hitBoost * hit_ * hit_) * input.strength);
}
