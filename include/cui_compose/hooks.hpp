#pragma once

#include <cui/cui.hpp>

#include <any>
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace cui::compose {

// -----------------------------------------------------------------------------
// State & MutableState (Compose Runtime)
// -----------------------------------------------------------------------------

template <typename T>
class MutableState {
public:
    MutableState() = default;
    explicit MutableState(T initial) : value_(std::move(initial)) {}

    const T& get() const { return value_; }
    const T& operator*() const { return value_; }
    operator const T&() const { return value_; }

    bool set(T next) {
        if (value_ == next) return false;
        value_ = std::move(next);
        dirty_ = true;
        return true;
    }

    MutableState& operator=(T next) {
        set(std::move(next));
        return *this;
    }

    T& mutable_ref() {
        dirty_ = true;
        return value_;
    }

    bool consume_dirty() {
        bool d = dirty_;
        dirty_ = false;
        return d;
    }

private:
    T value_{};
    bool dirty_ = false;
};

template <typename T>
MutableState<T> mutable_state_of(T initial) {
    return MutableState<T>(std::move(initial));
}

// -----------------------------------------------------------------------------
// SlotTable & Effects (remember, derivedStateOf, SideEffect, DisposableEffect, LaunchedEffect)
// -----------------------------------------------------------------------------

class HookRuntime {
public:
    ~HookRuntime() { clear(); }

    void begin_frame() {
        for (auto& s : slots_) s.visited = false;
        side_effects_.clear();
    }

    void end_frame() {
        // Dispose any slots that exited composition this frame (onForgotten)
        for (size_t i = 0; i < slots_.size();) {
            if (!slots_[i].visited) {
                if (slots_[i].on_dispose) slots_[i].on_dispose();
                slots_.erase(slots_.begin() + static_cast<ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
        // Run SideEffects after composition & layout/draw
        for (auto& fn : side_effects_) {
            if (fn) fn();
        }
        side_effects_.clear();
    }

    void clear() {
        for (auto& s : slots_) {
            if (s.on_dispose) s.on_dispose();
        }
        slots_.clear();
        side_effects_.clear();
    }

    template <typename T, typename Factory>
    T& remember(std::string_view key, uint64_t dep_hash, Factory&& factory) {
        cui::WidgetId id = cui::hash_id(key);
        for (auto& s : slots_) {
            if (s.id == id) {
                s.visited = true;
                if (s.dep_hash != dep_hash) {
                    if (s.on_dispose) {
                        s.on_dispose();
                        s.on_dispose = nullptr;
                    }
                    s.dep_hash = dep_hash;
                    s.storage = T(factory());
                }
                return std::any_cast<T&>(s.storage);
            }
        }
        Slot entry;
        entry.id = id;
        entry.dep_hash = dep_hash;
        entry.visited = true;
        entry.storage = T(factory());
        slots_.push_back(std::move(entry));
        return std::any_cast<T&>(slots_.back().storage);
    }

    template <typename T, typename Factory>
    T& remember(std::string_view key, Factory&& factory) {
        return remember<T>(key, 0, std::forward<Factory>(factory));
    }

    template <typename T>
    MutableState<T>& remember_state(std::string_view key, T initial) {
        return remember<MutableState<T>>(key, 0, [&]() {
            return MutableState<T>(std::move(initial));
        });
    }

    template <typename T, typename Calc>
    const T& derived_state_of(std::string_view key, uint64_t deps_hash, Calc&& calc) {
        return remember<T>(key, deps_hash, std::forward<Calc>(calc));
    }

    void side_effect(std::function<void()> fn) {
        side_effects_.push_back(std::move(fn));
    }

    // setup() returns a dispose callback (std::function<void()>).
    template <typename SetupFn>
    void disposable_effect(std::string_view key, uint64_t dep_hash, SetupFn&& setup) {
        cui::WidgetId id = cui::hash_id(key);
        for (auto& s : slots_) {
            if (s.id == id) {
                s.visited = true;
                if (s.dep_hash != dep_hash) {
                    if (s.on_dispose) s.on_dispose();
                    s.dep_hash = dep_hash;
                    s.on_dispose = setup();
                }
                return;
            }
        }
        Slot entry;
        entry.id = id;
        entry.dep_hash = dep_hash;
        entry.visited = true;
        entry.on_dispose = setup();
        slots_.push_back(std::move(entry));
    }

    // task() runs once per key/dep_hash change; optional cleanup() runs on exit/re-key.
    template <typename TaskFn>
    void launched_effect(std::string_view key, uint64_t dep_hash, TaskFn&& task,
                         std::function<void()> on_cancel = nullptr) {
        disposable_effect(key, dep_hash, [&]() -> std::function<void()> {
            task();
            return on_cancel;
        });
    }

private:
    struct Slot {
        cui::WidgetId id = 0;
        uint64_t dep_hash = 0;
        bool visited = false;
        std::any storage;
        std::function<void()> on_dispose;
    };

    std::vector<Slot> slots_;
    std::vector<std::function<void()>> side_effects_;
};

// -----------------------------------------------------------------------------
// Importable Hooks Interface (Attach external lifecycle/draw/input observers)
// -----------------------------------------------------------------------------

class ComposeScope;
class DrawScope;

struct ImportableHooks {
    std::function<void(ComposeScope&)> on_begin_compose;
    std::function<void(ComposeScope&)> on_end_compose;
    std::function<void(DrawScope&, cui::WidgetId)> on_before_draw;
    std::function<void(DrawScope&, cui::WidgetId)> on_after_draw;
    std::function<void(const cui::InputState&)> on_pointer_event;
};

} // namespace cui::compose
