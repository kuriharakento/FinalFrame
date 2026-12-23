#pragma once
#include <array>
#include <string>
#include <nlohmann/json.hpp>

#include "base/ShakeProfile.h"

/**
 * @brief フラッシュの色の戻り方。
 */
enum class HitFlashFade
{
	Instant, // 持続時間のあいだ色を保って、終わったら急に戻す
	Smooth,  // 時間とともになめらかに戻す
};

NLOHMANN_JSON_SERIALIZE_ENUM(HitFlashFade, {
	{ HitFlashFade::Instant, "Instant" },
	{ HitFlashFade::Smooth, "Smooth" },
})

/**
 * @brief 色収差パルスの強さの変わり方（持続時間のあいだの 0〜1 のカーブ）。
 */
enum class ChromaCurve
{
	EaseOut, // 最初が最大で、なめらかに戻る
	Pulse,   // 素早く立ち上がって、ゆっくり戻る
};

NLOHMANN_JSON_SERIALIZE_ENUM(ChromaCurve, {
	{ ChromaCurve::EaseOut, "EaseOut" },
	{ ChromaCurve::Pulse, "Pulse" },
})

/**
 * @brief ヒット演出1回分の調整値。0 の項目は「その演出は出さない」。
 *
 * - 手触りの調整はここだけ触ればいい。JSON にそのまま出し入れできる（シェイクは ShakeProfile を中に持つ）
 * - JSON に無い項目は、ここの初期値のままになる
 * - HitContext の強さ（0〜1）は、各項目の「最大値」に掛かる（強さ 0.5 なら半分）
 */
struct HitFeedbackProfile
{
	// --- ヒットストップ ---
	// 攻撃側が止まる秒数（実時間）
	float hitStopAttackerSec = 0.0f;
	// 被弾側が止まる秒数（実時間）
	float hitStopTargetSec = 0.0f;

	// --- スロー（Game の時計全体。ジャスト回避などで後から使う） ---
	// スロー中の倍率。1 で何もしない。強さ 0.5 なら 1 と slowScale の中間になる
	float slowScale = 1.0f;
	// スローの秒数（実時間）。0 ならスローしない
	float slowDurationSec = 0.0f;

	// --- シェイク（そのまま Camera::StartShake に渡す。強さは位置・回転の揺れに掛かる） ---
	KCE::ShakeProfile shake = MakeNoShake();

	// --- ヒットフラッシュ（被弾側が一瞬光る） ---
	// 光る色 RGBA。1.0 を超えると白く飛ぶ（HDR）。A は使わない
	std::array<float, 4> flashColor = { 4.0f, 4.0f, 4.0f, 1.0f };
	// 光る秒数。0 なら光らない
	float flashDurationSec = 0.0f;
	// 戻り方
	HitFlashFade flashFade = HitFlashFade::Smooth;
	// true なら実時間で戻る（ヒットストップ中も進む）。false なら被弾側の時計（止まっている間は光ったまま）
	bool flashUsesRealClock = false;

	// --- ノックバック（被弾側の PhysicsComponent に、攻撃の向きへ速度を与える） ---
	// 水平方向の初速（m/s）。0 ならしない
	float knockbackSpeed = 0.0f;
	// 上向きの初速（m/s）。重力を使うオブジェクト向け
	float knockbackUpSpeed = 0.0f;

	// --- 振動（ゲームパッド） ---
	// 左モーターの強さ（0〜65535）
	int vibrationLeft = 0;
	// 右モーターの強さ（0〜65535）
	int vibrationRight = 0;
	// 振動の秒数（実時間）。0 なら振動しない
	float vibrationDurationSec = 0.0f;

	// --- SE ---
	// 鳴らす音の名前（json/audio/sounds.json の name）。空なら鳴らさない
	std::string soundName;

	// --- パーティクル（火花・衝撃波の輪） ---
	// 出す火花の名前。json/arena/effects/<名前>.json を ParticleManager に登録して再生する。空なら出さない
	std::string particleName;
	// 出す衝撃波の輪の名前。json/arena/effects/<名前>.json。空なら出さない
	std::string ringParticleName;

	// --- 色収差パルス（画面の色が一瞬ずれて戻る） ---
	// ずれの最大量（CRT の色収差オフセットと同じ単位。1 でおよそ UV の 0.001）。0 なら出さない
	float chromaOffset = 0.0f;
	// パルスの秒数（実時間）
	float chromaDurationSec = 0.0f;
	// 強さの変わり方
	ChromaCurve chromaCurve = ChromaCurve::EaseOut;

	// --- 強さのスケール ---
	// 強さ（0〜1）に掛ける指数。1 で線形、1 より大きいと弱い当たりがより弱く、1 より小さいと弱い当たりも強め
	float intensityExponent = 1.0f;

private:
	// シェイクの初期値を「出さない」状態にする（ShakeProfile の既定は 0.3m で、出すのが既定になってしまうため）
	static KCE::ShakeProfile MakeNoShake()
	{
		KCE::ShakeProfile shake;
		shake.positionIntensity = 0.0f;
		shake.rotationIntensity = 0.0f;
		return shake;
	}
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(HitFeedbackProfile,
	hitStopAttackerSec, hitStopTargetSec, slowScale, slowDurationSec, shake,
	flashColor, flashDurationSec, flashFade, flashUsesRealClock,
	knockbackSpeed, knockbackUpSpeed, vibrationLeft, vibrationRight, vibrationDurationSec,
	soundName, particleName, ringParticleName, chromaOffset, chromaDurationSec, chromaCurve, intensityExponent)

/**
 * @brief JSON からプロファイルを読む。
 * @param relativePath application/Resources からの相対パス（例: "json/arena/hit/weak.json"）
 * @param out 読み込み先。失敗したときは変更しない
 * @return 読めたら true
 */
bool LoadHitFeedbackProfile(const std::string& relativePath, HitFeedbackProfile& out);

/**
 * @brief プロファイルを JSON に書く。フォルダが無ければ作る。
 * @param relativePath application/Resources からの相対パス
 * @param profile 書き出す内容
 * @return 書けたら true
 */
bool SaveHitFeedbackProfile(const std::string& relativePath, const HitFeedbackProfile& profile);

/**
 * @brief プロファイルの各項目を ImGui で編集する（USE_IMGUI が無いときは何もしない）。
 * @param profile 編集対象
 */
void DrawHitFeedbackProfileImGui(HitFeedbackProfile& profile);
