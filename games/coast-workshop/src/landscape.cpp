#include "landscape.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace workshop {
namespace {

using r36s::Gfx;

constexpr auto dark = color(0x343f39);
constexpr auto cream = color(0xf3dca5);
constexpr auto light = color(0xffe4a7);
constexpr auto earth = color(0x9d855e);
constexpr auto road = color(0xc8b788);
constexpr auto white = color(0xf0e6c4);

struct Paint {
    Gfx &gfx;
    Point offset;

    void rect(float x, float y, float w, float h, r36s::Color fill) const
    {
        x -= offset.x;
        y -= offset.y;
        if (x + w > 0 && y + h > 0 && x < width && y < height) {
            gfx.rect(x, y, w, h, fill);
        }
    }

    bool visible(float x, float y, float margin = 75) const
    {
        return x > offset.x - margin && x < offset.x + width + margin &&
            y > offset.y - margin && y < offset.y + height + margin;
    }
};

unsigned hash(unsigned value)
{
    value = (value ^ (value >> 16)) * 0x7feb352du;
    value = (value ^ (value >> 15)) * 0x846ca68bu;
    return value ^ (value >> 16);
}

void tree(const Paint &paint, float x, float y, float size, const District &district)
{
    paint.rect(x - size * .42f, y - 2, size * .96f, 6, color(0x344c45, .18f));
    if (district.terrain == Terrain::Woods || district.terrain == Terrain::Rock) {
        paint.rect(x - 3, y - 12, 7, 15, color(0x786343));
        for (int level = 0; level < 3; ++level) {
            const auto stem = size * (0.31f + level * 0.10f);
            const auto top = y - size * (1.35f - level * .26f);
            paint.rect(x - stem * .36f, top, stem * .72f, 6, color(district.foliage));
            paint.rect(x - stem * .70f, top + 6, stem * 1.4f, 6, color(district.foliage));
            paint.rect(x - stem, top + 12, stem * 2, 9, color(district.foliage));
            paint.rect(x - stem * .54f, top + 8, stem * .54f, 10, color(district.shade));
        }
        return;
    }
    paint.rect(x - 3, y - size * .56f, 6, size * .56f, color(0x705a44));
    paint.rect(x - size * .32f, y - size, size * .72f, size * .60f, color(district.foliage));
    paint.rect(x - size * .47f, y - size * .80f, size * .96f, size * .40f, color(district.foliage));
    paint.rect(x - size * .33f, y - size * .86f, size * .53f, size * .25f, color(district.shade));
    if (district.terrain == Terrain::Field) {
        paint.rect(x - size * .26f, y - size * .70f, 4, 4, color(0xd38942));
        paint.rect(x + size * .23f, y - size * .54f, 4, 4, color(0xd68649));
    }
}

void house(const Paint &paint, float x, float y, float w, std::uint32_t roof, bool alive, int design)
{
    const auto wall = design % 2 ? color(0xe1c895) : color(0xe8d7ae);
    paint.rect(x - w * .5f + 3, y - 1, w + 12, 7, color(0x354238, .24f));
    paint.rect(x - w * .5f, y - 28, w, 29, wall);
    paint.rect(x - w * .5f, y - 2, w, 4, color(0x90795a));
    paint.rect(x - w * .5f - 4, y - 51, w + 8, 26, color(roof));
    paint.rect(x - w * .5f + 3, y - 55, w - 6, 5, color(roof));
    paint.rect(x - w * .5f - 5, y - 29, w + 10, 5, color(0x493b3b, .52f));
    for (int i = 0; i < 4; ++i) {
        paint.rect(x - w * .5f, y - 49 + i * 5, w, 2, color(0xffe3b3, .13f));
    }
    paint.rect(x - 6, y - 18, 12, 18, color(0x665443));
    paint.rect(x + 2, y - 10, 2, 2, light);
    for (float dx : {-w * .32f, w * .19f}) {
        paint.rect(x + dx, y - 18, w * .13f, 10, dark);
        paint.rect(x + dx + 2, y - 16, w * .13f - 3, 6, alive ? light : color(0x74867b));
    }
    if (design % 3 == 1) {
        paint.rect(x + w * .25f, y - 63, 7, 17, color(0x9a7a62));
        paint.rect(x + w * .25f - 1, y - 64, 9, 3, color(0xd0ac85));
    }
}

void ground(const Paint &paint, int district, float age)
{
    const auto &area = world[district];
    paint.gfx.clear(color(area.grass));
    const int first_x = static_cast<int>(paint.offset.x) / 22;
    const int first_y = static_cast<int>(paint.offset.y) / 22;
    for (int gy = first_y; gy <= first_y + height / 22 + 1; ++gy) {
        for (int gx = first_x; gx <= first_x + width / 22 + 1; ++gx) {
            const auto seed = hash(gy * 157 + gx + 541 * district);
            const float x = gx * 22 + static_cast<int>(seed % 18);
            const float y = gy * 22 + static_cast<int>((seed >> 8) % 18);
            if (on_road(district, {x, y})) {
                continue;
            }
            if (seed % 5) {
                paint.rect(x, y, 4 + seed % 12, 2, color(area.shade, .34f));
            }
            if (seed % 11 == 0) {
                paint.rect(x + 3, y - 4, 2, 4, color(area.foliage, .64f));
                paint.rect(x + 1, y - 4, 5, 2, color(seed % 2 ? 0xf4d4a1 : 0xd39472, .86f));
            }
        }
    }

    for (std::size_t index = 0; index < area.obstacles.size(); ++index) {
        const auto [x, y, w, h] = area.obstacles[index];
        const bool water = area.terrain == Terrain::Water ||
            (area.terrain == Terrain::Buildings && index == 2) || (district == 0 && index == 2);
        if (water) {
            paint.rect(x - 7, y - 7, w + 14, h + 14, color(0xc1b587));
            paint.rect(x, y, w, h, color(area.water));
            paint.rect(x + 7, y + 7, w - 14, h - 14, color(0x2f6579, .20f));
            paint.rect(x + 2, y + h - 5, w - 4, 3, color(0xafc4a0, .54f));
            paint.rect(x + 2, y + 2, 3, h - 4, color(0xafc4a0, .52f));
            for (int i = 0; i < 38; ++i) {
                const unsigned p = hash(i + index * 97 + district * 11);
                const float px = x + 12 + p % (w - 44);
                const float py = y + 11 + (p >> 11) % (h - 23);
                const float wave = std::sin(age * 1.3f + i);
                paint.rect(px + wave * 3, py, 9 + p % 22, 2, color(0xbacfc4, .22f + wave * .11f));
                if (i % 6 == 0) {
                    paint.rect(px + 5, py + 4, 7, 2, color(0xbacfc4, .27f));
                }
            }
            continue;
        }
        paint.rect(x - 3, y - 3, w + 6, h + 6, color(area.shade, .65f));
        if (area.terrain == Terrain::Rock) {
            paint.rect(x + 5, y + 5, w - 10, h - 10, color(0x98917b));
            paint.rect(x + 5, y + h - 26, w - 10, 21, color(0x716d59));
            for (int i = 0; i < 23; ++i) {
                const auto seed = hash(i + index * 73);
                const float rx = x + 8 + seed % (w - 47);
                const float ry = y + 12 + (seed >> 12) % (h - 47);
                paint.rect(rx, ry, 14 + seed % 25, 7, color(0xbcb093, .63f));
                paint.rect(rx + 3, ry + 7, 15 + seed % 11, 4, color(0x6a6d5d, .54f));
            }
        }
        if (area.terrain == Terrain::Buildings) {
            paint.rect(x + 3, y + 3, w - 6, h - 6, color(0x828e7f));
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 3; ++col) {
                    const int variant = row * 3 + col;
                    const auto roof = variant % 3 ? area.roof : 0xac6751;
                    house(paint, x + 44 + col * 94, y + 71 + row * 79, 68, roof, true, variant);
                }
            }
            continue;
        }
        const bool orchard = area.terrain == Terrain::Field;
        for (int ty = y + 31; ty < y + h - 8; ty += orchard ? 44 : 30) {
            for (int tx = x + 23; tx < x + w - 13; tx += orchard ? 39 : 28) {
                const auto seed = hash(tx + ty * 19);
                if (paint.visible(tx, ty) && (orchard || seed % 7 != 0)) {
                    tree(paint, tx + (orchard ? 0 : static_cast<int>(seed % 7) - 3), ty,
                         orchard ? 30 : 20 + seed % 13, area);
                }
            }
        }
    }

    const auto lane = [&](Box box, int edge) {
        paint.rect(box.x, box.y, box.w, box.h, earth);
        paint.rect(box.x + edge, box.y + edge, box.w - 2 * edge, box.h - 2 * edge, road);
    };
    lane({0, 454, land_width, 52}, 4);
    lane({614, 0, 52, land_height}, 4);
    for (const auto &box : area.lanes) {
        lane(box, 3);
    }
    paint.rect(617, 457, 46, 46, road);
    for (int i = 0; i < 110; ++i) {
        const auto seed = hash(i + district * 109);
        const float x = seed % land_width;
        const float y = (seed >> 14) % land_height;
        if (on_road(district, {x + 3, y}) && on_road(district, {x - 3, y})) {
            paint.rect(x, y, 4 + seed % 9, 2, color(0x863f2c, .16f));
        }
    }
    if (district == 2) {
        for (int x = 0; x < land_width; x += 20) {
            paint.rect(x, 400, 5, 21, color(0x6e604c));
        }
        paint.rect(0, 403, land_width, 3, color(0xc1b79d));
        paint.rect(0, 415, land_width, 3, color(0xc1b79d));
        paint.rect(612, 400, 55, 21, color(0xcebc90));
        paint.rect(612, 403, 55, 2, color(0x5c5d54));
        paint.rect(612, 415, 55, 2, color(0x5c5d54));
    }
}

void gates(const Paint &paint, const Game &game)
{
    const int district = game.progress.district;
    for (const auto &link : links) {
        const int side = direction_from(link, district);
        if (side < 0) {
            continue;
        }
        const auto [x, y] = crossing(static_cast<Dir>(side), 11);
        const bool vertical = side % 2 == 0;
        const bool open = link.repair == no_job || has(game.progress.repaired, link.repair);
        if (open && (link.repair == 0 || link.repair == 6 || link.repair == 18 || link.repair == 24)) {
            const float xx = vertical ? x - 20 : x - 34;
            const float yy = vertical ? y - 31 : y - 15;
            paint.rect(xx, yy, vertical ? 41 : 68, vertical ? 62 : 31, color(0x74644f));
            for (int i = 0; i < (vertical ? 8 : 13); ++i) {
                paint.rect(xx + i * 5, yy + 3, 4, vertical ? 56 : 25, color(0xc19a69));
            }
        }
        for (const int offset : {-32, 30}) {
            paint.rect(x + (vertical ? -3 : offset), y + (vertical ? offset : -3), 7, 8, dark);
            paint.rect(x + (vertical ? -2 : offset + 1), y + (vertical ? offset + 1 : -2),
                       5, 4, color(open ? 0xdbd08b : 0xd56e52));
        }
        if (!open) {
            paint.rect(x - (vertical ? 3 : 31), y - (vertical ? 31 : 3), vertical ? 6 : 62, vertical ? 62 : 6, dark);
            for (int i = -26; i < 30; i += 12) {
                paint.rect(x + (vertical ? -2 : i), y + (vertical ? i : -2),
                           vertical ? 4 : 7, vertical ? 7 : 4, color(0xe2a461));
            }
        }
    }
}

void pin(const Paint &paint, float x, float y, std::uint32_t fill)
{
    paint.rect(x - 2, y + 5, 4, 5, color(0x31403a));
    paint.rect(x - 7, y - 8, 14, 15, color(0x31403a));
    paint.rect(x - 5, y - 7, 10, 11, color(fill));
    paint.rect(x - 1, y - 5, 2, 6, color(0x31403a));
}

void facility(const Paint &paint, const Game &game, int index)
{
    const auto &job = jobs[index];
    const auto [x, at_y] = job.at;
    const float y = at_y - 15;
    const auto &area = world[game.progress.district];
    const bool done = has(game.progress.repaired, index);
    const auto status = done ? light : color(0xd68963);
    paint.rect(x - 37, y - 20, 75, 32, color(0xc4ae7e));
    switch (job.landmark) {
    case Landmark::Shop:
        house(paint, x, y - 5, 62 + index % 3 * 5, index % 4 == 1 ? 0x537a75 : area.roof, done, index);
        break;
    case Landmark::Bridge:
        paint.rect(x - 35, y - 33, 70, 24, color(area.water));
        for (int i = 0; i < 10; ++i) {
            paint.rect(x - 32 + i * 7, y - 27 - (done ? 0 : i * 2), 6, 16, color(0xcc9f69));
        }
        paint.rect(x - 35, y - 27, 4, 20, dark);
        paint.rect(x + 32, y - 27, 4, 20, dark);
        break;
    case Landmark::Ferry: {
        paint.rect(x - 57, y - 53, 118, 43, color(area.water));
        paint.rect(x - 53, y - 48, 109, 3, color(0x8cb0ad));
        paint.rect(x + 12, y - 45, 26, 36, color(0xaa815b));
        for (int i = 0; i < 7; ++i) {
            paint.rect(x + 12, y - 43 + i * 5, 26, 2, color(0xd8ac71));
        }
        const float bob = done ? std::sin(game.age * 1.2f) * 4 : 0;
        paint.rect(x - 46 + bob, y - 37, 57, 15, dark);
        paint.rect(x - 42 + bob, y - 39, 48, 12, color(0xbf6a51));
        paint.rect(x - 33 + bob, y - 44, 25, 9, white);
        paint.rect(x - 26 + bob, y - 49, 4, 7, dark);
        break;
    }
    case Landmark::Signal:
        house(paint, x - 12, y - 5, 43, area.roof, done, index);
        paint.rect(x + 25, y - 62, 4, 48, dark);
        paint.rect(x + 17, y - 58, 20, 7, color(0xe2d5a8));
        paint.rect(x + 20, y - 45, 15, 8, dark);
        paint.rect(x + 23, y - 43, 9, 4, status);
        break;
    case Landmark::Station:
        house(paint, x, y - 4, 85, 0x96724f, done, index);
        paint.rect(x - 48, y - 17, 97, 5, dark);
        paint.rect(x - 46, y - 11, 91, 3, white);
        break;
    case Landmark::Lift:
        paint.rect(x - 42, y - 51, 84, 44, color(0x787c70));
        paint.rect(x - 30, y - 45, 60, 39, dark);
        paint.rect(x - 25, y - 43, 50, done ? 8 : 34, color(0x938267));
        paint.rect(x - 32, y - 51, 64, 4, color(0xc6a77a));
        paint.rect(x - 41, y - 23, 5, 7, status);
        paint.rect(x + 36, y - 23, 5, 7, status);
        break;
    case Landmark::Mill: {
        house(paint, x - 11, y - 5, 52, area.roof, done, index);
        const float spin = done ? game.age * 1.8f : 0.22f;
        for (int i = 0; i < 8; ++i) {
            const float angle = spin + i * 0.7854f;
            const float px = x + 25 + std::cos(angle) * 14;
            const float py = y - 28 + std::sin(angle) * 14;
            paint.rect(px - 4, py - 4, 8, 8, color(0x7c644c));
            paint.rect(x + 25 + std::cos(angle) * 8 - 2, y - 30 + std::sin(angle) * 8, 5, 5, color(0xbca070));
        }
        paint.rect(x + 22, y - 31, 7, 7, status);
        break;
    }
    case Landmark::Beacon: {
        if (done) {
            const float beam = std::sin(game.age * .85f) * 80;
            paint.gfx.rect_rotated(x + beam - paint.offset.x, y - 87 - paint.offset.y, 166, 18,
                                   std::atan2(beam, 120.0f) + .1f, color(0xffedaf, .28f));
        }
        paint.rect(x - 24, y - 12, 48, 7, color(0x777a68));
        paint.rect(x - 17, y - 79, 34, 68, white);
        paint.rect(x + 6, y - 79, 11, 68, color(0xd4bc91));
        paint.rect(x - 17, y - 38, 34, 13, color(0xb25949));
        paint.rect(x - 23, y - 92, 46, 14, dark);
        paint.rect(x - 17, y - 90, 34, 9, done ? light : color(0x8b9a8a));
        paint.rect(x - 21, y - 98, 42, 7, color(0xa85347));
        paint.rect(x - 13, y - 104, 26, 6, color(0xbb6b52));
        paint.rect(x - 5, y - 108, 10, 4, color(0xbb6b52));
        paint.rect(x - 5, y - 25, 10, 14, dark);
        break;
    }
    }
    const float person = x + (job.landmark == Landmark::Signal ? -41 : 43);
    paint.rect(person - 7, y + 6, 15, 3, color(0x3f4b3a, .23f));
    paint.rect(person - 4, y - 1, 8, 9, dark);
    paint.rect(person - 5, y - 6, 10, 10, done ? color(0x69817d) : color(area.roof));
    paint.rect(person - 4, y - 13, 8, 7, color(0xe3ae7e));
    paint.rect(person - 6, y - 15, 12, 4, index % 2 ? cream : dark);
    if (!done) {
        pin(paint, x, y - (job.landmark == Landmark::Beacon ? 119 : 66),
            target_job(game) == index ? 0xffd481 : 0xd8b282);
    } else {
        paint.rect(person + 8, y - 13, 4, 4, light);
    }
}

void objects(const Paint &paint, const Game &game)
{
    const auto &progress = game.progress;
    const auto district = progress.district;
    const int first_find = district * finds_per_district;
    for (int local = 0; local < finds_per_district; ++local) {
        const int index = first_find + local;
        const auto [x, y] = postcards[index].at;
        paint.rect(x - 14, y - 10, 29, 18, color(0xcaaf7f));
        paint.rect(x - 10, y + 3, 20, 4, color(0x78735a));
        paint.rect(x - 11, y - 10, 22, 6, color(0x6c6854));
        paint.rect(x - 8, y - 9, 16, 3, color(0xceaa77));
        if (!has(progress.cards, index)) {
            const float hover = std::sin(game.age * 3.1f + index) * 3;
            paint.rect(x - 8, y - 26 + hover, 16, 11, dark);
            paint.rect(x - 7, y - 25 + hover, 14, 9, white);
            paint.rect(x - 4, y - 22 + hover, 8, 4, color(0x759789));
        }
        const auto [cx, cy] = crate_spots[local];
        paint.rect(cx - 11, cy - 12, 22, 16, color(0x785a44));
        paint.rect(cx - 9, cy - 10, 18, 11, color(has(progress.crates, index) ? 0x957452 : 0xcd9c60));
        paint.rect(cx - 1, cy - 10, 3, 11, color(0x755a47));
        if (!has(progress.crates, index)) {
            paint.rect(cx - 4, cy - 8, 9, 4, white);
        }
    }

    paint.rect(stop.x - 28, stop.y - 17, 56, 32, color(0xbba77a));
    paint.rect(stop.x - 27, stop.y - 16, 53, 29, color(0xd7c394));
    paint.rect(stop.x - 13, stop.y - 22, 5, 23, dark);
    paint.rect(stop.x + 10, stop.y - 22, 5, 23, dark);
    paint.rect(stop.x - 17, stop.y - 29, 36, 11, color(world[district].roof));
    paint.rect(stop.x - 14, stop.y - 18, 28, 5, color(0xd4bc81));
    paint.rect(stop.x + 22, stop.y - 16, 4, 21, dark);
    paint.rect(stop.x + 18, stop.y - 19, 12, 8,
               color(has(progress.stops, district) ? 0xe4df95 : 0x788d81));
}

void hill(Gfx &gfx, std::initializer_list<Point> peaks, int base, r36s::Color fill)
{
    for (auto right = peaks.begin() + 1; right != peaks.end(); ++right) {
        const auto &left = right[-1];
        for (float x = left.x; x < right->x; x += 4) {
            const float y = std::lerp(left.y, right->y, (x - left.x) / (right->x - left.x));
            gfx.rect(x, std::floor(y / 4) * 4, 4, base - std::floor(y / 4) * 4, fill);
        }
    }
}

} // namespace

Point camera(const Game &game)
{
    const auto [x, y] = game.progress.player;
    return {std::round(std::clamp(x - width * .5f, 0.0f, static_cast<float>(land_width - width))),
            std::round(std::clamp(y - height * .5f, 0.0f, static_cast<float>(land_height - height)))};
}

void van(Gfx &gfx, Point point, Dir facing, float scale)
{
    const auto [x, y] = point;
    const auto rect = [&](float px, float py, float w, float h, r36s::Color fill) {
        gfx.rect(x + px * scale, y + py * scale, w * scale, h * scale, fill);
    };
    const auto green = color(0x4e887a);
    const auto mint = color(0x88b19a);
    const auto orange = color(0xd07c56);
    rect(-24, 3, 49, 11, color(0x34463d, .31f));
    if (facing == Dir::East || facing == Dir::West) {
        const int sign = facing == Dir::East ? 1 : -1;
        const auto side = [&](float px, float py, float w, float h, r36s::Color fill) {
            rect(sign > 0 ? px : -px - w, py, w, h, fill);
        };
        side(-22, -17, 32, 25, dark);
        side(10, -12, 11, 20, dark);
        side(21, -6, 4, 13, dark);
        side(-20, -15, 29, 19, green);
        side(-19, -15, 28, 8, mint);
        side(-19, -6, 28, 5, cream);
        side(11, -10, 8, 10, color(0x558183));
        side(11, -9, 6, 3, color(0xa4c4b1));
        side(9, 0, 14, 6, orange);
        side(20, -1, 4, 4, light);
        side(-21, 0, 4, 4, color(0xc66049));
        side(-17, 3, 10, 9, dark);
        side(10, 3, 10, 9, dark);
        side(-14, 6, 4, 4, color(0xa9a389));
        side(13, 6, 4, 4, color(0xa9a389));
        side(-14, -13, 9, 5, color(0xe7cc9b));
        return;
    }
    rect(-14, -22, 28, 41, dark);
    rect(-12, -20, 24, 36, green);
    rect(-10, facing == Dir::North ? -11 : -19, 20, 20, mint);
    rect(-10, facing == Dir::North ? -18 : 4, 20, 8, color(0x426971));
    rect(-7, facing == Dir::North ? -17 : 6, 14, 2, color(0xa7c5b3));
    rect(-15, -12, 4, 8, dark);
    rect(11, -12, 4, 8, dark);
    rect(-15, 8, 4, 8, dark);
    rect(11, 8, 4, 8, dark);
    rect(-11, facing == Dir::North ? -21 : 13, 22, 4, orange);
    rect(-10, facing == Dir::North ? -21 : 14, 4, 3, light);
    rect(6, facing == Dir::North ? -21 : 14, 4, 3, light);
    rect(-5, -4, 10, 5, cream);
}

void landscape(const Game &game, Gfx &gfx)
{
    const Point origin = camera(game);
    const Paint paint{gfx, origin};
    const auto &progress = game.progress;
    ground(paint, progress.district, game.age);
    gates(paint, game);
    if (progress.district == 2 && has(progress.repaired, 13)) {
        const float x = std::fmod(game.age * 39, land_width + 180) - 95;
        for (int car = 0; car < 3; ++car) {
            const float px = x - car * 41;
            paint.rect(px, 397, 38, 19, dark);
            paint.rect(px + 2, 388, 34, 24, color(car ? 0xba945f : 0xab5948));
            paint.rect(px + 7, 393, 17, 6, white);
            paint.rect(px + 6, 414, 6, 5, dark);
            paint.rect(px + 27, 414, 6, 5, dark);
        }
    }
    objects(paint, game);
    const int first = progress.district * jobs_per_district;
    std::array<int, jobs_per_district> order{};
    for (int i = 0; i < jobs_per_district; ++i) {
        order[i] = first + i;
    }
    std::ranges::sort(order, {}, [](int index) { return jobs[index].at.y; });
    const auto [px, py] = progress.player;
    if (game.driving > .5f && game.view == View::Drive) {
        const auto seed = hash(static_cast<unsigned>(game.age * 8));
        const int tail = progress.facing == 0 ? -1 : progress.facing == 2 ? 1 : 0;
        const int tail_y = progress.facing == 1 ? -1 : progress.facing == 3 ? 1 : 0;
        for (int i = 0; i < 4; ++i) {
            const float reach = 18 + (seed >> (4 * i)) % 12 + i * 4;
            paint.rect(px + tail * reach - 3 + i * 2, py + tail_y * reach + 8 - i * 2,
                       5 - i, 3, color(0xf4d5a2, .44f - i * .08f));
        }
    }
    bool parked = false;
    const auto draw_van = [&] {
        van(gfx, {std::round(px - origin.x), std::round(py - origin.y)}, static_cast<Dir>(progress.facing));
    };
    for (const int index : order) {
        const auto at = jobs[index].at;
        if (at.y > py + 12 && !parked) {
            draw_van();
            parked = true;
        }
        if (paint.visible(at.x, at.y, 144)) {
            facility(paint, game, index);
        }
    }
    if (!parked) {
        draw_van();
    }
}

void title_landscape(Gfx &gfx, float age)
{
    gfx.clear(color(0xebc99c));
    for (int y = 0; y < 248; y += 8) {
        gfx.rect(0, y, width, 8, color(0xfbd7a7, .16f + y / 870.0f));
    }
    for (int dy = -47; dy < 47; dy += 3) {
        const float half = std::floor(std::sqrt(47.0f * 47 - dy * dy) / 3) * 3;
        gfx.rect(494 - half, 104 + dy, half * 2, 3, color(0xffeac2));
    }
    for (float px : {68.0f, 354.0f, 561.0f}) {
        const float x = px + std::sin(age * .17f + px) * 9;
        gfx.rect(x, 102 + static_cast<int>(px) % 52, 66, 5, color(0xffe9b9, .59f));
        gfx.rect(x + 15, 97 + static_cast<int>(px) % 52, 33, 5, color(0xffe9b9, .59f));
    }
    hill(gfx, {{0, 157}, {76, 127}, {140, 154}, {237, 120}, {340, 170}, {407, 140}, {520, 178}, {640, 148}},
         270, color(0xa6a78d));
    hill(gfx, {{0, 205}, {65, 193}, {144, 148}, {211, 179}, {291, 194}, {369, 222}, {498, 197}, {640, 218}},
         273, color(0x788f80));
    gfx.rect(0, 253, width, 227, color(0x558c8c));
    for (int i = 0; i < 65; ++i) {
        const auto seed = hash(i);
        const float y = 256 + seed % 154;
        const float x = (seed >> 14) % width + std::sin(age * .5f + i) * 7;
        gfx.rect(x, y, 12 + seed % 48, 2, color(0xb5c5a4, .18f + seed % 30 * .01f));
    }
    hill(gfx, {{0, 264}, {85, 247}, {169, 279}, {259, 323}, {341, 342}, {416, 354}, {513, 336}, {640, 280}},
         480, color(0x667e61));
    hill(gfx, {{0, 315}, {104, 302}, {214, 331}, {302, 370}, {445, 399}, {534, 373}, {640, 337}},
         480, color(0x78916b));
    hill(gfx, {{0, 382}, {117, 365}, {214, 390}, {311, 425}, {438, 446}, {541, 418}, {640, 371}},
         480, color(0xc1a978));
    hill(gfx, {{0, 426}, {109, 407}, {214, 429}, {317, 461}, {422, 478}, {552, 457}, {640, 413}},
         480, color(0x8b9c70));
    const Paint paint{gfx, {0, 0}};
    for (int i = 0; i < 15; ++i) {
        const auto seed = hash(i * 11 + 33);
        const float x = 411 + seed % 252;
        const float y = 344 + (seed >> 15) % 28;
        tree(paint, x, y, 18 + seed % 25, world[0]);
    }
    house(paint, 555, 319, 56, 0xa05a47, true, 2);
    paint.rect(550, 234, 18, 73, white);
    paint.rect(562, 234, 6, 73, color(0xcebd99));
    paint.rect(550, 264, 18, 10, color(0xb15d4a));
    paint.rect(546, 225, 26, 11, dark);
    paint.rect(550, 227, 18, 6, light);
    paint.rect(546, 221, 26, 5, color(0xab5d4f));
    paint.rect(551, 217, 16, 4, color(0xab5d4f));
    van(gfx, {505, 426}, Dir::East, 2.5f);
}

} // namespace workshop
