#pragma once
#include <d3d12.h>
#include <wrl.h>

#include "base/GraphicsTypes.h"

namespace KCE
{
class DirectXCommon;
}

/** @brief 裂け目の向こうに見える場所 */
enum class RiftView
{
	Ruins,  // 本編の遺跡
	Forest, // 本編の森
	Net,    // チュートリアルの暗い部屋
	Lobby,  // サイバー側の拠点
};

/**
 * @brief 裂け目の絵を描くパイプライン。場面の中の面と、移動の画面で同じシェーダーを使う。
 *
 * - 値はすべてルート定数で渡す。定数バッファを持たないので、同じコマに何度描いてもよい
 * - 景色の絵は resources.json で起動時に読んである物を使う
 * - 描画の設定は変えたままにする。呼んだ側で元に戻すこと
 */
class RiftRenderer
{
public:
	// Rift.hlsli の gMode と合わせる
	static constexpr float kModeFace = 0.0f;
	static constexpr float kModeFloor = 1.0f;
	static constexpr float kModeShards = 2.0f;
	static constexpr float kModeScreen = 3.0f;

	/** @brief Rift.hlsli の RiftConstants と同じ並び */
	struct Constants
	{
		KCE::Matrix4x4 viewProjection{};
		KCE::Vector3 center{};
		float time = 0.0f;
		KCE::Vector3 right{};
		float mode = 0.0f;
		KCE::Vector3 front{};
		float omen = 0.0f;
		KCE::Vector3 camera{};
		float openX = 0.0f;
		float openY = 0.0f;
		float burstAge = -1.0f;
		float passAge = -1.0f;
		float gather = 0.0f;
		KCE::Vector2 halfSize{};
		float glow = 1.0f;
		float flow = 1.0f;
		float viewBlend = 1.0f;
		float burst = 0.0f;
		float enter = 1.0f;
		float aspect = 1.0f;
	};

	/**
	 * @brief パイプラインを作る。
	 * @param dxCommon 所有しない。シーンより長生き
	 * @param screen true なら画面全体に重ねる用（深度なし、表示の形式）。false なら場面の中の半透明
	 * @return 作れたら true。false なら Draw は何もしない
	 */
	bool Initialize(KCE::DirectXCommon* dxCommon, bool screen);

	/**
	 * @brief 描く。
	 * @param view 今の景色
	 * @param previous 差し替える前の景色（差し替えていなければ view と同じでよい）
	 */
	void Draw(const Constants& constants, RiftView view, RiftView previous, UINT vertexCount, UINT instanceCount = 1) const;

private:
	// 所有しない。シーンより長生き
	KCE::DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
};
