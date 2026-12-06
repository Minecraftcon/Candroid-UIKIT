# Candroid-UIKIT (Cui)

Ultra-fast, header-only C++17 rendering UI for Android (`GLES3` + `EGL` + `NativeActivity`) with CSS-like styling and a Jetpack Compose-inspired declarative extension layer (`cui_compose`).

## Structure

- `include/cui/` — Core batched SDF `GLES3` renderer, `Context`, `StyleSheet` CSS parser, and `NativeActivity` host.
- `include/cui_compose/` — Compose-style layout (`Column`, `Row`, `Box`, `Constraints`, `Alignment`, `Arrangement`), `Modifier` chain, `GraphicsLayer` / `DrawScope`, `HookRuntime` (`remember`, `disposable_effect`, `launched_effect`, `side_effect`, `ImportableHooks`), `ModalNavigationDrawer`, `LazyColumn` virtualization, `PhysicsConfig`, and Android `Typeface.DEFAULT` system font atlas loader.
- `examples/cui_ai_assistant/` — Minimal handwired C++ APK (~341 KB universal `arm64-v8a` + `armeabi-v7a`, zero Gradle/Java).
- `examples/jetpack_ai_assistant/` — Jetpack Compose comparison app.
- `tests/` — Host unit tests and microbenchmarks (`cui_tests`, `cui_compose_tests`).

## Documentation

See [USAGE.md](USAGE.md) for full API, CSS styling, layout, drawer, hooks, and `PhysicsConfig` guidelines.

## Build & Test

```bash
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

## Build Handwired Android APK

```bash
cd examples/cui_ai_assistant
./build_apk.sh
adb install -r build_apk/atlas_cui.apk
```
