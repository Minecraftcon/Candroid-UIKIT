#pragma once

#include "layout.hpp"

#include <cui/cui.hpp>
#include <cmath>
#include <functional>
#include <string_view>

namespace cui::compose {

// -----------------------------------------------------------------------------
// GraphicsLayer & DrawScope (Port of compose.ui.graphics.GraphicsLayer / DrawScope)
// -----------------------------------------------------------------------------

struct GraphicsLayerConfig {
    float alpha = 1.0f;
    float translation_x = 0.0f;
    float translation_y = 0.0f;
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    bool clip = false;
    float clip_radius = 0.0f;
};

class DrawScope {
public:
    DrawScope(cui::DrawList& dl, cui::Rect bounds, float alpha = 1.0f)
        : dl_(dl), bounds_(bounds), alpha_(std::clamp(alpha, 0.0f, 1.0f)) {}

    cui::Rect bounds() const { return bounds_; }
    cui::Vec2 size() const { return {bounds_.w, bounds_.h}; }
    float alpha() const { return alpha_; }
    cui::DrawList& raw_draw_list() { return dl_; }

    cui::Color apply_alpha(cui::Color c) const {
        if (alpha_ >= 0.999f) return c;
        uint8_t a = static_cast<uint8_t>(std::round(static_cast<float>(c.a()) * alpha_));
        return c.with_alpha(a);
    }

    void draw_rect(cui::Color color, cui::Vec2 top_left = {0, 0}, cui::Vec2 sz = {-1, -1}) {
        cui::Rect r{
            bounds_.x + top_left.x,
            bounds_.y + top_left.y,
            sz.x >= 0.0f ? sz.x : bounds_.w,
            sz.y >= 0.0f ? sz.y : bounds_.h
        };
        dl_.rect(r, apply_alpha(color));
    }

    void draw_round_rect(cui::Color color, float radius,
                         cui::Color border_color = cui::Color{0}, float border_w = 0.0f,
                         cui::Vec2 top_left = {0, 0}, cui::Vec2 sz = {-1, -1}) {
        cui::Rect r{
            bounds_.x + top_left.x,
            bounds_.y + top_left.y,
            sz.x >= 0.0f ? sz.x : bounds_.w,
            sz.y >= 0.0f ? sz.y : bounds_.h
        };
        dl_.rect(r, apply_alpha(color), radius, apply_alpha(border_color), border_w);
    }

    void draw_circle(cui::Color color, float radius, cui::Vec2 center = {-1, -1},
                     cui::Color border_color = cui::Color{0}, float border_w = 0.0f) {
        cui::Vec2 c{
            center.x >= 0.0f ? (bounds_.x + center.x) : (bounds_.x + bounds_.w * 0.5f),
            center.y >= 0.0f ? (bounds_.y + center.y) : (bounds_.y + bounds_.h * 0.5f)
        };
        dl_.circle(c, radius, apply_alpha(color), apply_alpha(border_color), border_w);
    }

    void draw_text(std::string_view text, cui::Color color, float scale = 2.0f, cui::Vec2 pos = {0, 0}) {
        dl_.text({bounds_.x + pos.x, bounds_.y + pos.y}, text, apply_alpha(color), scale);
    }

    void draw_gradient_ring(const std::vector<cui::Color>& colors, float radius,
                            float stroke_width = 3.0f, cui::Vec2 center = {-1, -1},
                            float start_deg = -90.0f, float sweep_deg = 360.0f,
                            int segments = 64) {
        if (colors.empty() || radius <= 0.0f || stroke_width <= 0.0f || segments <= 0) return;
        cui::Vec2 c{
            center.x >= 0.0f ? (bounds_.x + center.x) : (bounds_.x + bounds_.w * 0.5f),
            center.y >= 0.0f ? (bounds_.y + center.y) : (bounds_.y + bounds_.h * 0.5f)
        };
        const bool closed = std::abs(sweep_deg) >= 359.9f;
        const size_t n_cols = colors.size();
        const float stamp_r = stroke_width * 0.5f;
        constexpr float kPi = 3.14159265358979323846f;
        for (int i = 0; i <= segments; ++i) {
            float frac = static_cast<float>(i) / static_cast<float>(segments);
            cui::Color col = colors[0];
            if (n_cols > 1) {
                float span = closed ? static_cast<float>(n_cols) : static_cast<float>(n_cols - 1);
                float pos = frac * span;
                size_t idx0 = static_cast<size_t>(pos) % n_cols;
                size_t idx1 = closed ? ((idx0 + 1) % n_cols) : std::min(idx0 + 1, n_cols - 1);
                float t = pos - std::floor(pos);
                auto lerp_u8 = [t](uint8_t a, uint8_t b) -> uint8_t {
                    return static_cast<uint8_t>(std::clamp(std::round(a + (b - a) * t), 0.0f, 255.0f));
                };
                col = cui::Color::from_rgba(
                    lerp_u8(colors[idx0].r(), colors[idx1].r()),
                    lerp_u8(colors[idx0].g(), colors[idx1].g()),
                    lerp_u8(colors[idx0].b(), colors[idx1].b()),
                    lerp_u8(colors[idx0].a(), colors[idx1].a())
                );
            }
            float ang = (start_deg + frac * sweep_deg) * (kPi / 180.0f);
            cui::Vec2 pt{c.x + std::cos(ang) * radius, c.y + std::sin(ang) * radius};
            dl_.circle(pt, stamp_r, apply_alpha(col));
        }
    }

private:
    cui::DrawList& dl_;
    cui::Rect bounds_;
    float alpha_;
};

// -----------------------------------------------------------------------------
// Modifier Chain (Port of compose.ui.Modifier)
// -----------------------------------------------------------------------------

struct Modifier {
    cui::Edges padding{};
    float width = -1.0f;  // <0 = wrap/unspecified
    float height = -1.0f;
    float fill_w_fraction = 0.0f; // >0 = fillMaxWidth(fraction)
    float fill_h_fraction = 0.0f; // >0 = fillMaxHeight(fraction)

    float weight_val = 0.0f;
    bool weight_fill = true;

    bool has_box_align = false;
    Alignment box_align = Alignment::TopStart();
    bool has_cross_h_align = false;
    HorizontalAlignment cross_h_align = Alignment::Start();
    bool has_cross_v_align = false;
    VerticalAlignment cross_v_align = Alignment::Top();
    bool match_parent = false;

    bool has_bg = false;
    cui::Color bg_color{};
    float bg_radius = 0.0f;

    bool has_border = false;
    float border_width = 0.0f;
    cui::Color border_color{};
    float border_radius = 0.0f;

    GraphicsLayerConfig layer{};
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float z_index_val = 0.0f;

    bool has_click = false;
    bool block_child_input = false;
    bool preserve_keyboard = false;
    bool ripple = true;
    std::function<void()> on_click;
    std::function<void(DrawScope&)> draw_behind_fn;

    std::string_view css_classes;
    bool has_inline_style = false;
    cui::Style inline_style{};

    Modifier& padding_all(float p) { padding = cui::Edges(p); return *this; }
    Modifier& padding_hv(float h, float v) { padding = cui::Edges(v, h); return *this; }
    Modifier& padding_ltrb(float l, float t, float r, float b) { padding = cui::Edges(t, r, b, l); return *this; }

    Modifier& size(float s) { width = s; height = s; return *this; }
    Modifier& size(float w, float h) { width = w; height = h; return *this; }
    Modifier& set_width(float w) { width = w; return *this; }
    Modifier& set_height(float h) { height = h; return *this; }

    Modifier& fill_max_width(float f = 1.0f) { fill_w_fraction = std::clamp(f, 0.0f, 1.0f); return *this; }
    Modifier& fill_max_height(float f = 1.0f) { fill_h_fraction = std::clamp(f, 0.0f, 1.0f); return *this; }
    Modifier& fill_max_size(float f = 1.0f) { return fill_max_width(f).fill_max_height(f); }

    Modifier& weight(float w, bool fill = true) { weight_val = w; weight_fill = fill; return *this; }
    Modifier& align(Alignment a) { box_align = a; has_box_align = true; return *this; }
    Modifier& align(HorizontalAlignment a) { cross_h_align = a; has_cross_h_align = true; return *this; }
    Modifier& align(VerticalAlignment a) { cross_v_align = a; has_cross_v_align = true; return *this; }
    Modifier& match_parent_size() { match_parent = true; return *this; }

    Modifier& background(cui::Color c, float radius = 0.0f) {
        bg_color = c; bg_radius = radius; has_bg = true; return *this;
    }
    Modifier& background(uint32_t rgb, float radius = 0.0f) {
        return background(cui::Color::hex(rgb), radius);
    }

    Modifier& border(float w, cui::Color c, float radius = 0.0f) {
        border_width = w; border_color = c; border_radius = radius; has_border = true; return *this;
    }
    Modifier& border(float w, uint32_t rgb, float radius = 0.0f) {
        return border(w, cui::Color::hex(rgb), radius);
    }

    Modifier& clip(float radius = 0.0f) { layer.clip = true; layer.clip_radius = radius; return *this; }
    Modifier& alpha(float a) { layer.alpha = std::clamp(a, 0.0f, 1.0f); return *this; }
    Modifier& offset(float dx, float dy) { offset_x += dx; offset_y += dy; return *this; }
    Modifier& z_index(float z) { z_index_val = z; return *this; }
    Modifier& graphics_layer(const GraphicsLayerConfig& cfg) { layer = cfg; return *this; }

    Modifier& clickable(std::function<void()> fn) {
        on_click = std::move(fn); has_click = true; return *this;
    }
    Modifier& block_input(bool b = true) {
        block_child_input = b; return *this;
    }
    Modifier& keep_keyboard(bool keep = true) {
        preserve_keyboard = keep; return *this;
    }
    Modifier& enable_ripple(bool r = true) {
        ripple = r; return *this;
    }
    Modifier& no_ripple() {
        ripple = false; return *this;
    }
    Modifier& draw_behind(std::function<void(DrawScope&)> fn) {
        draw_behind_fn = std::move(fn); return *this;
    }

    Modifier& css(std::string_view classes) { css_classes = classes; return *this; }
    Modifier& style(const cui::Style& s) { inline_style = s; has_inline_style = true; return *this; }
};

inline Modifier mod() { return Modifier{}; }

} // namespace cui::compose
