#pragma once
#include <cstddef>
#include <d3d12.h>
#include <vector>
#include <wrl.h>

#include "base/GraphicsTypes.h"

struct HudGlyph;
namespace KCE
{
class DirectXCommon;
}

/**
 * @brief HUD の斜めの形（多角形・線・輪）をまとめて描く。Sprite の四角では作れない葉や回路に使う。
 *
 * - 座標は Sprite と同じ 1920x1080 の仮想画面
 * - 縁は頂点の透明度でぼかすので、小さい画面でもギザギザしにくい
 * - 頂点の置き場は Initialize で1回だけ作る。足りなくなったら黙って捨てる
 * - Initialize していなければ、何を置いても何も起きない
 */
class HudShapeBatch
{
public:
	// 1フレームに置ける頂点の数
	static constexpr size_t kMaxVertices = 36000;
	// 1つの多角形の角の数の上限
	static constexpr int kMaxPoints = 12;

	/**
	 * @brief 頂点の置き場とパイプラインを作る。
	 * @param dxCommon 所有しない。シーンより長生き
	 * @return 作れたら true
	 */
	bool Initialize(KCE::DirectXCommon* dxCommon);

	/** @brief 置いた形を捨てる */
	void Begin();

	/** @brief 以降の形に掛ける不透明度 */
	void SetAlpha(float alpha) { alpha_ = alpha; }
	/** @brief 以降の形をずらす量（px） */
	void SetOffset(float x, float y) { offset_ = { x, y }; }

	/**
	 * @brief へこみの無い多角形を塗る。
	 * @param points 角。右回りでも左回りでもよい
	 * @param count 角の数（3〜kMaxPoints）
	 */
	void Polygon(const KCE::Vector2* points, int count, const KCE::Vector4& color);

	/** @brief 多角形の外側へ、薄くなる光をにじませる */
	void Glow(const KCE::Vector2* points, int count, const KCE::Vector4& color, float width);

	/**
	 * @brief 画面全体を、中央から端へなめらかに色が変わる幕で覆う。被弾の赤い縁と暗転に使う。
	 * @param center 中央の色（透明度も）
	 * @param edge 端の色
	 * @param inner 色が変わり始める距離（中央 0、左右の端の真ん中が 1）
	 * @param outer 端の色になりきる距離
	 */
	void Shade(const KCE::Vector4& center, const KCE::Vector4& edge, float inner = 0.55f, float outer = 1.35f);

	/** @brief 太さのある線 */
	void Line(const KCE::Vector2& a, const KCE::Vector2& b, float width, const KCE::Vector4& color);

	/** @brief 点線。設計図の線に使う */
	void DashedLine(const KCE::Vector2& a, const KCE::Vector2& b, float width, float dash, float gap, const KCE::Vector4& color);

	/**
	 * @brief 輪。
	 * @param radius 線の真ん中の半径
	 * @param fill01 真上から右回りに、どこまで描くか（1 で全周）
	 */
	void Ring(const KCE::Vector2& center, float radius, float width, const KCE::Vector4& color, float fill01 = 1.0f);

	/** @brief 塗りつぶした円 */
	void Disc(const KCE::Vector2& center, float radius, const KCE::Vector4& color);

	/** @brief 円の外側へ、薄くなる光をにじませる */
	void DiscGlow(const KCE::Vector2& center, float radius, float width, const KCE::Vector4& color);

	/**
	 * @brief 自前の形の文字を塗る。
	 * @param origin 文字の左端とベースラインの交点
	 * @param size 1em の大きさ（px）
	 * @param soft 縁のぼかしの幅（px）。0 以下なら普段の縁。影を敷く時は大きくする
	 */
	void Glyph(const HudGlyph& glyph, const KCE::Vector2& origin, float size, const KCE::Vector4& color, float soft = 0.0f);

	/**
	 * @brief 自前の形の文字の輪郭を線で描く。
	 * @param glow 線の両側へにじませる光の幅（px）。0 なら光らせない
	 * @param trace01 どこまで線が走ったか。輪ごとに同時に走る
	 */
	void GlyphWire(const HudGlyph& glyph, const KCE::Vector2& origin, float size, float width, float glow, const KCE::Vector4& color, float trace01 = 1.0f);

	/** @brief 置いた順に描く。描画の設定は変えたままにする */
	void Draw();

private:
	/** @brief HudShape.VS.hlsl の ShapeVertex と同じ並び */
	struct Vertex
	{
		KCE::Vector2 position;
		KCE::Vector4 color;
	};

	bool CreatePipeline();
	void Triangle(const Vertex& a, const Vertex& b, const Vertex& c);
	/** @brief 輪郭に沿った帯。内側と外側で透明度を変えて、縁をぼかす */
	void Border(const KCE::Vector2* points, int count, const KCE::Vector4& color, float inner, float outer);
	/** @brief 円に沿った帯 */
	void Band(const KCE::Vector2& center, float innerRadius, float outerRadius, const KCE::Vector4& innerColor, const KCE::Vector4& outerColor, float fill01);

	// 所有しない。シーンより長生き
	KCE::DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
	Microsoft::WRL::ComPtr<ID3D12Resource> buffer_;
	// buffer_ を開いた先。buffer_ と同じ寿命
	Vertex* mapped_ = nullptr;
	// 最初に kMaxVertices ぶん確保して、増やさない
	std::vector<Vertex> vertices_;
	float alpha_ = 1.0f;
	KCE::Vector2 offset_ = { 0.0f, 0.0f };
};
