#include "DodgeTuning.h"

DodgeTuning::DodgeTuning()
{
	Register("dodgeDistance", &dodgeDistance);
	Register("dodgeSec", &dodgeSec);
	Register("invincibleStartSec", &invincibleStartSec);
	Register("invincibleEndSec", &invincibleEndSec);
	Register("recoverySec", &recoverySec);
	Register("cooldownSec", &cooldownSec);
	Register("cancelToAttack", &cancelToAttack);
	Register("cancelStartSec", &cancelStartSec);

	Register("justBeforeSec", &justBeforeSec);
	Register("justAfterSec", &justAfterSec);
	Register("justMarginMeters", &justMarginMeters);
	Register("enemySlowScale", &enemySlowScale);
	Register("playerSlowScale", &playerSlowScale);
	Register("slowHoldSec", &slowHoldSec);
	Register("slowReturnSec", &slowReturnSec);
	Register("slowReturnPower", &slowReturnPower);
	Register("zoomFovDegrees", &zoomFovDegrees);
	Register("zoomDurationSec", &zoomDurationSec);
	Register("counterWindowSec", &counterWindowSec);
	Register("counterDamageMultiplier", &counterDamageMultiplier);
	Register("feedbackIntensity", &feedbackIntensity);
	Register("showJustWindow", &showJustWindow);
}
