#pragma once

#include "compose.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace cui::compose {

// -----------------------------------------------------------------------------
// Selection & Progress Controls
// -----------------------------------------------------------------------------

inline void Checkbox(ComposeScope& c, std::string_view key, bool checked,
                     std::function<void(bool)> on_checked_change, Modifier m = {}) {
    float t = c.animate_float_as_state(key, checked ? 1.0f : 0.0f, c.physics.switch_speed);
    cui::Color bg = c.animate_color_as_state(
        std::string(key) + "_bg", checked ? c.theme().accent : c.theme().surface, c.physics.switch_speed);
    cui::Color bc = checked ? c.theme().accent : c.theme().border_strong;

    m.size(20.0f).background(bg, 4.0f).border(1.5f, bc, 4.0f)
     .clickable([checked, cb = std::move(on_checked_change)]() {
         if (cb) cb(!checked);
     });
    c.Box(std::move(m), Alignment::Center(), false, [&]() {
        if (t > 0.15f) {
            c.Icon(icons::Check(), 14.0f, c.theme().accent_text, mod().alpha(t));
        }
    });
}

inline void RadioButton(ComposeScope& c, std::string_view key, bool selected,
                        std::function<void()> on_click, Modifier m = {}) {
    float t = c.animate_float_as_state(key, selected ? 1.0f : 0.0f, c.physics.switch_speed);
    cui::Color bc = selected ? c.theme().accent : c.theme().border_strong;
    m.size(20.0f).border(1.8f, bc, 10.0f).clickable(std::move(on_click));
    c.Box(std::move(m), Alignment::Center(), false, [&]() {
        if (t > 0.05f) {
            c.Box(mod().size(10.0f * t).background(c.theme().accent, 5.0f), []() {});
        }
    });
}

template <typename ContentFn>
inline void FloatingActionButton(ComposeScope& c, std::function<void()> on_click,
                                 Modifier m, ContentFn&& content) {
    if (!m.has_bg) m.background(c.theme().accent, 16.0f);
    if (m.width < 0.0f) m.set_width(52.0f);
    if (m.height < 0.0f) m.set_height(52.0f);
    m.clickable(std::move(on_click));
    c.Box(std::move(m), Alignment::Center(), false, std::forward<ContentFn>(content));
}

inline void CircularProgressIndicator(ComposeScope& c, std::string_view key,
                                      float progress = -1.0f, float size_dp = 28.0f) {
    float& phase = c.runtime().remember<float>(key, []() { return 0.0f; });
    phase += c.dt() * c.material.spinner_speed;
    float stroke_w = c.material.spinner_stroke_width;
    int segs = std::max(16, c.material.spinner_segments);
    bool show_track = c.material.spinner_show_track;
    c.Box(mod().size(size_dp).draw_behind([progress, phase, stroke_w, segs, show_track, accent = c.theme().accent, track = c.theme().border](DrawScope& ds) {
        cui::Vec2 sz = ds.size();
        float r = std::max(1.0f, std::min(sz.x, sz.y) * 0.5f - stroke_w * 0.5f - 1.0f);
        cui::Vec2 center{sz.x * 0.5f, sz.y * 0.5f};
        if (show_track) ds.draw_circle(cui::Color{0}, r, center, track, stroke_w);
        constexpr float kRadToDeg = 57.2957795f;
        float start_deg = -90.0f;
        float sweep_deg = 0.0f;
        if (progress < 0.0f) {
            float wave = 0.5f + 0.5f * std::sin(phase * 0.7f);
            sweep_deg = 55.0f + 215.0f * wave;
            start_deg = phase * kRadToDeg + 60.0f * std::sin(phase * 0.35f);
        } else {
            sweep_deg = 360.0f * std::clamp(progress, 0.0f, 1.0f);
        }
        if (sweep_deg > 0.5f) {
            ds.draw_gradient_ring({accent}, r, stroke_w, center, start_deg, sweep_deg, segs);
        }
    }), []() {});
}

// -----------------------------------------------------------------------------
// TabRow & Scaffold
// -----------------------------------------------------------------------------

inline void TabRow(ComposeScope& c, std::string_view key, int selected_index,
                   const std::vector<std::string_view>& tabs,
                   std::function<void(int)> on_select, Modifier m = {}) {
    if (tabs.empty()) return;
    if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
    if (!m.has_bg) m.background(c.theme().surface, 0.0f);
    float anim_idx = c.animate_float_as_state(key, static_cast<float>(selected_index), c.physics.tab_indicator_speed);
    const auto& mc = c.material;

    c.Column(std::move(m), Arrangement::Top(), Alignment::Start(), [&]() {
        c.Row(mod().fill_max_width(), Arrangement::Start(), Alignment::CenterVertically(), [&]() {
            for (int i = 0; i < static_cast<int>(tabs.size()); ++i) {
                bool sel = (i == selected_index);
                c.Box(mod().weight(1.0f).padding_hv(mc.tab_padding_h, mc.tab_padding_v).clickable([on_select, i]() {
                    if (on_select) on_select(i);
                }), Alignment::Center(), false, [&]() {
                    c.Text(tabs[static_cast<size_t>(i)], {},
                           sel ? c.theme().text : c.theme().text_muted, 1.4f);
                });
            }
        });
        float ind_h = mc.tab_indicator_height;
        c.Box(mod().fill_max_width().set_height(ind_h).draw_behind([anim_idx, ind_h, rtl = c.physics.rtl, cnt = static_cast<int>(tabs.size()), accent = c.theme().accent, border = c.theme().border](DrawScope& ds) {
            float w = ds.size().x;
            ds.draw_rect(border, {0.0f, ind_h * 0.5f}, {w, 1.0f});
            float tab_w = w / static_cast<float>(std::max(1, cnt));
            float pos_idx = rtl ? (static_cast<float>(cnt - 1) - anim_idx) : anim_idx;
            ds.draw_rect(accent, {pos_idx * tab_w, 0.0f}, {tab_w, ind_h});
        }), []() {});
    });
}

template <typename TopFn, typename BotFn, typename FabFn, typename SnackFn, typename BodyFn>
inline void Scaffold(ComposeScope& c, Modifier m,
                     TopFn&& top_bar, BotFn&& bottom_bar, FabFn&& fab,
                     SnackFn&& snackbar_host, BodyFn&& body) {
    if (m.width < 0.0f && m.fill_w_fraction <= 0.0f) m.fill_max_width();
    if (m.height < 0.0f && m.fill_h_fraction <= 0.0f) m.fill_max_height();
    float& fab_h = c.runtime().remember<float>("__scaffold_fab_h__", []() { return 0.0f; });
    float prev_fab_h = fab_h;
    fab_h = 0.0f;
    c.Column(std::move(m), Arrangement::Top(), Alignment::Start(), [&]() {
        top_bar();
        c.Box(mod().fill_max_width().weight(1.0f), Alignment::TopStart(), false, [&]() {
            body();
            c.Box(mod().fill_max_size().padding_all(16.0f),
                  Alignment::BottomEnd(), false, [&]() {
                c.Box(mod().draw_behind([&fab_h](DrawScope& ds) {
                    fab_h = ds.bounds().h;
                }), Alignment::BottomEnd(), false, std::forward<FabFn>(fab));
            });
            float snack_bot = c.material.snackbar_margin + (prev_fab_h > 1.0f ? (prev_fab_h + 16.0f) : 0.0f);
            c.Box(mod().fill_max_size().padding_ltrb(c.material.snackbar_margin, c.material.snackbar_margin, c.material.snackbar_margin, snack_bot)
                       .z_index(c.material.snackbar_z_index),
                  Alignment::BottomCenter(), false, std::forward<SnackFn>(snackbar_host));
        });
        bottom_bar();
    });
}

template <typename TopFn, typename BotFn, typename FabFn, typename BodyFn>
inline void Scaffold(ComposeScope& c, Modifier m,
                     TopFn&& top_bar, BotFn&& bottom_bar, FabFn&& fab, BodyFn&& body) {
    Scaffold(c, std::move(m),
             std::forward<TopFn>(top_bar),
             std::forward<BotFn>(bottom_bar),
             std::forward<FabFn>(fab),
             []() {},
             std::forward<BodyFn>(body));
}

// -----------------------------------------------------------------------------
// Overlays: AlertDialog, ModalBottomSheet, SnackbarHost, DropdownMenu
// -----------------------------------------------------------------------------

template <typename ConfirmFn, typename DismissFn>
inline void AlertDialog(ComposeScope& c, bool open, std::function<void()> on_dismiss,
                        std::string_view title, std::string_view message,
                        ConfirmFn&& confirm_btn, DismissFn&& dismiss_btn) {
    if (!open) return;
    const auto& mc = c.material;
    c.Box(mod().fill_max_size()
               .background(cui::Color::from_rgba(0, 0, 0, mc.dialog_scrim_alpha))
               .z_index(mc.dialog_z_index)
               .no_ripple()
               .clickable(std::move(on_dismiss)),
          Alignment::Center(), false, [&]() {
        c.Card(mod().set_width(mc.dialog_width).padding_all(mc.dialog_padding).z_index(mc.dialog_z_index + 1.0f).no_ripple().clickable([]() {}), [&]() {
            c.Text(title, {}, c.theme().text, 1.9f);
            c.Text(message, {}, c.theme().text_muted, 1.4f);
            c.Row(mod().fill_max_width(), Arrangement::spaced_by(8.0f, Alignment::End()), Alignment::CenterVertically(), [&]() {
                dismiss_btn();
                confirm_btn();
            });
        });
    });
}

struct BottomSheetState {
    bool is_open = false;
    float progress = 0.0f;
    bool dragging = false;
    float down_y = 0.0f;
    float start_p = 0.0f;

    void show() { is_open = true; }
    void hide() { is_open = false; }
};

template <typename ContentFn>
inline void ModalBottomSheet(ComposeScope& c, BottomSheetState& st, float sheet_height_dp,
                             Modifier m, ContentFn&& content) {
    float target = st.is_open ? 1.0f : 0.0f;
    const auto& in = c.input();
    const auto& mc = c.material;
    const auto& ph = c.physics;
    float nav_b = c.navbar_bottom_dp();
    float h = std::max(1.0f, sheet_height_dp);
    float total_h = h + nav_b;
    float sheet_top = c.root_size().y - h * st.progress;

    cui::WidgetId sheet_gid = cui::hash_id("__bottom_sheet__");
    if (st.is_open && in.pointer_pressed && !c.is_gesture_claimed_by_other(sheet_gid) &&
        in.pointer_pos.y >= sheet_top - ph.sheet_handle_hit_above &&
        in.pointer_pos.y <= sheet_top + ph.sheet_handle_hit_below) {
        if (c.claim_gesture(sheet_gid)) {
            st.dragging = true;
            st.down_y = in.pointer_pos.y;
            st.start_p = st.progress;
        }
    } else if (st.dragging && in.pointer_down) {
        float dy = in.pointer_pos.y - st.down_y;
        st.progress = std::clamp(st.start_p - dy / total_h, 0.0f, 1.0f);
    } else {
        if (st.dragging) {
            st.dragging = false;
            st.is_open = (st.progress >= ph.sheet_dismiss_threshold);
            target = st.is_open ? 1.0f : 0.0f;
        }
        st.progress += (target - st.progress) * (1.0f - std::exp(-ph.sheet_anim_speed * c.dt()));
        if (std::abs(target - st.progress) < 0.002f) st.progress = target;
    }

    if (st.progress <= 0.005f && !st.is_open) return;

    uint8_t scrim_a = static_cast<uint8_t>(std::round(mc.sheet_scrim_alpha * st.progress));
    c.Box(mod().fill_max_size()
               .background(cui::Color::from_rgba(0, 0, 0, scrim_a))
               .draw_behind([scrim_a, nav_b](DrawScope& ds) {
                   if (nav_b > 0.0f) {
                       cui::Vec2 sz = ds.size();
                       ds.draw_rect(cui::Color::from_rgba(0, 0, 0, scrim_a), {0.0f, sz.y}, {sz.x, nav_b});
                   }
               })
               .z_index(mc.sheet_z_index)
               .no_ripple()
               .clickable([&st]() { if (!st.dragging) st.hide(); }),
          Alignment::BottomCenter(), false, [&]() {
        float oy = total_h * (1.0f - st.progress) + nav_b;
        float sr = mc.sheet_corner_radius;
        Modifier sm = std::move(m);
        sm.fill_max_width().set_height(total_h).offset(0.0f, oy).z_index(mc.sheet_z_index + 1.0f)
          .background(c.theme().surface, sr)
          .draw_behind([bg = c.theme().surface, sr](DrawScope& ds) {
              cui::Vec2 sz = ds.size();
              if (sz.y > sr) {
                  // Square off bottom corners so sheet blends seamlessly into screen bottom
                  ds.draw_rect(bg, {0.0f, sr}, {sz.x, sz.y - sr});
              }
          })
          .padding_ltrb(mc.sheet_padding_h, mc.sheet_padding_top, mc.sheet_padding_h, mc.sheet_padding_bottom + nav_b)
          .no_ripple()
          .clickable([]() {});
        c.Column(std::move(sm), Arrangement::spaced_by(mc.sheet_content_spacing), Alignment::CenterHorizontally(), [&]() {
            c.Box(mod().size(mc.sheet_handle_width, mc.sheet_handle_height).background(c.theme().border_strong, mc.sheet_handle_height * 0.5f), []() {});
            content();
        });
    });
}

struct SnackbarHostState {
    std::string message;
    float remaining_s = 0.0f;

    void show(std::string msg, float duration_s = 3.0f) {
        message = std::move(msg);
        remaining_s = duration_s;
    }
};

inline void SnackbarHost(ComposeScope& c, SnackbarHostState& st, Modifier m = {}) {
    if (st.remaining_s <= 0.0f) return;
    const auto& mc = c.material;
    st.remaining_s = std::max(0.0f, st.remaining_s - c.dt());
    float a = std::clamp(st.remaining_s * 3.0f, 0.0f, 1.0f);
    Modifier bm = std::move(m);
    if (bm.width < 0.0f && bm.fill_w_fraction <= 0.0f) bm.fill_max_width();
    bm.background(c.theme().accent, mc.snackbar_corner_radius)
      .padding_hv(14.0f, 10.0f)
      .z_index(mc.snackbar_z_index)
      .alpha(a);
    c.Row(std::move(bm), Arrangement::SpaceBetween(), Alignment::CenterVertically(), [&]() {
        c.Text(st.message, mod().weight(1.0f), c.theme().accent_text, 1.35f);
        c.Box(mod().padding_all(4.0f).keep_keyboard().clickable([&st]() { st.remaining_s = 0.0f; }),
              Alignment::Center(), false, [&]() {
            c.Icon(icons::Close(), 14.0f, c.theme().accent_text);
        });
    });
}

template <typename ContentFn>
inline void DropdownMenu(ComposeScope& c, bool expanded, std::function<void()> on_dismiss,
                         Modifier m, ContentFn&& content) {
    if (!expanded) return;
    const auto& mc = c.material;
    c.Box(mod().fill_max_size().z_index(mc.dropdown_z_index).no_ripple().clickable(std::move(on_dismiss)),
          Alignment::TopEnd(), false, [&]() {
        Modifier dm = std::move(m);
        if (!dm.has_bg) dm.background(c.theme().surface, mc.dropdown_corner_radius);
        if (!dm.has_border) dm.border(c.theme().border_width, c.theme().border, mc.dropdown_corner_radius);
        dm.padding_all(mc.dropdown_padding).z_index(mc.dropdown_z_index + 1.0f).no_ripple().clickable([]() {});
        c.Column(std::move(dm), Arrangement::spaced_by(mc.dropdown_item_spacing), Alignment::Start(), std::forward<ContentFn>(content));
    });
}

} // namespace cui::compose
