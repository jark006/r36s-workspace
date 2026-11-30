#include "game.hpp"
#include "r36s_save.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unistd.h>

namespace salvage {
int game_self_test()
{
    int failures = 0;
    int checks = 0;
    const auto check = [&](bool condition, const char *name) {
        ++checks;
        if (!condition) { ++failures; std::fprintf(stderr, "FAIL: %s\n", name); }
    };
    const auto press = [](r36s::Action action) {
        r36s::Input input;
        input.pressed[action] = true;
        return input;
    };
    const r36s::Input none;
    Game game;
    game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(game.state == State::Harbor, "title enters harbor");
    game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(game.state == State::Dive && game.oxygen == 110, "harbor begins fully supplied dive");
    check(!site_unlocked(game.profile, 1) && !site_unlocked(game.profile, 2), "sites require previous relic");
    check(!ship_blocked(game, game.ship), "dock is navigable");
    for (int site = 0; site < 3; ++site) {
        Game map;
        map.profile.relics = 7;
        map.site = site;
        start_dive(map);
        check(std::ranges::all_of(map.loot, [&](const Loot &loot) { return !ship_blocked(map, loot.pos); }),
              "all generated loot is collision-free");
    }
    const float unloaded = cruise_speed(game.profile, 0);
    check(cruise_speed(game.profile, cargo_capacity(game.profile)) < unloaded * 0.6f, "full cargo slows ship");
    game.ship = game.loot[0].pos;
    const auto pick = game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(pick.pickups == 1 && game.cargo_weight == 1 && !game.loot[0].available, "pickup transfers pearl into cargo");
    check(game.profile.credits == 0 && cargo_value(game) == 48, "cargo is paid only at dock");
    const auto drop = game_update(game, press(r36s::Action::Back), 0.016f, false);
    check(drop.dropped && game.cargo.empty() && game.cargo_weight == 0 && game.loot[0].available,
          "drop restores recoverable loot and removes weight");
    game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    game.ship = game.dock;
    const auto docked = game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(docked.settled && game.state == State::Result && game.profile.credits == 48,
          "dock pays once and creates result");
    game_update(game, none, 0.016f, false);
    check(game.profile.credits == 48 && game.profile.dives == 1, "result never pays again");
    Profile upgrades;
    check(!buy_upgrade(upgrades, Upgrade::Oxygen), "cannot buy without credits");
    upgrades.credits = 1000;
    check(buy_upgrade(upgrades, Upgrade::Oxygen) && upgrades.credits == 910 && oxygen_capacity(upgrades) == 140,
          "oxygen upgrade charges and expands capacity");
    check(buy_upgrade(upgrades, Upgrade::Cargo) && cargo_capacity(upgrades) == 18, "cargo upgrade expands hold");
    check(buy_upgrade(upgrades, Upgrade::Engine) && cruise_speed(upgrades, 0) > unloaded, "engine upgrade adds speed");
    upgrades.oxygen_level = 3;
    const int balance = upgrades.credits;
    check(!buy_upgrade(upgrades, Upgrade::Oxygen) && upgrades.credits == balance, "max upgrade cannot charge");

    start_dive(game);
    game.ship = {300, 300};
    game.oxygen = 70;
    const auto ping = game_update(game, press(r36s::Action::ShoulderL), 0.016f, false);
    check(ping.sonar && game.sonar_time > 2 && game.oxygen < 68, "sonar costs oxygen");
    const float oxygen_after_ping = game.oxygen;
    const auto duplicate_ping = game_update(game, press(r36s::Action::ShoulderL), 0.016f, false);
    check(!duplicate_ping.sonar && game.oxygen > oxygen_after_ping - 0.1f, "sonar respects cooldown");
    game_update(game, press(r36s::Action::Pause), 0.016f, false);
    const Vec paused_pos = game.ship;
    const float paused_oxygen = game.oxygen;
    game_update(game, none, 0.25f, false);
    check(game.state == State::Pause && game.oxygen == paused_oxygen && distance(game.ship, paused_pos) == 0,
          "pause freezes resources and movement");
    game_update(game, press(r36s::Action::Back), 0.016f, false);
    check(game.state == State::Dive, "back resumes pause");
    game.oxygen = 0.001f;
    game.cargo.push_back({LootKind::Crate, 0});
    game.cargo_weight = 4;
    const auto failed = game_update(game, none, 0.016f, false);
    check(failed.settled && game.end_reason == EndReason::Oxygen && game.haul == 0 &&
          game.cargo.empty() && game.profile.credits == 48, "oxygen rescue loses cargo and keeps existing balance");

    start_dive(game);
    game.ship = {300, 300};
    game.hull = 1;
    game.hazards = {{{300, 300}, {300, 300}, 0, true}};
    const auto collision = game_update(game, none, 0.016f, false);
    check(collision.hit && collision.settled && game.end_reason == EndReason::Hull, "hazard can trigger hull rescue");
    start_dive(game);
    game.hazards.clear();
    game.ship = {550, 350};
    game.velocity = {0, 180};
    r36s::Input boost;
    boost.move_y = 1;
    boost.down[r36s::Action::ShoulderR] = true;
    game_update(game, boost, 0.25f, false);
    check(game.ship.y <= 370.01f && !ship_blocked(game, game.ship), "boost cannot tunnel through reef");
    check(game.hull < 100, "fast reef collision damages hull");

    start_dive(game);
    game.hazards.clear();
    game.cargo_weight = cargo_capacity(game.profile);
    game.ship = game.loot[0].pos;
    const auto full = game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(full.pickups == 0 && game.loot[0].available, "full hold refuses pickup");
    game.oxygen = 40;
    const auto air = std::ranges::find_if(game.loot, [](const Loot &loot) { return loot.kind == LootKind::Air; });
    game.ship = air->pos;
    game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(game.oxygen > 67 && game.cargo_weight == cargo_capacity(game.profile), "air refill needs no cargo space");
    start_dive(game);
    game.cargo = {{LootKind::Relic, 0}};
    game.cargo_weight = 5;
    game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(game.profile.relics == 1 && game.new_relics == 1 && site_unlocked(game.profile, 1),
          "relic unlocks next site only when docked");
    game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(game.site == 1 && game.state == State::Harbor, "result chooses newly unlocked site");
    start_dive(game);
    game_update(game, press(r36s::Action::Pause), 0.016f, false);
    game.selection = 2;
    game_update(game, press(r36s::Action::Confirm), 0.016f, false);
    check(game.abandon_confirm && game.state == State::Pause, "abandon requires confirmation");
    game_update(game, press(r36s::Action::Back), 0.016f, false);
    check(!game.abandon_confirm && game.state == State::Pause, "abandon can be cancelled");

    const Profile record{675, 2, 1, 3, 3, 7, 580, 1100};
    auto bytes = encode_profile(record);
    check(decode_profile(bytes) == record, "profile codec roundtrip");
    check(std::to_integer<int>(bytes[8]) == 163 && std::to_integer<int>(bytes[9]) == 2,
          "save fields are little endian");
    bytes[9] ^= std::byte{1};
    check(!decode_profile(bytes), "checksum rejects corruption");
    check(!decode_profile(std::span{bytes}.first<20>()), "truncated save is rejected");
    Profile invalid = record;
    invalid.oxygen_level = 9;
    check(!decode_profile(encode_profile(invalid)), "invalid upgrade level is rejected");
    invalid = record;
    invalid.relics = 4;
    check(!decode_profile(encode_profile(invalid)), "impossible unlock progression is rejected");
    std::array<char, 64> temporary{};
    std::snprintf(temporary.data(), temporary.size(), "/tmp/deep-salvage-test-XXXXXX");
    const int descriptor = mkstemp(temporary.data());
    check(descriptor >= 0, "temporary save test file exists");
    if (descriptor >= 0) {
        close(descriptor);
        const std::filesystem::path path{temporary.data()};
        check(save_profile(path, record) && load_profile(path) == record, "atomic profile disk roundtrip");
        std::array<std::byte, 45> oversized{};
        const auto valid = encode_profile(record);
        std::ranges::copy(valid, oversized.begin());
        check(r36s::save_write_at(path, oversized) && load_profile(path) == Profile{}, "save trailing garbage is rejected");
        std::filesystem::remove(path);
    }
    Game automatic;
    int frames = 0;
    for (; frames < 18000 && automatic.profile.relics != 7; ++frames) {
        game_update(automatic, none, 0.05f, true);
    }
    std::printf("autoplay: frames=%d dives=%d relics=%d credits=%d state=%d pos=%.0f,%.0f oxygen=%.1f\n",
                frames, automatic.profile.dives, automatic.profile.relics, automatic.profile.credits,
                std::to_underlying(automatic.state), automatic.ship.x, automatic.ship.y, automatic.oxygen);
    check(automatic.profile.relics == 7 && automatic.profile.dives >= 3, "unattended player completes all three relic journeys");
    check(std::isfinite(automatic.ship.x) && !ship_blocked(automatic, automatic.ship), "autoplay stays in navigable world");
    std::printf("deep-salvage self-test: %s (%d checks, %d failures)\n", failures == 0 ? "ok" : "failed", checks, failures);
    return failures == 0 ? 0 : 1;
}
} // namespace salvage
