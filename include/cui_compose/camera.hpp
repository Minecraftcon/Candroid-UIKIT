#pragma once

#include "compose.hpp"
#include "render_backend.hpp"

#ifdef __ANDROID__
  #include <android/native_activity.h>
  #include <camera/NdkCameraDevice.h>
  #include <camera/NdkCameraManager.h>
  #include <camera/NdkCameraMetadata.h>
  #include <camera/NdkCaptureRequest.h>
  #include <camera/NdkCameraCaptureSession.h>
  #include <dlfcn.h>
  #include <jni.h>
  #include <media/NdkImage.h>
  #include <media/NdkImageReader.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace cui::compose {

struct CameraConfig {
    bool front_facing = false;
    int width = 320;
    int height = 240;
    float corner_radius = 12.0f;
    bool mirror_front = true;
};

#ifdef __ANDROID__
namespace detail {

struct CameraNdkApi {
    void* lib_cam = nullptr;
    void* lib_med = nullptr;
    bool loaded = false;

    ACameraManager* (*createManager)() = nullptr;
    void (*deleteManager)(ACameraManager*) = nullptr;
    camera_status_t (*getCameraIdList)(ACameraManager*, ACameraIdList**) = nullptr;
    void (*deleteCameraIdList)(ACameraIdList*) = nullptr;
    camera_status_t (*getCharacteristics)(ACameraManager*, const char*, ACameraMetadata**) = nullptr;
    camera_status_t (*getConstEntry)(const ACameraMetadata*, uint32_t, ACameraMetadata_const_entry*) = nullptr;
    void (*freeMetadata)(ACameraMetadata*) = nullptr;
    camera_status_t (*openCamera)(ACameraManager*, const char*, ACameraDevice_StateCallbacks*, ACameraDevice**) = nullptr;
    camera_status_t (*closeCamera)(ACameraDevice*) = nullptr;
    camera_status_t (*createCaptureRequest)(const ACameraDevice*, ACameraDevice_request_template, ACaptureRequest**) = nullptr;
    void (*freeCaptureRequest)(ACaptureRequest*) = nullptr;
    camera_status_t (*createTarget)(ANativeWindow*, ACameraOutputTarget**) = nullptr;
    void (*freeTarget)(ACameraOutputTarget*) = nullptr;
    camera_status_t (*addTarget)(ACaptureRequest*, const ACameraOutputTarget*) = nullptr;
    camera_status_t (*createOutputContainer)(ACaptureSessionOutputContainer**) = nullptr;
    void (*freeOutputContainer)(ACaptureSessionOutputContainer*) = nullptr;
    camera_status_t (*createSessionOutput)(ANativeWindow*, ACaptureSessionOutput**) = nullptr;
    void (*freeSessionOutput)(ACaptureSessionOutput*) = nullptr;
    camera_status_t (*addSessionOutput)(ACaptureSessionOutputContainer*, const ACaptureSessionOutput*) = nullptr;
    camera_status_t (*createSession)(ACameraDevice*, const ACaptureSessionOutputContainer*, const ACameraCaptureSession_stateCallbacks*, ACameraCaptureSession**) = nullptr;
    void (*closeSession)(ACameraCaptureSession*) = nullptr;
    camera_status_t (*setRepeatingRequest)(ACameraCaptureSession*, ACameraCaptureSession_captureCallbacks*, int, ACaptureRequest**, int*) = nullptr;
    camera_status_t (*stopRepeating)(ACameraCaptureSession*) = nullptr;

    media_status_t (*imgReaderNew)(int32_t, int32_t, int32_t, int32_t, AImageReader**) = nullptr;
    void (*imgReaderDelete)(AImageReader*) = nullptr;
    media_status_t (*imgReaderGetWindow)(AImageReader*, ANativeWindow**) = nullptr;
    media_status_t (*imgReaderSetListener)(AImageReader*, AImageReader_ImageListener*) = nullptr;
    media_status_t (*imgReaderAcquireLatest)(AImageReader*, AImage**) = nullptr;
    void (*imgDelete)(AImage*) = nullptr;
    media_status_t (*imgGetWidth)(const AImage*, int32_t*) = nullptr;
    media_status_t (*imgGetHeight)(const AImage*, int32_t*) = nullptr;
    media_status_t (*imgGetPlaneData)(const AImage*, int, uint8_t**, int*) = nullptr;
    media_status_t (*imgGetPlaneRowStride)(const AImage*, int, int32_t*) = nullptr;
    media_status_t (*imgGetPlanePixelStride)(const AImage*, int, int32_t*) = nullptr;

    static CameraNdkApi& get() {
        static CameraNdkApi api;
        if (!api.loaded) api.init();
        return api;
    }

    void init() {
        loaded = true;
        lib_cam = dlopen("libcamera2ndk.so", RTLD_NOW | RTLD_LOCAL);
        lib_med = dlopen("libmediandk.so", RTLD_NOW | RTLD_LOCAL);
        if (!lib_cam || !lib_med) {
            CUI_LOGE("Camera2 NDK libraries not available");
            return;
        }
        #define CAM_SYM(field, name) field = reinterpret_cast<decltype(field)>(dlsym(lib_cam, name)); if (!field) return
        #define MED_SYM(field, name) field = reinterpret_cast<decltype(field)>(dlsym(lib_med, name)); if (!field) return
        CAM_SYM(createManager, "ACameraManager_create");
        CAM_SYM(deleteManager, "ACameraManager_delete");
        CAM_SYM(getCameraIdList, "ACameraManager_getCameraIdList");
        CAM_SYM(deleteCameraIdList, "ACameraManager_deleteCameraIdList");
        CAM_SYM(getCharacteristics, "ACameraManager_getCameraCharacteristics");
        CAM_SYM(getConstEntry, "ACameraMetadata_getConstEntry");
        CAM_SYM(freeMetadata, "ACameraMetadata_free");
        CAM_SYM(openCamera, "ACameraManager_openCamera");
        CAM_SYM(closeCamera, "ACameraDevice_close");
        CAM_SYM(createCaptureRequest, "ACameraDevice_createCaptureRequest");
        CAM_SYM(freeCaptureRequest, "ACaptureRequest_free");
        CAM_SYM(createTarget, "ACameraOutputTarget_create");
        CAM_SYM(freeTarget, "ACameraOutputTarget_free");
        CAM_SYM(addTarget, "ACaptureRequest_addTarget");
        CAM_SYM(createOutputContainer, "ACaptureSessionOutputContainer_create");
        CAM_SYM(freeOutputContainer, "ACaptureSessionOutputContainer_free");
        CAM_SYM(createSessionOutput, "ACaptureSessionOutput_create");
        CAM_SYM(freeSessionOutput, "ACaptureSessionOutput_free");
        CAM_SYM(addSessionOutput, "ACaptureSessionOutputContainer_add");
        CAM_SYM(createSession, "ACameraDevice_createCaptureSession");
        CAM_SYM(closeSession, "ACameraCaptureSession_close");
        CAM_SYM(setRepeatingRequest, "ACameraCaptureSession_setRepeatingRequest");
        CAM_SYM(stopRepeating, "ACameraCaptureSession_stopRepeating");

        MED_SYM(imgReaderNew, "AImageReader_new");
        MED_SYM(imgReaderDelete, "AImageReader_delete");
        MED_SYM(imgReaderGetWindow, "AImageReader_getWindow");
        MED_SYM(imgReaderSetListener, "AImageReader_setImageListener");
        MED_SYM(imgReaderAcquireLatest, "AImageReader_acquireLatestImage");
        MED_SYM(imgDelete, "AImage_delete");
        MED_SYM(imgGetWidth, "AImage_getWidth");
        MED_SYM(imgGetHeight, "AImage_getHeight");
        MED_SYM(imgGetPlaneData, "AImage_getPlaneData");
        MED_SYM(imgGetPlaneRowStride, "AImage_getPlaneRowStride");
        MED_SYM(imgGetPlanePixelStride, "AImage_getPlanePixelStride");
        #undef CAM_SYM
        #undef MED_SYM
    }

    bool ready() const { return stopRepeating != nullptr && imgGetPlanePixelStride != nullptr; }
};

inline bool check_and_request_camera_permission(ANativeActivity* act, bool request_if_missing) {
    if (!act || !act->vm) return false;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (act->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (act->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    }
    bool granted = false;
    jclass act_cls = env->GetObjectClass(act->clazz);
    jstring perm = env->NewStringUTF("android.permission.CAMERA");
    jmethodID m_chk = env->GetMethodID(act_cls, "checkSelfPermission", "(Ljava/lang/String;)I");
    if (m_chk) {
        jint res = env->CallIntMethod(act->clazz, m_chk, perm);
        granted = (res == 0);
        if (!granted && request_if_missing) {
            jmethodID m_req = env->GetMethodID(act_cls, "requestPermissions", "([Ljava/lang/String;I)V");
            if (m_req) {
                jclass str_cls = env->FindClass("java/lang/String");
                jobjectArray arr = env->NewObjectArray(1, str_cls, perm);
                env->CallVoidMethod(act->clazz, m_req, arr, 7001);
                env->DeleteLocalRef(arr);
                env->DeleteLocalRef(str_cls);
            }
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(perm);
    env->DeleteLocalRef(act_cls);
    if (attached) act->vm->DetachCurrentThread();
    return granted;
}

struct CameraPreviewImpl {
    ACameraManager* mgr = nullptr;
    ACameraDevice* dev = nullptr;
    ACameraCaptureSession* session = nullptr;
    ACaptureSessionOutputContainer* outputs = nullptr;
    ACaptureSessionOutput* session_out = nullptr;
    ACameraOutputTarget* target = nullptr;
    ACaptureRequest* request = nullptr;
    AImageReader* reader = nullptr;
    ANativeWindow* reader_win = nullptr;

    std::mutex frame_mtx;
    std::vector<uint8_t> rgba_buf;
    int frame_w = 0;
    int frame_h = 0;
    std::atomic<bool> has_new_frame{false};
    bool active = false;
    bool permission_requested = false;
    bool mirror = false;
    std::string status = "Initializing camera...";
    Texture2D tex{};

    static void on_image_cb(void* ctx, AImageReader* r) {
        auto* self = static_cast<CameraPreviewImpl*>(ctx);
        auto& api = CameraNdkApi::get();
        if (!self || !api.ready()) return;
        AImage* img = nullptr;
        if (api.imgReaderAcquireLatest(r, &img) != AMEDIA_OK || !img) return;

        int32_t w = 0, h = 0;
        api.imgGetWidth(img, &w);
        api.imgGetHeight(img, &h);
        uint8_t *y_p = nullptr, *u_p = nullptr, *v_p = nullptr;
        int y_len = 0, u_len = 0, v_len = 0;
        int32_t y_row = 0, u_row = 0, v_row = 0;
        int32_t u_px = 1, v_px = 1;
        api.imgGetPlaneData(img, 0, &y_p, &y_len);
        api.imgGetPlaneData(img, 1, &u_p, &u_len);
        api.imgGetPlaneData(img, 2, &v_p, &v_len);
        api.imgGetPlaneRowStride(img, 0, &y_row);
        api.imgGetPlaneRowStride(img, 1, &u_row);
        api.imgGetPlaneRowStride(img, 2, &v_row);
        api.imgGetPlanePixelStride(img, 1, &u_px);
        api.imgGetPlanePixelStride(img, 2, &v_px);

        if (w > 0 && h > 0 && y_p && u_p && v_p) {
            std::lock_guard<std::mutex> lk(self->frame_mtx);
            self->frame_w = w;
            self->frame_h = h;
            self->rgba_buf.resize(static_cast<size_t>(w) * h * 4);
            for (int row = 0; row < h; ++row) {
                int dst_row = row;
                for (int col = 0; col < w; ++col) {
                    int src_col = self->mirror ? (w - 1 - col) : col;
                    int y_val = y_p[row * y_row + src_col];
                    int uv_row = row >> 1;
                    int uv_col = src_col >> 1;
                    int u_val = static_cast<int>(u_p[uv_row * u_row + uv_col * u_px]) - 128;
                    int v_val = static_cast<int>(v_p[uv_row * v_row + uv_col * v_px]) - 128;
                    int r_c = std::clamp(y_val + ((1436 * v_val) >> 10), 0, 255);
                    int g_c = std::clamp(y_val - ((352 * u_val + 731 * v_val) >> 10), 0, 255);
                    int b_c = std::clamp(y_val + ((1815 * u_val) >> 10), 0, 255);
                    size_t di = (static_cast<size_t>(dst_row) * w + col) * 4;
                    self->rgba_buf[di + 0] = static_cast<uint8_t>(r_c);
                    self->rgba_buf[di + 1] = static_cast<uint8_t>(g_c);
                    self->rgba_buf[di + 2] = static_cast<uint8_t>(b_c);
                    self->rgba_buf[di + 3] = 255;
                }
            }
            self->has_new_frame.store(true, std::memory_order_release);
        }
        api.imgDelete(img);
    }

    static void on_dev_disconnected(void* ctx, ACameraDevice*) {
        auto* self = static_cast<CameraPreviewImpl*>(ctx);
        if (self) self->status = "Camera disconnected";
    }
    static void on_dev_error(void* ctx, ACameraDevice*, int err) {
        auto* self = static_cast<CameraPreviewImpl*>(ctx);
        if (self) self->status = "Camera error " + std::to_string(err);
    }
    static void on_ses_closed(void*, ACameraCaptureSession*) {}
    static void on_ses_ready(void*, ACameraCaptureSession*) {}
    static void on_ses_active(void* ctx, ACameraCaptureSession*) {
        auto* self = static_cast<CameraPreviewImpl*>(ctx);
        if (self) self->status.clear();
    }

    bool start(const CameraConfig& cfg) {
        stop();
        auto& api = CameraNdkApi::get();
        if (!api.ready()) { status = "Camera2 NDK unavailable"; return false; }

        auto* act = static_cast<ANativeActivity*>(default_native_activity());
        if (!check_and_request_camera_permission(act, !permission_requested)) {
            permission_requested = true;
            status = "Camera permission required (tap to retry)";
            return false;
        }

        mirror = cfg.front_facing && cfg.mirror_front;
        mgr = api.createManager();
        if (!mgr) { status = "ACameraManager_create failed"; return false; }

        ACameraIdList* ids = nullptr;
        if (api.getCameraIdList(mgr, &ids) != ACAMERA_OK || !ids || ids->numCameras <= 0) {
            if (ids) api.deleteCameraIdList(ids);
            status = "No cameras found";
            stop();
            return false;
        }

        std::string chosen = ids->cameraIds[0];
        uint8_t want_facing = cfg.front_facing ? ACAMERA_LENS_FACING_FRONT : ACAMERA_LENS_FACING_BACK;
        for (int i = 0; i < ids->numCameras; ++i) {
            ACameraMetadata* meta = nullptr;
            if (api.getCharacteristics(mgr, ids->cameraIds[i], &meta) == ACAMERA_OK && meta) {
                ACameraMetadata_const_entry entry{};
                if (api.getConstEntry(meta, ACAMERA_LENS_FACING, &entry) == ACAMERA_OK && entry.count > 0) {
                    if (entry.data.u8[0] == want_facing) {
                        chosen = ids->cameraIds[i];
                        api.freeMetadata(meta);
                        break;
                    }
                }
                api.freeMetadata(meta);
            }
        }
        api.deleteCameraIdList(ids);

        if (api.imgReaderNew(cfg.width, cfg.height, AIMAGE_FORMAT_YUV_420_888, 3, &reader) != AMEDIA_OK || !reader) {
            status = "AImageReader_new failed";
            stop();
            return false;
        }
        static AImageReader_ImageListener img_lst{};
        img_lst.context = this;
        img_lst.onImageAvailable = &CameraPreviewImpl::on_image_cb;
        api.imgReaderSetListener(reader, &img_lst);
        api.imgReaderGetWindow(reader, &reader_win);

        ACameraDevice_StateCallbacks dev_cb{};
        dev_cb.context = this;
        dev_cb.onDisconnected = &CameraPreviewImpl::on_dev_disconnected;
        dev_cb.onError = &CameraPreviewImpl::on_dev_error;
        if (api.openCamera(mgr, chosen.c_str(), &dev_cb, &dev) != ACAMERA_OK || !dev) {
            status = "openCamera failed";
            stop();
            return false;
        }

        if (api.createCaptureRequest(dev, TEMPLATE_PREVIEW, &request) != ACAMERA_OK ||
            api.createTarget(reader_win, &target) != ACAMERA_OK ||
            api.addTarget(request, target) != ACAMERA_OK ||
            api.createOutputContainer(&outputs) != ACAMERA_OK ||
            api.createSessionOutput(reader_win, &session_out) != ACAMERA_OK ||
            api.addSessionOutput(outputs, session_out) != ACAMERA_OK) {
            status = "Capture session setup failed";
            stop();
            return false;
        }

        ACameraCaptureSession_stateCallbacks ses_cb{};
        ses_cb.context = this;
        ses_cb.onClosed = &CameraPreviewImpl::on_ses_closed;
        ses_cb.onReady = &CameraPreviewImpl::on_ses_ready;
        ses_cb.onActive = &CameraPreviewImpl::on_ses_active;
        if (api.createSession(dev, outputs, &ses_cb, &session) != ACAMERA_OK || !session) {
            status = "createCaptureSession failed";
            stop();
            return false;
        }

        api.setRepeatingRequest(session, nullptr, 1, &request, nullptr);
        active = true;
        status.clear();
        CUI_LOGI("Camera2 preview started (%s, %dx%d)", chosen.c_str(), cfg.width, cfg.height);
        return true;
    }

    void stop() {
        auto& api = CameraNdkApi::get();
        if (api.ready()) {
            if (session) { api.stopRepeating(session); api.closeSession(session); session = nullptr; }
            if (dev) { api.closeCamera(dev); dev = nullptr; }
            if (request) { api.freeCaptureRequest(request); request = nullptr; }
            if (target) { api.freeTarget(target); target = nullptr; }
            if (outputs) { api.freeOutputContainer(outputs); outputs = nullptr; }
            if (session_out) { api.freeSessionOutput(session_out); session_out = nullptr; }
            if (reader) { api.imgReaderDelete(reader); reader = nullptr; reader_win = nullptr; }
            if (mgr) { api.deleteManager(mgr); mgr = nullptr; }
        }
        destroy_texture(tex);
        active = false;
    }

    ~CameraPreviewImpl() { stop(); }
};

} // namespace detail
#endif // __ANDROID__

inline void CameraPreview(ComposeScope& c, std::string_view key,
                          Modifier m = {}, CameraConfig cfg = {}) {
#ifdef __ANDROID__
    auto& st = c.runtime().remember<std::shared_ptr<detail::CameraPreviewImpl>>(
        key, []() { return std::make_shared<detail::CameraPreviewImpl>(); });

    uint64_t dep = (static_cast<uint64_t>(cfg.front_facing ? 1 : 0) << 32) ^
                   (static_cast<uint64_t>(cfg.width) << 16) ^
                   static_cast<uint64_t>(cfg.height);
    c.disposable_effect(std::string(key) + "_life", dep, [st, cfg]() -> std::function<void()> {
        st->start(cfg);
        return [st]() { st->stop(); };
    });

    if (st->has_new_frame.exchange(false, std::memory_order_acquire)) {
        std::lock_guard<std::mutex> lk(st->frame_mtx);
        if (st->frame_w > 0 && st->frame_h > 0 && !st->rgba_buf.empty()) {
            if (!st->tex.valid() || st->tex.width != st->frame_w || st->tex.height != st->frame_h) {
                destroy_texture(st->tex);
                st->tex = upload_rgba_texture(st->rgba_buf.data(), st->frame_w, st->frame_h, true);
            } else if (auto& upd = default_texture_pixel_updater()) {
                upd(st->tex.id, st->rgba_buf.data(), st->frame_w, st->frame_h, true);
            } else {
                destroy_texture(st->tex);
                st->tex = upload_rgba_texture(st->rgba_buf.data(), st->frame_w, st->frame_h, true);
            }
        }
    }

    if (st->tex.valid()) {
        float w = m.width > 0.0f ? m.width : static_cast<float>(cfg.width);
        float h = m.height > 0.0f ? m.height : static_cast<float>(cfg.height);
        c.Image(st->tex, w, h, cfg.corner_radius, cui::Color::hex(0xFFFFFF), std::move(m));
    } else {
        Modifier pm = std::move(m);
        if (pm.width < 0.0f && pm.fill_w_fraction <= 0.0f) pm.fill_max_width();
        if (pm.height < 0.0f && pm.fill_h_fraction <= 0.0f) pm.set_height(180.0f);
        if (!pm.has_bg) pm.background(c.theme().surface, cfg.corner_radius);
        if (!pm.has_border) pm.border(c.theme().border_width, c.theme().border, cfg.corner_radius);
        pm.clickable([st, cfg]() { st->start(cfg); });
        c.Box(std::move(pm), Alignment::Center(), false, [&]() {
            c.Text(st->status.empty() ? "Waiting for camera frame..." : st->status,
                   {}, c.theme().text_muted, 1.3f);
        });
    }
#else
    (void)key;
    Modifier pm = std::move(m);
    if (pm.width < 0.0f && pm.fill_w_fraction <= 0.0f) pm.fill_max_width();
    if (pm.height < 0.0f && pm.fill_h_fraction <= 0.0f) pm.set_height(180.0f);
    if (!pm.has_bg) pm.background(c.theme().surface, cfg.corner_radius);
    c.Box(std::move(pm), Alignment::Center(), false, [&]() {
        c.Text("Camera preview (Android only)", {}, c.theme().text_muted, 1.3f);
    });
#endif
}

} // namespace cui::compose
