#ifndef R36S_STAR_RIFT_SCENE_H
#define R36S_STAR_RIFT_SCENE_H

#include "game.hpp"

struct SceneImpl;

class Scene {
public:
    Scene();
    ~Scene();
    Scene(const Scene &) = delete;
    Scene &operator=(const Scene &) = delete;

    bool init(const r36s::Display &display, int scale);
    /* Draws the 3D scene followed by the 2D HUD into the current back buffer. */
    void render(const Game &game, r36s::Gfx &gfx, const r36s::Clock &clock, float delta);

private:
    std::unique_ptr<SceneImpl> impl_;
};

#endif
