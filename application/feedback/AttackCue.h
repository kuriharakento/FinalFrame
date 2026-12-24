#pragma once
#include <array>
#include <string>

#include "math/Vector3.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class Camera;
class GameObject;
} // namespace KCE

/**
 * @brief 敵の攻撃のタイミングを見せる演出の調整値。JSON は Resources/json/arena/attack_cue.json。
 *
 * 色は RGB（HDR で 1 を超えてよい）。透明度は別の項目。
 */
class AttackCueTuning : public ArenaTuningBase
{
public:
	AttackCueTuning();

	// 全体のオン/オフ（比較用）。切ると足元の範囲も合図も輪も出ない
	bool enabled = true;
	// 「今だ」の合図（閃き＋！）を出すか
	bool signalEnabled = true;
	// 縮む輪を出すか
	bool ringEnabled = true;
	// 足元の攻撃範囲を出すか
	bool areaEnabled = true;

	// --- 体の発光（敵の体が一瞬、白く光る） ---
	bool bodyGlowEnabled = true;
	// 光っている長さ（秒）。窓の始まりから、だんだん戻る
	float bodyGlowSec = 0.15f;
	// 光の強さ（0〜1。元の色から光の色へどれだけ寄せるか）
	float bodyGlowStrength = 0.85f;
	KCE::Vector3 bodyGlowColor = { 3.5f, 3.8f, 4.0f };

	// --- 合図（閃き＋！） ---
	// 合図を出している長さ（秒）。窓の始まりから、この間だけ出る
	float signalSec = 0.2f;
	// 敵の足元から「！」の中心までの高さ（m）
	float markHeight = 2.6f;
	// 「！」の大きさ（m）
	float markSize = 0.9f;
	// 「！」の線の太さ（本数ぶんの幅。m）
	float markThickness = 0.14f;
	// 窓の始まりに、敵の体から光（パーティクル）を出すか。この合図の主役
	bool glowEnabled = true;
	// 光のパーティクル名（Resources/json/arena/effects/<名前>.json）
	std::string glowParticle = "attack_glow";
	// 光を出す高さ（敵の足元から。m）
	float glowHeight = 1.0f;
	// 色。三角の枠は濃紺、！は白、輪と枠の縁はシアン、範囲は赤
	KCE::Vector3 frameColor = { 0.04f, 0.09f, 0.35f };
	KCE::Vector3 markColor = { 4.0f, 4.0f, 4.0f };
	KCE::Vector3 accentColor = { 0.2f, 2.4f, 3.2f };
	KCE::Vector3 dangerColor = { 3.5f, 0.35f, 0.3f };
	// パリィできる攻撃の色（青）。できない攻撃は dangerColor（赤）
	KCE::Vector3 parryColor = { 0.25f, 1.4f, 4.0f };
	// パリィできる攻撃の光のパーティクル名
	std::string glowParticleParry = "attack_glow_blue";

	// --- 縮む輪 ---
	// 輪が縮み始めてから当たるまでの長さ（秒）
	float ringSec = 0.5f;
	// 輪の最初の大きさ。当たる範囲の半径にこれを足した大きさから縮む（m）
	float ringStartExtra = 2.5f;
	// 輪の太さ（m）。同心円を重ねて太く見せる
	float ringThickness = 0.14f;

	// --- 足元の範囲 ---
	// 内側を塗る線の間隔（m）。小さいほど濃く見えるが線が増える
	float areaHatchSpacing = 0.22f;
	// 塗りの透明度（予兆の最後）。始めは半分から
	float areaFillAlpha = 0.45f;
	// 外周の線の透明度
	float areaOutlineAlpha = 0.9f;
};

/**
 * @brief 敵の攻撃の「いつ・どこ」を見せる共通部品。線（LineManager）だけで描く。
 *
 * - 青はパリィできる攻撃、赤は回避だけの攻撃。合図の形も変える（青はひし形、赤は三角）
 * - 状態を持たない。敵が毎フレーム「当たるまであと何秒か」と範囲を渡して描く（だから敵ごとのコピーは要らない）
 * - 合図は、パリィとジャスト回避の窓の始まり（SetLeadSec）で出る。敵の時計の秒で測るので、スロー中も窓と同じ速さで進む
 * - 避けられた・パリィされた攻撃は、敵側が描かない（GetThreat が false になる）
 * - 毎フレームの確保はしない（線は LineManager のバッファに積むだけ）
 */
class AttackCue
{
public:
	AttackCueTuning& GetTuning() { return tuning_; }
	const AttackCueTuning& GetTuning() const { return tuning_; }

	/** @brief ！を、画面に向けて描くためのカメラ。所有しない（CameraManager が持つ。シーンより長く生きる） */
	void SetCamera(const KCE::Camera* camera) { camera_ = camera; }

	/**
	 * @brief 合図を出す時刻（当たるまでの秒）。パリィとジャスト回避の窓の始まりの、大きいほうを渡す。
	 * @param leadSec 秒。毎フレーム渡してよい（ImGui で窓を変えても追いつく）
	 */
	void SetLeadSec(float leadSec) { leadSec_ = leadSec; }

	/**
	 * @brief 合図（光と三角の！）と、縮む輪を描く。光は窓の始まりに1回だけ出す。
	 * @param owner 攻撃している敵（光を窓ごとに1回だけ出すための目印。中身は読まない）
	 * @param markBase 「！」の真下の床の位置（高さは tuning の markHeight を足す）
	 * @param ringCenter 輪の中心（打撃の位置）
	 * @param ringEndRadius 輪が縮み切る半径（m）。当たる範囲の半径
	 * @param timeToHit 当たるまでの秒（敵の時計）。0 以下は何も出さない
	 * @param parryable パリィできる攻撃なら青、できなければ赤
	 */
	void DrawSignal(const void* owner, const KCE::Vector3& markBase, const KCE::Vector3& ringCenter, float ringEndRadius, float timeToHit, bool parryable) const;

	/**
	 * @brief 足元の円形の範囲。外周は常に、内側は progress に応じて中心から塗られる。
	 * @param progress 予兆の進み（0〜1）
	 */
	void DrawCircleArea(const KCE::Vector3& center, float radius, float progress, bool parryable) const;

	/**
	 * @brief 足元の帯状の範囲（突進や波）。外周は常に、内側は始点から progress ぶん塗られる。
	 * @param start 始点（水平）
	 * @param direction 向き（水平の単位ベクトル）
	 * @param length 長さ（m）
	 * @param halfWidth 横幅の半分（m）
	 * @param progress 予兆の進み（0〜1）
	 */
	void DrawLaneArea(const KCE::Vector3& start, const KCE::Vector3& direction, float length, float halfWidth, float progress, bool parryable) const;

	/**
	 * @brief 敵の体を、窓の始まりに一瞬光らせる。敵の色を更新したあと（Update のあと）に毎フレーム呼ぶ。
	 * @param object 光らせる敵の本体。所有しない。nullptr なら何もしない
	 * @param timeToHit 当たるまでの秒（敵の時計）
	 */
	void ApplyBodyGlow(KCE::GameObject* object, float timeToHit, bool parryable) const;

	/** @brief 範囲を出す設定か（敵側が計算を省く用） */
	bool IsAreaVisible() const { return tuning_.enabled && tuning_.areaEnabled; }
	/** @brief 合図か輪を出す設定か */
	bool IsSignalVisible() const { return tuning_.enabled && (tuning_.signalEnabled || tuning_.ringEnabled); }

private:
	const KCE::Vector3& KindColor(bool parryable) const { return parryable ? tuning_.parryColor : tuning_.dangerColor; }

	AttackCueTuning tuning_;
	// 所有しない（CameraManager）
	const KCE::Camera* camera_ = nullptr;
	float leadSec_ = 0.3f;
	// 光を出し済みの敵の目印。窓の前（timeToHit が leadSec_ より大きい）に戻ったら外す。ポインタは比べるだけ
	static constexpr size_t kMaxFired = 32;
	mutable std::array<const void*, kMaxFired> fired_{};
};
