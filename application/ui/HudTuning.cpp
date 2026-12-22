#include "HudTuning.h"

HudTuning::HudTuning()
{
	Register("playerBarMarginX", &playerBarMarginX);
	Register("playerBarMarginY", &playerBarMarginY);
	Register("playerBarWidth", &playerBarWidth);
	Register("playerBarHeight", &playerBarHeight);
	Register("barBorder", &barBorder);
	Register("trailDelaySec", &trailDelaySec);
	Register("trailSpeed", &trailSpeed);
	Register("lowHpRatio", &lowHpRatio);
	Register("lowHpBlinkHz", &lowHpBlinkHz);
	Register("hitFlashSec", &hitFlashSec);
	Register("playerHpColor", &playerHpColor);
	Register("playerLowHpColor", &playerLowHpColor);

	Register("bossBarTop", &bossBarTop);
	Register("bossBarWidth", &bossBarWidth);
	Register("bossBarHeight", &bossBarHeight);
	Register("bossGaugeHeight", &bossGaugeHeight);
	Register("bossNameFontSize", &bossNameFontSize);
	Register("staggerNearRatio", &staggerNearRatio);
	Register("bossPhase1Color", &bossPhase1Color);
	Register("bossPhase2Color", &bossPhase2Color);
	Register("staggerColor", &staggerColor);
	Register("staggerNearColor", &staggerNearColor);

	Register("assistOffsetY", &assistOffsetY);
	Register("assistBarWidth", &assistBarWidth);
	Register("assistBarHeight", &assistBarHeight);
	Register("assistFontSize", &assistFontSize);
	Register("assistReadyColor", &assistReadyColor);
	Register("assistCooldownColor", &assistCooldownColor);

	Register("comboMarginX", &comboMarginX);
	Register("comboYRatio", &comboYRatio);
	Register("comboMinShow", &comboMinShow);
	Register("comboTimeoutSec", &comboTimeoutSec);
	Register("comboBaseFontSize", &comboBaseFontSize);
	Register("comboGrowPerHit", &comboGrowPerHit);
	Register("comboMaxFontSize", &comboMaxFontSize);
	Register("comboPopScale", &comboPopScale);
	Register("comboPopSec", &comboPopSec);
	Register("comboColor", &comboColor);

	Register("tutorialPanelTop", &tutorialPanelTop);
	Register("tutorialPanelWidth", &tutorialPanelWidth);
	Register("tutorialPanelHeight", &tutorialPanelHeight);
	Register("tutorialPanelAlpha", &tutorialPanelAlpha);
	Register("tutorialTextFontSize", &tutorialTextFontSize);
	Register("tutorialStepFontSize", &tutorialStepFontSize);
	Register("tutorialHintFontSize", &tutorialHintFontSize);
	Register("tutorialDotSize", &tutorialDotSize);
	Register("tutorialDotGap", &tutorialDotGap);
	Register("tutorialSlide", &tutorialSlide);
	Register("tutorialGlowSec", &tutorialGlowSec);
	Register("tutorialAccentColor", &tutorialAccentColor);
	Register("tutorialSuccessColor", &tutorialSuccessColor);

	Register("skipBarBottom", &skipBarBottom);
	Register("skipBarWidth", &skipBarWidth);
	Register("skipBarHeight", &skipBarHeight);
	Register("skipHintFontSize", &skipHintFontSize);
	Register("skipHintAlpha", &skipHintAlpha);
}
