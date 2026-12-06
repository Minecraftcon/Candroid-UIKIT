#pragma once

#include <cui/cui.hpp>

#ifdef __ANDROID__
  #include <GLES3/gl3.h>
  #include <android/bitmap.h>
  #include <android/native_activity.h>
  #include <jni.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace cui::compose {

struct GlyphMetric {
    uint16_t u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    float advance = 8.0f; // width in logical units at scale = 1.0 (8px height basis)
    float draw_w = 8.0f;
    float draw_h = 8.0f;
};

class SystemFontAtlas {
public:
    static constexpr int kAtlasW = 512;
    static constexpr int kAtlasH = 512;
    static constexpr float kRasterPx = 32.0f;
    static constexpr float kBaseLogicalH = 8.0f; // Matches Cui's 8px basis so font_size(px) = px/8 scale works!

    bool loaded() const { return loaded_; }
    uint32_t texture_id() const { return tex_id_; }

    const GlyphMetric& glyph(char ch) const {
        if (ch < 32 || ch > 126) ch = '?';
        return glyphs_[ch - 32];
    }

    cui::Vec2 measure_text(std::string_view str, float scale) const {
        if (!loaded_) return cui::DrawList::measure_text(str, scale);
        float max_w = 0.0f;
        float cur_w = 0.0f;
        float line_h = kBaseLogicalH * scale;
        float total_h = str.empty() ? 0.0f : line_h;
        for (char ch : str) {
            if (ch == '\n') {
                max_w = std::max(max_w, cur_w);
                cur_w = 0.0f;
                total_h += line_h * 1.25f;
            } else {
                cur_w += glyph(ch).advance * scale;
            }
        }
        return {std::max(max_w, cur_w), total_h};
    }

    void emit_text(cui::DrawList& dl, cui::Vec2 pos, std::string_view str,
                   cui::Color color, float scale) const {
        if (!loaded_) {
            dl.text(pos, str, color, scale);
            return;
        }
        if (str.empty() || scale <= 0.0f) return;

        const float dpi = dl.dpi_scale();
        const cui::Rect clip_l = dl.current_clip_logical();
        const float clip_x0 = clip_l.x * dpi;
        const float clip_y0 = clip_l.y * dpi;
        const float clip_x1 = (clip_l.x + clip_l.w) * dpi;
        const float clip_y1 = (clip_l.y + clip_l.h) * dpi;

        const float line_step = kBaseLogicalH * scale * 1.25f * dpi;
        float x = pos.x * dpi;
        float y = pos.y * dpi;

        auto& out = dl.mutable_instances();
        for (char ch : str) {
            if (ch == '\n') {
                x = pos.x * dpi;
                y += line_step;
                continue;
            }
            const GlyphMetric& g = glyph(ch);
            if (ch != ' ') {
                cui::DrawInstance inst{};
                inst.rect[0] = x;
                inst.rect[1] = y;
                inst.rect[2] = g.draw_w * scale * dpi;
                inst.rect[3] = g.draw_h * scale * dpi;
                inst.clip[0] = clip_x0;
                inst.clip[1] = clip_y0;
                inst.clip[2] = clip_x1;
                inst.clip[3] = clip_y1;
                inst.uv[0] = g.u0;
                inst.uv[1] = g.v0;
                inst.uv[2] = g.u1;
                inst.uv[3] = g.v1;
                inst.color = color.rgba;
                inst.kind = static_cast<float>(cui::DrawKind::Glyph);
                out.push_back(inst);
            }
            x += g.advance * scale * dpi;
        }
    }

#ifdef __ANDROID__
    bool load_android_default(ANativeActivity* activity) {
        if (!activity || !activity->vm) return false;

        JNIEnv* env = nullptr;
        bool attached = false;
        if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
            attached = true;
        }

        jclass typeface_cls = env->FindClass("android/graphics/Typeface");
        jfieldID def_fid = env->GetStaticFieldID(typeface_cls, "DEFAULT", "Landroid/graphics/Typeface;");
        jobject typeface = env->GetStaticObjectField(typeface_cls, def_fid);

        jclass paint_cls = env->FindClass("android/graphics/Paint");
        jmethodID paint_init = env->GetMethodID(paint_cls, "<init>", "()V");
        jobject paint = env->NewObject(paint_cls, paint_init);

        env->CallVoidMethod(paint, env->GetMethodID(paint_cls, "setAntiAlias", "(Z)V"), JNI_TRUE);
        env->CallVoidMethod(paint, env->GetMethodID(paint_cls, "setColor", "(I)V"), static_cast<jint>(0xFFFFFFFF));
        env->CallVoidMethod(paint, env->GetMethodID(paint_cls, "setTextSize", "(F)V"), kRasterPx);
        jobject unused_tf = env->CallObjectMethod(
            paint, env->GetMethodID(paint_cls, "setTypeface", "(Landroid/graphics/Typeface;)Landroid/graphics/Typeface;"), typeface);
        if (unused_tf) env->DeleteLocalRef(unused_tf);

        jmethodID m_ascent = env->GetMethodID(paint_cls, "ascent", "()F");
        jmethodID m_descent = env->GetMethodID(paint_cls, "descent", "()F");
        jmethodID m_measure = env->GetMethodID(paint_cls, "measureText", "(Ljava/lang/String;)F");

        float ascent = env->CallFloatMethod(paint, m_ascent);   // negative
        float descent = env->CallFloatMethod(paint, m_descent); // positive
        float line_px = std::max(1.0f, descent - ascent);
        float px_to_unit = kBaseLogicalH / kRasterPx;

        jclass cfg_cls = env->FindClass("android/graphics/Bitmap$Config");
        jfieldID alpha8_fid = env->GetStaticFieldID(cfg_cls, "ALPHA_8", "Landroid/graphics/Bitmap$Config;");
        jobject alpha8 = env->GetStaticObjectField(cfg_cls, alpha8_fid);

        jclass bmp_cls = env->FindClass("android/graphics/Bitmap");
        jmethodID m_create = env->GetStaticMethodID(bmp_cls, "createBitmap", "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;");
        jobject bitmap = env->CallStaticObjectMethod(bmp_cls, m_create, kAtlasW, kAtlasH, alpha8);

        jclass canvas_cls = env->FindClass("android/graphics/Canvas");
        jobject canvas = env->NewObject(canvas_cls, env->GetMethodID(canvas_cls, "<init>", "(Landroid/graphics/Bitmap;)V"), bitmap);
        jmethodID m_draw_text = env->GetMethodID(canvas_cls, "drawText", "(Ljava/lang/String;FFLandroid/graphics/Paint;)V");

        float cur_x = 2.0f;
        float cur_y = 2.0f;
        float row_h = std::ceil(line_px) + 4.0f;

        for (int i = 0; i < 95; ++i) {
            char buf[2] = {static_cast<char>(32 + i), '\0'};
            jstring jstr = env->NewStringUTF(buf);
            float adv_px = env->CallFloatMethod(paint, m_measure, jstr);
            float cell_w = std::ceil(adv_px) + 4.0f;

            if (cur_x + cell_w >= static_cast<float>(kAtlasW)) {
                cur_x = 2.0f;
                cur_y += row_h;
            }

            if (cur_y + row_h <= static_cast<float>(kAtlasH)) {
                env->CallVoidMethod(canvas, m_draw_text, jstr, cur_x, cur_y - ascent, paint);
                GlyphMetric& gm = glyphs_[i];
                float draw_px_w = std::max(1.0f, adv_px + 2.0f);
                float draw_px_h = line_px;
                gm.u0 = static_cast<uint16_t>((cur_x / kAtlasW) * 65535.0f);
                gm.v0 = static_cast<uint16_t>((cur_y / kAtlasH) * 65535.0f);
                gm.u1 = static_cast<uint16_t>(((cur_x + draw_px_w) / kAtlasW) * 65535.0f);
                gm.v1 = static_cast<uint16_t>(((cur_y + draw_px_h) / kAtlasH) * 65535.0f);
                gm.advance = adv_px * px_to_unit;
                gm.draw_w = draw_px_w * px_to_unit;
                gm.draw_h = draw_px_h * px_to_unit;
            }
            cur_x += cell_w;
            env->DeleteLocalRef(jstr);
        }

        AndroidBitmapInfo info{};
        void* pixels = nullptr;
        bool ok = false;
        if (AndroidBitmap_getInfo(env, bitmap, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
            AndroidBitmap_lockPixels(env, bitmap, &pixels) == ANDROID_BITMAP_RESULT_SUCCESS) {
            if (!tex_id_) glGenTextures(1, &tex_id_);
            glBindTexture(GL_TEXTURE_2D, tex_id_);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(info.stride));
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlasW, kAtlasH, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            AndroidBitmap_unlockPixels(env, bitmap);
            ok = true;
        }

        env->CallVoidMethod(bitmap, env->GetMethodID(bmp_cls, "recycle", "()V"));
        env->DeleteLocalRef(canvas);
        env->DeleteLocalRef(bitmap);
        env->DeleteLocalRef(bmp_cls);
        env->DeleteLocalRef(alpha8);
        env->DeleteLocalRef(cfg_cls);
        env->DeleteLocalRef(paint);
        env->DeleteLocalRef(paint_cls);
        env->DeleteLocalRef(typeface);
        env->DeleteLocalRef(typeface_cls);

        if (attached) activity->vm->DetachCurrentThread();
        loaded_ = ok;
        return ok;
    }

    void destroy() {
        if (tex_id_) {
            glDeleteTextures(1, &tex_id_);
            tex_id_ = 0;
        }
        loaded_ = false;
    }
#endif

private:
    GlyphMetric glyphs_[95]{};
    uint32_t tex_id_ = 0;
    bool loaded_ = false;
};

} // namespace cui::compose
