#pragma once

#include "render_backend.hpp"
#include <cui/cui.hpp>

#if CUI_BACKEND_GLES && defined(__ANDROID__)
#include <GLES3/gl3.h>
#include <algorithm>
#include <cstddef>
#include <vector>

namespace cui::compose {

class ComposeRenderer {
public:
    bool init() {
        static const char* kVertSrc =
            "#version 300 es\n"
            "precision highp float;\n"
            "layout(location = 0) in vec4 a_rect;\n"
            "layout(location = 1) in vec4 a_clip;\n"
            "layout(location = 2) in vec4 a_uv;\n"
            "layout(location = 3) in vec4 a_color;\n"
            "layout(location = 4) in vec4 a_border_color;\n"
            "layout(location = 5) in vec4 a_params;\n"
            "uniform vec2 u_viewport;\n"
            "out vec2 v_local;\n"
            "out vec2 v_size;\n"
            "out vec2 v_screen;\n"
            "out vec4 v_clip;\n"
            "out vec2 v_uv;\n"
            "out vec4 v_color;\n"
            "out vec4 v_border_color;\n"
            "out vec3 v_params;\n"
            "void main() {\n"
            "    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
            "    vec2 pos = a_rect.xy + corner * a_rect.zw;\n"
            "    vec2 ndc = (pos / u_viewport) * 2.0 - 1.0;\n"
            "    ndc.y = -ndc.y;\n"
            "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
            "    v_local = corner * a_rect.zw;\n"
            "    v_size = a_rect.zw;\n"
            "    v_screen = pos;\n"
            "    v_clip = a_clip;\n"
            "    v_uv = mix(a_uv.xy, a_uv.zw, corner);\n"
            "    v_color = a_color;\n"
            "    v_border_color = a_border_color;\n"
            "    v_params = a_params.xyz;\n"
            "}\n";

        static const char* kFragSrc =
            "#version 300 es\n"
            "precision highp float;\n"
            "in vec2 v_local;\n"
            "in vec2 v_size;\n"
            "in vec2 v_screen;\n"
            "in vec4 v_clip;\n"
            "in vec2 v_uv;\n"
            "in vec4 v_color;\n"
            "in vec4 v_border_color;\n"
            "in vec3 v_params;\n"
            "uniform sampler2D u_font;\n"
            "uniform sampler2D u_tex;\n"
            "out vec4 frag_color;\n"
            "float sd_rounded_box(vec2 p, vec2 half_sz, float r) {\n"
            "    vec2 q = abs(p) - half_sz + vec2(r);\n"
            "    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;\n"
            "}\n"
            "void main() {\n"
            "    if (v_screen.x < v_clip.x || v_screen.y < v_clip.y ||\n"
            "        v_screen.x > v_clip.z || v_screen.y > v_clip.w) {\n"
            "        discard;\n"
            "    }\n"
            "    int kind = int(v_params.z + 0.5);\n"
            "    if (kind == 2) {\n"
            "        float cov = texture(u_font, v_uv).r;\n"
            "        if (cov <= 0.01) discard;\n"
            "        frag_color = vec4(v_color.rgb, v_color.a * cov);\n"
            "        return;\n"
            "    }\n"
            "    if (kind == 3) {\n"
            "        vec4 texel = texture(u_tex, v_uv) * v_color;\n"
            "        if (texel.a <= 0.005) discard;\n"
            "        if (v_params.x > 0.0) {\n"
            "            vec2 half_sz = v_size * 0.5;\n"
            "            float r = min(v_params.x, min(half_sz.x, half_sz.y));\n"
            "            float dist = sd_rounded_box(v_local - half_sz, half_sz, r);\n"
            "            float aa = 1.0 - smoothstep(-0.75, 0.75, dist);\n"
            "            texel.a *= aa;\n"
            "        }\n"
            "        frag_color = texel;\n"
            "        return;\n"
            "    }\n"
            "    vec2 half_sz = v_size * 0.5;\n"
            "    vec2 p = v_local - half_sz;\n"
            "    float r = (kind == 1) ? min(half_sz.x, half_sz.y) : min(v_params.x, min(half_sz.x, half_sz.y));\n"
            "    float dist = sd_rounded_box(p, half_sz, r);\n"
            "    float aa = 0.75;\n"
            "    float outer_alpha = 1.0 - smoothstep(-aa, aa, dist);\n"
            "    if (outer_alpha <= 0.001) discard;\n"
            "    float bw = v_params.y;\n"
            "    vec4 col = v_color;\n"
            "    if (bw > 0.0) {\n"
            "        float inner_mask = 1.0 - smoothstep(-aa, aa, dist + bw);\n"
            "        col = mix(v_border_color, v_color, inner_mask);\n"
            "    }\n"
            "    frag_color = vec4(col.rgb, col.a * outer_alpha);\n"
            "}\n";

        GLuint vs = compile_shader(GL_VERTEX_SHADER, kVertSrc);
        GLuint fs = compile_shader(GL_FRAGMENT_SHADER, kFragSrc);
        if (!vs || !fs) return false;

        program_ = glCreateProgram();
        glAttachShader(program_, vs);
        glAttachShader(program_, fs);
        glLinkProgram(program_);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint ok = 0;
        glGetProgramiv(program_, GL_LINK_STATUS, &ok);
        if (!ok) {
            glDeleteProgram(program_);
            program_ = 0;
            return false;
        }

        u_viewport_ = glGetUniformLocation(program_, "u_viewport");
        u_font_ = glGetUniformLocation(program_, "u_font");
        u_tex_ = glGetUniformLocation(program_, "u_tex");

        uint8_t atlas[128 * 64];
        cui::generate_font_atlas_r8(atlas);
        glGenTextures(1, &fallback_font_tex_);
        glBindTexture(GL_TEXTURE_2D, fallback_font_tex_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 128, 64, 0, GL_RED, GL_UNSIGNED_BYTE, atlas);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);

        const GLsizei stride = static_cast<GLsizei>(sizeof(cui::DrawInstance));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(cui::DrawInstance, rect)));
        glVertexAttribDivisor(0, 1);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(cui::DrawInstance, clip)));
        glVertexAttribDivisor(1, 1);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(cui::DrawInstance, uv)));
        glVertexAttribDivisor(2, 1);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(cui::DrawInstance, color)));
        glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(cui::DrawInstance, border_color)));
        glVertexAttribDivisor(4, 1);
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(cui::DrawInstance, radius)));
        glVertexAttribDivisor(5, 1);

        glBindVertexArray(0);
        return true;
    }

    void shutdown() {
        if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
        if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
        if (fallback_font_tex_) { glDeleteTextures(1, &fallback_font_tex_); fallback_font_tex_ = 0; }
        if (program_) { glDeleteProgram(program_); program_ = 0; }
        capacity_ = 0;
    }

    void render(const cui::DrawList& list, int physical_w, int physical_h,
                GLuint override_font_tex = 0,
                const std::vector<TextureBinding>& tex_bindings = {}) {
        const auto& instances = list.instances();
        if (instances.empty() || !program_) return;

        glViewport(0, 0, physical_w, physical_h);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glUseProgram(program_);
        glUniform2f(u_viewport_, static_cast<float>(physical_w), static_cast<float>(physical_h));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, override_font_tex ? override_font_tex : fallback_font_tex_);
        glUniform1i(u_font_, 0);
        glUniform1i(u_tex_, 1);

        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);

        const size_t total = instances.size();
        if (total > capacity_) {
            capacity_ = std::max(total, capacity_ ? capacity_ * 2 : size_t{1024});
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity_ * sizeof(cui::DrawInstance)), nullptr, GL_STREAM_DRAW);
        }

        auto flush_span = [&](size_t start, size_t count) {
            if (count == 0) return;
            glBufferSubData(GL_ARRAY_BUFFER, 0,
                            static_cast<GLsizeiptr>(count * sizeof(cui::DrawInstance)),
                            instances.data() + start);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(count));
        };

        if (tex_bindings.empty()) {
            flush_span(0, total);
        } else {
            size_t cursor = 0;
            for (const auto& tb : tex_bindings) {
                if (tb.instance_index >= total) continue;
                if (tb.instance_index > cursor) {
                    flush_span(cursor, tb.instance_index - cursor);
                }
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, tb.tex_id);
                flush_span(tb.instance_index, 1);
                cursor = tb.instance_index + 1;
            }
            if (cursor < total) {
                flush_span(cursor, total - cursor);
            }
        }
        glBindVertexArray(0);
    }

    uint32_t upload_texture(const void* pixels, int w, int h, bool rgba) {
        if (!pixels || w <= 0 || h <= 0) return 0;
        GLuint tid = 0;
        glGenTextures(1, &tid);
        glBindTexture(GL_TEXTURE_2D, tid);
        glPixelStorei(GL_UNPACK_ALIGNMENT, rgba ? 4 : 1);
        glTexImage2D(GL_TEXTURE_2D, 0, rgba ? GL_RGBA8 : GL_R8, w, h, 0,
                     rgba ? GL_RGBA : GL_RED, GL_UNSIGNED_BYTE, pixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return tid;
    }

    bool update_texture(uint32_t tex_id, const void* pixels, int w, int h, bool rgba) {
        if (!tex_id || !pixels || w <= 0 || h <= 0) return false;
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex_id));
        glPixelStorei(GL_UNPACK_ALIGNMENT, rgba ? 4 : 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h,
                        rgba ? GL_RGBA : GL_RED, GL_UNSIGNED_BYTE, pixels);
        return true;
    }

    void destroy_texture(uint32_t tex_id) {
        if (tex_id) {
            GLuint tid = tex_id;
            glDeleteTextures(1, &tid);
        }
    }

private:
    static GLuint compile_shader(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint fallback_font_tex_ = 0;
    GLint u_viewport_ = -1;
    GLint u_font_ = -1;
    GLint u_tex_ = -1;
    size_t capacity_ = 0;
};

} // namespace cui::compose

#endif // CUI_BACKEND_GLES && __ANDROID__
