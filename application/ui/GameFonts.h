#pragma once
#include <vector>

#include "graphics/2d/GlyphAtlas.h"

/**
 * @brief ゲーム内の文字に使う書体。
 *
 * - 見出しは Kaisei Tokumin、本文は Zen Kaku Gothic New、数字と英字は Saira Condensed
 * - ファイルは Resources/fonts/<書体名>/ に、加工せず OFL.txt と並べて置く
 */
namespace GameFonts
{
/** @brief 書体と、起動時に先に描いておく文字の一覧を作る。リソースの置き場所を決めた後に呼ぶ */
std::vector<KCE::GlyphFontDesc> Create();
} // namespace GameFonts
