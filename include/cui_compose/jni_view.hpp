#pragma once

#include "compose.hpp"
#include "renderer.hpp"

#ifdef __ANDROID__
  #include <EGL/egl.h>
  #include <GLES3/gl3.h>
  #include <android/native_window_jni.h>
  #include <jni.h>

  #include <atomic>
  #include <chrono>
  #include <mutex>
  #include <string>
  #include <thread>

namespace cui::compose {

// Hosts a Cui + ComposeScope render loop inside a Kotlin SurfaceView (CuiSurfaceView.kt).
class JniSurfaceHost {
public:
    cui::Context ui;
    ComposeScope compose;
    cui::StyleSheet css;
    float dpi_scale = 2.0f;

    virtual ~JniSurfaceHost() { stop(); }
    virtual void on_compose(ComposeScope& compose, cui::Context& ui, float dt) = 0;

    void start(ANativeWindow* win, float density) {
        window_ = win;
        dpi_scale = density > 0.0f ? density : 2.0f;
        running_.store(true);
        worker_ = std::thread([this]() { loop(); });
    }

    void resize(int w, int h) {
        std::lock_guard<std::mutex> lk(mtx_);
        phys_w_ = w;
        phys_h_ = h;
    }

    void touch(int action, float x, float y) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (action == 1) ui.set_pointer_down(true, x, y);
        else if (action == 2) ui.set_pointer_pos(x, y);
        else ui.set_pointer_down(false, x, y);
    }

    void load_css(const char* css_text) {
        std::lock_guard<std::mutex> lk(mtx_);
        css.clear();
        css.parse(css_text);
        ui.use_stylesheet(&css);
    }

    void stop() {
        running_.store(false);
        if (worker_.joinable()) worker_.join();
        if (window_) {
            ANativeWindow_release(window_);
            window_ = nullptr;
        }
    }

private:
    void loop() {
        EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        eglInitialize(dpy, nullptr, nullptr);
        const EGLint attr[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_BLUE_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE
        };
        EGLConfig cfg{}; EGLint ncfg = 0;
        eglChooseConfig(dpy, attr, &cfg, 1, &ncfg);
        EGLSurface surf = eglCreateWindowSurface(dpy, cfg, window_, nullptr);
        const EGLint cattr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, cattr);
        eglMakeCurrent(dpy, surf, surf, ctx);
        eglSwapInterval(dpy, 1);

        ComposeRenderer renderer;
        renderer.init();

        auto prev = std::chrono::steady_clock::now();
        while (running_.load()) {
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - prev).count();
            prev = now;
            if (dt > 0.1f) dt = 0.016f;

            int w = 0, h = 0;
            {
                std::lock_guard<std::mutex> lk(mtx_);
                w = phys_w_ > 0 ? phys_w_ : ANativeWindow_getWidth(window_);
                h = phys_h_ > 0 ? phys_h_ : ANativeWindow_getHeight(window_);
                if (w > 0 && h > 0) {
                    float lw = static_cast<float>(w) / dpi_scale;
                    float lh = static_cast<float>(h) / dpi_scale;
                    ui.begin_frame(lw, lh, dpi_scale, dt);
                    compose.begin(ui, lw, lh, dt);
                    on_compose(compose, ui, dt);
                    compose.end();
                    ui.end_frame();
                }
            }
            if (w > 0 && h > 0) {
                glClearColor(0, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT);
                std::vector<TextureBinding> bindings;
                for (const auto& b : compose.texture_bindings()) bindings.push_back({b.instance_index, b.tex_id});
                renderer.render(ui.draw_list(), w, h, 0, bindings);
                eglSwapBuffers(dpy, surf);
            }
        }

        renderer.shutdown();
        eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(dpy, ctx);
        eglDestroySurface(dpy, surf);
        eglTerminate(dpy);
    }

    ANativeWindow* window_ = nullptr;
    std::atomic<bool> running_{false};
    std::thread worker_;
    std::mutex mtx_;
    int phys_w_ = 0;
    int phys_h_ = 0;
};

} // namespace cui::compose

#define CUI_SURFACE_VIEW_JNI(HostClass)                                                      \
    extern "C" JNIEXPORT jlong JNICALL                                                       \
    Java_dev_cui_CuiSurfaceView_nativeCreate(JNIEnv* env, jobject, jobject surf, jfloat d) { \
        auto* host = new HostClass();                                                        \
        host->start(ANativeWindow_fromSurface(env, surf), d);                                \
        return reinterpret_cast<jlong>(host);                                                \
    }                                                                                        \
    extern "C" JNIEXPORT void JNICALL                                                        \
    Java_dev_cui_CuiSurfaceView_nativeResize(JNIEnv*, jobject, jlong h, jint w, jint ht) {   \
        reinterpret_cast<HostClass*>(h)->resize(w, ht);                                      \
    }                                                                                        \
    extern "C" JNIEXPORT void JNICALL                                                        \
    Java_dev_cui_CuiSurfaceView_nativeDestroy(JNIEnv*, jobject, jlong h) {                   \
        auto* host = reinterpret_cast<HostClass*>(h);                                        \
        delete host;                                                                         \
    }                                                                                        \
    extern "C" JNIEXPORT void JNICALL                                                        \
    Java_dev_cui_CuiSurfaceView_nativeTouch(JNIEnv*, jobject, jlong h, jint a, jfloat x, jfloat y) { \
        reinterpret_cast<HostClass*>(h)->touch(a, x, y);                                     \
    }                                                                                        \
    extern "C" JNIEXPORT void JNICALL                                                        \
    Java_dev_cui_CuiSurfaceView_nativeLoadCss(JNIEnv* env, jobject, jlong h, jstring css) {  \
        const char* s = env->GetStringUTFChars(css, nullptr);                                \
        reinterpret_cast<HostClass*>(h)->load_css(s);                                        \
        env->ReleaseStringUTFChars(css, s);                                                  \
    }
#endif
