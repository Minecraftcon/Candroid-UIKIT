#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace cui {

// Forward-declared from cui.hpp (or included after Color/hash_id)
struct Color;
using WidgetId = uint32_t;
constexpr WidgetId hash_id(std::string_view str, WidgetId seed);

struct Edges {
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    float left = 0.0f;

    constexpr Edges() = default;
    constexpr Edges(float all) : top(all), right(all), bottom(all), left(all) {}
    constexpr Edges(float v, float h) : top(v), right(h), bottom(v), left(h) {}
    constexpr Edges(float t, float r, float b, float l) : top(t), right(r), bottom(b), left(l) {}
};

enum class FlexDir : uint8_t { Column = 0, Row = 1 };

struct Style {
    enum Field : uint32_t {
        F_BG         = 1u << 0,
        F_COLOR      = 1u << 1,
        F_BORDER_W   = 1u << 2,
        F_BORDER_COL = 1u << 3,
        F_RADIUS     = 1u << 4,
        F_PADDING    = 1u << 5,
        F_GAP        = 1u << 6,
        F_WIDTH      = 1u << 7,
        F_HEIGHT     = 1u << 8,
        F_DIR        = 1u << 9,
        F_FONT_SCALE = 1u << 10,
        F_HOVER_BG   = 1u << 11,
        F_ACTIVE_BG  = 1u << 12,
    };

    uint32_t mask = 0;

    Color bg_val{};
    Color color_val{};
    Color border_col_val{};
    Color hover_bg_val{};
    Color active_bg_val{};

    float border_w_val = 0.0f;
    float radius_val = 0.0f;
    Edges padding_val{};
    float gap_val = 0.0f;
    float width_val = 0.0f;  // 0 = auto, <0 = 100% (fill available)
    float height_val = 0.0f; // 0 = auto, <0 = 100%
    FlexDir dir_val = FlexDir::Column;
    float font_scale_val = 0.0f;

    constexpr bool has(Field f) const { return (mask & f) != 0; }

    constexpr Style& bg(Color c) { bg_val = c; mask |= F_BG; return *this; }
    constexpr Style& bg(uint32_t rgb, uint8_t a = 255) { return bg(Color::hex(rgb, a)); }

    constexpr Style& color(Color c) { color_val = c; mask |= F_COLOR; return *this; }
    constexpr Style& color(uint32_t rgb, uint8_t a = 255) { return color(Color::hex(rgb, a)); }

    constexpr Style& border(float w, Color c) {
        border_w_val = w;
        border_col_val = c;
        mask |= (F_BORDER_W | F_BORDER_COL);
        return *this;
    }
    constexpr Style& border(float w, uint32_t rgb, uint8_t a = 255) {
        return border(w, Color::hex(rgb, a));
    }

    constexpr Style& radius(float r) { radius_val = r; mask |= F_RADIUS; return *this; }
    constexpr Style& padding(float all) { padding_val = Edges(all); mask |= F_PADDING; return *this; }
    constexpr Style& padding(float v, float h) { padding_val = Edges(v, h); mask |= F_PADDING; return *this; }
    constexpr Style& padding(float t, float r, float b, float l) {
        padding_val = Edges(t, r, b, l); mask |= F_PADDING; return *this;
    }
    constexpr Style& gap(float g) { gap_val = g; mask |= F_GAP; return *this; }
    constexpr Style& w(float width) { width_val = width; mask |= F_WIDTH; return *this; }
    constexpr Style& h(float height) { height_val = height; mask |= F_HEIGHT; return *this; }
    constexpr Style& w_full() { return w(-1.0f); }
    constexpr Style& h_full() { return h(-1.0f); }
    constexpr Style& row() { dir_val = FlexDir::Row; mask |= F_DIR; return *this; }
    constexpr Style& col() { dir_val = FlexDir::Column; mask |= F_DIR; return *this; }
    constexpr Style& font_scale(float s) { font_scale_val = s; mask |= F_FONT_SCALE; return *this; }
    constexpr Style& font_size(float px) { return font_scale(px / 8.0f); }

    constexpr Style& hover_bg(Color c) { hover_bg_val = c; mask |= F_HOVER_BG; return *this; }
    constexpr Style& hover_bg(uint32_t rgb, uint8_t a = 255) { return hover_bg(Color::hex(rgb, a)); }
    constexpr Style& active_bg(Color c) { active_bg_val = c; mask |= F_ACTIVE_BG; return *this; }
    constexpr Style& active_bg(uint32_t rgb, uint8_t a = 255) { return active_bg(Color::hex(rgb, a)); }

    constexpr void merge(const Style& o) {
        if (o.has(F_BG))         { bg_val = o.bg_val; mask |= F_BG; }
        if (o.has(F_COLOR))      { color_val = o.color_val; mask |= F_COLOR; }
        if (o.has(F_BORDER_W))   { border_w_val = o.border_w_val; mask |= F_BORDER_W; }
        if (o.has(F_BORDER_COL)) { border_col_val = o.border_col_val; mask |= F_BORDER_COL; }
        if (o.has(F_RADIUS))     { radius_val = o.radius_val; mask |= F_RADIUS; }
        if (o.has(F_PADDING))    { padding_val = o.padding_val; mask |= F_PADDING; }
        if (o.has(F_GAP))        { gap_val = o.gap_val; mask |= F_GAP; }
        if (o.has(F_WIDTH))      { width_val = o.width_val; mask |= F_WIDTH; }
        if (o.has(F_HEIGHT))     { height_val = o.height_val; mask |= F_HEIGHT; }
        if (o.has(F_DIR))        { dir_val = o.dir_val; mask |= F_DIR; }
        if (o.has(F_FONT_SCALE)) { font_scale_val = o.font_scale_val; mask |= F_FONT_SCALE; }
        if (o.has(F_HOVER_BG))   { hover_bg_val = o.hover_bg_val; mask |= F_HOVER_BG; }
        if (o.has(F_ACTIVE_BG))  { active_bg_val = o.active_bg_val; mask |= F_ACTIVE_BG; }
    }
};

class StyleSheet {
public:
    void clear() { rules_.clear(); }

    void rule(std::string_view selector, const Style& s) {
        selector = trim(selector);
        if (selector.empty()) return;

        Pseudo pseudo = Pseudo::Base;
        if (ends_with(selector, ":hover")) {
            pseudo = Pseudo::Hover;
            selector = selector.substr(0, selector.size() - 6);
        } else if (ends_with(selector, ":active")) {
            pseudo = Pseudo::Active;
            selector = selector.substr(0, selector.size() - 7);
        }
        selector = trim(selector);
        WidgetId id = hash_id(selector, 2166136261u);

        for (auto& r : rules_) {
            if (r.id == id) {
                apply_pseudo(r, pseudo, s);
                return;
            }
        }
        RuleEntry entry{id, {}, {}, {}};
        apply_pseudo(entry, pseudo, s);
        rules_.push_back(entry);
    }

    void parse(std::string_view css) {
        size_t i = 0;
        const size_t n = css.size();
        while (i < n) {
            skip_ws_and_comments(css, i);
            if (i >= n) break;

            size_t brace_open = css.find('{', i);
            if (brace_open == std::string_view::npos) break;
            std::string_view selectors = trim(css.substr(i, brace_open - i));

            size_t brace_close = css.find('}', brace_open + 1);
            if (brace_close == std::string_view::npos) break;
            std::string_view body = css.substr(brace_open + 1, brace_close - brace_open - 1);
            i = brace_close + 1;

            Style parsed = parse_block(body);

            // Handle comma-separated selectors: ".a, .b"
            size_t pos = 0;
            while (pos < selectors.size()) {
                size_t comma = selectors.find(',', pos);
                std::string_view sel = (comma == std::string_view::npos)
                    ? selectors.substr(pos)
                    : selectors.substr(pos, comma - pos);
                rule(sel, parsed);
                if (comma == std::string_view::npos) break;
                pos = comma + 1;
            }
        }
    }

    // Resolve one or more space-separated classes (e.g. ".card .compact" or "btn primary").
    Style resolve(std::string_view class_list, bool hovered = false, bool active = false) const {
        Style out{};
        Style hover_over{};
        Style active_over{};

        size_t pos = 0;
        while (pos < class_list.size()) {
            while (pos < class_list.size() && std::isspace(static_cast<unsigned char>(class_list[pos]))) ++pos;
            if (pos >= class_list.size()) break;
            size_t end = pos;
            while (end < class_list.size() && !std::isspace(static_cast<unsigned char>(class_list[end]))) ++end;

            std::string_view tok = class_list.substr(pos, end - pos);
            pos = end;

            WidgetId id = hash_id(tok, 2166136261u);
            for (const auto& r : rules_) {
                if (r.id == id) {
                    out.merge(r.base);
                    if (hovered) hover_over.merge(r.hover);
                    if (active) active_over.merge(r.active);
                    break;
                }
            }
        }

        if (hovered) {
            if (out.has(Style::F_HOVER_BG)) out.bg(out.hover_bg_val);
            out.merge(hover_over);
        }
        if (active) {
            if (out.has(Style::F_ACTIVE_BG)) out.bg(out.active_bg_val);
            out.merge(active_over);
        }
        return out;
    }

private:
    enum class Pseudo : uint8_t { Base, Hover, Active };

    struct RuleEntry {
        WidgetId id = 0;
        Style base;
        Style hover;
        Style active;
    };

    static void apply_pseudo(RuleEntry& r, Pseudo p, const Style& s) {
        switch (p) {
            case Pseudo::Base:   r.base.merge(s);   break;
            case Pseudo::Hover:  r.hover.merge(s);  break;
            case Pseudo::Active: r.active.merge(s); break;
        }
    }

    static std::string_view trim(std::string_view s) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
        return s;
    }

    static bool ends_with(std::string_view s, std::string_view suffix) {
        return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
    }

    static bool eq_icase(std::string_view a, std::string_view b) {
        if (a.size() != b.size()) return false;
        for (size_t k = 0; k < a.size(); ++k) {
            if (std::tolower(static_cast<unsigned char>(a[k])) !=
                std::tolower(static_cast<unsigned char>(b[k]))) {
                return false;
            }
        }
        return true;
    }

    static void skip_ws_and_comments(std::string_view s, size_t& i) {
        while (i < s.size()) {
            if (std::isspace(static_cast<unsigned char>(s[i]))) {
                ++i;
            } else if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '*') {
                size_t end = s.find("*/", i + 2);
                i = (end == std::string_view::npos) ? s.size() : (end + 2);
            } else {
                break;
            }
        }
    }

    static bool parse_hex_color(std::string_view v, Color& out) {
        v = trim(v);
        if (v.empty() || v[0] != '#') return false;
        v.remove_prefix(1);

        auto hex_val = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };

        if (v.size() == 3) {
            int r = hex_val(v[0]), g = hex_val(v[1]), b = hex_val(v[2]);
            if (r < 0 || g < 0 || b < 0) return false;
            out = Color::from_rgba(r * 17, g * 17, b * 17, 255);
            return true;
        }
        if (v.size() == 6 || v.size() == 8) {
            uint8_t bytes[4] = {0, 0, 0, 255};
            for (size_t k = 0; k < v.size() / 2; ++k) {
                int hi = hex_val(v[k * 2]), lo = hex_val(v[k * 2 + 1]);
                if (hi < 0 || lo < 0) return false;
                bytes[k] = static_cast<uint8_t>((hi << 4) | lo);
            }
            out = Color::from_rgba(bytes[0], bytes[1], bytes[2], bytes[3]);
            return true;
        }
        return false;
    }

    static float parse_len(std::string_view v) {
        v = trim(v);
        if (eq_icase(v, "100%")) return -1.0f;
        if (eq_icase(v, "auto")) return 0.0f;
        char buf[32];
        size_t len = std::min(v.size(), sizeof(buf) - 1);
        for (size_t k = 0; k < len; ++k) buf[k] = v[k];
        buf[len] = '\0';
        return std::strtof(buf, nullptr);
    }

    static Style parse_block(std::string_view body) {
        Style s;
        size_t pos = 0;
        while (pos < body.size()) {
            size_t semi = body.find(';', pos);
            std::string_view decl = (semi == std::string_view::npos)
                ? body.substr(pos)
                : body.substr(pos, semi - pos);
            pos = (semi == std::string_view::npos) ? body.size() : (semi + 1);

            size_t colon = decl.find(':');
            if (colon == std::string_view::npos) continue;

            std::string_view prop = trim(decl.substr(0, colon));
            std::string_view val  = trim(decl.substr(colon + 1));
            if (prop.empty() || val.empty()) continue;

            Color c{};
            if (eq_icase(prop, "background") || eq_icase(prop, "background-color")) {
                if (parse_hex_color(val, c)) s.bg(c);
            } else if (eq_icase(prop, "color")) {
                if (parse_hex_color(val, c)) s.color(c);
            } else if (eq_icase(prop, "border-radius")) {
                s.radius(parse_len(val));
            } else if (eq_icase(prop, "border-width")) {
                s.border_w_val = parse_len(val);
                s.mask |= Style::F_BORDER_W;
            } else if (eq_icase(prop, "border-color")) {
                if (parse_hex_color(val, c)) {
                    s.border_col_val = c;
                    s.mask |= Style::F_BORDER_COL;
                }
            } else if (eq_icase(prop, "border")) {
                // e.g. "1px solid #EAEAEA" or "none"
                if (eq_icase(val, "none") || eq_icase(val, "0")) {
                    s.border(0.0f, Color{0});
                } else {
                    float bw = 1.0f;
                    Color bc{};
                    size_t p = 0;
                    while (p < val.size()) {
                        while (p < val.size() && std::isspace(static_cast<unsigned char>(val[p]))) ++p;
                        size_t e = p;
                        while (e < val.size() && !std::isspace(static_cast<unsigned char>(val[e]))) ++e;
                        std::string_view tok = val.substr(p, e - p);
                        p = e;
                        if (!tok.empty() && tok[0] == '#') {
                            parse_hex_color(tok, bc);
                        } else if (!tok.empty() && (std::isdigit(static_cast<unsigned char>(tok[0])) || tok[0] == '.')) {
                            bw = parse_len(tok);
                        }
                    }
                    s.border(bw, bc);
                }
            } else if (eq_icase(prop, "padding")) {
                float vals[4]{};
                int count = 0;
                size_t p = 0;
                while (p < val.size() && count < 4) {
                    while (p < val.size() && std::isspace(static_cast<unsigned char>(val[p]))) ++p;
                    size_t e = p;
                    while (e < val.size() && !std::isspace(static_cast<unsigned char>(val[e]))) ++e;
                    if (e > p) vals[count++] = parse_len(val.substr(p, e - p));
                    p = e;
                }
                if (count == 1) s.padding(vals[0]);
                else if (count == 2) s.padding(vals[0], vals[1]);
                else if (count == 4) s.padding(vals[0], vals[1], vals[2], vals[3]);
            } else if (eq_icase(prop, "gap")) {
                s.gap(parse_len(val));
            } else if (eq_icase(prop, "width")) {
                s.w(parse_len(val));
            } else if (eq_icase(prop, "height")) {
                s.h(parse_len(val));
            } else if (eq_icase(prop, "font-size")) {
                s.font_size(parse_len(val));
            } else if (eq_icase(prop, "font-scale")) {
                s.font_scale(parse_len(val));
            } else if (eq_icase(prop, "flex-direction")) {
                if (eq_icase(val, "row")) s.row();
                else if (eq_icase(val, "column")) s.col();
            }
        }
        return s;
    }

    std::vector<RuleEntry> rules_;
};

} // namespace cui
