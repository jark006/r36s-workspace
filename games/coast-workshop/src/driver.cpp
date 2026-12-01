#include "game.hpp"

#include <algorithm>
#include <cmath>

namespace workshop {
namespace {

using r36s::Action;

constexpr float cell = 32;
constexpr int columns = land_width / static_cast<int>(cell);
constexpr int rows = land_height / static_cast<int>(cell);
constexpr int nodes = columns * rows;

Point center(int index)
{
    return {(index % columns + 0.5f) * cell, (index / columns + 0.5f) * cell};
}

bool clear(int district, Point first, Point second)
{
    const auto pieces = std::max(1, static_cast<int>(std::ceil(std::hypot(second.x - first.x, second.y - first.y) / 5)));
    for (int piece = 0; piece <= pieces; ++piece) {
        const float t = static_cast<float>(piece) / pieces;
        if (solid(district, {std::lerp(first.x, second.x, t), std::lerp(first.y, second.y, t)})) {
            return false;
        }
    }
    return true;
}

int nearest(int district, Point point)
{
    int nearest_cell = -1;
    float shortest = cell * 2;
    for (int index = 0; index < nodes; ++index) {
        const auto at = center(index);
        const auto distance = std::hypot(at.x - point.x, at.y - point.y);
        if (distance < shortest && clear(district, at, point)) {
            shortest = distance;
            nearest_cell = index;
        }
    }
    return nearest_cell;
}

std::vector<Point> find_path(int district, Point from, Point to)
{
    const int start_node = nearest(district, from);
    const int end_node = nearest(district, to);
    if (start_node == -1 || end_node == -1) {
        return {};
    }
    std::array<int, nodes> parent;
    parent.fill(-1);
    std::array<int, nodes> queue;
    int tail = 1;
    queue[0] = start_node;
    parent[start_node] = start_node;
    for (int head = 0; head < tail && parent[end_node] == -1; ++head) {
        const int at = queue[head];
        constexpr std::array directions{1, columns, -1, -columns};
        for (const int direction : directions) {
            const int next = at + direction;
            if (next < 0 || next >= nodes || parent[next] != -1 ||
                (std::abs(direction) == 1 && at / columns != next / columns) ||
                !clear(district, center(at), center(next))) {
                continue;
            }
            parent[next] = at;
            queue[tail++] = next;
        }
    }
    if (parent[end_node] == -1) {
        return {};
    }
    std::vector<Point> result{to};
    for (int at = end_node; at != start_node; at = parent[at]) {
        result.push_back(center(at));
    }
    result.push_back(center(start_node));
    std::ranges::reverse(result);

    // Eliminate unnecessary waypoints when the direct segment stays clear.
    std::vector<Point> direct;
    for (std::size_t first = 0; first < result.size();) {
        std::size_t last = result.size() - 1;
        while (last > first && !clear(district, from, result[last])) {
            --last;
        }
        from = result[last];
        direct.push_back(from);
        first = last + 1;
    }
    return direct;
}

r36s::Input press(Action action)
{
    r36s::Input input;
    input.pressed[action] = true;
    return input;
}

} // namespace

bool Driver::finished(const Game &game) const
{
    const auto &progress = game.progress;
    return progress.repaired == (std::uint64_t{1} << job_count) - 1 &&
        progress.cards == (std::uint64_t{1} << find_count) - 1 &&
        progress.crates == (std::uint64_t{1} << find_count) - 1 &&
        progress.stops == (std::uint64_t{1} << districts) - 1;
}

r36s::Input Driver::input(const Game &game, float delta)
{
    const auto &progress = game.progress;
    switch (game.view) {
    case View::Title:
    case View::Brief:
    case View::Reply:
    case View::Card:
    case View::Ending:
        return press(Action::Confirm);
    case View::Repair: {
        const int index = progress.active;
        const auto current = progress.boards[index];
        const auto target = jobs[index].target;
        if (current == target) {
            return press(Action::ShoulderR);
        }
        if (setting(current, progress.slot) != setting(target, progress.slot)) {
            return press(Action::Confirm);
        }
        return press(Action::Down);
    }
    case View::Drive:
        break;
    case View::Voyage:
        return {};
    default:
        return press(Action::Back);
    }
    if (finished(game)) {
        return {};
    }
    const int district = progress.district;
    const auto at = progress.player;
    Point goal{};
    Interaction wanted{};
    std::optional<Dir> edge;
    const auto head_to = [&](int destination) {
        const int step = route_step(district, destination, progress.repaired);
        if (step >= 0) {
            edge = static_cast<Dir>(direction_from(links[step], district));
            goal = crossing(*edge, 2);
        }
    };
    if (const int main = suggested_job(game); main != no_job) {
        if (main / jobs_per_district == district) {
            wanted = {Nearby::Job, main};
            goal = jobs[main].at;
        } else {
            head_to(main / jobs_per_district);
        }
    } else {
        for (int region = 0; region < districts && wanted.kind == Nearby::None && !edge; ++region) {
            const int first = region * jobs_per_district;
            const int find = region * finds_per_district;
            for (int index = first; index < first + jobs_per_district; ++index) {
                if (!has(progress.repaired, index)) {
                    wanted = {Nearby::Job, index};
                    goal = jobs[index].at;
                    break;
                }
            }
            for (int local = 0; local < finds_per_district && wanted.kind == Nearby::None; ++local) {
                if (!has(progress.cards, find + local)) {
                    wanted = {Nearby::Card, find + local};
                    goal = postcards[find + local].at;
                } else if (!has(progress.crates, find + local)) {
                    wanted = {Nearby::Crate, find + local};
                    goal = crate_spots[local];
                }
            }
            if (wanted.kind == Nearby::None && !has(progress.stops, region)) {
                wanted = {Nearby::Stop, region};
                goal = stop;
            }
            if (wanted.kind != Nearby::None && region != district) {
                wanted = {};
                head_to(region);
            }
        }
    }
    const auto reached = nearby(game);
    if (wanted.kind != Nearby::None && wanted.kind == reached.kind && wanted.index == reached.index &&
        std::hypot(goal.x - at.x, goal.y - at.y) < 22) {
        return press(Action::Confirm);
    }
    if (!edge && wanted.kind == Nearby::None) {
        return {};
    }
    if (district != district_ || goal != destination_) {
        district_ = district;
        destination_ = goal;
        path_ = find_path(district, at, edge ? inside(*edge) : goal);
        if (!path_.empty() && edge) {
            path_.push_back(goal);
        }
        step_ = 0;
    }
    while (step_ < path_.size() && std::hypot(path_[step_].x - at.x, path_[step_].y - at.y) < 0.25f) {
        ++step_;
    }
    if (step_ >= path_.size()) {
        return {};
    }
    const auto next = path_[step_];
    const auto speed = on_road(district, at) ? 188.0f : 152.0f;
    const float amount = std::max(delta * speed, std::hypot(next.x - at.x, next.y - at.y));
    r36s::Input input;
    input.move_x = (next.x - at.x) / amount;
    input.move_y = (next.y - at.y) / amount;
    return input;
}

} // namespace workshop
