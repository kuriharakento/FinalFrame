#include "ComboTuning.h"

namespace
{
// 段ごとの初期値。1段目は軽く速く、最終段は重く大きく
const ComboStepTuning kDefaultSteps[ComboTuning::kMoveCount] = {
	{ 0.14f, 0.10f, 0.22f, 0.08f, 1.1f, 1.0f, 0.9f, 0.8f, 10, 0.35f, "weak" },
	{ 0.14f, 0.10f, 0.24f, 0.10f, 1.2f, 1.1f, 0.9f, 1.0f, 12, 0.60f, "medium" },
	{ 0.28f, 0.14f, 0.45f, 0.45f, 1.5f, 1.3f, 0.9f, 2.0f, 25, 1.00f, "strong" },
	// 薙ぎ払い: 体のまわり全部に届く代わりに、1体へのダメージは締めより低い
	{ 0.20f, 0.14f, 0.42f, 0.42f, 3.0f, 0.0f, 0.9f, 0.3f, 16, 0.80f, "medium", 1 },
	// 突き: 遠くへ速く届く代わりに、細い
	{ 0.07f, 0.13f, 0.26f, 0.10f, 0.9f, 1.3f, 0.9f, 4.0f, 14, 0.60f, "medium", 2 },
};
// JSON の項目名の頭
const char* const kMovePrefixes[ComboTuning::kMoveCount] = { "step1_", "step2_", "step3_", "sweep_", "thrust_" };
} // namespace

ComboTuning::ComboTuning()
{
	for (size_t i = 0; i < kMoveCount; ++i)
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
		steps[i].motionStep = i < kStepCount ? static_cast<int>(i) + 1 : kDefaultSteps[i].motionStep;

		const std::string prefix = kMovePrefixes[i];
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
		if (i >= kStepCount)
		{
			Register(prefix + "motionStep", &s.motionStep);
		}
	}
	Register("sweepStartSec", &sweepStartSec);
	Register("sweepEndSec", &sweepEndSec);
	Register("thrustWindowSec", &thrustWindowSec);
	Register("thrustAimRange", &thrustAimRange);
	Register("thrustAimDegrees", &thrustAimDegrees);
	Register("thrustStopDistance", &thrustStopDistance);
	Register("inputBufferSec", &inputBufferSec);
	Register("playerMaxHp", &playerMaxHp);
	Register("playerInvincibleSec", &playerInvincibleSec);
	Register("showHitbox", &showHitbox);
}
