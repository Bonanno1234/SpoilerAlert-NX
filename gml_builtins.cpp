#include "vm.h"
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cctype>

static double arg_r(const std::vector<GmlValue>& a, size_t i, double def = 0.0) {
    return i < a.size() ? a[i].as_real() : def;
}
static int32_t arg_i(const std::vector<GmlValue>& a, size_t i, int32_t def = 0) {
    return i < a.size() ? a[i].as_int() : def;
}
static std::string arg_s(const std::vector<GmlValue>& a, size_t i, const std::string& def = "") {
    return i < a.size() ? a[i].as_string() : def;
}
static uint32_t arg_col(const std::vector<GmlValue>& a, size_t i, uint32_t def = 0xFFFFFFu) {
    if (i >= a.size()) return def;
    int64_t v = (int64_t)std::llround(a[i].as_real());
    if (v < 0) return 0xFFFFFFu;
    return (uint32_t)(v & 0xFFFFFFu);
}

// Helper for GMS 1.x ds_list_write / ds_list_read / ds_map_read hex format
static std::string bytes_to_hex(const std::vector<uint8_t>& b) {
    static const char* H = "0123456789ABCDEF";
    std::string out;
    out.reserve(b.size() * 2);
    for (uint8_t c : b) {
        out.push_back(H[(c >> 4) & 0xF]);
        out.push_back(H[c & 0xF]);
    }
    return out;
}
static std::vector<uint8_t> hex_to_bytes(const std::string& hex) {
    std::vector<uint8_t> out;
    out.reserve(hex.size() / 2);
    auto hv = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return 0;
    };
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back((uint8_t)((hv(hex[i]) << 4) | hv(hex[i + 1])));
    }
    return out;
}

static void push_u32(std::vector<uint8_t>& b, uint32_t v) {
    uint8_t tmp[4]; std::memcpy(tmp, &v, 4); b.insert(b.end(), tmp, tmp + 4);
}
static void push_f64(std::vector<uint8_t>& b, double v) {
    uint8_t tmp[8]; std::memcpy(tmp, &v, 8); b.insert(b.end(), tmp, tmp + 8);
}

GmlValue Engine::call_builtin(const std::string& n, const std::vector<GmlValue>& a,
                              Instance* self, Instance* other) {
    (void)other;
    // === 1. INSTANCES & OBJECTS ===
    if (n == "instance_create") {
        Instance* ins = create_instance(arg_r(a, 0), arg_r(a, 1), arg_i(a, 2));
        return ins ? (double)ins->id : -4.0;
    }
    if (n == "instance_destroy") {
        if (a.empty()) destroy_instance(self);
        else {
            int32_t t = arg_i(a, 0);
            if (t >= 100000) destroy_instance(find_instance_by_id(t));
            else for (auto& i : instances) if (!i.destroyed && wad.is_object_or_descendant(i.object_index, t)) destroy_instance(&i);
        }
        return 0.0;
    }
    if (n == "instance_exists") {
        int32_t t = arg_i(a, 0);
        if (t >= 100000) return find_instance_by_id(t) != nullptr;
        for (const auto& i : instances)
            if (!i.destroyed && i.active && (t == -3 || wad.is_object_or_descendant(i.object_index, t))) return true;
        return false;
    }
    if (n == "instance_number") {
        int32_t t = arg_i(a, 0);
        int cnt = 0;
        for (const auto& i : instances)
            if (!i.destroyed && i.active && (t == -3 || wad.is_object_or_descendant(i.object_index, t))) cnt++;
        return (double)cnt;
    }
    if (n == "instance_find") {
        int32_t t = arg_i(a, 0), idx = arg_i(a, 1), cur = 0;
        for (const auto& i : instances) {
            if (!i.destroyed && i.active && (t == -3 || wad.is_object_or_descendant(i.object_index, t))) {
                if (cur++ == idx) return (double)i.id;
            }
        }
        return -4.0;
    }
    if (n == "instance_nearest") {
        double px = arg_r(a, 0), py = arg_r(a, 1);
        int32_t t = arg_i(a, 2);
        double best_d2 = 1e30;
        int32_t best_id = -4;
        for (const auto& i : instances) {
            if (!i.destroyed && i.active && (t == -3 || wad.is_object_or_descendant(i.object_index, t))) {
                double dx = i.x - px, dy = i.y - py;
                double d2 = dx * dx + dy * dy;
                if (d2 < best_d2) { best_d2 = d2; best_id = i.id; }
            }
        }
        return (double)best_id;
    }
    if (n == "instance_deactivate_all") {
        bool notme = arg_r(a, 0) >= 0.5;
        for (auto& i : instances) {
            if (notme && self && i.id == self->id) continue;
            i.active = false;
        }
        return 0.0;
    }
    if (n == "instance_activate_all") {
        for (auto& i : instances) i.active = true;
        return 0.0;
    }
    if (n == "object_exists") {
        int32_t o = arg_i(a, 0);
        return o >= 0 && o < (int32_t)wad.objects.size();
    }
    if (n == "object_get_name") {
        int32_t o = arg_i(a, 0);
        if (o >= 0 && o < (int32_t)wad.objects.size()) return GmlValue(wad.objects[o].name);
        return GmlValue("<undefined>");
    }
    if (n == "event_perform") {
        if (self) fire_event(self, arg_i(a, 0), arg_i(a, 1));
        return 0.0;
    }

    // === 2. COLLISION & MOVEMENT ===
    if (n == "place_meeting") {
        return self ? place_meeting(*self, arg_r(a, 0), arg_r(a, 1), arg_i(a, 2)) : false;
    }
    if (n == "position_meeting") {
        return position_meeting(arg_r(a, 0), arg_r(a, 1), arg_i(a, 2));
    }
    if (n == "collision_point") {
        double px = arg_r(a, 0), py = arg_r(a, 1);
        int32_t t = arg_i(a, 2);
        bool notme = arg_r(a, 4) >= 0.5;
        int32_t best_id = -4;
        bool best_has_mouse = false;
        int32_t best_depth = 2147483647;
        for (const auto& i : instances) {
            if (i.destroyed || !i.active) continue;
            if (notme && self && i.id == self->id) continue;
            if (t == -3 || wad.is_object_or_descendant(i.object_index, t)) {
                if (!point_in_instance(px, py, i)) continue;
                if (t != -3) return (double)i.id;
                // When querying `all` (e.g. objGamepad1 clicking under objCursor),
                // prefer clickable instances (having a Mouse Left-Press event) and topmost depth!
                bool has_mouse = false;
                int32_t o = i.object_index, g = 0;
                while (o >= 0 && o < (int32_t)wad.objects.size() && g++ < 32) {
                    for (const auto& ev : wad.objects[o].events[6]) {
                        if (ev.subtype == 4 || ev.subtype == 0 || ev.subtype == 7) { has_mouse = true; break; }
                    }
                    if (has_mouse) break;
                    o = wad.objects[o].parent_id;
                }
                if (best_id == -4 ||
                    (has_mouse && !best_has_mouse) ||
                    (has_mouse == best_has_mouse && i.depth < best_depth)) {
                    best_id = i.id;
                    best_has_mouse = has_mouse;
                    best_depth = i.depth;
                }
            }
        }
        return (double)best_id;
    }
    if (n == "move_contact_solid") {
        if (self) move_contact_solid(*self, arg_r(a, 0), arg_r(a, 1));
        return 0.0;
    }
    if (n == "move_outside_solid") {
        if (self) move_outside_solid(*self, arg_r(a, 0), arg_r(a, 1));
        return 0.0;
    }
    if (n == "move_outside_all") {
        if (self) move_outside_all(*self, arg_r(a, 0), arg_r(a, 1));
        return 0.0;
    }
    if (n == "move_snap") {
        if (self) {
            double hs = arg_r(a, 0), vs = arg_r(a, 1);
            if (hs > 0) self->x = std::round(self->x / hs) * hs;
            if (vs > 0) self->y = std::round(self->y / vs) * vs;
        }
        return 0.0;
    }
    if (n == "move_towards_point") {
        if (self) {
            double tx = arg_r(a, 0), ty = arg_r(a, 1), sp = arg_r(a, 2);
            double dx = tx - self->x, dy = ty - self->y;
            double rad = std::atan2(-dy, dx);
            self->direction = rad * 180.0 / 3.14159265358979323846;
            if (self->direction < 0) self->direction += 360.0;
            self->speed = sp;
            self->hspeed = std::cos(rad) * sp;
            self->vspeed = -std::sin(rad) * sp;
        }
        return 0.0;
    }

    // === 3. ROOMS, DISPLAY & WINDOW ===
    if (n == "room_goto") { next_room = arg_i(a, 0); return 0.0; }
    if (n == "room_restart") { restart_room_flag = true; return 0.0; }
    if (n == "room_exists") { int32_t r = arg_i(a, 0); return r >= 0 && r < (int32_t)wad.rooms.size(); }
    if (n == "room_set_view_enabled") {
        int32_t r = arg_i(a, 0); bool en = arg_r(a, 1) >= 0.5;
        room_overrides[r].view_enabled_set = true;
        room_overrides[r].view_enabled = en;
        if (r == current_room) view_enabled = en;
        return 0.0;
    }
    if (n == "room_set_view") {
        int32_t r = arg_i(a, 0), vi = arg_i(a, 1);
        if (vi >= 0 && vi < 8) {
            RuntimeView rv;
            rv.visible = arg_r(a, 2) >= 0.5;
            rv.xview = arg_r(a, 3); rv.yview = arg_r(a, 4);
            rv.wview = arg_r(a, 5); rv.hview = arg_r(a, 6);
            rv.xport = arg_i(a, 7); rv.yport = arg_i(a, 8);
            rv.wport = arg_i(a, 9); rv.hport = arg_i(a, 10);
            rv.hborder = arg_i(a, 11); rv.vborder = arg_i(a, 12);
            rv.hspeed = arg_i(a, 13); rv.vspeed = arg_i(a, 14);
            rv.object = arg_i(a, 15, -1);
            room_overrides[r].view_set[vi] = true;
            room_overrides[r].views[vi] = rv;
            if (r == current_room) views[vi] = rv;
        }
        return 0.0;
    }
    if (n == "display_get_width") return (double)renderer.screen_width();
    if (n == "display_get_height") return (double)renderer.screen_height();
    if (n == "display_set_gui_size") return 0.0;
    if (n == "window_get_width") return (double)renderer.screen_width();
    if (n == "window_get_height") return (double)renderer.screen_height();
    if (n == "window_get_fullscreen") return true;
    if (n == "window_set_fullscreen" || n == "window_set_caption" || n == "window_set_cursor") return 0.0;
    if (n == "game_end") { running = false; return 0.0; }

    // === 4. DRAWING ===
    if (n == "draw_self") {
        if (self && self->sprite_index >= 0) {
            renderer.draw_sprite(self->sprite_index, (int)self->image_index,
                (float)self->x, (float)self->y, (float)self->image_xscale, (float)self->image_yscale,
                (float)self->image_angle, self->image_blend, (float)self->image_alpha);
        }
        return 0.0;
    }
    if (n == "draw_sprite") {
        int sid = arg_i(a, 0);
        int sub = arg_i(a, 1);
        if (sub < 0 && self) sub = (int)self->image_index;
#ifdef __SWITCH__
        static bool logged_spr0 = false;
        if (sid == 0 && current_room == 7 && !logged_spr0) {
            logged_spr0 = true;
            if (FILE* f = std::fopen("sdmc:/switch/spoiler_alert/debug.log", "a")) {
                std::fprintf(f, "WARN draw_sprite(0) in rooMenuMain by obj=%d (%s) at (%.0f,%.0f)\n",
                    self ? self->object_index : -1,
                    (self && self->object_index >= 0 && self->object_index < (int)wad.objects.size()) ? wad.objects[self->object_index].name.c_str() : "?",
                    arg_r(a, 2), arg_r(a, 3));
                std::fclose(f);
            }
        }
#endif
        renderer.draw_sprite(sid, sub, (float)arg_r(a, 2), (float)arg_r(a, 3), 1, 1, 0, 0xFFFFFF, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_sprite_ext") {
        int sub = arg_i(a, 1);
        if (sub < 0 && self) sub = (int)self->image_index;
        renderer.draw_sprite(arg_i(a, 0), sub, (float)arg_r(a, 2), (float)arg_r(a, 3),
            (float)arg_r(a, 4, 1.0), (float)arg_r(a, 5, 1.0), (float)arg_r(a, 6, 0.0),
            arg_col(a, 7, 0xFFFFFFu), (float)arg_r(a, 8, 1.0));
        return 0.0;
    }
    if (n == "sprite_get_width") {
        int32_t s = arg_i(a, 0);
        return (s >= 0 && s < (int32_t)wad.sprites.size()) ? (double)wad.sprites[s].width : 0.0;
    }
    if (n == "draw_background") {
        renderer.draw_background(arg_i(a, 0), (float)arg_r(a, 1), (float)arg_r(a, 2), 1, 1, 0, 0xFFFFFF, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_background_ext") {
        renderer.draw_background(arg_i(a, 0), (float)arg_r(a, 1), (float)arg_r(a, 2),
            (float)arg_r(a, 3, 1.0), (float)arg_r(a, 4, 1.0), (float)arg_r(a, 5, 0.0),
            arg_col(a, 6, 0xFFFFFFu), (float)arg_r(a, 7, 1.0));
        return 0.0;
    }
    if (n == "draw_rectangle") {
        renderer.draw_rect_color((float)arg_r(a, 0), (float)arg_r(a, 1), (float)arg_r(a, 2), (float)arg_r(a, 3),
            renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_color,
            arg_r(a, 4) >= 0.5, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_rectangle_color") {
        renderer.draw_rect_color((float)arg_r(a, 0), (float)arg_r(a, 1), (float)arg_r(a, 2), (float)arg_r(a, 3),
            arg_col(a, 4), arg_col(a, 5), arg_col(a, 6), arg_col(a, 7),
            arg_r(a, 8) >= 0.5, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_line") {
        renderer.draw_line((float)arg_r(a, 0), (float)arg_r(a, 1), (float)arg_r(a, 2), (float)arg_r(a, 3),
            renderer.draw_color, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_set_alpha") { renderer.draw_alpha = (float)arg_r(a, 0); return 0.0; }
    if (n == "draw_set_color") { renderer.draw_color = arg_col(a, 0, 0x000000u); return 0.0; }
    if (n == "draw_set_font")  { renderer.draw_font = arg_i(a, 0); return 0.0; }
    if (n == "draw_set_halign") { renderer.draw_halign = arg_i(a, 0); return 0.0; }
    if (n == "draw_set_valign") { renderer.draw_valign = arg_i(a, 0); return 0.0; }
    if (n == "draw_texture_flush") return 0.0;
    if (n == "font_add_sprite") {
        return (double)renderer.add_sprite_font(arg_i(a, 0), arg_i(a, 1), arg_r(a, 2) >= 0.5, arg_i(a, 3));
    }
    if (n == "draw_text") {
        renderer.draw_text_full((float)arg_r(a, 0), (float)arg_r(a, 1), arg_s(a, 2), -1, -1, 1, 1, 0,
            renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_text_color") {
        renderer.draw_text_full((float)arg_r(a, 0), (float)arg_r(a, 1), arg_s(a, 2), -1, -1, 1, 1, 0,
            arg_col(a, 3), arg_col(a, 4), arg_col(a, 5), arg_col(a, 6), (float)arg_r(a, 7, 1.0));
        return 0.0;
    }
    if (n == "draw_text_ext") {
        renderer.draw_text_full((float)arg_r(a, 0), (float)arg_r(a, 1), arg_s(a, 2), (float)arg_r(a, 3, -1), (float)arg_r(a, 4, -1),
            1, 1, 0, renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_text_ext_color") {
        renderer.draw_text_full((float)arg_r(a, 0), (float)arg_r(a, 1), arg_s(a, 2), (float)arg_r(a, 3, -1), (float)arg_r(a, 4, -1),
            1, 1, 0, arg_col(a, 5), arg_col(a, 6), arg_col(a, 7), arg_col(a, 8), (float)arg_r(a, 9, 1.0));
        return 0.0;
    }
    if (n == "draw_text_transformed") {
        renderer.draw_text_full((float)arg_r(a, 0), (float)arg_r(a, 1), arg_s(a, 2), -1, -1,
            (float)arg_r(a, 3, 1.0), (float)arg_r(a, 4, 1.0), (float)arg_r(a, 5, 0.0),
            renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "draw_text_transformed_color") {
        renderer.draw_text_full((float)arg_r(a, 0), (float)arg_r(a, 1), arg_s(a, 2), -1, -1,
            (float)arg_r(a, 3, 1.0), (float)arg_r(a, 4, 1.0), (float)arg_r(a, 5, 0.0),
            arg_col(a, 6), arg_col(a, 7), arg_col(a, 8), arg_col(a, 9), (float)arg_r(a, 10, 1.0));
        return 0.0;
    }
    if (n == "draw_text_ext_transformed") {
        renderer.draw_text_full((float)arg_r(a, 0), (float)arg_r(a, 1), arg_s(a, 2), (float)arg_r(a, 3, -1), (float)arg_r(a, 4, -1),
            (float)arg_r(a, 5, 1.0), (float)arg_r(a, 6, 1.0), (float)arg_r(a, 7, 0.0),
            renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_color, renderer.draw_alpha);
        return 0.0;
    }
    if (n == "make_color_rgb") {
        uint32_t r = (uint32_t)std::clamp(arg_i(a, 0), 0, 255);
        uint32_t g = (uint32_t)std::clamp(arg_i(a, 1), 0, 255);
        uint32_t b = (uint32_t)std::clamp(arg_i(a, 2), 0, 255);
        return (double)(r | (g << 8) | (b << 16));
    }

    // === 5. AUDIO (NEW + LEGACY) ===
    if (n == "audio_play_sound") return (double)audio.play_sound(arg_i(a, 0), arg_r(a, 2) >= 0.5);
    if (n == "audio_play_music") { audio.play_music(arg_i(a, 0), arg_r(a, 1) >= 0.5); return 0.0; }
    if (n == "audio_stop_sound" || n == "sound_stop") { audio.stop_sound(arg_i(a, 0)); return 0.0; }
    if (n == "audio_stop_music") { audio.stop_music(); return 0.0; }
    if (n == "audio_stop_all" || n == "sound_stop_all") { audio.stop_all(); return 0.0; }
    if (n == "audio_is_playing" || n == "sound_isplaying") return audio.is_playing(arg_i(a, 0));
    if (n == "audio_music_is_playing") return audio.is_music_playing();
    if (n == "audio_master_gain") { audio.set_master_gain((float)arg_r(a, 0, 1.0)); return 0.0; }
    if (n == "sound_loop") { audio.play_sound(arg_i(a, 0), true); return 0.0; }

    // === 6. INPUT (KEYBOARD, MOUSE, GAMEPAD, VIRTUAL KEYS) ===
    if (n == "keyboard_check") return input.key_down(arg_i(a, 0));
    if (n == "keyboard_check_pressed") return input.key_pressed(arg_i(a, 0));
    if (n == "keyboard_key_press") { input.sim_key_press(arg_i(a, 0)); return 0.0; }
    if (n == "keyboard_key_release") { input.sim_key_release(arg_i(a, 0)); return 0.0; }
    if (n == "mouse_check_button") return input.mouse_down(arg_i(a, 0));
    if (n == "mouse_check_button_pressed") return input.mouse_pressed(arg_i(a, 0));
    if (n == "mouse_check_button_released") return input.mouse_released(arg_i(a, 0));
    if (n == "device_mouse_check_button") return input.mouse_down(arg_i(a, 1));
    if (n == "mouse_clear") { input.mouse_clear(arg_i(a, 0)); return 0.0; }
    if (n == "window_mouse_get_x") return (double)input.mouse_win_x;
    if (n == "window_mouse_get_y") return (double)input.mouse_win_y;
    if (n == "window_mouse_set") { input.set_mouse_window((float)arg_r(a, 0), (float)arg_r(a, 1)); return 0.0; }
    if (n == "gamepad_is_connected") return input.gp_connected(arg_i(a, 0));
    if (n == "gamepad_button_check") return input.gp_down(arg_i(a, 0), arg_i(a, 1));
    if (n == "gamepad_button_check_pressed") return input.gp_pressed(arg_i(a, 0), arg_i(a, 1));
    if (n == "gamepad_button_check_released") return input.gp_released(arg_i(a, 0), arg_i(a, 1));
    if (n == "gamepad_axis_value") return (double)input.gp_axis(arg_i(a, 0), arg_i(a, 1));
    if (n == "io_clear") { input.io_clear(); return 0.0; }
    if (n == "virtual_key_add") {
        VirtualKey vk{next_vkey_id++, (float)arg_r(a, 0), (float)arg_r(a, 1), (float)arg_r(a, 2), (float)arg_r(a, 3), arg_i(a, 4)};
        vkeys.push_back(vk);
        return (double)vk.id;
    }
    if (n == "virtual_key_delete") {
        int id = arg_i(a, 0);
        vkeys.erase(std::remove_if(vkeys.begin(), vkeys.end(), [id](const VirtualKey& v){ return v.id == id; }), vkeys.end());
        return 0.0;
    }
    if (n == "get_string") return GmlValue(input.prompt_string(arg_s(a, 0), arg_s(a, 1)));
    if (n == "show_message") return 0.0;

    // === 7. FILES, INI & GMFileSystem (13 FS_* FUNCTIONS) ===
    if (n == "ini_open") { vfs.gm_ini.open(vfs.normalize_save_path(arg_s(a, 0))); return 0.0; }
    if (n == "ini_close") { vfs.gm_ini.close(); return GmlValue(""); }
    if (n == "ini_read_real") return vfs.gm_ini.read_real(arg_s(a, 0), arg_s(a, 1), arg_r(a, 2));
    if (n == "ini_read_string") return GmlValue(vfs.gm_ini.read_string(arg_s(a, 0), arg_s(a, 1), arg_s(a, 2)));
    if (n == "ini_write_real") { vfs.gm_ini.write_real(arg_s(a, 0), arg_s(a, 1), arg_r(a, 2)); return 0.0; }
    if (n == "ini_write_string") { vfs.gm_ini.write_string(arg_s(a, 0), arg_s(a, 1), arg_s(a, 2)); return 0.0; }

    if (n == "FS_ini_open") { vfs.fs_ini.open(vfs.normalize_save_path(arg_s(a, 0))); return 0.0; }
    if (n == "FS_ini_close") { vfs.fs_ini.close(); return 0.0; }
    if (n == "FS_ini_read_real") return vfs.fs_ini.read_real(arg_s(a, 0), arg_s(a, 1), arg_r(a, 2));
    if (n == "FS_ini_read_string") return GmlValue(vfs.fs_ini.read_string(arg_s(a, 0), arg_s(a, 1), arg_s(a, 2)));
    if (n == "FS_ini_write_real") { vfs.fs_ini.write_real(arg_s(a, 0), arg_s(a, 1), arg_r(a, 2)); return 0.0; }
    if (n == "FS_ini_write_string") { vfs.fs_ini.write_string(arg_s(a, 0), arg_s(a, 1), arg_s(a, 2)); return 0.0; }

    if (n == "file_exists" || n == "FS_file_exists") return vfs.file_exists(arg_s(a, 0));
    if (n == "file_delete" || n == "FS_file_delete") return vfs.file_delete(arg_s(a, 0));
    if (n == "FS_file_rename") return vfs.file_rename(arg_s(a, 0), arg_s(a, 1));
    if (n == "FS_file_attributes") return (double)vfs.file_attributes(arg_s(a, 0));
    if (n == "FS_file_find_first") return GmlValue(vfs.find_first(arg_s(a, 0), arg_i(a, 1)));
    if (n == "FS_file_find_next") return GmlValue(vfs.find_next());
    if (n == "FS_file_find_close") { vfs.find_close(); return 0.0; }
    if (n == "directory_exists") return vfs.dir_exists(arg_s(a, 0));
    if (n == "directory_create") return vfs.dir_create(arg_s(a, 0));

    // === 8. DATA STRUCTURES (DS_LIST, DS_MAP, DS_QUEUE, JSON) ===
    if (n == "ds_exists") {
        int32_t id = arg_i(a, 0), tp = arg_i(a, 1);
        if (tp == 1) return ds_maps.count(id) > 0;
        if (tp == 2) return ds_lists.count(id) > 0;
        if (tp == 4) return ds_queues.count(id) > 0;
        return ds_maps.count(id) > 0 || ds_lists.count(id) > 0 || ds_queues.count(id) > 0;
    }
    if (n == "ds_list_create") { int32_t id = next_ds_id++; ds_lists[id] = {}; return (double)id; }
    if (n == "ds_list_destroy") { ds_lists.erase(arg_i(a, 0)); return 0.0; }
    if (n == "ds_list_clear") { ds_lists[arg_i(a, 0)].clear(); return 0.0; }
    if (n == "ds_list_add") {
        auto& lst = ds_lists[arg_i(a, 0)];
        for (size_t i = 1; i < a.size(); i++) lst.push_back(a[i]);
        return 0.0;
    }
    if (n == "ds_list_size") {
        auto it = ds_lists.find(arg_i(a, 0));
        return it != ds_lists.end() ? (double)it->second.size() : 0.0;
    }
    if (n == "ds_list_find_value") {
        auto it = ds_lists.find(arg_i(a, 0));
        int32_t pos = arg_i(a, 1);
        if (it != ds_lists.end() && pos >= 0 && pos < (int32_t)it->second.size()) return it->second[pos];
        return 0.0;
    }
    if (n == "ds_list_write") {
        auto it = ds_lists.find(arg_i(a, 0));
        if (it == ds_lists.end()) return GmlValue("");
        std::vector<uint8_t> b;
        push_u32(b, 0x0000012F); // GMS1 list header
        push_u32(b, (uint32_t)it->second.size());
        for (const auto& v : it->second) {
            if (v.type == GmlValue::STRING) {
                push_u32(b, 1);
                push_u32(b, (uint32_t)v.str.size());
                b.insert(b.end(), v.str.begin(), v.str.end());
            } else {
                push_u32(b, 0);
                push_f64(b, v.num);
            }
        }
        return GmlValue(bytes_to_hex(b));
    }
    if (n == "ds_list_read") {
        auto& lst = ds_lists[arg_i(a, 0)];
        lst.clear();
        auto b = hex_to_bytes(arg_s(a, 1));
        if (b.size() < 8) return 0.0;
        uint32_t cnt = 0; std::memcpy(&cnt, b.data() + 4, 4);
        size_t p = 8;
        for (uint32_t i = 0; i < cnt && p + 4 <= b.size(); i++) {
            uint32_t tp = 0; std::memcpy(&tp, b.data() + p, 4); p += 4;
            if (tp == 1 && p + 4 <= b.size()) {
                uint32_t sl = 0; std::memcpy(&sl, b.data() + p, 4); p += 4;
                if (p + sl <= b.size()) {
                    lst.push_back(GmlValue(std::string(reinterpret_cast<const char*>(b.data() + p), sl)));
                    p += sl;
                }
            } else if (tp == 0 && p + 8 <= b.size()) {
                double d = 0; std::memcpy(&d, b.data() + p, 8); p += 8;
                lst.push_back(GmlValue(d));
            }
        }
        return 0.0;
    }
    if (n == "ds_map_create") { int32_t id = next_ds_id++; ds_maps[id] = {}; return (double)id; }
    if (n == "ds_map_destroy") { ds_maps.erase(arg_i(a, 0)); return 0.0; }
    if (n == "ds_map_add") { ds_maps[arg_i(a, 0)][arg_s(a, 1)] = (a.size() > 2 ? a[2] : GmlValue(0.0)); return true; }
    if (n == "ds_map_exists") {
        auto it = ds_maps.find(arg_i(a, 0));
        return it != ds_maps.end() && it->second.count(arg_s(a, 1)) > 0;
    }
    if (n == "ds_map_find_value") {
        auto it = ds_maps.find(arg_i(a, 0));
        if (it != ds_maps.end()) {
            auto kit = it->second.find(arg_s(a, 1));
            if (kit != it->second.end()) return kit->second;
        }
        return 0.0;
    }
    if (n == "ds_map_read") {
        auto& mp = ds_maps[arg_i(a, 0)];
        mp.clear();
        auto b = hex_to_bytes(arg_s(a, 1));
        if (b.size() < 8) return 0.0;
        uint32_t cnt = 0; std::memcpy(&cnt, b.data() + 4, 4);
        size_t p = 8;
        auto rd_val = [&]() -> GmlValue {
            if (p + 4 > b.size()) return 0.0;
            uint32_t tp = 0; std::memcpy(&tp, b.data() + p, 4); p += 4;
            if (tp == 1 && p + 4 <= b.size()) {
                uint32_t sl = 0; std::memcpy(&sl, b.data() + p, 4); p += 4;
                if (p + sl <= b.size()) {
                    std::string s(reinterpret_cast<const char*>(b.data() + p), sl);
                    p += sl;
                    return GmlValue(s);
                }
            } else if (tp == 0 && p + 8 <= b.size()) {
                double d = 0; std::memcpy(&d, b.data() + p, 8); p += 8;
                return GmlValue(d);
            }
            return 0.0;
        };
        for (uint32_t i = 0; i < cnt && p < b.size(); i++) {
            GmlValue k = rd_val();
            GmlValue v = rd_val();
            mp[k.as_string()] = v;
        }
        return 0.0;
    }
    if (n == "ds_queue_create") { int32_t id = next_ds_id++; ds_queues[id] = {}; return (double)id; }
    if (n == "ds_queue_destroy") { ds_queues.erase(arg_i(a, 0)); return 0.0; }
    if (n == "ds_queue_empty") {
        auto it = ds_queues.find(arg_i(a, 0));
        return it == ds_queues.end() || it->second.empty();
    }
    if (n == "ds_queue_enqueue") {
        auto& q = ds_queues[arg_i(a, 0)];
        for (size_t i = 1; i < a.size(); i++) q.push_back(a[i]);
        return 0.0;
    }
    if (n == "ds_queue_dequeue") {
        auto it = ds_queues.find(arg_i(a, 0));
        if (it != ds_queues.end() && !it->second.empty()) {
            GmlValue v = it->second.front();
            it->second.pop_front();
            return v;
        }
        return 0.0;
    }
    if (n == "json_decode") {
        int32_t id = next_ds_id++;
        ds_maps[id] = {};
        return (double)id;
    }

    // === 9. STRINGS, FILENAMES, MATH & DATES ===
    if (n == "string") return GmlValue(arg_s(a, 0));
    if (n == "real") {
        if (a.empty()) return 0.0;
        if (a[0].type == GmlValue::REAL) return a[0].num;
        return std::strtod(a[0].str.c_str(), nullptr);
    }
    if (n == "is_real") return !a.empty() && a[0].type == GmlValue::REAL;
    if (n == "chr") { char c = (char)arg_i(a, 0); return GmlValue(std::string(1, c)); }
    if (n == "string_length") return (double)arg_s(a, 0).size();
    if (n == "string_lower") {
        std::string s = arg_s(a, 0);
        for (char& c : s) c = (char)std::tolower((unsigned char)c);
        return GmlValue(s);
    }
    if (n == "string_copy") {
        std::string s = arg_s(a, 0);
        int32_t idx = arg_i(a, 1) - 1; // GML is 1-based
        int32_t cnt = arg_i(a, 2);
        if (idx < 0) idx = 0;
        if (cnt <= 0 || idx >= (int32_t)s.size()) return GmlValue("");
        return GmlValue(s.substr((size_t)idx, (size_t)cnt));
    }
    if (n == "string_width") return (double)renderer.measure_text_width(arg_s(a, 0));
    if (n == "string_height") return (double)renderer.measure_text_height(arg_s(a, 0));
    if (n == "filename_name") {
        std::string s = arg_s(a, 0);
        size_t p = s.find_last_of("/\\");
        return GmlValue(p == std::string::npos ? s : s.substr(p + 1));
    }
    if (n == "filename_ext") {
        std::string s = arg_s(a, 0);
        size_t p = s.find_last_of('.');
        return GmlValue(p == std::string::npos ? "" : s.substr(p));
    }
    if (n == "filename_change_ext") {
        std::string s = arg_s(a, 0), ext = arg_s(a, 1);
        size_t p = s.find_last_of('.');
        if (p != std::string::npos) s = s.substr(0, p);
        return GmlValue(s + ext);
    }
    if (n == "round") return std::round(arg_r(a, 0));
    if (n == "floor") return std::floor(arg_r(a, 0));
    if (n == "ceil")  return std::ceil(arg_r(a, 0));
    if (n == "clamp") return std::clamp(arg_r(a, 0), arg_r(a, 1), arg_r(a, 2));
    if (n == "choose") {
        if (a.empty()) return 0.0;
        return a[(size_t)(std::rand() % (int)a.size())];
    }
    if (n == "random_range") {
        double lo = arg_r(a, 0), hi = arg_r(a, 1);
        return lo + ((double)std::rand() / (double)RAND_MAX) * (hi - lo);
    }
    if (n == "irandom_range") {
        int lo = arg_i(a, 0), hi = arg_i(a, 1);
        if (hi < lo) std::swap(lo, hi);
        return (double)(lo + (std::rand() % (hi - lo + 1)));
    }
    if (n == "point_direction") {
        double deg = std::atan2(-(arg_r(a, 3) - arg_r(a, 1)), arg_r(a, 2) - arg_r(a, 0)) * 180.0 / 3.14159265358979323846;
        if (deg < 0) deg += 360.0;
        return deg;
    }
    if (n == "lengthdir_x") return std::cos(arg_r(a, 1) * 3.14159265358979323846 / 180.0) * arg_r(a, 0);
    if (n == "lengthdir_y") return -std::sin(arg_r(a, 1) * 3.14159265358979323846 / 180.0) * arg_r(a, 0);
    if (n == "date_current_datetime") {
        std::time_t now = std::time(nullptr);
        return 25569.0 + (double)now / 86400.0; // OLE Automation date
    }
    if (n == "date_inc_second") return arg_r(a, 0) + arg_r(a, 1) / 86400.0;

    // === 10. STEAM / WIN8 / ACHIEVEMENTS / ANALYTICS / MISC STUBS ===
    if (n == "steam_get_persona_name") return GmlValue("Switch Player");
    if (n.rfind("steam_", 0) == 0 || n.rfind("win8_", 0) == 0 ||
        n.rfind("achievement_", 0) == 0 || n == "analytics_event" ||
        n == "url_open" || n == "os_lock_orientation" ||
        n == "screen_save" || n == "screen_save_part") {
        return 0.0;
    }

    return 0.0;
}
