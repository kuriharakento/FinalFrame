#include "HitFeedbackPlayer.h"
#include "EffectLayers.h"
#include "GameClockNames.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

#include "audio/SoundBoard.h"
#include "base/Camera.h"
#include "effects/particle/ParticleEffect.h"
#include "effects/particle/ParticleManager.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/component/action/common/PhysicsComponent.h"
#include "graphics/3d/IRenderable3d.h"
#include "settings/GameSettings.h"
#include "input/GameInput.h"
#include "input/Input.h"
#include "engine/base/PathManager.h"
#include "time/TimeManager.h"

namespace
{
using KCE::Vector3;

// モーターの上限（XInput の仕様）
constexpr int kMaxMotor = 65535;
// 向きがほぼゼロとみなす長さ
constexpr float kDirectionEpsilon = 1e-4f;
// なめらかに戻すときの減り方の指数。2 で最初に早く、最後にゆっくり戻る
constexpr float kSmoothFadePower = 2.0f;
// 強さの下限。0 だと全部消えるので、ほぼ 0 は「出さない」扱いにする
constexpr float kMinScale = 1e-3f;
// いちばん弱い当たりのときの音量の倍率。0 に近いと、当たったのに聞こえなくなる
constexpr float kMinSoundVolumeScale = 0.6f;
// パーティクル定義の置き場（application/Resources からの相対）と拡張子
constexpr char kParticleDirectory[] = "json/arena/effects/";
constexpr char kParticleExtension[] = ".json";
// 初めて使うときに先に作っておくエフェクトの数（再生のたびにファイルを読まないため）
constexpr size_t kParticleWarmupCount = 2;
// 衝撃波の輪を寝かせる高さ（m）。石畳に埋まらないよう少し浮かせる
constexpr float kRingFloorHeight = 0.06f;

/** @brief パーティクルの定義を ParticleManager に登録する（登録済みなら何もしない）。使えるなら true */
bool EnsureParticleDefinition(KCE::ParticleManager& particles, const std::string& name)
{
	if (particles.HasEffectDefinition(name))
	{
		return true;
	}
	std::error_code error;
	const std::filesystem::path file = KCE::PathManager::ResolveApplicationResource(std::string(kParticleDirectory) + name + kParticleExtension);
	if (!std::filesystem::exists(file, error))
	{
		return false;
	}
	particles.LoadEffectDefinition(name, file.string());
	particles.Warmup(name, kParticleWarmupCount);
	return true;
}

// 斬りの長さ（m）から重さを決める。1段目と締めの長さに合わせてある
constexpr float kLightSlashLength = 2.0f;
constexpr float kHeavySlashLength = 4.8f;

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

bool PlayEffect(const std::string& name, const KCE::Vector3& position)
{
	KCE::ParticleManager& particles = *KCE::ParticleManager::GetInstance();
	if (!EnsureParticleDefinition(particles, name))
	{
		return false;
	}
	particles.Play(name, position);
	return true;
}

void PreloadHitEffects(const HitFeedbackProfile& profile)
{
	KCE::ParticleManager& particles = *KCE::ParticleManager::GetInstance();
	for (const std::string* name : { &profile.particleName, &profile.ringParticleName })
	{
		if (!name->empty())
		{
			EnsureParticleDefinition(particles, *name);
		}
	}
}

KCE::ParticleEffect* PlayLoopEffect(const std::string& name, const KCE::Vector3& position)
{
	KCE::ParticleManager& particles = *KCE::ParticleManager::GetInstance();
	if (!EnsureParticleDefinition(particles, name))
	{
		return nullptr;
	}
	KCE::ParticleEffect* effect = particles.Play(name, position);
	if (effect)
	{
		effect->SetAutoRemove(false);
	}
	return effect;
}

void ReleaseEffect(KCE::ParticleEffect*& effect)
{
	if (effect)
	{
		effect->Stop();
		effect->SetAutoRemove(true);
		effect = nullptr;
	}
}

void HitFeedbackPlayer::Play(const HitFeedbackProfile& profile, const HitContext& context)
{
	const float scale = ComputeScale(context.intensity, profile.intensityExponent);
	if (scale <= kMinScale)
	{
		return;
	}
	PlayHitStop(profile, context, scale);
	PlaySlow(profile, scale);
	if (context.shakesCamera)
	{
		PlayShake(profile, context, scale);
	}
	PlayFlash(profile, context, scale);
	PlayKnockback(profile, context, scale);
	PlayVibration(profile, scale);
	PlayParticles(profile, context);
	PlayChroma(profile, scale);
	if (!profile.soundName.empty())
	{
		SoundBoard::GetInstance().Play(profile.soundName, kMinSoundVolumeScale + (1.0f - kMinSoundVolumeScale) * scale, context.semitones);
	}
}

namespace
{
/** @brief 火花の名前から、線の演出の大きさと色を決める */
void BurstStyle(const std::string& name, float& size, CyberBurst::Tone& tone)
{
	const auto has = [&name](const char* key) { return name.find(key) != std::string::npos; };
	tone = has("deflect") ? CyberBurst::Tone::Hard : has("parry") ? CyberBurst::Tone::Guard : (has("boss") ? CyberBurst::Tone::Break : CyberBurst::Tone::Hit);
	size = has("boss") ? 2.2f : has("parry") ? 1.1f : has("strong") ? 1.0f : has("just") ? 0.9f : has("weak") ? 0.5f : 0.7f;
}
} // namespace

void HitFeedbackPlayer::PlayParticles(const HitFeedbackProfile& profile, const HitContext& context)
{
	if (profile.particleName.empty() && profile.ringParticleName.empty())
	{
		return;
	}
	// 出す位置: 指定があればそれ、無ければ被弾側、攻撃側の順
	KCE::Vector3 position;
	if (context.hasPosition)
	{
		position = context.position;
	}
	else if (context.target)
	{
		position = context.target->GetPosition();
	}
	else if (context.attacker)
	{
		position = context.attacker->GetPosition();
	}
	else
	{
		return;
	}

	// 斬りが通った時だけ、層を重ねた演出にする。弾かれた時は今までどおり
	EffectLayers& layers = EffectLayers::GetInstance();
	const bool deflected = profile.particleName.find("deflect") != std::string::npos;
	if (layers.IsEnabled() && !deflected && context.slashLength > 0.0f && context.slashDirection.LengthSquared() > kDirectionEpsilon)
	{
		KCE::Vector3 push;
		NormalizeHorizontal(context.direction, push);
		layers.PlayHit(position, push, context.slashDirection, std::clamp((context.slashLength - kLightSlashLength) / (kHeavySlashLength - kLightSlashLength), 0.0f, 1.0f), context.bodyScale);
		return;
	}

	if (!profile.particleName.empty())
	{
		float size = 1.0f;
		CyberBurst::Tone tone = CyberBurst::Tone::Hit;
		BurstStyle(profile.particleName, size, tone);
		burst_.Emit(position, context.direction, size * context.impactScale, tone);
	}
	burst_.EmitSlash(position, context.slashDirection, context.slashLength, context.slashSec, context.target);

	KCE::ParticleManager& particles = *KCE::ParticleManager::GetInstance();
	if (!profile.particleName.empty() && EnsureParticleDefinition(particles, profile.particleName))
	{
		particles.Play(profile.particleName, position);
	}
	if (!profile.ringParticleName.empty() && EnsureParticleDefinition(particles, profile.ringParticleName))
	{
		// 輪は当たった高さではなく、足元に出す
		particles.Play(profile.ringParticleName, { position.x, kRingFloorHeight, position.z });
	}
}

void HitFeedbackPlayer::PlayChroma(const HitFeedbackProfile& profile, float scale)
{
	chroma_.Start(profile.chromaOffset * scale, profile.chromaDurationSec, profile.chromaCurve);
}

void HitFeedbackPlayer::PlayHitStop(const HitFeedbackProfile& profile, const HitContext& context, float scale) const
{
	auto& time = KCE::TimeManager::GetInstance();
	const KCE::GameObject* objects[2] = { context.attacker, context.target };
	const bool fixed = context.hitStopSec >= 0.0f;
	const float seconds[2] = { fixed ? context.hitStopSec : profile.hitStopAttackerSec * scale, fixed ? context.hitStopSec + context.targetHoldSec : profile.hitStopTargetSec * scale };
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
	shake.positionIntensity *= scale * context.impactScale;
	shake.rotationIntensity *= scale * context.impactScale;
	camera_->StartShake(shake, context.direction);
}

void HitFeedbackPlayer::PlayFlash(const HitFeedbackProfile& profile, const HitContext& context, float scale)
{
	const float flashSec = profile.flashDurationSec * context.flashSecScale;
	if (!context.target || flashSec <= 0.0f)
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
	else
	{
		FollowBaseColor(*slot);
	}
	slot->active = true;
	slot->target = context.target;
	slot->flashRgb = { profile.flashColor[0] * context.flashTint.x, profile.flashColor[1] * context.flashTint.y, profile.flashColor[2] * context.flashTint.z };
	slot->peak = std::clamp(scale, 0.0f, 1.0f);
	slot->duration = flashSec;
	slot->remaining = flashSec;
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
	if (profile.vibrationDurationSec <= 0.0f || !GameSettings::GetInstance().Get().vibration)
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

void HitFeedbackPlayer::FollowBaseColor(FlashSlot& slot) const
{
	KCE::IRenderable3d* renderable = slot.target->GetRenderable3d();
	if (!renderable)
	{
		return;
	}
	const KCE::Vector4 current = renderable->GetColor();
	if (current.x != slot.applied.x || current.y != slot.applied.y || current.z != slot.applied.z || current.w != slot.applied.w)
	{
		slot.baseColor = current;
	}
}

void HitFeedbackPlayer::ApplyFlash(FlashSlot& slot) const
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
	slot.applied = {
		base.x + (slot.flashRgb.x - base.x) * mix,
		base.y + (slot.flashRgb.y - base.y) * mix,
		base.z + (slot.flashRgb.z - base.z) * mix,
		base.w };
	renderable->SetColor(slot.applied);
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
		FollowBaseColor(slot);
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

	burst_.Update(realDt);
	EffectLayers::GetInstance().Update(realDt, KCE::TimeManager::GetInstance().GetDeltaTime(GameClockNames::kEnemy));

	// 色収差パルス
	chroma_.Update(realDt);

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
	chroma_.Reset();
	burst_.Clear();
	EffectLayers::GetInstance().Clear();
	for (FlashSlot& slot : flashes_)
	{
		slot = FlashSlot{};
	}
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
	burst_.Detach(target);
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
