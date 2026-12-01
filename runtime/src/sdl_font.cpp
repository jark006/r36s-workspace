#include "sdl_font.hpp"

namespace r36s {

bool SdlFont::open()
{
    if (!font_.open()) {
        return false;
    }
    atlas_.reset(SDL_CreateTexture(&renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                   Font::atlas_size, Font::atlas_size));
    return atlas_ && SDL_SetTextureBlendMode(atlas_.get(), SDL_BLENDMODE_BLEND) == 0;
}

int SdlFont::text_width(std::string_view label, int pixels) const
{
    return font_.text_width(label, pixels);
}

void SdlFont::draw(std::string_view label, int pixels, int x, int y, SDL_Color color) const
{
    SDL_SetTextureColorMod(atlas_.get(), color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(atlas_.get(), color.a);
    font_.draw(label, pixels, x, y,
        [&](const FontGlyph &glyph, std::span<const std::uint8_t> rgba, bool) {
            const SDL_Rect bounds{glyph.x, glyph.y, glyph.w, glyph.h};
            SDL_UpdateTexture(atlas_.get(), &bounds, rgba.data(), glyph.w * 4);
        },
        [&](const FontGlyph &glyph, float left, float top) {
            const SDL_Rect source{glyph.x, glyph.y, glyph.w, glyph.h};
            const SDL_FRect dest{left, top, static_cast<float>(glyph.w), static_cast<float>(glyph.h)};
            SDL_RenderCopyF(&renderer_, atlas_.get(), &source, &dest);
        });
}

} // namespace r36s
