#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace scrap {
namespace {

using r36s::Color;
using r36s::Gfx;
using r36s::GameScreen;

constexpr Color ink{0.04f, 0.058f, 0.064f, 1};
constexpr Color deck{0.084f, 0.115f, 0.126f, 1};
constexpr Color panel{0.073f, 0.101f, 0.113f, 1};
constexpr Color steel{0.17f, 0.238f, 0.252f, 1};
constexpr Color text{0.91f, 0.95f, 0.93f, 1};
constexpr Color muted{0.63f, 0.72f, 0.71f, 1};
constexpr Color mint{0.34f, 0.94f, 0.79f, 1};
constexpr Color gold{1.0f, 0.75f, 0.34f, 1};
constexpr Color orange{0.98f, 0.44f, 0.23f, 1};
constexpr Color red{1.0f, 0.29f, 0.33f, 1};
constexpr Color bone{0.91f, 0.81f, 0.58f, 1};

Color alpha(Color color, float opacity)
{
    color.a = opacity;
    return color;
}

Vec polar(float angle, float radius)
{
    return {std::cos(angle) * radius, std::sin(angle) * radius};
}

void tile(Gfx &gfx, Vec p, float w, float h, float angle, Color color)
{
    gfx.rect_rotated(p.x, p.y, w, h, angle, color);
}

void line(Gfx &gfx, Vec a, Vec b, float thickness, Color color)
{
    const Vec d = b - a;
    tile(gfx, a + d * 0.5f, std::sqrt(length_sq(d)) + 0.5f, thickness,
         std::atan2(d.y, d.x), color);
}

void ring(Gfx &gfx, Vec p, float radius, float thickness, Color color,
          int segments, float phase = 0, float arc = 1)
{
    const float angle_step = tau / segments;
    for (int i = 0; i < segments; ++i) {
        const float angle = phase + i * angle_step;
        line(gfx, p + polar(angle, radius),
             p + polar(angle + angle_step * arc, radius), thickness, color);
    }
}

void chevrons(Gfx &gfx, float x, float y, int count, Color color)
{
    for (int i = 0; i < count; ++i) {
        tile(gfx, {x + i * 9, y}, 4, 12, -0.56f, color);
    }
}

void bar(Gfx &gfx, float x, float y, float w, float h, float fraction, Color color)
{
    gfx.rect(x, y, w, h, ink);
    gfx.rect(x, y, w * std::clamp(fraction, 0.0f, 1.0f), h, color);
}

void floor(Gfx &gfx)
{
    gfx.rect(14, 65, 612, 369, deck);
    gfx.rect(23, 74, 594, 350, steel);
    gfx.rect(25, 76, 590, 346, deck);
    for (int row = 0; row < 6; ++row) {
        for (int col = 0; col < 10; ++col) {
            const float x = 26 + 59 * col;
            const float y = 77 + 57 * row;
            const float shade = 0.075f + ((row * 11 + col * 13 + row * col) % 5) * 0.005f;
            gfx.rect(x, y, 58, 56, {shade, shade + 0.027f, shade + 0.039f, 1});
            gfx.rect(x + 3, y + 3, 2, 2, alpha(muted, 0.14f));
        }
    }
    const Color faded = alpha(muted, 0.13f);
    ring(gfx, center, 72, 1.5f, faded, 32);
    for (int i = 0; i < 8; ++i) {
        const float a = i * tau / 8;
        line(gfx, center + polar(a, 75), center + polar(a, 86), 2, faded);
    }
    for (const float x : {30.0f, 546.0f}) {
        chevrons(gfx, x + 4, 69, 8, alpha(gold, 0.63f));
        chevrons(gfx, x + 4, 429, 8, alpha(gold, 0.63f));
    }
    for (const float x : {29.0f, 592.0f}) {
        for (int i = 0; i < 4; ++i) {
            const float y = 108 + i * 89.0f;
            gfx.rect(x, y, 18, 3, faded);
            gfx.rect(x, y + 4, 12, 1, faded);
        }
    }
}

void draw_cart(Gfx &gfx, Vec center_point, float angle, float size, float opacity)
{
    const Vec axes = polar(angle, 1);
    const auto shape = [&](float x, float y, float w, float h, Color color) {
        const Vec p = center_point + Vec{axes.x * x - axes.y * y, axes.y * x + axes.x * y} * size;
        tile(gfx, p, w * size, h * size, angle, alpha(color, opacity));
    };
    shape(-2, 3, 29, 27, ink);
    for (const float side : {-10.0f, 10.0f}) {
        shape(-1, side, 25, 6, steel);
        for (int tooth = -8; tooth <= 8; tooth += 4) {
            shape(static_cast<float>(tooth), side, 1.5f, 5, muted);
        }
        shape(11, side * 0.71f, 7, 3, gold);
    }
    shape(-1, 0, 24, 16, mint);
    shape(-3, 0, 13, 11, steel);
    shape(3, 0, 5, 13, ink);
    shape(-5, 0, 6, 7, mint);
    shape(8, 0, 3, 5, text);
}

void draw_blade(Gfx &gfx, Vec p, float a, float size)
{
    tile(gfx, p + Vec{1, 2} * size, 16 * size, 10 * size, a, ink);
    tile(gfx, p, 15 * size, 8 * size, a, gold);
    tile(gfx, p + polar(a, -3 * size), 7 * size, 6 * size, a, bone);
    tile(gfx, p + polar(a, 4 * size), 2.5f * size, 3 * size, a, steel);
    tile(gfx, p + polar(a + 1.57f, 2.5f * size), 13 * size, size, a, text);
}

void draw_salvage(Gfx &gfx, const Game &game)
{
    for (const auto &piece : game.salvage) {
        const float turn = (game.elapsed * 1.4f + piece.p.x * 0.11f);
        const float size = 5.0f + std::min(piece.value, 4) * 1.2f;
        tile(gfx, piece.p, size * 2.2f, size * 2.2f, 0.78f, alpha(gold, 0.12f));
        tile(gfx, piece.p, size, size, turn, gold);
        tile(gfx, piece.p, size * 0.40f, size * 0.40f, turn, ink);
    }
}

void draw_enemy(Gfx &gfx, const Enemy &enemy)
{
    const auto &spec = enemy_specs[index(enemy.type)];
    const Vec p = enemy.p;
    const float r = spec.radius;
    const Color signal = enemy.type == EnemyType::Ram ? orange : red;
    if (enemy.entry > 0) {
        const float expansion = 1.12f + enemy.entry * 0.38f;
        ring(gfx, p, r * expansion, 1.7f, alpha(signal, 0.78f), 12, enemy.entry, 0.55f);
        tile(gfx, p, 5, 5, 0.78f, alpha(signal, 0.86f));
        return;
    }
    const float angle = std::atan2(enemy.direction.y, enemy.direction.x);
    const Color paint = enemy.flash > 0 ? text : bone;
    const auto part = [&](float x, float y, float w, float h, Color color) {
        const Vec direction = enemy.direction;
        const Vec local{direction.x * x - direction.y * y, direction.y * x + direction.x * y};
        tile(gfx, p + local, w, h, angle, color);
    };
    if (enemy.windup > 0) {
        if (enemy.type == EnemyType::Boss && enemy.alternate) {
            ring(gfx, p, r + 17, 2, alpha(signal, 0.70f), 20, -enemy.windup, 0.48f);
        } else {
            for (int i = 0; i < 5; ++i) {
                const Vec start = p + enemy.charge * (r + 4 + i * 19);
                line(gfx, start, start + enemy.charge * 10, 2, alpha(signal, 0.70f));
            }
        }
        ring(gfx, p, r + 6 + enemy.windup * 7, 1.5f, alpha(signal, 0.86f), 14, enemy.windup, 0.61f);
    }
    tile(gfx, p + Vec{1, 4}, r * 1.95f, r * 1.8f, angle, ink);
    switch (enemy.type) {
    case EnemyType::Drone:
        part(-1, -8, 13, 4, steel);
        part(-1, 8, 13, 4, steel);
        part(-1, 0, 15, 14, paint);
        part(2, 0, 5, 8, ink);
        part(4, 0, 3, 5, signal);
        break;
    case EnemyType::Ram:
        part(-1, 0, 23, 18, paint);
        part(-1, -8, 23, 5, steel);
        part(-1, 8, 23, 5, steel);
        part(7, 0, 9, 13, enemy.rush > 0 ? text : orange);
        part(10, 0, 3, 7, ink);
        break;
    case EnemyType::Sentry:
        tile(gfx, p, 21, 21, angle + 0.78f, paint);
        part(1, 0, 15, 13, steel);
        part(12, 0, 13, 6, ink);
        part(14, 0, 5, 4, signal);
        break;
    case EnemyType::Boss:
        part(-4, -21, 39, 12, steel);
        part(-4, 21, 39, 12, steel);
        for (const float side : {-20.0f, 20.0f}) {
            for (int i = -19; i <= 15; i += 6) {
                part(static_cast<float>(i), side, 3, 10, paint);
            }
        }
        part(-3, 0, 43, 35, paint);
        part(-7, 0, 27, 24, steel);
        part(17, 0, 19, 17, ink);
        part(25, 0, 7, 12, signal);
        tile(gfx, p, 20, 20, 0.78f, ink);
        tile(gfx, p, 12, 12, 0.78f, enemy.health <= boss_health / 2 ? red : orange);
        part(-13, -12, 6, 3, gold);
        part(-13, 12, 6, 3, gold);
        break;
    }
}

void draw_fight(const Game &game, Gfx &gfx)
{
    const float shake = game.shake * 14;
    if (shake > 0) {
        const Vec shift = polar(game.elapsed * 123, shake);
        gfx.set_offset(shift.x, shift.y);
    }
    draw_salvage(gfx, game);
    const bool ready = game.pulse_cooldown <= 0;
    const auto count = blade_count(game);
    ring(gfx, game.player, 37, 1.4f, alpha(mint, ready ? 0.45f : 0.28f), 24, game.angle, 0.73f);
    if (count > 4) {
        ring(gfx, game.player, 54, 1, alpha(gold, 0.29f), 28, -game.angle, 0.52f);
    }
    for (const auto &enemy : game.enemies) {
        draw_enemy(gfx, enemy);
    }
    for (const auto &bolt : game.bolts) {
        const float a = std::atan2(bolt.velocity.y, bolt.velocity.x);
        tile(gfx, bolt.p, 16, 8, a, alpha(red, 0.31f));
        tile(gfx, bolt.p, 10, 4, a, red);
        tile(gfx, bolt.p + polar(a, 2), 4, 2, a, text);
    }
    if (game.pulse_effect > 0) {
        const float time = 1 - game.pulse_effect / pulse_duration;
        const float radius = 10 + (pulse_radius(game) - 10) * (1 - std::pow(1 - time, 3.2f));
        ring(gfx, game.pulse_origin, radius, 3.0f - time, alpha(mint, 0.78f * (1 - time)), 40);
        ring(gfx, game.pulse_origin, radius * 0.82f, 2, alpha(mint, 0.41f * (1 - time)),
             28, time * 0.6f, 0.68f);
    }
    for (int i = 0; i < count; ++i) {
        const Vec piece = blade_offset(i, game.angle);
        draw_blade(gfx, game.player + piece, std::atan2(piece.y, piece.x) + 0.9f, 1);
    }
    const float facing = std::atan2(game.facing.y, game.facing.x);
    const bool flicker = game.invulnerable > 0 && static_cast<int>(game.invulnerable * 20) % 2 == 0;
    draw_cart(gfx, game.player, facing, 1, flicker ? 0.58f : 1.0f);
    for (const auto &spark : game.sparks) {
        const float intensity = std::min(1.0f, spark.life / 0.30f);
        const float a = std::atan2(spark.velocity.y, spark.velocity.x);
        tile(gfx, spark.p, 3 + 5 * intensity, 1.7f, a, alpha(spark.blue ? mint : gold, intensity));
    }
    if (shake > 0) {
        gfx.set_offset(0, 0);
    }
}

void draw_hud(const Game &game, Gfx &gfx, const r36s::Clock &clock, bool autoplay)
{
    gfx.rect(0, 0, width, 63, ink);
    gfx.rect(0, 437, width, 43, ink);
    gfx.rect(16, 61, 608, 1, steel);
    gfx.rect(16, 437, 608, 1, steel);
    char label[96];
    gfx.text(18, 7, 1.0f, muted, "车体耐久");
    for (int i = 0; i < game.max_hull; ++i) {
        gfx.rect(19 + i * 17, 38, 13, 10, i < game.hull ? mint : steel);
    }
    const int time = static_cast<int>(game.elapsed);
    std::snprintf(label, sizeof(label), "%02d:%02d", time / 60, time % 60);
    gfx.text_centered(320, -1, 1.85f, text, label);
    const auto boss = std::ranges::find(game.enemies, EnemyType::Boss, &Enemy::type);
    if (boss != game.enemies.end()) {
        gfx.text(387, 9, 0.84f, red, "废场督工");
        bar(gfx, 239, 45, 162, 6, static_cast<float>(boss->health) / boss_health, red);
    } else {
        for (int i = 0; i < 5; ++i) {
            gfx.rect(274 + i * 19, 47, 16, 3, i < game.wave ? gold : steel);
        }
    }

    const bool ready = game.pulse_cooldown <= 0;
    if (ready) {
        gfx.text_right(622, 7, 1, mint, "A 磁暴就绪");
    } else {
        std::snprintf(label, sizeof(label), "A 磁暴 %.1f 秒", game.pulse_cooldown);
        gfx.text_right(622, 7, 1, muted, label);
    }
    gfx.rect(476, 39, 146, 9, steel);
    gfx.rect(476, 39, 146 * std::clamp(1 - game.pulse_cooldown / pulse_period(game), 0.0f, 1.0f),
             9, ready ? mint : alpha(mint, 0.60f));

    std::snprintf(label, sizeof(label), "等级 %d", game.level);
    gfx.text(18, 440, 1, mint, label);
    gfx.rect(89, 450, 124, 10, steel);
    gfx.rect(89, 450, 124.0f * std::min(1.0f, static_cast<float>(game.credit) / next_level(game)),
             10, mint);
    std::snprintf(label, sizeof(label), "废铁 %d   刀片 %d", game.scrap, blade_count(game));
    gfx.text_centered(329, 440, 1, gold, label);
    if (autoplay) {
        gfx.text_right(551, 441, 0.86f, muted, "自动演示");
    } else {
        std::snprintf(label, sizeof(label), "得分 %d", game.score);
        gfx.text_right(551, 440, 1, muted, label);
    }
    std::snprintf(label, sizeof(label), "%.0f FPS", clock.fps());
    gfx.text_right(622, 443, 0.82f, muted, label);

    if (game.notice > 0 && game.wave > 0) {
        constexpr std::array names{"拾荒机来袭", "冲撞机入场", "炮台机入场", "围堵加剧", "废场督工"};
        const float visibility = std::min(1.0f, game.notice * 1.8f);
        gfx.rect(220, 82, 200, 32, alpha(ink, 0.89f * visibility));
        gfx.rect(220, 82, 3, 32, alpha(gold, visibility));
        gfx.text_centered(320, 84, 1, alpha(gold, visibility), names[game.wave - 1]);
    }
}

void draw_choices(const Game &game, Gfx &gfx)
{
    gfx.rect(0, 0, width, height, alpha(ink, 0.76f));
    gfx.rect(104, 63, 432, 348, panel);
    gfx.rect(104, 63, 432, 3, mint);
    gfx.text_centered(320, 76, 1.85f, text, "磁车改装");
    for (int i = 0; i < game.choice_count; ++i) {
        const auto choice = game.choices[i];
        const auto &info = upgrades[index(choice)];
        const bool selected = game.selected == i;
        const float y = 136.0f + i * 76;
        gfx.rect(126, y, 388, 65, selected ? Color{0.12f, 0.23f, 0.23f, 1} : ink);
        gfx.rect(126, y, 3, 65, selected ? mint : steel);
        gfx.text(144, y + 4, 1.18f, selected ? mint : text, info.name);
        gfx.text(144, y + 31, 1, muted, info.description);
        if (info.limit > 0) {
            for (int rank = 0; rank < info.limit; ++rank) {
                const bool applied = game.ranks[index(choice)] > rank;
                const bool next = game.ranks[index(choice)] == rank;
                gfx.rect(497 - (info.limit - rank) * 10, y + 15, 6, 6,
                         applied ? mint : next ? gold : steel);
            }
        }
    }
    gfx.text_centered(320, 377, 1, muted, "上下选择    A 确认");
}

void draw_title(const Game &game, Gfx &gfx)
{
    gfx.rect(16, 43, 608, 383, panel);
    gfx.rect(16, 43, 608, 3, steel);
    constexpr Vec hero{455, 232};
    for (int i = 0; i < 13; ++i) {
        const float y = 79 + i * 25.0f;
        line(gfx, {298, y}, {607, y}, 1, alpha(steel, 0.48f));
    }
    for (int i = 0; i < 13; ++i) {
        const float x = 305 + i * 25.0f;
        line(gfx, {x, 76}, {x, 384}, 1, alpha(steel, 0.48f));
    }
    ring(gfx, hero, 130, 1, alpha(mint, 0.28f), 40);
    ring(gfx, hero, 113, 2, alpha(mint, 0.55f), 36, 0.15f, 0.75f);
    ring(gfx, hero, 78, 2, alpha(gold, 0.39f), 34, -0.35f, 0.54f);
    for (int i = 0; i < 8; ++i) {
        const Vec offset = blade_offset(i, 0.26f) * 2.08f;
        const float angle = std::atan2(offset.y, offset.x);
        draw_blade(gfx, hero + offset, angle + 0.88f, 1.65f);
        line(gfx, hero + polar(angle, 125), hero + polar(angle, 134), 2, alpha(mint, 0.57f));
    }
    draw_cart(gfx, hero, -0.70f, 2.95f, 1);

    chevrons(gfx, 43, 72, 12, gold);
    gfx.text(40, 84, 2.75f, text, "废铁磁暴");
    gfx.text(45, 148, 1.05f, muted, "收废铁，改磁车，击溃督工。");
    constexpr std::array entries{"开始游戏", "操作说明", "退出游戏"};
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const float y = 205 + static_cast<float>(i) * 48;
        const bool selected = i == game.menu.selected();
        gfx.rect(44, y, 218, 37, selected ? Color{0.13f, 0.26f, 0.26f, 1} : ink);
        gfx.rect(44, y, 4, 37, selected ? mint : steel);
        gfx.text(61, y + 4, 1.16f, selected ? mint : muted, entries[i]);
        if (selected) {
            gfx.text_right(248, y + 5, 1, mint, "A");
        }
    }
    char label[48];
    std::snprintf(label, sizeof(label), "最高分 %d", game.best);
    gfx.text(45, 368, 1, gold, label);
    gfx.text(45, 438, 0.95f, muted, "上下选择    A 确认    B 退出");
    chevrons(gfx, 529, 409, 8, alpha(gold, 0.7f));
}

void draw_menu(const Game &game, Gfx &gfx)
{
    static constexpr std::array help{
        std::string_view{"十字键或左摇杆移动，刀片自动攻击"},
        std::string_view{"靠近废铁会自动拾取，积攒后可改装"},
        std::string_view{"按 A 释放磁暴，推开敌人并清除弹丸"},
        std::string_view{"Start 暂停    Start + Select 退出"},
    };
    const r36s::MenuCopy copy{"废铁磁暴", "坚持到废场督工出现，击败它即可获胜。",
                            game.won ? "督工已击溃" : "磁车已报废", help};
    char summary[96];
    if (game.screen == GameScreen::Pause) {
        std::snprintf(summary, sizeof(summary), "车体耐久 %d/%d    等级 %d",
                      game.hull, game.max_hull, game.level);
    } else {
        const int seconds = static_cast<int>(game.elapsed);
        std::snprintf(summary, sizeof(summary), "%02d:%02d   得分 %d   最高分 %d",
                      seconds / 60, seconds % 60, game.score, game.best);
    }
    r36s::draw_game_menu(gfx, game.screen, game.menu, copy, mint, summary);
}

} // namespace

void render(const Game &game, Gfx &gfx, const r36s::Clock &clock, bool autoplay)
{
    gfx.begin();
    gfx.clear(ink);
    if (game.screen == GameScreen::Title) {
        draw_title(game, gfx);
    } else {
        floor(gfx);
        draw_fight(game, gfx);
        draw_hud(game, gfx, clock, autoplay);
    }
    if (game.screen == GameScreen::Play && game.choosing) {
        draw_choices(game, gfx);
    } else if (game.screen != GameScreen::Play &&
               (game.screen != GameScreen::Title || game.menu.dialog() != r36s::MenuDialog::None)) {
        draw_menu(game, gfx);
    }
    gfx.end();
}

} // namespace scrap
