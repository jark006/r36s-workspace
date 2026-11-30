#include "game.hpp"

#include <algorithm>
#include <cstdio>

namespace scrap {
namespace {

using r36s::Action;
using r36s::GameScreen;
using r36s::Input;

constexpr float frame = 1.0f / 60.0f;

bool check(bool pass, const char *message)
{
    if (!pass) {
        std::fprintf(stderr, "scrap-storm self-test: %s\n", message);
    }
    return pass;
}

Input press(Action action)
{
    Input input;
    input.pressed[action] = true;
    input.down[action] = true;
    return input;
}

Enemy enemy(EnemyType type, Vec p, int hp)
{
    Enemy value{type, p};
    value.health = hp;
    value.entry = 0;
    value.action = 7;
    return value;
}

bool menu_and_combat()
{
    Game game;
    game.best = 50;
    update(game, press(Action::Confirm), frame, false);
    if (!check(game.screen == GameScreen::Play && game.best == 50 && blade_count(game) == 1,
               "start through title and preserve the record")) {
        return false;
    }
    Input rightward;
    rightward.move_x = 1;
    update(game, rightward, 0.25f, false);
    const float moved = game.player.x;
    update(game, press(Action::Pause), frame, false);
    update(game, rightward, 0.25f, false);
    if (!check(moved > center.x && game.player.x == moved && game.screen == GameScreen::Pause,
               "movement and pause")) {
        return false;
    }
    update(game, press(Action::Pause), frame, false);
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + Vec{0, 61}, 2));
    game.bolts.push_back({game.player + Vec{-58, 0}, {40, 0}});
    game.carry = 0;
    const auto tap = update(game, press(Action::Confirm), 0.001f, false);
    const auto discharge = update(game, {}, frame, false);
    if (!check(!tap.pulse && discharge.pulse && discharge.kills == 1 && game.bolts.empty() &&
               game.pulse_cooldown > 5 && game.salvage.size() == 1 && game.score == 10,
               "magnetic pulse buffers the A tap, kills a drone, and clears bolts")) {
        return false;
    }

    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(0, game.angle), 1));
    if (!check(update(game, {}, frame, false).kills == 1 && game.score == 20,
               "orbiting blade attacks without input")) {
        return false;
    }

    game.salvage.clear();
    game.salvage.push_back({game.player + Vec{28, 0}, 16});
    const auto near = update(game, {}, frame, false);
    const auto attracted = update(game, {}, 0.10f, false);
    if (!check(near.pickups == 0 && attracted.pickups == 1 && blade_count(game) == 3 &&
               game.level == 2 && game.choosing && game.credit == 6 && game.choice_count == 3 &&
               game.pulse_cooldown < 3.5f && game.choices[0] != game.choices[1] &&
               game.choices[0] != game.choices[2] && game.choices[1] != game.choices[2],
               "salvage flies to the cart, powers the blades, and grants three distinct upgrades")) {
        return false;
    }

    const float paused_at = game.elapsed;
    update(game, press(Action::Confirm), frame, false);
    update(game, {}, frame, false);
    Input down;
    down.move_y = 1;
    update(game, down, frame, false);
    update(game, down, frame, false);
    const auto choice = game.choices[1];
    const auto applied = update(game, press(Action::Confirm), frame, false);
    return check(applied.upgrade && game.selected == 1 && game.ranks[index(choice)] == 1 &&
                 !game.choosing && game.elapsed == paused_at,
                 "upgrade freezes combat, waits for a new press, and applies the selected part");
}

bool outcomes()
{
    Game game;
    start_round(game, 417);
    game.hull = 2;
    game.bolts.push_back({game.player, {0, 0}});
    game.bolts.push_back({game.player, {0, 0}});
    const auto contact = update(game, {}, frame, false);
    if (!check(contact.hit && !contact.ended && game.hull == 1 && game.bolts.empty(),
               "simultaneous hazards respect invulnerability")) {
        return false;
    }
    game.invulnerable = 0;
    game.bolts.push_back({game.player, {0, 0}});
    const auto lost = update(game, {}, frame, false);
    if (!check(lost.ended && !game.won && game.screen == GameScreen::Over,
               "zero durability ends the round")) {
        return false;
    }

    start_round(game, 98);
    game.elapsed = boss_time - 0.01f;
    const auto arrival = update(game, {}, 0.25f, false);
    auto boss = std::ranges::find(game.enemies, EnemyType::Boss, &Enemy::type);
    if (!check(arrival.boss && game.boss_spawned && game.wave == 5 &&
               boss != game.enemies.end() && boss->health == boss_health,
               "the boss spawns at 3:30")) {
        return false;
    }
    boss->entry = 0;
    boss->p = game.player + Vec{0, 75};
    boss->health = 1;
    const auto win = update(game, press(Action::Confirm), frame, false);
    return check(win.ended && game.won && game.screen == GameScreen::Over &&
                 game.score == 1000 && game.best == game.score,
                 "boss defeat ends the round and updates the record");
}

bool autoplay_round()
{
    Game game;
    int peak_enemies = 0;
    for (int i = 0; i < 60 * 360 && game.screen != GameScreen::Over; ++i) {
        update(game, {}, frame, true);
        peak_enemies = std::max(peak_enemies, static_cast<int>(game.enemies.size()));
    }
    std::printf("scrap-storm autoplay: %.1fs kills=%d scrap=%d level=%d score=%d hull=%d "
                "peak_enemies=%d won=%d\n", game.elapsed, game.kills, game.scrap, game.level,
                game.score, game.hull, peak_enemies, game.won);
    return check(game.won && game.boss_spawned && game.elapsed >= boss_time && peak_enemies >= 26 &&
                 game.kills >= 60 && game.level >= 6 && blade_count(game) >= 6,
                 "deterministic autoplay completes the round with an upgraded cart");
}

} // namespace

int self_test()
{
    const bool passed = menu_and_combat() & outcomes() & autoplay_round();
    if (passed) {
        std::puts("scrap-storm self-test OK");
    }
    return passed ? 0 : 1;
}

} // namespace scrap
