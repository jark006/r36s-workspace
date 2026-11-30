/*
 * Gameplay rules for r36s-star-rift: move the ship, hold fire, destroy
 * incoming drones before they reach you. Waves raise spawn rate and speed.
 */

#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

constexpr float FIELD_X = 5.4f;
constexpr float FIELD_Y_MIN = -2.4f;
constexpr float FIELD_Y_MAX = 2.6f;
constexpr float SHIP_RADIUS = 0.7f;
constexpr float BOLT_RADIUS = 0.32f;
constexpr float BOLT_SPEED = 62.0f;
constexpr float BOLT_LIFETIME = 1.15f;
constexpr float PLAYER_SPEED = 8.5f;
constexpr float SPAWN_Z = -62.0f;
constexpr float DESPAWN_Z = 9.0f;
constexpr float INVULNERABLE_SECONDS = 1.8f;
constexpr float START_GRACE_SECONDS = 1.2f;
constexpr float SHAKE_DURATION = 0.35f;
constexpr float SHAKE_AMPLITUDE = 0.32f;
constexpr float FIRE_INTERVAL = 0.16f;
constexpr float PI = 3.14159265358979323846f;

constexpr r36s::Color COLOR_SPARK = {1.00f, 0.72f, 0.28f, 1.0f};
constexpr r36s::Color COLOR_ENGINE = {0.35f, 0.86f, 1.00f, 1.0f};


static r36s::Vec3 vec3(float x, float y, float z)
{
    r36s::Vec3 value = {x, y, z};
    return value;
}

static float distance_between(r36s::Vec3 a, r36s::Vec3 b)
{
    return r36s::length(a - b);
}

static uint32_t next_random(Game *game)
{
    game->rng = game->rng * 1664525u + 1013904223u;
    return game->rng;
}

static float random_range(Game *game, float minimum, float maximum)
{
    const uint32_t value = next_random(game) >> 8;
    return minimum + (maximum - minimum) * (static_cast<float>(value) / 16777215.0f);
}

void game_init(Game &game, std::uint32_t seed)
{
    game = {};
    game.state = GameState::Title;
    game.lives = STARTING_LIVES;
    game.wave = 1;
    game.ship = vec3(0.0f, -0.8f, 0.0f);
    game.rng = seed;
}

void game_start_round(Game *game)
{
    for (int index = 0; index < MAX_ENEMIES; ++index) {
        game->enemies[index].active = false;
    }
    for (int index = 0; index < MAX_BOLTS; ++index) {
        game->bolts[index].active = false;
    }
    for (int index = 0; index < MAX_PARTICLES; ++index) {
        game->particles[index].life = 0.0f;
    }
    game->enemy_count = 0;
    game->bolt_count = 0;
    game->particle_count = 0;
    game->state = GameState::Play;
    game->menu = {};
    game->ship = vec3(0.0f, -0.8f, 0.0f);
    game->ship_bank = 0.0f;
    game->ship_pitch = 0.0f;
    game->lives = STARTING_LIVES;
    game->score = 0;
    game->wave = 1;
    game->kills = 0;
    game->invulnerable = START_GRACE_SECONDS;
    game->fire_cooldown = 0.0f;
    game->spawn_timer = 1.1f;
    game->trail_timer = 0.0f;
    game->elapsed = 0.0f;
    game->shake_time = 0.0f;
    game->shake_x = 0.0f;
    game->shake_y = 0.0f;
    game->wave_banner = 0.0f;
    game->quit_requested = false;
    game->auto_confirm = 1.2f;

}

static void spawn_particle(Game *game, r36s::Vec3 position, r36s::Vec3 velocity,
                           float life, float size, float r, float g, float b)
{
    if (game->particle_count >= MAX_PARTICLES) {
        return;
    }
    for (int index = 0; index < MAX_PARTICLES; ++index) {
        Particle *particle = &game->particles[index];
        if (particle->life > 0.0f) {
            continue;
        }
        particle->position = position;
        particle->velocity = velocity;
        particle->life = life;
        particle->max_life = life;
        particle->size = size;
        particle->r = r;
        particle->g = g;
        particle->b = b;
        ++game->particle_count;
        return;
    }
}

void game_debug_burst(Game *game, r36s::Vec3 position, int count, r36s::Color color)
{
    for (int index = 0; index < count; ++index) {
        const float angle = random_range(game, 0.0f, 2.0f * PI);
        const float vertical = random_range(game, -1.0f, 1.0f);
        const float speed = random_range(game, 3.0f, 12.0f);
        const float planar = std::sqrt(std::fmax(0.0f, 1.0f - vertical * vertical));
        const float tint = random_range(game, 0.55f, 1.0f);
        spawn_particle(game, position,
                       vec3(std::cos(angle) * planar * speed, vertical * speed,
                            std::sin(angle) * planar * speed),
                       random_range(game, 0.35f, 0.95f),
                       random_range(game, 0.06f, 0.16f), color.r * tint,
                       color.g * tint, color.b * tint);
    }
}

static void spawn_enemy(Game *game)
{
    if (game->enemy_count >= MAX_ENEMIES) {
        return;
    }
    for (int index = 0; index < MAX_ENEMIES; ++index) {
        Enemy *enemy = &game->enemies[index];
        if (enemy->active) {
            continue;
        }
        const bool magenta = random_range(game, 0.0f, 1.0f) > 0.6f;
        enemy->position = vec3(random_range(game, -4.8f, 4.8f),
                               random_range(game, -2.2f, 2.4f),
                               SPAWN_Z - random_range(game, 0.0f, 8.0f));
        enemy->velocity = vec3(random_range(game, -0.9f, 0.9f),
                               random_range(game, -0.45f, 0.45f),
                               9.0f + static_cast<float>(game->wave) * 0.9f +
                                   random_range(game, 0.0f, 2.0f));
        enemy->spin = random_range(game, 0.0f, 2.0f * PI);
        enemy->phase = random_range(game, 0.0f, 2.0f * PI);
        enemy->radius = 0.85f;
        enemy->scale = random_range(game, 0.75f, 1.25f);
        enemy->r = magenta ? 0.86f : 0.95f;
        enemy->g = magenta ? 0.24f : 0.30f;
        enemy->b = magenta ? 0.62f : 0.28f;
        enemy->active = true;
        ++game->enemy_count;
        return;
    }
}

void game_debug_enemy(Game *game, r36s::Vec3 position)
{
    for (int index = 0; index < MAX_ENEMIES; ++index) {
        Enemy *enemy = &game->enemies[index];
        if (enemy->active) {
            continue;
        }
        enemy->position = position;
        enemy->velocity = vec3(0.0f, 0.0f, 9.0f);
        enemy->spin = random_range(game, 0.0f, 2.0f * PI);
        enemy->phase = random_range(game, 0.0f, 2.0f * PI);
        enemy->radius = 0.85f;
        enemy->scale = 1.0f;
        enemy->r = 0.95f;
        enemy->g = 0.30f;
        enemy->b = 0.28f;
        enemy->active = true;
        ++game->enemy_count;
        return;
    }
}

/* Gentle aim assist: if an enemy sits inside a narrow cone ahead, the bolt
 * flies straight at it. Without this, drifting drones are frustrating to hit
 * on a 640x480 screen. */
static r36s::Vec3 aim_direction(const Game *game, r36s::Vec3 origin)
{
    const Enemy *target = nullptr;
    float target_depth = 1.0e9f;
    for (int index = 0; index < MAX_ENEMIES; ++index) {
        const Enemy *enemy = &game->enemies[index];
        if (!enemy->active) {
            continue;
        }
        const r36s::Vec3 delta = (enemy->position - origin);
        if (delta.z > -2.0f) {
            continue;
        }
        const float depth = -delta.z;
        if (std::abs(delta.x) / depth > 0.28f || std::abs(delta.y) / depth > 0.28f) {
            continue;
        }
        if (depth < target_depth) {
            target_depth = depth;
            target = enemy;
        }
    }
    const r36s::Vec3 straight = {0.0f, 0.0f, -1.0f};
    if (target == nullptr) {
        return straight;
    }
    const r36s::Vec3 direction = (target->position - origin);
    const float length = r36s::length(direction);
    if (length < 0.001f) {
        return straight;
    }
    return vec3(direction.x / length, direction.y / length,
                direction.z / length);
}

static void spawn_bolts(Game *game, FrameEvents &events)
{
    static const float offsets[2] = {-0.34f, 0.34f};
    for (int side = 0; side < 2; ++side) {
        if (game->bolt_count >= MAX_BOLTS) {
            break;
        }
        for (int index = 0; index < MAX_BOLTS; ++index) {
            Bolt *bolt = &game->bolts[index];
            if (bolt->active) {
                continue;
            }
            bolt->position =
                vec3(game->ship.x + offsets[side], game->ship.y,
                     game->ship.z - 1.05f);
            const r36s::Vec3 direction = aim_direction(game, bolt->position);
            bolt->velocity = vec3(direction.x * BOLT_SPEED,
                                  direction.y * BOLT_SPEED,
                                  direction.z * BOLT_SPEED);
            bolt->life = BOLT_LIFETIME;
            bolt->max_life = BOLT_LIFETIME;
            bolt->active = true;
            ++game->bolt_count;
            break;
        }
    }
    events.add(GameEvent::Fired);
}

static void destroy_enemy(Game *game, Enemy *enemy, FrameEvents &events)
{
    const r36s::Color color = {enemy->r, enemy->g, enemy->b, 1.0f};
    enemy->active = false;
    --game->enemy_count;
    game->score += 10;
    ++game->kills;
    game_debug_burst(game, enemy->position, 16, color);
    events.add(GameEvent::EnemyDestroyed);
    if (game->kills % 10 == 0) {
        ++game->wave;
        game->wave_banner = 1.8f;
        events.add(GameEvent::WaveAdvanced);
    }
}

static void damage_player(Game *game, FrameEvents &events)
{
    --game->lives;
    game->invulnerable = INVULNERABLE_SECONDS;
    game->shake_time = SHAKE_DURATION;
    game_debug_burst(game, game->ship, 26, COLOR_SPARK);
    events.add(GameEvent::PlayerHit);
    if (game->lives <= 0) {
        game->lives = 0;
        game->state = GameState::Over;
        game->menu = {};
        if (game->score > game->best) {
            game->best = game->score;
        }
        events.add(GameEvent::RoundEnded);
    }
}

static bool segment_hits_sphere(r36s::Vec3 start, r36s::Vec3 end, r36s::Vec3 center,
                                float radius)
{
    const r36s::Vec3 direction = (end - start);
    const float length_squared = r36s::dot(direction, direction);
    float t = 0.0f;
    if (length_squared > 0.000001f) {
        t = std::clamp(r36s::dot((center - start), direction) / length_squared,
                   0.0f, 1.0f);
    }
    const r36s::Vec3 closest = vec3(start.x + direction.x * t,
                                  start.y + direction.y * t,
                                  start.z + direction.z * t);
    return distance_between(closest, center) < radius;
}

static void autopilot(Game *game, float *move_x, float *move_y, bool *fire)
{
    const Enemy *nearest = nullptr;
    float nearest_z = -1.0e9f;
    for (int index = 0; index < MAX_ENEMIES; ++index) {
        const Enemy *enemy = &game->enemies[index];
        if (!enemy->active || enemy->position.z > 4.0f) {
            continue;
        }
        if (enemy->position.z > nearest_z) {
            nearest_z = enemy->position.z;
            nearest = enemy;
        }
    }

    float target_x = 0.0f;
    float target_y = -0.8f;
    *fire = true;
    if (nearest != nullptr) {
        const float dx = nearest->position.x - game->ship.x;
        const float dy = nearest->position.y - game->ship.y;
        if (nearest->position.z > -14.0f) {
            /* Too close for a clean shot: dodge sideways and keep firing. */
            target_x = game->ship.x + (dx >= 0.0f ? -2.6f : 2.6f);
            target_y = game->ship.y - dy * 1.5f;
        } else {
            target_x = nearest->position.x;
            target_y = nearest->position.y;
        }
    }
    *move_x = std::clamp((target_x - game->ship.x) * 1.4f, -1.0f, 1.0f);
    *move_y = std::clamp((target_y - game->ship.y) * 1.4f, -1.0f, 1.0f);
}

static void update_particles(Game *game, float delta)
{
    for (int index = 0; index < MAX_PARTICLES; ++index) {
        Particle *particle = &game->particles[index];
        if (particle->life <= 0.0f) {
            continue;
        }
        particle->life -= delta;
        if (particle->life <= 0.0f) {
            particle->life = 0.0f;
            --game->particle_count;
            continue;
        }
        const float drag = 1.0f - std::clamp(delta * 1.8f, 0.0f, 0.9f);
        particle->velocity.x *= drag;
        particle->velocity.y *= drag;
        particle->velocity.z *= drag;
        particle->position.x += particle->velocity.x * delta;
        particle->position.y += particle->velocity.y * delta;
        particle->position.z += particle->velocity.z * delta;
    }
}

static void update_play(Game *game, const r36s::Input *input, FrameEvents &events,
                        float delta)
{
    game->elapsed += delta;

    float move_x = input->move_x;
    float move_y = input->move_y;
    bool fire = input->down[r36s::Action::Confirm];
    if (game->autoplay) {
        autopilot(game, &move_x, &move_y, &fire);
    }
    const float length = std::sqrt(move_x * move_x + move_y * move_y);
    if (length > 1.0f) {
        move_x /= length;
        move_y /= length;
    }
    game->ship.x = std::clamp(game->ship.x + move_x * PLAYER_SPEED * delta,
                          -FIELD_X, FIELD_X);
    game->ship.y = std::clamp(game->ship.y + move_y * PLAYER_SPEED * delta,
                          FIELD_Y_MIN, FIELD_Y_MAX);
    const float blend = std::clamp(delta * 9.0f, 0.0f, 1.0f);
    game->ship_bank += (-move_x * 0.55f - game->ship_bank) * blend;
    game->ship_pitch += (move_y * 0.30f - game->ship_pitch) * blend;

    if (game->invulnerable > 0.0f) {
        game->invulnerable -= delta;
        if (game->invulnerable < 0.0f) {
            game->invulnerable = 0.0f;
        }
    }

    game->fire_cooldown -= delta;
    if (fire && game->fire_cooldown <= 0.0f) {
        spawn_bolts(game, events);
        game->fire_cooldown = FIRE_INTERVAL;
    }

    for (int index = 0; index < MAX_BOLTS; ++index) {
        Bolt *bolt = &game->bolts[index];
        if (!bolt->active) {
            continue;
        }
        bolt->life -= delta;
        bolt->position.x += bolt->velocity.x * delta;
        bolt->position.y += bolt->velocity.y * delta;
        bolt->position.z += bolt->velocity.z * delta;
        if (bolt->life <= 0.0f || bolt->position.z < -80.0f) {
            bolt->active = false;
            --game->bolt_count;
        }
    }

    game->spawn_timer -= delta;
    if (game->spawn_timer <= 0.0f) {
        spawn_enemy(game);
        if (game->wave >= 4 && random_range(game, 0.0f, 1.0f) < 0.35f) {
            spawn_enemy(game);
        }
        const float interval = std::fmax(0.55f, 1.5f - static_cast<float>(game->wave) * 0.09f);
        game->spawn_timer = interval * random_range(game, 0.75f, 1.25f);
    }

    for (int index = 0; index < MAX_ENEMIES; ++index) {
        Enemy *enemy = &game->enemies[index];
        if (!enemy->active) {
            continue;
        }
        const float drift = std::sin(enemy->phase + game->elapsed * 1.4f) * 0.55f;
        enemy->position.x += (enemy->velocity.x + drift) * delta;
        enemy->position.y += enemy->velocity.y * delta;
        enemy->position.z += enemy->velocity.z * delta;
        enemy->position.x = std::clamp(enemy->position.x, -FIELD_X - 0.6f,
                                   FIELD_X + 0.6f);
        enemy->position.y = std::clamp(enemy->position.y, FIELD_Y_MIN - 0.6f,
                                   FIELD_Y_MAX + 0.6f);
        enemy->spin += delta * (0.8f + enemy->scale * 0.4f);
        if (enemy->position.z > DESPAWN_Z) {
            enemy->active = false;
            --game->enemy_count;
        }
    }

    /* Bolts sweep against enemies so a fast frame cannot tunnel through. */
    for (int bolt_index = 0; bolt_index < MAX_BOLTS; ++bolt_index) {
        Bolt *bolt = &game->bolts[bolt_index];
        if (!bolt->active) {
            continue;
        }
        const r36s::Vec3 previous =
            vec3(bolt->position.x - bolt->velocity.x * delta,
                 bolt->position.y - bolt->velocity.y * delta,
                 bolt->position.z - bolt->velocity.z * delta);
        for (int enemy_index = 0; enemy_index < MAX_ENEMIES; ++enemy_index) {
            Enemy *enemy = &game->enemies[enemy_index];
            if (!enemy->active) {
                continue;
            }
            const float radius = enemy->radius * enemy->scale + BOLT_RADIUS;
            /* The sweep test handles enemies both ahead of and slightly
             * behind the bolt, so no z pre-filter is needed. */
            if (!segment_hits_sphere(previous, bolt->position, enemy->position,
                                     radius)) {
                continue;
            }
            bolt->active = false;
            --game->bolt_count;
            destroy_enemy(game, enemy, events);
            break;
        }
    }

    if (game->invulnerable <= 0.0f) {
        for (int index = 0; index < MAX_ENEMIES; ++index) {
            Enemy *enemy = &game->enemies[index];
            if (!enemy->active) {
                continue;
            }
            if (distance_between(enemy->position, game->ship) >=
                enemy->radius * enemy->scale + SHIP_RADIUS) {
                continue;
            }
            const r36s::Color color = {enemy->r, enemy->g, enemy->b, 1.0f};
            game_debug_burst(game, enemy->position, 12, color);
            enemy->active = false;
            --game->enemy_count;
            damage_player(game, events);
            break;
        }
    }

    game->trail_timer -= delta;
    int trail_guard = 0;
    while (game->trail_timer <= 0.0f && trail_guard < 4) {
        game->trail_timer += 0.03f;
        ++trail_guard;
        const float side = random_range(game, -1.0f, 1.0f) > 0.0f ? 0.22f : -0.22f;
        spawn_particle(game,
                       vec3(game->ship.x + side, game->ship.y,
                            game->ship.z + 0.85f),
                       vec3(0.0f, -0.25f, 5.0f),
                       random_range(game, 0.16f, 0.26f),
                       random_range(game, 0.07f, 0.12f), COLOR_ENGINE.r,
                       COLOR_ENGINE.g, COLOR_ENGINE.b);
    }

    update_particles(game, delta);

    if (game->shake_time > 0.0f) {
        game->shake_time -= delta;
        if (game->shake_time < 0.0f) {
            game->shake_time = 0.0f;
        }
        const float intensity = game->shake_time / SHAKE_DURATION;
        game->shake_x = random_range(game, -1.0f, 1.0f) * SHAKE_AMPLITUDE *
                        intensity;
        game->shake_y = random_range(game, -1.0f, 1.0f) * SHAKE_AMPLITUDE *
                        intensity;
    } else {
        game->shake_x = 0.0f;
        game->shake_y = 0.0f;
    }

    if (game->wave_banner > 0.0f) {
        game->wave_banner -= delta;
        if (game->wave_banner < 0.0f) {
            game->wave_banner = 0.0f;
        }
    }
}

FrameEvents game_update(Game &game, const r36s::Input &input, float delta)
{
    FrameEvents events;
    if (game.autoplay) {
        game.auto_confirm -= delta;
    }
    if (game.state != GameState::Play) {
        auto command = game.menu.update(game.state, input, delta);
        if (game.autoplay && command == r36s::MenuCommand::None &&
            (game.state == GameState::Title || game.state == GameState::Over) &&
            game.menu.dialog() == r36s::MenuDialog::None && game.menu.selected() == 0 &&
            game.auto_confirm <= 0.0f) {
            command = r36s::MenuCommand::Start;
            game.auto_confirm = 1.2f;
        }
        switch (command) {
        case r36s::MenuCommand::Start: game_start_round(&game); break;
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
    update_play(&game, &input, events, delta);
    return events;
}

static void place_test_enemy(Game *game, r36s::Vec3 position)
{
    for (int index = 0; index < MAX_ENEMIES; ++index) {
        game->enemies[index].active = false;
    }
    game->enemy_count = 0;
    Enemy *enemy = &game->enemies[0];
    enemy->position = position;
    enemy->velocity = vec3(0.0f, 0.0f, 9.0f);
    enemy->radius = 0.85f;
    enemy->scale = 1.0f;
    enemy->active = true;
    enemy->r = 0.95f;
    enemy->g = 0.30f;
    enemy->b = 0.28f;
    game->enemy_count = 1;
}

int game_self_test()
{
    int failures = 0;
    Game game;
    game_init(game);

    r36s::Input input{};

    input.pressed[r36s::Action::Confirm] = true;
    game_update(game, input, 0.016f);
    input.pressed = {};
    if (game.state != GameState::Play || game.lives != STARTING_LIVES) ++failures;
    if (game.score != 0 || game.wave != 1) ++failures;

    game.spawn_timer = 1000.0f;
    const float start_x = game.ship.x;
    input.move_x = 1.0f;
    game_update(game, input, 0.1f);
    if (game.ship.x <= start_x) ++failures;

    for (int step = 0; step < 80; ++step) {
        game_update(game, input, 0.05f);
    }
    if (game.ship.x > FIELD_X + 0.001f) ++failures;
    input.move_x = 0.0f;

    /* Twin bolts fire once, then wait for the cooldown. */
    game_start_round(&game);
    game.spawn_timer = 1000.0f;
    input = {};
    input.down[r36s::Action::Confirm] = true;
    game.fire_cooldown = 0.0f;
    game_update(game, input, 0.016f);
    if (game.bolt_count != 2) ++failures;
    const int bolt_count = game.bolt_count;
    game_update(game, input, 0.016f);
    if (game.bolt_count != bolt_count) ++failures;

    /* A bolt passing through an enemy destroys it and scores. */
    game_start_round(&game);
    game.spawn_timer = 1000.0f;
    input = {};
    input.down[r36s::Action::Confirm] = true;
    game.fire_cooldown = 0.0f;
    game.kills = 9;
    game.score = 0;
    game.wave = 1;
    place_test_enemy(&game, vec3(game.ship.x, game.ship.y, -3.0f));
    const auto kill = game_update(game, input, 0.05f);
    constexpr std::array expected{GameEvent::Fired, GameEvent::EnemyDestroyed, GameEvent::WaveAdvanced};
    if (!std::ranges::equal(kill.values(), expected)) ++failures;
    if (game.kills != 10) ++failures;
    if (game.wave != 2) ++failures;
    if (game.score != 10) ++failures;
    if (game.wave_banner <= 0.0f) ++failures;
    if (game.particle_count == 0) ++failures;
    input.down[r36s::Action::Confirm] = false;

    /* Contact costs a life, destroys the enemy and grants invulnerability. */
    game_start_round(&game);
    game.spawn_timer = 1000.0f;
    input = {};
    game.invulnerable = 0.0f;
    place_test_enemy(&game, game.ship);
    game_update(game, input, 0.016f);
    if (game.lives != STARTING_LIVES - 1) ++failures;
    if (game.invulnerable <= 0.0f) ++failures;
    if (game.enemy_count != 0) ++failures;
    place_test_enemy(&game, game.ship);
    game_update(game, input, 0.016f);
    if (game.lives != STARTING_LIVES - 1) ++failures;

    /* Losing the last life ends the round and records the score. */
    game.lives = 1;
    game.invulnerable = 0.0f;
    game.score = 50;
    game.best = 0;
    place_test_enemy(&game, game.ship);
    game_update(game, input, 0.016f);
    if (game.state != GameState::Over || game.lives != 0) ++failures;
    if (game.best != 50) ++failures;

    const auto menu_input = [&](r36s::Action action, float vertical = 0.0f) {
        r36s::Input control;
        control.pressed[action] = true;
        control.move_y = vertical;
        game_update(game, control, 0.016f);
    };
    menu_input(r36s::Action::Confirm);
    if (game.state != GameState::Play || game.score != 0) ++failures;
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

    if (failures != 0) {
        fprintf(stderr, "game self-test: %d failure(s)\n", failures);
    }
    return failures;
}
