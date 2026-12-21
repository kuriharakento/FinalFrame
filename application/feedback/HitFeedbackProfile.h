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

	// --- パーティクル（火花・衝撃波） ---
	// 火花のパーティクルの名前。application/Resources/json/particles/hit/<名前>.json を読む。空なら出さない
	std::string particleName;
	// 衝撃波の輪のパーティクルの名前。置き場所は火花と同じ。空なら出さない
	std::string shockwaveName;

	// --- 色収差パルス（画面の RGB が一瞬ずれる） ---
	// ずれの最大量。シェーダーは UV に 0.001 を掛けて使うので、3〜8 でやっと見える。0 ならしない
	float chromaticOffset = 0.0f;
	// 元に戻るまでの秒数（実時間）。0 ならしない
	float chromaticDurationSec = 0.0f;

	// --- SE（枠だけ。再生は未実装） ---
	// 鳴らすサウンドの名前（Audio の登録名）
	std::string soundName;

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
	particleName, shockwaveName, chromaticOffset, chromaticDurationSec,
	soundName, intensityExponent)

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
