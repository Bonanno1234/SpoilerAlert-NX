#include "renderer.h"
#include "vi_font_data.h"
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <algorithm>

static bool has_non_ascii(const std::string& s) {
    for (unsigned char c : s) if (c >= 0x80) return true;
    return false;
}

static uint32_t next_utf8_cp(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && i < s.size()) {
        uint32_t cp = ((uint32_t)(c & 0x1F) << 6) | ((unsigned char)s[i++] & 0x3F);
        return cp;
    }
    if ((c & 0xF0) == 0xE0 && i + 1 < s.size()) {
        uint32_t cp = ((uint32_t)(c & 0x0F) << 12) | (((unsigned char)s[i] & 0x3F) << 6) | ((unsigned char)s[i + 1] & 0x3F);
        i += 2;
        return cp;
    }
    if ((c & 0xF8) == 0xF0 && i + 2 < s.size()) {
        uint32_t cp = ((uint32_t)(c & 0x07) << 18) | (((unsigned char)s[i] & 0x3F) << 12) |
                      (((unsigned char)s[i + 1] & 0x3F) << 6) | ((unsigned char)s[i + 2] & 0x3F);
        i += 3;
        return cp;
    }
    return '?';
}

static const ViGlyph* find_vi_glyph(uint32_t cp) {
    int lo = 0, hi = VI_GLYPH_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        if (VI_GLYPHS[mid].cp == cp) return &VI_GLYPHS[mid];
        if (VI_GLYPHS[mid].cp < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return nullptr;
}

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"

#ifdef __SWITCH__
#include <switch.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>

static EGLDisplay g_display = EGL_NO_DISPLAY;
static EGLContext g_context = EGL_NO_CONTEXT;
static EGLSurface g_surface = EGL_NO_SURFACE;
static GLuint g_prog = 0;
static GLuint g_vbo = 0;
static GLint g_loc_proj = -1;
static GLint g_loc_tex = -1;
static GLint g_attr_pos = 0;
static GLint g_attr_uv  = 1;
static GLint g_attr_col = 2;

static void dbg_log(const char* fmt, ...) {
    FILE* f = std::fopen("sdmc:/switch/spoiler_alert/debug.log", "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(f, fmt, ap);
    va_end(ap);
    std::fclose(f);
}

static const char* VS_SRC =
    "attribute vec2 aPos;\n"
    "attribute vec2 aUV;\n"
    "attribute vec4 aCol;\n"
    "uniform mat4 uProj;\n"
    "varying vec2 vUV;\n"
    "varying vec4 vCol;\n"
    "void main() {\n"
    "    vUV = aUV;\n"
    "    vCol = aCol;\n"
    "    gl_Position = uProj * vec4(aPos, 0.0, 1.0);\n"
    "}\n";

static const char* FS_SRC =
    "precision mediump float;\n"
    "uniform sampler2D uTex;\n"
    "varying vec2 vUV;\n"
    "varying vec4 vCol;\n"
    "void main() {\n"
    "    gl_FragColor = texture2D(uTex, vUV) * vCol;\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = {};
        glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
        dbg_log("Shader compile fail (%d): %s\n", (int)type, log);
    }
    return s;
}
#endif

static inline void bgr_to_rgb(uint32_t bgr, float& r, float& g, float& b) {
    r = (float)(bgr & 0xFF) / 255.0f;
    g = (float)((bgr >> 8) & 0xFF) / 255.0f;
    b = (float)((bgr >> 16) & 0xFF) / 255.0f;
}

bool Renderer::init(const WadFile& wad) {
    wad_ptr = &wad;
    fonts.clear();
    for (size_t i = 0; i < wad.fonts.size(); i++) {
        RuntimeFont rf;
        rf.is_sprite_font = false;
        rf.wad_font_id = (int)i;
        fonts.push_back(rf);
    }

#ifdef __SWITCH__
    NWindow* win = nwindowGetDefault();
    nwindowSetDimensions(win, 1280, 720);
    fb_w = 1280; fb_h = 720;

    g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!g_display || !eglInitialize(g_display, nullptr, nullptr)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);

    const EGLint attr[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE
    };
    EGLConfig cfg;
    EGLint num_cfg = 0;
    eglChooseConfig(g_display, attr, &cfg, 1, &num_cfg);
    if (num_cfg == 0) return false;

    g_surface = eglCreateWindowSurface(g_display, cfg, win, nullptr);
    const EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    g_context = eglCreateContext(g_display, cfg, EGL_NO_CONTEXT, ctx_attr);
    if (!g_surface || !g_context) return false;
    eglMakeCurrent(g_display, g_surface, g_surface, g_context);
    eglSwapInterval(g_display, 1);

    // Reset debug log for this run
    if (FILE* f = std::fopen("sdmc:/switch/spoiler_alert/debug.log", "w")) {
        std::fprintf(f, "SpoilerAlert-NX boot (GL: %s)\n", (const char*)glGetString(GL_VERSION));
        std::fclose(f);
    }

    GLuint vs = compile_shader(GL_VERTEX_SHADER, VS_SRC);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, FS_SRC);
    g_prog = glCreateProgram();
    glAttachShader(g_prog, vs);
    glAttachShader(g_prog, fs);
    glBindAttribLocation(g_prog, g_attr_pos, "aPos");
    glBindAttribLocation(g_prog, g_attr_uv,  "aUV");
    glBindAttribLocation(g_prog, g_attr_col, "aCol");
    glLinkProgram(g_prog);
    GLint link_ok = 0;
    glGetProgramiv(g_prog, GL_LINK_STATUS, &link_ok);
    if (!link_ok) {
        char log[512] = {};
        glGetProgramInfoLog(g_prog, sizeof(log) - 1, nullptr, log);
        dbg_log("Program link fail: %s\n", log);
    }
    glDeleteShader(vs);
    glDeleteShader(fs);

    g_loc_proj = glGetUniformLocation(g_prog, "uProj");
    g_loc_tex  = glGetUniformLocation(g_prog, "uTex");

    glGenBuffers(1, &g_vbo);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    // 1x1 white texture for solid rectangles & lines
    uint32_t white_px = 0xFFFFFFFF;
    glGenTextures(1, &white_tex);
    glBindTexture(GL_TEXTURE_2D, white_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &white_px);

    // Upload pre-baked UTF-8 Vietnamese font atlas (512x512 RGBA white + alpha)
    {
        std::vector<uint8_t> rgba((size_t)VI_FONT_ATLAS_W * VI_FONT_ATLAS_H * 4, 255);
        for (size_t i = 0; i < (size_t)VI_FONT_ATLAS_W * VI_FONT_ATLAS_H; i++) {
            rgba[i * 4 + 3] = VI_FONT_ATLAS[i];
        }
        glGenTextures(1, &vi_font_tex);
        glBindTexture(GL_TEXTURE_2D, vi_font_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, VI_FONT_ATLAS_W, VI_FONT_ATLAS_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    }

    // Upload all 28 PNG texture pages from data.win
    int loaded_tex = 0;
    textures.resize(wad.textures.size());
    for (size_t i = 0; i < wad.textures.size(); i++) {
        const auto& wt = wad.textures[i];
        int w = 0, h = 0, comp = 0;
        unsigned char* px = stbi_load_from_memory(
            wad.raw.data() + wt.png_offset, (int)wt.png_size, &w, &h, &comp, 4);
        if (px) {
            GLuint tid = 0;
            glGenTextures(1, &tid);
            glBindTexture(GL_TEXTURE_2D, tid);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            stbi_image_free(px);
            textures[i] = {tid, w, h};
            loaded_tex++;
        }
    }
    dbg_log("GLES2 init ok: prog=%u link=%d vbo=%u tex=%d/%zu\n", g_prog, link_ok, g_vbo, loaded_tex, wad.textures.size());
#else
    textures.resize(wad.textures.size());
    for (size_t i = 0; i < wad.textures.size(); i++) {
        const auto& wt = wad.textures[i];
        int w = 0, h = 0, comp = 0;
        if (stbi_info_from_memory(wad.raw.data() + wt.png_offset, (int)wt.png_size, &w, &h, &comp)) {
            textures[i] = {(uint32_t)(i + 1), w, h};
        }
    }
#endif
    return true;
}

void Renderer::shutdown() {
#ifdef __SWITCH__
    for (auto& t : textures) {
        if (t.gl_id) glDeleteTextures(1, &t.gl_id);
    }
    if (white_tex) glDeleteTextures(1, &white_tex);
    if (vi_font_tex) glDeleteTextures(1, &vi_font_tex);
    vi_font_tex = 0;
    if (g_vbo) glDeleteBuffers(1, &g_vbo);
    if (g_prog) glDeleteProgram(g_prog);
    if (g_display != EGL_NO_DISPLAY) {
        eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g_context != EGL_NO_CONTEXT) eglDestroyContext(g_display, g_context);
        if (g_surface != EGL_NO_SURFACE) eglDestroySurface(g_display, g_surface);
        eglTerminate(g_display);
    }
    g_display = EGL_NO_DISPLAY; g_context = EGL_NO_CONTEXT; g_surface = EGL_NO_SURFACE;
    g_vbo = 0; g_prog = 0;
#endif
    textures.clear();
}

void Renderer::begin_frame(uint32_t clear_bgr, bool clear_enabled) {
    batch.clear();
    cur_tex = 0;
#ifdef __SWITCH__
    glViewport(0, 0, fb_w, fb_h);
    if (clear_enabled) {
        float r, g, b;
        bgr_to_rgb(clear_bgr, r, g, b);
        glClearColor(r, g, b, 1.0f);
    } else {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    }
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(g_prog);
    glUniform1i(g_loc_tex, 0);
#else
    (void)clear_bgr; (void)clear_enabled;
#endif
}

void Renderer::set_projection(float vx, float vy, float vw, float vh) {
    flush();
#ifdef __SWITCH__
    if (vw <= 0.0f) vw = 1024.0f;
    if (vh <= 0.0f) vh = 768.0f;
    float l = vx, r = vx + vw, t = vy, b = vy + vh;
    float mat[16] = {
        2.0f / (r - l), 0.0f, 0.0f, 0.0f,
        0.0f, 2.0f / (t - b), 0.0f, 0.0f,
        0.0f, 0.0f, -1.0f, 0.0f,
        -(r + l) / (r - l), -(t + b) / (t - b), 0.0f, 1.0f
    };
    glUniformMatrix4fv(g_loc_proj, 1, GL_FALSE, mat);
#else
    (void)vx; (void)vy; (void)vw; (void)vh;
#endif
}

void Renderer::end_frame(bool draw_cursor, float cur_x, float cur_y, float screen_w, float screen_h) {
    flush();
    if (draw_cursor) {
        set_projection(0, 0, screen_w, screen_h);
        // Clean high-contrast crosshair/pointer for Docked TV mode
        draw_rect_color(cur_x - 2, cur_y - 12, cur_x + 2, cur_y + 12, 0x000000, 0x000000, 0x000000, 0x000000, false, 0.9f);
        draw_rect_color(cur_x - 12, cur_y - 2, cur_x + 12, cur_y + 2, 0x000000, 0x000000, 0x000000, 0x000000, false, 0.9f);
        draw_rect_color(cur_x - 1, cur_y - 10, cur_x + 1, cur_y + 10, 0x00FFFF, 0x00FFFF, 0x00FFFF, 0x00FFFF, false, 1.0f);
        draw_rect_color(cur_x - 10, cur_y - 1, cur_x + 10, cur_y + 1, 0x00FFFF, 0x00FFFF, 0x00FFFF, 0x00FFFF, false, 1.0f);
        flush();
    }
#ifdef __SWITCH__
    eglSwapBuffers(g_display, g_surface);
#endif
}

void Renderer::set_tex(uint32_t tid) {
    if (cur_tex != tid) {
        flush();
        cur_tex = tid;
    }
}

void Renderer::flush() {
    if (batch.empty()) return;
#ifdef __SWITCH__
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, cur_tex ? cur_tex : white_tex);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(batch.size() * sizeof(Vertex)), batch.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(g_attr_pos);
    glEnableVertexAttribArray(g_attr_uv);
    glEnableVertexAttribArray(g_attr_col);
    glVertexAttribPointer(g_attr_pos, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (const void*)0);
    glVertexAttribPointer(g_attr_uv,  2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (const void*)(2 * sizeof(float)));
    glVertexAttribPointer(g_attr_col, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (const void*)(4 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)batch.size());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
#endif
    batch.clear();
}

void Renderer::push_quad(float x0, float y0, float u0, float v0, uint32_t c0, float a0,
                         float x1, float y1, float u1, float v1, uint32_t c1, float a1,
                         float x2, float y2, float u2, float v2, uint32_t c2, float a2,
                         float x3, float y3, float u3, float v3, uint32_t c3, float a3) {
    float r0, g0, b0, r1, g1, b1, r2, g2, b2, r3, g3, b3;
    bgr_to_rgb(c0, r0, g0, b0);
    bgr_to_rgb(c1, r1, g1, b1);
    bgr_to_rgb(c2, r2, g2, b2);
    bgr_to_rgb(c3, r3, g3, b3);
    Vertex vtx0{x0, y0, u0, v0, r0, g0, b0, a0};
    Vertex vtx1{x1, y1, u1, v1, r1, g1, b1, a1};
    Vertex vtx2{x2, y2, u2, v2, r2, g2, b2, a2};
    Vertex vtx3{x3, y3, u3, v3, r3, g3, b3, a3};
    batch.push_back(vtx0); batch.push_back(vtx1); batch.push_back(vtx2);
    batch.push_back(vtx0); batch.push_back(vtx2); batch.push_back(vtx3);
    if (batch.size() >= 6000) flush();
}

void Renderer::draw_tpag(int tpag_id, float x, float y, float xscale, float yscale, float rot_deg,
                         uint32_t bgr, float alpha, float ox, float oy) {
    if (!wad_ptr || tpag_id < 0 || tpag_id >= (int)wad_ptr->tpags.size()) return;
    const WadTpag& tp = wad_ptr->tpags[tpag_id];
    if (tp.sheet_id >= textures.size() || textures[tp.sheet_id].w == 0) return;
    const TexInfo& tx = textures[tp.sheet_id];
    set_tex(tx.gl_id);

    float u0 = (float)tp.src_x / (float)tx.w;
    float v0 = (float)tp.src_y / (float)tx.h;
    float u1 = (float)(tp.src_x + tp.src_w) / (float)tx.w;
    float v1 = (float)(tp.src_y + tp.src_h) / (float)tx.h;

    float lx0 = ((float)tp.tgt_x - ox) * xscale;
    float ly0 = ((float)tp.tgt_y - oy) * yscale;
    float lx1 = ((float)(tp.tgt_x + tp.tgt_w) - ox) * xscale;
    float ly1 = ((float)(tp.tgt_y + tp.tgt_h) - oy) * yscale;

    float x0, y0, x1, y1, x2, y2, x3, y3;
    if (std::fabs(rot_deg) < 0.001f) {
        x0 = x + lx0; y0 = y + ly0;
        x1 = x + lx1; y1 = y + ly0;
        x2 = x + lx1; y2 = y + ly1;
        x3 = x + lx0; y3 = y + ly1;
    } else {
        float rad = -rot_deg * 3.14159265358979f / 180.0f; // GML rotation is CCW
        float c = std::cos(rad), s = std::sin(rad);
        x0 = x + lx0 * c - ly0 * s; y0 = y + lx0 * s + ly0 * c;
        x1 = x + lx1 * c - ly0 * s; y1 = y + lx1 * s + ly0 * c;
        x2 = x + lx1 * c - ly1 * s; y2 = y + lx1 * s + ly1 * c;
        x3 = x + lx0 * c - ly1 * s; y3 = y + lx0 * s + ly1 * c;
    }
    push_quad(x0, y0, u0, v0, bgr, alpha,
              x1, y1, u1, v0, bgr, alpha,
              x2, y2, u1, v1, bgr, alpha,
              x3, y3, u0, v1, bgr, alpha);
}

void Renderer::draw_tpag_part(int tpag_id, int sx, int sy, int sw, int sh, float x, float y,
                              float xscale, float yscale, uint32_t bgr, float alpha) {
    if (!wad_ptr || tpag_id < 0 || tpag_id >= (int)wad_ptr->tpags.size()) return;
    const WadTpag& tp = wad_ptr->tpags[tpag_id];
    if (tp.sheet_id >= textures.size() || textures[tp.sheet_id].w == 0) return;
    const TexInfo& tx = textures[tp.sheet_id];
    set_tex(tx.gl_id);

    float u0 = (float)(tp.src_x + sx) / (float)tx.w;
    float v0 = (float)(tp.src_y + sy) / (float)tx.h;
    float u1 = (float)(tp.src_x + sx + sw) / (float)tx.w;
    float v1 = (float)(tp.src_y + sy + sh) / (float)tx.h;

    float x1 = x + sw * xscale;
    float y1 = y + sh * yscale;
    push_quad(x,  y,  u0, v0, bgr, alpha,
              x1, y,  u1, v0, bgr, alpha,
              x1, y1, u1, v1, bgr, alpha,
              x,  y1, u0, v1, bgr, alpha);
}

void Renderer::draw_sprite(int spr_id, int subimg, float x, float y, float xscale, float yscale,
                           float rot_deg, uint32_t bgr, float alpha) {
    if (!wad_ptr || spr_id < 0 || spr_id >= (int)wad_ptr->sprites.size()) return;

    // Nintendo Switch button prompt & Help screen sprite overrides
    if (spr_id == 410 || spr_id == 411) {
        // sprScreenHelpKeyboard / sprScreenHelpTouch (464x321, origin 232,160)
        int saved_font = draw_font, saved_h = draw_halign, saved_v = draw_valign;
        float sx = std::fabs(xscale) > 0.001f ? std::fabs(xscale) : 1.0f;
        float sy = std::fabs(yscale) > 0.001f ? std::fabs(yscale) : 1.0f;
        float hw = 232.0f * sx, hh = 160.5f * sy;
        float x1 = x - hw, y1 = y - hh, x2 = x + hw, y2 = y + hh;

        // Comic parchment panel + dark brown border + warm gold inner frame
        draw_rect_color(x1 - 3 * sx, y1 - 3 * sy, x2 + 3 * sx, y2 + 3 * sy,
                        0x142258, 0x142258, 0x142258, 0x142258, false, alpha);
        draw_rect_color(x1, y1, x2, y2,
                        0xD8F2FF, 0xD8F2FF, 0xC6E8FF, 0xC6E8FF, false, alpha);
        draw_rect_color(x1 + 5 * sx, y1 + 5 * sy, x2 - 5 * sx, y2 - 5 * sy,
                        0x3098E8, 0x3098E8, 0x3098E8, 0x3098E8, true, alpha);

        bool vi = wad_ptr->vi_mode;
        const char* title_txt = vi ? "ĐIỀU KHIỂN SWITCH" : "SWITCH CONTROLS";
        draw_font = 0; // fntDefault (full ASCII / UTF-8 VI)
        draw_halign = 1; draw_valign = 0;
        draw_text_full(x + 1.5f * sx, y1 + 13.5f * sy, title_txt, -1, -1, 1.08f * sx, 1.08f * sy, 0,
                       0x141414, 0x141414, 0x141414, 0x141414, alpha * 0.7f);
        draw_text_full(x, y1 + 12.0f * sy, title_txt, -1, -1, 1.08f * sx, 1.08f * sy, 0,
                       0x1830D8, 0x1830D8, 0x1020A8, 0x1020A8, alpha);

        // Divider line
        draw_rect_color(x1 + 20 * sx, y1 + 42 * sy, x2 - 20 * sx, y1 + 44 * sy,
                        0x3098E8, 0x3098E8, 0x3098E8, 0x3098E8, false, alpha * 0.85f);

        struct CtrlRow { const char* btn; const char* desc_en; const char* desc_vi; uint32_t pill_bgr; };
        static const CtrlRow rows[] = {
            {"B",             "JUMP / SELECT",          "NHẢY / CHỌN",              0x2626C8},
            {"A / Y / X",     "SELECT / CONFIRM",       "CHỌN / XÁC NHẬN",          0x363636},
            {"ZR",            "SHOOT / POWERUP / NEXT", "BẮN / KỸ NĂNG / QUA MÀN",  0x2A2A2A},
            {"R  /  -",       "RETRY LEVEL",            "CHƠI LẠI MÀN",             0x2A2A2A},
            {"ZL",            "LEVEL MENU",             "MENU CHỌN MÀN",            0x2A2A2A},
            {"+",             "PAUSE MENU",             "TẠM DỪNG",                 0x2A2A2A},
            {"STICK / D-PAD", "MOVE CURSOR",            "DI CHUYỂN CON TRỎ",        0x4A3A28},
            {"TOUCH",         "TAP ICONS (HANDHELD)",   "CHẠM CẢM ỨNG (HANDHELD)",  0x4A3A28},
            {"+  &  -",       "EXIT TO HBMENU",         "THOÁT RA HBMENU",          0x222266},
        };

        float row_y = y1 + 52.0f * sy;
        float row_step = 27.5f * sy;
        float pill_x1 = x1 + 18.0f * sx;
        float pill_x2 = x1 + 168.0f * sx;
        float desc_x  = x1 + 180.0f * sx;
        for (const auto& r : rows) {
            // Pill background + border
            draw_rect_color(pill_x1, row_y, pill_x2, row_y + 22.0f * sy,
                            r.pill_bgr, r.pill_bgr, r.pill_bgr, r.pill_bgr, false, alpha);
            draw_rect_color(pill_x1, row_y, pill_x2, row_y + 22.0f * sy,
                            0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, true, alpha * 0.65f);

            draw_halign = 1; draw_valign = 1;
            draw_text_full((pill_x1 + pill_x2) * 0.5f, row_y + 11.0f * sy, r.btn, -1, -1, 0.72f * sx, 0.72f * sy, 0,
                           0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, alpha);

            draw_halign = 0; draw_valign = 1;
            draw_text_full(desc_x, row_y + 11.0f * sy, vi ? r.desc_vi : r.desc_en, -1, -1, 0.72f * sx, 0.72f * sy, 0,
                           0x1A1A1A, 0x1A1A1A, 0x1A1A1A, 0x1A1A1A, alpha);
            row_y += row_step;
        }

        draw_font = saved_font; draw_halign = saved_h; draw_valign = saved_v;
        return;
    }

    // In-game Tutorial Tip Banners (sprTipTextFireball*, Hammer*, Roll*, Jump*)
    if (spr_id >= 517 && spr_id <= 528) {
        bool vi = wad_ptr->vi_mode;
        const char* btn_label = "ZR";
        const char* action_text = vi ? "NHẤN  ZR  ĐỂ BẮN CẦU LỬA" : "PRESS  ZR  TO SHOOT FIREBALL";
        uint32_t pill_bgr = 0x2A2A2A;
        if (spr_id >= 517 && spr_id <= 519) {
            btn_label = "ZR"; action_text = vi ? "NHẤN  ZR  ĐỂ BẮN CẦU LỬA" : "PRESS  ZR  TO SHOOT FIREBALL";
        } else if (spr_id >= 520 && spr_id <= 522) {
            btn_label = "ZR"; action_text = vi ? "NHẤN  ZR  ĐỂ NÉM BÚA" : "PRESS  ZR  TO THROW HAMMER";
        } else if (spr_id >= 523 && spr_id <= 525) {
            btn_label = "ZR"; action_text = vi ? "GIỮ  ZR  ĐỂ LĂN" : "HOLD  ZR  TO ROLL";
        } else if (spr_id >= 526 && spr_id <= 528) {
            btn_label = "B";  action_text = vi ? "NHẤN  B  ĐỂ NHẢY" : "PRESS  B  TO JUMP";
            pill_bgr = 0x2626C8;
        }

        int saved_font = draw_font, saved_h = draw_halign, saved_v = draw_valign;
        float sx = std::fabs(xscale) > 0.001f ? std::fabs(xscale) : 1.0f;
        float sy = std::fabs(yscale) > 0.001f ? std::fabs(yscale) : 1.0f;
        draw_font = 0;
        float txt_w = measure_text_width(action_text) * 0.92f * sx;
        float badge_w = 46.0f * sx;
        float pad_x = 18.0f * sx;
        float total_w = badge_w + 12.0f * sx + txt_w + pad_x * 2.0f;
        float total_h = 48.0f * sy;
        float x1 = x - total_w * 0.5f, y1 = y - total_h * 0.5f;
        float x2 = x + total_w * 0.5f, y2 = y + total_h * 0.5f;

        // Dark translucent comic banner with warm yellow outline
        draw_rect_color(x1, y1, x2, y2, 0x161616, 0x161616, 0x0C0C0C, 0x0C0C0C, false, alpha * 0.88f);
        draw_rect_color(x1, y1, x2, y2, 0x40D8FF, 0x40D8FF, 0x40D8FF, 0x40D8FF, true, alpha);

        // Button badge pill on the left
        float bx1 = x1 + pad_x, by1 = y1 + 8.0f * sy;
        float bx2 = bx1 + badge_w, by2 = y2 - 8.0f * sy;
        draw_rect_color(bx1, by1, bx2, by2, pill_bgr, pill_bgr, pill_bgr, pill_bgr, false, alpha);
        draw_rect_color(bx1, by1, bx2, by2, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, true, alpha);

        draw_halign = 1; draw_valign = 1;
        draw_text_full((bx1 + bx2) * 0.5f, y, btn_label, -1, -1, 0.92f * sx, 0.92f * sy, 0,
                       0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, alpha);

        draw_halign = 0; draw_valign = 1;
        draw_text_full(bx2 + 12.0f * sx, y, action_text, -1, -1, 0.92f * sx, 0.92f * sy, 0,
                       0xFFFFFF, 0xFFFFFF, 0x80F0FF, 0x80F0FF, alpha);

        draw_font = saved_font; draw_halign = saved_h; draw_valign = saved_v;
        return;
    }

    // Small dialog continue button icon (sprSmallZ / sprSmallTrigger1: 50x46, origin 0,0) -> Switch B badge
    if (spr_id == 533 || spr_id == 534) {
        int saved_font = draw_font, saved_h = draw_halign, saved_v = draw_valign;
        float sx = std::fabs(xscale) > 0.001f ? std::fabs(xscale) : 1.0f;
        float sy = std::fabs(yscale) > 0.001f ? std::fabs(yscale) : 1.0f;
        float x1 = x + 5.0f * sx, y1 = y + 4.0f * sy;
        float x2 = x + 45.0f * sx, y2 = y + 42.0f * sy;
        draw_rect_color(x1, y1, x2, y2, 0x2626C8, 0x2626C8, 0x181898, 0x181898, false, alpha * 0.96f);
        draw_rect_color(x1, y1, x2, y2, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, true, alpha);
        draw_font = 0; draw_halign = 1; draw_valign = 1;
        draw_text_full((x1 + x2) * 0.5f, (y1 + y2) * 0.5f, "B", -1, -1, 1.05f * sx, 1.05f * sy, 0,
                       0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, alpha);
        draw_font = saved_font; draw_halign = saved_h; draw_valign = saved_v;
        return;
    }

    const WadSprite& sp = wad_ptr->sprites[spr_id];
    if (sp.tpag_indices.empty()) return;
    int idx = subimg % (int)sp.tpag_indices.size();
    if (idx < 0) idx += (int)sp.tpag_indices.size();
    draw_tpag(sp.tpag_indices[idx], x, y, xscale, yscale, rot_deg, bgr, alpha,
              (float)sp.origin_x, (float)sp.origin_y);
}

void Renderer::draw_background(int bg_id, float x, float y, float xscale, float yscale,
                               float rot_deg, uint32_t bgr, float alpha) {
    if (!wad_ptr || bg_id < 0 || bg_id >= (int)wad_ptr->backgrounds.size()) return;
    draw_tpag(wad_ptr->backgrounds[bg_id].tpag_index, x, y, xscale, yscale, rot_deg, bgr, alpha, 0.0f, 0.0f);
}

void Renderer::draw_rect_color(float x1, float y1, float x2, float y2,
                               uint32_t c1, uint32_t c2, uint32_t c3, uint32_t c4,
                               bool outline, float alpha) {
    set_tex(white_tex);
    if (!outline) {
        push_quad(x1, y1, 0, 0, c1, alpha,
                  x2, y1, 1, 0, c2, alpha,
                  x2, y2, 1, 1, c3, alpha,
                  x1, y2, 0, 1, c4, alpha);
    } else {
        draw_line(x1, y1, x2, y1, c1, alpha);
        draw_line(x2, y1, x2, y2, c2, alpha);
        draw_line(x2, y2, x1, y2, c3, alpha);
        draw_line(x1, y2, x1, y1, c4, alpha);
    }
}

void Renderer::draw_line(float x1, float y1, float x2, float y2, uint32_t bgr, float alpha) {
    set_tex(white_tex);
    float dx = x2 - x1, dy = y2 - y1;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float nx = -dy / len * 0.75f;
    float ny =  dx / len * 0.75f;
    push_quad(x1 + nx, y1 + ny, 0, 0, bgr, alpha,
              x2 + nx, y2 + ny, 1, 0, bgr, alpha,
              x2 - nx, y2 - ny, 1, 1, bgr, alpha,
              x1 - nx, y1 - ny, 0, 1, bgr, alpha);
}

int Renderer::add_sprite_font(int spr_id, int first_char, bool prop, int sep) {
    RuntimeFont rf;
    rf.is_sprite_font = true;
    rf.sprite_id = spr_id;
    rf.first_char = first_char;
    rf.proportional = prop;
    rf.sep = sep;
    fonts.push_back(rf);
    return (int)fonts.size() - 1;
}

static std::vector<std::string> split_gml_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::string cur;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '#' && (i == 0 || text[i - 1] != '\\')) {
            lines.push_back(cur);
            cur.clear();
        } else if (text[i] == '\n') {
            lines.push_back(cur);
            cur.clear();
        } else if (text[i] != '\r') {
            cur.push_back(text[i]);
        }
    }
    lines.push_back(cur);
    return lines;
}

float Renderer::measure_text_width(const std::string& text) const {
    if (!wad_ptr || draw_font < 0 || draw_font >= (int)fonts.size()) return (float)text.size() * 10.0f;
    const RuntimeFont& rf = fonts[draw_font];
    auto lines = split_gml_lines(text);
    float max_w = 0.0f;
    for (const auto& ln : lines) {
        float w = 0.0f;
        if (rf.is_sprite_font) {
            if (rf.sprite_id >= 0 && rf.sprite_id < (int)wad_ptr->sprites.size()) {
                w = (float)ln.size() * (float)(wad_ptr->sprites[rf.sprite_id].width + rf.sep);
            }
        } else if (rf.wad_font_id >= 0 && rf.wad_font_id < (int)wad_ptr->fonts.size()) {
            const WadFont& fn = wad_ptr->fonts[rf.wad_font_id];
            if (vi_font_tex && (wad_ptr->vi_mode || has_non_ascii(ln))) {
                float vscale = (float)fn.em_size / 26.5f;
                size_t pos = 0;
                while (pos < ln.size()) {
                    uint32_t cp = next_utf8_cp(ln, pos);
                    const ViGlyph* g = find_vi_glyph(cp);
                    w += (g ? (float)g->adv : 10.0f) * vscale;
                }
            } else {
                for (unsigned char c : ln) {
                    auto it = fn.glyphs.find(c);
                    if (it != fn.glyphs.end()) w += it->second.shift * fn.scale_x;
                    else w += fn.em_size * 0.5f;
                }
            }
        }
        if (w > max_w) max_w = w;
    }
    return max_w;
}

float Renderer::measure_text_height(const std::string& text) const {
    if (!wad_ptr || draw_font < 0 || draw_font >= (int)fonts.size()) return 16.0f;
    const RuntimeFont& rf = fonts[draw_font];
    auto lines = split_gml_lines(text);
    float lh = 18.0f;
    if (rf.is_sprite_font && rf.sprite_id >= 0 && rf.sprite_id < (int)wad_ptr->sprites.size()) {
        lh = (float)wad_ptr->sprites[rf.sprite_id].height;
    } else if (rf.wad_font_id >= 0 && rf.wad_font_id < (int)wad_ptr->fonts.size()) {
        const WadFont& fn = wad_ptr->fonts[rf.wad_font_id];
        lh = (float)fn.em_size * (wad_ptr->vi_mode ? 1.12f : 1.25f);
    }
    return lh * (float)lines.size();
}

void Renderer::draw_line_text(float x, float y, const std::string& line,
                              float xscale, float yscale, float angle_deg,
                              uint32_t c1, uint32_t c2, float alpha) {
    if (!wad_ptr || draw_font < 0 || draw_font >= (int)fonts.size()) return;
    const RuntimeFont& rf = fonts[draw_font];
    float rad = -angle_deg * 3.14159265358979f / 180.0f;
    float ca = std::cos(rad), sa = std::sin(rad);

    float pen_x = 0.0f;
    if (rf.is_sprite_font) {
        if (rf.sprite_id < 0 || rf.sprite_id >= (int)wad_ptr->sprites.size()) return;
        const WadSprite& sp = wad_ptr->sprites[rf.sprite_id];
        for (unsigned char c : line) {
            int idx = (int)c - rf.first_char;
            if (idx >= 0 && idx < (int)sp.tpag_indices.size()) {
                float gx = x + pen_x * ca;
                float gy = y + pen_x * sa;
                draw_tpag(sp.tpag_indices[idx], gx, gy, xscale, yscale, angle_deg, c1, alpha, 0, 0);
            }
            pen_x += (float)(sp.width + rf.sep) * xscale;
        }
        return;
    }

    const WadFont& fn = wad_ptr->fonts[rf.wad_font_id];
    if (vi_font_tex && (wad_ptr->vi_mode || has_non_ascii(line))) {
        set_tex(vi_font_tex);
        float vscale = (float)fn.em_size / 26.5f;
        float sx = vscale * xscale;
        float sy = vscale * yscale;
        size_t pos = 0;
        while (pos < line.size()) {
            uint32_t cp = next_utf8_cp(line, pos);
            const ViGlyph* g = find_vi_glyph(cp);
            if (!g) { pen_x += 10.0f * sx; continue; }
            if (g->w > 0 && g->h > 0) {
                float u0 = (float)g->x / (float)VI_FONT_ATLAS_W;
                float v0 = (float)g->y / (float)VI_FONT_ATLAS_H;
                float u1 = (float)(g->x + g->w) / (float)VI_FONT_ATLAS_W;
                float v1 = (float)(g->y + g->h) / (float)VI_FONT_ATLAS_H;
                float lx0 = pen_x + (float)g->xoff * sx;
                float ly0 = (float)g->yoff * sy;
                float lx1 = lx0 + (float)g->w * sx;
                float ly1 = ly0 + (float)g->h * sy;
                float px0 = x + lx0 * ca - ly0 * sa, py0 = y + lx0 * sa + ly0 * ca;
                float px1 = x + lx1 * ca - ly0 * sa, py1 = y + lx1 * sa + ly0 * ca;
                float px2 = x + lx1 * ca - ly1 * sa, py2 = y + lx1 * sa + ly1 * ca;
                float px3 = x + lx0 * ca - ly1 * sa, py3 = y + lx0 * sa + ly1 * ca;
                push_quad(px0, py0, u0, v0, c1, alpha,
                          px1, py1, u1, v0, c1, alpha,
                          px2, py2, u1, v1, c2, alpha,
                          px3, py3, u0, v1, c2, alpha);
            }
            pen_x += (float)g->adv * sx;
        }
        return;
    }

    if (fn.tpag_index < 0 || fn.tpag_index >= (int)wad_ptr->tpags.size()) return;
    const WadTpag& tp = wad_ptr->tpags[fn.tpag_index];
    if (tp.sheet_id >= textures.size() || textures[tp.sheet_id].w == 0) return;
    const TexInfo& tx = textures[tp.sheet_id];
    set_tex(tx.gl_id);

    for (unsigned char c : line) {
        auto it = fn.glyphs.find(c);
        if (it == fn.glyphs.end()) {
            pen_x += fn.em_size * 0.5f * xscale;
            continue;
        }
        const WadFontGlyph& gl = it->second;
        if (gl.w > 0 && gl.h > 0) {
            float u0 = (float)(tp.src_x + gl.x) / (float)tx.w;
            float v0 = (float)(tp.src_y + gl.y) / (float)tx.h;
            float u1 = (float)(tp.src_x + gl.x + gl.w) / (float)tx.w;
            float v1 = (float)(tp.src_y + gl.y + gl.h) / (float)tx.h;

            float lx0 = pen_x + (float)gl.offset * xscale;
            float ly0 = 0.0f;
            float lx1 = lx0 + (float)gl.w * fn.scale_x * xscale;
            float ly1 = (float)gl.h * fn.scale_y * yscale;

            float px0 = x + lx0 * ca - ly0 * sa, py0 = y + lx0 * sa + ly0 * ca;
            float px1 = x + lx1 * ca - ly0 * sa, py1 = y + lx1 * sa + ly0 * ca;
            float px2 = x + lx1 * ca - ly1 * sa, py2 = y + lx1 * sa + ly1 * ca;
            float px3 = x + lx0 * ca - ly1 * sa, py3 = y + lx0 * sa + ly1 * ca;
            push_quad(px0, py0, u0, v0, c1, alpha,
                      px1, py1, u1, v0, c1, alpha,
                      px2, py2, u1, v1, c2, alpha,
                      px3, py3, u0, v1, c2, alpha);
        }
        pen_x += (float)gl.shift * fn.scale_x * xscale;
    }
}

void Renderer::draw_text_full(float x, float y, const std::string& text,
                              float sep, float max_w, float xscale, float yscale, float angle_deg,
                              uint32_t c1, uint32_t c2, uint32_t c3, uint32_t c4, float alpha) {
    (void)c2; (void)c4;
    auto raw_lines = split_gml_lines(text);
    std::vector<std::string> lines;
    if (max_w > 0.0f) {
        for (const auto& rl : raw_lines) {
            if (measure_text_width(rl) <= max_w) {
                lines.push_back(rl);
            } else {
                // Word wrap
                std::string cur, word;
                for (size_t i = 0; i <= rl.size(); i++) {
                    if (i == rl.size() || rl[i] == ' ') {
                        std::string cand = cur.empty() ? word : (cur + " " + word);
                        if (!cur.empty() && measure_text_width(cand) > max_w) {
                            lines.push_back(cur);
                            cur = word;
                        } else {
                            cur = cand;
                        }
                        word.clear();
                    } else {
                        word.push_back(rl[i]);
                    }
                }
                if (!cur.empty()) lines.push_back(cur);
            }
        }
    } else {
        lines = raw_lines;
    }

    float line_h = (sep >= 0.0f) ? sep : (measure_text_height("A"));
    float total_h = line_h * (float)lines.size() * yscale;

    float y_off = 0.0f;
    if (draw_valign == 1) y_off = -total_h * 0.5f;
    else if (draw_valign == 2) y_off = -total_h;

    float rad = -angle_deg * 3.14159265358979f / 180.0f;
    float ca = std::cos(rad), sa = std::sin(rad);

    for (size_t i = 0; i < lines.size(); i++) {
        float lw = measure_text_width(lines[i]) * xscale;
        float x_off = 0.0f;
        if (draw_halign == 1) x_off = -lw * 0.5f;
        else if (draw_halign == 2) x_off = -lw;

        float ly = y_off + (float)i * line_h * yscale;
        float rx = x + x_off * ca - ly * sa;
        float ry = y + x_off * sa + ly * ca;
        draw_line_text(rx, ry, lines[i], xscale, yscale, angle_deg, c1, c3, alpha);
    }
}
