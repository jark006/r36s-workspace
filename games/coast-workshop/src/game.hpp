#pragma once

#include "r36s_runtime.hpp"
#include "world.hpp"

#include <filesystem>
#include <optional>
#include <vector>

namespace workshop {

enum class View { Title, Drive, Brief, Repair, Reply, Map, Journal, Album, Card, Rest, Pause, Ending, Voyage };
enum class Notice { None, RoadClosed, Arrived, Spare, Tested, Assisted, AllAligned, NoSpares, Saved, TravelUnavailable };
enum class Event { None, Click, Checkpoint, Repaired, Found, Finish, Save, Exit };

enum class Nearby { None, Job, Card, Crate, Stop };

struct Interaction {
    Nearby kind{Nearby::None};
    int index{};
};

struct Progress {
    std::uint64_t repaired{}, inspected{}, cards{}, crates{};
    std::uint64_t visited{1}, stops{};
    std::array<std::uint8_t, job_count> boards{};
    Point player{start};
    int district{}, facing{}, spares{};
    int pinned{no_job}, active{no_job}, slot{};
    bool operator==(const Progress &) const = default;
};

struct Game {
    Progress progress;
    View view{View::Title}, paused{View::Drive};
    int map_district{}, list_row{}, album_row{}, pause_row{}, detail{};
    int stick_x{}, stick_y{};
    bool quit{}, save_failed{};
    float age{}, notice_time{}, driving{}, voyage_time{};
    Notice notice{Notice::None};
    int notice_link{-1};
    int test_result{-1};
};

Progress new_progress();
Game new_game(std::optional<Progress> saved = std::nullopt);
Interaction nearby(const Game &game);
int suggested_job(const Game &game);
int target_job(const Game &game);
std::optional<Point> guidance(const Game &game);
bool can_travel(const Game &game, int district);
bool can_repair(const Game &game, int index);
int board_test(int job, std::uint8_t board_value);
Event update(Game &game, const r36s::Input &input, float delta);
void announce(Game &game, Notice notice, float seconds = 2.6f);
bool debug_view(Game &game, std::string_view name);
std::optional<Progress> load_progress(const std::filesystem::path &path);
bool save_progress(const std::filesystem::path &path, const Progress &progress);

class Driver {
public:
    r36s::Input input(const Game &game, float delta);
    bool finished(const Game &game) const;

private:
    int district_{-1};
    Point destination_{-1, -1};
    std::vector<Point> path_;
    std::size_t step_{};
};

int self_test();

} // namespace workshop
