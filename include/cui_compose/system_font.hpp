#pragma once

#include "render_backend.hpp"
#include <cui/cui.hpp>

#ifdef __ANDROID__
  #if CUI_BACKEND_GLES
    #include <GLES3/gl3.h>
  #endif
  #include <android/bitmap.h>
  #include <android/native_activity.h>
  #include <jni.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cui::compose {

struct GlyphMetric {
    uint16_t u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    float advance = 8.0f; // width in logical units at scale = 1.0 (8px height basis)
    float draw_w = 8.0f;
    float draw_h = 8.0f;
};

struct ColorGlyph {
    uint32_t tex_id = 0;
    float advance = 8.0f;
    float draw_w = 8.0f;
    float draw_h = 8.0f;
};

inline uint32_t utf8_next(std::string_view str, size_t& pos) {
    if (pos >= str.size()) return 0;
    uint8_t c0 = static_cast<uint8_t>(str[pos]);
    if (c0 < 0x80) { ++pos; return c0; }
    if ((c0 & 0xE0) == 0xC0 && pos + 1 < str.size()) {
        uint32_t cp = ((c0 & 0x1Fu) << 6) | (static_cast<uint8_t>(str[pos + 1]) & 0x3Fu);
        pos += 2; return cp;
    }
    if ((c0 & 0xF0) == 0xE0 && pos + 2 < str.size()) {
        uint32_t cp = ((c0 & 0x0Fu) << 12) |
                      ((static_cast<uint8_t>(str[pos + 1]) & 0x3Fu) << 6) |
                      (static_cast<uint8_t>(str[pos + 2]) & 0x3Fu);
        pos += 3; return cp;
    }
    if ((c0 & 0xF8) == 0xF0 && pos + 3 < str.size()) {
        uint32_t cp = ((c0 & 0x07u) << 18) |
                      ((static_cast<uint8_t>(str[pos + 1]) & 0x3Fu) << 12) |
                      ((static_cast<uint8_t>(str[pos + 2]) & 0x3Fu) << 6) |
                      (static_cast<uint8_t>(str[pos + 3]) & 0x3Fu);
        pos += 4; return cp;
    }
    ++pos;
    return '?';
}

class SystemFontAtlas {
public:
    static constexpr int kAtlasW = 512;
    static constexpr int kAtlasH = 512;
    static constexpr float kRasterPx = 32.0f;
    static constexpr float kBaseLogicalH = 8.0f; // Matches Cui's 8px basis so font_size(px) = px/8 scale works!

    mutable bool color_emoji_enabled = true;

    bool loaded() const { return loaded_; }
    uint32_t texture_id() const { return tex_id_; }

    const GlyphMetric& glyph(char ch) const {
        if (ch < 32 || ch > 126) ch = '?';
        return glyphs_[ch - 32];
    }

    cui::Vec2 measure_text(std::string_view str, float scale) const {
        if (!loaded_) {
            float max_w = 0.0f;
            float cur_w = 0.0f;
            float line_h = kBaseLogicalH * scale;
            float total_h = str.empty() ? 0.0f : line_h;
            size_t pos = 0;
            while (pos < str.size()) {
                uint32_t cp = utf8_next(str, pos);
                if (cp == '\n') {
                    max_w = std::max(max_w, cur_w);
                    cur_w = 0.0f;
                    total_h += line_h * 1.25f;
                } else {
                    cur_w += (cp > 126 ? kBaseLogicalH * scale : cui::DrawList::measure_text(" ", scale).x);
                }
            }
            return {std::max(max_w, cur_w), total_h};
        }
        float max_w = 0.0f;
        float cur_w = 0.0f;
        float line_h = kBaseLogicalH * scale;
        float total_h = str.empty() ? 0.0f : line_h;
        size_t pos = 0;
        while (pos < str.size()) {
            size_t start = pos;
            uint32_t cp = utf8_next(str, pos);
            if (cp == '\n') {
                max_w = std::max(max_w, cur_w);
                cur_w = 0.0f;
                total_h += line_h * 1.25f;
            } else if (cp >= 32 && cp <= 126) {
                cur_w += glyph(static_cast<char>(cp)).advance * scale;
            } else if (color_emoji_enabled) {
                const ColorGlyph* cg = resolve_color_glyph(cp, str.substr(start, pos - start));
                cur_w += (cg ? cg->advance : kBaseLogicalH) * scale;
            } else {
                cur_w += glyph('?').advance * scale;
            }
        }
        return {std::max(max_w, cur_w), total_h};
    }

    template <typename TexBindFn>
    void emit_text(cui::DrawList& dl, cui::Vec2 pos, std::string_view str,
                   cui::Color color, float scale, TexBindFn&& on_tex_bind) const {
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
        size_t s_pos = 0;
        while (s_pos < str.size()) {
            size_t start = s_pos;
            uint32_t cp = utf8_next(str, s_pos);
            if (cp == '\n') {
                x = pos.x * dpi;
                y += line_step;
                continue;
            }
            if (cp >= 32 && cp <= 126) {
                const GlyphMetric& g = glyph(static_cast<char>(cp));
                if (cp != ' ') {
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
            } else if (color_emoji_enabled) {
                const ColorGlyph* cg = resolve_color_glyph(cp, str.substr(start, s_pos - start));
                if (cg && cg->tex_id != 0) {
                    cui::DrawInstance inst{};
                    inst.rect[0] = x;
                    inst.rect[1] = y;
                    inst.rect[2] = cg->draw_w * scale * dpi;
                    inst.rect[3] = cg->draw_h * scale * dpi;
                    inst.clip[0] = clip_x0;
                    inst.clip[1] = clip_y0;
                    inst.clip[2] = clip_x1;
                    inst.clip[3] = clip_y1;
                    inst.uv[0] = 0;
                    inst.uv[1] = 0;
                    inst.uv[2] = 65535;
                    inst.uv[3] = 65535;
                    inst.color = cui::Color::from_rgba(255, 255, 255, color.a()).rgba;
                    inst.kind = static_cast<float>(cui::DrawKind::TextureRect);
                    size_t idx = out.size();
                    out.push_back(inst);
                    on_tex_bind(idx, cg->tex_id);
                    x += cg->advance * scale * dpi;
                } else {
                    x += kBaseLogicalH * scale * dpi;
                }
            } else {
                const GlyphMetric& g = glyph('?');
                x += g.advance * scale * dpi;
            }
        }
    }

    void emit_text(cui::DrawList& dl, cui::Vec2 pos, std::string_view str,
                   cui::Color color, float scale) const {
        emit_text(dl, pos, str, color, scale, [](size_t, uint32_t) {});
    }

#ifdef __ANDROID__
    bool load_android_typeface(ANativeActivity* activity, const char* typeface_field = "DEFAULT") {
        if (!activity || !activity->vm) return false;
        activity_ = activity;

        JNIEnv* env = nullptr;
        bool attached = false;
        if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
            attached = true;
        }

        jclass typeface_cls = env->FindClass("android/graphics/Typeface");
        jfieldID def_fid = env->GetStaticFieldID(typeface_cls, typeface_field, "Landroid/graphics/Typeface;");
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
            if (auto& up = default_texture_uploader()) {
                if (tex_id_) {
                    if (auto& del = default_texture_destroyer()) del(tex_id_);
                    tex_id_ = 0;
                }
                if (static_cast<int>(info.stride) == kAtlasW) {
                    tex_id_ = up(pixels, kAtlasW, kAtlasH, false);
                } else {
                    std::vector<uint8_t> packed(static_cast<size_t>(kAtlasW) * kAtlasH);
                    const auto* src = static_cast<const uint8_t*>(pixels);
                    for (int row = 0; row < kAtlasH; ++row) {
                        std::memcpy(packed.data() + row * kAtlasW, src + row * info.stride, kAtlasW);
                    }
                    tex_id_ = up(packed.data(), kAtlasW, kAtlasH, false);
                }
                ok = (tex_id_ != 0);
            }
#if CUI_BACKEND_GLES
            else {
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
                ok = true;
            }
#endif
            AndroidBitmap_unlockPixels(env, bitmap);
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

    bool load_android_default(ANativeActivity* activity) {
        return load_android_typeface(activity, "DEFAULT");
    }
    bool load_android_bold(ANativeActivity* activity) {
        return load_android_typeface(activity, "DEFAULT_BOLD");
    }
    bool load_android_monospace(ANativeActivity* activity) {
        return load_android_typeface(activity, "MONOSPACE");
    }

    void destroy() {
        auto del_id = [](uint32_t id) {
            if (!id) return;
            if (auto& del = default_texture_destroyer()) del(id);
#if CUI_BACKEND_GLES
            else {
                GLuint gid = id;
                glDeleteTextures(1, &gid);
            }
#endif
        };
        del_id(tex_id_);
        tex_id_ = 0;
        for (auto& kv : color_glyphs_) {
            del_id(kv.second.tex_id);
        }
        color_glyphs_.clear();
        loaded_ = false;
    }
#endif

private:
    const ColorGlyph* resolve_color_glyph(uint32_t cp, std::string_view utf8_seq) const {
        auto it = color_glyphs_.find(cp);
        if (it != color_glyphs_.end()) return &it->second;
#ifdef __ANDROID__
        if (!activity_ || !activity_->vm || utf8_seq.empty()) return nullptr;
        JNIEnv* env = nullptr;
        bool attached = false;
        if (activity_->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (activity_->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
            attached = true;
        }
        ColorGlyph cg{};
        jclass paint_cls = env->FindClass("android/graphics/Paint");
        jobject paint = env->NewObject(paint_cls, env->GetMethodID(paint_cls, "<init>", "()V"));
        env->CallVoidMethod(paint, env->GetMethodID(paint_cls, "setAntiAlias", "(Z)V"), JNI_TRUE);
        env->CallVoidMethod(paint, env->GetMethodID(paint_cls, "setColor", "(I)V"), static_cast<jint>(0xFFFFFFFF));
        env->CallVoidMethod(paint, env->GetMethodID(paint_cls, "setTextSize", "(F)V"), kRasterPx);
        float ascent = env->CallFloatMethod(paint, env->GetMethodID(paint_cls, "ascent", "()F"));
        float descent = env->CallFloatMethod(paint, env->GetMethodID(paint_cls, "descent", "()F"));
        float line_px = std::max(1.0f, descent - ascent);
        std::string tmp(utf8_seq);
        jstring jstr = env->NewStringUTF(tmp.c_str());
        float adv_px = env->CallFloatMethod(paint, env->GetMethodID(paint_cls, "measureText", "(Ljava/lang/String;)F"), jstr);
        int bw = std::max(2, static_cast<int>(std::ceil(adv_px + 4.0f)));
        int bh = std::max(2, static_cast<int>(std::ceil(line_px + 4.0f)));

        jclass cfg_cls = env->FindClass("android/graphics/Bitmap$Config");
        jobject argb8888 = env->GetStaticObjectField(cfg_cls, env->GetStaticFieldID(cfg_cls, "ARGB_8888", "Landroid/graphics/Bitmap$Config;"));
        jclass bmp_cls = env->FindClass("android/graphics/Bitmap");
        jobject bitmap = env->CallStaticObjectMethod(bmp_cls, env->GetStaticMethodID(bmp_cls, "createBitmap", "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;"), bw, bh, argb8888);
        jclass canvas_cls = env->FindClass("android/graphics/Canvas");
        jobject canvas = env->NewObject(canvas_cls, env->GetMethodID(canvas_cls, "<init>", "(Landroid/graphics/Bitmap;)V"), bitmap);
        env->CallVoidMethod(canvas, env->GetMethodID(canvas_cls, "drawText", "(Ljava/lang/String;FFLandroid/graphics/Paint;)V"), jstr, 1.0f, 1.0f - ascent, paint);

        AndroidBitmapInfo info{};
        void* pixels = nullptr;
        if (AndroidBitmap_getInfo(env, bitmap, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
            AndroidBitmap_lockPixels(env, bitmap, &pixels) == ANDROID_BITMAP_RESULT_SUCCESS) {
            uint32_t tid = 0;
            if (auto& up = default_texture_uploader()) {
                if (static_cast<int>(info.stride) == bw * 4) {
                    tid = up(pixels, bw, bh, true);
                } else {
                    std::vector<uint8_t> packed(static_cast<size_t>(bw) * bh * 4);
                    const auto* src = static_cast<const uint8_t*>(pixels);
                    for (int row = 0; row < bh; ++row) {
                        std::memcpy(packed.data() + row * bw * 4, src + row * info.stride, static_cast<size_t>(bw) * 4);
                    }
                    tid = up(packed.data(), bw, bh, true);
                }
            }
#if CUI_BACKEND_GLES
            else {
                GLuint gid = 0;
                glGenTextures(1, &gid);
                glBindTexture(GL_TEXTURE_2D, gid);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(info.stride / 4));
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                tid = gid;
            }
#endif
            AndroidBitmap_unlockPixels(env, bitmap);
            float px_to_unit = kBaseLogicalH / kRasterPx;
            cg.tex_id = tid;
            cg.advance = adv_px * px_to_unit;
            cg.draw_w = static_cast<float>(bw) * px_to_unit;
            cg.draw_h = static_cast<float>(bh) * px_to_unit;
        }
        env->CallVoidMethod(bitmap, env->GetMethodID(bmp_cls, "recycle", "()V"));
        env->DeleteLocalRef(canvas);
        env->DeleteLocalRef(canvas_cls);
        env->DeleteLocalRef(bitmap);
        env->DeleteLocalRef(bmp_cls);
        env->DeleteLocalRef(argb8888);
        env->DeleteLocalRef(cfg_cls);
        env->DeleteLocalRef(jstr);
        env->DeleteLocalRef(paint);
        env->DeleteLocalRef(paint_cls);
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (attached) activity_->vm->DetachCurrentThread();
        auto [ins_it, _] = color_glyphs_.emplace(cp, cg);
        return &ins_it->second;
#else
        (void)cp; (void)utf8_seq;
        return nullptr;
#endif
    }

    GlyphMetric glyphs_[95]{};
    mutable std::unordered_map<uint32_t, ColorGlyph> color_glyphs_;
#ifdef __ANDROID__
    ANativeActivity* activity_ = nullptr;
#endif
    uint32_t tex_id_ = 0;
    bool loaded_ = false;
};

} // namespace cui::compose
