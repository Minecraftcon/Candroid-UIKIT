#pragma once

#include "compose.hpp"
#include "render_backend.hpp"
#if CUI_BACKEND_GLES
  #include "renderer.hpp"
  #include <EGL/egl.h>
  #include <GLES3/gl3.h>
#endif
#if CUI_BACKEND_VULKAN
  #include "vulkan_renderer.hpp"
#endif
#include "system_font.hpp"
#include <android/configuration.h>
#include <android/input.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <jni.h>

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
    RenderBackend preferred_backend = RenderBackend::Auto;
    RenderBackend active_backend() const { return active_backend_; }

    virtual ~ComposeAndroidApp() = default;
    virtual void on_init(cui::Context& /*ui*/) {}
    virtual void on_compose(ComposeScope& compose, cui::Context& ui, float dt) = 0;
    virtual void on_key(int /*keycode*/, int /*meta_state*/, int /*unicode_char*/) {}

    void show_keyboard() {
        if (!activity || !activity->vm) return;
        if (keyboard_open_ || last_ime_dp_ > 60.0f) {
            CUI_LOGI("IME show skipped (already open=%d, ime_dp=%.1f)", keyboard_open_ ? 1 : 0, last_ime_dp_);
            keyboard_open_ = true;
            ime_grace_frames_ = 45;
            return;
        }
        CUI_LOGI("IME show requested (ime_dp=%.1f)", last_ime_dp_);
        set_soft_keyboard_jni(true);
        keyboard_open_ = true;
        ime_grace_frames_ = 45;
    }
    void hide_keyboard() {
        if (!activity || !activity->vm) return;
        if (!keyboard_open_ && last_ime_dp_ <= 60.0f) return;
        CUI_LOGI("IME hide requested (ime_dp=%.1f)", last_ime_dp_);
        set_soft_keyboard_jni(false);
        keyboard_open_ = false;
        ime_grace_frames_ = 0;
    }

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
        compose.set_keyboard_callback([this](bool show) {
            if (show) show_keyboard();
            else hide_keyboard();
        });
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

            if (active_ && window_ && graphics_ready()) {
                auto now = std::chrono::steady_clock::now();
                float dt = std::chrono::duration<float>(now - prev_time).count();
                prev_time = now;
                if (dt > 0.1f) dt = 0.016f;

                int phys_w = ANativeWindow_getWidth(window_);
                int phys_h = ANativeWindow_getHeight(window_);
                if (phys_w > 0 && phys_h > 0) {
                    float logical_w = static_cast<float>(phys_w) / dpi_scale;
                    float logical_h = static_cast<float>(phys_h) / dpi_scale;

                    if (ime_grace_frames_ > 0) --ime_grace_frames_;
                    if ((frame_counter_++ & 3) == 0) {
                        auto insets = query_bottom_insets_dp(phys_w, phys_h);
                        last_ime_dp_ = insets.ime_dp;
                        compose.set_navbar_insets_dp(insets.navbar_left_dp, insets.navbar_right_dp, insets.navbar_dp);
                        compose.set_ime_bottom_dp(insets.ime_dp);
                        if (insets.ime_dp > 60.0f) {
                            keyboard_open_ = true;
                            ime_grace_frames_ = 0;
                        } else if (keyboard_open_ && ime_grace_frames_ == 0 && frame_counter_ > 20) {
                            // User dismissed keyboard externally (e.g. Back/IME hide)
                            keyboard_open_ = false;
                        }
                    }

                    ui.begin_frame(logical_w, logical_h, dpi_scale, dt);
                    compose.begin(ui, logical_w, logical_h, dt);
                    on_compose(compose, ui, dt);
                    compose.end();
                    ui.end_frame();

                    std::vector<TextureBinding> bindings;
                    const auto& src_b = compose.texture_bindings();
                    bindings.reserve(src_b.size());
                    for (const auto& b : src_b) bindings.push_back({b.instance_index, b.tex_id});
#if CUI_BACKEND_VULKAN
                    if (active_backend_ == RenderBackend::Vulkan) {
                        vulkan_.render(ui.draw_list(), phys_w, phys_h, system_font.texture_id(), bindings);
                    }
#endif
#if CUI_BACKEND_GLES
                    if (active_backend_ == RenderBackend::OpenGLES) {
                        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
                        glClear(GL_COLOR_BUFFER_BIT);
                        renderer_.render(ui.draw_list(), phys_w, phys_h, system_font.texture_id(), bindings);
                        eglSwapBuffers(display_, surface_);
                    }
#endif
                }
            }
        }
        term_graphics();
    }

    void handle_cmd(Cmd c, ALooper* looper) {
        switch (c) {
            case Cmd::WindowInit: window_ = pending_window_; if (window_) init_graphics(); break;
            case Cmd::WindowTerm: term_graphics(); window_ = nullptr; break;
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
            } else if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_KEY) {
                int32_t action = AKeyEvent_getAction(ev);
                if (action == AKEY_EVENT_ACTION_DOWN) {
                    int32_t kc = AKeyEvent_getKeyCode(ev);
                    int32_t meta = AKeyEvent_getMetaState(ev);
                    int uc = map_key_to_ascii(kc, meta);
                    compose.feed_key(kc, uc);
                    on_key(kc, meta, uc);
                    handled = (kc == AKEYCODE_BACK) ? 0 : 1;
                }
            }
            AInputQueue_finishEvent(input_queue_, ev, handled);
        }
    }

    static int map_key_to_ascii(int32_t kc, int32_t meta) {
        bool shift = (meta & AMETA_SHIFT_ON) != 0;
        if (kc >= AKEYCODE_A && kc <= AKEYCODE_Z) {
            return (shift ? 'A' : 'a') + (kc - AKEYCODE_A);
        }
        if (kc >= AKEYCODE_0 && kc <= AKEYCODE_9) {
            static constexpr const char* kShiftNums = ")!@#$%^&*(";
            return shift ? kShiftNums[kc - AKEYCODE_0] : ('0' + (kc - AKEYCODE_0));
        }
        switch (kc) {
            case AKEYCODE_SPACE: return ' ';
            case AKEYCODE_PERIOD: return shift ? '>' : '.';
            case AKEYCODE_COMMA: return shift ? '<' : ',';
            case AKEYCODE_SLASH: return shift ? '?' : '/';
            case AKEYCODE_MINUS: return shift ? '_' : '-';
            case AKEYCODE_EQUALS: return shift ? '+' : '=';
            case AKEYCODE_APOSTROPHE: return shift ? '"' : '\'';
            case AKEYCODE_SEMICOLON: return shift ? ':' : ';';
            default: return 0;
        }
    }

    bool graphics_ready() const {
#if CUI_BACKEND_VULKAN
        if (active_backend_ == RenderBackend::Vulkan) return vulkan_.initialized();
#endif
#if CUI_BACKEND_GLES
        if (active_backend_ == RenderBackend::OpenGLES) {
            return display_ != EGL_NO_DISPLAY && surface_ != EGL_NO_SURFACE && context_ != EGL_NO_CONTEXT;
        }
#endif
        return false;
    }

    void init_graphics() {
        default_native_activity() = activity;
        active_backend_ = RenderBackend::Auto;
        CUI_LOGI("init_graphics: preferred=%s (compiled vk=%d gles=%d)",
                 render_backend_name(preferred_backend), CUI_BACKEND_VULKAN, CUI_BACKEND_GLES);
#if CUI_BACKEND_VULKAN
        if (preferred_backend == RenderBackend::Auto || preferred_backend == RenderBackend::Vulkan) {
            if (vulkan_.init(window_)) {
                active_backend_ = RenderBackend::Vulkan;
                default_texture_uploader() = [this](const void* px, int w, int h, bool rgba) {
                    return vulkan_.upload_texture(px, w, h, rgba);
                };
                default_texture_pixel_updater() = [this](uint32_t id, const void* px, int w, int h, bool rgba) {
                    return vulkan_.update_texture(id, px, w, h, rgba);
                };
                default_texture_destroyer() = [this](uint32_t id) {
                    vulkan_.destroy_texture(id);
                };
                bool font_ok = system_font.load_android_default(activity);
                compose.set_font(&system_font);
                CUI_LOGI("Active graphics backend: Vulkan (font_loaded=%d tex=%u)", font_ok ? 1 : 0, system_font.texture_id());
                return;
            }
            CUI_LOGE("Vulkan init failed; falling back if OpenGLES enabled");
        }
#endif
#if CUI_BACKEND_GLES
        if (preferred_backend == RenderBackend::Auto || preferred_backend == RenderBackend::OpenGLES) {
            if (init_egl()) {
                active_backend_ = RenderBackend::OpenGLES;
                default_texture_uploader() = [this](const void* px, int w, int h, bool rgba) {
                    return renderer_.upload_texture(px, w, h, rgba);
                };
                default_texture_pixel_updater() = [this](uint32_t id, const void* px, int w, int h, bool rgba) {
                    return renderer_.update_texture(id, px, w, h, rgba);
                };
                default_texture_destroyer() = [this](uint32_t id) {
                    renderer_.destroy_texture(id);
                };
                bool font_ok = system_font.load_android_default(activity);
                compose.set_font(&system_font);
                CUI_LOGI("Active graphics backend: OpenGLES (font_loaded=%d tex=%u)", font_ok ? 1 : 0, system_font.texture_id());
            } else {
                CUI_LOGE("OpenGLES init_egl failed");
            }
        }
#endif
    }

    void term_graphics() {
        CUI_LOGI("term_graphics: active=%s", render_backend_name(active_backend_));
        system_font.destroy();
#if CUI_BACKEND_VULKAN
        if (active_backend_ == RenderBackend::Vulkan) {
            vulkan_.shutdown();
        }
#endif
#if CUI_BACKEND_GLES
        if (active_backend_ == RenderBackend::OpenGLES) {
            term_egl();
        }
#endif
        default_texture_uploader() = nullptr;
        default_texture_pixel_updater() = nullptr;
        default_texture_destroyer() = nullptr;
        active_backend_ = RenderBackend::Auto;
    }

#if CUI_BACKEND_GLES
    bool init_egl() {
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
            if (!eglChooseConfig(display_, fb, &config, 1, &num_configs) || num_configs == 0) return false;
        }
        EGLint format = 0;
        eglGetConfigAttrib(display_, config, EGL_NATIVE_VISUAL_ID, &format);
        ANativeWindow_setBuffersGeometry(window_, 0, 0, format);
        surface_ = eglCreateWindowSurface(display_, config, window_, nullptr);
        const EGLint ctx_attribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, ctx_attribs);
        if (eglMakeCurrent(display_, surface_, surface_, context_) == EGL_TRUE) {
            eglSwapInterval(display_, 1);
            return renderer_.init();
        }
        return false;
    }

    void term_egl() {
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
#endif

    void set_soft_keyboard_jni(bool show) {
        JNIEnv* env = nullptr;
        bool attached = false;
        if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
            attached = true;
        }
        jclass act_cls = env->GetObjectClass(activity->clazz);
        jstring svc_name = env->NewStringUTF("input_method");
        jobject imm = env->CallObjectMethod(
            activity->clazz, env->GetMethodID(act_cls, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;"), svc_name);
        if (imm) {
            jclass imm_cls = env->GetObjectClass(imm);
            if (show) {
                if (last_ime_dp_ <= 60.0f) {
                    env->CallVoidMethod(imm, env->GetMethodID(imm_cls, "toggleSoftInput", "(II)V"), 2 /* SHOW_FORCED */, 0);
                }
            } else {
                jobject win = env->CallObjectMethod(activity->clazz, env->GetMethodID(act_cls, "getWindow", "()Landroid/view/Window;"));
                if (win) {
                    jclass win_cls = env->GetObjectClass(win);
                    jobject decor = env->CallObjectMethod(win, env->GetMethodID(win_cls, "getDecorView", "()Landroid/view/View;"));
                    if (decor) {
                        jclass view_cls = env->GetObjectClass(decor);
                        jobject token = env->CallObjectMethod(decor, env->GetMethodID(view_cls, "getWindowToken", "()Landroid/os/IBinder;"));
                        if (token) {
                            env->CallBooleanMethod(imm, env->GetMethodID(imm_cls, "hideSoftInputFromWindow", "(Landroid/os/IBinder;I)Z"), token, 0);
                            env->DeleteLocalRef(token);
                        }
                        env->DeleteLocalRef(view_cls);
                        env->DeleteLocalRef(decor);
                    }
                    env->DeleteLocalRef(win_cls);
                    env->DeleteLocalRef(win);
                }
            }
            env->DeleteLocalRef(imm_cls);
            env->DeleteLocalRef(imm);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(svc_name);
        env->DeleteLocalRef(act_cls);
        if (attached) activity->vm->DetachCurrentThread();
    }

    struct BottomInsets {
        float navbar_left_dp = 0.0f;
        float navbar_right_dp = 0.0f;
        float navbar_dp = 0.0f;
        float ime_dp = 0.0f;
    };

    BottomInsets query_bottom_insets_dp(int phys_w, int phys_h) {
        BottomInsets out{};
        if (!activity || !activity->vm) return out;
        JNIEnv* env = nullptr;
        bool attached = false;
        if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return out;
            attached = true;
        }
        jclass act_cls = env->GetObjectClass(activity->clazz);
        jobject win = env->CallObjectMethod(activity->clazz, env->GetMethodID(act_cls, "getWindow", "()Landroid/view/Window;"));
        if (win) {
            jclass win_cls = env->GetObjectClass(win);
            jobject decor = env->CallObjectMethod(win, env->GetMethodID(win_cls, "getDecorView", "()Landroid/view/View;"));
            if (decor) {
                jclass rect_cls = env->FindClass("android/graphics/Rect");
                jobject rect_obj = env->NewObject(rect_cls, env->GetMethodID(rect_cls, "<init>", "()V"));
                jclass view_cls = env->GetObjectClass(decor);
                env->CallVoidMethod(decor, env->GetMethodID(view_cls, "getWindowVisibleDisplayFrame", "(Landroid/graphics/Rect;)V"), rect_obj);
                int left = env->GetIntField(rect_obj, env->GetFieldID(rect_cls, "left", "I"));
                int right = env->GetIntField(rect_obj, env->GetFieldID(rect_cls, "right", "I"));
                int bottom = env->GetIntField(rect_obj, env->GetFieldID(rect_cls, "bottom", "I"));
                out.navbar_left_dp = static_cast<float>(std::max(0, left)) / dpi_scale;
                out.navbar_right_dp = static_cast<float>(std::max(0, phys_w - right)) / dpi_scale;
                int occluded_px = std::max(0, phys_h - bottom);
                float occluded_dp = static_cast<float>(occluded_px) / dpi_scale;
                if (occluded_dp > 80.0f) {
                    out.ime_dp = occluded_dp;
                } else {
                    out.navbar_dp = occluded_dp;
                }
                env->DeleteLocalRef(view_cls);
                env->DeleteLocalRef(rect_obj);
                env->DeleteLocalRef(rect_cls);
                env->DeleteLocalRef(decor);
            }
            env->DeleteLocalRef(win_cls);
            env->DeleteLocalRef(win);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(act_cls);
        if (attached) activity->vm->DetachCurrentThread();
        return out;
    }

    pthread_t thread_{};
    int msg_pipe_[2]{-1, -1};
    bool running_ = false, active_ = false;
    bool keyboard_open_ = false;
    float last_ime_dp_ = 0.0f;
    int ime_grace_frames_ = 0;
    uint32_t frame_counter_ = 0;
    ANativeWindow* window_ = nullptr;
    ANativeWindow* pending_window_ = nullptr;
    AInputQueue* input_queue_ = nullptr;
    AInputQueue* pending_input_ = nullptr;
    RenderBackend active_backend_ = RenderBackend::Auto;
#if CUI_BACKEND_GLES
    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLContext context_ = EGL_NO_CONTEXT;
    ComposeRenderer renderer_;
#endif
#if CUI_BACKEND_VULKAN
    VulkanRenderer vulkan_;
#endif
};

} // namespace cui::compose

#define CUI_COMPOSE_ANDROID_MAIN(AppClass)                                             \
    extern "C" __attribute__((visibility("default")))                                  \
    void ANativeActivity_onCreate(ANativeActivity* activity, void*, size_t) {          \
        auto* app = new AppClass();                                                    \
        app->attach(activity);                                                         \
    }
