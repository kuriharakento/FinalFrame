#include "TutorialTuning.h"

TutorialTuning::TutorialTuning()
{
	Register("roomHalfSize", &roomHalfSize);
	Register("moveGoalRadius", &moveGoalRadius);
	Register("riftDistance", &riftDistance);
	Register("riftEnterRadius", &riftEnterRadius);
	Register("cameraDistance", &cameraDistance);
	Register("cameraHeight", &cameraHeight);
	Register("spawnDistance", &spawnDistance);
	Register("spawnAngleDegrees", &spawnAngleDegrees);
	Register("companionSide", &companionSide);
	Register("companionHeight", &companionHeight);
	Register("riftCameraHeight", &riftCameraHeight);
	Register("riftLookAtHeight", &riftLookAtHeight);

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

	Register("bossTelegraphSec", &bossTelegraphSec);
	Register("bossIdleSec", &bossIdleSec);
	Register("bossParryRecoverSec", &bossParryRecoverSec);
	Register("bossBindWindowSec", &bossBindWindowSec);
	Register("bossBindSec", &bossBindSec);
	Register("bossBrokenSec", &bossBrokenSec);

	Register("helpSlowFails", &helpSlowFails);
	Register("helpTelegraphScale", &helpTelegraphScale);
	Register("helpWaitFails", &helpWaitFails);
	Register("helpWaitLeadSec", &helpWaitLeadSec);

	Register("trainJustBeforeSec", &trainJustBeforeSec);
	Register("trainJustAfterSec", &trainJustAfterSec);
	Register("trainParryBeforeSec", &trainParryBeforeSec);
	Register("trainParryAfterSec", &trainParryAfterSec);
	Register("trainParryStanceSec", &trainParryStanceSec);

	Register("healBelowRatio", &healBelowRatio);
}
