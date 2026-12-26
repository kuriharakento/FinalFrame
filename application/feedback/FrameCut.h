#pragma once
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/Vector2.h"
#include "math/Vector3.h"

namespace KCE
{
class DirectXCommon;
class RenderTexture;
} // namespace KCE

/**
 * @brief 必殺技と、ボスのとどめの斬り跡を画面に描くための状態。
 *
 * - 必殺技: 暗転 → 連続の斬り → 縦の一太刀。とどめになった時だけ、画面がデータの粒に砕ける
 * - とどめ: 体を通る1本の斬り線。斬った所がゆっくりずれていく
 * - 時間は持たない。進めるのは呼ぶ側なので、ポーズ中は絵も止まる
 * - 画面の座標は、横が 0〜16/9、縦が 0〜1（下が正）
 * - 粒の数は固定。毎フレームの確保はしない。メインスレッドからだけ使う
 */
class FrameCut
{
public:
	/** @brief 必殺技の1フレーム分の見せ方。秒は、負ならまだ */
	struct Look
	{
		// 周りを暗くする割合（0〜1）
		float dim = 0.0f;
		// 構えに入ってからの秒。データ片が自機へ集まる
		float gatherSec = -1.0f;
		// 連続の斬りを始めてからの秒と、全部斬り終える長さ
		float rushSec = -1.0f;
		float rushLength = 0.75f;
		// 縦の一太刀からの秒
		float verticalSec = -1.0f;
		// 斬り跡の濃さ（戻りで消える）
		float fade = 1.0f;
		// 縦に斬れた体のずれ（画面の高さに対する割合）
		float split = 0.03f;
		// 暗くしない2人。足元の位置
		KCE::Vector3 player{};
		KCE::Vector3 target{};
		// 相手の体の高さと、横の半径（m）
		float targetHeight = 2.0f;
		float targetRadius = 1.5f;
	};

	static FrameCut& GetInstance();

	/** @brief 必殺技の絵を出す（毎フレーム呼ぶ） */
	void SetLook(const Look& look);
	/** @brief 直前に出した絵を、データの粒に砕き始める。世界が割れるのは、とどめの時だけ */
	void Shatter(float cellLifeSec);
	/** @brief 砕けてからの秒を進める */
	void SetShatterSec(float sec) { shatterSec_ = sec; }
	/** @brief 必殺技の絵をすぐ消す。シーンの終了時にも呼ぶ */
	void Stop();
	/** @brief 必殺技の絵が出ているか */
	bool IsActive() const { return active_; }
	/** @brief 必殺技の斬りの最中か（戻りで消えている間は含まない） */
	bool IsSlashing() const { return active_ && look_.fade >= 1.0f; }

	/**
	 * @brief ボスのとどめの斬り跡（毎フレーム呼ぶ）。
	 * @param foot ボスの足元
	 * @param player 自機の足元（暗くしない）
	 * @param sec とどめからの秒
	 * @param untilShatterSec 砕けるまでの秒。そこへ向けて傷が開く
	 * @param fade 濃さ（砕けた後に消す）
	 */
	void SetKillCut(const KCE::Vector3& foot, const KCE::Vector3& player, float sec, float untilShatterSec, float fade);
	void ClearKillCut() { killSec_ = -1.0f; }

private:
	friend class FrameCutPass;

	Look look_;
	bool active_ = false;
	// 砕けてからの秒（負ならまだ）と、粒が消えるまでの秒
	float shatterSec_ = -1.0f;
	float cellLifeSec_ = 0.45f;
	KCE::Vector3 killFoot_{};
	KCE::Vector3 killPlayer_{};
	float killSec_ = -1.0f;
	float killUntil_ = 2.0f;
	float killFade_ = 1.0f;
};

/**
 * @brief FrameCut の絵を描くパス。ポストプロセスの前に差し込むので、斬り口がブルームで光る。
 *
 * - 所有は RenderPipeline。MyGame の初期化で1回だけ差し込む
 * - 使っていない間は何もしない
 */
class FrameCutPass : public KCE::IRenderPass
{
public:
	const char* GetName() const override { return "FrameCut"; }
	bool ShouldExecute(const KCE::RenderPassContext& ctx) const override;
	void Execute(const KCE::RenderPassContext& ctx) override;
	~FrameCutPass() override;

private:
	struct Vertex
	{
		KCE::Vector2 position;
		KCE::Vector2 texcoord;
		float color[4];
		float edge[3];
	};
	// 砕けた粒の並び。画面をちょうど正方形で埋める
	static constexpr size_t kCellRows = 27;
	static constexpr size_t kCellColumns = 48;
	static constexpr size_t kVerticesPerCell = 12;
	static constexpr size_t kMaxVertices = kCellRows * kCellColumns * kVerticesPerCell;
	// 全画面の三角形は、粒の分の後ろに置く
	static constexpr size_t kScreenVertexStart = kMaxVertices;
	static constexpr size_t kBufferVertices = kMaxVertices + 3;

	/** @brief シェーダーとバッファを作る。最初の1回だけ */
	bool Create(const KCE::RenderPassContext& ctx);
	/** @brief 今の画面を写して、暗転と斬り跡を重ねる */
	void DrawSlash(const KCE::RenderPassContext& ctx);
	/** @brief 砕けた後の粒。四角いまま散って、小さくなって消える */
	void DrawCells(const KCE::RenderPassContext& ctx);
	void PushTriangle(const Vertex& a, const Vertex& b, const Vertex& c);

	// 所有しない（Framework が持つ。パイプラインより長く生きる）
	KCE::DirectXCommon* dxCommon_ = nullptr;
	std::unique_ptr<KCE::RenderTexture> frame_;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> cellPipeline_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> slashPipeline_;
	// GPU は毎フレーム待ってから次へ進むので、1つを使い回せる
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer_;
	Vertex* vertices_ = nullptr;
	size_t vertexCount_ = 0;
	bool created_ = false;
	// 砕くための、直前の絵があるか
	bool captured_ = false;
};
