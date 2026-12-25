#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

namespace KCE
{
class DirectXCommon;
class RenderTexture;
} // namespace KCE

/**
 * @brief 完璧なパリィで、自機のまわりの床がめくれ上がる演出の状態。
 *
 * - 石板は本物の立体。上の面には、その場所の床の今の見た目を貼るので、どのステージでも床の色のまま持ち上がる
 * - 自機の足元と、カメラとの間は低くする。敵が飛んでいく道も空ける
 * - 時間は SuccessFeedback が進める。メインスレッドからだけ使う
 */
class ParrySlabs
{
public:
	// 床の絵を貼るときに、写り込みを避ける体の上限（xyz: 中心 w: 半径）
	static constexpr size_t kMaxBodies = 17;

	/** @brief めくれ方。長さは m、秒は実時間 */
	struct Shape
	{
		float lift = 0.9f;
		float radius = 8.6f;
		float holdSec = 0.3f;
		float fallSec = 0.3f;
		float glow = 1.0f;
		int chunks = 44;
		// PARRY_LOOK_TRIAL 見た目の案（0 なら今の演出）、床をめくるか、大きさ、破片の出る点と数
		int look = 0;
		bool plates = true;
		float size = 1.0f;
		KCE::Vector3 burst{};
		int pieces = 0;
	};

	static ParrySlabs& GetInstance();

	/**
	 * @brief めくり始める。前のが残っていたら、頭からやり直す。
	 * @param feet 自機の足元
	 * @param direction 敵を飛ばす向き（水平）
	 */
	void Play(const KCE::Vector3& feet, const KCE::Vector3& direction, const Shape& shape);
	/** @brief 1フレーム進める。bodies は床を隠している体 */
	void Update(float realDt, const KCE::Vector4* bodies, size_t bodyCount);
	/** @brief すぐ消す */
	void Stop() { active_ = false; }

	bool IsActive() const { return active_; }
	/** @brief 石板が出ている範囲（m）。出ていなければ 0 */
	float GetRadius() const { return active_ && shape_.plates ? shape_.radius : 0.0f; }
	/** @brief PARRY_LOOK_TRIAL 床を割ってよい場所か。外側には燭台・柱・縁石がある */
	static bool IsOnStage(const KCE::Vector3& position);

private:
	friend class ParrySlabPass;
	ParrySlabs() = default;

	Shape shape_;
	KCE::Vector3 feet_{};
	KCE::Vector3 direction_ = { 0.0f, 0.0f, 1.0f };
	std::array<KCE::Vector4, kMaxBodies> bodies_{};
	size_t bodyCount_ = 0;
	float age_ = 0.0f;
	unsigned int seed_ = 0;
	bool active_ = false;
};

/**
 * @brief ParrySlabs を描くパス。空のあと、半透明の前に差し込む。
 *
 * - 奥行きも書くので、自機や敵との前後関係が合い、剣の光や粒も石板に隠れる
 * - 所有は RenderPipeline。MyGame の初期化で1回だけ差し込む
 */
class ParrySlabPass : public KCE::IRenderPass
{
public:
	const char* GetName() const override { return "ParrySlabs"; }
	bool ShouldExecute(const KCE::RenderPassContext& ctx) const override;
	void Execute(const KCE::RenderPassContext& ctx) override;
	~ParrySlabPass() override;

private:
	/** @brief ParrySlabs.VS.hlsl の入力と同じ並び */
	struct Vertex
	{
		KCE::Vector3 position;
		// 持ち上がる前の場所。ここの床の絵を貼る
		KCE::Vector3 rest;
		KCE::Vector3 normal;
		// x: 種類 y: 上の面からの深さ（0〜1） z: 光の強さ w: 濃さ
		KCE::Vector4 surface;
	};
	static constexpr size_t kMaxVertices = 16384;

	/** @brief シェーダー・頂点の枠・控えの絵を作る。最初の1回だけ */
	bool Create(const KCE::RenderPassContext& ctx);
	void BuildVertices(const ParrySlabs& slabs, const KCE::Vector3& camera);
	/** @brief めくれた穴の底。暗い地面に、金のひびが走る */
	void PushPit(const ParrySlabs& slabs);
	void PushSlabs(const ParrySlabs& slabs, const KCE::Vector3& camera);
	/** @brief 飛び散る石のかけら */
	void PushChunks(const ParrySlabs& slabs);
	// PARRY_LOOK_TRIAL 案だけの形。中身は ParryLookTrial.cpp
	void BuildTrial(const ParrySlabs& slabs, const KCE::Vector3& camera);
	void PushTrialTiles(const ParrySlabs& slabs, const KCE::Vector3& camera);
	void PushTrialData(const ParrySlabs& slabs);
	void PushTrialCrystals(const ParrySlabs& slabs, const KCE::Vector3& camera);
	void PushQuad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d);

	// 所有しない（Framework が持つ。パイプラインより長く生きる）
	KCE::DirectXCommon* dxCommon_ = nullptr;
	// 石板を描く前の画面の控え。床の見た目をここから取る
	std::unique_ptr<KCE::RenderTexture> frame_;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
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
