#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/Vector2.h"

namespace KCE
{
class DirectXCommon;
class RenderTexture;
} // namespace KCE

/**
 * @brief 世界を止めて線だけの格子に変え、斬って、データの粒に崩す演出の状態。
 *
 * - Capture で次に描いた画面を取り込む。あとは見せたい段階を毎フレーム SetLook で渡す
 * - 時間は持たない。進めるのは呼ぶ側なので、ポーズ中は絵も止まる
 * - 画面の座標は、横が 0〜16/9、縦が 0〜1（下が正）
 * - 欠片と粒の数は固定。毎フレームの確保はしない。メインスレッドからだけ使う
 */
class FrameCut
{
public:
	// 大きく斬る本数
	static constexpr size_t kCutCount = 3;

	/** @brief 1フレーム分の見せ方 */
	struct Look
	{
		// 線だけの世界に変わった割合（0〜1）
		float wire = 0.0f;
		float exposure = 1.0f;
		// 各斬撃が走り始めてからの秒。負ならまだ
		std::array<float, kCutCount> cutSec = { -1.0f, -1.0f, -1.0f };
		// 斬れた所がずれる量（画面の高さに対する割合）
		float split = 0.0f;
		// 砕ける直前に、升目が浮き出る割合（0〜1）
		float cells = 0.0f;
		// 砕けてからの秒（負ならまだ）と、粒が消えるまでの秒
		float shatterSec = -1.0f;
		float cellLifeSec = 0.6f;
	};

	static FrameCut& GetInstance();

	/** @brief 次に描いた画面を取り込んで、出し始める */
	void Capture();
	void SetLook(const Look& look) { look_ = look; }
	/** @brief すぐ消す。シーンの終了時にも呼ぶ */
	void Stop();
	bool IsActive() const { return active_; }

private:
	friend class FrameCutPass;

	static constexpr size_t kMaxCorners = 4 + kCutCount;
	// 直線 n 本で分かれる数の上限は 1 + n + n(n-1)/2
	static constexpr size_t kMaxPieces = 1 + kCutCount + kCutCount * (kCutCount - 1) / 2;

	struct Line
	{
		KCE::Vector2 point{};
		KCE::Vector2 direction{};
	};
	/** @brief 欠片1つ。凸多角形で、辺 i は corners[i] から次の角まで */
	struct Piece
	{
		std::array<KCE::Vector2, kMaxCorners> corners{};
		// 辺を作った線の番号 + 1。画面の端なら 0
		std::array<size_t, kMaxCorners> cutEdge{};
		size_t count = 0;
		KCE::Vector2 center{};
	};

	FrameCut();
	/** @brief 画面全体を、斬撃の線で切り分ける */
	void Build();

	std::array<Line, kCutCount> lines_{};
	std::array<Piece, kMaxPieces> pieces_{};
	size_t pieceCount_ = 0;
	Look look_;
	bool active_ = false;
	bool captureRequested_ = false;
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
	// 線だけの世界を描く三角形の置き場所。粒の分の後ろに取る
	static constexpr size_t kWireVertexStart = kMaxVertices;
	static constexpr size_t kBufferVertices = kMaxVertices + 3;

	/** @brief シェーダーとバッファを作る。最初の1回だけ */
	bool Create(const KCE::RenderPassContext& ctx);
	void BuildVertices(const FrameCut& cut);
	void PushPieces(const FrameCut& cut);
	/** @brief 砕けた後の粒。四角いまま散って、小さくなって消える */
	void PushCells(const FrameCut& cut);
	/** @brief 取り込んだ画面と奥行きから、線だけの世界を1回だけ描く */
	void DrawWireFrame(const KCE::RenderPassContext& ctx);
	/** @brief 斬れた線のどちら側にあるかで決まる、ずれる量 */
	static KCE::Vector2 GetSplitOffset(const FrameCut& cut, const KCE::Vector2& center);
	void PushBlade(const FrameCut::Line& line, float sec);
	void PushTriangle(const Vertex& a, const Vertex& b, const Vertex& c);

	// 所有しない（Framework が持つ。パイプラインより長く生きる）
	KCE::DirectXCommon* dxCommon_ = nullptr;
	std::unique_ptr<KCE::RenderTexture> frame_;
	// 線だけの世界に描き直した絵
	std::unique_ptr<KCE::RenderTexture> wireFrame_;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> wirePipeline_;
	// GPU は毎フレーム待ってから次へ進むので、1つを使い回せる
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer_;
	Vertex* vertices_ = nullptr;
	size_t vertexCount_ = 0;
	bool created_ = false;
	bool captured_ = false;
};
