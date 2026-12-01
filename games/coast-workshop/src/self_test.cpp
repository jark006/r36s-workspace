#include "game.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace workshop {
namespace {

using r36s::Action;

Event press(Game &game, Action action)
{
    r36s::Input input;
    input.pressed[action] = true;
    return update(game, input, 0.016f);
}

void drive(Game &game, float x, float y, float delta)
{
    r36s::Input input;
    input.move_x = x;
    input.move_y = y;
    update(game, input, delta);
}

bool replay(float delta)
{
    auto game = new_game();
    Driver driver;
    bool ending_seen = false;
    for (int frame = 0; frame < 18000 && !driver.finished(game); ++frame) {
        ending_seen |= update(game, driver.input(game, delta), delta) == Event::Finish;
    }
    if (!driver.finished(game) || !ending_seen || std::popcount(game.progress.visited) != districts) {
        std::fprintf(stderr, "autoplay: dt %.3f region %d point %.2f %.2f view %d repairs %d cards %d crates %d stops %d\n",
                     delta, game.progress.district, game.progress.player.x, game.progress.player.y,
                     static_cast<int>(game.view), std::popcount(game.progress.repaired), std::popcount(game.progress.cards),
                     std::popcount(game.progress.crates), std::popcount(game.progress.stops));
        return false;
    }
    return true;
}

} // namespace

int self_test()
{
    int failures = 0;
    const auto check = [&](bool condition, const char *description) {
        if (!condition) {
            std::fprintf(stderr, "coast-workshop: %s\n", description);
            ++failures;
        }
    };

    auto game = new_game();
    check(press(game, Action::Confirm) == Event::Click && game.view == View::Drive, "launch");
    check(suggested_job(game) == 0 && route_step(0, 1, 0) == -1 && route_step(0, 3, 0) >= 0,
          "open orchard road and gated lake");
    drive(game, 1, 0, 0.1f);
    check(game.progress.player.x > start.x && game.progress.player.y == start.y, "driving");
    game.progress.player = {1265, 480};
    drive(game, 1, 0, 0.25f);
    check(game.progress.district == 0 && game.progress.player.x == 1266 && game.notice == Notice::RoadClosed,
          "closed bridge stops the van");

    game.progress.player = jobs[0].at;
    check(press(game, Action::Confirm) == Event::Checkpoint && game.view == View::Brief, "meet resident");
    check(press(game, Action::Confirm) == Event::Checkpoint && game.view == View::Repair, "open workbench");
    check(press(game, Action::ShoulderR) == Event::Click && game.test_result == 2 && !has(game.progress.repaired, 0),
          "unsuccessful test reports matching assembly slots");
    check(press(game, Action::Confirm) == Event::Click && setting(game.progress.boards[0], 0) == 1,
          "adjust current slot");
    press(game, Action::Down);
    press(game, Action::Down);
    check(press(game, Action::Pause) == Event::Save && game.view == View::Pause && game.progress.slot == 2,
          "pause with an active, partially adjusted workbench");
    press(game, Action::Down);
    press(game, Action::Down);
    check(press(game, Action::Confirm) == Event::Exit, "save and exit menu command");

    auto directory = std::filesystem::temp_directory_path() / "coast-workshop-XXXXXX";
    auto directory_name = directory.string();
    if (mkdtemp(directory_name.data()) == nullptr) {
        std::fprintf(stderr, "coast-workshop: could not create test save directory\n");
        return 1;
    }
    directory = directory_name;
    const auto file = directory / "progress.sav";
    check(!load_progress(file), "fresh save path");
    check(save_progress(file, game.progress), "save workbench");
    const auto saved = load_progress(file);
    check(saved && *saved == game.progress, "exact position, slots and workbench survive reload");
    game = new_game(saved);
    press(game, Action::Confirm);
    check(game.view == View::Repair && game.progress.active == 0 && game.progress.slot == 2,
          "continue returns to active workbench");
    press(game, Action::Back);
    press(game, Action::Confirm);
    press(game, Action::Confirm);
    check(setting(game.progress.boards[0], 0) == 1, "another visit keeps earlier adjustments");
    press(game, Action::Down);
    press(game, Action::Down);
    press(game, Action::Confirm);
    press(game, Action::Confirm);
    check(press(game, Action::ShoulderR) == Event::Repaired && has(game.progress.repaired, 0),
          "correct configuration repairs bridge");
    press(game, Action::Confirm);
    game.progress.player = {1265, 480};
    drive(game, 1, 0, 0.25f);
    check(game.progress.district == 1 && has(game.progress.visited, 1), "van crosses repaired bridge");

    game.progress.player = stop;
    press(game, Action::Confirm);
    check(has(game.progress.stops, 1) && game.view == View::Rest, "register lake rest stop");
    press(game, Action::Back);
    game.progress.player = {14, 480};
    drive(game, -1, 0, 0.25f);
    game.progress.player = stop;
    press(game, Action::Confirm);
    press(game, Action::Confirm);
    press(game, Action::Right);
    check(can_travel(game, 1) && press(game, Action::ShoulderR) == Event::Checkpoint &&
          game.progress.district == 1 && game.progress.player == stop,
          "fast travel only between registered rest stops");
    press(game, Action::Menu);
    press(game, Action::Confirm);
    check(press(game, Action::Confirm) == Event::Checkpoint && game.progress.pinned == 6,
          "journal stores a marked job");
    check(board_test(1, board(0, 0, 3)) == 1, "wiring reports an interrupted series circuit");
    check(board_test(2, board(0, 1, 2)) == 6, "tuning reports independent dials");
    check(!can_travel(game, 3), "unregistered stop cannot be targeted");

    game.view = View::Drive;
    game.progress.player = crate_spots[0];
    const int before = game.progress.spares;
    check(press(game, Action::Confirm) == Event::Found && game.progress.spares == before + 2,
          "discover supply crate");
    press(game, Action::Confirm);
    check(game.progress.spares == before + 2, "crate cannot be claimed twice");
    game.progress.player = jobs[6].at;
    press(game, Action::Confirm);
    press(game, Action::Confirm);
    check(press(game, Action::ShoulderL) == Event::Checkpoint &&
          setting(game.progress.boards[6], 0) == setting(jobs[6].target, 0) && game.progress.spares == before + 1,
          "spare adjusts selected part and consumes one unit");
    press(game, Action::Back);
    game.progress.player = postcards[3].at;
    check(press(game, Action::Confirm) == Event::Found && has(game.progress.cards, 3) && game.view == View::Card,
          "postcard pickup");
    check(save_progress(file, game.progress) && load_progress(file) == game.progress, "travel, journal and collection round-trip");

    auto invalid = game.progress;
    invalid.player.x = std::nanf("");
    check(!save_progress(file, invalid) && load_progress(file) == game.progress, "invalid position does not replace save");
    {
        std::ofstream corrupt(file, std::ios::binary | std::ios::app);
        corrupt.put(0);
    }
    check(!load_progress(file), "reject trailing bytes");
    check(save_progress(file, game.progress), "restore test save");
    {
        std::fstream corrupt(file, std::ios::binary | std::ios::in | std::ios::out);
        corrupt.seekp(17);
        corrupt.put('k');
    }
    check(!load_progress(file), "reject bad checksum");
    std::error_code error;
    std::filesystem::remove_all(directory, error);

    for (const auto &link : links) {
        auto journey = new_game();
        journey.view = View::Drive;
        journey.progress.district = link.from;
        journey.progress.player = inside(link.direction);
        if (link.repair != no_job) {
            journey.progress.repaired |= std::uint64_t{1} << link.repair;
        }
        const Point edge = crossing(link.direction);
        const Point at = journey.progress.player;
        drive(journey, (edge.x - at.x) / 20, (edge.y - at.y) / 20, 0.25f);
        check(journey.progress.district == link.to, "each repaired road opens at its actual map edge");
        if (link.repair == ferry) {
            check(journey.view == View::Voyage, "ferry route boards the boat");
            press(journey, Action::Confirm);
            check(journey.view == View::Drive && journey.progress.player == inside(Dir::North), "ferry disembarks");
        }
    }
    auto cape = new_game();
    cape.progress.district = lighthouse / jobs_per_district;
    cape.progress.player = jobs[lighthouse].at;
    cape.view = View::Drive;
    press(cape, Action::Confirm);
    press(cape, Action::Confirm);
    check(cape.view == View::Brief && suggested_job(cape) == generator, "lighthouse needs the local power supply");

    check(replay(0.10f) && replay(0.25f), "all repairs and discoveries reachable through real movement and controls");
    if (failures == 0) {
        std::printf("coast-workshop: %d districts, %d repairs, %d postcards and %d crates verified\n",
                    districts, job_count, find_count, find_count);
    }
    return failures ? 1 : 0;
}

} // namespace workshop
