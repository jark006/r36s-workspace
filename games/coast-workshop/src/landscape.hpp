#pragma once

#include "game.hpp"

namespace workshop {

constexpr r36s::Color color(std::uint32_t rgb, float alpha = 1)
{
    return {((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, alpha};
}

Point camera(const Game &game);
void landscape(const Game &game, r36s::Gfx &gfx);
void van(r36s::Gfx &gfx, Point point, Dir facing, float scale = 1);
void title_landscape(r36s::Gfx &gfx, float age);

} // namespace workshop
