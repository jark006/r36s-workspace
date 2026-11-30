#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace salvage {
namespace {
constexpr float ship_half_width = 17;
constexpr float ship_half_height = 10;
float random_unit(Game &game)
{
    game.random_state = game.random_state * 1664525u + 1013904223u;
    return static_cast<float>(game.random_state >> 8) / 16777216.0f;
}
void notify(Game &game, std::string_view message, float seconds = 3.0f)
{
    game.notice = message;
    game.notice_time = seconds;
}
void set_state(Game &game, State state)
{
    game.state = state;
    game.selection = 0;
    game.menu_direction = 0;
    game.menu_repeat = 0;
    game.menu_time = 0;
    game.abandon_confirm = false;
}
int bounded_add(int a, int b) { return std::min(1000000, a + b); }
void burst(Game &game, Vec pos, bool gold)
{
    for (int index = 0; index < 10 && game.particles.size() < 140; ++index) {
        const float angle = random_unit(game) * 6.283185f;
        const float speed = 14 + random_unit(game) * 36;
        const float life = 0.5f + random_unit(game) * 0.6f;
        game.particles.push_back({pos, {std::cos(angle) * speed, std::sin(angle) * speed - 12},
                                  life, life, gold});
    }
}
void settle(Game &game, EndReason reason, Events &events)
{
    game.end_reason = reason;
    game.haul = reason == EndReason::Docked ? cargo_value(game) : 0;
    game.sold_items = reason == EndReason::Docked ? static_cast<int>(game.cargo.size()) : 0;
    game.new_relics = 0;
    if (reason == EndReason::Docked) {
        for (const auto &cargo : game.cargo) {
            if (cargo.kind == LootKind::Relic && !(game.profile.relics & (1 << game.site))) {
                game.new_relics |= 1 << game.site;
            }
        }
        game.profile.relics |= game.new_relics;
        game.profile.credits = bounded_add(game.profile.credits, game.haul);
        game.profile.earnings = bounded_add(game.profile.earnings, game.haul);
        game.profile.best_haul = std::max(game.profile.best_haul, game.haul);
    }
    game.profile.dives = bounded_add(game.profile.dives, 1);
    game.cargo.clear();
    game.cargo_weight = 0;
    set_state(game, State::Result);
    events.settled = true;
    events.profile_changed = true;
}
void hurt(Game &game, float damage, Events &events)
{
    if (game.invulnerable > 0) return;
    game.hull = std::max(0.0f, game.hull - damage);
    game.invulnerable = 1.3f;
    events.hit = true;
    burst(game, game.ship, false);
}
void menu_move(Game &game, const r36s::Input &input, float delta, int count)
{
    const int direction = input.move_y > 0.5f || input.down[r36s::Action::Down] ? 1 :
                          input.move_y < -0.5f || input.down[r36s::Action::Up] ? -1 : 0;
    if (direction == 0) {
        game.menu_direction = 0;
        game.menu_repeat = 0;
    } else if (game.menu_direction != direction) {
        game.selection = (game.selection + count + direction) % count;
        game.menu_direction = direction;
        game.menu_repeat = 0.32f;
    } else {
        game.menu_repeat -= delta;
        if (game.menu_repeat <= 0) {
            game.selection = (game.selection + count + direction) % count;
            game.menu_repeat = 0.13f;
        }
    }
}
void select_site(Game &game, int direction)
{
    const int next = (game.site + 3 + direction) % 3;
    if (site_unlocked(game.profile, next)) {
        game.site = next;
    } else {
        notify(game, "带回上一海域的遗物，解锁这片海域");
    }
}
void update_menu(Game &game, const r36s::Input &input, float delta, bool autoplay, Events &events)
{
    game.menu_time += delta;
    const bool confirm = input.pressed[r36s::Action::Confirm];
    const bool back = input.pressed[r36s::Action::Back];
    const bool pause = input.pressed[r36s::Action::Pause];
    if (game.state == State::Help) {
        if (confirm || back || pause) set_state(game, game.help_return);
        return;
    }
    if (game.state == State::Title) {
        menu_move(game, input, delta, 3);
        if (confirm || (autoplay && game.menu_time > 0.2f)) {
            if (game.selection == 0) set_state(game, State::Harbor);
            else if (game.selection == 1) {
                game.help_return = State::Title;
                set_state(game, State::Help);
            } else game.quit = true;
        }
    } else if (game.state == State::Harbor) {
        menu_move(game, input, delta, 6);
        if (back) { set_state(game, State::Title); return; }
        if (game.selection == 1) {
            if (input.pressed[r36s::Action::Left]) select_site(game, -1);
            if (input.pressed[r36s::Action::Right]) select_site(game, 1);
        }
        if (autoplay && game.menu_time > 0.4f) {
            for (int site = 2; site >= 0; --site) {
                if (site_unlocked(game.profile, site)) { game.site = site; break; }
            }
            for (const auto upgrade : {Upgrade::Oxygen, Upgrade::Engine, Upgrade::Cargo}) {
                if (buy_upgrade(game.profile, upgrade)) {
                    events.upgraded = true;
                    events.profile_changed = true;
                }
            }
            start_dive(game);
            events.departed = true;
        } else if (confirm) {
            if (game.selection == 0) {
                start_dive(game);
                events.departed = true;
            } else if (game.selection == 1) select_site(game, 1);
            else if (game.selection == 5) set_state(game, State::Title);
            else {
                const auto upgrade = static_cast<Upgrade>(game.selection - 2);
                if (buy_upgrade(game.profile, upgrade)) {
                    notify(game, "升级完成，下次出航生效");
                    events.upgraded = true;
                    events.profile_changed = true;
                } else notify(game, upgrade_cost(game.profile, upgrade) == 0 ?
                                   "这项装备已升满" : "资金不足，去打捞一些宝物吧");
            }
        }
    } else if (game.state == State::Pause) {
        if (game.abandon_confirm) {
            if (back || pause) game.abandon_confirm = false;
            else if (confirm) settle(game, EndReason::Abandoned, events);
            return;
        }
        menu_move(game, input, delta, 3);
        if (back || pause) { set_state(game, State::Dive); return; }
        if (confirm) {
            if (game.selection == 0) set_state(game, State::Dive);
            else if (game.selection == 1) {
                game.help_return = State::Pause;
                set_state(game, State::Help);
            } else game.abandon_confirm = true;
        }
    } else if (game.state == State::Result) {
        if (confirm || back || (autoplay && game.menu_time > 1)) {
            if (game.new_relics && game.site < 2) ++game.site;
            set_state(game, State::Harbor);
        }
    }
}

bool segment_clear(const Game &game, Vec from, Vec to)
{
    const int steps = std::max(1, static_cast<int>(distance(from, to) / 12));
    for (int index = 1; index <= steps; ++index) {
        if (ship_blocked(game, from + (to - from) * (static_cast<float>(index) / steps))) return false;
    }
    return true;
}
// A small navigation grid keeps the unattended player on actual collision-free paths.
Vec navigation_step(const Game &game, Vec target)
{
    if (segment_clear(game, game.ship, target)) return target;
    constexpr int columns = 45;
    constexpr int rows = 40;
    constexpr float cell = 40;
    constexpr int count = columns * rows;
    std::array<int, count> parent;
    parent.fill(-1);
    std::array<int, count> queue{};
    const auto node = [](Vec pos) {
        const int x = std::clamp(static_cast<int>(pos.x / cell), 0, columns - 1);
        const int y = std::clamp(static_cast<int>(pos.y / cell), 0, rows - 1);
        return y * columns + x;
    };
    const auto center = [](int index) -> Vec {
        return {(index % columns + 0.5f) * cell, (index / columns + 0.5f) * cell};
    };
    const int start = node(game.ship);
    const int goal = node(target);
    parent[start] = start;
    queue[0] = start;
    int begin = 0;
    int end = 1;
    int best = start;
    float best_distance = distance(game.ship, target);
    constexpr std::array offsets{std::array{-1, 0}, std::array{1, 0},
                                 std::array{0, -1}, std::array{0, 1}};
    while (begin < end) {
        const int current = queue[begin++];
        const float remaining = distance(center(current), target);
        if (remaining < best_distance) { best = current; best_distance = remaining; }
        if (current == goal) { best = current; break; }
        for (const auto offset : offsets) {
            const int x = current % columns + offset[0];
            const int y = current / columns + offset[1];
            if (x < 0 || x >= columns || y < 0 || y >= rows) continue;
            const int next = y * columns + x;
            if (parent[next] != -1 || ship_blocked(game, center(next)) ||
                !segment_clear(game, current == start ? game.ship : center(current), center(next))) continue;
            parent[next] = current;
            queue[end++] = next;
        }
    }
    if (best == start) return target;
    while (parent[best] != start && parent[best] != best) best = parent[best];
    return center(best);
}
r36s::Input automatic_input(Game &game)
{
    r36s::Input input;
    const bool carrying_relic = std::ranges::any_of(game.cargo, [](const Cargo &cargo) {
        return cargo.kind == LootKind::Relic;
    });
    game.auto_return |= game.oxygen < return_seconds(game) + 25 ||
                        game.cargo_weight >= cargo_capacity(game.profile) - 2 || carrying_relic || game.hull < 35;
    Vec target = game.dock;
    if (!game.auto_return) {
        std::optional<std::size_t> chosen;
        float best = std::numeric_limits<float>::max();
        const auto relic = std::ranges::find_if(game.loot, [](const Loot &loot) {
            return loot.available && loot.kind == LootKind::Relic;
        });
        if (relic != game.loot.end() && game.cargo_weight + 5 <= cargo_capacity(game.profile)) {
            target = relic->pos;
            const Vec next = navigation_step(game, target);
            const Vec difference = next - game.ship;
            const float length = distance(next, game.ship);
            if (length > 2) {
                input.move_x = difference.x / length;
                input.move_y = difference.y / length;
            }
            input.pressed[r36s::Action::Confirm] = distance(game.ship, target) < 36;
            return input;
        }
        for (std::size_t index = 0; index < game.loot.size(); ++index) {
            const auto &loot = game.loot[index];
            if (!loot.available || loot.kind == LootKind::Air ||
                game.cargo_weight + loot_info(loot.kind, game.site).weight > cargo_capacity(game.profile)) continue;
            const float score = distance(game.ship, loot.pos) *
                                (loot.kind == LootKind::Relic ? 0.30f : 1.0f);
            if (score < best) { best = score; chosen = index; }
        }
        if (chosen) target = game.loot[*chosen].pos;
        else game.auto_return = true;
    }
    const Vec next = navigation_step(game, target);
    const Vec difference = next - game.ship;
    const float length = distance(next, game.ship);
    if (length > 2) {
        input.move_x = difference.x / length;
        input.move_y = difference.y / length;
    }
    input.pressed[r36s::Action::Confirm] = distance(game.ship, target) < 36;
    if (game.sonar_cooldown <= 0 && !game.auto_return) input.pressed[r36s::Action::ShoulderL] = true;
    return input;
}
} // namespace

float distance(Vec a, Vec b) { return std::hypot(a.x - b.x, a.y - b.y); }
std::string_view site_name(int site)
{
    constexpr std::array<std::string_view, 3> names{"珊瑚浅礁", "静默沉船", "蓝色深渊"};
    return names[static_cast<std::size_t>(std::clamp(site, 0, 2))];
}
std::string_view relic_name(int site)
{
    constexpr std::array<std::string_view, 3> names{"铜制航海钟", "失落星盘", "深海信标"};
    return names[static_cast<std::size_t>(std::clamp(site, 0, 2))];
}
float sea_floor(int site) { return 1020.0f + 240.0f * site; }
float oxygen_capacity(const Profile &profile) { return 110.0f + 30.0f * profile.oxygen_level; }
int cargo_capacity(const Profile &profile) { return 12 + 6 * profile.cargo_level; }
float cruise_speed(const Profile &profile, int weight)
{
    const float load = std::clamp(static_cast<float>(weight) / cargo_capacity(profile), 0.0f, 1.0f);
    return (112.0f + 19.0f * profile.engine_level) * (1.0f - 0.48f * load);
}
LootInfo loot_info(LootKind kind, int site)
{
    switch (kind) {
    case LootKind::Scrap: return {"机械零件", 2, 24 + site * 12};
    case LootKind::Pearl: return {"深海珍珠", 1, 48 + site * 20};
    case LootKind::Crate: return {"沉船货箱", 4, 95 + site * 35};
    case LootKind::Relic: return {relic_name(site), 5, 220 + site * 140};
    case LootKind::Air: return {"应急氧气", 0, 0};
    }
    return {"", 0, 0};
}
bool site_unlocked(const Profile &profile, int site)
{
    return site >= 0 && site < 3 && (site == 0 || (profile.relics & (1 << (site - 1))));
}
int upgrade_cost(const Profile &profile, Upgrade upgrade)
{
    constexpr std::array<std::array<int, 3>, 3> costs{{{90, 180, 300}, {80, 160, 280}, {100, 190, 320}}};
    const int level = upgrade == Upgrade::Oxygen ? profile.oxygen_level :
                      upgrade == Upgrade::Cargo ? profile.cargo_level : profile.engine_level;
    return level >= max_upgrade ? 0 : costs[std::to_underlying(upgrade)][static_cast<std::size_t>(level)];
}
bool buy_upgrade(Profile &profile, Upgrade upgrade)
{
    const int cost = upgrade_cost(profile, upgrade);
    if (cost == 0 || profile.credits < cost) return false;
    profile.credits -= cost;
    if (upgrade == Upgrade::Oxygen) ++profile.oxygen_level;
    else if (upgrade == Upgrade::Cargo) ++profile.cargo_level;
    else ++profile.engine_level;
    return true;
}

bool ship_blocked(const Game &game, Vec pos)
{
    if (pos.x < 24 || pos.x > world_width - 24 || pos.y < 112 || pos.y > sea_floor(game.site) - 15) return true;
    for (const auto &rock : game.obstacles) {
        if (pos.x + ship_half_width > rock.x && pos.x - ship_half_width < rock.x + rock.w &&
            pos.y + ship_half_height > rock.y && pos.y - ship_half_height < rock.y + rock.h) return true;
    }
    return false;
}
void start_dive(Game &game)
{
    if (!site_unlocked(game.profile, game.site)) game.site = 0;
    set_state(game, State::Dive);
    game.ship = game.dock;
    game.velocity = {};
    game.camera = {0, 0};
    game.oxygen = oxygen_capacity(game.profile);
    game.hull = 100;
    game.invulnerable = 0;
    game.sonar_time = 0;
    game.sonar_cooldown = 0;
    game.warning_cooldown = 0;
    game.elapsed = 0;
    game.bubble_timer = 0;
    game.facing = 1;
    game.boosting = false;
    game.low_oxygen = false;
    game.return_recommended = false;
    game.auto_return = false;
    game.haul = 0;
    game.cargo_weight = 0;
    game.deepest = 0;
    game.new_relics = 0;
    game.cargo.clear();
    game.particles.clear();
    game.hazards.clear();
    const float floor = sea_floor(game.site);
    game.obstacles = {{490, 380, 160, 65, false}, {760, 600, 170, 55, false},
                      {1310, 410, 130, 155, false}, {360, floor - 100, 210, 70, false},
                      {1480, floor - 165, 200, 130, false},
                      {990, floor - 255, 360, 18, true},
                      {990, floor - 90, 360, 18, true},
                      {1260, floor - 345, 25, 90, true}};
    game.loot.clear();
    constexpr std::array<Vec, 16> positions{{{355, 250}, {430, 325}, {280, 465}, {695, 350},
                                           {580, 505}, {390, 635}, {970, 440}, {1140, 530},
                                           {1060, 675}, {1470, 640}, {680, 775}, {870, 840},
                                           {1410, 810}, {240, 820}, {1570, 340}, {740, 250}}};
    for (std::size_t index = 0; index < positions.size(); ++index) {
        const auto kind = index % 4 == 0 ? LootKind::Pearl : index % 4 == 3 ? LootKind::Crate : LootKind::Scrap;
        Vec pos = positions[index];
        pos.y += static_cast<float>(game.site) * static_cast<float>(index % 3) * 35;
        if (!ship_blocked(game, pos)) game.loot.push_back({pos, kind, true});
    }
    game.loot.push_back({{1110, floor - 160},
                         game.profile.relics & (1 << game.site) ? LootKind::Crate : LootKind::Relic, true});
    game.loot.push_back({{660, 570}, LootKind::Air, true});
    game.loot.push_back({{1420, floor - 220}, LootKind::Air, true});
    for (int index = 0; index < 7 + game.site * 2; ++index) {
        const Vec anchor{470.0f + static_cast<float>((index * 229) % 1150),
                         270.0f + static_cast<float>((index * 173) % static_cast<int>(floor - 420))};
        game.hazards.push_back({anchor, anchor, random_unit(game) * 6.28f, index % 3 != 0});
    }
    notify(game, "A 打捞 / 靠港    L1 声呐    R1 加速", 5);
}
std::optional<std::size_t> nearest_loot(const Game &game, float radius)
{
    std::optional<std::size_t> result;
    for (std::size_t index = 0; index < game.loot.size(); ++index) {
        const auto &loot = game.loot[index];
        const float gap = distance(game.ship, loot.pos);
        if (loot.available && gap < radius && segment_clear(game, game.ship, loot.pos)) {
            radius = gap;
            result = index;
        }
    }
    return result;
}
int cargo_value(const Game &game)
{
    int value = 0;
    for (const auto &item : game.cargo) value += loot_info(item.kind, game.site).value;
    return value;
}
float return_seconds(const Game &game)
{
    // Manhattan distance plus a detour margin; shown as a recommendation, not a path guarantee.
    return (std::abs(game.ship.x - game.dock.x) + std::abs(game.ship.y - game.dock.y)) /
           cruise_speed(game.profile, game.cargo_weight) * (1.35f + game.site * 0.18f) + 8;
}
Vec current_at(const Game &game, Vec pos)
{
    if (pos.y < 475 || pos.y > 750 || pos.x < 800 || pos.x > 1510) return {};
    return {std::sin(game.elapsed * 0.35f) * (16 + game.site * 9), 4.0f + game.site * 2};
}

Events game_update(Game &game, const r36s::Input &real_input, float delta, bool autoplay)
{
    Events events;
    if (!std::isfinite(delta) || delta <= 0) return events;
    delta = std::min(delta, 0.25f);
    game.animation += delta;
    game.notice_time = std::max(0.0f, game.notice_time - delta);
    if (game.state != State::Dive) {
        update_menu(game, real_input, delta, autoplay, events);
        return events;
    }
    if (real_input.pressed[r36s::Action::Pause]) {
        set_state(game, State::Pause);
        return events;
    }
    const r36s::Input input = autoplay ? automatic_input(game) : real_input;
    game.elapsed += delta;
    game.invulnerable = std::max(0.0f, game.invulnerable - delta);
    game.sonar_time = std::max(0.0f, game.sonar_time - delta);
    game.sonar_cooldown = std::max(0.0f, game.sonar_cooldown - delta);
    game.warning_cooldown = std::max(0.0f, game.warning_cooldown - delta);
    if (input.pressed[r36s::Action::ShoulderL] && game.sonar_cooldown <= 0 && game.oxygen > 2) {
        game.sonar_time = 2.4f;
        game.sonar_cooldown = 6;
        game.oxygen -= 2;
        events.sonar = true;
    }
    if (input.pressed[r36s::Action::Back] && !game.cargo.empty()) {
        const auto item = game.cargo.back();
        auto &loot = game.loot[item.origin];
        loot.available = true;
        loot.pos = game.ship;
        game.cargo_weight -= loot_info(item.kind, game.site).weight;
        game.cargo.pop_back();
        events.dropped = true;
        notify(game, "已抛出最后一件货物，A 可重新打捞");
        burst(game, game.ship, true);
    }
    if (input.pressed[r36s::Action::Confirm]) {
        if (distance(game.ship, game.dock) < 55) {
            settle(game, EndReason::Docked, events);
            return events;
        }
        if (const auto nearest = nearest_loot(game, 44)) {
            auto &loot = game.loot[*nearest];
            const auto info = loot_info(loot.kind, game.site);
            if (loot.kind == LootKind::Air) {
                game.oxygen = std::min(oxygen_capacity(game.profile), game.oxygen + 28);
                loot.available = false;
                notify(game, "氧气补充 +28 秒");
                ++events.pickups;
                burst(game, loot.pos, false);
            } else if (game.cargo_weight + info.weight <= cargo_capacity(game.profile)) {
                game.cargo.push_back({loot.kind, *nearest});
                game.cargo_weight += info.weight;
                loot.available = false;
                ++events.pickups;
                burst(game, loot.pos, true);
                char message[160];
                std::snprintf(message, sizeof(message), "%.*s  +%d  /  重量 %d", static_cast<int>(info.name.size()),
                              info.name.data(), info.value, info.weight);
                notify(game, message);
            } else notify(game, "货舱装不下了，按 B 抛出最后一件货物");
        }
    }
    Vec move{input.move_x, input.move_y};
    const float length = distance(move, {});
    if (length > 1) move = move * (1 / length);
    game.boosting = input.down[r36s::Action::ShoulderR] && length > 0.1f;
    const float speed = cruise_speed(game.profile, game.cargo_weight) * (game.boosting ? 1.75f : 1);
    const Vec target_velocity = move * speed + current_at(game, game.ship);
    const float response = 1 - std::exp(-delta * 6.5f);
    game.velocity = game.velocity + (target_velocity - game.velocity) * response;
    if (std::abs(game.velocity.x) > 5) game.facing = game.velocity.x > 0 ? 1 : -1;
    // Substeps prevent boosting from tunneling through thin wreck plates at a 250 ms delta.
    const int steps = std::max(1, static_cast<int>(distance(game.velocity * delta, {}) / 6) + 1);
    for (int step = 0; step < steps; ++step) {
        const Vec displacement = game.velocity * (delta / steps);
        Vec next{game.ship.x + displacement.x, game.ship.y};
        if (!ship_blocked(game, next)) game.ship.x = next.x;
        else {
            if (std::abs(game.velocity.x) > 70) hurt(game, game.boosting ? 12 : 6, events);
            game.velocity.x = 0;
        }
        next = {game.ship.x, game.ship.y + displacement.y};
        if (!ship_blocked(game, next)) game.ship.y = next.y;
        else {
            if (std::abs(game.velocity.y) > 70) hurt(game, game.boosting ? 12 : 6, events);
            game.velocity.y = 0;
        }
    }
    game.deepest = std::max(game.deepest, static_cast<int>((game.ship.y - 100) / 4));
    for (auto &hazard : game.hazards) {
        hazard.pos = hazard.anchor + Vec{std::sin(game.elapsed * 0.55f + hazard.phase) * (hazard.jelly ? 45 : 90),
                                         std::cos(game.elapsed * 0.7f + hazard.phase) * 24};
        if (distance(hazard.pos, game.ship) < (hazard.jelly ? 32 : 35)) {
            hurt(game, hazard.jelly ? 18 : 22, events);
        }
    }
    const float load = static_cast<float>(game.cargo_weight) / cargo_capacity(game.profile);
    game.oxygen = std::max(0.0f, game.oxygen - delta * (1 + game.site * 0.12f + load * 0.20f +
                                                      (game.boosting ? 1.15f : 0)));
    game.low_oxygen = game.oxygen < 25;
    game.return_recommended = game.oxygen < return_seconds(game) + 15;
    if ((game.low_oxygen || game.return_recommended) && game.warning_cooldown <= 0) {
        events.warning = true;
        game.warning_cooldown = 10;
        notify(game, game.low_oxygen ? "氧气告急！立即返航，必要时按 B 抛货" : "返航余量不足，建议现在返回母船");
    }
    if (game.hull <= 0) settle(game, EndReason::Hull, events);
    else if (game.oxygen <= 0) settle(game, EndReason::Oxygen, events);
    const Vec desired_camera{std::clamp(game.ship.x - 280, 0.0f, world_width - screen_width),
                              std::clamp(game.ship.y - 220, 0.0f, sea_floor(game.site) - 350)};
    game.camera = game.camera + (desired_camera - game.camera) * (1 - std::exp(-delta * 5));
    game.bubble_timer -= delta;
    if (game.bubble_timer <= 0 && game.particles.size() < 140) {
        game.bubble_timer = game.boosting ? 0.06f : 0.17f;
        const float life = 1.4f;
        game.particles.push_back({game.ship + Vec{-game.facing * 23, 5},
                                  {-game.facing * 14, -24 - random_unit(game) * 20}, life, life, false});
    }
    for (auto &particle : game.particles) {
        particle.life -= delta;
        particle.pos = particle.pos + particle.velocity * delta;
    }
    std::erase_if(game.particles, [](const Particle &particle) { return particle.life <= 0; });
    return events;
}

void debug_state(Game &game, std::string_view state)
{
    if (state == "title") { set_state(game, State::Title); return; }
    if (state == "harbor") { game.profile.credits = 340; set_state(game, State::Harbor); return; }
    if (state == "help") { set_state(game, State::Help); return; }
    if (state == "wreck" || state == "abyss") {
        game.profile.relics = state == "abyss" ? 3 : 1;
        game.site = state == "abyss" ? 2 : 1;
    }
    start_dive(game);
    if (state == "play" || state == "fx" || state == "sfx" || state == "pause" || state == "low") {
        game.ship = {590, 510};
        game.camera = {280, 300};
        game.oxygen = 78;
        game.loot[0].pos = {650, 530};
        game.loot[1].pos = {390, 540};
        game.loot[2].pos = {710, 420};
        game.sonar_time = state == "fx" ? 2.1f : 0;
    } else if (state == "wreck" || state == "abyss") {
        game.ship = {1100, sea_floor(game.site) - 190};
        game.camera = {810, sea_floor(game.site) - 440};
        game.oxygen = 68;
    }
    if (state == "pause") set_state(game, State::Pause);
    if (state == "low") { game.oxygen = 18; game.hull = 32; }
    if (state == "over" || state == "won") {
        game.cargo.push_back({LootKind::Relic, 0});
        game.cargo.push_back({LootKind::Pearl, 1});
        if (state == "won") { game.site = 2; game.profile.relics = 3; }
        Events events;
        settle(game, EndReason::Docked, events);
    }
    if (state == "fx") {
        burst(game, game.ship + Vec{50, 10}, true);
        notify(game, "深海珍珠  +48  /  重量 1");
    }
}
} // namespace salvage
