#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace lunar {

using r36s::Action;
using r36s::Input;

constexpr float rover_radius = 0.52f;
constexpr float pickup_radius = 0.84f;
constexpr float pad_radius = 1.32f;

static float distance_squared(Vec3 a, Vec3 b)
{
    const Vec3 difference = a - b;
    return r36s::dot(difference, difference);
}

static bool traversable(Vec3 point)
{
    if (std::abs(point.x) > field_x || std::abs(point.z) > field_z) {
        return false;
    }
    return std::ranges::none_of(rocks, [point](const Rock &rock) {
        const float limit = rock.radius + rover_radius;
        return distance_squared(point, rock.center) < limit * limit;
    });
}

int Game::count() const
{
    return static_cast<int>(std::ranges::count(collected, true));
}

static float camera_boom(Vec3 target, Vec3 direction)
{
    float distance = camera_distance;
    // Shorten the boom before it enters a boulder, keeping the rover visible.
    constexpr float clearance = 0.24f;
    const float a = direction.x * direction.x + direction.z * direction.z;
    for (const Rock &rock : rocks) {
        const Vec3 offset = target - rock.center;
        const float radius = rock.radius + clearance;
        const float b = offset.x * direction.x + offset.z * direction.z;
        const float c = offset.x * offset.x + offset.z * offset.z - radius * radius;
        const float discriminant = b * b - a * c;
        if (discriminant < 0) {
            continue;
        }
        const float entry = (-b - std::sqrt(discriminant)) / a;
        const float exit = (-b + std::sqrt(discriminant)) / a;
        const float top = (rock.height + clearance - target.y) / direction.y;
        if (entry >= 0 && entry <= std::min(exit, top)) {
            distance = std::min(distance, std::max(0.30f, entry - clearance));
        }
    }
    return distance;
}

CameraPose camera_pose(const Game &game)
{
    const Vec3 target = game.rover + Vec3{0, 0.85f, 0};
    float pitch = game.camera.pitch;
    for (;;) {
        const float horizontal = std::cos(pitch);
        const Vec3 direction{std::sin(game.camera.yaw) * horizontal, std::sin(pitch),
                             std::cos(game.camera.yaw) * horizontal};
        const float distance = camera_boom(target, direction);
        if (distance >= 2.5f || pitch >= 1.48f) {
            return {target + direction * distance, target};
        }
        // Lift over nearby rocks rather than putting the eye inside the rover.
        pitch = std::min(1.48f, pitch + 0.15f);
    }
}

std::span<const MenuEntry> menu_entries(const Game &game)
{
    using enum MenuAction;
    static constexpr std::array title{MenuEntry{Start, "开始任务"}, MenuEntry{Controls, "操作说明"},
                                      MenuEntry{Exit, "退出游戏"}};
    static constexpr std::array pause{MenuEntry{Continue, "继续任务"}, MenuEntry{Restart, "重新开始"},
                                      MenuEntry{Controls, "操作说明"}, MenuEntry{Title, "返回主菜单"}};
    static constexpr std::array result{MenuEntry{Start, "再试一次"}, MenuEntry{Title, "返回主菜单"},
                                       MenuEntry{Exit, "退出游戏"}};
    static constexpr std::array success{MenuEntry{Start, "再玩一次"}, result[1], result[2]};
    static constexpr std::array instructions{MenuEntry{Back, "返回"}};
    static constexpr std::array confirm_restart{MenuEntry{Back, "取消"}, MenuEntry{Confirm, "重新开始"}};
    static constexpr std::array confirm_abandon{MenuEntry{Back, "取消"}, MenuEntry{Confirm, "返回主菜单"}};

    switch (game.menu.dialog) {
    case MenuDialog::Controls: return instructions;
    case MenuDialog::Restart: return confirm_restart;
    case MenuDialog::Abandon: return confirm_abandon;
    case MenuDialog::None: break;
    }
    switch (game.phase) {
    case Phase::Title: return title;
    case Phase::Pause: return pause;
    case Phase::Won: return success;
    case Phase::Lost: return result;
    case Phase::Play: return {};
    }
    return {};
}

static void open_dialog(Menu &menu, MenuDialog dialog)
{
    menu.dialog = dialog;
    menu.dialog_selection = 0;
    menu.held_direction = 0;
}

static void move_menu(Menu &menu, const Input &input, float delta, std::size_t rows)
{
    if (rows < 2) {
        return;
    }
    const int direction = input.move_y < -0.55f ? -1 : input.move_y > 0.55f ? 1 : 0;
    if (direction == 0) {
        menu.held_direction = 0;
        return;
    }
    if (menu.held_direction == direction) {
        menu.repeat_after -= delta;
        if (menu.repeat_after > 0) {
            return;
        }
        menu.repeat_after = 0.11f;
    } else {
        menu.held_direction = direction;
        menu.repeat_after = 0.33f;
    }
    auto &selected = menu.dialog == MenuDialog::None ? menu.selection : menu.dialog_selection;
    selected = direction < 0 ? (selected + rows - 1) % rows : (selected + 1) % rows;
}

static void update_menu(Game &game, const Input &input, float delta)
{
    if (input.pressed[Action::Back]) {
        if (game.menu.dialog != MenuDialog::None) {
            open_dialog(game.menu, MenuDialog::None);
        } else if (game.phase == Phase::Pause) {
            game.phase = Phase::Play;
        } else if (game.phase != Phase::Title) {
            game = Game{};
        }
        return;
    }
    if (game.phase == Phase::Pause && game.menu.dialog == MenuDialog::None &&
        input.pressed[Action::Pause]) {
        game.phase = Phase::Play;
        return;
    }

    const auto entries = menu_entries(game);
    move_menu(game.menu, input, delta, entries.size());
    if (!input.pressed[Action::Confirm]) {
        return;
    }
    switch (entries[game.menu.selected()].action) {
    case MenuAction::Start:
        game = Game{.phase = Phase::Play};
        break;
    case MenuAction::Continue:
        game.phase = Phase::Play;
        break;
    case MenuAction::Restart:
        open_dialog(game.menu, MenuDialog::Restart);
        break;
    case MenuAction::Controls:
        open_dialog(game.menu, MenuDialog::Controls);
        break;
    case MenuAction::Title:
        if (game.phase == Phase::Pause) {
            open_dialog(game.menu, MenuDialog::Abandon);
        } else {
            game = Game{};
        }
        break;
    case MenuAction::Exit:
        game.quit_requested = true;
        break;
    case MenuAction::Back:
        open_dialog(game.menu, MenuDialog::None);
        break;
    case MenuAction::Confirm:
        game = Game{.phase = game.menu.dialog == MenuDialog::Restart ? Phase::Play : Phase::Title};
        break;
    }
}

static void drive(Game &game, const Input &input, float delta)
{
    const float c = std::cos(game.camera.yaw);
    const float s = std::sin(game.camera.yaw);
    Vec3 direction{input.move_x * c + input.move_y * s, 0,
                   -input.move_x * s + input.move_y * c};
    const float magnitude = r36s::length(direction);
    if (magnitude > 1) {
        direction = direction * (1.0f / magnitude);
    }
    const bool boost_requested = magnitude > 0 && input.down[Action::Confirm];
    game.boosting = boost_requested && game.charge > 0;
    const float boost_time = game.boosting ? std::min(delta, game.charge / 0.48f) : 0.0f;
    game.charge = boost_requested ? std::max(0.0f, game.charge - boost_time * 0.48f)
                                  : std::min(1.0f, game.charge + delta * 0.28f);
    if (magnitude > 0) {
        const float goal = std::atan2(-direction.x, -direction.z);
        const float turn = std::remainder(goal - game.yaw, 2.0f * std::numbers::pi_v<float>);
        game.yaw += std::clamp(turn, -12.0f * delta, 12.0f * delta);
    }
    const Vec3 movement = direction * (4.6f * delta + 3.6f * boost_time);
    const int steps = std::max(1, static_cast<int>(std::ceil(delta * 60.0f)));
    const Vec3 step = movement * (1.0f / static_cast<float>(steps));
    for (int index = 0; index < steps; ++index) {
        const Vec3 sideways = game.rover + Vec3{step.x, 0, 0};
        if (traversable(sideways)) {
            game.rover = sideways;
        }
        const Vec3 forward = game.rover + Vec3{0, 0, step.z};
        if (traversable(forward)) {
            game.rover = forward;
        }
    }
}

void update(Game &game, const Input &input, float delta)
{
    if (game.phase != Phase::Play) {
        if (game.phase != Phase::Pause) {
            game.time += delta;
        }
        update_menu(game, input, delta);
        return;
    }
    if (input.pressed[Action::Pause]) {
        game.phase = Phase::Pause;
        game.menu = {};
        game.boosting = false;
        return;
    }

    const float active_delta = std::min(delta, game.remaining);
    game.time += active_delta;
    game.remaining -= active_delta;
    game.camera.yaw = std::remainder(game.camera.yaw - input.look_x * 2.25f * active_delta,
                                     2.0f * std::numbers::pi_v<float>);
    game.camera.pitch = std::clamp(game.camera.pitch + input.look_y * 1.35f * active_delta,
                                   camera_min_pitch, camera_max_pitch);
    drive(game, input, active_delta);
    for (std::size_t index = 0; index < cells.size(); ++index) {
        if (distance_squared(game.rover, cells[index]) < pickup_radius * pickup_radius) {
            game.collected[index] = true;
        }
    }
    if (game.count() == static_cast<int>(cells.size()) &&
        distance_squared(game.rover, pad) < pad_radius * pad_radius) {
        game.phase = Phase::Won;
    } else if (game.remaining <= 0) {
        game.phase = Phase::Lost;
    }
    if (game.phase != Phase::Play) {
        game.menu = {};
        game.boosting = false;
    }
}

Input autopilot(const Game &game)
{
    Input input;
    if (game.phase == Phase::Title && game.menu.dialog == MenuDialog::None && game.menu.selection == 0) {
        input.pressed[Action::Confirm] = true;
    } else if (game.phase == Phase::Play) {
        const auto next = std::ranges::find(game.collected, false);
        const Vec3 destination = next == game.collected.end()
            ? pad : cells[static_cast<std::size_t>(next - game.collected.begin())];
        const Vec3 direction = r36s::normalized(destination - game.rover);
        const float c = std::cos(game.camera.yaw);
        const float s = std::sin(game.camera.yaw);
        input.move_x = direction.x * c - direction.z * s;
        input.move_y = direction.x * s + direction.z * c;
        input.down[Action::Confirm] = game.charge > 0.20f &&
            distance_squared(game.rover, destination) > 9.0f;
    }
    return input;
}

void debug_state(Game &game, std::string_view state)
{
    if (state == "play" || state == "pause" || state == "fx" || state == "over") {
        game.phase = Phase::Play;
    }
    if (state == "pause") {
        game.phase = Phase::Pause;
    } else if (state == "over") {
        game.phase = Phase::Won;
        game.collected.fill(true);
        game.remaining = 12;
    } else if (state == "fx") {
        game.rover = {-7.0f, 0, 2.0f};
        game.collected[0] = true;
        game.yaw = -0.85f;
        game.remaining = 25;
        game.charge = 0.54f;
        game.boosting = true;
    } else if (state == "help") {
        game.menu.dialog = MenuDialog::Controls;
    } else if (state == "lost") {
        game.phase = Phase::Lost;
        game.remaining = 0;
    }
}

static bool expect(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "game self-test: %s\n", message);
    }
    return condition;
}

static bool menu_self_test()
{
    Game game;
    const auto press = [&game](Action action) {
        Input input;
        input.pressed[action] = true;
        update(game, input, 0.016f);
    };
    const auto move = [&game](float direction) {
        update(game, {}, 0.016f);
        Input input;
        input.move_y = direction;
        update(game, input, 0.016f);
    };

    move(-1);
    bool ok = expect(game.menu.selected() == 2, "title menu wraps up to Exit");
    move(1);
    move(1);
    press(Action::Confirm);
    ok &= expect(game.menu.dialog == MenuDialog::Controls, "open controls from title");
    press(Action::Back);
    ok &= expect(game.menu.dialog == MenuDialog::None && game.menu.selected() == 1,
                 "back from controls restores the title selection");
    move(-1);
    press(Action::Confirm);
    game.remaining = 18;
    game.collected[0] = true;
    game.boosting = true;
    press(Action::Pause);
    ok &= expect(game.phase == Phase::Pause && !game.boosting, "pause clears the boost effect");
    move(1);
    press(Action::Confirm);
    ok &= expect(game.menu.dialog == MenuDialog::Restart && game.menu.selected() == 0,
                 "restart confirmation defaults to cancel");
    press(Action::Confirm);
    ok &= expect(game.phase == Phase::Pause && game.remaining == 18 && game.count() == 1,
                 "cancel preserves the paused mission");
    press(Action::Back);
    ok &= expect(game.phase == Phase::Play && game.remaining == 18, "back resumes from pause");

    press(Action::Pause);
    move(1);
    press(Action::Confirm);
    move(1);
    press(Action::Confirm);
    ok &= expect(game.phase == Phase::Play && game.remaining == mission_seconds && game.count() == 0,
                 "confirmed restart resets the mission");
    press(Action::Pause);
    move(-1);
    press(Action::Confirm);
    move(1);
    press(Action::Confirm);
    ok &= expect(game.phase == Phase::Title, "confirmed abandon returns to the title");
    move(-1);
    press(Action::Confirm);
    ok &= expect(game.quit_requested, "title exit requests process exit");

    game = Game{.phase = Phase::Lost};
    press(Action::Confirm);
    ok &= expect(game.phase == Phase::Play && game.remaining == mission_seconds,
                 "retry starts a new mission after timeout");
    game.phase = Phase::Won;
    press(Action::Back);
    ok &= expect(game.phase == Phase::Title, "back from results returns to the title");
    return ok;
}

static bool camera_self_test()
{
    Game game{.phase = Phase::Play};
    const CameraPose initial = camera_pose(game);
    Input input;
    input.move_x = 1;
    update(game, input, 0.10f);
    const CameraPose followed = camera_pose(game);
    bool ok = expect(r36s::length((followed.eye - initial.eye) - (game.rover - pad)) < 0.001f &&
                     game.camera.yaw == 0 && game.yaw < 0,
                     "camera follows translation without turning with the rover");

    const Vec3 parked = game.rover;
    input = {};
    input.look_x = 1;
    input.look_y = -1;
    update(game, input, 0.20f);
    ok &= expect(distance_squared(game.rover, parked) == 0 && game.camera.yaw < 0 &&
                 game.camera.pitch < Camera{}.pitch,
                 "right stick looks right and up without moving the rover");
    const Camera held = game.camera;
    update(game, {}, 0.10f);
    ok &= expect(game.camera.yaw == held.yaw && game.camera.pitch == held.pitch,
                 "released right stick preserves the view");

    game = Game{.phase = Phase::Play};
    game.camera.yaw = -std::numbers::pi_v<float> / 2;
    input = {};
    input.move_y = -1;
    update(game, input, 0.10f);
    ok &= expect(std::abs(game.rover.x - 0.46f) < 0.001f && std::abs(game.rover.z - pad.z) < 0.001f,
                 "forward follows a view rotated ninety degrees right");
    const Vec3 forward = game.rover;
    input.move_x = 1;
    input.move_y = 0;
    update(game, input, 0.10f);
    ok &= expect(std::abs(game.rover.x - forward.x) < 0.001f &&
                 std::abs(game.rover.z - forward.z - 0.46f) < 0.001f,
                 "strafe follows camera right");

    game = Game{.phase = Phase::Play};
    input.move_y = -1;
    update(game, input, 0.10f);
    ok &= expect(std::abs(r36s::length(game.rover - pad) - 0.46f) < 0.001f,
                 "diagonal movement does not increase speed");
    input = {};
    input.look_y = 1;
    for (int frame = 0; frame < 20; ++frame) {
        update(game, input, 0.25f);
    }
    ok &= expect(game.camera.pitch == camera_max_pitch, "downward pitch is limited");
    input.look_y = -1;
    for (int frame = 0; frame < 20; ++frame) {
        update(game, input, 0.25f);
    }
    ok &= expect(game.camera.pitch == camera_min_pitch && camera_pose(game).eye.y > 0.85f,
                 "upward pitch stays above the ground");

    input = {};
    input.pressed[Action::Pause] = true;
    update(game, input, 0.016f);
    const Camera paused = game.camera;
    input = {};
    input.look_x = 1;
    input.look_y = 1;
    update(game, input, 0.25f);
    ok &= expect(game.camera.yaw == paused.yaw && game.camera.pitch == paused.pitch,
                 "pause freezes the view");

    game = Game{.phase = Phase::Play, .rover = {1.2f, 0, 3.4f}};
    game.camera.yaw = std::numbers::pi_v<float>;
    const CameraPose blocked = camera_pose(game);
    ok &= expect(r36s::length(blocked.eye - blocked.target) < camera_distance &&
                 r36s::length(blocked.eye - blocked.target) >= 2.5f &&
                 blocked.eye.z > rocks[3].center.z + rocks[3].radius,
                 "boulder shortens the boom before it blocks the rover");
    game.rover.z = 1.10f;
    const CameraPose nearby = camera_pose(game);
    ok &= expect(r36s::length(nearby.eye - nearby.target) >= 2.5f && nearby.eye.y > rocks[3].height,
                 "camera lifts above close rocks without entering the rover");

    game = Game{.phase = Phase::Play};
    game.camera.yaw = 1.7f;
    for (int frame = 0; frame < 2000 && game.phase == Phase::Play; ++frame) {
        input = autopilot(game);
        input.look_x = 0.65f;
        update(game, input, 0.016f);
    }
    ok &= expect(game.phase == Phase::Won && game.count() == static_cast<int>(cells.size()),
                 "autopilot completes the mission while the view rotates");
    input = {};
    input.pressed[Action::Confirm] = true;
    update(game, input, 0.016f);
    ok &= expect(game.phase == Phase::Play && game.camera.yaw == 0 &&
                 game.camera.pitch == Camera{}.pitch, "retry resets the view");
    return ok;
}

bool game_self_test()
{
    Game game;
    update(game, autopilot(game), 0.016f);
    bool ok = expect(game.phase == Phase::Play, "confirm starts the mission");
    Input pause;
    pause.pressed[Action::Pause] = true;
    update(game, pause, 0.25f);
    update(game, {}, 0.25f);
    ok &= expect(game.phase == Phase::Pause && game.remaining == mission_seconds,
                 "pause freezes the clock");
    update(game, pause, 0.016f);
    for (int frame = 0; frame < 2000 && game.phase == Phase::Play; ++frame) {
        update(game, autopilot(game), 0.016f);
    }
    ok &= expect(game.phase == Phase::Won && game.count() == static_cast<int>(cells.size()),
                 "autopilot recovers every cell and returns");
    Game collision{.phase = Phase::Play, .rover = {1.2f, 0, 2.0f}};
    Input drive_input;
    drive_input.move_y = -1;
    drive_input.down[Action::Confirm] = true;
    for (int i = 0; i < 12; ++i) {
        update(collision, drive_input, 0.25f);
    }
    ok &= expect(collision.rover.z > 1.0f && collision.rover.z < 1.2f,
                 "boost cannot pass through a rock");
    ok &= expect(collision.charge == 0, "holding boost empties the reserve");
    update(collision, {}, 0.25f);
    ok &= expect(collision.charge > 0, "releasing boost restores charge");
    collision.remaining = 0.01f;
    update(collision, {}, 0.02f);
    ok &= expect(collision.phase == Phase::Lost && collision.remaining == 0, "mission expires");
    return camera_self_test() && menu_self_test() && ok;
}

} // namespace lunar
