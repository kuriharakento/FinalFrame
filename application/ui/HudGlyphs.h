#pragma once
#include <cstdint>

/**
 * @brief 線の形を自前で持つ文字1つ。文字のアトラスは 48px なので、大きく出す字はこちらを使う。
 */
struct HudGlyph
{
	// 塗りの三角形の点（x, y の並び）と、点の数
	const int16_t* fill = nullptr;
	int fillCount = 0;
	// 輪郭の点（x, y の並び）。loops の数ずつで1周
	const int16_t* edge = nullptr;
	const uint16_t* loops = nullptr;
	int loopCount = 0;
	// 次の字までの幅（1em = 1）
	float advance = 0.0f;
};

/**
 * @brief 題字「電脳蝕界」と、結果の評価・数字の形。描くのは HudShapeBatch。
 */
namespace HudGlyphs
{
// 点の単位。1em がこの大きさ
inline constexpr float kUnitsPerEm = 4000.0f;

/** @brief 題字の字。蝕は、斜めの切れ目で上下に分かれていて、右下が噛みちぎられている */
enum class Logo
{
	Den,
	Nou,
	Kai,
	Se,
	ShokuUpper,
	ShokuLower,
};

const HudGlyph& Get(Logo glyph);
/** @param rank 'S' / 'A' / 'B' / 'C'。それ以外は C とみなす */
const HudGlyph& Rank(char rank);
/** @param digit 0〜9 */
const HudGlyph& Digit(int digit);
const HudGlyph& Percent();
} // namespace HudGlyphs
