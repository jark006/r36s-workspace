#ifndef DEEP_SALVAGE_GAME_HPP
#define DEEP_SALVAGE_GAME_HPP

#include "r36s_runtime.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace salvage {

inline constexpr int screen_width = 640;
inline constexpr int screen_height = 480;
inline constexpr float world_width = 1800.0f;
inline constexpr int max_upgrade = 3;

struct Vec {
    float x{};
    float y{};
    Vec operator+(Vec other) const { return {x + other.x, y + other.y}; }
    Vec operator-(Vec other) const { return {x - other.x, y - other.y}; }
    Vec operator*(float factor) const { return {x * factor, y * factor}; }
};
float distance(Vec a, Vec b);

struct Profile {
    int credits{};
    int oxygen_level{};
    int cargo_level{};
    int engine_level{};
    int relics{};
    int dives{};
    int best_haul{};
    int earnings{};
    bool operator==(const Profile &) const = default;
};
using SaveBytes = std::array<std::byte, 44>;
SaveBytes encode_profile(const Profile &profile);
std::optional<Profile> decode_profile(std::span<const std::byte> bytes);
Profile load_profile(const std::filesystem::path &path);
bool save_profile(const std::filesystem::path &path, const Profile &profile);

enum class State { Title, Harbor, Dive, Pause, Result, Help };
enum class LootKind { Scrap, Pearl, Crate, Relic, Air };
enum class EndReason { Docked, Oxygen, Hull, Abandoned };
enum class Upgrade { Oxygen, Cargo, Engine };

struct LootInfo {
    std::string_view name;
    int weight;
    int value;
};
LootInfo loot_info(LootKind kind, int site);
std::string_view site_name(int site);
std::string_view relic_name(int site);
float sea_floor(int site);
float oxygen_capacity(const Profile &profile);
int cargo_capacity(const Profile &profile);
float cruise_speed(const Profile &profile, int weight);
int upgrade_cost(const Profile &profile, Upgrade upgrade);
bool site_unlocked(const Profile &profile, int site);
bool buy_upgrade(Profile &profile, Upgrade upgrade);

struct Obstacle {
    float x;
    float y;
    float w;
    float h;
    bool wreck{};
};
struct Loot {
    Vec pos;
    LootKind kind;
    bool available{true};
};
struct Cargo {
    LootKind kind;
    std::size_t origin;
};
struct Hazard {
    Vec anchor;
    Vec pos;
    float phase;
    bool jelly;
};
struct Particle {
    Vec pos;
    Vec velocity;
    float life;
    float initial_life;
    bool gold;
};
struct Events {
    int pickups{};
    bool dropped{};
    bool hit{};
    bool sonar{};
    bool warning{};
    bool departed{};
    bool settled{};
    bool upgraded{};
    bool profile_changed{};
};

struct Game {
    State state{State::Title};
    State help_return{State::Title};
    Profile profile;
    int site{};
    int selection{};
    int menu_direction{};
    float menu_repeat{};
    bool abandon_confirm{};
    bool quit{};
    Vec ship{240, 140};
    Vec velocity;
    Vec camera;
    Vec dock{240, 140};
    float oxygen{};
    float hull{100};
    float invulnerable{};
    float sonar_time{};
    float sonar_cooldown{};
    float warning_cooldown{};
    float elapsed{};
    float animation{};
    float menu_time{};
    float bubble_timer{};
    float facing{1};
    bool boosting{};
    bool low_oxygen{};
    bool return_recommended{};
    bool auto_return{};
    std::uint32_t random_state{0x51a1a9eu};
    int haul{};
    int cargo_weight{};
    int deepest{};
    int sold_items{};
    int new_relics{};
    EndReason end_reason{EndReason::Docked};
    std::string notice;
    float notice_time{};
    std::vector<Obstacle> obstacles;
    std::vector<Loot> loot;
    std::vector<Cargo> cargo;
    std::vector<Hazard> hazards;
    std::vector<Particle> particles;
};

void start_dive(Game &game);
Events game_update(Game &game, const r36s::Input &input, float delta, bool autoplay);
void debug_state(Game &game, std::string_view state);
bool ship_blocked(const Game &game, Vec pos);
std::optional<std::size_t> nearest_loot(const Game &game, float radius);
int cargo_value(const Game &game);
float return_seconds(const Game &game);
Vec current_at(const Game &game, Vec pos);
int game_self_test();

} // namespace salvage
#endif
