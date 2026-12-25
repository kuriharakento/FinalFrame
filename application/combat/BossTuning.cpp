#include "BossTuning.h"

BossTuning::BossTuning()
{
	Register("maxHp", &maxHp);
	Register("bodyRadius", &bodyRadius);
	Register("moveSpeed", &moveSpeed);
	Register("preferredDistance", &preferredDistance);
	Register("distanceTolerance", &distanceTolerance);
	Register("idleSecMin", &idleSecMin);
	Register("idleSecMax", &idleSecMax);
	Register("staggerMax", &staggerMax);
	Register("staggerOnParry", &staggerOnParry);
	Register("staggerOnCounterHit", &staggerOnCounterHit);
	Register("staggerOnHit", &staggerOnHit);
	Register("staggerDecayDelaySec", &staggerDecayDelaySec);
	Register("staggerDecayPerSec", &staggerDecayPerSec);
	Register("downSec", &downSec);
	Register("riseWarnSec", &riseWarnSec);
	Register("downDamageMultiplier", &downDamageMultiplier);
	Register("hardenEnabled", &hardenEnabled);
	Register("hardenFlashSec", &hardenFlashSec);
	Register("deflectRecoilScale", &deflectRecoilScale);
	Register("deflectFeedbackIntensity", &deflectFeedbackIntensity);
	Register("phase2HpRatio", &phase2HpRatio);
	Register("phase2SpeedScale", &phase2SpeedScale);
	Register("phaseShiftSec", &phaseShiftSec);
	Register("defeatSlowDelaySec", &defeatSlowDelaySec);
	Register("defeatSlowScale", &defeatSlowScale);
	Register("defeatSlowSec", &defeatSlowSec);
	Register("defeatSlowReturnSec", &defeatSlowReturnSec);
	Register("defeatZoomFovDegrees", &defeatZoomFovDegrees);
	Register("defeatZoomSec", &defeatZoomSec);
	Register("defeatDebrisCount", &defeatDebrisCount);
	Register("defeatDebrisPower", &defeatDebrisPower);
	Register("eventFeedbackIntensity", &eventFeedbackIntensity);
	Register("defeatFeedbackIntensity", &defeatFeedbackIntensity);
	Register("recoilDegrees", &recoil.degrees);
	Register("recoilSquash", &recoil.squash);
	Register("recoilSec", &recoil.sec);
	Register("recoilGuardedRatio", &recoil.guardedRatio);
	Register("rushTempo", &rushTempo);
	Register("slamTempo", &slamTempo);
	Register("comboTempo", &comboTempo);
	Register("waveTempo", &waveTempo);
	Register("moveTempo", &moveTempo);
}
