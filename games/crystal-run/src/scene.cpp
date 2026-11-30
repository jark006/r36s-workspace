#include "scene.hpp"

#include <cmath>
#include <cstdio>

constexpr r36s::Color COLOR_BACKGROUND = {0.03f, 0.04f, 0.08f, 1.0f};
constexpr r36s::Color COLOR_PANEL = {0.09f, 0.14f, 0.24f, 1.0f};
constexpr r36s::Color COLOR_BORDER = {0.20f, 0.32f, 0.50f, 1.0f};
constexpr r36s::Color COLOR_TEXT = {0.92f, 0.94f, 0.97f, 1.0f};
constexpr r36s::Color COLOR_MUTED = {0.60f, 0.68f, 0.78f, 1.0f};
constexpr r36s::Color COLOR_ACCENT = {1.00f, 0.62f, 0.20f, 1.0f};
constexpr r36s::Color COLOR_PLAYER = {0.30f, 0.78f, 0.45f, 1.0f};
constexpr r36s::Color COLOR_CRYSTAL_CORE = {1.00f, 0.94f, 0.72f, 1.0f};
constexpr r36s::Color COLOR_ENEMY_CORE = {0.55f, 0.12f, 0.12f, 1.0f};
constexpr r36s::Color COLOR_HEART = {0.92f, 0.30f, 0.36f, 1.0f};
constexpr r36s::Color COLOR_EMPTY_HEART = {0.24f, 0.18f, 0.22f, 1.0f};

static void draw_footer(r36s::Gfx *gfx, const char *hint)
{
    gfx->rect(0.0f, (float)(SCREEN_HEIGHT - FOOTER_HEIGHT),
                  static_cast<float>(SCREEN_WIDTH), static_cast<float>(FOOTER_HEIGHT), COLOR_PANEL);
    gfx->text(14.0f, (float)(SCREEN_HEIGHT - FOOTER_HEIGHT + 4), 1.0f,
                  COLOR_MUTED, hint);
}

static void draw_arena(r36s::Gfx *gfx)
{
    const float width = ARENA_RIGHT - ARENA_LEFT;
    const float height = ARENA_BOTTOM - ARENA_TOP;
    gfx->rect(ARENA_LEFT - 2.0f, ARENA_TOP - 2.0f, width + 4.0f, 2.0f,
                  COLOR_BORDER);
    gfx->rect(ARENA_LEFT - 2.0f, ARENA_BOTTOM, width + 4.0f, 2.0f,
                  COLOR_BORDER);
    gfx->rect(ARENA_LEFT - 2.0f, ARENA_TOP, 2.0f, height, COLOR_BORDER);
    gfx->rect(ARENA_RIGHT, ARENA_TOP, 2.0f, height, COLOR_BORDER);
}

static void draw_particles(const Game *game, r36s::Gfx *gfx)
{
    for (int index = 0; index < game->particle_count; ++index) {
        const Particle *particle = &game->particles[index];
        const float ratio = particle->max_life > 0.0f
                                ? particle->life / particle->max_life
                                : 0.0f;
        const float size = particle->size * (0.35f + 0.65f * ratio);
        r36s::Color color = particle->color;
        color.a *= ratio;
        gfx->rect(particle->position.x - size * 0.5f,
                      particle->position.y - size * 0.5f, size, size, color);
    }
}

static void draw_entities(const Game *game, r36s::Gfx *gfx)
{
    for (int index = 0; index < MAX_CRYSTALS; ++index) {
        const Crystal *crystal = &game->crystals[index];
        if (!crystal->active) continue;
        const float pulse = std::sin(game->elapsed * 5.0f + crystal->pulse) * 2.0f;
        const float size = static_cast<float>(CRYSTAL_SIZE) + pulse;
        const float angle = game->elapsed * 2.2f + crystal->pulse;
        const Vec2 center = {crystal->position.x + CRYSTAL_SIZE * 0.5f,
                             crystal->position.y + CRYSTAL_SIZE * 0.5f};
        gfx->rect_rotated(center.x, center.y, size, size, angle,
                              COLOR_CRYSTAL);
        gfx->rect_rotated(center.x, center.y, size * 0.55f,
                              size * 0.55f, -angle * 1.3f, COLOR_CRYSTAL_CORE);
    }

    for (int index = 0; index < game->enemy_count; ++index) {
        const Enemy *enemy = &game->enemies[index];
        const float bob = std::sin(enemy->wobble * 6.0f) * 1.5f;
        gfx->rect(enemy->position.x, enemy->position.y + bob,
                      static_cast<float>(ENEMY_SIZE), static_cast<float>(ENEMY_SIZE), COLOR_ENEMY);
        gfx->rect(enemy->position.x + 6.0f,
                      enemy->position.y + bob + 6.0f,
                      (float)(ENEMY_SIZE - 12), (float)(ENEMY_SIZE - 12),
                      COLOR_ENEMY_CORE);
    }

    r36s::Color player_color = COLOR_PLAYER;
    if (game->invulnerable > 0.0f && ((int)(game->invulnerable * 12.0f) % 2) == 0) {
        player_color.a = 0.35f;
    }
    gfx->rect(game->player.x, game->player.y, static_cast<float>(PLAYER_SIZE),
                  static_cast<float>(PLAYER_SIZE), player_color);
    gfx->rect(game->player.x + 6.0f, game->player.y + 6.0f,
                  (float)(PLAYER_SIZE - 12), (float)(PLAYER_SIZE - 12),
                  r36s::Color{0.72f, 0.96f, 0.80f, player_color.a});
}

static void draw_hud(const Game *game, r36s::Gfx *gfx, bool autoplay)
{
    char line[64];
    gfx->rect(0.0f, 0.0f, static_cast<float>(SCREEN_WIDTH), static_cast<float>(HUD_HEIGHT),
                  COLOR_PANEL);

    snprintf(line, sizeof(line), "得分 %d", game->score);
    gfx->text(14.0f, 10.0f, 1.0f, COLOR_TEXT, line);

    const float label_width = gfx->text_width(1.0f, "生命");
    const float hearts_width = static_cast<float>(STARTING_LIVES) * 16.0f;
    const float group_width = label_width + 8.0f + hearts_width;
    float heart_x = (static_cast<float>(SCREEN_WIDTH) - group_width) * 0.5f;
    gfx->text(heart_x, 10.0f, 1.0f, COLOR_TEXT, "生命");
    heart_x += label_width + 8.0f;
    for (int index = 0; index < STARTING_LIVES; ++index) {
        gfx->rect(heart_x + static_cast<float>(index) * 16.0f, 14.0f, 12.0f, 12.0f,
                      index < game->lives ? COLOR_HEART : COLOR_EMPTY_HEART);
    }

    snprintf(line, sizeof(line), "最高分 %d", game->best);
    gfx->text_right((float)(SCREEN_WIDTH - 14), 10.0f, 1.0f, COLOR_MUTED, line);

    if (autoplay) {
        gfx->text(14.0f, (float)(HUD_HEIGHT + 8), 1.0f, COLOR_MUTED,
                      "自动演示");
    }
}

static void draw_play(const Game *game, r36s::Gfx *gfx, bool autoplay)
{
    gfx->set_offset(game->shake_x, game->shake_y);
    draw_arena(gfx);
    draw_entities(game, gfx);
    draw_particles(game, gfx);
    gfx->set_offset(0.0f, 0.0f);
    draw_hud(game, gfx, autoplay);
    draw_footer(gfx, "摇杆移动    Start 暂停");
}

static void draw_menu(const Game &game, r36s::Gfx &gfx)
{
    static constexpr std::array help{
        std::string_view{"方向键或左摇杆    移动猎手"},
        std::string_view{"触碰水晶可得分，撞上敌人会损失生命"},
        std::string_view{"Start 暂停    Start + Select 退出"},
    };
    static constexpr r36s::MenuCopy copy{"水晶猎手", "收集水晶得分，避开从场地边缘追来的敌人。", "游戏结束", help};

    char summary[80];
    if (game.state == GameState::Title) {
        std::snprintf(summary, sizeof(summary), "最高分 %d", game.best);
    } else if (game.state == GameState::Pause) {
        std::snprintf(summary, sizeof(summary), "得分 %d    生命 %d", game.score, game.lives);
    } else {
        std::snprintf(summary, sizeof(summary), "得分 %d    最高分 %d", game.score, game.best);
    }
    r36s::draw_game_menu(gfx, game.state, game.menu, copy, COLOR_ACCENT, summary);
}

void scene_render(const Game &game, r36s::Gfx &gfx, const r36s::Clock &clock,
                        bool autoplay)
{
    gfx.begin();
    gfx.clear(COLOR_BACKGROUND);

    if (game.state == GameState::Title) {
        draw_arena(&gfx);
    } else {
        draw_play(&game, &gfx, autoplay);
    }
    if (game.state != GameState::Play) {
        draw_menu(game, gfx);
    }
    r36s::draw_game_fps(gfx, clock, COLOR_ACCENT);
    gfx.end();
}
