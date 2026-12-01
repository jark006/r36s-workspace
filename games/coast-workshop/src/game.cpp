#include "game.hpp"

#include <algorithm>
#include <cmath>

namespace workshop {
namespace {

using r36s::Action;

constexpr float square(float number)
{
    return number * number;
}

float distance2(Point a, Point b)
{
    return square(a.x - b.x) + square(a.y - b.y);
}

bool open(const Link &link, const Progress &progress)
{
    return link.repair == no_job || has(progress.repaired, link.repair);
}

void set(std::uint64_t &bits, int index)
{
    bits |= std::uint64_t{1} << index;
}

int menu_axis(const r36s::Input &input, int &previous, bool vertical)
{
    const float axis = vertical ? input.move_y : input.move_x;
    const int direction = axis > 0.55f ? 1 : axis < -0.55f ? -1 : 0;
    const int pressed = direction != previous ? direction : 0;
    previous = direction;
    if (input.pressed[vertical ? Action::Down : Action::Right]) {
        return 1;
    }
    return input.pressed[vertical ? Action::Up : Action::Left] ? -1 : pressed;
}

void change_setting(Progress &progress, int value)
{
    const int shift = progress.slot * 2;
    auto &board_value = progress.boards[progress.active];
    board_value = (board_value & ~(3 << shift)) | (value << shift);
}

void enter(Game &game, int district, Point point)
{
    game.progress.district = district;
    game.progress.player = point;
    set(game.progress.visited, district);
    game.driving = 0;
    announce(game, Notice::Arrived);
}

Event move(Game &game, const r36s::Input &input, float delta)
{
    auto &progress = game.progress;
    auto &point = progress.player;
    const float magnitude = std::hypot(input.move_x, input.move_y);
    game.driving = magnitude;
    if (magnitude < 0.001f) {
        return Event::None;
    }
    const float speed = on_road(progress.district, point) ? 188 : 152;
    const auto amount = delta * speed / std::max(1.0f, magnitude);
    const int steps = std::max(1, static_cast<int>(std::ceil(amount / 6)));
    const Point step{input.move_x * amount / steps, input.move_y * amount / steps};
    progress.facing = std::abs(step.x) > std::abs(step.y)
        ? static_cast<int>(step.x > 0 ? Dir::East : Dir::West)
        : static_cast<int>(step.y > 0 ? Dir::South : Dir::North);

    for (int i = 0; i < steps; ++i) {
        Point proposed{point.x + step.x, point.y + step.y};
        for (const auto &link : links) {
            const int direction = direction_from(link, progress.district);
            if (direction < 0) {
                continue;
            }
            const auto side = static_cast<Dir>(direction);
            const auto edge = crossing(side, 14);
            bool across = false;
            switch (side) {
            case Dir::East: across = proposed.x > edge.x && std::abs(proposed.y - edge.y) <= 33; break;
            case Dir::South: across = proposed.y > edge.y && std::abs(proposed.x - edge.x) <= 33; break;
            case Dir::West: across = proposed.x < edge.x && std::abs(proposed.y - edge.y) <= 33; break;
            case Dir::North: across = proposed.y < edge.y && std::abs(proposed.x - edge.x) <= 33; break;
            }
            if (!across) {
                continue;
            }
            if (open(link, progress)) {
                enter(game, other_side(link, progress.district), inside(opposite(side)));
                if (link.repair == ferry) {
                    game.view = View::Voyage;
                    game.voyage_time = 0;
                }
                return Event::Checkpoint;
            }
            game.notice_link = static_cast<int>(&link - links.data());
            announce(game, Notice::RoadClosed);
        }
        proposed.x = std::clamp(proposed.x, 14.0f, land_width - 14.0f);
        proposed.y = std::clamp(proposed.y, 14.0f, land_height - 14.0f);
        if (!solid(progress.district, {proposed.x, point.y})) {
            point.x = proposed.x;
        }
        if (!solid(progress.district, {point.x, proposed.y})) {
            point.y = proposed.y;
        }
    }
    return Event::None;
}

Event use(Game &game)
{
    const auto interaction = nearby(game);
    auto &progress = game.progress;
    game.detail = interaction.index;
    switch (interaction.kind) {
    case Nearby::Job:
        if (has(progress.repaired, interaction.index)) {
            game.view = View::Reply;
            return Event::Click;
        }
        game.view = View::Brief;
        set(progress.inspected, interaction.index);
        return Event::Checkpoint;
    case Nearby::Card:
        set(progress.cards, interaction.index);
        game.view = View::Card;
        return Event::Found;
    case Nearby::Crate:
        set(progress.crates, interaction.index);
        progress.spares += 2;
        announce(game, Notice::Spare);
        return Event::Found;
    case Nearby::Stop:
        set(progress.stops, progress.district);
        game.view = View::Rest;
        return Event::Checkpoint;
    case Nearby::None:
        return Event::None;
    }
    return Event::None;
}

Event repair(Game &game, const r36s::Input &input, int vertical, int horizontal)
{
    auto &progress = game.progress;
    const int index = progress.active;
    const auto &job = jobs[index];
    auto &current = progress.boards[index];
    if (input.pressed[Action::Back]) {
        progress.active = no_job;
        game.view = View::Drive;
        return Event::Checkpoint;
    }
    if (vertical) {
        progress.slot = (progress.slot + vertical + 3) % 3;
    }
    if (horizontal || input.pressed[Action::Confirm]) {
        const int direction = horizontal ? horizontal : 1;
        change_setting(progress, (setting(current, progress.slot) + direction + 4) % 4);
        game.test_result = -1;
        return Event::Click;
    }
    if (input.pressed[Action::ShoulderL]) {
        const int correct = setting(job.target, progress.slot);
        if (setting(current, progress.slot) == correct) {
            announce(game, Notice::AllAligned);
            return Event::Click;
        }
        if (progress.spares > 0) {
            change_setting(progress, correct);
            --progress.spares;
            game.test_result = -1;
            announce(game, Notice::Assisted);
            return Event::Checkpoint;
        }
        announce(game, Notice::NoSpares);
        return Event::Click;
    }
    if (!input.pressed[Action::ShoulderR]) {
        return Event::None;
    }
    game.test_result = board_test(index, current);
    if (game.test_result != 7) {
        announce(game, Notice::Tested);
        return Event::Click;
    }
    set(progress.repaired, index);
    progress.active = no_job;
    if (progress.pinned == index) {
        progress.pinned = no_job;
    }
    ++progress.spares;
    game.view = index == lighthouse ? View::Ending : View::Reply;
    return index == lighthouse ? Event::Finish : Event::Repaired;
}

} // namespace

Progress new_progress()
{
    Progress progress;
    for (int index = 0; index < job_count; ++index) {
        progress.boards[index] = jobs[index].start;
    }
    return progress;
}

Game new_game(std::optional<Progress> saved)
{
    Game game;
    game.progress = saved.value_or(new_progress());
    return game;
}

Interaction nearby(const Game &game)
{
    const auto &progress = game.progress;
    const auto at = progress.player;
    Interaction nearest;
    float best = square(54);
    const auto consider = [&](Nearby kind, int index, Point point) {
        const float distance = distance2(at, point);
        if (distance < best) {
            nearest = {kind, index};
            best = distance;
        }
    };
    const int district = progress.district;
    for (int index = district * jobs_per_district; index < (district + 1) * jobs_per_district; ++index) {
        consider(Nearby::Job, index, jobs[index].at);
    }
    for (int local = 0; local < finds_per_district; ++local) {
        const int index = district * finds_per_district + local;
        if (!has(progress.cards, index)) {
            consider(Nearby::Card, index, postcards[index].at);
        }
        if (!has(progress.crates, index)) {
            consider(Nearby::Crate, index, crate_spots[local]);
        }
    }
    consider(Nearby::Stop, district, stop);
    return nearest;
}

int suggested_job(const Game &game)
{
    const auto &progress = game.progress;
    if (has(progress.repaired, lighthouse)) {
        return no_job;
    }
    const auto reachable = [&](int district) {
        return progress.district == district || route_step(progress.district, district, progress.repaired) >= 0;
    };
    if (reachable(5)) {
        return can_repair(game, lighthouse) ? lighthouse : generator;
    }
    if (reachable(4)) {
        return 24;
    }
    if (reachable(2)) {
        return 12;
    }
    if (reachable(1)) {
        return ferry;
    }
    return progress.district == 3 ? 18 : 0;
}

int target_job(const Game &game)
{
    return game.progress.pinned != no_job ? game.progress.pinned : suggested_job(game);
}

std::optional<Point> guidance(const Game &game)
{
    const int target = target_job(game);
    if (target == no_job) {
        return std::nullopt;
    }
    const auto &progress = game.progress;
    const int district = target / jobs_per_district;
    if (district == progress.district) {
        return jobs[target].at;
    }
    const int step = route_step(progress.district, district, progress.repaired);
    if (step < 0) {
        return std::nullopt;
    }
    return crossing(static_cast<Dir>(direction_from(links[step], progress.district)));
}

bool can_travel(const Game &game, int district)
{
    const auto &progress = game.progress;
    const int origin = progress.district;
    return district != origin && has(progress.stops, origin) && has(progress.stops, district) &&
        distance2(progress.player, stop) < square(77) && route_step(origin, district, progress.repaired) >= 0;
}

bool can_repair(const Game &game, int index)
{
    return index != lighthouse || has(game.progress.repaired, generator);
}

int board_test(int index, std::uint8_t board_value)
{
    const auto difference = jobs[index].target ^ board_value;
    int passed = 0;
    // A series circuit only powers a terminal when every earlier lead is connected.
    bool powered = true;
    for (int slot = 0; slot < 3; ++slot) {
        const bool matches = setting(difference, slot) == 0;
        if (jobs[index].kit == Kit::Wiring) {
            powered &= matches;
        }
        if (matches && powered) {
            passed |= 1 << slot;
        }
    }
    return passed;
}

void announce(Game &game, Notice notice, float seconds)
{
    game.notice = notice;
    game.notice_time = seconds;
}

Event update(Game &game, const r36s::Input &input, float delta)
{
    const auto &pressed = input.pressed;
    auto &progress = game.progress;
    game.age = std::fmod(game.age + delta, 240.0f);
    game.notice_time = std::max(0.0f, game.notice_time - delta);
    const int vertical = menu_axis(input, game.stick_y, true);
    const int horizontal = menu_axis(input, game.stick_x, false);
    const bool confirm = pressed[Action::Confirm];
    const bool back = pressed[Action::Back];
    if (game.view == View::Title) {
        if (!confirm && !pressed[Action::Pause]) {
            return Event::None;
        }
        game.view = progress.active == no_job ? View::Drive : View::Repair;
        game.detail = progress.active;
        return Event::Click;
    }
    if (pressed[Action::Pause]) {
        if (game.view == View::Pause) {
            game.view = game.paused;
            return Event::Click;
        }
        game.paused = game.view;
        game.view = View::Pause;
        game.pause_row = 0;
        return Event::Save;
    }
    switch (game.view) {
    case View::Drive:
        if (pressed[Action::Menu]) {
            game.map_district = progress.district;
            game.view = View::Map;
            return Event::Click;
        }
        return confirm ? use(game) : move(game, input, delta);
    case View::Brief:
        if (confirm && can_repair(game, game.detail)) {
            progress.active = game.detail;
            progress.slot = 0;
            game.test_result = -1;
            game.view = View::Repair;
            return Event::Checkpoint;
        }
        if (back) {
            game.view = View::Drive;
        }
        return Event::None;
    case View::Repair:
        return repair(game, input, vertical, horizontal);
    case View::Voyage:
        game.voyage_time += delta;
        if (confirm || game.voyage_time >= 2.5f) {
            game.view = View::Drive;
            announce(game, Notice::Arrived);
        }
        return Event::None;
    case View::Reply:
    case View::Card:
    case View::Ending:
        if (back || confirm) {
            game.view = View::Drive;
            game.notice_time = 0;
        }
        return Event::None;
    case View::Rest:
        if (confirm || pressed[Action::Menu]) {
            game.map_district = progress.district;
            game.view = View::Map;
            return Event::Click;
        }
        if (back) {
            game.view = View::Drive;
        }
        return Event::None;
    case View::Map: {
        if (back || pressed[Action::Menu]) {
            game.view = View::Drive;
            return Event::Click;
        }
        const int col = std::clamp(game.map_district % 3 + horizontal, 0, 2);
        const int row = std::clamp(game.map_district / 3 + vertical, 0, 1);
        game.map_district = row * 3 + col;
        if (pressed[Action::ShoulderL]) {
            game.view = View::Album;
            return Event::Click;
        }
        if (pressed[Action::ShoulderR]) {
            if (can_travel(game, game.map_district)) {
                enter(game, game.map_district, stop);
                game.view = View::Drive;
                return Event::Checkpoint;
            }
            announce(game, Notice::TravelUnavailable, 3.5f);
        }
        if (confirm && has(progress.visited, game.map_district)) {
            game.list_row = 0;
            game.view = View::Journal;
            return Event::Click;
        }
        return horizontal || vertical ? Event::Click : Event::None;
    }
    case View::Journal: {
        if (back || pressed[Action::Menu]) {
            game.view = View::Map;
            return Event::Click;
        }
        game.list_row = (game.list_row + vertical + jobs_per_district) % jobs_per_district;
        const int job = game.map_district * jobs_per_district + game.list_row;
        if (confirm && !has(progress.repaired, job)) {
            progress.pinned = progress.pinned == job ? no_job : job;
            return Event::Checkpoint;
        }
        return vertical ? Event::Click : Event::None;
    }
    case View::Album:
        if (back || pressed[Action::Menu]) {
            game.view = View::Map;
            return Event::Click;
        }
        game.album_row = ((game.album_row / finds_per_district + horizontal + districts) % districts) * finds_per_district +
            (game.album_row % finds_per_district + vertical + finds_per_district) % finds_per_district;
        return vertical || horizontal ? Event::Click : Event::None;
    case View::Pause:
        game.pause_row = (game.pause_row + vertical + 3) % 3;
        if (back || (confirm && game.pause_row == 0)) {
            game.view = game.paused;
            return Event::Click;
        }
        if (confirm) {
            return game.pause_row == 1 ? Event::Save : Event::Exit;
        }
        return vertical ? Event::Click : Event::None;
    case View::Title:
        break;
    }
    return Event::None;
}

bool debug_view(Game &game, std::string_view name)
{
    if (name == "title") {
        return true;
    }
    game.view = View::Drive;
    if (name == "play") {
        return true;
    }
    if (name == "broadcast") {
        set(game.progress.repaired, radio_station);
        return true;
    }
    if (name == "lake" || name == "rail" || name == "orchard" || name == "harbor" || name == "cape") {
        const int district = name == "lake" ? 1 : name == "rail" ? 2 : name == "orchard" ? 3 : name == "harbor" ? 4 : 5;
        game.progress.visited = (1u << districts) - 1;
        game.progress.player = jobs[district * jobs_per_district].at;
        if (district == 1) {
            game.progress.player = {620, 704};
        }
        game.progress.district = district;
        return true;
    }
    if (name == "repair" || name == "wiring" || name == "tuning") {
        const int index = name == "wiring" ? 1 : name == "tuning" ? 2 : 0;
        if (index == 1) {
            game.progress.boards[index] = board(0, 0, 1);
            game.test_result = board_test(index, game.progress.boards[index]);
        }
        game.detail = index;
        game.progress.active = index;
        game.progress.player = jobs[index].at;
        game.progress.spares = 3;
        set(game.progress.inspected, index);
        game.view = View::Repair;
        return true;
    }
    if (name == "map" || name == "journal" || name == "album") {
        for (int index : {0, 1, 4, 6, 8, 18}) {
            set(game.progress.repaired, index);
        }
        game.progress.cards = 0b100101;
        game.progress.visited = 0b011011;
        game.progress.stops = 0b001011;
        game.map_district = 1;
        game.view = name == "map" ? View::Map : name == "journal" ? View::Journal : View::Album;
        return true;
    }
    if (name == "pause") {
        game.view = View::Pause;
        return true;
    }
    if (name == "voyage") {
        game.progress.district = 4;
        game.progress.player = inside(Dir::North);
        game.view = View::Voyage;
        return true;
    }
    if (name == "ending") {
        game.progress.district = 5;
        game.progress.player = jobs[lighthouse].at;
        set(game.progress.repaired, lighthouse);
        game.detail = lighthouse;
        game.view = View::Ending;
        return true;
    }
    return false;
}

} // namespace workshop
