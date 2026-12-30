#include "RiftPassage.h"

#include <algorithm>
#include <cmath>

#include "graphics/2d/SpriteCommon.h"
#include "graphics/3d/Object3dCommon.h"
#include "scene/manager/SceneManager.h"
#include "scene/play/PlaySettings.h"

bool RiftPassage::carried_ = false;
float RiftPassage::carriedFlow_ = 0.0f;
RiftView RiftPassage::carriedView_ = RiftView::Ruins;

namespace
{
// 覆う秒と、開く秒
constexpr float kLeaveSec = 0.3f;
constexpr float kArriveSec = 0.45f;
// 読み込み直後の長いコマで、開く動きを飛ばさない
constexpr float kMaxStepSec = 0.033f;
// 読み込みの合間は間隔が広いので、こっちは長めまで通す
constexpr float kMaxDriftSec = 0.1f;
// 中を進む速さ（1 で輪が1周分に近い）
constexpr float kFlowSpeed = 0.55f;
// 裂け目の大きさ（m）。場面の中の SpaceRift と同じ形にする
constexpr KCE::Vector2 kRiftHalfSize = { 1.35f, 2.35f };
// 止まっている間に固まったと思われないように、右下に出す文
constexpr float kNoteMargin = 64.0f;
constexpr float kNoteFontSize = 26.0f;
constexpr KCE::Vector4 kNoteInk = { 0.82f, 0.9f, 1.0f, 0.85f };
constexpr UINT kScreenVertices = 3;
} // namespace

void RiftPassage::Initialize(KCE::SceneManager* sceneManager)
{
	sceneManager_ = sceneManager;
	canvas_.Initialize(sceneManager);
	renderer_.Initialize(sceneManager->GetObject3dCommon()->GetDXCommon(), true);
	// 前の場面が決めた行き先を引き継ぐ
	view_ = carried_ ? carriedView_ : RiftView::Ruins;
	hasDestination_ = false;
	state_ = carried_ ? State::Arriving : State::Idle;
	flow_ = carriedFlow_;
	age_ = 0.0f;
	cover_ = 0.0f;
	next_ = nullptr;
	carried_ = false;
}

void RiftPassage::Leave(const char* sceneName)
{
	if (IsLeaving())
	{
		return;
	}
	next_ = sceneName;
	state_ = State::Leaving;
	age_ = 0.0f;
}

void RiftPassage::SetCover(float cover)
{
	cover_ = std::clamp(cover, 0.0f, 1.0f);
}

void RiftPassage::Go(const char* sceneName)
{
	if (state_ == State::Gone || !sceneManager_)
	{
		return;
	}
	state_ = State::Gone;
	carried_ = true;
	carriedFlow_ = flow_;
	if (!hasDestination_)
	{
		view_ = PlaySettings::forestField ? RiftView::Forest : RiftView::Ruins;
	}
	carriedView_ = view_;
	// 切り替わるのは次のコマの頭。このコマの絵が、読み込みの間ずっと残る
	sceneManager_->ChangeScene(sceneName);
}

void RiftPassage::Drift(float dt)
{
	flow_ += (std::min)(dt, kMaxDriftSec) * kFlowSpeed;
	if (state_ == State::Gone)
	{
		carriedFlow_ = flow_;
	}
}

void RiftPassage::Update(float dt)
{
	const float step = (std::min)(dt, kMaxStepSec);
	flow_ += step * kFlowSpeed;
	age_ += step;
	if (state_ == State::Leaving && age_ >= kLeaveSec)
	{
		Go(next_);
	}
	else if (state_ == State::Arriving && age_ >= kArriveSec)
	{
		state_ = State::Idle;
	}
}

void RiftPassage::SetDestination(RiftView view)
{
	view_ = view;
	hasDestination_ = true;
}

void RiftPassage::Draw()
{
	// enter は裂け目が広がって画面を覆う進み、burst は行き先へ抜ける進み
	float enter = cover_;
	float burst = 0.0f;
	if (state_ == State::Leaving)
	{
		enter = (std::max)(enter, std::clamp(age_ / kLeaveSec, 0.0f, 1.0f));
	}
	else if (state_ == State::Gone)
	{
		enter = 1.0f;
	}
	else if (state_ == State::Arriving)
	{
		enter = 1.0f;
		burst = std::clamp(age_ / kArriveSec, 0.0f, 1.0f);
	}
	if (enter <= 0.0f)
	{
		return;
	}
	// 覆っている間は、行き先が決まる前でも絵を出せるようにする
	const RiftView view = hasDestination_ || state_ == State::Arriving || state_ == State::Gone ? view_
		: (PlaySettings::forestField ? RiftView::Forest : RiftView::Ruins);
	RiftRenderer::Constants constants;
	constants.mode = RiftRenderer::kModeScreen;
	constants.time = flow_;
	constants.halfSize = kRiftHalfSize;
	constants.enter = enter;
	constants.burst = burst;
	constants.aspect = HudCanvas::kScreenWidth / HudCanvas::kScreenHeight;
	renderer_.Draw(constants, view, view, kScreenVertices);
	// あとの文字とスプライトのために、描画の設定を戻す
	sceneManager_->GetSpriteCommon()->CommonRenderingSetting();

	// 新しい場面の準備中は、まだ開き始めていない（age_ が 0）ので出したままにする
	if ((state_ != State::Arriving || age_ <= 0.0f) && enter >= 1.0f)
	{
		canvas_.Begin();
		canvas_.Text("ゆがみを通り抜け中……", HudCanvas::kScreenWidth - kNoteMargin, HudCanvas::kScreenHeight - kNoteMargin - kNoteFontSize, kNoteFontSize, kNoteInk, KCE::TextAlign::Right);
		canvas_.Draw();
	}
}
