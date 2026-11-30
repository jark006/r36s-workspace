#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>

namespace post {
namespace {

using r36s::Color;
using r36s::Gfx;

constexpr Color rgb(unsigned color, float alpha = 1)
{
    return {static_cast<float>((color >> 16) & 255) / 255,
            static_cast<float>((color >> 8) & 255) / 255,
            static_cast<float>(color & 255) / 255, alpha};
}

constexpr auto ink = rgb(0x283b37);
constexpr auto cream = rgb(0xf9edcf);
constexpr auto paper = rgb(0xf1dfb6);
constexpr auto pale = rgb(0xfff5dc);
constexpr auto line = rgb(0xd3b58c);
constexpr auto moss = rgb(0x78916b);
constexpr auto rust = rgb(0xa94737);
constexpr auto gold = rgb(0xf4bd67);

void polygon(Gfx &gfx, std::initializer_list<Point> vertices, Color color, int resolution = 3)
{
    const auto bounds = std::ranges::minmax_element(vertices, {}, &Point::y);
    for (float y = bounds.min->y; y < bounds.max->y; y += resolution) {
        const float row = std::min<float>(resolution, bounds.max->y - y);
        const float sample = y + row * 0.5f;
        float left = std::numeric_limits<float>::infinity();
        float right = -left;
        auto previous = vertices.end() - 1;
        for (auto current = vertices.begin(); current != vertices.end(); ++current) {
            if ((previous->y <= sample) != (current->y <= sample)) {
                const float x = previous->x + (current->x - previous->x) *
                    (sample - previous->y) / (current->y - previous->y);
                left = std::min(left, x);
                right = std::max(right, x);
            }
            previous = current;
        }
        if (right > left) {
            gfx.rect(left, y, right - left, row, color);
        }
    }
}

void disc(Gfx &gfx, float x, float y, float radius, Color color)
{
    for (float dy = -radius; dy < radius; dy += 3) {
        const float row = std::min(3.0f, radius - dy);
        const float sample = dy + row * 0.5f;
        const float half = std::sqrt(radius * radius - sample * sample);
        gfx.rect(x - half, y + dy, half * 2, row, color);
    }
}

void ridge(Gfx &gfx, std::initializer_list<Point> peaks, float bottom, Color color)
{
    auto previous = peaks.begin();
    for (auto current = previous + 1; current != peaks.end(); ++current, ++previous) {
        polygon(gfx, {*previous, *current, {current->x, bottom}, {previous->x, bottom}}, color);
    }
}

void cloud(Gfx &gfx, float x, float y, Color color)
{
    gfx.rect(x + 8, y, 24, 5, color);
    gfx.rect(x + 31, y + 5, 40, 5, color);
    gfx.rect(x, y + 10, 93, 5, color);
    gfx.rect(x + 19, y + 15, 50, 3, color);
}

void hills(Gfx &gfx, Area area, float age, bool dusk)
{
    gfx.clear(rgb(dusk ? 0xa98d95 : 0xc9d3b1));
    for (int band = 0; band < 10; ++band) {
        gfx.rect(0, band * 17, width, 17, rgb(dusk ? 0xf0bc88 : 0xffe2a8, band * 0.071f));
    }

    const float sun_x = 502 - 35 * std::to_underlying(area);
    const float sun_y = dusk ? 122 : 95;
    disc(gfx, sun_x, sun_y, 51, rgb(0xffd891, 0.28f));
    disc(gfx, sun_x, sun_y, 37, rgb(dusk ? 0xffcb80 : 0xffe5a8));
    cloud(gfx, 62 + 15 * std::sin(age * 0.075f), 59, rgb(0xfff3cd, 0.56f));
    cloud(gfx, 409 + 18 * std::sin(age * 0.055f), 120, rgb(0xfff3cd, 0.49f));

    const float shift = 36 * std::to_underlying(area);
    ridge(gfx, {{0, 156}, {68, 114}, {141, 127}, {216 + shift, 76}, {278 + shift, 115},
        {376 + shift, 146}, {487, 102}, {549, 113}, {640, 152}}, 214, rgb(dusk ? 0x837786 : 0x9bae91));
    ridge(gfx, {{0, 164}, {53, 146}, {118, 100 + shift * 0.17f}, {174, 128}, {252, 169},
        {345, 143}, {419, 163}, {540, 117 + shift * 0.23f}, {640, 164}}, 224, rgb(dusk ? 0x586d72 : 0x749981));
    ridge(gfx, {{0, 165}, {85, 192}, {155, 175}, {249, 183}, {365, 160},
        {428, 178}, {516, 171}, {599, 151}, {640, 156}}, 240, rgb(dusk ? 0x475d5e : 0x5b806c));
    gfx.rect(0, 221, width, 259, rgb(dusk ? 0x70816c : 0x98a572));
    gfx.rect(0, 221, width, 43, rgb(dusk ? 0x596e62 : 0x819465));
    gfx.rect(0, 389, width, 91, rgb(dusk ? 0x64765e : 0x889867));

    for (int index = 0; index < 51; ++index) {
        const float x = (index * 127 + 62 * std::to_underlying(area)) % width;
        const float y = 229 + (index * 53) % 205;
        const bool in_path = y >= 305 && y <= 365;
        if (in_path) {
            continue;
        }
        gfx.rect(x, y, 5 + index % 9, 2, rgb(dusk ? 0x536d5d : 0x6e895c, 0.7f));
        if (index % 5 == 0) {
            gfx.rect(x + 2, y - 4, 3, 4, rgb(dusk ? 0xefb373 : 0xf1d390));
        }
    }
}

void cedar(Gfx &gfx, float x, float y, float size, bool dusk)
{
    gfx.rect(x - size * 0.06f, y - size * 0.29f, size * 0.12f, size * 0.30f, rgb(0x605b4a));
    const auto dark = rgb(dusk ? 0x3b5d53 : 0x47765d);
    const auto light = rgb(dusk ? 0x527266 : 0x638e6a);
    for (int layer = 0; layer < 3; ++layer) {
        const float tip = y - size * (1.23f - layer * 0.20f);
        const float end = tip + size * 0.56f;
        const float half = size * (0.30f + layer * 0.06f);
        polygon(gfx, {{x, tip}, {x + half, end}, {x - half, end}}, dark);
        polygon(gfx, {{x, tip}, {x - half * 0.79f, end - 4}, {x + 3, end - 4}}, light);
    }
}

void trail(Gfx &gfx, Area area, bool dusk)
{
    const auto edge = rgb(dusk ? 0x8f8469 : 0xb3a478);
    const auto sand = rgb(dusk ? 0xa59676 : 0xcebd8f);
    const auto stroke = rgb(dusk ? 0xb2a383 : 0xdec99b);
    polygon(gfx, {{0, 311}, {640, 309}, {640, 352}, {0, 357}}, edge);
    polygon(gfx, {{0, 317}, {640, 314}, {640, 344}, {0, 350}}, sand);
    const auto driveway = [&](Point door) {
        polygon(gfx, {{door.x - 14, door.y - 16}, {door.x + 14, door.y - 16},
            {door.x + 26, 328}, {door.x - 24, 339}}, sand);
    };
    for (const auto &address : addresses) {
        if (address.area == area) {
            driveway(address.door);
        }
    }
    if (area == Area::Office) {
        driveway(office);
    }
    for (int index = 0; index < 27; ++index) {
        gfx.rect((index * 97 + 31) % 622, 318 + (index * 19) % 24, 3 + index % 11, 2,
            index % 3 == 0 ? edge : stroke);
    }
}

void lantern(Gfx &gfx, float x, float y, bool dusk)
{
    if (dusk) {
        disc(gfx, x, y + 12, 25, rgb(0xffb466, 0.14f));
    }
    gfx.rect(x - 11, y + 1, 22, 26, rgb(0x643e35));
    gfx.rect(x - 8, y + 5, 16, 17, rgb(dusk ? 0xffcb73 : 0xf5ae68));
    gfx.rect(x - 1, y + 4, 2, 19, rgb(0xbd754b));
    gfx.rect(x - 8, y + 12, 16, 2, rgb(0xbd754b));
    gfx.rect(x - 4, y + 26, 8, 3, rgb(0x78443b));
}

void river(Gfx &gfx, float age, bool dusk)
{
    const auto bank = rgb(dusk ? 0x537676 : 0x648d81);
    const auto water = rgb(dusk ? 0x47737e : 0x5b9295);
    polygon(gfx, {{295, 218}, {348, 218}, {river_right, 279}, {river_left, 279}}, bank);
    gfx.rect(river_left, 279, river_right - river_left, 201, bank);
    polygon(gfx, {{302, 219}, {341, 219}, {river_right - 6, 279}, {river_left + 6, 279}}, water);
    gfx.rect(river_left + 6, 279, river_right - river_left - 12, 201, water);
    polygon(gfx, {{310, 219}, {331, 219}, {353, 480}, {292, 480}}, rgb(dusk ? 0x51838b : 0x6ba6a4));
    for (int index = 0; index < 26; ++index) {
        const float y = 222 + std::fmod(index * 23 + age * 13, 246.0f);
        const float x = 318 + ((index * 43) % 53 - 26) * (0.58f + (y - 220) / 365);
        gfx.rect(x, y, 5 + index % 7, 2, rgb(dusk ? 0x8fb7ad : 0xade1cb, 0.55f));
    }
    gfx.rect(272, bridge_top - 2, 100, bridge_bottom - bridge_top + 8, rgb(0x5b5142));
    for (int x = 274; x < 368; x += 7) {
        gfx.rect(x, bridge_top, 6, bridge_bottom - bridge_top, rgb(x % 3 == 0 ? 0xb0845c : 0xc09568));
        gfx.rect(x + 1, bridge_top + 4, 2, 29, rgb(0xd0a573));
    }
    gfx.rect(269, bridge_top - 8, 106, 4, rgb(0x6d5446));
    gfx.rect(269, bridge_bottom + 2, 106, 4, rgb(0x80604b));
    for (const float x : {271, 304, 336, 369}) {
        gfx.rect(x, bridge_top - 11, 4, 10, rgb(0x684e41));
        gfx.rect(x, bridge_bottom - 3, 4, 13, rgb(0x684e41));
    }
    if (dusk) {
        for (int index = 0; index < 4; ++index) {
            const float x = 307 + (index * 21) % 33;
            const float y = 357 + std::fmod(index * 26 + age * 9, 75.0f);
            disc(gfx, x, y, 12, rgb(0xffb87e, 0.30f));
            gfx.rect(x - 5, y - 2, 10, 5, gold);
            gfx.rect(x - 2, y - 5, 4, 5, pale);
            gfx.rect(x - 8, y + 4, 15, 2, rgb(0xffb87e, 0.40f));
        }
    }
}

void window(Gfx &gfx, float x, float y, bool dusk)
{
    gfx.rect(x - 2, y - 2, 26, 28, rgb(0x90674f));
    gfx.rect(x, y, 22, 23, rgb(dusk ? 0xffcd7f : 0x557a76));
    gfx.rect(x + 3, y + 3, 6, 7, rgb(dusk ? 0xffeab0 : 0x93b3a0));
    gfx.rect(x + 10, y, 2, 23, rgb(0xac8a5e));
    gfx.rect(x, y + 10, 22, 2, rgb(0xac8a5e));
    gfx.rect(x - 3, y + 23, 28, 3, rgb(0xe2bc89));
}

void house(Gfx &gfx, Point door, float half, float roof_height, Color wall, Color roof, bool dusk)
{
    const float x = door.x;
    const float base = door.y - 28;
    const float top = base - 51;
    gfx.rect(x - half - 9, base - 5, 2 * half + 18, 15, rgb(0x455648, 0.29f));
    gfx.rect(x - half, top, 2 * half, 51, wall);
    gfx.rect(x - half, top, 2 * half, 9, rgb(0x544438, 0.25f));
    gfx.rect(x - half, base - 7, 2 * half, 7, rgb(0x9b7355, 0.73f));
    gfx.rect(x - half + 3, top, 4, 49, rgb(0x9b7355, 0.60f));
    gfx.rect(x + half - 7, top, 4, 49, rgb(0x9b7355, 0.60f));
    for (int row = 0; row < 3; ++row) {
        gfx.rect(x - half + 8, top + 18 + row * 9, 2 * half - 16, 1, rgb(0x9b7355, 0.28f));
    }
    gfx.rect(x + half * 0.42f, top - roof_height + 4, 13, 33, rgb(0x886956));
    gfx.rect(x + half * 0.42f - 3, top - roof_height + 2, 18, 5, rgb(0x644f48));
    const float eave = half + 13;
    polygon(gfx, {{x - half * 0.56f, top - roof_height}, {x + half * 0.56f, top - roof_height},
        {x + eave, top}, {x - eave, top}}, roof);
    for (int band = 1; band <= 4; ++band) {
        const float slope = band / 5.0f;
        const float span = half * 0.56f + (eave - half * 0.56f) * slope;
        gfx.rect(x - span, top - roof_height * (1 - slope), span * 2, 2, rgb(0x462f37, 0.24f));
    }
    gfx.rect(x - half * 0.55f, top - roof_height, half * 1.1f, 3, rgb(0xffd6ac, 0.29f));
    gfx.rect(x - eave - 2, top - 1, 2 * eave + 4, 5, rgb(0x554443));
    window(gfx, x - half + 14, top + 14, dusk);
    window(gfx, x + half - 36, top + 14, dusk);
    gfx.rect(x - 14, base - 29, 28, 31, rgb(0x8a5d45));
    gfx.rect(x - 10, base - 25, 20, 25, rgb(0x554944));
    gfx.rect(x - 6, base - 22, 12, 5, rgb(dusk ? 0xffc775 : 0x8eab88));
    gfx.rect(x + 4, base - 11, 3, 3, gold);
    gfx.rect(x - 18, base, 36, 5, rgb(0xb69a78));
    gfx.rect(x - 21, base + 5, 42, 5, rgb(0x7e7963));
}

void bells(Gfx &gfx, Point door, float age)
{
    const float x = door.x + 68;
    const float y = door.y - 63;
    gfx.rect(x - 8, y - 4, 49, 5, rgb(0x52483f));
    for (int index = 0; index < 3; ++index) {
        const float center = x + index * 15 + 1.9f * std::sin(age * 2.5f + index);
        const float length = 15 + index * 3;
        gfx.rect(center - 1, y, 2, length, rgb(0x615347));
        gfx.rect(center - 4, y + length - 6, 8, 7, gold);
        gfx.rect(center - 5, y + length, 10, 3, rgb(0xa26842));
        gfx.rect(center - 1, y + length + 3, 2, 4, cream);
    }
}

void pinwheel(Gfx &gfx, Point door, float age)
{
    const float x = door.x + 66;
    const float y = door.y - 53;
    gfx.rect(x - 1, y, 3, 34, rgb(0x694a3d));
    for (int blade = 0; blade < 4; ++blade) {
        const float angle = age * 2.1f + blade * 1.570796f;
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);
        polygon(gfx, {{x, y}, {x + 16 * dx, y + 16 * dy}, {x - 10 * dy, y + 10 * dx}},
            rgb(blade % 2 == 0 ? 0xc74439 : 0xf2765a), 2);
    }
    gfx.rect(x - 2, y - 2, 5, 5, cream);
}

void umbrellas(Gfx &gfx, Point door)
{
    for (int index = 0; index < 2; ++index) {
        const float x = door.x + 58 + index * 28;
        const float y = door.y - 51 + index * 5;
        gfx.rect(x - 1, y + 9, 2, 14, rgb(0x344d55));
        gfx.rect(x - 5, y + 21, 6, 3, rgb(0x344d55));
        polygon(gfx, {{x - 16, y + 11}, {x - 11, y + 3}, {x, y - 2},
            {x + 11, y + 3}, {x + 16, y + 11}}, rgb(0x2b6d8f), 2);
        polygon(gfx, {{x - 7, y + 10}, {x, y - 2}, {x + 8, y + 10}}, rgb(0x6ab7c4), 2);
        gfx.rect(x - 16, y + 10, 32, 2, rgb(0x3d81a2));
    }
}

void envelope_icon(Gfx &gfx, float x, float y, float scale, Color border, Color fill)
{
    gfx.rect(x, y, 24 * scale, 16 * scale, border);
    gfx.rect(x + 2 * scale, y + 2 * scale, 20 * scale, 12 * scale, fill);
    gfx.rect_rotated(x + 7 * scale, y + 5 * scale, 12 * scale, 1.6f * scale, 0.50f, border);
    gfx.rect_rotated(x + 17 * scale, y + 5 * scale, 12 * scale, 1.6f * scale, -0.50f, border);
    gfx.rect(x + 10 * scale, y + 7 * scale, 4 * scale, 3 * scale, border);
}

void postbox(Gfx &gfx, float x, float y)
{
    gfx.rect(x + 9, y + 17, 4, 19, rgb(0x785b49));
    gfx.rect(x - 1, y + 2, 25, 20, rgb(0x733e35));
    gfx.rect(x, y, 22, 19, rgb(0xc45a47));
    gfx.rect(x + 4, y + 5, 14, 3, rgb(0x5e4739));
    gfx.rect(x + 7, y + 11, 8, 4, cream);
}

void sign(Gfx &gfx, float x, float y, std::string_view label, bool left)
{
    gfx.rect(x + 31, y + 6, 5, 27, rgb(0x705542));
    const float tip = left ? x - 7 : x + 75;
    const float inside = left ? x + 2 : x + 66;
    polygon(gfx, {{tip, y + 10}, {inside, y}, {inside, y + 20}}, rgb(0x6f5140), 2);
    gfx.rect(x, y, 68, 21, rgb(0x6f5140));
    gfx.rect(x + 3, y + 2, 62, 16, rgb(0xc59e72));
    gfx.text_centered(x + 34, y + 2, 0.72f, ink, label);
}

void carrier(Gfx &gfx, Point player, float stride, bool left)
{
    const float x = std::round(player.x);
    const float y = std::round(player.y);
    const int phase = static_cast<int>(stride / 12);
    const float bob = (phase == 1 || phase == 3) ? -2.0f : 0.0f;
    const float side = left ? -1.0f : 1.0f;
    gfx.rect(x - 12, y - 3, 24, 5, rgb(0x3a4839, 0.28f));
    gfx.rect(x - 6 - (phase == 1 ? 2 : 0), y - 8, 5, 8, ink);
    gfx.rect(x + 2 + (phase == 3 ? 2 : 0), y - 8, 5, 8, ink);
    gfx.rect(x - 9, y - 21 + bob, 18, 15, rgb(0x465b51));
    gfx.rect(x - 7, y - 21 + bob, 14, 12, rgb(0x356f69));
    gfx.rect(x - 4, y - 14 + bob, 8, 3, rgb(0x87a38a));
    gfx.rect(x - 6, y - 31 + bob, 12, 12, rgb(0xf3c58c));
    gfx.rect(x + side * 3 - 1, y - 28 + bob, 2, 3, ink);
    gfx.rect(x - 9, y - 35 + bob, 16, 7, rgb(0xb85341));
    gfx.rect(x - 10 + side * 2, y - 30 + bob, 20, 3, rgb(0x7f3a37));
    gfx.rect(x - 6, y - 35 + bob, 11, 2, rgb(0xe4875f));
    gfx.rect_rotated(x, y - 16 + bob, 17, 2, 0.77f * side, rgb(0xb98255));
    gfx.rect(x + side * 7 - 4, y - 17 + bob, 9, 9, rgb(0xa76a49));
    gfx.rect(x + side * 7 - 3, y - 17 + bob, 7, 3, gold);
}

void flowers(Gfx &gfx, float x, float y, Color bloom, bool dusk)
{
    const Color leaf = rgb(dusk ? 0x536c58 : 0x65804f);
    for (int stem = 0; stem < 4; ++stem) {
        const float offset = (stem * 7) % 23;
        const float rise = 5 + (stem * 7) % 5;
        const float ground = y - (stem * 5) % 9;
        gfx.rect(x + offset, ground - rise, 2, rise, leaf);
        gfx.rect(x + offset - 2, ground - 3, 4, 2, leaf);
        gfx.rect(x + offset - 1, ground - rise - 1, 4, 3, bloom);
    }
}

void village(Gfx &gfx, const Game &game, Area area)
{
    const bool dusk = game.progress.finished;
    hills(gfx, area, game.age, dusk);
    trail(gfx, area, dusk);
    const float offset = 12 * (std::to_underlying(area) - 1);
    for (const auto tree : {Point{31, 274}, Point{86, 237}, Point{258, 247},
                            Point{390, 246}, Point{565, 248}, Point{626, 269}}) {
        cedar(gfx, tree.x + offset, tree.y, 57 + std::fmod(tree.x, 27.0f), dusk);
    }
    if (area == Area::West) {
        const auto first = addresses[0].door;
        const auto second = addresses[1].door;
        house(gfx, first, 57, 41, rgb(0xe6cba2), rgb(0x926356), dusk);
        bells(gfx, first, game.age);
        house(gfx, second, 67, 35, rgb(0xd3b997), rgb(0x95644f), dusk);
        pinwheel(gfx, second, game.age);
        sign(gfx, 550, 283, "邮局", false);
    } else if (area == Area::East) {
        river(gfx, game.age, dusk);
        const auto near = addresses[2].door;
        const auto far = addresses[3].door;
        house(gfx, near, 55, 38, rgb(0xdec8a0), rgb(0x5f7d74), dusk);
        umbrellas(gfx, near);
        house(gfx, far, 55, 47, rgb(0xe3c7a3), rgb(0x905d50), dusk);
        gfx.rect(far.x - 85, far.y - 70, 5, 50, rgb(0x715347));
        gfx.rect(far.x - 86, far.y - 69, 26, 4, rgb(0x715347));
        lantern(gfx, far.x - 67, far.y - 66, dusk);
        sign(gfx, 18, 282, "邮局", true);
    } else {
        cedar(gfx, 134, 265, 98, dusk);
        cedar(gfx, 505, 275, 111, dusk);
        house(gfx, office, 94, 46, rgb(0xf0d4a5), rgb(0xae5b47), dusk);
        gfx.rect(office.x - 45, office.y - 83, 90, 24, rgb(0x693f38));
        gfx.rect(office.x - 43, office.y - 81, 86, 20, rgb(0xe9c588));
        gfx.text_centered(office.x, office.y - 80, 0.84f, ink, "山间邮局");
        postbox(gfx, office.x - 119, office.y - 36);
        postbox(gfx, office.x + 103, office.y - 36);
        if (dusk) {
            lantern(gfx, office.x + 49, office.y - 56, true);
        }
        sign(gfx, 18, 281, "风铃坡", true);
        sign(gfx, 552, 281, "溪桥", false);
    }

    flowers(gfx, 110 + offset, 366, rgb(dusk ? 0xd3b489 : 0xf2d289), dusk);
    flowers(gfx, 216 - offset, 393, rgb(dusk ? 0xbc967e : 0xe4ae8d), dusk);
    flowers(gfx, 477 + offset, 378, rgb(dusk ? 0xbe9f87 : 0xf2d289), dusk);
    flowers(gfx, 565 - offset, 413, rgb(dusk ? 0xc0a183 : 0xe4ae8d), dusk);
    for (int index = 0; index < 14; ++index) {
        const float x = 20 + index * 46;
        if (area == Area::East && x >= 255 && x <= 387) {
            continue;
        }
        const float y = 390 + (index * 17) % 31;
        gfx.rect(x, y, 7, 3, rgb(dusk ? 0x506759 : 0x71865b));
        gfx.rect(x + 2, y - 4, 2, 5, rgb(dusk ? 0x73826b : 0x627b55));
        if (index % 3 == 0) {
            gfx.rect(x + 1, y - 6, 4, 3, rgb(index % 2 == 0 ? 0xeac080 : 0xd48676));
        }
    }

    if (game.view != View::Title && game.view != View::Ending && area == game.area) {
        carrier(gfx, game.player, game.stride, game.facing_left);
    }
}

void panel(Gfx &gfx, float x, float y, float w, float h)
{
    gfx.rect(x + 5, y + 6, w, h, rgb(0x1b302c, 0.40f));
    gfx.rect(x, y, w, h, rgb(0x8e6c52));
    gfx.rect(x + 2, y + 2, w - 4, h - 4, paper);
    gfx.rect(x + 9, y + 9, w - 18, h - 18, cream);
    gfx.rect(x + 9, y + 9, w - 18, 1, line);
    gfx.rect(x + 9, y + h - 10, w - 18, 1, line);
}

void button(Gfx &gfx, float x, float y, std::string_view key, std::string_view label, bool light)
{
    const float w = key.size() > 1 ? 56 : 23;
    gfx.rect(x, y + 1, w, 23, light ? ink : paper);
    gfx.text_centered(x + w * 0.5f, y + 2, 0.75f, light ? cream : ink, key);
    gfx.text(x + w + 7, y, 0.90f, light ? ink : cream, label);
}

void dim(Gfx &gfx)
{
    gfx.rect(0, 0, width, height, rgb(0x23332f, 0.49f));
}

void title(Gfx &gfx, const Game &game)
{
    panel(gfx, 83, 17, 474, 142);
    gfx.text_centered(320, 27, 2.13f, ink, "山间邮局");
    gfx.rect(134, 89, 137, 1, line);
    gfx.rect(368, 89, 137, 1, line);
    envelope_icon(gfx, 308, 82, 1, rust, cream);
    gfx.text_centered(320, 110, 0.96f, ink, "带着四封信，走一趟熟悉的山路。");
    const auto action = game.progress.finished ? "回村散步" :
        (game.progress.delivered ? "继续送信" : "出发送信");
    gfx.rect(0, 381, width, 99, rgb(0x2a3b34, 0.94f));
    gfx.rect(0, 381, width, 2, line);
    button(gfx, 265, 395, "A", action, false);
    gfx.text_centered(320, 438, 0.79f, cream, "方向键或摇杆移动    B 退出");
}

std::string_view notice_text(Notice notice)
{
    switch (notice) {
    case Notice::WrongDoor: return "这封信该送去别处。按 B 查看线索。";
    case Notice::Delivered: return "这家的信已经送到了。";
    case Notice::CheckBag: return "到门口按 A 递信。按 B 可以翻信封。";
    case Notice::Office: return "送完四封信，再回来点亮邮局的灯。";
    case Notice::None: return {};
    }
    return {};
}

void hud(Gfx &gfx, const Game &game)
{
    gfx.rect(0, 0, width, 45, ink);
    gfx.rect(0, 45, width, 2, line);
    gfx.text(20, 9, 1.03f, cream, area_name(game.area));
    std::string_view task = "灯已点亮";
    if (!game.progress.finished) {
        task = game.progress.ready() ? "回邮局点灯" : addresses[game.active].clue;
    }
    gfx.text_centered(320, 11, 0.95f, cream, task);
    for (int index = 0; index < static_cast<int>(addresses.size()); ++index) {
        const auto fill = game.progress.has(index) ? gold : ink;
        envelope_icon(gfx, 499 + index * 30, 15, 0.82f, line, fill);
    }
    gfx.rect(0, 433, width, 47, ink);
    gfx.rect(0, 431, width, 2, line);
    if (const auto door = nearby_door(game)) {
        const bool at_office = *door == static_cast<int>(addresses.size());
        const auto action = at_office && game.progress.ready() ?
            (game.progress.finished ? "看河灯" : "点灯") : "敲门";
        button(gfx, 19, 445, "A", action, false);
    }
    button(gfx, 255, 445, "B", "邮包", false);
    button(gfx, 460, 445, "START", "暂停", false);

    if (game.notice_time > 0) {
        gfx.rect(101, 370, 438, 40, rgb(0x283b37, 0.94f));
        gfx.text_centered(320, 378, 0.89f, cream, notice_text(game.notice));
    }
}

void letter(Gfx &gfx, const Game &game)
{
    const bool just_delivered = game.view == View::Reply;
    const auto index = just_delivered ? game.progress.last : game.page;
    const auto &address = addresses[index];
    const bool delivered = game.progress.has(index);
    panel(gfx, 54, 70, 532, 334);
    gfx.rect(72, 88, 496, 57, rgb(0xe9d2a8));
    gfx.text(91, 96, 1.37f, ink, delivered ? "回信" : "信封");
    gfx.text(91, 153, 1.09f, rust, delivered ? address.resident : area_name(address.area));
    envelope_icon(gfx, 513, 102, 1.35f, rust, pale);
    gfx.rect(90, 190, 459, 1, line);

    if (delivered) {
        for (int row = 0; row < 3; ++row) {
            gfx.text(91, 206 + 35 * row, 1.04f, ink, address.reply[row]);
        }
    } else {
        for (int row = 0; row < 2; ++row) {
            gfx.text(91, 208 + 36 * row, 1.09f, ink, address.envelope[row]);
        }
        gfx.text(91, 303, 0.83f, rust, game.active == index ? "正在投递" : "等待投递");
    }
    gfx.rect(90, 340, 459, 1, line);
    if (just_delivered) {
        button(gfx, 91, 358, "A", "继续走", true);
        gfx.text_right(550, 360, 0.88f, rust, game.progress.ready() ? "四封信送齐了，回邮局点灯。" : "已收下回信");
    } else {
        button(gfx, 91, 358, "A", delivered ? "合上" : "拿这封信", true);
        button(gfx, 455, 358, "B", "返回", true);
        gfx.text_centered(320, 355, 0.82f, ink, "<  左右翻页  >");
        for (int dot = 0; dot < static_cast<int>(addresses.size()); ++dot) {
            gfx.rect(302 + dot * 10, 381, 5, 3, dot == index ? rust : line);
        }
    }
}

void pause_menu(Gfx &gfx, const Game &game)
{
    const bool restart = game.view == View::Restart;
    const std::array<std::string_view, 4> pause_options{"继续散步", "回标题", "退出游戏", "重新送信"};
    const std::array<std::string_view, 2> restart_options{"取消", "重新开始"};
    const auto entries = restart ? std::span<const std::string_view>{restart_options} :
        std::span<const std::string_view>{pause_options}.first(game.progress.finished ? 4 : 3);
    panel(gfx, 133, 91, 374, 302);
    gfx.text_centered(320, 115, 1.52f, ink, restart ? "重新送信？" : "歇一会儿");
    if (restart) {
        gfx.text_centered(320, 165, 0.92f, ink, "本次回信和点灯记录会清空。");
    }
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const float y = (restart ? 207 : 168) + index * 42;
        const bool selected = static_cast<int>(index) == game.choice;
        gfx.rect(173, y, 294, 34, selected ? ink : paper);
        gfx.text_centered(320, y + 4, 0.98f, selected ? cream : ink, entries[index]);
    }
    button(gfx, 193, 351, "A", "确定", true);
    button(gfx, 362, 351, "B", "返回", true);
}

void ending(Gfx &gfx)
{
    panel(gfx, 66, 40, 508, 137);
    gfx.text_centered(320, 52, 1.61f, ink, "第一盏灯");
    gfx.text_centered(320, 102, 1.00f, ink, "邮局亮了，桥下漂来四盏纸灯。");
    gfx.text_centered(320, 134, 1.00f, rust, "最前面的那一盏，是留给你的。");
    gfx.rect(0, 436, width, 44, ink);
    gfx.rect(0, 434, width, 2, line);
    button(gfx, 140, 446, "A", "回村散步", false);
    button(gfx, 388, 446, "B", "重读回信", false);
}

} // namespace

void render(const Game &game, Gfx &gfx)
{
    gfx.begin();
    const bool ending_backdrop = game.view == View::Ending ||
        (game.view == View::Satchel && game.bag_return == View::Ending);
    const Area area = ending_backdrop ? Area::East : game.view == View::Title ? Area::Office : game.area;
    village(gfx, game, area);
    switch (game.view) {
    case View::Title: title(gfx, game); break;
    case View::Walk: hud(gfx, game); break;
    case View::Satchel:
    case View::Reply:
        dim(gfx);
        letter(gfx, game);
        break;
    case View::Pause:
    case View::Restart:
        dim(gfx);
        pause_menu(gfx, game);
        break;
    case View::Ending: ending(gfx); break;
    }
    if (game.save_failed) {
        gfx.rect(169, 4, 302, 32, rust);
        gfx.text_centered(320, 9, 0.90f, pale, "存档未写入，正在重试");
    }
    gfx.end();
}

} // namespace post
