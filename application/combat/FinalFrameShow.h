#pragma once
#include "math/Vector3.h"

namespace KCE
{
class Camera;
}
class SkillTuning;

/**
 * @brief 必殺「FINAL FRAME」の見せ場。カメラ・世界の切れ方・音の流れだけを持つ。
 *
 * - 流れ: 構え（寄る）→ 振り抜き（引く）→ 世界が止まって線だけになり、3回斬れる → 静けさ → 粒に崩れて元のカメラへ
 * - ダメージ・無敵・敵の時計はシーンが持つ。砕けるまでの長さは SkillTuning::GetFinalSec()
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
	 * @param crowd 相手が雑魚の群れなら true。引きの画を高い所から撮る
	 */
	void Start(const KCE::Vector3& player, const KCE::Vector3& focus, float side, float cameraLimit, bool crowd);

	/** @brief 止まった世界を粒に崩して、カメラを戻し始める。ダメージを当てるフレームで呼ぶ */
	void Shatter();

	/** @brief 全部やめて、画面と音を元に戻す。シーンの終了時にも呼ぶ */
	void Stop();

	/** @brief 進める。使っていなければ何もしない */
	void Update(float realDt);

	/** @brief 追従カメラが決まった後に呼ぶ。演出中だけ位置・向き・画角を上書きする */
	void ApplyCamera(KCE::Camera* camera) const;

	/** @brief 構えの間、プレイヤーへ集まる光を線で描く */
	void DrawLines() const;

	bool IsActive() const { return stage_ != Stage::None; }
	/** @brief 砕けた後の、カメラが戻る区間か */
	bool IsReturning() const { return stage_ == Stage::Return; }
	/** @brief 戻りの進み（0〜1） */
	float GetReturn01() const;
	/** @brief 構えと振りの動きを見せる割合（0〜1 が構え、1〜2 が振り抜き） */
	float GetMotion() const;
	/** @brief 題字の濃さ（0〜1） */
	float GetTitleAlpha() const;
	/** @brief 普段の HUD を隠すか */
	bool IsHudHidden() const;

private:
	enum class Stage
	{
		None,
		Ready,
		Swing,
		Frozen,
		Return,
	};
	struct Pose
	{
		KCE::Vector3 position{};
		KCE::Vector3 target{};
		float fovDegrees = 50.0f;
	};

	Pose MakeClosePose() const;
	Pose MakeWidePose() const;
	/** @brief 相手の側と横から、置く場所を決める。壁の外と床の下には置かない */
	KCE::Vector3 Place(float forward, float side, float height) const;
	void UpdateFrozen();

	const SkillTuning* tuning_ = nullptr;
	Stage stage_ = Stage::None;
	// 今の区切りに入ってからの実時間の秒
	float time_ = 0.0f;
	// 鳴らし終えた斬撃の数
	int cutsPlayed_ = 0;
	KCE::Vector3 player_{};
	// プレイヤーから相手への向き（水平）と、その距離
	KCE::Vector3 forward_ = { 0.0f, 0.0f, 1.0f };
	float distance_ = 0.0f;
	float side_ = 1.0f;
	float cameraLimit_ = 0.0f;
	// 引きのカメラを上げる量（m）
	float wideLift_ = 0.0f;
};
