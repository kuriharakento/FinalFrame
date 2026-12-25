#pragma once
#include <cstddef>
#include <d3d12.h>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/MatrixFunc.h"
#include "math/Vector2.h"
#include "math/Vector3.h"

namespace KCE
{
class DirectXCommon;
} // namespace KCE

/**
 * @brief パリィで、当たった点から花のように飛び散る金の結晶の状態。
 *
 * - 自機と敵の前に来た結晶は小さくして、弾いた直後の姿を隠さない
 * - 時間は SuccessFeedback が進める。メインスレッドからだけ使う
 */
class ParryCrystals
{
public:
	static ParryCrystals& GetInstance();

	/**
	 * @brief 飛ばし始める。前のが残っていたら、頭からやり直す。
	 * @param burst 飛び散る中心
	 * @param size 完璧なパリィを 1 とした大きさ
	 * @param count 結晶の数
	 */
	void Play(const KCE::Vector3& burst, float size, int count);
	/**
	 * @brief 1フレーム進める。
	 * @param playerFeet 自機の足元
	 * @param enemy 弾いた相手の体の中心
	 * @param enemyRadius 相手の半径（m）
	 */
	void Update(float realDt, const KCE::Vector3& playerFeet, const KCE::Vector3& enemy, float enemyRadius);
	/** @brief すぐ消す */
	void Stop() { active_ = false; }

	bool IsActive() const { return active_; }

private:
	friend class ParryCrystalPass;
	ParryCrystals() = default;

	KCE::Vector3 burst_{};
	KCE::Vector3 playerFeet_{};
	KCE::Vector3 enemy_{};
	float enemyRadius_ = 0.0f;
	float size_ = 1.0f;
	int count_ = 0;
	float age_ = 0.0f;
	unsigned int seed_ = 0;
	bool active_ = false;
};

/**
 * @brief ParryCrystals を描くパス。空のあと、半透明の前に差し込む。
 *
 * - 奥行きも書くので、自機や敵との前後関係が合い、剣の光や粒も結晶に隠れる
 * - 所有は RenderPipeline。MyGame の初期化で1回だけ差し込む
 */
class ParryCrystalPass : public KCE::IRenderPass
{
public:
	const char* GetName() const override { return "ParryCrystals"; }
	bool ShouldExecute(const KCE::RenderPassContext& ctx) const override;
	void Execute(const KCE::RenderPassContext& ctx) override;
	~ParryCrystalPass() override;

private:
	/** @brief ParryCrystals.VS.hlsl の入力と同じ並び */
	struct Vertex
	{
		KCE::Vector3 position;
		KCE::Vector3 normal;
		// 面の中の位置。稜線を抜くのに使う
		KCE::Vector2 face;
		// 1 なら水色
		float cyan;
	};
	static constexpr size_t kMaxVertices = 8192;

	/** @brief シェーダーと頂点の枠を作る。最初の1回だけ */
	bool Create(const KCE::RenderPassContext& ctx);
	void BuildVertices(const ParryCrystals& crystals, const KCE::Vector3& camera);
	/** @brief 両端のとがった四角柱を1本積む */
	void PushCrystal(const KCE::Vector3& center, const KCE::Vector3& along, float width, float turn, float cyan);

	// 所有しない（Framework が持つ。パイプラインより長く生きる）
	KCE::DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
	// GPU は毎フレーム待ってから次へ進むので、1つずつを使い回せる
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer_;
	Microsoft::WRL::ComPtr<ID3D12Resource> constantBuffer_;
	// どちらも Map したままの中身。元のバッファと同じだけ生きる
	Vertex* vertices_ = nullptr;
	void* mappedConstants_ = nullptr;
	size_t vertexCount_ = 0;
	bool created_ = false;
};
