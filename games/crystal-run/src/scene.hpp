#ifndef CRYSTAL_RUN_SCENE_H
#define CRYSTAL_RUN_SCENE_H

#include "game.hpp"

void scene_render(const Game &game, r36s::Gfx &gfx, const r36s::Clock &clock,
                  bool autoplay);

#endif
