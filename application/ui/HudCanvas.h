#pragma once
#include <array>
#include <memory>
#include <string>

#include "base/GraphicsTypes.h"
#include "graphics/2d/Sprite.h"
#include "graphics/2d/TextSprite.h"
#include "HudShapes.h"
#include "InputIcons.h"

namespace KCE
{
class SceneManager;
class SpriteCommon;
} // namespace KCE

/**
 * @brief 画面のどこを基準に置くか（仮想画面 1920x1080 の端・中央）
 */
enum class HudAnchor
{
	TopLeft,
	TopCenter,
	TopRight,
	CenterLeft,
	Center,
	CenterRight,
	BottomLeft,
	BottomCenter,
	BottomRight,
};

/**
 * @brief white1x1 を色と大きさで塗りつぶして使う、HUD 用の 2D 描画の入れ物。
 *
 * - 使い方: 毎フレーム Begin → Rect / Text を好きなだけ → Draw（Draw2D の中。何回呼んでも同じ絵）
 * - 矩形は Sprite（textures/white1x1.png）の使い回し、文字は TextSprite。どちらも最初に決まった数だけ作って使い回す
 *   ので、毎フレームのメモリ確保は無い。足りなくなったら黙って捨てる（ログは出さない）
 * - 座標は Sprite と同じ 1920x1080 の仮想画面。ウィンドウの大きさが変わっても、画面に対して同じ割合で出る
 * - 文字は矩形より手前に描く（矩形を全部描いてから、文字を描く）
 * - 斜めの形は Shapes()。矩形より手前、絵と文字より奥に出る。使うシーンだけ EnableShapes を呼ぶ
 * - 文字まで含めて全部を隠したいときは Cover（暗転用。いちばん手前に1枚だけ描く）
 * - SetAlpha で、以降の Rect / Text の不透明度に掛ける（パネル全体のフェード用）
 */
class HudCanvas
{
public:
	// 1フレームに置ける矩形・文字の数（Initialize で作る数）
	static constexpr size_t kMaxRects = 320;
	static constexpr size_t kMaxTexts = 256;
	// 1フレームに置けるキー・ボタンの絵の数
	static constexpr size_t kMaxIcons = 40;
	// グラデーションの列の数
	static constexpr int kGradientColumns = 6;
	static constexpr float kScreenWidth = KCE::Sprite::kCoordinateWidth;
	static constexpr float kScreenHeight = KCE::Sprite::kCoordinateHeight;

	HudCanvas();
	~HudCanvas();

	/**
	 * @brief 矩形と文字の入れ物を作る。シーンの Initialize で呼ぶ。
	 * @param sceneManager スプライト共通部・文字のアトラスの取得元。所有しない（シーンより長生き）
	 * @return 作れたら true。false のときは Draw しても何も出ない
	 */
	bool Initialize(KCE::SceneManager* sceneManager);

	/**
	 * @brief 斜めの形（Shapes）を使えるようにする。Initialize の後に呼ぶ。
	 * @return 使えるなら true。false でも、ほかの描画はそのまま動く
	 */
	bool EnableShapes();

	/** @brief 多角形・線・輪を置く先。EnableShapes していなければ何も出ない */
	HudShapeBatch& Shapes() { return shapes_; }

	/** @brief 今のフレームの描く物をクリアする */
	void Begin();

	/** @brief 以降の Rect / Text に掛ける不透明度（0〜1）。Begin で 1 に戻る */
	void SetAlpha(float alpha)
	{
		alpha_ = alpha;
		shapes_.SetAlpha(alpha);
	}

	/** @brief 以降の Rect / Text をずらす量（px）。滑り込みや揺れに使う。Begin で 0 に戻る */
	void SetOffset(float x, float y)
	{
		offsetX_ = x;
		offsetY_ = y;
		shapes_.SetOffset(x, y);
	}

	/**
	 * @brief 塗りつぶしの矩形を置く。
	 * @param x 左上の X（仮想画面の px）
	 * @param y 左上の Y
	 * @param width 幅。0 以下は置かない
	 * @param height 高さ
	 * @param color RGBA
	 */
	void Rect(float x, float y, float width, float height, const KCE::Vector4& color);

	/**
	 * @brief 文字を置く。同じ文字列・大きさなら、並べ直しは起きない。
	 * @param utf8 文字列（UTF-8）。呼び出しの間だけ有効でよい
	 * @param x 基準点の X。align が Center なら中央、Right なら右端
	 * @param y 1行目の上端
	 * @param fontSize 文字の大きさ（px）
	 * @param color RGBA
	 * @param align 揃え
	 * @param shadow 真なら、少しずらした黒い影を下に敷く
	 * @param maxWidth この幅を超えたら文字単位で折り返す。0 で折り返さない
	 * @param role 文字の役。見出しと数字は書体が変わる
	 * @param outline 0 より大きければ、この太さ（px）の黒い縁取りをまわりに重ねる（大きい数字用。影は付けない）
	 */
	void Text(const char* utf8, float x, float y, float fontSize, const KCE::Vector4& color, KCE::TextAlign align = KCE::TextAlign::Left, bool shadow = true, float maxWidth = 0.0f, KCE::GlyphRole role = KCE::GlyphRole::Body, float outline = 0.0f);

	/** @brief 1行の文字列の幅（px） */
	float MeasureText(const char* utf8, float fontSize, KCE::GlyphRole role = KCE::GlyphRole::Body) const;

	/** @brief 大きく見せる文の役。英数字だけなら数字の書体、日本語があれば見出しの書体 */
	static KCE::GlyphRole DisplayRole(const char* utf8);

	/**
	 * @brief キー・ボタンの絵を置く。矩形より手前、文字より奥に出る。
	 * @param x 左上の X
	 * @param y 左上の Y
	 * @param height 高さ（幅は絵の縦横比で決まる）
	 * @param alpha 不透明度
	 * @return 置いた幅（横に並べる用）
	 */
	float Icon(InputIcon icon, float x, float y, float height, float alpha = 1.0f);

	/**
	 * @brief 平行四辺形（左右の辺が斜め、上下は水平）を置く。細い横帯を1段ずつずらして重ねて作る。
	 * @param x 下の辺の左端の X
	 * @param y 上端の Y
	 * @param width 水平方向の幅
	 * @param height 高さ
	 * @param slant 上の辺が右へずれる量（px）。正で「/」、負で「\\」、0 なら普通の矩形
	 * @param color RGBA
	 * @details 段数は slant の大きさで決まる（2px ずれるごとに1段）。矩形の枠を1つ使う
	 */
	void Parallelogram(float x, float y, float width, float height, float slant, const KCE::Vector4& color);

	/**
	 * @brief 平行四辺形を、左から右へ色が変わるグラデーションで塗る（ゲージの塗り用）。
	 * @param x 下の辺の左端の X（バー全体の）
	 * @param y 上端の Y
	 * @param fullWidth バー全体の幅（色はこの幅の中で左→右に変わる）
	 * @param height 高さ
	 * @param slant 斜めの量
	 * @param fillWidth 実際に塗る幅（左から。fullWidth 以下）。右端も同じ向きに斜め
	 * @param left 左端の色
	 * @param right 右端の色
	 * @details 段 × 列（kGradientColumns）の矩形を使う
	 */
	void ParallelogramGradient(float x, float y, float fullWidth, float height, float slant, float fillWidth, const KCE::Vector4& left, const KCE::Vector4& right);

	/**
	 * @brief 画面全体を、文字より手前で覆う。暗転に使う。Begin で消える。
	 * @param color 幕の色
	 * @param alpha 濃さ（0〜1）。SetAlpha と SetOffset の影響は受けない
	 */
	void Cover(const KCE::Vector4& color, float alpha);

	/** @brief 置いた矩形 → 斜めの形 → 絵 → 文字 → 幕の順に描く */
	void Draw();

	/**
	 * @brief アンカーと、そこからの距離から、仮想画面の座標を出す。
	 * @param anchor 基準
	 * @param offsetX 右向きが正
	 * @param offsetY 下向きが正
	 */
	static KCE::Vector2 Resolve(HudAnchor anchor, float offsetX, float offsetY);

private:
	struct TextSlot
	{
		KCE::TextSprite sprite;
		// 前回渡した文字。同じなら SetText しない
		std::string text;
	};
	struct RectCommand
	{
		float x = 0.0f;
		float y = 0.0f;
		float width = 0.0f;
		float height = 0.0f;
		KCE::Vector4 color{};
	};

	struct IconCommand
	{
		InputIcon icon = InputIcon::Count;
		float x = 0.0f;
		float y = 0.0f;
		float height = 0.0f;
		float alpha = 1.0f;
	};
	struct IconSlot
	{
		std::unique_ptr<KCE::Sprite> sprite;
		// 今貼っている絵。変わったときだけ差し替える
		InputIcon icon = InputIcon::Count;
	};

	bool PutText(const char* utf8, float x, float y, float fontSize, const KCE::Vector4& color, KCE::TextAlign align, float maxWidth, KCE::GlyphRole role);

	// 所有しない。シーンの SceneManager が先に死なない前提
	KCE::SpriteCommon* spriteCommon_ = nullptr;
	// 文字の幅を測る用。持ち主はフレームワークで、シーンより長生き
	KCE::GlyphAtlas* glyphAtlas_ = nullptr;
	// 所有はこのクラス
	std::array<std::unique_ptr<KCE::Sprite>, kMaxRects> sprites_{};
	std::array<std::unique_ptr<TextSlot>, kMaxTexts> texts_{};
	std::array<RectCommand, kMaxRects> rects_{};
	size_t rectCount_ = 0;
	HudShapeBatch shapes_;
	std::array<IconSlot, kMaxIcons> iconSlots_{};
	std::array<IconCommand, kMaxIcons> icons_{};
	size_t iconCount_ = 0;
	// いちばん手前の幕。アルファ 0 なら描かない
	std::unique_ptr<KCE::Sprite> coverSprite_;
	KCE::Vector4 cover_ = { 0.0f, 0.0f, 0.0f, 0.0f };
	size_t textCount_ = 0;
	float alpha_ = 1.0f;
	float offsetX_ = 0.0f;
	float offsetY_ = 0.0f;
	bool ready_ = false;
};
