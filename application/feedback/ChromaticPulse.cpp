#include "ChromaticPulse.h"

#include <algorithm>

#include "effects/postprocess/CRTEffect.h"
#include "manager/effect/PostProcessManager.h"

namespace
{
// Pulse カーブで、ピークに達するまでの割合（0〜1）
constexpr float kPulseAttackRatio = 0.2f;
// CRT のフラグの ON / OFF
constexpr int kFlagOn = 1;
constexpr int kFlagOff = 0;

/** @brief 経過の割合（0〜1）から、強さ（0〜1）を求める */
float EvaluateCurve(ChromaCurve curve, float t)
{
	const float clamped = std::clamp(t, 0.0f, 1.0f);
	if (curve == ChromaCurve::Pulse)
	{
		if (clamped < kPulseAttackRatio)
		{
			return clamped / kPulseAttackRatio;
		}
		const float fall = (1.0f - clamped) / (1.0f - kPulseAttackRatio);
		return fall * fall;
	}
	const float rest = 1.0f - clamped;
	return rest * rest;
}
} // namespace

void ChromaticPulse::Start(float peakOffset, float durationSec, ChromaCurve curve)
{
	if (!postProcess_ || peakOffset <= 0.0f || durationSec <= 0.0f)
	{
		return;
	}
	KCE::CRTEffect& crt = *postProcess_->crtEffect_;

	if (!active_)
	{
		// 開始前の状態を覚えて、色収差だけが出るように CRT を一時的に整える
		savedEnabled_ = crt.IsEnabled();
		savedCrtEnabled_ = crt.IsCrtEnabled() ? kFlagOn : kFlagOff;
		savedScanline_ = crt.IsScanlineEnabled() ? kFlagOn : kFlagOff;
		savedDistortion_ = crt.IsDistortionEnabled() ? kFlagOn : kFlagOff;
		savedChroma_ = crt.IsChromaticAberrationEnabled() ? kFlagOn : kFlagOff;
		savedOffset_ = crt.GetChromaticAberrationOffset();
		crtWasLive_ = savedEnabled_ && savedCrtEnabled_ != kFlagOff;
		peak_ = peakOffset;
		duration_ = durationSec;
		curve_ = curve;
		active_ = true;

		crt.SetEnabled(true);
		crt.SetCrtEnabled(kFlagOn);
		crt.SetChromaticAberrationEnabled(kFlagOn);
		if (!crtWasLive_)
		{
			crt.SetScanlineEnabled(kFlagOff);
			crt.SetDistortionEnabled(kFlagOff);
		}
	}
	else
	{
		// 重なったら、強いほうの量と長いほうの時間を残す
		peak_ = (std::max)(peak_, peakOffset);
		duration_ = (std::max)(duration_ - elapsed_, durationSec);
		curve_ = curve;
	}
	elapsed_ = 0.0f;
	Apply();
}

void ChromaticPulse::Update(float realDeltaSec)
{
	if (!active_)
	{
		return;
	}
	elapsed_ += realDeltaSec;
	if (elapsed_ >= duration_)
	{
		Restore();
		return;
	}
	Apply();
}

void ChromaticPulse::Reset()
{
	if (active_)
	{
		Restore();
	}
}

void ChromaticPulse::Apply() const
{
	if (!postProcess_)
	{
		return;
	}
	const float strength = EvaluateCurve(curve_, duration_ > 0.0f ? elapsed_ / duration_ : 1.0f);
	// 元から色収差が効いていたなら、その量に上乗せする
	const float base = (crtWasLive_ && savedChroma_ != kFlagOff) ? savedOffset_ : 0.0f;
	postProcess_->crtEffect_->SetChromaticAberrationOffset(base + peak_ * strength);
}

void ChromaticPulse::Restore()
{
	active_ = false;
	if (!postProcess_)
	{
		return;
	}
	KCE::CRTEffect& crt = *postProcess_->crtEffect_;
	crt.SetChromaticAberrationOffset(savedOffset_);
	crt.SetChromaticAberrationEnabled(savedChroma_);
	crt.SetScanlineEnabled(savedScanline_);
	crt.SetDistortionEnabled(savedDistortion_);
	crt.SetCrtEnabled(savedCrtEnabled_);
	crt.SetEnabled(savedEnabled_);
}
