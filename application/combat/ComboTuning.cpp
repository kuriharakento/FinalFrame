#include "ComboTuning.h"

namespace
{
// 段ごとの初期値。1段目は軽く速く、最終段は重く大きく
const ComboStepTuning kDefaultSteps[ComboTuning::kStepCount] = {
	{ 0.14f, 0.10f, 0.22f, 0.08f, 1.1f, 1.0f, 0.9f, 0.8f, 10, 0.35f, "weak" },
	{ 0.14f, 0.10f, 0.24f, 0.10f, 1.2f, 1.1f, 0.9f, 1.0f, 12, 0.60f, "medium" },
	{ 0.28f, 0.14f, 0.45f, 0.45f, 1.5f, 1.3f, 0.9f, 2.0f, 25, 1.00f, "strong" },
};
} // namespace

ComboTuning::ComboTuning()
{
	for (size_t i = 0; i < kStepCount; ++i)
	{
		// std::string 以外は初期値を constexpr から入れる（hitProfile は代入）
		steps[i].anticipationSec = kDefaultSteps[i].anticipationSec;
		steps[i].activeSec = kDefaultSteps[i].activeSec;
		steps[i].recoverySec = kDefaultSteps[i].recoverySec;
		steps[i].chainStartSec = kDefaultSteps[i].chainStartSec;
		steps[i].hitRadius = kDefaultSteps[i].hitRadius;
		steps[i].hitForwardOffset = kDefaultSteps[i].hitForwardOffset;
		steps[i].hitHeight = kDefaultSteps[i].hitHeight;
		steps[i].advanceDistance = kDefaultSteps[i].advanceDistance;
		steps[i].damage = kDefaultSteps[i].damage;
		steps[i].intensity = kDefaultSteps[i].intensity;
		steps[i].hitProfile = kDefaultSteps[i].hitProfile;

		const std::string prefix = "step" + std::to_string(i + 1) + "_";
		ComboStepTuning& s = steps[i];
		Register(prefix + "anticipationSec", &s.anticipationSec);
		Register(prefix + "activeSec", &s.activeSec);
		Register(prefix + "recoverySec", &s.recoverySec);
		Register(prefix + "chainStartSec", &s.chainStartSec);
		Register(prefix + "hitRadius", &s.hitRadius);
		Register(prefix + "hitForwardOffset", &s.hitForwardOffset);
		Register(prefix + "hitHeight", &s.hitHeight);
		Register(prefix + "advanceDistance", &s.advanceDistance);
		Register(prefix + "damage", &s.damage);
		Register(prefix + "intensity", &s.intensity);
		Register(prefix + "hitProfile", &s.hitProfile);
	}
	Register("inputBufferSec", &inputBufferSec);
	Register("playerMaxHp", &playerMaxHp);
	Register("playerInvincibleSec", &playerInvincibleSec);
	Register("showHitbox", &showHitbox);
}
