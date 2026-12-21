#pragma once
#include <array>
#include <cstddef>

#include "HitFeedbackProfile.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

namespace KCE
{
class Camera;
class GameObject;
class PostProcessManager;
} // namespace KCE

/**
 * @brief ヒットが起きたときの情報。
 */
struct HitContext
{
	// 攻撃側。所有しない。nullptr ならヒットストップなし
	KCE::GameObject* attacker = nullptr;
	// 被弾側。所有しない。nullptr ならストップ・フラッシュ・ノックバックなし
	KCE::GameObject* target = nullptr;
	// 攻撃の向き（ワールド）。ノックバックとシェイクの偏りに使う。ゼロなら向きなし
	KCE::Vector3 direction = { 0.0f, 0.0f, 0.0f };
	// 強さ（0〜1）。範囲外は丸める
	float intensity = 1.0f;
	// 火花・衝撃波を出す場所（ワールド）。hasPosition が false なら被弾側の位置（胸の高さ）を使う
	KCE::Vector3 position = { 0.0f, 0.0f, 0.0f };
	bool hasPosition = false;
};

/**
 * @brief プロファイルに従って、ヒット演出をまとめて出す。
 *
 * - Play で演出を一括で開始し、毎フレーム Update で戻り・停止・復帰を進める
 * - 毎フレームの確保はしない。同時に動くフラッシュは固定長の配列で持ち、満杯なら弱いものを置き換える
 * - ヒットストップは TimeManager の時計に任せる（復帰は TimeManager がやる）。
 *   攻撃側・被弾側の GameObject に、Game 以外の時計（Player / Enemy など）が割り当たっている必要がある。
 *   Game の時計のままだと世界全体が止まってしまうので、その場合は止めない
 * - シェイクと振動は実時間で動く（ヒットストップ中も止まらない）
 * - 単一スレッド（メインスレッド）から使う
 */
class HitFeedbackPlayer
{
public:
	/**
	 * @brief シェイクを送るカメラを決める。
	 * @param camera 所有しない。CameraManager が持つのでシーンより長く生きる前提。nullptr ならシェイクなし
	 */
	void SetCamera(KCE::Camera* camera) { camera_ = camera; }

	/**
	 * @brief 色収差パルスを送るポストプロセスを決める。
	 * @param postProcess 所有しない。Framework が持つのでシーンより長く生きる前提。nullptr なら色収差なし
	 * @details 外すとき（nullptr を渡すとき）は、先に Reset を呼ぶ。Reset が CRT の設定を元に戻す
	 */
	void SetPostProcess(KCE::PostProcessManager* postProcess) { postProcess_ = postProcess; }

	/**
	 * @brief 演出を一括で出す。
	 * @param profile 調整値（コピーせずその場で読む）
	 * @param context 誰が誰に、どの向き・強さで当てたか
	 */
	void Play(const HitFeedbackProfile& profile, const HitContext& context);

	/**
	 * @brief フラッシュの戻り・スローと振動の終了を進める。毎フレーム1回、シーンの更新で呼ぶ。
	 */
	void Update();

	/**
	 * @brief 動いている演出を全部止める（振動停止・スロー解除）。シーンの終了時に呼ぶ。
	 * @details フラッシュは対象オブジェクトに触らず捨てる（シーン終了時は対象がもう無いかもしれないため）
	 */
	void Reset();

	/**
	 * @brief 指定の対象のフラッシュを止めて、色・設定を光る前に戻す。
	 * @param target 対象。所有しない。非表示にする・消す前に必ず呼ぶ（保持ポインタを残さないため）
	 * @details 戻す色は光り始めた時点のもの。呼び出し側が色を別に決めるなら、これの後で上書きする
	 */
	void CancelTarget(const KCE::GameObject* target);

	/** @brief 今動いているフラッシュの数（確認用） */
	size_t GetActiveFlashCount() const;

private:
	// 同時に動かせるフラッシュの数。これを超えたら弱いものを置き換える
	static constexpr size_t kMaxFlashSlots = 8;

	/** @brief フラッシュ1つ分の状態 */
	struct FlashSlot
	{
		bool active = false;
		// 光らせている対象。所有しない（GameObjectManager が持つ）。
		// 光っている間に Destroy されると壊れるので、対象を消すときは先に Reset するか、フラッシュ秒を短くしておく
		KCE::GameObject* target = nullptr;
		// 光る前の見た目。終わったらこれに戻す
		KCE::Vector4 baseColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		bool baseLighting = true;
		bool baseForward = false;
		// 光る色（RGB）と、いちばん強いときの混ぜ具合（0〜1）
		KCE::Vector3 flashRgb = { 1.0f, 1.0f, 1.0f };
		float peak = 1.0f;
		float duration = 0.0f;
		float remaining = 0.0f;
		HitFlashFade fade = HitFlashFade::Smooth;
		bool useRealClock = false;
	};

	void PlayHitStop(const HitFeedbackProfile& profile, const HitContext& context, float scale) const;
	void PlaySlow(const HitFeedbackProfile& profile, float scale);
	void PlayShake(const HitFeedbackProfile& profile, const HitContext& context, float scale) const;
	void PlayFlash(const HitFeedbackProfile& profile, const HitContext& context, float scale);
	void PlayKnockback(const HitFeedbackProfile& profile, const HitContext& context, float scale) const;
	void PlayVibration(const HitFeedbackProfile& profile, float scale);
	void PlayParticles(const HitFeedbackProfile& profile, const HitContext& context, float scale) const;
	void PlayChromatic(const HitFeedbackProfile& profile, float scale);

	/** @brief 色収差を、パルスの前の CRT 設定に戻す */
	void RestoreChromatic();

	/** @brief 今の残りに合わせて対象の色を決める */
	void ApplyFlash(const FlashSlot& slot) const;
	/** @brief 対象の見た目を光る前に戻す */
	void RestoreFlash(FlashSlot& slot) const;

	// シェイクを送るカメラ。所有しない（CameraManager）。寿命はシーンより長い
	KCE::Camera* camera_ = nullptr;

	// 色収差パルスを送るポストプロセス。所有しない（Framework）。寿命はシーンより長い
	KCE::PostProcessManager* postProcess_ = nullptr;

	std::array<FlashSlot, kMaxFlashSlots> flashes_{};

	// 色収差パルス（CRT のうち色収差だけを借りる）。実時間で数える
	bool chromaticActive_ = false;
	float chromaticPeak_ = 0.0f;
	float chromaticDuration_ = 0.0f;
	float chromaticRemaining_ = 0.0f;
	// パルスの前の CRT の状態。終わったらこれに戻す
	bool chromaticBaseEnabled_ = false;
	int chromaticBaseCrt_ = 0;
	int chromaticBaseChroma_ = 0;
	float chromaticBaseOffset_ = 0.0f;

	// スロー（Game の時計の倍率）。実時間で数える
	bool slowActive_ = false;
	float slowScale_ = 1.0f;
	float slowRemaining_ = 0.0f;

	// 振動（モーターは全体で1組）。実時間で数える
	bool vibrationActive_ = false;
	int vibrationLeft_ = 0;
	int vibrationRight_ = 0;
	float vibrationRemaining_ = 0.0f;
	// 振動を出しているゲームパッドの番号（XInput の 0〜3）。止めるときに使う
	unsigned long vibrationPad_ = 0;
};
