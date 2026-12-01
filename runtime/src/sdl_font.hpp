#ifndef R36S_SDL_FONT_HPP
#define R36S_SDL_FONT_HPP

#include "font.hpp"

#include <SDL.h>

namespace r36s {

class SdlFont {
public:
    explicit SdlFont(SDL_Renderer &renderer) : renderer_(renderer) {}
    bool open();
    int text_width(std::string_view label, int pixels) const;
    void draw(std::string_view label, int pixels, int x, int y, SDL_Color color) const;

private:
    SDL_Renderer &renderer_;
    mutable Font font_;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> atlas_{nullptr, SDL_DestroyTexture};
};

} // namespace r36s

#endif
