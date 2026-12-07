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
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace cui::compose {

// -----------------------------------------------------------------------------
// Texture2D Handle (RGBA8 GPU texture)
// -----------------------------------------------------------------------------

struct Texture2D {
    uint32_t id = 0;
    int width = 0;
    int height = 0;

    bool valid() const { return id != 0 && width > 0 && height > 0; }
};

#ifdef __ANDROID__
inline Texture2D upload_rgba_texture(const uint8_t* rgba, int w, int h, bool linear = true) {
    Texture2D tex{};
    if (!rgba || w <= 0 || h <= 0) return tex;
    if (auto& up = default_texture_uploader()) {
        tex.id = up(rgba, w, h, true);
        if (tex.id) { tex.width = w; tex.height = h; }
        return tex;
    }
#if CUI_BACKEND_GLES
    GLuint tid = 0;
    glGenTextures(1, &tid);
    glBindTexture(GL_TEXTURE_2D, tid);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    GLint filt = linear ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    tex.id = tid;
    tex.width = w;
    tex.height = h;
#else
    (void)linear;
#endif
    return tex;
}

inline void destroy_texture(Texture2D& tex) {
    if (tex.id) {
        if (auto& del = default_texture_destroyer()) {
            del(tex.id);
        }
#if CUI_BACKEND_GLES
        else {
            GLuint tid = tex.id;
            glDeleteTextures(1, &tid);
        }
#endif
        tex = {};
    }
}

// Decode any PNG / JPG / WebP / GIF from APK assets/ via Android BitmapFactory
inline Texture2D load_image_asset(ANativeActivity* activity, const char* asset_path) {
    Texture2D out{};
    if (!activity || !activity->vm || !asset_path) return out;

    JNIEnv* env = nullptr;
    bool attached = false;
    if (activity->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return out;
        attached = true;
    }

    jclass act_cls = env->GetObjectClass(activity->clazz);
    jobject am = env->CallObjectMethod(
        activity->clazz, env->GetMethodID(act_cls, "getAssets", "()Landroid/content/res/AssetManager;"));
    jclass am_cls = env->GetObjectClass(am);
    jstring jpath = env->NewStringUTF(asset_path);
    jobject stream = env->CallObjectMethod(
        am, env->GetMethodID(am_cls, "open", "(Ljava/lang/String;)Ljava/io/InputStream;"), jpath);

    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    } else if (stream) {
        jclass bf_cls = env->FindClass("android/graphics/BitmapFactory");
        jobject bmp = env->CallStaticObjectMethod(
            bf_cls, env->GetStaticMethodID(bf_cls, "decodeStream", "(Ljava/io/InputStream;)Landroid/graphics/Bitmap;"), stream);
        if (bmp) {
            AndroidBitmapInfo info{};
            void* pixels = nullptr;
            if (AndroidBitmap_getInfo(env, bmp, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
                info.format == ANDROID_BITMAP_FORMAT_RGBA_8888 &&
                AndroidBitmap_lockPixels(env, bmp, &pixels) == ANDROID_BITMAP_RESULT_SUCCESS) {
                out = upload_rgba_texture(static_cast<const uint8_t*>(pixels),
                                          static_cast<int>(info.width), static_cast<int>(info.height));
                AndroidBitmap_unlockPixels(env, bmp);
            }
            jclass bmp_cls = env->GetObjectClass(bmp);
            env->CallVoidMethod(bmp, env->GetMethodID(bmp_cls, "recycle", "()V"));
            env->DeleteLocalRef(bmp_cls);
            env->DeleteLocalRef(bmp);
        }
        env->DeleteLocalRef(bf_cls);
        jclass is_cls = env->GetObjectClass(stream);
        env->CallVoidMethod(stream, env->GetMethodID(is_cls, "close", "()V"));
        env->DeleteLocalRef(is_cls);
        env->DeleteLocalRef(stream);
    }

    env->DeleteLocalRef(jpath);
    env->DeleteLocalRef(am_cls);
    env->DeleteLocalRef(am);
    env->DeleteLocalRef(act_cls);
    if (attached) activity->vm->DetachCurrentThread();
    return out;
}
#endif

// -----------------------------------------------------------------------------
// VectorIcon & SVG Parser / SDF Rasterizer (works on host + Android)
// -----------------------------------------------------------------------------

struct VectorSeg {
    float x0, y0, x1, y1;
};

struct VectorCircle {
    float cx, cy, r;
    bool fill = false;
};

struct VectorRect {
    float x, y, w, h, rx = 0.0f;
    bool fill = false;
};

struct VectorIcon {
    float view_w = 24.0f;
    float view_h = 24.0f;
    float stroke_w = 2.0f;
    std::vector<VectorSeg> segs;
    std::vector<VectorCircle> circles;
    std::vector<VectorRect> rects;

    VectorIcon& line(float x0, float y0, float x1, float y1) {
        segs.push_back({x0, y0, x1, y1});
        return *this;
    }
    VectorIcon& circle(float cx, float cy, float r, bool fill = false) {
        circles.push_back({cx, cy, r, fill});
        return *this;
    }
    VectorIcon& rect(float x, float y, float w, float h, float rx = 0.0f, bool fill = false) {
        rects.push_back({x, y, w, h, rx, fill});
        return *this;
    }
    VectorIcon& polyline(std::initializer_list<cui::Vec2> pts, bool closed = false) {
        if (pts.size() < 2) return *this;
        auto it = pts.begin();
        cui::Vec2 first = *it;
        cui::Vec2 prev = first;
        for (++it; it != pts.end(); ++it) {
            segs.push_back({prev.x, prev.y, it->x, it->y});
            prev = *it;
        }
        if (closed) segs.push_back({prev.x, prev.y, first.x, first.y});
        return *this;
    }
    VectorIcon& path(std::string_view d);
};

namespace detail {

inline float sd_segment(float px, float py, float ax, float ay, float bx, float by) {
    float pax = px - ax, pay = py - ay;
    float bax = bx - ax, bay = by - ay;
    float denom = bax * bax + bay * bay;
    float h = denom > 1e-6f ? std::clamp((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    float dx = pax - bax * h;
    float dy = pay - bay * h;
    return std::sqrt(dx * dx + dy * dy);
}

inline void parse_svg_path_d(std::string_view d, VectorIcon& out) {
    size_t i = 0;
    const size_t n = d.size();
    auto skip_sep = [&]() {
        while (i < n && (std::isspace(static_cast<unsigned char>(d[i])) || d[i] == ',')) ++i;
    };
    auto read_num = [&](float& val) -> bool {
        skip_sep();
        if (i >= n) return false;
        char c = d[i];
        if (!(std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.')) return false;
        char buf[32];
        size_t len = 0;
        if (c == '-' || c == '+') buf[len++] = d[i++];
        bool has_dot = false;
        while (i < n && len < sizeof(buf) - 1) {
            char ch = d[i];
            if (std::isdigit(static_cast<unsigned char>(ch))) {
                buf[len++] = d[i++];
            } else if (ch == '.' && !has_dot) {
                has_dot = true;
                buf[len++] = d[i++];
            } else {
                break;
            }
        }
        buf[len] = '\0';
        val = std::strtof(buf, nullptr);
        return true;
    };
    auto read_flag = [&](bool& flag) -> bool {
        skip_sep();
        if (i >= n || (d[i] != '0' && d[i] != '1')) return false;
        flag = (d[i++] == '1');
        return true;
    };

    char cmd = 0;
    char prev_uc = 0;
    float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f;
    float lcx = 0.0f, lcy = 0.0f;

    while (i < n) {
        skip_sep();
        if (i >= n) break;
        if (std::isalpha(static_cast<unsigned char>(d[i]))) {
            cmd = d[i++];
        } else if (cmd == 0) {
            ++i;
            continue;
        }

        if (cmd == 'Z' || cmd == 'z') {
            out.line(cx, cy, sx, sy);
            cx = sx; cy = sy;
            lcx = cx; lcy = cy;
            prev_uc = 'Z';
            cmd = 0;
            continue;
        }

        bool rel = std::islower(static_cast<unsigned char>(cmd)) != 0;
        char uc = static_cast<char>(std::toupper(static_cast<unsigned char>(cmd)));

        if (uc == 'M') {
            float x = 0, y = 0;
            if (!read_num(x) || !read_num(y)) break;
            cx = rel ? (cx + x) : x;
            cy = rel ? (cy + y) : y;
            sx = cx; sy = cy;
            lcx = cx; lcy = cy;
            prev_uc = 'M';
            cmd = rel ? 'l' : 'L';
        } else if (uc == 'L') {
            float x = 0, y = 0;
            if (!read_num(x) || !read_num(y)) break;
            float nx = rel ? (cx + x) : x;
            float ny = rel ? (cy + y) : y;
            out.line(cx, cy, nx, ny);
            cx = nx; cy = ny;
            lcx = cx; lcy = cy;
            prev_uc = 'L';
        } else if (uc == 'H') {
            float x = 0;
            if (!read_num(x)) break;
            float nx = rel ? (cx + x) : x;
            out.line(cx, cy, nx, cy);
            cx = nx;
            lcx = cx; lcy = cy;
            prev_uc = 'H';
        } else if (uc == 'V') {
            float y = 0;
            if (!read_num(y)) break;
            float ny = rel ? (cy + y) : y;
            out.line(cx, cy, cx, ny);
            cy = ny;
            lcx = cx; lcy = cy;
            prev_uc = 'V';
        } else if (uc == 'Q' || uc == 'T') {
            float ax1 = cx, ay1 = cy, x = 0, y = 0;
            if (uc == 'Q') {
                float x1 = 0, y1 = 0;
                if (!read_num(x1) || !read_num(y1) || !read_num(x) || !read_num(y)) break;
                ax1 = rel ? (cx + x1) : x1;
                ay1 = rel ? (cy + y1) : y1;
            } else {
                if (!read_num(x) || !read_num(y)) break;
                if (prev_uc == 'Q' || prev_uc == 'T') {
                    ax1 = 2.0f * cx - lcx;
                    ay1 = 2.0f * cy - lcy;
                }
            }
            float nx = rel ? (cx + x) : x, ny = rel ? (cy + y) : y;
            float px = cx, py = cy;
            for (int s = 1; s <= 6; ++s) {
                float t = static_cast<float>(s) / 6.0f;
                float u = 1.0f - t;
                float bx = u * u * cx + 2 * u * t * ax1 + t * t * nx;
                float by = u * u * cy + 2 * u * t * ay1 + t * t * ny;
                out.line(px, py, bx, by);
                px = bx; py = by;
            }
            lcx = ax1; lcy = ay1;
            cx = nx; cy = ny;
            prev_uc = uc;
        } else if (uc == 'C' || uc == 'S') {
            float ax1 = cx, ay1 = cy, x2 = 0, y2 = 0, x = 0, y = 0;
            if (uc == 'C') {
                float x1 = 0, y1 = 0;
                if (!read_num(x1) || !read_num(y1) || !read_num(x2) || !read_num(y2) || !read_num(x) || !read_num(y)) break;
                ax1 = rel ? (cx + x1) : x1;
                ay1 = rel ? (cy + y1) : y1;
            } else {
                if (!read_num(x2) || !read_num(y2) || !read_num(x) || !read_num(y)) break;
                if (prev_uc == 'C' || prev_uc == 'S') {
                    ax1 = 2.0f * cx - lcx;
                    ay1 = 2.0f * cy - lcy;
                }
            }
            float ax2 = rel ? (cx + x2) : x2, ay2 = rel ? (cy + y2) : y2;
            float nx = rel ? (cx + x) : x, ny = rel ? (cy + y) : y;
            float px = cx, py = cy;
            for (int s = 1; s <= 8; ++s) {
                float t = static_cast<float>(s) / 8.0f;
                float u = 1.0f - t;
                float bx = u*u*u*cx + 3*u*u*t*ax1 + 3*u*t*t*ax2 + t*t*t*nx;
                float by = u*u*u*cy + 3*u*u*t*ay1 + 3*u*t*t*ay2 + t*t*t*ny;
                out.line(px, py, bx, by);
                px = bx; py = by;
            }
            lcx = ax2; lcy = ay2;
            cx = nx; cy = ny;
            prev_uc = uc;
        } else if (uc == 'A') {
            float rx = 0, ry = 0, xrot_deg = 0, x = 0, y = 0;
            bool large_arc = false, sweep = false;
            if (!read_num(rx) || !read_num(ry) || !read_num(xrot_deg) ||
                !read_flag(large_arc) || !read_flag(sweep) ||
                !read_num(x) || !read_num(y)) break;
            float nx = rel ? (cx + x) : x;
            float ny = rel ? (cy + y) : y;
            rx = std::abs(rx); ry = std::abs(ry);
            if (rx < 1e-4f || ry < 1e-4f || (std::abs(nx - cx) < 1e-4f && std::abs(ny - cy) < 1e-4f)) {
                out.line(cx, cy, nx, ny);
            } else {
                constexpr float kPi = 3.14159265358979323846f;
                float phi = xrot_deg * (kPi / 180.0f);
                float cphi = std::cos(phi), sphi = std::sin(phi);
                float dx2 = (cx - nx) * 0.5f, dy2 = (cy - ny) * 0.5f;
                float x1p = cphi * dx2 + sphi * dy2;
                float y1p = -sphi * dx2 + cphi * dy2;
                float lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
                if (lam > 1.0f) {
                    float s = std::sqrt(lam);
                    rx *= s; ry *= s;
                }
                float num = std::max(0.0f, rx*rx*ry*ry - rx*rx*y1p*y1p - ry*ry*x1p*x1p);
                float den = rx*rx*y1p*y1p + ry*ry*x1p*x1p;
                float fac = (den > 1e-6f) ? std::sqrt(num / den) : 0.0f;
                if (large_arc == sweep) fac = -fac;
                float cxp = fac * (rx * y1p / ry);
                float cyp = fac * (-ry * x1p / rx);
                float acx = cphi * cxp - sphi * cyp + (cx + nx) * 0.5f;
                float acy = sphi * cxp + cphi * cyp + (cy + ny) * 0.5f;
                auto vec_ang = [](float ux, float uy, float vx, float vy) {
                    float dot = ux * vx + uy * vy;
                    float len = std::sqrt((ux*ux + uy*uy) * (vx*vx + vy*vy));
                    float c = std::clamp(len > 1e-6f ? (dot / len) : 1.0f, -1.0f, 1.0f);
                    float a = std::acos(c);
                    return (ux * vy - uy * vx < 0.0f) ? -a : a;
                };
                float t1 = vec_ang(1.0f, 0.0f, (x1p - cxp) / rx, (y1p - cyp) / ry);
                float dt = vec_ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry);
                if (!sweep && dt > 0.0f) dt -= 2.0f * kPi;
                if (sweep && dt < 0.0f) dt += 2.0f * kPi;
                float px = cx, py = cy;
                const int segs = 8;
                for (int s = 1; s <= segs; ++s) {
                    float ang = t1 + dt * (static_cast<float>(s) / static_cast<float>(segs));
                    float ex = rx * std::cos(ang), ey = ry * std::sin(ang);
                    float bx = cphi * ex - sphi * ey + acx;
                    float by = sphi * ex + cphi * ey + acy;
                    out.line(px, py, bx, by);
                    px = bx; py = by;
                }
            }
            cx = nx; cy = ny;
            lcx = cx; lcy = cy;
            prev_uc = 'A';
        } else {
            float dummy = 0;
            if (!read_num(dummy)) break;
        }
    }
}

inline std::string_view extract_xml_attr(std::string_view tag, std::string_view attr) {
    size_t pos = 0;
    while (pos < tag.size()) {
        size_t found = tag.find(attr, pos);
        if (found == std::string_view::npos) return {};
        size_t after = found + attr.size();
        if (found > 0 && !std::isspace(static_cast<unsigned char>(tag[found - 1]))) {
            pos = after;
            continue;
        }
        while (after < tag.size() && std::isspace(static_cast<unsigned char>(tag[after]))) ++after;
        if (after >= tag.size() || tag[after] != '=') { pos = after; continue; }
        ++after;
        while (after < tag.size() && std::isspace(static_cast<unsigned char>(tag[after]))) ++after;
        if (after >= tag.size()) return {};
        char q = tag[after];
        if (q != '"' && q != '\'') { pos = after; continue; }
        size_t end_q = tag.find(q, after + 1);
        if (end_q == std::string_view::npos) return {};
        return tag.substr(after + 1, end_q - after - 1);
    }
    return {};
}

inline float parse_attr_float(std::string_view tag, std::string_view attr, float def_val = 0.0f) {
    std::string_view v = extract_xml_attr(tag, attr);
    if (v.empty()) return def_val;
    char buf[32];
    size_t len = std::min(v.size(), sizeof(buf) - 1);
    for (size_t k = 0; k < len; ++k) buf[k] = v[k];
    buf[len] = '\0';
    return std::strtof(buf, nullptr);
}

} // namespace detail

inline VectorIcon& VectorIcon::path(std::string_view d) {
    detail::parse_svg_path_d(d, *this);
    return *this;
}

// Parse an <svg ...>...</svg> string (or raw <path d="..."/>) into a VectorIcon
inline VectorIcon parse_svg(std::string_view svg_xml) {
    VectorIcon icon;
    size_t pos = 0;
    while (pos < svg_xml.size()) {
        size_t lt = svg_xml.find('<', pos);
        if (lt == std::string_view::npos) break;
        size_t gt = svg_xml.find('>', lt + 1);
        if (gt == std::string_view::npos) break;
        std::string_view tag = svg_xml.substr(lt + 1, gt - lt - 1);
        pos = gt + 1;

        if (tag.rfind("svg", 0) == 0) {
            std::string_view vb = detail::extract_xml_attr(tag, "viewBox");
            if (!vb.empty()) {
                float vals[4]{0, 0, 24, 24};
                int cnt = 0;
                size_t p = 0;
                while (p < vb.size() && cnt < 4) {
                    while (p < vb.size() && std::isspace(static_cast<unsigned char>(vb[p]))) ++p;
                    size_t e = p;
                    while (e < vb.size() && !std::isspace(static_cast<unsigned char>(vb[e]))) ++e;
                    if (e > p) {
                        char b[24];
                        size_t l = std::min(e - p, sizeof(b) - 1);
                        for (size_t k = 0; k < l; ++k) b[k] = vb[p + k];
                        b[l] = '\0';
                        vals[cnt++] = std::strtof(b, nullptr);
                    }
                    p = e;
                }
                if (cnt == 4) {
                    icon.view_w = vals[2];
                    icon.view_h = vals[3];
                }
            }
            float sw = detail::parse_attr_float(tag, "stroke-width", -1.0f);
            if (sw > 0.0f) icon.stroke_w = sw;
        } else if (tag.rfind("path", 0) == 0) {
            std::string_view d = detail::extract_xml_attr(tag, "d");
            if (!d.empty()) icon.path(d);
        } else if (tag.rfind("line", 0) == 0) {
            icon.line(
                detail::parse_attr_float(tag, "x1"),
                detail::parse_attr_float(tag, "y1"),
                detail::parse_attr_float(tag, "x2"),
                detail::parse_attr_float(tag, "y2")
            );
        } else if (tag.rfind("circle", 0) == 0) {
            icon.circle(
                detail::parse_attr_float(tag, "cx"),
                detail::parse_attr_float(tag, "cy"),
                detail::parse_attr_float(tag, "r")
            );
        } else if (tag.rfind("rect", 0) == 0) {
            icon.rect(
                detail::parse_attr_float(tag, "x"),
                detail::parse_attr_float(tag, "y"),
                detail::parse_attr_float(tag, "width"),
                detail::parse_attr_float(tag, "height"),
                detail::parse_attr_float(tag, "rx")
            );
        }
    }
    return icon;
}

// Rasterize any VectorIcon into an anti-aliased RGBA8 buffer (white RGB, AA alpha)
inline std::vector<uint8_t> rasterize_vector_rgba(const VectorIcon& icon, int px_size) {
    std::vector<uint8_t> rgba(static_cast<size_t>(px_size * px_size * 4), 0);
    if (px_size <= 0) return rgba;

    const float sx = icon.view_w / static_cast<float>(px_size);
    const float sy = icon.view_h / static_cast<float>(px_size);
    const float half_sw = icon.stroke_w * 0.5f;
    const float aa = std::max(sx, sy) * 0.85f;

    for (int py = 0; py < px_size; ++py) {
        float y = (static_cast<float>(py) + 0.5f) * sy;
        for (int px = 0; px < px_size; ++px) {
            float x = (static_cast<float>(px) + 0.5f) * sx;
            float min_d = 1e6f;

            for (const auto& s : icon.segs) {
                float d = detail::sd_segment(x, y, s.x0, s.y0, s.x1, s.y1) - half_sw;
                min_d = std::min(min_d, d);
            }
            for (const auto& c : icon.circles) {
                float dist_c = std::sqrt((x - c.cx) * (x - c.cx) + (y - c.cy) * (y - c.cy)) - c.r;
                float d = c.fill ? dist_c : (std::abs(dist_c) - half_sw);
                min_d = std::min(min_d, d);
            }
            for (const auto& r : icon.rects) {
                float hw = r.w * 0.5f, hh = r.h * 0.5f;
                float qx = std::abs(x - (r.x + hw)) - hw + r.rx;
                float qy = std::abs(y - (r.y + hh)) - hh + r.rx;
                float dist_r = std::sqrt(std::max(qx, 0.0f) * std::max(qx, 0.0f) +
                                         std::max(qy, 0.0f) * std::max(qy, 0.0f)) +
                               std::min(std::max(qx, qy), 0.0f) - r.rx;
                float d = r.fill ? dist_r : (std::abs(dist_r) - half_sw);
                min_d = std::min(min_d, d);
            }

            float cov = std::clamp(0.5f - min_d / (2.0f * aa), 0.0f, 1.0f);
            size_t idx = static_cast<size_t>((py * px_size + px) * 4);
            rgba[idx + 0] = 255;
            rgba[idx + 1] = 255;
            rgba[idx + 2] = 255;
            rgba[idx + 3] = static_cast<uint8_t>(std::round(cov * 255.0f));
        }
    }
    return rgba;
}

// -----------------------------------------------------------------------------
// Built-in Lucide-Style 24x24 Vector Icon Library
// -----------------------------------------------------------------------------

namespace icons {
inline VectorIcon Menu() {
    return VectorIcon{}.line(4, 6, 20, 6).line(4, 12, 20, 12).line(4, 18, 20, 18);
}
inline VectorIcon Close() {
    return VectorIcon{}.line(18, 6, 6, 18).line(6, 6, 18, 18);
}
inline VectorIcon Search() {
    return VectorIcon{}.circle(11, 11, 8).line(21, 21, 16.65f, 16.65f);
}
inline VectorIcon Send() {
    return VectorIcon{}.path("M22 2L11 13M22 2L15 22L11 13L2 9L22 2Z");
}
inline VectorIcon Trash() {
    return VectorIcon{}.path("M3 6h18M8 6V4h8v2M6 6v14h12V6").line(10, 11, 10, 17).line(14, 11, 14, 17);
}
inline VectorIcon Check() {
    return VectorIcon{}.polyline({{20, 6}, {9, 17}, {4, 12}});
}
inline VectorIcon Plus() {
    return VectorIcon{}.line(12, 5, 12, 19).line(5, 12, 19, 12);
}
inline VectorIcon ChevronRight() {
    return VectorIcon{}.polyline({{9, 18}, {15, 12}, {9, 6}});
}
inline VectorIcon Sliders() {
    return VectorIcon{}
        .line(4, 21, 4, 14).line(4, 10, 4, 3).line(2, 14, 6, 14)
        .line(12, 21, 12, 12).line(12, 8, 12, 3).line(10, 8, 14, 8)
        .line(20, 21, 20, 16).line(20, 12, 20, 3).line(18, 16, 22, 16);
}
inline VectorIcon Settings() {
    VectorIcon v;
    v.circle(12, 12, 3).circle(12, 12, 6.5f);
    constexpr float kPi = 3.14159265f;
    for (int i = 0; i < 8; ++i) {
        float a = static_cast<float>(i) * (kPi * 0.25f);
        v.line(12.0f + std::cos(a) * 6.5f, 12.0f + std::sin(a) * 6.5f,
               12.0f + std::cos(a) * 9.5f, 12.0f + std::sin(a) * 9.5f);
    }
    return v;
}
inline VectorIcon MessageSquare() {
    return VectorIcon{}.path("M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z");
}
} // namespace icons

} // namespace cui::compose
