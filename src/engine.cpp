#include "vm.h"
#include <cmath>
#include <algorithm>
#include <cstdio>

bool Engine::init(const std::string& data_dir, const std::string& save_dir) {
    vfs.init(data_dir, save_dir);
    if (!wad.load(data_dir + "/data.win")) return false;
    wad.load_vi_strings(data_dir + "/vi_strings.txt");
    init_builtin_var_map();
    input.init();
    if (!renderer.init(wad)) return false;
    audio.init(wad, data_dir);

    async_load_map = next_ds_id++;
    ds_maps[async_load_map] = {};

    int32_t start_room = wad.room_order.empty() ? 0 : wad.room_order[0];
    load_room(start_room);
    // Fire Game Start (Other subtype 2) on initial instances
    std::vector<int32_t> init_ids;
    for (auto& inst : instances) init_ids.push_back(inst.id);
    for (int32_t id : init_ids) {
        if (Instance* ins = find_instance_by_id(id)) fire_event(ins, 7, 2);
    }
#ifdef __SWITCH__
    if (FILE* f = std::fopen("sdmc:/switch/spoiler_alert/debug.log", "a")) {
        int32_t init_a0 = -99;
        for (auto& i : instances) if (i.object_index == 0) init_a0 = i.alarm[0];
        std::fprintf(f, "Engine::init done! objInit.alarm[0]=%d next_room=%d\n", init_a0, next_room);
        std::fclose(f);
    }
#endif
    return true;
}

void Engine::shutdown() {
    vfs.gm_ini.close();
    vfs.fs_ini.close();
    audio.shutdown();
    renderer.shutdown();
}

Instance* Engine::find_instance_by_id(int32_t id) {
    for (auto& inst : instances) {
        if (inst.id == id && !inst.destroyed) return &inst;
    }
    return nullptr;
}

Instance* Engine::create_instance(double x, double y, int32_t obj_id, int32_t forced_id,
                                  double sx, double sy, uint32_t col, double rot, int32_t creation_code) {
    if (obj_id < 0 || obj_id >= (int32_t)wad.objects.size()) return nullptr;
    const WadObject& obj = wad.objects[obj_id];
    Instance inst;
    inst.id = (forced_id >= 0) ? forced_id : next_inst_id++;
    if (inst.id >= next_inst_id) next_inst_id = inst.id + 1;
    inst.object_index = obj_id;
    inst.x = inst.xprevious = inst.xstart = x;
    inst.y = inst.yprevious = inst.ystart = y;
    inst.sprite_index = obj.sprite_index;
    inst.mask_index = obj.mask_id;
    inst.visible = obj.visible;
    inst.solid = obj.solid;
    inst.depth = obj.depth;
    inst.persistent = obj.persistent;
    inst.image_xscale = sx;
    inst.image_yscale = sy;
    inst.image_blend = col & 0xFFFFFF;
    inst.image_angle = rot;
    instances.push_back(inst);
    int32_t new_id = inst.id;

    // Run Create event (type 0, subtype 0)
    if (Instance* p = find_instance_by_id(new_id)) {
        fire_event(p, 0, 0);
#ifdef __SWITCH__
        if (obj_id == 116) {
            if (FILE* f = std::fopen("sdmc:/switch/spoiler_alert/debug.log", "a")) {
                auto it = p->vars.find(705);
                double mis = (it != p->vars.end()) ? it->second.get(-1).as_real() : -999.0;
                std::fprintf(f, "objCursor Create done: room=%d spr=%d myItemSprite=%.0f destroyed=%d\n",
                    current_room, p->sprite_index, mis, (int)p->destroyed);
                std::fclose(f);
            }
        }
#endif
    }
    // Run room instance creation code if any
    if (creation_code >= 0) {
        if (Instance* p = find_instance_by_id(new_id)) {
            exec_code(creation_code, p, p);
        }
    }
    return find_instance_by_id(new_id);
}

void Engine::destroy_instance(Instance* inst) {
    if (!inst || inst->destroyed) return;
    fire_event(inst, 1, 0); // Destroy event
    inst->destroyed = true;
}

void Engine::cleanup_destroyed() {
    instances.erase(std::remove_if(instances.begin(), instances.end(),
        [](const Instance& i){ return i.destroyed; }), instances.end());
}

void Engine::fire_event_for_obj_hierarchy(Instance* inst, int32_t obj_id, int ev_type, int subtype, Instance* other) {
    int32_t cur = obj_id;
    int guard = 0;
    while (cur >= 0 && cur < (int32_t)wad.objects.size() && guard++ < 64) {
        const auto& evs = wad.objects[cur].events[ev_type];
        bool found = false;
        for (const auto& e : evs) {
            if (e.subtype == subtype) {
                exec_code(e.code_id, inst, other ? other : inst);
                found = true;
            }
        }
        if (found) return; // child overrides parent unless event_inherited()
        cur = wad.objects[cur].parent_id;
    }
}

void Engine::fire_event(Instance* inst, int ev_type, int subtype, Instance* other) {
    if (!inst || inst->destroyed || !inst->active) return;
    fire_event_for_obj_hierarchy(inst, inst->object_index, ev_type, subtype, other);
}

void Engine::load_room(int32_t room_id) {
    if (room_id < 0 || room_id >= (int32_t)wad.rooms.size()) return;
    // Fire Room End (Other subtype 5) on current instances
    if (current_room >= 0) {
        std::vector<int32_t> ids;
        for (auto& i : instances) if (!i.destroyed) ids.push_back(i.id);
        for (int32_t id : ids) {
            if (Instance* p = find_instance_by_id(id)) fire_event(p, 7, 5);
        }
    }

    // Keep persistent instances only
    std::deque<Instance> kept;
    for (auto& i : instances) {
        if (!i.destroyed && i.persistent) kept.push_back(std::move(i));
    }
    instances = std::move(kept);

    current_room = room_id;
    next_room = -1;
    restart_room_flag = false;

    const WadRoom& r = wad.rooms[room_id];
    room_width = r.width;
    room_height = r.height;
    room_speed = (r.speed > 0) ? r.speed : 30;
    room_bg_color = r.bg_color & 0xFFFFFF;
    room_draw_bg_color = r.draw_bg_color;
    view_enabled = (r.flags & 1) != 0;

    for (int i = 0; i < 8; i++) {
        bgs[i].visible = r.bgs[i].enabled;
        bgs[i].foreground = r.bgs[i].foreground;
        bgs[i].index = r.bgs[i].bg_id;
        bgs[i].x = r.bgs[i].x;
        bgs[i].y = r.bgs[i].y;
        bgs[i].tile_x = r.bgs[i].tile_x;
        bgs[i].tile_y = r.bgs[i].tile_y;
        bgs[i].hspeed = r.bgs[i].speed_x;
        bgs[i].vspeed = r.bgs[i].speed_y;
        bgs[i].xscale = 1.0; bgs[i].yscale = 1.0; bgs[i].alpha = 1.0;
        bgs[i].stretch = r.bgs[i].stretch;

        views[i].visible = r.views[i].enabled;
        views[i].xview = r.views[i].vx;
        views[i].yview = r.views[i].vy;
        views[i].wview = r.views[i].vw > 0 ? r.views[i].vw : room_width;
        views[i].hview = r.views[i].vh > 0 ? r.views[i].vh : room_height;
        views[i].xport = r.views[i].px;
        views[i].yport = r.views[i].py;
        views[i].wport = r.views[i].pw > 0 ? r.views[i].pw : 1024;
        views[i].hport = r.views[i].ph > 0 ? r.views[i].ph : 768;
        views[i].hborder = r.views[i].hborder;
        views[i].vborder = r.views[i].vborder;
        views[i].hspeed = r.views[i].hspeed;
        views[i].vspeed = r.views[i].vspeed;
        views[i].object = r.views[i].follow_obj;
    }

    // Apply any prior room_set_view_enabled / room_set_view overrides!
    auto oit = room_overrides.find(room_id);
    if (oit != room_overrides.end()) {
        if (oit->second.view_enabled_set) view_enabled = oit->second.view_enabled;
        for (int i = 0; i < 8; i++) {
            if (oit->second.view_set[i]) views[i] = oit->second.views[i];
        }
    }

    tiles = r.tiles;

    // Create all room instances (skip persistent instances already kept with the same inst_id)
    for (const auto& ri : r.instances) {
        if (ri.inst_id >= 0 && find_instance_by_id(ri.inst_id) != nullptr) continue;
        create_instance(ri.x, ri.y, ri.obj_id, ri.inst_id,
                        ri.scale_x, ri.scale_y, ri.color, ri.rotation, ri.creation_code);
    }

    // Room creation code
    if (r.creation_code >= 0) {
        Instance dummy;
        exec_code(r.creation_code, &dummy, &dummy);
    }

    // Room Start event (Other subtype 4)
    std::vector<int32_t> ids;
    for (auto& i : instances) if (!i.destroyed) ids.push_back(i.id);
    for (int32_t id : ids) {
        if (Instance* p = find_instance_by_id(id)) fire_event(p, 7, 4);
    }
    cleanup_destroyed();

    // Snap view immediately to followed object/instance on room entry
    if (view_enabled) {
        for (int i = 0; i < 8; i++) {
            if (!views[i].visible || views[i].object < 0) continue;
            for (auto& inst : instances) {
                if (inst.destroyed || !inst.active) continue;
                bool match = (views[i].object >= 100000)
                    ? (inst.id == views[i].object)
                    : wad.is_object_or_descendant(inst.object_index, views[i].object);
                if (match) {
                    double target_x = views[i].xview;
                    double target_y = views[i].yview;
                    if (inst.x < views[i].xview + views[i].hborder) target_x = inst.x - views[i].hborder;
                    if (inst.x > views[i].xview + views[i].wview - views[i].hborder) target_x = inst.x + views[i].hborder - views[i].wview;
                    if (inst.y < views[i].yview + views[i].vborder) target_y = inst.y - views[i].vborder;
                    if (inst.y > views[i].yview + views[i].hview - views[i].vborder) target_y = inst.y + views[i].vborder - views[i].hview;
                    views[i].xview = std::clamp(target_x, 0.0, std::max(0.0, (double)room_width - views[i].wview));
                    views[i].yview = std::clamp(target_y, 0.0, std::max(0.0, (double)room_height - views[i].hview));
                    break;
                }
            }
        }
    }
#ifdef __SWITCH__
    static int room_log_cnt = 0;
    if (room_log_cnt++ < 30) {
        if (FILE* f = std::fopen("sdmc:/switch/spoiler_alert/debug.log", "a")) {
            std::fprintf(f, "Room -> %d (%s) insts=%zu bg=0x%06X draw_bg=%d view=%d (%.0f,%.0f,%.0f,%.0f)\n",
                room_id, r.name.c_str(), instances.size(), room_bg_color, (int)room_draw_bg_color,
                (int)view_enabled, views[0].xview, views[0].yview, views[0].wview, views[0].hview);
            std::fclose(f);
        }
    }
#endif
}

void Engine::get_bbox(const Instance& inst, double x, double y, double& l, double& t, double& r, double& b) const {
    int32_t sid = (inst.mask_index >= 0) ? inst.mask_index : inst.sprite_index;
    if (sid < 0 || sid >= (int32_t)wad.sprites.size()) {
        l = r = x; t = b = y; return;
    }
    const WadSprite& sp = wad.sprites[sid];
    double x0 = (sp.bbox_left - sp.origin_x) * inst.image_xscale + x;
    double x1 = (sp.bbox_right + 1 - sp.origin_x) * inst.image_xscale + x;
    double y0 = (sp.bbox_top - sp.origin_y) * inst.image_yscale + y;
    double y1 = (sp.bbox_bottom + 1 - sp.origin_y) * inst.image_yscale + y;
    l = std::min(x0, x1); r = std::max(x0, x1);
    t = std::min(y0, y1); b = std::max(y0, y1);
}

bool Engine::bboxes_overlap(const Instance& a, double ax, double ay, const Instance& b) const {
    if (a.id == b.id || b.destroyed || !b.active) return false;
    double al, at, ar, ab, bl, bt, br, bb;
    get_bbox(a, ax, ay, al, at, ar, ab);
    get_bbox(b, b.x, b.y, bl, bt, br, bb);
    if (ar <= al || ab <= at || br <= bl || bb <= bt) return false;
    return al < br && ar > bl && at < bb && ab > bt;
}

bool Engine::point_in_instance(double px, double py, const Instance& b) const {
    if (b.destroyed || !b.active) return false;
    double bl, bt, br, bb;
    get_bbox(b, b.x, b.y, bl, bt, br, bb);
    return px >= bl && px < br && py >= bt && py < bb;
}

bool Engine::place_meeting(const Instance& self, double x, double y, int32_t target_obj, bool solid_only) const {
    for (const auto& inst : instances) {
        if (inst.id == self.id || inst.destroyed || !inst.active) continue;
        if (solid_only && !inst.solid) continue;
        if (target_obj == -3 || wad.is_object_or_descendant(inst.object_index, target_obj)) {
            if (bboxes_overlap(self, x, y, inst)) return true;
        }
    }
    return false;
}

bool Engine::position_meeting(double x, double y, int32_t target_obj) const {
    for (const auto& inst : instances) {
        if (inst.destroyed || !inst.active) continue;
        if (target_obj == -3 || wad.is_object_or_descendant(inst.object_index, target_obj)) {
            if (point_in_instance(x, y, inst)) return true;
        }
    }
    return false;
}

Instance* Engine::instance_place_ptr(const Instance& self, double x, double y, int32_t target_obj) const {
    for (const auto& inst : instances) {
        if (inst.id == self.id || inst.destroyed || !inst.active) continue;
        if (target_obj == -3 || wad.is_object_or_descendant(inst.object_index, target_obj)) {
            if (bboxes_overlap(self, x, y, inst)) return const_cast<Instance*>(&inst);
        }
    }
    return nullptr;
}

void Engine::move_contact_solid(Instance& self, double dir_deg, double maxdist) {
    if (maxdist <= 0) maxdist = 1000.0;
    double rad = dir_deg * 3.14159265358979323846 / 180.0;
    double dx = std::cos(rad), dy = -std::sin(rad);
    for (int i = 1; i <= (int)maxdist; i++) {
        if (place_meeting(self, self.x + dx, self.y + dy, -3, true)) break;
        self.x += dx; self.y += dy;
    }
}

void Engine::move_outside_solid(Instance& self, double dir_deg, double maxdist) {
    if (maxdist <= 0) maxdist = 1000.0;
    double rad = dir_deg * 3.14159265358979323846 / 180.0;
    double dx = std::cos(rad), dy = -std::sin(rad);
    for (int i = 0; i < (int)maxdist; i++) {
        if (!place_meeting(self, self.x, self.y, -3, true)) break;
        self.x += dx; self.y += dy;
    }
}

void Engine::move_outside_all(Instance& self, double dir_deg, double maxdist) {
    if (maxdist <= 0) maxdist = 1000.0;
    double rad = dir_deg * 3.14159265358979323846 / 180.0;
    double dx = std::cos(rad), dy = -std::sin(rad);
    for (int i = 0; i < (int)maxdist; i++) {
        if (!place_meeting(self, self.x, self.y, -3, false)) break;
        self.x += dx; self.y += dy;
    }
}

void Engine::step_frame() {
    // Poll Switch inputs mapped to current view
    double vx = 0, vy = 0, vw = (double)room_width, vh = (double)room_height;
    if (view_enabled && views[0].visible) {
        vx = views[0].xview; vy = views[0].yview; vw = views[0].wview; vh = views[0].hview;
    }
    input.poll((int)vx, (int)vy, (int)vw, (int)vh, renderer.screen_width(), renderer.screen_height());
    if (input.should_exit) { running = false; return; }

    // Scroll backgrounds
    for (int i = 0; i < 8; i++) {
        if (bgs[i].visible) {
            bgs[i].x += bgs[i].hspeed;
            bgs[i].y += bgs[i].vspeed;
        }
    }

    auto collect_ids = [&]() {
        std::vector<int32_t> ids;
        ids.reserve(instances.size());
        for (auto& i : instances) if (!i.destroyed && i.active) ids.push_back(i.id);
        return ids;
    };

    // 1. Begin Step (ev 3, sub 1)
    for (int32_t id : collect_ids()) {
        if (Instance* p = find_instance_by_id(id)) fire_event(p, 3, 1);
    }

    // 2. Alarms (ev 2, sub 0..11)
    for (int32_t id : collect_ids()) {
        Instance* p = find_instance_by_id(id);
        if (!p || !p->active) continue;
        for (int a = 0; a < 12; a++) {
            if (p->alarm[a] >= 0) {
                p->alarm[a]--;
                if (p->alarm[a] <= 0) {
                    p->alarm[a] = -1;
                    fire_event(p, 2, a);
                    p = find_instance_by_id(id);
                    if (!p) break;
                }
            }
        }
    }

    // 3. Keyboard (ev 5) & KeyPress (ev 9) & Mouse (ev 6)
    for (int32_t id : collect_ids()) {
        Instance* p = find_instance_by_id(id);
        if (!p || !p->active) continue;
        int32_t cur_obj = p->object_index;
        if (cur_obj < 0 || cur_obj >= (int32_t)wad.objects.size()) continue;

        // Check mouse events on hierarchy
        for (int sub : {0, 1, 4, 5, 7, 53, 54, 56, 57}) {
            bool trig = false;
            if (sub == 0) trig = input.mouse_down(1) && point_in_instance(input.mouse_room_x, input.mouse_room_y, *p);
            else if (sub == 1) trig = input.mouse_down(2) && point_in_instance(input.mouse_room_x, input.mouse_room_y, *p);
            else if (sub == 4) trig = input.mouse_pressed(1) && point_in_instance(input.mouse_room_x, input.mouse_room_y, *p);
            else if (sub == 5) trig = input.mouse_pressed(2) && point_in_instance(input.mouse_room_x, input.mouse_room_y, *p);
            else if (sub == 7) trig = input.mouse_released(1) && point_in_instance(input.mouse_room_x, input.mouse_room_y, *p);
            else if (sub == 53) trig = input.mouse_pressed(1);
            else if (sub == 54) trig = input.mouse_pressed(2);
            else if (sub == 56) trig = input.mouse_released(1);
            else if (sub == 57) trig = input.mouse_released(2);
            if (trig) {
                fire_event(p, 6, sub);
                p = find_instance_by_id(id);
                if (!p) break;
            }
        }
        if (!p) continue;

        // Keyboard / KeyPress events defined on object or parents
        int32_t o = p->object_index;
        int g = 0;
        while (o >= 0 && o < (int32_t)wad.objects.size() && g++ < 32) {
            for (const auto& ev : wad.objects[o].events[5]) {
                if (input.key_down(ev.subtype)) {
                    exec_code(ev.code_id, p, p);
                    p = find_instance_by_id(id);
                    if (!p) break;
                }
            }
            if (!p) break;
            for (const auto& ev : wad.objects[o].events[9]) {
                if (input.key_pressed(ev.subtype)) {
                    exec_code(ev.code_id, p, p);
                    p = find_instance_by_id(id);
                    if (!p) break;
                }
            }
            if (!p) break;
            o = wad.objects[o].parent_id;
        }
    }

    // 4. Normal Step (ev 3, sub 0)
    for (int32_t id : collect_ids()) {
        if (Instance* p = find_instance_by_id(id)) fire_event(p, 3, 0);
    }

    // 5. Kinematics & Animation update
    for (int32_t id : collect_ids()) {
        Instance* p = find_instance_by_id(id);
        if (!p || !p->active) continue;
        Instance& inst = *p;
        inst.xprevious = inst.x;
        inst.yprevious = inst.y;
        if (inst.friction != 0.0) {
            if (inst.speed > inst.friction) inst.speed -= inst.friction;
            else if (inst.speed < -inst.friction) inst.speed += inst.friction;
            else inst.speed = 0.0;
            double rad = inst.direction * 3.14159265358979323846 / 180.0;
            inst.hspeed = std::cos(rad) * inst.speed;
            inst.vspeed = -std::sin(rad) * inst.speed;
        }
        if (inst.gravity != 0.0) {
            double grad = inst.gravity_direction * 3.14159265358979323846 / 180.0;
            inst.hspeed += std::cos(grad) * inst.gravity;
            inst.vspeed -= std::sin(grad) * inst.gravity;
            inst.speed = std::sqrt(inst.hspeed * inst.hspeed + inst.vspeed * inst.vspeed);
            if (inst.speed > 1e-9) {
                inst.direction = std::atan2(-inst.vspeed, inst.hspeed) * 180.0 / 3.14159265358979323846;
                if (inst.direction < 0) inst.direction += 360.0;
            }
        }
        inst.x += inst.hspeed;
        inst.y += inst.vspeed;

        // Advance sprite animation & check Animation End (Other subtype 7)
        if (inst.sprite_index >= 0 && inst.sprite_index < (int32_t)wad.sprites.size()) {
            size_t n = wad.sprites[inst.sprite_index].tpag_indices.size();
            if (n > 0 && inst.image_speed != 0.0) {
                inst.image_index += inst.image_speed;
                if (inst.image_index >= (double)n) {
                    inst.image_index = std::fmod(inst.image_index, (double)n);
                    fire_event(&inst, 7, 7);
                } else if (inst.image_index < 0.0) {
                    inst.image_index += (double)n;
                    fire_event(&inst, 7, 7);
                }
            }
        }
    }

    // 6. Collision events (ev 4)
    for (int32_t id : collect_ids()) {
        Instance* p = find_instance_by_id(id);
        if (!p || !p->active) continue;
        int32_t o = p->object_index;
        int g = 0;
        while (o >= 0 && o < (int32_t)wad.objects.size() && g++ < 32) {
            for (const auto& ev : wad.objects[o].events[4]) {
                Instance* hit = instance_place_ptr(*p, p->x, p->y, ev.subtype);
                if (hit) {
                    if (hit->solid) { p->x = p->xprevious; p->y = p->yprevious; }
                    exec_code(ev.code_id, p, hit);
                    p = find_instance_by_id(id);
                    if (!p) break;
                }
            }
            if (!p) break;
            o = wad.objects[o].parent_id;
        }
    }

    // 7. End Step (ev 3, sub 2) & Outside Room (ev 7, sub 0)
    for (int32_t id : collect_ids()) {
        Instance* p = find_instance_by_id(id);
        if (!p || !p->active) continue;
        fire_event(p, 3, 2);
        p = find_instance_by_id(id);
        if (!p) continue;
        double l, t, r, b;
        get_bbox(*p, p->x, p->y, l, t, r, b);
        if (r < 0 || l > room_width || b < 0 || t > room_height) {
            fire_event(p, 7, 0);
        }
    }

    // 8. Update view following (supports both object_index < 100000 and instance id >= 100000)
    if (view_enabled) {
        for (int i = 0; i < 8; i++) {
            if (!views[i].visible || views[i].object < 0) continue;
            for (auto& inst : instances) {
                if (inst.destroyed || !inst.active) continue;
                bool match = (views[i].object >= 100000)
                    ? (inst.id == views[i].object)
                    : wad.is_object_or_descendant(inst.object_index, views[i].object);
                if (match) {
                    double target_x = views[i].xview;
                    double target_y = views[i].yview;
                    if (inst.x < views[i].xview + views[i].hborder) target_x = inst.x - views[i].hborder;
                    if (inst.x > views[i].xview + views[i].wview - views[i].hborder) target_x = inst.x + views[i].hborder - views[i].wview;
                    if (inst.y < views[i].yview + views[i].vborder) target_y = inst.y - views[i].vborder;
                    if (inst.y > views[i].yview + views[i].hview - views[i].vborder) target_y = inst.y + views[i].vborder - views[i].hview;
                    views[i].xview = std::clamp(target_x, 0.0, std::max(0.0, (double)room_width - views[i].wview));
                    views[i].yview = std::clamp(target_y, 0.0, std::max(0.0, (double)room_height - views[i].hview));
                    break;
                }
            }
        }
    }

    // Keep objCursor clamped inside the current view so it never wanders offscreen
    double cvx = 0, cvy = 0, cvw = (double)room_width, cvh = (double)room_height;
    if (view_enabled && views[0].visible) {
        cvx = views[0].xview; cvy = views[0].yview; cvw = views[0].wview; cvh = views[0].hview;
    }
    for (auto& inst : instances) {
        if (!inst.destroyed && inst.active && inst.object_index == 116) {
            inst.x = std::clamp(inst.x, cvx, cvx + cvw - 1.0);
            inst.y = std::clamp(inst.y, cvy, cvy + cvh - 1.0);
        }
    }

    cleanup_destroyed();
    audio.update();

#ifdef __SWITCH__
    if (frame_count == 0 || frame_count == 5 || frame_count == 10) {
        if (FILE* f = std::fopen("sdmc:/switch/spoiler_alert/debug.log", "a")) {
            int32_t init_a0 = -99;
            for (auto& i : instances) if (i.object_index == 0) init_a0 = i.alarm[0];
            std::fprintf(f, "Frame %u: room=%d next=%d insts=%zu objInit.a0=%d\n",
                frame_count, current_room, next_room, instances.size(), init_a0);
            std::fclose(f);
        }
    }
#endif

    // Handle pending room transition
    if (restart_room_flag) {
        load_room(current_room);
    } else if (next_room >= 0) {
        load_room(next_room);
    }
    frame_count++;
}

void Engine::render_frame() {
    renderer.begin_frame(room_bg_color, room_draw_bg_color);

    double vx = 0, vy = 0, vw = (double)room_width, vh = (double)room_height;
    if (view_enabled && views[0].visible) {
        view_current = 0;
        vx = views[0].xview; vy = views[0].yview; vw = views[0].wview; vh = views[0].hview;
    }
    renderer.set_projection((float)vx, (float)vy, (float)vw, (float)vh);

    // 1. Background layers (non-foreground)
    for (int i = 0; i < 8; i++) {
        if (!bgs[i].visible || bgs[i].foreground || bgs[i].index < 0) continue;
        if (bgs[i].index >= (int32_t)wad.backgrounds.size()) continue;
        int tp = wad.backgrounds[bgs[i].index].tpag_index;
        if (tp < 0) continue;
        float bw = (float)wad.tpags[tp].bound_w * (float)bgs[i].xscale;
        float bh = (float)wad.tpags[tp].bound_h * (float)bgs[i].yscale;
        if (bw <= 0 || bh <= 0) continue;
        if (bgs[i].stretch) {
            renderer.draw_tpag(tp, (float)vx, (float)vy, (float)vw / bw, (float)vh / bh, 0, 0xFFFFFF, (float)bgs[i].alpha);
        } else if (bgs[i].tile_x || bgs[i].tile_y) {
            float start_x = bgs[i].tile_x ? ((float)std::fmod(bgs[i].x, bw) - bw) : (float)bgs[i].x;
            float start_y = bgs[i].tile_y ? ((float)std::fmod(bgs[i].y, bh) - bh) : (float)bgs[i].y;
            float end_x = bgs[i].tile_x ? (float)(vx + vw + bw) : (start_x + 1.0f);
            float end_y = bgs[i].tile_y ? (float)(vy + vh + bh) : (start_y + 1.0f);
            for (float ty = start_y; ty < end_y; ty += bh) {
                for (float tx = start_x; tx < end_x; tx += bw) {
                    renderer.draw_tpag(tp, tx, ty, (float)bgs[i].xscale, (float)bgs[i].yscale, 0, 0xFFFFFF, (float)bgs[i].alpha);
                }
            }
        } else {
            renderer.draw_tpag(tp, (float)bgs[i].x, (float)bgs[i].y, (float)bgs[i].xscale, (float)bgs[i].yscale, 0, 0xFFFFFF, (float)bgs[i].alpha);
        }
    }

    // 2. Build depth-sorted draw list (tiles + instances)
    struct DrawItem {
        int32_t depth;
        bool is_tile;
        size_t idx;
    };
    std::vector<DrawItem> dlist;
    dlist.reserve(tiles.size() + instances.size());
    for (size_t i = 0; i < tiles.size(); i++) dlist.push_back({tiles[i].depth, true, i});
    for (size_t i = 0; i < instances.size(); i++) {
        if (!instances[i].destroyed && instances[i].active && instances[i].visible)
            dlist.push_back({instances[i].depth, false, i});
    }
    std::stable_sort(dlist.begin(), dlist.end(),
        [](const DrawItem& a, const DrawItem& b){ return a.depth > b.depth; });

    for (const auto& di : dlist) {
        if (di.is_tile) {
            const WadRoomTile& tl = tiles[di.idx];
            if (tl.bg_id >= 0 && tl.bg_id < (int32_t)wad.backgrounds.size()) {
                renderer.draw_tpag_part(wad.backgrounds[tl.bg_id].tpag_index,
                    tl.src_x, tl.src_y, tl.w, tl.h, (float)tl.x, (float)tl.y,
                    tl.scale_x, tl.scale_y, tl.color & 0xFFFFFF, 1.0f);
            }
        } else {
            Instance& inst = instances[di.idx];
            // Check if object (or parent) has a custom Draw event (ev 8, sub 0)
            bool has_draw = false;
            int32_t o = inst.object_index, g = 0;
            while (o >= 0 && o < (int32_t)wad.objects.size() && g++ < 32) {
                for (const auto& ev : wad.objects[o].events[8]) {
                    if (ev.subtype == 0) { has_draw = true; break; }
                }
                if (has_draw) break;
                o = wad.objects[o].parent_id;
            }
            if (has_draw) {
                fire_event(&inst, 8, 0);
            } else if (inst.sprite_index >= 0) {
                renderer.draw_sprite(inst.sprite_index, (int)inst.image_index,
                    (float)inst.x, (float)inst.y, (float)inst.image_xscale, (float)inst.image_yscale,
                    (float)inst.image_angle, inst.image_blend, (float)inst.image_alpha);
            }
        }
    }

    // 3. Draw GUI event (ev 8, sub 64)
    renderer.set_projection(0, 0, (float)renderer.screen_width(), (float)renderer.screen_height());
    bool has_game_cursor = false;
    for (size_t i = 0; i < instances.size(); i++) {
        if (!instances[i].destroyed && instances[i].active && instances[i].visible) {
            if (instances[i].object_index == 116) has_game_cursor = true;
            fire_event(&instances[i], 8, 64);
        }
    }

    // Port credit on Main Menu (rooMenuMain == 7)
    if (current_room == 7) {
        int saved_font = renderer.draw_font;
        int saved_ha = renderer.draw_halign;
        int saved_va = renderer.draw_valign;
        renderer.draw_font = 0; // fntDefault
        renderer.draw_halign = 2; // right
        renderer.draw_valign = 2; // bottom
        float cx = (float)renderer.screen_width() - 20.0f;
        float cy = (float)renderer.screen_height() - 14.0f;
        const char* menu_credit = wad.vi_mode ? "Việt hóa bởi Bonano" : "PORT BY BONANO";
        // Shadow
        renderer.draw_text_full(cx + 2.0f, cy + 2.0f, menu_credit, -1.0f, -1.0f, 1.0f, 1.0f, 0.0f,
                                0x000000, 0x000000, 0x000000, 0x000000, 0.85f);
        // Crisp warm gold/white text (BGR: 0x66EEFF)
        renderer.draw_text_full(cx, cy, menu_credit, -1.0f, -1.0f, 1.0f, 1.0f, 0.0f,
                                0x66EEFF, 0x66EEFF, 0xFFFFFF, 0xFFFFFF, 1.0f);
        renderer.draw_font = saved_font;
        renderer.draw_halign = saved_ha;
        renderer.draw_valign = saved_va;
    }

    renderer.end_frame(input.show_virtual_cursor && !has_game_cursor, input.mouse_win_x, input.mouse_win_y,
                       (float)renderer.screen_width(), (float)renderer.screen_height());
}
