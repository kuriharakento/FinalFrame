#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "math/MatrixFunc.h"
#include "math/Vector3.h"
#include "math/Vector4.h"
#include "scene/play/arena/ArenaTuning.h"

namespace KCE
{
class Camera;
class Object3d;
class Object3dCommon;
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
	// 「今だ」の合図（十字の光）を出すか
	bool signalEnabled = true;
	// 縮む輪を出すか
	bool ringEnabled = true;
	// 足元の攻撃範囲を出すか
	bool areaEnabled = true;

	// --- 合図（十字の光） ---
	// 光っている長さ（秒）。窓の始まりから、この間だけ出る
	float signalSec = 0.28f;
	// 光の先から先までの半分の長さ（m。体の大きさの倍率が掛かる）
	float flashSize = 1.7f;
	// 光を体の手前へ出す距離（m。体の大きさの倍率が掛かる）。体に埋もれるのを防ぐ
	float flashPull = 1.1f;
	// 光を出す高さ（敵の足元から。m）
	float glowHeight = 1.0f;
	// ザコの光を、画面の上へさらに逃がす高さ（m）
	float signalRise = 1.4f;
	// 光と一緒に散らす火花（Resources/json/arena/effects/<名前>.json）を出すか
	bool glowEnabled = true;
	std::string glowParticle = "attack_glow";
	std::string glowParticleParry = "attack_glow_gold";
	// 光の芯の色
	KCE::Vector3 markColor = { 5.0f, 5.0f, 5.0f };
	// 回避だけの攻撃は赤、パリィできる攻撃は金
	KCE::Vector3 dangerColor = { 5.0f, 0.3f, 0.2f };
	KCE::Vector3 parryColor = { 5.0f, 2.6f, 0.3f };

	// --- 縮む輪 ---
	// 輪が縮み始めてから当たるまでの長さ（秒）
	float ringSec = 0.5f;
	// 輪の最初の大きさ。当たる範囲の半径にこれを足した大きさから縮む（m）
	float ringStartExtra = 2.5f;

	// --- 足元の範囲 ---
	// 範囲の色の明るさ。光より暗くして、床の上で白飛びさせない
	float areaBrightness = 0.3f;
	// 範囲全体の下地の透明度
	float areaBaseAlpha = 0.2f;
	// 当たる瞬間へ向けて広がる塗りの透明度
	float areaFillAlpha = 0.5f;
	// 帯の縁の太さ（m）
	float areaEdgeWidth = 0.09f;
	// 縁の明るさ。上げすぎると赤も金も白く飛ぶ
	float areaOutlineBrightness = 0.45f;
	// 縁の透明度
	float areaOutlineAlpha = 0.9f;
};

/**
 * @brief 合図を出す時刻（当たるまでの秒）。光・音・ボタン表示で同じ値を使う。
 */
struct AttackCueLead
{
	// 金（パリィできる攻撃）
	float parrySec = 0.3f;
	// 赤（回避だけの攻撃）
	float dodgeSec = 0.3f;
	// パリィが届く余白（自機の半径 + rangeMarginMeters。m）。ボスの金の合図は、この外なら出さない
	float parryMarginMeters = 0.0f;

	float Get(bool parryable) const { return parryable ? parrySec : dodgeSec; }
};

/**
 * @brief 敵の攻撃の「いつ・どこ」を見せる共通部品。線（LineManager）だけで描く。
 *
 * - 金はパリィできる攻撃、赤は回避だけの攻撃。光の形も変える（金は「＋」、赤は「×」）
 * - 敵が毎フレーム「当たるまであと何秒か」と範囲を渡す。ここは面を並べて、半透明のパスで描くだけ
 * - 合図は、金と赤で別の時刻（SetLead）に出る。敵の時計の秒で測るので、スロー中も窓と同じ速さで進む
 * - 避けられた・パリィされた攻撃は、敵側が描かない（GetThreat が false になる）
 * - 毎フレームの確保はしない（面は Initialize で作った枠を使い回す。足りない分は出さない）
 */
class AttackCue
{
public:
	AttackCue();
	~AttackCue();

	/** @brief 面の枠を作る。common は所有しない（エンジンが持つ） */
	void Initialize(KCE::Object3dCommon* common);

	/** @brief 前の描画で並べた面を捨てる。DrawCue を呼ぶ前に、描画のたびに呼ぶ */
	void BeginDraw();

	/** @brief 並べた面を描く。シーンの DrawTransparent の先頭で呼ぶ（半透明の設定が済んでいる所） */
	void DrawSurfaces() const;

	AttackCueTuning& GetTuning() { return tuning_; }
	const AttackCueTuning& GetTuning() const { return tuning_; }

	/** @brief 光を、画面に向けて描くためのカメラ。所有しない（CameraManager が持つ。シーンより長く生きる） */
	void SetCamera(const KCE::Camera* camera) { camera_ = camera; }

	/**
	 * @brief 合図を出す時刻を渡す。
	 * @param lead 金と赤の時刻。毎フレーム渡してよい（ImGui で窓を変えても追いつく）
	 */
	void SetLead(const AttackCueLead& lead) { lead_ = lead; }
	const AttackCueLead& GetLead() const { return lead_; }

	/**
	 * @brief 合図（十字の光）と、縮む輪を並べる。火花は窓の始まりに1回だけ出す。
	 * @param owner 攻撃している敵（光を窓ごとに1回だけ出すための目印。中身は読まない）
	 * @param markBase 光の真下の足元の位置（高さは tuning の glowHeight を足す）
	 * @param ringCenter 輪の中心（打撃の位置）
	 * @param ringEndRadius 輪が縮み切る半径（m）。当たる範囲の半径
	 * @param timeToHit 当たるまでの秒（敵の時計）。0 以下は何も出さない
	 * @param parryable パリィできる攻撃なら金、できなければ赤
	 * @param bodyScale 体の大きさの倍率（ボスなど）。光の大きさと、手前へ出す距離に掛かる
	 * @param reachable false なら光も輪も出さない。次の光のための目印の片付けだけする
	 */
	void DrawSignal(const void* owner, const KCE::Vector3& markBase, const KCE::Vector3& ringCenter, float ringEndRadius, float timeToHit, bool parryable, float bodyScale = 1.0f, bool reachable = true) const;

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

	/** @brief 範囲を出す設定か（敵側が計算を省く用） */
	bool IsAreaVisible() const { return tuning_.enabled && tuning_.areaEnabled; }

private:
	enum class Shape
	{
		Disc,
		Ring,
		Lane,
		Star,
		Count,
	};
	static constexpr size_t kShapeCount = static_cast<size_t>(Shape::Count);

	// 同じ形の枠。used 個目までが、今の描画で使う分
	struct Pool
	{
		std::vector<std::unique_ptr<KCE::Object3d>> objects;
		size_t used = 0;
	};

	// 面を1枚並べる。枠が足りなければ何もしない
	void Push(Shape shape, const KCE::Matrix4x4& world, const KCE::Vector4& color) const;
	// 床の水平な円か輪
	void PushFloor(Shape shape, const KCE::Vector3& center, float radius, float lift, const KCE::Vector4& color) const;
	// 範囲の色（床の上で白飛びしない明るさ）
	KCE::Vector4 AreaColor(bool parryable, float alpha) const;

	const KCE::Vector3& KindColor(bool parryable) const { return parryable ? tuning_.parryColor : tuning_.dangerColor; }

	AttackCueTuning tuning_;
	// 所有しない（CameraManager）
	const KCE::Camera* camera_ = nullptr;
	AttackCueLead lead_;
	// 光を出し済みの敵の目印。窓の前（timeToHit が合図の時刻より大きい）に戻ったら外す。ポインタは比べるだけ
	static constexpr size_t kMaxFired = 32;
	mutable std::array<const void*, kMaxFired> fired_{};
	mutable std::array<Pool, kShapeCount> pools_;
};
