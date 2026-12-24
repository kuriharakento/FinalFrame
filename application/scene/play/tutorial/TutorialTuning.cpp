#include "TutorialTuning.h"

TutorialTuning::TutorialTuning()
{
	Register("roomHalfSize", &roomHalfSize);
	Register("moveGoalRadius", &moveGoalRadius);
	Register("riftDistance", &riftDistance);
	Register("riftEnterRadius", &riftEnterRadius);

	Register("successHoldSec", &successHoldSec);
	Register("textFadeSec", &textFadeSec);
	Register("skipHoldSec", &skipHoldSec);

	Register("trainTelegraphSec", &trainTelegraphSec);
	Register("trainRecoverySec", &trainRecoverySec);
	Register("trainDamage", &trainDamage);
	Register("trainMoveSpeed", &trainMoveSpeed);
	Register("trainRushRange", &trainRushRange);
	Register("trainRushDistance", &trainRushDistance);
	Register("trainRushLockSec", &trainRushLockSec);
	Register("mixedSwapSec", &mixedSwapSec);
	Register("dummyHp", &dummyHp);
	Register("respawnDelaySec", &respawnDelaySec);

	Register("trainJustBeforeSec", &trainJustBeforeSec);
	Register("trainJustAfterSec", &trainJustAfterSec);
	Register("trainParryBeforeSec", &trainParryBeforeSec);
	Register("trainParryAfterSec", &trainParryAfterSec);
	Register("trainParryStanceSec", &trainParryStanceSec);

	Register("healBelowRatio", &healBelowRatio);
}
