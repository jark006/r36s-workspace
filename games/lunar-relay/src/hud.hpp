#ifndef LUNAR_RELAY_HUD_HPP
#define LUNAR_RELAY_HUD_HPP

#include "sdl_font.hpp"
#include "game.hpp"

namespace lunar {

class Hud {
public:
    explicit Hud(SDL_Renderer &renderer) : renderer_(renderer), font_(renderer) {}
    bool open();
    void draw(const Game &game, double fps) const;

private:
    void rectangle(int x, int y, int width, int height, SDL_Color color) const;
    void text(int x, int y, std::string_view label, SDL_Color color, float scale = 1) const;
    void centered(int y, std::string_view label, SDL_Color color, float scale = 1) const;
    void menu(const Game &game) const;
    void mission(const Game &game) const;

    SDL_Renderer &renderer_;
    r36s::SdlFont font_;
};

} // namespace lunar

#endif
