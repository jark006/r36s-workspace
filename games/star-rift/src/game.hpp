/*
 * r36s-star-rift gameplay state and rules.
 *
 * The game runs in world units on a plane in front of the camera: the ship
 * sits near z = 0, enemies spawn far away (negative z) and fly toward the
 * camera. Rendering is entirely in scene.cpp; this module only advances the
 * simulation so it can be tested without a window.
 */

#ifndef R36S_STAR_RIFT_GAME_H
#define R36S_STAR_RIFT_GAME_H

#include "r36s_menu.hpp"

#include <array>

#include <cstdint>

inline constexpr int SCREEN_WIDTH = 640;
inline constexpr int SCREEN_HEIGHT = 480;
inline constexpr int HUD_HEIGHT = 56;
inline constexpr int FOOTER_HEIGHT = 30;
inline constexpr int MAX_ENEMIES = 14;
inline constexpr int MAX_BOLTS = 32;
inline constexpr int MAX_PARTICLES = 192;
inline constexpr int MAX_STARS = 300;
inline constexpr int STARTING_LIVES = 3;

using GameState = r36s::GameScreen;

struct Enemy {
    r36s::Vec3 position;
    r36s::Vec3 velocity;
    float spin;
    float phase;
    float radius;
    float scale;
    float r;
    float g;
    float b;
    bool active;
};

struct Bolt {
    r36s::Vec3 position;
    r36s::Vec3 velocity;
    float life;
    float max_life;
    bool active;
};

struct Particle {
    r36s::Vec3 position;
    r36s::Vec3 velocity;
    float life;
    float max_life;
    float size;
    float r;
    float g;
    float b;
};

struct Game {
    GameState state;
    r36s::Vec3 ship;
    float ship_bank;
    float ship_pitch;
    std::array<Enemy, MAX_ENEMIES> enemies;
    std::array<Bolt, MAX_BOLTS> bolts;
    std::array<Particle, MAX_PARTICLES> particles;
    int enemy_count;
    int bolt_count;
    int particle_count;
    int lives;
    int score;
    int best;
    int wave;
    int kills;
    float invulnerable;
    float fire_cooldown;
    float spawn_timer;
    float trail_timer;
    float elapsed;
    float shake_time;
    float shake_x;
    float shake_y;
    float wave_banner;
    float auto_confirm;
    r36s::GameMenu menu;
    bool quit_requested;
    bool autoplay;
    uint32_t rng;
};

enum class GameEvent { Fired, EnemyDestroyed, WaveAdvanced, PlayerHit, RoundEnded };

class FrameEvents {
public:
    void add(GameEvent event) { events_[size_++] = event; }
    std::span<const GameEvent> values() const { return std::span{events_}.first(size_); }

private:
    // At most one shot, two events per enemy, one hit, and one round end.
    std::array<GameEvent, 2 * MAX_ENEMIES + 3> events_{};
    std::size_t size_{};
};

void game_init(Game &game, std::uint32_t seed = 0x9E3779B9u);
void game_start_round(Game *game);
FrameEvents game_update(Game &game, const r36s::Input &input, float delta);
int game_self_test();

/* Debug helpers used by the screenshot scenarios. */
void game_debug_enemy(Game *game, r36s::Vec3 position);
void game_debug_burst(Game *game, r36s::Vec3 position, int count, r36s::Color color);

#endif
