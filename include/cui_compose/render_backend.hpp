#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

// Compile-time backend control:
// Define CUI_USE_VULKAN_ONLY to compile ONLY the Vulkan backend (no GLES/EGL).
// Define CUI_USE_GLES_ONLY   to compile ONLY the OpenGL ES backend (no Vulkan).
// Or set CUI_BACKEND_VULKAN / CUI_BACKEND_GLES to 0 or 1 before including.

#if defined(CUI_USE_VULKAN_ONLY)
  #undef CUI_BACKEND_VULKAN
  #undef CUI_BACKEND_GLES
  #define CUI_BACKEND_VULKAN 1
  #define CUI_BACKEND_GLES   0
#elif defined(CUI_USE_GLES_ONLY)
  #undef CUI_BACKEND_VULKAN
  #undef CUI_BACKEND_GLES
  #define CUI_BACKEND_VULKAN 0
  #define CUI_BACKEND_GLES   1
#endif

#ifdef __ANDROID__
  #ifndef CUI_BACKEND_VULKAN
    #define CUI_BACKEND_VULKAN 1
  #endif
  #ifndef CUI_BACKEND_GLES
    #define CUI_BACKEND_GLES 1
  #endif
#else
  #ifndef CUI_BACKEND_VULKAN
    #define CUI_BACKEND_VULKAN 0
  #endif
  #ifndef CUI_BACKEND_GLES
    #define CUI_BACKEND_GLES 0
  #endif
#endif

#ifdef __ANDROID__
  #include <android/log.h>
  #ifndef CUI_ENABLE_LOGGING
    #define CUI_ENABLE_LOGGING 1
  #endif
#else
  #ifndef CUI_ENABLE_LOGGING
    #define CUI_ENABLE_LOGGING 0
  #endif
#endif

namespace cui::compose {

inline bool& logging_enabled() {
    static bool enabled = (CUI_ENABLE_LOGGING != 0);
    return enabled;
}

#ifdef __ANDROID__
  #define CUI_LOGI(...) do { if (::cui::compose::logging_enabled()) __android_log_print(ANDROID_LOG_INFO, "cui_compose", __VA_ARGS__); } while (0)
  #define CUI_LOGE(...) do { if (::cui::compose::logging_enabled()) __android_log_print(ANDROID_LOG_ERROR, "cui_compose", __VA_ARGS__); } while (0)
#else
  #define CUI_LOGI(...) do {} while (0)
  #define CUI_LOGE(...) do {} while (0)
#endif

enum class RenderBackend {
    Auto,     // Automatically picks the best available backend (Vulkan -> OpenGLES fallback)
    Vulkan,   // Force Vulkan
    OpenGLES, // Force OpenGL ES 3.0
};

inline const char* render_backend_name(RenderBackend b) {
    switch (b) {
        case RenderBackend::Auto:     return "Auto";
        case RenderBackend::Vulkan:   return "Vulkan";
        case RenderBackend::OpenGLES: return "OpenGLES";
    }
    return "Unknown";
}

struct TextureBinding {
    size_t instance_index = 0;
    uint32_t tex_id = 0;
};

using TextureUploadFn = std::function<uint32_t(const void* pixels, int w, int h, bool rgba)>;
using TextureUpdateFn = std::function<bool(uint32_t tex_id, const void* pixels, int w, int h, bool rgba)>;
using TextureDestroyFn = std::function<void(uint32_t tex_id)>;

inline TextureUploadFn& default_texture_uploader() {
    static TextureUploadFn fn;
    return fn;
}

inline TextureUpdateFn& default_texture_pixel_updater() {
    static TextureUpdateFn fn;
    return fn;
}

inline TextureDestroyFn& default_texture_destroyer() {
    static TextureDestroyFn fn;
    return fn;
}

inline void*& default_native_activity() {
    static void* act = nullptr;
    return act;
}

} // namespace cui::compose
