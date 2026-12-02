#ifndef SCRAP_STORM_GAME_HPP
#define SCRAP_STORM_GAME_HPP

#include "r36s_menu.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace scrap {

inline constexpr int width = 640;
inline constexpr int height = 480;
inline constexpr float left = 25;
inline constexpr float top = 77;
inline constexpr float view_width = 590;
inline constexpr float view_height = 344;
inline constexpr float right = left + 2 * view_width;
inline constexpr float bottom = top + 2 * view_height;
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

inline constexpr Vec center{(left + right) / 2, (top + bottom) / 2};

enum class EnemyType { Drone, Ram, Sentry, Boss };
enum class Upgrade { Edge, Rotor, Magnet, Capacitor, Amplifier, Treads, Hull, Repair };
enum class Part { Chassis, Weapon, Equipment };
enum class Supply { Cannon, Shield, Ally, WideOrbit };
enum class Raid { Mixed, Rush, Barrage };
enum class Paint { Factory, Foundry, Salvaged, Patrol };

inline constexpr std::array part_names{"机体", "武器", "装备"};
inline constexpr std::array supply_names{"电弧炮", "防护罩", "僚机", "扩轨器"};
inline constexpr std::array supply_duration{12.0f, 7.0f, 18.0f, 10.0f};
inline constexpr std::array base_condition{6.0f, 1.0f, 3.0f};

struct UpgradeInfo {
    std::string_view name;
    std::string_view description;
    int limit;
};

inline constexpr std::array upgrades{
    UpgradeInfo{"合金刀口", "每片刀片的伤害 +1", 4},
    UpgradeInfo{"高速转子", "刀片转速 +18%", 4},
    UpgradeInfo{"强磁线圈", "吸取废铁的范围 +24", 3},
    UpgradeInfo{"快充电容", "磁暴充能时间缩短 0.7 秒", 4},
    UpgradeInfo{"增压线圈", "磁暴范围 +16，伤害 +2", 3},
    UpgradeInfo{"轻型履带", "移速 +14", 3},
    UpgradeInfo{"加厚底盘", "机体上限 +1，修复 2 级", 3},
    UpgradeInfo{"应急维修", "三个部件各修复 2 级", 0},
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
    float health{};
    float max_health{};
    float entry{0.55f};
    float action{};
    float windup{};
    float rush{};
    float flash{};
    float orbit_guard{};
    bool alternate{};
};
struct Bolt { Vec p, velocity; float life{2.8f}; };
struct Salvage { Vec p; int value; };
struct Spark { Vec p, velocity; float life; bool blue; };
struct SupplyDrop { Vec p; Supply type; float life; };
struct Boost { float life{}, fire_in{}, trace{}; Vec from{}, to{}; };

struct Game {
    r36s::GameScreen screen{r36s::GameScreen::Title};
    r36s::GameMenu menu;
    bool quit{};
    bool choosing{};
    bool selection_ready{};
    bool confirm_ready{};
    bool pulse_queued{};
    bool boss_spawned{};
    bool blades_clockwise{true};
    std::uint32_t rng{1};
    std::uint32_t effects_rng{1};
    int best{};
    int score{};
    int kills{};
    unsigned round{1};
    Paint paint{Paint::Factory};
    Raid raid{Raid::Mixed};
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
    float blade_angle{};
    float ally_angle{};
    float support_angle{};
    float spawn_in{0.55f};
    float supply_in{19.0f};
    float invulnerable{};
    float pulse_cooldown{};
    float pulse_effect{};
    float notice{};
    float round_notice{};
    float shake{};
    float demo_time{};
    float damage_notice{};
    Part damaged_part{Part::Chassis};
    std::array<float, part_names.size()> condition = base_condition;
    std::array<Boost, supply_names.size()> boosts{};
    std::optional<SupplyDrop> supply;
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
    bool advanced{};
    bool supplied{};
    bool blocked{};
    bool ended{};
};

template<typename Enum> constexpr std::size_t index(Enum value)
{
    return static_cast<std::size_t>(value);
}

int blade_capacity(int scrap);
inline int blade_count(const Game &game) { return static_cast<int>(game.condition[index(Part::Weapon)]); }

inline float condition_limit(const Game &game, Part part)
{
    if (part == Part::Weapon) {
        return blade_capacity(game.scrap);
    }
    return base_condition[index(part)] + (part == Part::Chassis ? game.ranks[index(Upgrade::Hull)] : 0);
}

inline float condition_ratio(const Game &game, Part part)
{
    return game.condition[index(part)] / condition_limit(game, part);
}

inline bool pulse_available(const Game &game) { return blade_count(game) > 1 || blade_capacity(game.scrap) == 1; }

inline int next_level(const Game &game) { return 6 + game.level * 4; }
inline float pulse_radius(const Game &game) { return 84.0f + game.ranks[index(Upgrade::Amplifier)] * 16.0f; }
inline float pulse_period(const Game &game)
{
    return 5.5f - game.ranks[index(Upgrade::Capacitor)] * 0.7f +
        1.8f * (1 - condition_ratio(game, Part::Equipment));
}
inline float magnet_radius(const Game &game)
{
    if (game.condition[index(Part::Equipment)] <= 0) {
        return 15;
    }
    return (37.0f + game.ranks[index(Upgrade::Magnet)] * 24.0f) *
        (0.65f + 0.35f * condition_ratio(game, Part::Equipment));
}

inline constexpr float blade_radius(int blade) { return blade < 4 ? 37.0f : 54.0f; }
inline bool wide_orbit_active(const Game &game)
{
    return game.boosts[index(Supply::WideOrbit)].life > 0;
}
inline float blade_radius_scale(const Game &game) { return wide_orbit_active(game) ? 1.5f : 1.0f; }
Vec blade_offset(int blade, float angle, float scale = 1);
float length_sq(Vec v);
Vec camera_origin(Vec player);
Vec ally_position(const Game &game);
void start_run(Game &game, std::uint32_t seed);
Events update(Game &game, const r36s::Input &input, float delta, bool autoplay);
bool debug_state(Game &game, std::string_view state);
int self_test();
void render(const Game &game, r36s::Gfx &gfx, const r36s::Clock &clock, bool autoplay);

} // namespace scrap

#endif
