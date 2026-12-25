#pragma once
#include "HudShapes.h"

/**
 * @brief 戦闘 HUD で使い回す部品。設計図の水色の線と、そこから芽吹く葉。
 *
 * - 決まりは docs/design/ui-direction.md。金はパリィ、赤は回避とボスの体力だけに使う
 */
namespace HudParts
{
// 線形の色（画面に出ると指定より明るくなる）
inline constexpr KCE::Vector4 kInk = { 0.004f, 0.003f, 0.012f, 1.0f };
inline constexpr KCE::Vector4 kBone = { 0.922f, 0.880f, 0.776f, 1.0f };
inline constexpr KCE::Vector4 kCyan = { 0.122f, 0.839f, 0.913f, 1.0f };
inline constexpr KCE::Vector4 kDim = { 0.254f, 0.242f, 0.352f, 1.0f };
inline constexpr KCE::Vector4 kLeafLight = { 0.479f, 0.888f, 0.323f, 1.0f };
inline constexpr KCE::Vector4 kLeafMid = { 0.212f, 0.658f, 0.150f, 1.0f };
inline constexpr KCE::Vector4 kLeafDark = { 0.078f, 0.423f, 0.102f, 1.0f };
inline constexpr KCE::Vector4 kVine = { 0.275f, 0.745f, 0.195f, 1.0f };
inline constexpr KCE::Vector4 kWarm = { 1.0f, 0.896f, 0.672f, 1.0f };
inline constexpr KCE::Vector4 kPetalLight = { 1.0f, 0.342f, 0.552f, 1.0f };
inline constexpr KCE::Vector4 kPetalDark = { 1.0f, 0.212f, 0.434f, 1.0f };
inline constexpr KCE::Vector4 kPollenLight = { 1.0f, 0.922f, 0.745f, 1.0f };
inline constexpr KCE::Vector4 kPollenDark = { 1.0f, 0.815f, 0.434f, 1.0f };
inline constexpr KCE::Vector4 kSky = { 0.347f, 0.631f, 1.0f, 1.0f };
inline constexpr KCE::Vector4 kRed = { 1.0f, 0.105f, 0.078f, 1.0f };
inline constexpr KCE::Vector4 kBroken = { 0.147f, 0.136f, 0.216f, 1.0f };
inline constexpr KCE::Vector4 kWhite = { 1.0f, 1.0f, 1.0f, 1.0f };

/** @brief 色はそのままで、透明度だけ掛ける */
inline KCE::Vector4 WithAlpha(const KCE::Vector4& color, float alpha) { return { color.x, color.y, color.z, color.w * alpha }; }
KCE::Vector4 Mix(const KCE::Vector4& a, const KCE::Vector4& b, float t);

/** @brief a〜b の間での進み（0〜1） */
float Progress(float t, float a, float b);
/** @brief 最初速く、後でゆっくり */
float EaseOut(float t);
/** @brief 行き過ぎてから戻る。パッと開く動き用 */
float EaseBack(float t);
/** @brief 番号から決まるばらつき（0〜1）。毎フレーム同じ値になる */
float Noise(int index, int channel);

/** @brief 部品を置く場所。原点まわりの点を、回して広げて置く */
struct Pose
{
	KCE::Vector2 center = { 0.0f, 0.0f };
	float scale = 1.0f;
	float rotation = 0.0f;

	KCE::Vector2 At(float x, float y) const;
};

/**
 * @brief へこみの無い多角形を、直線の片側だけ残して切る。
 * @param out 角の置き場。HudShapeBatch::kMaxPoints 個ぶん要る
 * @param normal 残す側と反対を向く単位ベクトル
 * @param limit normal 方向の位置がこれ以下の所を残す
 * @return 残った角の数。3 未満なら何も残っていない
 */
int Clip(const KCE::Vector2* points, int count, const KCE::Vector2& normal, float limit, KCE::Vector2* out);

/** @brief 角ばった葉を1枚。根元が pose の中心 */
void Leaf(HudShapeBatch& shapes, const Pose& pose, float length, float alpha = 1.0f);
/** @brief 花びらを1枚。先が割れた細長い形 */
void Petal(HudShapeBatch& shapes, const Pose& pose, float length, float width, const KCE::Vector4& light, const KCE::Vector4& dark, float alpha = 1.0f);

/**
 * @brief 丸いボタン。
 * @param color 縁の色
 */
void Button(HudShapeBatch& shapes, const KCE::Vector2& center, float radius, const KCE::Vector4& color);

/**
 * @brief 円のまわりの目盛り。残り時間に使う。
 * @param remain01 残り。減ると真上の左側から消えていく
 * @param from 残りの最初の色
 * @param to 残りの最後の色
 */
void Ticks(HudShapeBatch& shapes, const KCE::Vector2& center, float radius, float scale, float remain01, const KCE::Vector4& from, const KCE::Vector4& to);

/** @brief つるの大きさと開き具合 */
struct VineStyle
{
	float scale = 1.0f;
	// 葉の開き。0 なら、先まで水色の回路のまま
	float leaf01 = 1.0f;
	// 葉と回路の間隔（scale を掛ける前の px）
	float step = 32.0f;
	// 回路の暗さ。1 で完全に消えた色
	float dim01 = 0.0f;
};

/**
 * @brief 回路から葉に変わっていくつる。
 * @param points 折れ線の角
 * @param grow01 どこまで伸びたか
 */
void Vine(HudShapeBatch& shapes, const KCE::Vector2* points, int count, float grow01, float alpha, const VineStyle& style = {});

/** @brief 折れ線の上の点。t は全体の長さに対する割合 */
KCE::Vector2 PointOnPath(const KCE::Vector2* points, int count, float t);

/** @brief 回路の根元の端子。中が空いた四角 */
void Terminal(HudShapeBatch& shapes, const KCE::Vector2& center, float size, float alpha = 1.0f);

/**
 * @brief 小さな花。花びら5枚のうち2枚は、まだ設計図の線だけ。
 * @param pose 真ん中・開き具合（scale）・向き
 */
void Flower(HudShapeBatch& shapes, const Pose& pose, float radius, const KCE::Vector4& light, const KCE::Vector4& dark, float alpha = 1.0f);

/** @brief 四角いデータの粒。真ん中を渡す */
void Crumb(HudShapeBatch& shapes, const KCE::Vector2& center, float size, const KCE::Vector4& color);
} // namespace HudParts
