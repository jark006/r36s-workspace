#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace scrap {
namespace {

using r36s::Action;
using r36s::GameScreen;
using r36s::MenuCommand;

constexpr float step = 1.0f / 120.0f;
constexpr float invulnerability = 0.82f;
constexpr std::array wave_times{0, 42, 94, 149, boss_time};
struct Assault { float time; int count; };
constexpr std::array assaults{
    Assault{wave_times[1], 10}, Assault{wave_times[2], 16}, Assault{wave_times[3], 26},
    Assault{177, 32}, Assault{199, 26},
};

Vec dir(float angle) { return {std::cos(angle), std::sin(angle)}; }
Vec unit(Vec v)
{
    const float squared = length_sq(v);
    return squared > 0.00001f ? v * (1 / std::sqrt(squared)) : Vec{};
}

float distance_sq(Vec a, Vec b) { return length_sq(a - b); }

bool within(Vec a, Vec b, float radius) { return distance_sq(a, b) < radius * radius; }

Vec in_yard(Vec p, float margin)
{
    return {std::clamp(p.x, left + margin, right - margin),
            std::clamp(p.y, top + margin, bottom - margin)};
}

float difficulty(const Game &game) { return std::sqrt(static_cast<float>(game.round)) - 1; }

bool swept(Vec from, Vec to, Vec p, float radius)
{
    const Vec line = to - from;
    const Vec offset = p - from;
    const float squared = length_sq(line);
    const float fraction = squared > 0 ? std::clamp(
        (offset.x * line.x + offset.y * line.y) / squared, 0.0f, 1.0f) : 0.0f;
    return within(from + line * fraction, p, radius);
}

std::uint32_t random(std::uint32_t &seed)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

float fraction(std::uint32_t &seed)
{
    return static_cast<float>(random(seed) >> 8) * (1.0f / 16777216.0f);
}

void burst(Game &game, Vec p, int count, bool blue)
{
    for (int i = 0; i < count && game.sparks.size() < spark_limit; ++i) {
        const Vec heading = dir(fraction(game.effects_rng) * tau);
        const float speed = 28 + fraction(game.effects_rng) * 139;
        const float life = 0.15f + fraction(game.effects_rng) * 0.27f;
        game.sparks.push_back({p, heading * speed, life, blue});
    }
}

void spawn(Game &game, EnemyType type, Vec inlet, float entry = 0.55f)
{
    if (game.enemies.size() == enemy_limit) {
        return;
    }
    const auto &spec = enemy_specs[index(type)];
    const float health = spec.health * (1 + 0.40f * difficulty(game));
    game.enemies.push_back({type, in_yard(inlet, spec.radius + 1), {0, 1}, {},
                            health, health, entry, 0.9f + fraction(game.rng) * 1.4f});
}

Vec viewport_edge(const Game &game, Vec direction)
{
    const Vec origin = camera_origin(game.player);
    const float reach = 1 / std::max(std::abs(direction.x) / (view_width / 2),
                                     std::abs(direction.y) / (view_height / 2));
    return origin + Vec{view_width / 2, view_height / 2} + direction * reach;
}

Vec gate(Game &game, float min_distance = 137)
{
    Vec farthest{};
    float best = 0;
    for (int i = 0; i < 8; ++i) {
        const Vec p = in_yard(viewport_edge(game, dir(fraction(game.rng) * tau)), 29);
        const float distance = distance_sq(p, game.player);
        if (distance >= min_distance * min_distance) {
            return p;
        }
        if (distance > best) {
            farthest = p;
            best = distance;
        }
    }
    return farthest;
}

void assault(Game &game)
{
    if (game.next_assault >= assaults.size() || game.elapsed < assaults[game.next_assault].time) {
        return;
    }
    const int count = assaults[game.next_assault++].count + (game.raid == Raid::Rush ? 4 : 0);
    const float phase = fraction(game.rng) * tau;
    for (int i = 0; i < count && game.enemies.size() < enemy_limit - 1; ++i) {
        const Vec direction = dir(phase + i * tau / count);
        const Vec p = in_yard(viewport_edge(game, direction), 16);
        const int ram_every = game.raid == Raid::Rush ? 3 : 8;
        const auto type = game.raid == Raid::Barrage && i % 5 == 0 ? EnemyType::Sentry :
            i % ram_every == 0 ? EnemyType::Ram : EnemyType::Drone;
        spawn(game, type, within(p, game.player, 130) ? gate(game) : p, 0.85f + 0.06f * (i % 5));
    }
}

void arrivals(Game &game, Events &events)
{
    const int next_wave = static_cast<int>(
        std::upper_bound(wave_times.begin(), wave_times.end(), game.elapsed) - wave_times.begin());
    if (next_wave != game.wave) {
        game.wave = next_wave;
        game.notice = wave_notice;
    }
    assault(game);
    if (game.elapsed >= boss_time && !game.boss_spawned) {
        if (game.enemies.size() == enemy_limit) {
            game.enemies.pop_back();
        }
        spawn(game, EnemyType::Boss, gate(game, 190), 1.45f);
        game.boss_spawned = true;
        events.boss = true;
        game.spawn_in = 2;
    }
    if (game.spawn_in > 0 || game.enemies.size() >= enemy_limit - 1) {
        return;
    }

    const auto roll = random(game.rng) % 100;
    EnemyType type = EnemyType::Drone;
    const unsigned sentries = game.raid == Raid::Barrage ? 35 : 14;
    const unsigned rams = game.raid == Raid::Rush ? 59 : sentries + 28;
    if (game.wave >= (game.raid == Raid::Barrage ? 2 : 3) && roll < sentries) {
        type = EnemyType::Sentry;
    } else if (game.wave >= 2 && roll < rams) {
        type = EnemyType::Ram;
    }
    spawn(game, type, gate(game));
    if (game.wave >= 3 && type == EnemyType::Drone) {
        spawn(game, type, gate(game));
    }
    constexpr std::array intervals{1.48f, 1.33f, 1.08f, 0.76f, 1.38f};
    game.spawn_in = intervals[static_cast<std::size_t>(game.wave - 1)] *
        (0.86f + 0.28f * fraction(game.rng));
}

void fire(Game &game, Vec origin, float angle, float speed)
{
    if (game.bolts.size() < bolt_limit) {
        game.bolts.push_back({origin, dir(angle) * speed});
    }
}

Vec enemy_motion(Game &game, Enemy &enemy, Vec target)
{
    const auto &spec = enemy_specs[index(enemy.type)];
    const bool enraged = enemy.health <= enemy.max_health / 2;
    if (enemy.windup > 0) {
        enemy.windup -= step;
        if (enemy.windup > 0) {
            return {};
        }
        switch (enemy.type) {
        case EnemyType::Ram:
            enemy.rush = 0.46f;
            break;
        case EnemyType::Sentry:
            fire(game, enemy.p, std::atan2(enemy.charge.y, enemy.charge.x), 159);
            enemy.action = 2.35f;
            break;
        case EnemyType::Boss: {
            const float aim = std::atan2(enemy.charge.y, enemy.charge.x);
            if (enemy.alternate) {
                const float turn = enraged ? 0.18f : 0.0f;
                for (int i = 0; i < 10; ++i) {
                    fire(game, enemy.p, aim + turn + i * tau / 10, 134);
                }
            } else {
                for (int i = -2; i <= 2; ++i) {
                    fire(game, enemy.p, aim + i * 0.19f, 192);
                }
            }
            enemy.alternate = !enemy.alternate;
            enemy.action = enraged ? 1.45f : 2.18f;
            break;
        }
        case EnemyType::Drone: break;
        }
    }
    if (enemy.rush > 0) {
        enemy.rush -= step;
        enemy.action = 1.55f;
        return enemy.charge * 225;
    }

    enemy.direction = unit(target);
    enemy.action -= step;
    switch (enemy.type) {
    case EnemyType::Drone:
        return enemy.direction * (spec.speed + (game.wave - 1) * 4.0f);
    case EnemyType::Ram:
        if (enemy.action <= 0 && length_sq(target) < 170 * 170) {
            enemy.windup = 0.63f;
            enemy.charge = enemy.direction;
        }
        break;
    case EnemyType::Sentry:
        if (length_sq(target) < 174 * 174) {
            if (enemy.action <= 0) {
                enemy.windup = 0.58f;
                enemy.charge = enemy.direction;
            }
            return {};
        }
        break;
    case EnemyType::Boss:
        if (enemy.action <= 0) {
            enemy.windup = 0.66f;
            enemy.charge = enemy.direction;
        }
        if (enraged) {
            return enemy.direction * 66;
        }
        break;
    }
    return enemy.direction * spec.speed;
}

void move_enemies(Game &game)
{
    const float pace = 1 + std::min(0.16f, 0.045f * difficulty(game));
    // Resolve gently so a pack can crowd the cart without overlapping into one sprite.
    for (std::size_t i = 0; i < game.enemies.size(); ++i) {
        auto &enemy = game.enemies[i];
        if (enemy.entry > 0) {
            enemy.entry -= step;
            continue;
        }
        const auto &spec = enemy_specs[index(enemy.type)];
        enemy.flash = std::max(0.0f, enemy.flash - step);
        enemy.orbit_guard = std::max(0.0f, enemy.orbit_guard - step);
        Vec push{};
        for (std::size_t j = i + 1; j < game.enemies.size(); ++j) {
            auto &other = game.enemies[j];
            if (other.entry > 0) {
                continue;
            }
            const float gap = 0.83f * (spec.radius + enemy_specs[index(other.type)].radius);
            const Vec between = other.p - enemy.p;
            const float squared = length_sq(between);
            if (squared >= gap * gap) {
                continue;
            }
            const float distance = std::sqrt(squared);
            const Vec away = distance > 0 ? between * (1 / distance) : Vec{1, 0};
            const Vec separation = away * ((gap - distance) * 3.6f * step);
            push = push - separation;
            other.p = other.p + separation;
        }
        const Vec velocity = enemy_motion(game, enemy, game.player - enemy.p);
        enemy.p = enemy.p + velocity * (step * pace) + push;
        enemy.p = in_yard(enemy.p, spec.radius * 0.70f);
    }
}

void damage(const Game &game, Enemy &enemy, float amount)
{
    enemy.health -= amount / (1 + 0.23f * difficulty(game));
    enemy.flash = 0.10f;
}

void pulse(Game &game, Events &events)
{
    const float radius = pulse_radius(game);
    const float power = (4 + 2 * game.ranks[index(Upgrade::Amplifier)]) *
        (0.45f + 0.55f * condition_ratio(game, Part::Weapon));
    game.pulse_cooldown = pulse_period(game);
    game.pulse_origin = game.player;
    game.pulse_effect = pulse_duration;
    game.shake = 0.15f;
    events.pulse = true;
    for (auto &enemy : game.enemies) {
        const float body = enemy_specs[index(enemy.type)].radius;
        if (enemy.entry <= 0 && within(enemy.p, game.player, radius + body * 0.45f)) {
            damage(game, enemy, power);
            const float kick = enemy.type == EnemyType::Boss ? 6.0f : 22.0f;
            enemy.p = in_yard(enemy.p + unit(enemy.p - game.player) * kick, body);
        }
    }
    std::erase_if(game.bolts, [&](const Bolt &bolt) { return within(bolt.p, game.player, radius); });
    burst(game, game.player, 12, true);
}

void orbit_attack(Game &game, Vec previous, float previous_angle)
{
    const int count = blade_count(game);
    const float power = 1 + game.ranks[index(Upgrade::Edge)];
    const float scale = blade_radius_scale(game);
    const float reach = blade_radius(count - 1) * scale + std::sqrt(distance_sq(previous, game.player));
    std::array<Vec, max_blades> from{}, to{};
    for (int blade = 0; blade < count; ++blade) {
        // Apply the current radius at both endpoints so a radius change does not sweep the gap.
        from[blade] = previous + blade_offset(blade, previous_angle, scale);
        to[blade] = game.player + blade_offset(blade, game.blade_angle, scale);
    }
    for (auto &enemy : game.enemies) {
        const float radius = enemy_specs[index(enemy.type)].radius + 8;
        if (enemy.entry > 0 || enemy.orbit_guard > 0 || enemy.health <= 0 ||
            !within(enemy.p, game.player, reach + radius)) {
            continue;
        }
        for (int blade = 0; blade < count; ++blade) {
            if (swept(from[blade], to[blade], enemy.p, radius)) {
                damage(game, enemy, power);
                enemy.orbit_guard = 0.14f;
                break;
            }
        }
    }
}

void repair_parts(Game &game, int amount)
{
    for (std::size_t i = 0; i < game.condition.size(); ++i) {
        game.condition[i] = std::min(game.condition[i] + amount, condition_limit(game, static_cast<Part>(i)));
    }
}

void advance_round(Game &game, Events &events)
{
    ++game.round;
    game.blades_clockwise = !game.blades_clockwise;
    constexpr unsigned paints = 4;
    constexpr unsigned raids = 3;
    game.paint = static_cast<Paint>((index(game.paint) + 1 + random(game.rng) % (paints - 1)) % paints);
    game.raid = static_cast<Raid>((index(game.raid) + 1 + random(game.rng) % (raids - 1)) % raids);
    game.best = std::max(game.best, game.score);
    game.elapsed = 0;
    game.wave = 1;
    game.notice = 0;
    game.round_notice = 3.8f;
    game.next_assault = 0;
    game.boss_spawned = false;
    game.spawn_in = 2.4f;
    game.supply_in = 8 + fraction(game.rng) * 6;
    game.enemies.clear();
    game.bolts.clear();
    game.supply.reset();
    game.recoil = {};
    game.damage_notice = 0;
    repair_parts(game, 2);
    events.advanced = true;
}

void finish(Game &game, Events &events)
{
    game.screen = GameScreen::Over;
    game.menu = {};
    game.best = std::max(game.best, game.score);
    game.choosing = false;
    events.ended = true;
}

bool break_enemies(Game &game, Events &events)
{
    bool boss_down = false;
    std::erase_if(game.enemies, [&](const Enemy &enemy) {
        if (enemy.health > 0) {
            return false;
        }
        const auto &spec = enemy_specs[index(enemy.type)];
        game.score += spec.score;
        ++game.kills;
        ++events.kills;
        if (enemy.type == EnemyType::Boss) {
            boss_down = true;
            burst(game, enemy.p, 46, false);
        } else {
            burst(game, enemy.p, 7, false);
            const Vec drop = in_yard(enemy.p, 7);
            if (game.salvage.size() < salvage_limit) {
                game.salvage.push_back({drop, spec.salvage});
            } else {
                auto farthest = std::ranges::max_element(game.salvage, {}, [&](const Salvage &piece) {
                    return distance_sq(piece.p, game.player);
                });
                *farthest = {drop, farthest->value + spec.salvage};
            }
        }
        return true;
    });
    return boss_down;
}

void update_supplies(Game &game, Events &events)
{
    for (auto &boost : game.boosts) {
        boost.life = std::max(0.0f, boost.life - step);
        boost.trace = std::max(0.0f, boost.trace - step);
        boost.fire_in = std::max(0.0f, boost.fire_in - step);
    }
    game.supply_in -= step;
    if (game.supply_in <= 0) {
        const Vec origin = camera_origin(game.player);
        const Vec heading = dir(fraction(game.rng) * tau);
        const float reach = 115 + 26 * fraction(game.rng);
        const Vec p = game.player + heading * reach;
        Vec drop{std::clamp(p.x, origin.x + 18, origin.x + view_width - 18),
                 std::clamp(p.y, origin.y + 18, origin.y + view_height - 18)};
        if (within(drop, game.player, 70)) {
            const Vec middle = origin + Vec{view_width / 2, view_height / 2};
            drop = game.player + unit(middle - game.player) * reach;
        }
        const auto type = static_cast<Supply>(random(game.rng) % supply_names.size());
        game.supply = SupplyDrop{drop, type, 16.0f};
        game.supply_in = 23 + 12 * fraction(game.rng);
    }
    if (game.supply) {
        const auto type = game.supply->type;
        game.supply->life -= step;
        if (within(game.player, game.supply->p, 25)) {
            game.boosts[index(type)] = {supply_duration[index(type)]};
            game.supply.reset();
            burst(game, game.player, 14, true);
            events.supplied = true;
        } else if (game.supply->life <= 0) {
            game.supply.reset();
        }
    }
}

void support_attack(Game &game, Supply supply, Vec origin, float range, float power, float interval)
{
    auto &boost = game.boosts[index(supply)];
    if (boost.life <= 0 || boost.fire_in > 0) {
        return;
    }
    Enemy *target = nullptr;
    float closest = range * range;
    for (auto &enemy : game.enemies) {
        const float distance = distance_sq(origin, enemy.p);
        if (enemy.entry <= 0 && enemy.health > 0 && distance < closest) {
            target = &enemy;
            closest = distance;
        }
    }
    if (!target) {
        return;
    }
    boost.fire_in = interval;
    boost.trace = 0.14f;
    boost.from = origin;
    boost.to = target->p;
    damage(game, *target, power);
    if (supply == Supply::Cannon) {
        for (auto &enemy : game.enemies) {
            if (&enemy != target && enemy.entry <= 0 && enemy.health > 0 && within(enemy.p, target->p, 43)) {
                damage(game, enemy, power * 0.5f);
                burst(game, enemy.p, 2, true);
            }
        }
    }
}

void player_hit(Game &game, Vec origin, Events &events)
{
    if (game.invulnerable > 0) {
        return;
    }
    if (game.boosts[index(Supply::Shield)].life > 0) {
        events.blocked = true;
        return;
    }
    auto &chassis = game.condition[index(Part::Chassis)];
    std::array<Part, part_names.size()> eligible{};
    unsigned count = 0;
    if (chassis > 1) {
        eligible[count++] = Part::Chassis;
    }
    if (blade_count(game) > 1 || game.boosts[index(Supply::Cannon)].life > 0) {
        eligible[count++] = Part::Weapon;
    }
    if (game.condition[index(Part::Equipment)] > 0 || game.boosts[index(Supply::Ally)].life > 0) {
        eligible[count++] = Part::Equipment;
    }
    Part part = Part::Chassis;
    if (count == 0) {
        chassis = 0;
    } else {
        part = eligible[random(game.rng) % count];
        auto &condition = game.condition[index(part)];
        const float minimum = part == Part::Equipment ? 0.0f : 1.0f;
        if (condition > minimum) {
            const float impact = part == Part::Weapon ? 1.0f : 1 + 0.27f * difficulty(game);
            condition = std::max(minimum, condition - impact);
        } else {
            const auto temporary = part == Part::Weapon ? Supply::Cannon : Supply::Ally;
            game.boosts[index(temporary)] = {};
        }
    }
    game.damaged_part = part;
    game.damage_notice = 1.55f;
    game.invulnerable = invulnerability;
    game.recoil = unit(game.player - origin) * 195;
    game.shake = 0.25f;
    events.hit = true;
    burst(game, game.player, 13, true);
    if (chassis <= 0) {
        finish(game, events);
    }
}

void hazards(Game &game, Events &events)
{
    std::erase_if(game.bolts, [&](Bolt &bolt) {
        const Vec previous = bolt.p;
        bolt.p = bolt.p + bolt.velocity * step;
        if (swept(previous, bolt.p, game.player, player_radius + 4)) {
            player_hit(game, previous, events);
            return true;
        }
        bolt.life -= step;
        return bolt.life <= 0 || bolt.p.x < left - 5 || bolt.p.x > right + 5 ||
               bolt.p.y < top - 5 || bolt.p.y > bottom + 5;
    });
    for (const auto &enemy : game.enemies) {
        if (enemy.entry <= 0 && within(enemy.p, game.player,
                                      player_radius + enemy_specs[index(enemy.type)].radius)) {
            player_hit(game, enemy.p, events);
        }
    }
}

void offer_upgrades(Game &game)
{
    std::array<Upgrade, upgrades.size()> pool{};
    int available = 0;
    for (std::size_t i = 0; i < upgrades.size(); ++i) {
        if (game.ranks[i] < upgrades[i].limit ||
            (i == index(Upgrade::Repair) &&
             (condition_ratio(game, Part::Chassis) < 1 || condition_ratio(game, Part::Weapon) < 1 ||
              condition_ratio(game, Part::Equipment) < 1))) {
            pool[available++] = static_cast<Upgrade>(i);
        }
    }
    game.choice_count = std::min(available, 3);
    if (game.choice_count == 0) {
        return;
    }
    game.credit -= next_level(game);
    ++game.level;
    for (int i = 0; i < game.choice_count; ++i) {
        const int pick = static_cast<int>(random(game.rng) % static_cast<unsigned>(available));
        game.choices[i] = pool[pick];
        pool[pick] = pool[--available];
    }
    game.choosing = true;
    game.selection_ready = false;
    game.confirm_ready = false;
    game.choice_direction = 0;
    game.selected = 0;
    game.demo_time = 0;
}

void collect(Game &game, Events &events)
{
    const float range = magnet_radius(game);
    const int previous_scrap = game.scrap;
    std::erase_if(game.salvage, [&](Salvage &piece) {
        const Vec offset = game.player - piece.p;
        if (length_sq(offset) > range * range) {
            return false;
        }
        if (length_sq(offset) > 15 * 15) {
            piece.p = piece.p + unit(offset) * ((240.0f + 2.0f * range) * step);
            return false;
        }
        game.scrap += piece.value;
        game.credit += piece.value;
        game.pulse_cooldown = std::max(0.0f, game.pulse_cooldown - 0.13f * piece.value);
        ++events.pickups;
        return true;
    });
    if (game.scrap != previous_scrap) {
        game.condition[index(Part::Weapon)] += blade_capacity(game.scrap) - blade_capacity(previous_scrap);
    }
    if (game.credit >= next_level(game)) {
        offer_upgrades(game);
    }
}

void upgrade(Game &game, Events &events)
{
    const Upgrade chosen = game.choices[game.selected];
    if (chosen != Upgrade::Repair) {
        ++game.ranks[index(chosen)];
    }
    if (chosen == Upgrade::Hull) {
        auto &chassis = game.condition[index(Part::Chassis)];
        chassis = std::min(chassis + 2, condition_limit(game, Part::Chassis));
    }
    if (chosen == Upgrade::Repair) {
        repair_parts(game, 2);
    }
    if (chosen == Upgrade::Capacitor) {
        game.pulse_cooldown = std::max(0.0f, game.pulse_cooldown - 0.7f);
    }
    game.choosing = false;
    events.upgrade = true;
    if (game.credit >= next_level(game)) {
        offer_upgrades(game);
    }
}

void update_choice(Game &game, const r36s::Input &input, float delta, bool autoplay, Events &events)
{
    if (autoplay) {
        game.demo_time += delta;
        if (game.demo_time < 0.23f) {
            return;
        }
        const auto priority = [&](Upgrade value) {
            if (game.condition[index(Part::Chassis)] <= 3 &&
                (value == Upgrade::Hull || value == Upgrade::Repair)) {
                return 12;
            }
            constexpr std::array order{9, 7, 5, 6, 8, 4, 3, 1};
            return order[index(value)];
        };
        for (int option = 1; option < game.choice_count; ++option) {
            if (priority(game.choices[option]) > priority(game.choices[game.selected])) {
                game.selected = option;
            }
        }
        upgrade(game, events);
        return;
    }
    const int direction = (input.move_y > 0.55f) - (input.move_y < -0.55f);
    if (direction == 0) {
        game.selection_ready = true;
    }
    if (game.selection_ready && direction != 0 && game.choice_direction != direction) {
        game.selected = (game.selected + direction + game.choice_count) % game.choice_count;
    }
    game.choice_direction = direction;
    if (!input.down[Action::Confirm] && !input.pressed[Action::Confirm]) {
        game.confirm_ready = true;
    }
    if (game.confirm_ready && input.pressed[Action::Confirm]) {
        upgrade(game, events);
    }
}

struct Controls { Vec move; bool pulse; };

Controls demo_controls(const Game &game)
{
    Vec goal = center + Vec{213 * std::cos(game.elapsed * 0.7f),
                            115 * std::sin(game.elapsed * 0.7f)};
    float best = 220 * 220;
    for (const auto &piece : game.salvage) {
        const float distance = distance_sq(piece.p, game.player);
        if (distance < best) {
            goal = piece.p;
            best = distance;
        }
    }
    if (game.supply && within(game.player, game.supply->p, 240)) {
        goal = game.supply->p;
        best = 0;
    }
    const float radius = pulse_radius(game);
    int nearby = 0;
    Vec dodge{};
    for (const auto &enemy : game.enemies) {
        if (enemy.entry > 0) {
            continue;
        }
        const Vec away = game.player - enemy.p;
        const float distance = std::sqrt(length_sq(away));
        if (enemy.type == EnemyType::Boss && best >= 86 * 86) {
            const Vec out = unit(away);
            goal = enemy.p + out * 64 + Vec{-out.y, out.x} * 42;
        }
        if (distance < radius) {
            nearby += enemy.type == EnemyType::Boss ? 3 : 1;
        }
        const float safe = enemy.type == EnemyType::Boss ? 71.0f : 54.0f;
        if (distance < safe) {
            dodge = dodge + unit(away) * (2.15f * (1 - distance / safe));
        }
    }
    for (const auto &bolt : game.bolts) {
        const Vec future = bolt.p + bolt.velocity * 0.15f;
        if (within(future, game.player, 33)) {
            dodge = dodge + unit(game.player - future) * 1.45f;
            ++nearby;
        }
    }
    return {unit(unit(in_yard(goal, 12) - game.player) + dodge), nearby >= 2};
}

void tick(Game &game, Controls controls, Events &events)
{
    game.elapsed += step;
    game.spawn_in -= step;
    game.notice = std::max(0.0f, game.notice - step);
    game.round_notice = std::max(0.0f, game.round_notice - step);
    game.damage_notice = std::max(0.0f, game.damage_notice - step);
    game.invulnerable = std::max(0.0f, game.invulnerable - step);
    game.pulse_cooldown = std::max(0.0f, game.pulse_cooldown - step);
    game.pulse_effect = std::max(0.0f, game.pulse_effect - step);
    game.shake = std::max(0.0f, game.shake - step);

    std::erase_if(game.sparks, [](Spark &spark) {
        spark.p = spark.p + spark.velocity * step;
        spark.life -= step;
        return spark.life <= 0;
    });

    const Vec previous = game.player;
    const float old_angle = game.blade_angle;
    if (length_sq(controls.move) > 1) {
        controls.move = unit(controls.move);
    }
    if (length_sq(controls.move) > 0.015f) {
        game.facing = unit(controls.move);
    }
    const float speed = (169 + 14 * game.ranks[index(Upgrade::Treads)]) *
        (0.74f + 0.26f * condition_ratio(game, Part::Chassis));
    game.player = in_yard(previous + (controls.move * speed + game.recoil) * step, player_radius);
    game.recoil = game.recoil * (1 - 10 * step);

    arrivals(game, events);
    move_enemies(game);
    update_supplies(game, events);
    const float rotation = 2.92f * (1 + 0.18f * game.ranks[index(Upgrade::Rotor)]) * step;
    const float orbit_rotation = game.blades_clockwise ? rotation : -rotation;
    const float blade_rotation = wide_orbit_active(game) ? orbit_rotation * 0.5f : orbit_rotation;
    game.blade_angle = std::fmod(old_angle + blade_rotation, tau);
    game.ally_angle = std::fmod(game.ally_angle - orbit_rotation, tau);
    game.support_angle = std::fmod(game.support_angle + rotation, tau);
    if (controls.pulse && game.pulse_cooldown == 0 && pulse_available(game)) {
        pulse(game, events);
    }
    orbit_attack(game, previous, old_angle);
    support_attack(game, Supply::Cannon, game.player, 160, 6, 0.55f);
    support_attack(game, Supply::Ally, ally_position(game), 134, 3, 0.60f);
    if (break_enemies(game, events)) {
        advance_round(game, events);
    }
    hazards(game, events);
    if (game.screen == GameScreen::Play) {
        collect(game, events);
    }
}

} // namespace

float length_sq(Vec v) { return v.x * v.x + v.y * v.y; }

Vec camera_origin(Vec player)
{
    return {std::clamp(player.x - view_width / 2, left, right - view_width),
            std::clamp(player.y - view_height / 2, top, bottom - view_height)};
}

Vec ally_position(const Game &game)
{
    return in_yard(game.player + dir(game.ally_angle) * 65, 10);
}

int blade_capacity(int scrap)
{
    constexpr std::array thresholds{0, 4, 12, 25, 43, 66, 96, 130};
    static_assert(thresholds.size() == max_blades);
    return static_cast<int>(std::upper_bound(thresholds.begin(), thresholds.end(), scrap) - thresholds.begin());
}

Vec blade_offset(int blade, float angle, float scale)
{
    // Add blades into the gaps so earning a piece never teleports existing blades.
    constexpr std::array offsets{0.0f, 0.5f, 0.25f, 0.75f, 0.125f, 0.625f, 0.375f, 0.875f};
    return dir(angle + offsets[blade] * tau) * (blade_radius(blade) * scale);
}

void start_run(Game &game, std::uint32_t seed)
{
    Game next;
    next.screen = GameScreen::Play;
    next.best = game.best;
    next.rng = seed == 0 ? 1 : seed;
    // Choose the opening direction without advancing the spawn and supply sequence.
    auto direction_seed = next.rng;
    next.blades_clockwise = (random(direction_seed) & 1u) != 0;
    next.effects_rng = next.rng ^ 0xa2b94f45u;
    if (next.effects_rng == 0) {
        next.effects_rng = 1;
    }
    next.enemies.reserve(enemy_limit);
    next.bolts.reserve(bolt_limit);
    next.salvage.reserve(salvage_limit);
    next.sparks.reserve(spark_limit);
    game = std::move(next);
}

Events update(Game &game, const r36s::Input &input, float delta, bool autoplay)
{
    Events events{};
    if (game.screen != GameScreen::Play) {
        MenuCommand command = game.menu.update(game.screen, input, delta);
        if (autoplay && game.screen == GameScreen::Title && command == MenuCommand::None) {
            if ((game.demo_time += delta) >= 0.55f) {
                command = MenuCommand::Start;
            }
        }
        switch (command) {
        case MenuCommand::Start: start_run(game, random(game.rng)); break;
        case MenuCommand::Resume: game.screen = GameScreen::Play; game.menu = {}; break;
        case MenuCommand::Title: game.screen = GameScreen::Title; game.menu = {}; break;
        case MenuCommand::Exit: game.quit = true; break;
        case MenuCommand::None: break;
        }
        return events;
    }
    if (input.pressed[Action::Pause]) {
        game.screen = GameScreen::Pause;
        game.menu = {};
        game.pulse_queued = false;
        return events;
    }
    if (game.choosing) {
        update_choice(game, input, delta, autoplay, events);
        return events;
    }

    // A tap can arrive on a frame that has no simulation step.
    game.pulse_queued = game.pulse_queued || input.pressed[Action::Confirm];
    game.carry += std::clamp(delta, 0.0f, 0.25f);
    while (game.carry >= step && game.screen == GameScreen::Play && !game.choosing) {
        game.carry -= step;
        const Controls controls = autoplay ? demo_controls(game) :
            Controls{{input.move_x, input.move_y}, game.pulse_queued};
        tick(game, controls, events);
        game.pulse_queued = false;
    }
    if (game.choosing || game.screen != GameScreen::Play) {
        game.carry = 0;
    }
    return events;
}

bool debug_state(Game &game, std::string_view state)
{
    if (state == "title") {
        return true;
    }
    if (state == "help") {
        game.menu.show_help();
        return true;
    }
    if (state != "play" && state != "pause" && state != "upgrade" && state != "boss" &&
        state != "over" && state != "round" && state != "supply" && state != "edge" &&
        state != "last-blade" && state != "wide-orbit") {
        return false;
    }
    start_run(game, 731);
    if (state == "play") {
        return true;
    }
    game.elapsed = state == "boss" ? 215.0f : state == "round" ? 5.0f : 109.0f;
    game.next_assault = static_cast<std::size_t>(
        std::ranges::upper_bound(assaults, game.elapsed, {}, &Assault::time) - assaults.begin());
    game.wave = state == "round" ? 1 : game.elapsed >= boss_time ? 5 : 3;
    game.spawn_in = 1.9f;
    game.supply_in = 10;
    game.score = 860;
    game.kills = 57;
    game.scrap = 57;
    game.condition = {4.0f, static_cast<float>(blade_capacity(game.scrap)), 1.0f};
    game.credit = 13;
    game.level = 5;
    game.ranks[index(Upgrade::Rotor)] = 2;
    game.ranks[index(Upgrade::Edge)] = 2;
    game.ranks[index(Upgrade::Magnet)] = 1;
    game.blade_angle = game.support_angle = 0.28f;
    game.ally_angle = -game.support_angle;
    game.player = center + Vec{9, 3};
    if (state == "edge") {
        game.player = {right - 32, bottom - 92};
    }
    if (state == "round") {
        game.round = 3;
        game.paint = Paint::Patrol;
        game.raid = Raid::Barrage;
        game.round_notice = 2.4f;
    }
    if (state == "supply") {
        game.supply = SupplyDrop{game.player + Vec{111, -59}, Supply::WideOrbit, 13};
        game.boosts[index(Supply::Shield)].life = supply_duration[index(Supply::Shield)];
        game.boosts[index(Supply::Ally)].life = supply_duration[index(Supply::Ally)];
        game.boosts[index(Supply::Ally)].fire_in = 1;
        game.damage_notice = 1.55f;
        game.damaged_part = Part::Equipment;
    }
    if (state == "wide-orbit") {
        game.supply = SupplyDrop{game.player, Supply::WideOrbit, 13};
    }
    if (state == "boss") {
        game.boss_spawned = true;
        spawn(game, EnemyType::Boss, center + Vec{111, -76}, 0);
        game.enemies.back().health = 108;
        game.enemies.back().direction = unit(game.player - game.enemies.back().p);
        game.enemies.back().charge = game.enemies.back().direction;
        game.enemies.back().windup = 0.46f;
        for (int i = 0; i < 6; ++i) {
            fire(game, center + Vec{130.0f - i * 16, -8.0f + i * 18}, 2.6f, 132);
        }
        game.pulse_origin = game.player;
        game.pulse_effect = 0.28f;
        game.pulse_cooldown = 2.8f;
    }
    for (int i = 0; i < 27; ++i) {
        const Vec p = game.player + dir(i * tau / 27) * (99.0f + i % 4 * 23);
        const EnemyType type = i % 8 == 0 ? EnemyType::Sentry :
            i % 3 == 0 ? EnemyType::Ram : EnemyType::Drone;
        spawn(game, type, p, 0);
        game.enemies.back().direction = unit(game.player - game.enemies.back().p);
    }
    for (int i = 0; i < 16; ++i) {
        const Vec p = game.player + dir(i * tau / 16) * (70.0f + (i % 5) * 19);
        game.salvage.push_back({in_yard(p, 7), 1 + i % 3});
    }
    if (state == "last-blade") {
        game.condition = {1, 1, 2};
    } else if (state == "pause") {
        game.screen = GameScreen::Pause;
    } else if (state == "upgrade") {
        game.credit = next_level(game);
        offer_upgrades(game);
    } else if (state == "over") {
        Events events{};
        game.condition[index(Part::Chassis)] = 0;
        finish(game, events);
    }
    return true;
}

} // namespace scrap
