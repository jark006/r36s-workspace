#include "game.hpp"

#include <algorithm>
#include <cmath>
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
    value.max_health = hp;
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

    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(0, game.blade_angle), 1));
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

Events take_hit(Game &game)
{
    game.invulnerable = 0;
    game.bolts.push_back({game.player, {0, 0}});
    return update(game, {}, frame, false);
}

bool damage_and_supplies()
{
    Game game;
    start_run(game, 417);
    game.condition = {1, 1, 1};
    game.bolts.push_back({game.player, {0, 0}});
    const auto contact = take_hit(game);
    if (!check(contact.hit && !contact.ended && game.damaged_part == Part::Equipment &&
               game.condition == std::array{1.0f, 1.0f, 0.0f} && game.bolts.empty() &&
               magnet_radius(game) == 15, "equipment protects both last points from simultaneous hits")) {
        return false;
    }

    game.supply = SupplyDrop{game.player, Supply::Cannon, 5};
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + Vec{95, 0}, 6));
    const auto cannon = update(game, {}, frame, false);
    const auto cannon_hit = take_hit(game);
    if (!check(cannon.supplied && cannon.kills == 1 && cannon_hit.hit && !cannon_hit.ended &&
               game.condition == std::array{1.0f, 1.0f, 0.0f} && game.boosts[index(Supply::Cannon)].life == 0,
               "the cannon fires and absorbs damage while the last blade remains intact")) {
        return false;
    }

    game.supply = SupplyDrop{game.player, Supply::Shield, 5};
    const auto shield = update(game, {}, frame, false);
    const auto blocked = take_hit(game);
    game.boosts[index(Supply::Shield)].life = 0.008f;
    update(game, {}, frame, false);
    if (!check(shield.supplied && blocked.blocked && !blocked.hit && game.condition[0] == 1 &&
               game.boosts[index(Supply::Shield)].life == 0, "the shield blocks damage and expires")) {
        return false;
    }

    game.supply = SupplyDrop{game.player, Supply::Ally, 5};
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + Vec{88, 0}, 3));
    const auto ally = update(game, {}, frame, false);
    const auto ally_hit = take_hit(game);
    const auto lost = take_hit(game);
    if (!check(ally.supplied && ally.kills == 1 && ally_hit.hit && !ally_hit.ended &&
               game.boosts[index(Supply::Ally)].life == 0 && lost.hit && lost.ended &&
               game.condition == std::array{0.0f, 1.0f, 0.0f} && game.damaged_part == Part::Chassis &&
               game.screen == GameScreen::Over, "the last unshielded hit destroys only the chassis")) {
        return false;
    }

    start_run(game, 1);
    game.round = 30;
    game.scrap = 12;
    game.condition = {1.5f, 3, 3};
    game.rng = 1u << 3;
    const auto heavy = take_hit(game);
    if (!check(heavy.hit && game.damaged_part == Part::Chassis && game.condition[0] == 1 &&
               !heavy.ended, "a heavy hit stops at the last protected chassis point")) {
        return false;
    }
    const std::array corners{
        Vec{left + player_radius, top + player_radius}, Vec{right - player_radius, top + player_radius},
        Vec{left + player_radius, bottom - player_radius}, Vec{right - player_radius, bottom - player_radius},
    };
    std::array<bool, supply_names.size()> dropped{};
    for (const Vec corner : corners) {
        for (std::uint32_t seed = 1; seed <= 32; ++seed) {
            start_run(game, seed * 0x9e3779b9u);
            game.player = corner;
            game.supply_in = 0;
            update(game, {}, frame, false);
            const Vec origin = camera_origin(game.player);
            if (!check(game.supply && game.supply->p.x > origin.x && game.supply->p.x < origin.x + view_width &&
                       game.supply->p.y > origin.y && game.supply->p.y < origin.y + view_height &&
                       length_sq(game.supply->p - game.player) >= 70 * 70,
                       "corner supplies stay visible and beyond immediate pickup distance")) {
                return false;
            }
            dropped[index(game.supply->type)] = true;
        }
    }
    return check(std::ranges::find(dropped, false) == dropped.end(), "every supply type can drop at random");
}

bool wide_orbit_supply()
{
    Game game;
    start_run(game, 731);
    game.spawn_in = 30;
    game.scrap = 130;
    game.condition[index(Part::Weapon)] = max_blades;
    game.ranks[index(Upgrade::Rotor)] = 2;
    update(game, {}, frame, false);
    const float normal_turn = game.blade_angle;
    const float ally_angle = game.ally_angle;
    const float previous_angle = game.blade_angle;
    game.supply = SupplyDrop{game.player, Supply::WideOrbit, 5};
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(0, previous_angle) * 1.5f, 1));
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(4, previous_angle) * 1.5f, 1));
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(4, previous_angle) * 2, 1));
    const auto pickup = update(game, {}, frame, false);
    auto &boost = game.boosts[index(Supply::WideOrbit)];
    if (!check(pickup.supplied && pickup.kills == 2 && game.enemies.front().health == 1 &&
               boost.life > 10 - frame && boost.life <= 10 && blade_radius_scale(game) == 1.5f &&
               std::abs(game.blade_angle - previous_angle - normal_turn / 2) < 0.0001f &&
               std::abs(game.ally_angle - ally_angle + normal_turn) < 0.0001f &&
               std::abs(game.support_angle - 2 * std::abs(normal_turn)) < 0.0001f,
               "wide orbit halves blade speed, leaves ally speed intact, and hits on both expanded circles")) {
        return false;
    }

    boost.life = frame / 2;
    const float boosted_angle = game.blade_angle;
    game.enemies.front().p = game.player + blade_offset(4, boosted_angle) * 1.5f;
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(4, boosted_angle), 1));
    const auto expired = update(game, {}, frame, false);
    return check(boost.life == 0 && expired.kills == 1 && game.enemies.front().health == 1 &&
                 std::abs(game.blade_angle - boosted_angle - normal_turn) < 0.0001f,
                 "wide orbit expiry restores normal radius and speed without a radial hit");
}

bool last_blade()
{
    Game game;
    start_run(game, 19);
    game.condition = {1, max_blades, 0};
    game.spawn_in = 30;
    game.scrap = 130;
    game.round = 30;
    game.ranks[index(Upgrade::Edge)] = 1;
    game.ranks[index(Upgrade::Rotor)] = 2;
    update(game, {}, frame, false);
    const float normal_turn = game.blade_angle;
    for (int blades = max_blades - 1; blades >= 1; --blades) {
        const float previous_angle = game.blade_angle;
        const auto hit = take_hit(game);
        if (!check(hit.hit && !hit.ended && game.damaged_part == Part::Weapon &&
                   game.condition[index(Part::Weapon)] == blades && blade_count(game) == blades &&
                   std::abs(game.blade_angle - previous_angle - normal_turn) < 0.0001f,
                   "weapon hits remove exactly one blade at a time and leave rotation speed intact")) {
            return false;
        }
    }

    game.round = 1;
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(0, game.blade_angle), 2));
    game.enemies.push_back(enemy(EnemyType::Drone, game.player + blade_offset(1, game.blade_angle), 1));
    game.bolts.push_back({game.player + Vec{0, 60}, {}});
    const auto fired = update(game, press(Action::Confirm), frame, false);
    if (!check(!fired.pulse && fired.kills == 1 && game.enemies.size() == 1 &&
               game.enemies.front().health == 1 && game.bolts.size() == 1 && game.salvage.size() == 1,
               "the last blade keeps its full upgraded damage and still yields salvage")) {
        return false;
    }

    for (std::size_t i = 0; i < upgrades.size(); ++i) {
        game.ranks[i] = upgrades[i].limit;
    }
    game.credit = next_level(game) - 1;
    game.salvage.front().p = game.player;
    const auto pickup = update(game, {}, frame, false);
    if (!check(pickup.pickups == 1 && game.choosing && game.choice_count == 1 && game.choices[0] == Upgrade::Repair,
               "salvage from the final blade can unlock a repair")) {
        return false;
    }
    update(game, {}, frame, false);
    const auto repaired = update(game, press(Action::Confirm), frame, false);
    const auto restored = update(game, press(Action::Confirm), frame, false);
    if (!check(repaired.upgrade && blade_count(game) == 3 && restored.pulse,
               "repair restores two blades and magnetic pulse")) {
        return false;
    }

    start_run(game, 19);
    game.scrap = 4;
    game.salvage.push_back({game.player, 8});
    const auto unlocked = update(game, {}, frame, false);
    if (!check(unlocked.pickups == 1 && game.scrap == 12 && blade_count(game) == 2 &&
               condition_limit(game, Part::Weapon) == 3,
               "a newly unlocked blade is added while the previously lost blade still needs repair")) {
        return false;
    }
    start_run(game, 19);
    game.round = 30;
    game.condition = {1.5f, 1, 0};
    const auto heavy = take_hit(game);
    return check(heavy.hit && !heavy.ended && game.condition == std::array{1.0f, 1.0f, 0.0f} &&
                 game.damaged_part == Part::Chassis && take_hit(game).ended,
                 "high damage stops at one chassis point and the next hit ends the run");
}

bool endless_rounds()
{
    Game game;
    start_run(game, 1);
    update(game, {}, frame, false);
    const float clockwise_turn = game.blade_angle;
    const bool ally_moves_counterclockwise = ally_position(game).y < game.player.y;
    start_run(game, 2);
    update(game, {}, frame, false);
    if (!check(clockwise_turn > 0 && std::abs(game.blade_angle + clockwise_turn) < 0.0001f &&
               ally_moves_counterclockwise && ally_position(game).y > game.player.y,
               "the opening seed selects either direction and the ally takes the opposite orbit")) {
        return false;
    }

    start_run(game, 98);
    const bool first_clockwise = game.blades_clockwise;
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
    game.scrap = 43;
    game.condition = {2, 2, 3};
    game.ranks[index(Upgrade::Edge)] = 1;
    game.bolts.push_back({game.player, {}});
    const auto advanced = update(game, press(Action::Confirm), frame, false);
    if (!check(advanced.advanced && !advanced.ended && game.screen == GameScreen::Play &&
               game.round == 2 && game.elapsed < 0.1f && game.enemies.empty() && game.bolts.empty() &&
               game.score == 1000 && game.best == game.score && game.condition[0] == 4 && blade_count(game) == 4 &&
               game.ranks[index(Upgrade::Edge)] == 1 && game.blades_clockwise != first_clockwise &&
               game.paint != Paint::Factory && game.raid != Raid::Mixed,
               "boss defeat opens the next round, repairs parts and preserves progress")) {
        return false;
    }
    const float angle_at_transition = game.blade_angle;
    const float ally_at_transition = game.ally_angle;
    update(game, {}, frame, false);
    const float second_turn = std::remainder(game.blade_angle - angle_at_transition, tau);
    const float ally_turn = std::remainder(game.ally_angle - ally_at_transition, tau);
    if (!check(std::abs(second_turn - (first_clockwise ? -clockwise_turn : clockwise_turn)) < 0.0001f &&
               std::abs(ally_turn + second_turn) < 0.0001f,
               "after a round transition both orbits reverse from their current angles")) {
        return false;
    }

    const auto paint = game.paint;
    const auto raid = game.raid;
    game.elapsed = boss_time - 0.01f;
    update(game, {}, 0.25f, false);
    boss = std::ranges::find(game.enemies, EnemyType::Boss, &Enemy::type);
    if (!check(boss != game.enemies.end() && boss->max_health > boss_health, "next boss has more health")) {
        return false;
    }
    boss->entry = 0;
    boss->p = game.player + Vec{0, 75};
    boss->health = 4;
    game.pulse_cooldown = 0;
    update(game, press(Action::Confirm), frame, false);
    if (!check(game.round == 2 && boss->health > 0 && boss->health < 1,
               "the same pulse does less damage against next-round armor")) {
        return false;
    }
    game.pulse_cooldown = 0;
    const auto next = update(game, press(Action::Confirm), frame, false);
    return check(next.advanced && game.round == 3 && game.paint != paint && game.raid != raid &&
                 game.score >= 2000 && blade_count(game) == 5 && game.blades_clockwise == first_clockwise,
                 "a second transition restores blades up to the unlocked capacity and reverses again");
}

bool camera_and_movement()
{
    Game game;
    start_run(game, 21);
    const Vec initial = camera_origin(game.player);
    Input diagonal;
    diagonal.move_x = 1;
    diagonal.move_y = 1;
    for (int i = 0; i < 40; ++i) {
        update(game, diagonal, 0.25f, false);
    }
    const Vec far = camera_origin(game.player);
    const Vec near = camera_origin({left + player_radius, top + player_radius});
    return check((right - left) * (bottom - top) == 4 * view_width * view_height &&
                 initial.x == center.x - view_width / 2 && initial.y == center.y - view_height / 2 &&
                 near.x == left && near.y == top && far.x == right - view_width &&
                 far.y == bottom - view_height && game.player.x == right - player_radius &&
                 game.player.y == bottom - player_radius, "quadruple arena, scrolling and camera edge clamps");
}

bool autoplay_round()
{
    Game game;
    int peak_enemies = 0;
    for (int i = 0; i < 60 * 520 && game.screen != GameScreen::Over && game.round < 3; ++i) {
        update(game, {}, frame, true);
        peak_enemies = std::max(peak_enemies, static_cast<int>(game.enemies.size()));
    }
    std::printf("scrap-storm autoplay: %.1fs kills=%d scrap=%d level=%d score=%d hull=%d "
                "peak_enemies=%d round=%u\n", game.elapsed, game.kills, game.scrap, game.level,
                game.score, static_cast<int>(game.condition[0]), peak_enemies, game.round);
    return check(game.round >= 3 && peak_enemies >= 26 &&
                 game.kills >= 120 && game.level >= 6 && blade_count(game) >= 6,
                 "deterministic autoplay completes two rounds with an upgraded cart");
}

} // namespace

int self_test()
{
    const bool passed = menu_and_combat() & damage_and_supplies() & wide_orbit_supply() & last_blade() &
                        endless_rounds() & camera_and_movement() & autoplay_round();
    if (passed) {
        std::puts("scrap-storm self-test OK");
    }
    return passed ? 0 : 1;
}

} // namespace scrap
