#include "CompanionTuning.h"

CompanionTuning::CompanionTuning()
{
	Register("followDistance", &followDistance);
	Register("followSideMeters", &followSideMeters);
	Register("followHeight", &followHeight);
	Register("followSharpness", &followSharpness);
	Register("bobAmplitude", &bobAmplitude);
	Register("bobSpeed", &bobSpeed);

	Register("combatSideMeters", &combatSideMeters);
	Register("combatBackMeters", &combatBackMeters);
	Register("combatHeight", &combatHeight);
	Register("combatSideSwitchMeters", &combatSideSwitchMeters);
	Register("combatSideSharpness", &combatSideSharpness);
	Register("combatLightScale", &combatLightScale);
	Register("combatBodyScale", &combatBodyScale);

	Register("guardDistance", &guardDistance);
	Register("guardSideMeters", &guardSideMeters);
	Register("guardHeight", &guardHeight);
	Register("guardSharpness", &guardSharpness);
	Register("counterDelaySec", &counterDelaySec);
	Register("guardHoldSec", &guardHoldSec);
	Register("counterDamage", &counterDamage);
	Register("counterRadius", &counterRadius);
	Register("counterFeedbackIntensity", &counterFeedbackIntensity);
	Register("justDodgeSupport", &justDodgeSupport);
	Register("justDodgeSupportDamage", &justDodgeSupportDamage);

	Register("assistCooldownSec", &assistCooldownSec);
	Register("dashSpeed", &dashSpeed);
	Register("assistRadius", &assistRadius);
	Register("assistDamage", &assistDamage);
	Register("assistHitProfile", &assistHitProfile);
	Register("assistHitIntensity", &assistHitIntensity);
	Register("assistStaggerSec", &assistStaggerSec);
	Register("assistFallbackDistance", &assistFallbackDistance);
	Register("strikeHoldSec", &strikeHoldSec);
	Register("returnSpeed", &returnSpeed);

	Register("assistBossStagger", &assistBossStagger);
	Register("boltIntervalSec", &boltIntervalSec);
	Register("boltRange", &boltRange);
	Register("boltSpeed", &boltSpeed);
	Register("boltRadius", &boltRadius);
	Register("boltDamage", &boltDamage);

	Register("showDebug", &showDebug);
}
