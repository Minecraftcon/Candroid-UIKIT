#pragma once

#include "hooks.hpp"
#include "icons.hpp"
#include "layout.hpp"
#include "modifiers.hpp"
#include "system_font.hpp"

#include <cui/cui.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace cui::compose {

struct PhysicsConfig {
    // Touch & gesture thresholds
    float touch_slop = 6.0f;
    float drawer_touch_slop = 8.0f;
    float drawer_velocity_threshold = 220.0f;

    // Scroll & fling physics
    float scroll_speed = 1.0f;
    float wheel_step = 24.0f;
    float scroll_friction = 4.5f;
    float overscroll_resistance = 0.35f;
    float overscroll_max = 80.0f;
    float overscroll_spring = 14.0f;

    // Drawer spring physics
    float drawer_stiffness = 260.0f;
    float drawer_damping = 32.25f;
    float drawer_settle_threshold = 0.45f;

    // Control animations
    float switch_speed = 18.0f;
    float slider_speed = 24.0f;

    // Input isolation
    bool drawer_blocks_background_input = true;
    bool single_gesture_lock = true;
};

class ComposeScope {
public:
    PhysicsConfig physics;
    // -------------------------------------------------------------------------
    // Importable Hooks Registration
    // -------------------------------------------------------------------------

    void install_hooks(const ImportableHooks* hooks) {
        if (!hooks) return;
        for (const auto* h : external_hooks_) {
            if (h == hooks) return;
        }
        external_hooks_.push_back(hooks);
    }

    void remove_hooks(const ImportableHooks* hooks) {
        external_hooks_.erase(
            std::remove(external_hooks_.begin(), external_hooks_.end(), hooks),
            external_hooks_.end()
        );
    }

    HookRuntime& runtime() { return hooks_; }
    void set_font(const SystemFontAtlas* font) { font_ = font; }

    struct TextureBindingEntry {
        size_t instance_index = 0;
        uint32_t tex_id = 0;
    };
    const std::vector<TextureBindingEntry>& texture_bindings() const { return tex_bindings_; }

    // Runtime hook shortcuts
    template <typename T, typename Factory>
    T& remember(std::string_view key, Factory&& factory) {
        return hooks_.remember<T>(key, std::forward<Factory>(factory));
    }

    template <typename T>
    MutableState<T>& remember_state(std::string_view key, T initial) {
        return hooks_.remember_state<T>(key, std::move(initial));
    }

    template <typename T, typename Calc>
    const T& derived_state_of(std::string_view key, uint64_t deps_hash, Calc&& calc) {
        return hooks_.derived_state_of<T>(key, deps_hash, std::forward<Calc>(calc));
    }

    void side_effect(std::function<void()> fn) { hooks_.side_effect(std::move(fn)); }

    template <typename SetupFn>
    void disposable_effect(std::string_view key, uint64_t dep_hash, SetupFn&& setup) {
        hooks_.disposable_effect(key, dep_hash, std::forward<SetupFn>(setup));
    }

    template <typename TaskFn>
    void launched_effect(std::string_view key, uint64_t dep_hash, TaskFn&& task,
                         std::function<void()> on_cancel = nullptr) {
        hooks_.launched_effect(key, dep_hash, std::forward<TaskFn>(task), std::move(on_cancel));
    }

    // -------------------------------------------------------------------------
    // Frame Lifecycle
    // -------------------------------------------------------------------------

    void begin(cui::Context& ui, float width, float height, float dt = 0.016f) {
        dl_ = &ui.draw_list();
        input_ = &ui.input();
        theme_ = &ui.theme;
        stylesheet_ = ui.stylesheet();
        root_w_ = width;
        root_h_ = height;
        dt_ = dt > 0.0001f ? dt : 0.016f;

        nodes_.clear();
        parent_stack_.clear();
        pending_clicks_.clear();
        tex_bindings_.clear();
        top_hit_node_ = -1;
        input_blocked_ = false;
        active_drawer_dragging_ = false;
        if (!input_->pointer_down) slider_dragging_ = false;

        hooks_.begin_frame();
        for (const auto* h : external_hooks_) {
            if (h->on_pointer_event) h->on_pointer_event(*input_);
            if (h->on_begin_compose) h->on_begin_compose(*this);
        }

        int root = alloc_node(NodeKind::Box, mod().fill_max_size());
        nodes_[root].box_align = Alignment::TopStart();
        parent_stack_.push_back(root);
    }

    void end() {
        if (nodes_.empty()) return;
        measure_node(0, Constraints::fixed(root_w_, root_h_));
        place_and_draw(0, 0.0f, 0.0f, 1.0f, {0.0f, 0.0f, root_w_, root_h_});

        if (top_hit_node_ >= 0 && input_->pointer_released) {
            auto& n = nodes_[top_hit_node_];
            if (n.mod.has_click && n.mod.on_click) n.mod.on_click();
        }

        hooks_.end_frame();
        for (const auto* h : external_hooks_) {
            if (h->on_end_compose) h->on_end_compose(*this);
        }
    }

    // -------------------------------------------------------------------------
    // Layout Composables (Column, Row, Box, Spacer)
    // -------------------------------------------------------------------------

    template <typename ContentFn>
    void Column(Modifier m, Arrangement arr, HorizontalAlignment align, ContentFn&& content) {
        int idx = alloc_node(NodeKind::Column, std::move(m));
        nodes_[idx].arrangement = arr;
        nodes_[idx].h_align = align;
        push_and_run(idx, std::forward<ContentFn>(content));
    }

    template <typename ContentFn>
    void Column(Modifier m, ContentFn&& content) {
        Column(std::move(m), Arrangement::Top(), Alignment::Start(), std::forward<ContentFn>(content));
    }

    template <typename ContentFn>
    void Row(Modifier m, Arrangement arr, VerticalAlignment align, ContentFn&& content) {
        int idx = alloc_node(NodeKind::Row, std::move(m));
        nodes_[idx].arrangement = arr;
        nodes_[idx].v_align = align;
        push_and_run(idx, std::forward<ContentFn>(content));
    }

    template <typename ContentFn>
    void Row(Modifier m, ContentFn&& content) {
        Row(std::move(m), Arrangement::Start(), Alignment::Top(), std::forward<ContentFn>(content));
    }

    template <typename ContentFn>
    void Box(Modifier m, Alignment content_align, bool propagate_min, ContentFn&& content) {
        int idx = alloc_node(NodeKind::Box, std::move(m));
        nodes_[idx].box_align = content_align;
        nodes_[idx].propagate_min = propagate_min;
        push_and_run(idx, std::forward<ContentFn>(content));
    }

    template <typename ContentFn>
    void Box(Modifier m, ContentFn&& content) {
        Box(std::move(m), Alignment::TopStart(), false, std::forward<ContentFn>(content));
    }

    void Spacer(Modifier m) {
        alloc_node(NodeKind::Spacer, std::move(m));
    }

    // -------------------------------------------------------------------------
    // Foundation & Material-like Widgets
    // -------------------------------------------------------------------------

    void Text(std::string_view text, Modifier m = {}, cui::Color color = cui::Color{0}, float font_scale = 0.0f) {
        int idx = alloc_node(NodeKind::Text, std::move(m));
        auto& n = nodes_[idx];
        n.text = std::string(text);
        n.fg_color = color.rgba != 0 ? color : (n.has_css_fg ? n.css_fg : theme_->text);
        n.font_scale = font_scale > 0.0f ? font_scale : (n.has_css_font ? n.css_font : theme_->font_scale);
    }

    template <typename ContentFn>
    void Surface(Modifier m, cui::Color color, float radius, cui::Color border_col, float border_w, ContentFn&& content) {
        if (!m.has_bg) m.background(color, radius);
        if (!m.has_border && border_w > 0.0f) m.border(border_w, border_col, radius);
        Box(std::move(m), Alignment::TopStart(), false, std::forward<ContentFn>(content));
    }

    template <typename ContentFn>
    void Card(Modifier m, ContentFn&& content) {
        if (!m.has_bg) m.background(theme_->surface, theme_->radius);
        if (!m.has_border) m.border(theme_->border_width, theme_->border, theme_->radius);
        if (m.padding.left == 0 && m.padding.top == 0 && m.padding.right == 0 && m.padding.bottom == 0) {
            m.padding_all(theme_->padding);
        }
        Column(std::move(m), Arrangement::spaced_by(theme_->spacing), Alignment::Start(), std::forward<ContentFn>(content));
    }

    void Button(std::string_view label, std::function<void()> on_click, Modifier m = {}, bool primary = true) {
        if (!m.has_bg) m.background(primary ? theme_->accent : theme_->surface, theme_->btn_radius);
        if (!primary && !m.has_border) m.border(theme_->border_width, theme_->border, theme_->btn_radius);
        if (m.padding.left == 0 && m.padding.right == 0) m.padding_hv(theme_->padding, 10.0f);
        m.clickable(std::move(on_click));

        cui::Color fg = primary ? theme_->accent_text : theme_->text;
        float fs = 0.0f;
        if (m.has_inline_style) {
            if (m.inline_style.has(cui::Style::F_COLOR)) fg = m.inline_style.color_val;
            if (m.inline_style.has(cui::Style::F_FONT_SCALE)) fs = m.inline_style.font_scale_val;
        } else if (!m.css_classes.empty() && stylesheet_) {
            cui::Style cs = stylesheet_->resolve(m.css_classes);
            if (cs.has(cui::Style::F_COLOR)) fg = cs.color_val;
            if (cs.has(cui::Style::F_FONT_SCALE)) fs = cs.font_scale_val;
        }

        Box(std::move(m), Alignment::Center(), false, [&]() {
            Text(label, {}, fg, fs);
        });
    }

    void Switch(bool checked, std::function<void(bool)> on_checked_change, Modifier m = {}) {
        m.size(44.0f, 24.0f);
        m.clickable([checked, cb = std::move(on_checked_change)]() {
            if (cb) cb(!checked);
        });
        int idx = alloc_node(NodeKind::Switch, std::move(m));
        nodes_[idx].checked = checked;
        nodes_[idx].anim_key = "sw_" + std::to_string(idx);
    }

    struct SliderState {
        bool dragging = false;
        float visual_t = -1.0f;
    };

    void Slider(float value, std::function<void(float)> on_value_change,
                float min_v = 0.0f, float max_v = 1.0f, Modifier m = {}) {
        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        m.set_height(24.0f);
        int idx = alloc_node(NodeKind::Slider, std::move(m));
        auto& n = nodes_[idx];
        n.slider_val = value;
        n.slider_min = min_v;
        n.slider_max = max_v;
        n.on_slider_change = std::move(on_value_change);
        n.anim_key = "sl_" + std::to_string(idx);
    }

    void LinearProgressIndicator(float progress, Modifier m = {}) {
        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        if (m.height < 0.0f) m.set_height(8.0f);
        int idx = alloc_node(NodeKind::Progress, std::move(m));
        nodes_[idx].slider_val = std::clamp(progress, 0.0f, 1.0f);
    }

    // -------------------------------------------------------------------------
    // Universal Icons & Images (VectorIcon, SVG, RGBA Texture2D)
    // -------------------------------------------------------------------------

    void Icon(const VectorIcon& vec, float size_dp = 18.0f,
              cui::Color tint = cui::Color{0}, Modifier m = {}) {
        if (m.width < 0.0f) m.set_width(size_dp);
        if (m.height < 0.0f) m.set_height(size_dp);
        int idx = alloc_node(NodeKind::Icon, std::move(m));
        auto& n = nodes_[idx];
        n.fg_color = tint.rgba != 0 ? tint : theme_->text;
        n.vec_icon = vec;
        n.icon_px = std::max(32, static_cast<int>(std::round(size_dp * 2.5f)));
    }

    void IconSvg(std::string_view svg_xml, float size_dp = 18.0f,
                 cui::Color tint = cui::Color{0}, Modifier m = {}) {
        uint64_t h = cui::hash_id(svg_xml);
        std::string key = "svg_" + std::to_string(h);
        const VectorIcon& cached = hooks_.remember<VectorIcon>(key, [&]() {
            return parse_svg(svg_xml);
        });
        Icon(cached, size_dp, tint, std::move(m));
    }

    void Image(Texture2D tex, float width_dp, float height_dp, float radius = 0.0f,
               cui::Color tint = cui::Color::hex(0xFFFFFF), Modifier m = {}) {
        if (m.width < 0.0f) m.set_width(width_dp);
        if (m.height < 0.0f) m.set_height(height_dp);
        int idx = alloc_node(NodeKind::Image, std::move(m));
        auto& n = nodes_[idx];
        n.image_tex = tex;
        n.fg_color = tint;
        n.bg_radius_override = radius;
    }

    struct DrawerState {
        bool is_open = false;
        float progress = 0.0f;
        float velocity = 0.0f; // progress/sec
        bool tracking = false;
        bool dragging = false;
        bool suppress_scrim_click = false;
        float down_x = 0.0f;
        float down_y = 0.0f;
        float last_x = 0.0f;
        float start_progress = 0.0f;

        void open() { is_open = true; }
        void close() { is_open = false; }
        void toggle() { is_open = !is_open; }
    };

    template <typename DrawerContentFn, typename ContentFn>
    void ModalNavigationDrawer(std::string_view id, DrawerState& state, float drawer_width,
                               Modifier m, DrawerContentFn&& drawer_content, ContentFn&& content) {
        update_drawer_physics(state, drawer_width);
        (void)id;

        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        if (m.height < 0.0f && m.fill_h_fraction <= 0.0f) m.fill_max_height();

        Box(std::move(m), Alignment::TopStart(), false, [&]() {
            bool block_bg = physics.drawer_blocks_background_input &&
                            (state.is_open || state.progress > 0.005f || state.dragging);
            Box(mod().fill_max_size().block_input(block_bg),
                Alignment::TopStart(), false, std::forward<ContentFn>(content));

            if (state.progress > 0.005f || state.is_open) {
                uint8_t scrim_a = static_cast<uint8_t>(std::round(115.0f * state.progress));
                Modifier scrim_mod = mod().fill_max_size()
                                          .background(cui::Color::from_rgba(0, 0, 0, scrim_a))
                                          .z_index(10.0f);
                if (state.is_open && !state.dragging && !state.suppress_scrim_click) {
                    scrim_mod.clickable([&state]() { state.close(); });
                }
                Box(std::move(scrim_mod), []() {});

                float dx = -drawer_width * (1.0f - state.progress);
                Box(mod().set_width(drawer_width)
                         .fill_max_height()
                         .offset(dx, 0.0f)
                         .z_index(11.0f)
                         .background(theme_->surface, 0.0f)
                         .border(theme_->border_width, theme_->border, 0.0f)
                         .clip()
                         .clickable([]() {}),
                    Alignment::TopStart(), false, std::forward<DrawerContentFn>(drawer_content));
            }
        });
    }

    template <typename DrawerContentFn, typename ContentFn>
    void DismissibleNavigationDrawer(std::string_view id, DrawerState& state, float drawer_width,
                                     Modifier m, DrawerContentFn&& drawer_content, ContentFn&& content) {
        update_drawer_physics(state, drawer_width);
        (void)id;

        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        if (m.height < 0.0f && m.fill_h_fraction <= 0.0f) m.fill_max_height();

        Box(std::move(m), Alignment::TopStart(), false, [&]() {
            float shift = drawer_width * state.progress;
            Box(mod().fill_max_size().offset(shift, 0.0f),
                Alignment::TopStart(), false, std::forward<ContentFn>(content));

            if (state.progress > 0.005f || state.is_open) {
                float dx = -drawer_width * (1.0f - state.progress);
                Box(mod().set_width(drawer_width)
                         .fill_max_height()
                         .offset(dx, 0.0f)
                         .z_index(10.0f)
                         .background(theme_->surface, 0.0f)
                         .border(theme_->border_width, theme_->border, 0.0f)
                         .clip(),
                    Alignment::TopStart(), false, std::forward<DrawerContentFn>(drawer_content));
            }
        });
    }

    // -------------------------------------------------------------------------
    // LazyColumn (Port of compose.foundation.lazy.LazyColumn virtualization)
    // -------------------------------------------------------------------------

    struct LazyState {
        float scroll_y = 0.0f;
        float content_h = 0.0f;
        float avg_item_h = 48.0f;
        float velocity_y = 0.0f;
        bool dragging = false;
        bool slop_passed = false;
        float down_y = 0.0f;
        float last_y = 0.0f;
    };

    template <typename ItemBuilder>
    void LazyColumn(std::string_view id, int item_count, Modifier m, Arrangement arr, ItemBuilder&& builder) {
        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        if (m.height < 0.0f && m.fill_h_fraction <= 0.0f) m.fill_max_height();
        m.clip(m.has_bg ? m.bg_radius : (m.has_border ? m.border_radius : theme_->radius));

        int idx = alloc_node(NodeKind::LazyColumn, std::move(m));
        auto& st = hooks_.remember<LazyState>(id, []() { return LazyState{}; });
        nodes_[idx].lazy_state = &st;
        nodes_[idx].lazy_count = item_count;
        nodes_[idx].arrangement = arr;

        // Estimate visible window [first .. last] using cached avg_item_h and viewport height
        float est_view_h = nodes_[idx].mod.height > 0.0f ? nodes_[idx].mod.height : root_h_;
        float stride = std::max(16.0f, st.avg_item_h + arr.spacing);
        int first = std::max(0, static_cast<int>(std::floor(st.scroll_y / stride)) - 2);
        int visible_est = static_cast<int>(std::ceil(est_view_h / stride)) + 4;
        int last = std::min(item_count - 1, first + visible_est);

        nodes_[idx].lazy_first = first;
        nodes_[idx].lazy_last = last;
        nodes_[idx].lazy_stride = stride;

        parent_stack_.push_back(idx);
        for (int i = first; i <= last; ++i) {
            builder(i);
        }
        parent_stack_.pop_back();
    }

private:
    enum class NodeKind : uint8_t {
        Box,
        Column,
        Row,
        Spacer,
        Text,
        Switch,
        Slider,
        Progress,
        Icon,
        Image,
        LazyColumn,
    };

    struct Node {
        NodeKind kind = NodeKind::Box;
        cui::WidgetId id = 0;
        Modifier mod{};

        Arrangement arrangement{};
        HorizontalAlignment h_align = Alignment::Start();
        VerticalAlignment v_align = Alignment::Top();
        Alignment box_align = Alignment::TopStart();
        bool propagate_min = false;

        // CSS resolved hints
        bool has_css_fg = false;
        cui::Color css_fg{};
        bool has_css_font = false;
        float css_font = 2.0f;

        // Widget payloads
        std::string text;
        std::string wrapped_text;
        std::string anim_key;
        cui::Color fg_color{};
        float font_scale = 2.0f;
        bool checked = false;
        float slider_val = 0.0f;
        float slider_min = 0.0f;
        float slider_max = 1.0f;
        std::function<void(float)> on_slider_change;

        // LazyColumn
        LazyState* lazy_state = nullptr;
        int lazy_count = 0;
        int lazy_first = 0;
        int lazy_last = -1;
        float lazy_stride = 48.0f;

        // Icon / Image
        VectorIcon vec_icon{};
        int icon_px = 48;
        Texture2D image_tex{};
        float bg_radius_override = 0.0f;

        // Measure / Place results
        float measured_w = 0.0f;
        float measured_h = 0.0f;
        float rel_x = 0.0f;
        float rel_y = 0.0f;

        std::vector<int> children;
    };

    int alloc_node(NodeKind kind, Modifier m) {
        int idx = static_cast<int>(nodes_.size());
        Node n;
        n.kind = kind;
        n.id = static_cast<cui::WidgetId>(idx + 1);
        n.mod = std::move(m);
        resolve_css_into_modifier(n);
        nodes_.push_back(std::move(n));
        if (!parent_stack_.empty()) {
            nodes_[parent_stack_.back()].children.push_back(idx);
        }
        return idx;
    }

    void resolve_css_into_modifier(Node& n) {
        cui::Style s;
        if (!n.mod.css_classes.empty() && stylesheet_) {
            s.merge(stylesheet_->resolve(n.mod.css_classes));
        }
        if (n.mod.has_inline_style) {
            s.merge(n.mod.inline_style);
        }
        if (s.mask == 0) return;

        if (s.has(cui::Style::F_BG) && !n.mod.has_bg) {
            n.mod.background(s.bg_val, s.has(cui::Style::F_RADIUS) ? s.radius_val : 0.0f);
        }
        if (s.has(cui::Style::F_BORDER_W) && !n.mod.has_border) {
            n.mod.border(s.border_w_val, s.border_col_val, s.has(cui::Style::F_RADIUS) ? s.radius_val : 0.0f);
        }
        if (s.has(cui::Style::F_PADDING) &&
            n.mod.padding.left == 0 && n.mod.padding.top == 0 &&
            n.mod.padding.right == 0 && n.mod.padding.bottom == 0) {
            n.mod.padding = s.padding_val;
        }
        if (s.has(cui::Style::F_WIDTH) && n.mod.width < 0.0f) {
            if (s.width_val < 0.0f) n.mod.fill_max_width();
            else if (s.width_val > 0.0f) n.mod.set_width(s.width_val);
        }
        if (s.has(cui::Style::F_HEIGHT) && n.mod.height < 0.0f) {
            if (s.height_val < 0.0f) n.mod.fill_max_height();
            else if (s.height_val > 0.0f) n.mod.set_height(s.height_val);
        }
        if (s.has(cui::Style::F_COLOR)) {
            n.has_css_fg = true;
            n.css_fg = s.color_val;
        }
        if (s.has(cui::Style::F_FONT_SCALE)) {
            n.has_css_font = true;
            n.css_font = s.font_scale_val;
        }
    }

    template <typename ContentFn>
    void push_and_run(int idx, ContentFn&& content) {
        parent_stack_.push_back(idx);
        content();
        parent_stack_.pop_back();
    }

    Constraints apply_modifier_constraints(const Modifier& m, Constraints c) const {
        Constraints out = c;
        if (m.fill_w_fraction > 0.0f && c.has_bounded_w()) {
            float fw = c.max_w * m.fill_w_fraction;
            out.min_w = c.constrain_w(fw);
            out.max_w = out.min_w;
        } else if (m.width >= 0.0f) {
            float fw = c.constrain_w(m.width);
            out.min_w = fw;
            out.max_w = fw;
        }
        if (m.fill_h_fraction > 0.0f && c.has_bounded_h()) {
            float fh = c.max_h * m.fill_h_fraction;
            out.min_h = c.constrain_h(fh);
            out.max_h = out.min_h;
        } else if (m.height >= 0.0f) {
            float fh = c.constrain_h(m.height);
            out.min_h = fh;
            out.max_h = fh;
        }
        return out;
    }

    cui::Vec2 measure_node(int idx, Constraints incoming) {
        Node& n = nodes_[idx];
        Constraints c = apply_modifier_constraints(n.mod, incoming);
        float pad_h = n.mod.padding.left + n.mod.padding.right;
        float pad_v = n.mod.padding.top + n.mod.padding.bottom;
        Constraints inner_c = c.offset(-pad_h, -pad_v);

        cui::Vec2 content_sz{0.0f, 0.0f};

        switch (n.kind) {
            case NodeKind::Spacer:
                content_sz = {inner_c.min_w, inner_c.min_h};
                break;

            case NodeKind::Text: {
                float avail_w = inner_c.has_bounded_w() ? inner_c.max_w : Constraints::Infinity;
                n.wrapped_text = wrap_text(n.text, avail_w, n.font_scale, font_);
                cui::Vec2 tsz = font_ ? font_->measure_text(n.wrapped_text, n.font_scale)
                                      : cui::DrawList::measure_text(n.wrapped_text, n.font_scale);
                content_sz = {inner_c.constrain_w(tsz.x), inner_c.constrain_h(tsz.y)};
                break;
            }

            case NodeKind::Switch:
                content_sz = {inner_c.constrain_w(44.0f), inner_c.constrain_h(24.0f)};
                break;

            case NodeKind::Slider:
                content_sz = {inner_c.has_bounded_w() ? inner_c.max_w : 180.0f, 24.0f};
                break;

            case NodeKind::Progress:
                content_sz = {inner_c.has_bounded_w() ? inner_c.max_w : 180.0f, 8.0f};
                break;

            case NodeKind::Icon:
            case NodeKind::Image:
                content_sz = {inner_c.constrain_w(18.0f), inner_c.constrain_h(18.0f)};
                break;

            case NodeKind::Box:
                content_sz = measure_box(idx, inner_c);
                break;

            case NodeKind::Column:
                content_sz = measure_row_col(idx, inner_c, true);
                break;

            case NodeKind::Row:
                content_sz = measure_row_col(idx, inner_c, false);
                break;

            case NodeKind::LazyColumn:
                content_sz = measure_lazy_column(idx, inner_c);
                break;
        }

        n.measured_w = c.constrain_w(content_sz.x + pad_h);
        n.measured_h = c.constrain_h(content_sz.y + pad_v);
        return {n.measured_w, n.measured_h};
    }

    cui::Vec2 measure_box(int idx, Constraints c) {
        Node& box = nodes_[idx];
        if (box.children.empty()) return {c.min_w, c.min_h};

        Constraints child_c = box.propagate_min ? c : c.copy_max_dimensions();
        float max_w = c.min_w;
        float max_h = c.min_h;
        bool has_match_parent = false;

        for (int ci : box.children) {
            if (nodes_[ci].mod.match_parent) {
                has_match_parent = true;
                continue;
            }
            cui::Vec2 sz = measure_node(ci, child_c);
            max_w = std::max(max_w, sz.x);
            max_h = std::max(max_h, sz.y);
        }

        float box_w = c.constrain_w(max_w);
        float box_h = c.constrain_h(max_h);

        if (has_match_parent) {
            Constraints fixed_c = Constraints::fixed(box_w, box_h);
            for (int ci : box.children) {
                if (nodes_[ci].mod.match_parent) measure_node(ci, fixed_c);
            }
        }

        for (int ci : box.children) {
            Node& ch = nodes_[ci];
            Alignment a = ch.mod.has_box_align ? ch.mod.box_align : box.box_align;
            cui::Vec2 pos = a.align({ch.measured_w, ch.measured_h}, {box_w, box_h});
            ch.rel_x = box.mod.padding.left + pos.x;
            ch.rel_y = box.mod.padding.top + pos.y;
        }
        return {box_w, box_h};
    }

    cui::Vec2 measure_row_col(int idx, Constraints c, bool is_col) {
        Node& parent = nodes_[idx];
        const size_t n = parent.children.size();
        if (n == 0) return {c.min_w, c.min_h};

        float main_min = is_col ? c.min_h : c.min_w;
        float main_max = is_col ? c.max_h : c.max_w;
        float cross_min = is_col ? c.min_w : c.min_h;
        float cross_max = is_col ? c.max_w : c.max_h;
        bool has_bounded_main = main_max < Constraints::Infinity * 0.5f;
        float spacing = parent.arrangement.kind == ArrangementKind::SpacedBy ? parent.arrangement.spacing : 0.0f;

        float fixed_space = 0.0f;
        float cross_space = cross_min;
        float total_weight = 0.0f;
        size_t weight_count = 0;

        // Pass 1: unweighted children
        for (size_t i = 0; i < n; ++i) {
            int ci = parent.children[i];
            float w = nodes_[ci].mod.weight_val;
            if (w > 0.0f) {
                total_weight += w;
                ++weight_count;
                continue;
            }
            float rem = has_bounded_main ? std::max(0.0f, main_max - fixed_space) : Constraints::Infinity;
            Constraints cc = is_col ? Constraints{0.0f, cross_max, 0.0f, rem}
                                    : Constraints{0.0f, rem, 0.0f, cross_max};
            cui::Vec2 sz = measure_node(ci, cc);
            float child_main = is_col ? sz.y : sz.x;
            float child_cross = is_col ? sz.x : sz.y;
            float gap = (i + 1 < n) ? spacing : 0.0f;
            fixed_space += child_main + gap;
            cross_space = std::max(cross_space, child_cross);
        }

        // Pass 2: weighted children
        if (weight_count > 0) {
            float target = has_bounded_main ? main_max : main_min;
            float remaining = std::max(0.0f, target - fixed_space - spacing * static_cast<float>(weight_count > 0 ? weight_count - 1 : 0));
            float unit = total_weight > 0.0f ? (remaining / total_weight) : 0.0f;
            for (size_t i = 0; i < n; ++i) {
                int ci = parent.children[i];
                float w = nodes_[ci].mod.weight_val;
                if (w <= 0.0f) continue;
                float alloc_main = std::max(0.0f, std::round(unit * w));
                float min_m = nodes_[ci].mod.weight_fill ? alloc_main : 0.0f;
                Constraints cc = is_col ? Constraints{0.0f, cross_max, min_m, alloc_main}
                                        : Constraints{min_m, alloc_main, 0.0f, cross_max};
                cui::Vec2 sz = measure_node(ci, cc);
                fixed_space += (is_col ? sz.y : sz.x);
                cross_space = std::max(cross_space, is_col ? sz.x : sz.y);
            }
        }

        // Compute layout sizes
        float total_main = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            int ci = parent.children[i];
            total_main += (is_col ? nodes_[ci].measured_h : nodes_[ci].measured_w);
        }
        if (n > 1) total_main += spacing * static_cast<float>(n - 1);

        float layout_main = std::clamp(total_main, main_min, main_max);
        float layout_cross = std::clamp(cross_space, cross_min, cross_max);

        std::vector<float> sizes(n);
        std::vector<float> positions(n);
        for (size_t i = 0; i < n; ++i) {
            int ci = parent.children[i];
            sizes[i] = is_col ? nodes_[ci].measured_h : nodes_[ci].measured_w;
        }
        parent.arrangement.arrange(layout_main, sizes.data(), n, positions.data());

        for (size_t i = 0; i < n; ++i) {
            Node& ch = nodes_[parent.children[i]];
            if (is_col) {
                HorizontalAlignment ha = ch.mod.has_cross_h_align ? ch.mod.cross_h_align : parent.h_align;
                ch.rel_x = parent.mod.padding.left + ha.align(ch.measured_w, layout_cross);
                ch.rel_y = parent.mod.padding.top + positions[i];
            } else {
                VerticalAlignment va = ch.mod.has_cross_v_align ? ch.mod.cross_v_align : parent.v_align;
                ch.rel_x = parent.mod.padding.left + positions[i];
                ch.rel_y = parent.mod.padding.top + va.align(ch.measured_h, layout_cross);
            }
        }

        return is_col ? cui::Vec2{layout_cross, layout_main} : cui::Vec2{layout_main, layout_cross};
    }

    cui::Vec2 measure_lazy_column(int idx, Constraints c) {
        Node& lc = nodes_[idx];
        float view_w = c.has_bounded_w() ? c.max_w : 300.0f;
        float view_h = c.has_bounded_h() ? c.max_h : 300.0f;
        float spacing = lc.arrangement.kind == ArrangementKind::SpacedBy ? lc.arrangement.spacing : 0.0f;

        float sum_h = 0.0f;
        int measured_cnt = 0;
        for (int ci : lc.children) {
            cui::Vec2 sz = measure_node(ci, Constraints{0.0f, std::max(0.0f, view_w - 8.0f), 0.0f, Constraints::Infinity});
            sum_h += sz.y;
            ++measured_cnt;
        }

        if (lc.lazy_state && measured_cnt > 0) {
            lc.lazy_state->avg_item_h = sum_h / static_cast<float>(measured_cnt);
            lc.lazy_state->content_h = static_cast<float>(lc.lazy_count) * (lc.lazy_state->avg_item_h + spacing);
        }

        float cur_y = static_cast<float>(lc.lazy_first) * lc.lazy_stride - (lc.lazy_state ? lc.lazy_state->scroll_y : 0.0f);
        for (int ci : lc.children) {
            Node& ch = nodes_[ci];
            ch.rel_x = lc.mod.padding.left;
            ch.rel_y = lc.mod.padding.top + cur_y;
            cur_y += ch.measured_h + spacing;
        }

        return {c.constrain_w(view_w), c.constrain_h(view_h)};
    }

    void place_and_draw(int idx, float parent_x, float parent_y, float parent_alpha, cui::Rect clip_rect) {
        Node& n = nodes_[idx];
        float x = parent_x + n.rel_x + n.mod.offset_x + n.mod.layer.translation_x;
        float y = parent_y + n.rel_y + n.mod.offset_y + n.mod.layer.translation_y;
        float alpha = parent_alpha * n.mod.layer.alpha;
        cui::Rect rect{x, y, n.measured_w, n.measured_h};

        if (n.mod.layer.clip) {
            dl_->push_clip(rect);
            clip_rect = clip_rect.intersect(rect);
        }

        DrawScope ds(*dl_, rect, alpha);
        for (const auto* h : external_hooks_) {
            if (h->on_before_draw) h->on_before_draw(ds, n.id);
        }

        if (n.mod.has_bg || n.mod.has_border) {
            cui::Color bg = n.mod.has_bg ? n.mod.bg_color : cui::Color{0};
            cui::Color bc = n.mod.has_border ? n.mod.border_color : cui::Color{0};
            float bw = n.mod.has_border ? n.mod.border_width : 0.0f;
            float rad = n.mod.has_bg ? n.mod.bg_radius : n.mod.border_radius;
            ds.draw_round_rect(bg, rad, bc, bw);
        }

        if (n.mod.draw_behind_fn) n.mod.draw_behind_fn(ds);

        bool prev_blocked = input_blocked_;
        if (n.mod.block_child_input) input_blocked_ = true;

        // Hit-test clickable & interactive controls
        bool pointer_in = !input_blocked_ &&
                          clip_rect.contains(input_->pointer_pos) &&
                          rect.contains(input_->pointer_pos);
        if (n.mod.has_click && pointer_in) {
            top_hit_node_ = idx;
        }

        switch (n.kind) {
            case NodeKind::Text: {
                std::string_view tv = n.wrapped_text.empty() ? std::string_view(n.text) : std::string_view(n.wrapped_text);
                if (font_ && font_->loaded()) {
                    font_->emit_text(ds.raw_draw_list(),
                                     {rect.x + n.mod.padding.left, rect.y + n.mod.padding.top},
                                     tv, ds.apply_alpha(n.fg_color), n.font_scale);
                } else {
                    ds.draw_text(tv, n.fg_color, n.font_scale, {n.mod.padding.left, n.mod.padding.top});
                }
                break;
            }

            case NodeKind::Switch: {
                float target_t = n.checked ? 1.0f : 0.0f;
                float& anim_t = hooks_.remember<float>(n.anim_key, [&]() { return target_t; });
                anim_t += (target_t - anim_t) * (1.0f - std::exp(-physics.switch_speed * dt_));
                if (std::abs(target_t - anim_t) < 0.005f) anim_t = target_t;

                cui::Color off_c = theme_->border_strong;
                cui::Color on_c  = theme_->accent;
                auto lerp_u8 = [&](uint8_t a, uint8_t b) -> uint8_t {
                    return static_cast<uint8_t>(std::round(a + (b - a) * anim_t));
                };
                cui::Color track_c = cui::Color::from_rgba(
                    lerp_u8(off_c.r(), on_c.r()),
                    lerp_u8(off_c.g(), on_c.g()),
                    lerp_u8(off_c.b(), on_c.b()),
                    lerp_u8(off_c.a(), on_c.a())
                );
                ds.draw_round_rect(track_c, 12.0f);
                float kx = 12.0f + anim_t * (rect.w - 24.0f);
                ds.draw_circle(theme_->surface, 9.0f, {kx, rect.h * 0.5f});
                break;
            }

            case NodeKind::Slider: {
                auto& sst = hooks_.remember<SliderState>(n.anim_key, []() { return SliderState{}; });
                cui::Rect hit_r = rect.inset(-8.0f);
                bool gesture_locked = physics.single_gesture_lock && active_drawer_dragging_;
                bool hit = !input_blocked_ && !gesture_locked &&
                           clip_rect.contains(input_->pointer_pos) && hit_r.contains(input_->pointer_pos);
                if (input_blocked_ || gesture_locked) {
                    sst.dragging = false;
                } else if (input_->pointer_pressed && hit) {
                    sst.dragging = true;
                    slider_dragging_ = true;
                } else if (!input_->pointer_down) {
                    sst.dragging = false;
                }

                if (sst.dragging && input_->pointer_down && n.on_slider_change && n.slider_max > n.slider_min) {
                    float t = std::clamp((input_->pointer_pos.x - rect.x) / std::max(1.0f, rect.w), 0.0f, 1.0f);
                    n.on_slider_change(n.slider_min + t * (n.slider_max - n.slider_min));
                    sst.visual_t = t;
                }

                float target_t = (n.slider_max > n.slider_min)
                    ? std::clamp((n.slider_val - n.slider_min) / (n.slider_max - n.slider_min), 0.0f, 1.0f)
                    : 0.0f;
                if (sst.visual_t < 0.0f) sst.visual_t = target_t;
                sst.visual_t += (target_t - sst.visual_t) * (1.0f - std::exp(-physics.slider_speed * dt_));

                float t = sst.visual_t;
                ds.draw_round_rect(theme_->border, 3.0f, cui::Color{0}, 0.0f, {0.0f, 9.0f}, {rect.w, 6.0f});
                if (t > 0.0f) {
                    ds.draw_round_rect(theme_->accent, 3.0f, cui::Color{0}, 0.0f, {0.0f, 9.0f}, {rect.w * t, 6.0f});
                }
                if (sst.dragging) {
                    ds.draw_circle(theme_->accent.with_alpha(40), 16.0f, {rect.w * t, 12.0f});
                }
                ds.draw_circle(theme_->surface, 9.0f, {rect.w * t, 12.0f}, theme_->accent, 2.0f);
                break;
            }

            case NodeKind::Progress: {
                ds.draw_round_rect(theme_->border, rect.h * 0.5f);
                if (n.slider_val > 0.0f) {
                    ds.draw_round_rect(theme_->accent, rect.h * 0.5f, cui::Color{0}, 0.0f, {0.0f, 0.0f}, {rect.w * n.slider_val, rect.h});
                }
                break;
            }

            case NodeKind::Icon: {
                Texture2D tex = resolve_vector_texture(n.vec_icon, n.icon_px);
                if (tex.valid()) {
                    emit_texture_rect(rect, tex.id, ds.apply_alpha(n.fg_color), 0.0f);
                } else {
                    // Host fallback: draw bounding/stroke approximation
                    float sx = rect.w / std::max(1.0f, n.vec_icon.view_w);
                    float sy = rect.h / std::max(1.0f, n.vec_icon.view_h);
                    for (const auto& c : n.vec_icon.circles) {
                        ds.draw_circle(n.fg_color, c.r * sx, {c.cx * sx, c.cy * sy});
                    }
                    for (const auto& r : n.vec_icon.rects) {
                        ds.draw_round_rect(n.fg_color, r.rx * sx, cui::Color{0}, 0.0f,
                                           {r.x * sx, r.y * sy}, {r.w * sx, r.h * sy});
                    }
                }
                break;
            }

            case NodeKind::Image: {
                if (n.image_tex.valid()) {
                    emit_texture_rect(rect, n.image_tex.id, ds.apply_alpha(n.fg_color), n.bg_radius_override);
                }
                break;
            }

            case NodeKind::LazyColumn: {
                if (n.lazy_state) {
                    auto* st = n.lazy_state;
                    float max_s = std::max(0.0f, st->content_h - rect.h);
                    bool gesture_locked = input_blocked_ || (physics.single_gesture_lock && active_drawer_dragging_);

                    // Mouse wheel
                    if (!gesture_locked && pointer_in && std::abs(input_->scroll_delta_y) > 0.0f) {
                        st->scroll_y -= input_->scroll_delta_y * physics.wheel_step;
                        st->velocity_y = 0.0f;
                    }

                    // Touch drag with touch-slop (prevents first-touch jump)
                    if (gesture_locked) {
                        st->dragging = false;
                        st->slop_passed = false;
                    } else if (input_->pointer_pressed && pointer_in) {
                        st->dragging = true;
                        st->slop_passed = false;
                        st->down_y = input_->pointer_pos.y;
                        st->last_y = input_->pointer_pos.y;
                        st->velocity_y = 0.0f;
                    } else if (st->dragging && input_->pointer_down) {
                        float dy_from_down = input_->pointer_pos.y - st->down_y;
                        if (!st->slop_passed && std::abs(dy_from_down) >= physics.touch_slop) {
                            st->slop_passed = true;
                            st->last_y = input_->pointer_pos.y;
                        }
                        if (st->slop_passed) {
                            float dy = (input_->pointer_pos.y - st->last_y) * physics.scroll_speed;
                            st->last_y = input_->pointer_pos.y;
                            // Rubber-band resistance when overscrolled
                            float factor = (st->scroll_y < 0.0f || st->scroll_y > max_s) ? physics.overscroll_resistance : 1.0f;
                            st->scroll_y -= dy * factor;
                            float inst_vel = (-dy * factor) / dt_;
                            st->velocity_y = st->velocity_y * 0.65f + inst_vel * 0.35f;
                        }
                    } else {
                        st->dragging = false;
                        st->slop_passed = false;

                        // Release fling inertia
                        if (std::abs(st->velocity_y) > 8.0f) {
                            st->scroll_y += st->velocity_y * dt_;
                            float decay = std::exp(-physics.scroll_friction * dt_);
                            st->velocity_y *= decay;
                        } else {
                            st->velocity_y = 0.0f;
                        }

                        // Spring-back bounce when overscrolled
                        if (st->scroll_y < 0.0f) {
                            st->scroll_y *= std::exp(-physics.overscroll_spring * dt_);
                            st->velocity_y *= 0.5f;
                            if (st->scroll_y > -0.5f) st->scroll_y = 0.0f;
                        } else if (st->scroll_y > max_s) {
                            float over = st->scroll_y - max_s;
                            over *= std::exp(-physics.overscroll_spring * dt_);
                            st->scroll_y = max_s + over;
                            st->velocity_y *= 0.5f;
                            if (over < 0.5f) st->scroll_y = max_s;
                        }
                    }

                    // Hard clamp extreme overscroll
                    st->scroll_y = std::clamp(st->scroll_y, -physics.overscroll_max, max_s + physics.overscroll_max);
                }
                break;
            }

            default:
                break;
        }

        // Z-sorted child traversal (port of LayoutNode.zSortedChildren)
        if (!n.children.empty()) {
            std::vector<int> sorted = n.children;
            std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) {
                return nodes_[a].mod.z_index_val < nodes_[b].mod.z_index_val;
            });
            for (int ci : sorted) {
                place_and_draw(ci, x, y, alpha, clip_rect);
            }
        }

        // Draw LazyColumn scrollbar on top of children
        if (n.kind == NodeKind::LazyColumn && n.lazy_state && n.lazy_state->content_h > rect.h) {
            float track_h = std::max(16.0f, rect.h - 12.0f);
            float thumb_h = std::max(24.0f, track_h * (rect.h / n.lazy_state->content_h));
            float max_s = std::max(1.0f, n.lazy_state->content_h - rect.h);
            float thumb_y = 6.0f + (track_h - thumb_h) * std::clamp(n.lazy_state->scroll_y / max_s, 0.0f, 1.0f);
            ds.draw_round_rect(theme_->border, 2.0f, cui::Color{0}, 0.0f, {rect.w - 6.0f, 6.0f}, {4.0f, track_h});
            ds.draw_round_rect(theme_->text_muted, 2.0f, cui::Color{0}, 0.0f, {rect.w - 6.0f, thumb_y}, {4.0f, thumb_h});
        }

        for (const auto* h : external_hooks_) {
            if (h->on_after_draw) h->on_after_draw(ds, n.id);
        }

        if (n.mod.layer.clip) {
            dl_->pop_clip();
        }
        input_blocked_ = prev_blocked;
    }

    void emit_texture_rect(cui::Rect r, uint32_t tex_id, cui::Color tint, float radius) {
        if (!dl_ || !tex_id) return;
        const float dpi = dl_->dpi_scale();
        const cui::Rect clip_l = dl_->current_clip_logical();
        cui::DrawInstance inst{};
        inst.rect[0] = r.x * dpi;
        inst.rect[1] = r.y * dpi;
        inst.rect[2] = r.w * dpi;
        inst.rect[3] = r.h * dpi;
        inst.clip[0] = clip_l.x * dpi;
        inst.clip[1] = clip_l.y * dpi;
        inst.clip[2] = (clip_l.x + clip_l.w) * dpi;
        inst.clip[3] = (clip_l.y + clip_l.h) * dpi;
        inst.uv[0] = 0;
        inst.uv[1] = 0;
        inst.uv[2] = 65535;
        inst.uv[3] = 65535;
        inst.color = tint.rgba;
        inst.radius = radius * dpi;
        inst.kind = static_cast<float>(cui::DrawKind::TextureRect);
        size_t idx = dl_->instance_count();
        dl_->mutable_instances().push_back(inst);
        tex_bindings_.push_back({idx, tex_id});
    }

    Texture2D resolve_vector_texture(const VectorIcon& vec, int px_size) {
#ifdef __ANDROID__
        // Hash vector geometry + px_size for persistent GPU texture caching
        uint32_t h = static_cast<uint32_t>(px_size) * 16777619u;
        auto mix_f = [&](float f) {
            uint32_t bits = 0;
            std::memcpy(&bits, &f, sizeof(bits));
            h ^= bits;
            h *= 16777619u;
        };
        for (const auto& s : vec.segs) { mix_f(s.x0); mix_f(s.y0); mix_f(s.x1); mix_f(s.y1); }
        for (const auto& c : vec.circles) { mix_f(c.cx); mix_f(c.cy); mix_f(c.r); }
        for (const auto& r : vec.rects) { mix_f(r.x); mix_f(r.y); mix_f(r.w); mix_f(r.h); }
        std::string key = "vec_" + std::to_string(h);
        struct CachedTex { Texture2D tex; };
        auto& entry = hooks_.remember<CachedTex>(key, [&]() {
            auto rgba = rasterize_vector_rgba(vec, px_size);
            return CachedTex{upload_rgba_texture(rgba.data(), px_size, px_size, true)};
        });
        return entry.tex;
#else
        (void)vec; (void)px_size;
        return {};
#endif
    }

    void update_drawer_physics(DrawerState& st, float drawer_width) {
        if (!input_) return;
        float w = std::max(1.0f, drawer_width);
        st.suppress_scrim_click = false;
        if (input_->pointer_pressed) {
            st.tracking = true;
            st.dragging = false;
            st.down_x = input_->pointer_pos.x;
            st.down_y = input_->pointer_pos.y;
            st.last_x = input_->pointer_pos.x;
            st.start_progress = st.progress;
            st.velocity = 0.0f;
        } else if (st.tracking && input_->pointer_down) {
            if (slider_dragging_) {
                st.tracking = false;
                st.dragging = false;
                return;
            }
            float dx_total = input_->pointer_pos.x - st.down_x;
            float dy_total = input_->pointer_pos.y - st.down_y;
            if (!st.dragging) {
                bool dir_ok = (!st.is_open && dx_total >= physics.drawer_touch_slop) ||
                              (st.is_open && std::abs(dx_total) >= physics.drawer_touch_slop);
                if (dir_ok && std::abs(dx_total) > std::abs(dy_total)) {
                    st.dragging = true;
                    st.last_x = input_->pointer_pos.x;
                } else if (std::abs(dy_total) >= 12.0f) {
                    st.tracking = false; // vertical scroll takes precedence
                }
            }
            if (st.dragging) {
                active_drawer_dragging_ = true;
                float step_x = input_->pointer_pos.x - st.last_x;
                st.last_x = input_->pointer_pos.x;
                st.progress = std::clamp(st.start_progress + dx_total / w, 0.0f, 1.0f);
                float inst_v = (step_x / w) / dt_;
                st.velocity = st.velocity * 0.6f + inst_v * 0.4f;
            }
        } else {
            if (st.dragging) {
                st.suppress_scrim_click = true;
                float vel_dp = st.velocity * w;
                if (vel_dp > physics.drawer_velocity_threshold) {
                    st.is_open = true;
                } else if (vel_dp < -physics.drawer_velocity_threshold) {
                    st.is_open = false;
                } else {
                    st.is_open = (st.progress >= physics.drawer_settle_threshold);
                }
            }
            st.tracking = false;
            st.dragging = false;

            // Critically-damped spring carrying release velocity
            float target = st.is_open ? 1.0f : 0.0f;
            float accel = physics.drawer_stiffness * (target - st.progress) - physics.drawer_damping * st.velocity;
            st.velocity += accel * dt_;
            st.progress = std::clamp(st.progress + st.velocity * dt_, 0.0f, 1.0f);
            if (std::abs(target - st.progress) < 0.002f && std::abs(st.velocity) < 0.01f) {
                st.progress = target;
                st.velocity = 0.0f;
            }
        }
    }

    static std::string wrap_text(std::string_view text, float max_w, float scale, const SystemFontAtlas* font) {
        if (text.empty() || max_w >= Constraints::Infinity * 0.5f || scale <= 0.0f) {
            return std::string(text);
        }
        auto measure_seg = [&](std::string_view s) -> float {
            return font && font->loaded() ? font->measure_text(s, scale).x
                                          : cui::DrawList::measure_text(s, scale).x;
        };
        std::string out;
        out.reserve(text.size() + 8);

        size_t i = 0;
        while (i < text.size()) {
            size_t nl = text.find('\n', i);
            size_t seg_end = (nl == std::string_view::npos) ? text.size() : nl;
            std::string_view seg = text.substr(i, seg_end - i);

            size_t pos = 0;
            while (pos < seg.size()) {
                if (measure_seg(seg.substr(pos)) <= max_w) {
                    out.append(seg.substr(pos));
                    break;
                }
                // Find longest prefix fitting in max_w
                size_t end = pos + 1;
                size_t last_space = std::string_view::npos;
                while (end <= seg.size() && measure_seg(seg.substr(pos, end - pos)) <= max_w) {
                    if (seg[end - 1] == ' ') last_space = end - 1;
                    ++end;
                }
                size_t fit_end = (end > pos + 1) ? (end - 1) : (pos + 1);
                if (last_space != std::string_view::npos && last_space > pos) {
                    out.append(seg.substr(pos, last_space - pos));
                    out.push_back('\n');
                    pos = last_space + 1;
                } else {
                    out.append(seg.substr(pos, fit_end - pos));
                    out.push_back('\n');
                    pos = fit_end;
                }
            }
            if (nl != std::string_view::npos) {
                out.push_back('\n');
                i = nl + 1;
            } else {
                break;
            }
        }
        return out;
    }

    const SystemFontAtlas* font_ = nullptr;
    cui::DrawList* dl_ = nullptr;
    const cui::InputState* input_ = nullptr;
    const cui::Theme* theme_ = nullptr;
    const cui::StyleSheet* stylesheet_ = nullptr;
    float root_w_ = 0.0f;
    float root_h_ = 0.0f;
    float dt_ = 0.016f;

    HookRuntime hooks_;
    std::vector<const ImportableHooks*> external_hooks_;
    std::vector<Node> nodes_;
    std::vector<int> parent_stack_;
    std::vector<int> pending_clicks_;
    std::vector<TextureBindingEntry> tex_bindings_;
    int top_hit_node_ = -1;
    bool slider_dragging_ = false;
    bool input_blocked_ = false;
    bool active_drawer_dragging_ = false;
};

} // namespace cui::compose
