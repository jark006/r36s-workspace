#ifndef LUNAR_RELAY_GAME_HPP
#define LUNAR_RELAY_GAME_HPP

#include "site.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

namespace lunar {

enum class Upgrade : std::uint8_t { Motor, Battery, Cargo, Lamp, Magnet, Suspension, Gyro, Bumper, Antenna, Radiator };
constexpr int upgrade_count = 10;
constexpr int max_upgrade_level = 3;

struct UpgradeInfo {
    std::string_view name;
    std::string_view description;
};

std::array<UpgradeInfo, upgrade_count> upgrade_infos();
int upgrade_cost(int next_level);

struct Profile {
    std::array<std::uint8_t, upgrade_count> upgrades{};
    int salvage{};
    std::uint16_t cleared{};
    std::array<std::uint8_t, site_count> grades{};
    std::array<std::uint8_t, site_count> medals{};
    int endless_best{};
    int dives{};
    bool ending_seen{};
    bool full_resolution{};

    bool operator==(const Profile &) const = default;
};

constexpr int profile_bytes = 60;
std::array<std::byte, profile_bytes> encode_profile(const Profile &profile);
std::optional<Profile> decode_profile(std::span<const std::byte> bytes);
Profile load_profile(const std::filesystem::path &path);
bool save_profile(const std::filesystem::path &path, const Profile &profile);

int unlocked_sites(const Profile &profile);

enum class Phase : std::uint8_t { Title, SiteSelect, Upgrades, Play, Pause, Results, Ending };
enum class Dialog : std::uint8_t { None, Help, Restart, Abandon, Quit, Endless, Settings };
enum class MenuAction : std::uint8_t {
    Continue, SiteSelect, Upgrades, Endless, Help, Settings, ToggleResolution, Restart, Title, Quit, Back, Confirm,
    Start, Next, Retry, Ending
};
struct MenuEntry {
    MenuAction action;
    std::string_view label;
};
struct Menu {
    Dialog dialog{};
    std::size_t selection{};
    std::size_t dialog_selection{};
    int held_direction{};
    float repeat_after{};

    std::size_t selected() const { return dialog == Dialog::None ? selection : dialog_selection; }
};

struct Events {
    bool pickup{};
    bool deliver{};
    bool online{};
    bool warning{};
    bool flare{};
    bool quake{};
    bool probe{};
    bool salvage{};
    bool ui_move{};
    bool ui_confirm{};
    bool ui_back{};
    bool drop{};
    bool fail{};
    bool win{};
    bool upgrade{};
    bool dust{};
    bool cold{};
    bool storm{};
    bool low_time{};
};

struct Camera {
    float yaw{};
    float pitch{0.42f};
};

struct CameraPose {
    Vec3 eye;
    Vec3 target;
};

constexpr float camera_distance = 6.8f;
constexpr float camera_min_pitch = 0.16f;
constexpr float camera_max_pitch = 1.15f;
constexpr int cargo_slots = 8;
constexpr int medal_count = 3;
constexpr std::array<std::string_view, medal_count> medal_names{"零碰撞", "全废料", "无损伤"};
constexpr std::array<std::string_view, 5> grade_names{"—", "C", "B", "A", "S"};

struct Game {
    Phase phase{Phase::Title};
    Profile profile;
    Menu menu;
    bool quit_requested{};
    float time{};
    std::string_view notice{};
    float notice_time{};

    int site_index{};
    int endless_sector{1};
    int endless_score{0};
    std::optional<World> world;

    Vec3 rover{};
    float yaw{};
    float pitch{};
    float roll{};
    Camera camera;
    float charge{1};
    bool boosting{};
    bool moving{};
    float stun{};
    std::array<CellKind, cargo_slots> cargo{};
    int cargo_count{};
    std::vector<bool> collected;
    std::vector<int> delivered;
    std::vector<bool> salvage_taken;
    std::vector<Cell> dropped;
    float remaining{};
    float budget{};
    float mission_time{};
    int hits{};
    int damage{};
    int salvage_got{};
    int warning_pulse{};
    int target_mode{};

    float flare_timer{};
    bool flare_active{};
    float flare_left{};
    float quake_timer{};
    bool quake_active{};
    float quake_radius{};
    Vec3 quake_center{};
    float storm_timer{};
    bool storm_active{};
    float storm_left{};
    bool was_dust{};
    bool was_cold{};
    bool quake_hit{};
    bool low_time_warned{};
    Rng hazard_rng{1};
    std::vector<float> probe_cooldown;
    Phase upgrade_return{Phase::Title};

    bool won{};
    int grade{};
    std::array<bool, medal_count> medals{};
    int earned{};
    bool first_clear{};
    float shake{};
    float title_yaw{};

    std::vector<Vec3> route;
    std::size_t route_index{};
    Vec3 route_goal{};
    bool route_goal_valid{};
    float replan{};
    Vec3 last_progress{};
    float stuck_time{};
    float escape_time{};
    Vec3 escape_direction{};
    int escape_sign{1};
    int stuck_count{};

    int capacity() const;
    int speed_level() const { return profile.upgrades[static_cast<std::size_t>(Upgrade::Motor)]; }
    int heavy_count() const;
    int volatile_count() const;
    int online_towers() const;
    int delivered_total() const;
    bool in_dust() const;
    bool in_cold() const;
    float flare_warning() const;
    bool site_unlocked(int index) const;
    float dust_factor() const;
    float pickup_radius() const;
};

void start_site(Game &game, int index, bool count_dive = true);
void start_endless(Game &game, int sector);
void update(Game &game, const r36s::Input &input, float delta);
Events update_game(Game &game, const r36s::Input &input, float delta);
r36s::Input autopilot(const Game &game);
void debug_state(Game &game, std::string_view state);
CameraPose camera_pose(const Game &game);
std::span<const MenuEntry> menu_entries(const Game &game);
Vec3 probe_position(const Game &game, std::size_t index);
Vec3 target_position(const Game &game, bool tower, int index);
void complete_mission(Game &game);
bool game_self_test();

} // namespace lunar

#endif
