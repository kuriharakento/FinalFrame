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
	Register("assistChargeMax", &assistChargeMax);
	Register("bindWindowSec", &bindWindowSec);
	Register("bindWarnSec", &bindWarnSec);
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

	Register("breathAmount", &breathAmount);
	Register("breathSpeed", &breathSpeed);
	Register("earSwayDegrees", &earSwayDegrees);
	Register("finSwayDegrees", &finSwayDegrees);
	Register("tailSwayDegrees", &tailSwayDegrees);
	Register("leanFullSpeed", &leanFullSpeed);
	Register("leanDegrees", &leanDegrees);
	Register("flowDegrees", &flowDegrees);
	Register("bodySpring", &bodySpring);
	Register("bodyDamping", &bodyDamping);
	Register("limbSpring", &limbSpring);
	Register("limbDamping", &limbDamping);
	Register("blinkIntervalSec", &blinkIntervalSec);
	Register("lookIntervalSec", &lookIntervalSec);
	Register("lookDegrees", &lookDegrees);
	Register("actionAmount", &actionAmount);
	Register("boltChargeSec", &boltChargeSec);
	Register("shotSec", &shotSec);
	Register("joySec", &joySec);
	Register("joyHeight", &joyHeight);
	Register("surpriseSec", &surpriseSec);
	Register("surpriseHeight", &surpriseHeight);
	Register("victorySec", &victorySec);
	Register("victoryHeight", &victoryHeight);
	Register("victoryFlips", &victoryFlips);

	Register("showDebug", &showDebug);
}
