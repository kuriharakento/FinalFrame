#include "CinematicDirector.h"

#include <algorithm>

#include "input/GameInput.h"
#include "input/Input.h"
#include "sequencer/runtime/CutsceneManager.h"
#include "time/TimeManager.h"

namespace
{
// ゲームのカメラとのつなぎ（秒）。戻りの間は操作が止まったままなので、スキップの入力が操作に漏れない
constexpr float kBlendInSec = 0.35f;
constexpr float kBlendOutSec = 0.4f;
constexpr float kBarFadeSec = 0.3f;
// 黒帯。字幕（y=930 から）に重ならない高さ
// シーン開始の幕が明ける長さと、1コマで進める上限（読み込み直後の長いコマで飛ばさない）
constexpr float kCoverFadeSec = 0.4f;
constexpr float kCoverMaxStepSec = 0.033f;
constexpr float kBarHeight = 80.0f;
constexpr float kHintMarginRight = 40.0f;
constexpr float kHintOffsetY = 28.0f;
constexpr float kHintFontSize = 26.0f;
constexpr KCE::Vector4 kBarColor = { 0.0f, 0.0f, 0.0f, 1.0f };
constexpr KCE::Vector4 kHintColor = { 0.8f, 0.85f, 0.95f, 0.8f };
} // namespace

void CinematicDirector::Initialize(KCE::SceneManager* sceneManager)
{
	canvas_.Initialize(sceneManager);
	hasPending_ = false;
	playing_ = false;
	holding_ = false;
	barRate_ = 0.0f;
	cover_ = 1.0f;
}

void CinematicDirector::Request(const CinematicShot& shot)
{
	pending_ = shot;
	hasPending_ = true;
}

void CinematicDirector::Update()
{
	KCE::CutsceneManager* cutscene = KCE::CutsceneManager::GetInstance();
	if (playing_ && !cutscene->IsPlaying())
	{
		playing_ = false;
	}

	if (playing_)
	{
		KCE::Input* input = KCE::Input::GetInstance();
		const uint32_t pad = KCE::GameInput::GetInstance()->GetGamepadIndex();
		if (input->TriggerKeyRaw(DIK_SPACE) || input->IsButtonTriggeredRaw(pad, XINPUT_GAMEPAD_A) ||
			input->IsButtonTriggeredRaw(pad, XINPUT_GAMEPAD_B))
		{
			cutscene->Skip();
		}
	}
	else if (hasPending_ && (!cutscene->IsPlaying() || (pending_.cut && cutscene->GetState() == KCE::CutsceneManager::State::BlendingOut)))
	{
		hasPending_ = false;
		KCE::CutsceneRequest request;
		request.sequencePath = pending_.file;
		request.blendInTime = pending_.cut ? 0.0f : kBlendInSec;
		request.blendOutTime = kBlendOutSec;
		request.useOrigin = pending_.useOrigin;
		request.originPosition = pending_.origin;
		request.originYaw = pending_.yaw;
		request.holdCameraAfterFinish = pending_.holdCamera;
		playing_ = cutscene->Play(request);
		holding_ = playing_ && pending_.holdCamera;
		if (playing_ && pending_.cut)
		{
			// 画が切り替わるので、帯も最初から出しておく
			barRate_ = 1.0f;
		}
	}

	cover_ = (std::max)(0.0f, cover_ - (std::min)(KCE::RealClock().GetDeltaTime(), kCoverMaxStepSec) / kCoverFadeSec);
	const float step = KCE::RealClock().GetDeltaTime() / kBarFadeSec;
	barRate_ = std::clamp(barRate_ + (playing_ ? step : -step), 0.0f, 1.0f);
}

void CinematicDirector::Stop()
{
	hasPending_ = false;
	if (playing_ || holding_)
	{
		KCE::CutsceneManager::GetInstance()->Stop();
		playing_ = false;
		holding_ = false;
	}
	barRate_ = 0.0f;
}

bool CinematicDirector::IsBusy() const
{
	return hasPending_ || (playing_ && KCE::CutsceneManager::GetInstance()->IsPlaying());
}

bool CinematicDirector::Draw()
{
	if (barRate_ > 0.0f || cover_ > 0.0f)
	{
		const float height = kBarHeight * barRate_;
		canvas_.Begin();
		canvas_.Rect(0.0f, 0.0f, HudCanvas::kScreenWidth, height, kBarColor);
		canvas_.Rect(0.0f, HudCanvas::kScreenHeight - height, HudCanvas::kScreenWidth, height, kBarColor);
		// 飛ばしてすぐメニューが開くと Update が回らず playing_ が残るので、本体にも聞く
		if (playing_ && KCE::CutsceneManager::GetInstance()->IsPlaying())
		{
			canvas_.Text("スキップ  Space / Enter / パッド A", HudCanvas::kScreenWidth - kHintMarginRight,
				HudCanvas::kScreenHeight - height + kHintOffsetY, kHintFontSize, kHintColor, KCE::TextAlign::Right);
		}
		canvas_.Cover(kBarColor, cover_);
		canvas_.Draw();
	}
	return IsBusy() || cover_ > 0.0f;
}
