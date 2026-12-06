#pragma once

#include "cui.hpp"

#ifdef CUI_DESKTOP_GL
  #include <GL/gl.h>
  #include <GL/glext.h>
#else
  #include <GLES3/gl3.h>
#endif

#ifdef __ANDROID__
  #include <android/log.h>
  #define CUI_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "Cui", __VA_ARGS__)
#else
  #define CUI_LOGE(...) ((void)0)
#endif

#include <cstddef>
#include <vector>

namespace cui {

class GLES3Renderer {
public:
    bool init(bool smooth_font = false) {
        static const char* kVertSrc =
#ifdef CUI_DESKTOP_GL
            "#version 330 core\n"
#else
            "#version 300 es\n"
            "precision highp float;\n"
#endif
            "layout(location = 0) in vec4 a_rect;\n"
            "layout(location = 1) in vec4 a_clip;\n"
            "layout(location = 2) in vec4 a_uv;\n"
            "layout(location = 3) in vec4 a_color;\n"
            "layout(location = 4) in vec4 a_border_color;\n"
            "layout(location = 5) in vec4 a_params;\n" // radius, border_width, kind, pad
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
#ifdef CUI_DESKTOP_GL
            "#version 330 core\n"
#else
            "#version 300 es\n"
            "precision highp float;\n"
#endif
            "in vec2 v_local;\n"
            "in vec2 v_size;\n"
            "in vec2 v_screen;\n"
            "in vec4 v_clip;\n"
            "in vec2 v_uv;\n"
            "in vec4 v_color;\n"
            "in vec4 v_border_color;\n"
            "in vec3 v_params;\n" // radius, border_width, kind
            "uniform sampler2D u_font;\n"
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
            char log[512];
            glGetProgramInfoLog(program_, sizeof(log), nullptr, log);
            CUI_LOGE("Program link error: %s", log);
            glDeleteProgram(program_);
            program_ = 0;
            return false;
        }

        u_viewport_ = glGetUniformLocation(program_, "u_viewport");
        u_font_ = glGetUniformLocation(program_, "u_font");

        // Create 128x64 R8 font atlas
        uint8_t atlas[128 * 64];
        generate_font_atlas_r8(atlas);
        glGenTextures(1, &font_tex_);
        glBindTexture(GL_TEXTURE_2D, font_tex_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 128, 64, 0, GL_RED, GL_UNSIGNED_BYTE, atlas);
        GLint filter = smooth_font ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        // VAO + Instance VBO
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);

        const GLsizei stride = static_cast<GLsizei>(sizeof(DrawInstance));
        // 0: rect
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(DrawInstance, rect)));
        glVertexAttribDivisor(0, 1);
        // 1: clip
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(DrawInstance, clip)));
        glVertexAttribDivisor(1, 1);
        // 2: uv (normalized uint16)
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(DrawInstance, uv)));
        glVertexAttribDivisor(2, 1);
        // 3: color (normalized uint8)
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(DrawInstance, color)));
        glVertexAttribDivisor(3, 1);
        // 4: border_color (normalized uint8)
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(DrawInstance, border_color)));
        glVertexAttribDivisor(4, 1);
        // 5: params (radius, border_width, kind, _pad)
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(DrawInstance, radius)));
        glVertexAttribDivisor(5, 1);

        glBindVertexArray(0);
        return true;
    }

    void shutdown() {
        if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
        if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
        if (font_tex_) { glDeleteTextures(1, &font_tex_); font_tex_ = 0; }
        if (program_) { glDeleteProgram(program_); program_ = 0; }
        capacity_ = 0;
    }

    void render(const DrawList& list, int physical_w, int physical_h) {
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
        glBindTexture(GL_TEXTURE_2D, font_tex_);
        glUniform1i(u_font_, 0);

        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);

        const size_t count = instances.size();
        if (count > capacity_) {
            capacity_ = std::max(count, capacity_ ? capacity_ * 2 : size_t{1024});
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity_ * sizeof(DrawInstance)), nullptr, GL_STREAM_DRAW);
        }
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(count * sizeof(DrawInstance)), instances.data());

        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(count));
        glBindVertexArray(0);
    }

private:
    static GLuint compile_shader(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            CUI_LOGE("Shader compile error (%u): %s", type, log);
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint font_tex_ = 0;
    GLint u_viewport_ = -1;
    GLint u_font_ = -1;
    size_t capacity_ = 0;
};

} // namespace cui
