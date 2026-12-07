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

enum class DrawerSide {
    Start, // Left in LTR, Right in RTL
    End,   // Right in LTR, Left in RTL
    Left,
    Right
};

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
    DrawerSide drawer_side = DrawerSide::Start;

    // Control & sheet animations
    float switch_speed = 18.0f;
    float slider_speed = 20.0f;
    float slider_drag_speed = 48.0f;
    float slider_halo_speed = 18.0f;
    float slider_track_height = 6.0f;
    float slider_thumb_radius = 9.0f;
    float slider_thumb_radius_pressed = 11.0f;
    float slider_halo_radius = 18.0f;
    uint8_t slider_halo_alpha = 44;
    float slider_hit_padding = 10.0f;
    float slider_track_inset = 9.0f;
    float cursor_blink_period = 1.0f;

    // Pager, tab & bottom sheet physics
    float pager_snap_speed = 14.0f;
    float pager_fling_velocity = 0.8f;
    float pager_vertical_cancel_slop = 12.0f;
    float drawer_yield_edge_zone = 24.0f;
    float tab_indicator_speed = 18.0f;
    float sheet_anim_speed = 16.0f;
    float sheet_dismiss_threshold = 0.55f;
    float sheet_handle_hit_above = 12.0f;
    float sheet_handle_hit_below = 64.0f;

    // Input isolation, IME, system bars & RTL
    bool drawer_blocks_background_input = true;
    bool single_gesture_lock = true;
    bool auto_ime_padding = true;
    bool auto_navbar_padding = true;
    bool rtl = false;
    bool enable_color_emoji = true;
    bool dismiss_keyboard_on_outside_tap = false;

    // Tactile reactivity (ripples, AnimatedVisibility expand, smooth IME)
    bool enable_ripple = true;
    float ripple_expand_speed = 9.0f;
    float ripple_fade_speed = 5.5f;
    uint8_t ripple_max_alpha = 42;
    bool animated_visibility_expand = true;
    float ime_anim_speed = 18.0f;
};

struct TextFieldOptions {
    bool single_line = false;
    int min_lines = 1;
    int max_lines = 5;
    bool enter_inserts_newline = true;
};

struct MaterialConfig {
    // TabRow
    float tab_indicator_height = 2.0f;
    float tab_padding_h = 8.0f;
    float tab_padding_v = 10.0f;

    // AlertDialog
    float dialog_width = 290.0f;
    float dialog_padding = 18.0f;
    uint8_t dialog_scrim_alpha = 120;
    float dialog_z_index = 40.0f;

    // ModalBottomSheet
    float sheet_corner_radius = 18.0f;
    float sheet_scrim_alpha = 115.0f;
    float sheet_handle_width = 36.0f;
    float sheet_handle_height = 4.0f;
    float sheet_padding_h = 16.0f;
    float sheet_padding_top = 12.0f;
    float sheet_padding_bottom = 16.0f;
    float sheet_content_spacing = 10.0f;
    float sheet_z_index = 30.0f;

    // DropdownMenu
    float dropdown_corner_radius = 8.0f;
    float dropdown_padding = 8.0f;
    float dropdown_item_spacing = 4.0f;
    float dropdown_z_index = 35.0f;

    // SnackbarHost
    float snackbar_corner_radius = 8.0f;
    float snackbar_margin = 14.0f;
    float snackbar_z_index = 50.0f;

    // CircularProgressIndicator
    float spinner_stroke_width = 2.5f;
    int spinner_segments = 48;
    float spinner_speed = 4.5f;
    bool spinner_show_track = false;
};

class ComposeScope {
public:
    PhysicsConfig physics;
    MaterialConfig material;
    TextFieldOptions text_field_defaults;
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
    void set_keyboard_callback(std::function<void(bool)> cb) { keyboard_cb_ = std::move(cb); }
    void focus_field(std::string_view id) {
        focused_field_id_ = cui::hash_id(id);
        cursor_blink_t_ = 0.0f;
        if (keyboard_cb_) keyboard_cb_(true);
    }
    bool is_field_focused(std::string_view id) const {
        return focused_field_id_ == cui::hash_id(id);
    }
    void set_ime_bottom_dp(float dp) { ime_bottom_dp_ = std::max(0.0f, dp); }
    float ime_bottom_dp() const { return ime_bottom_dp_; }
    void set_navbar_bottom_dp(float dp) { navbar_bottom_dp_ = std::max(0.0f, dp); }
    void set_navbar_insets_dp(float left_dp, float right_dp, float bottom_dp) {
        navbar_left_dp_ = std::max(0.0f, left_dp);
        navbar_right_dp_ = std::max(0.0f, right_dp);
        navbar_bottom_dp_ = std::max(0.0f, bottom_dp);
    }
    float navbar_bottom_dp() const { return navbar_bottom_dp_; }
    float navbar_left_dp() const { return navbar_left_dp_; }
    float navbar_right_dp() const { return navbar_right_dp_; }

    // Unified single-gesture arbitration (only one component owns an active drag)
    bool claim_gesture(cui::WidgetId id) {
        if (active_gesture_id_ == 0 || active_gesture_id_ == id) {
            active_gesture_id_ = id;
            return true;
        }
        return false;
    }
    bool is_gesture_claimed_by_other(cui::WidgetId id) const {
        return active_gesture_id_ != 0 && active_gesture_id_ != id;
    }
    void release_gesture(cui::WidgetId id) {
        if (active_gesture_id_ == id) active_gesture_id_ = 0;
    }
    void mark_horizontal_child_hit() { horizontal_child_hit_ = true; }
    float dt() const { return dt_; }
    cui::Vec2 root_size() const { return {root_w_, root_h_}; }
    const cui::Theme& theme() const { return *theme_; }
    const cui::InputState& input() const { return *input_; }

    // -------------------------------------------------------------------------
    // Animations (animateFloatAsState, animateColorAsState, AnimatedVisibility, Crossfade)
    // -------------------------------------------------------------------------

    float animate_float_as_state(std::string_view key, float target, float speed = 16.0f) {
        float& val = hooks_.remember<float>(key, [&]() { return target; });
        val += (target - val) * (1.0f - std::exp(-speed * dt_));
        if (std::abs(target - val) < 0.002f) val = target;
        return val;
    }

    cui::Color animate_color_as_state(std::string_view key, cui::Color target, float speed = 16.0f) {
        struct Col4 { float r, g, b, a; };
        Col4& c = hooks_.remember<Col4>(key, [&]() {
            return Col4{
                static_cast<float>(target.r()),
                static_cast<float>(target.g()),
                static_cast<float>(target.b()),
                static_cast<float>(target.a())
            };
        });
        float k = 1.0f - std::exp(-speed * dt_);
        c.r += (target.r() - c.r) * k;
        c.g += (target.g() - c.g) * k;
        c.b += (target.b() - c.b) * k;
        c.a += (target.a() - c.a) * k;
        return cui::Color::from_rgba(
            static_cast<uint8_t>(std::clamp(std::round(c.r), 0.0f, 255.0f)),
            static_cast<uint8_t>(std::clamp(std::round(c.g), 0.0f, 255.0f)),
            static_cast<uint8_t>(std::clamp(std::round(c.b), 0.0f, 255.0f)),
            static_cast<uint8_t>(std::clamp(std::round(c.a), 0.0f, 255.0f))
        );
    }

    template <typename ContentFn>
    void AnimatedVisibility(std::string_view key, bool visible, ContentFn&& content,
                            Modifier m = {}, float speed = 16.0f, bool animate_size = true) {
        float a = animate_float_as_state(key, visible ? 1.0f : 0.0f, speed);
        if (a <= 0.01f && !visible) return;
        float& full_h = hooks_.remember<float>(std::string(key) + "_h", []() { return -1.0f; });
        Modifier om = std::move(m).alpha(a);
        if (animate_size && physics.animated_visibility_expand && full_h > 0.0f && a < 0.995f) {
            om.clip().set_height(full_h * a);
        }
        Box(std::move(om), Alignment::TopStart(), false, [&]() {
            Box(mod().draw_behind([&full_h](DrawScope& ds) {
                full_h = ds.bounds().h;
            }), Alignment::TopStart(), false, std::forward<ContentFn>(content));
        });
    }

    template <typename StateT, typename ContentFn>
    void Crossfade(std::string_view key, const StateT& target_state, ContentFn&& content,
                   Modifier m = {}, float speed = 16.0f) {
        struct CFState {
            StateT cur{};
            float alpha = 1.0f;
            bool fading_out = false;
        };
        auto& st = hooks_.remember<CFState>(key, [&]() { return CFState{target_state, 1.0f, false}; });
        if (!(st.cur == target_state)) {
            st.fading_out = true;
        }
        if (st.fading_out) {
            st.alpha -= speed * dt_;
            if (st.alpha <= 0.0f) {
                st.alpha = 0.0f;
                st.cur = target_state;
                st.fading_out = false;
            }
        } else if (st.alpha < 1.0f) {
            st.alpha = std::min(1.0f, st.alpha + speed * dt_);
        }
        Box(std::move(m).alpha(st.alpha), Alignment::TopStart(), false, [&]() {
            content(st.cur);
        });
    }

    struct KeyEvent {
        int keycode = 0;
        int unicode = 0;
    };
    void feed_key(int keycode, int unicode) {
        pending_keys_.push_back({keycode, unicode});
    }
    void clear_focus() {
        if (focused_field_id_ != 0) {
            focused_field_id_ = 0;
            if (keyboard_cb_) keyboard_cb_(false);
        }
    }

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
        dt_ = dt > 0.0001f ? dt : 0.016f;
        float target_ime = physics.auto_ime_padding ? ime_bottom_dp_ : 0.0f;
        if (physics.ime_anim_speed <= 0.0f) {
            animated_ime_bottom_dp_ = target_ime;
        } else {
            animated_ime_bottom_dp_ += (target_ime - animated_ime_bottom_dp_) * (1.0f - std::exp(-physics.ime_anim_speed * dt_));
            if (std::abs(target_ime - animated_ime_bottom_dp_) < 0.5f) animated_ime_bottom_dp_ = target_ime;
        }
        float left_inset = physics.auto_navbar_padding ? navbar_left_dp_ : 0.0f;
        float right_inset = physics.auto_navbar_padding ? navbar_right_dp_ : 0.0f;
        float bottom_inset = 0.0f;
        if (physics.auto_navbar_padding) bottom_inset = std::max(bottom_inset, navbar_bottom_dp_);
        if (physics.auto_ime_padding) bottom_inset = std::max(bottom_inset, animated_ime_bottom_dp_);
        root_x_ = left_inset;
        root_w_ = width - left_inset - right_inset;
        if (root_w_ < 120.0f) { root_x_ = 0.0f; root_w_ = width; }
        root_h_ = height - bottom_inset;
        if (root_h_ < 120.0f) root_h_ = height;

        for (auto it = ripples_.begin(); it != ripples_.end();) {
            auto& r = it->second;
            if (!input_->pointer_down || active_gesture_id_ != 0) r.holding = false;
            float r_spd = r.holding ? physics.ripple_expand_speed : physics.ripple_expand_speed * 1.4f;
            r.radius = std::min(r.max_radius, r.radius + r.max_radius * r_spd * dt_);
            if (!r.holding) r.alpha -= physics.ripple_fade_speed * dt_;
            if (r.alpha <= 0.01f) it = ripples_.erase(it);
            else ++it;
        }

        nodes_.clear();
        parent_stack_.clear();
        pending_clicks_.clear();
        tex_bindings_.clear();
        top_hit_node_ = -1;
        field_hit_this_frame_ = false;
        keep_keyboard_hit_this_frame_ = false;
        input_blocked_ = false;
        active_drawer_dragging_ = false;
        cursor_blink_t_ += dt_;
        if (!input_->pointer_down) {
            slider_dragging_ = false;
            active_gesture_id_ = 0;
            horizontal_child_hit_ = false;
        }

        if (font_) font_->color_emoji_enabled = physics.enable_color_emoji;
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
        place_and_draw(0, root_x_, 0.0f, 1.0f, {root_x_, 0.0f, root_w_, root_h_});

        if (physics.dismiss_keyboard_on_outside_tap &&
            input_->pointer_pressed && !field_hit_this_frame_ && !keep_keyboard_hit_this_frame_ &&
            focused_field_id_ != 0) {
            focused_field_id_ = 0;
            if (keyboard_cb_) keyboard_cb_(false);
        }
        pending_keys_.clear();

        if (top_hit_node_ >= 0 && input_->pointer_pressed && physics.enable_ripple &&
            nodes_[top_hit_node_].mod.ripple && active_gesture_id_ == 0) {
            const auto& hn = nodes_[top_hit_node_];
            float max_r = std::max(12.0f, std::hypot(hn.measured_w, hn.measured_h));
            ripples_[hn.id] = RippleState{
                input_->pointer_pos.x - hn.abs_x,
                input_->pointer_pos.y - hn.abs_y,
                max_r * 0.14f,
                max_r,
                1.0f,
                true
            };
        }

        if (top_hit_node_ >= 0 && input_->pointer_released && active_gesture_id_ == 0) {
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
        float press_anim = 0.0f;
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
    // TextField & OutlinedTextField
    // -------------------------------------------------------------------------

    void TextField(std::string_view id, std::string value,
                   std::function<void(std::string)> on_value_change,
                   std::string_view placeholder,
                   Modifier m,
                   std::function<void(std::string)> on_submit,
                   std::function<void()> trailing,
                   TextFieldOptions opts) {
        cui::WidgetId fid = cui::hash_id(id);
        bool focused = (focused_field_id_ == fid);

        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        if (m.padding.left == 0 && m.padding.right == 0 && m.padding.top == 0 && m.padding.bottom == 0) {
            m.padding_hv(12.0f, 8.0f);
        }
        if (!m.has_bg) m.background(theme_->surface, 12.0f);
        m.clip();

        if (focused && !pending_keys_.empty()) {
            bool changed = false;
            for (const auto& k : pending_keys_) {
                if (k.keycode == 67 /* AKEYCODE_DEL */ || k.unicode == '\b') {
                    if (!value.empty()) {
                        while (!value.empty() && (static_cast<uint8_t>(value.back()) & 0xC0) == 0x80) {
                            value.pop_back();
                        }
                        if (!value.empty()) value.pop_back();
                        changed = true;
                    }
                } else if (k.keycode == 66 /* AKEYCODE_ENTER */ || k.unicode == '\n') {
                    if (!opts.single_line && opts.enter_inserts_newline && !on_submit) {
                        value.push_back('\n');
                        changed = true;
                    } else if (on_submit) {
                        on_submit(value);
                    }
                } else if (k.unicode >= 32 && k.unicode <= 126) {
                    value.push_back(static_cast<char>(k.unicode));
                    changed = true;
                }
            }
            if (changed && on_value_change) on_value_change(value);
        }

        int idx = alloc_node(NodeKind::TextField, std::move(m));
        auto& n = nodes_[idx];
        n.field_id = fid;
        n.text = std::move(value);
        n.placeholder = std::string(placeholder);
        n.font_scale = n.has_css_font ? n.css_font : theme_->font_scale;
        n.fg_color = n.has_css_fg ? n.css_fg : theme_->text;
        n.field_single_line = opts.single_line;
        n.field_min_lines = std::max(1, opts.min_lines);
        n.field_max_lines = opts.single_line ? 1 : opts.max_lines;

        if (trailing) {
            parent_stack_.push_back(idx);
            trailing();
            parent_stack_.pop_back();
        }
    }

    void TextField(std::string_view id, std::string value,
                   std::function<void(std::string)> on_value_change,
                   std::string_view placeholder = "",
                   Modifier m = {},
                   std::function<void(std::string)> on_submit = nullptr,
                   std::function<void()> trailing = nullptr) {
        TextField(id, std::move(value), std::move(on_value_change), placeholder,
                  std::move(m), std::move(on_submit), std::move(trailing), text_field_defaults);
    }

    void OutlinedTextField(std::string_view id, std::string value,
                           std::function<void(std::string)> on_value_change,
                           std::string_view placeholder = "",
                           Modifier m = {},
                           std::function<void(std::string)> on_submit = nullptr,
                           std::function<void()> trailing = nullptr) {
        cui::WidgetId fid = cui::hash_id(id);
        bool focused = (focused_field_id_ == fid);
        if (!m.has_border) {
            m.border(focused ? 1.5f : theme_->border_width,
                     focused ? theme_->accent : theme_->border_strong,
                     m.has_bg ? m.bg_radius : 12.0f);
        }
        TextField(id, std::move(value), std::move(on_value_change), placeholder,
                  std::move(m), std::move(on_submit), std::move(trailing), text_field_defaults);
    }

    void OutlinedTextField(std::string_view id, std::string value,
                           std::function<void(std::string)> on_value_change,
                           std::string_view placeholder,
                           Modifier m,
                           std::function<void(std::string)> on_submit,
                           std::function<void()> trailing,
                           TextFieldOptions opts) {
        cui::WidgetId fid = cui::hash_id(id);
        bool focused = (focused_field_id_ == fid);
        if (!m.has_border) {
            m.border(focused ? 1.5f : theme_->border_width,
                     focused ? theme_->accent : theme_->border_strong,
                     m.has_bg ? m.bg_radius : 12.0f);
        }
        TextField(id, std::move(value), std::move(on_value_change), placeholder,
                  std::move(m), std::move(on_submit), std::move(trailing), opts);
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
                               Modifier m, DrawerContentFn&& drawer_content, ContentFn&& content,
                               DrawerSide side) {
        cui::WidgetId did = cui::hash_id(id);
        bool from_right = is_right_drawer(side);
        update_drawer_physics(did, state, drawer_width, from_right);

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
                    scrim_mod.no_ripple().clickable([&state]() { state.close(); });
                }
                Box(std::move(scrim_mod), []() {});

                float dx = from_right ? (drawer_width * (1.0f - state.progress))
                                      : (-drawer_width * (1.0f - state.progress));
                Box(mod().set_width(drawer_width)
                         .fill_max_height()
                         .align(from_right ? Alignment::TopEnd() : Alignment::TopStart())
                         .offset(dx, 0.0f)
                         .z_index(11.0f)
                         .background(theme_->surface, 0.0f)
                         .border(theme_->border_width, theme_->border, 0.0f)
                         .clip()
                         .no_ripple()
                         .clickable([]() {}),
                    Alignment::TopStart(), false, std::forward<DrawerContentFn>(drawer_content));
            }
        });
    }

    template <typename DrawerContentFn, typename ContentFn>
    void ModalNavigationDrawer(std::string_view id, DrawerState& state, float drawer_width,
                               Modifier m, DrawerContentFn&& drawer_content, ContentFn&& content) {
        ModalNavigationDrawer(id, state, drawer_width, std::move(m),
                              std::forward<DrawerContentFn>(drawer_content),
                              std::forward<ContentFn>(content), physics.drawer_side);
    }

    template <typename DrawerContentFn, typename ContentFn>
    void DismissibleNavigationDrawer(std::string_view id, DrawerState& state, float drawer_width,
                                     Modifier m, DrawerContentFn&& drawer_content, ContentFn&& content,
                                     DrawerSide side) {
        cui::WidgetId did = cui::hash_id(id);
        bool from_right = is_right_drawer(side);
        update_drawer_physics(did, state, drawer_width, from_right);

        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        if (m.height < 0.0f && m.fill_h_fraction <= 0.0f) m.fill_max_height();

        Box(std::move(m), Alignment::TopStart(), false, [&]() {
            float shift = (from_right ? -1.0f : 1.0f) * drawer_width * state.progress;
            Box(mod().fill_max_size().offset(shift, 0.0f),
                Alignment::TopStart(), false, std::forward<ContentFn>(content));

            if (state.progress > 0.005f || state.is_open) {
                float dx = from_right ? (drawer_width * (1.0f - state.progress))
                                      : (-drawer_width * (1.0f - state.progress));
                Box(mod().set_width(drawer_width)
                         .fill_max_height()
                         .align(from_right ? Alignment::TopEnd() : Alignment::TopStart())
                         .offset(dx, 0.0f)
                         .z_index(10.0f)
                         .background(theme_->surface, 0.0f)
                         .border(theme_->border_width, theme_->border, 0.0f)
                         .clip(),
                    Alignment::TopStart(), false, std::forward<DrawerContentFn>(drawer_content));
            }
        });
    }

    template <typename DrawerContentFn, typename ContentFn>
    void DismissibleNavigationDrawer(std::string_view id, DrawerState& state, float drawer_width,
                                     Modifier m, DrawerContentFn&& drawer_content, ContentFn&& content) {
        DismissibleNavigationDrawer(id, state, drawer_width, std::move(m),
                                    std::forward<DrawerContentFn>(drawer_content),
                                    std::forward<ContentFn>(content), physics.drawer_side);
    }

    // -------------------------------------------------------------------------
    // LazyColumn (Port of compose.foundation.lazy.LazyColumn virtualization)
    // -------------------------------------------------------------------------

    struct LazyState {
        float scroll_y = 0.0f;
        float content_h = 0.0f;
        float avg_item_h = 48.0f;
        std::vector<float> item_heights;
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

        if (static_cast<int>(st.item_heights.size()) != item_count) {
            st.item_heights.resize(static_cast<size_t>(std::max(0, item_count)), st.avg_item_h);
        }

        // Find exact visible window [first .. last] using cached per-item heights
        float est_view_h = nodes_[idx].mod.height > 0.0f ? nodes_[idx].mod.height : root_h_;
        float spacing = arr.kind == ArrangementKind::SpacedBy ? arr.spacing : 0.0f;
        float overscan = 120.0f;
        float win_top = st.scroll_y - overscan;
        float win_bot = st.scroll_y + est_view_h + overscan;

        int first = 0;
        int last = item_count - 1;
        float cur_y = 0.0f;
        float first_y = 0.0f;
        bool found_first = false;

        for (int i = 0; i < item_count; ++i) {
            float ih = st.item_heights[static_cast<size_t>(i)];
            float next_y = cur_y + ih + spacing;
            if (!found_first && next_y >= win_top) {
                first = i;
                first_y = cur_y;
                found_first = true;
            }
            if (found_first && cur_y > win_bot) {
                last = i - 1;
                break;
            }
            cur_y = next_y;
        }
        if (!found_first) {
            first = std::max(0, item_count - 1);
            first_y = 0.0f;
            last = item_count - 1;
        }

        nodes_[idx].lazy_first = first;
        nodes_[idx].lazy_last = last;
        nodes_[idx].lazy_stride = first_y; // exact Y offset of `first`

        parent_stack_.push_back(idx);
        for (int i = first; i <= last; ++i) {
            builder(i);
        }
        parent_stack_.pop_back();
    }

    // -------------------------------------------------------------------------
    // LazyRow, LazyVerticalGrid, HorizontalPager
    // -------------------------------------------------------------------------

    struct LazyRowState {
        float scroll_x = 0.0f;
        float content_w = 0.0f;
        std::vector<float> item_widths;
        float velocity_x = 0.0f;
        bool dragging = false;
        bool slop_passed = false;
        float down_x = 0.0f;
        float last_x = 0.0f;
    };

    template <typename ItemBuilder>
    void LazyRow(std::string_view id, int item_count, Modifier m, Arrangement arr, ItemBuilder&& builder) {
        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        m.clip(m.has_bg ? m.bg_radius : (m.has_border ? m.border_radius : theme_->radius));

        int idx = alloc_node(NodeKind::LazyRow, std::move(m));
        auto& st = hooks_.remember<LazyRowState>(id, []() { return LazyRowState{}; });
        nodes_[idx].lazy_row_state = &st;
        nodes_[idx].lazy_count = item_count;
        nodes_[idx].arrangement = arr;

        if (static_cast<int>(st.item_widths.size()) != item_count) {
            st.item_widths.resize(static_cast<size_t>(std::max(0, item_count)), 80.0f);
        }

        float est_view_w = nodes_[idx].mod.width > 0.0f ? nodes_[idx].mod.width : root_w_;
        float spacing = arr.kind == ArrangementKind::SpacedBy ? arr.spacing : 0.0f;
        float win_l = st.scroll_x - 100.0f;
        float win_r = st.scroll_x + est_view_w + 100.0f;

        int first = 0, last = item_count - 1;
        float cur_x = 0.0f, first_x = 0.0f;
        bool found_first = false;
        for (int i = 0; i < item_count; ++i) {
            float iw = st.item_widths[static_cast<size_t>(i)];
            float next_x = cur_x + iw + spacing;
            if (!found_first && next_x >= win_l) {
                first = i; first_x = cur_x; found_first = true;
            }
            if (found_first && cur_x > win_r) {
                last = i - 1; break;
            }
            cur_x = next_x;
        }
        if (!found_first) { first = std::max(0, item_count - 1); first_x = 0.0f; last = item_count - 1; }

        nodes_[idx].lazy_first = first;
        nodes_[idx].lazy_last = last;
        nodes_[idx].lazy_stride = first_x;

        parent_stack_.push_back(idx);
        for (int i = first; i <= last; ++i) builder(i);
        parent_stack_.pop_back();
    }

    template <typename ItemBuilder>
    void LazyVerticalGrid(std::string_view id, int columns, int item_count, Modifier m,
                          float spacing, ItemBuilder&& builder) {
        int cols = std::max(1, columns);
        int rows = (item_count + cols - 1) / cols;
        LazyColumn(id, rows, std::move(m), Arrangement::spaced_by(spacing), [&](int r) {
            Row(mod().fill_max_width(), Arrangement::spaced_by(spacing), Alignment::Top(), [&]() {
                for (int c = 0; c < cols; ++c) {
                    int item_idx = r * cols + c;
                    if (item_idx < item_count) {
                        Box(mod().weight(1.0f), Alignment::TopStart(), false, [&]() {
                            builder(item_idx);
                        });
                    } else {
                        Spacer(mod().weight(1.0f));
                    }
                }
            });
        });
    }

    struct PagerState {
        int current_page = 0;
        float offset_x = 0.0f; // in pages (e.g. 1.25f)
        bool dragging = false;
        bool slop_passed = false;
        float down_x = 0.0f;
        float down_y = 0.0f;
        float last_x = 0.0f;
        float start_offset = 0.0f;
        float velocity_x = 0.0f;
        cui::Rect bounds{};
    };

    template <typename PageFn>
    void HorizontalPager(std::string_view id, int page_count, PagerState& state,
                         Modifier m, PageFn&& page_content) {
        if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
        if (m.height < 0.0f && m.fill_h_fraction <= 0.0f) m.fill_max_height();
        m.clip();
        cui::WidgetId pid = cui::hash_id(id);

        float page_w = state.bounds.w > 0.0f ? state.bounds.w : (m.width > 0.0f ? m.width : root_w_);
        bool inside = state.bounds.w > 0.0f ? state.bounds.contains(input_->pointer_pos) : true;
        if (input_ && page_count > 0 && !is_gesture_claimed_by_other(pid)) {
            if (input_->pointer_pressed && inside) {
                state.dragging = true;
                state.slop_passed = false;
                state.down_x = input_->pointer_pos.x;
                state.down_y = input_->pointer_pos.y;
                state.last_x = input_->pointer_pos.x;
                state.start_offset = state.offset_x;
                state.velocity_x = 0.0f;
                horizontal_child_hit_ = true;
            } else if (state.dragging && input_->pointer_down) {
                float dx = input_->pointer_pos.x - state.down_x;
                float dy = input_->pointer_pos.y - state.down_y;
                if (!state.slop_passed) {
                    if (std::abs(dx) >= physics.drawer_touch_slop && std::abs(dx) > std::abs(dy)) {
                        if (claim_gesture(pid)) {
                            state.slop_passed = true;
                            state.last_x = input_->pointer_pos.x;
                        }
                    } else if (std::abs(dy) >= physics.pager_vertical_cancel_slop) {
                        state.dragging = false;
                    }
                }
                if (state.slop_passed) {
                    float step = input_->pointer_pos.x - state.last_x;
                    state.last_x = input_->pointer_pos.x;
                    state.offset_x = std::clamp(state.start_offset - dx / std::max(1.0f, page_w),
                                                0.0f, static_cast<float>(std::max(0, page_count - 1)));
                    state.velocity_x = state.velocity_x * 0.6f + (-step / std::max(1.0f, page_w) / dt_) * 0.4f;
                }
            } else {
                if (state.dragging) {
                    state.dragging = false;
                    if (state.slop_passed) {
                        int target_p = static_cast<int>(std::round(state.offset_x));
                        if (state.velocity_x > physics.pager_fling_velocity) target_p = static_cast<int>(std::ceil(state.offset_x));
                        else if (state.velocity_x < -physics.pager_fling_velocity) target_p = static_cast<int>(std::floor(state.offset_x));
                        state.current_page = std::clamp(target_p, 0, std::max(0, page_count - 1));
                    }
                }
                float target = static_cast<float>(state.current_page);
                state.offset_x += (target - state.offset_x) * (1.0f - std::exp(-physics.pager_snap_speed * dt_));
            }
        }

        m.draw_behind([&state](DrawScope& ds) {
            state.bounds = ds.bounds();
        });
        Box(std::move(m), Alignment::TopStart(), false, [&]() {
            int p_lo = std::max(0, static_cast<int>(std::floor(state.offset_x)));
            int p_hi = std::min(page_count - 1, static_cast<int>(std::ceil(state.offset_x)));
            for (int p = p_lo; p <= p_hi; ++p) {
                float ox = (static_cast<float>(p) - state.offset_x) * page_w;
                Box(mod().fill_max_size().offset(ox, 0.0f), Alignment::TopStart(), false, [&]() {
                    page_content(p);
                });
            }
        });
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
        TextField,
        Icon,
        Image,
        LazyColumn,
        LazyRow,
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
        std::string placeholder;
        std::string anim_key;
        cui::WidgetId field_id = 0;
        cui::Color fg_color{};
        float font_scale = 2.0f;
        bool checked = false;
        bool field_single_line = false;
        int field_min_lines = 1;
        int field_max_lines = 5;
        float slider_val = 0.0f;
        float slider_min = 0.0f;
        float slider_max = 1.0f;
        std::function<void(float)> on_slider_change;

        // LazyColumn / LazyRow
        LazyState* lazy_state = nullptr;
        LazyRowState* lazy_row_state = nullptr;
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
        float abs_x = 0.0f;
        float abs_y = 0.0f;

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

            case NodeKind::TextField: {
                float avail_w = inner_c.has_bounded_w() ? inner_c.max_w : 240.0f;
                float trail_w = 0.0f;
                float trail_h = 0.0f;
                if (!n.children.empty()) {
                    cui::Vec2 tsz = measure_node(n.children[0], Constraints{0.0f, avail_w, 0.0f, inner_c.max_h});
                    trail_w = tsz.x + 8.0f;
                    trail_h = tsz.y;
                    nodes_[n.children[0]].rel_x = n.mod.padding.left + std::max(0.0f, avail_w - tsz.x);
                }
                float text_avail = std::max(24.0f, avail_w - trail_w);
                std::string_view show = n.text.empty() ? std::string_view(n.placeholder) : std::string_view(n.text);
                n.wrapped_text = n.field_single_line
                    ? std::string(show)
                    : wrap_text(show, text_avail, n.font_scale, font_);
                cui::Vec2 msz = font_ ? font_->measure_text(n.wrapped_text, n.font_scale)
                                      : cui::DrawList::measure_text(n.wrapped_text, n.font_scale);
                float line_h = 8.0f * n.font_scale;
                float line_step = line_h * 1.25f;
                float min_h = line_h + std::max(0, n.field_min_lines - 1) * line_step;
                float max_h = (n.field_max_lines > 0)
                    ? (line_h + std::max(0, n.field_max_lines - 1) * line_step)
                    : Constraints::Infinity;
                float text_box_h = std::clamp(std::max(msz.y, line_h), min_h, max_h);
                float box_h = std::max(text_box_h, trail_h);
                if (!n.children.empty()) {
                    nodes_[n.children[0]].rel_y = n.mod.padding.top + (box_h - trail_h) * 0.5f;
                }
                content_sz = {inner_c.constrain_w(avail_w), inner_c.constrain_h(box_h)};
                break;
            }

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

            case NodeKind::LazyRow:
                content_sz = measure_lazy_row(idx, inner_c);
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
            cui::Vec2 pos = a.align({ch.measured_w, ch.measured_h}, {box_w, box_h}, physics.rtl);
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
            bool child_fill_main = is_col ? (nodes_[ci].mod.fill_h_fraction > 0.0f)
                                          : (nodes_[ci].mod.fill_w_fraction > 0.0f);
            float rem = (has_bounded_main && child_fill_main)
                ? std::max(0.0f, main_max - fixed_space)
                : Constraints::Infinity;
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
        parent.arrangement.arrange(layout_main, sizes.data(), n, positions.data(), !is_col && physics.rtl);

        for (size_t i = 0; i < n; ++i) {
            Node& ch = nodes_[parent.children[i]];
            if (is_col) {
                HorizontalAlignment ha = ch.mod.has_cross_h_align ? ch.mod.cross_h_align : parent.h_align;
                ch.rel_x = parent.mod.padding.left + ha.align(ch.measured_w, layout_cross, physics.rtl);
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

        for (size_t k = 0; k < lc.children.size(); ++k) {
            int ci = lc.children[k];
            cui::Vec2 sz = measure_node(ci, Constraints{0.0f, std::max(0.0f, view_w - 8.0f), 0.0f, Constraints::Infinity});
            int item_idx = lc.lazy_first + static_cast<int>(k);
            if (lc.lazy_state && item_idx >= 0 && item_idx < static_cast<int>(lc.lazy_state->item_heights.size())) {
                lc.lazy_state->item_heights[static_cast<size_t>(item_idx)] = sz.y;
            }
        }

        if (lc.lazy_state) {
            float total_h = 0.0f;
            float first_y = 0.0f;
            const auto& heights = lc.lazy_state->item_heights;
            for (int i = 0; i < static_cast<int>(heights.size()); ++i) {
                if (i == lc.lazy_first) first_y = total_h;
                total_h += heights[static_cast<size_t>(i)];
                if (i + 1 < static_cast<int>(heights.size())) total_h += spacing;
            }
            lc.lazy_state->content_h = total_h;
            lc.lazy_stride = first_y;
        }

        float cur_y = lc.lazy_stride - (lc.lazy_state ? lc.lazy_state->scroll_y : 0.0f);
        for (int ci : lc.children) {
            Node& ch = nodes_[ci];
            ch.rel_x = lc.mod.padding.left;
            ch.rel_y = lc.mod.padding.top + cur_y;
            cur_y += ch.measured_h + spacing;
        }

        return {c.constrain_w(view_w), c.constrain_h(view_h)};
    }

    cui::Vec2 measure_lazy_row(int idx, Constraints c) {
        Node& lr = nodes_[idx];
        float view_w = c.has_bounded_w() ? c.max_w : 300.0f;
        float max_h = c.min_h;
        float spacing = lr.arrangement.kind == ArrangementKind::SpacedBy ? lr.arrangement.spacing : 0.0f;

        for (size_t k = 0; k < lr.children.size(); ++k) {
            int ci = lr.children[k];
            cui::Vec2 sz = measure_node(ci, Constraints{0.0f, Constraints::Infinity, 0.0f, c.max_h});
            max_h = std::max(max_h, sz.y);
            int item_idx = lr.lazy_first + static_cast<int>(k);
            if (lr.lazy_row_state && item_idx >= 0 && item_idx < static_cast<int>(lr.lazy_row_state->item_widths.size())) {
                lr.lazy_row_state->item_widths[static_cast<size_t>(item_idx)] = sz.x;
            }
        }

        if (lr.lazy_row_state) {
            float total_w = 0.0f, first_x = 0.0f;
            const auto& widths = lr.lazy_row_state->item_widths;
            for (int i = 0; i < static_cast<int>(widths.size()); ++i) {
                if (i == lr.lazy_first) first_x = total_w;
                total_w += widths[static_cast<size_t>(i)];
                if (i + 1 < static_cast<int>(widths.size())) total_w += spacing;
            }
            lr.lazy_row_state->content_w = total_w;
            lr.lazy_stride = first_x;
        }

        float cur_x = lr.lazy_stride - (lr.lazy_row_state ? lr.lazy_row_state->scroll_x : 0.0f);
        for (int ci : lr.children) {
            Node& ch = nodes_[ci];
            ch.rel_x = lr.mod.padding.left + cur_x;
            ch.rel_y = lr.mod.padding.top;
            cur_x += ch.measured_w + spacing;
        }

        return {c.constrain_w(view_w), c.constrain_h(max_h)};
    }

    void place_and_draw(int idx, float parent_x, float parent_y, float parent_alpha, cui::Rect clip_rect) {
        Node& n = nodes_[idx];
        float x = parent_x + n.rel_x + n.mod.offset_x + n.mod.layer.translation_x;
        float y = parent_y + n.rel_y + n.mod.offset_y + n.mod.layer.translation_y;
        float alpha = parent_alpha * n.mod.layer.alpha;
        cui::Rect rect{x, y, n.measured_w, n.measured_h};
        n.abs_x = x;
        n.abs_y = y;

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

        if (n.mod.ripple && physics.enable_ripple) {
            auto rit = ripples_.find(n.id);
            if (rit != ripples_.end() && rit->second.alpha > 0.01f) {
                float rad = n.mod.has_bg ? n.mod.bg_radius
                          : (n.mod.has_border ? n.mod.border_radius : n.mod.layer.clip_radius);
                float min_dim = std::min(rect.w, rect.h);
                float max_corner_r = std::min(rad, min_dim * 0.5f);
                uint8_t state_a = static_cast<uint8_t>(std::clamp(
                    std::round(static_cast<float>(physics.ripple_max_alpha) * 0.45f * rit->second.alpha), 0.0f, 255.0f));
                uint8_t wave_a = static_cast<uint8_t>(std::clamp(
                    std::round(static_cast<float>(physics.ripple_max_alpha) * 0.75f * rit->second.alpha), 0.0f, 255.0f));
                cui::Color base_c = (n.mod.has_bg && n.mod.bg_color.rgba == theme_->accent.rgba)
                    ? theme_->accent_text : theme_->text;

                // Adaptive state layer matches the exact rounded/pill/circle shape
                ds.draw_round_rect(base_c.with_alpha(state_a), max_corner_r);

                // Inner radial wave converges toward center and stays inside rounded corners
                float prog = std::clamp(rit->second.radius / std::max(1.0f, rit->second.max_radius), 0.0f, 1.0f);
                float cx = rit->second.local_x + (rect.w * 0.5f - rit->second.local_x) * prog;
                float cy = rit->second.local_y + (rect.h * 0.5f - rit->second.local_y) * prog;
                float safe_r = std::min(rit->second.radius, min_dim * 0.5f);
                if (max_corner_r <= 2.0f) {
                    dl_->push_clip(rect);
                    ds.draw_circle(base_c.with_alpha(wave_a), rit->second.radius, {rit->second.local_x, rit->second.local_y});
                    dl_->pop_clip();
                } else {
                    ds.draw_circle(base_c.with_alpha(wave_a), safe_r, {cx, cy});
                }
            }
        }

        bool prev_blocked = input_blocked_;
        if (n.mod.block_child_input) input_blocked_ = true;

        // Hit-test clickable & interactive controls
        bool pointer_in = !input_blocked_ &&
                          clip_rect.contains(input_->pointer_pos) &&
                          rect.contains(input_->pointer_pos);
        if (pointer_in && n.mod.preserve_keyboard) {
            keep_keyboard_hit_this_frame_ = true;
        }
        if (n.mod.has_click && pointer_in) {
            top_hit_node_ = idx;
        }

        switch (n.kind) {
            case NodeKind::Text: {
                std::string_view tv = n.wrapped_text.empty() ? std::string_view(n.text) : std::string_view(n.wrapped_text);
                if (font_ && font_->loaded()) {
                    font_->emit_text(ds.raw_draw_list(),
                                     {rect.x + n.mod.padding.left, rect.y + n.mod.padding.top},
                                     tv, ds.apply_alpha(n.fg_color), n.font_scale,
                                     [this](size_t idx, uint32_t tid) { tex_bindings_.push_back({idx, tid}); });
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
                float pad = std::min(physics.slider_track_inset, rect.w * 0.25f);
                float track_w = std::max(1.0f, rect.w - pad * 2.0f);
                cui::Rect hit_r = rect.inset(-physics.slider_hit_padding);
                bool gesture_locked = physics.single_gesture_lock && active_drawer_dragging_;
                bool hit = !input_blocked_ && !gesture_locked &&
                           clip_rect.contains(input_->pointer_pos) && hit_r.contains(input_->pointer_pos);
                if (input_blocked_ || gesture_locked || is_gesture_claimed_by_other(n.id)) {
                    sst.dragging = false;
                } else if (input_->pointer_pressed && hit) {
                    if (claim_gesture(n.id)) {
                        sst.dragging = true;
                        slider_dragging_ = true;
                        horizontal_child_hit_ = true;
                    }
                } else if (!input_->pointer_down) {
                    sst.dragging = false;
                }

                float prop_t = (n.slider_max > n.slider_min)
                    ? std::clamp((n.slider_val - n.slider_min) / (n.slider_max - n.slider_min), 0.0f, 1.0f)
                    : 0.0f;
                float target_t = prop_t;

                if (sst.dragging && input_->pointer_down) {
                    slider_dragging_ = true;
                    horizontal_child_hit_ = true;
                    float t_ptr = std::clamp((input_->pointer_pos.x - (rect.x + pad)) / track_w, 0.0f, 1.0f);
                    target_t = t_ptr;
                    if (n.on_slider_change && n.slider_max > n.slider_min) {
                        n.on_slider_change(n.slider_min + t_ptr * (n.slider_max - n.slider_min));
                    }
                }

                if (sst.visual_t < 0.0f) sst.visual_t = target_t;
                float spd = sst.dragging ? physics.slider_drag_speed : physics.slider_speed;
                if (spd <= 0.0f) {
                    sst.visual_t = target_t;
                } else {
                    sst.visual_t += (target_t - sst.visual_t) * (1.0f - std::exp(-spd * dt_));
                }
                if (std::abs(target_t - sst.visual_t) < 0.0005f) {
                    sst.visual_t = target_t;
                }

                float press_target = sst.dragging ? 1.0f : 0.0f;
                sst.press_anim += (press_target - sst.press_anim) * (1.0f - std::exp(-physics.slider_halo_speed * dt_));
                if (std::abs(press_target - sst.press_anim) < 0.001f) {
                    sst.press_anim = press_target;
                }

                float t = std::clamp(sst.visual_t, 0.0f, 1.0f);
                float cy = rect.h * 0.5f;
                float cx = pad + track_w * t;
                float track_h = physics.slider_track_height;
                float track_y = cy - track_h * 0.5f;
                float track_r = track_h * 0.5f;

                ds.draw_round_rect(theme_->border, track_r, cui::Color{0}, 0.0f, {0.0f, track_y}, {rect.w, track_h});
                float fill_w = (t <= 0.001f) ? 0.0f : (t >= 0.999f ? rect.w : cx);
                if (fill_w > 0.0f) {
                    ds.draw_round_rect(theme_->accent, track_r, cui::Color{0}, 0.0f, {0.0f, track_y}, {fill_w, track_h});
                }
                if (sst.press_anim > 0.01f) {
                    float halo_r = physics.slider_thumb_radius + (physics.slider_halo_radius - physics.slider_thumb_radius) * sst.press_anim;
                    uint8_t halo_a = static_cast<uint8_t>(static_cast<float>(physics.slider_halo_alpha) * sst.press_anim);
                    ds.draw_circle(theme_->accent.with_alpha(halo_a), halo_r, {cx, cy});
                }
                float thumb_r = physics.slider_thumb_radius + (physics.slider_thumb_radius_pressed - physics.slider_thumb_radius) * sst.press_anim;
                ds.draw_circle(theme_->surface, thumb_r, {cx, cy}, theme_->accent, 2.0f);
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

            case NodeKind::TextField: {
                if (input_->pointer_pressed && pointer_in) {
                    field_hit_this_frame_ = true;
                    if (focused_field_id_ != n.field_id) {
                        focused_field_id_ = n.field_id;
                        cursor_blink_t_ = 0.0f;
                    }
                    if (keyboard_cb_) keyboard_cb_(true);
                }
                bool is_empty = n.text.empty();
                std::string_view show = n.wrapped_text.empty()
                    ? (is_empty ? std::string_view(n.placeholder) : std::string_view(n.text))
                    : std::string_view(n.wrapped_text);
                cui::Color tcol = is_empty ? theme_->text_muted : n.fg_color;

                float trail_h = (!n.children.empty()) ? nodes_[n.children[0]].measured_h : 0.0f;
                cui::Vec2 tsz = font_ ? font_->measure_text(show, n.font_scale)
                                      : cui::DrawList::measure_text(show, n.font_scale);
                float inner_h = std::max(1.0f, rect.h - n.mod.padding.top - n.mod.padding.bottom);
                float scroll_y_off = (tsz.y > inner_h) ? (inner_h - tsz.y) : 0.0f;
                float ty = n.mod.padding.top + ((tsz.y > inner_h) ? scroll_y_off : std::max(0.0f, (std::max(tsz.y, trail_h) - tsz.y) * 0.5f));

                if (font_ && font_->loaded()) {
                    font_->emit_text(ds.raw_draw_list(), {rect.x + n.mod.padding.left, rect.y + ty},
                                     show, ds.apply_alpha(tcol), n.font_scale,
                                     [this](size_t idx, uint32_t tid) { tex_bindings_.push_back({idx, tid}); });
                } else {
                    ds.draw_text(show, tcol, n.font_scale, {n.mod.padding.left, ty});
                }

                if (focused_field_id_ == n.field_id) {
                    float period = std::max(0.2f, physics.cursor_blink_period);
                    float phase = std::fmod(cursor_blink_t_, period);
                    if (phase < period * 0.5f) {
                        std::string_view cur_line = is_empty ? std::string_view{} : show;
                        size_t last_nl = cur_line.rfind('\n');
                        if (last_nl != std::string_view::npos) cur_line = cur_line.substr(last_nl + 1);
                        float cx = n.mod.padding.left + (font_ ? font_->measure_text(cur_line, n.font_scale).x
                                                               : cui::DrawList::measure_text(cur_line, n.font_scale).x);
                        float line_h = 8.0f * n.font_scale;
                        float cy = ty + std::max(0.0f, tsz.y - line_h);
                        ds.draw_rect(theme_->accent, {cx + 1.0f, cy}, {1.5f, line_h});
                    }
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
                    if (gesture_locked || is_gesture_claimed_by_other(n.id)) {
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
                            if (claim_gesture(n.id)) {
                                st->slop_passed = true;
                                st->last_y = input_->pointer_pos.y;
                            }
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

            case NodeKind::LazyRow: {
                if (n.lazy_row_state) {
                    auto* st = n.lazy_row_state;
                    float max_s = std::max(0.0f, st->content_w - rect.w);
                    bool gesture_locked = input_blocked_ || (physics.single_gesture_lock && active_drawer_dragging_);
                    if (gesture_locked || is_gesture_claimed_by_other(n.id)) {
                        st->dragging = false; st->slop_passed = false;
                    } else if (input_->pointer_pressed && pointer_in) {
                        st->dragging = true; st->slop_passed = false;
                        st->down_x = input_->pointer_pos.x; st->last_x = input_->pointer_pos.x;
                        st->velocity_x = 0.0f;
                        horizontal_child_hit_ = true;
                    } else if (st->dragging && input_->pointer_down) {
                        if (!st->slop_passed && std::abs(input_->pointer_pos.x - st->down_x) >= physics.touch_slop) {
                            if (claim_gesture(n.id)) {
                                st->slop_passed = true; st->last_x = input_->pointer_pos.x;
                            }
                        }
                        if (st->slop_passed) {
                            float dx = (input_->pointer_pos.x - st->last_x) * physics.scroll_speed;
                            st->last_x = input_->pointer_pos.x;
                            float factor = (st->scroll_x < 0.0f || st->scroll_x > max_s) ? physics.overscroll_resistance : 1.0f;
                            st->scroll_x -= dx * factor;
                            st->velocity_x = st->velocity_x * 0.65f + ((-dx * factor) / dt_) * 0.35f;
                        }
                    } else {
                        st->dragging = false; st->slop_passed = false;
                        if (std::abs(st->velocity_x) > 8.0f) {
                            st->scroll_x += st->velocity_x * dt_;
                            st->velocity_x *= std::exp(-physics.scroll_friction * dt_);
                        } else st->velocity_x = 0.0f;
                        if (st->scroll_x < 0.0f) {
                            st->scroll_x *= std::exp(-physics.overscroll_spring * dt_);
                            if (st->scroll_x > -0.5f) st->scroll_x = 0.0f;
                        } else if (st->scroll_x > max_s) {
                            float over = (st->scroll_x - max_s) * std::exp(-physics.overscroll_spring * dt_);
                            st->scroll_x = over < 0.5f ? max_s : (max_s + over);
                        }
                    }
                    st->scroll_x = std::clamp(st->scroll_x, -physics.overscroll_max, max_s + physics.overscroll_max);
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

    bool is_right_drawer(DrawerSide side) const {
        switch (side) {
            case DrawerSide::Left:  return false;
            case DrawerSide::Right: return true;
            case DrawerSide::Start: return physics.rtl;
            case DrawerSide::End:   return !physics.rtl;
        }
        return false;
    }

    void update_drawer_physics(cui::WidgetId drawer_id, DrawerState& st, float drawer_width, bool from_right = false) {
        if (!input_) return;
        float w = std::max(1.0f, drawer_width);
        float sign = from_right ? -1.0f : 1.0f;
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
            float dist_from_edge = from_right ? (root_x_ + root_w_ - st.down_x) : (st.down_x - root_x_);
            if (slider_dragging_ || is_gesture_claimed_by_other(drawer_id) ||
                (!st.is_open && horizontal_child_hit_ && dist_from_edge > physics.drawer_yield_edge_zone)) {
                st.tracking = false;
                st.dragging = false;
                return;
            }
            float dx_total = input_->pointer_pos.x - st.down_x;
            float dy_total = input_->pointer_pos.y - st.down_y;
            if (!st.dragging) {
                bool dir_ok = (!st.is_open && (dx_total * sign) >= physics.drawer_touch_slop) ||
                              (st.is_open && std::abs(dx_total) >= physics.drawer_touch_slop);
                if (dir_ok && std::abs(dx_total) > std::abs(dy_total)) {
                    if (claim_gesture(drawer_id)) {
                        st.dragging = true;
                        st.last_x = input_->pointer_pos.x;
                    }
                } else if (std::abs(dy_total) >= 12.0f) {
                    st.tracking = false; // vertical scroll takes precedence
                }
            }
            if (st.dragging) {
                active_drawer_dragging_ = true;
                float step_x = input_->pointer_pos.x - st.last_x;
                st.last_x = input_->pointer_pos.x;
                st.progress = std::clamp(st.start_progress + (dx_total * sign) / w, 0.0f, 1.0f);
                float inst_v = ((step_x * sign) / w) / dt_;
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
                // Find longest UTF-8 prefix fitting in max_w
                size_t end = pos;
                size_t last_good = pos;
                size_t last_space = std::string_view::npos;
                while (end < seg.size()) {
                    size_t next_end = end + 1;
                    while (next_end < seg.size() && (static_cast<uint8_t>(seg[next_end]) & 0xC0) == 0x80) {
                        ++next_end;
                    }
                    if (measure_seg(seg.substr(pos, next_end - pos)) > max_w) break;
                    if (seg[next_end - 1] == ' ') last_space = next_end - 1;
                    last_good = next_end;
                    end = next_end;
                }
                if (last_good == pos) {
                    last_good = pos + 1;
                    while (last_good < seg.size() && (static_cast<uint8_t>(seg[last_good]) & 0xC0) == 0x80) {
                        ++last_good;
                    }
                }
                size_t fit_end = last_good;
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
    struct RippleState {
        float local_x = 0.0f;
        float local_y = 0.0f;
        float radius = 0.0f;
        float max_radius = 24.0f;
        float alpha = 0.0f;
        bool holding = false;
    };

    float root_x_ = 0.0f;
    float root_w_ = 0.0f;
    float root_h_ = 0.0f;
    float ime_bottom_dp_ = 0.0f;
    float animated_ime_bottom_dp_ = 0.0f;
    std::unordered_map<cui::WidgetId, RippleState> ripples_;
    float navbar_left_dp_ = 0.0f;
    float navbar_right_dp_ = 0.0f;
    float navbar_bottom_dp_ = 0.0f;
    float dt_ = 0.016f;

    HookRuntime hooks_;
    std::vector<const ImportableHooks*> external_hooks_;
    std::vector<Node> nodes_;
    std::vector<int> parent_stack_;
    std::vector<int> pending_clicks_;
    std::vector<TextureBindingEntry> tex_bindings_;
    std::vector<KeyEvent> pending_keys_;
    std::function<void(bool)> keyboard_cb_;
    cui::WidgetId focused_field_id_ = 0;
    float cursor_blink_t_ = 0.0f;
    bool field_hit_this_frame_ = false;
    bool keep_keyboard_hit_this_frame_ = false;
    int top_hit_node_ = -1;
    bool slider_dragging_ = false;
    bool input_blocked_ = false;
    bool active_drawer_dragging_ = false;
    cui::WidgetId active_gesture_id_ = 0;
    bool horizontal_child_hit_ = false;
};

} // namespace cui::compose
