# Candroid-UIKIT (`Cui`) Usage Guidelines

Cui is a header-only C++17 UI and rendering toolkit for Android (`GLES3` + `EGL` + `NativeActivity`). It has two layers:

- **`include/cui/`** — Core single-draw-call batched SDF `GLES3` renderer, `Context`, `StyleSheet` CSS engine, and `AndroidApp` host.
- **`include/cui_compose/`** — Jetpack Compose-style layout (`Column`, `Row`, `Box`, `Constraints`, `Alignment`, `Arrangement`), `Modifier` chain, `GraphicsLayer` / `DrawScope`, `HookRuntime`, `ModalNavigationDrawer`, `LazyColumn` virtualization, `PhysicsConfig`, and Android `Typeface.DEFAULT` system font loading.

---

## 1. Quick Start (Handwired Android APK)

Create `main.cpp` and include `<cui_compose/android_host.hpp>`:

```cpp
#include <cui_compose/android_host.hpp>

namespace cc = cui::compose;

struct MyApp : cc::ComposeAndroidApp {
    cui::StyleSheet css;
    cc::ComposeScope::DrawerState drawer;
    bool dark = false;

    void on_init(cui::Context& ui) override {
        css.parse(R"(
            .card { background: #FFFFFF; border: 1px solid #EAEAEA; border-radius: 10px; padding: 12px; }
            .btn  { background: #111111; color: #FFFFFF; border-radius: 6px; padding: 8px 14px; font-size: 12px; }
        )");
        ui.use_stylesheet(&css);
    }

    void on_compose(cc::ComposeScope& compose, cui::Context& ui, float dt) override {
        compose.Column(cc::mod().fill_max_size().padding_ltrb(12, 28, 12, 48),
                       cc::Arrangement::spaced_by(10.0f), cc::Alignment::Start(), [&]() {
            compose.Text("Hello Cui", {}, ui.theme.text, 2.0f);
            compose.Card(cc::mod().fill_max_width().css(".card"), [&]() {
                compose.Switch(dark, [&](bool v) { dark = v; });
                compose.Button("Action", []() {}, cc::mod().css(".btn"));
            });
        });
    }
};

CUI_COMPOSE_ANDROID_MAIN(MyApp)
```

### AndroidManifest.xml (Zero Java/Kotlin)

```xml
<manifest xmlns:android="http://schemas.android.com/apk/res/android"
    package="dev.example.cui">
    <uses-sdk android:minSdkVersion="24" android:targetSdkVersion="35" />
    <uses-feature android:glEsVersion="0x00030000" android:required="true" />
    <application android:label="My Cui App" android:hasCode="false">
        <activity android:name="android.app.NativeActivity" android:exported="true"
            android:configChanges="orientation|screenSize|keyboardHidden">
            <meta-data android:name="android.app.lib_name" android:value="my_cui_app" />
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
            </intent-filter>
        </activity>
    </application>
</manifest>
```

### Compile & Package

```bash
$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android24-clang++ \
    -std=c++17 -O3 -shared -fPIC -static-libstdc++ \
    -ffunction-sections -fdata-sections -fvisibility=hidden \
    -I/path/to/Cui/include main.cpp \
    -o lib/arm64-v8a/libmy_cui_app.so \
    -landroid -lEGL -lGLESv3 -llog -ljnigraphics \
    -Wl,--gc-sections -Wl,--strip-all
```

Always pass `-static-libstdc++` for standalone APKs so the binary does not depend on `libc++_shared.so` at runtime. See [examples/cui_ai_assistant/build_apk.sh](examples/cui_ai_assistant/build_apk.sh) for the complete `aapt2` + `zipalign` + `apksigner` script.

### CMake Integration

```cmake
add_subdirectory(Cui)
target_link_libraries(my_target PRIVATE cui::cui)
```

---

## 2. Layouts, Alignment & Arrangement

`ComposeScope` uses a 2-pass `Measure` + `Place` layout engine:

- **`Column(mod, arrangement, horizontal_alignment, content)`** — Vertical stack. Supports `mod().weight(w, fill)` for proportional height distribution.
- **`Row(mod, arrangement, vertical_alignment, content)`** — Horizontal stack. Supports `mod().weight(w, fill)` for proportional width distribution.
- **`Box(mod, content_alignment, propagate_min, content)`** — Layered stack. Children can override placement with `mod().align(Alignment::...)` or match parent bounds with `mod().match_parent_size()`.
- **`Spacer(mod)`** — Empty layout space (fixed size or `.weight(1.0f)`).

### `Alignment` Presets
- **2D (`Box`):** `Alignment::TopStart()`, `TopCenter()`, `TopEnd()`, `CenterStart()`, `Center()`, `CenterEnd()`, `BottomStart()`, `BottomCenter()`, `BottomEnd()`.
- **Horizontal (`Column`):** `Alignment::Start()`, `CenterHorizontally()`, `End()`.
- **Vertical (`Row`):** `Alignment::Top()`, `CenterVertically()`, `Bottom()`.

### `Arrangement` Presets
- `Arrangement::Start()` / `Top()`, `End()` / `Bottom()`, `Center()`
- `Arrangement::SpaceBetween()`, `SpaceAround()`, `SpaceEvenly()`
- `Arrangement::spaced_by(dp, alignment)`

---

## 3. Modifiers & `GraphicsLayer`

Build modifiers fluently via `cc::mod()`:

- **Sizing:** `.size(w, h)`, `.size(s)`, `.set_width(w)`, `.set_height(h)`, `.fill_max_width(f)`, `.fill_max_height(f)`, `.fill_max_size(f)`, `.weight(w, fill)`, `.match_parent_size()`
- **Spacing & Alignment:** `.padding_all(p)`, `.padding_hv(h, v)`, `.padding_ltrb(l, t, r, b)`, `.align(...)`, `.offset(dx, dy)`
- **Visuals & Layers:** `.background(color, radius)`, `.border(w, color, radius)`, `.clip(radius)`, `.alpha(a)`, `.z_index(z)`, `.graphics_layer(cfg)`
- **Interaction & Drawing:** `.clickable(fn)`, `.block_input(bool)`, `.draw_behind([](DrawScope& ds) { ... })`
- **CSS & Inline Style:** `.css(".class1 .class2")`, `.style(cui::Style{...})`

---

## 4. CSS-Like Styling (`cui::StyleSheet`)

Parse CSS once in `on_init` and attach via `ui.use_stylesheet(&css)`:

```cpp
cui::StyleSheet css;
css.parse(R"(
    .card {
        background: #FFFFFF;
        border: 1px solid #EAEAEA;
        border-radius: 10px;
        padding: 12px 16px;
        gap: 8px;
    }
    .btn-primary {
        background: #111111;
        color: #FFFFFF;
        border-radius: 6px;
        padding: 8px 14px;
        font-size: 12px;
    }
    .btn-primary:hover { background: #333333; }
)");
ui.use_stylesheet(&css);
```

Supported CSS properties: `background` / `background-color` (`#RGB`, `#RRGGBB`, `#RRGGBBAA`), `color`, `border`, `border-width`, `border-color`, `border-radius`, `padding` (1, 2, or 4 values), `gap`, `width`, `height` (`px`, `auto`, `100%`), `font-size`, `font-scale`, `flex-direction` (`row` / `column`), plus `:hover` and `:active` pseudo-classes.

---

## 5. Widgets, Virtualization & Drawers

- **`Text(str, mod, color, font_scale)`** — Automatically word-wraps inside bounded containers. Uses `SystemFontAtlas` (`Typeface.DEFAULT`) when running under `ComposeAndroidApp`.
- **`Surface(mod, color, radius, border_col, border_w, content)`** & **`Card(mod, content)`**
- **`Button(label, on_click, mod, primary)`**
- **`Switch(checked, on_checked_change, mod)`** — Animated thumb & track color interpolation.
- **`Slider(value, on_value_change, min_v, max_v, mod)`** — Captures drag outside vertical bounds and renders a pressed halo.
- **`LinearProgressIndicator(progress, mod)`**
- **`LazyColumn(id, item_count, mod, arrangement, item_builder)`** — Virtualizes only the visible window + overscan, with touch-slop, release fling inertia, overscroll spring-back, and a proportional scrollbar.
- **`ModalNavigationDrawer(id, drawer_state, width, mod, drawer_content, content)`** & **`DismissibleNavigationDrawer(...)`** — Supports horizontal swipe-to-open/close, velocity-based fling settling, dimmed scrim tap-to-dismiss, and automatic background input isolation.

---

## 6. Runtime Hooks & Importable Observers

### Lifecycle Hooks (`ComposeScope`)
- `compose.remember<T>(key, factory)` / `compose.remember_state<T>(key, initial)`
- `compose.derived_state_of<T>(key, deps_hash, calc)`
- `compose.disposable_effect(key, dep_hash, setup)` (returns a cleanup lambda invoked on re-key or exit)
- `compose.launched_effect(key, dep_hash, task, on_cancel)`
- `compose.side_effect(fn)`

### Importable Hooks (`ImportableHooks`)

Attach external instrumentation, analytics, or custom overlays without modifying UI code:

```cpp
cc::ImportableHooks hooks;
hooks.on_begin_compose = [](cc::ComposeScope& c) { /* ... */ };
hooks.on_before_draw   = [](cc::DrawScope& ds, cui::WidgetId id) { /* ... */ };
hooks.on_pointer_event = [](const cui::InputState& in) { /* ... */ };
compose.install_hooks(&hooks);
```

---

## 7. Physics & Customizability (`compose.physics`)

Every gesture, fling, spring, and animation constant is exposed on `compose.physics` (`PhysicsConfig`) with Compose-like defaults:

```cpp
// Gesture thresholds
compose.physics.touch_slop = 6.0f;
compose.physics.drawer_touch_slop = 8.0f;
compose.physics.drawer_velocity_threshold = 220.0f;

// Scroll & fling
compose.physics.scroll_speed = 1.0f;
compose.physics.wheel_step = 24.0f;
compose.physics.scroll_friction = 4.5f;
compose.physics.overscroll_resistance = 0.35f;
compose.physics.overscroll_max = 80.0f;
compose.physics.overscroll_spring = 14.0f;

// Drawer spring
compose.physics.drawer_stiffness = 260.0f;
compose.physics.drawer_damping = 32.25f;
compose.physics.drawer_settle_threshold = 0.45f;

// Controls & input isolation
compose.physics.switch_speed = 18.0f;
compose.physics.slider_speed = 24.0f;
compose.physics.drawer_blocks_background_input = true;
compose.physics.single_gesture_lock = true;
```

---

## 8. Building & Running Tests

```bash
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```
