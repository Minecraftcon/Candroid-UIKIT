#include <cui_compose/compose.hpp>

#include <cassert>
#include <cstdio>

namespace cc = cui::compose;

static void test_constraints_and_alignment() {
    cc::Constraints c = cc::Constraints::fixed(200.0f, 100.0f);
    assert(c.has_fixed_w() && c.has_fixed_h());
    assert(c.constrain_w(300.0f) == 200.0f);
    assert(c.constrain_h(50.0f) == 100.0f);

    cui::Vec2 p = cc::Alignment::Center().align({40.0f, 20.0f}, {200.0f, 100.0f});
    assert(p.x == 80.0f && p.y == 40.0f);

    cui::Vec2 br = cc::Alignment::BottomEnd().align({40.0f, 20.0f}, {200.0f, 100.0f});
    assert(br.x == 160.0f && br.y == 80.0f);
}

static void test_arrangements() {
    float sizes[3] = {20.0f, 30.0f, 10.0f};
    float pos[3]{};

    cc::Arrangement::SpaceBetween().arrange(100.0f, sizes, 3, pos);
    // total=100, consumed=60 -> gap=20 -> 0, 40, 90
    assert(pos[0] == 0.0f && pos[1] == 40.0f && pos[2] == 90.0f);

    cc::Arrangement::Center().arrange(100.0f, sizes, 3, pos);
    // start = (100-60)/2 = 20 -> 20, 40, 70
    assert(pos[0] == 20.0f && pos[1] == 40.0f && pos[2] == 70.0f);

    cc::Arrangement::spaced_by(10.0f).arrange(100.0f, sizes, 3, pos);
    assert(pos[0] == 0.0f && pos[1] == 30.0f && pos[2] == 70.0f);
}

static void test_hooks_and_effects() {
    cui::Context ui;
    cc::ComposeScope compose;

    int disposed_count = 0;
    int launched_count = 0;
    int side_effect_count = 0;
    int hook_begin_count = 0;

    cc::ImportableHooks ext_hooks;
    ext_hooks.on_begin_compose = [&](cc::ComposeScope&) { ++hook_begin_count; };
    compose.install_hooks(&ext_hooks);

    // Frame 1: dep_hash = 1
    ui.begin_frame(400.0f, 800.0f, 1.0f, 0.016f);
    compose.begin(ui, 400.0f, 800.0f);
    auto& counter = compose.remember_state<int>("cnt", 10);
    assert(counter.get() == 10);
    counter.set(42);
    compose.disposable_effect("disp", 1, [&]() {
        return [&]() { ++disposed_count; };
    });
    compose.launched_effect("launch", 1, [&]() { ++launched_count; });
    compose.side_effect([&]() { ++side_effect_count; });
    compose.end();
    ui.end_frame();

    assert(hook_begin_count == 1);
    assert(launched_count == 1);
    assert(side_effect_count == 1);
    assert(disposed_count == 0);

    // Frame 2: dep_hash changes to 2 -> previous disposable disposed, launched re-runs, remembered state persists
    ui.begin_frame(400.0f, 800.0f, 1.0f, 0.016f);
    compose.begin(ui, 400.0f, 800.0f);
    auto& counter2 = compose.remember_state<int>("cnt", 10);
    assert(counter2.get() == 42);
    compose.disposable_effect("disp", 2, [&]() {
        return [&]() { ++disposed_count; };
    });
    compose.launched_effect("launch", 2, [&]() { ++launched_count; });
    compose.end();
    ui.end_frame();

    assert(disposed_count == 1);
    assert(launched_count == 2);
}

static void test_compose_layout_widgets_and_lazy_column() {
    cui::StyleSheet css;
    css.parse(R"(
        .card { background: #FFFFFF; border: 1px solid #EAEAEA; border-radius: 8px; padding: 12px; }
        .btn  { background: #111111; color: #FFFFFF; border-radius: 6px; padding: 8px 14px; }
    )");

    cui::Context ui;
    ui.use_stylesheet(&css);
    cc::ComposeScope compose;

    int lazy_built_count = 0;
    bool clicked = false;

    ui.begin_frame(360.0f, 640.0f, 2.0f, 0.016f);
    compose.begin(ui, 360.0f, 640.0f);
    compose.Column(cc::mod().fill_max_size().padding_all(12.0f), cc::Arrangement::spaced_by(8.0f), cc::Alignment::Start(), [&]() {
        compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
            compose.Text("Title", cc::mod().weight(1.0f));
            compose.Button("Action", [&]() { clicked = true; }, cc::mod().css(".btn"));
        });
        compose.Box(cc::mod().fill_max_width().set_height(60.0f).css(".card"), cc::Alignment::Center(), false, [&]() {
            compose.Text("Centered");
        });
        // 1000 items in LazyColumn: virtualization should only build visible window (~15 items), not 1000!
        compose.LazyColumn("big_list", 1000, cc::mod().fill_max_width().weight(1.0f), cc::Arrangement::spaced_by(4.0f), [&](int i) {
            ++lazy_built_count;
            char buf[24];
            std::snprintf(buf, sizeof(buf), "Row %d", i);
            compose.Text(buf);
        });
    });
    compose.end();
    ui.end_frame();

    assert(!clicked);
    assert(lazy_built_count > 0 && lazy_built_count < 30);
    assert(ui.draw_list().instance_count() > 10);
}

static void test_physics_config_and_drawer() {
    cui::Context ui;
    cc::ComposeScope compose;
    assert(compose.physics.drawer_stiffness == 260.0f);
    assert(compose.physics.scroll_friction == 4.5f);

    compose.physics.drawer_stiffness = 400.0f;
    compose.physics.drawer_damping = 40.0f;
    compose.physics.scroll_speed = 1.25f;

    cc::ComposeScope::DrawerState drawer;
    drawer.open();
    for (int i = 0; i < 30; ++i) {
        ui.begin_frame(360.0f, 640.0f, 1.0f, 0.016f);
        compose.begin(ui, 360.0f, 640.0f, 0.016f);
        compose.ModalNavigationDrawer("d", drawer, 220.0f, cc::mod().fill_max_size(),
            [&]() { compose.Text("Drawer"); },
            [&]() { compose.Text("Main"); });
        compose.end();
        ui.end_frame();
    }
    assert(drawer.progress > 0.95f);

    // While drawer is open, wheel/drag over background LazyColumn must NOT scroll it
    ui.set_pointer_pos(200.0f, 300.0f);
    ui.add_scroll(-5.0f);
    ui.begin_frame(360.0f, 640.0f, 1.0f, 0.016f);
    compose.begin(ui, 360.0f, 640.0f, 0.016f);
    compose.ModalNavigationDrawer("d", drawer, 220.0f, cc::mod().fill_max_size(),
        [&]() { compose.Text("Drawer"); },
        [&]() {
            compose.LazyColumn("bg_list", 50, cc::mod().fill_max_size(), cc::Arrangement::spaced_by(4.0f), [&](int i) {
                compose.Text("Row " + std::to_string(i));
            });
        });
    compose.end();
    ui.end_frame();

    auto& bg_st = compose.remember<cc::ComposeScope::LazyState>("bg_list", []() { return cc::ComposeScope::LazyState{}; });
    assert(bg_st.scroll_y == 0.0f);
}

static void test_icons_and_svg() {
    cc::VectorIcon svg = cc::parse_svg(R"(
        <svg viewBox="0 0 24 24" stroke-width="2">
            <path d="M4 12h16M4 6h16M4 18h16"/>
            <circle cx="12" cy="12" r="3"/>
        </svg>
    )");
    assert(svg.view_w == 24.0f && svg.view_h == 24.0f);
    assert(svg.segs.size() == 3);
    assert(svg.circles.size() == 1);

    auto rgba = cc::rasterize_vector_rgba(cc::icons::Send(), 32);
    assert(rgba.size() == 32u * 32u * 4u);
    int nonzero_alpha = 0;
    for (size_t i = 3; i < rgba.size(); i += 4) {
        if (rgba[i] > 128) ++nonzero_alpha;
    }
    assert(nonzero_alpha > 20);

    cui::Context ui;
    cc::ComposeScope compose;
    ui.begin_frame(360.0f, 640.0f, 1.0f, 0.016f);
    compose.begin(ui, 360.0f, 640.0f, 0.016f);
    compose.Row(cc::mod().fill_max_width(), cc::Arrangement::spaced_by(8.0f), cc::Alignment::CenterVertically(), [&]() {
        compose.Icon(cc::icons::Menu(), 20.0f);
        compose.IconSvg(R"(<svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="8"/></svg>)", 20.0f);
    });
    compose.end();
    ui.end_frame();
}

int main() {
    test_constraints_and_alignment();
    test_arrangements();
    test_hooks_and_effects();
    test_compose_layout_widgets_and_lazy_column();
    test_physics_config_and_drawer();
    test_icons_and_svg();
    std::printf("All cui_compose tests passed.\n");
    return 0;
}
