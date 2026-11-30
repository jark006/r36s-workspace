#ifndef CRYSTAL_RUN_GAME_H
#define CRYSTAL_RUN_GAME_H

#include "r36s_menu.hpp"

#include <array>

inline constexpr int SCREEN_WIDTH = 640;
inline constexpr int SCREEN_HEIGHT = 480;
inline constexpr int HUD_HEIGHT = 56;
inline constexpr int FOOTER_HEIGHT = 30;
inline constexpr int MARGIN = 20;
inline constexpr int PLAYER_SIZE = 24;
inline constexpr int CRYSTAL_SIZE = 14;
inline constexpr int ENEMY_SIZE = 26;
inline constexpr int MAX_CRYSTALS = 4;
inline constexpr int MAX_ENEMIES = 8;
inline constexpr int MAX_PARTICLES = 96;
inline constexpr int STARTING_LIVES = 3;
inline constexpr int PLAYER_SPEED = 250;

inline constexpr int ARENA_LEFT = MARGIN;
inline constexpr int ARENA_TOP = (HUD_HEIGHT + 14);
inline constexpr int ARENA_RIGHT = (SCREEN_WIDTH - MARGIN);
inline constexpr int ARENA_BOTTOM = (SCREEN_HEIGHT - FOOTER_HEIGHT - 14);


using GameState = r36s::GameScreen;

struct Vec2 {
    float x;
    float y;
};

struct Crystal {
    Vec2 position;
    bool active;
    float pulse;
};

struct Enemy {
    Vec2 position;
    float wobble;
};

struct Particle {
    Vec2 position;
    Vec2 velocity;
    float life;
    float max_life;
    float size;
    r36s::Color color;
};

struct Game {
    GameState state;
    Vec2 player;
    std::array<Crystal, MAX_CRYSTALS> crystals;
    std::array<Enemy, MAX_ENEMIES> enemies;
    std::array<Particle, MAX_PARTICLES> particles;
    int particle_count;
    int enemy_count;
    int lives;
    int score;
    int best;
    float invulnerable;
    float enemy_timer;
    float elapsed;
    float auto_confirm;
    float shake_time;
    float shake_x;
    float shake_y;
    r36s::GameMenu menu;
    bool quit_requested;
    uint32_t rng;
};

struct FrameEvents {
    int crystals_collected{};
    bool player_hit{};
    bool round_ended{};
};

FrameEvents game_update(Game &game, const r36s::Input &input, float delta, bool autoplay);
int game_self_test();
void game_debug_state(Game &game, std::string_view state);
extern const r36s::Color COLOR_CRYSTAL;
extern const r36s::Color COLOR_ENEMY;

#endif
