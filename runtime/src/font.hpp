#ifndef R36S_FONT_HPP
#define R36S_FONT_HPP

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace r36s {

struct FontGlyph {
    std::uint32_t codepoint;
    std::uint16_t x;
    std::uint16_t y;
    std::uint16_t w;
    std::uint16_t h;
    std::int16_t bearing_x;
    std::int16_t bearing_y;
    std::uint16_t advance;
};

class Font {
public:
    static std::optional<Font> parse(std::span<const std::uint8_t> data);
    const FontGlyph *find(std::uint32_t codepoint) const;
    float text_width(std::string_view text, float scale) const;
    std::uint16_t atlas_width() const { return atlas_width_; }
    std::uint16_t atlas_height() const { return atlas_height_; }
    std::uint16_t line_height() const { return line_height_; }
    std::uint16_t baseline() const { return baseline_; }
    std::size_t glyph_count() const { return glyphs_.size(); }
    std::span<const std::uint8_t> pixels() const { return pixels_; }

private:
    std::uint16_t atlas_width_{};
    std::uint16_t atlas_height_{};
    std::uint16_t line_height_{};
    std::uint16_t baseline_{};
    std::vector<FontGlyph> glyphs_;
    std::vector<std::uint8_t> pixels_;
};

// Consumes one code point, replacing invalid UTF-8 with U+FFFD.
std::uint32_t next_codepoint(std::string_view &text);

} // namespace r36s

#endif
