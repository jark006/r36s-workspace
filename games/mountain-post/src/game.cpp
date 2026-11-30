#include "game.hpp"
#include "r36s_save.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace post {
namespace {

constexpr int office_door = static_cast<int>(addresses.size());
constexpr float gate_top = 309;
constexpr float gate_bottom = 351;
constexpr float path_y = 330;
constexpr float door_radius = 28;
constexpr std::array save_header{
    std::byte{'M'}, std::byte{'P'}, std::byte{'S'}, std::byte{'T'}, std::byte{1},
};

int next_letter(Progress progress, int after)
{
    for (int offset = 1; offset <= office_door; ++offset) {
        const int index = (after + offset) % office_door;
        if (!progress.has(index)) {
            return index;
        }
    }
    return no_letter;
}

bool within(Point player, Point door)
{
    return std::hypot(player.x - door.x, player.y - door.y) <= door_radius;
}

void open_bag(Game &game, View return_to)
{
    game.bag_return = return_to;
    game.page = game.active == no_letter ? game.progress.last : game.active;
    game.view = View::Satchel;
}

void notify(Game &game, Notice notice)
{
    game.notice = notice;
    game.notice_time = 2.6f;
}

bool in_river(Area area, Point point)
{
    return area == Area::East && point.x > river_left && point.x < river_right &&
        (point.y < bridge_top || point.y > bridge_bottom);
}

void walk(Game &game, Point direction, float delta)
{
    const float magnitude = std::hypot(direction.x, direction.y);
    const float step = 138 * delta / std::max(1.0f, magnitude);
    const Point previous = game.player;
    float next_x = game.player.x + direction.x * step;
    if (game.player.y >= gate_top && game.player.y <= gate_bottom) {
        if (next_x < 0 && game.area != Area::West) {
            next_x += width;
            game.area = game.area == Area::Office ? Area::West : Area::Office;
        } else if (next_x >= width && game.area != Area::East) {
            next_x -= width;
            game.area = game.area == Area::Office ? Area::East : Area::Office;
        }
    }
    next_x = std::clamp(next_x, 0.0f, width - 0.01f);
    if (!in_river(game.area, {next_x, game.player.y})) {
        game.player.x = next_x;
    }
    const float next_y = std::clamp(game.player.y + direction.y * step, 279.0f, 421.0f);
    if (!in_river(game.area, {game.player.x, next_y})) {
        game.player.y = next_y;
    }
    if (direction.x != 0) {
        game.facing_left = direction.x < 0;
    }

    const float moved_x = std::abs(previous.x - game.player.x);
    const float moved = std::hypot(std::min(moved_x, width - moved_x), previous.y - game.player.y);
    game.stride = moved > 0.05f ? std::fmod(game.stride + moved, 48.0f) : 0;
}

Event deliver(Game &game, int target)
{
    if (target == office_door) {
        if (game.progress.finished) {
            game.view = View::Ending;
        } else if (game.progress.ready()) {
            game.progress.finished = true;
            game.view = View::Ending;
            return Event::Finish;
        } else {
            notify(game, Notice::Office);
        }
        return Event::None;
    }
    if (game.progress.has(target)) {
        notify(game, Notice::Delivered);
    } else if (game.active != target) {
        notify(game, Notice::WrongDoor);
    } else {
        game.progress.delivered |= 1u << target;
        game.progress.last = target;
        game.active = next_letter(game.progress, target);
        game.notice_time = 0;
        game.view = View::Reply;
        return Event::Delivery;
    }
    return Event::None;
}

} // namespace

std::string_view area_name(Area area)
{
    switch (area) {
    case Area::West: return "风铃坡";
    case Area::Office: return "山间邮局";
    case Area::East: return "溪桥";
    }
    return {};
}

Game new_game(Progress progress)
{
    Game game{};
    game.progress = progress;
    game.active = next_letter(progress, progress.last);
    if (progress.finished) {
        game.player = {office.x, start.y};
    } else if (progress.last != no_letter) {
        const auto &address = addresses[progress.last];
        game.area = address.area;
        game.player = {address.door.x, address.door.y + 11};
    }
    return game;
}

std::optional<int> nearby_door(const Game &game)
{
    if (game.area == Area::Office && within(game.player, office)) {
        return office_door;
    }
    for (int index = 0; index < office_door; ++index) {
        const auto &address = addresses[index];
        if (game.area == address.area && within(game.player, address.door)) {
            return index;
        }
    }
    return std::nullopt;
}

Event update(Game &game, const r36s::Input &input, float seconds)
{
    using r36s::Action;
    const float delta = std::clamp(seconds, 0.0f, 0.05f);
    game.age = std::fmod(game.age + delta, 840.0f);
    game.notice_time = std::max(0.0f, game.notice_time - delta);
    const bool confirm = input.pressed[Action::Confirm];
    const bool back = input.pressed[Action::Back];
    const bool pause = input.pressed[Action::Pause];
    const bool horizontal = game.view == View::Satchel;
    const float axis = horizontal ? input.move_x : input.move_y;
    const int direction = (axis > 0.55f) - (axis < -0.55f);
    const int navigation = direction == game.navigation ? 0 : direction;
    game.navigation = direction;

    switch (game.view) {
    case View::Title:
        if (confirm || pause) {
            game.view = View::Walk;
            if (game.progress.delivered == 0) {
                open_bag(game, View::Walk);
            }
        } else if (back) {
            game.quit = true;
        }
        break;
    case View::Walk:
        if (pause) {
            game.choice = 0;
            game.view = View::Pause;
        } else if (back) {
            open_bag(game, View::Walk);
            return Event::Page;
        } else {
            walk(game, {input.move_x, input.move_y}, delta);
            if (confirm) {
                if (const auto door = nearby_door(game)) {
                    return deliver(game, *door);
                }
                notify(game, Notice::CheckBag);
            }
        }
        break;
    case View::Satchel: {
        const int shoulder = static_cast<int>(input.pressed[Action::ShoulderR]) -
                             static_cast<int>(input.pressed[Action::ShoulderL]);
        const int flip = shoulder == 0 ? navigation : shoulder;
        if (back || pause || confirm) {
            if (confirm && !game.progress.has(game.page)) {
                game.active = game.page;
            }
            game.view = game.bag_return;
            return Event::Page;
        }
        if (flip != 0) {
            game.page = (game.page + flip + office_door) % office_door;
            return Event::Page;
        }
        break;
    }
    case View::Reply:
        if (confirm || back) {
            game.view = View::Walk;
        }
        break;
    case View::Pause: {
        const int count = game.progress.finished ? 4 : 3;
        game.choice = (game.choice + navigation + count) % count;
        if (pause || back || (confirm && game.choice == 0)) {
            game.view = View::Walk;
        } else if (confirm && game.choice == 1) {
            game.view = View::Title;
        } else if (confirm && game.choice == 2) {
            game.quit = true;
        } else if (confirm) {
            game.choice = 0;
            game.view = View::Restart;
        }
        break;
    }
    case View::Restart:
        if (back || pause || (confirm && game.choice == 0)) {
            game.choice = 0;
            game.view = View::Pause;
        } else if (confirm) {
            game = new_game();
            open_bag(game, View::Walk);
            return Event::Restart;
        } else if (navigation != 0) {
            game.choice = 1 - game.choice;
        }
        break;
    case View::Ending:
        if (back) {
            open_bag(game, View::Ending);
            return Event::Page;
        }
        if (confirm || pause) {
            game.view = View::Walk;
        }
        break;
    }
    return Event::None;
}

r36s::Input autoplay(const Game &game)
{
    using r36s::Action;
    r36s::Input input{};
    if (game.view != View::Walk) {
        input.pressed[Action::Confirm] = game.view != View::Ending;
        return input;
    }
    const Area target_area = game.active == no_letter ? Area::Office : addresses[game.active].area;
    const Point target = game.active == no_letter ? office : addresses[game.active].door;
    const int door = game.active == no_letter ? office_door : game.active;
    if (nearby_door(game) == door) {
        input.pressed[Action::Confirm] = true;
    } else if (std::abs(game.player.y - path_y) > 4 &&
               (game.area != target_area || std::abs(game.player.x - target.x) > 6)) {
        input.move_y = game.player.y < path_y ? 1.0f : -1.0f;
    } else if (game.area != target_area) {
        input.move_x = game.area < target_area ? 1.0f : -1.0f;
    } else if (std::abs(game.player.x - target.x) > 6) {
        input.move_x = game.player.x < target.x ? 1.0f : -1.0f;
    } else {
        input.move_y = game.player.y < target.y ? 1.0f : -1.0f;
    }
    return input;
}

bool debug_view(Game &game, std::string_view name)
{
    if (name == "title") {
        return true;
    }
    if (name == "play" || name == "pause" || name == "satchel") {
        game.view = name == "pause" ? View::Pause : View::Walk;
        if (name == "satchel") {
            open_bag(game, View::Walk);
        }
        return true;
    }
    if (name == "slope" || name == "bridge" || name == "reply") {
        game.view = View::Walk;
        game.area = name == "bridge" ? Area::East : Area::West;
        game.player = name == "bridge" ? Point{338, 332} : Point{189, 304};
        if (name == "reply") {
            game.player = {173, 308};
            deliver(game, 0);
        }
        return true;
    }
    if (name == "over") {
        game = new_game({all_delivered, office_door - 1, true});
        game.view = View::Ending;
        return true;
    }
    return false;
}

Progress load_progress(const std::filesystem::path &path)
{
    std::array<std::byte, 8> record{};
    if (r36s::save_read_at(path, record) != record.size() ||
        !std::ranges::equal(save_header, std::span{record}.first<5>())) {
        return {};
    }
    const unsigned mask = std::to_integer<unsigned>(record[5]);
    const int last = std::to_integer<int>(record[6]) - 1;
    const unsigned finished = std::to_integer<unsigned>(record[7]);
    const bool valid_last = mask == 0 ? last == no_letter :
        last >= 0 && last < office_door && (mask & (1u << last)) != 0;
    if (mask > all_delivered || !valid_last || finished > 1 ||
        (finished != 0 && mask != all_delivered)) {
        return {};
    }
    return {mask, last, finished != 0};
}

bool save_progress(const std::filesystem::path &path, Progress progress)
{
    std::array<std::byte, 8> record{};
    std::ranges::copy(save_header, record.begin());
    record[5] = static_cast<std::byte>(progress.delivered);
    record[6] = static_cast<std::byte>(progress.last + 1);
    record[7] = static_cast<std::byte>(progress.finished);
    return r36s::save_write_at(path, record);
}

} // namespace post
