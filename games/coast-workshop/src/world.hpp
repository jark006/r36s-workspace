#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace workshop {

constexpr int width = 640;
constexpr int height = 480;
constexpr int land_width = 1280;
constexpr int land_height = 960;
constexpr int districts = 6;
constexpr int jobs_per_district = 6;
constexpr int finds_per_district = 3;
constexpr int job_count = districts * jobs_per_district;
constexpr int find_count = districts * finds_per_district;
constexpr int no_job = -1;
constexpr int ferry = 6;
constexpr int lighthouse = 30;
constexpr int radio_station = 31;
constexpr int generator = 32;

struct Point {
    float x{};
    float y{};
    bool operator==(const Point &) const = default;
};

struct Box {
    int x, y, w, h;
};

enum class Terrain { Woods, Rock, Water, Field, Buildings };
enum class Kit { Assembly, Wiring, Tuning };
enum class Landmark { Shop, Bridge, Ferry, Signal, Station, Lift, Mill, Beacon };
enum class Dir { East, South, West, North };

struct District {
    std::string_view name, description, rest;
    std::uint32_t grass, shade, foliage, roof, water;
    Terrain terrain;
    std::array<Box, 3> obstacles;
    std::array<Box, 4> lanes;
};

struct Job {
    Point at;
    Kit kit;
    std::uint8_t start, target;
    Landmark landmark;
    std::string_view name, owner, problem, done;
    std::array<std::string_view, 3> clues;
};

struct Postcard {
    Point at;
    std::string_view title, message;
};

struct Link {
    int from, to;
    Dir direction;
    int repair;
    std::string_view name;
};

constexpr std::uint8_t board(int first, int second, int third)
{
    return static_cast<std::uint8_t>(first | (second << 2) | (third << 4));
}

constexpr int setting(int board_value, int slot)
{
    return (board_value >> (slot * 2)) & 3;
}

constexpr Point stop{640, 552};
constexpr Point start{461, 482};
constexpr std::array<Point, finds_per_district> crate_spots{{{385, 182}, {927, 788}, {1145, 389}}};
constexpr std::array links{
    Link{0, 1, Dir::East, 0, "青溪木桥"},
    Link{0, 3, Dir::South, no_job, "苹果坡公路"},
    Link{1, 2, Dir::East, 7, "滨湖道口"},
    Link{1, 4, Dir::South, ferry, "芦汀渡船"},
    Link{2, 5, Dir::South, 12, "白岩隧道"},
    Link{3, 4, Dir::East, 18, "果园渠桥"},
    Link{4, 5, Dir::East, 24, "海堤升降桥"},
};

extern const std::array<District, districts> world;
extern const std::array<Job, job_count> jobs;
extern const std::array<Postcard, find_count> postcards;
extern const std::array<std::string_view, 3> kit_names;
extern const std::array<std::array<std::string_view, 3>, 3> slot_names;
extern const std::array<std::array<std::string_view, 4>, 3> values;

constexpr Dir opposite(Dir dir)
{
    return static_cast<Dir>((static_cast<int>(dir) + 2) % 4);
}

int direction_from(const Link &link, int district);
int other_side(const Link &link, int district);
bool solid(int district, Point point);
bool on_road(int district, Point point);
Point crossing(Dir direction, float inset = 0);
Point inside(Dir direction);
int route_step(int district, int destination, std::uint64_t repaired);
int district_repaired(int district, std::uint64_t repaired);
bool has(std::uint64_t bits, int index);

} // namespace workshop
