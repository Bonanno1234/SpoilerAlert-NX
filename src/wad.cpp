#include "wad.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

static inline uint16_t rd16(const uint8_t* p) {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
}
static inline int16_t rdi16(const uint8_t* p) {
    int16_t v;
    std::memcpy(&v, p, 2);
    return v;
}
static inline uint32_t rd32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
static inline int32_t rdi32(const uint8_t* p) {
    int32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
static inline float rdf32(const uint8_t* p) {
    float v;
    std::memcpy(&v, p, 4);
    return v;
}

static std::string read_cstr(const std::vector<uint8_t>& buf, uint32_t off) {
    if (off == 0 || off >= buf.size()) return "";
    size_t end = off;
    while (end < buf.size() && buf[end] != 0) end++;
    return std::string(reinterpret_cast<const char*>(buf.data() + off), end - off);
}

bool WadFile::load(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long fsz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (fsz <= 8) { std::fclose(f); return false; }
    raw.resize((size_t)fsz);
    if (std::fread(raw.data(), 1, raw.size(), f) != raw.size()) {
        std::fclose(f);
        return false;
    }
    std::fclose(f);

    if (std::memcmp(raw.data(), "FORM", 4) != 0) return false;

    std::unordered_map<std::string, std::pair<uint32_t, uint32_t>> chunks;
    uint32_t pos = 8;
    while (pos + 8 <= raw.size()) {
        std::string cname(reinterpret_cast<const char*>(raw.data() + pos), 4);
        uint32_t csize = rd32(raw.data() + pos + 4);
        chunks[cname] = {pos + 8, csize};
        pos += 8 + csize;
    }

    const uint8_t* d = raw.data();

    // 1. GEN8
    if (chunks.count("GEN8")) {
        auto [off, sz] = chunks["GEN8"];
        bytecode_ver = d[off + 1];
        game_name = read_cstr(raw, rd32(d + off + 40));
        default_win_w = (int32_t)rd32(d + off + 60);
        default_win_h = (int32_t)rd32(d + off + 64);
        if (sz >= 104) display_name = read_cstr(raw, rd32(d + off + 100));
        if (sz >= 128) {
            uint32_t rcnt = rd32(d + off + 124);
            if (128 + rcnt * 4 <= sz) {
                room_order.resize(rcnt);
                for (uint32_t i = 0; i < rcnt; i++) {
                    room_order[i] = rdi32(d + off + 128 + i * 4);
                }
            }
        }
    }

    // 2. STRG
    if (chunks.count("STRG")) {
        auto [off, sz] = chunks["STRG"];
        uint32_t cnt = rd32(d + off);
        strings.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            uint32_t slen = rd32(d + p);
            strings[i].assign(reinterpret_cast<const char*>(d + p + 4), slen);
        }
        // Remap Xbox/PC button prompt strings to match Nintendo Switch layout
        if (cnt > 1531) {
            if (strings[1528] == "RB") strings[1528] = "R";
            if (strings[1529] == "LT") strings[1529] = "ZL";
            if (strings[1531] == "RT") strings[1531] = "ZR";
        }
        for (auto& s : strings) {
            if (s == "press <ACTION> to continue" ||
                s == "press <Z> to continue" ||
                s == "tap the <CHILI> to continue" ||
                s == "press <Z> or tap the <CHILI BUTTON> to continue") {
                s = "press <B> or <A> to continue";
            } else if (s == "press <Z> to reboot" ||
                       s == "tap the <CHILI BUTTON> to reboot" ||
                       s == "press <Z> or tap the <CHILI BUTTON> to reboot") {
                s = "press <B> or <A> to reboot";
            } else if (s == "Error!!!##Cannot compute ... ##Time paradox!##PRESS <Z> TO REBOOT") {
                s = "Error!!!##Cannot compute ... ##Time paradox!##PRESS <B> OR <A> TO REBOOT";
            }
        }
    }

    // 3. TXTR
    if (chunks.count("TXTR")) {
        auto [off, sz] = chunks["TXTR"];
        uint32_t cnt = rd32(d + off);
        textures.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            textures[i].png_offset = rd32(d + p + 4);
        }
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t next_off = (i + 1 < cnt) ? textures[i + 1].png_offset : (off + sz);
            textures[i].png_size = (next_off > textures[i].png_offset) ? (next_off - textures[i].png_offset) : 0;
        }
    }

    // 4. TPAG
    std::unordered_map<uint32_t, int32_t> tpag_off_to_idx;
    if (chunks.count("TPAG")) {
        auto [off, sz] = chunks["TPAG"];
        uint32_t cnt = rd32(d + off);
        tpags.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            tpag_off_to_idx[p] = (int32_t)i;
            WadTpag& t = tpags[i];
            t.src_x   = rd16(d + p + 0);
            t.src_y   = rd16(d + p + 2);
            t.src_w   = rd16(d + p + 4);
            t.src_h   = rd16(d + p + 6);
            t.tgt_x   = rd16(d + p + 8);
            t.tgt_y   = rd16(d + p + 10);
            t.tgt_w   = rd16(d + p + 12);
            t.tgt_h   = rd16(d + p + 14);
            t.bound_w = rd16(d + p + 16);
            t.bound_h = rd16(d + p + 18);
            t.sheet_id = rd16(d + p + 20);
        }
    }

    // 5. SPRT
    if (chunks.count("SPRT")) {
        auto [off, sz] = chunks["SPRT"];
        uint32_t cnt = rd32(d + off);
        sprites.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            WadSprite& s = sprites[i];
            s.name        = read_cstr(raw, rd32(d + p + 0));
            s.width       = rdi32(d + p + 4);
            s.height      = rdi32(d + p + 8);
            s.bbox_left   = rdi32(d + p + 12);
            s.bbox_right  = rdi32(d + p + 16);
            s.bbox_bottom = rdi32(d + p + 20);
            s.bbox_top    = rdi32(d + p + 24);
            s.bbox_mode   = rdi32(d + p + 40);
            s.sep_masks   = rdi32(d + p + 44);
            s.origin_x    = rdi32(d + p + 48);
            s.origin_y    = rdi32(d + p + 52);
            uint32_t tcnt = rd32(d + p + 56);
            s.tpag_indices.resize(tcnt, -1);
            for (uint32_t k = 0; k < tcnt; k++) {
                uint32_t tp = rd32(d + p + 60 + k * 4);
                auto it = tpag_off_to_idx.find(tp);
                if (it != tpag_off_to_idx.end()) s.tpag_indices[k] = it->second;
            }
        }
    }

    // 6. BGND
    if (chunks.count("BGND")) {
        auto [off, sz] = chunks["BGND"];
        uint32_t cnt = rd32(d + off);
        backgrounds.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            backgrounds[i].name = read_cstr(raw, rd32(d + p + 0));
            uint32_t tp = rd32(d + p + 16);
            auto it = tpag_off_to_idx.find(tp);
            if (it != tpag_off_to_idx.end()) backgrounds[i].tpag_index = it->second;
        }
    }

    // 7. FONT
    if (chunks.count("FONT")) {
        auto [off, sz] = chunks["FONT"];
        uint32_t cnt = rd32(d + off);
        fonts.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            WadFont& fn = fonts[i];
            fn.name = read_cstr(raw, rd32(d + p + 0));
            fn.display_name = read_cstr(raw, rd32(d + p + 4));
            fn.em_size = rdi32(d + p + 8);
            uint32_t tp = rd32(d + p + 28);
            auto it = tpag_off_to_idx.find(tp);
            if (it != tpag_off_to_idx.end()) fn.tpag_index = it->second;
            fn.scale_x = rdf32(d + p + 32);
            fn.scale_y = rdf32(d + p + 36);
            uint32_t gcnt = rd32(d + p + 40);
            for (uint32_t g = 0; g < gcnt; g++) {
                uint32_t gp = rd32(d + p + 44 + g * 4);
                WadFontGlyph gl;
                gl.ch     = rd16(d + gp + 0);
                gl.x      = rd16(d + gp + 2);
                gl.y      = rd16(d + gp + 4);
                gl.w      = rd16(d + gp + 6);
                gl.h      = rd16(d + gp + 8);
                gl.shift  = rd16(d + gp + 10);
                gl.offset = rdi16(d + gp + 12);
                fn.glyphs[gl.ch] = gl;
            }
        }
    }

    // 8. SOND & AUDO
    if (chunks.count("SOND")) {
        auto [off, sz] = chunks["SOND"];
        uint32_t cnt = rd32(d + off);
        sounds.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            WadSound& s = sounds[i];
            s.name     = read_cstr(raw, rd32(d + p + 0));
            s.flags    = rd32(d + p + 4);
            s.filename = read_cstr(raw, rd32(d + p + 12));
            s.volume   = rdf32(d + p + 20);
            s.pitch    = rdf32(d + p + 24);
            s.audio_id = rdi32(d + p + 32);
        }
    }
    if (chunks.count("AUDO")) {
        auto [off, sz] = chunks["AUDO"];
        uint32_t cnt = rd32(d + off);
        audo.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            audo[i].length = rd32(d + p);
            audo[i].offset = p + 4;
        }
    }

    // 9. SCPT
    if (chunks.count("SCPT")) {
        auto [off, sz] = chunks["SCPT"];
        uint32_t cnt = rd32(d + off);
        script_code_ids.resize(cnt, -1);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            std::string sname = read_cstr(raw, rd32(d + p + 0));
            int32_t cid = rdi32(d + p + 4);
            script_code_ids[i] = cid;
            script_by_name[sname] = cid;
        }
    }

    // 10. OBJT
    if (chunks.count("OBJT")) {
        auto [off, sz] = chunks["OBJT"];
        uint32_t cnt = rd32(d + off);
        objects.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            WadObject& o = objects[i];
            o.name         = read_cstr(raw, rd32(d + p + 0));
            o.sprite_index = rdi32(d + p + 4);
            o.visible      = rd32(d + p + 8) != 0;
            o.solid        = rd32(d + p + 12) != 0;
            o.depth        = rdi32(d + p + 16);
            o.persistent   = rd32(d + p + 20) != 0;
            o.parent_id    = rdi32(d + p + 24);
            o.mask_id      = rdi32(d + p + 28);
            obj_by_name[o.name] = (int32_t)i;

            uint32_t vcnt = rd32(d + p + 64);
            uint32_t ev_off = p + 80 + vcnt * 8;
            uint32_t el_cnt = rd32(d + ev_off);
            if (el_cnt > 13) el_cnt = 13;
            for (uint32_t et = 0; et < el_cnt; et++) {
                uint32_t eptr = rd32(d + ev_off + 4 + et * 4);
                uint32_t scnt = rd32(d + eptr);
                for (uint32_t s = 0; s < scnt; s++) {
                    uint32_t sptr = rd32(d + eptr + 4 + s * 4);
                    int32_t sub_id = rdi32(d + sptr + 0);
                    uint32_t acnt  = rd32(d + sptr + 4);
                    for (uint32_t a = 0; a < acnt; a++) {
                        uint32_t aptr = rd32(d + sptr + 8 + a * 4);
                        int32_t cid = rdi32(d + aptr + 32);
                        o.events[et].push_back({sub_id, cid});
                    }
                }
            }
        }
    }

    // 11. ROOM
    if (chunks.count("ROOM")) {
        auto [off, sz] = chunks["ROOM"];
        uint32_t cnt = rd32(d + off);
        rooms.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            WadRoom& r = rooms[i];
            r.name          = read_cstr(raw, rd32(d + p + 0));
            r.width         = rdi32(d + p + 8);
            r.height        = rdi32(d + p + 12);
            r.speed         = rdi32(d + p + 16);
            r.persistent    = rd32(d + p + 20) != 0;
            r.bg_color      = rd32(d + p + 24);
            r.draw_bg_color = rd32(d + p + 28) != 0;
            r.creation_code = rdi32(d + p + 32);
            r.flags         = rd32(d + p + 36);
            room_by_name[r.name] = (int32_t)i;

            uint32_t bgs_p   = rd32(d + p + 40);
            uint32_t views_p = rd32(d + p + 44);
            uint32_t insts_p = rd32(d + p + 48);
            uint32_t tiles_p = rd32(d + p + 52);

            uint32_t bg_cnt = std::min<uint32_t>(8, rd32(d + bgs_p));
            for (uint32_t b = 0; b < bg_cnt; b++) {
                uint32_t bp = rd32(d + bgs_p + 4 + b * 4);
                WadRoomBg& bg = r.bgs[b];
                bg.enabled    = rd32(d + bp + 0) != 0;
                bg.foreground = rd32(d + bp + 4) != 0;
                bg.bg_id      = rdi32(d + bp + 8);
                bg.x          = rdi32(d + bp + 12);
                bg.y          = rdi32(d + bp + 16);
                bg.tile_x     = rd32(d + bp + 20) != 0;
                bg.tile_y     = rd32(d + bp + 24) != 0;
                bg.speed_x    = rdi32(d + bp + 28);
                bg.speed_y    = rdi32(d + bp + 32);
                bg.stretch    = rd32(d + bp + 36) != 0;
            }

            uint32_t vw_cnt = std::min<uint32_t>(8, rd32(d + views_p));
            for (uint32_t v = 0; v < vw_cnt; v++) {
                uint32_t vp = rd32(d + views_p + 4 + v * 4);
                WadRoomView& vw = r.views[v];
                vw.enabled    = rd32(d + vp + 0) != 0;
                vw.vx         = rdi32(d + vp + 4);
                vw.vy         = rdi32(d + vp + 8);
                vw.vw         = rdi32(d + vp + 12);
                vw.vh         = rdi32(d + vp + 16);
                vw.px         = rdi32(d + vp + 20);
                vw.py         = rdi32(d + vp + 24);
                vw.pw         = rdi32(d + vp + 28);
                vw.ph         = rdi32(d + vp + 32);
                vw.hborder    = rdi32(d + vp + 36);
                vw.vborder    = rdi32(d + vp + 40);
                vw.hspeed     = rdi32(d + vp + 44);
                vw.vspeed     = rdi32(d + vp + 48);
                vw.follow_obj = rdi32(d + vp + 52);
            }

            uint32_t in_cnt = rd32(d + insts_p);
            r.instances.resize(in_cnt);
            for (uint32_t k = 0; k < in_cnt; k++) {
                uint32_t ip = rd32(d + insts_p + 4 + k * 4);
                WadRoomInst& ri = r.instances[k];
                ri.x             = rdi32(d + ip + 0);
                ri.y             = rdi32(d + ip + 4);
                ri.obj_id        = rdi32(d + ip + 8);
                ri.inst_id       = rdi32(d + ip + 12);
                ri.creation_code = rdi32(d + ip + 16);
                ri.scale_x       = rdf32(d + ip + 20);
                ri.scale_y       = rdf32(d + ip + 24);
                ri.color         = rd32(d + ip + 28);
                ri.rotation      = rdf32(d + ip + 32);
            }

            uint32_t tl_cnt = rd32(d + tiles_p);
            r.tiles.resize(tl_cnt);
            for (uint32_t k = 0; k < tl_cnt; k++) {
                uint32_t tp = rd32(d + tiles_p + 4 + k * 4);
                WadRoomTile& rt = r.tiles[k];
                rt.x       = rdi32(d + tp + 0);
                rt.y       = rdi32(d + tp + 4);
                rt.bg_id   = rdi32(d + tp + 8);
                rt.src_x   = rdi32(d + tp + 12);
                rt.src_y   = rdi32(d + tp + 16);
                rt.w       = rdi32(d + tp + 20);
                rt.h       = rdi32(d + tp + 24);
                rt.depth   = rdi32(d + tp + 28);
                rt.id      = rd32(d + tp + 32);
                rt.scale_x = rdf32(d + tp + 36);
                rt.scale_y = rdf32(d + tp + 40);
                rt.color   = rd32(d + tp + 44);
            }
        }
    }

    // 12. CODE
    if (chunks.count("CODE")) {
        auto [off, sz] = chunks["CODE"];
        uint32_t cnt = rd32(d + off);
        codes.resize(cnt);
        for (uint32_t i = 0; i < cnt; i++) {
            uint32_t p = rd32(d + off + 4 + i * 4);
            WadCode& c = codes[i];
            c.name = read_cstr(raw, rd32(d + p + 0));
            c.length = rd32(d + p + 4);
            c.file_offset = p + 8;
            c.bytecode.assign(d + c.file_offset, d + c.file_offset + c.length);
        }
    }

    // 13. VARI linked-list patching (BC13)
    if (chunks.count("VARI")) {
        auto [off, sz] = chunks["VARI"];
        uint32_t p = off;
        int32_t vid = 0;
        while (p + 12 <= off + sz) {
            std::string vname = read_cstr(raw, rd32(d + p + 0));
            uint32_t occ = rd32(d + p + 4);
            uint32_t addr = rd32(d + p + 8);
            var_names.push_back(vname);
            for (uint32_t k = 0; k < occ && addr + 8 <= raw.size(); k++) {
                uint32_t w1 = rd32(d + addr + 4);
                uint8_t rtype = (uint8_t)((w1 >> 24) & 0xF8);
                var_patches[addr] = {vid, rtype};
                uint32_t delta = w1 & 0x07FFFFFFu;
                addr += delta;
            }
            vid++;
            p += 12;
        }
    }

    // 14. FUNC linked-list patching (BC13)
    if (chunks.count("FUNC")) {
        auto [off, sz] = chunks["FUNC"];
        uint32_t p = off;
        int32_t fid = 0;
        while (p + 12 <= off + sz) {
            std::string fname = read_cstr(raw, rd32(d + p + 0));
            uint32_t occ = rd32(d + p + 4);
            uint32_t addr = rd32(d + p + 8);
            func_names.push_back(fname);
            for (uint32_t k = 0; k < occ && addr + 8 <= raw.size(); k++) {
                uint32_t w1 = rd32(d + addr + 4);
                func_patches[addr] = fid;
                uint32_t delta = w1 & 0x07FFFFFFu;
                addr += delta;
            }
            fid++;
            p += 12;
        }
    }

    return true;
}

bool WadFile::load_vi_strings(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long fsz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (fsz <= 0) { std::fclose(f); return false; }
    std::string content((size_t)fsz, '\0');
    std::fread(content.data(), 1, content.size(), f);
    std::fclose(f);

    // Strip optional UTF-8 BOM
    size_t pos = 0;
    if (content.size() >= 3 && (uint8_t)content[0] == 0xEF &&
        (uint8_t)content[1] == 0xBB && (uint8_t)content[2] == 0xBF) {
        pos = 3;
    }

    int loaded = 0;
    while (pos < content.size()) {
        size_t nl = content.find('\n', pos);
        if (nl == std::string::npos) nl = content.size();
        std::string line = content.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pos = (nl < content.size()) ? nl + 1 : content.size();

        if (line.empty() || line[0] == '#') continue;
        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        int id = std::atoi(line.substr(0, tab).c_str());
        if (id >= 0 && id < (int)strings.size()) {
            strings[(size_t)id] = line.substr(tab + 1);
            loaded++;
        }
    }
    if (loaded > 0) vi_mode = true;
    return loaded > 0;
}

bool WadFile::is_object_or_descendant(int32_t child_obj, int32_t target_obj) const {
    int32_t cur = child_obj;
    int guard = 0;
    while (cur >= 0 && cur < (int32_t)objects.size() && guard++ < 64) {
        if (cur == target_obj) return true;
        cur = objects[cur].parent_id;
    }
    return false;
}
