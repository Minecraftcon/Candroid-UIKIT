#include <cui_compose/android_host.hpp>

#include <cstdio>
#include <string>
#include <vector>

namespace cc = cui::compose;

struct ChatMsg {
    bool is_user;
    std::string tag;
    std::string body;
    int tokens;
};

struct AtlasCuiApp : cc::ComposeAndroidApp {
    cui::StyleSheet css;

    bool dark_mode = false;
    bool sidebar_open = true;
    cc::ComposeScope::DrawerState drawer_state;
    int active_tab = 0; // 0: Chat, 1: Tools, 2: Memory, 3: Config
    int active_thread = 0;
    int prompt_preset = 0;
    int profile_idx = 0;

    bool web_search = true;
    bool code_exec = true;
    bool file_read = true;
    bool mem_sync = false;
    float temperature = 0.35f;
    float max_tokens = 0.60f;

    std::vector<ChatMsg> messages;
    std::vector<std::string> memories;

    void apply_theme(bool dark) {
        css.clear();
        if (!dark) {
            ui.theme = cui::Theme{};
            ui.theme.padding = 10.0f;
            ui.theme.spacing = 8.0f;
            ui.theme.font_scale = 1.4f;
            css.parse(R"(
                .surface   { background: #FFFFFF; border: 1px solid #EAEAEA; border-radius: 10px; padding: 10px; }
                .topbar    { background: #FFFFFF; border: 1px solid #EAEAEA; border-radius: 10px; padding: 8px 10px; }
                .sidebar   { background: #FFFFFF; border: 1px solid #EAEAEA; border-radius: 10px; padding: 8px; width: 96px; }
                .bubble-u  { background: #111111; border: 1px solid #111111; border-radius: 8px; padding: 10px; }
                .bubble-a  { background: #F9F9F8; border: 1px solid #EAEAEA; border-radius: 8px; padding: 10px; }
                .btn-pri   { background: #111111; color: #FFFFFF; border-radius: 6px; padding: 7px 10px; font-size: 11px; }
                .btn-sec   { background: #F9F9F8; color: #111111; border: 1px solid #EAEAEA; border-radius: 6px; padding: 7px 10px; font-size: 11px; }
                .btn-del   { background: #FDEBEC; color: #9F2F2D; border-radius: 6px; padding: 7px 10px; font-size: 11px; }
                .nav-act   { background: #111111; color: #FFFFFF; border-radius: 6px; padding: 8px; font-size: 11px; width: 100%; }
                .nav-idl   { background: #FFFFFF; color: #6B6B68; border-radius: 6px; padding: 8px; font-size: 11px; width: 100%; }
                .tag-ready { background: #EDF3EC; color: #346538; border-radius: 999px; padding: 4px 8px; font-size: 10px; }
                .tag-cui   { background: #E1F3FE; color: #1F6C9F; border-radius: 999px; padding: 4px 8px; font-size: 10px; }
                .tag-warn  { background: #FBF3DB; color: #956400; border-radius: 999px; padding: 4px 8px; font-size: 10px; }
            )");
        } else {
            ui.theme.bg = cui::Color::hex(0x141413);
            ui.theme.surface = cui::Color::hex(0x1E1E1C);
            ui.theme.surface_alt = cui::Color::hex(0x252522);
            ui.theme.border = cui::Color::hex(0x2E2E2B);
            ui.theme.border_strong = cui::Color::hex(0x454540);
            ui.theme.text = cui::Color::hex(0xF5F5F2);
            ui.theme.text_muted = cui::Color::hex(0x9A9A94);
            ui.theme.accent = cui::Color::hex(0xF5F5F2);
            ui.theme.accent_text = cui::Color::hex(0x111111);
            ui.theme.padding = 10.0f;
            ui.theme.spacing = 8.0f;
            ui.theme.font_scale = 1.4f;
            css.parse(R"(
                .surface   { background: #1E1E1C; border: 1px solid #2E2E2B; border-radius: 10px; padding: 10px; }
                .topbar    { background: #1E1E1C; border: 1px solid #2E2E2B; border-radius: 10px; padding: 8px 10px; }
                .sidebar   { background: #1E1E1C; border: 1px solid #2E2E2B; border-radius: 10px; padding: 8px; width: 96px; }
                .bubble-u  { background: #F5F5F2; border: 1px solid #F5F5F2; border-radius: 8px; padding: 10px; }
                .bubble-a  { background: #252522; border: 1px solid #2E2E2B; border-radius: 8px; padding: 10px; }
                .btn-pri   { background: #F5F5F2; color: #111111; border-radius: 6px; padding: 7px 10px; font-size: 11px; }
                .btn-sec   { background: #252522; color: #F5F5F2; border: 1px solid #2E2E2B; border-radius: 6px; padding: 7px 10px; font-size: 11px; }
                .btn-del   { background: #3A1E20; color: #F7A8AB; border-radius: 6px; padding: 7px 10px; font-size: 11px; }
                .nav-act   { background: #F5F5F2; color: #111111; border-radius: 6px; padding: 8px; font-size: 11px; width: 100%; }
                .nav-idl   { background: #1E1E1C; color: #9A9A94; border-radius: 6px; padding: 8px; font-size: 11px; width: 100%; }
                .tag-ready { background: #1D3520; color: #8AD191; border-radius: 999px; padding: 4px 8px; font-size: 10px; }
                .tag-cui   { background: #162E3D; color: #7CC4F2; border-radius: 999px; padding: 4px 8px; font-size: 10px; }
                .tag-warn  { background: #382B12; color: #F5CB6C; border-radius: 999px; padding: 4px 8px; font-size: 10px; }
            )");
        }
        ui.use_stylesheet(&css);
    }

    void on_init(cui::Context&) override {
        messages = {
            {false, "ATLAS", "Ready. Loaded workspace & 4 tools.", 42},
            {true,  "YOU",   "Audit GLES3 batching pipeline.", 18},
            {false, "TOOL",  "64B instances, 1 draw call.", 64},
        };
        for (int i = 1; i <= 20; ++i) {
            memories.push_back("Mem #" + std::to_string(i) + ": Context vector");
        }
        apply_theme(dark_mode);
    }

    void tag_pill(std::string_view text, std::string_view css_class) {
        cui::Style s = css.resolve(css_class);
        cui::Color fg = s.has(cui::Style::F_COLOR) ? s.color_val : ui.theme.text;
        float fs = s.has(cui::Style::F_FONT_SCALE) ? s.font_scale_val : 1.25f;
        compose.Box(cc::mod().css(css_class), cc::Alignment::Center(), false, [&]() {
            compose.Text(text, {}, fg, fs);
        });
    }

    void on_compose(cc::ComposeScope& compose, cui::Context& ui, float dt) override {
        float lw = ui.draw_list().instances().empty() ? 360.0f : ui.draw_list().instances()[0].rect[2] / ui.draw_list().dpi_scale();
        float lh = ui.draw_list().instances().empty() ? 720.0f : ui.draw_list().instances()[0].rect[3] / ui.draw_list().dpi_scale();

        int total_tokens = 0;
        for (const auto& m : messages) total_tokens += m.tokens;
        int enabled_tools = (web_search ? 1 : 0) + (code_exec ? 1 : 0) + (file_read ? 1 : 0) + (mem_sync ? 1 : 0);
        const char* presets[] = {"Audit UI", "Optimize", "Explain"};

        compose.ModalNavigationDrawer("atlas_drawer", drawer_state, 230.0f, cc::mod().fill_max_size(), [&]() {
            compose.Column(cc::mod().fill_max_size().padding_ltrb(14, 28, 14, 48), cc::Arrangement::spaced_by(8.0f), cc::Alignment::Start(), [&]() {
                compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                    compose.Text("Atlas Drawer", {}, ui.theme.text, 1.9f);
                    compose.Button("Close", [&]() { drawer_state.close(); }, cc::mod().css(".btn-sec"), false);
                });
                compose.Box(cc::mod().fill_max_width().set_height(1.0f).background(ui.theme.border), []() {});
                compose.Text("SECTIONS", {}, ui.theme.text_muted, 1.25f);
                const char* tabs[] = {"Chat", "Tools", "Memory", "Config"};
                for (int i = 0; i < 4; ++i) {
                    compose.Button(tabs[i], [&, i]() {
                        active_tab = i;
                        drawer_state.close();
                    }, cc::mod().css(active_tab == i ? ".nav-act" : ".nav-idl"), active_tab == i);
                }
                compose.Box(cc::mod().fill_max_width().set_height(1.0f).background(ui.theme.border), []() {});
                compose.Text("THREADS", {}, ui.theme.text_muted, 1.25f);
                const char* threads[] = {"Main", "Kernel", "Shader"};
                for (int i = 0; i < 3; ++i) {
                    compose.Button(threads[i], [&, i]() {
                        active_thread = i;
                        drawer_state.close();
                    }, cc::mod().css(active_thread == i ? ".nav-act" : ".nav-idl"), active_thread == i);
                }
                compose.Spacer(cc::mod().weight(1.0f));
                compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                    compose.Text("Dark Mode", {}, ui.theme.text, 1.4f);
                    compose.Switch(dark_mode, [&](bool next) {
                        dark_mode = next;
                        apply_theme(dark_mode);
                    });
                });
            });
        }, [&]() {
        compose.Column(cc::mod().fill_max_size().padding_ltrb(10, 26, 10, 48), cc::Arrangement::spaced_by(8.0f), cc::Alignment::Start(), [&]() {
            // Top Bar
            compose.Row(cc::mod().fill_max_width().css(".topbar"), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                compose.Row(cc::mod(), cc::Arrangement::spaced_by(6.0f), cc::Alignment::CenterVertically(), [&]() {
                    compose.Box(cc::mod().css(".btn-pri").clickable([&]() { drawer_state.open(); }),
                                cc::Alignment::Center(), false, [&]() {
                        compose.Icon(cc::icons::Menu(), 15.0f, ui.theme.accent_text);
                    });
                    compose.Button(sidebar_open ? "Hide" : "Side", [&]() { sidebar_open = !sidebar_open; }, cc::mod().css(".btn-sec"), false);
                    compose.Column(cc::mod(), cc::Arrangement::spaced_by(2.0f), cc::Alignment::Start(), [&]() {
                        compose.Text("Atlas AI", {}, ui.theme.text, 2.0f);
                        char sub[64];
                        std::snprintf(sub, sizeof(sub), "Cui | %.1fms | %dt", dt * 1000.0f, total_tokens);
                        compose.Text(sub, {}, ui.theme.text_muted, 1.25f);
                    });
                });
                tag_pill("READY", ".tag-ready");
            });

            // Main Split: Sidebar + Content
            compose.Row(cc::mod().fill_max_width().weight(1.0f), cc::Arrangement::spaced_by(8.0f), cc::Alignment::Top(), [&]() {
                if (sidebar_open) {
                    compose.Column(cc::mod().fill_max_height().css(".sidebar"), cc::Arrangement::spaced_by(6.0f), cc::Alignment::Start(), [&]() {
                        compose.Text("NAV", {}, ui.theme.text_muted, 1.25f);
                        const char* tabs[] = {"Chat", "Tools", "Memory", "Config"};
                        for (int i = 0; i < 4; ++i) {
                            compose.Button(tabs[i], [&, i]() { active_tab = i; },
                                           cc::mod().css(active_tab == i ? ".nav-act" : ".nav-idl"), active_tab == i);
                        }
                        compose.Spacer(cc::mod().set_height(4.0f));
                        compose.Box(cc::mod().fill_max_width().set_height(1.0f).background(ui.theme.border), [](){});
                        compose.Text("THREADS", {}, ui.theme.text_muted, 1.25f);
                        const char* threads[] = {"Main", "Kernel", "Shader"};
                        for (int i = 0; i < 3; ++i) {
                            compose.Button(threads[i], [&, i]() { active_thread = i; },
                                           cc::mod().css(active_thread == i ? ".nav-act" : ".nav-idl"), active_thread == i);
                        }
                        compose.Spacer(cc::mod().weight(1.0f));
                        tag_pill("CUI", ".tag-cui");
                    });
                }

                // Content Pane
                compose.Column(cc::mod().weight(1.0f).fill_max_height(), cc::Arrangement::spaced_by(8.0f), cc::Alignment::Start(), [&]() {
                    if (active_tab == 0) {
                        compose.Row(cc::mod().fill_max_width(), cc::Arrangement::spaced_by(6.0f), cc::Alignment::CenterVertically(), [&]() {
                            for (int i = 0; i < 3; ++i) {
                                compose.Button(presets[i], [&, i]() { prompt_preset = i; },
                                               cc::mod().css(prompt_preset == i ? ".btn-pri" : ".btn-sec"), prompt_preset == i);
                            }
                        });

                        compose.LazyColumn("chat_feed", static_cast<int>(messages.size()),
                                           cc::mod().fill_max_width().weight(1.0f).css(".surface"),
                                           cc::Arrangement::spaced_by(8.0f), [&](int i) {
                            const auto& msg = messages[i];
                            cui::Color fg = msg.is_user ? ui.theme.accent_text : ui.theme.text;
                            cui::Color sub_fg = msg.is_user ? ui.theme.accent_text : ui.theme.text_muted;
                            compose.Column(cc::mod().fill_max_width().css(msg.is_user ? ".bubble-u" : ".bubble-a"),
                                           cc::Arrangement::spaced_by(4.0f), cc::Alignment::Start(), [&]() {
                                compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                                    compose.Text(msg.tag, {}, sub_fg, 1.25f);
                                    char tok[16];
                                    std::snprintf(tok, sizeof(tok), "%dt", msg.tokens);
                                    compose.Text(tok, {}, sub_fg, 1.25f);
                                });
                                compose.Text(msg.body, {}, fg, 1.2f);
                            });
                        });

                        compose.Row(cc::mod().fill_max_width().css(".surface"), cc::Arrangement::spaced_by(6.0f), cc::Alignment::CenterVertically(), [&]() {
                            char pbuf[32];
                            std::snprintf(pbuf, sizeof(pbuf), "%s", presets[prompt_preset]);
                            compose.Text(pbuf, cc::mod().weight(1.0f), ui.theme.text_muted, 1.25f);
                            compose.Box(cc::mod().css(".btn-pri").clickable([&]() {
                                std::string p = presets[prompt_preset];
                                messages.push_back({true, "YOU", "Run " + p + ".", 14});
                                messages.push_back({false, "ATLAS", p + ": 1 draw call.", 36});
                            }), cc::Alignment::Center(), false, [&]() {
                                compose.Row(cc::mod(), cc::Arrangement::spaced_by(5.0f), cc::Alignment::CenterVertically(), [&]() {
                                    compose.Icon(cc::icons::Send(), 13.0f, ui.theme.accent_text);
                                    compose.Text("Send", {}, ui.theme.accent_text, 1.35f);
                                });
                            });
                            compose.Box(cc::mod().css(".btn-del").clickable([&]() {
                                messages.clear();
                                messages.push_back({false, "ATLAS", "Context cleared.", 8});
                            }), cc::Alignment::Center(), false, [&]() {
                                compose.Icon(cc::icons::Trash(), 14.0f, cui::Color::hex(0x9F2F2D));
                            });
                        });
                    } else if (active_tab == 1) {
                        compose.Card(cc::mod().fill_max_width(), [&]() {
                            compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                                compose.Text("Tools", {}, ui.theme.text, 1.75f);
                                char act[24];
                                std::snprintf(act, sizeof(act), "%d ACTIVE", enabled_tools);
                                tag_pill(act, ".tag-ready");
                            });
                            auto toggle_row = [&](const char* lbl, bool& val) {
                                compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                                    compose.Text(lbl, {}, ui.theme.text, 1.4f);
                                    compose.Switch(val, [&](bool next) { val = next; });
                                });
                            };
                            toggle_row("Web Search", web_search);
                            toggle_row("Code Exec", code_exec);
                            toggle_row("File Read", file_read);
                            toggle_row("Mem Sync", mem_sync);
                        });
                        compose.Card(cc::mod().fill_max_width(), [&]() {
                            compose.Text("Sampling", {}, ui.theme.text, 1.6f);
                            char tbuf[32];
                            std::snprintf(tbuf, sizeof(tbuf), "Temp: %d%%", static_cast<int>(temperature * 100));
                            compose.Text(tbuf, {}, ui.theme.text_muted, 1.3f);
                            compose.Slider(temperature, [&](float v) { temperature = v; });
                            char mbuf[32];
                            std::snprintf(mbuf, sizeof(mbuf), "Budget: %d", static_cast<int>(max_tokens * 8192));
                            compose.Text(mbuf, {}, ui.theme.text_muted, 1.3f);
                            compose.Slider(max_tokens, [&](float v) { max_tokens = v; });
                        });
                    } else if (active_tab == 2) {
                        compose.Card(cc::mod().fill_max_width(), [&]() {
                            compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                                compose.Text("Context", {}, ui.theme.text, 1.75f);
                                char cbuf[32];
                                std::snprintf(cbuf, sizeof(cbuf), "%d / 128K", total_tokens);
                                tag_pill(cbuf, ".tag-warn");
                            });
                            compose.LinearProgressIndicator(std::clamp(static_cast<float>(total_tokens) / 500.0f, 0.05f, 1.0f));
                        });
                        compose.LazyColumn("mem_list", static_cast<int>(memories.size()),
                                           cc::mod().fill_max_width().weight(1.0f).css(".surface"),
                                           cc::Arrangement::spaced_by(6.0f), [&](int i) {
                            compose.Row(cc::mod().fill_max_width().css(".bubble-a"), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                                compose.Text(memories[i], cc::mod().weight(1.0f), ui.theme.text, 1.25f);
                                compose.Button("Del", [&, i]() {
                                    if (i < static_cast<int>(memories.size())) {
                                        memories.erase(memories.begin() + i);
                                    }
                                }, cc::mod().css(".btn-del"), false);
                            });
                        });
                    } else {
                        compose.Card(cc::mod().fill_max_width(), [&]() {
                            compose.Text("Config", {}, ui.theme.text, 1.75f);
                            compose.Row(cc::mod().fill_max_width(), cc::Arrangement::SpaceBetween(), cc::Alignment::CenterVertically(), [&]() {
                                compose.Text("Dark Mode", {}, ui.theme.text, 1.4f);
                                compose.Switch(dark_mode, [&](bool next) {
                                    dark_mode = next;
                                    apply_theme(dark_mode);
                                });
                            });
                            compose.Text("Profile", {}, ui.theme.text_muted, 1.3f);
                            compose.Row(cc::mod().fill_max_width(), cc::Arrangement::spaced_by(6.0f), cc::Alignment::CenterVertically(), [&]() {
                                const char* profs[] = {"Concise", "Strict", "Review"};
                                for (int i = 0; i < 3; ++i) {
                                    compose.Button(profs[i], [&, i]() { profile_idx = i; },
                                                   cc::mod().css(profile_idx == i ? ".btn-pri" : ".btn-sec"), profile_idx == i);
                                }
                            });
                        });
                    }
                });
            });
        });
        });
    }
};

CUI_COMPOSE_ANDROID_MAIN(AtlasCuiApp)
