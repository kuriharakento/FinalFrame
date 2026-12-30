#pragma once
#include <d3d12.h>
#include <wrl.h>

#include "base/GraphicsTypes.h"

namespace KCE
{
class Object3dCommon;
}

/**
 * @brief 戦える範囲の端に近づいた時だけ、近くの地面から紫のノイズの壁を立ち上げる。
 *
 * - 範囲は原点中心の正方形
 * - 形はシェーダーで作る。値はルート定数で渡すので、毎フレームの確保はしない
 */
class BoundaryWall
{
public:
	/**
	 * @brief パイプラインを作る。失敗したら何も描かない。
	 * @param common 所有しない。シーンより長生き
	 * @param halfSize 戦える範囲の半幅（m）
	 */
	void Initialize(KCE::Object3dCommon* common, float halfSize);

	/** @brief 模様を進める。 */
	void Update(float dt);

	/**
	 * @brief 半透明の描画の中で呼ぶ。呼んだ後は半透明の設定に戻る。
	 * @param playerPosition プレイヤーの位置
	 * @param strength 濃さ（0..1）。直った世界では 0
	 */
	void Draw(const KCE::Vector3& playerPosition, float strength) const;

private:
	/** @brief BoundaryWall.hlsli の WallConstants と同じ並び */
	struct Constants
	{
		KCE::Matrix4x4 viewProjection{};
		KCE::Vector3 player{};
		float time = 0.0f;
		KCE::Vector3 camera{};
		float halfSize = 0.0f;
		float strength = 0.0f;
		float showDistance = 0.0f;
		float fullDistance = 0.0f;
		float reach = 0.0f;
		float height = 0.0f;
		float padding[3]{};
	};

	// 所有しない。シーンより長生き
	KCE::Object3dCommon* common_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
	float halfSize_ = 0.0f;
	float time_ = 0.0f;
};
