#ifndef LUNAR_RELAY_GAME_HPP
#define LUNAR_RELAY_GAME_HPP

#include "r36s_runtime.hpp"

namespace lunar {

using r36s::Vec3;

constexpr float mission_seconds = 32.0f;
constexpr float field_x = 12.5f;
constexpr float field_z = 8.6f;
constexpr Vec3 pad{0, 0, 6.8f};
constexpr std::array cells{
    Vec3{-9.5f, 0, 4.4f}, Vec3{-9.0f, 0, -5.8f}, Vec3{0, 0, -6.4f},
    Vec3{9.8f, 0, -4.8f}, Vec3{9.4f, 0, 4.7f},
};

struct Rock {
    Vec3 center;
    float radius;
    float height;
    float yaw;
};

constexpr std::array rocks{
    Rock{{-5.3f, 0, -0.6f}, 1.38f, 2.3f, 0.30f},
    Rock{{-4.0f, 0, -3.6f}, 0.94f, 1.6f, 1.05f},
    Rock{{-2.7f, 0, 3.5f}, 1.45f, 2.2f, 0.65f},
    Rock{{1.2f, 0, -1.1f}, 1.67f, 2.8f, 0.05f},
    Rock{{5.1f, 0, -2.8f}, 1.17f, 1.9f, 2.10f},
    Rock{{6.3f, 0, 1.0f}, 1.31f, 2.1f, 0.75f},
};

enum class Phase { Title, Play, Pause, Won, Lost };
enum class MenuDialog { None, Controls, Restart, Abandon };
enum class MenuAction { Start, Continue, Restart, Controls, Title, Exit, Back, Confirm };

struct MenuEntry {
    MenuAction action;
    std::string_view label;
};

struct Menu {
    MenuDialog dialog{};
    std::size_t selection{};
    std::size_t dialog_selection{};
    int held_direction{};
    float repeat_after{};

    std::size_t selected() const { return dialog == MenuDialog::None ? selection : dialog_selection; }
};

constexpr float camera_distance = 6.8f;
constexpr float camera_min_pitch = 0.16f;
constexpr float camera_max_pitch = 1.15f;

struct Camera {
    float yaw{};
    float pitch{0.42f};
};

struct CameraPose {
    Vec3 eye;
    Vec3 target;
};

struct Game {
    Phase phase{Phase::Title};
    Vec3 rover{pad};
    float yaw{};
    Camera camera{};
    float remaining{mission_seconds};
    float charge{1};
    float time{};
    bool boosting{};
    std::array<bool, cells.size()> collected{};
    Menu menu{};
    bool quit_requested{};
    int count() const;
};

std::span<const MenuEntry> menu_entries(const Game &game);
CameraPose camera_pose(const Game &game);
void update(Game &game, const r36s::Input &input, float delta);
r36s::Input autopilot(const Game &game);
void debug_state(Game &game, std::string_view state);
bool game_self_test();

} // namespace lunar

#endif
