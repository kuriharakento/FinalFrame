#include "FollowCameraController.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "base/Camera.h"
#include "input/GameInput.h"
#include "settings/GameSettings.h"

namespace
{
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;
// この長さ以下の入力は「入力なし」とみなす
constexpr float kInputEpsilon = 0.01f;
// 0 割りを避けるための最小のフレーム時間（秒）
constexpr float kMinDelta = 0.0001f;
// スティックをこの長さ以上倒していたら「倒し続けている」として加速の時間を進める
constexpr float kStickHoldThreshold = 0.85f;
// 倒すのをやめたとき、加速の時間が減る速さ（実時間の倍率）
constexpr float kStickHoldDecayRate = 4.0f;
// リセットが終わったとみなす角度の差（ラジアン）
constexpr float kResetFinishAngle = 0.5f * kDegToRad;
// 自動の背後への回り込みで、前へ進んでいるとみなす入力の下限
constexpr float kRecenterForwardThreshold = 0.1f;
// カメラの高さの下限（地面にめり込まない）
constexpr float kMinCameraHeight = 0.3f;
// pitch を ±90 度ぴったりにすると、真上・真下で向きが定まらなくなるので、その手前で止める（度）
constexpr float kPitchHardLimitDegrees = 85.0f;
// 相手がこれより近いと向きが暴れるので、回さない（m）
constexpr float kFocusMinDistance = 0.8f;

float WrapAngle(float angle)
{
	while (angle > kPi)
	{
		angle -= 2.0f * kPi;
	}
	while (angle < -kPi)
	{
		angle += 2.0f * kPi;
	}
	return angle;
}

float Clamp(float value, float low, float high)
{
	return value < low ? low : (value > high ? high : value);
}

// 追従の既定の角度（今までの固定カメラと同じになる角度）と、注視点からの半径
float DefaultPitch(const FollowCameraTuning& t)
{
	return std::atan2(t.height - t.lookAtHeight, t.distance);
}

float Radius(const FollowCameraTuning& t)
{
	const float up = t.height - t.lookAtHeight;
	return std::sqrt(t.distance * t.distance + up * up);
}
} // namespace

float FollowCameraController::GetYawRadians(const FollowCameraTuning& tuning) const
{
	return tuning.yawDegrees * kDegToRad + yawOffset_;
}

float FollowCameraController::GetYawDegrees(const FollowCameraTuning& tuning) const
{
	return GetYawRadians(tuning) * kRadToDeg;
}

float FollowCameraController::GetPitchDegrees(const FollowCameraTuning& tuning) const
{
	return (DefaultPitch(tuning) + pitchOffset_) * kRadToDeg;
}

void FollowCameraController::RequestReset()
{
	resetting_ = true;
}

void FollowCameraController::Initialize(const FollowCameraTuning& tuning, const KCE::Vector3& playerPosition, float arenaHalfSize)
{
	yawOffset_ = 0.0f;
	pitchOffset_ = 0.0f;
	yawVelocity_ = 0.0f;
	pitchVelocity_ = 0.0f;
	stickHoldTime_ = 0.0f;
	resetting_ = false;
	accumulatedDegrees_ = 0.0f;
	focus_ = {};
	sinceInput_ = 1000.0f;
	focusShift_ = { 0.0f, 0.0f, 0.0f };
	bossBlend_ = 0.0f;
	pivot_ = { playerPosition.x, 0.0f, playerPosition.z };
	limitHalfSize_ = arenaHalfSize;
}

void FollowCameraController::UpdateRotation(const FollowCameraTuning& t, float realDt, float playerYaw, const KCE::Vector2& moveInput)
{
	KCE::GameInput* input = KCE::GameInput::GetInstance();
	const float dt = (std::max)(realDt, 0.0f);

	// パッド（スティック）とキーボードの入力。キーボードも同じ感度で回る
	const KCE::Vector2 stick = input->GetCameraVector();
	const float stickLength = std::sqrt(stick.x * stick.x + stick.y * stick.y);
	if (stickLength >= kStickHoldThreshold)
	{
		stickHoldTime_ += dt;
	}
	else
	{
		stickHoldTime_ = (std::max)(0.0f, stickHoldTime_ - dt * kStickHoldDecayRate);
	}
	float accel = 1.0f;
	if (t.padAcceleration && t.padAccelerationTime > 0.0f)
	{
		accel += (t.padAccelerationScale - 1.0f) * Clamp(stickHoldTime_ / t.padAccelerationTime, 0.0f, 1.0f);
	}
	// 設定画面の感度と上下反転。調整値の向きをさらに返す
	const GameSettings& settings = GameSettings::GetInstance();
	const float sensitivity = settings.GetCameraSensitivityScale();
	const bool userInvertY = settings.Get().invertCameraY;
	const float padYSign = t.invertYPad != userInvertY ? -1.0f : 1.0f;
	// 回す速さ（ラジアン/秒）。y は「上を見る」が正なので、pitch（カメラの高さの角度）は逆向きに動かす
	float yawRate = stick.x * t.padSensitivityDegPerSec * sensitivity * accel * kDegToRad;
	float pitchRate = -stick.y * padYSign * t.padSensitivityDegPerSec * sensitivity * accel * kDegToRad;

	// マウス。移動量（ピクセル）なので、実時間で割って速さにそろえる（なめらかにする処理を同じ式で通すため）
	const KCE::Vector2 mouse = input->GetCameraMouseDelta();
	const float mouseYSign = t.invertYMouse != userInvertY ? -1.0f : 1.0f;
	const float mouseInvDt = 1.0f / (std::max)(dt, kMinDelta);
	yawRate += mouse.x * t.mouseSensitivityDegPerPixel * sensitivity * kDegToRad * mouseInvDt;
	pitchRate += -mouse.y * mouseYSign * t.mouseSensitivityDegPerPixel * sensitivity * kDegToRad * mouseInvDt;

	const bool hasCameraInput = (std::abs(yawRate) + std::abs(pitchRate)) > kInputEpsilon;

	sinceInput_ = hasCameraInput ? 0.0f : sinceInput_ + dt;

	// リセット。押したら始める。回す入力があったら、プレイヤーの操作を優先して止める
	if (input->IsTriggered(KCE::GameAction::CameraReset))
	{
		resetting_ = true;
	}
	else if (hasCameraInput)
	{
		resetting_ = false;
	}

	// 入力のなめらかさ。0 なら入力をそのまま使う
	if (t.rotationSmoothing <= 0.0f)
	{
		yawVelocity_ = yawRate;
		pitchVelocity_ = pitchRate;
	}
	else
	{
		const float k = 1.0f - std::exp(-t.rotationSmoothing * dt);
		yawVelocity_ += (yawRate - yawVelocity_) * k;
		pitchVelocity_ += (pitchRate - pitchVelocity_) * k;
	}
	const float yawStep = yawVelocity_ * dt;
	const float pitchStep = pitchVelocity_ * dt;
	yawOffset_ += yawStep;
	pitchOffset_ += pitchStep;
	accumulatedDegrees_ += (std::abs(yawStep) + std::abs(pitchStep)) * kRadToDeg;

	// 背後へ戻す目標。プレイヤーの向きの yaw と、既定の pitch
	const float baseYaw = t.yawDegrees * kDegToRad;
	if (resetting_)
	{
		const float k = 1.0f - std::exp(-t.resetSharpness * dt);
		// 一番近い回り方で戻す（遠回りしない）
		const float yawDiff = WrapAngle(playerYaw - (baseYaw + yawOffset_));
		yawOffset_ += yawDiff * k;
		pitchOffset_ += (0.0f - pitchOffset_) * k;
		yawVelocity_ = 0.0f;
		pitchVelocity_ = 0.0f;
		if (std::abs(yawDiff) < kResetFinishAngle && std::abs(pitchOffset_) < kResetFinishAngle)
		{
			resetting_ = false;
		}
	}
	else if (t.autoRecenter && !hasCameraInput && moveInput.y > kRecenterForwardThreshold)
	{
		// 前へ進んでいて、カメラを回していないときだけ、ゆっくり背後へ回り込む
		const float k = 1.0f - std::exp(-t.autoRecenterSharpness * dt);
		yawOffset_ += WrapAngle(playerYaw - (baseYaw + yawOffset_)) * k;
	}

	// yaw は巻き戻して溜めすぎない。pitch は上限と下限に収める
	yawOffset_ = WrapAngle(yawOffset_ + baseYaw) - baseYaw;
	const float defaultPitch = DefaultPitch(t);
	const float low = (std::max)(t.pitchMinDegrees, -kPitchHardLimitDegrees) * kDegToRad;
	const float high = (std::min)(t.pitchMaxDegrees, kPitchHardLimitDegrees) * kDegToRad;
	const float pitch = Clamp(defaultPitch + pitchOffset_, low, (std::max)(low, high));
	pitchOffset_ = pitch - defaultPitch;
}

void FollowCameraController::UpdateFocus(const FollowCameraTuning& t, const KCE::Vector3& playerPosition, float realDt)
{
	const float dt = (std::max)(realDt, 0.0f);
	const KCE::Vector3 to = { focus_.position.x - playerPosition.x, 0.0f, focus_.position.z - playerPosition.z };
	const float distance = std::sqrt(to.x * to.x + to.z * to.z);
	const bool active = t.focusEnabled && focus_.active && distance <= t.focusRange;

	if (active && !resetting_ && distance > kFocusMinDistance && sinceInput_ >= t.focusInputDelaySec)
	{
		const float diff = WrapAngle(std::atan2(to.x, to.z) - GetYawRadians(t));
		const float excess = std::abs(diff) - t.focusAngleDegrees * kDegToRad;
		if (excess > 0.0f)
		{
			const float step = (std::min)(excess * (1.0f - std::exp(-t.focusSharpness * dt)), t.focusMaxDegPerSec * kDegToRad * dt);
			yawOffset_ += diff > 0.0f ? step : -step;
		}
	}

	// 注視点を相手の側へ少し寄せる。ボスのときは引く
	KCE::Vector3 shift = { 0.0f, 0.0f, 0.0f };
	if (active && distance > kFocusMinDistance)
	{
		shift = to * ((std::min)(distance * t.focusShiftRatio, t.focusShiftMax) / distance);
	}
	const float k = 1.0f - std::exp(-t.focusBlendSharpness * dt);
	focusShift_ += (shift - focusShift_) * k;
	bossBlend_ += ((active && focus_.boss ? 1.0f : 0.0f) - bossBlend_) * k;
}

void FollowCameraController::Update(const FollowCameraTuning& t, KCE::Camera* camera, const KCE::Vector3& playerPosition, float playerYaw,
	float dt, float realDt, const KCE::Vector2& moveInput)
{
	if (!camera)
	{
		return;
	}
	UpdateRotation(t, realDt, playerYaw, moveInput);
	UpdateFocus(t, playerPosition, realDt);

	// 注視点の足元（XZ）への追従。ここだけゲームの dt で進める（ヒットストップ中は止まり、スローでは遅れが伸びる）
	const KCE::Vector3 base = { playerPosition.x, 0.0f, playerPosition.z };
	if (t.followSharpness <= 0.0f)
	{
		pivot_ = base;
	}
	else if (dt > 0.0f)
	{
		const float k = 1.0f - std::exp(-t.followSharpness * dt);
		pivot_ += (base - pivot_) * k;
	}

	// 注視点を中心にした球面の上。yaw=0 / 既定の pitch のとき、今までと同じ位置（後ろへ distance、上へ height）になる
	const float yaw = GetYawRadians(t);
	const float pitch = DefaultPitch(t) + pitchOffset_;
	const float radius = Radius(t) * (1.0f + (t.bossDistanceScale - 1.0f) * bossBlend_);
	const float horizontal = std::cos(pitch) * radius;
	KCE::Vector3 position = {
		pivot_.x + focusShift_.x - std::sin(yaw) * horizontal,
		t.lookAtHeight + std::sin(pitch) * radius,
		pivot_.z + focusShift_.z - std::cos(yaw) * horizontal
	};

	// アリーナの外へ出すぎない。地面にもめり込まない
	const float limit = limitHalfSize_ + t.cameraBoundaryMargin;
	position.x = Clamp(position.x, -limit, limit);
	position.z = Clamp(position.z, -limit, limit);
	position.y = (std::max)(position.y, kMinCameraHeight);

	// 注視点（プレイヤーの足元の真上）へ向ける。x は下向きが正
	const KCE::Vector3 lookAt = { base.x + focusShift_.x, t.lookAtHeight, base.z + focusShift_.z };
	const KCE::Vector3 dir = lookAt - position;
	const float flat = std::sqrt(dir.x * dir.x + dir.z * dir.z);
	camera->SetTranslate(position);
	camera->SetRotate({ std::atan2(-dir.y, flat), std::atan2(dir.x, dir.z), 0.0f });
	// 視野角は調整値から毎フレーム反映する（ジャスト回避のズームはカメラ側が上乗せする）
	camera->SetFovY(t.fovDegrees * kDegToRad);
}
