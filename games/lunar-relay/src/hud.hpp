#ifndef LUNAR_RELAY_HUD_HPP
#define LUNAR_RELAY_HUD_HPP

#include "scene.hpp"
#include "sdl_font.hpp"

#include <string>
#include <vector>

namespace lunar {

class Hud {
public:
    explicit Hud(SDL_Renderer &renderer) : renderer_(renderer), font_(renderer) {}
    bool open();
    // pixels is the rendered Vulkan image when a window is presented, so the sky only covers sky.
    void draw(const Game &game, double fps, const std::uint8_t *pixels, int width, int height);

private:
    void rectangle(int x, int y, int width, int height, SDL_Color color) const;
    void frame(int x, int y, int width, int height, SDL_Color color) const;
    void text(int x, int y, std::string_view label, SDL_Color color, float scale = 1) const;
    void centered(int y, std::string_view label, SDL_Color color, float scale = 1) const;
    void right(int right_x, int y, std::string_view label, SDL_Color color, float scale = 1) const;
    int wrapped(int x, int y, int max_width, std::string_view label, SDL_Color color, int line_height, float scale = 1) const;
    void card(int x, int y, int width, int height, SDL_Color accent) const;
    void disc(int cx, int cy, int radius, SDL_Color color) const;
    void sky_disc(int cx, int cy, int radius, SDL_Color color, const std::uint8_t *pixels, int width, int height) const;
    void menu_rows(const Game &game, std::span<const MenuEntry> entries, int x, int y, int row_height, int width, SDL_Color accent) const;
    void sky(const Game &game, const std::uint8_t *pixels, int width, int height);
    void mission(const Game &game);
    void title(const Game &game);
    void site_select(const Game &game);
    void upgrades(const Game &game);
    void pause_menu(const Game &game);
    void results(const Game &game);
    void ending(const Game &game);
    void help_dialog();
    void settings_dialog(const Game &game);
    void notice(const Game &game);
    std::string site_label(const Game &game) const;

    SDL_Renderer &renderer_;
    r36s::SdlFont font_;
    std::vector<SDL_Point> stars_;
    Atmosphere atmosphere_current_{};
};

} // namespace lunar

#endif
