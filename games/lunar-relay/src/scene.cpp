#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace lunar {

using r36s::Mat4;
using r36s::VulkanBatch;
using r36s::VulkanInstance;

constexpr float tau = 2.0f * std::numbers::pi_v<float>;
constexpr std::uint32_t instance_capacity = 4096;
constexpr float chunk_size = 16.0f;
constexpr Vec3 cyan{0.26f, 0.91f, 0.90f};
constexpr Vec3 gold{1.0f, 0.69f, 0.27f};
constexpr Vec3 hull{0.81f, 0.87f, 0.75f};
constexpr Vec3 shadow{0.14f, 0.12f, 0.19f};
constexpr Vec3 tire{0.13f, 0.18f, 0.23f};
constexpr Vec3 stone{0.37f, 0.31f, 0.42f};
constexpr Vec3 signal_off{0.20f, 0.40f, 0.47f};
constexpr Vec3 lamp_color{1.0f, 0.95f, 0.80f};

static float ground_distance(Vec3 a, Vec3 b)
{
    return std::hypot(a.x - b.x, a.z - b.z);
}

Atmosphere atmosphere(const Game &game)
{
    Atmosphere result;
    const float night = game.world ? game.world->site.night : 0.0f;
    const bool warning = game.world && has(game.world->site.hazards, HazardFlare) &&
                         game.flare_timer < game.flare_warning() && !game.flare_active;
    const float flare = game.flare_active ? 1.0f : warning ? 0.25f : 0.0f;
    const float day = 88.0f;
    result.fog_end = game.storm_active ? 30.0f : day * (1.0f - 0.25f * night);
    result.night = night;
    result.flare = flare;
    constexpr Vec3 day_fog{0.077f, 0.066f, 0.115f};
    constexpr Vec3 night_fog{0.010f, 0.012f, 0.022f};
    constexpr Vec3 flare_fog{0.95f, 0.62f, 0.32f};
    Vec3 color = day_fog * (1 - night) + night_fog * night;
    color = color * (1 - flare * 0.85f) + flare_fog * (flare * 0.85f);
    result.clear = {color.x, color.y, color.z, 1.0f};
    return result;
}

CameraPose view_camera(const Game &game)
{
    if (!game.world) {
        return {{0, 6, 14}, {0, 1, 0}};
    }
    const bool orbit = game.phase == Phase::Title || game.phase == Phase::SiteSelect ||
                       game.phase == Phase::Upgrades || game.phase == Phase::Ending ||
                       (game.phase == Phase::Pause && false);
    if (orbit) {
        const float yaw = game.title_yaw;
        const Vec3 target{0, 1.4f, -4};
        return {target + Vec3{std::sin(yaw) * 15.0f, 6.0f, std::cos(yaw) * 15.0f}, target};
    }
    CameraPose pose = camera_pose(game);
    if (game.shake > 0) {
        pose.eye = pose.eye + Vec3{std::sin(game.time * 47.0f), std::sin(game.time * 53.0f) * 0.6f,
                                   std::cos(game.time * 41.0f)} * (game.shake * 0.16f);
    }
    return pose;
}

void Scene::face(Vec3 a, Vec3 b, Vec3 c)
{
    const auto first = static_cast<std::uint16_t>(vertices_.size());
    const Vec3 normal = r36s::normalized(r36s::cross(b - a, c - a));
    vertices_.insert(vertices_.end(), {{a, normal}, {b, normal}, {c, normal}});
    indices_.insert(indices_.end(), {first, static_cast<std::uint16_t>(first + 1),
                                     static_cast<std::uint16_t>(first + 2)});
}

void Scene::quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d)
{
    const auto first = static_cast<std::uint16_t>(vertices_.size());
    const Vec3 normal = r36s::normalized(r36s::cross(b - a, c - a));
    vertices_.insert(vertices_.end(), {{a, normal}, {b, normal}, {c, normal}, {d, normal}});
    for (const int offset : {0, 1, 2, 0, 2, 3}) {
        indices_.push_back(static_cast<std::uint16_t>(first + offset));
    }
}

void Scene::cylinder(bool wheel, float top_radius)
{
    auto point = [wheel, top_radius](float angle, float height) {
        const float radius = height > 0 ? top_radius : 0.5f;
        const float x = radius * std::cos(angle);
        const float z = radius * std::sin(angle);
        return wheel ? Vec3{height, -x, z} : Vec3{x, height, z};
    };
    const Vec3 top = wheel ? Vec3{0.5f, 0, 0} : Vec3{0, 0.5f, 0};
    const Vec3 bottom = top * -1;
    const int sides = wheel ? 10 : top_radius < 0.5f ? 8 : 24;
    for (int index = 0; index < sides; ++index) {
        const float a = tau * static_cast<float>(index) / static_cast<float>(sides);
        const float b = tau * static_cast<float>(index + 1) / static_cast<float>(sides);
        quad(point(a, -0.5f), point(a, 0.5f), point(b, 0.5f), point(b, -0.5f));
        face(top, point(b, 0.5f), point(a, 0.5f));
        face(bottom, point(a, -0.5f), point(b, -0.5f));
    }
}

Scene::Scene()
{
    auto end_mesh = [this](Mesh mesh, std::uint32_t first) {
        batches_[mesh] = {first, static_cast<std::uint32_t>(indices_.size()) - first, 0};
        return static_cast<std::uint32_t>(indices_.size());
    };

    constexpr float low = -0.5f;
    constexpr float high = 0.5f;
    quad({low, high, low}, {low, high, high}, {high, high, high}, {high, high, low});
    quad({low, low, low}, {high, low, low}, {high, low, high}, {low, low, high});
    quad({low, low, high}, {high, low, high}, {high, high, high}, {low, high, high});
    quad({high, low, low}, {low, low, low}, {low, high, low}, {high, high, low});
    quad({high, low, high}, {high, low, low}, {high, high, low}, {high, high, high});
    quad({low, low, low}, {low, low, high}, {low, high, high}, {low, high, low});
    auto first = end_mesh(Box, 0);

    constexpr std::array rim{Vec3{0.49f, 0, 0.08f}, Vec3{0.18f, 0, 0.46f},
                             Vec3{-0.29f, 0, 0.40f}, Vec3{-0.47f, 0, -0.05f},
                             Vec3{-0.14f, 0, -0.49f}, Vec3{0.29f, 0, -0.39f}};
    for (std::size_t i = 0; i < rim.size(); ++i) {
        const Vec3 a = rim[i];
        const Vec3 b = rim[(i + 1) % rim.size()];
        const Vec3 lower_a = a * 0.72f + Vec3{0, -0.5f, 0};
        const Vec3 lower_b = b * 0.72f + Vec3{0, -0.5f, 0};
        const Vec3 upper_a = a * 0.47f + Vec3{0.05f, 0.40f, -0.08f};
        const Vec3 upper_b = b * 0.47f + Vec3{0.05f, 0.40f, -0.08f};
        quad(lower_a, a, b, lower_b);
        face(a, upper_a, b);
        face(upper_a, upper_b, b);
        face({0, 0.50f, -0.05f}, upper_b, upper_a);
    }
    first = end_mesh(Boulder, first);

    constexpr std::array diamond{Vec3{high, 0, 0}, Vec3{0, 0, high},
                                 Vec3{low, 0, 0}, Vec3{0, 0, low}};
    for (std::size_t index = 0; index < diamond.size(); ++index) {
        const Vec3 a = diamond[index];
        const Vec3 b = diamond[(index + 1) % diamond.size()];
        face({0, high, 0}, b, a);
        face({0, low, 0}, a, b);
    }
    first = end_mesh(Crystal, first);
    cylinder(false, 0.5f);
    first = end_mesh(Disc, first);
    cylinder(true, 0.5f);
    first = end_mesh(Wheel, first);
    cylinder(false, 0.22f);
    first = end_mesh(Spire, first);
    terrain_first_ = first;
    vertices_.reserve(first + 32000);
    indices_.reserve(40000);
    batches_[Terrain] = {first, 0, 0};
    for (auto &objects : objects_) {
        objects.reserve(256);
    }
    instances_.reserve(instance_capacity);
}

r36s::VulkanGeometry Scene::geometry() const
{
    return {vertices_, indices_, instance_capacity, "relay.vert.spv", "relay.frag.spv"};
}

void Scene::add(Mesh mesh, Vec3 position, Vec3 scale, Vec3 color, float yaw, float emission)
{
    objects_[mesh].push_back({position, yaw, scale, emission, color});
}

void Scene::add_static(Mesh mesh, Vec3 position, Vec3 scale, Vec3 color, float yaw, float emission)
{
    if (mesh == Terrain || chunks_.empty()) {
        add(mesh, position, scale, color, yaw, emission);
        return;
    }
    const int column = std::clamp(static_cast<int>((position.x + half_) / chunk_size), 0, chunk_columns_ - 1);
    const int row = std::clamp(static_cast<int>((position.z + half_) / chunk_size), 0, chunk_columns_ - 1);
    chunks_[static_cast<std::size_t>(row) * static_cast<std::size_t>(chunk_columns_) + static_cast<std::size_t>(column)]
        .objects[static_cast<std::size_t>(mesh)]
        .push_back({position, yaw, scale, emission, color});
}

void Scene::build_terrain(const World &world)
{
    vertices_.resize(terrain_first_);
    indices_.resize(batches_[Spire].first_index + batches_[Spire].index_count);
    const int columns = world.terrain_columns();
    const int rows = world.terrain_rows();
    for (int row = 0; row < rows - 1; ++row) {
        for (int column = 0; column < columns - 1; ++column) {
            const float x0 = -half_ + static_cast<float>(column) * World::terrain_step;
            const float z0 = -half_ + static_cast<float>(row) * World::terrain_step;
            const float x1 = x0 + World::terrain_step;
            const float z1 = z0 + World::terrain_step;
            const Vec3 a{x0, world.terrain_at(column, row), z0};
            const Vec3 b{x1, world.terrain_at(column + 1, row), z0};
            const Vec3 c{x1, world.terrain_at(column + 1, row + 1), z1};
            const Vec3 d{x0, world.terrain_at(column, row + 1), z1};
            face(a, c, b);
            face(a, d, c);
        }
    }
    batches_[Terrain] = {terrain_first_, static_cast<std::uint32_t>(indices_.size()) - terrain_first_, 0};
}

void Scene::load(const World &world)
{
    half_ = world.site.half_size;
    const float night = world.site.night;
    terrain_color_ = Vec3{0.34f, 0.30f, 0.40f} * (1.0f - 0.35f * night) + Vec3{0.10f, 0.11f, 0.16f} * night;
    if (has(world.site.hazards, HazardDust)) {
        terrain_color_ = terrain_color_ + Vec3{0.03f, 0.01f, -0.02f};
    }
    build_terrain(world);
    build_static(world);
}

void Scene::build_static(const World &world)
{
    chunks_.clear();
    far_.clear();
    chunk_columns_ = std::max(1, static_cast<int>(std::ceil(2.0f * half_ / chunk_size)));
    chunks_.resize(static_cast<std::size_t>(chunk_columns_) * static_cast<std::size_t>(chunk_columns_));
    for (int row = 0; row < chunk_columns_; ++row) {
        for (int column = 0; column < chunk_columns_; ++column) {
            chunks_[static_cast<std::size_t>(row) * static_cast<std::size_t>(chunk_columns_) + static_cast<std::size_t>(column)].center =
                {-half_ + (static_cast<float>(column) + 0.5f) * chunk_size, 0,
                 -half_ + (static_cast<float>(row) + 0.5f) * chunk_size};
        }
    }
    const float night = world.site.night;
    const Vec3 rock_color = stone * (1.0f - 0.35f * night) + Vec3{0.08f, 0.09f, 0.14f} * night;
    const Vec3 marker{0.50f, 0.48f, 0.60f};
    const auto is_pillar = [&world](Vec3 point) {
        for (const Arch &arch : world.arches()) {
            const Vec3 side{std::cos(arch.yaw) * 2.3f, 0, std::sin(arch.yaw) * 2.3f};
            if (ground_distance(point, arch.position + side) < 0.3f || ground_distance(point, arch.position - side) < 0.3f) {
                return true;
            }
        }
        return false;
    };
    for (const Rock &rock : world.rocks()) {
        if (is_pillar(rock.center)) {
            continue;
        }
        const float width = rock.radius * 2;
        add_static(Disc, rock.center + Vec3{0.23f, 0.04f, 0.16f}, {width * 1.19f, 0.024f, width}, shadow, rock.yaw, 0.70f);
        add_static(Boulder, rock.center + Vec3{0, rock.height * 0.45f, 0}, {width, rock.height, width}, rock_color, rock.yaw);
        add_static(Boulder, rock.center + Vec3{rock.radius * 0.77f, 0.24f, -0.40f}, {0.83f, 0.56f, 0.78f}, rock_color * 0.85f, -rock.yaw);
    }
    Rng rng{world.site.seed * 31u + 7u};
    const int pebbles = static_cast<int>(half_ * 3);
    for (int index = 0; index < pebbles; ++index) {
        const float x = rng.uniform(-half_ + 1, half_ - 1);
        const float z = rng.uniform(-half_ + 1, half_ - 1);
        if (std::hypot(x, z) < 6) {
            continue;
        }
        const float size = 0.14f + 0.05f * rng.uniform(0, 1);
        add_static(Boulder, {x, world.height(x, z) + size * 0.25f, z}, {size * 1.3f, size * 0.65f, size}, rock_color * 0.72f,
                   rng.uniform(0, tau));
    }
    // Landing pad: a marked circle with an H and corner beacons.
    add_static(Disc, {0, 0.03f, 0}, {4.8f, 0.05f, 4.8f}, tire, 0, 0.30f);
    add_static(Disc, {0, 0.05f, 0}, {4.3f, 0.05f, 4.3f}, hull * 0.42f, 0, 0.10f);
    for (const float sign : {-1.0f, 1.0f}) {
        add_static(Box, {sign * 1.9f, 0.08f, 0}, {0.55f, 0.04f, 3.8f}, marker, 0, 0.55f);
    }
    add_static(Box, {0, 0.08f, 0}, {3.8f, 0.04f, 0.55f}, marker, 0, 0.55f);
    for (const float x : {-4.0f, 4.0f}) {
        for (const float z : {-4.0f, 4.0f}) {
            add_static(Box, {x, 0.22f, z}, {0.24f, 0.44f, 0.24f}, cyan, 0, 0.85f);
        }
    }
    for (float along = -half_; along <= half_; along += 6.0f) {
        for (const float side : {-half_, half_}) {
            add_static(Box, {along, world.height(along, side) + 0.6f, side}, {0.30f, 1.2f, 0.30f}, marker, 0, 0.45f);
            add_static(Box, {side, world.height(side, along) + 0.6f, along}, {0.30f, 1.2f, 0.30f}, marker, 0, 0.45f);
        }
    }
    for (const Region &sea : world.dust()) {
        const Vec3 tint{0.47f, 0.38f, 0.31f};
        for (float angle = 0; angle < tau; angle += 0.22f) {
            const float x = sea.center.x + std::cos(angle) * sea.radius;
            const float z = sea.center.z + std::sin(angle) * sea.radius;
            add_static(Disc, {x, world.height(x, z) + 0.06f, z}, {1.4f, 0.08f, 1.4f}, tint, angle, 0.05f);
        }
        for (int index = 0; index < 14; ++index) {
            const float angle = rng.uniform(0, tau);
            const float distance = rng.uniform(0, sea.radius * 0.8f);
            const float x = sea.center.x + std::cos(angle) * distance;
            const float z = sea.center.z + std::sin(angle) * distance;
            add_static(Disc, {x, world.height(x, z) + 0.05f, z}, {1.6f, 0.06f, 1.6f}, tint * 0.92f, angle, 0.02f);
        }
    }
    for (const Region &zone : world.cold()) {
        const Vec3 tint{0.40f, 0.55f, 0.85f};
        for (float angle = 0; angle < tau; angle += 0.25f) {
            const float x = zone.center.x + std::cos(angle) * zone.radius;
            const float z = zone.center.z + std::sin(angle) * zone.radius;
            add_static(Disc, {x, world.height(x, z) + 0.07f, z}, {1.1f, 0.08f, 1.1f}, tint, angle, 0.35f);
        }
    }
    for (const Tower &tower : world.towers()) {
        Vec3 base = tower.position;
        base.y = world.height(base.x, base.z);
        add_static(Disc, base + Vec3{0, 0.05f, 0}, {3.68f, 0.10f, 3.68f}, tire);
        add_static(Spire, base + Vec3{0, 3.6f, 0}, {1.1f, 7.2f, 1.1f}, hull * (1.0f - 0.4f * night));
        for (const float sign : {-1.0f, 1.0f}) {
            add_static(Box, base + Vec3{sign * 1.4f, 1.1f, sign * 1.4f}, {0.26f, 2.2f, 0.26f}, hull * (1.0f - 0.4f * night), 0.6f * sign);
        }
        for (int index = 0; index < world.site.cells_per_tower; ++index) {
            const float angle = tau * static_cast<float>(index) / static_cast<float>(world.site.cells_per_tower) + 0.4f;
            add_static(Disc, base + Vec3{std::cos(angle) * 2.6f, 0.12f, std::sin(angle) * 2.6f}, {0.7f, 0.05f, 0.7f}, tire, 0, 0.1f);
        }
    }
    for (const Arch &arch : world.arches()) {
        Vec3 center = arch.position;
        center.y = world.height(center.x, center.z);
        const Vec3 side{std::cos(arch.yaw) * 2.3f, 0, std::sin(arch.yaw) * 2.3f};
        add_static(Disc, center + Vec3{0, 0.04f, 0}, {6.2f, 0.03f, 6.2f}, shadow, arch.yaw, 0.6f);
        for (const float sign : {-1.0f, 1.0f}) {
            add_static(Box, center + side * sign + Vec3{0, 1.8f, 0}, {1.0f, 3.6f, 1.0f}, rock_color * 0.9f, arch.yaw);
        }
        add_static(Box, center + Vec3{0, 3.7f, 0}, {0.7f, 0.5f, 5.6f}, rock_color * 1.1f, arch.yaw);
        add_static(Box, center + Vec3{0, 3.4f, 0}, {0.2f, 0.12f, 4.6f}, cyan, arch.yaw, 0.5f);
    }
    // Distant ridges close the horizon without costing many instances.
    const int ridge_count = 64;
    for (int index = 0; index < ridge_count; ++index) {
        const float angle = tau * static_cast<float>(index) / static_cast<float>(ridge_count) + rng.uniform(-0.03f, 0.03f);
        const float distance = half_ + rng.uniform(8.0f, 42.0f);
        const float x = std::cos(angle) * distance;
        const float z = std::sin(angle) * distance;
        const float height = rng.uniform(6.0f, 18.0f);
        std::array<std::vector<VulkanInstance>, MeshCount - 1> ridge;
        ridge[Boulder].push_back({{x, height * 0.35f - 2.0f, z}, angle * 1.7f, {height * 1.4f, height, height * 1.2f}, 0, rock_color * 0.8f});
        far_.push_back(std::move(ridge));
    }
}

void Scene::objectives(const Game &game)
{
    const World &world = *game.world;
    const float night = world.site.night;
    const float pulse = 0.5f + 0.5f * std::sin(game.time * 3.0f);
    for (std::size_t index = 0; index < world.towers().size(); ++index) {
        const Tower &tower = world.towers()[index];
        Vec3 base = tower.position;
        base.y = world.height(base.x, base.z);
        const bool online = game.delivered[index] >= world.site.cells_per_tower;
        const Vec3 signal = online ? cyan : signal_off;
        add(Disc, base + Vec3{0, 0.105f, 0}, {3.35f, 0.05f, 3.35f}, signal, 0, online ? 1.0f : 0.35f);
        add(Disc, base + Vec3{0, 0.144f, 0}, {3.14f, 0.05f, 3.14f}, {0.19f, 0.25f, 0.31f});
        add(Box, base + Vec3{0, 7.4f, 0}, {0.55f, 0.55f, 0.55f}, online ? cyan : signal_off, 0, online ? 1.0f : 0.3f + 0.5f * pulse);
        if (online) {
            add(Box, base + Vec3{0, 40.0f, 0}, {0.42f, 64.0f, 0.42f}, cyan, 0, 1);
            add(Box, base + Vec3{0, 40.0f, 0}, {1.2f, 64.0f, 1.2f}, cyan, 0.785f, 0.25f);
        }
        for (int pip = 0; pip < world.site.cells_per_tower; ++pip) {
            const float angle = tau * static_cast<float>(pip) / static_cast<float>(world.site.cells_per_tower) + 0.4f;
            const bool lit = pip < game.delivered[index];
            add(Crystal, base + Vec3{std::cos(angle) * 2.6f, 0.45f, std::sin(angle) * 2.6f}, {0.42f, 0.6f, 0.42f},
                lit ? cyan : signal_off, angle, lit ? 1.0f : 0.1f);
        }
    }
    for (std::size_t index = 0; index < world.cells().size(); ++index) {
        if (game.collected[index]) {
            continue;
        }
        const Cell &cell = world.cells()[index];
        Vec3 location = cell.position;
        location.y = world.height(location.x, location.z);
        Vec3 glow = gold;
        float size = 1.0f;
        float emission = 0.30f;
        switch (cell.kind) {
        case CellKind::Heavy: glow = {0.95f, 0.52f, 0.22f}; size = 1.25f; emission = 0.35f; break;
        case CellKind::Charged: glow = {0.55f, 0.95f, 1.0f}; emission = 0.6f; break;
        case CellKind::Volatile: glow = {1.0f, 0.32f, 0.28f}; emission = 0.4f + 0.3f * pulse; break;
        case CellKind::Standard: break;
        }
        const float offset = game.time * 2.7f + static_cast<float>(index);
        add(Disc, location + Vec3{0, 0.07f, 0}, {1.53f, 0.14f, 1.53f}, tire);
        add(Disc, location + Vec3{0, 0.155f, 0}, {1.39f, 0.04f, 1.39f}, glow, 0, 0.85f);
        add(Crystal, location + Vec3{0, 1.00f + 0.15f * std::sin(offset), 0}, {0.99f * size, 1.37f * size, 0.99f * size},
            glow, offset * 0.77f, emission + 0.4f * night);
        add(Crystal, location + Vec3{0, 2.04f + 0.18f * std::sin(offset), 0}, {0.22f, 0.26f, 0.22f}, {1, 0.85f, 0.51f}, -offset, 1);
    }
    for (const Cell &cell : game.dropped) {
        Vec3 location = cell.position;
        location.y = world.height(location.x, location.z);
        add(Disc, location + Vec3{0, 0.07f, 0}, {1.1f, 0.14f, 1.1f}, tire);
        add(Crystal, location + Vec3{0, 0.55f, 0}, {0.8f, 1.0f, 0.8f}, gold, game.time * 1.5f, 0.5f);
    }
    for (std::size_t index = 0; index < world.salvage().size(); ++index) {
        if (game.salvage_taken[index]) {
            continue;
        }
        Vec3 location = world.salvage()[index].position;
        location.y = world.height(location.x, location.z);
        add(Disc, location + Vec3{0, 0.05f, 0}, {0.8f, 0.08f, 0.8f}, tire);
        add(Crystal, location + Vec3{0, 0.5f + 0.1f * std::sin(game.time * 4.0f + static_cast<float>(index)), 0},
            {0.45f, 0.6f, 0.45f}, {0.78f, 0.74f, 0.60f}, game.time * 2.0f + static_cast<float>(index), 0.5f);
    }
}

void Scene::rover(const Game &game)
{
    const Vec3 origin = game.rover;
    const float c = std::cos(game.yaw);
    const float s = std::sin(game.yaw);
    const float cp = std::cos(game.pitch);
    const float sp = std::sin(game.pitch);
    const float cr = std::cos(game.roll);
    const float sr = std::sin(game.roll);
    auto part = [&](Mesh mesh, Vec3 offset, Vec3 size, Vec3 color, float emission = 0.0f) {
        // Tilt the layout with the slope so the wheels stay on the ground.
        const Vec3 tilted{offset.x * cr - offset.y * sr, offset.x * sr + offset.y * cr, offset.z};
        const Vec3 pitched{tilted.x, tilted.y * cp - tilted.z * sp, tilted.y * sp + tilted.z * cp};
        const Vec3 position = origin + Vec3{pitched.x * c + pitched.z * s, pitched.y, -pitched.x * s + pitched.z * c};
        add(mesh, position, size, color, game.yaw, emission);
    };
    const float night = game.world->site.night;
    part(Disc, {0, 0.20f, 0}, {1.7f, 0.025f, 2.13f}, shadow, 0.82f);
    part(Box, {0, 0.49f, 0}, {1.12f, 0.45f, 1.52f}, hull);
    part(Box, {0, 0.79f, -0.20f}, {0.87f, 0.30f, 0.75f}, {0.18f, 0.58f, 0.63f});
    part(Box, {0, 0.95f, -0.13f}, {0.88f, 0.08f, 0.50f}, hull);
    part(Box, {0, 0.63f, 0.51f}, {0.74f, 0.37f, 0.45f}, {0.42f, 0.46f, 0.46f});
    part(Box, {0, 0.50f, -0.80f}, {0.77f, 0.15f, 0.13f}, cyan, 1);
    part(Box, {0, 0.72f, -0.78f}, {0.50f, 0.12f, 0.08f}, lamp_color, 0.6f + 0.4f * night);
    part(Box, {0.28f, 1.02f, 0.43f}, {0.075f, 0.60f, 0.075f}, hull);
    part(Crystal, {0.28f, 1.36f, 0.43f}, {0.18f, 0.21f, 0.18f}, gold, 0.85f);
    for (const float x : {-0.63f, 0.63f}) {
        for (const float z : {-0.49f, 0.49f}) {
            part(Wheel, {x, 0.32f, z}, {0.33f, 0.58f, 0.58f}, tire);
            part(Wheel, {x * 1.26f, 0.32f, z}, {0.055f, 0.26f, 0.26f}, hull);
        }
    }
    for (int index = 0; index < game.cargo_count; ++index) {
        const Vec3 glow = game.cargo[static_cast<std::size_t>(index)] == CellKind::Charged ? Vec3{0.55f, 0.95f, 1.0f}
            : game.cargo[static_cast<std::size_t>(index)] == CellKind::Heavy ? Vec3{0.95f, 0.52f, 0.22f}
            : game.cargo[static_cast<std::size_t>(index)] == CellKind::Volatile ? Vec3{1.0f, 0.32f, 0.28f} : gold;
        part(Crystal, {-0.22f + 0.44f * static_cast<float>(index % 2), 0.92f + 0.34f * static_cast<float>(index / 2), 0.45f},
             {0.34f, 0.40f, 0.34f}, glow, 0.5f);
    }
    if (game.boosting) {
        const float jet = 0.62f + 0.23f * std::sin(game.time * 35.0f);
        for (const float x : {-0.29f, 0.29f}) {
            part(Crystal, {x, 0.39f, 0.89f}, {0.24f, 0.24f, jet}, cyan, 1);
        }
    }
    if (game.stun > 0) {
        part(Crystal, {0, 1.7f, 0}, {0.3f, 0.3f, 0.3f}, {1, 0.4f, 0.3f}, 1);
    }
}

void Scene::probes(const Game &game)
{
    for (std::size_t index = 0; index < game.world->probes().size(); ++index) {
        const Vec3 position = probe_position(game, index);
        const Vec3 direction = r36s::normalized(game.world->probes()[index].to - game.world->probes()[index].from);
        const float yaw = std::atan2(direction.x, direction.z);
        const float c = std::cos(yaw);
        const float s = std::sin(yaw);
        auto part = [&](Mesh mesh, Vec3 offset, Vec3 size, Vec3 color, float emission = 0.0f) {
            const Vec3 p = position + Vec3{offset.x * c + offset.z * s, offset.y, -offset.x * s + offset.z * c};
            add(mesh, p, size, color, yaw, emission);
        };
        part(Disc, {0, 0.05f, 0}, {1.5f, 0.03f, 1.5f}, shadow, 0.8f);
        part(Box, {0, 0.42f, 0}, {1.0f, 0.36f, 1.4f}, {0.42f, 0.30f, 0.30f});
        part(Box, {0, 0.66f, -0.1f}, {0.6f, 0.14f, 0.6f}, {0.22f, 0.20f, 0.24f});
        part(Box, {0, 0.86f, 0.2f}, {0.22f, 0.22f, 0.22f}, {1.0f, 0.25f, 0.18f}, 0.8f + 0.2f * std::sin(game.time * 8.0f + static_cast<float>(index)));
        for (const float x : {-0.62f, 0.62f}) {
            for (const float z : {-0.5f, 0.5f}) {
                part(Wheel, {x, 0.26f, z}, {0.28f, 0.46f, 0.46f}, tire);
            }
        }
    }
}

void Scene::effects(const Game &game)
{
    if (game.quake_active) {
        Vec3 center = game.quake_center;
        center.y = game.world->height(center.x, center.z) + 0.1f;
        const float radius = game.quake_radius;
        add(Disc, center, {radius * 2.0f, 0.1f, radius * 2.0f}, {0.9f, 0.55f, 0.3f}, 0, 0.55f);
        if (radius > 2.5f) {
            add(Disc, center, {radius * 1.84f, 0.1f, radius * 1.84f}, {0.3f, 0.22f, 0.18f}, 0, 0.1f);
        }
    }
    if (game.moving || game.boosting) {
        const Vec3 back = game.rover - Vec3{std::sin(game.yaw), 0, -std::cos(game.yaw)} * 0.9f;
        for (int index = 0; index < (game.boosting ? 14 : 6); ++index) {
            const float age = std::fmod(game.time * (game.boosting ? 1.8f : 1.2f) + static_cast<float>(index) * 0.37f, 1.0f);
            const float side = std::sin(static_cast<float>(index) * 12.9898f) * 0.6f;
            const Vec3 position = back + Vec3{std::cos(game.yaw) * side * age, 0.2f + age * 0.9f, std::sin(game.yaw) * side * age} -
                                  Vec3{std::sin(game.yaw), 0, -std::cos(game.yaw)} * age * 1.6f;
            const float size = (1.0f - age) * (game.boosting ? 0.34f : 0.2f);
            add(Crystal, position, {size, size, size}, game.boosting ? cyan : Vec3{0.55f, 0.50f, 0.60f}, age * 3.0f, game.boosting ? 0.8f : 0.1f);
        }
    }
}

r36s::VulkanFrame Scene::frame(const Game &game)
{
    for (auto &objects : objects_) {
        objects.clear();
    }
    const Atmosphere air = atmosphere(game);
    const CameraPose camera = view_camera(game);
    objects_[Terrain].push_back({{0, 0, 0}, 0, {1, 1, 1}, 0, terrain_color_});
    const float draw_range = air.fog_end + 30.0f;
    for (const Chunk &chunk : chunks_) {
        if (ground_distance(chunk.center, camera.eye) > draw_range) {
            continue;
        }
        for (std::size_t mesh = 0; mesh < chunk.objects.size(); ++mesh) {
            objects_[mesh].insert(objects_[mesh].end(), chunk.objects[mesh].begin(), chunk.objects[mesh].end());
        }
    }
    for (const auto &ridge : far_) {
        for (std::size_t mesh = 0; mesh < ridge.size(); ++mesh) {
            objects_[mesh].insert(objects_[mesh].end(), ridge[mesh].begin(), ridge[mesh].end());
        }
    }
    if (game.world) {
        objectives(game);
        rover(game);
        probes(game);
        effects(game);
    }
    instances_.clear();
    for (std::size_t mesh = 0; mesh < MeshCount; ++mesh) {
        const auto &objects = objects_[mesh];
        batches_[mesh].instance_count = static_cast<std::uint32_t>(objects.size());
        instances_.insert(instances_.end(), objects.begin(), objects.end());
    }

    Mat4 clip;
    clip.m[5] = -1; // Vulkan's viewport Y increases downwards.
    clip.m[10] = 0.5f;
    clip.m[14] = 0.5f; // Convert the shared perspective matrix's [-1,1] Z to [0,1].
    const Mat4 projection = Mat4::perspective(0.95f, 4.0f / 3.0f, 0.12f, 160);
    const Mat4 view = Mat4::look_at(camera.eye, camera.target, {0, 1, 0});

    r36s::VulkanLighting lighting{};
    lighting[0] = camera.eye.x;
    lighting[1] = camera.eye.y;
    lighting[2] = camera.eye.z;
    lighting[3] = air.fog_end;
    const int lamp_level = game.world ? game.profile.upgrades[static_cast<std::size_t>(Upgrade::Lamp)] : 0;
    const Vec3 forward{std::sin(game.yaw), 0, -std::cos(game.yaw)};
    const Vec3 lamp_position = game.rover + Vec3{0, 1.0f, 0};
    const Vec3 lamp_direction = r36s::normalized(forward + Vec3{0, -0.32f, 0});
    lighting[4] = lamp_position.x;
    lighting[5] = lamp_position.y;
    lighting[6] = lamp_position.z;
    lighting[7] = 9.0f + 7.0f * static_cast<float>(lamp_level);
    lighting[8] = lamp_direction.x;
    lighting[9] = lamp_direction.y;
    lighting[10] = lamp_direction.z;
    lighting[11] = air.night * (0.9f + 0.5f * static_cast<float>(lamp_level));
    lighting[12] = air.night;
    lighting[13] = air.flare;
    lighting[14] = 1.0f - 0.8f * air.night;
    lighting[15] = 1.0f;
    return {clip * projection * view, instances_, batches_, air.clear, lighting};
}

bool Scene::depth_self_test(r36s::VulkanOffscreen &renderer) const
{
    constexpr int width = self_test_width;
    constexpr int height = self_test_height;
    std::array objects{
        VulkanInstance{{0, 0, 0.28f}, 0, {0.65f, 0.65f, 0.20f}, 1, {0.90f, 0.10f, 0.08f}},
        VulkanInstance{{0.30f, 0, 0.68f}, 0, {1.11f, 1.11f, 0.20f}, 1, {0.10f, 0.27f, 0.87f}},
    };
    const std::array batches{VulkanBatch{batches_[Box].first_index, batches_[Box].index_count, 2}};
    r36s::VulkanLighting lighting{};
    lighting[0] = 0;
    lighting[1] = 0;
    lighting[2] = 0;
    lighting[3] = 100;
    lighting[14] = 1;
    lighting[15] = 1;
    const r36s::VulkanFrame frame{Mat4{}, objects, batches, {0.05f, 0.06f, 0.10f, 1}, lighting};
    const auto *pixels = r36s::vulkan_draw(renderer, frame);
    if (!pixels) {
        return false;
    }
    const auto offset = [](int x, int y) { return (y * width + x) * 4; };
    const int center = offset(width / 2, height / 2);
    const int right = offset(width * 3 / 4, height / 2);
    const bool correct = pixels[center] > 210 && pixels[center + 2] < 45 &&
        pixels[right] < 45 && pixels[right + 2] > 200 && pixels[0] < 25 && pixels[3] == 255;
    objects[0].position.x = -0.62f;
    pixels = r36s::vulkan_draw(renderer, frame);
    const bool moved = pixels && pixels[center] < 45 && pixels[center + 2] > 200;
    if (!correct || !moved) {
        fprintf(stderr, "vulkan self-test: depth occlusion or instance update failed\n");
    }
    return correct && moved;
}

bool Scene::camera_self_test(r36s::VulkanOffscreen &renderer, Game &game)
{
    start_site(game, 0);
    for (int step = 0; step < 4; ++step) {
        game.rover.x = step % 2 == 0 ? 0.0f : -0.7f;
        game.camera.yaw = static_cast<float>(step) * tau / 4;
        const auto *pixels = r36s::vulkan_draw(renderer, frame(game));
        const int center = (self_test_height / 2 * self_test_width + self_test_width / 2) * 4;
        const bool visible = pixels && (pixels[center + 1] > 90 ||
            (pixels[center + 1] > 60 && pixels[center + 2] > 2 * pixels[center]));
        if (!visible) {
            fprintf(stderr, "vulkan self-test: rover missing at camera target, view %d\n", step);
            return false;
        }
    }
    return true;
}

bool Scene::lamp_self_test(r36s::VulkanOffscreen &renderer, Game &game)
{
    start_site(game, 7);
    game.rover = Vec3{20, 0, 20};
    game.rover.y = game.world->height(20, 20);
    game.camera.yaw = 0;
    game.camera.pitch = 0.6f;
    const auto *lit = r36s::vulkan_draw(renderer, frame(game));
    if (!lit) {
        return false;
    }
    std::vector<std::uint8_t> lit_copy(lit, lit + static_cast<std::size_t>(self_test_width) * self_test_height * 4);
    r36s::VulkanFrame dark = frame(game);
    dark.lighting[11] = 0;
    const auto *unlit = r36s::vulkan_draw(renderer, dark);
    if (!unlit) {
        return false;
    }
    int brighter = 0;
    const int total = self_test_width * self_test_height;
    for (int index = 0; index < total; ++index) {
        const int offset = index * 4;
        const int lamp = lit_copy[offset] + lit_copy[offset + 1] + lit_copy[offset + 2];
        const int dark_pixel = unlit[offset] + unlit[offset + 1] + unlit[offset + 2];
        if (lamp > dark_pixel + 12) {
            ++brighter;
        }
    }
    const bool ok = brighter > total / 20;
    if (!ok) {
        fprintf(stderr, "vulkan self-test: headlamp lights %d of %d pixels\n", brighter, total);
    }
    return ok;
}

} // namespace lunar
