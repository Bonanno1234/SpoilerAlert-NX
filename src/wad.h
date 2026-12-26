#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

struct WadTpag {
    uint16_t src_x, src_y, src_w, src_h;
    uint16_t tgt_x, tgt_y, tgt_w, tgt_h;
    uint16_t bound_w, bound_h;
    uint16_t sheet_id;
};

struct WadTexture {
    uint32_t png_offset;
    uint32_t png_size; // estimated / bounded by next texture or chunk end
};

struct WadSprite {
    std::string name;
    int32_t width, height;
    int32_t bbox_left, bbox_right, bbox_bottom, bbox_top;
    int32_t bbox_mode;
    int32_t sep_masks;
    int32_t origin_x, origin_y;
    std::vector<int32_t> tpag_indices;
};

struct WadBackground {
    std::string name;
    int32_t tpag_index = -1;
};

struct WadFontGlyph {
    uint16_t ch;
    uint16_t x, y, w, h;
    uint16_t shift;
    int16_t offset;
};

struct WadFont {
    std::string name;
    std::string display_name;
    int32_t em_size;
    int32_t tpag_index = -1;
    float scale_x = 1.0f, scale_y = 1.0f;
    std::unordered_map<uint16_t, WadFontGlyph> glyphs;
};

struct WadSound {
    std::string name;
    std::string filename;
    uint32_t flags = 0;
    float volume = 1.0f;
    float pitch = 1.0f;
    int32_t audio_id = -1; // >=0 embedded in AUDO, -1 external file
};

struct WadAudioData {
    uint32_t offset = 0;
    uint32_t length = 0;
};

struct WadObjectEvent {
    int32_t subtype;
    int32_t code_id;
};

struct WadObject {
    std::string name;
    int32_t sprite_index = -1;
    bool visible = true;
    bool solid = false;
    int32_t depth = 0;
    bool persistent = false;
    int32_t parent_id = -1;
    int32_t mask_id = -1;
    // events[event_type] -> list of (subtype, code_id)
    std::vector<WadObjectEvent> events[13];
};

struct WadRoomBg {
    bool enabled = false;
    bool foreground = false;
    int32_t bg_id = -1;
    int32_t x = 0, y = 0;
    bool tile_x = true, tile_y = true;
    int32_t speed_x = 0, speed_y = 0;
    bool stretch = false;
};

struct WadRoomView {
    bool enabled = false;
    int32_t vx = 0, vy = 0, vw = 1024, vh = 768;
    int32_t px = 0, py = 0, pw = 1024, ph = 768;
    int32_t hborder = 32, vborder = 32;
    int32_t hspeed = -1, vspeed = -1;
    int32_t follow_obj = -1;
};

struct WadRoomInst {
    int32_t x = 0, y = 0;
    int32_t obj_id = -1;
    int32_t inst_id = 0;
    int32_t creation_code = -1;
    float scale_x = 1.0f, scale_y = 1.0f;
    uint32_t color = 0xFFFFFFFF;
    float rotation = 0.0f;
};

struct WadRoomTile {
    int32_t x = 0, y = 0;
    int32_t bg_id = -1;
    int32_t src_x = 0, src_y = 0;
    int32_t w = 0, h = 0;
    int32_t depth = 0;
    uint32_t id = 0;
    float scale_x = 1.0f, scale_y = 1.0f;
    uint32_t color = 0xFFFFFFFF;
};

struct WadRoom {
    std::string name;
    int32_t width = 1024, height = 768;
    int32_t speed = 30;
    bool persistent = false;
    uint32_t bg_color = 0;
    bool draw_bg_color = true;
    int32_t creation_code = -1;
    uint32_t flags = 0;
    WadRoomBg bgs[8];
    WadRoomView views[8];
    std::vector<WadRoomInst> instances;
    std::vector<WadRoomTile> tiles;
};

struct WadCode {
    std::string name;
    uint32_t file_offset = 0; // start of bytecode bytes in data.win
    uint32_t length = 0;      // byte length
    std::vector<uint8_t> bytecode;
};

struct WadFile {
    std::vector<uint8_t> raw;

    // GEN8
    uint8_t bytecode_ver = 13;
    std::string game_name;
    std::string display_name;
    int32_t default_win_w = 1024;
    int32_t default_win_h = 768;
    std::vector<int32_t> room_order;

    // Assets
    std::vector<std::string> strings;
    std::vector<WadTexture> textures;
    std::vector<WadTpag> tpags;
    std::vector<WadSprite> sprites;
    std::vector<WadBackground> backgrounds;
    std::vector<WadFont> fonts;
    std::vector<WadSound> sounds;
    std::vector<WadAudioData> audo;
    std::vector<WadObject> objects;
    std::vector<WadRoom> rooms;
    std::vector<WadCode> codes;

    // Scripts: script_name -> code_id
    std::unordered_map<std::string, int32_t> script_by_name;
    std::vector<int32_t> script_code_ids;

    // VARI & FUNC tables
    std::vector<std::string> var_names;
    std::vector<std::string> func_names;

    // Patched lookup: file_offset of instruction -> (var_id or func_id, ref_type)
    struct PatchRef {
        int32_t id = -1;
        uint8_t ref_type = 0; // top 5 bits shifted >> 24 (e.g. 0x00, 0x20, 0x80, 0xA0)
    };
    std::unordered_map<uint32_t, PatchRef> var_patches;
    std::unordered_map<uint32_t, int32_t> func_patches;

    // Object name -> id, room name -> id, etc.
    std::unordered_map<std::string, int32_t> obj_by_name;
    std::unordered_map<std::string, int32_t> room_by_name;

    bool vi_mode = false;
    bool load(const std::string& path);
    bool load_vi_strings(const std::string& path);
    bool is_object_or_descendant(int32_t child_obj, int32_t target_obj) const;
};
