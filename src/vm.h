#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <deque>
#include "wad.h"
#include "vfs.h"
#include "audio.h"
#include "input.h"
#include "renderer.h"

struct GmlValue {
    enum Type : uint8_t { REAL = 0, STRING = 1 } type = REAL;
    double num = 0.0;
    std::string str;

    GmlValue() = default;
    GmlValue(double v) : type(REAL), num(v) {}
    GmlValue(int v) : type(REAL), num((double)v) {}
    GmlValue(int64_t v) : type(REAL), num((double)v) {}
    GmlValue(bool v) : type(REAL), num(v ? 1.0 : 0.0) {}
    GmlValue(const std::string& s) : type(STRING), num(0.0), str(s) {}
    GmlValue(const char* s) : type(STRING), num(0.0), str(s ? s : "") {}

    double as_real() const { return type == REAL ? num : 0.0; }
    int32_t as_int() const { return (int32_t)as_real(); }
    bool as_bool() const { return as_real() >= 0.5; }
    std::string as_string() const;
};

struct VarSlot {
    GmlValue scalar;
    bool is_array = false;
    // 1D/2D array encoded as (row * 32000 + col) -> GmlValue
    std::unordered_map<int64_t, GmlValue> arr;

    GmlValue get(int64_t idx = -1) const {
        if (idx < 0) return scalar;
        if (!is_array && idx == 0) return scalar;
        auto it = arr.find(idx);
        return (it != arr.end()) ? it->second : GmlValue(0.0);
    }
    void set(const GmlValue& v, int64_t idx = -1) {
        if (idx < 0) { scalar = v; }
        else { is_array = true; arr[idx] = v; if (idx == 0) scalar = v; }
    }
};

struct Instance {
    int32_t id = 0;
    int32_t object_index = -1;
    bool active = true;
    bool destroyed = false;

    double x = 0, y = 0;
    double xprevious = 0, yprevious = 0;
    double xstart = 0, ystart = 0;
    double hspeed = 0, vspeed = 0;
    double speed = 0, direction = 0;
    double friction = 0, gravity = 0, gravity_direction = 270.0;

    int32_t sprite_index = -1;
    int32_t mask_index = -1;
    double image_index = 0.0;
    double image_speed = 1.0;
    double image_xscale = 1.0;
    double image_yscale = 1.0;
    double image_angle = 0.0;
    double image_alpha = 1.0;
    uint32_t image_blend = 0xFFFFFF;

    int32_t depth = 0;
    bool visible = true;
    bool solid = false;
    bool persistent = false;
    int32_t alarm[12] = {-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};

    std::unordered_map<int32_t, VarSlot> vars;
};

struct RuntimeBg {
    bool visible = false;
    bool foreground = false;
    int32_t index = -1;
    double x = 0, y = 0;
    bool tile_x = true, tile_y = true;
    double hspeed = 0, vspeed = 0;
    double xscale = 1.0, yscale = 1.0;
    double alpha = 1.0;
    bool stretch = false;
};

struct RuntimeView {
    bool visible = false;
    double xview = 0, yview = 0, wview = 1024, hview = 768;
    int32_t xport = 0, yport = 0, wport = 1024, hport = 768;
    int32_t hborder = 32, vborder = 32;
    int32_t hspeed = -1, vspeed = -1;
    int32_t object = -1;
};

struct VirtualKey {
    int id = 0;
    float x, y, w, h;
    int vk;
};

class Engine {
public:
    WadFile wad;
    Vfs vfs;
    AudioSystem audio;
    InputSystem input;
    Renderer renderer;

    bool running = true;
    int32_t current_room = -1;
    int32_t next_room = -1;
    bool restart_room_flag = false;
    int32_t next_inst_id = 100001;
    uint32_t frame_count = 0;
    int32_t room_width = 1024;
    int32_t room_height = 768;
    int32_t room_speed = 30;
    uint32_t room_bg_color = 0;
    bool room_draw_bg_color = true;
    bool view_enabled = true;
    int32_t view_current = 0;

    RuntimeBg bgs[8];
    RuntimeView views[8];
    std::vector<WadRoomTile> tiles;
    std::deque<Instance> instances;

    // Global variables (var_id -> VarSlot)
    std::unordered_map<int32_t, VarSlot> globals;
    // Built-in variable name -> id cache
    std::unordered_map<int32_t, int> var_builtin_id;
    // Current execution context
    Instance* cur_self = nullptr;
    Instance* cur_other = nullptr;

    // Data structures
    int32_t next_ds_id = 1;
    std::unordered_map<int32_t, std::vector<GmlValue>> ds_lists;
    std::unordered_map<int32_t, std::unordered_map<std::string, GmlValue>> ds_maps;
    std::unordered_map<int32_t, std::deque<GmlValue>> ds_queues;
    int32_t async_load_map = -1;
    std::vector<VirtualKey> vkeys;
    int next_vkey_id = 1;
    std::string keyboard_string;

    // Room view overrides persisted across room_set_view() calls
    struct RoomOverride {
        bool view_enabled_set = false;
        bool view_enabled = false;
        bool view_set[8] = {};
        RuntimeView views[8];
    };
    std::unordered_map<int32_t, RoomOverride> room_overrides;

    bool init(const std::string& data_dir, const std::string& save_dir);
    void shutdown();
    void step_frame();
    void render_frame();

    // Room & Instance management
    void load_room(int32_t room_id);
    Instance* create_instance(double x, double y, int32_t obj_id, int32_t forced_id = -1,
                              double sx = 1.0, double sy = 1.0, uint32_t col = 0xFFFFFF, double rot = 0.0,
                              int32_t creation_code = -1);
    void destroy_instance(Instance* inst);
    Instance* find_instance_by_id(int32_t id);
    void fire_event(Instance* inst, int ev_type, int subtype, Instance* other = nullptr);
    void fire_event_for_obj_hierarchy(Instance* inst, int32_t obj_id, int ev_type, int subtype, Instance* other);
    void cleanup_destroyed();

    // Collision helpers
    void get_bbox(const Instance& inst, double x, double y, double& l, double& t, double& r, double& b) const;
    bool bboxes_overlap(const Instance& a, double ax, double ay, const Instance& b) const;
    bool point_in_instance(double px, double py, const Instance& b) const;
    bool place_meeting(const Instance& self, double x, double y, int32_t target_obj, bool solid_only = false) const;
    bool position_meeting(double x, double y, int32_t target_obj) const;
    Instance* instance_place_ptr(const Instance& self, double x, double y, int32_t target_obj) const;
    void move_contact_solid(Instance& self, double dir_deg, double maxdist);
    void move_outside_solid(Instance& self, double dir_deg, double maxdist);
    void move_outside_all(Instance& self, double dir_deg, double maxdist);

    // VM execution
    GmlValue exec_code(int32_t code_id, Instance* self, Instance* other,
                       const std::vector<GmlValue>& args = {});
    GmlValue call_function(int32_t func_id, const std::vector<GmlValue>& args,
                           Instance* self, Instance* other);

    // Variable get/set (handles built-ins + instance + global + local)
    GmlValue get_var(int32_t var_id, int32_t inst_type, int64_t arr_idx,
                     Instance* self, Instance* other,
                     std::unordered_map<int32_t, VarSlot>& locals);
    void set_var(int32_t var_id, int32_t inst_type, int64_t arr_idx, const GmlValue& val,
                 Instance* self, Instance* other,
                 std::unordered_map<int32_t, VarSlot>& locals);

    // Built-in function dispatcher (implemented in gml_builtins.cpp)
    GmlValue call_builtin(const std::string& name, const std::vector<GmlValue>& args,
                          Instance* self, Instance* other);

private:
    void init_builtin_var_map();
    GmlValue get_builtin_var(int b_id, int64_t arr_idx, Instance* target);
    void set_builtin_var(int b_id, int64_t arr_idx, const GmlValue& val, Instance* target);
    Instance* resolve_target(int32_t inst_type, Instance* self, Instance* other);
};
