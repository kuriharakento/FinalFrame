#pragma once
#include <array>
#include <memory>

#include "math/Vector3.h"
#include "math/Vector4.h"

namespace KCE
{
class LightManager;
class Object3d;
class Object3dCommon;
} // namespace KCE

/** @brief 裂け目の向こうに見える場所 */
enum class RiftView
{
	Ruins,  // 本編の遺跡
	Forest, // 本編の森
	Net,    // チュートリアルの暗い部屋
};

/**
 * @brief 空間のゆがみ。縦に裂けて開き、向こうに別の場所がのぞく。
 *
 * - チュートリアルの出口と、本編の入場で同じものを使う
 * - 面は半透明の描画（DrawSurfaces）、吸い込まれる光は線（DrawLines）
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

	void DrawSurfaces() const;
	void DrawLines() const;

	bool IsVisible() const { return visible_; }
	/** @brief 裂け目の中心（床より上） */
	KCE::Vector3 GetCenter() const;
	/** @brief 表の向き（水平の単位ベクトル） */
	KCE::Vector3 GetFront() const;

private:
	// 面の枠。並びはそのまま重ねる順番
	enum Layer
	{
		LayerPoolOuter,
		LayerPoolInner,
		LayerGlowOuter,
		LayerGlowMiddle,
		LayerGlowInner,
		LayerFracture,
		LayerView,
		LayerCrack,
		LayerEdgeCool,
		LayerEdgeWarm,
		LayerEdge,
		LayerCount,
	};

	/** @brief 裂け目の面を1枚、位置と色を決める */
	void PlaceFace(Layer layer, float scale, float shiftX, const KCE::Vector4& color);
	/** @brief 床の光を1枚、位置と色を決める */
	void PlacePool(Layer layer, float radius, float lift, const KCE::Vector4& color);

	std::array<std::unique_ptr<KCE::Object3d>, LayerCount> layers_;
	// 所有しない（Framework の持ち物。シーンより長生き）
	KCE::LightManager* lights_ = nullptr;
	KCE::Vector3 ground_ = { 0.0f, 0.0f, 0.0f };
	float yaw_ = 0.0f;
	bool inward_ = true;
	bool visible_ = false;
	bool closing_ = false;
	// 開き（閉じ）始めてからの秒
	float age_ = 0.0f;
	float time_ = 0.0f;
	float pull_ = 1.0f;
	// 流れた量。pull_ を途中で変えても、光が飛ばないように積む
	float flow_ = 0.0f;
	// 今の横と縦の開き具合（0〜1）
	float openX_ = 0.0f;
	float openY_ = 0.0f;
};
