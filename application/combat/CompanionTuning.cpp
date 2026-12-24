#include "CompanionTuning.h"

CompanionTuning::CompanionTuning()
{
	Register("followDistance", &followDistance);
	Register("followSideMeters", &followSideMeters);
	Register("followHeight", &followHeight);
	Register("followSharpness", &followSharpness);
	Register("bobAmplitude", &bobAmplitude);
	Register("bobSpeed", &bobSpeed);

	Register("guardDistance", &guardDistance);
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
