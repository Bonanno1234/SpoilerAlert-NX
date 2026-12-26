#include "vm.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>

std::string GmlValue::as_string() const {
    if (type == STRING) return str;
    char buf[64];
    if (std::fabs(num - std::round(num)) < 1e-9 && std::fabs(num) < 1e15) {
        std::snprintf(buf, sizeof(buf), "%lld", (long long)std::llround(num));
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f", num);
    }
    return std::string(buf);
}

enum BuiltinVarId {
    BV_NONE = 0,
    BV_X, BV_Y, BV_XPREV, BV_YPREV, BV_XSTART, BV_YSTART,
    BV_HSPEED, BV_VSPEED, BV_SPEED, BV_DIRECTION, BV_FRICTION, BV_GRAVITY, BV_GRAVITY_DIR,
    BV_SPRITE_INDEX, BV_SPRITE_WIDTH, BV_SPRITE_HEIGHT, BV_MASK_INDEX,
    BV_IMAGE_INDEX, BV_IMAGE_SPEED, BV_IMAGE_NUMBER, BV_IMAGE_XSCALE, BV_IMAGE_YSCALE,
    BV_IMAGE_ANGLE, BV_IMAGE_ALPHA, BV_IMAGE_BLEND,
    BV_DEPTH, BV_VISIBLE, BV_SOLID, BV_PERSISTENT,
    BV_BBOX_LEFT, BV_BBOX_RIGHT, BV_BBOX_TOP, BV_BBOX_BOTTOM,
    BV_ID, BV_OBJECT_INDEX, BV_ALARM,
    BV_ROOM, BV_ROOM_WIDTH, BV_ROOM_HEIGHT, BV_ROOM_SPEED,
    BV_VIEW_ENABLED, BV_VIEW_CURRENT, BV_VIEW_VISIBLE,
    BV_VIEW_XVIEW, BV_VIEW_YVIEW, BV_VIEW_WVIEW, BV_VIEW_HVIEW,
    BV_VIEW_XPORT, BV_VIEW_YPORT, BV_VIEW_WPORT, BV_VIEW_HPORT,
    BV_VIEW_HBORDER, BV_VIEW_VBORDER, BV_VIEW_OBJECT,
    BV_BG_VISIBLE, BV_BG_INDEX, BV_BG_X, BV_BG_Y, BV_BG_HSPEED, BV_BG_VSPEED,
    BV_BG_XSCALE, BV_BG_YSCALE, BV_BG_ALPHA, BV_BG_COLOR,
    BV_MOUSE_X, BV_MOUSE_Y, BV_KEYBOARD_STRING,
    BV_OS_TYPE, BV_OS_DEVICE, BV_OS_BROWSER, BV_WORKING_DIR, BV_PROGRAM_DIR, BV_ASYNC_LOAD,
    BV_ARG0, BV_ARG1, BV_ARG2, BV_ARG3, BV_ARG4, BV_ARG5, BV_ARG6, BV_ARG7, BV_ARG_COUNT
};

void Engine::init_builtin_var_map() {
    static const std::unordered_map<std::string, int> name_to_bv = {
        {"x", BV_X}, {"y", BV_Y}, {"xprevious", BV_XPREV}, {"yprevious", BV_YPREV},
        {"xstart", BV_XSTART}, {"ystart", BV_YSTART},
        {"hspeed", BV_HSPEED}, {"vspeed", BV_VSPEED}, {"speed", BV_SPEED},
        {"direction", BV_DIRECTION}, {"friction", BV_FRICTION},
        {"gravity", BV_GRAVITY}, {"gravity_direction", BV_GRAVITY_DIR},
        {"sprite_index", BV_SPRITE_INDEX}, {"sprite_width", BV_SPRITE_WIDTH},
        {"sprite_height", BV_SPRITE_HEIGHT}, {"mask_index", BV_MASK_INDEX},
        {"image_index", BV_IMAGE_INDEX}, {"image_speed", BV_IMAGE_SPEED},
        {"image_number", BV_IMAGE_NUMBER}, {"image_xscale", BV_IMAGE_XSCALE},
        {"image_yscale", BV_IMAGE_YSCALE}, {"image_angle", BV_IMAGE_ANGLE},
        {"image_alpha", BV_IMAGE_ALPHA}, {"image_blend", BV_IMAGE_BLEND},
        {"depth", BV_DEPTH}, {"visible", BV_VISIBLE}, {"solid", BV_SOLID},
        {"persistent", BV_PERSISTENT},
        {"bbox_left", BV_BBOX_LEFT}, {"bbox_right", BV_BBOX_RIGHT},
        {"bbox_top", BV_BBOX_TOP}, {"bbox_bottom", BV_BBOX_BOTTOM},
        {"id", BV_ID}, {"object_index", BV_OBJECT_INDEX}, {"alarm", BV_ALARM},
        {"room", BV_ROOM}, {"room_width", BV_ROOM_WIDTH}, {"room_height", BV_ROOM_HEIGHT},
        {"room_speed", BV_ROOM_SPEED},
        {"view_enabled", BV_VIEW_ENABLED}, {"view_current", BV_VIEW_CURRENT},
        {"view_visible", BV_VIEW_VISIBLE}, {"view_xview", BV_VIEW_XVIEW},
        {"view_yview", BV_VIEW_YVIEW}, {"view_wview", BV_VIEW_WVIEW},
        {"view_hview", BV_VIEW_HVIEW}, {"view_xport", BV_VIEW_XPORT},
        {"view_yport", BV_VIEW_YPORT}, {"view_wport", BV_VIEW_WPORT},
        {"view_hport", BV_VIEW_HPORT}, {"view_hborder", BV_VIEW_HBORDER},
        {"view_vborder", BV_VIEW_VBORDER}, {"view_object", BV_VIEW_OBJECT},
        {"background_visible", BV_BG_VISIBLE}, {"background_index", BV_BG_INDEX},
        {"background_x", BV_BG_X}, {"background_y", BV_BG_Y},
        {"background_hspeed", BV_BG_HSPEED}, {"background_vspeed", BV_BG_VSPEED},
        {"background_xscale", BV_BG_XSCALE}, {"background_yscale", BV_BG_YSCALE},
        {"background_alpha", BV_BG_ALPHA}, {"background_color", BV_BG_COLOR},
        {"mouse_x", BV_MOUSE_X}, {"mouse_y", BV_MOUSE_Y},
        {"keyboard_string", BV_KEYBOARD_STRING},
        {"os_type", BV_OS_TYPE}, {"os_device", BV_OS_DEVICE}, {"os_browser", BV_OS_BROWSER},
        {"working_directory", BV_WORKING_DIR}, {"program_directory", BV_PROGRAM_DIR},
        {"async_load", BV_ASYNC_LOAD},
        {"argument0", BV_ARG0}, {"argument1", BV_ARG1}, {"argument2", BV_ARG2},
        {"argument3", BV_ARG3}, {"argument4", BV_ARG4}, {"argument5", BV_ARG5},
        {"argument6", BV_ARG6}, {"argument7", BV_ARG7}, {"argument_count", BV_ARG_COUNT}
    };
    var_builtin_id.clear();
    for (int32_t i = 0; i < (int32_t)wad.var_names.size(); i++) {
        auto it = name_to_bv.find(wad.var_names[i]);
        if (it != name_to_bv.end()) var_builtin_id[i] = it->second;
    }
}

static inline void sync_polar_from_hv(Instance* t) {
    t->speed = std::sqrt(t->hspeed * t->hspeed + t->vspeed * t->vspeed);
    if (t->speed > 1e-9) {
        double deg = std::atan2(-t->vspeed, t->hspeed) * 180.0 / 3.14159265358979323846;
        if (deg < 0) deg += 360.0;
        t->direction = deg;
    }
}

static inline void sync_hv_from_polar(Instance* t) {
    double rad = t->direction * 3.14159265358979323846 / 180.0;
    t->hspeed = std::cos(rad) * t->speed;
    t->vspeed = -std::sin(rad) * t->speed;
}

GmlValue Engine::get_builtin_var(int b_id, int64_t arr_idx, Instance* t) {
    int idx = (arr_idx >= 0) ? (int)arr_idx : 0;
    switch (b_id) {
        case BV_X: return t ? t->x : 0.0;
        case BV_Y: return t ? t->y : 0.0;
        case BV_XPREV: return t ? t->xprevious : 0.0;
        case BV_YPREV: return t ? t->yprevious : 0.0;
        case BV_XSTART: return t ? t->xstart : 0.0;
        case BV_YSTART: return t ? t->ystart : 0.0;
        case BV_HSPEED: return t ? t->hspeed : 0.0;
        case BV_VSPEED: return t ? t->vspeed : 0.0;
        case BV_SPEED: return t ? t->speed : 0.0;
        case BV_DIRECTION: return t ? t->direction : 0.0;
        case BV_FRICTION: return t ? t->friction : 0.0;
        case BV_GRAVITY: return t ? t->gravity : 0.0;
        case BV_GRAVITY_DIR: return t ? t->gravity_direction : 270.0;
        case BV_SPRITE_INDEX: return t ? (double)t->sprite_index : -1.0;
        case BV_MASK_INDEX: return t ? (double)t->mask_index : -1.0;
        case BV_SPRITE_WIDTH:
            if (t && t->sprite_index >= 0 && t->sprite_index < (int32_t)wad.sprites.size())
                return (double)wad.sprites[t->sprite_index].width * t->image_xscale;
            return 0.0;
        case BV_SPRITE_HEIGHT:
            if (t && t->sprite_index >= 0 && t->sprite_index < (int32_t)wad.sprites.size())
                return (double)wad.sprites[t->sprite_index].height * t->image_yscale;
            return 0.0;
        case BV_IMAGE_INDEX: return t ? t->image_index : 0.0;
        case BV_IMAGE_SPEED: return t ? t->image_speed : 0.0;
        case BV_IMAGE_NUMBER:
            if (t && t->sprite_index >= 0 && t->sprite_index < (int32_t)wad.sprites.size())
                return (double)wad.sprites[t->sprite_index].tpag_indices.size();
            return 0.0;
        case BV_IMAGE_XSCALE: return t ? t->image_xscale : 1.0;
        case BV_IMAGE_YSCALE: return t ? t->image_yscale : 1.0;
        case BV_IMAGE_ANGLE: return t ? t->image_angle : 0.0;
        case BV_IMAGE_ALPHA: return t ? t->image_alpha : 1.0;
        case BV_IMAGE_BLEND: return t ? (double)t->image_blend : (double)0xFFFFFF;
        case BV_DEPTH: return t ? (double)t->depth : 0.0;
        case BV_VISIBLE: return t ? (t->visible ? 1.0 : 0.0) : 0.0;
        case BV_SOLID: return t ? (t->solid ? 1.0 : 0.0) : 0.0;
        case BV_PERSISTENT: return t ? (t->persistent ? 1.0 : 0.0) : 0.0;
        case BV_BBOX_LEFT: case BV_BBOX_RIGHT: case BV_BBOX_TOP: case BV_BBOX_BOTTOM: {
            if (!t) return 0.0;
            double l, tp, r, b;
            get_bbox(*t, t->x, t->y, l, tp, r, b);
            if (b_id == BV_BBOX_LEFT) return l;
            if (b_id == BV_BBOX_RIGHT) return r;
            if (b_id == BV_BBOX_TOP) return tp;
            return b;
        }
        case BV_ID: return t ? (double)t->id : -4.0;
        case BV_OBJECT_INDEX: return t ? (double)t->object_index : -1.0;
        case BV_ALARM: return (t && idx >= 0 && idx < 12) ? (double)t->alarm[idx] : -1.0;
        case BV_ROOM: return (double)current_room;
        case BV_ROOM_WIDTH: return (double)room_width;
        case BV_ROOM_HEIGHT: return (double)room_height;
        case BV_ROOM_SPEED: return (double)room_speed;
        case BV_VIEW_ENABLED: return view_enabled ? 1.0 : 0.0;
        case BV_VIEW_CURRENT: return (double)view_current;
        case BV_VIEW_VISIBLE: return (idx >= 0 && idx < 8) ? (views[idx].visible ? 1.0 : 0.0) : 0.0;
        case BV_VIEW_XVIEW: return (idx >= 0 && idx < 8) ? views[idx].xview : 0.0;
        case BV_VIEW_YVIEW: return (idx >= 0 && idx < 8) ? views[idx].yview : 0.0;
        case BV_VIEW_WVIEW: return (idx >= 0 && idx < 8) ? views[idx].wview : 1024.0;
        case BV_VIEW_HVIEW: return (idx >= 0 && idx < 8) ? views[idx].hview : 768.0;
        case BV_VIEW_XPORT: return (idx >= 0 && idx < 8) ? (double)views[idx].xport : 0.0;
        case BV_VIEW_YPORT: return (idx >= 0 && idx < 8) ? (double)views[idx].yport : 0.0;
        case BV_VIEW_WPORT: return (idx >= 0 && idx < 8) ? (double)views[idx].wport : 1024.0;
        case BV_VIEW_HPORT: return (idx >= 0 && idx < 8) ? (double)views[idx].hport : 768.0;
        case BV_VIEW_HBORDER: return (idx >= 0 && idx < 8) ? (double)views[idx].hborder : 0.0;
        case BV_VIEW_VBORDER: return (idx >= 0 && idx < 8) ? (double)views[idx].vborder : 0.0;
        case BV_VIEW_OBJECT: return (idx >= 0 && idx < 8) ? (double)views[idx].object : -1.0;
        case BV_BG_VISIBLE: return (idx >= 0 && idx < 8) ? (bgs[idx].visible ? 1.0 : 0.0) : 0.0;
        case BV_BG_INDEX: return (idx >= 0 && idx < 8) ? (double)bgs[idx].index : -1.0;
        case BV_BG_X: return (idx >= 0 && idx < 8) ? bgs[idx].x : 0.0;
        case BV_BG_Y: return (idx >= 0 && idx < 8) ? bgs[idx].y : 0.0;
        case BV_BG_HSPEED: return (idx >= 0 && idx < 8) ? bgs[idx].hspeed : 0.0;
        case BV_BG_VSPEED: return (idx >= 0 && idx < 8) ? bgs[idx].vspeed : 0.0;
        case BV_BG_XSCALE: return (idx >= 0 && idx < 8) ? bgs[idx].xscale : 1.0;
        case BV_BG_YSCALE: return (idx >= 0 && idx < 8) ? bgs[idx].yscale : 1.0;
        case BV_BG_ALPHA: return (idx >= 0 && idx < 8) ? bgs[idx].alpha : 1.0;
        case BV_BG_COLOR: return (double)room_bg_color;
        case BV_MOUSE_X: return (double)input.mouse_room_x;
        case BV_MOUSE_Y: return (double)input.mouse_room_y;
        case BV_KEYBOARD_STRING: return GmlValue(keyboard_string);
        case BV_OS_TYPE: return 0.0; // os_windows (ensures desktop controls & full UI enabled!)
        case BV_OS_DEVICE: return -1.0;
        case BV_OS_BROWSER: return -1.0; // browser_not_a_browser
        case BV_WORKING_DIR: return GmlValue(vfs.save_root + "/");
        case BV_PROGRAM_DIR: return GmlValue(vfs.data_root + "/");
        case BV_ASYNC_LOAD: return (double)async_load_map;
        default: return 0.0;
    }
}

static inline uint32_t gml_color_vm(double d) {
    int64_t v = (int64_t)std::llround(d);
    if (v < 0) return 0xFFFFFFu;
    return (uint32_t)(v & 0xFFFFFFu);
}

void Engine::set_builtin_var(int b_id, int64_t arr_idx, const GmlValue& val, Instance* t) {
    int idx = (arr_idx >= 0) ? (int)arr_idx : 0;
    double d = val.as_real();
    switch (b_id) {
        case BV_X: if (t) t->x = d; break;
        case BV_Y: if (t) t->y = d; break;
        case BV_XPREV: if (t) t->xprevious = d; break;
        case BV_YPREV: if (t) t->yprevious = d; break;
        case BV_XSTART: if (t) t->xstart = d; break;
        case BV_YSTART: if (t) t->ystart = d; break;
        case BV_HSPEED: if (t) { t->hspeed = d; sync_polar_from_hv(t); } break;
        case BV_VSPEED: if (t) { t->vspeed = d; sync_polar_from_hv(t); } break;
        case BV_SPEED: if (t) { t->speed = d; sync_hv_from_polar(t); } break;
        case BV_DIRECTION: if (t) { t->direction = d; sync_hv_from_polar(t); } break;
        case BV_FRICTION: if (t) t->friction = d; break;
        case BV_GRAVITY: if (t) t->gravity = d; break;
        case BV_GRAVITY_DIR: if (t) t->gravity_direction = d; break;
        case BV_SPRITE_INDEX: if (t) t->sprite_index = (int32_t)d; break;
        case BV_MASK_INDEX: if (t) t->mask_index = (int32_t)d; break;
        case BV_IMAGE_INDEX: if (t) t->image_index = d; break;
        case BV_IMAGE_SPEED: if (t) t->image_speed = d; break;
        case BV_IMAGE_XSCALE: if (t) t->image_xscale = d; break;
        case BV_IMAGE_YSCALE: if (t) t->image_yscale = d; break;
        case BV_IMAGE_ANGLE: if (t) t->image_angle = d; break;
        case BV_IMAGE_ALPHA: if (t) t->image_alpha = d; break;
        case BV_IMAGE_BLEND: if (t) t->image_blend = gml_color_vm(d); break;
        case BV_DEPTH: if (t) t->depth = (int32_t)d; break;
        case BV_VISIBLE: if (t) t->visible = val.as_bool(); break;
        case BV_SOLID: if (t) t->solid = val.as_bool(); break;
        case BV_PERSISTENT: if (t) t->persistent = val.as_bool(); break;
        case BV_ALARM: if (t && idx >= 0 && idx < 12) t->alarm[idx] = (int32_t)std::round(d); break;
        case BV_ROOM: next_room = (int32_t)d; break;
        case BV_ROOM_SPEED: room_speed = std::max(1, (int32_t)d); break;
        case BV_VIEW_ENABLED: view_enabled = val.as_bool(); break;
        case BV_VIEW_VISIBLE: if (idx >= 0 && idx < 8) views[idx].visible = val.as_bool(); break;
        case BV_VIEW_XVIEW: if (idx >= 0 && idx < 8) views[idx].xview = d; break;
        case BV_VIEW_YVIEW: if (idx >= 0 && idx < 8) views[idx].yview = d; break;
        case BV_VIEW_WVIEW: if (idx >= 0 && idx < 8) views[idx].wview = d; break;
        case BV_VIEW_HVIEW: if (idx >= 0 && idx < 8) views[idx].hview = d; break;
        case BV_VIEW_XPORT: if (idx >= 0 && idx < 8) views[idx].xport = (int32_t)d; break;
        case BV_VIEW_YPORT: if (idx >= 0 && idx < 8) views[idx].yport = (int32_t)d; break;
        case BV_VIEW_WPORT: if (idx >= 0 && idx < 8) views[idx].wport = (int32_t)d; break;
        case BV_VIEW_HPORT: if (idx >= 0 && idx < 8) views[idx].hport = (int32_t)d; break;
        case BV_VIEW_HBORDER: if (idx >= 0 && idx < 8) views[idx].hborder = (int32_t)d; break;
        case BV_VIEW_VBORDER: if (idx >= 0 && idx < 8) views[idx].vborder = (int32_t)d; break;
        case BV_VIEW_OBJECT: if (idx >= 0 && idx < 8) views[idx].object = (int32_t)d; break;
        case BV_BG_VISIBLE: if (idx >= 0 && idx < 8) bgs[idx].visible = val.as_bool(); break;
        case BV_BG_INDEX: if (idx >= 0 && idx < 8) bgs[idx].index = (int32_t)d; break;
        case BV_BG_X: if (idx >= 0 && idx < 8) bgs[idx].x = d; break;
        case BV_BG_Y: if (idx >= 0 && idx < 8) bgs[idx].y = d; break;
        case BV_BG_HSPEED: if (idx >= 0 && idx < 8) bgs[idx].hspeed = d; break;
        case BV_BG_VSPEED: if (idx >= 0 && idx < 8) bgs[idx].vspeed = d; break;
        case BV_BG_XSCALE: if (idx >= 0 && idx < 8) bgs[idx].xscale = d; break;
        case BV_BG_YSCALE: if (idx >= 0 && idx < 8) bgs[idx].yscale = d; break;
        case BV_BG_ALPHA: if (idx >= 0 && idx < 8) bgs[idx].alpha = d; break;
        case BV_BG_COLOR: room_bg_color = gml_color_vm(d); break;
        case BV_KEYBOARD_STRING: keyboard_string = val.as_string(); break;
        default: break;
    }
}

Instance* Engine::resolve_target(int32_t inst_type, Instance* self, Instance* other) {
    if (inst_type == -1) return self;
    if (inst_type == -2) return other ? other : self;
    if (inst_type >= 100000) return find_instance_by_id(inst_type);
    if (inst_type >= 0) {
        for (auto& inst : instances) {
            if (!inst.destroyed && inst.active && wad.is_object_or_descendant(inst.object_index, inst_type))
                return &inst;
        }
    }
    return self;
}

GmlValue Engine::get_var(int32_t var_id, int32_t inst_type, int64_t arr_idx,
                         Instance* self, Instance* other,
                         std::unordered_map<int32_t, VarSlot>& locals) {
    if (inst_type == -7) { // local
        auto it = locals.find(var_id);
        return (it != locals.end()) ? it->second.get(arr_idx) : GmlValue(0.0);
    }
    if (inst_type == -5) { // global
        auto it = globals.find(var_id);
        return (it != globals.end()) ? it->second.get(arr_idx) : GmlValue(0.0);
    }
    auto bit = var_builtin_id.find(var_id);
    if (bit != var_builtin_id.end()) {
        int b = bit->second;
        if (b >= BV_ARG0 && b <= BV_ARG_COUNT) {
            auto it = locals.find(var_id);
            return (it != locals.end()) ? it->second.get(arr_idx) : GmlValue(0.0);
        }
        Instance* tgt = resolve_target(inst_type, self, other);
        return get_builtin_var(b, arr_idx, tgt);
    }
    Instance* tgt = resolve_target(inst_type, self, other);
    if (!tgt) return GmlValue(0.0);
    auto it = tgt->vars.find(var_id);
    return (it != tgt->vars.end()) ? it->second.get(arr_idx) : GmlValue(0.0);
}

void Engine::set_var(int32_t var_id, int32_t inst_type, int64_t arr_idx, const GmlValue& val,
                     Instance* self, Instance* other,
                     std::unordered_map<int32_t, VarSlot>& locals) {
    if (inst_type == -7) {
        locals[var_id].set(val, arr_idx);
        return;
    }
    if (inst_type == -5) {
        globals[var_id].set(val, arr_idx);
        return;
    }
    auto bit = var_builtin_id.find(var_id);
    if (bit != var_builtin_id.end()) {
        int b = bit->second;
        if (b >= BV_ARG0 && b <= BV_ARG_COUNT) {
            locals[var_id].set(val, arr_idx);
            return;
        }
        if (inst_type >= 0 && inst_type < 100000) {
            for (auto& inst : instances) {
                if (!inst.destroyed && inst.active && wad.is_object_or_descendant(inst.object_index, inst_type))
                    set_builtin_var(b, arr_idx, val, &inst);
            }
            return;
        }
        Instance* tgt = resolve_target(inst_type, self, other);
        set_builtin_var(b, arr_idx, val, tgt);
        return;
    }
    if (inst_type >= 0 && inst_type < 100000) {
        for (auto& inst : instances) {
            if (!inst.destroyed && inst.active && wad.is_object_or_descendant(inst.object_index, inst_type))
                inst.vars[var_id].set(val, arr_idx);
        }
        return;
    }
    Instance* tgt = resolve_target(inst_type, self, other);
    if (tgt) tgt->vars[var_id].set(val, arr_idx);
}

GmlValue Engine::call_function(int32_t func_id, const std::vector<GmlValue>& args,
                               Instance* self, Instance* other) {
    if (func_id < 0 || func_id >= (int32_t)wad.func_names.size()) return 0.0;
    const std::string& fname = wad.func_names[func_id];
    auto sit = wad.script_by_name.find(fname);
    if (sit != wad.script_by_name.end()) {
        GmlValue res = exec_code(sit->second, self, other, args);
        // Inject Nintendo Switch port & Vietnamese localization credit into the scrolling Credits list
        if (fname == "scrCredits_CreditAddLine" && args.size() >= 2 && args[0].as_string() == "SPOILER ALERT") {
            std::vector<GmlValue> sp_args = { GmlValue(" "), GmlValue(3.0) };
            std::vector<GmlValue> hdr_args = { GmlValue("NINTENDO SWITCH PORT"), GmlValue(3.0) };
            std::vector<GmlValue> by_args = { GmlValue("PORT BY BONANO"), GmlValue(4.0) };
            exec_code(sit->second, self, other, sp_args);
            exec_code(sit->second, self, other, hdr_args);
            exec_code(sit->second, self, other, by_args);
            if (wad.vi_mode) {
                std::vector<GmlValue> vh_hdr = { GmlValue("VIỆT HÓA BỞI BONANO"), GmlValue(3.0) };
                std::vector<GmlValue> vh_sub = { GmlValue("VÀ ĐƯỢC TÀI TRỢ BỞI TOPO SHOP."), GmlValue(4.0) };
                exec_code(sit->second, self, other, sp_args);
                exec_code(sit->second, self, other, vh_hdr);
                exec_code(sit->second, self, other, vh_sub);
            }
        }
        return res;
    }
    return call_builtin(fname, args, self, other);
}

GmlValue Engine::exec_code(int32_t code_id, Instance* self, Instance* other,
                           const std::vector<GmlValue>& args) {
    if (code_id < 0 || code_id >= (int32_t)wad.codes.size()) return 0.0;
    const WadCode& code = wad.codes[code_id];
    if (code.bytecode.empty()) return 0.0;

    std::unordered_map<int32_t, VarSlot> locals;
    // Bind argument0..argument7 & argument_count into locals
    for (int32_t i = 0; i < (int32_t)wad.var_names.size(); i++) {
        auto bit = var_builtin_id.find(i);
        if (bit != var_builtin_id.end()) {
            int b = bit->second;
            if (b >= BV_ARG0 && b <= BV_ARG7) {
                size_t ai = (size_t)(b - BV_ARG0);
                if (ai < args.size()) locals[i].set(args[ai]);
            } else if (b == BV_ARG_COUNT) {
                locals[i].set(GmlValue((double)args.size()));
            }
        }
    }

    std::vector<GmlValue> stack;
    stack.reserve(64);

    struct EnvFrame {
        std::vector<int32_t> target_ids;
        size_t idx = 0;
        Instance* prev_self = nullptr;
        Instance* prev_other = nullptr;
        uint32_t end_ip = 0;
    };
    std::vector<EnvFrame> env_stack;

    Instance* active_self = self;
    Instance* active_other = other;

    const uint8_t* bc = code.bytecode.data();
    const uint32_t bc_len = code.length;
    uint32_t ip = 0;
    uint32_t guard = 0;

    auto pop_val = [&]() -> GmlValue {
        if (stack.empty()) return 0.0;
        GmlValue v = std::move(stack.back());
        stack.pop_back();
        return v;
    };

    while (ip + 4 <= bc_len && ++guard < 2000000) {
        uint32_t instr_file_off = code.file_offset + ip;
        uint32_t word;
        std::memcpy(&word, bc + ip, 4);
        uint8_t op = (uint8_t)((word >> 24) & 0xFF);
        uint8_t t1 = (uint8_t)((word >> 16) & 0x0F);
        uint8_t t2 = (uint8_t)((word >> 20) & 0x0F);
        ip += 4;

        switch (op) {
            case 0x03: { // Conv
                GmlValue v = pop_val();
                if (t2 == 0x5) stack.push_back(std::move(v)); // Variable: preserve STRING or REAL
                else if (t2 == 0x6) stack.push_back(GmlValue(v.as_string()));
                else if (t2 == 0x4) stack.push_back(GmlValue(v.as_bool()));
                else stack.push_back(GmlValue(v.as_real()));
                break;
            }
            case 0x04: { GmlValue b = pop_val(), a = pop_val(); stack.push_back(a.as_real() * b.as_real()); break; }
            case 0x05: { GmlValue b = pop_val(), a = pop_val(); double bv = b.as_real(); stack.push_back(bv != 0.0 ? a.as_real() / bv : 0.0); break; }
            case 0x06: { GmlValue b = pop_val(), a = pop_val(); int64_t bv = (int64_t)b.as_real(); stack.push_back(bv != 0 ? (double)((int64_t)a.as_real() / bv) : 0.0); break; }
            case 0x07: { GmlValue b = pop_val(), a = pop_val(); double bv = b.as_real(); stack.push_back(bv != 0.0 ? std::fmod(a.as_real(), bv) : 0.0); break; }
            case 0x08: { // Add
                GmlValue b = pop_val(), a = pop_val();
                if (a.type == GmlValue::STRING || b.type == GmlValue::STRING)
                    stack.push_back(GmlValue(a.as_string() + b.as_string()));
                else
                    stack.push_back(a.as_real() + b.as_real());
                break;
            }
            case 0x09: { GmlValue b = pop_val(), a = pop_val(); stack.push_back(a.as_real() - b.as_real()); break; }
            case 0x0A: { GmlValue b = pop_val(), a = pop_val(); if (t1 == 0x4) stack.push_back(a.as_bool() && b.as_bool()); else stack.push_back((double)(a.as_int() & b.as_int())); break; }
            case 0x0B: { GmlValue b = pop_val(), a = pop_val(); if (t1 == 0x4) stack.push_back(a.as_bool() || b.as_bool()); else stack.push_back((double)(a.as_int() | b.as_int())); break; }
            case 0x0C: { GmlValue b = pop_val(), a = pop_val(); stack.push_back((double)(a.as_int() ^ b.as_int())); break; }
            case 0x0D: { GmlValue a = pop_val(); stack.push_back(-a.as_real()); break; }
            case 0x0E: { GmlValue a = pop_val(); if (t1 == 0x4) stack.push_back(!a.as_bool()); else stack.push_back((double)(~a.as_int())); break; }
            case 0x0F: { GmlValue b = pop_val(), a = pop_val(); stack.push_back((double)(a.as_int() << b.as_int())); break; }
            case 0x10: { GmlValue b = pop_val(), a = pop_val(); stack.push_back((double)(a.as_int() >> b.as_int())); break; }
            case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: { // Cmp
                GmlValue b = pop_val(), a = pop_val();
                bool res = false;
                if (a.type == GmlValue::STRING && b.type == GmlValue::STRING) {
                    if (op == 0x11) res = a.str < b.str;
                    else if (op == 0x12) res = a.str <= b.str;
                    else if (op == 0x13) res = a.str == b.str;
                    else if (op == 0x14) res = a.str != b.str;
                    else if (op == 0x15) res = a.str >= b.str;
                    else if (op == 0x16) res = a.str > b.str;
                } else {
                    double av = a.as_real(), bv = b.as_real();
                    if (op == 0x11) res = av < bv;
                    else if (op == 0x12) res = av <= bv;
                    else if (op == 0x13) res = std::fabs(av - bv) < 1e-9;
                    else if (op == 0x14) res = std::fabs(av - bv) >= 1e-9;
                    else if (op == 0x15) res = av >= bv;
                    else if (op == 0x16) res = av > bv;
                }
                stack.push_back(GmlValue(res));
                break;
            }
            case 0x82: { // Dup
                uint8_t extra = (uint8_t)(word & 0xFF);
                size_t cnt = (size_t)extra + 1;
                if (stack.size() >= cnt) {
                    size_t base = stack.size() - cnt;
                    for (size_t k = 0; k < cnt; k++) stack.push_back(stack[base + k]);
                }
                break;
            }
            case 0x9D: { // Ret
                return pop_val();
            }
            case 0x9E: { // Exit
                return GmlValue(0.0);
            }
            case 0x9F: { // Popz
                pop_val();
                break;
            }
            case 0xB7: { // B
                int32_t rel = (int32_t)(word & 0x007FFFFF);
                if (rel & 0x00400000) rel |= ~0x007FFFFF;
                ip = (uint32_t)((int32_t)(ip - 4) + rel * 4);
                break;
            }
            case 0xB8: { // Bt
                int32_t rel = (int32_t)(word & 0x007FFFFF);
                if (rel & 0x00400000) rel |= ~0x007FFFFF;
                if (pop_val().as_bool()) ip = (uint32_t)((int32_t)(ip - 4) + rel * 4);
                break;
            }
            case 0xB9: { // Bf
                int32_t rel = (int32_t)(word & 0x007FFFFF);
                if (rel & 0x00400000) rel |= ~0x007FFFFF;
                if (!pop_val().as_bool()) ip = (uint32_t)((int32_t)(ip - 4) + rel * 4);
                break;
            }
            case 0xBB: { // PushEnv (with)
                int32_t rel = (int32_t)(word & 0x007FFFFF);
                if (rel & 0x00400000) rel |= ~0x007FFFFF;
                uint32_t end_ip = (uint32_t)((int32_t)(ip - 4) + rel * 4);
                int32_t target = pop_val().as_int();
                EnvFrame ef;
                ef.prev_self = active_self;
                ef.prev_other = active_other;
                ef.end_ip = end_ip;
                if (target == -1) {
                    if (active_self) ef.target_ids.push_back(active_self->id);
                } else if (target == -2) {
                    if (active_other) ef.target_ids.push_back(active_other->id);
                } else if (target == -3) { // all
                    for (auto& inst : instances) if (!inst.destroyed && inst.active) ef.target_ids.push_back(inst.id);
                } else if (target >= 100000) {
                    if (find_instance_by_id(target)) ef.target_ids.push_back(target);
                } else if (target >= 0) {
                    for (auto& inst : instances) {
                        if (!inst.destroyed && inst.active && wad.is_object_or_descendant(inst.object_index, target))
                            ef.target_ids.push_back(inst.id);
                    }
                }
                if (ef.target_ids.empty()) {
                    ip = end_ip;
                } else {
                    active_other = active_self;
                    active_self = find_instance_by_id(ef.target_ids[0]);
                    ef.idx = 1;
                    env_stack.push_back(std::move(ef));
                }
                break;
            }
            case 0xBC: { // PopEnv
                int32_t rel = (int32_t)(word & 0x007FFFFF);
                if (rel & 0x00400000) rel |= ~0x007FFFFF;
                bool is_drop = (word & 0x00800000) != 0;
                if (!env_stack.empty()) {
                    EnvFrame& ef = env_stack.back();
                    if (!is_drop) {
                        Instance* nxt = nullptr;
                        while (ef.idx < ef.target_ids.size()) {
                            nxt = find_instance_by_id(ef.target_ids[ef.idx++]);
                            if (nxt && !nxt->destroyed) break;
                            nxt = nullptr;
                        }
                        if (nxt) {
                            active_self = nxt;
                            ip = (uint32_t)((int32_t)(ip - 4) + rel * 4);
                            break;
                        }
                    }
                    active_self = ef.prev_self;
                    active_other = ef.prev_other;
                    env_stack.pop_back();
                }
                break;
            }
            case 0xC0: { // Push
                if (t1 == 0xF) { // Int16 inline
                    int16_t v = (int16_t)(word & 0xFFFF);
                    stack.push_back(GmlValue((double)v));
                } else if (t1 == 0x0) { // Double
                    double d; std::memcpy(&d, bc + ip, 8); ip += 8;
                    stack.push_back(GmlValue(d));
                } else if (t1 == 0x2) { // Int32
                    int32_t v; std::memcpy(&v, bc + ip, 4); ip += 4;
                    stack.push_back(GmlValue((double)v));
                } else if (t1 == 0x6) { // String index
                    uint32_t sid; std::memcpy(&sid, bc + ip, 4); ip += 4;
                    if (sid < wad.strings.size()) stack.push_back(GmlValue(wad.strings[sid]));
                    else stack.push_back(GmlValue(""));
                } else if (t1 == 0x5) { // Variable
                    int32_t inst_type = (int32_t)(int16_t)(word & 0xFFFF);
                    ip += 4;
                    auto pit = wad.var_patches.find(instr_file_off);
                    if (pit == wad.var_patches.end()) {
                        stack.push_back(GmlValue(0.0));
                        break;
                    }
                    int32_t vid = pit->second.id;
                    uint8_t rtype = pit->second.ref_type;
                    int64_t arr_idx = -1;
                    if (rtype == 0x00) { // Array [index] + instance on stack
                        arr_idx = (int64_t)pop_val().as_int();
                        inst_type = pop_val().as_int();
                    } else if (rtype == 0x80) { // Stacktop instance
                        inst_type = pop_val().as_int();
                    }
                    stack.push_back(get_var(vid, inst_type, arr_idx, active_self, active_other, locals));
                } else {
                    ip += 4;
                    stack.push_back(GmlValue(0.0));
                }
                break;
            }
            case 0x41: { // Pop
                if (t1 == 0xF) { // Swap top elements (rare)
                    if (stack.size() >= 2) std::swap(stack[stack.size()-1], stack[stack.size()-2]);
                    break;
                }
                int32_t inst_type = (int32_t)(int16_t)(word & 0xFFFF);
                ip += 4;
                auto pit = wad.var_patches.find(instr_file_off);
                GmlValue val;
                int64_t arr_idx = -1;
                if (pit != wad.var_patches.end()) {
                    int32_t vid = pit->second.id;
                    uint8_t rtype = pit->second.ref_type;
                    if (t1 != 0x5) {
                        // Compound assignment (e.g. arr[i] += x): stack is [inst, arr_idx, val(top)]
                        val = pop_val();
                        if (rtype == 0x00) {
                            arr_idx = (int64_t)pop_val().as_int();
                            inst_type = pop_val().as_int();
                        } else if (rtype == 0x80) {
                            inst_type = pop_val().as_int();
                        }
                    } else if (rtype == 0x00) { // Standard array: stack is [val, inst, arr_idx(top)]
                        arr_idx = (int64_t)pop_val().as_int();
                        inst_type = pop_val().as_int();
                        val = pop_val();
                    } else if (rtype == 0x80) { // Standard stacktop: stack is [val, inst(top)]
                        inst_type = pop_val().as_int();
                        val = pop_val();
                    } else {
                        val = pop_val();
                    }
                    set_var(vid, inst_type, arr_idx, val, active_self, active_other, locals);
                } else {
                    pop_val();
                }
                break;
            }
            case 0xDA: { // Call (BC13)
                uint16_t argc = (uint16_t)(word & 0xFFFF);
                ip += 4;
                std::vector<GmlValue> cargs(argc);
                for (uint16_t k = 0; k < argc; k++) cargs[k] = pop_val();
                auto fit = wad.func_patches.find(instr_file_off);
                GmlValue ret(0.0);
                if (fit != wad.func_patches.end()) {
                    ret = call_function(fit->second, cargs, active_self, active_other);
                }
                stack.push_back(std::move(ret));
                break;
            }
            default:
                break;
        }
    }
    return GmlValue(0.0);
}
