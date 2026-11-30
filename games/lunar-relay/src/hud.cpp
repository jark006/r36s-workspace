#include "hud.hpp"
#include "scene.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace lunar {

constexpr SDL_Color white{237, 242, 242, 255};
constexpr SDL_Color cyan_ui{106, 233, 224, 255};
constexpr SDL_Color gold_ui{255, 193, 97, 255};
constexpr SDL_Color muted{169, 174, 198, 255};
constexpr SDL_Color panel{17, 18, 32, 239};
constexpr SDL_Color border{54, 57, 76, 255};
constexpr SDL_Color track{59, 61, 80, 255};

bool Hud::open()
{
    const std::unique_ptr<char, decltype(&SDL_free)> base{SDL_GetBasePath(), SDL_free};
    size_t size = 0;
    const std::unique_ptr<Uint8, decltype(&SDL_free)> file{base ?
        static_cast<Uint8 *>(SDL_LoadFile((std::string{base.get()} + "relay-font.bin").c_str(), &size)) :
        nullptr, SDL_free};
    if (!file || !(font_ = r36s::Font::parse({file.get(), size}))) {
        SDL_SetError("cannot load relay-font.bin");
        return false;
    }

    atlas_.reset(SDL_CreateTexture(&renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                   font_->atlas_width(), font_->atlas_height()));
    return atlas_ &&
        SDL_UpdateTexture(atlas_.get(), nullptr, font_->pixels().data(), font_->atlas_width() * 4) == 0 &&
        SDL_SetTextureBlendMode(atlas_.get(), SDL_BLENDMODE_BLEND) == 0 &&
        SDL_RenderSetLogicalSize(&renderer_, screen_width, screen_height) == 0 &&
        SDL_SetRenderDrawBlendMode(&renderer_, SDL_BLENDMODE_BLEND) == 0;
}

void Hud::rectangle(int x, int y, int width, int height, SDL_Color color) const
{
    const SDL_Rect bounds{x, y, width, height};
    SDL_SetRenderDrawColor(&renderer_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(&renderer_, &bounds);
}

void Hud::text(int x, int y, std::string_view label, SDL_Color color, float scale) const
{
    SDL_SetTextureColorMod(atlas_.get(), color.r, color.g, color.b);
    const float baseline = static_cast<float>(y) + font_->baseline() * scale;
    float pen = static_cast<float>(x);
    while (!label.empty()) {
        const auto *glyph = font_->find(r36s::next_codepoint(label));
        if (!glyph) {
            continue;
        }
        if (glyph->w != 0 && glyph->h != 0) {
            const SDL_Rect source{glyph->x, glyph->y, glyph->w, glyph->h};
            const SDL_FRect dest{pen + glyph->bearing_x * scale, baseline + glyph->bearing_y * scale,
                                 glyph->w * scale, glyph->h * scale};
            SDL_RenderCopyF(&renderer_, atlas_.get(), &source, &dest);
        }
        pen += glyph->advance * scale;
    }
}

void Hud::centered(int y, std::string_view label, SDL_Color color, float scale) const
{
    const int x = (screen_width - static_cast<int>(font_->text_width(label, scale))) / 2;
    text(x, y, label, color, scale);
}

void Hud::menu(const Game &game) const
{
    const auto entries = menu_entries(game);
    std::string_view heading = title;
    std::string_view detail = "回收五枚电池，然后返回起降台。";
    SDL_Color accent = cyan_ui;
    char summary[80];

    switch (game.phase) {
    case Phase::Pause:
        heading = "任务暂停";
        std::snprintf(summary, sizeof(summary), "电池 %d / %zu · 剩余 %.1f 秒",
                      game.count(), cells.size(), game.remaining);
        detail = summary;
        break;
    case Phase::Won:
        heading = "中继站已上线";
        std::snprintf(summary, sizeof(summary), "已回收全部电池，剩余 %.1f 秒。", game.remaining);
        detail = summary;
        break;
    case Phase::Lost:
        heading = "任务超时";
        std::snprintf(summary, sizeof(summary), "已回收 %d / %zu 枚电池。", game.count(), cells.size());
        detail = summary;
        accent = gold_ui;
        break;
    case Phase::Title:
    case Phase::Play:
        break;
    }
    switch (game.menu.dialog) {
    case MenuDialog::Controls:
        heading = "操作说明";
        detail = "在倒计时结束前回收五枚电池并返回起降台。";
        break;
    case MenuDialog::Restart:
        heading = "重新开始任务？";
        detail = "本次回收进度将被清除。";
        accent = gold_ui;
        break;
    case MenuDialog::Abandon:
        heading = "返回主菜单？";
        detail = "本次任务将结束。";
        accent = gold_ui;
        break;
    case MenuDialog::None:
        break;
    }

    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 98});
    rectangle(92, 66, 456, 349, panel);
    rectangle(92, 66, 456, 2, accent);
    centered(83, heading, white, 1.85f);
    centered(144, detail, muted);

    const bool instructions = game.menu.dialog == MenuDialog::Controls;
    if (instructions) {
        text(135, 183, "左摇杆 / WASD", white);
        text(342, 183, "按视角方向移动", muted);
        text(135, 216, "右摇杆 / IJKL", white);
        text(342, 216, "旋转视角与俯仰", muted);
        text(135, 249, "按住 A", white);
        text(342, 249, "加速，松开充能", muted);
        text(135, 282, "Start", white);
        text(342, 282, "暂停或继续", muted);
    }

    const int first_row = instructions ? 327 : 192 + (4 - static_cast<int>(entries.size())) * 20;
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const int y = first_row + static_cast<int>(index) * 41;
        const bool selected = index == game.menu.selected();
        rectangle(130, y, 380, 35, selected ? SDL_Color{32, 64, 72, 255} : border);
        if (selected) {
            rectangle(130, y, 4, 35, accent);
        }
        centered(y + 3, entries[index].label, selected ? white : muted, 1.04f);
    }
    const char *hint = "上下选择    A 确认    B 返回";
    if (instructions) {
        hint = "A 或 B 返回";
    } else if (game.phase == Phase::Title && game.menu.dialog == MenuDialog::None) {
        hint = "上下选择    A 确认";
    }
    centered(382, hint, muted, 0.93f);
}

void Hud::mission(const Game &game) const
{
    const int count = game.count();
    const bool returning = count == static_cast<int>(cells.size());
    rectangle(16, 15, 228, 56, panel);
    rectangle(16, 15, 3, 56, returning ? cyan_ui : gold_ui);
    text(30, 18, returning ? "返回起降台" : "回收电池", white);
    for (std::size_t index = 0; index < cells.size(); ++index) {
        rectangle(30 + static_cast<int>(index) * 20, 52, 14, 6,
                  game.collected[index] ? gold_ui : track);
    }
    char recovered[24];
    std::snprintf(recovered, sizeof(recovered), "%d / %zu", count, cells.size());
    text(138, 39, recovered, muted);

    rectangle(258, 15, 124, 56, panel);
    char time[32];
    std::snprintf(time, sizeof(time), "剩余 %02d 秒", static_cast<int>(std::ceil(game.remaining)));
    centered(27, time, game.remaining <= 8 ? gold_ui : white);

    rectangle(16, 430, 276, 34, panel);
    text(27, 434, "右摇杆 视角 · Start 暂停", muted);
    rectangle(414, 430, 210, 34, panel);
    text(425, 434, "按住 A 加速", game.boosting ? cyan_ui : white);
    rectangle(541, 445, 70, 5, track);
    const int charge = static_cast<int>(std::lround(70.0f * game.charge));
    if (charge > 0) {
        rectangle(541, 445, charge, 5, cyan_ui);
    }
}

void Hud::draw(const Game &game, double fps) const
{
    if (game.phase == Phase::Play) {
        mission(game);
    } else {
        menu(game);
    }

    rectangle(512, 15, 112, 35, panel);
    char rate[24] = "-- FPS";
    if (fps > 0) {
        std::snprintf(rate, sizeof(rate), "%.0f FPS", fps);
    }
    const int x = 568 - static_cast<int>(font_->text_width(rate, 1)) / 2;
    text(x, 18, rate, cyan_ui);
}

} // namespace lunar
