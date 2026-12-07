#pragma once

#include <cui/cui.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace cui::compose {

// -----------------------------------------------------------------------------
// Constraints (Port of androidx.compose.ui.unit.Constraints)
// -----------------------------------------------------------------------------

struct Constraints {
    static constexpr float Infinity = 1e9f;

    float min_w = 0.0f;
    float max_w = Infinity;
    float min_h = 0.0f;
    float max_h = Infinity;

    constexpr bool has_bounded_w() const { return max_w < Infinity * 0.5f; }
    constexpr bool has_bounded_h() const { return max_h < Infinity * 0.5f; }
    constexpr bool has_fixed_w() const { return min_w == max_w; }
    constexpr bool has_fixed_h() const { return min_h == max_h; }
    constexpr bool is_zero() const { return max_w <= 0.0f || max_h <= 0.0f; }

    constexpr float constrain_w(float w) const {
        return std::clamp(w, min_w, max_w);
    }
    constexpr float constrain_h(float h) const {
        return std::clamp(h, min_h, max_h);
    }
    constexpr cui::Vec2 constrain(cui::Vec2 sz) const {
        return {constrain_w(sz.x), constrain_h(sz.y)};
    }

    constexpr Constraints copy_max_dimensions() const {
        return {0.0f, max_w, 0.0f, max_h};
    }

    constexpr Constraints offset(float dx, float dy) const {
        return {
            std::max(0.0f, min_w + dx),
            has_bounded_w() ? std::max(0.0f, max_w + dx) : Infinity,
            std::max(0.0f, min_h + dy),
            has_bounded_h() ? std::max(0.0f, max_h + dy) : Infinity
        };
    }

    static constexpr Constraints fixed(float w, float h) {
        return {w, w, h, h};
    }
    static constexpr Constraints fixed_width(float w) {
        return {w, w, 0.0f, Infinity};
    }
    static constexpr Constraints fixed_height(float h) {
        return {0.0f, Infinity, h, h};
    }
};

// -----------------------------------------------------------------------------
// Alignment (Port of androidx.compose.ui.Alignment / BiasAlignment)
// -----------------------------------------------------------------------------

struct HorizontalAlignment {
    float bias = -1.0f; // -1 = Start, 0 = CenterHorizontally, +1 = End

    constexpr float align(float size, float space, bool rtl = false) const {
        float center = (space - size) * 0.5f;
        float resolved = rtl ? -bias : bias;
        return std::round(center * (1.0f + resolved));
    }
};

struct VerticalAlignment {
    float bias = -1.0f; // -1 = Top, 0 = CenterVertically, +1 = Bottom

    constexpr float align(float size, float space) const {
        float center = (space - size) * 0.5f;
        return std::round(center * (1.0f + bias));
    }
};

struct Alignment {
    float h_bias = -1.0f;
    float v_bias = -1.0f;

    constexpr cui::Vec2 align(cui::Vec2 size, cui::Vec2 space, bool rtl = false) const {
        return {
            HorizontalAlignment{h_bias}.align(size.x, space.x, rtl),
            VerticalAlignment{v_bias}.align(size.y, space.y)
        };
    }

    // Standard 9 2D alignments
    static constexpr Alignment TopStart()     { return {-1.0f, -1.0f}; }
    static constexpr Alignment TopCenter()    { return { 0.0f, -1.0f}; }
    static constexpr Alignment TopEnd()       { return { 1.0f, -1.0f}; }
    static constexpr Alignment CenterStart()  { return {-1.0f,  0.0f}; }
    static constexpr Alignment Center()       { return { 0.0f,  0.0f}; }
    static constexpr Alignment CenterEnd()    { return { 1.0f,  0.0f}; }
    static constexpr Alignment BottomStart()  { return {-1.0f,  1.0f}; }
    static constexpr Alignment BottomCenter() { return { 0.0f,  1.0f}; }
    static constexpr Alignment BottomEnd()    { return { 1.0f,  1.0f}; }

    // 1D Horizontal
    static constexpr HorizontalAlignment Start()              { return {-1.0f}; }
    static constexpr HorizontalAlignment CenterHorizontally() { return { 0.0f}; }
    static constexpr HorizontalAlignment End()                { return { 1.0f}; }

    // 1D Vertical
    static constexpr VerticalAlignment Top()              { return {-1.0f}; }
    static constexpr VerticalAlignment CenterVertically() { return { 0.0f}; }
    static constexpr VerticalAlignment Bottom()           { return { 1.0f}; }
};

// -----------------------------------------------------------------------------
// Arrangement (Port of androidx.compose.foundation.layout.Arrangement)
// -----------------------------------------------------------------------------

enum class ArrangementKind : uint8_t {
    Start,
    End,
    Center,
    SpaceBetween,
    SpaceAround,
    SpaceEvenly,
    SpacedBy,
};

struct Arrangement {
    ArrangementKind kind = ArrangementKind::Start;
    float spacing = 0.0f;
    float align_bias = -1.0f; // used by SpacedBy

    static constexpr Arrangement Start()        { return {ArrangementKind::Start, 0.0f, -1.0f}; }
    static constexpr Arrangement End()          { return {ArrangementKind::End, 0.0f, 1.0f}; }
    static constexpr Arrangement Top()          { return Start(); }
    static constexpr Arrangement Bottom()       { return End(); }
    static constexpr Arrangement Center()       { return {ArrangementKind::Center, 0.0f, 0.0f}; }
    static constexpr Arrangement SpaceBetween() { return {ArrangementKind::SpaceBetween, 0.0f, -1.0f}; }
    static constexpr Arrangement SpaceAround()  { return {ArrangementKind::SpaceAround, 0.0f, 0.0f}; }
    static constexpr Arrangement SpaceEvenly()  { return {ArrangementKind::SpaceEvenly, 0.0f, 0.0f}; }

    static constexpr Arrangement spaced_by(float space, float bias = -1.0f) {
        return {ArrangementKind::SpacedBy, space, bias};
    }
    static constexpr Arrangement spaced_by(float space, HorizontalAlignment h) {
        return {ArrangementKind::SpacedBy, space, h.bias};
    }
    static constexpr Arrangement spaced_by(float space, VerticalAlignment v) {
        return {ArrangementKind::SpacedBy, space, v.bias};
    }

    // Exact port of Compose Arrangement.arrange(totalSize, sizes, outPositions, rtl)
    void arrange(float total_size, const float* sizes, size_t count, float* out_pos, bool rtl = false) const {
        if (count == 0) return;

        float consumed = 0.0f;
        for (size_t i = 0; i < count; ++i) consumed += sizes[i];

        switch (kind) {
            case ArrangementKind::Start: {
                if (!rtl) {
                    float cur = 0.0f;
                    for (size_t i = 0; i < count; ++i) {
                        out_pos[i] = cur;
                        cur += sizes[i];
                    }
                } else {
                    float cur = total_size;
                    for (size_t i = 0; i < count; ++i) {
                        cur -= sizes[i];
                        out_pos[i] = cur;
                    }
                }
                break;
            }
            case ArrangementKind::End: {
                if (!rtl) {
                    float cur = total_size - consumed;
                    for (size_t i = 0; i < count; ++i) {
                        out_pos[i] = cur;
                        cur += sizes[i];
                    }
                } else {
                    float cur = consumed;
                    for (size_t i = 0; i < count; ++i) {
                        cur -= sizes[i];
                        out_pos[i] = cur;
                    }
                }
                break;
            }
            case ArrangementKind::Center: {
                float cur = (total_size - consumed) * 0.5f;
                for (size_t i = 0; i < count; ++i) {
                    out_pos[i] = std::round(cur);
                    cur += sizes[i];
                }
                break;
            }
            case ArrangementKind::SpaceBetween: {
                float gap = count > 1 ? (total_size - consumed) / static_cast<float>(count - 1) : 0.0f;
                float cur = 0.0f;
                for (size_t i = 0; i < count; ++i) {
                    out_pos[i] = std::round(cur);
                    cur += sizes[i] + gap;
                }
                break;
            }
            case ArrangementKind::SpaceEvenly: {
                float gap = (total_size - consumed) / static_cast<float>(count + 1);
                float cur = gap;
                for (size_t i = 0; i < count; ++i) {
                    out_pos[i] = std::round(cur);
                    cur += sizes[i] + gap;
                }
                break;
            }
            case ArrangementKind::SpaceAround: {
                float gap = (total_size - consumed) / static_cast<float>(count);
                float cur = gap * 0.5f;
                for (size_t i = 0; i < count; ++i) {
                    out_pos[i] = std::round(cur);
                    cur += sizes[i] + gap;
                }
                break;
            }
            case ArrangementKind::SpacedBy: {
                if (!rtl) {
                    float cur = 0.0f;
                    float last_space = 0.0f;
                    for (size_t i = 0; i < count; ++i) {
                        out_pos[i] = cur;
                        last_space = std::min(spacing, std::max(0.0f, total_size - (cur + sizes[i])));
                        cur += sizes[i] + last_space;
                    }
                    float total_used = cur - last_space;
                    float free_space = total_size - total_used;
                    if (free_space > 0.0f) {
                        float shift = std::round(free_space * 0.5f * (1.0f + align_bias));
                        for (size_t i = 0; i < count; ++i) out_pos[i] += shift;
                    }
                } else {
                    float total_used = consumed + spacing * static_cast<float>(count > 1 ? count - 1 : 0);
                    float free_space = std::max(0.0f, total_size - total_used);
                    float shift = std::round(free_space * 0.5f * (1.0f - align_bias));
                    float cur = total_size - shift;
                    for (size_t i = 0; i < count; ++i) {
                        cur -= sizes[i];
                        out_pos[i] = cur;
                        cur -= spacing;
                    }
                }
                break;
            }
        }
    }
};

} // namespace cui::compose
