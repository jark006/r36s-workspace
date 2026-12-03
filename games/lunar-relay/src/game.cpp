#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <numbers>

#include "r36s_save.hpp"

namespace lunar {

using r36s::Action;
using r36s::Input;

namespace {

constexpr float tau = 2.0f * std::numbers::pi_v<float>;

float ground_distance(Vec3 a, Vec3 b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

void write_word(std::array<std::byte, profile_bytes> &bytes, std::size_t offset, std::uint32_t word)
{
    for (std::size_t index = 0; index < 4; ++index) {
        bytes[offset + index] = static_cast<std::byte>((word >> (index * 8)) & 255u);
    }
}

std::uint32_t read_word(std::span<const std::byte> bytes, std::size_t offset)
{
    std::uint32_t word = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        word |= std::to_integer<std::uint32_t>(bytes[offset + index]) << (index * 8);
    }
    return word;
}

std::uint32_t checksum(std::span<const std::byte> bytes)
{
    std::uint32_t value = 2166136261u;
    for (const auto byte : bytes) {
        value = (value ^ std::to_integer<std::uint32_t>(byte)) * 16777619u;
    }
    return value;
}

} // namespace

std::array<UpgradeInfo, upgrade_count> upgrade_infos()
{
    return {{
        {"电机", "最高速度每级提高 7%。"},
        {"电池组", "加速容量每级提高 25%，充能加快 15%。"},
        {"货舱", "每级多带一枚电池。"},
        {"车灯", "车灯照射距离每级提高 60%。"},
        {"磁臂", "电池拾取范围每级扩大 30%。"},
        {"悬挂", "尘海减速每级减轻三分之一。"},
        {"抗震底盘", "月震推力每级减轻 40%。"},
        {"防撞杠", "探测车撞击每级减轻失控，三级后不再掉落电池。"},
        {"导航天线", "耀斑预警每级提前 4 秒。"},
        {"散热器", "耀斑造成的时间损失每级减半。"},
    }};
}

int upgrade_cost(int next_level)
{
    static constexpr std::array costs{8, 16, 28};
    return costs[std::clamp(next_level - 1, 0, 2)];
}

int unlocked_sites(const Profile &profile)
{
    int count = 1;
    while (count < site_count && (profile.cleared & (1u << (count - 1))) != 0) {
        ++count;
    }
    return count;
}

std::array<std::byte, profile_bytes> encode_profile(const Profile &profile)
{
    std::array<std::byte, profile_bytes> bytes{};
    bytes[0] = std::byte{'R'};
    bytes[1] = std::byte{'L'};
    bytes[2] = std::byte{'Y'};
    bytes[3] = std::byte{'1'};
    write_word(bytes, 4, 1);
    for (std::size_t index = 0; index < upgrade_count; ++index) {
        bytes[8 + index] = static_cast<std::byte>(profile.upgrades[index]);
    }
    write_word(bytes, 18, static_cast<std::uint32_t>(profile.salvage));
    write_word(bytes, 22, profile.cleared);
    for (std::size_t index = 0; index < site_count; ++index) {
        bytes[24 + index] = static_cast<std::byte>(profile.grades[index]);
        bytes[34 + index] = static_cast<std::byte>(profile.medals[index]);
    }
    write_word(bytes, 44, static_cast<std::uint32_t>(profile.endless_best));
    write_word(bytes, 48, static_cast<std::uint32_t>(profile.dives));
    bytes[52] = static_cast<std::byte>(profile.ending_seen ? 1 : 0);
    bytes[53] = static_cast<std::byte>(profile.full_resolution ? 1 : 0);
    write_word(bytes, 56, checksum(std::span{bytes}.first<56>()));
    return bytes;
}

std::optional<Profile> decode_profile(std::span<const std::byte> bytes)
{
    if (bytes.size() != static_cast<std::size_t>(profile_bytes) || bytes[0] != std::byte{'R'} ||
        bytes[1] != std::byte{'L'} || bytes[2] != std::byte{'Y'} || bytes[3] != std::byte{'1'} ||
        read_word(bytes, 4) != 1 || read_word(bytes, 56) != checksum(bytes.first<56>())) {
        return std::nullopt;
    }
    Profile profile;
    for (std::size_t index = 0; index < upgrade_count; ++index) {
        profile.upgrades[index] = std::to_integer<std::uint8_t>(bytes[8 + index]);
        if (profile.upgrades[index] > max_upgrade_level) {
            return std::nullopt;
        }
    }
    profile.salvage = static_cast<int>(read_word(bytes, 18));
    profile.cleared = static_cast<std::uint16_t>(read_word(bytes, 22));
    for (std::size_t index = 0; index < site_count; ++index) {
        profile.grades[index] = std::to_integer<std::uint8_t>(bytes[24 + index]);
        profile.medals[index] = std::to_integer<std::uint8_t>(bytes[34 + index]);
        if (profile.grades[index] > 4 || profile.medals[index] > 7) {
            return std::nullopt;
        }
    }
    profile.endless_best = static_cast<int>(read_word(bytes, 44));
    profile.dives = static_cast<int>(read_word(bytes, 48));
    profile.ending_seen = bytes[52] != std::byte{0};
    if (bytes[53] > std::byte{1}) {
        return std::nullopt;
    }
    profile.full_resolution = bytes[53] != std::byte{0};
    if (profile.salvage > 100000 || profile.endless_best > 100000 || profile.dives > 100000 ||
        (profile.cleared >> site_count) != 0) {
        return std::nullopt;
    }
    return profile;
}

Profile load_profile(const std::filesystem::path &path)
{
    std::array<std::byte, profile_bytes + 1> bytes{};
    const auto size = r36s::save_read_at(path, bytes);
    return size ? decode_profile(std::span{bytes}.first(*size)).value_or(Profile{}) : Profile{};
}

bool save_profile(const std::filesystem::path &path, const Profile &profile)
{
    const auto bytes = encode_profile(profile);
    return r36s::save_write_at(path, bytes);
}

int Game::capacity() const
{
    return 2 + profile.upgrades[static_cast<std::size_t>(Upgrade::Cargo)];
}

int Game::heavy_count() const
{
    return static_cast<int>(std::ranges::count(std::span{cargo}.first(static_cast<std::size_t>(cargo_count)), CellKind::Heavy));
}

int Game::volatile_count() const
{
    return static_cast<int>(std::ranges::count(std::span{cargo}.first(static_cast<std::size_t>(cargo_count)), CellKind::Volatile));
}

int Game::online_towers() const
{
    return static_cast<int>(std::ranges::count(delivered, world->site.cells_per_tower));
}

int Game::delivered_total() const
{
    return static_cast<int>(std::ranges::fold_left(delivered, 0, std::plus{}));
}

bool Game::in_dust() const
{
    return world && world->in_dust(rover);
}

bool Game::in_cold() const
{
    return world && world->in_cold(rover);
}

float Game::flare_warning() const
{
    return 9.0f + 4.0f * static_cast<float>(profile.upgrades[static_cast<std::size_t>(Upgrade::Antenna)]);
}

bool Game::site_unlocked(int index) const
{
    return index >= 0 && index < unlocked_sites(profile);
}

float Game::dust_factor() const
{
    const int level = profile.upgrades[static_cast<std::size_t>(Upgrade::Suspension)];
    return 0.55f + 0.15f * static_cast<float>(level);
}

float Game::pickup_radius() const
{
    return 0.84f * (1.0f + 0.30f * static_cast<float>(profile.upgrades[static_cast<std::size_t>(Upgrade::Magnet)]));
}

static void reset_mission(Game &game, bool count_dive)
{
    const World &world = *game.world;
    game.rover = world.pad;
    game.rover.y = world.height(game.rover.x, game.rover.z);
    game.yaw = 0;
    game.pitch = 0;
    game.roll = 0;
    game.camera = {};
    game.charge = 1;
    game.boosting = false;
    game.moving = false;
    game.stun = 0;
    game.cargo_count = 0;
    game.collected.assign(world.cells().size(), false);
    game.delivered.assign(world.towers().size(), 0);
    game.salvage_taken.assign(world.salvage().size(), false);
    game.dropped.clear();
    game.remaining = world.site.base_time;
    game.budget = world.site.base_time;
    game.mission_time = 0;
    game.hits = 0;
    game.damage = 0;
    game.salvage_got = 0;
    game.warning_pulse = 0;
    game.target_mode = 0;
    game.flare_timer = 28;
    game.flare_active = false;
    game.flare_left = 0;
    game.quake_timer = 35;
    game.quake_active = false;
    game.quake_radius = 0;
    game.quake_hit = false;
    game.storm_timer = 40;
    game.storm_active = false;
    game.storm_left = 0;
    game.was_dust = false;
    game.was_cold = false;
    game.low_time_warned = false;
    game.probe_cooldown.assign(world.probes().size(), 0);
    game.hazard_rng = Rng{world.site.seed * 7919ull + 17ull};
    game.won = false;
    game.grade = 0;
    game.medals.fill(false);
    game.earned = 0;
    game.first_clear = false;
    game.shake = 0;
    game.route.clear();
    game.route_index = 0;
    game.route_goal_valid = false;
    game.replan = 0;
    game.last_progress = game.rover;
    game.stuck_time = 0;
    game.escape_time = 0;
    game.escape_direction = {};
    game.escape_sign = 1;
    game.stuck_count = 0;
    game.menu = {};
    game.phase = Phase::Play;
    if (count_dive) {
        ++game.profile.dives;
    }
}

void start_site(Game &game, int index, bool count_dive)
{
    index = std::clamp(index, 0, site_count - 1);
    game.site_index = index;
    game.world.emplace(sites[static_cast<std::size_t>(index)]);
    reset_mission(game, count_dive);
}

void start_endless(Game &game, int sector)
{
    game.site_index = -1;
    game.endless_sector = std::max(1, sector);
    game.world.emplace(endless_site(game.endless_sector));
    reset_mission(game, true);
}

static float camera_boom(const World &world, Vec3 target, Vec3 direction)
{
    float distance = camera_distance;
    constexpr float clearance = 0.24f;
    const float a = direction.x * direction.x + direction.z * direction.z;
    for (const Rock &rock : world.rocks()) {
        const Vec3 offset = target - rock.center;
        const float radius = rock.radius + clearance;
        const float b = offset.x * direction.x + offset.z * direction.z;
        const float c = offset.x * offset.x + offset.z * offset.z - radius * radius;
        const float discriminant = b * b - a * c;
        if (discriminant < 0) {
            continue;
        }
        const float entry = (-b - std::sqrt(discriminant)) / a;
        const float exit = (-b + std::sqrt(discriminant)) / a;
        const float top = (rock.height + clearance - target.y + rock.center.y) / direction.y;
        if (entry >= 0 && entry <= std::min(exit, top)) {
            distance = std::min(distance, std::max(0.30f, entry - clearance));
        }
    }
    // Keep the eye above the terrain along the boom.
    for (float probe = 0.5f; probe < distance; probe += 0.5f) {
        const Vec3 point = target + direction * probe;
        if (!world.in_bounds(point)) {
            distance = std::max(0.5f, probe - 0.4f);
            break;
        }
        const float floor = world.height(point.x, point.z) + 0.45f;
        if (point.y < floor) {
            distance = std::max(0.5f, probe - 0.4f);
            break;
        }
    }
    return distance;
}

CameraPose camera_pose(const Game &game)
{
    const Vec3 target = game.rover + Vec3{0, 0.85f, 0};
    float pitch = game.camera.pitch;
    for (;;) {
        const float horizontal = std::cos(pitch);
        const Vec3 direction{std::sin(game.camera.yaw) * horizontal, std::sin(pitch),
                             std::cos(game.camera.yaw) * horizontal};
        float distance = camera_boom(*game.world, target, direction);
        const Vec3 eye = target + direction * distance;
        const float floor = game.world->in_bounds(eye) ? game.world->height(eye.x, eye.z) + 0.45f : -100.0f;
        if ((distance >= 2.5f && eye.y >= floor) || pitch >= 1.48f) {
            return {target + direction * distance, target};
        }
        // Lift over nearby rocks and slopes rather than putting the eye inside the rover.
        pitch = std::min(1.48f, pitch + 0.15f);
    }
}

std::span<const MenuEntry> menu_entries(const Game &game)
{
    using enum MenuAction;
    static constexpr std::array title{MenuEntry{Continue, "继续战役"}, MenuEntry{SiteSelect, "选择站点"},
                                      MenuEntry{Upgrades, "升级车库"}, MenuEntry{Endless, "无尽班次"},
                                      MenuEntry{Help, "操作说明"}, MenuEntry{Settings, "设置"},
                                      MenuEntry{Quit, "退出游戏"}};
    static constexpr std::array pause{MenuEntry{Continue, "继续驾驶"}, MenuEntry{Restart, "重新开始"},
                                      MenuEntry{Help, "操作说明"}, MenuEntry{Settings, "设置"},
                                      MenuEntry{Title, "返回站点选择"}, MenuEntry{Quit, "退出游戏"}};
    static constexpr std::array help{MenuEntry{Back, "返回"}};
    static constexpr std::array confirm_restart{MenuEntry{Back, "取消"}, MenuEntry{Confirm, "重新开始"}};
    static constexpr std::array confirm_abandon{MenuEntry{Back, "取消"}, MenuEntry{Confirm, "放弃任务"}};
    static constexpr std::array confirm_quit{MenuEntry{Back, "取消"}, MenuEntry{Confirm, "退出游戏"}};
    static constexpr std::array settings{MenuEntry{ToggleResolution, "画面分辨率"}, MenuEntry{Back, "返回"}};
    static constexpr std::array ending{MenuEntry{Title, "回到标题"}};
    static std::array<MenuEntry, 6> results{};

    switch (game.menu.dialog) {
    case Dialog::Help: return help;
    case Dialog::Restart: return confirm_restart;
    case Dialog::Abandon: return confirm_abandon;
    case Dialog::Quit: return confirm_quit;
    case Dialog::Settings: return settings;
    case Dialog::Endless:
    case Dialog::None: break;
    }
    switch (game.phase) {
    case Phase::Title: return title;
    case Phase::Pause: return pause;
    case Phase::Ending: return ending;
    case Phase::Results: {
        std::size_t count = 0;
        const bool campaign = game.site_index >= 0;
        if (game.won && campaign && game.site_index + 1 < site_count) {
            results[count++] = {Next, "前往下一站"};
        }
        if (game.won && !campaign) {
            results[count++] = {Next, "进入下一扇区"};
        }
        results[count++] = {Retry, game.won && !campaign ? "重玩本扇区" : "再试一次"};
        if (!game.won && !campaign) {
            results[count++] = {Title, "结束班次"};
        } else {
            results[count++] = {SiteSelect, campaign ? "返回站点选择" : "返回标题"};
        }
        results[count++] = {Upgrades, "升级车库"};
        results[count++] = {Quit, "退出游戏"};
        return std::span{results}.first(count);
    }
    case Phase::SiteSelect:
    case Phase::Upgrades:
    case Phase::Play:
        break;
    }
    return {};
}

static void open_dialog(Menu &menu, Dialog dialog)
{
    menu.dialog = dialog;
    menu.dialog_selection = 0;
    menu.held_direction = 0;
}

static void move_menu(Menu &menu, const Input &input, float delta, std::size_t rows)
{
    if (rows < 2) {
        return;
    }
    const int direction = input.move_y < -0.55f ? -1 : input.move_y > 0.55f ? 1 : 0;
    if (direction == 0) {
        menu.held_direction = 0;
        return;
    }
    if (menu.held_direction == direction) {
        menu.repeat_after -= delta;
        if (menu.repeat_after > 0) {
            return;
        }
        menu.repeat_after = 0.11f;
    } else {
        menu.held_direction = direction;
        menu.repeat_after = 0.33f;
    }
    auto &selected = menu.dialog == Dialog::None ? menu.selection : menu.dialog_selection;
    selected = direction < 0 ? (selected + rows - 1) % rows : (selected + 1) % rows;
}

static void update_menu(Game &game, const Input &input, float delta, Events &events)
{
    if (input.pressed[Action::Back]) {
        events.ui_back = true;
        if (game.menu.dialog != Dialog::None) {
            open_dialog(game.menu, Dialog::None);
        } else if (game.phase == Phase::Pause) {
            game.phase = Phase::Play;
        } else if (game.phase == Phase::SiteSelect || game.phase == Phase::Upgrades) {
            game.phase = game.phase == Phase::Upgrades ? game.upgrade_return : Phase::Title;
            game.menu.selection = 0;
        } else if (game.phase == Phase::Results) {
            game.phase = Phase::Title;
            game.menu.selection = 0;
        } else if (game.phase == Phase::Ending) {
            game.phase = Phase::Title;
        }
        return;
    }
    if (game.phase == Phase::Pause && game.menu.dialog == Dialog::None && input.pressed[Action::Pause]) {
        game.phase = Phase::Play;
        return;
    }
    if (game.phase == Phase::SiteSelect && game.menu.dialog == Dialog::None) {
        const std::size_t rows = static_cast<std::size_t>(site_count);
        const std::size_t before = game.menu.selection;
        move_menu(game.menu, input, delta, rows);
        if (before != game.menu.selection) {
            events.ui_move = true;
        }
        if (input.pressed[Action::Confirm]) {
            events.ui_confirm = true;
            const int index = static_cast<int>(game.menu.selection);
            if (game.site_unlocked(index)) {
                start_site(game, index);
            } else {
                game.notice = "先完成前面的站点才能解锁";
                game.notice_time = 2.5f;
            }
        }
        return;
    }
    if (game.phase == Phase::Upgrades && game.menu.dialog == Dialog::None) {
        const std::size_t before = game.menu.selection;
        move_menu(game.menu, input, delta, static_cast<std::size_t>(upgrade_count));
        if (before != game.menu.selection) {
            events.ui_move = true;
        }
        if (input.pressed[Action::Confirm]) {
            auto &level = game.profile.upgrades[game.menu.selection];
            const int cost = upgrade_cost(level + 1);
            if (level >= max_upgrade_level) {
                game.notice = "这项升级已经满级";
            } else if (game.profile.salvage < cost) {
                game.notice = "废料不足，去站点里多收集一些";
            } else {
                game.profile.salvage -= cost;
                ++level;
                events.upgrade = true;
                game.notice = {};
            }
            game.notice_time = 2.5f;
            events.ui_confirm = true;
        }
        return;
    }

    const auto entries = menu_entries(game);
    const std::size_t before = game.menu.selected();
    move_menu(game.menu, input, delta, entries.size());
    if (before != game.menu.selected()) {
        events.ui_move = true;
    }
    if (!input.pressed[Action::Confirm] || entries.empty()) {
        return;
    }
    events.ui_confirm = true;
    const MenuAction action = entries[game.menu.selected()].action;
    switch (action) {
    case MenuAction::Continue: {
        const int next = std::min(unlocked_sites(game.profile) - 1, site_count - 1);
        start_site(game, next);
        break;
    }
    case MenuAction::SiteSelect:
        game.phase = Phase::SiteSelect;
        game.menu.selection = static_cast<std::size_t>(std::min(unlocked_sites(game.profile) - 1, site_count - 1));
        break;
    case MenuAction::Upgrades:
        game.upgrade_return = game.phase == Phase::Results ? Phase::Results : Phase::Title;
        game.phase = Phase::Upgrades;
        game.menu.selection = 0;
        break;
    case MenuAction::Endless:
        if ((game.profile.cleared & 0x1fu) == 0x1fu) {
            game.endless_score = 0;
            start_endless(game, 1);
        } else {
            game.notice = "通关前五座中继站后解锁无尽班次";
            game.notice_time = 3;
        }
        break;
    case MenuAction::Help:
        open_dialog(game.menu, Dialog::Help);
        break;
    case MenuAction::Settings:
        open_dialog(game.menu, Dialog::Settings);
        break;
    case MenuAction::ToggleResolution:
        game.profile.full_resolution = !game.profile.full_resolution;
        events.ui_move = true;
        break;
    case MenuAction::Restart:
        open_dialog(game.menu, Dialog::Restart);
        break;
    case MenuAction::Title:
        if (game.phase == Phase::Pause) {
            open_dialog(game.menu, Dialog::Abandon);
        } else {
            game.phase = game.site_index >= 0 ? Phase::SiteSelect : Phase::Title;
            game.menu.selection = static_cast<std::size_t>(std::max(game.site_index, 0));
        }
        break;
    case MenuAction::Quit:
        open_dialog(game.menu, Dialog::Quit);
        break;
    case MenuAction::Back:
        open_dialog(game.menu, Dialog::None);
        break;
    case MenuAction::Confirm:
        if (game.menu.dialog == Dialog::Restart) {
            if (game.site_index >= 0) {
                start_site(game, game.site_index);
            } else {
                start_endless(game, game.endless_sector);
            }
        } else if (game.menu.dialog == Dialog::Abandon) {
            game.phase = game.site_index >= 0 ? Phase::SiteSelect : Phase::Title;
            game.menu.selection = static_cast<std::size_t>(std::max(game.site_index, 0));
        } else if (game.menu.dialog == Dialog::Quit) {
            game.quit_requested = true;
        }
        break;
    case MenuAction::Start:
        break;
    case MenuAction::Next:
        if (game.site_index >= 0) {
            start_site(game, game.site_index + 1);
        } else {
            ++game.endless_sector;
            start_endless(game, game.endless_sector);
        }
        break;
    case MenuAction::Retry:
        if (game.site_index >= 0) {
            start_site(game, game.site_index);
        } else if (game.won) {
            start_endless(game, game.endless_sector);
        } else {
            game.endless_sector = 1;
            game.endless_score = 0;
            start_endless(game, 1);
        }
        break;
    case MenuAction::Ending:
        game.phase = Phase::Ending;
        break;
    }
}

static Vec3 forward(const Game &game)
{
    return {std::sin(game.yaw), 0, -std::cos(game.yaw)};
}

static void move_rover(Game &game, Vec3 movement)
{
    const int steps = std::max(1, static_cast<int>(std::ceil(r36s::length(movement) / 0.08f)));
    const Vec3 step = movement * (1.0f / static_cast<float>(steps));
    for (int index = 0; index < steps; ++index) {
        const Vec3 sideways = game.rover + Vec3{step.x, 0, 0};
        if (game.world->traversable(sideways)) {
            game.rover = sideways;
        }
        const Vec3 ahead = game.rover + Vec3{0, 0, step.z};
        if (game.world->traversable(ahead)) {
            game.rover = ahead;
        }
    }
    game.rover.y = game.world->height(game.rover.x, game.rover.z);
}

static void drop_cell(Game &game, Vec3 position, Events &events)
{
    if (game.cargo_count <= 0) {
        return;
    }
    CellKind kind = game.cargo[--game.cargo_count];
    Vec3 where = position;
    if (!game.world->traversable(where)) {
        where = game.rover;
    }
    where.y = game.world->height(where.x, where.z);
    game.dropped.push_back({where, kind});
    events.drop = true;
}

static void drive(Game &game, const Input &input, float delta, Events &events)
{
    const float c = std::cos(game.camera.yaw);
    const float s = std::sin(game.camera.yaw);
    Vec3 direction{input.move_x * c + input.move_y * s, 0, -input.move_x * s + input.move_y * c};
    float magnitude = r36s::length(direction);
    if (magnitude > 1) {
        direction = direction * (1.0f / magnitude);
        magnitude = 1;
    }
    const bool dust = game.in_dust();
    const bool stunned = game.stun > 0;
    const float speed = 4.6f * (1.0f + 0.07f * static_cast<float>(game.speed_level())) *
                        (dust ? game.dust_factor() : 1.0f) * (1.0f - 0.2f * static_cast<float>(game.heavy_count()));
    const bool boost_requested = magnitude > 0 && !stunned && !dust && input.down[Action::Confirm];
    game.boosting = boost_requested && game.charge > 0;
    game.moving = magnitude > 0 && !stunned;
    const float drain = 0.48f;
    const float boost_time = game.boosting ? std::min(delta, game.charge / drain) : 0.0f;
    const float recharge = 0.28f * (1.0f + 0.15f * static_cast<float>(game.profile.upgrades[static_cast<std::size_t>(Upgrade::Battery)])) *
                           (game.in_cold() ? 0.4f : 1.0f);
    game.charge = std::clamp(game.charge - boost_time * drain - delta * 0.12f * static_cast<float>(game.volatile_count()) +
                                 (boost_requested ? 0.0f : delta * recharge),
                             0.0f, 1.0f);
    if (magnitude > 0 && !stunned) {
        const float goal = std::atan2(-direction.x, -direction.z);
        const float turn = std::remainder(goal - game.yaw, tau);
        game.yaw += std::clamp(turn, -12.0f * delta, 12.0f * delta);
    }
    if (magnitude > 0 && !stunned) {
        move_rover(game, direction * (speed * delta + 3.6f * boost_time));
    }
    const Vec3 ahead = game.rover + forward(game) * 0.8f;
    const Vec3 behind = game.rover - forward(game) * 0.8f;
    const Vec3 side = game.rover + Vec3{std::cos(game.yaw) * 0.6f, 0, std::sin(game.yaw) * 0.6f};
    game.pitch = std::atan2(game.world->height(ahead.x, ahead.z) - game.world->height(behind.x, behind.z), 1.6f);
    game.roll = std::atan2(game.world->height(side.x, side.z) - game.world->height(game.rover.x - std::cos(game.yaw) * 0.6f, game.rover.z - std::sin(game.yaw) * 0.6f), 1.2f);

    if (input.pressed[Action::Back]) {
        drop_cell(game, game.rover + forward(game) * 1.4f, events);
    }

    const float pickup = game.pickup_radius();
    const World &world = *game.world;
    for (std::size_t index = 0; index < world.cells().size(); ++index) {
        if (!game.collected[index] && game.cargo_count < game.capacity() &&
            ground_distance(game.rover, world.cells()[index].position) < pickup) {
            game.collected[index] = true;
            game.cargo[static_cast<std::size_t>(game.cargo_count++)] = world.cells()[index].kind;
            events.pickup = true;
        }
    }
    for (auto it = game.dropped.begin(); it != game.dropped.end();) {
        if (game.cargo_count < game.capacity() && ground_distance(game.rover, it->position) < pickup) {
            game.cargo[static_cast<std::size_t>(game.cargo_count++)] = it->kind;
            it = game.dropped.erase(it);
            events.pickup = true;
        } else {
            ++it;
        }
    }
    for (std::size_t index = 0; index < world.salvage().size(); ++index) {
        if (!game.salvage_taken[index] && ground_distance(game.rover, world.salvage()[index].position) < 1.3f) {
            game.salvage_taken[index] = true;
            ++game.salvage_got;
            events.salvage = true;
        }
    }
    for (std::size_t index = 0; index < world.towers().size(); ++index) {
        if (game.delivered[index] >= world.site.cells_per_tower) {
            continue;
        }
        if (ground_distance(game.rover, world.towers()[index].position) > 3.4f) {
            continue;
        }
        while (game.cargo_count > 0 && game.delivered[index] < world.site.cells_per_tower) {
            const CellKind kind = game.cargo[--game.cargo_count];
            ++game.delivered[index];
            if (kind == CellKind::Charged) {
                game.remaining += 12;
            }
            events.deliver = true;
        }
        if (game.delivered[index] == world.site.cells_per_tower) {
            game.remaining += world.site.tower_time;
            events.online = true;
        }
        break;
    }
    const bool dust_now = game.in_dust();
    if (dust_now && !game.was_dust) {
        events.dust = true;
    }
    game.was_dust = dust_now;
    const bool cold_now = game.in_cold();
    if (cold_now && !game.was_cold) {
        events.cold = true;
    }
    game.was_cold = cold_now;
}

static void shove(Game &game, Vec3 away, float distance, float stun, Events &events)
{
    const float gyro = static_cast<float>(game.profile.upgrades[static_cast<std::size_t>(Upgrade::Gyro)]);
    const Vec3 push = r36s::normalized(away) * distance * (1.0f - 0.4f * gyro);
    for (int step = 0; step < 6; ++step) {
        move_rover(game, push * (1.0f / 6.0f));
    }
    game.stun = std::max(game.stun, stun * (1.0f - 0.33f * gyro));
    game.shake = 1;
    ++game.damage;
    events.quake = true;
}

static void update_hazards(Game &game, float delta, Events &events)
{
    const std::uint8_t hazards = game.world->site.hazards;
    if (has(hazards, HazardFlare)) {
        if (game.flare_active) {
            game.flare_left -= delta;
            if (game.flare_left <= 0) {
                game.flare_active = false;
                game.flare_timer = 45;
            }
        } else {
            game.flare_timer -= delta;
            const bool warning = game.flare_timer <= game.flare_warning();
            if (warning) {
                const int pulse = static_cast<int>(std::ceil(game.flare_timer));
                if (pulse != game.warning_pulse) {
                    game.warning_pulse = pulse;
                    events.warning = true;
                }
            }
            if (game.flare_timer <= 0) {
                game.flare_active = true;
                game.flare_left = 6;
                game.warning_pulse = 0;
                events.flare = true;
                if (!game.world->in_shade(game.rover)) {
                    const float radiator = static_cast<float>(game.profile.upgrades[static_cast<std::size_t>(Upgrade::Radiator)]);
                    game.remaining -= 8.0f * (1.0f - 0.5f * radiator);
                    ++game.damage;
                    game.shake = 1;
                    drop_cell(game, game.rover + forward(game) * 1.2f, events);
                }
            }
        }
    }
    if (has(hazards, HazardQuake)) {
        if (game.quake_active) {
            game.quake_radius += 20.0f * delta;
            if (!game.quake_hit && std::abs(ground_distance(game.rover, game.quake_center) - game.quake_radius) < 1.6f) {
                game.quake_hit = true;
                shove(game, game.rover - game.quake_center, 2.5f, 0.7f, events);
            }
            if (game.quake_radius > 75.0f) {
                game.quake_active = false;
                game.quake_timer = 40.0f + game.hazard_rng.uniform(0, 20);
            }
        } else {
            game.quake_timer -= delta;
            if (game.quake_timer <= 0) {
                const float angle = game.hazard_rng.uniform(0, tau);
                const float distance = game.hazard_rng.uniform(18.0f, 30.0f);
                Vec3 center{game.rover.x + std::cos(angle) * distance, 0, game.rover.z + std::sin(angle) * distance};
                center.x = std::clamp(center.x, -game.world->site.half_size + 5, game.world->site.half_size - 5);
                center.z = std::clamp(center.z, -game.world->site.half_size + 5, game.world->site.half_size - 5);
                game.quake_center = center;
                game.quake_active = true;
                game.quake_radius = 0;
                game.quake_hit = false;
                events.quake = true;
            }
        }
    }
    if (has(hazards, HazardStorm)) {
        if (game.storm_active) {
            game.storm_left -= delta;
            if (game.storm_left <= 0) {
                game.storm_active = false;
                game.storm_timer = 55;
            }
        } else {
            game.storm_timer -= delta;
            if (game.storm_timer <= 0) {
                game.storm_active = true;
                game.storm_left = 12;
                events.storm = true;
            }
        }
    }
    if (has(hazards, HazardProbes)) {
        for (std::size_t index = 0; index < game.world->probes().size(); ++index) {
            game.probe_cooldown[index] = std::max(0.0f, game.probe_cooldown[index] - delta);
            const Vec3 position = game.world->probe_position(game.world->probes()[index], game.mission_time);
            if (game.probe_cooldown[index] <= 0 && game.stun <= 0 && ground_distance(game.rover, position) < 1.4f) {
                const int bumper = game.profile.upgrades[static_cast<std::size_t>(Upgrade::Bumper)];
                game.probe_cooldown[index] = 1.5f;
                ++game.hits;
                game.shake = 1;
                events.probe = true;
                shove(game, game.rover - position, 1.8f, 0.8f, events);
                game.damage = std::max(0, game.damage - 1); // Probe hits count as collisions, not damage.
                if (bumper < max_upgrade_level) {
                    drop_cell(game, game.rover + forward(game) * 1.2f, events);
                }
            }
        }
    }
}

void complete_mission(Game &game)
{
    game.won = true;
    game.boosting = false;
    const float ratio = game.remaining / std::max(game.budget, 1.0f);
    game.grade = ratio >= 0.30f ? 4 : ratio >= 0.15f ? 3 : ratio >= 0.02f ? 2 : 1;
    game.medals = {game.hits == 0, game.salvage_got == static_cast<int>(game.world->salvage().size()), game.damage == 0};
    game.earned = game.salvage_got + (game.grade == 4 ? 10 : game.grade == 3 ? 6 : game.grade == 2 ? 3 : 1);
    game.profile.salvage += game.earned;
    if (game.site_index >= 0) {
        const std::uint16_t bit = static_cast<std::uint16_t>(1u << game.site_index);
        game.first_clear = (game.profile.cleared & bit) == 0;
        game.profile.cleared = static_cast<std::uint16_t>(game.profile.cleared | bit);
        game.profile.grades[static_cast<std::size_t>(game.site_index)] =
            static_cast<std::uint8_t>(std::max<int>(game.profile.grades[static_cast<std::size_t>(game.site_index)], game.grade));
        std::uint8_t medals = game.profile.medals[static_cast<std::size_t>(game.site_index)];
        for (int index = 0; index < medal_count; ++index) {
            if (game.medals[static_cast<std::size_t>(index)]) {
                medals = static_cast<std::uint8_t>(medals | (1u << index));
            }
        }
        game.profile.medals[static_cast<std::size_t>(game.site_index)] = medals;
    } else {
        ++game.endless_score;
        game.profile.endless_best = std::max(game.profile.endless_best, game.endless_score);
    }
    game.menu = {};
    if (game.site_index == site_count - 1 && !game.profile.ending_seen) {
        game.profile.ending_seen = true;
        game.phase = Phase::Ending;
    } else {
        game.phase = Phase::Results;
    }
}

static void update_play(Game &game, const Input &input, float delta, Events &events)
{
    const float active_delta = std::min(delta, std::max(game.remaining, 0.0f));
    game.time += active_delta;
    game.mission_time += active_delta;
    game.stun = std::max(0.0f, game.stun - active_delta);
    game.shake = std::max(0.0f, game.shake - active_delta * 1.6f);
    if (input.pressed[Action::Menu]) {
        game.target_mode = 1 - game.target_mode;
    }
    game.camera.yaw = std::remainder(game.camera.yaw - input.look_x * 2.25f * active_delta, tau);
    game.camera.pitch = std::clamp(game.camera.pitch + input.look_y * 1.35f * active_delta,
                                   camera_min_pitch, camera_max_pitch);
    drive(game, input, active_delta, events);
    update_hazards(game, active_delta, events);
    if (game.online_towers() == static_cast<int>(game.world->towers().size())) {
        events.win = true;
        complete_mission(game);
        return;
    }
    game.remaining -= delta;
    if (game.remaining <= 10 && !game.low_time_warned) {
        game.low_time_warned = true;
        events.low_time = true;
    }
    if (game.remaining <= 0) {
        game.remaining = 0;
        game.boosting = false;
        game.won = false;
        game.menu = {};
        game.phase = Phase::Results;
        events.fail = true;
    }
}

Events update_game(Game &game, const Input &input, float delta)
{
    Events events;
    if (game.notice_time > 0) {
        game.notice_time = std::max(0.0f, game.notice_time - delta);
        if (game.notice_time == 0) {
            game.notice = {};
        }
    }
    if (game.phase == Phase::Play && input.pressed[Action::Pause]) {
        game.phase = Phase::Pause;
        game.menu = {};
        game.boosting = false;
        game.moving = false;
        return events;
    }
    if (game.phase != Phase::Play) {
        game.time += delta;
        if (game.phase != Phase::Pause) {
            game.title_yaw += delta * 0.12f;
        }
        update_menu(game, input, delta, events);
        return events;
    }
    update_play(game, input, delta, events);
    return events;
}

void update(Game &game, const Input &input, float delta)
{
    update_game(game, input, delta);
}

Vec3 probe_position(const Game &game, std::size_t index)
{
    return game.world->probe_position(game.world->probes()[index], game.mission_time);
}

Vec3 target_position(const Game &game, bool tower, int index)
{
    if (tower) {
        return game.world->towers()[static_cast<std::size_t>(index)].position;
    }
    return game.world->cells()[static_cast<std::size_t>(index)].position;
}

static int nearest_cell(const Game &game)
{
    int best = -1;
    float best_distance = 1e9f;
    const World &world = *game.world;
    for (std::size_t index = 0; index < world.cells().size(); ++index) {
        if (game.collected[index]) {
            continue;
        }
        const float distance = ground_distance(game.rover, world.cells()[index].position);
        if (distance < best_distance) {
            best_distance = distance;
            best = static_cast<int>(index);
        }
    }
    for (const Cell &cell : game.dropped) {
        const float distance = ground_distance(game.rover, cell.position);
        if (distance < best_distance) {
            best_distance = distance;
            best = -2;
        }
    }
    return best;
}

static int nearest_tower(const Game &game, float maximum)
{
    int best = -1;
    float best_distance = maximum;
    for (std::size_t index = 0; index < game.world->towers().size(); ++index) {
        if (game.delivered[index] >= game.world->site.cells_per_tower) {
            continue;
        }
        const float distance = ground_distance(game.rover, game.world->towers()[index].position);
        if (distance < best_distance) {
            best_distance = distance;
            best = static_cast<int>(index);
        }
    }
    return best;
}

static Vec3 nearest_shade(const Game &game)
{
    Vec3 best = game.rover;
    float best_distance = 1e9f;
    for (const Tower &tower : game.world->towers()) {
        const float distance = ground_distance(game.rover, tower.position);
        if (distance < best_distance) {
            best_distance = distance;
            best = tower.position;
        }
    }
    for (const Arch &arch : game.world->arches()) {
        const float distance = ground_distance(game.rover, arch.position);
        if (distance < best_distance) {
            best_distance = distance;
            best = arch.position;
        }
    }
    return best;
}

Input autopilot(const Game &game)
{
    Input input;
    if (game.phase != Phase::Play) {
        input.pressed[Action::Confirm] = true;
        if (game.phase == Phase::Upgrades) {
            input.pressed[Action::Confirm] = false;
            input.pressed[Action::Back] = true;
        }
        return input;
    }
    Game &mutable_game = const_cast<Game &>(game);
    const World &world = *game.world;
    Vec3 goal = game.route_goal;
    bool goal_is_tower = false;
    bool shade = false;
    const bool flare_imminent = has(world.site.hazards, HazardFlare) &&
                                (game.flare_active || (game.flare_timer < 3.5f && game.flare_timer > 0));
    const bool flare_shade = flare_imminent && !world.in_shade(game.rover);
    if (flare_shade) {
        goal = nearest_shade(game);
        shade = true;
    } else if (flare_imminent) {
        return input; // Wait under cover until the burst has passed.
    } else {
        const int tower = nearest_tower(game, 1e9f);
        const int cell = nearest_cell(game);
        const Vec3 tower_position = tower >= 0 ? world.towers()[static_cast<std::size_t>(tower)].position : game.rover;
        const float tower_distance = ground_distance(game.rover, tower_position);
        Vec3 cell_position = game.rover;
        float cell_distance = 1e9f;
        if (cell >= 0) {
            cell_position = world.cells()[static_cast<std::size_t>(cell)].position;
            cell_distance = ground_distance(game.rover, cell_position);
        } else if (cell == -2) {
            for (const Cell &dropped : game.dropped) {
                if (ground_distance(game.rover, dropped.position) < cell_distance) {
                    cell_distance = ground_distance(game.rover, dropped.position);
                    cell_position = dropped.position;
                }
            }
        }
        const bool full = game.cargo_count >= game.capacity();
        const bool deliver = tower >= 0 && (full || cell == -1 ||
                           (game.cargo_count > 0 && tower_distance < 16.0f && tower_distance < cell_distance + 8.0f));
        goal = deliver ? tower_position : cell_position;
        goal_is_tower = deliver;
    }
    if (!shade) {
        const int tower = nearest_tower(game, 3.3f);
        if (tower >= 0 && game.cargo_count > 0) {
            input.down[Action::Confirm] = false;
            return input;
        }
    }
    const float goal_distance = ground_distance(game.rover, goal);
    if (!game.route_goal_valid || ground_distance(goal, game.route_goal) > 3.0f || game.replan <= 0 ||
        game.route_index >= game.route.size()) {
        mutable_game.route = world.path(game.rover, goal);
        mutable_game.route_index = 0;
        mutable_game.route_goal = goal;
        mutable_game.route_goal_valid = true;
        mutable_game.replan = 0.4f;
    }
    mutable_game.replan -= 1.0f / 60.0f;
    Vec3 waypoint = goal;
    Vec3 corner = goal;
    Vec3 segment_start = game.rover;
    if (game.route_index < game.route.size()) {
        waypoint = game.route[game.route_index];
        const float arrival = game.route_index + 1 == game.route.size() ? 0.6f : 2.0f;
        if (ground_distance(game.rover, waypoint) < arrival) {
            ++mutable_game.route_index;
            waypoint = game.route_index < game.route.size() ? game.route[game.route_index] : goal;
        }
        corner = waypoint;
        segment_start = game.route_index > 0 ? game.route[game.route_index - 1] : game.rover;
        if (game.route_index < game.route.size() || ground_distance(game.rover, waypoint) > arrival) {
            // Pure pursuit: aim at a point ahead on the current segment, not at its corner.
            const Vec3 segment = waypoint - segment_start;
            const float length_squared = segment.x * segment.x + segment.z * segment.z;
            if (length_squared > 0.01f) {
                const Vec3 offset = game.rover - segment_start;
                const float t = std::clamp((offset.x * segment.x + offset.z * segment.z) / length_squared, 0.0f, 1.0f);
                const Vec3 projection = segment_start + segment * t;
                const Vec3 ahead = segment * (1.0f / std::sqrt(length_squared));
                if (ground_distance(game.rover, projection) > 1.5f) {
                    waypoint = projection; // Come back onto the planned line first.
                } else {
                    const Vec3 pursuit = projection + ahead * 2.5f;
                    waypoint = ground_distance(pursuit, waypoint) < 2.5f ? waypoint : pursuit;
                }
            }
        }
    }
    if (goal_distance < 0.5f && !goal_is_tower) {
        return input;
    }
    Vec3 direction = r36s::normalized(waypoint - game.rover);
    const float c = std::cos(game.camera.yaw);
    const float s = std::sin(game.camera.yaw);
    input.move_x = direction.x * c - direction.z * s;
    input.move_y = direction.x * s + direction.z * c;
    const float charge_level = static_cast<float>(game.profile.upgrades[static_cast<std::size_t>(Upgrade::Battery)]);
    input.down[Action::Confirm] = game.charge > 0.35f - 0.05f * charge_level && ground_distance(game.rover, corner) > 6.0f && !game.in_dust();
    if (ground_distance(game.rover, game.last_progress) > 0.5f) {
        mutable_game.last_progress = game.rover;
        mutable_game.stuck_time = 0;
        mutable_game.stuck_count = 0;
    } else {
        mutable_game.stuck_time += 1.0f / 60.0f;
        if (mutable_game.stuck_time > 1.0f) {
            // Back out along a detour instead of grinding into the same corner.
            mutable_game.stuck_time = 0;
            mutable_game.escape_time = 0.9f;
            mutable_game.escape_sign = -mutable_game.escape_sign;
            const Vec3 away = r36s::normalized(game.rover - waypoint);
            const float angle = (0.5f + 0.25f * static_cast<float>(std::min(mutable_game.stuck_count, 4))) *
                                static_cast<float>(mutable_game.escape_sign);
            mutable_game.stuck_count = mutable_game.escape_sign > 0 ? mutable_game.stuck_count + 1 : 0;
            const float ca = std::cos(angle);
            const float sa = std::sin(angle);
            mutable_game.escape_direction = {away.x * ca - away.z * sa, 0, away.x * sa + away.z * ca};
            mutable_game.replan = 0;
        }
    }
    if (game.escape_time > 0) {
        mutable_game.escape_time -= 1.0f / 60.0f;
        const Vec3 away = game.escape_direction;
        input.move_x = away.x * c - away.z * s;
        input.move_y = away.x * s + away.z * c;
        input.down[Action::Confirm] = false;
    }
    return input;
}

void debug_state(Game &game, std::string_view state)
{
    game.menu = {};
    if (state == "sites") {
        game.phase = Phase::SiteSelect;
        game.menu.selection = 1;
        game.profile.cleared = 0x1f;
    } else if (state == "upgrades") {
        game.phase = Phase::Upgrades;
        game.profile.salvage = 40;
        game.profile.upgrades[1] = 1;
        game.menu.selection = 1;
    } else if (state == "title") {
        game.phase = Phase::Title;
    } else if (state == "settings") {
        game.phase = Phase::Title;
        game.menu.dialog = Dialog::Settings;
        game.menu.dialog_selection = 0;
    } else if (state == "ending") {
        game.phase = Phase::Ending;
        game.site_index = site_count - 1;
    } else if (state == "endless") {
        game.profile.cleared = 0x1f;
        start_endless(game, 2);
    } else if (state == "play" || state == "pause" || state == "over" || state == "lost" || state == "fx" || state == "night" || state == "flare") {
        int index = 0;
        if (const char *value = r36s::env_string("R36S_SITE")) {
            const std::string_view text{value};
            int parsed = 0;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
            if (result.ec == std::errc{}) {
                index = std::clamp(parsed, 0, site_count - 1);
            }
        }
        if (state == "night") {
            index = 7;
        } else if (state == "flare") {
            index = 5;
        }
        start_site(game, index);
        if (state == "pause") {
            game.phase = Phase::Pause;
        } else if (state == "over") {
            for (std::size_t index = 0; index < game.delivered.size(); ++index) {
                game.delivered[index] = game.world->site.cells_per_tower;
            }
            game.remaining = 70;
            complete_mission(game);
        } else if (state == "lost") {
            game.won = false;
            game.phase = Phase::Results;
            game.salvage_got = 3;
            game.collected[0] = true;
        } else if (state == "fx") {
            game.rover = game.world->cells()[0].position;
            game.collected[0] = true;
            game.cargo[0] = CellKind::Heavy;
            game.cargo[1] = CellKind::Charged;
            game.cargo_count = 2;
            game.charge = 0.54f;
            game.boosting = true;
            game.flare_timer = 2;
        } else if (state == "flare") {
            game.flare_timer = 1.5f;
        }
    }
}

} // namespace lunar
