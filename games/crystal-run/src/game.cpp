#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

constexpr float PLAYER_RADIUS = 12.0f;
constexpr float ENEMY_RADIUS = 13.0f;
/* Contact is detected slightly beyond the separation distance so touching an
 * enemy always counts as a hit. */
constexpr float CONTACT_RADIUS = PLAYER_RADIUS + ENEMY_RADIUS + 1.0f;
constexpr float INVULNERABLE_SECONDS = 1.5f;
constexpr float START_GRACE_SECONDS = 1.0f;
constexpr float SHAKE_DURATION = 0.28f;
constexpr float SHAKE_AMPLITUDE = 7.0f;
constexpr float KNOCKBACK_DISTANCE = 42.0f;



const r36s::Color COLOR_CRYSTAL = {0.98f, 0.80f, 0.30f, 1.0f};
const r36s::Color COLOR_ENEMY = {0.88f, 0.28f, 0.28f, 1.0f};

static uint32_t next_random(Game *game)
{
    game->rng = game->rng * 1664525u + 1013904223u;
    return game->rng;
}

static float random_unit(Game *game)
{
    return (float)(next_random(game) >> 8) / 16777215.0f;
}

static float random_range(Game *game, float minimum, float maximum)
{
    return minimum + (maximum - minimum) * random_unit(game);
}

static Vec2 vec2(float x, float y)
{
    Vec2 value = {x, y};
    return value;
}

static Vec2 player_center(const Game *game)
{
    return vec2(game->player.x + static_cast<float>(PLAYER_SIZE) * 0.5f,
                game->player.y + static_cast<float>(PLAYER_SIZE) * 0.5f);
}

static Vec2 enemy_center(const Enemy *enemy)
{
    return vec2(enemy->position.x + static_cast<float>(ENEMY_SIZE) * 0.5f,
                enemy->position.y + static_cast<float>(ENEMY_SIZE) * 0.5f);
}

static Vec2 crystal_center(const Crystal *crystal)
{
    return vec2(crystal->position.x + static_cast<float>(CRYSTAL_SIZE) * 0.5f,
                crystal->position.y + static_cast<float>(CRYSTAL_SIZE) * 0.5f);
}

static float distance_between(Vec2 a, Vec2 b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

static void clamp_enemy(Enemy *enemy)
{
    enemy->position.x = std::clamp<float>(enemy->position.x, ARENA_LEFT,
                               ARENA_RIGHT - static_cast<float>(ENEMY_SIZE));
    enemy->position.y = std::clamp<float>(enemy->position.y, ARENA_TOP,
                               ARENA_BOTTOM - static_cast<float>(ENEMY_SIZE));
}

static void clamp_player(Game *game)
{
    game->player.x = std::clamp<float>(game->player.x, ARENA_LEFT,
                            ARENA_RIGHT - static_cast<float>(PLAYER_SIZE));
    game->player.y = std::clamp<float>(game->player.y, ARENA_TOP,
                            ARENA_BOTTOM - static_cast<float>(PLAYER_SIZE));
}

static void place_crystal(Game *game, Crystal *crystal)
{
    const float min_x = ARENA_LEFT + 8.0f;
    const float max_x = ARENA_RIGHT - static_cast<float>(CRYSTAL_SIZE) - 8.0f;
    const float min_y = ARENA_TOP + 8.0f;
    const float max_y = ARENA_BOTTOM - static_cast<float>(CRYSTAL_SIZE) - 8.0f;
    for (int attempt = 0; attempt < 8; ++attempt) {
        crystal->position.x = random_range(game, min_x, max_x);
        crystal->position.y = random_range(game, min_y, max_y);
        const float dx = crystal->position.x - game->player.x;
        const float dy = crystal->position.y - game->player.y;
        if (dx * dx + dy * dy > 90.0f * 90.0f) {
            break;
        }
    }
    crystal->pulse = random_range(game, 0.0f, 6.283f);
    crystal->active = true;
}

static void spawn_enemy(Game *game)
{
    if (game->enemy_count >= MAX_ENEMIES) {
        return;
    }
    Enemy *enemy = &game->enemies[game->enemy_count];
    const Vec2 player = player_center(game);
    for (int attempt = 0; attempt < 8; ++attempt) {
        const int edge = (int)(random_unit(game) * 4.0f) % 4;
        const float random_x = random_range(game, ARENA_LEFT + 4.0f,
                                            ARENA_RIGHT - static_cast<float>(ENEMY_SIZE) - 4.0f);
        const float random_y = random_range(game, ARENA_TOP + 4.0f,
                                            ARENA_BOTTOM - static_cast<float>(ENEMY_SIZE) - 4.0f);
        switch (edge) {
        case 0:
            enemy->position.x = random_x;
            enemy->position.y = ARENA_TOP + 2.0f;
            break;
        case 1:
            enemy->position.x = ARENA_RIGHT - static_cast<float>(ENEMY_SIZE) - 2.0f;
            enemy->position.y = random_y;
            break;
        case 2:
            enemy->position.x = random_x;
            enemy->position.y = ARENA_BOTTOM - static_cast<float>(ENEMY_SIZE) - 2.0f;
            break;
        default:
            enemy->position.x = ARENA_LEFT + 2.0f;
            enemy->position.y = random_y;
            break;
        }
        if (distance_between(enemy_center(enemy), player) > 110.0f) {
            break;
        }
    }
    enemy->wobble = random_range(game, 0.0f, 6.283f);
    ++game->enemy_count;
}

static float enemy_speed(const Game *game)
{
    const float speed = 55.0f + game->elapsed * 2.0f;
    return speed > 150.0f ? 150.0f : speed;
}

static void spawn_particles(Game *game, Vec2 origin, int count, r36s::Color color)
{
    for (int index = 0; index < count; ++index) {
        if (game->particle_count >= MAX_PARTICLES) {
            return;
        }
        Particle *particle = &game->particles[game->particle_count++];
        const float angle = random_range(game, 0.0f, 6.283f);
        const float speed = random_range(game, 80.0f, 230.0f);
        const float start_radius = random_range(game, 4.0f, 14.0f);
        particle->position.x = origin.x + std::cos(angle) * start_radius;
        particle->position.y = origin.y + std::sin(angle) * start_radius;
        particle->velocity = vec2(std::cos(angle) * speed, std::sin(angle) * speed);
        particle->max_life = random_range(game, 0.32f, 0.62f);
        particle->life = particle->max_life;
        particle->size = random_range(game, 4.0f, 8.0f);
        particle->color = color;
    }
}

static void update_particles(Game *game, float delta)
{
    int index = 0;
    while (index < game->particle_count) {
        Particle *particle = &game->particles[index];
        particle->life -= delta;
        if (particle->life <= 0.0f) {
            game->particles[index] = game->particles[game->particle_count - 1];
            --game->particle_count;
            continue;
        }
        particle->position.x += particle->velocity.x * delta;
        particle->position.y += particle->velocity.y * delta;
        float drag = 1.0f - 3.0f * delta;
        if (drag < 0.1f) drag = 0.1f;
        particle->velocity.x *= drag;
        particle->velocity.y *= drag;
        ++index;
    }
}

static void start_round(Game *game)
{
    game->state = GameState::Play;
    game->menu = {};
    game->score = 0;
    game->lives = STARTING_LIVES;
    game->invulnerable = START_GRACE_SECONDS;
    game->enemy_timer = 2.0f;
    game->enemy_count = 0;
    game->particle_count = 0;
    game->shake_time = 0.0f;
    game->shake_x = 0.0f;
    game->shake_y = 0.0f;
    game->player.x = (ARENA_LEFT + ARENA_RIGHT - static_cast<float>(PLAYER_SIZE)) * 0.5f;
    game->player.y = (ARENA_TOP + ARENA_BOTTOM - static_cast<float>(PLAYER_SIZE)) * 0.5f;
    game->rng = 0x1234ABCDu ^ (uint32_t)(game->elapsed * 1000.0f);
    for (int index = 0; index < MAX_CRYSTALS; ++index) {
        place_crystal(game, &game->crystals[index]);
    }
}

/*
 * Pushes an enemy out of the player's body. The player is authoritative: if
 * the enemy is pinned against a wall, it slides along the tangent, and only
 * as a last resort the player is nudged back.
 */
static void separate_player_enemy(Game *game, Enemy *enemy, float push_x,
                                  float push_y)
{
    const float minimum = PLAYER_RADIUS + ENEMY_RADIUS;
    Vec2 player = player_center(game);
    Vec2 center = enemy_center(enemy);
    float dx = center.x - player.x;
    float dy = center.y - player.y;
    float distance = std::sqrt(dx * dx + dy * dy);
    if (distance >= minimum) {
        return;
    }

    float normal_x;
    float normal_y;
    if (distance < 0.0001f) {
        normal_x = 1.0f;
        normal_y = 0.0f;
        distance = 0.0f;
    } else {
        normal_x = dx / distance;
        normal_y = dy / distance;
    }

    /* If the player walked past the enemy's center in one step, push it
     * along the movement direction instead of back behind the player. */
    if ((push_x != 0.0f || push_y != 0.0f) &&
        normal_x * push_x + normal_y * push_y < -0.1f) {
        normal_x = push_x;
        normal_y = push_y;
    }

    const float push = minimum - distance + 0.5f;
    enemy->position.x += normal_x * push;
    enemy->position.y += normal_y * push;
    clamp_enemy(enemy);

    center = enemy_center(enemy);
    dx = center.x - player.x;
    dy = center.y - player.y;
    distance = std::sqrt(dx * dx + dy * dy);
    if (distance >= minimum) {
        return;
    }

    const float remaining = minimum - distance + 0.25f;
    const float tangent_x = -normal_y;
    const float tangent_y = normal_x;
    Enemy first = *enemy;
    Enemy second = *enemy;
    first.position.x += tangent_x * remaining;
    first.position.y += tangent_y * remaining;
    second.position.x -= tangent_x * remaining;
    second.position.y -= tangent_y * remaining;
    clamp_enemy(&first);
    clamp_enemy(&second);
    const float first_distance = distance_between(enemy_center(&first), player);
    const float second_distance = distance_between(enemy_center(&second), player);
    *enemy = first_distance >= second_distance ? first : second;

    center = enemy_center(enemy);
    dx = center.x - player.x;
    dy = center.y - player.y;
    distance = std::sqrt(dx * dx + dy * dy);
    if (distance < minimum) {
        game->player.x -= normal_x * (minimum - distance);
        game->player.y -= normal_y * (minimum - distance);
        clamp_player(game);
    }
}

static void separate_enemies(Game *game)
{
    const float minimum = ENEMY_RADIUS * 2.0f;
    for (int iteration = 0; iteration < 3; ++iteration) {
        for (int first_index = 0; first_index < game->enemy_count; ++first_index) {
            for (int second_index = first_index + 1;
                 second_index < game->enemy_count; ++second_index) {
                Enemy *first = &game->enemies[first_index];
                Enemy *second = &game->enemies[second_index];
                const Vec2 a = enemy_center(first);
                const Vec2 b = enemy_center(second);
                float dx = b.x - a.x;
                float dy = b.y - a.y;
                float distance = std::sqrt(dx * dx + dy * dy);
                if (distance >= minimum) {
                    continue;
                }
                float normal_x;
                float normal_y;
                if (distance < 0.0001f) {
                    normal_x = 1.0f;
                    normal_y = 0.0f;
                    distance = 0.0f;
                } else {
                    normal_x = dx / distance;
                    normal_y = dy / distance;
                }
                const float push = (minimum - distance) * 0.5f + 0.1f;
                first->position.x -= normal_x * push;
                first->position.y -= normal_y * push;
                second->position.x += normal_x * push;
                second->position.y += normal_y * push;
                clamp_enemy(first);
                clamp_enemy(second);
            }
        }
    }
}

static void autopilot_move(const Game *game, float *move_x, float *move_y)
{
    const Vec2 center = player_center(game);
    Vec2 target = center;
    float best_distance = 1.0e9f;
    for (int index = 0; index < MAX_CRYSTALS; ++index) {
        const Crystal *crystal = &game->crystals[index];
        if (!crystal->active) continue;
        const Vec2 position = crystal_center(crystal);
        const float dx = position.x - center.x;
        const float dy = position.y - center.y;
        const float distance = dx * dx + dy * dy;
        if (distance < best_distance) {
            best_distance = distance;
            target = position;
        }
    }

    float direction_x = target.x - center.x;
    float direction_y = target.y - center.y;
    float length = std::sqrt(direction_x * direction_x + direction_y * direction_y);
    if (length > 0.001f) {
        direction_x /= length;
        direction_y /= length;
    }

    for (int index = 0; index < game->enemy_count; ++index) {
        const Vec2 position = enemy_center(&game->enemies[index]);
        const float dx = position.x - center.x;
        const float dy = position.y - center.y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        if (distance > 0.001f && distance < 130.0f) {
            const float weight = (130.0f - distance) / 130.0f * 2.5f;
            direction_x -= dx / distance * weight;
            direction_y -= dy / distance * weight;
        }
    }

    length = std::sqrt(direction_x * direction_x + direction_y * direction_y);
    if (length > 0.001f) {
        *move_x = direction_x / length;
        *move_y = direction_y / length;
    } else {
        *move_x = 0.0f;
        *move_y = 0.0f;
    }
}

FrameEvents game_update(Game &game, const r36s::Input &input, float delta, bool autoplay)
{
    FrameEvents events;
    if (autoplay) {
        game.auto_confirm -= delta;
    }
    if (game.state != GameState::Play) {
        auto command = game.menu.update(game.state, input, delta);
        if (autoplay && command == r36s::MenuCommand::None &&
            (game.state == GameState::Title || game.state == GameState::Over) &&
            game.menu.dialog() == r36s::MenuDialog::None && game.menu.selected() == 0 &&
            game.auto_confirm <= 0.0f) {
            command = r36s::MenuCommand::Start;
            game.auto_confirm = 1.0f;
        }
        switch (command) {
        case r36s::MenuCommand::Start: start_round(&game); break;
        case r36s::MenuCommand::Resume: game.state = GameState::Play; break;
        case r36s::MenuCommand::Title:
            game.state = GameState::Title;
            game.menu = {};
            break;
        case r36s::MenuCommand::Exit: game.quit_requested = true; break;
        case r36s::MenuCommand::None: break;
        }
        return events;
    }
    if (input.pressed[r36s::Action::Pause]) {
        game.state = GameState::Pause;
        game.menu = {};
        return events;
    }
    game.elapsed += delta;
    float move_x = input.move_x;
    float move_y = input.move_y;
    if (autoplay) {
        autopilot_move(&game, &move_x, &move_y);
    }
    const float length = std::sqrt(move_x * move_x + move_y * move_y);
    if (length > 1.0f) {
        move_x /= length;
        move_y /= length;
    }
    game.player.x += move_x * static_cast<float>(PLAYER_SPEED) * delta;
    game.player.y += move_y * static_cast<float>(PLAYER_SPEED) * delta;
    clamp_player(&game);

    if (game.invulnerable > 0.0f) {
        game.invulnerable -= delta;
        if (game.invulnerable < 0.0f) game.invulnerable = 0.0f;
    }

    /* The player pushes enemies out of the way before they move. */
    for (int index = 0; index < game.enemy_count; ++index) {
        separate_player_enemy(&game, &game.enemies[index], move_x, move_y);
    }

    game.enemy_timer -= delta;
    if (game.enemy_timer <= 0.0f) {
        spawn_enemy(&game);
        const float interval = 3.2f - game.elapsed * 0.06f;
        game.enemy_timer = interval < 1.4f ? 1.4f : interval;
    }

    const float speed = enemy_speed(&game);
    for (int index = 0; index < game.enemy_count; ++index) {
        Enemy *enemy = &game.enemies[index];
        const Vec2 center = enemy_center(enemy);
        const Vec2 player = player_center(&game);
        const float dx = player.x - center.x;
        const float dy = player.y - center.y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        if (distance > 0.001f) {
            enemy->position.x += dx / distance * speed * delta;
            enemy->position.y += dy / distance * speed * delta;
        }
        clamp_enemy(enemy);
        enemy->wobble += delta;
    }

    separate_enemies(&game);
    for (int index = 0; index < game.enemy_count; ++index) {
        separate_player_enemy(&game, &game.enemies[index], move_x, move_y);
    }

    if (game.invulnerable <= 0.0f) {
        for (int index = 0; index < game.enemy_count; ++index) {
            Enemy *enemy = &game.enemies[index];
            const Vec2 enemy_position = enemy_center(enemy);
            const Vec2 player = player_center(&game);
            if (distance_between(enemy_position, player) >= CONTACT_RADIUS) {
                continue;
            }
            --game.lives;
            game.invulnerable = INVULNERABLE_SECONDS;
            game.shake_time = SHAKE_DURATION;
            float dx = enemy_position.x - player.x;
            float dy = enemy_position.y - player.y;
            const float distance = std::sqrt(dx * dx + dy * dy);
            if (distance < 0.001f) {
                dx = 1.0f;
                dy = 0.0f;
            } else {
                dx /= distance;
                dy /= distance;
            }
            enemy->position.x += dx * KNOCKBACK_DISTANCE;
            enemy->position.y += dy * KNOCKBACK_DISTANCE;
            clamp_enemy(enemy);
            spawn_particles(&game, player, 14, COLOR_ENEMY);
            events.player_hit = true;
            if (game.lives <= 0) {
                game.lives = 0;
                game.state = GameState::Over;
                game.menu = {};
                if (game.score > game.best) {
                    game.best = game.score;
                }
                events.round_ended = true;
            }
            break;
        }
    }

    for (int index = 0; index < MAX_CRYSTALS; ++index) {
        Crystal *crystal = &game.crystals[index];
        if (!crystal->active) continue;
        const Vec2 position = crystal_center(crystal);
        if (distance_between(position, player_center(&game)) >=
            PLAYER_RADIUS + static_cast<float>(CRYSTAL_SIZE) * 0.5f) {
            continue;
        }
        ++game.score;
        spawn_particles(&game, position, 10, COLOR_CRYSTAL);
        ++events.crystals_collected;
        place_crystal(&game, crystal);
    }

    update_particles(&game, delta);

    if (game.shake_time > 0.0f) {
        game.shake_time -= delta;
        if (game.shake_time < 0.0f) game.shake_time = 0.0f;
        const float intensity = game.shake_time / SHAKE_DURATION;
        game.shake_x = random_range(&game, -1.0f, 1.0f) * SHAKE_AMPLITUDE *
                        intensity;
        game.shake_y = random_range(&game, -1.0f, 1.0f) * SHAKE_AMPLITUDE *
                        intensity;
    } else {
        game.shake_x = 0.0f;
        game.shake_y = 0.0f;
    }
    return events;
}

void game_debug_state(Game &game, std::string_view state)
{
    if (state == "help") {
        game.menu.show_help();
    } else if (state == "play") {
        start_round(&game);
    } else if (state == "pause") {
        start_round(&game);
        game.state = GameState::Pause;
    } else if (state == "over") {
        start_round(&game);
        game.score = 12;
        game.lives = 0;
        game.state = GameState::Over;
        game.menu = {};
    } else if (state == "fx") {
        start_round(&game);
        game.score = 12;
        game.invulnerable = 0.0f;
        const Vec2 center = player_center(&game);
        spawn_particles(&game, center, 30, COLOR_CRYSTAL);
        spawn_particles(&game, vec2(center.x + 60.0f, center.y - 30.0f), 18,
                        COLOR_ENEMY);
        game.shake_time = SHAKE_DURATION;
    } else if (state == "sfx") {
        start_round(&game);
    }
}

int game_self_test()
{
    int failures = 0;
    Game game{};
    game.state = GameState::Title;

    r36s::Input input{};

    input.pressed[r36s::Action::Confirm] = true;
    game_update(game, input, 0.016f, false);
    input.pressed = {};
    if (game.state != GameState::Play || game.lives != STARTING_LIVES) ++failures;
    if (game.score != 0) ++failures;
    for (int index = 0; index < MAX_CRYSTALS; ++index) {
        if (!game.crystals[index].active) ++failures;
    }

    const float start_x = game.player.x;
    input.move_x = 1.0f;
    game_update(game, input, 0.1f, false);
    if (game.player.x <= start_x) ++failures;
    input.move_x = 0.0f;

    game.crystals[0].position.x = game.player.x;
    game.crystals[0].position.y = game.player.y;
    const int score_before = game.score;
    game.particle_count = 0;
    const auto collected = game_update(game, input, 0.016f, false);
    if (collected.crystals_collected != 1 || game.score != score_before + 1) ++failures;
    if (game.particle_count == 0) ++failures;

    /* Enemies must separate from each other. */
    game.enemy_count = 2;
    game.enemy_timer = 100.0f;
    game.invulnerable = 100.0f;
    game.enemies[0].position = vec2(game.player.x + 40.0f, game.player.y);
    game.enemies[1] = game.enemies[0];
    game_update(game, input, 0.05f, false);
    if (distance_between(enemy_center(&game.enemies[0]),
                         enemy_center(&game.enemies[1])) <
        ENEMY_RADIUS * 2.0f - 2.0f) {
        ++failures;
    }

    /* Moving into an enemy pushes it and never leaves bodies overlapping. */
    game.enemy_count = 1;
    game.enemy_timer = 100.0f;
    game.invulnerable = 100.0f;
    game.enemies[0].position = vec2(game.player.x + 10.0f, game.player.y);
    const float enemy_before = game.enemies[0].position.x;
    input.move_x = 1.0f;
    game_update(game, input, 0.1f, false);
    input.move_x = 0.0f;
    if (game.enemies[0].position.x <= enemy_before) ++failures;
    if (distance_between(enemy_center(&game.enemies[0]),
                         player_center(&game)) <
        PLAYER_RADIUS + ENEMY_RADIUS - 1.0f) {
        ++failures;
    }

    /* Contact costs a life, triggers shake and particles, and respects
     * invulnerability. */
    game.enemy_count = 1;
    game.enemies[0].position = game.player;
    game.invulnerable = 0.0f;
    game.shake_time = 0.0f;
    game.particle_count = 0;
    const int lives_before = game.lives;
    game_update(game, input, 0.016f, false);
    if (game.lives != lives_before - 1) ++failures;
    if (game.invulnerable <= 0.0f) ++failures;
    if (game.shake_time <= 0.0f) ++failures;
    if (game.particle_count == 0) ++failures;
    const int lives_after_hit = game.lives;
    game_update(game, input, 0.016f, false);
    if (game.lives != lives_after_hit) ++failures;

    game.lives = 1;
    game.invulnerable = 0.0f;
    game.enemy_count = 1;
    game.enemies[0].position = game.player;
    game_update(game, input, 0.016f, false);
    if (game.state != GameState::Over || game.lives != 0) ++failures;
    if (game.best < game.score) ++failures;

    input.pressed[r36s::Action::Confirm] = true;
    game_update(game, input, 0.016f, false);
    input.pressed = {};
    if (game.state != GameState::Play || game.lives != STARTING_LIVES) ++failures;

    input.pressed[r36s::Action::Pause] = true;
    game_update(game, input, 0.016f, false);
    input.pressed = {};
    if (game.state != GameState::Pause) ++failures;
    input.pressed[r36s::Action::Confirm] = true;
    game_update(game, input, 0.016f, false);
    input.pressed = {};
    if (game.state != GameState::Play) ++failures;

    const auto menu_input = [&](r36s::Action action, float vertical = 0.0f) {
        r36s::Input control;
        control.pressed[action] = true;
        control.move_y = vertical;
        game_update(game, control, 0.016f, false);
    };
    menu_input(r36s::Action::Pause);
    menu_input(r36s::Action::Down, 1.0f);
    game.score = 5;
    menu_input(r36s::Action::Confirm);
    if (game.state != GameState::Pause || game.menu.dialog() != r36s::MenuDialog::Restart ||
        game.score != 5) ++failures;
    menu_input(r36s::Action::Down, 1.0f);
    menu_input(r36s::Action::Confirm);
    if (game.state != GameState::Play || game.score != 0 || game.lives != STARTING_LIVES) ++failures;

    menu_input(r36s::Action::Pause);
    menu_input(r36s::Action::Up, -1.0f);
    menu_input(r36s::Action::Confirm);
    if (game.menu.dialog() != r36s::MenuDialog::Quit) ++failures;
    menu_input(r36s::Action::Down, 1.0f);
    menu_input(r36s::Action::Confirm);
    if (!game.quit_requested) ++failures;

    printf("self-test: %s\n", failures == 0 ? "ok" : "failed");
    return failures == 0 ? 0 : 1;
}
