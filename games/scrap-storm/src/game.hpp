#ifndef SCRAP_STORM_GAME_HPP
#define SCRAP_STORM_GAME_HPP

#include "r36s_menu.hpp"

#include <cstdint>
#include <vector>

namespace scrap {

inline constexpr int width = 640;
inline constexpr int height = 480;
inline constexpr float left = 25;
inline constexpr float right = 615;
inline constexpr float top = 77;
inline constexpr float bottom = 421;
inline constexpr float player_radius = 12;
inline constexpr int boss_time = 210;
inline constexpr int boss_health = 170;
inline constexpr int max_blades = 8;
inline constexpr int enemy_limit = 100;
inline constexpr int bolt_limit = 96;
inline constexpr int salvage_limit = 160;
inline constexpr int spark_limit = 160;
inline constexpr float pulse_duration = 0.42f;
inline constexpr float wave_notice = 3.2f;
inline constexpr float tau = 6.28318530718f;

struct Vec {
    float x{};
    float y{};
    Vec operator+(Vec v) const { return {x + v.x, y + v.y}; }
    Vec operator-(Vec v) const { return {x - v.x, y - v.y}; }
    Vec operator*(float k) const { return {x * k, y * k}; }
};

inline constexpr Vec center{320, 249};

enum class EnemyType { Drone, Ram, Sentry, Boss };
enum class Upgrade { Edge, Rotor, Magnet, Capacitor, Amplifier, Treads, Hull, Repair };

struct UpgradeInfo {
    std::string_view name;
    std::string_view description;
    int limit;
};

inline constexpr std::array upgrades{
    UpgradeInfo{"合金刀口", "每块废铁的伤害 +1", 4},
    UpgradeInfo{"高速转子", "废铁转速 +18%", 4},
    UpgradeInfo{"强磁线圈", "吸取废铁的范围 +24", 3},
    UpgradeInfo{"快充电容", "磁暴充能时间缩短 0.7 秒", 4},
    UpgradeInfo{"增压线圈", "磁暴范围 +16，伤害 +2", 3},
    UpgradeInfo{"轻型履带", "移速 +14", 3},
    UpgradeInfo{"加厚底盘", "耐久上限 +1，修复 2 点", 3},
    UpgradeInfo{"应急维修", "修复 3 点耐久", 0},
};

struct EnemySpec {
    float radius;
    float speed;
    int health;
    int salvage;
    int score;
};
inline constexpr std::array enemy_specs{
    EnemySpec{10, 59, 2, 1, 10},
    EnemySpec{13, 68, 6, 2, 30},
    EnemySpec{14, 46, 9, 3, 45},
    EnemySpec{28, 49, boss_health, 0, 1000},
};

struct Enemy {
    EnemyType type{};
    Vec p{};
    Vec direction{0, 1};
    Vec charge{};
    int health{};
    float entry{0.55f};
    float action{};
    float windup{};
    float rush{};
    float flash{};
    float orbit_guard{};
    bool alternate{};
};
struct Bolt { Vec p, velocity; };
struct Salvage { Vec p; int value; };
struct Spark { Vec p, velocity; float life; bool blue; };

struct Game {
    r36s::GameScreen screen{r36s::GameScreen::Title};
    r36s::GameMenu menu;
    bool quit{};
    bool won{};
    bool choosing{};
    bool selection_ready{};
    bool confirm_ready{};
    bool pulse_queued{};
    bool boss_spawned{};
    std::uint32_t rng{1};
    std::uint32_t effects_rng{1};
    int best{};
    int score{};
    int kills{};
    int hull{6};
    int max_hull{6};
    int scrap{};
    int credit{};
    int level{1};
    int wave{};
    std::size_t next_assault{};
    Vec player{center};
    Vec facing{1, 0};
    Vec recoil{};
    Vec pulse_origin{};
    float elapsed{};
    float carry{};
    float angle{};
    float spawn_in{0.55f};
    float invulnerable{};
    float pulse_cooldown{};
    float pulse_effect{};
    float notice{};
    float shake{};
    float demo_time{};
    std::array<int, upgrades.size()> ranks{};
    std::array<Upgrade, 3> choices{};
    int choice_count{};
    int selected{};
    int choice_direction{};
    std::vector<Enemy> enemies;
    std::vector<Bolt> bolts;
    std::vector<Salvage> salvage;
    std::vector<Spark> sparks;
};

struct Events {
    int kills{};
    int pickups{};
    bool pulse{};
    bool hit{};
    bool upgrade{};
    bool boss{};
    bool ended{};
};

template<typename Enum> constexpr std::size_t index(Enum value)
{
    return static_cast<std::size_t>(value);
}

inline int next_level(const Game &game) { return 6 + game.level * 4; }
inline float pulse_radius(const Game &game) { return 84.0f + game.ranks[index(Upgrade::Amplifier)] * 16.0f; }
inline float pulse_period(const Game &game) { return 5.5f - game.ranks[index(Upgrade::Capacitor)] * 0.7f; }
inline float magnet_radius(const Game &game) { return 37.0f + game.ranks[index(Upgrade::Magnet)] * 24.0f; }

int blade_count(const Game &game);
Vec blade_offset(int blade, float angle);
float length_sq(Vec v);
void start_round(Game &game, std::uint32_t seed);
Events update(Game &game, const r36s::Input &input, float delta, bool autoplay);
bool debug_state(Game &game, std::string_view state);
int self_test();
void render(const Game &game, r36s::Gfx &gfx, const r36s::Clock &clock, bool autoplay);

} // namespace scrap

#endif
