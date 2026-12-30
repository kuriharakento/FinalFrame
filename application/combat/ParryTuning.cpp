#include "ParryTuning.h"

ParryTuning::ParryTuning()
{
	Register("stanceSec", &stanceSec);
	Register("whiffRecoverySec", &whiffRecoverySec);
	Register("successRecoverySec", &successRecoverySec);

	Register("windowBeforeSec", &windowBeforeSec);
	Register("windowAfterSec", &windowAfterSec);
	Register("perfectBeforeSec", &perfectBeforeSec);
	Register("cueLeadSec", &cueLeadSec);
	Register("rangeMarginMeters", &rangeMarginMeters);
	Register("rusherReachMeters", &rusherReachMeters);
	Register("cueSlowScale", &cueSlowScale);

	Register("soldierStaggerSec", &soldierStaggerSec);
	Register("rusherRecoverySec", &rusherRecoverySec);

	Register("counterWindowSec", &counterWindowSec);
	Register("counterDamageMultiplier", &counterDamageMultiplier);

	Register("earlySoldierStaggerSec", &earlySoldierStaggerSec);
	Register("earlyRusherRecoverySec", &earlyRusherRecoverySec);
	Register("earlyCounterWindowSec", &earlyCounterWindowSec);
	Register("earlyCounterDamageMultiplier", &earlyCounterDamageMultiplier);
	Register("earlyBossStaggerScale", &earlyBossStaggerScale);
	Register("earlyGaugeScale", &earlyGaugeScale);
	Register("earlyFeedbackScale", &earlyFeedbackScale);

	Register("neighborRadius", &neighborRadius);
	Register("neighborStaggerSec", &neighborStaggerSec);
	Register("feedbackIntensity", &feedbackIntensity);
	Register("showParryWindow", &showParryWindow);
}
