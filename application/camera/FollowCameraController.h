#pragma once
#include <array>

#include "math/Vector3.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class Camera;
}

/** @brief カメラが画面に収めたい相手 */
struct CameraFocus
{
	bool active = false;
	KCE::Vector3 position = { 0.0f, 0.0f, 0.0f };
	// 大きい相手なので、引いて映す
	bool boss = false;
};

/**
 * @brief 三人称カメラの操作と追従をまとめた部品（アリーナとチュートリアルで共通）。
 *
 * - 向き（yaw）と上下（pitch）は、調整値の yawDegrees / 既定の角度からの「ずれ」として持つ。
 *   入力が無ければずれは 0 のままなので、見え方は従来の固定カメラと同じ
 * - 回転の入力は実時間で進める（ヒットストップやスローの間も回せる）。プレイヤーへの追従の遅れだけ、ゲームの dt で進める
 * - 移動の「前」は GetYawRadians() の向き。cameraTuning_.yawDegrees を直接使わず、必ずこれを使う
 * - SetFocus で相手を渡すと、正面から外れた分だけゆっくり回して画面に収める。手で回した直後は回さない
 * - カメラは、プレイヤーの注視点を中心にした球面の上を回る。距離は distance と height から決まる
 */
class FollowCameraController
{
public:
	/**
	 * @brief カメラを最初から追従位置に置く。シーンの開始時に1回呼ぶ。
	 * @param tuning カメラの調整値
	 * @param playerPosition プレイヤーの開始位置
	 * @param arenaHalfSize カメラの位置を収める範囲（XZ の半幅）の基準。アリーナの半幅
	 */
	void Initialize(const FollowCameraTuning& tuning, const KCE::Vector3& playerPosition, float arenaHalfSize);

	/**
	 * @brief 入力を読んで向きを更新し、カメラに位置と向きを反映する。毎フレーム1回。
	 * @param tuning カメラの調整値
	 * @param camera 反映先（所有しない。nullptr なら何もしない）
	 * @param playerPosition プレイヤーの今の位置
	 * @param playerYaw プレイヤーの今の向き（ラジアン）。リセットと自動の背後への回り込みの目標
	 * @param dt ゲームの経過秒（ヒットストップ中は 0）。追従の遅れに使う
	 * @param realDt 実時間の経過秒。回転の入力に使う
	 * @param moveInput 移動入力（x:右 y:前）。自動の背後への回り込みの判定に使う
	 */
	void Update(const FollowCameraTuning& tuning, KCE::Camera* camera, const KCE::Vector3& playerPosition, float playerYaw,
		float dt, float realDt, const KCE::Vector2& moveInput);

	/**
	 * @brief 今のカメラの向き（ラジアン）。移動・攻撃・回避の「前」はこの向き。
	 * @param tuning カメラの調整値（初期の yaw を持っている）
	 */
	float GetYawRadians(const FollowCameraTuning& tuning) const;

	/** @brief 今の yaw（度）。ImGui の表示用 */
	float GetYawDegrees(const FollowCameraTuning& tuning) const;

	/** @brief 今の pitch（度。カメラが注視点から見て上にある角度）。ImGui の表示用 */
	float GetPitchDegrees(const FollowCameraTuning& tuning) const;

	/** @brief 画面に収めたい相手を渡す。次の Update から効く。渡さなければ今までどおり */
	void SetFocus(const CameraFocus& focus) { focus_ = focus; }

	/** @brief 寄っても画面の外に出したくない敵を忘れる。毎フレーム、AddThreat の前に呼ぶ */
	void ClearThreats() { threatCount_ = 0; holdZoom_ = false; }

	/**
	 * @brief 生きている敵の足元を渡す。今の距離で映っている敵が切れるなら、寄らない。
	 * @param position 敵の位置（XZ だけ使う）
	 */
	void AddThreat(const KCE::Vector3& position)
	{
		if (threatCount_ < kMaxThreats)
		{
			threats_[threatCount_++] = position;
		}
	}

	/** @brief 次の Update は寄らない。背の高い物を見せる時に使う */
	void HoldZoom() { holdZoom_ = true; }

	/** @brief 今の寄り具合（距離に掛けている倍率）。ImGui の表示用 */
	float GetZoomScale() const { return zoomScale_; }

	/** @brief カメラをプレイヤーの背後へ戻し始める（なめらかに）。 */
	void RequestReset();

	/**
	 * @brief 実行中に回した量の合計（度）。チュートリアルの「カメラを回した」の判定用。
	 * @return yaw と pitch の動いた量の絶対値の合計
	 */
	float GetAccumulatedRotationDegrees() const { return accumulatedDegrees_; }

private:
	/** @brief 入力から回転の速さ（ラジアン/秒）を作って、向きを進める */
	void UpdateRotation(const FollowCameraTuning& tuning, float realDt, float playerYaw, const KCE::Vector2& moveInput);

	/** @brief 相手が正面から外れていたら、はみ出した分だけ向きを寄せる */
	void UpdateFocus(const FollowCameraTuning& tuning, const KCE::Vector3& playerPosition, float realDt);

	/** @brief 敵の数と位置から、今ほしい距離の倍率を出す */
	float WantedZoom(const FollowCameraTuning& tuning, const KCE::Vector3& playerPosition) const;

	// 一度に見る敵の上限。超えた分は見ない
	static constexpr int kMaxThreats = 16;
	std::array<KCE::Vector3, kMaxThreats> threats_{};
	int threatCount_ = 0;
	bool holdZoom_ = false;
	// 距離に掛ける倍率。ボス戦では bossDistanceScale に置き換わる
	float zoomScale_ = 1.0f;

	CameraFocus focus_;
	// 最後に手で回してからの秒
	float sinceInput_ = 1000.0f;
	// 注視点を相手へ寄せている量（XZ）と、ボス用に引いている割合（0〜1）
	KCE::Vector3 focusShift_ = { 0.0f, 0.0f, 0.0f };
	float bossBlend_ = 0.0f;

	// 初期の yaw からのずれ（ラジアン）
	float yawOffset_ = 0.0f;
	// 既定の pitch からのずれ（ラジアン）
	float pitchOffset_ = 0.0f;
	// なめらかにした回転の速さ（ラジアン/秒）
	float yawVelocity_ = 0.0f;
	float pitchVelocity_ = 0.0f;
	// スティックを倒し続けている時間（秒）。加速に使う
	float stickHoldTime_ = 0.0f;
	// リセット中か。回転の入力があったら止める
	bool resetting_ = false;
	// 回した量の合計（度）
	float accumulatedDegrees_ = 0.0f;
	// 追従の遅れを持った、注視点の XZ（足元）。カメラはここを中心に回る
	KCE::Vector3 pivot_ = { 0.0f, 0.0f, 0.0f };
	// カメラの位置を収める範囲（XZ の半幅）
	float limitHalfSize_ = 0.0f;
};
