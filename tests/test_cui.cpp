#include <cui/cui.hpp>

#include <cassert>
#include <chrono>
#include <cstdio>

static void test_types_and_colors() {
    cui::Color c = cui::Color::hex(0x1F6C9F, 200);
    assert(c.r() == 0x1F);
    assert(c.g() == 0x6C);
    assert(c.b() == 0x9F);
    assert(c.a() == 200);

    cui::Rect r{10.0f, 20.0f, 100.0f, 50.0f};
    assert(r.contains(10.0f, 20.0f));
    assert(r.contains(110.0f, 70.0f));
    assert(!r.contains(9.0f, 20.0f));

    cui::Rect ri = r.inset(5.0f);
    assert(ri.x == 15.0f && ri.y == 25.0f && ri.w == 90.0f && ri.h == 40.0f);
}

static void test_font_atlas() {
    uint8_t atlas[128 * 64];
    cui::generate_font_atlas_r8(atlas);
    // 'A' is index 33 ('A' - 32 = 33). gx = (33 % 16) * 8 = 8, gy = (33 / 16) * 8 = 16.
    int nonzero = 0;
    for (int y = 16; y < 24; ++y) {
        for (int x = 8; x < 16; ++x) {
            if (atlas[y * 128 + x] == 255) ++nonzero;
        }
    }
    assert(nonzero > 10);
}

static void test_widgets_and_input() {
    cui::Context ui;
    bool toggle_val = false;
    float slider_val = 0.25f;

    // Frame 1: pointer down at button center
    // Default padding=16, heading/label/button layout
    ui.begin_frame(400.0f, 800.0f, 2.0f, 0.016f);
    ui.begin_card();
    bool clicked1 = ui.button("Save", 120.0f, 40.0f);
    ui.toggle("Enabled", &toggle_val);
    ui.slider("Volume", &slider_val, 0.0f, 1.0f, 200.0f);
    ui.end_card();
    ui.end_frame();
    assert(!clicked1);
    assert(ui.draw_list().instance_count() > 0);

    // Click inside button: card starts at (16, 16) with padding 16 -> button at (32, 32, 120, 40)
    ui.set_pointer_down(true, 60.0f, 50.0f);
    ui.begin_frame(400.0f, 800.0f, 2.0f, 0.016f);
    ui.begin_card();
    bool clicked2 = ui.button("Save", 120.0f, 40.0f);
    ui.end_card();
    ui.end_frame();
    assert(!clicked2); // pressed, not released yet

    ui.set_pointer_down(false, 60.0f, 50.0f);
    ui.begin_frame(400.0f, 800.0f, 2.0f, 0.016f);
    ui.begin_card();
    bool clicked3 = ui.button("Save", 120.0f, 40.0f);
    ui.end_card();
    ui.end_frame();
    assert(clicked3); // released inside button -> clicked!
}

static void test_clipping_and_scroll() {
    cui::Context ui;
    ui.set_pointer_pos(100.0f, 100.0f);
    ui.add_scroll(-2.0f); // scroll down

    ui.begin_frame(400.0f, 800.0f, 2.0f, 0.016f);
    ui.begin_scroll("list", 300.0f, 150.0f);
    for (int i = 0; i < 20; ++i) {
        ui.button("Item", 200.0f, 36.0f);
    }
    ui.end_scroll();
    ui.end_frame();

    // Verify instances inside scroll have clipped bounds <= (316*2, 166*2)
    const auto& insts = ui.draw_list().instances();
    assert(insts.size() > 20);
    // Last button instance should have clip.w <= (16 + 150) * 2 = 332
    assert(insts.back().clip[3] <= 332.0f);
}

static void benchmark_10k_widgets() {
    cui::Context ui;
    // Warm up capacity
    ui.begin_frame(1080.0f, 2400.0f, 2.5f, 0.016f);
    for (int i = 0; i < 2000; ++i) {
        ui.button("Btn", 120.0f, 36.0f);
    }
    ui.end_frame();

    const int frames = 100;
    auto t0 = std::chrono::steady_clock::now();
    size_t total_instances = 0;
    for (int f = 0; f < frames; ++f) {
        ui.begin_frame(1080.0f, 2400.0f, 2.5f, 0.016f);
        for (int i = 0; i < 2000; ++i) {
            ui.button("Btn", 120.0f, 36.0f);
        }
        ui.end_frame();
        total_instances += ui.draw_list().instance_count();
    }
    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::printf("[bench] 100 frames x 2000 widgets (%zu total instances): %.2f ms (%.3f ms/frame)\n",
                total_instances, ms, ms / frames);
}

static void test_css_stylesheet() {
    cui::StyleSheet css;
    css.parse(R"(
        /* Minimalist card & button rules */
        .card {
            background: #FFFFFF;
            border: 1px solid #EAEAEA;
            border-radius: 10px;
            padding: 16px 20px;
            gap: 8px;
        }
        .btn {
            background: #111111;
            color: #FFFFFF;
            border-radius: 6px;
            padding: 10px 18px;
            font-size: 16px;
        }
        .btn:hover {
            background: #333333;
        }
        .btn-outline {
            background: #FFFFFF;
            color: #111111;
            border: 1px solid #EAEAEA;
        }
    )");

    cui::Style card = css.resolve(".card");
    assert(card.has(cui::Style::F_BG));
    assert(card.bg_val.r() == 0xFF && card.bg_val.g() == 0xFF);
    assert(card.border_w_val == 1.0f);
    assert(card.radius_val == 10.0f);
    assert(card.padding_val.top == 16.0f && card.padding_val.left == 20.0f);

    cui::Style btn_hov = css.resolve(".btn", true, false);
    assert(btn_hov.bg_val.r() == 0x33 && btn_hov.color_val.r() == 0xFF);

    cui::Style outline = css.resolve(".btn .btn-outline");
    assert(outline.bg_val.r() == 0xFF && outline.color_val.r() == 0x11);
    assert(outline.radius_val == 6.0f); // inherited from .btn

    cui::Context ui;
    ui.use_stylesheet(&css);
    ui.begin_frame(400.0f, 800.0f, 1.0f, 0.016f);
    ui.begin_box(".card");
    ui.styled_label("CSS Styled", ".btn-outline");
    ui.styled_button("Save", ".btn");
    ui.end_box();
    ui.end_frame();
    assert(ui.draw_list().instance_count() > 3);
}

int main() {
    test_types_and_colors();
    test_font_atlas();
    test_widgets_and_input();
    test_clipping_and_scroll();
    test_css_stylesheet();
    benchmark_10k_widgets();
    std::printf("All cui tests passed.\n");
    return 0;
}
