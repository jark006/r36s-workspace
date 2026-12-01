#include "scene.hpp"
#include "landscape.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <initializer_list>
#include <string>

namespace workshop {
namespace {

using r36s::Color;
using r36s::Gfx;

constexpr auto ink = color(0x273c36);
constexpr auto deep = color(0x334b42);
constexpr auto muted = color(0x5f6b57);
constexpr auto cream = color(0xf7e9c7);
constexpr auto pale = color(0xfff4d8);
constexpr auto paper = color(0xe6d4aa);
constexpr auto edge = color(0xbba781);
constexpr auto rust = color(0x994b38);
constexpr auto good = color(0x3d715c);
constexpr auto gold = color(0xf6c16d);
constexpr auto white = color(0xffedc6);

// UI dimensions are expressed relative to the runtime's 16 px CJK atlas.
constexpr float font_scale = 16.0f / 20;

void text(Gfx &gfx, float x, float y, float scale, Color fill, std::string_view value)
{
    gfx.text(x, y, scale * font_scale, fill, value);
}

void centered(Gfx &gfx, float x, float y, float scale, Color fill, std::string_view value)
{
    gfx.text_centered(x, y, scale * font_scale, fill, value);
}

void right(Gfx &gfx, float x, float y, float scale, Color fill, std::string_view value)
{
    gfx.text_right(x, y, scale * font_scale, fill, value);
}

float measure(Gfx &gfx, float scale, std::string_view value)
{
    return gfx.text_width(scale * font_scale, value);
}

void sheet(Gfx &gfx, float x, float y, float w, float h)
{
    gfx.rect(x + 5, y + 7, w, h, color(0x162b28, .30f));
    gfx.rect(x, y, w, h, edge);
    gfx.rect(x + 2, y + 2, w - 4, h - 4, cream);
    gfx.rect(x + 6, y + 5, w - 12, 2, pale);
}

void dim(Gfx &gfx)
{
    gfx.rect(0, 0, width, height, color(0x263a32, .43f));
}

void labels(Gfx &gfx, float x, float y, std::initializer_list<std::pair<std::string_view, std::string_view>> items,
            Color body = ink, Color key_fill = deep, Color key_text = white)
{
    for (const auto &[key, caption] : items) {
        const auto w = measure(gfx, .83f, key) + 14;
        gfx.rect(x, y + 1, w, 21, key_fill);
        centered(gfx, x + w * .5f, y + 1, .83f, key_text, key);
        text(gfx, x + w + 7, y, .91f, body, caption);
        x += w + measure(gfx, .91f, caption) + 25;
    }
}

std::string amount(int number, std::string_view tail)
{
    return std::to_string(number) + std::string(tail);
}

std::string count(int current, int total)
{
    return std::to_string(current) + " / " + std::to_string(total);
}

void diamond(Gfx &gfx, float x, float y, Color fill, int size = 5)
{
    for (int py = -size; py <= size; ++py) {
        const auto half = size - std::abs(py);
        gfx.rect(x - half, y + py, 2 * half + 1, 1, fill);
    }
}

void map_tile(Gfx &gfx, int district, float x, float y, float w, float h, bool visited)
{
    const auto &area = world[district];
    gfx.rect(x, y, w, h, visited ? color(area.grass) : color(0xaaa88a));
    const auto draw_box = [&](Box box, Color fill) {
        gfx.rect(x + box.x * w / land_width, y + box.y * h / land_height,
                 box.w * w / land_width, box.h * h / land_height, fill);
    };
    for (std::size_t i = 0; i < area.obstacles.size(); ++i) {
        const bool water = area.terrain == Terrain::Water || (i == 2 && (district == 0 || district == 4));
        draw_box(area.obstacles[i], visited ? color(water ? area.water : area.shade) : color(0x92937c));
    }
    const auto path = visited ? color(0xe3d0a3) : color(0xc1baa0);
    draw_box({0, 451, land_width, 58}, path);
    draw_box({609, 0, 62, land_height}, path);
    for (const auto &lane : area.lanes) {
        draw_box(lane, path);
    }
}

void minimap(const Game &game, Gfx &gfx)
{
    const auto &p = game.progress;
    constexpr float x = 479, y = 19, w = 142, h = 106;
    gfx.rect(x - 3, y - 3, w + 6, h + 6, deep);
    map_tile(gfx, p.district, x, y, w, h, true);
    const auto place = [&](Point point) {
        return Point{x + point.x * w / land_width, y + point.y * h / land_height};
    };
    for (int i = p.district * jobs_per_district; i < (p.district + 1) * jobs_per_district; ++i) {
        const auto at = place(jobs[i].at);
        if (!has(p.repaired, i)) {
            diamond(gfx, at.x, at.y, ink, 4);
            diamond(gfx, at.x, at.y, i == target_job(game) ? gold : paper, 2);
        }
    }
    for (const auto &link : links) {
        const int side = direction_from(link, p.district);
        if (side < 0) {
            continue;
        }
        const auto at = place(crossing(static_cast<Dir>(side), 25));
        const bool open = link.repair == no_job || has(p.repaired, link.repair);
        gfx.rect(at.x - 3, at.y - 3, 6, 6, open ? color(0x3e7060) : rust);
    }
    const auto parking = place(stop);
    gfx.rect(parking.x - 2, parking.y - 2, 4, 4, color(0x446b5a));
    const auto at = place(p.player);
    gfx.rect(at.x - 4, at.y - 4, 8, 8, ink);
    gfx.rect(at.x - 3, at.y - 3, 6, 6, pale);
}

std::string notice_text(const Game &game)
{
    if (game.notice_time <= 0) {
        return {};
    }
    const auto &progress = game.progress;
    switch (game.notice) {
    case Notice::None: return {};
    case Notice::RoadClosed: {
        if (game.notice_link < 0) {
            return {};
        }
        const auto &link = links[game.notice_link];
        std::string text{link.name};
        text += "未开放";
        if (link.repair != no_job) {
            text += "  ·  ";
            text += jobs[link.repair].name;
        }
        return text;
    }
    case Notice::Arrived: return "抵达  " + std::string(world[progress.district].name);
    case Notice::Spare: return "补给箱  ·  备件 +2";
    case Notice::Tested: return "调节后重新试机";
    case Notice::Assisted: return "已更换当前部件  ·  备件 -1";
    case Notice::AllAligned: return "当前部件已经对齐";
    case Notice::NoSpares: return "备件用完了，仍可按线索手动调节。";
    case Notice::Saved: return "已保存当前位置和修理进度";
    case Notice::TravelUnavailable: return "请在已登记的停车点出发，并选择另一处已登记的停车点。";
    }
    return {};
}

void nav_arrow(Gfx &gfx, const Game &game, Point target)
{
    const auto origin = camera(game);
    target.x -= origin.x;
    target.y -= origin.y;
    const auto [px, py] = game.progress.player;
    if (target.x > 36 && target.x < 604 && target.y > 92 && target.y < 370) {
        return;
    }
    const Point player{px - origin.x, py - origin.y};
    const float dx = target.x - player.x;
    const float dy = target.y - player.y;
    if (std::hypot(dx, dy) < 32) {
        return;
    }
    const float divisor = std::max(std::abs(dx) / 197, std::abs(dy) / 106);
    const float x = std::clamp(320 + dx / divisor, 59.0f, 455.0f);
    const float y = std::clamp(238 + dy / divisor, 122.0f, 346.0f);
    const float angle = std::atan2(dy, dx);
    gfx.rect(x - 13, y - 13, 26, 26, deep);
    gfx.rect_rotated(x - std::cos(angle) * 2, y - std::sin(angle) * 2, 14, 3, angle, gold);
    gfx.rect_rotated(x + std::cos(angle) * 3, y + std::sin(angle) * 3, 9, 3, angle + .66f, gold);
    gfx.rect_rotated(x + std::cos(angle) * 3, y + std::sin(angle) * 3, 9, 3, angle - .66f, gold);
}

void hud(Gfx &gfx, const Game &game)
{
    const auto &p = game.progress;
    gfx.rect(18, 16, 176, 59, deep);
    gfx.rect(18, 16, 4, 59, color(world[p.district].roof));
    text(gfx, 30, 20, 1.30f, white, world[p.district].name);
    const auto record = "修理  " + count(district_repaired(p.district, p.repaired), jobs_per_district);
    text(gfx, 30, 48, .83f, paper, record);
    right(gfx, 184, 48, .83f, paper, amount(p.spares, " 个备件"));
    minimap(game, gfx);
    if (has(p.repaired, radio_station)) {
        gfx.rect(478, 132, 143, 27, deep);
        text(gfx, 487, 133, .81f, gold, "白岬广播  ·  过溪");
    }
    if (const auto target = guidance(game)) {
        nav_arrow(gfx, game, *target);
    }

    const auto near = nearby(game);
    if (near.kind != Nearby::None) {
        gfx.rect(18, 370, 295, 44, deep);
        std::string_view caption;
        switch (near.kind) {
        case Nearby::Job:
            caption = has(p.repaired, near.index) ? jobs[near.index].owner : jobs[near.index].name;
            break;
        case Nearby::Card: caption = "拾取路边明信片"; break;
        case Nearby::Crate: caption = "打开补给箱"; break;
        case Nearby::Stop: caption = world[p.district].rest; break;
        case Nearby::None: break;
        }
        labels(gfx, 30, 381, {{"A", caption}}, white, paper, deep);
    }
    const int target = target_job(game);
    const auto feedback = game.save_failed ? std::string{"存档失败，将自动重试"} : notice_text(game);
    if (!feedback.empty()) {
        const auto w = measure(gfx, .9f, feedback) + 30;
        gfx.rect(320 - w * .5f, 86, w, 27, deep);
        centered(gfx, 320, 86, .9f, white, feedback);
    }
    gfx.rect(0, 430, width, 50, color(0x273f36));
    if (target != no_job) {
        diamond(gfx, 27, 453, gold, 4);
        text(gfx, 40, 440, .93f, white, jobs[target].name);
        text(gfx, 40 + measure(gfx, .93f, jobs[target].name) + 16, 441, .83f, paper,
                 world[target / jobs_per_district].name);
    } else {
        text(gfx, 24, 440, .93f, white, std::popcount(p.repaired) == job_count ? "沿海随行" : "灯塔已点亮  ·  自由探索");
    }
    labels(gfx, 413, 441, {{"Select", "地图"}, {"Start", "暂停"}}, white, paper, deep);
}

void title(Gfx &gfx, const Game &game)
{
    title_landscape(gfx, game.age);
    gfx.rect(30, 40, 364, 219, color(0x263e34, .96f));
    gfx.rect(30, 40, 364, 5, color(0xddad6d));
    text(gfx, 52, 65, .95f, color(0xe5c68d), "从青溪村到白岬");
    text(gfx, 49, 90, 3.20f, white, "山海修理铺");
    gfx.rect(52, 169, 285, 1, color(0x789080));
    text(gfx, 52, 184, .97f, white, "开着修理车，沿着山路去看海。");
    const bool resumed = game.progress.active != no_job || game.progress.player != start ||
        game.progress.repaired != 0 || game.progress.inspected != 0 ||
        game.progress.cards != 0 || game.progress.crates != 0 || game.progress.stops != 0 ||
        game.progress.visited != 1;
    labels(gfx, 52, 219, {{"A", resumed ? "继续旅程" : "出发"}}, white, gold, ink);
}

void work_icon(Gfx &gfx, int kit, int value, float x, float y)
{
    constexpr std::array wires{0xa8483c, 0xc89939, 0x477d8e, 0xebe2c7};
    if (kit == 1) {
        gfx.rect(x - 11, y - 3, 23, 7, ink);
        gfx.rect(x - 9, y - 1, 19, 3, color(wires[value]));
        gfx.rect(x - 13, y - 4, 6, 9, color(0x9a886f));
        gfx.rect(x + 7, y - 4, 6, 9, color(0x9a886f));
        return;
    }
    if (kit == 2) {
        gfx.rect(x - 11, y - 9, 22, 18, deep);
        for (int i = 0; i < 4; ++i) {
            gfx.rect(x - 8 + i * 5, y - 3 - i, 3, 8 + i, i <= value ? gold : color(0x738478));
        }
        return;
    }
    const int size = 5 + value * 2;
    gfx.rect(x - size, y - size * 0.6f, size * 2, size * 1.2f, muted);
    gfx.rect(x - size * .6f, y - size, size * 1.2f, size * 2, muted);
    gfx.rect(x - 2, y - 2, 4, 4, paper);
}

void repair_view(Gfx &gfx, const Game &game)
{
    const auto &p = game.progress;
    const int index = p.active;
    const auto &job = jobs[index];
    const int kit = static_cast<int>(job.kit);
    const auto current = p.boards[index];
    sheet(gfx, 22, 21, 596, 436);
    gfx.rect(24, 23, 592, 83, deep);
    text(gfx, 41, 32, .96f, gold, kit_names[kit]);
    text(gfx, 41, 57, 1.5f, white, job.name);
    right(gfx, 592, 38, .93f, white, amount(p.spares, " 个备件"));
    right(gfx, 592, 66, .77f, paper, job.owner);
    text(gfx, 42, 110, .90f, muted, "部件与检修线索");
    right(gfx, 585, 110, .90f, muted, "当前设置");
    for (int slot = 0; slot < 3; ++slot) {
        const int y = 138 + slot * 72;
        const bool selected = p.slot == slot;
        const int value = setting(current, slot);
        gfx.rect(40, y, 560, 63, selected ? pale : paper);
        gfx.rect(40, y, 4, 63, selected ? rust : edge);
        text(gfx, 55, y + 3, 1.04f, ink, slot_names[kit][slot]);
        text(gfx, 55, y + 34, .91f, muted, job.clues[slot]);
        gfx.rect(454, y + 10, 113, 42, selected ? color(0xe6bf81) : cream);
        work_icon(gfx, kit, value, 478, y + 31);
        text(gfx, 507, y + 15, 1.03f, ink, values[kit][value]);
        const auto result = game.test_result < 0 ? edge : has(game.test_result, slot) ? good : rust;
        gfx.rect(578, y + 22, 10, 17, result);
    }
    const auto note = notice_text(game);
    if (!note.empty()) {
        text(gfx, 42, 356, .94f, rust, note);
    } else if (job.kit == Kit::Wiring) {
        text(gfx, 42, 356, .87f, muted, "指示灯依次通电。第一个红灯亮起时，先查那一路。");
    } else {
        text(gfx, 42, 356, .87f, muted, "试机后，绿灯表示该项通过。");
    }
    gfx.rect(41, 389, 558, 1, edge);
    labels(gfx, 42, 407, {{"上下", "选部件"}, {"左右 / A", "调节"}, {"R1", "试机"}, {"L1", "用备件"}, {"B", "先离开"}});
}

void message(Gfx &gfx, const Game &game)
{
    const auto &p = game.progress;
    const auto &area = world[p.district];
    const auto &job = jobs[game.detail];
    const auto &postcard = postcards[game.detail % find_count];
    std::string_view category, name, from, body, action;
    switch (game.view) {
    case View::Brief:
        category = kit_names[static_cast<int>(job.kit)];
        name = job.name;
        from = job.owner;
        body = job.problem;
        action = "开始检修";
        break;
    case View::Reply:
        category = "试机通过";
        name = job.name;
        from = job.owner;
        body = job.done;
        action = "继续上路";
        break;
    case View::Ending:
        category = "白岬灯塔";
        name = "灯亮了";
        from = job.owner;
        body = job.done;
        action = "继续旅行";
        break;
    case View::Card:
        category = "明信片";
        name = postcard.title;
        from = area.name;
        body = postcard.message;
        action = "收进册子";
        break;
    case View::Rest:
        category = "已登记停车点";
        name = area.rest;
        from = area.name;
        body = "在停车点打开地图，可以前往其他已登记的停车点。";
        action = "打开地图";
        break;
    default:
        return;
    }
    sheet(gfx, 30, 158, 580, 229);
    gfx.rect(32, 160, 576, 7, color(area.roof));
    text(gfx, 50, 173, .91f, rust, category);
    text(gfx, 50, 202, 1.56f, ink, name);
    right(gfx, 586, 222, .86f, muted, from);
    gfx.rect(50, 255, 536, 1, edge);
    text(gfx, 51, 270, .94f, ink, body);
    if (game.view == View::Brief) {
        if (can_repair(game, game.detail)) {
            text(gfx, 51, 307, .87f, muted, "线索会留在检修台上，随时可以回来接着修。");
            labels(gfx, 51, 342, {{"A", action}, {"B", "稍后再来"}});
        } else {
            text(gfx, 51, 307, .94f, rust, "先修好白岬的海风发电机，灯塔才有电。");
            labels(gfx, 51, 342, {{"B", "返回"}});
        }
    } else if (game.view == View::Rest) {
        labels(gfx, 51, 342, {{"A", action}, {"B", "离开"}});
    } else {
        if (game.view == View::Ending) {
            text(gfx, 51, 304, .87f, muted, "线路和委托会留在地图上。白岬还有许多地方值得看看。");
        } else if (game.view == View::Card) {
            text(gfx, 51, 304, .87f, muted, "已收藏  " + count(std::popcount(p.cards), find_count));
        }
        labels(gfx, 51, 342, {{"A", action}});
    }
}

Point map_origin(int district)
{
    return {50.0f + district % 3 * 184, 119.0f + district / 3 * 100};
}

void region_map(Gfx &gfx, const Game &game)
{
    const auto &p = game.progress;
    const int selected = game.map_district;
    sheet(gfx, 22, 21, 596, 436);
    text(gfx, 43, 33, 1.46f, ink, "山海道路图");
    right(gfx, 591, 41, .93f, muted,
                   "修理 " + count(std::popcount(p.repaired), job_count) + "    明信片 " + count(std::popcount(p.cards), find_count));
    text(gfx, 44, 73, .84f, muted, "实线通车  ·  虚线待修  ·  金点是你的位置");
    for (const auto &link : links) {
        const auto from = map_origin(link.from);
        const auto to = map_origin(link.to);
        const bool open = link.repair == no_job || has(p.repaired, link.repair);
        if (link.direction == Dir::East) {
            for (float x = from.x + 154; x < to.x; x += 6) {
                gfx.rect(x, from.y + 34, open ? 6 : 3, 4, open ? good : rust);
            }
        } else {
            for (float y = from.y + 73; y < to.y; y += 6) {
                gfx.rect(from.x + 77, y, 4, open ? 6 : 3, open ? good : rust);
            }
        }
    }
    for (int district = 0; district < districts; ++district) {
        const bool visited = has(p.visited, district);
        const auto [x, y] = map_origin(district);
        gfx.rect(x - 3, y - 3, 160, 81, district == selected ? rust : edge);
        map_tile(gfx, district, x, y, 154, 75, visited);
        gfx.rect(x + 1, y + 45, 152, 29, visited ? deep : muted);
        text(gfx, x + 8, y + 48, .99f, white, world[district].name);
        if (district == p.district) {
            diamond(gfx, x + 76, y + 25, deep, 7);
            diamond(gfx, x + 76, y + 25, gold, 5);
        }
        if (visited) {
            right(gfx, x + 146, y + 49, .77f, paper, count(district_repaired(district, p.repaired), jobs_per_district));
        }
        if (has(p.stops, district)) {
            gfx.rect(x + 132, y + 10, 13, 13, deep);
            text(gfx, x + 135, y + 7, .65f, gold, "P");
        }
    }
    const bool visited = has(p.visited, selected);
    const auto &area = world[selected];
    const auto status = !visited ? "尚未到访" : has(p.stops, selected) ? "停车点已登记" : "已到访";
    text(gfx, 45, 310, 1.05f, rust, area.name);
    text(gfx, 129, 311, .89f, muted, status);
    const bool travel_notice = game.notice == Notice::TravelUnavailable && game.notice_time > 0;
    if (travel_notice) {
        text(gfx, 45, 339, .90f, rust, notice_text(game));
    } else if (visited) {
        text(gfx, 45, 339, .94f, ink, area.description);
    } else {
        std::string route;
        for (const auto &link : links) {
            const int here = other_side(link, selected);
            if (here >= 0 && has(p.visited, here) && link.repair != no_job && !has(p.repaired, link.repair)) {
                route = "从 " + std::string(world[here].name) + " 过来前需要先" + std::string(jobs[link.repair].name) + "。";
                break;
            }
        }
        text(gfx, 45, 339, .94f, ink, route.empty() ? "沿已通车的道路去探索吧。" : route);
    }
    gfx.rect(44, 384, 552, 1, edge);
    labels(gfx, 44, 403, {{"方向", "选地区"}, {"A", "委托"}, {"L1", "明信片"}, {"R1", "前往停车点"}, {"B", "返回"}});
}

void journal(Gfx &gfx, const Game &game)
{
    const auto &p = game.progress;
    const int region = game.map_district;
    sheet(gfx, 22, 21, 596, 436);
    text(gfx, 44, 34, 1.46f, ink, world[region].name);
    text(gfx, 132, 43, .91f, muted, "委托记录");
    right(gfx, 590, 42, .94f, muted, count(district_repaired(region, p.repaired), jobs_per_district));
    for (int row = 0; row < jobs_per_district; ++row) {
        const int index = region * jobs_per_district + row;
        const int y = 83 + row * 37;
        const bool selected = row == game.list_row;
        const bool done = has(p.repaired, index);
        gfx.rect(43, y, 551, 33, selected ? pale : paper);
        gfx.rect(43, y, 4, 33, selected ? rust : edge);
        if (p.pinned == index) {
            diamond(gfx, 57, y + 16, rust, 4);
        }
        text(gfx, 71, y + 2, 1.01f, ink, jobs[index].name);
        right(gfx, 577, y + 3, .88f, done ? good : muted,
                       done ? "已完成" : has(p.inspected, index) ? "已查看" : "可拜访");
    }
    const int current = region * jobs_per_district + game.list_row;
    text(gfx, 47, 310, .90f, rust, jobs[current].owner);
    if (has(p.repaired, current)) {
        text(gfx, 47, 344, .93f, ink, jobs[current].done);
    } else if (has(p.inspected, current)) {
        text(gfx, 47, 344, .93f, ink, jobs[current].problem);
    } else {
        text(gfx, 47, 344, .93f, ink, "标记后，行车时会显示前往委托地点的方向。");
    }
    gfx.rect(44, 384, 552, 1, edge);
    labels(gfx, 44, 405, {{"上下", "选委托"}, {"A", p.pinned == current ? "取消标记" : "标记目的地"}, {"B", "回到地图"}});
}

void album(Gfx &gfx, const Game &game)
{
    const auto &p = game.progress;
    const int selected = game.album_row;
    sheet(gfx, 22, 21, 596, 436);
    text(gfx, 44, 34, 1.46f, ink, "旅途明信片");
    right(gfx, 589, 41, .93f, muted, count(std::popcount(p.cards), find_count));
    for (int index = 0; index < find_count; ++index) {
        const int region = index / finds_per_district;
        const int x = 47 + region * 92;
        const int y = 85 + index % finds_per_district * 61;
        const bool found = has(p.cards, index);
        gfx.rect(x - 2, y - 2, 79, 54, selected == index ? rust : edge);
        gfx.rect(x, y, 75, 50, found ? pale : paper);
        if (found) {
            map_tile(gfx, region, x + 7, y + 8, 37, 31, true);
            gfx.rect(x + 54, y + 8, 13, 11, color(world[region].roof));
            gfx.rect(x + 49, y + 28, 19, 1, edge);
            gfx.rect(x + 49, y + 34, 19, 1, edge);
        } else {
            centered(gfx, x + 37, y + 11, .92f, muted, "?");
        }
    }
    const bool found = has(p.cards, selected);
    text(gfx, 47, 284, 1.26f, ink, found ? postcards[selected].title : "尚未找到");
    right(gfx, 588, 292, .90f, rust, world[selected / finds_per_district].name);
    text(gfx, 47, 336, .96f, ink, found ? postcards[selected].message : "在路边的长椅和小地标旁找找。");
    gfx.rect(44, 384, 552, 1, edge);
    labels(gfx, 44, 405, {{"方向", "翻看"}, {"B", "回到地图"}});
}

void pause_view(Gfx &gfx, const Game &game)
{
    sheet(gfx, 135, 69, 370, 340);
    text(gfx, 157, 82, 1.58f, ink, "停车休息");
    right(gfx, 482, 94, .86f, muted, world[game.progress.district].name);
    constexpr std::array<std::string_view, 3> choices{"继续游玩", "原地存档", "存档并退出"};
    for (int row = 0; row < static_cast<int>(choices.size()); ++row) {
        const int y = 138 + row * 49;
        const bool selected = game.pause_row == row;
        gfx.rect(158, y, 324, 40, selected ? deep : paper);
        text(gfx, 173, y + 5, 1.10f, selected ? white : ink, choices[row]);
    }
    const auto feedback = game.save_failed ? "存档失败，请重试。" : notice_text(game);
    text(gfx, 158, 300, .90f, game.save_failed ? rust : muted,
             feedback.empty() ? "重新打开游戏时从这里继续。" : feedback);
    gfx.rect(156, 343, 327, 1, edge);
    labels(gfx, 158, 362, {{"上下", "选择"}, {"A", "确认"}, {"B", "继续"}});
}

void voyage(Gfx &gfx, const Game &game)
{
    const float crossing = std::clamp(game.voyage_time / 2.5f, 0.0f, 1.0f);
    const float path = crossing * crossing * (3 - crossing * 2);
    gfx.clear(color(0x548a94));
    for (int y = 0; y < height; y += 12) {
        gfx.rect(0, y, width, 12, color(0x8cb3ae, .14f + y / 6000.0f));
    }
    for (int i = 0; i < 80; ++i) {
        const float x = (i * 109) % width + std::sin(game.age + i * .8f) * 9;
        const float y = 6 + (i * 71) % 468;
        gfx.rect(x, y, 9 + (i * 17) % 38, 2, color(0xc5d2b6, .15f + (i % 13) * .02f));
    }
    for (const int x : {0, 560}) {
        gfx.rect(x, 221, 80, 61, color(0x645945));
        for (int board = 0; board < 12; ++board) {
            gfx.rect(x + board * 7, 226, 5, 48, color(0xc49a6b));
        }
        gfx.rect(x, 225, 80, 3, gold);
    }
    const int facing = game.progress.district == 4 ? 1 : -1;
    const float x = facing > 0 ? 81 + path * 478 : 559 - path * 478;
    const float y = 245.0f + std::sin(game.voyage_time * 6) * 3;
    for (int i = 0; i < 8; ++i) {
        gfx.rect(x - facing * (59 + i * 8) - 9, y + i * 4 - 7, 18 - i, 3,
                 color(0xd6dfbd, .74f - i * .07f));
    }
    gfx.rect(x - 57, y - 20, 114, 44, deep);
    gfx.rect(x - 54, y - 18, 108, 37, color(0xb1634e));
    gfx.rect(x - 49, y - 22, 98, 35, color(0xd6b581));
    gfx.rect(x - 46, y + 11, 92, 4, cream);
    van(gfx, {x, y}, facing > 0 ? Dir::East : Dir::West, 0.82f);
    gfx.rect(19, 20, 233, 69, deep);
    text(gfx, 33, 25, 1.37f, white, "芦汀渡船");
    text(gfx, 33, 59, .91f, paper, "前往  " + std::string(world[game.progress.district].name));
    gfx.rect(19, 429, 148, 31, deep);
    labels(gfx, 29, 432, {{"A", "靠岸"}}, white, paper, deep);
}

} // namespace

void render(const Game &game, Gfx &gfx)
{
    gfx.begin();
    if (game.view == View::Title) {
        title(gfx, game);
    } else if (game.view == View::Voyage || (game.view == View::Pause && game.paused == View::Voyage)) {
        voyage(gfx, game);
        if (game.view == View::Pause) {
            dim(gfx);
            pause_view(gfx, game);
        }
    } else {
        landscape(game, gfx);
        if (game.view != View::Drive) {
            dim(gfx);
        }
        switch (game.view) {
        case View::Drive: hud(gfx, game); break;
        case View::Repair: repair_view(gfx, game); break;
        case View::Map: region_map(gfx, game); break;
        case View::Journal: journal(gfx, game); break;
        case View::Album: album(gfx, game); break;
        case View::Pause: pause_view(gfx, game); break;
        case View::Brief:
        case View::Reply:
        case View::Card:
        case View::Rest:
        case View::Ending:
            message(gfx, game);
            break;
        case View::Title:
        case View::Voyage:
            break;
        }
    }
    gfx.end();
}

} // namespace workshop
