#include "hud.hpp"

#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>

namespace lunar {

namespace {

constexpr SDL_Color white{237, 242, 242, 255};
constexpr SDL_Color cyan_ui{106, 233, 224, 255};
constexpr SDL_Color gold_ui{255, 193, 97, 255};
constexpr SDL_Color muted{169, 174, 198, 255};
constexpr SDL_Color panel{17, 18, 32, 236};
constexpr SDL_Color panel_soft{17, 18, 32, 190};
constexpr SDL_Color border{54, 57, 76, 255};
constexpr SDL_Color track{59, 61, 80, 255};
constexpr SDL_Color danger{255, 112, 96, 255};
constexpr SDL_Color green_ui{140, 220, 150, 255};
constexpr SDL_Color violet{176, 148, 255, 255};
constexpr float base_font_size = 18;
constexpr float fov_tangent = 0.5154f; // tan(0.95 rad / 2)

SDL_Color alpha(SDL_Color color, std::uint8_t value)
{
    return {color.r, color.g, color.b, value};
}

SDL_Color grade_color(int grade)
{
    switch (grade) {
    case 4: return gold_ui;
    case 3: return cyan_ui;
    case 2: return white;
    case 1: return muted;
    default: return border;
    }
}

struct Projected {
    bool visible{};
    float x{};
    float y{};
};

Projected project_direction(const CameraPose &camera, Vec3 direction)
{
    const r36s::Mat4 view = r36s::Mat4::look_at(camera.eye, camera.target, {0, 1, 0});
    const float x = view.m[0] * direction.x + view.m[4] * direction.y + view.m[8] * direction.z;
    const float y = view.m[1] * direction.x + view.m[5] * direction.y + view.m[9] * direction.z;
    const float z = view.m[2] * direction.x + view.m[6] * direction.y + view.m[10] * direction.z;
    if (z > -0.05f) {
        return {};
    }
    const float depth = -z;
    return {true, 320.0f + 320.0f * (x / depth) / (fov_tangent * 4.0f / 3.0f),
            240.0f - 240.0f * (y / depth) / fov_tangent};
}

Projected project_point(const CameraPose &camera, Vec3 point)
{
    const r36s::Mat4 view = r36s::Mat4::look_at(camera.eye, camera.target, {0, 1, 0});
    const float x = view.m[0] * point.x + view.m[4] * point.y + view.m[8] * point.z + view.m[12];
    const float y = view.m[1] * point.x + view.m[5] * point.y + view.m[9] * point.z + view.m[13];
    const float z = view.m[2] * point.x + view.m[6] * point.y + view.m[10] * point.z + view.m[14];
    if (z > -0.2f) {
        return {};
    }
    const float depth = -z;
    return {true, 320.0f + 320.0f * (x / depth) / (fov_tangent * 4.0f / 3.0f),
            240.0f - 240.0f * (y / depth) / fov_tangent};
}

float ground_distance(Vec3 a, Vec3 b)
{
    return std::hypot(a.x - b.x, a.z - b.z);
}

std::string time_label(float seconds)
{
    seconds = std::max(seconds, 0.0f);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d", static_cast<int>(seconds) / 60,
                  static_cast<int>(seconds) % 60);
    return buffer;
}

} // namespace

bool Hud::open()
{
    Rng rng{4242};
    for (int index = 0; index < 110; ++index) {
        const float azimuth = rng.uniform(0, 2 * std::numbers::pi_v<float>);
        const float elevation = rng.uniform(0.08f, 1.45f);
        stars_.push_back({static_cast<int>(std::cos(azimuth) * std::cos(elevation) * 1000.0f),
                          static_cast<int>(std::sin(elevation) * 1000.0f)});
    }
    return font_.open() &&
        SDL_RenderSetLogicalSize(&renderer_, screen_width, screen_height) == 0 &&
        SDL_SetRenderDrawBlendMode(&renderer_, SDL_BLENDMODE_BLEND) == 0;
}

void Hud::rectangle(int x, int y, int width, int height, SDL_Color color) const
{
    const SDL_Rect bounds{x, y, width, height};
    SDL_SetRenderDrawColor(&renderer_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(&renderer_, &bounds);
}

void Hud::frame(int x, int y, int width, int height, SDL_Color color) const
{
    const SDL_Rect bounds{x, y, width, height};
    SDL_SetRenderDrawColor(&renderer_, color.r, color.g, color.b, color.a);
    SDL_RenderDrawRect(&renderer_, &bounds);
}

void Hud::text(int x, int y, std::string_view label, SDL_Color color, float scale) const
{
    font_.draw(label, r36s::Font::pixel_size(scale, base_font_size), x, y, color);
}

void Hud::centered(int y, std::string_view label, SDL_Color color, float scale) const
{
    const int x = (screen_width - font_.text_width(label, r36s::Font::pixel_size(scale, base_font_size))) / 2;
    text(x, y, label, color, scale);
}

void Hud::right(int right_x, int y, std::string_view label, SDL_Color color, float scale) const
{
    const int x = right_x - font_.text_width(label, r36s::Font::pixel_size(scale, base_font_size));
    text(x, y, label, color, scale);
}

int Hud::wrapped(int x, int y, int max_width, std::string_view label, SDL_Color color, int line_height, float scale) const
{
    const int pixels = r36s::Font::pixel_size(scale, base_font_size);
    std::size_t start = 0;
    int line = 0;
    while (start < label.size()) {
        std::size_t end = start;
        std::size_t candidate = start;
        while (end < label.size()) {
            std::size_t next = end + 1;
            while (next < label.size() && (static_cast<unsigned char>(label[next]) & 0xc0u) == 0x80u) {
                ++next;
            }
            const std::string_view piece = label.substr(start, next - start);
            if (font_.text_width(piece, pixels) > max_width && candidate > start) {
                break;
            }
            candidate = next;
            end = next;
        }
        text(x, y + line * line_height, label.substr(start, candidate - start), color, scale);
        start = candidate;
        ++line;
    }
    return line * line_height;
}

void Hud::card(int x, int y, int width, int height, SDL_Color accent) const
{
    rectangle(x, y, width, height, panel);
    rectangle(x, y, width, 2, accent);
    frame(x, y, width, height, border);
}

void Hud::disc(int cx, int cy, int radius, SDL_Color color) const
{
    for (int dy = -radius; dy <= radius; ++dy) {
        const int span = static_cast<int>(std::sqrt(static_cast<float>(radius * radius - dy * dy)));
        rectangle(cx - span, cy + dy, span * 2 + 1, 1, color);
    }
}

void Hud::sky_disc(int cx, int cy, int radius, SDL_Color color, const std::uint8_t *pixels, int width, int height) const
{
    const Atmosphere air = atmosphere_current_;
    for (int dy = -radius; dy <= radius; ++dy) {
        const int y = cy + dy;
        if (y < 0 || y >= height) {
            continue;
        }
        const int span = static_cast<int>(std::sqrt(static_cast<float>(radius * radius - dy * dy)));
        const int x0 = std::max(0, cx - span);
        const int x1 = std::min(width - 1, cx + span);
        if (x1 < x0) {
            continue;
        }
        const int probe = (x0 + x1) / 2;
        const auto *pixel = pixels + (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(probe)) * 4;
        const bool sky = std::abs(static_cast<int>(pixel[0]) - static_cast<int>(air.clear[0] * 255)) < 16 &&
                         std::abs(static_cast<int>(pixel[1]) - static_cast<int>(air.clear[1] * 255)) < 16 &&
                         std::abs(static_cast<int>(pixel[2]) - static_cast<int>(air.clear[2] * 255)) < 16;
        if (sky) {
            rectangle(x0, y, x1 - x0 + 1, 1, color);
        }
    }
}

void Hud::menu_rows(const Game &game, std::span<const MenuEntry> entries, int x, int y, int row_height, int width, SDL_Color accent) const
{
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const int row = y + static_cast<int>(index) * row_height;
        const bool selected = index == game.menu.selected();
        rectangle(x, row, width, row_height - 4, selected ? SDL_Color{32, 64, 72, 255} : border);
        if (selected) {
            rectangle(x, row, 4, row_height - 4, accent);
        }
        const std::string_view label = entries[index].label;
        text(x + 20, row + 6, label, selected ? white : muted, 1.0f);
    }
}

void Hud::sky(const Game &game, const std::uint8_t *pixels, int width, int height)
{
    if (!game.world) {
        return;
    }
    atmosphere_current_ = atmosphere(game);
    const float night = atmosphere_current_.night;
    const CameraPose camera = view_camera(game);
    if (night > 0.05f) {
        const std::uint8_t brightness = static_cast<std::uint8_t>(60 + 170 * night);
        for (const SDL_Point &star : stars_) {
            const float azimuth = static_cast<float>(star.x) * 0.0062832f;
            const float elevation = static_cast<float>(star.y) * 0.00157f;
            const Vec3 direction{std::cos(azimuth) * std::cos(elevation), std::sin(elevation),
                                 std::sin(azimuth) * std::cos(elevation)};
            const Projected point = project_direction(camera, direction);
            if (point.visible) {
                rectangle(static_cast<int>(point.x), static_cast<int>(point.y), 2, 2, {brightness, brightness, brightness, 255});
            }
        }
    }
    const Vec3 earth_direction = r36s::normalized({0.35f, 0.40f, -0.84f});
    const Projected earth = project_direction(camera, earth_direction);
    if (earth.visible) {
        const int radius = night > 0.05f ? 24 : 20;
        sky_disc(static_cast<int>(earth.x), static_cast<int>(earth.y), radius + 8, alpha({120, 160, 220, 255}, night > 0.05f ? 70 : 36), pixels, width, height);
        sky_disc(static_cast<int>(earth.x), static_cast<int>(earth.y), radius, alpha({92, 136, 205, 255}, 255), pixels, width, height);
        sky_disc(static_cast<int>(earth.x) - 5, static_cast<int>(earth.y) - 4, radius - 7, alpha({150, 190, 240, 255}, 230), pixels, width, height);
        sky_disc(static_cast<int>(earth.x) + 7, static_cast<int>(earth.y) + 6, radius - 10, alpha({60, 100, 170, 255}, 200), pixels, width, height);
    }
    const Vec3 sun_direction = r36s::normalized({-0.48f, 0.78f, 0.40f});
    const Projected sun = project_direction(camera, sun_direction);
    if (sun.visible) {
        const float flare = atmosphere_current_.flare;
        const int radius = static_cast<int>(26 + 60 * flare);
        sky_disc(static_cast<int>(sun.x), static_cast<int>(sun.y), radius, alpha({255, 236, 190, 255}, static_cast<std::uint8_t>(60 + 120 * flare)), pixels, width, height);
        sky_disc(static_cast<int>(sun.x), static_cast<int>(sun.y), radius / 2, alpha({255, 250, 235, 255}, 235), pixels, width, height);
    }
    if (atmosphere_current_.flare > 0.05f) {
        rectangle(0, 0, screen_width, screen_height, alpha({255, 140, 60, 255}, static_cast<std::uint8_t>(70 * atmosphere_current_.flare)));
    }
}

std::string Hud::site_label(const Game &game) const
{
    if (game.site_index < 0) {
        return "无尽班次 · 扇区 " + std::to_string(game.endless_sector);
    }
    return std::string{sites[static_cast<std::size_t>(game.site_index)].name} + " · " +
           std::string{sites[static_cast<std::size_t>(game.site_index)].subtitle};
}

void Hud::mission(const Game &game)
{
    const World &world = *game.world;
    const int needed = world.site.cells_per_tower;
    rectangle(16, 15, 258, 64, panel);
    rectangle(16, 15, 3, 64, game.online_towers() == static_cast<int>(world.towers().size()) ? cyan_ui : gold_ui);
    text(30, 18, "中继塔", white);
    right(262, 18, std::to_string(game.online_towers()) + " / " + std::to_string(world.towers().size()) + " 上线", muted);
    for (std::size_t index = 0; index < world.towers().size(); ++index) {
        const int x = 30 + static_cast<int>(index) * 46;
        const bool online = game.delivered[index] >= needed;
        rectangle(x, 44, 40, 22, online ? SDL_Color{32, 80, 84, 255} : track);
        frame(x, 44, 40, 22, online ? cyan_ui : border);
        for (int pip = 0; pip < needed; ++pip) {
            const int pip_x = x + 4 + pip * (32 / needed);
            rectangle(pip_x, 50, std::max(3, 32 / needed - 3), 10, pip < game.delivered[index] ? (online ? cyan_ui : gold_ui) : border);
        }
    }
    rectangle(284, 15, 132, 64, panel);
    rectangle(284, 15, 132, 2, game.remaining <= 10 ? danger : cyan_ui);
    const std::string clock = time_label(game.remaining);
    const int clock_x = 350 - font_.text_width(clock, r36s::Font::pixel_size(1.9f, base_font_size)) / 2;
    text(clock_x, 20, clock, game.remaining <= 10 ? (std::fmod(game.time, 0.5f) < 0.25f ? danger : white) : white, 1.9f);
    text(444, 15, site_label(game), muted, 0.85f);
    if (game.site_index < 0) {
        text(444, 33, "最佳班次 " + std::to_string(game.profile.endless_best), muted, 0.85f);
    }

    // Status chips under the clock.
    int chip_x = 236;
    const auto chip = [&](std::string_view label, SDL_Color color) {
        const int width = font_.text_width(label, r36s::Font::pixel_size(0.9f, base_font_size)) + 16;
        rectangle(chip_x, 86, width, 22, panel_soft);
        rectangle(chip_x, 86, 3, 22, color);
        text(chip_x + 9, 89, label, color, 0.9f);
        chip_x += width + 6;
    };
    const std::uint8_t hazards = world.site.hazards;
    if (game.flare_active) {
        chip("耀斑来袭 · 寻找阴影", danger);
    } else if (has(hazards, HazardFlare) && game.flare_timer < game.flare_warning()) {
        chip("耀斑预警 " + std::to_string(static_cast<int>(std::ceil(game.flare_timer))) + " 秒", gold_ui);
    }
    if (game.quake_active) {
        chip("月震", gold_ui);
    }
    if (game.in_dust()) {
        chip("尘海 · 无法加速", gold_ui);
    }
    if (game.in_cold()) {
        chip("低温 · 充能缓慢", violet);
    }
    if (game.storm_active) {
        chip("静电尘暴", violet);
    }
    if (game.stun > 0) {
        chip("失控", danger);
    }

    // Target marker: on-screen diamond or an edge arrow with the distance.
    Vec3 target = game.rover;
    bool has_target = false;
    const char *target_kind = "";
    if (game.target_mode == 0) {
        float best = 1e9f;
        for (std::size_t index = 0; index < world.cells().size(); ++index) {
            if (game.collected[index]) {
                continue;
            }
            const float distance = ground_distance(game.rover, world.cells()[index].position);
            if (distance < best) {
                best = distance;
                target = world.cells()[index].position;
                has_target = true;
                target_kind = "电池";
            }
        }
        for (const Cell &cell : game.dropped) {
            if (ground_distance(game.rover, cell.position) < best) {
                target = cell.position;
                target_kind = "掉落的电池";
            }
        }
    }
    if (!has_target || game.target_mode == 1) {
        float best = 1e9f;
        for (std::size_t index = 0; index < world.towers().size(); ++index) {
            if (game.delivered[index] >= needed) {
                continue;
            }
            const float distance = ground_distance(game.rover, world.towers()[index].position);
            if (distance < best) {
                best = distance;
                target = world.towers()[index].position;
                has_target = true;
                target_kind = "中继塔";
            }
        }
    }
    if (has_target) {
        target.y = world.height(target.x, target.z) + 1.4f;
        const CameraPose camera = view_camera(game);
        const Projected point = project_point(camera, target);
        const float distance = ground_distance(game.rover, target);
        const std::string label = std::string{target_kind} + " " + std::to_string(static_cast<int>(distance)) + " 米";
        if (point.visible && point.x > 20 && point.x < 620 && point.y > 60 && point.y < 420) {
            rectangle(static_cast<int>(point.x) - 5, static_cast<int>(point.y) - 5, 10, 10, gold_ui);
            rectangle(static_cast<int>(point.x) - 8, static_cast<int>(point.y) - 2, 16, 4, gold_ui);
            text(static_cast<int>(point.x) + 12, static_cast<int>(point.y) - 8, label, gold_ui, 0.85f);
        } else {
            // Clamp to the screen edge along the direction from the centre.
            const float dx = point.visible ? point.x - 320.0f : (target.x - game.rover.x);
            const float dy = point.visible ? point.y - 240.0f : -(target.z - game.rover.z);
            const float length = std::max(std::hypot(dx, dy), 1.0f);
            const float nx = dx / length;
            const float ny = dy / length;
            const float scale = std::min(std::abs(nx) > 0.01f ? 290.0f / std::abs(nx) : 1e9f,
                                         std::abs(ny) > 0.01f ? 170.0f / std::abs(ny) : 1e9f);
            const int x = static_cast<int>(320.0f + nx * scale);
            const int y = static_cast<int>(240.0f + ny * scale);
            const float angle = std::atan2(ny, nx);
            for (int step = 0; step < 12; ++step) {
                const float along = static_cast<float>(step);
                const float half_width = 1.0f + along * 0.45f;
                const int px = static_cast<int>(x - nx * along);
                const int py = static_cast<int>(y - ny * along);
                rectangle(px - static_cast<int>(half_width), py - static_cast<int>(half_width),
                          static_cast<int>(half_width) * 2 + 1, static_cast<int>(half_width) * 2 + 1, gold_ui);
            }
            (void)angle;
            text(std::clamp(x - 30, 8, 500), std::clamp(y + 10, 8, 440), label, gold_ui, 0.85f);
        }
    }

    rectangle(16, 430, 304, 34, panel);
    text(27, 434, "A 加速 · B 丢弃 · Select 切换目标 · Start 暂停", muted, 0.9f);
    rectangle(404, 430, 220, 34, panel);
    text(414, 434, "货舱", white, 0.9f);
    for (int index = 0; index < game.capacity(); ++index) {
        const int x = 462 + index * 22;
        const bool filled = index < game.cargo_count;
        SDL_Color color = muted;
        if (filled) {
            switch (game.cargo[static_cast<std::size_t>(index)]) {
            case CellKind::Heavy: color = {255, 140, 70, 255}; break;
            case CellKind::Charged: color = {140, 240, 255, 255}; break;
            case CellKind::Volatile: color = {255, 90, 80, 255}; break;
            case CellKind::Standard: color = gold_ui; break;
            }
        }
        rectangle(x, 438, 16, 16, filled ? color : track);
        frame(x, 438, 16, 16, filled ? color : border);
    }
    rectangle(568, 440, 50, 5, track);
    const int charge = static_cast<int>(std::lround(50.0f * game.charge));
    if (charge > 0) {
        rectangle(568, 440, charge, 5, game.boosting ? white : cyan_ui);
    }
}

void Hud::title(const Game &game)
{
    rectangle(0, 0, screen_width, 150, {8, 9, 18, 120});
    centered(44, "月面中继站", white, 2.7f);
    centered(108, "LUNAR RELAY · 月面物流调度中心", cyan_ui, 0.95f);
    const int next = std::min(unlocked_sites(game.profile) - 1, site_count - 1);
    const std::string progress = "已上线 " + std::to_string(__builtin_popcount(game.profile.cleared)) + " / 10 站 · 废料 " +
                                 std::to_string(game.profile.salvage) + " · 最佳班次 " + std::to_string(game.profile.endless_best);
    centered(134, progress, muted, 0.9f);
    const auto entries = menu_entries(game);
    int y = 172;
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const bool selected = index == game.menu.selected();
        std::string label{entries[index].label};
        if (entries[index].action == MenuAction::Continue) {
            label = game.profile.cleared == 0 ? "开始战役 · " + std::string{sites[0].name}
                                              : "继续战役 · " + std::string{sites[static_cast<std::size_t>(next)].name};
        }
        if (entries[index].action == MenuAction::Endless && (game.profile.cleared & 0x1fu) != 0x1fu) {
            label = "无尽班次（通关前五站解锁）";
        }
        rectangle(130, y, 380, 34, selected ? SDL_Color{32, 64, 72, 255} : panel_soft);
        if (selected) {
            rectangle(130, y, 4, 34, cyan_ui);
        }
        centered(y + 4, label, selected ? white : muted, 1.05f);
        y += 38;
    }
    centered(446, "上下选择 · A 确认 · 右摇杆 IJKL 旋转视角", muted, 0.9f);
}

void Hud::site_select(const Game &game)
{
    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 150});
    text(24, 20, "选择站点", white, 1.5f);
    right(560, 26, "废料 " + std::to_string(game.profile.salvage), gold_ui, 1.0f);
    const int row_height = 36;
    for (int index = 0; index < site_count; ++index) {
        const int y = 62 + index * row_height;
        const bool selected = index == static_cast<int>(game.menu.selection);
        const bool unlocked = game.site_unlocked(index);
        rectangle(16, y, 300, row_height - 4, selected ? SDL_Color{32, 64, 72, 255} : panel_soft);
        if (selected) {
            rectangle(16, y, 4, row_height - 4, unlocked ? cyan_ui : muted);
        }
        const Site &site = sites[static_cast<std::size_t>(index)];
        const int grade = game.profile.grades[static_cast<std::size_t>(index)];
        const int medals = game.profile.medals[static_cast<std::size_t>(index)];
        text(30, y + 6, std::to_string(index + 1) + "  " + std::string{site.name}, unlocked ? white : muted, 1.0f);
        if (unlocked) {
            right(232, y + 6, grade > 0 ? std::string{grade_names[static_cast<std::size_t>(grade)]} : std::string{"未完成"},
                  grade > 0 ? grade_color(grade) : muted, 1.0f);
            for (int medal = 0; medal < medal_count; ++medal) {
                rectangle(244 + medal * 16, y + 13, 10, 10, (medals & (1 << medal)) != 0 ? gold_ui : track);
            }
        } else {
            right(300, y + 6, "未解锁", muted, 0.9f);
        }
    }
    const int index = static_cast<int>(game.menu.selection);
    const Site &site = sites[static_cast<std::size_t>(index)];
    card(330, 62, 294, 362, game.site_unlocked(index) ? cyan_ui : muted);
    text(348, 76, std::string{site.name}, white, 1.6f);
    text(348, 108, std::string{site.subtitle}, muted, 0.95f);
    int y = 134;
    y += wrapped(348, y, 258, site.briefing, white, 22, 0.92f) + 8;
    const int grade = game.profile.grades[static_cast<std::size_t>(index)];
    text(348, y, grade > 0 ? "最佳评价 " + std::string{grade_names[static_cast<std::size_t>(grade)]} : std::string{"尚未上线"},
         grade > 0 ? grade_color(grade) : muted, 0.95f);
    y += 24;
    std::string hazards;
    for (const std::string_view name : hazard_names(site.hazards)) {
        hazards += std::string{name} + "  ";
    }
    text(348, y, hazards.empty() ? "威胁：无" : "威胁：" + hazards, hazards.empty() ? muted : gold_ui, 0.95f);
    y += 24;
    text(348, y, "中继塔 " + std::to_string(site.towers) + " × 电池 " + std::to_string(site.cells_per_tower) +
                     " · 时限 " + std::to_string(static_cast<int>(site.base_time)) + " 秒", muted, 0.9f);
    y += 22;
    text(348, y, "每塔 +" + std::to_string(static_cast<int>(site.tower_time)) + " 秒 · 废料 " +
                     std::to_string(site.salvage) + " · 地图 " + std::to_string(static_cast<int>(site.half_size * 2)) + " 米", muted, 0.9f);
    if (!game.site_unlocked(index)) {
        centered(400, "完成前面的站点后解锁", gold_ui, 1.0f);
    }
    centered(446, "上下选择 · A 出发 · B 返回", muted, 0.9f);
}

void Hud::upgrades(const Game &game)
{
    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 150});
    text(24, 20, "升级车库", white, 1.5f);
    right(560, 26, "废料 " + std::to_string(game.profile.salvage), gold_ui, 1.0f);
    const auto infos = upgrade_infos();
    const int row_height = 36;
    for (int index = 0; index < upgrade_count; ++index) {
        const int y = 62 + index * row_height;
        const bool selected = index == static_cast<int>(game.menu.selection);
        const int level = game.profile.upgrades[static_cast<std::size_t>(index)];
        rectangle(16, y, 372, row_height - 4, selected ? SDL_Color{32, 64, 72, 255} : panel_soft);
        if (selected) {
            rectangle(16, y, 4, row_height - 4, cyan_ui);
        }
        text(30, y + 6, std::string{infos[static_cast<std::size_t>(index)].name}, white, 1.0f);
        for (int pip = 0; pip < max_upgrade_level; ++pip) {
            rectangle(130 + pip * 18, y + 13, 12, 10, pip < level ? cyan_ui : track);
        }
        if (level >= max_upgrade_level) {
            right(376, y + 6, "满级", green_ui, 0.9f);
        } else {
            const int cost = upgrade_cost(level + 1);
            right(376, y + 6, std::to_string(cost) + " 废料", game.profile.salvage >= cost ? gold_ui : muted, 0.9f);
        }
    }
    const std::size_t index = game.menu.selection;
    card(404, 62, 220, 362, cyan_ui);
    text(422, 76, std::string{infos[index].name}, white, 1.4f);
    int y = 112;
    y += wrapped(422, y, 184, infos[index].description, white, 22, 0.95f) + 10;
    const int level = game.profile.upgrades[index];
    text(422, y, "当前等级 " + std::to_string(level) + " / " + std::to_string(max_upgrade_level), muted, 0.95f);
    y += 26;
    if (level < max_upgrade_level) {
        text(422, y, "下一级：" + std::to_string(upgrade_cost(level + 1)) + " 废料", gold_ui, 0.95f);
    }
    y += 40;
    wrapped(422, y, 184, "在站点里收集废料晶体，完成站点也会获得评价奖励。升级在所有站点和无尽班次中生效。", muted, 22, 0.85f);
    centered(446, "上下选择 · A 购买 · B 返回", muted, 0.9f);
}

void Hud::pause_menu(const Game &game)
{
    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 140});
    card(92, 60, 456, 370, cyan_ui);
    centered(78, "任务暂停", white, 1.8f);
    centered(122, site_label(game), muted, 1.0f);
    centered(144, "电池 " + std::to_string(game.delivered_total()) + " / " + std::to_string(game.world->towers().size() * game.world->site.cells_per_tower) +
                      " · 剩余 " + time_label(game.remaining), white, 1.0f);
    const auto entries = menu_entries(game);
    menu_rows(game, entries, 130, 182, 34, 380, cyan_ui);
    centered(400, "上下选择 · A 确认 · B 返回", muted, 0.9f);
}

void Hud::results(const Game &game)
{
    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 150});
    const bool endless = game.site_index < 0;
    card(70, 42, 500, 404, game.won ? cyan_ui : gold_ui);
    centered(66, game.won ? (endless ? "扇区已上线" : "中继站已上线") : "时间耗尽", white, 1.8f);
    centered(106, site_label(game), muted, 1.0f);
    if (game.won) {
        text(100, 134, grade_names[static_cast<std::size_t>(game.grade)], grade_color(game.grade), 3.4f);
        text(160, 146, "评价", muted, 1.0f);
        int y = 136;
        text(220, y, "剩余时间 " + time_label(game.remaining), white, 1.0f);
        y += 24;
        text(220, y, "投递电池 " + std::to_string(game.delivered_total()) + " 枚 · 上线 " + std::to_string(game.online_towers()) + " 座塔", white, 1.0f);
        y += 24;
        text(220, y, "废料 +" + std::to_string(game.earned) + "（当前 " + std::to_string(game.profile.salvage) + "）", gold_ui, 1.0f);
        y += 30;
        int medal_x = 220;
        for (int medal = 0; medal < medal_count; ++medal) {
            const bool earned = game.medals[static_cast<std::size_t>(medal)];
            const std::string label = std::string{medal_names[static_cast<std::size_t>(medal)]};
            const int width = font_.text_width(label, r36s::Font::pixel_size(0.95f, base_font_size)) + 20;
            rectangle(medal_x, y, width, 24, earned ? SDL_Color{70, 60, 30, 255} : track);
            text(medal_x + 10, y + 3, label, earned ? gold_ui : muted, 0.95f);
            medal_x += width + 8;
        }
        y += 30;
        if (endless) {
            text(220, y + 24, "班次得分 " + std::to_string(game.endless_score) + " · 最佳 " + std::to_string(game.profile.endless_best), cyan_ui, 1.0f);
        } else if (game.first_clear && game.site_index + 1 < site_count) {
            text(220, y + 24, "解锁：" + std::string{sites[static_cast<std::size_t>(game.site_index + 1)].name}, cyan_ui, 1.0f);
        } else if (game.site_index + 1 == site_count) {
            text(220, y + 24, "月面中继网络全部上线", cyan_ui, 1.0f);
        }
    } else {
        text(100, 140, "超时", gold_ui, 2.4f);
        text(220, 146, "已上线 " + std::to_string(game.online_towers()) + " / " + std::to_string(game.world->towers().size()) + " 座塔", white, 1.0f);
        text(220, 172, "投递电池 " + std::to_string(game.delivered_total()) + " 枚 · 废料 " + std::to_string(game.salvage_got), white, 1.0f);
        text(220, 198, endless ? "班次结束 · 得分 " + std::to_string(game.endless_score) : std::string{"再来一次，试试更短的路线"}, muted, 1.0f);
    }
    const auto entries = menu_entries(game);
    const int first = 294;
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const int y = first + static_cast<int>(index) * 30;
        const bool selected = index == game.menu.selected();
        rectangle(170, y, 300, 28, selected ? SDL_Color{32, 64, 72, 255} : border);
        if (selected) {
            rectangle(170, y, 4, 28, cyan_ui);
        }
        centered(y + 3, entries[index].label, selected ? white : muted, 1.0f);
    }
}

void Hud::ending(const Game &game)
{
    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 160});
    centered(60, "月面中继网络已上线", white, 1.9f);
    const std::string lines[]{
        "十座中继站的灯光连成了一张网，",
        "地球的方向第一次收到了清晰的回声。",
        "调度中心在频道里说：今晚月面不再黑暗。",
        "",
        "你可以继续补齐评价与奖章，或前往无尽班次。",
    };
    int y = 130;
    for (const std::string &line : lines) {
        centered(y, line, y == 130 ? cyan_ui : white, 1.05f);
        y += 30;
    }
    centered(y + 10, "上线 " + std::to_string(__builtin_popcount(game.profile.cleared)) + " / 10 站 · 废料 " +
                       std::to_string(game.profile.salvage) + " · 最佳班次 " + std::to_string(game.profile.endless_best), muted, 1.0f);
    const auto entries = menu_entries(game);
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const int row = 370;
        const bool selected = index == game.menu.selected();
        rectangle(220, row, 200, 34, selected ? SDL_Color{32, 64, 72, 255} : border);
        if (selected) {
            rectangle(220, row, 4, 34, cyan_ui);
        }
        centered(row + 5, entries[index].label, selected ? white : muted, 1.0f);
    }
}

void Hud::settings_dialog(const Game &game)
{
    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 170});
    card(110, 120, 420, 240, cyan_ui);
    centered(136, "设置", white, 1.7f);
    const bool full = game.profile.full_resolution;
    const std::string value = full ? "全分辨率（更清晰）" : "半分辨率（约 60 帧）";
    const auto entries = menu_entries(game);
    int y = 186;
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const bool selected = index == game.menu.selected();
        rectangle(140, y, 360, 38, selected ? SDL_Color{32, 64, 72, 255} : border);
        if (selected) {
            rectangle(140, y, 4, 38, cyan_ui);
        }
        text(160, y + 9, std::string{entries[index].label}, selected ? white : muted, 1.0f);
        if (entries[index].action == MenuAction::ToggleResolution) {
            right(480, y + 9, value, full ? gold_ui : cyan_ui, 0.95f);
        }
        y += 46;
    }
    centered(296, "半分辨率在掌机上更流畅，全分辨率画面更细腻。", muted, 0.85f);
    centered(322, "A 切换 · B 返回", muted, 0.9f);
}

void Hud::help_dialog()
{
    rectangle(0, 0, screen_width, screen_height, {8, 9, 18, 170});
    card(70, 40, 500, 400, cyan_ui);
    centered(56, "操作说明", white, 1.7f);
    const std::pair<std::string_view, std::string_view> rows[]{
        {"左摇杆 / WASD", "按视角方向驾驶，选择菜单项"},
        {"右摇杆 / IJKL", "旋转视角与俯仰"},
        {"按住 A", "加速，松开充能；尘海中无效"},
        {"B", "丢弃最后一枚电池"},
        {"Select / Tab", "切换目标：最近的电池或中继塔"},
        {"Start / Enter", "暂停"},
        {"Start + Select", "退出"},
    };
    int y = 100;
    for (const auto &[key, description] : rows) {
        text(100, y, key, white, 0.95f);
        text(290, y, description, muted, 0.95f);
        y += 26;
    }
    y += 6;
    text(100, y, "把电池送到需要的中继塔附近即可自动投递。", gold_ui, 0.95f);
    y += 24;
    text(100, y, "每上线一座塔都会延长时间。耀斑来临时躲进塔下、拱门或岩石的阴影。", muted, 0.95f);
    y += 24;
    text(100, y, "月震的震波会推开月球车；失控探测车会撞掉一枚电池。", muted, 0.95f);
    const auto entries = menu_entries(Game{});
    (void)entries;
    centered(404, "A 或 B 返回", muted, 0.95f);
}

void Hud::notice(const Game &game)
{
    if (!game.notice.empty()) {
        const int width = font_.text_width(game.notice, r36s::Font::pixel_size(1, base_font_size)) + 32;
        rectangle(320 - width / 2, 396, width, 30, {60, 48, 20, 230});
        centered(402, game.notice, gold_ui, 1.0f);
    }
}

void Hud::draw(const Game &game, double fps, const std::uint8_t *pixels, int width, int height)
{
    if (pixels) {
        sky(game, pixels, width, height);
    }
    switch (game.phase) {
    case Phase::Play: mission(game); break;
    case Phase::Pause: mission(game); pause_menu(game); break;
    case Phase::Title: title(game); break;
    case Phase::SiteSelect: site_select(game); break;
    case Phase::Upgrades: upgrades(game); break;
    case Phase::Results: results(game); break;
    case Phase::Ending: ending(game); break;
    }
    if (game.menu.dialog == Dialog::Help) {
        help_dialog();
    } else if (game.menu.dialog == Dialog::Settings) {
        settings_dialog(game);
    }
    notice(game);
    rectangle(578, 15, 48, 22, panel_soft);
    char rate[24] = "--";
    if (fps > 0) {
        std::snprintf(rate, sizeof(rate), "%.0f", fps);
    }
    const int x = 602 - font_.text_width(rate, r36s::Font::pixel_size(0.85f, base_font_size)) / 2;
    text(x, 18, rate, muted, 0.85f);
}

} // namespace lunar
