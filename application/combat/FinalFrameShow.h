#pragma once
#include "math/Vector3.h"

namespace KCE
{
class Camera;
}
class SkillTuning;

/**
 * @brief 必殺技の見せ場。カメラ・画面の切れ方・音の流れだけを持つ。
 *
 * - 流れ: 暗転 → 連続の斬り → ひと呼吸 → 縦の一太刀 → 元へ戻る。世界が砕けるのは、とどめの時だけ
 * - カメラは自機の近くに置いて、自機と相手の全身が必ず入る距離と画角を始める時に決める
 * - ダメージ・無敵・敵の時計はシーンが持つ。ダメージまでの長さは SkillTuning::GetFinalSec()
 * - 時間は全部実時間。追従カメラには触らず、最後に上書きするだけなので、やめればすぐ元へ戻る
 */
class FinalFrameShow
{
public:
	/** @param tuning 所有しない。シーンのメンバで、このクラスより長く生きる */
	void SetTuning(const SkillTuning* tuning) { tuning_ = tuning; }

	/**
	 * @brief 始める。
	 * @param player プレイヤーの位置（体の中心）
	 * @param focus 斬る相手の位置
	 * @param side カメラを置く側。プレイヤーから相手を見て、右なら 1、左なら -1
	 * @param cameraLimit カメラを置ける範囲（XZ の半幅）
	 * @param crowd 相手が雑魚の群れなら true
	 */
	void Start(const KCE::Vector3& player, const KCE::Vector3& focus, float side, float cameraLimit, bool crowd);

	/**
	 * @brief 斬り終えて、カメラを戻し始める。ダメージを当てたフレームで呼ぶ。
	 * @param lethal この一撃でボスを倒したなら true。世界が砕ける
	 */
	void Shatter(bool lethal);

	/** @brief 全部やめて、画面と音を元に戻す。シーンの終了時にも呼ぶ */
	void Stop();

	/** @brief 進める。使っていなければ何もしない */
	void Update(float realDt);

	/** @brief 追従カメラが決まった後に呼ぶ。演出中だけ位置・向き・画角を上書きする */
	void ApplyCamera(KCE::Camera* camera) const;

	bool IsActive() const { return stage_ != Stage::None; }
	/** @brief 斬り終えた後の、カメラが戻る区間か */
	bool IsReturning() const { return stage_ == Stage::Return; }
	/** @brief 戻りの進み（0〜1） */
	float GetReturn01() const;
	/** @brief 構えと振りの動きを見せる割合（0〜1 が構え、1〜2 が振り抜き） */
	float GetMotion() const;
	/** @brief 題字の濃さ（0〜1） */
	float GetTitleAlpha() const;
	/** @brief 斬る相手の足元と、そこへの水平の向き */
	const KCE::Vector3& GetTarget() const { return target_; }
	const KCE::Vector3& GetForward() const { return forward_; }
	/** @brief 普段の HUD を隠すか */
	bool IsHudHidden() const;

private:
	enum class Stage
	{
		None,
		Ready,
		Rush,
		Pause,
		Vertical,
		Return,
	};

	/** @brief カメラの向きと距離を決める。壁の外に出ない組み合わせを選ぶ */
	void FitCamera(float side, float cameraLimit);
	void SendLook() const;

	const SkillTuning* tuning_ = nullptr;
	Stage stage_ = Stage::None;
	// 今の区切りに入ってからの実時間の秒
	float time_ = 0.0f;
	// 鳴らし終えた斬撃の数
	int cutsPlayed_ = 0;
	// 自機と相手の足元
	KCE::Vector3 player_{};
	KCE::Vector3 target_{};
	// プレイヤーから相手への向き（水平）
	KCE::Vector3 forward_ = { 0.0f, 0.0f, 1.0f };
	float targetHeight_ = 2.0f;
	float targetRadius_ = 1.5f;
	// 決めたカメラ: 注視点、視線の向き、距離、画角
	KCE::Vector3 cameraCenter_{};
	KCE::Vector3 cameraForward_ = { 0.0f, 0.0f, 1.0f };
	float cameraDistance_ = 5.0f;
	float cameraFovDegrees_ = 48.0f;
	// とどめで砕けている途中か
	bool lethal_ = false;
};
