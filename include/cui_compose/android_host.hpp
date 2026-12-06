#pragma once

#include "compose.hpp"
#include "renderer.hpp"
#include "system_font.hpp"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/configuration.h>
#include <android/input.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/native_window.h>

#include <chrono>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>

namespace cui::compose {

class ComposeAndroidApp {
public:
    cui::Context ui;
    ComposeScope compose;
    SystemFontAtlas system_font;
    ANativeActivity* activity = nullptr;
    float dpi_scale = 2.0f;

    virtual ~ComposeAndroidApp() = default;
    virtual void on_init(cui::Context& /*ui*/) {}
    virtual void on_compose(ComposeScope& compose, cui::Context& ui, float dt) = 0;

    void attach(ANativeActivity* act) {
        activity = act;
        act->instance = this;
        if (pipe(msg_pipe_) != 0) return;
        fcntl(msg_pipe_[0], F_SETFL, O_NONBLOCK);

        act->callbacks->onDestroy = [](ANativeActivity* a) {
            auto* self = static_cast<ComposeAndroidApp*>(a->instance);
            self->send_cmd(Cmd::Destroy);
            pthread_join(self->thread_, nullptr);
            close(self->msg_pipe_[0]);
            close(self->msg_pipe_[1]);
            delete self;
        };
        act->callbacks->onStart = [](ANativeActivity* a) { static_cast<ComposeAndroidApp*>(a->instance)->send_cmd(Cmd::Resume); };
        act->callbacks->onResume = [](ANativeActivity* a) { static_cast<ComposeAndroidApp*>(a->instance)->send_cmd(Cmd::Resume); };
        act->callbacks->onPause = [](ANativeActivity* a) { static_cast<ComposeAndroidApp*>(a->instance)->send_cmd(Cmd::Pause); };
        act->callbacks->onStop = [](ANativeActivity* a) { static_cast<ComposeAndroidApp*>(a->instance)->send_cmd(Cmd::Pause); };
        act->callbacks->onNativeWindowCreated = [](ANativeActivity* a, ANativeWindow* w) {
            auto* self = static_cast<ComposeAndroidApp*>(a->instance);
            self->pending_window_ = w;
            self->send_cmd(Cmd::WindowInit);
        };
        act->callbacks->onNativeWindowDestroyed = [](ANativeActivity* a, ANativeWindow*) {
            auto* self = static_cast<ComposeAndroidApp*>(a->instance);
            self->pending_window_ = nullptr;
            self->send_cmd(Cmd::WindowTerm);
        };
        act->callbacks->onInputQueueCreated = [](ANativeActivity* a, AInputQueue* q) {
            auto* self = static_cast<ComposeAndroidApp*>(a->instance);
            self->pending_input_ = q;
            self->send_cmd(Cmd::InputInit);
        };
        act->callbacks->onInputQueueDestroyed = [](ANativeActivity* a, AInputQueue*) {
            auto* self = static_cast<ComposeAndroidApp*>(a->instance);
            self->pending_input_ = nullptr;
            self->send_cmd(Cmd::InputTerm);
        };

        AConfiguration* cfg = AConfiguration_new();
        AConfiguration_fromAssetManager(cfg, act->assetManager);
        int32_t density = AConfiguration_getDensity(cfg);
        AConfiguration_delete(cfg);
        if (density > 0 && density != ACONFIGURATION_DENSITY_NONE) {
            dpi_scale = std::max(1.0f, static_cast<float>(density) / 160.0f);
        }

        pthread_create(&thread_, nullptr, &ComposeAndroidApp::thread_entry, this);
    }

private:
    enum class Cmd : uint8_t { WindowInit = 1, WindowTerm, InputInit, InputTerm, Resume, Pause, Destroy };

    void send_cmd(Cmd c) {
        uint8_t b = static_cast<uint8_t>(c);
        (void)write(msg_pipe_[1], &b, 1);
    }

    static void* thread_entry(void* arg) {
        static_cast<ComposeAndroidApp*>(arg)->run_loop();
        return nullptr;
    }

    void run_loop() {
        ALooper* looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
        ALooper_addFd(looper, msg_pipe_[0], 1, ALOOPER_EVENT_INPUT, nullptr, nullptr);
        on_init(ui);

        auto prev_time = std::chrono::steady_clock::now();
        running_ = true;

        while (running_) {
            int events = 0;
            int timeout_ms = (active_ && window_ != nullptr) ? 0 : -1;
            int ident = 0;
            while ((ident = ALooper_pollOnce(timeout_ms, nullptr, &events, nullptr)) >= 0) {
                timeout_ms = 0;
                if (ident == 1) {
                    uint8_t cmd_byte = 0;
                    while (read(msg_pipe_[0], &cmd_byte, 1) == 1) {
                        handle_cmd(static_cast<Cmd>(cmd_byte), looper);
                    }
                } else if (ident == 2 && input_queue_) {
                    drain_input();
                }
                if (!running_) break;
            }
            if (!running_) break;

            if (active_ && window_ && display_ != EGL_NO_DISPLAY &&
                surface_ != EGL_NO_SURFACE && context_ != EGL_NO_CONTEXT) {
                auto now = std::chrono::steady_clock::now();
                float dt = std::chrono::duration<float>(now - prev_time).count();
                prev_time = now;
                if (dt > 0.1f) dt = 0.016f;

                int phys_w = ANativeWindow_getWidth(window_);
                int phys_h = ANativeWindow_getHeight(window_);
                if (phys_w > 0 && phys_h > 0) {
                    float logical_w = static_cast<float>(phys_w) / dpi_scale;
                    float logical_h = static_cast<float>(phys_h) / dpi_scale;

                    ui.begin_frame(logical_w, logical_h, dpi_scale, dt);
                    compose.begin(ui, logical_w, logical_h, dt);
                    on_compose(compose, ui, dt);
                    compose.end();
                    ui.end_frame();

                    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    std::vector<TextureBinding> bindings;
                    const auto& src_b = compose.texture_bindings();
                    bindings.reserve(src_b.size());
                    for (const auto& b : src_b) bindings.push_back({b.instance_index, b.tex_id});
                    renderer_.render(ui.draw_list(), phys_w, phys_h, system_font.texture_id(), bindings);
                    eglSwapBuffers(display_, surface_);
                }
            }
        }
        term_egl();
    }

    void handle_cmd(Cmd c, ALooper* looper) {
        switch (c) {
            case Cmd::WindowInit: window_ = pending_window_; if (window_) init_egl(); break;
            case Cmd::WindowTerm: term_egl(); window_ = nullptr; break;
            case Cmd::InputInit: input_queue_ = pending_input_; if (input_queue_) AInputQueue_attachLooper(input_queue_, looper, 2, nullptr, nullptr); break;
            case Cmd::InputTerm: if (input_queue_) AInputQueue_detachLooper(input_queue_); input_queue_ = nullptr; break;
            case Cmd::Resume: active_ = true; break;
            case Cmd::Pause: active_ = false; break;
            case Cmd::Destroy: running_ = false; break;
        }
    }

    void drain_input() {
        AInputEvent* ev = nullptr;
        while (AInputQueue_getEvent(input_queue_, &ev) >= 0) {
            if (AInputQueue_preDispatchEvent(input_queue_, ev)) continue;
            int32_t handled = 0;
            if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_MOTION) {
                int32_t action = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK;
                float x = AMotionEvent_getX(ev, 0) / dpi_scale;
                float y = AMotionEvent_getY(ev, 0) / dpi_scale;
                if (action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_POINTER_DOWN) ui.set_pointer_down(true, x, y);
                else if (action == AMOTION_EVENT_ACTION_MOVE) ui.set_pointer_pos(x, y);
                else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_POINTER_UP || action == AMOTION_EVENT_ACTION_CANCEL) ui.set_pointer_down(false, x, y);
                handled = 1;
            }
            AInputQueue_finishEvent(input_queue_, ev, handled);
        }
    }

    void init_egl() {
        display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        eglInitialize(display_, nullptr, nullptr);
        const EGLint attribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_BLUE_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE
        };
        EGLConfig config{};
        EGLint num_configs = 0;
        if (!eglChooseConfig(display_, attribs, &config, 1, &num_configs) || num_configs == 0) {
            const EGLint fb[] = {
                EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                EGL_BLUE_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE
            };
            if (!eglChooseConfig(display_, fb, &config, 1, &num_configs) || num_configs == 0) return;
        }
        EGLint format = 0;
        eglGetConfigAttrib(display_, config, EGL_NATIVE_VISUAL_ID, &format);
        ANativeWindow_setBuffersGeometry(window_, 0, 0, format);
        surface_ = eglCreateWindowSurface(display_, config, window_, nullptr);
        const EGLint ctx_attribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, ctx_attribs);
        if (eglMakeCurrent(display_, surface_, surface_, context_) == EGL_TRUE) {
            eglSwapInterval(display_, 1);
            renderer_.init();
            system_font.load_android_default(activity);
            compose.set_font(&system_font);
        }
    }

    void term_egl() {
        system_font.destroy();
        renderer_.shutdown();
        if (display_ != EGL_NO_DISPLAY) {
            eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
            if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
            eglTerminate(display_);
        }
        display_ = EGL_NO_DISPLAY;
        surface_ = EGL_NO_SURFACE;
        context_ = EGL_NO_CONTEXT;
    }

    pthread_t thread_{};
    int msg_pipe_[2]{-1, -1};
    bool running_ = false, active_ = false;
    ANativeWindow* window_ = nullptr;
    ANativeWindow* pending_window_ = nullptr;
    AInputQueue* input_queue_ = nullptr;
    AInputQueue* pending_input_ = nullptr;
    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLContext context_ = EGL_NO_CONTEXT;
    ComposeRenderer renderer_;
};

} // namespace cui::compose

#define CUI_COMPOSE_ANDROID_MAIN(AppClass)                                             \
    extern "C" __attribute__((visibility("default")))                                  \
    void ANativeActivity_onCreate(ANativeActivity* activity, void*, size_t) {          \
        auto* app = new AppClass();                                                    \
        app->attach(activity);                                                         \
    }
