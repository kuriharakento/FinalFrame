#pragma once
#include <array>
#include <cstddef>
#include <string>

#include "ChromaticPulse.h"
#include "CyberBurst.h"
#include "HitFeedbackProfile.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

namespace KCE
{
class ParticleEffect;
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
	// パーティクルを出すワールド位置。hasPosition が true のときだけ使う
	// （false なら 被弾側 → 攻撃側 の位置の順に探す。どちらも無ければパーティクルは出ない）
	KCE::Vector3 position = { 0.0f, 0.0f, 0.0f };
	bool hasPosition = false;
	// 攻撃側と被弾側が止まる秒数。0 以上なら、プロファイルの秒と強さは使わずこの長さで止める
	float hitStopSec = -1.0f;
	// hitStopSec を指定したとき、被弾側だけ長く止める秒。自機はそのまま動けるので、回避やパリィは遅くならない
	float targetHoldSec = 0.0f;
	// 被弾の光の長さに掛ける倍率。長いと体の形が白くつぶれて、のけぞりが読めない
	float flashSecScale = 1.0f;
	// 火花とシェイクの大きさに掛ける倍率
	float impactScale = 1.0f;
	// 重ねる演出の大きさ。相手の体に合わせる（雑魚を 1 とする）
	float bodyScale = 1.0f;
	// false ならカメラを揺らさない（1振りで何体も当てたときの、2体目から）
	bool shakesCamera = true;
	// 刃が通った向き（ワールド）。当たった所に光の線を残す。長さ（m）か秒が 0 なら出さない
	KCE::Vector3 slashDirection = { 0.0f, 0.0f, 0.0f };
	float slashLength = 0.0f;
	float slashSec = 0.0f;
	// 被弾の光に掛ける色。素材の色が濃い相手を、白っぽく光らせたいときに使う
	KCE::Vector3 flashTint = { 1.0f, 1.0f, 1.0f };
	// 音の高さをずらす量（半音）
	float semitones = 0.0f;
};

/**
 * @brief Resources/json/arena/effects/<name>.json の光を、その場に1回出す。
 * @return 出せたら true（定義が無ければ false）
 */
bool PlayEffect(const std::string& name, const KCE::Vector3& position);

/**
 * @brief プロファイルの火花と輪を、先に読んでおく。
 * @details 読むのに数十ミリ秒かかる。シーンの始めに呼んで、初めて当てた瞬間に引っかからないようにする
 */
void PreloadHitEffects(const HitFeedbackProfile& profile);

/**
 * @brief 出し続ける光を始める。位置は SetPosition で動かす。
 * @return ParticleManager が持つ（所有しない）。使い終わったら ReleaseEffect に渡すまで生きている。作れなければ nullptr
 */
KCE::ParticleEffect* PlayLoopEffect(const std::string& name, const KCE::Vector3& position);

/** @brief PlayLoopEffect の光を止めて手放す。粒が消えたら ParticleManager が片付ける */
void ReleaseEffect(KCE::ParticleEffect*& effect);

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
	 * @brief 色収差パルスに使う後処理を決める。
	 * @param postProcess 所有しない。Framework が持つのでシーンより長く生きる前提。nullptr ならパルスなし
	 * @details 外すときは先に Reset を呼ぶこと（CRT を元に戻すため）
	 */
	void SetPostProcess(KCE::PostProcessManager* postProcess) { chroma_.SetPostProcess(postProcess); }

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

	/** @brief ヒットの線の演出を積む。シーンの Draw3D で呼ぶ */
	/** @brief 線の筋とグリッチを、その場に1回出す（敵の消滅など） */
	void Burst(const KCE::Vector3& position, float size, CyberBurst::Tone tone = CyberBurst::Tone::Break) { burst_.Emit(position, { 0.0f, 0.0f, 0.0f }, size, tone); }

	void Draw3D() const { burst_.Draw(camera_); }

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
		// 最後にこちらで塗った色。違う色になっていたら、光っている間に持ち主が塗り替えている
		KCE::Vector4 applied = { 1.0f, 1.0f, 1.0f, 1.0f };
	};

	void PlayHitStop(const HitFeedbackProfile& profile, const HitContext& context, float scale) const;
	void PlaySlow(const HitFeedbackProfile& profile, float scale);
	void PlayShake(const HitFeedbackProfile& profile, const HitContext& context, float scale) const;
	void PlayFlash(const HitFeedbackProfile& profile, const HitContext& context, float scale);
	void PlayKnockback(const HitFeedbackProfile& profile, const HitContext& context, float scale) const;
	void PlayVibration(const HitFeedbackProfile& profile, float scale);
	/** @brief 火花と衝撃波の輪を出す */
	void PlayParticles(const HitFeedbackProfile& profile, const HitContext& context);
	/** @brief 色収差パルスを始める */
	void PlayChroma(const HitFeedbackProfile& profile, float scale);

	/** @brief 今の残りに合わせて対象の色を決める */
	void ApplyFlash(FlashSlot& slot) const;
	/** @brief 光っている間に持ち主が色を変えていたら、戻す色をそれに合わせる */
	void FollowBaseColor(FlashSlot& slot) const;
	/** @brief 対象の見た目を光る前に戻す */
	void RestoreFlash(FlashSlot& slot) const;

	// シェイクを送るカメラ。所有しない（CameraManager）。寿命はシーンより長い
	KCE::Camera* camera_ = nullptr;

	std::array<FlashSlot, kMaxFlashSlots> flashes_{};

	// 当たった瞬間の線の演出
	CyberBurst burst_;

	// 色収差パルス（CRT の後処理を借りる）。実時間で数える
	ChromaticPulse chroma_;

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
