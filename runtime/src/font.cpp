#include "font.hpp"

#include <SDL.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace r36s {
namespace {

// TTC directories share tables whose offsets are relative to the entire file.
int sfnt_face_offset(std::span<const std::uint8_t> data, unsigned face_index)
{
    if (data.size() < 12 || data.size() > std::numeric_limits<int>::max()) {
        return -1;
    }
    const auto read_u32 = [&](std::size_t i) {
        return (std::uint32_t{data[i]} << 24) | (std::uint32_t{data[i + 1]} << 16) |
               (std::uint32_t{data[i + 2]} << 8) | data[i + 3];
    };
    std::size_t face = 0;
    if (read_u32(0) == 0x74746366) { // ttcf
        const auto version = read_u32(4);
        const auto faces = read_u32(8);
        if ((version != 0x00010000 && version != 0x00020000) ||
            faces > (data.size() - 12) / 4 || face_index >= faces) {
            return -1;
        }
        face = read_u32(12 + 4 * static_cast<std::size_t>(face_index));
    } else if (face_index != 0) {
        return -1;
    }
    if (face > data.size() - 12) {
        return -1;
    }
    const auto version = read_u32(face);
    if (version != 0x00010000 && version != 0x4f54544f) { // TrueType or OTTO
        return -1;
    }
    const unsigned count = (data[face + 4] << 8) | data[face + 5];
    if (count > (data.size() - face - 12) / 16) {
        return -1;
    }
    bool outlines = false;
    for (unsigned i = 0; i < count; ++i) {
        const auto record = face + 12 + i * 16;
        const auto offset = read_u32(record + 8);
        const auto size = read_u32(record + 12);
        if (offset > data.size() || size > data.size() - offset) {
            return -1;
        }
        const auto tag = read_u32(record);
        outlines |= size != 0 && (tag == 0x676c7966 || tag == 0x43464620); // glyf or CFF
    }
    return outlines ? static_cast<int>(face) : -1;
}

std::optional<int> parse_face_index(std::string_view value)
{
    if (value.empty()) {
        return std::nullopt;
    }
    int index = 0;
    const auto end = value.data() + value.size();
    const auto [position, error] = std::from_chars(value.data(), end, index);
    if (error != std::errc{} || position != end || index < 0) {
        return std::nullopt;
    }
    return index;
}

} // namespace

struct Font::Impl {
    std::unique_ptr<std::uint8_t, decltype(&SDL_free)> bytes{nullptr, SDL_free};
    stbtt_fontinfo face{};
    int ascent{};
    int descent{};
    int line_gap{};
    int fallback{};
    int x{};
    int y{1}; // Row zero contains the white pixel used for shapes.
    int row_height{};
    std::unordered_map<std::uint64_t, FontGlyph> glyphs;
    std::vector<std::uint8_t> coverage;
    std::vector<std::uint8_t> rgba;

    int index(std::uint32_t cp) const;
    int advance(int glyph, float scale) const;
    const FontGlyph &get(int glyph, int pixels, float scale, const Upload &upload);
};

int Font::Impl::index(std::uint32_t cp) const
{
    const int glyph = stbtt_FindGlyphIndex(&face, static_cast<int>(cp));
    return glyph ? glyph : fallback;
}

int Font::Impl::advance(int glyph, float scale) const
{
    int units = 0;
    stbtt_GetGlyphHMetrics(&face, glyph, &units, nullptr);
    return static_cast<int>(std::lround(units * scale));
}

const FontGlyph &Font::Impl::get(int glyph, int pixels, float scale, const Upload &upload)
{
    const auto key = (std::uint64_t{static_cast<unsigned>(pixels)} << 32) | static_cast<unsigned>(glyph);
    if (const auto found = glyphs.find(key); found != glyphs.end()) {
        return found->second;
    }
    FontGlyph tile{};
    tile.advance = advance(glyph, scale);
    int left, top, right, bottom;
    stbtt_GetGlyphBitmapBox(&face, glyph, scale, scale, &left, &top, &right, &bottom);
    const int width = right - left;
    const int height = bottom - top;
    if (width <= 0 || height <= 0 || width + 2 > atlas_size || height + 2 >= atlas_size) {
        return glyphs.emplace(key, tile).first->second;
    }
    tile.w = width + 2;
    tile.h = height + 2;
    tile.bearing_x = left - 1;
    tile.bearing_y = top - 1;

    if (x + tile.w > atlas_size) {
        x = 0;
        y += row_height;
        row_height = 0;
    }
    const bool reset = y + tile.h > atlas_size;
    if (reset) {
        glyphs.clear();
        x = 0;
        y = 1;
        row_height = 0;
    }
    tile.x = x;
    tile.y = y;
    x += tile.w;
    row_height = std::max(row_height, tile.h);

    coverage.assign(static_cast<std::size_t>(tile.w) * tile.h, 0);
    stbtt_MakeGlyphBitmap(&face, coverage.data() + tile.w + 1, width, height, tile.w, scale, scale, glyph);
    rgba.assign(coverage.size() * 4, 255);
    for (std::size_t i = 0; i < coverage.size(); ++i) {
        rgba[i * 4 + 3] = coverage[i];
    }
    upload(tile, rgba, reset);
    return glyphs.emplace(key, tile).first->second;
}

Font::Font() = default;
Font::~Font() = default;

bool Font::open(const char *path)
{
    if (!path || !*path) {
        path = SDL_getenv("R36S_FONT_PATH");
    }
    if (path && *path) {
        const char *value = SDL_getenv("R36S_FONT_INDEX");
        const auto face = parse_face_index(value && *value ? value : "0");
        if (!face) {
            SDL_SetError("R36S_FONT_INDEX must be a nonnegative font face index");
            return false;
        }
        return open_face(path, *face);
    }

    // Read the index first so the rest of the output is the complete file path.
    auto *match = popen("fc-match --format '%{index}\\n%{file}' "
                        "'sans-serif:lang=zh-cn:scalable=true:charset=41 4e2d'", "r");
    std::array<char, 4096> output{};
    std::size_t size = 0;
    if (match) {
        size = std::fread(output.data(), 1, output.size(), match);
        const bool complete = std::feof(match);
        if (pclose(match) != 0 || !complete) {
            size = 0;
        }
    }
    const std::string_view result{output.data(), size};
    const auto separator = result.find('\n');
    const auto face = parse_face_index(result.substr(0, separator));
    if (!face || separator == result.npos || separator + 1 == size) {
        SDL_SetError("Cannot find a system Chinese font with fc-match. Set R36S_FONT_PATH to a local font");
        return false;
    }
    const std::string file{result.substr(separator + 1)};
    return open_face(file.c_str(), *face, true);
}

bool Font::open_face(const char *path, int face_index, bool require_chinese)
{
    auto next = std::make_unique<Impl>();
    std::size_t size = 0;
    next->bytes.reset(static_cast<std::uint8_t *>(SDL_LoadFile(path, &size)));
    if (!next->bytes) {
        return false;
    }
    const auto offset = sfnt_face_offset({next->bytes.get(), size}, static_cast<unsigned>(face_index));
    if (offset < 0 || !stbtt_InitFont(&next->face, next->bytes.get(), offset)) {
        SDL_SetError("Invalid or unsupported font face %d: %s", face_index, path);
        return false;
    }
    if (require_chinese && (!stbtt_FindGlyphIndex(&next->face, 'A') ||
                            !stbtt_FindGlyphIndex(&next->face, 0x4e2d))) {
        SDL_SetError("Install a system Chinese font or set R36S_FONT_PATH. Face %d lacks Chinese or ASCII: %s",
                     face_index, path);
        return false;
    }
    stbtt_GetFontVMetrics(&next->face, &next->ascent, &next->descent, &next->line_gap);
    next->fallback = stbtt_FindGlyphIndex(&next->face, 0xfffd);
    if (next->fallback == 0) {
        next->fallback = stbtt_FindGlyphIndex(&next->face, 0x25a1); // □
    }
    impl_ = std::move(next);
    return true;
}

int Font::pixel_size(float scale, float base_size)
{
    return std::isfinite(scale) && scale > 0
        ? static_cast<int>(std::lround(std::clamp(base_size * scale, 1.0f, 128.0f))) : 0;
}

int Font::baseline(int pixels) const
{
    return static_cast<int>(std::ceil(impl_->ascent * stbtt_ScaleForMappingEmToPixels(&impl_->face, pixels)));
}

int Font::line_height(int pixels) const
{
    const int units = impl_->ascent - impl_->descent + impl_->line_gap;
    return static_cast<int>(std::ceil(units * stbtt_ScaleForMappingEmToPixels(&impl_->face, pixels)));
}

int Font::text_width(std::string_view text, int pixels) const
{
    if (!impl_ || pixels <= 0) {
        return 0;
    }
    const float scale = stbtt_ScaleForMappingEmToPixels(&impl_->face, pixels);
    int width = 0;
    while (!text.empty()) {
        width += impl_->advance(impl_->index(next_codepoint(text)), scale);
    }
    return width;
}

void Font::draw(std::string_view text, int pixels, float x, float y, const Upload &upload, const Place &place)
{
    if (!impl_ || pixels <= 0 || pixels > 128) {
        return;
    }
    const float scale = stbtt_ScaleForMappingEmToPixels(&impl_->face, pixels);
    const float base = std::round(y) + baseline(pixels);
    float pen = std::round(x);
    while (!text.empty()) {
        const auto &glyph = impl_->get(impl_->index(next_codepoint(text)), pixels, scale, upload);
        if (glyph.w > 0) {
            place(glyph, pen + glyph.bearing_x, base + glyph.bearing_y);
        }
        pen += glyph.advance;
    }
}

std::uint32_t next_codepoint(std::string_view &text)
{
    constexpr std::uint32_t replacement = 0xfffd;
    if (text.empty()) {
        return 0;
    }
    const auto lead = static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    if (lead < 0x80) {
        return lead;
    }

    std::uint32_t codepoint;
    std::uint32_t minimum;
    int remaining;
    if ((lead & 0xe0) == 0xc0) {
        codepoint = lead & 0x1f;
        minimum = 0x80;
        remaining = 1;
    } else if ((lead & 0xf0) == 0xe0) {
        codepoint = lead & 0x0f;
        minimum = 0x800;
        remaining = 2;
    } else if ((lead & 0xf8) == 0xf0) {
        codepoint = lead & 7;
        minimum = 0x10000;
        remaining = 3;
    } else {
        return replacement;
    }

    for (int index = 0; index < remaining; ++index) {
        if (text.empty()) {
            return replacement;
        }
        const auto byte = static_cast<unsigned char>(text.front());
        if ((byte & 0xc0) != 0x80) {
            return replacement;
        }
        text.remove_prefix(1);
        codepoint = (codepoint << 6) | (byte & 0x3f);
    }
    if (codepoint < minimum || codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
        return replacement;
    }
    return codepoint;
}

} // namespace r36s
