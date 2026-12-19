#include "TutorialTuning.h"

TutorialTuning::TutorialTuning()
{
	Register("roomHalfSize", &roomHalfSize);
	Register("moveGoalRadius", &moveGoalRadius);
	Register("exitHalfWidth", &exitHalfWidth);
	Register("exitDepth", &exitDepth);

	Register("successHoldSec", &successHoldSec);
	Register("textFadeSec", &textFadeSec);
	Register("skipHoldSec", &skipHoldSec);

	Register("trainTelegraphSec", &trainTelegraphSec);
	Register("trainRecoverySec", &trainRecoverySec);
	Register("trainDamage", &trainDamage);
	Register("trainMoveSpeed", &trainMoveSpeed);
	Register("dummyHp", &dummyHp);
	Register("respawnDelaySec", &respawnDelaySec);

	Register("trainJustBeforeSec", &trainJustBeforeSec);
	Register("trainJustAfterSec", &trainJustAfterSec);
	Register("trainParryBeforeSec", &trainParryBeforeSec);
	Register("trainParryAfterSec", &trainParryAfterSec);
	Register("trainParryStanceSec", &trainParryStanceSec);

	Register("healBelowRatio", &healBelowRatio);
}
