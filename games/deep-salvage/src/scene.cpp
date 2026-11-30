#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace salvage {
namespace {
using r36s::Color;
constexpr Color ink{0.025f, 0.065f, 0.10f, 1};
constexpr Color panel{0.035f, 0.105f, 0.145f, 0.97f};
constexpr Color white{0.88f, 0.96f, 0.95f, 1};
constexpr Color muted{0.43f, 0.65f, 0.69f, 1};
constexpr Color teal{0.29f, 0.88f, 0.77f, 1};
constexpr Color gold{1.0f, 0.76f, 0.30f, 1};
constexpr Color red{1.0f, 0.40f, 0.36f, 1};
constexpr float pi = 3.14159265f;
Color alpha(Color color, float opacity) { color.a = opacity; return color; }
Color blend(Color a, Color b, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
void box(r36s::Gfx &gfx, float x, float y, float w, float h, Color fill, Color border)
{
    gfx.rect(x, y, w, h, border);
    gfx.rect(x + 1, y + 1, w - 2, h - 2, fill);
}
void ellipse(r36s::Gfx &gfx, float x, float y, float rx, float ry, Color color)
{
    for (float row = -ry; row < ry; row += 2) {
        const float width = rx * std::sqrt(std::max(0.0f, 1 - (row + 1) * (row + 1) / (ry * ry)));
        gfx.rect(std::floor(x - width), std::floor(y + row), std::ceil(width * 2), 2, color);
    }
}
void ring(r36s::Gfx &gfx, float x, float y, float radius, Color color, int segments = 48)
{
    for (int index = 0; index < segments; ++index) {
        const float angle = static_cast<float>(index) * 2 * pi / segments;
        gfx.rect_rotated(x + std::cos(angle) * radius, y + std::sin(angle) * radius,
                         radius * 2 * pi / segments + 1, 1.5f, angle + pi / 2, color);
    }
}
float wave(float x, float t) { return std::sin(x * 0.019f + t * 0.3f) * 5 + std::sin(x * 0.041f) * 3; }
bool visible(float x, float y, float w = 0, float h = 0)
{
    return x + w > -90 && x < 730 && y + h > -80 && y < 560;
}

void sea_background(r36s::Gfx &gfx, Vec camera, float time, int site)
{
    const Color shallow{0.06f, 0.23f, 0.29f, 1};
    const Color deep{0.015f, 0.06f, 0.13f, 1};
    for (int row = 0; row < 480; row += 16) {
        const float depth = (static_cast<float>(row) + camera.y) / 1650;
        gfx.rect(0, static_cast<float>(row), 640, 16, blend(shallow, deep, depth + site * 0.10f));
    }
    // Broken shafts of light, with opacity fading naturally with depth.
    const float sunlight = std::clamp(1.0f - camera.y / 1250, 0.10f, 1.0f);
    for (int beam = 0; beam < 5; ++beam) {
        const float base = static_cast<float>(beam) * 177 - 120 - camera.x * 0.12f + std::sin(time * 0.15f) * 18;
        for (int slice = 0; slice < 10; ++slice) {
            const float y = static_cast<float>(slice) * 50;
            gfx.rect_rotated(base + y * 0.29f, y, 29 + y * 0.09f, 56, -0.27f,
                             {0.29f, 0.68f, 0.66f, sunlight * (0.045f - slice * 0.003f)});
        }
    }
    // Distant rock ridges use parallax and stepped edges to retain the pixel look.
    for (int layer = 0; layer < 2; ++layer) {
        const float factor = layer == 0 ? 0.16f : 0.34f;
        const Color tint = layer == 0 ? Color{0.035f, 0.15f, 0.20f, 0.7f} : Color{0.025f, 0.11f, 0.16f, 0.8f};
        for (int x = -20; x < 660; x += 12) {
            const float world = static_cast<float>(x) + camera.x * factor;
            const float top = 345 + layer * 40 - camera.y * factor +
                              std::sin(world * 0.008f + layer) * 55 + std::cos(world * 0.025f) * 15;
            gfx.rect(static_cast<float>(x), std::floor(top / 4) * 4, 12, 560, tint);
        }
    }
    for (int index = 0; index < 66; ++index) {
        const float speed = index % 3 == 0 ? 4.0f : 1.6f;
        float x = std::fmod(index * 127.3f - camera.x * 0.6f + time * speed + 10000, 680) - 20;
        float y = std::fmod(index * 71.9f - camera.y * 0.6f - time * speed * 0.7f + 10000, 500) - 10;
        const float shimmer = 0.15f + 0.12f * std::sin(time + index);
        gfx.rect(x, y, index % 5 == 0 ? 3 : 2, 2, {0.55f, 0.86f, 0.85f, shimmer});
    }
    // Small schools in the distance.
    for (int index = 0; index < 13; ++index) {
        const float x = std::fmod(index * 47.0f + time * 8 - camera.x * 0.3f + 10000, 740) - 50;
        const float y = 240 + std::sin(index * 2.4f) * 80 - camera.y * 0.15f;
        gfx.rect(x, y, 8, 3, {0.12f, 0.32f, 0.36f, 0.6f});
        gfx.rect_rotated(x - 2, y + 1, 4, 4, pi / 4, {0.12f, 0.32f, 0.36f, 0.6f});
    }
}

void coral(r36s::Gfx &gfx, float x, float y, float size, Color color, float time)
{
    const float sway = std::sin(time * 0.8f + x) * 2;
    gfx.rect(x, y - size, 4, size, color);
    gfx.rect_rotated(x - size * 0.20f + sway, y - size * 0.60f, 3, size * 0.58f, -0.62f, color);
    gfx.rect_rotated(x + size * 0.25f + sway, y - size * 0.66f, 3, size * 0.65f, 0.67f, color);
    gfx.rect(x - size * 0.35f + sway, y - size * 0.87f, 3, size * 0.32f, color);
    gfx.rect(x + size * 0.40f + sway, y - size * 0.96f, 3, size * 0.38f, color);
    gfx.rect(x - 3, y - size - 3, 10, 4, blend(color, white, 0.15f));
}
void rock(r36s::Gfx &gfx, const Obstacle &obstacle, Vec camera, float time)
{
    const float x = obstacle.x - camera.x;
    const float y = obstacle.y - camera.y;
    if (!visible(x, y, obstacle.w, obstacle.h)) return;
    if (obstacle.wreck) {
        gfx.rect(x, y, obstacle.w, obstacle.h, {0.16f, 0.24f, 0.26f, 1});
        gfx.rect(x, y, obstacle.w, 3, {0.36f, 0.43f, 0.39f, 1});
        gfx.rect(x, y + obstacle.h - 4, obstacle.w, 4, {0.065f, 0.13f, 0.16f, 1});
        for (float rivet = 8; rivet < obstacle.w; rivet += 28) gfx.rect(x + rivet, y + 7, 3, 3, muted);
        return;
    }
    gfx.rect(x, y, obstacle.w, obstacle.h, {0.075f, 0.21f, 0.24f, 1});
    gfx.rect(x + 10, y + 10, obstacle.w - 20, obstacle.h - 10, {0.045f, 0.15f, 0.19f, 1});
    gfx.rect(x, y, obstacle.w, 5, {0.17f, 0.35f, 0.33f, 1});
    for (float detail = 12; detail < obstacle.w - 10; detail += 33) {
        gfx.rect(x + detail, y + 15 + std::fmod(detail * 3, 25), 13, 3, {0.11f, 0.25f, 0.28f, 1});
    }
    coral(gfx, x + 24, y, 28, {0.76f, 0.36f, 0.36f, 1}, time);
    coral(gfx, x + obstacle.w - 35, y, 21, {0.32f, 0.65f, 0.58f, 1}, time);
}

void submarine(r36s::Gfx &gfx, float x, float y, float scale, float facing, float time, bool boost, bool damaged)
{
    const auto part = [&](float px, float py, float w, float h, Color color) {
        const float left = facing > 0 ? px : -px - w;
        gfx.rect(std::floor(x + left * scale), std::floor(y + py * scale), w * scale, h * scale, color);
    };
    const Color hull_color = damaged ? red : gold;
    part(-18, 9, 32, 6, {0.035f, 0.09f, 0.12f, 0.7f});
    part(-23, -9, 43, 18, {0.47f, 0.29f, 0.13f, 1});
    part(-18, -13, 32, 24, hull_color);
    part(14, -9, 9, 18, hull_color);
    part(23, -4, 4, 8, hull_color);
    part(-17, -12, 29, 4, {1.0f, 0.89f, 0.54f, 1});
    part(-17, 6, 31, 5, {0.77f, 0.49f, 0.19f, 1});
    part(-8, -18, 12, 6, {0.58f, 0.39f, 0.18f, 1});
    part(-3, -26, 4, 9, hull_color);
    part(-3, -28, 9, 4, hull_color);
    part(-25, -5, 6, 10, {0.26f, 0.32f, 0.30f, 1});
    part(-30, -9, 4, 18, {0.38f, 0.49f, 0.46f, 1});
    const float spin = std::sin(time * (boost ? 37 : 18));
    part(-32, -9 * spin, 7, std::abs(18 * spin) + 2, muted);
    part(4, -8, 15, 15, {0.025f, 0.14f, 0.18f, 1});
    part(7, -6, 10, 10, {0.28f, 0.76f, 0.83f, 1});
    part(8, -6, 6, 3, {0.70f, 0.96f, 0.97f, 1});
    part(-12, -5, 8, 8, {0.19f, 0.33f, 0.31f, 1});
    part(-10, -3, 4, 4, {0.35f, 0.75f, 0.70f, 1});
    part(20, 4, 5, 4, white);
    part(-15, 13, 5, 5, muted);
    part(10, 13, 5, 5, muted);
    part(-15, 18, 32, 3, muted);
    if (boost) {
        part(-45, -4, 14 + std::abs(spin) * 8, 8, alpha(teal, 0.7f));
        part(-38, -2, 9, 4, white);
    }
}
void loot_icon(r36s::Gfx &gfx, float x, float y, LootKind kind, float scale = 1)
{
    const auto part = [&](float px, float py, float w, float h, Color color) {
        gfx.rect(x + px * scale, y + py * scale, w * scale, h * scale, color);
    };
    if (kind == LootKind::Pearl) {
        part(-9, 3, 18, 5, {0.50f, 0.31f, 0.48f, 1});
        ellipse(gfx, x, y, 6 * scale, 6 * scale, {0.79f, 0.93f, 0.92f, 1});
        part(-3, -4, 4, 3, white);
    } else if (kind == LootKind::Scrap) {
        part(-9, -7, 18, 14, {0.32f, 0.52f, 0.55f, 1});
        part(-6, -4, 12, 8, {0.12f, 0.27f, 0.33f, 1});
        part(-3, -8, 4, 16, muted);
        part(-9, -2, 18, 4, muted);
    } else if (kind == LootKind::Crate) {
        part(-11, -9, 22, 18, {0.47f, 0.32f, 0.20f, 1});
        part(-9, -7, 18, 3, {0.71f, 0.50f, 0.28f, 1});
        part(-8, -9, 3, 18, gold);
        part(5, -9, 3, 18, gold);
        part(-3, -1, 6, 4, ink);
    } else if (kind == LootKind::Relic) {
        part(-10, -10, 20, 20, {0.45f, 0.30f, 0.10f, 1});
        part(-7, -13, 14, 26, gold);
        part(-12, -7, 24, 14, gold);
        part(-5, -5, 10, 10, {0.07f, 0.37f, 0.37f, 1});
        part(-2, -7, 4, 14, teal);
        part(-7, -2, 14, 4, teal);
        part(-4, -11, 6, 3, white);
    } else {
        part(-6, -12, 12, 22, teal);
        part(-3, -16, 6, 5, muted);
        part(-3, -7, 6, 12, ink);
        part(-5, -1, 10, 3, white);
        part(-1, -5, 3, 11, white);
    }
}

void draw_world(const Game &game, r36s::Gfx &gfx)
{
    const auto camera = game.camera;
    sea_background(gfx, camera, game.animation, game.site);
    const float surface = 94 - camera.y;
    if (surface > 0) {
        gfx.rect(0, 0, 640, surface, {0.05f, 0.15f, 0.20f, 1});
        for (int x = 0; x < 640; x += 12) gfx.rect(static_cast<float>(x), surface + wave(x + camera.x, game.animation), 12, 3, alpha(teal, 0.3f));
    }
    // Mothership and the lighted docking cable are the landmark for every return.
    const float dock_x = game.dock.x - camera.x;
    const float dock_y = game.dock.y - camera.y;
    if (visible(dock_x, dock_y)) {
        gfx.rect(dock_x - 78, dock_y - 62, 156, 19, {0.19f, 0.28f, 0.31f, 1});
        gfx.rect(dock_x - 63, dock_y - 43, 126, 9, {0.09f, 0.19f, 0.23f, 1});
        gfx.rect(dock_x - 32, dock_y - 92, 52, 30, muted);
        gfx.rect(dock_x - 24, dock_y - 85, 14, 10, gold);
        gfx.rect(dock_x - 5, dock_y - 85, 14, 10, gold);
        gfx.rect(dock_x + 27, dock_y - 108, 4, 47, muted);
        gfx.rect(dock_x + 27, dock_y - 108, 29, 4, muted);
        gfx.rect(dock_x + 52, dock_y - 106, 2, 72, muted);
        gfx.rect(dock_x + 51, dock_y - 34, 4, 34, alpha(teal, 0.8f));
        ring(gfx, dock_x, dock_y, 47, alpha(teal, 0.25f));
        gfx.text_centered(dock_x, dock_y + 53, 0.9f, teal, "母船 / A 靠港");
    }
    const float floor_y = sea_floor(game.site) - camera.y;
    for (int x = -12; x < 652; x += 12) {
        const float top = floor_y + std::floor(wave(x + camera.x, 0) / 3) * 3;
        if (top < 480) {
            gfx.rect(static_cast<float>(x), top, 12, 480 - top, {0.06f, 0.17f, 0.20f, 1});
            gfx.rect(static_cast<float>(x), top, 12, 4, {0.20f, 0.33f, 0.30f, 1});
        }
    }
    const float wreck_x = 990 - camera.x;
    const float wreck_y = sea_floor(game.site) - 255 - camera.y;
    if (visible(wreck_x, wreck_y, 360, 180)) {
        gfx.rect(wreck_x, wreck_y + 18, 360, 147, {0.025f, 0.08f, 0.11f, 0.75f});
        for (int index = 0; index < 7; ++index) {
            gfx.rect(wreck_x + index * 48 + 21, wreck_y + 22, 4, 126, {0.10f, 0.18f, 0.22f, 0.8f});
            gfx.rect(wreck_x + index * 48 + 24, wreck_y + 36, 22, 15, {0.07f, 0.21f, 0.25f, 1});
        }
        gfx.text(wreck_x + 22, wreck_y + 82, 0.9f, {0.22f, 0.35f, 0.35f, 1}, "NEREID / 07");
        coral(gfx, wreck_x + 50, wreck_y, 29, {0.29f, 0.60f, 0.53f, 1}, game.animation);
        coral(gfx, wreck_x + 270, wreck_y, 20, {0.70f, 0.36f, 0.39f, 1}, game.animation);
    }
    for (const auto &obstacle : game.obstacles) rock(gfx, obstacle, camera, game.animation);
    for (int index = 0; index < 20; ++index) {
        const float x = 90 + index * 89.0f - camera.x;
        const float y = sea_floor(game.site) - camera.y;
        if (visible(x, y, 0, 20)) coral(gfx, x, y, 19 + (index % 4) * 10.0f,
                                       index % 3 == 0 ? Color{0.70f, 0.34f, 0.39f, 1} : Color{0.21f, 0.53f, 0.47f, 1}, game.animation);
    }
    const auto current = current_at(game, game.ship);
    if (distance(current, {}) > 5) {
        for (int index = 0; index < 15; ++index) {
            const float x = std::fmod(index * 91.0f + game.animation * current.x + 10000, 630);
            const float y = 475 - camera.y + index * 17;
            gfx.rect(x, y, 17, 1, {0.30f, 0.62f, 0.68f, 0.23f});
        }
    }
    const Vec ship = game.ship - camera;
    // The lamp is drawn as widening, faint pixel strips rather than a fullscreen effect.
    for (int slice = 0; slice < 32; ++slice) {
        const float along = 27 + slice * 5.0f;
        const float radius = 5 + slice * 1.4f;
        gfx.rect(ship.x + (game.facing > 0 ? along : -along - 5), ship.y + 5 - radius,
                 5, radius * 2, {0.58f, 0.83f, 0.62f, 0.11f * (1 - slice / 32.0f)});
    }
    for (const auto &loot : game.loot) {
        if (!loot.available) continue;
        const Vec pos = loot.pos - camera;
        if (!visible(pos.x, pos.y)) continue;
        const float bob = std::sin(game.animation * 2 + loot.pos.x) * 2;
        if (loot.kind == LootKind::Relic || (game.sonar_time > 0 && distance(loot.pos, game.ship) < 600)) {
            ring(gfx, pos.x, pos.y, 24 + std::sin(game.animation * 3) * 2,
                  alpha(loot.kind == LootKind::Relic ? gold : teal, 0.35f), 24);
        }
        loot_icon(gfx, pos.x, pos.y + bob, loot.kind);
        const float sparkle = std::sin(game.animation * 2 + loot.pos.y);
        if (sparkle > 0.5f) {
            gfx.rect(pos.x + 12, pos.y - 17, 2, 8, alpha(white, sparkle));
            gfx.rect(pos.x + 9, pos.y - 14, 8, 2, alpha(white, sparkle));
        }
    }
    for (const auto &hazard : game.hazards) {
        const Vec pos = hazard.pos - camera;
        if (!visible(pos.x, pos.y)) continue;
        if (hazard.jelly) {
            ellipse(gfx, pos.x, pos.y - 3, 14, 10, {0.50f, 0.41f, 0.70f, 0.72f});
            gfx.rect(pos.x - 14, pos.y + 3, 28, 3, {0.75f, 0.65f, 0.86f, 0.9f});
            for (int tentacle = 0; tentacle < 4; ++tentacle) {
                const float sway = std::sin(game.animation * 3 + tentacle) * 4;
                gfx.rect_rotated(pos.x - 10 + tentacle * 7 + sway, pos.y + 14, 2, 18, sway * 0.06f,
                                 {0.67f, 0.46f, 0.76f, 0.65f});
            }
        } else {
            ellipse(gfx, pos.x, pos.y, 20, 9, {0.23f, 0.44f, 0.52f, 1});
            gfx.rect_rotated(pos.x - 23, pos.y, 13, 13, pi / 4, {0.20f, 0.39f, 0.45f, 1});
            gfx.rect_rotated(pos.x - 1, pos.y - 9, 9, 9, pi / 4, {0.27f, 0.51f, 0.55f, 1});
            gfx.rect(pos.x + 13, pos.y - 3, 3, 3, red);
        }
    }
    if (game.sonar_time > 0) ring(gfx, ship.x, ship.y, (2.4f - game.sonar_time) * 170 + 22,
                                 alpha(teal, game.sonar_time / 2.4f * 0.6f), 64);
    for (const auto &particle : game.particles) {
        const Vec pos = particle.pos - camera;
        if (particle.gold) gfx.rect(pos.x, pos.y, 3, 3, alpha(gold, particle.life / particle.initial_life));
        else box(gfx, pos.x, pos.y, 4, 4, alpha(ink, 0.1f), alpha(teal, particle.life / particle.initial_life * 0.65f));
    }
    const bool damaged = game.invulnerable > 0 && static_cast<int>(game.animation * 12) % 2 == 0;
    submarine(gfx, ship.x, ship.y, 1, game.facing, game.animation, game.boosting, damaged);
    if (const auto index = nearest_loot(game, 44); index && distance(game.ship, game.dock) >= 55) {
        const auto info = loot_info(game.loot[*index].kind, game.site);
        char message[120];
        std::snprintf(message, sizeof(message), "A %.*s", static_cast<int>(info.name.size()), info.name.data());
        const float width = gfx.text_width(0.9f, message) + 16;
        const float x = std::clamp(ship.x - width / 2, 8.0f, 632 - width);
        box(gfx, x, ship.y - 65, width, 28, panel, alpha(teal, 0.5f));
        gfx.text_centered(x + width / 2, ship.y - 61, 0.9f, white, message);
    }
}

void draw_radar(const Game &game, r36s::Gfx &gfx)
{
    constexpr float x = 504;
    constexpr float y = 83;
    constexpr float w = 120;
    constexpr float h = 108;
    box(gfx, x, y, w, h, alpha(ink, 0.86f), alpha(teal, 0.27f));
    for (int index = 1; index < 4; ++index) {
        gfx.rect(x + index * 30, y, 1, h, alpha(teal, 0.08f));
        gfx.rect(x, y + index * 27, w, 1, alpha(teal, 0.08f));
    }
    const auto map = [&](Vec pos) -> Vec {
        return {x + 6 + pos.x / world_width * (w - 12), y + 5 + pos.y / sea_floor(game.site) * (h - 10)};
    };
    for (const auto &obstacle : game.obstacles) {
        const Vec pos = map({obstacle.x, obstacle.y});
        gfx.rect(pos.x, pos.y, obstacle.w / world_width * (w - 12),
                 std::max(2.0f, obstacle.h / sea_floor(game.site) * (h - 10)), alpha(muted, 0.3f));
    }
    const Vec dock = map(game.dock);
    gfx.rect(dock.x - 3, dock.y - 2, 7, 4, white);
    if (game.sonar_time > 0) {
        for (const auto &loot : game.loot) {
            if (!loot.available) continue;
            const Vec pos = map(loot.pos);
            gfx.rect(pos.x, pos.y, loot.kind == LootKind::Relic ? 4 : 2, loot.kind == LootKind::Relic ? 4 : 2,
                     loot.kind == LootKind::Relic ? gold : teal);
        }
    }
    const Vec ship = map(game.ship);
    gfx.rect(ship.x - 2, ship.y - 2, 5, 5, gold);
    gfx.text(x + 7, y + h + 4, 0.75f, muted, game.sonar_cooldown > 0 ? "声呐冷却中" : "L1 声呐扫描");
}
void draw_hud(const Game &game, r36s::Gfx &gfx, const r36s::Clock &clock, bool autoplay)
{
    gfx.rect(0, 0, 640, 68, alpha(ink, 0.96f));
    gfx.rect(0, 67, 640, 1, alpha(teal, 0.22f));
    char line[120];
    gfx.text(16, 9, 0.9f, muted, "氧气");
    std::snprintf(line, sizeof(line), "%03d s", static_cast<int>(std::ceil(game.oxygen)));
    gfx.text_right(212, 6, 1.3f, game.low_oxygen ? red : white, line);
    gfx.rect(16, 38, 196, 7, {0.08f, 0.22f, 0.26f, 1});
    gfx.rect(16, 38, 196 * game.oxygen / oxygen_capacity(game.profile), 7, game.low_oxygen ? red : teal);
    gfx.text(236, 9, 0.9f, muted, "船体");
    std::snprintf(line, sizeof(line), "%d%%", static_cast<int>(game.hull));
    gfx.text_right(342, 9, 1, game.hull < 35 ? red : white, line);
    gfx.rect(236, 38, 106, 7, {0.08f, 0.22f, 0.26f, 1});
    gfx.rect(236, 38, 106 * game.hull / 100, 7, game.hull < 35 ? red : teal);
    gfx.text(366, 9, 0.9f, muted, "载重");
    std::snprintf(line, sizeof(line), "%d/%d", game.cargo_weight, cargo_capacity(game.profile));
    gfx.text_right(457, 9, 1, gold, line);
    gfx.rect(366, 38, 91, 7, {0.08f, 0.22f, 0.26f, 1});
    gfx.rect(366, 38, 91.0f * game.cargo_weight / cargo_capacity(game.profile), 7, gold);
    std::snprintf(line, sizeof(line), "+%d", cargo_value(game));
    gfx.text_right(624, 7, 1.4f, gold, line);
    std::snprintf(line, sizeof(line), "深度 %03d m", static_cast<int>(std::max(0.0f, game.ship.y - 100) / 4));
    gfx.text_right(624, 38, 0.8f, muted, line);
    gfx.text(16, 49, 0.65f, muted, site_name(game.site));
    draw_radar(game, gfx);
    // A continuous bearing back to the mothership, even while its sprite is offscreen.
    const Vec difference = game.dock - game.ship;
    const float angle = std::atan2(difference.y, difference.x);
    const float center_x = 38;
    const float center_y = 99;
    ring(gfx, center_x, center_y, 17, alpha(teal, 0.35f), 24);
    gfx.rect_rotated(center_x, center_y, 23, 3, angle, teal);
    gfx.rect_rotated(center_x + std::cos(angle) * 9, center_y + std::sin(angle) * 9, 7, 7, angle + pi / 4, teal);
    std::snprintf(line, sizeof(line), "母船 %d m", static_cast<int>(distance(game.ship, game.dock) / 4));
    gfx.text(64, 83, 0.8f, white, line);
    std::snprintf(line, sizeof(line), "返航建议 %d s", static_cast<int>(std::ceil(return_seconds(game))));
    gfx.text(64, 105, 0.7f, game.return_recommended ? gold : muted, line);
    if (game.notice_time > 0) {
        const float width = std::min(604.0f, gfx.text_width(0.9f, game.notice) + 28);
        box(gfx, 320 - width / 2, 394, width, 30, alpha(ink, 0.94f),
            alpha(game.low_oxygen ? red : teal, 0.4f));
        gfx.text_centered(320, 399, 0.9f, game.low_oxygen ? red : white, game.notice);
    }
    gfx.rect(0, 438, 640, 42, alpha(ink, 0.95f));
    gfx.rect(0, 438, 640, 1, alpha(teal, 0.2f));
    gfx.text(16, 448, 0.78f, muted, "A 打捞   B 抛货   L1 声呐   R1 加速   Start 暂停");
    if (autoplay) gfx.text_right(620, 451, 0.72f, teal, "AUTO");
    else {
        std::snprintf(line, sizeof(line), "%.0f", clock.fps());
        gfx.text_right(624, 451, 0.7f, muted, line);
    }
}

void heading(r36s::Gfx &gfx, std::string_view title, std::string_view subtitle)
{
    gfx.text(28, 17, 1.5f, white, title);
    gfx.text_right(612, 30, 0.8f, muted, subtitle);
    gfx.rect(28, 61, 584, 1, alpha(teal, 0.25f));
}
void menu_button(r36s::Gfx &gfx, float x, float y, float w, std::string_view label, bool selected)
{
    box(gfx, x, y, w, 40, selected ? Color{0.07f, 0.24f, 0.27f, 0.97f} : panel,
        selected ? teal : Color{0.12f, 0.25f, 0.28f, 1});
    if (selected) gfx.rect(x, y, 4, 40, gold);
    gfx.text(x + 18, y + 8, 1.05f, selected ? white : muted, label);
    if (selected) gfx.text_right(x + w - 15, y + 10, 0.9f, gold, ">");
}
void draw_title(const Game &game, r36s::Gfx &gfx)
{
    sea_background(gfx, {90, 190}, game.animation, 0);
    gfx.rect(0, 0, 640, 480, {0.02f, 0.055f, 0.09f, 0.18f});
    gfx.text(36, 42, 2.55f, white, "深海打捞");
    gfx.text(39, 105, 0.98f, teal, "D E E P   S A L V A G E");
    gfx.rect(38, 139, 64, 3, gold);
    menu_button(gfx, 36, 168, 252, game.profile.dives > 0 ? "继续航程" : "开始航程", game.selection == 0);
    menu_button(gfx, 36, 220, 252, "潜航指南", game.selection == 1);
    menu_button(gfx, 36, 272, 252, "退出游戏", game.selection == 2);
    ring(gfx, 466, 245, 88 + std::sin(game.animation) * 3, alpha(teal, 0.16f), 56);
    ring(gfx, 466, 245, 110, alpha(teal, 0.07f), 56);
    for (int index = 0; index < 8; ++index) {
        const float x = 523 + index * 11.0f;
        gfx.rect(x, 245 - index * 3.5f, 11, 18 + index * 7.0f, {0.66f, 0.82f, 0.55f, 0.055f});
    }
    submarine(gfx, 463, 245 + std::sin(game.animation * 1.3f) * 5, 2.1f, 1, game.animation, false, false);
    loot_icon(gfx, 507, 352, LootKind::Relic, 1.2f);
    coral(gfx, 396, 388, 35, {0.68f, 0.33f, 0.39f, 1}, game.animation);
    coral(gfx, 562, 402, 49, {0.28f, 0.58f, 0.50f, 1}, game.animation);
    gfx.text(36, 360, 1, gold, "再捞一件，还是现在返航？");
    gfx.text(36, 391, 0.85f, muted, "寻找三件遗物，重建失落的航线。");
    gfx.rect(36, 432, 568, 1, alpha(teal, 0.2f));
    gfx.text(36, 444, 0.8f, muted, "方向键 / 左摇杆 选择    A 确认    Start + Select 退出");
}
void draw_harbor(const Game &game, r36s::Gfx &gfx)
{
    sea_background(gfx, {0, 0}, game.animation, 0);
    gfx.rect(0, 0, 640, 480, alpha(ink, 0.48f));
    heading(gfx, "母船整备", "NEREID / SALVAGE STATION");
    char text[160];
    std::snprintf(text, sizeof(text), "资金  %d", game.profile.credits);
    gfx.text(28, 77, 1.15f, gold, text);
    const std::array<std::string_view, 6> labels{"出航打捞", "海域", "氧气舱", "货舱", "推进器", "返回标题"};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float y = 115 + index * 45.0f;
        const bool selected = game.selection == static_cast<int>(index);
        menu_button(gfx, 28, y, 350, labels[index], selected);
        if (index == 1) gfx.text_right(347, y + 10, 0.95f, teal, site_name(game.site));
        if (index >= 2 && index <= 4) {
            const auto upgrade = static_cast<Upgrade>(index - 2);
            const int cost = upgrade_cost(game.profile, upgrade);
            const int level = index == 2 ? game.profile.oxygen_level : index == 3 ? game.profile.cargo_level : game.profile.engine_level;
            if (cost == 0) std::snprintf(text, sizeof(text), "Lv.%d  已升满", level);
            else std::snprintf(text, sizeof(text), "Lv.%d   %d", level, cost);
            gfx.text_right(347, y + 10, 0.9f, cost <= game.profile.credits ? gold : muted, text);
        }
    }
    box(gfx, 398, 77, 214, 303, panel, alpha(teal, 0.25f));
    gfx.text_centered(505, 93, 0.85f, teal, "潜艇 / LITTLE LANTERN");
    submarine(gfx, 505, 163 + std::sin(game.animation) * 3, 1.4f, 1, game.animation, false, false);
    std::snprintf(text, sizeof(text), "氧气  %d 秒", static_cast<int>(oxygen_capacity(game.profile)));
    gfx.text(415, 207, 0.9f, white, text);
    std::snprintf(text, sizeof(text), "载重  %d 单位", cargo_capacity(game.profile));
    gfx.text(415, 236, 0.9f, white, text);
    std::snprintf(text, sizeof(text), "航速  %d", static_cast<int>(cruise_speed(game.profile, 0)));
    gfx.text(415, 265, 0.9f, white, text);
    gfx.rect(414, 298, 182, 1, alpha(teal, 0.2f));
    gfx.text(415, 311, 0.85f, muted, "本次目标");
    gfx.text(415, 338, 1, gold, relic_name(game.site));
    for (int site = 0; site < 3; ++site) {
        const float x = 28 + site * 198.0f;
        const bool recovered = game.profile.relics & (1 << site);
        box(gfx, x, 397, 188, 36, panel, alpha(recovered ? gold : muted, 0.4f));
        gfx.text(x + 11, 405, 0.8f, recovered ? gold : muted, relic_name(site));
        gfx.text_right(x + 177, 405, 0.8f, recovered ? teal : muted, recovered ? "已回收" : "待寻");
    }
    if (game.notice_time > 0) gfx.text_centered(320, 445, 0.8f, gold, game.notice);
    else gfx.text(28, 446, 0.8f, muted, "A 确认 / 升级    海域行用左右切换    B 返回");
}
void draw_help(const Game &game, r36s::Gfx &gfx)
{
    sea_background(gfx, {140, 250}, game.animation, 0);
    gfx.rect(0, 0, 640, 480, alpha(ink, 0.68f));
    heading(gfx, "潜航指南", "FIELD MANUAL / 01");
    const std::array<std::string_view, 8> lines{
        "方向键 / 左摇杆    驾驶潜艇",
        "A / Z / Space       靠近宝物打捞，母船附近靠港",
        "B / X               抛出最后一件货物，减重返航",
        "L1 / Q              声呐标记宝物，消耗 2 秒氧气",
        "R1 / E              按住加速，额外消耗氧气",
        "Start / Enter       暂停；暂停后可查看指南",
        "回收遗物解锁海域。靠港出售货物，购买永久升级。",
        "氧气耗尽或船体损坏会丢失本趟货物，升级仍保留。"};
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (index == 6) gfx.rect(28, 306, 584, 1, alpha(teal, 0.2f));
        const float y = index < 6 ? 84 + index * 35.0f : 324 + (index - 6) * 36.0f;
        gfx.text(30, y, 0.96f, index < 6 ? white : gold, lines[index]);
    }
    gfx.text(30, 407, 0.85f, muted, "雷达左上标记母船；返航时间是建议，绕路需要留余量。");
    gfx.text_centered(320, 447, 0.95f, teal, "A / B 返回    Start + Select 或 Esc 退出");
}
void draw_pause(const Game &game, r36s::Gfx &gfx)
{
    gfx.rect(0, 0, 640, 480, alpha(ink, 0.78f));
    box(gfx, 138, 102, 364, 287, panel, alpha(teal, 0.45f));
    gfx.text_centered(320, 125, 1.7f, white, game.abandon_confirm ? "放弃本次潜航？" : "潜航暂停");
    if (game.abandon_confirm) {
        gfx.text_centered(320, 205, 1, gold, "本趟货物将全部丢失");
        gfx.text_centered(320, 248, 0.9f, muted, "资金与已购买升级保留");
        gfx.text_centered(320, 321, 1, teal, "A 确认放弃    B 继续潜航");
    } else {
        const std::array<std::string_view, 3> labels{"继续潜航", "潜航指南", "放弃潜航并返港"};
        for (std::size_t index = 0; index < labels.size(); ++index) menu_button(gfx, 166, 188 + index * 53.0f,
                                                                               308, labels[index], game.selection == static_cast<int>(index));
        gfx.text_centered(320, 405, 0.9f, muted, "Start / B 继续    A 确认");
    }
}
void draw_result(const Game &game, r36s::Gfx &gfx)
{
    sea_background(gfx, {100, 140}, game.animation, 0);
    gfx.rect(0, 0, 640, 480, alpha(ink, 0.68f));
    const bool success = game.end_reason == EndReason::Docked;
    const bool won = game.profile.relics == 7 && game.new_relics;
    heading(gfx, won ? "航线重建完成" : success ? "平安返航" : "救援船已接回你", "DIVE REPORT");
    box(gfx, 28, 85, 584, 315, panel, alpha(success ? teal : red, 0.35f));
    if (success) {
        gfx.text(52, 111, 0.95f, muted, "本次打捞收益");
        char text[100];
        std::snprintf(text, sizeof(text), "+%d", game.haul);
        gfx.text(48, 146, 2.8f, gold, text);
        std::snprintf(text, sizeof(text), "出售 %d 件    最深 %d m    航时 %d s", game.sold_items, game.deepest,
                      static_cast<int>(game.elapsed));
        gfx.text(52, 227, 0.92f, white, text);
        std::snprintf(text, sizeof(text), "总资金 %d    单趟纪录 %d", game.profile.credits, game.profile.best_haul);
        gfx.text(52, 264, 0.92f, muted, text);
        if (game.new_relics) {
            loot_icon(gfx, 516, 160, LootKind::Relic, 2.2f);
            gfx.text(52, 318, 1.15f, teal, relic_name(game.site));
            gfx.text(52, 356, 0.88f, gold, won ? "三件遗物已回收！你可以继续自由打捞。" : "遗物已回收，下一片海域已解锁。");
        } else gfx.text(52, 333, 0.9f, teal, "把收益投入装备，下次可以潜得更远。");
    } else {
        const auto reason = game.end_reason == EndReason::Oxygen ? "氧气耗尽" :
                            game.end_reason == EndReason::Hull ? "船体损坏" : "已放弃潜航";
        gfx.text_centered(320, 132, 1.9f, red, reason);
        gfx.text_centered(320, 205, 1.1f, white, "本趟货物丢失，未获得收益");
        gfx.text_centered(320, 257, 0.95f, muted, "已购买的装备与资金保留");
        gfx.text_centered(320, 319, 0.95f, gold, "下次早点返航，或按 B 抛货减轻载重。");
    }
    gfx.text_centered(320, 436, 1, teal, "A 返回母船整备");
}
} // namespace

void scene_render(const Game &game, r36s::Gfx &gfx, const r36s::Clock &clock, bool autoplay)
{
    gfx.begin();
    gfx.clear(ink);
    switch (game.state) {
    case State::Title: draw_title(game, gfx); break;
    case State::Harbor: draw_harbor(game, gfx); break;
    case State::Help: draw_help(game, gfx); break;
    case State::Result: draw_result(game, gfx); break;
    case State::Dive:
    case State::Pause:
        draw_world(game, gfx);
        draw_hud(game, gfx, clock, autoplay);
        if (game.state == State::Pause) draw_pause(game, gfx);
        break;
    }
    gfx.end();
}
} // namespace salvage
