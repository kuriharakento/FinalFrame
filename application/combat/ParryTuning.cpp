#include "ParryTuning.h"

ParryTuning::ParryTuning()
{
	Register("stanceSec", &stanceSec);
	Register("whiffRecoverySec", &whiffRecoverySec);
	Register("successRecoverySec", &successRecoverySec);

	Register("windowBeforeSec", &windowBeforeSec);
	Register("windowAfterSec", &windowAfterSec);
	Register("rangeMarginMeters", &rangeMarginMeters);
	Register("rusherReachMeters", &rusherReachMeters);
	Register("cueSlowScale", &cueSlowScale);

	Register("soldierStaggerSec", &soldierStaggerSec);
	Register("rusherRecoverySec", &rusherRecoverySec);

	Register("counterWindowSec", &counterWindowSec);
	Register("counterDamageMultiplier", &counterDamageMultiplier);

	Register("feedbackIntensity", &feedbackIntensity);
	Register("showParryWindow", &showParryWindow);
}
