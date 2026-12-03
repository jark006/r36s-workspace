#ifndef LUNAR_RELAY_SITE_HPP
#define LUNAR_RELAY_SITE_HPP

#include "r36s_runtime.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace lunar {

using r36s::Vec3;

constexpr int site_count = 10;
constexpr int max_towers = 5;
constexpr int max_cells_per_tower = 4;
constexpr float rover_radius = 0.52f;

enum class CellKind : std::uint8_t { Standard, Heavy, Charged, Volatile };
constexpr std::array cell_names{"标准电池", "重型电池", "满电电池", "不稳定电池"};

enum Hazard : std::uint8_t {
    HazardNone = 0,
    HazardDust = 1,
    HazardFlare = 2,
    HazardQuake = 4,
    HazardProbes = 8,
    HazardCold = 16,
    HazardStorm = 32,
};
constexpr std::uint8_t operator&(std::uint8_t a, Hazard b) { return a & static_cast<std::uint8_t>(b); }
constexpr bool has(std::uint8_t hazards, Hazard hazard) { return (hazards & hazard) != 0; }
std::span<const std::string_view> hazard_names(std::uint8_t hazards);

struct Site {
    std::string_view name;
    std::string_view subtitle;
    std::string_view briefing;
    float half_size;
    float base_time;
    float tower_time;
    int towers;
    int cells_per_tower;
    int salvage;
    std::uint32_t seed;
    float night;
    float rock_density;
    float crater_scale;
    bool rille;
    bool ridges;
    bool ruins;
    bool heavy_cells;
    bool volatile_cells;
    std::uint8_t hazards;
    // Tower positions as fractions of half_size.
    std::array<Vec3, max_towers> tower_spots;
};

extern const std::array<Site, site_count> sites;

Site endless_site(int sector);

struct Rock {
    Vec3 center;
    float radius;
    float height;
    float yaw;
};

struct Cell {
    Vec3 position;
    CellKind kind;
};

struct Salvage {
    Vec3 position;
};

struct Tower {
    Vec3 position;
};

struct Probe {
    Vec3 from;
    Vec3 to;
    float phase;
};

struct Region {
    Vec3 center;
    float radius;
};

struct Arch {
    Vec3 position;
    float yaw;
};

struct Crater {
    float x;
    float z;
    float radius;
    float depth;
    float rim;
};

// Deterministic generator so host self-tests and the handheld build the same world.
class Rng {
public:
    explicit Rng(std::uint64_t seed) : state_(seed * 0x9e3779b97f4a7c15ull + 0x1234567ull) {}
    std::uint64_t next()
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        return state_;
    }
    float uniform(float low, float high)
    {
        return low + (high - low) * static_cast<float>(next() % 100000u) / 100000.0f;
    }
    int integer(int low, int high) { return low + static_cast<int>(next() % static_cast<std::uint64_t>(high - low + 1)); }

private:
    std::uint64_t state_;
};

class World {
public:
    explicit World(const Site &site);

    const Site site;
    Vec3 pad{0, 0, 0};

    float height(float x, float z) const;
    float slope(float x, float z) const;
    bool traversable(Vec3 point) const;
    bool in_bounds(Vec3 point) const;

    std::span<const Rock> rocks() const { return rocks_; }
    std::span<const Cell> cells() const { return cells_; }
    std::span<const Tower> towers() const { return towers_; }
    std::span<const Salvage> salvage() const { return salvage_; }
    std::span<const Probe> probes() const { return probes_; }
    std::span<const Region> dust() const { return dust_; }
    std::span<const Region> cold() const { return cold_; }
    std::span<const Arch> arches() const { return arches_; }
    std::span<const Crater> craters() const { return craters_; }
    Vec3 probe_position(const Probe &probe, float time) const;
    bool in_dust(Vec3 point) const;
    bool in_cold(Vec3 point) const;
    bool in_shade(Vec3 point) const;

    // Terrain mesh: regular grid of quads with per-face normals.
    static constexpr float terrain_step = 2.0f;
    int terrain_columns() const { return terrain_columns_; }
    int terrain_rows() const { return terrain_rows_; }
    float terrain_at(int column, int row) const;

    // Navigation grid with 1 m cells.
    static constexpr float nav_step = 1.0f;
    int nav_columns() const { return nav_columns_; }
    int nav_rows() const { return nav_rows_; }
    bool nav_open(int column, int row) const;
    bool reachable(Vec3 from, Vec3 to) const;
    std::vector<Vec3> path(Vec3 from, Vec3 to) const;
    bool targets_reachable() const;
    // Nearest open cell center to a point.
    Vec3 snap(Vec3 point) const;
    bool line_open(Vec3 from, Vec3 to) const;

private:
    void build_terrain();
    void place_towers();
    void place_rocks();
    void place_regions();
    void place_ruins();
    void place_cells();
    void place_salvage();
    void place_probes();
    void build_nav();
    void repair_reachability();
    Vec3 reachable_point(float minimum_from_pad);
    float terrain_function(float x, float z) const;
    Vec3 random_open_point(float minimum_from_pad);

    std::vector<float> heights_;
    int terrain_columns_{};
    int terrain_rows_{};
    std::vector<std::uint8_t> nav_;
    int nav_columns_{};
    int nav_rows_{};
    std::vector<Rock> rocks_;
    std::vector<Cell> cells_;
    std::vector<Tower> towers_;
    std::vector<Salvage> salvage_;
    std::vector<Probe> probes_;
    std::vector<Region> dust_;
    std::vector<Region> cold_;
    std::vector<Arch> arches_;
    std::vector<Crater> craters_;
    Rng rng_;
};

} // namespace lunar

#endif
