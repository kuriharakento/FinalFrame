#include "HudGlyphs.h"

#include <algorithm>
#include <iterator>

namespace
{
#include "HudGlyphData.inl"

// HudGlyphs::Logo と同じ並び
constexpr const HudGlyph* kLogo[] = { &kDen, &kNou, &kKai, &kSe, &kShokuUpper, &kShokuLower };
constexpr const HudGlyph* kDigits[] = { &kD0, &kD1, &kD2, &kD3, &kD4, &kD5, &kD6, &kD7, &kD8, &kD9 };
} // namespace

namespace HudGlyphs
{
const HudGlyph& Get(Logo glyph)
{
	return *kLogo[static_cast<size_t>(glyph)];
}

const HudGlyph& Rank(char rank)
{
	return rank == 'S' ? kS : rank == 'A' ? kA : rank == 'B' ? kB : kC;
}

const HudGlyph& Digit(int digit)
{
	return *kDigits[std::clamp(digit, 0, static_cast<int>(std::size(kDigits)) - 1)];
}

const HudGlyph& Percent()
{
	return kPercent;
}
} // namespace HudGlyphs
