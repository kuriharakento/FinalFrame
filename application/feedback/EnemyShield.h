#pragma once
#include <array>
#include <cstddef>
#include <d3d12.h>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/Vector3.h"

namespace KCE
{
class DirectXCommon;
} // namespace KCE

/** @brief 1体ぶんの電子の盾の見え方 */
struct EnemyShieldLook
{
	// 体の中心
	KCE::Vector3 center{};
	// パネルの回り（ラジアン）
	float turn = 0.0f;
	// 自機の足元。自機に重なる面を薄くする
	KCE::Vector3 playerFeet{};
	// 弾いた相手のいる向き（水平。長さは問わない）と、弾いてからの秒。負なら弾いていない
	KCE::Vector3 hitDirection{};
	float hitAge = -1.0f;
	// 砕けてからの秒。負なら割れていない
	float breakAge = -1.0f;
};

/**
 * @brief 盾持ちの敵を囲む、半透明の六角パネル。弾いた側の1枚が光り、砕けるとパネルが割れて散る。
 *
 * - 敵の側が毎フレーム Begin してから Submit する。描くのは EnemyShieldPass
 * - メインスレッドからだけ使う
 */
class EnemyShields
{
public:
	static constexpr size_t kMaxShields = 16;
	// ひびが入ったまま止まる秒（パリィの光が引くのを待つ）と、そこから散り終わるまでの秒。どちらも実時間
	static constexpr float kCrackSec = 0.38f;
	static constexpr float kScatterSec = 0.85f;
	static constexpr float kBreakSec = kCrackSec + kScatterSec;
	// 弾いた面が光り終わるまでの秒
	static constexpr float kHitSec = 0.3f;

	static EnemyShields& GetInstance();

	void Begin() { count_ = 0; }
	void Submit(const EnemyShieldLook& look);

private:
	friend class EnemyShieldPass;
	EnemyShields() = default;

	std::array<EnemyShieldLook, kMaxShields> looks_{};
	size_t count_ = 0;
};

/**
 * @brief EnemyShields を加算で描くパス。奥行きは読むだけなので、体の形が透けて読める。
 *
 * 所有は RenderPipeline。MyGame の初期化で1回だけ差し込む。
 */
class EnemyShieldPass : public KCE::IRenderPass
{
public:
	const char* GetName() const override { return "EnemyShield"; }
	bool ShouldExecute(const KCE::RenderPassContext& ctx) const override;
	void Execute(const KCE::RenderPassContext& ctx) override;

private:
	/** @brief EnemyShield.VS.hlsl の入力と同じ並び */
	struct Vertex
	{
		KCE::Vector3 position;
		KCE::Vector3 normal;
		// 1 が面の縁、0 が真ん中
		float rim;
		// 弾いた光（0〜1）と、全体の濃さ
		float flash;
		float fade;
		// 弾いた点からの、面に沿ったずれ（横・縦。m）。光を点の近くに絞る
		float spotSide;
		float spotUp;
	};
	static constexpr size_t kPanels = 6;
	// 1枚の面の三角の数
	static constexpr size_t kTriangles = 6;
	static constexpr size_t kMaxVertices = EnemyShields::kMaxShields * kPanels * kTriangles * 3;

	/** @brief シェーダーと頂点の枠を作る。最初の1回だけ */
	bool Create(const KCE::RenderPassContext& ctx);
	void BuildVertices(const EnemyShields& shields, const KCE::Vector3& camera);
	void PushShield(const EnemyShieldLook& look, const KCE::Vector3& camera);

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
