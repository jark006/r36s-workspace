#pragma once

#include "r36s_runtime.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string_view>

namespace post {

constexpr int width = 640;
constexpr int height = 480;

enum class Area { West, Office, East };
enum class View { Title, Walk, Satchel, Reply, Pause, Restart, Ending };
enum class Notice { None, WrongDoor, Delivered, CheckBag, Office };
enum class Event { None, Page, Delivery, Finish, Restart };

struct Point {
    float x;
    float y;
};

struct Address {
    Area area;
    Point door;
    std::string_view clue;
    std::string_view resident;
    std::array<std::string_view, 2> envelope;
    std::array<std::string_view, 3> reply;
};

inline constexpr std::array addresses{
    Address{Area::West, {173, 288}, "三串风铃", "阿婆",
        {"往西到风铃坡，找屋檐下挂着", "三串铜风铃的那扇门。"},
        {"你小时候一到这儿就够风铃。", "我特意把它们挂低了一点。", "傍晚来过桥吧，我想看看河灯。"}},
    Address{Area::West, {454, 299}, "红纸风车", "小满",
        {"风铃坡还有一户人家，", "门边插着一只红纸风车。"},
        {"风车是我照着你教的折法做的。", "还折了四盏小灯，", "请撑蓝伞的姐姐帮我带到桥边。"}},
    Address{Area::East, {153, 293}, "两把蓝伞", "小雨",
        {"往东到溪桥，先别过桥。", "门口晾着两把蓝伞的人家收。"},
        {"小满的纸灯我都收好了。", "这两把伞也带上，", "万一山里又下起阵雨呢。"}},
    Address{Area::East, {510, 289}, "方格灯笼", "老许",
        {"过了溪桥，找门前挂着", "方格灯笼的小屋。"},
        {"桥板已经补牢，你尽管走。", "等邮局亮灯，我就把河灯放下去。", "今晚第一盏，给回村的你。"}},
};

inline constexpr Point office{319, 294};
inline constexpr Point start{319, 351};
inline constexpr float bridge_top = 311;
inline constexpr float bridge_bottom = 350;
inline constexpr float river_left = 278;
inline constexpr float river_right = 366;
inline constexpr unsigned all_delivered = (1u << addresses.size()) - 1;
inline constexpr int no_letter = -1;

struct Progress {
    unsigned delivered{};
    int last{no_letter};
    bool finished{};

    bool has(int index) const { return (delivered & (1u << index)) != 0; }
    bool ready() const { return delivered == all_delivered; }
    bool operator==(const Progress &) const = default;
};

struct Game {
    Progress progress;
    Area area{Area::Office};
    Point player{start};
    View view{View::Title};
    View bag_return{View::Walk};
    int active{};
    int page{};
    int choice{};
    int navigation{};
    bool facing_left{};
    bool quit{};
    bool save_failed{};
    float age{};
    float stride{};
    float notice_time{};
    Notice notice{Notice::None};
};

std::string_view area_name(Area area);
Game new_game(Progress progress = {});
std::optional<int> nearby_door(const Game &game);
Event update(Game &game, const r36s::Input &input, float seconds);
r36s::Input autoplay(const Game &game);
bool debug_view(Game &game, std::string_view name);
Progress load_progress(const std::filesystem::path &path);
bool save_progress(const std::filesystem::path &path, Progress progress);
int self_test();

} // namespace post
