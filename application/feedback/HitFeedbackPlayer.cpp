#include "HitFeedbackPlayer.h"

#include <algorithm>
#include <cmath>

#include "base/Camera.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "graphics/3d/IRenderable3d.h"
#include "input/GameInput.h"
#include "input/Input.h"
#include "effects/particle/ParticleManager.h"
#include "manager/effect/PostProcessManager.h"
#include "time/TimeManager.h"
#include "engine/base/PathManager.h"

namespace
{
using KCE::Vector3;

// パーティクル定義の置き場（application/Resources からの相対）。名前に .json を付けて探す
constexpr char kParticleFolder[] = "json/particles/hit/";
// 位置が無いとき、被弾側の足元からこれだけ上（胸の高さ）に出す
constexpr float kDefaultHitHeight = 1.0f;
// 衝撃波を出す強さの下限。弱い当たりは火花だけにして、画面をうるさくしない
constexpr float kShockwaveMinScale = 0.35f;
// 色収差がなめらかに戻るときの指数。2 で最初に大きく、最後にゆっくり戻る
constexpr float kChromaticFadePower = 2.0f;
// 色収差のずれ量が、これ以下になったら終わりとみなす
constexpr float kChromaticEpsilon = 1e-3f;

// モーターの上限（XInput の仕様）
constexpr int kMaxMotor = 65535;
// 向きがほぼゼロとみなす長さ
constexpr float kDirectionEpsilon = 1e-4f;
// なめらかに戻すときの減り方の指数。2 で最初に早く、最後にゆっくり戻る
constexpr float kSmoothFadePower = 2.0f;
// 強さの下限。0 だと全部消えるので、ほぼ 0 は「出さない」扱いにする
constexpr float kMinScale = 1e-3f;

/** @brief 強さ（0〜1）にプロファイルの指数を掛けて、全体のスケールにする */
float ComputeScale(float intensity, float exponent)
{
	const float clamped = std::clamp(intensity, 0.0f, 1.0f);
	return std::pow(clamped, (std::max)(exponent, kMinScale));
}

/** @brief 水平（XZ）の単位ベクトルにする。ほぼゼロなら false */
bool NormalizeHorizontal(const Vector3& v, Vector3& out)
{
	const float length = std::sqrt(v.x * v.x + v.z * v.z);
	if (length < kDirectionEpsilon)
	{
		return false;
	}
	out = { v.x / length, 0.0f, v.z / length };
	return true;
}
} // namespace

void HitFeedbackPlayer::Play(const HitFeedbackProfile& profile, const HitContext& context)
{
	const float scale = ComputeScale(context.intensity, profile.intensityExponent);
	if (scale <= kMinScale)
	{
		return;
	}
	PlayHitStop(profile, context, scale);
	PlaySlow(profile, scale);
	PlayShake(profile, context, scale);
	PlayFlash(profile, context, scale);
	PlayKnockback(profile, context, scale);
	PlayVibration(profile, scale);
	PlayParticles(profile, context, scale);
	PlayChromatic(profile, scale);
	// SE は枠だけ（soundName）。足すときは Audio::PlayWave(name) をここから呼ぶ
}

void HitFeedbackPlayer::PlayParticles(const HitFeedbackProfile& profile, const HitContext& context, float scale) const
{
	if (profile.particleName.empty() && profile.shockwaveName.empty())
	{
		return;
	}
	// 出す場所。位置の指定があればそれ、無ければ被弾側の胸の高さ。どちらも無ければ出さない
	Vector3 position;
	if (context.hasPosition)
	{
		position = context.position;
	}
	else if (context.target)
	{
		position = context.target->GetPosition();
		position.y += kDefaultHitHeight;
	}
	else
	{
		return;
	}

	auto* particles = KCE::ParticleManager::GetInstance();
	const auto play = [&](const std::string& name)
	{
		// 登録は名前と場所を覚えるだけで軽い。毎回呼んで、シーンごとの登録漏れを防ぐ
		particles->LoadEffectDefinition(name, KCE::PathManager::ResolveApplicationResource(kParticleFolder + name + ".json").string());
		particles->Play(name, position);
	};
	if (!profile.particleName.empty())
	{
		play(profile.particleName);
	}
	if (!profile.shockwaveName.empty() && scale >= kShockwaveMinScale)
	{
		play(profile.shockwaveName);
	}
}

void HitFeedbackPlayer::PlayChromatic(const HitFeedbackProfile& profile, float scale)
{
	if (!postProcess_ || profile.chromaticOffset <= 0.0f || profile.chromaticDurationSec <= 0.0f)
	{
		return;
	}
	const float peak = profile.chromaticOffset * scale;
	KCE::CRTEffect& crt = *postProcess_->crtEffect_;
	if (!chromaticActive_)
	{
		// 新しく始めるので、パルスの前の状態を覚える（保存済みの CRT 設定を壊さないため）
		chromaticBaseEnabled_ = crt.IsEnabled();
		chromaticBaseCrt_ = crt.IsCrtEnabled() ? 1 : 0;
		chromaticBaseChroma_ = crt.IsChromaticAberrationEnabled() ? 1 : 0;
		chromaticBaseOffset_ = crt.GetChromaticAberrationOffset();
		chromaticActive_ = true;
		chromaticPeak_ = peak;
	}
	else
	{
		// 続けて当たったときは、強いほうの量を残す
		chromaticPeak_ = (std::max)(chromaticPeak_, peak);
	}
	chromaticDuration_ = profile.chromaticDurationSec;
	chromaticRemaining_ = profile.chromaticDurationSec;
	// 色収差はシェーダーで CRT の一部。走査線と歪みは触らないので、保存済みの設定のまま
	crt.SetEnabled(true);
	crt.SetCrtEnabled(1);
	crt.SetChromaticAberrationEnabled(1);
	crt.SetChromaticAberrationOffset(chromaticPeak_);
}

void HitFeedbackPlayer::RestoreChromatic()
{
	if (!chromaticActive_)
	{
		return;
	}
	chromaticActive_ = false;
	if (!postProcess_)
	{
		return;
	}
	KCE::CRTEffect& crt = *postProcess_->crtEffect_;
	crt.SetChromaticAberrationOffset(chromaticBaseOffset_);
	crt.SetChromaticAberrationEnabled(chromaticBaseChroma_);
	crt.SetCrtEnabled(chromaticBaseCrt_);
	crt.SetEnabled(chromaticBaseEnabled_);
}

void HitFeedbackPlayer::PlayHitStop(const HitFeedbackProfile& profile, const HitContext& context, float scale) const
{
	auto& time = KCE::TimeManager::GetInstance();
	const KCE::GameObject* objects[2] = { context.attacker, context.target };
	const float seconds[2] = { profile.hitStopAttackerSec * scale, profile.hitStopTargetSec * scale };
	for (int i = 0; i < 2; ++i)
	{
		if (!objects[i] || seconds[i] <= 0.0f)
		{
			continue;
		}
		const KCE::ClockId clock = objects[i]->GetClock();
		// 専用の時計が無いと Game を止めて世界全体が固まる。それは別の演出（スロー）の役目なので止めない
		if (clock == time.GameClock())
		{
			continue;
		}
		time.StartHitStop(clock, seconds[i]);
	}
}

void HitFeedbackPlayer::PlaySlow(const HitFeedbackProfile& profile, float scale)
{
	if (profile.slowDurationSec <= 0.0f || profile.slowScale >= 1.0f)
	{
		return;
	}
	// 強さ 1 で slowScale、弱いほど 1（等速）に近づく
	const float newScale = 1.0f - (1.0f - (std::max)(profile.slowScale, 0.0f)) * scale;
	const float seconds = profile.slowDurationSec;
	if (slowActive_)
	{
		// すでにスロー中は、より遅いほうの倍率と、より長いほうの時間を残す
		slowScale_ = (std::min)(slowScale_, newScale);
		slowRemaining_ = (std::max)(slowRemaining_, seconds);
	}
	else
	{
		slowActive_ = true;
		slowScale_ = newScale;
		slowRemaining_ = seconds;
	}
	KCE::TimeManager::GetInstance().SetGameTimeScale(slowScale_);
}

void HitFeedbackPlayer::PlayShake(const HitFeedbackProfile& profile, const HitContext& context, float scale) const
{
	if (!camera_ || (profile.shake.positionIntensity <= 0.0f && profile.shake.rotationIntensity <= 0.0f))
	{
		return;
	}
	// 強さだけ変えたコピーを渡す（clock は "Real" など短い名前なので文字列の確保は起きない想定）
	KCE::ShakeProfile shake = profile.shake;
	shake.positionIntensity *= scale;
	shake.rotationIntensity *= scale;
	camera_->StartShake(shake, context.direction);
}

void HitFeedbackPlayer::PlayFlash(const HitFeedbackProfile& profile, const HitContext& context, float scale)
{
	if (!context.target || profile.flashDurationSec <= 0.0f)
	{
		return;
	}
	KCE::IRenderable3d* renderable = context.target->GetRenderable3d();
	if (!renderable)
	{
		return;
	}

	// 同じ対象の枠があればそれを使う（光る前の見た目を上書きしないため）。無ければ空き、満杯なら一番弱い枠
	FlashSlot* slot = nullptr;
	FlashSlot* weakest = nullptr;
	float weakestStrength = 0.0f;
	for (FlashSlot& s : flashes_)
	{
		if (s.active && s.target == context.target)
		{
			slot = &s;
			break;
		}
		if (!s.active)
		{
			if (!slot)
			{
				slot = &s;
			}
			continue;
		}
		const float strength = s.peak * (s.duration > 0.0f ? s.remaining / s.duration : 0.0f);
		if (!weakest || strength < weakestStrength)
		{
			weakest = &s;
			weakestStrength = strength;
		}
	}
	if (!slot)
	{
		// 満杯。新しいほうが強ければ置き換え、弱ければ捨てる
		if (scale < weakestStrength)
		{
			return;
		}
		RestoreFlash(*weakest);
		slot = weakest;
	}

	if (!(slot->active && slot->target == context.target))
	{
		// 新しく光らせるので、光る前の見た目を覚える
		slot->baseColor = renderable->GetColor();
		slot->baseLighting = renderable->IsEnableLighting();
		slot->baseForward = renderable->GetRenderingType() == KCE::RenderingType::Forward;
	}
	slot->active = true;
	slot->target = context.target;
	slot->flashRgb = { profile.flashColor[0], profile.flashColor[1], profile.flashColor[2] };
	slot->peak = std::clamp(scale, 0.0f, 1.0f);
	slot->duration = profile.flashDurationSec;
	slot->remaining = profile.flashDurationSec;
	slot->fade = profile.flashFade;
	slot->useRealClock = profile.flashUsesRealClock;

	// 光らせている間はライトを切って Forward にする。素材の色は掛け算なので、そのままだと暗い面は光って見えず、
	// Deferred の G-Buffer が LDR だと 1 を超えた色が頭打ちになる。LiveEditScene の HDR キューブと同じ手
	renderable->SetRenderingType(KCE::RenderingType::Forward);
	renderable->SetEnableLighting(false);
	ApplyFlash(*slot);
}

void HitFeedbackPlayer::PlayKnockback(const HitFeedbackProfile& profile, const HitContext& context, float scale) const
{
	if (!context.target || (profile.knockbackSpeed <= 0.0f && profile.knockbackUpSpeed <= 0.0f))
	{
		return;
	}
	auto* physics = context.target->GetComponent<KCE::GameObjectComponent::PhysicsComponent>();
	if (!physics)
	{
		return;
	}
	// 水平は攻撃の向き、上は +Y。向きが無いときは水平には飛ばさない
	Vector3 velocity = { 0.0f, profile.knockbackUpSpeed * scale, 0.0f };
	Vector3 horizontal;
	if (NormalizeHorizontal(context.direction, horizontal))
	{
		velocity.x = horizontal.x * profile.knockbackSpeed * scale;
		velocity.z = horizontal.z * profile.knockbackSpeed * scale;
	}
	// 加算ではなく上書き。連打しても飛距離が青天井にならない
	physics->SetExternalVelocity(velocity);
}

void HitFeedbackPlayer::PlayVibration(const HitFeedbackProfile& profile, float scale)
{
	if (profile.vibrationDurationSec <= 0.0f)
	{
		return;
	}
	const int left = static_cast<int>(std::clamp(profile.vibrationLeft, 0, kMaxMotor) * scale);
	const int right = static_cast<int>(std::clamp(profile.vibrationRight, 0, kMaxMotor) * scale);
	if (left <= 0 && right <= 0)
	{
		return;
	}
	// 今の振動より弱いときは上書きしない
	if (vibrationActive_ && (std::max)(left, right) < (std::max)(vibrationLeft_, vibrationRight_))
	{
		return;
	}
	vibrationActive_ = true;
	vibrationLeft_ = left;
	vibrationRight_ = right;
	vibrationRemaining_ = profile.vibrationDurationSec;
	// 振動を出した台を覚えておく（止めるときに、台が切り替わっていても同じ台を止める）
	vibrationPad_ = KCE::GameInput::GetInstance()->GetGamepadIndex();
	KCE::Input::GetInstance()->SetVibration(vibrationPad_, static_cast<WORD>(left), static_cast<WORD>(right));
}

void HitFeedbackPlayer::ApplyFlash(const FlashSlot& slot) const
{
	KCE::IRenderable3d* renderable = slot.target->GetRenderable3d();
	if (!renderable)
	{
		return;
	}
	// 混ぜ具合。Instant は終わるまで一定、Smooth は 1→0 へなめらかに
	const float t = slot.duration > 0.0f ? std::clamp(slot.remaining / slot.duration, 0.0f, 1.0f) : 0.0f;
	const float mix = slot.peak * (slot.fade == HitFlashFade::Smooth ? std::pow(t, kSmoothFadePower) : 1.0f);
	const KCE::Vector4& base = slot.baseColor;
	renderable->SetColor({
		base.x + (slot.flashRgb.x - base.x) * mix,
		base.y + (slot.flashRgb.y - base.y) * mix,
		base.z + (slot.flashRgb.z - base.z) * mix,
		base.w });
}

void HitFeedbackPlayer::RestoreFlash(FlashSlot& slot) const
{
	if (slot.active && slot.target)
	{
		if (KCE::IRenderable3d* renderable = slot.target->GetRenderable3d())
		{
			renderable->SetColor(slot.baseColor);
			renderable->SetEnableLighting(slot.baseLighting);
			renderable->SetRenderingType(slot.baseForward ? KCE::RenderingType::Forward : KCE::RenderingType::Deferred);
		}
	}
	slot.active = false;
	slot.target = nullptr;
}

void HitFeedbackPlayer::Update()
{
	const float realDt = KCE::RealClock().GetDeltaTime();

	// フラッシュ。実時間か対象の時計で残りを減らす
	for (FlashSlot& slot : flashes_)
	{
		if (!slot.active)
		{
			continue;
		}
		const float dt = slot.useRealClock ? realDt : slot.target->GetDeltaTime();
		slot.remaining -= dt;
		if (slot.remaining <= 0.0f)
		{
			RestoreFlash(slot);
		}
		else
		{
			ApplyFlash(slot);
		}
	}

	// 色収差。ずれ量を 1→0 へなめらかに下げて、終わったら CRT を元に戻す
	if (chromaticActive_)
	{
		chromaticRemaining_ -= realDt;
		const float t = chromaticDuration_ > 0.0f ? std::clamp(chromaticRemaining_ / chromaticDuration_, 0.0f, 1.0f) : 0.0f;
		const float offset = chromaticPeak_ * std::pow(t, kChromaticFadePower);
		if (chromaticRemaining_ <= 0.0f || offset <= kChromaticEpsilon)
		{
			RestoreChromatic();
		}
		else if (postProcess_)
		{
			postProcess_->crtEffect_->SetChromaticAberrationOffset(offset);
		}
	}

	// スロー
	if (slowActive_)
	{
		slowRemaining_ -= realDt;
		if (slowRemaining_ <= 0.0f)
		{
			slowActive_ = false;
			slowScale_ = 1.0f;
			KCE::TimeManager::GetInstance().SetGameTimeScale(1.0f);
		}
	}

	// 振動。止める処理は呼び出し側の仕事なのでここで止める
	if (vibrationActive_)
	{
		vibrationRemaining_ -= realDt;
		if (vibrationRemaining_ <= 0.0f)
		{
			vibrationActive_ = false;
			vibrationLeft_ = 0;
			vibrationRight_ = 0;
			KCE::Input::GetInstance()->SetVibration(vibrationPad_, 0, 0);
		}
	}
}

void HitFeedbackPlayer::Reset()
{
	for (FlashSlot& slot : flashes_)
	{
		slot = FlashSlot{};
	}
	RestoreChromatic();
	if (slowActive_)
	{
		slowActive_ = false;
		slowScale_ = 1.0f;
		KCE::TimeManager::GetInstance().SetGameTimeScale(1.0f);
	}
	if (vibrationActive_)
	{
		vibrationActive_ = false;
		vibrationLeft_ = 0;
		vibrationRight_ = 0;
		vibrationRemaining_ = 0.0f;
		KCE::Input::GetInstance()->SetVibration(vibrationPad_, 0, 0);
	}
}

void HitFeedbackPlayer::CancelTarget(const KCE::GameObject* target)
{
	if (!target)
	{
		return;
	}
	for (FlashSlot& slot : flashes_)
	{
		if (slot.active && slot.target == target)
		{
			RestoreFlash(slot);
		}
	}
}

size_t HitFeedbackPlayer::GetActiveFlashCount() const
{
	return static_cast<size_t>(std::count_if(flashes_.begin(), flashes_.end(), [](const FlashSlot& s) { return s.active; }));
}
