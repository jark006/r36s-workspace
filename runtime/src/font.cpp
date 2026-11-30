#include "font.hpp"

#include <algorithm>
#include <array>

namespace r36s {
namespace {

constexpr std::size_t header_size = 40;
constexpr std::size_t glyph_record_size = 20;
constexpr std::size_t max_glyphs = 8192;
constexpr unsigned max_atlas_size = 4096;

std::uint16_t read_u16(std::span<const std::uint8_t> bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
}

std::uint32_t read_u32(std::span<const std::uint8_t> bytes, std::size_t offset)
{
    return std::uint32_t{bytes[offset]} | (std::uint32_t{bytes[offset + 1]} << 8) |
           (std::uint32_t{bytes[offset + 2]} << 16) | (std::uint32_t{bytes[offset + 3]} << 24);
}

} // namespace

std::optional<Font> Font::parse(std::span<const std::uint8_t> data)
{
    constexpr std::array magic{'R', '3', '6', 'F'};
    if (data.size() < header_size || !std::ranges::equal(data.first<4>(), magic) ||
        read_u16(data, 4) != 1) {
        return std::nullopt;
    }

    Font font;
    font.atlas_width_ = read_u16(data, 8);
    font.atlas_height_ = read_u16(data, 10);
    font.line_height_ = read_u16(data, 12);
    font.baseline_ = read_u16(data, 14);
    const auto glyph_count = read_u16(data, 16);
    const std::size_t bitmap_offset = read_u32(data, 20);
    const std::size_t bitmap_size = read_u32(data, 24);
    const std::size_t glyph_offset = read_u32(data, 28);
    const std::size_t glyph_size = read_u32(data, 32);
    const auto fits = [size = data.size()](std::size_t offset, std::size_t count) {
        return offset <= size && count <= size - offset;
    };

    if (font.atlas_width_ == 0 || font.atlas_width_ > max_atlas_size ||
        font.atlas_height_ == 0 || font.atlas_height_ > max_atlas_size ||
        font.line_height_ == 0 || font.baseline_ > font.line_height_ ||
        glyph_count == 0 || glyph_count > max_glyphs ||
        glyph_size != glyph_count * glyph_record_size ||
        !fits(glyph_offset, glyph_size) || !fits(bitmap_offset, bitmap_size)) {
        return std::nullopt;
    }
    const std::size_t required_bitmap = std::size_t{font.atlas_width_} * font.atlas_height_ * 4;
    if (bitmap_size < required_bitmap) {
        return std::nullopt;
    }

    font.glyphs_.reserve(glyph_count);
    for (std::size_t offset = glyph_offset; offset < glyph_offset + glyph_size;
         offset += glyph_record_size) {
        const FontGlyph glyph{
            read_u32(data, offset), read_u16(data, offset + 4), read_u16(data, offset + 6),
            read_u16(data, offset + 8), read_u16(data, offset + 10),
            static_cast<std::int16_t>(read_u16(data, offset + 12)),
            static_cast<std::int16_t>(read_u16(data, offset + 14)), read_u16(data, offset + 16)};
        if (glyph.x + glyph.w > font.atlas_width_ || glyph.y + glyph.h > font.atlas_height_ ||
            (!font.glyphs_.empty() && font.glyphs_.back().codepoint >= glyph.codepoint)) {
            return std::nullopt;
        }
        font.glyphs_.push_back(glyph);
    }

    const auto bitmap = data.subspan(bitmap_offset, required_bitmap);
    font.pixels_.assign(bitmap.begin(), bitmap.end());
    return font;
}

const FontGlyph *Font::find(std::uint32_t codepoint) const
{
    const auto found = std::ranges::lower_bound(glyphs_, codepoint, {}, &FontGlyph::codepoint);
    return found != glyphs_.end() && found->codepoint == codepoint ? &*found : nullptr;
}

float Font::text_width(std::string_view text, float scale) const
{
    float width = 0.0f;
    while (!text.empty()) {
        const auto *glyph = find(next_codepoint(text));
        width += (glyph ? static_cast<float>(glyph->advance) : 8.0f) * scale;
    }
    return width;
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
