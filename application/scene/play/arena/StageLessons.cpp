#include "StageLessons.h"

#include <algorithm>

namespace
{
constexpr char kLessonsPath[] = "json/arena/stage_lessons.json";
} // namespace

StageLessonsTuning::StageLessonsTuning()
{
	Register("compactAfterSuccess", &compactAfterSuccess);
	Register("fullAfterHits", &fullAfterHits);
	Register("firstSlowScale", &firstSlowScale);
	Register("firstSlowMaxSec", &firstSlowMaxSec);
	Register("tipGapSec", &tipGapSec);
}

void StageLessons::Reset()
{
	tuning_.Load(kLessonsPath);
	successes_ = 0;
	hitsInRow_ = 0;
	parrySlowUsed_ = false;
	dodgeSlowUsed_ = false;
	slowing_ = DefendCue::None;
	slowSec_ = 0.0f;
	bindTaught_ = false;
	coreTaught_ = false;
	finalTaught_ = false;
	tipWait_ = 0.0f;
}

void StageLessons::OnDefended()
{
	hitsInRow_ = 0;
	++successes_;
}

void StageLessons::OnHit()
{
	// 続けて受けたら、覚え直し
	if (++hitsInRow_ >= tuning_.fullAfterHits)
	{
		successes_ = 0;
	}
}

DefendCue StageLessons::Filter(DefendCue cue, CueMode mode) const
{
	return mode == CueMode::Hide ? DefendCue::None : cue;
}

bool StageLessons::IsCompact(CueMode mode) const
{
	return mode == CueMode::Auto && successes_ >= tuning_.compactAfterSuccess;
}

float StageLessons::UpdateSlow(DefendCue cue, float realDt)
{
	if (slowing_ == DefendCue::None)
	{
		bool* used = cue == DefendCue::Parry ? &parrySlowUsed_ : cue == DefendCue::Dodge ? &dodgeSlowUsed_ : nullptr;
		if (!used || *used)
		{
			return 1.0f;
		}
		*used = true;
		slowing_ = cue;
		slowSec_ = 0.0f;
	}
	slowSec_ += realDt;
	// 押すか、攻撃が過ぎたら終わり
	if (cue != slowing_ || slowSec_ > tuning_.firstSlowMaxSec)
	{
		slowing_ = DefendCue::None;
		return 1.0f;
	}
	return tuning_.firstSlowScale;
}

const char* StageLessons::UpdateBossTip(bool fighting, bool canBind, bool bound, bool canFinal, float realDt)
{
	tipWait_ = (std::max)(tipWait_ - realDt, 0.0f);
	if (!fighting)
	{
		return nullptr;
	}
	// 核は縛っている間しか斬れないので、待たせない
	if (bound && !coreTaught_)
	{
		coreTaught_ = true;
		tipWait_ = tuning_.tipGapSec;
		return "口の中の核を斬れ";
	}
	if (tipWait_ > 0.0f)
	{
		return nullptr;
	}
	const char* tip = nullptr;
	if (canBind && !bindTaught_)
	{
		bindTaught_ = true;
		tip = "お供を呼んで縛れ";
	}
	else if (canFinal && !finalTaught_)
	{
		finalTaught_ = true;
		tip = "必殺技が使える";
	}
	if (tip)
	{
		tipWait_ = tuning_.tipGapSec;
	}
	return tip;
}
