#ifndef R36S_FONT_HPP
#define R36S_FONT_HPP

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace r36s {

struct FontGlyph {
    int x, y, w, h;
    int bearing_x, bearing_y, advance;
};

class Font {
public:
    static constexpr int atlas_size = 1024;
    static constexpr std::array<std::uint8_t, 4> white_pixel{255, 255, 255, 255};
    static int pixel_size(float scale, float base_size = 17);

    Font();
    ~Font();
    bool open(const char *path = nullptr);
    int baseline(int pixels) const;
    int line_height(int pixels) const;
    int text_width(std::string_view text, int pixels) const;

    // Reset means existing atlas slots may be reused after queued draws finish.
    using Upload = std::function<void(const FontGlyph &, std::span<const std::uint8_t>, bool reset)>;
    using Place = std::function<void(const FontGlyph &, float x, float y)>;
    void draw(std::string_view text, int pixels, float x, float y, const Upload &upload, const Place &place);

private:
    bool open_face(const char *path, int face_index, bool require_chinese = false);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Consumes one code point, replacing invalid UTF-8 with U+FFFD.
std::uint32_t next_codepoint(std::string_view &text);

} // namespace r36s

#endif
