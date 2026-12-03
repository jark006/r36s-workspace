#include "game.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

namespace lunar {
namespace {

constexpr float step_time = 1.0f / 60.0f;
int failures = 0;

void check(bool condition, std::string_view message)
{
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "game self-test: %.*s\n", static_cast<int>(message.size()), message.data());
    }
}

float ground(Vec3 a, Vec3 b)
{
    return std::hypot(a.x - b.x, a.z - b.z);
}

void place(Game &game, Vec3 point)
{
    game.rover = point;
    game.rover.y = game.world->height(point.x, point.z);
}

Game mission(int index)
{
    Game game;
    start_site(game, index, false);
    return game;
}

void run_frames(Game &game, int frames, r36s::Input input = {})
{
    for (int frame = 0; frame < frames; ++frame) {
        update_game(game, input, step_time);
    }
}

r36s::Input movement(float move_x, float move_y, float look_x = 0.0f, float look_y = 0.0f)
{
    r36s::Input input;
    input.move_x = move_x;
    input.move_y = move_y;
    input.look_x = look_x;
    input.look_y = look_y;
    return input;
}

r36s::Input pressed(r36s::Action action)
{
    r36s::Input input;
    input.pressed[action] = true;
    return input;
}

void world_tests()
{
    for (int index = 0; index < site_count; ++index) {
        const Site &site = sites[static_cast<std::size_t>(index)];
        const std::string label{site.name};
        const World world{site};
        check(world.targets_reachable(), label + ": every target is reachable");
        check(std::abs(world.height(world.pad.x, world.pad.z)) < 0.01f, label + ": the landing pad is flat");
        check(world.in_bounds(world.pad), label + ": the landing pad is inside the map");
        check(world.towers().size() == static_cast<std::size_t>(site.towers), label + ": tower count matches the site");
        check(world.cells().size() == static_cast<std::size_t>(site.towers * site.cells_per_tower),
              label + ": cell count matches the site");
        check(world.salvage().size() == static_cast<std::size_t>(site.salvage), label + ": salvage count matches the site");
        for (const Tower &tower : world.towers()) {
            const std::vector<Vec3> route = world.path(world.pad, tower.position);
            check(!route.empty(), label + ": a route leads from the pad to every tower");
            check(route.empty() || ground(route.back(), tower.position) < 3.0f, label + ": tower routes end at the tower");
            check(world.in_shade(tower.position), label + ": towers cast flare shade");
            bool open = true;
            for (const Vec3 point : route) {
                open = open && world.traversable(point);
            }
            check(open, label + ": tower routes stay on open ground");
        }
        if (!world.cells().empty()) {
            check(!world.path(world.pad, world.cells().front().position).empty(), label + ": a route leads to the cells");
        }
        const World again{site};
        check(ground(again.towers().front().position, world.towers().front().position) < 0.01f &&
                  ground(again.cells().front().position, world.cells().front().position) < 0.01f,
              label + ": world generation is deterministic");
    }
    for (int sector = 1; sector <= 8; ++sector) {
        const World world{endless_site(sector)};
        const std::string label = "endless sector " + std::to_string(sector);
        check(world.targets_reachable(), label + ": every target is reachable");
        for (const Tower &tower : world.towers()) {
            check(!world.path(world.pad, tower.position).empty(), label + ": a route leads to every tower");
        }
    }
}

void profile_tests()
{
    Profile profile;
    profile.upgrades = {1, 2, 3, 0, 1, 2, 0, 1, 2, 3};
    profile.salvage = 4321;
    profile.cleared = 0x155;
    profile.grades = {4, 3, 2, 1, 0, 4, 3, 2, 1, 0};
    profile.medals = {7, 6, 5, 4, 3, 2, 1, 0, 7, 1};
    profile.endless_best = 12;
    profile.dives = 34;
    profile.ending_seen = true;
    profile.full_resolution = true;

    const auto bytes = encode_profile(profile);
    const auto decoded = decode_profile(bytes);
    check(decoded.has_value(), "profile record decodes");
    check(decoded && *decoded == profile, "profile round trip preserves every field");

    auto corrupt = bytes;
    corrupt[20] = std::byte{0x5a};
    check(!decode_profile(corrupt).has_value(), "profile rejects a corrupted checksum");
    check(!decode_profile(std::span{bytes}.first<profile_bytes - 1>()).has_value(), "profile rejects a short record");

    auto forged = encode_profile(Profile{});
    forged[8] = std::byte{9};
    std::uint32_t sum = 2166136261u;
    for (std::size_t index = 0; index < 56; ++index) {
        sum = (sum ^ std::to_integer<std::uint32_t>(forged[index])) * 16777619u;
    }
    for (std::size_t index = 0; index < 4; ++index) {
        forged[56 + index] = static_cast<std::byte>((sum >> (index * 8)) & 255u);
    }
    check(!decode_profile(forged).has_value(), "profile rejects an out-of-range upgrade level");

    const auto path = std::filesystem::temp_directory_path() / "r36s-lunar-relay-selftest.sav";
    std::error_code error;
    std::filesystem::remove(path, error);
    check(save_profile(path, profile), "profile save writes a record");
    check(load_profile(path) == profile, "profile file round trip preserves every field");
    std::filesystem::remove(path, error);

    check(unlocked_sites(Profile{}) == 1, "a fresh profile unlocks only the first site");
    Profile cleared;
    cleared.cleared = 0x1f;
    check(unlocked_sites(cleared) == 6, "clearing five sites unlocks the sixth site and endless mode");
}

void cargo_tests()
{
    Game game = mission(0);
    check(game.capacity() == 2, "the cargo bay starts with two slots");
    game.profile.upgrades[static_cast<std::size_t>(Upgrade::Cargo)] = 3;
    check(game.capacity() == 5, "cargo upgrades add slots");

    const r36s::Input forward = movement(0, 1);
    Game light = mission(0);
    const Vec3 start = light.rover;
    run_frames(light, 30, forward);
    const float light_distance = ground(light.rover, start);
    check(light_distance > 2.0f, "the rover drives away from the pad");

    Game heavy = mission(0);
    heavy.cargo[0] = CellKind::Heavy;
    heavy.cargo_count = 1;
    run_frames(heavy, 30, forward);
    check(ground(heavy.rover, start) < light_distance * 0.9f, "heavy cells slow the rover");

    Game normal = mission(0);
    normal.charge = 0.5f;
    run_frames(normal, 60);
    Game unstable = mission(0);
    unstable.charge = 0.5f;
    unstable.cargo[0] = CellKind::Volatile;
    unstable.cargo[1] = CellKind::Volatile;
    unstable.cargo[2] = CellKind::Volatile;
    unstable.cargo_count = 3;
    run_frames(unstable, 60);
    check(unstable.charge < normal.charge - 0.05f, "unstable cells drain the battery");

    Game pickup = mission(0);
    const std::size_t cell_index = pickup.collected.size() / 2;
    place(pickup, pickup.world->cells()[cell_index].position);
    const auto pickup_events = update_game(pickup, {}, step_time);
    check(pickup_events.pickup && pickup.cargo_count == 1 && pickup.collected[cell_index], "driving over a cell picks it up");

    Game salvage = mission(0);
    place(salvage, salvage.world->salvage().front().position);
    const auto salvage_events = update_game(salvage, {}, step_time);
    check(salvage_events.salvage && salvage.salvage_got == 1, "driving over salvage collects it");

    Game charged = mission(0);
    place(charged, charged.world->towers()[0].position);
    charged.cargo[0] = CellKind::Charged;
    charged.cargo_count = 1;
    charged.remaining = 50;
    const auto charged_events = update_game(charged, {}, step_time);
    check(charged_events.deliver && charged.delivered[0] == 1, "charged cells are delivered at a tower");
    check(std::abs(charged.remaining - 62.0f) < 0.2f, "a charged cell adds twelve seconds");

    Game online = mission(0);
    place(online, online.world->towers()[0].position);
    online.cargo[0] = CellKind::Charged;
    online.cargo_count = 1;
    online.delivered[0] = online.world->site.cells_per_tower - 1;
    online.remaining = 50;
    const auto online_events = update_game(online, {}, step_time);
    check(online_events.online && online.online_towers() == 1, "a tower comes online when its last cell arrives");
    check(std::abs(online.remaining - (50.0f + 12.0f + online.world->site.tower_time)) < 0.3f,
          "an online tower extends the clock");

    Game drop = mission(0);
    drop.cargo[0] = CellKind::Standard;
    drop.cargo_count = 1;
    const auto drop_events = update_game(drop, pressed(r36s::Action::Back), step_time);
    check(drop_events.drop && drop.cargo_count == 0 && drop.dropped.size() == 1, "the B button drops a cell");

    Game targeting = mission(0);
    update_game(targeting, pressed(r36s::Action::Menu), step_time);
    check(targeting.target_mode == 1, "Select switches the target marker");
    update_game(targeting, pressed(r36s::Action::Menu), step_time);
    check(targeting.target_mode == 0, "Select switches the target marker back");
}

Vec3 region_point(const Game &game, const std::vector<Region> &regions)
{
    for (const Region &region : regions) {
        for (int ring = 0; ring < 6; ++ring) {
            for (int spoke = 0; spoke < 8; ++spoke) {
                const float angle = 0.7853981634f * static_cast<float>(spoke);
                const float radius = 1.5f * static_cast<float>(ring);
                const Vec3 point{region.center.x + std::cos(angle) * radius, 0,
                                 region.center.z + std::sin(angle) * radius};
                if (game.world->traversable(point)) {
                    return point;
                }
            }
        }
    }
    return game.world->pad;
}

int open_axis(const Game &game, Vec3 point)
{
    constexpr std::array<Vec3, 4> directions{{{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}}};
    for (std::size_t index = 0; index < directions.size(); ++index) {
        if (game.world->line_open(point, point + directions[index] * 3.0f)) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

r36s::Input axis_input(int axis)
{
    r36s::Input input;
    if (axis == 0) {
        input.move_x = 1;
    } else if (axis == 1) {
        input.move_x = -1;
    } else if (axis == 2) {
        input.move_y = 1;
    } else if (axis == 3) {
        input.move_y = -1;
    }
    return input;
}

void hazard_tests()
{
    Game exposed = mission(5);
    check(!exposed.world->in_shade(exposed.rover), "the landing pad is exposed to flares");
    exposed.flare_timer = 0.01f;
    exposed.remaining = 100;
    const auto flare = update_game(exposed, {}, step_time);
    check(flare.flare && exposed.flare_active, "a flare warning becomes a burst");
    check(exposed.remaining < 95.0f && exposed.damage >= 1, "an exposed rover loses time in a flare");

    Game sheltered = mission(5);
    place(sheltered, sheltered.world->towers()[0].position);
    check(sheltered.world->in_shade(sheltered.rover), "tower shade is recognised");
    sheltered.flare_timer = 0.01f;
    sheltered.remaining = 100;
    update_game(sheltered, {}, step_time);
    check(sheltered.flare_active && sheltered.damage == 0 && sheltered.remaining > 99.9f, "shade blocks flare damage");

    Game dust = mission(2);
    check(!dust.world->dust().empty(), "the dust site has dust seas");
    const Vec3 dust_point = region_point(dust, {dust.world->dust().begin(), dust.world->dust().end()});
    place(dust, dust_point);
    check(dust.in_dust(), "dust seas are mapped");
    const int axis = open_axis(dust, dust_point);
    check(axis >= 0, "a dust sea has open ground");
    Game clear = mission(0);
    if (axis >= 0) {
        const Vec3 clear_start = clear.rover;
        run_frames(clear, 30, axis_input(axis));
        const float clear_distance = ground(clear.rover, clear_start);
        const Vec3 dust_start = dust.rover;
        run_frames(dust, 30, axis_input(axis));
        check(ground(dust.rover, dust_start) < clear_distance * 0.75f, "dust seas slow the rover");
    }

    Game cold = mission(4);
    check(!cold.world->cold().empty(), "the night site has cold regions");
    place(cold, region_point(cold, {cold.world->cold().begin(), cold.world->cold().end()}));
    check(cold.in_cold(), "cold regions are mapped");
    cold.charge = 0.5f;
    run_frames(cold, 60);
    Game warm = mission(4);
    check(!warm.in_cold(), "the landing pad is outside the cold regions");
    warm.charge = 0.5f;
    run_frames(warm, 60);
    check(cold.charge < warm.charge - 0.1f, "cold regions slow recharging");

    Game quake = mission(1);
    const Vec3 before = quake.rover;
    quake.quake_active = true;
    quake.quake_center = quake.rover + Vec3{5, 0, 0};
    quake.quake_radius = 5;
    const auto quake_events = update_game(quake, {}, step_time);
    check(quake_events.quake && ground(quake.rover, before) > 0.4f, "a quake wave shoves the rover");
    check(quake.damage >= 1 && quake.stun > 0, "a quake stuns and damages the rover");

    Game probes = mission(3);
    check(!probes.world->probes().empty(), "the probe site has patrols");
    place(probes, probes.world->probe_position(probes.world->probes().front(), 0.0f));
    probes.cargo[0] = CellKind::Standard;
    probes.cargo_count = 1;
    const auto probe_events = update_game(probes, {}, step_time);
    check(probe_events.probe && probes.hits == 1, "a probe collision is counted");
    check(probes.cargo_count == 0 && probes.dropped.size() == 1, "a probe collision drops a cell");
    check(probes.damage == 0, "probe collisions do not count as damage");
}

void menu_tests()
{
    Game title;
    title.phase = Phase::Title;
    update_game(title, pressed(r36s::Action::Confirm), step_time);
    check(title.phase == Phase::Play && title.site_index == 0, "confirming the title starts the first site");

    Game paused = mission(0);
    update_game(paused, pressed(r36s::Action::Pause), step_time);
    check(paused.phase == Phase::Pause, "Start pauses the mission");
    const Vec3 rover = paused.rover;
    const float remaining = paused.remaining;
    const float yaw = paused.camera.yaw;
    run_frames(paused, 60, movement(1, 0, 1));
    check(paused.phase == Phase::Pause && ground(paused.rover, rover) == 0 && paused.remaining == remaining,
          "pause freezes the mission");
    check(paused.camera.yaw == yaw, "pause freezes the camera");
    update_game(paused, pressed(r36s::Action::Pause), step_time);
    check(paused.phase == Phase::Play, "Start resumes the mission");

    Game restart = mission(0);
    restart.phase = Phase::Pause;
    restart.delivered[0] = 1;
    restart.menu.dialog = Dialog::Restart;
    restart.menu.dialog_selection = 1;
    update_game(restart, pressed(r36s::Action::Confirm), step_time);
    check(restart.phase == Phase::Play && restart.delivered_total() == 0 &&
              std::abs(restart.remaining - restart.world->site.base_time) < 0.1f,
          "confirming a restart resets the mission");

    Game results = mission(0);
    results.remaining = 40;
    results.budget = 60;
    complete_mission(results);
    check(results.phase == Phase::Results && results.won && results.grade >= 1, "completing a mission shows the results");
    check(results.profile.cleared == 1, "completing a mission unlocks the next site");
    update_game(results, pressed(r36s::Action::Confirm), step_time);
    check(results.phase == Phase::Play && results.site_index == 1, "the results screen continues to the next site");

    Game upgrades;
    upgrades.phase = Phase::Upgrades;
    upgrades.profile.salvage = 8;
    const auto upgrade_events = update_game(upgrades, pressed(r36s::Action::Confirm), step_time);
    check(upgrade_events.upgrade && upgrades.profile.upgrades[0] == 1 && upgrades.profile.salvage == 0,
          "salvage buys an upgrade");
    update_game(upgrades, pressed(r36s::Action::Confirm), step_time);
    check(upgrades.profile.upgrades[0] == 1 && !upgrades.notice.empty(), "an upgrade cannot be bought without salvage");

    Game endless;
    endless.phase = Phase::Title;
    std::size_t endless_index = menu_entries(endless).size();
    const auto entries = menu_entries(endless);
    for (std::size_t index = 0; index < entries.size(); ++index) {
        if (entries[index].action == MenuAction::Endless) {
            endless_index = index;
        }
    }
    check(endless_index < entries.size(), "the title menu offers endless mode");
    endless.menu.selection = endless_index;
    update_game(endless, pressed(r36s::Action::Confirm), step_time);
    check(endless.phase == Phase::Title && !endless.notice.empty(), "endless mode stays locked before five clears");
    endless.profile.cleared = 0x1f;
    endless.notice = {};
    update_game(endless, pressed(r36s::Action::Confirm), step_time);
    check(endless.phase == Phase::Play && endless.site_index == -1 && endless.endless_sector == 1,
          "endless mode starts after five clears");

    Game settings;
    settings.phase = Phase::Title;
    std::size_t settings_index = menu_entries(settings).size();
    const auto title_entries = menu_entries(settings);
    for (std::size_t index = 0; index < title_entries.size(); ++index) {
        if (title_entries[index].action == MenuAction::Settings) {
            settings_index = index;
        }
    }
    check(settings_index < title_entries.size(), "the title menu offers settings");
    settings.menu.selection = settings_index;
    update_game(settings, pressed(r36s::Action::Confirm), step_time);
    check(settings.menu.dialog == Dialog::Settings, "the settings entry opens the settings dialog");
    check(!settings.profile.full_resolution, "new profiles start in half resolution");
    update_game(settings, pressed(r36s::Action::Confirm), step_time);
    check(settings.profile.full_resolution, "the settings dialog switches to full resolution");
    update_game(settings, pressed(r36s::Action::Confirm), step_time);
    check(!settings.profile.full_resolution, "the settings dialog switches back to half resolution");

    Game paused_settings = mission(0);
    paused_settings.phase = Phase::Pause;
    std::size_t pause_settings_index = menu_entries(paused_settings).size();
    const auto pause_entries = menu_entries(paused_settings);
    for (std::size_t index = 0; index < pause_entries.size(); ++index) {
        if (pause_entries[index].action == MenuAction::Settings) {
            pause_settings_index = index;
        }
    }
    check(pause_settings_index < pause_entries.size(), "the pause menu offers settings");
    paused_settings.menu.selection = pause_settings_index;
    update_game(paused_settings, pressed(r36s::Action::Confirm), step_time);
    check(paused_settings.menu.dialog == Dialog::Settings, "the pause menu opens the settings dialog");

    Game locked;
    locked.phase = Phase::SiteSelect;
    locked.menu.selection = 5;
    update_game(locked, pressed(r36s::Action::Confirm), step_time);
    check(locked.phase == Phase::SiteSelect && !locked.notice.empty(), "locked sites refuse to start");

    Game quit;
    quit.phase = Phase::Title;
    std::size_t quit_index = menu_entries(quit).size();
    const auto quit_entries = menu_entries(quit);
    for (std::size_t index = 0; index < quit_entries.size(); ++index) {
        if (quit_entries[index].action == MenuAction::Quit) {
            quit_index = index;
        }
    }
    check(quit_index < quit_entries.size(), "the title menu offers quit");
    quit.menu.selection = quit_index;
    update_game(quit, pressed(r36s::Action::Confirm), step_time);
    check(quit.menu.dialog == Dialog::Quit, "the quit entry asks for confirmation");
    quit.menu.dialog_selection = 1;
    update_game(quit, pressed(r36s::Action::Confirm), step_time);
    check(quit.quit_requested, "confirming quit leaves the game");
}

void camera_tests()
{
    Game game = mission(0);
    run_frames(game, 120, movement(0, 0, 0, 1));
    check(game.camera.pitch <= camera_max_pitch + 1e-6f, "the camera pitch has an upper limit");
    run_frames(game, 240, movement(0, 0, 0, -1));
    check(game.camera.pitch >= camera_min_pitch - 1e-6f, "the camera pitch has a lower limit");
    const CameraPose pose = camera_pose(game);
    const float boom = r36s::length(pose.eye - pose.target);
    check(boom > 0.2f && boom <= camera_distance + 0.01f, "the camera boom stays within limits");
    check(pose.eye.y > pose.target.y, "the camera looks down at the rover");
}

bool clear_site(int index, int sector, int frame_limit)
{
    Game game;
    if (index >= 0) {
        start_site(game, index, false);
    } else {
        start_endless(game, sector);
    }
    const auto start = std::chrono::steady_clock::now();
    int frames = 0;
    while (game.phase == Phase::Play && frames < frame_limit) {
        update_game(game, autopilot(game), step_time);
        ++frames;
    }
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const std::string label = index >= 0 ? std::string{sites[static_cast<std::size_t>(index)].name}
                                         : "无尽班次 " + std::to_string(sector);
    check(game.won, "autopilot clears " + label);
    std::printf("autopilot: %s won=%d frames=%d wall=%.2fs\n", label.c_str(), game.won ? 1 : 0, frames, wall);
    return game.won;
}

} // namespace

bool game_self_test()
{
    failures = 0;
    world_tests();
    profile_tests();
    cargo_tests();
    hazard_tests();
    menu_tests();
    camera_tests();
    for (int index = 0; index < site_count; ++index) {
        clear_site(index, 0, 60 * 280);
    }
    clear_site(-1, 1, 60 * 280);
    if (failures != 0) {
        std::fprintf(stderr, "game self-test: %d failure(s)\n", failures);
    }
    return failures == 0;
}

} // namespace lunar
