#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "wad.h"

struct RuntimeFont {
    bool is_sprite_font = false;
    int wad_font_id = -1;
    // For sprite fonts (font_add_sprite):
    int sprite_id = -1;
    int first_char = 32;
    bool proportional = true;
    int sep = 0;
};

class Renderer {
public:
    bool init(const WadFile& wad);
    void shutdown();

    void begin_frame(uint32_t clear_bgr, bool clear_enabled);
    void set_projection(float vx, float vy, float vw, float vh);
    void end_frame(bool draw_cursor, float cur_x, float cur_y, float screen_w, float screen_h);

    // Draw state
    uint32_t draw_color = 0x000000; // GML BGR default is c_black
    float draw_alpha = 1.0f;
    int draw_font = 0;
    int draw_halign = 0; // 0=left, 1=center, 2=right
    int draw_valign = 0; // 0=top, 1=middle, 2=bottom

    // Primitives & Sprites
    void draw_tpag(int tpag_id, float x, float y, float xscale, float yscale, float rot_deg,
                   uint32_t bgr, float alpha, float ox = 0.0f, float oy = 0.0f);
    void draw_tpag_part(int tpag_id, int sx, int sy, int sw, int sh, float x, float y,
                        float xscale, float yscale, uint32_t bgr, float alpha);
    void draw_sprite(int spr_id, int subimg, float x, float y, float xscale, float yscale,
                     float rot_deg, uint32_t bgr, float alpha);
    void draw_background(int bg_id, float x, float y, float xscale, float yscale,
                         float rot_deg, uint32_t bgr, float alpha);
    void draw_rect_color(float x1, float y1, float x2, float y2,
                         uint32_t c1, uint32_t c2, uint32_t c3, uint32_t c4,
                         bool outline, float alpha);
    void draw_line(float x1, float y1, float x2, float y2, uint32_t bgr, float alpha);

    // Text
    int add_sprite_font(int spr_id, int first_char, bool prop, int sep);
    float measure_text_width(const std::string& text) const;
    float measure_text_height(const std::string& text) const;
    void draw_text_full(float x, float y, const std::string& text,
                        float sep, float max_w, float xscale, float yscale, float angle_deg,
                        uint32_t c1, uint32_t c2, uint32_t c3, uint32_t c4, float alpha);

    int screen_width() const { return fb_w; }
    int screen_height() const { return fb_h; }

private:
    const WadFile* wad_ptr = nullptr;
    int fb_w = 1280;
    int fb_h = 720;

    struct TexInfo {
        uint32_t gl_id = 0;
        int w = 0, h = 0;
    };
    std::vector<TexInfo> textures;
    std::vector<RuntimeFont> fonts;

    struct Vertex {
        float x, y;
        float u, v;
        float r, g, b, a;
    };
    std::vector<Vertex> batch;
    uint32_t cur_tex = 0;
    uint32_t white_tex = 0;
    uint32_t vi_font_tex = 0;

    void flush();
    void set_tex(uint32_t tid);
    void push_quad(float x0, float y0, float u0, float v0, uint32_t c0, float a0,
                   float x1, float y1, float u1, float v1, uint32_t c1, float a1,
                   float x2, float y2, float u2, float v2, uint32_t c2, float a2,
                   float x3, float y3, float u3, float v3, uint32_t c3, float a3);
    void draw_line_text(float x, float y, const std::string& line,
                        float xscale, float yscale, float angle_deg,
                        uint32_t c1, uint32_t c2, float alpha);
};
