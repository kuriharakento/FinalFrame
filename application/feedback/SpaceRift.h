#pragma once
#include <memory>

#include "RiftRenderer.h"
#include "math/Vector3.h"

namespace KCE
{
class LightManager;
class Object3dCommon;
class PostProcessManager;
} // namespace KCE

/**
 * @brief 空間のゆがみ。空間が割れて開き、向こうに別の場所が見える。
 *
 * - チュートリアルの出口、本編の入場、拠点のゲートで同じものを使う
 * - 面と破片は半透明の描画（DrawSurfaces）、流れる光は線（DrawLines）
 * - 開く流れ: 前ぶれ → 割れる → 広がる → 待機。閉じる時は破片が戻って1本の光になる
 * - 向こうの景色は絵なので、別のシーンは読まない
 */
class SpaceRift
{
public:
	SpaceRift();
	~SpaceRift();

	/**
	 * @brief 面と明かりを用意する。
	 * @param common 所有しない。シーンより長生き
	 * @param lights 所有しない。シーンより長生き
	 */
	void Initialize(KCE::Object3dCommon* common, KCE::LightManager* lights, RiftView view);

	/** @brief 明かりを外す。シーンを出るときに呼ぶ */
	void Finalize();

	/** @brief 渡すと、前ぶれと割れた瞬間に周りの空気が歪む。所有しない（シーンより長生き） */
	void SetPostProcess(KCE::PostProcessManager* postProcess) { postProcess_ = postProcess; }

	/**
	 * @brief 開き始める。
	 * @param ground 真下の床の位置
	 * @param yaw 表が向く方向（Y 回転、ラジアン）。0 で +Z を向く
	 * @param inward 光の流れ。true なら吸い込む、false なら吹き出す
	 */
	void Open(const KCE::Vector3& ground, float yaw, bool inward);

	/** @brief 閉じ始める */
	void Close();

	/** @brief 閉じる動きを見せずに、すぐ消す（スキップ用） */
	void Hide();

	/** @brief 開き閉じと揺れを進める。dt は実時間 */
	void Update(float dt);

	/** @brief 流れる光の強さ（1 がふだん）。吸い込む瞬間に上げる */
	void SetPull(float pull) { pull_ = pull; }

	/** @brief 開いたまま行き先の景色を差し替える。少しかけて入れ替わる */
	void SetView(RiftView view);

	/** @brief 何かが面を通った。波が広がって縁が光る */
	void Pass();

	/** @brief Object3d の半透明の描画の中で呼ぶ。描いた後は、その設定に戻す */
	void DrawSurfaces() const;
	void DrawLines() const;

	bool IsVisible() const { return visible_; }
	/** @brief 開ききって、閉じ始めていないか */
	bool IsOpened() const;
	/** @brief 裂け目の中心（床より上） */
	KCE::Vector3 GetCenter() const;
	/** @brief 表の向き（水平の単位ベクトル） */
	KCE::Vector3 GetFront() const;

private:
	/** @brief 周りの空気の歪みを、今の進み具合に合わせる */
	void UpdateWarp();
	void StopWarp();

	RiftRenderer renderer_;
	// 所有しない（Framework の持ち物。シーンより長生き）
	KCE::Object3dCommon* common_ = nullptr;
	KCE::LightManager* lights_ = nullptr;
	KCE::PostProcessManager* postProcess_ = nullptr;
	RiftView view_ = RiftView::Ruins;
	RiftView previousView_ = RiftView::Ruins;
	float viewBlend_ = 1.0f;
	KCE::Vector3 ground_ = { 0.0f, 0.0f, 0.0f };
	float yaw_ = 0.0f;
	bool inward_ = true;
	bool visible_ = false;
	bool closing_ = false;
	bool warping_ = false;
	// 開き（閉じ）始めてからの秒
	float age_ = 0.0f;
	// 通ってからの秒。通っていなければ負
	float passAge_ = -1.0f;
	float time_ = 0.0f;
	float pull_ = 1.0f;
	// 流れた量。pull_ を途中で変えても、光が飛ばないように積む
	float flow_ = 0.0f;
	// 今の横と縦の開き具合（0〜1、行き過ぎる時は 1 を超える）
	float openX_ = 0.0f;
	float openY_ = 0.0f;
};
