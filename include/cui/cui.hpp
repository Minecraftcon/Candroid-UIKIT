#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

namespace cui {

// -----------------------------------------------------------------------------
// Math & Color Primitives
// -----------------------------------------------------------------------------

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}
    constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(float s) const { return {x * s, y * s}; }
};

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    constexpr Rect() = default;
    constexpr Rect(float x_, float y_, float w_, float h_) : x(x_), y(y_), w(w_), h(h_) {}

    constexpr bool contains(float px, float py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
    constexpr bool contains(Vec2 p) const { return contains(p.x, p.y); }

    constexpr Rect inset(float d) const {
        return {x + d, y + d, std::max(0.0f, w - 2.0f * d), std::max(0.0f, h - 2.0f * d)};
    }

    constexpr Rect intersect(const Rect& o) const {
        float x0 = std::max(x, o.x);
        float y0 = std::max(y, o.y);
        float x1 = std::min(x + w, o.x + o.w);
        float y1 = std::min(y + h, o.y + o.h);
        return {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    }
};

struct Color {
    uint32_t rgba = 0xFFFFFFFFu; // Packed 0xAABBGGRR in little-endian or explicit bytes

    constexpr Color() = default;
    constexpr explicit Color(uint32_t packed_abgr) : rgba(packed_abgr) {}

    static constexpr Color from_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        return Color{
            (static_cast<uint32_t>(a) << 24) |
            (static_cast<uint32_t>(b) << 16) |
            (static_cast<uint32_t>(g) << 8) |
            static_cast<uint32_t>(r)
        };
    }

    // Hex format: 0xRRGGBB
    static constexpr Color hex(uint32_t rgb, uint8_t a = 255) {
        return from_rgba(
            static_cast<uint8_t>((rgb >> 16) & 0xFF),
            static_cast<uint8_t>((rgb >> 8) & 0xFF),
            static_cast<uint8_t>(rgb & 0xFF),
            a
        );
    }

    constexpr Color with_alpha(uint8_t a) const {
        return Color{(rgba & 0x00FFFFFFu) | (static_cast<uint32_t>(a) << 24)};
    }

    constexpr uint8_t r() const { return static_cast<uint8_t>(rgba & 0xFF); }
    constexpr uint8_t g() const { return static_cast<uint8_t>((rgba >> 8) & 0xFF); }
    constexpr uint8_t b() const { return static_cast<uint8_t>((rgba >> 16) & 0xFF); }
    constexpr uint8_t a() const { return static_cast<uint8_t>((rgba >> 24) & 0xFF); }
};

// -----------------------------------------------------------------------------
// Hash helper for immediate-mode widget IDs (FNV-1a 32-bit)
// -----------------------------------------------------------------------------

using WidgetId = uint32_t;

constexpr WidgetId hash_id(std::string_view str, WidgetId seed = 2166136261u) {
    WidgetId h = seed;
    for (char c : str) {
        h ^= static_cast<uint8_t>(c);
        h *= 16777619u;
    }
    return h == 0 ? 1u : h;
}

} // namespace cui

#include "style.hpp"

namespace cui {

// -----------------------------------------------------------------------------
// Theme & Customization
// -----------------------------------------------------------------------------

enum class TagTone : uint8_t { Neutral, Red, Blue, Green, Yellow };

struct Theme {
    Color bg            = Color::hex(0xF7F6F3);
    Color surface       = Color::hex(0xFFFFFF);
    Color surface_alt   = Color::hex(0xF9F9F8);
    Color surface_hover = Color::hex(0xF0EFEA);
    Color border        = Color::hex(0xEAEAEA);
    Color border_strong = Color::hex(0xD4D4D0);
    Color text          = Color::hex(0x111111);
    Color text_muted    = Color::hex(0x6B6B68);
    Color accent        = Color::hex(0x111111);
    Color accent_hover  = Color::hex(0x333333);
    Color accent_text   = Color::hex(0xFFFFFF);

    Color pastel_red_bg    = Color::hex(0xFDEBEC);
    Color pastel_red_fg    = Color::hex(0x9F2F2D);
    Color pastel_blue_bg   = Color::hex(0xE1F3FE);
    Color pastel_blue_fg   = Color::hex(0x1F6C9F);
    Color pastel_green_bg  = Color::hex(0xEDF3EC);
    Color pastel_green_fg  = Color::hex(0x346538);
    Color pastel_yellow_bg = Color::hex(0xFBF3DB);
    Color pastel_yellow_fg = Color::hex(0x956400);

    float radius       = 8.0f;
    float btn_radius   = 6.0f;
    float border_width = 1.0f;
    float padding      = 16.0f;
    float spacing      = 10.0f;
    float font_scale   = 2.0f; // Base multiplier on 8px bitmap glyphs (16px logical height)
    float control_h    = 40.0f;
};

// -----------------------------------------------------------------------------
// Embedded 8x8 ASCII Font (32..126, 760 bytes total, zero dependencies)
// -----------------------------------------------------------------------------

namespace detail {
inline constexpr uint8_t FONT_8X8[95][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, // '!'
    {0x36,0x36,0x14,0x00,0x00,0x00,0x00,0x00}, // '"'
    {0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00}, // '#'
    {0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00}, // '$'
    {0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00}, // '%'
    {0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00}, // '&'
    {0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00}, // '''
    {0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00}, // '('
    {0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00}, // ')'
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, // '*'
    {0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00}, // '+'
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x06}, // ','
    {0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00}, // '-'
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00}, // '.'
    {0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00}, // '/'
    {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00}, // '0'
    {0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00}, // '1'
    {0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00}, // '2'
    {0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00}, // '3'
    {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00}, // '4'
    {0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00}, // '5'
    {0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00}, // '6'
    {0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00}, // '7'
    {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00}, // '8'
    {0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00}, // '9'
    {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x00}, // ':'
    {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x06}, // ';'
    {0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00}, // '<'
    {0x00,0x00,0x3F,0x00,0x00,0x3F,0x00,0x00}, // '='
    {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, // '>'
    {0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00}, // '?'
    {0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00}, // '@'
    {0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00}, // 'A'
    {0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00}, // 'B'
    {0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00}, // 'C'
    {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00}, // 'D'
    {0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00}, // 'E'
    {0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00}, // 'F'
    {0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00}, // 'G'
    {0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00}, // 'H'
    {0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, // 'I'
    {0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00}, // 'J'
    {0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00}, // 'K'
    {0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00}, // 'L'
    {0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00}, // 'M'
    {0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00}, // 'N'
    {0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00}, // 'O'
    {0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00}, // 'P'
    {0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00}, // 'Q'
    {0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00}, // 'R'
    {0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00}, // 'S'
    {0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, // 'T'
    {0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00}, // 'U'
    {0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00}, // 'V'
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, // 'W'
    {0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00}, // 'X'
    {0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00}, // 'Y'
    {0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00}, // 'Z'
    {0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00}, // '['
    {0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, // '\'
    {0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00}, // ']'
    {0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00}, // '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF}, // '_'
    {0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00}, // '`'
    {0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00}, // 'a'
    {0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00}, // 'b'
    {0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00}, // 'c'
    {0x38,0x30,0x30,0x3E,0x33,0x33,0x6E,0x00}, // 'd'
    {0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00}, // 'e'
    {0x1C,0x36,0x06,0x0F,0x06,0x06,0x0F,0x00}, // 'f'
    {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F}, // 'g'
    {0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00}, // 'h'
    {0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00}, // 'i'
    {0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E}, // 'j'
    {0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00}, // 'k'
    {0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, // 'l'
    {0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00}, // 'm'
    {0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00}, // 'n'
    {0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00}, // 'o'
    {0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F}, // 'p'
    {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78}, // 'q'
    {0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00}, // 'r'
    {0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00}, // 's'
    {0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00}, // 't'
    {0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00}, // 'u'
    {0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00}, // 'v'
    {0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00}, // 'w'
    {0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00}, // 'x'
    {0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F}, // 'y'
    {0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00}, // 'z'
    {0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00}, // '{'
    {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00}, // '|'
    {0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00}, // '}'
    {0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00}, // '~'
};
} // namespace detail

// Generates an RGBA8 or R8 128x64 font atlas (16x6 grid of 8x8 glyphs).
// Atlas width = 128, height = 64.
inline void generate_font_atlas_r8(uint8_t* out_128x64) {
    std::memset(out_128x64, 0, 128 * 64);
    for (int i = 0; i < 95; ++i) {
        int gx = (i % 16) * 8;
        int gy = (i / 16) * 8;
        for (int row = 0; row < 8; ++row) {
            uint8_t bits = detail::FONT_8X8[i][row];
            for (int col = 0; col < 8; ++col) {
                if (bits & (1u << col)) {
                    out_128x64[(gy + row) * 128 + (gx + col)] = 255;
                }
            }
        }
    }
}

// -----------------------------------------------------------------------------
// GPU-Ready Draw Instance (64 bytes, 16-byte aligned)
// -----------------------------------------------------------------------------

enum class DrawKind : uint8_t {
    RoundedRect = 0,
    Circle      = 1,
    Glyph       = 2,
    TextureRect = 3,
};

struct alignas(16) DrawInstance {
    float rect[4];         // x, y, w, h (in physical pixels)
    float clip[4];         // x0, y0, x1, y1 (in physical pixels)
    uint16_t uv[4];        // normalized u0, v0, u1, v1 (0..65535)
    uint32_t color;        // packed RGBA8
    uint32_t border_color; // packed RGBA8
    float radius;          // corner radius (physical pixels)
    float border_width;    // border thickness (physical pixels)
    float kind;            // float(DrawKind)
    float _pad;
};
static_assert(sizeof(DrawInstance) == 64, "DrawInstance must be 64 bytes");

// -----------------------------------------------------------------------------
// Batched DrawList (zero allocations after warm-up)
// -----------------------------------------------------------------------------

class DrawList {
public:
    void clear(float viewport_w, float viewport_h, float dpi_scale) {
        instances_.clear();
        clip_stack_.clear();
        dpi_scale_ = dpi_scale > 0.0f ? dpi_scale : 1.0f;
        clip_stack_.push_back({0.0f, 0.0f, viewport_w * dpi_scale_, viewport_h * dpi_scale_});
    }

    void push_clip(Rect logical_rect) {
        Rect phys{
            logical_rect.x * dpi_scale_,
            logical_rect.y * dpi_scale_,
            logical_rect.w * dpi_scale_,
            logical_rect.h * dpi_scale_
        };
        Rect intersected = clip_stack_.back().intersect(phys);
        clip_stack_.push_back(intersected);
    }

    void pop_clip() {
        if (clip_stack_.size() > 1) clip_stack_.pop_back();
    }

    Rect current_clip_logical() const {
        const Rect& c = clip_stack_.back();
        float inv = 1.0f / dpi_scale_;
        return {c.x * inv, c.y * inv, c.w * inv, c.h * inv};
    }

    void rect(Rect r, Color fill, float radius = 0.0f, Color border = Color{0}, float border_w = 0.0f) {
        if (r.w <= 0.0f || r.h <= 0.0f) return;
        const Rect& c = clip_stack_.back();
        DrawInstance inst{};
        inst.rect[0] = r.x * dpi_scale_;
        inst.rect[1] = r.y * dpi_scale_;
        inst.rect[2] = r.w * dpi_scale_;
        inst.rect[3] = r.h * dpi_scale_;
        inst.clip[0] = c.x;
        inst.clip[1] = c.y;
        inst.clip[2] = c.x + c.w;
        inst.clip[3] = c.y + c.h;
        inst.color = fill.rgba;
        inst.border_color = border.rgba;
        inst.radius = radius * dpi_scale_;
        inst.border_width = border_w * dpi_scale_;
        inst.kind = static_cast<float>(DrawKind::RoundedRect);
        instances_.push_back(inst);
    }

    void circle(Vec2 center, float radius, Color fill, Color border = Color{0}, float border_w = 0.0f) {
        if (radius <= 0.0f) return;
        const Rect& c = clip_stack_.back();
        DrawInstance inst{};
        inst.rect[0] = (center.x - radius) * dpi_scale_;
        inst.rect[1] = (center.y - radius) * dpi_scale_;
        inst.rect[2] = (radius * 2.0f) * dpi_scale_;
        inst.rect[3] = (radius * 2.0f) * dpi_scale_;
        inst.clip[0] = c.x;
        inst.clip[1] = c.y;
        inst.clip[2] = c.x + c.w;
        inst.clip[3] = c.y + c.h;
        inst.color = fill.rgba;
        inst.border_color = border.rgba;
        inst.radius = radius * dpi_scale_;
        inst.border_width = border_w * dpi_scale_;
        inst.kind = static_cast<float>(DrawKind::Circle);
        instances_.push_back(inst);
    }

    void text(Vec2 pos, std::string_view str, Color color, float scale = 2.0f) {
        if (str.empty() || scale <= 0.0f) return;
        const Rect& c = clip_stack_.back();
        const float adv = 8.0f * scale * dpi_scale_;
        const float glyph_sz = 8.0f * scale * dpi_scale_;
        float x = pos.x * dpi_scale_;
        float y = pos.y * dpi_scale_;

        for (char ch : str) {
            if (ch == '\n') {
                x = pos.x * dpi_scale_;
                y += glyph_sz * 1.25f;
                continue;
            }
            if (ch < 32 || ch > 126) ch = '?';
            if (ch == ' ') {
                x += adv;
                continue;
            }
            int idx = ch - 32;
            uint16_t u0 = static_cast<uint16_t>(((idx % 16) * 8 * 65535u) / 128u);
            uint16_t v0 = static_cast<uint16_t>(((idx / 16) * 8 * 65535u) / 64u);
            uint16_t u1 = static_cast<uint16_t>((((idx % 16) * 8 + 8) * 65535u) / 128u);
            uint16_t v1 = static_cast<uint16_t>((((idx / 16) * 8 + 8) * 65535u) / 64u);

            DrawInstance inst{};
            inst.rect[0] = x;
            inst.rect[1] = y;
            inst.rect[2] = glyph_sz;
            inst.rect[3] = glyph_sz;
            inst.clip[0] = c.x;
            inst.clip[1] = c.y;
            inst.clip[2] = c.x + c.w;
            inst.clip[3] = c.y + c.h;
            inst.uv[0] = u0;
            inst.uv[1] = v0;
            inst.uv[2] = u1;
            inst.uv[3] = v1;
            inst.color = color.rgba;
            inst.kind = static_cast<float>(DrawKind::Glyph);
            instances_.push_back(inst);
            x += adv;
        }
    }

    static Vec2 measure_text(std::string_view str, float scale = 2.0f) {
        float max_w = 0.0f;
        float cur_w = 0.0f;
        float line_h = 8.0f * scale;
        float total_h = str.empty() ? 0.0f : line_h;
        for (char ch : str) {
            if (ch == '\n') {
                max_w = std::max(max_w, cur_w);
                cur_w = 0.0f;
                total_h += line_h * 1.25f;
            } else {
                cur_w += 8.0f * scale;
            }
        }
        return {std::max(max_w, cur_w), total_h};
    }

    const std::vector<DrawInstance>& instances() const { return instances_; }
    std::vector<DrawInstance>& mutable_instances() { return instances_; }
    size_t instance_count() const { return instances_.size(); }
    float dpi_scale() const { return dpi_scale_; }

private:
    std::vector<DrawInstance> instances_;
    std::vector<Rect> clip_stack_;
    float dpi_scale_ = 1.0f;
};

// -----------------------------------------------------------------------------
// Immediate-Mode UI Context
// -----------------------------------------------------------------------------

struct InputState {
    Vec2 pointer_pos{};
    Vec2 pointer_delta{};
    bool pointer_down = false;
    bool pointer_pressed = false;  // down this frame
    bool pointer_released = false; // up this frame
    float scroll_delta_y = 0.0f;
};

class Context {
public:
    Theme theme;

    void set_pointer_pos(float x, float y) {
        Vec2 next{x, y};
        pending_delta_.x += next.x - input_.pointer_pos.x;
        pending_delta_.y += next.y - input_.pointer_pos.y;
        input_.pointer_pos = next;
    }

    void set_pointer_down(bool down, float x, float y) {
        set_pointer_pos(x, y);
        if (down && !input_.pointer_down) pending_pressed_ = true;
        if (!down && input_.pointer_down) pending_released_ = true;
        input_.pointer_down = down;
    }

    void add_scroll(float dy) { pending_scroll_y_ += dy; }

    void begin_frame(float logical_w, float logical_h, float dpi_scale = 1.0f, float dt = 0.016f) {
        viewport_w_ = logical_w;
        viewport_h_ = logical_h;
        dpi_scale_ = dpi_scale > 0.0f ? dpi_scale : 1.0f;
        dt_ = dt;

        input_.pointer_delta = pending_delta_;
        input_.pointer_pressed = pending_pressed_;
        input_.pointer_released = pending_released_;
        input_.scroll_delta_y = pending_scroll_y_;
        pending_delta_ = {};
        pending_pressed_ = false;
        pending_released_ = false;
        pending_scroll_y_ = 0.0f;

        hot_id_ = 0;
        if (!input_.pointer_down && !input_.pointer_released) {
            active_id_ = 0;
        }

        draw_list_.clear(logical_w, logical_h, dpi_scale_);
        draw_list_.rect({0, 0, logical_w, logical_h}, theme.bg);

        layout_stack_.clear();
        layout_stack_.push_back(LayoutNode{
            LayoutDir::Column,
            {theme.padding, theme.padding,
             std::max(0.0f, logical_w - 2.0f * theme.padding),
             std::max(0.0f, logical_h - 2.0f * theme.padding)},
            {theme.padding, theme.padding},
            0.0f,
            0.0f,
            theme.spacing,
            0,
            false
        });
    }

    void end_frame() {
        while (layout_stack_.size() > 1) end_container();
        if (input_.pointer_released) active_id_ = 0;
    }

    const DrawList& draw_list() const { return draw_list_; }
    DrawList& draw_list() { return draw_list_; }
    const InputState& input() const { return input_; }

    void use_stylesheet(const StyleSheet* ss) { stylesheet_ = ss; }
    const StyleSheet* stylesheet() const { return stylesheet_; }

    // -------------------------------------------------------------------------
    // CSS-like Styled Containers & Widgets
    // -------------------------------------------------------------------------

    void begin_box(const Style& s) {
        float pad_t = s.has(Style::F_PADDING) ? s.padding_val.top : 0.0f;
        float pad_r = s.has(Style::F_PADDING) ? s.padding_val.right : 0.0f;
        float pad_b = s.has(Style::F_PADDING) ? s.padding_val.bottom : 0.0f;
        float pad_l = s.has(Style::F_PADDING) ? s.padding_val.left : 0.0f;

        float use_w = (s.has(Style::F_WIDTH) && s.width_val > 0.0f) ? s.width_val : avail_w();
        float avail_h = std::max(0.0f, (layout_stack_.back().bounds.y + layout_stack_.back().bounds.h) - layout_stack_.back().cursor.y);
        bool auto_h = !s.has(Style::F_HEIGHT) || s.height_val == 0.0f;
        float use_h = (s.has(Style::F_HEIGHT) && s.height_val > 0.0f) ? s.height_val : avail_h;
        float use_gap = s.has(Style::F_GAP) ? s.gap_val : theme.spacing;
        LayoutDir dir = (s.has(Style::F_DIR) && s.dir_val == FlexDir::Row) ? LayoutDir::Row : LayoutDir::Column;

        Rect outer{layout_stack_.back().cursor.x, layout_stack_.back().cursor.y, use_w, use_h};
        size_t bg_idx = SIZE_MAX;
        if (s.has(Style::F_BG) || s.has(Style::F_BORDER_W)) {
            bg_idx = draw_list_.instance_count();
            Color bg = s.has(Style::F_BG) ? s.bg_val : Color{0};
            Color bc = s.has(Style::F_BORDER_COL) ? s.border_col_val : Color{0};
            float bw = s.has(Style::F_BORDER_W) ? s.border_w_val : 0.0f;
            float rad = s.has(Style::F_RADIUS) ? s.radius_val : 0.0f;
            draw_list_.rect(outer, bg, rad, bc, bw);
        }

        Rect inner{
            outer.x + pad_l,
            outer.y + pad_t,
            std::max(0.0f, outer.w - pad_l - pad_r),
            std::max(0.0f, outer.h - pad_t - pad_b)
        };
        layout_stack_.push_back(LayoutNode{
            dir, inner, {inner.x, inner.y}, 0.0f, 0.0f, use_gap, 0, false, false, outer,
            bg_idx, auto_h, pad_t, pad_b
        });
    }

    void begin_box(std::string_view classes) {
        Style s = stylesheet_ ? stylesheet_->resolve(classes) : Style{};
        begin_box(s);
    }

    void end_box() { end_container(); }

    void styled_label(std::string_view text, const Style& s) {
        float scale = s.has(Style::F_FONT_SCALE) ? s.font_scale_val : theme.font_scale;
        Color col = s.has(Style::F_COLOR) ? s.color_val : theme.text;
        label(text, col, scale);
    }

    void styled_label(std::string_view text, std::string_view classes) {
        Style s = stylesheet_ ? stylesheet_->resolve(classes) : Style{};
        styled_label(text, s);
    }

    bool styled_button(std::string_view text, const Style& s, const Style* hover_style = nullptr, const Style* active_style = nullptr) {
        WidgetId id = hash_id(text);
        float scale = s.has(Style::F_FONT_SCALE) ? s.font_scale_val : theme.font_scale;
        Vec2 tsz = DrawList::measure_text(text, scale);
        float pad_l = s.has(Style::F_PADDING) ? s.padding_val.left : theme.padding;
        float pad_r = s.has(Style::F_PADDING) ? s.padding_val.right : theme.padding;
        float pad_t = s.has(Style::F_PADDING) ? s.padding_val.top : 10.0f;
        float pad_b = s.has(Style::F_PADDING) ? s.padding_val.bottom : 10.0f;

        float w = (s.has(Style::F_WIDTH) && s.width_val > 0.0f) ? s.width_val :
                  (s.has(Style::F_WIDTH) && s.width_val < 0.0f) ? avail_w() :
                  (tsz.x + pad_l + pad_r);
        float h = (s.has(Style::F_HEIGHT) && s.height_val > 0.0f) ? s.height_val :
                  std::max(theme.control_h, tsz.y + pad_t + pad_b);
        Rect r = reserve_rect(w, h);

        bool hovered = is_hovered(r);
        if (hovered) hot_id_ = id;
        if (hovered && input_.pointer_pressed) active_id_ = id;
        bool clicked = hovered && input_.pointer_released && active_id_ == id;
        bool pressed = active_id_ == id && input_.pointer_down && hovered;

        Style eff = s;
        if (hovered) {
            if (eff.has(Style::F_HOVER_BG)) eff.bg(eff.hover_bg_val);
            if (hover_style) eff.merge(*hover_style);
        }
        if (pressed) {
            if (eff.has(Style::F_ACTIVE_BG)) eff.bg(eff.active_bg_val);
            if (active_style) eff.merge(*active_style);
        }

        Color bg = eff.has(Style::F_BG) ? eff.bg_val : theme.accent;
        Color fg = eff.has(Style::F_COLOR) ? eff.color_val : theme.accent_text;
        Color bc = eff.has(Style::F_BORDER_COL) ? eff.border_col_val : Color{0};
        float bw = eff.has(Style::F_BORDER_W) ? eff.border_w_val : 0.0f;
        float rad = eff.has(Style::F_RADIUS) ? eff.radius_val : theme.btn_radius;

        Rect draw_r = pressed ? r.inset(1.0f) : r;
        draw_list_.rect(draw_r, bg, rad, bc, bw);
        draw_list_.text(
            {draw_r.x + (draw_r.w - tsz.x) * 0.5f, draw_r.y + (draw_r.h - tsz.y) * 0.5f},
            text, fg, scale
        );
        return clicked;
    }

    bool styled_button(std::string_view text, std::string_view classes) {
        if (!stylesheet_) return button(text);
        Style base = stylesheet_->resolve(classes, false, false);
        Style hov  = stylesheet_->resolve(classes, true, false);
        Style act  = stylesheet_->resolve(classes, true, true);
        return styled_button(text, base, &hov, &act);
    }

    // -------------------------------------------------------------------------
    // Layout Containers
    // -------------------------------------------------------------------------

    void begin_col(float width = 0.0f, float gap = -1.0f) {
        begin_container(LayoutDir::Column, width, 0.0f, gap, false, Color{0}, Color{0}, 0.0f);
    }
    void end_col() { end_container(); }

    void begin_row(float height = 0.0f, float gap = -1.0f) {
        begin_container(LayoutDir::Row, 0.0f, height, gap, false, Color{0}, Color{0}, 0.0f);
    }
    void end_row() { end_container(); }

    void begin_card(float width = 0.0f, float height = 0.0f, float padding = -1.0f) {
        float pad = padding >= 0.0f ? padding : theme.padding;
        begin_container(LayoutDir::Column, width, height, theme.spacing, true,
                        theme.surface, theme.border, pad);
    }
    void end_card() { end_container(); }

    void begin_scroll(std::string_view id_str, float width = 0.0f, float height = 240.0f) {
        WidgetId id = hash_id(id_str);
        Rect r = reserve_rect(width > 0.0f ? width : avail_w(), height);
        draw_list_.rect(r, theme.surface, theme.radius, theme.border, theme.border_width);
        draw_list_.push_clip(r.inset(1.0f));

        ScrollState& st = get_scroll_state(id);
        if (r.contains(input_.pointer_pos)) {
            st.offset_y -= input_.scroll_delta_y * 24.0f;
            if (input_.pointer_down && std::abs(input_.pointer_delta.y) > 0.0f) {
                st.offset_y -= input_.pointer_delta.y;
            }
        }
        float max_scroll = std::max(0.0f, st.content_h - (r.h - 2.0f * theme.padding));
        st.offset_y = std::clamp(st.offset_y, 0.0f, max_scroll);

        Rect inner = r.inset(theme.padding);
        layout_stack_.push_back(LayoutNode{
            LayoutDir::Column,
            inner,
            {inner.x, inner.y - st.offset_y},
            0.0f,
            0.0f,
            theme.spacing,
            id,
            true,
            true,
            r
        });
    }

    void end_scroll() {
        if (layout_stack_.size() <= 1) return;
        LayoutNode node = layout_stack_.back();
        layout_stack_.pop_back();
        if (node.scroll_id != 0) {
            ScrollState& st = get_scroll_state(node.scroll_id);
            st.content_h = node.max_extent_y;
        }
        draw_list_.pop_clip();
    }

    void spacer(float px) {
        auto& top = layout_stack_.back();
        if (top.dir == LayoutDir::Column) {
            top.cursor.y += px;
            top.max_extent_y = std::max(top.max_extent_y, top.cursor.y - top.bounds.y);
        } else {
            top.cursor.x += px;
            top.max_extent_x = std::max(top.max_extent_x, top.cursor.x - top.bounds.x);
        }
    }

    // -------------------------------------------------------------------------
    // Widgets
    // -------------------------------------------------------------------------

    void label(std::string_view text, Color color = Color{0}, float scale = 0.0f) {
        float s = scale > 0.0f ? scale : theme.font_scale;
        Color c = color.rgba != 0 ? color : theme.text;
        Vec2 sz = DrawList::measure_text(text, s);
        Rect r = reserve_rect(sz.x, sz.y);
        draw_list_.text({r.x, r.y}, text, c, s);
    }

    void heading(std::string_view text) {
        label(text, theme.text, theme.font_scale * 1.5f);
    }

    void divider() {
        Rect r = reserve_rect(avail_w(), 1.0f);
        draw_list_.rect(r, theme.border);
    }

    void tag(std::string_view text, TagTone tone = TagTone::Neutral) {
        float s = theme.font_scale * 0.75f;
        Vec2 tsz = DrawList::measure_text(text, s);
        float px = 10.0f;
        float py = 5.0f;
        Rect r = reserve_rect(tsz.x + 2.0f * px, tsz.y + 2.0f * py);

        Color bg = theme.surface_alt;
        Color fg = theme.text_muted;
        switch (tone) {
            case TagTone::Red:    bg = theme.pastel_red_bg;    fg = theme.pastel_red_fg;    break;
            case TagTone::Blue:   bg = theme.pastel_blue_bg;   fg = theme.pastel_blue_fg;   break;
            case TagTone::Green:  bg = theme.pastel_green_bg;  fg = theme.pastel_green_fg;  break;
            case TagTone::Yellow: bg = theme.pastel_yellow_bg; fg = theme.pastel_yellow_fg; break;
            case TagTone::Neutral: break;
        }
        draw_list_.rect(r, bg, r.h * 0.5f);
        draw_list_.text({r.x + px, r.y + py}, text, fg, s);
    }

    bool button(std::string_view text, float width = 0.0f, float height = 0.0f, bool primary = true) {
        WidgetId id = hash_id(text);
        Vec2 tsz = DrawList::measure_text(text, theme.font_scale);
        float w = width > 0.0f ? width : (tsz.x + 2.0f * theme.padding);
        float h = height > 0.0f ? height : theme.control_h;
        Rect r = reserve_rect(w, h);

        bool hovered = is_hovered(r);
        if (hovered) hot_id_ = id;
        if (hovered && input_.pointer_pressed) active_id_ = id;

        bool clicked = hovered && input_.pointer_released && active_id_ == id;
        bool pressed = active_id_ == id && input_.pointer_down && hovered;

        Color bg = primary ? theme.accent : theme.surface;
        Color fg = primary ? theme.accent_text : theme.text;
        if (hovered || pressed) {
            bg = primary ? theme.accent_hover : theme.surface_hover;
        }
        Color border = primary ? Color{0} : theme.border;
        float bw = primary ? 0.0f : theme.border_width;

        Rect draw_r = pressed ? r.inset(1.0f) : r;
        draw_list_.rect(draw_r, bg, theme.btn_radius, border, bw);
        draw_list_.text(
            {draw_r.x + (draw_r.w - tsz.x) * 0.5f, draw_r.y + (draw_r.h - tsz.y) * 0.5f},
            text, fg, theme.font_scale
        );
        return clicked;
    }

    bool toggle(std::string_view text, bool* value) {
        WidgetId id = hash_id(text);
        float h = theme.control_h * 0.85f;
        Rect r = reserve_rect(avail_w(), h);

        bool hovered = is_hovered(r);
        if (hovered) hot_id_ = id;
        if (hovered && input_.pointer_pressed) active_id_ = id;
        bool clicked = hovered && input_.pointer_released && active_id_ == id;
        if (clicked && value) *value = !(*value);

        bool on = value ? *value : false;
        Vec2 tsz = DrawList::measure_text(text, theme.font_scale);
        draw_list_.text({r.x, r.y + (r.h - tsz.y) * 0.5f}, text, theme.text, theme.font_scale);

        float sw_w = 44.0f;
        float sw_h = 24.0f;
        Rect sw{r.x + r.w - sw_w, r.y + (r.h - sw_h) * 0.5f, sw_w, sw_h};
        draw_list_.rect(sw, on ? theme.accent : theme.border_strong, sw_h * 0.5f);

        float knob_r = 9.0f;
        float knob_x = on ? (sw.x + sw.w - knob_r - 3.0f) : (sw.x + knob_r + 3.0f);
        draw_list_.circle({knob_x, sw.y + sw.h * 0.5f}, knob_r, theme.surface);
        return clicked;
    }

    bool slider(std::string_view text, float* value, float min_v, float max_v, float width = 0.0f) {
        WidgetId id = hash_id(text);
        float w = width > 0.0f ? width : avail_w();
        float label_h = 8.0f * theme.font_scale;
        float track_h = 24.0f;
        Rect r = reserve_rect(w, label_h + 6.0f + track_h);

        draw_list_.text({r.x, r.y}, text, theme.text, theme.font_scale);

        Rect track_hit{r.x, r.y + label_h + 6.0f, r.w, track_h};
        bool hovered = is_hovered(track_hit);
        if (hovered) hot_id_ = id;
        if (hovered && input_.pointer_pressed) active_id_ = id;

        bool changed = false;
        if (active_id_ == id && input_.pointer_down && value && max_v > min_v) {
            float t = std::clamp((input_.pointer_pos.x - track_hit.x) / std::max(1.0f, track_hit.w), 0.0f, 1.0f);
            float next = min_v + t * (max_v - min_v);
            if (next != *value) {
                *value = next;
                changed = true;
            }
        }

        float t = (value && max_v > min_v) ? std::clamp((*value - min_v) / (max_v - min_v), 0.0f, 1.0f) : 0.0f;
        float bar_h = 6.0f;
        Rect bar{track_hit.x, track_hit.y + (track_h - bar_h) * 0.5f, track_hit.w, bar_h};
        draw_list_.rect(bar, theme.border, bar_h * 0.5f);
        if (t > 0.0f) {
            draw_list_.rect({bar.x, bar.y, bar.w * t, bar_h}, theme.accent, bar_h * 0.5f);
        }
        draw_list_.circle({bar.x + bar.w * t, bar.y + bar_h * 0.5f}, 9.0f, theme.surface, theme.accent, 2.0f);
        return changed;
    }

    void progress_bar(float fraction, float width = 0.0f, float height = 8.0f) {
        float w = width > 0.0f ? width : avail_w();
        float f = std::clamp(fraction, 0.0f, 1.0f);
        Rect r = reserve_rect(w, height);
        draw_list_.rect(r, theme.border, height * 0.5f);
        if (f > 0.0f) {
            draw_list_.rect({r.x, r.y, r.w * f, r.h}, theme.accent, height * 0.5f);
        }
    }

    // Reserve a layout box and invoke custom rendering/input logic directly.
    template <typename Fn>
    void custom_box(float width, float height, Fn&& fn) {
        Rect r = reserve_rect(width > 0.0f ? width : avail_w(), height);
        draw_list_.push_clip(r);
        fn(r, draw_list_, input_);
        draw_list_.pop_clip();
    }

private:
    enum class LayoutDir : uint8_t { Column, Row };

    struct LayoutNode {
        LayoutDir dir = LayoutDir::Column;
        Rect bounds{};
        Vec2 cursor{};
        float max_extent_x = 0.0f;
        float max_extent_y = 0.0f;
        float gap = 8.0f;
        WidgetId scroll_id = 0;
        bool has_clip = false;
        bool is_scroll = false;
        Rect outer_bounds{};
        size_t bg_instance_idx = SIZE_MAX;
        bool auto_height = true;
        float pad_top = 0.0f;
        float pad_bottom = 0.0f;
    };

    struct ScrollState {
        WidgetId id = 0;
        float offset_y = 0.0f;
        float content_h = 0.0f;
    };

    float avail_w() const {
        const auto& top = layout_stack_.back();
        return std::max(0.0f, (top.bounds.x + top.bounds.w) - top.cursor.x);
    }

    bool is_hovered(const Rect& r) const {
        Rect clip = draw_list_.current_clip_logical();
        return clip.contains(input_.pointer_pos) && r.contains(input_.pointer_pos);
    }

    Rect reserve_rect(float w, float h) {
        auto& top = layout_stack_.back();
        Rect r{top.cursor.x, top.cursor.y, w, h};
        if (top.dir == LayoutDir::Column) {
            top.cursor.y += h + top.gap;
            top.max_extent_x = std::max(top.max_extent_x, w);
            top.max_extent_y = std::max(top.max_extent_y, top.cursor.y - top.bounds.y);
        } else {
            top.cursor.x += w + top.gap;
            top.max_extent_x = std::max(top.max_extent_x, top.cursor.x - top.bounds.x);
            top.max_extent_y = std::max(top.max_extent_y, h);
        }
        return r;
    }

    void begin_container(LayoutDir dir, float w, float h, float gap, bool draw_box,
                         Color bg, Color border, float pad) {
        float use_w = w > 0.0f ? w : avail_w();
        bool auto_h = (h <= 0.0f);
        float use_h = !auto_h ? h : std::max(0.0f, (layout_stack_.back().bounds.y + layout_stack_.back().bounds.h) - layout_stack_.back().cursor.y);
        float use_gap = gap >= 0.0f ? gap : theme.spacing;

        Rect outer{layout_stack_.back().cursor.x, layout_stack_.back().cursor.y, use_w, use_h};
        size_t bg_idx = SIZE_MAX;
        if (draw_box) {
            bg_idx = draw_list_.instance_count();
            draw_list_.rect(outer, bg, theme.radius, border, theme.border_width);
        }
        Rect inner = outer.inset(pad);
        layout_stack_.push_back(LayoutNode{
            dir, inner, {inner.x, inner.y}, 0.0f, 0.0f, use_gap, 0, false, false, outer,
            bg_idx, auto_h, pad, pad
        });
    }

    void end_container() {
        if (layout_stack_.size() <= 1) return;
        LayoutNode finished = layout_stack_.back();
        layout_stack_.pop_back();
        float used_w = finished.outer_bounds.w;
        float used_h = finished.outer_bounds.h;
        if (finished.auto_height) {
            float content_h = finished.max_extent_y > 0.0f
                ? std::max(0.0f, finished.max_extent_y - finished.gap)
                : 0.0f;
            used_h = content_h + finished.pad_top + finished.pad_bottom;
        }
        if (finished.bg_instance_idx < draw_list_.instance_count()) {
            draw_list_.mutable_instances()[finished.bg_instance_idx].rect[3] =
                used_h * draw_list_.dpi_scale();
        }
        reserve_rect(used_w, used_h);
    }

    ScrollState& get_scroll_state(WidgetId id) {
        for (auto& s : scroll_states_) {
            if (s.id == id) return s;
        }
        scroll_states_.push_back({id, 0.0f, 0.0f});
        return scroll_states_.back();
    }

    float viewport_w_ = 0.0f;
    float viewport_h_ = 0.0f;
    float dpi_scale_ = 1.0f;
    float dt_ = 0.016f;

    InputState input_{};
    Vec2 pending_delta_{};
    bool pending_pressed_ = false;
    bool pending_released_ = false;
    float pending_scroll_y_ = 0.0f;

    WidgetId hot_id_ = 0;
    WidgetId active_id_ = 0;

    DrawList draw_list_;
    std::vector<LayoutNode> layout_stack_;
    std::vector<ScrollState> scroll_states_;
    const StyleSheet* stylesheet_ = nullptr;
};

} // namespace cui
