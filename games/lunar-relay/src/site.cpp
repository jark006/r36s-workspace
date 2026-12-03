#include "site.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace lunar {

namespace {

constexpr float tau = 2.0f * std::numbers::pi_v<float>;

float smooth(float low, float high, float value)
{
    const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float ground_distance(Vec3 a, Vec3 b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

constexpr std::array<Vec3, max_towers> tower_triangles{{Vec3{0, 0, -0.50f}, Vec3{-0.45f, 0, 0.28f}, Vec3{0.45f, 0, 0.28f}}};
constexpr std::array<Vec3, max_towers> tower_square{{Vec3{-0.44f, 0, -0.44f}, Vec3{0.44f, 0, -0.44f},
                                                     Vec3{-0.44f, 0, 0.44f}, Vec3{0.44f, 0, 0.44f}}};
constexpr std::array<Vec3, max_towers> tower_pentagon{{Vec3{-0.40f, 0, -0.44f}, Vec3{0.42f, 0, -0.40f},
                                                       Vec3{-0.48f, 0, 0.32f}, Vec3{0.46f, 0, 0.34f},
                                                       Vec3{0, 0, 0.58f}}};

Site make_site(std::string_view name, std::string_view subtitle, std::string_view briefing,
               float half_size, int towers, int cells, float base_time, float tower_time, int salvage,
               std::uint32_t seed, float night, float rocks, float craters, bool rille, bool ridges,
               bool ruins, bool heavy, bool volatile_kind, std::uint8_t hazards)
{
    Site site{};
    site.name = name;
    site.subtitle = subtitle;
    site.briefing = briefing;
    site.half_size = half_size;
    site.base_time = base_time;
    site.tower_time = tower_time;
    site.towers = towers;
    site.cells_per_tower = cells;
    site.salvage = salvage;
    site.seed = seed;
    site.night = night;
    site.rock_density = rocks;
    site.crater_scale = craters;
    site.rille = rille;
    site.ridges = ridges;
    site.ruins = ruins;
    site.heavy_cells = heavy;
    site.volatile_cells = volatile_kind;
    site.hazards = hazards;
    site.tower_spots = towers == 3 ? tower_triangles : towers == 4 ? tower_square : tower_pentagon;
    return site;
}

} // namespace

const std::array<Site, site_count> sites{
    make_site("静海", "中继站 α", "近侧第一站。三座塔都在平坦月海上，先把加速、充能和投递的节奏跑顺。",
              90, 3, 3, 60, 18, 16, 11, 0.0f, 0.6f, 0.3f, false, false, false, false, false, HazardNone),
    make_site("环形山链", "中继站 β", "深坑的坑壁爬不上去，绕着坑沿找路。月震会周期性袭来，离震中远一点。",
              100, 3, 3, 65, 18, 18, 23, 0.0f, 0.8f, 1.0f, false, false, false, false, false, HazardQuake),
    make_site("月溪峡谷", "中继站 γ", "一条月溪把站点切成两半，只有两座天然桥能通过。溪底的月尘会让加速失效。",
              110, 3, 4, 70, 20, 20, 37, 0.0f, 0.7f, 0.4f, true, false, false, true, false, HazardDust),
    make_site("岩屑场", "中继站 δ", "巨石密布，留给车的路很窄。失控的探测车在固定路线上巡逻，别和它们抢道。",
              100, 3, 4, 65, 18, 20, 41, 0.0f, 1.8f, 0.3f, false, false, false, true, false, HazardProbes),
    make_site("永夜带边缘", "中继站 ε", "阳光照不到这里，电池和塔灯是唯一的路标。阴影里温度极低，充能会变慢。",
              100, 3, 4, 65, 18, 20, 53, 0.75f, 0.9f, 0.5f, false, false, false, true, false, HazardCold),
    make_site("雨海荒原", "中继站 ζ", "广阔的荒原上散布着尘海。耀斑来袭时躲到塔下或岩石背光面。",
              120, 4, 3, 110, 25, 22, 61, 0.0f, 0.6f, 0.6f, false, false, false, true, true,
              HazardDust | HazardFlare),
    make_site("第谷辐射纹", "中继站 η", "撞击溅射出的笔直脊梁像墙一样穿过站点。耀斑与月震交替到来，规划好每一次停留。",
              120, 4, 4, 140, 32, 24, 71, 0.0f, 1.2f, 0.4f, false, true, false, true, true,
              HazardFlare | HazardQuake),
    make_site("南极永夜坑", "中继站 θ", "整个站点坐落在一个巨大的坑里，没有太阳。静电尘暴会周期性吞没视野，盯着塔灯走。",
              110, 4, 4, 100, 25, 24, 83, 1.0f, 0.8f, 0.9f, false, false, false, true, true,
              HazardCold | HazardStorm),
    make_site("熔岩管遗址", "中继站 ι", "早期基地的拱门残骸散落在熔岩管上。探测车在废墟间巡逻，耀斑来临时可以躲进拱门。",
              110, 4, 4, 100, 25, 24, 97, 0.0f, 1.0f, 0.2f, false, false, true, true, true,
              HazardProbes | HazardFlare),
    make_site("风暴洋中继枢纽", "核心站", "最后一站。五座塔、尘海、耀斑、月震和巡逻车同时在场。把之前学到的一切用上。",
              140, 5, 4, 120, 30, 28, 109, 0.3f, 1.0f, 0.7f, false, false, false, true, true,
              HazardDust | HazardFlare | HazardQuake | HazardProbes | HazardStorm),
};

Site endless_site(int sector)
{
    const int index = std::max(1, sector);
    std::uint8_t hazards = HazardNone;
    if (index >= 2) hazards |= HazardDust;
    if (index >= 3) hazards |= HazardFlare;
    if (index >= 4) hazards |= HazardProbes;
    if (index >= 5) hazards |= HazardQuake;
    if (index >= 6) hazards |= HazardCold;
    if (index >= 7) hazards |= HazardStorm;
    Rng rng{1000u + static_cast<std::uint64_t>(index) * 7919u};
    Site site = make_site("无尽班次", "未知扇区", "调度中心没有这片区域的地形图。凭塔灯和仪表找路。",
                          std::min(130.0f, 92.0f + 5.0f * static_cast<float>(index)),
                          3 + index % 3, 3 + std::min(2, index / 3),
                          std::max(70.0f, 112.0f - 3.0f * static_cast<float>(index)),
                          std::max(22.0f, 32.0f - static_cast<float>(index)), 14 + index,
                          5000u + static_cast<std::uint32_t>(index) * 31u, index >= 6 ? 0.6f : 0.0f,
                          0.7f + 0.04f * static_cast<float>(index), 0.5f, false,
                          false, index % 4 == 3, true, index >= 3, hazards);
    const float offset = rng.uniform(0, tau);
    for (int tower = 0; tower < site.towers; ++tower) {
        const float angle = offset + tau * static_cast<float>(tower) / static_cast<float>(site.towers);
        site.tower_spots[tower] = {0.50f * std::cos(angle), 0, 0.50f * std::sin(angle)};
    }
    return site;
}

std::span<const std::string_view> hazard_names(std::uint8_t hazards)
{
    static constexpr std::array all{std::string_view{"尘海"}, std::string_view{"太阳耀斑"},
                                    std::string_view{"月震"}, std::string_view{"失控探测车"},
                                    std::string_view{"低温"}, std::string_view{"静电尘暴"}};
    static std::array<std::string_view, 6> selected{};
    std::size_t count = 0;
    const std::array flags{HazardDust, HazardFlare, HazardQuake, HazardProbes, HazardCold, HazardStorm};
    for (std::size_t index = 0; index < flags.size(); ++index) {
        if (has(hazards, flags[index])) {
            selected[count++] = all[index];
        }
    }
    return std::span{selected}.first(count);
}

World::World(const Site &definition)
    : site(definition), rng_(definition.seed)
{
    const float scale = site.crater_scale;
    const int count = static_cast<int>(6 + 10 * scale);
    for (int index = 0; index < count; ++index) {
        const float radius = rng_.uniform(5.0f, 13.0f);
        craters_.push_back({rng_.uniform(-site.half_size, site.half_size),
                            rng_.uniform(-site.half_size, site.half_size), radius,
                            rng_.uniform(0.8f, 2.4f) * scale, rng_.uniform(0.5f, 1.1f) * scale});
    }
    build_terrain();
    place_towers();
    place_rocks();
    place_regions();
    place_ruins();
    place_cells();
    place_salvage();
    place_probes();
    build_nav();
    repair_reachability();
}

float World::terrain_function(float x, float z) const
{
    float height = 0.55f * std::sin(x * 0.07f + 1.7f) * std::cos(z * 0.06f - 0.4f) +
                   0.30f * std::sin((x + z) * 0.11f) + 0.12f * std::sin(x * 0.31f) * std::cos(z * 0.27f);
    for (const Crater &crater : craters_) {
        const float distance = std::hypot(x - crater.x, z - crater.z) / crater.radius;
        if (distance < 1.5f) {
            height += -crater.depth * (1.0f - smooth(0.25f, 1.0f, distance)) +
                      crater.rim * (smooth(0.70f, 1.0f, distance) - smooth(1.0f, 1.5f, distance));
        }
    }
    if (site.rille) {
        const float center = 10.0f * std::sin(x * 0.05f);
        const float distance = std::abs(z - center);
        const float half = site.half_size;
        const auto window = [half](float value, float low, float high) {
            return smooth(low * half, low * half + 3.0f, value) * (1.0f - smooth(high * half - 3.0f, high * half, value));
        };
        const float bridge = std::max(window(x, -0.42f, -0.22f), window(x, 0.18f, 0.38f));
        height -= 3.4f * (1.0f - smooth(2.6f, 4.8f, distance)) * (1.0f - bridge);
    }
    if (site.ridges) {
        for (int ray = 0; ray < 6; ++ray) {
            const float angle = static_cast<float>(ray) * tau / 6.0f + 0.3f;
            const float normal = x * std::cos(angle) + z * std::sin(angle);
            const float along = -x * std::sin(angle) + z * std::cos(angle);
            const float phase = std::fmod(along + 13.0f, 26.0f);
            const float gap = smooth(7.0f, 5.0f, phase) * (1.0f - smooth(21.0f, 19.0f, phase));
            height += 1.5f * (1.0f - smooth(1.0f, 2.8f, std::abs(normal))) * (1.0f - gap);
        }
    }
    // Landing pad and tower footings sit on flattened ground.
    height *= smooth(4.0f, 9.0f, std::hypot(x, z));
    for (int index = 0; index < site.towers; ++index) {
        const Vec3 &spot = site.tower_spots[index];
        const Vec3 tower{spot.x * site.half_size, 0, spot.z * site.half_size};
        const float distance = std::hypot(x - tower.x, z - tower.z);
        const float footing = 0.55f * std::sin(tower.x * 0.07f + 1.7f) * std::cos(tower.z * 0.06f - 0.4f) +
                              0.30f * std::sin((tower.x + tower.z) * 0.11f);
        height += (footing - height) * (1.0f - smooth(3.5f, 7.0f, distance));
    }
    return height;
}

void World::build_terrain()
{
    terrain_columns_ = static_cast<int>(2.0f * site.half_size / terrain_step) + 1;
    terrain_rows_ = terrain_columns_;
    heights_.resize(static_cast<std::size_t>(terrain_columns_) * static_cast<std::size_t>(terrain_rows_));
    for (int row = 0; row < terrain_rows_; ++row) {
        for (int column = 0; column < terrain_columns_; ++column) {
            const float x = -site.half_size + static_cast<float>(column) * terrain_step;
            const float z = -site.half_size + static_cast<float>(row) * terrain_step;
            heights_[static_cast<std::size_t>(row) * terrain_columns_ + column] = terrain_function(x, z);
        }
    }
}

float World::terrain_at(int column, int row) const
{
    return heights_[static_cast<std::size_t>(row) * static_cast<std::size_t>(terrain_columns_) +
                     static_cast<std::size_t>(column)];
}

float World::height(float x, float z) const
{
    const float fx = std::clamp((x + site.half_size) / terrain_step, 0.0f,
                                static_cast<float>(terrain_columns_ - 1));
    const float fz = std::clamp((z + site.half_size) / terrain_step, 0.0f,
                                static_cast<float>(terrain_rows_ - 1));
    const int column = std::min(static_cast<int>(fx), terrain_columns_ - 2);
    const int row = std::min(static_cast<int>(fz), terrain_rows_ - 2);
    const float tx = fx - static_cast<float>(column);
    const float tz = fz - static_cast<float>(row);
    const float a = terrain_at(column, row);
    const float b = terrain_at(column + 1, row);
    const float c = terrain_at(column, row + 1);
    const float d = terrain_at(column + 1, row + 1);
    return (a * (1 - tx) + b * tx) * (1 - tz) + (c * (1 - tx) + d * tx) * tz;
}

float World::slope(float x, float z) const
{
    const float dx = height(x + 0.5f, z) - height(x - 0.5f, z);
    const float dz = height(x, z + 0.5f) - height(x, z - 0.5f);
    return std::hypot(dx, dz);
}

bool World::in_bounds(Vec3 point) const
{
    return std::abs(point.x) <= site.half_size - 1.5f && std::abs(point.z) <= site.half_size - 1.5f;
}

bool World::traversable(Vec3 point) const
{
    if (!in_bounds(point) || slope(point.x, point.z) > 0.72f) {
        return false;
    }
    return std::ranges::none_of(rocks_, [point](const Rock &rock) {
        const float limit = rock.radius + rover_radius;
        return ground_distance(point, rock.center) < limit;
    });
}

void World::place_towers()
{
    for (int index = 0; index < site.towers; ++index) {
        const Vec3 &spot = site.tower_spots[index];
        const Vec3 position{spot.x * site.half_size, 0, spot.z * site.half_size};
        towers_.push_back({position});
    }
}

Vec3 World::random_open_point(float minimum_from_pad)
{
    for (int attempt = 0; attempt < 200; ++attempt) {
        const Vec3 point{rng_.uniform(-site.half_size + 8, site.half_size - 8), 0,
                         rng_.uniform(-site.half_size + 8, site.half_size - 8)};
        if (std::hypot(point.x, point.z) < minimum_from_pad || !traversable(point)) {
            continue;
        }
        return point;
    }
    return Vec3{0, 0, -minimum_from_pad};
}

void World::place_rocks()
{
    const float area = 4.0f * site.half_size * site.half_size;
    const int wanted = std::min(430, static_cast<int>(area / 100.0f * site.rock_density * 1.2f));
    for (int attempt = 0; attempt < wanted * 6 && static_cast<int>(rocks_.size()) < wanted; ++attempt) {
        const Vec3 point{rng_.uniform(-site.half_size + 2, site.half_size - 2), 0,
                         rng_.uniform(-site.half_size + 2, site.half_size - 2)};
        const float radius = rng_.uniform(0.9f, 2.3f);
        if (std::hypot(point.x, point.z) < 11.0f + radius || slope(point.x, point.z) > 0.55f) {
            continue;
        }
        if (std::ranges::any_of(towers_, [point](const Tower &tower) { return ground_distance(point, tower.position) < 5.5f; })) {
            continue;
        }
        if (site.rille) {
            const float center = 10.0f * std::sin(point.x * 0.05f);
            if (std::abs(point.z - center) < 5.0f) {
                continue;
            }
        }
        Rock rock{point, radius, rng_.uniform(1.2f, 3.0f) * (0.6f + radius * 0.3f), rng_.uniform(0, tau)};
        rock.center.y = height(point.x, point.z);
        rocks_.push_back(rock);
    }
}

void World::place_regions()
{
    if (has(site.hazards, HazardDust)) {
        const int count = site.half_size > 110 ? 5 : 4;
        for (int index = 0; index < count; ++index) {
            for (int attempt = 0; attempt < 60; ++attempt) {
                const Vec3 point{rng_.uniform(-site.half_size + 14, site.half_size - 14), 0,
                                 rng_.uniform(-site.half_size + 14, site.half_size - 14)};
                const float radius = rng_.uniform(6.0f, 9.5f);
                if (std::hypot(point.x, point.z) < 18 + radius ||
                    std::ranges::any_of(towers_, [point, radius](const Tower &tower) {
                        return ground_distance(point, tower.position) < radius + 6.0f;
                    })) {
                    continue;
                }
                dust_.push_back({point, radius});
                break;
            }
        }
    }
    if (has(site.hazards, HazardCold)) {
        for (int index = 0; index < 3; ++index) {
            const Vec3 point = random_open_point(16);
            cold_.push_back({point, rng_.uniform(7.0f, 11.0f)});
        }
    }
}

void World::place_ruins()
{
    if (!site.ruins) {
        return;
    }
    for (int index = 0; index < 9; ++index) {
        const Vec3 point = random_open_point(15);
        const float yaw = rng_.uniform(0, tau);
        const Vec3 side{std::cos(yaw) * 2.3f, 0, std::sin(yaw) * 2.3f};
        for (const float sign : {-1.0f, 1.0f}) {
            Vec3 pillar = point + side * sign;
            pillar.y = height(pillar.x, pillar.z);
            rocks_.push_back({pillar, 0.8f, 3.6f, yaw});
        }
        arches_.push_back({point, yaw});
    }
}

void World::place_cells()
{
    for (const Tower &tower : towers_) {
        for (int index = 0; index < site.cells_per_tower; ++index) {
            for (int attempt = 0; attempt < 80; ++attempt) {
                const float angle = rng_.uniform(0, tau);
                const float distance = rng_.uniform(9.0f, 26.0f);
                const Vec3 point{tower.position.x + std::cos(angle) * distance, 0,
                                 tower.position.z + std::sin(angle) * distance};
                if (!traversable(point) || std::hypot(point.x, point.z) < 10.0f ||
                    std::ranges::any_of(cells_, [point](const Cell &cell) { return ground_distance(point, cell.position) < 4.0f; })) {
                    continue;
                }
                const float roll = rng_.uniform(0, 1);
                CellKind kind = CellKind::Standard;
                if (roll < 0.20f) {
                    kind = CellKind::Charged;
                } else if (roll < 0.35f && site.heavy_cells) {
                    kind = CellKind::Heavy;
                } else if (roll < 0.47f && site.volatile_cells) {
                    kind = CellKind::Volatile;
                }
                cells_.push_back({point, kind});
                break;
            }
        }
    }
}

void World::place_salvage()
{
    while (static_cast<int>(salvage_.size()) < site.salvage) {
        const Vec3 point = random_open_point(10);
        if (std::ranges::any_of(cells_, [point](const Cell &cell) { return ground_distance(point, cell.position) < 3.0f; }) ||
            std::ranges::any_of(salvage_, [point](const Salvage &item) { return ground_distance(point, item.position) < 5.0f; })) {
            continue;
        }
        salvage_.push_back({point});
    }
}

void World::place_probes()
{
    if (!has(site.hazards, HazardProbes)) {
        return;
    }
    const int count = site.towers >= 4 ? 5 : 3;
    for (int index = 0; index < count; ++index) {
        for (int attempt = 0; attempt < 120; ++attempt) {
            const Vec3 from = random_open_point(12);
            const float angle = rng_.uniform(0, tau);
            const float length = rng_.uniform(16.0f, 28.0f);
            const Vec3 to{from.x + std::cos(angle) * length, 0, from.z + std::sin(angle) * length};
            bool clear = traversable(to);
            for (float step = 1.0f; clear && step < length; step += 1.0f) {
                clear = traversable({from.x + std::cos(angle) * step, 0, from.z + std::sin(angle) * step});
            }
            if (!clear) {
                continue;
            }
            probes_.push_back({from, to, rng_.uniform(0, 1)});
            break;
        }
    }
}

Vec3 World::probe_position(const Probe &probe, float time) const
{
    const float length = std::max(ground_distance(probe.from, probe.to), 1.0f);
    const float cycle = 2.0f * length / 4.2f;
    const float phase = std::fmod(time / cycle + probe.phase, 1.0f);
    const float t = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;
    const float eased = t * t * (3.0f - 2.0f * t);
    const Vec3 position = probe.from * (1 - eased) + probe.to * eased;
    return {position.x, height(position.x, position.z), position.z};
}

bool World::in_dust(Vec3 point) const
{
    return std::ranges::any_of(dust_, [point](const Region &region) {
        return ground_distance(point, region.center) < region.radius;
    });
}

bool World::in_cold(Vec3 point) const
{
    return std::ranges::any_of(cold_, [point](const Region &region) {
        return ground_distance(point, region.center) < region.radius;
    });
}

bool World::in_shade(Vec3 point) const
{
    if (std::ranges::any_of(towers_, [point](const Tower &tower) { return ground_distance(point, tower.position) < 4.4f; })) {
        return true;
    }
    if (std::ranges::any_of(arches_, [point](const Arch &arch) { return ground_distance(point, arch.position) < 2.6f; })) {
        return true;
    }
    // Shadows stretch away from the sun along a fixed ground direction.
    constexpr Vec3 light{-0.48f, 0.78f, 0.40f};
    const float horizontal_length = std::hypot(light.x, light.z);
    const Vec3 direction{-light.x / horizontal_length, 0, -light.z / horizontal_length};
    for (const Rock &rock : rocks_) {
        if (rock.height < 1.0f) {
            continue;
        }
        const Vec3 offset = point - rock.center;
        const float along = offset.x * direction.x + offset.z * direction.z;
        const float reach = rock.height * horizontal_length / light.y;
        if (along < 0 || along > rock.radius * 0.5f + reach) {
            continue;
        }
        const float across = std::abs(offset.x * direction.z - offset.z * direction.x);
        if (across < rock.radius * 0.9f) {
            return true;
        }
    }
    return false;
}

void World::build_nav()
{
    nav_columns_ = static_cast<int>(2.0f * site.half_size / nav_step);
    nav_rows_ = nav_columns_;
    nav_.assign(static_cast<std::size_t>(nav_columns_) * static_cast<std::size_t>(nav_rows_), 0);
    for (int row = 0; row < nav_rows_; ++row) {
        for (int column = 0; column < nav_columns_; ++column) {
            const Vec3 point{-site.half_size + (static_cast<float>(column) + 0.5f) * nav_step, 0,
                             -site.half_size + (static_cast<float>(row) + 0.5f) * nav_step};
            nav_[static_cast<std::size_t>(row) * nav_columns_ + column] = traversable(point) ? 1 : 0;
        }
    }
}

bool World::nav_open(int column, int row) const
{
    if (column < 0 || row < 0 || column >= nav_columns_ || row >= nav_rows_) {
        return false;
    }
    return nav_[static_cast<std::size_t>(row) * nav_columns_ + column] != 0;
}

namespace {

int nav_cell(float value, float half, int count)
{
    return std::clamp(static_cast<int>((value + half)), 0, count - 1);
}

std::vector<int> flood(const std::vector<std::uint8_t> &open, int columns, int rows, int start)
{
    std::vector<int> previous(open.size(), -1);
    if (start < 0 || open[static_cast<std::size_t>(start)] == 0) {
        return previous;
    }
    previous[static_cast<std::size_t>(start)] = start;
    std::vector<int> queue{start};
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const int current = queue[head];
        const int column = current % columns;
        const int row = current / columns;
        const int neighbours[]{column > 0 ? current - 1 : -1, column < columns - 1 ? current + 1 : -1,
                               row > 0 ? current - columns : -1, row < rows - 1 ? current + columns : -1};
        for (const int next : neighbours) {
            if (next >= 0 && open[static_cast<std::size_t>(next)] != 0 && previous[static_cast<std::size_t>(next)] < 0) {
                previous[static_cast<std::size_t>(next)] = current;
                queue.push_back(next);
            }
        }
    }
    return previous;
}

} // namespace

Vec3 World::snap(Vec3 point) const
{
    const int center_column = nav_cell(point.x, site.half_size, nav_columns_);
    const int center_row = nav_cell(point.z, site.half_size, nav_rows_);
    if (nav_open(center_column, center_row)) {
        return point;
    }
    // Prefer the closest open cell on the same side of whatever blocks this one.
    Vec3 best = pad;
    float best_distance = 1e9f;
    for (int row = center_row - 6; row <= center_row + 6; ++row) {
        for (int column = center_column - 6; column <= center_column + 6; ++column) {
            if (!nav_open(column, row)) {
                continue;
            }
            const Vec3 candidate{-site.half_size + (static_cast<float>(column) + 0.5f) * nav_step, 0,
                                 -site.half_size + (static_cast<float>(row) + 0.5f) * nav_step};
            const float distance = ground_distance(point, candidate);
            if (distance < best_distance && line_open(point, candidate)) {
                best_distance = distance;
                best = candidate;
            }
        }
    }
    return best;
}

bool World::reachable(Vec3 from, Vec3 to) const
{
    if (!traversable(to)) {
        return false;
    }
    const int start = nav_cell(snap(from).x, site.half_size, nav_columns_) +
                      nav_cell(snap(from).z, site.half_size, nav_rows_) * nav_columns_;
    const int goal = nav_cell(to.x, site.half_size, nav_columns_) +
                     nav_cell(to.z, site.half_size, nav_rows_) * nav_columns_;
    const auto previous = flood(nav_, nav_columns_, nav_rows_, start);
    return previous[static_cast<std::size_t>(goal)] >= 0;
}

bool World::line_open(Vec3 from, Vec3 to) const
{
    const float length = ground_distance(from, to);
    const int steps = std::max(1, static_cast<int>(std::ceil(length / 0.5f)));
    for (int index = 0; index <= steps; ++index) {
        const float t = static_cast<float>(index) / static_cast<float>(steps);
        if (!traversable(from * (1 - t) + to * t)) {
            return false;
        }
    }
    return true;
}

std::vector<Vec3> World::path(Vec3 from, Vec3 to) const
{
    const Vec3 start_point = snap(from);
    const Vec3 goal_point = snap(to);
    const int columns = nav_columns_;
    const int start = nav_cell(start_point.x, site.half_size, columns) + nav_cell(start_point.z, site.half_size, nav_rows_) * columns;
    const int goal = nav_cell(goal_point.x, site.half_size, columns) + nav_cell(goal_point.z, site.half_size, nav_rows_) * columns;
    if (!nav_open(goal % columns, goal / columns)) {
        return {};
    }
    const auto previous = flood(nav_, columns, nav_rows_, start);
    if (previous[static_cast<std::size_t>(goal)] < 0) {
        return {};
    }
    std::vector<int> cells;
    for (int at = goal; at != start; at = previous[static_cast<std::size_t>(at)]) {
        cells.push_back(at);
        if (cells.size() > previous.size()) {
            return {};
        }
    }
    std::ranges::reverse(cells);
    std::vector<Vec3> points{start_point};
    bool has_direction = false;
    Vec3 last_direction{0, 0, 0};
    for (const int cell : cells) {
        const Vec3 point{-site.half_size + (static_cast<float>(cell % columns) + 0.5f) * nav_step, 0,
                         -site.half_size + (static_cast<float>(cell / columns) + 0.5f) * nav_step};
        if (!points.empty()) {
            const Vec3 direction = point - points.back();
            if (has_direction && std::abs(direction.x * last_direction.z - direction.z * last_direction.x) < 0.001f) {
                points.back() = point;
                continue;
            }
            last_direction = direction;
            has_direction = true;
        }
        points.push_back(point);
    }
    points.push_back(traversable(to) ? to : goal_point);
    if (points.size() >= 2 && ground_distance(points[points.size() - 2], points.back()) < 0.5f) {
        points.pop_back();
    }
    // Pull the staircase straight: skip waypoints while the shortcut stays open.
    std::vector<Vec3> straight;
    std::size_t index = 0;
    while (index < points.size()) {
        std::size_t next = points.size() - 1;
        for (; next > index + 1; --next) {
            if (line_open(points[index], points[next])) {
                break;
            }
        }
        straight.push_back(points[next]);
        index = next + 1;
    }
    return straight;
}

bool World::targets_reachable() const
{
    const int start = nav_cell(0, site.half_size, nav_columns_) + nav_cell(0, site.half_size, nav_rows_) * nav_columns_;
    const auto previous = flood(nav_, nav_columns_, nav_rows_, start);
    const auto reached = [this, &previous](Vec3 point) {
        const int cell = nav_cell(point.x, site.half_size, nav_columns_) +
                         nav_cell(point.z, site.half_size, nav_rows_) * nav_columns_;
        return previous[static_cast<std::size_t>(cell)] >= 0;
    };
    for (const Tower &tower : towers_) {
        if (!reached(tower.position)) {
            return false;
        }
    }
    for (const Cell &cell : cells_) {
        if (!reached(cell.position)) {
            return false;
        }
    }
    for (const Salvage &item : salvage_) {
        if (!reached(item.position)) {
            return false;
        }
    }
    for (const Probe &probe : probes_) {
        if (!reached(probe.from) || !reached(probe.to)) {
            return false;
        }
    }
    return true;
}

void World::repair_reachability()
{
    for (int round = 0; round < 8 && !targets_reachable(); ++round) {
        const int start = nav_cell(0, site.half_size, nav_columns_) + nav_cell(0, site.half_size, nav_rows_) * nav_columns_;
        const auto previous = flood(nav_, nav_columns_, nav_rows_, start);
        const auto blocked = [this, &previous](Vec3 point) {
            const int cell = nav_cell(point.x, site.half_size, nav_columns_) +
                             nav_cell(point.z, site.half_size, nav_rows_) * nav_columns_;
            return previous[static_cast<std::size_t>(cell)] < 0;
        };
        std::vector<Vec3> isolated;
        for (const Tower &tower : towers_) {
            if (blocked(tower.position)) {
                isolated.push_back(tower.position);
            }
        }
        for (const Cell &cell : cells_) {
            if (blocked(cell.position)) {
                isolated.push_back(cell.position);
            }
        }
        for (const Salvage &item : salvage_) {
            if (blocked(item.position)) {
                isolated.push_back(item.position);
            }
        }
        if (isolated.empty()) {
            break;
        }
        for (const Vec3 &point : isolated) {
            std::erase_if(rocks_, [point](const Rock &rock) { return ground_distance(point, rock.center) < 7.0f; });
        }
        build_nav();
    }
    if (targets_reachable()) {
        return;
    }
    // Terrain can isolate a spot permanently; move pickups to open, reachable ground.
    for (Cell &cell : cells_) {
        if (!reachable(pad, cell.position)) {
            cell.position = reachable_point(10.0f);
        }
    }
    for (Salvage &item : salvage_) {
        if (!reachable(pad, item.position)) {
            item.position = reachable_point(10.0f);
        }
    }
    for (Tower &tower : towers_) {
        if (!reachable(pad, tower.position)) {
            tower.position = reachable_point(30.0f);
        }
    }
}

Vec3 World::reachable_point(float minimum_from_pad)
{
    for (int attempt = 0; attempt < 400; ++attempt) {
        const Vec3 point{rng_.uniform(-site.half_size + 10, site.half_size - 10), 0,
                         rng_.uniform(-site.half_size + 10, site.half_size - 10)};
        if (std::hypot(point.x, point.z) >= minimum_from_pad && reachable(pad, point)) {
            return point;
        }
    }
    return pad;
}

} // namespace lunar
