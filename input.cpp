#include "input.h"
#include <cstring>
#include <cmath>
#include <algorithm>

#ifdef __SWITCH__
#include <switch.h>
static PadState g_pad;
#endif

void InputSystem::init() {
#ifdef __SWITCH__
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&g_pad);
    hidInitializeTouchScreen();
#endif
}

void InputSystem::poll(int view_x, int view_y, int view_w, int view_h, int screen_w, int screen_h) {
    std::memcpy(k_prev, k_cur, sizeof(k_cur));
    std::memcpy(m_prev, m_cur, sizeof(m_cur));
    gp_prev = gp_cur;

    std::memset(k_cur, 0, sizeof(k_cur));
    for (int i = 0; i < 256; i++) if (k_sim[i]) k_cur[i] = true;
    std::memset(m_cur, 0, sizeof(m_cur));

#ifdef __SWITCH__
    padUpdate(&g_pad);
    u64 held = padGetButtons(&g_pad);
    HidAnalogStickState lstick = padGetStickPos(&g_pad, 0);
    HidAnalogStickState rstick = padGetStickPos(&g_pad, 1);

    float lx = (float)lstick.x / 32767.0f;
    float ly = -(float)lstick.y / 32767.0f; // GML: up is negative, down is positive
    float rx = (float)rstick.x / 32767.0f;
    float ry = -(float)rstick.y / 32767.0f;
    if (std::fabs(lx) < 0.18f) lx = 0.0f;
    if (std::fabs(ly) < 0.18f) ly = 0.0f;
    if (std::fabs(rx) < 0.18f) rx = 0.0f;
    if (std::fabs(ry) < 0.18f) ry = 0.0f;
    axes[0] = lx; axes[1] = ly; axes[2] = rx; axes[3] = ry;

    // Clean 1-to-1 Switch -> GML Gamepad mapping (Spoiler Alert has native objGamepad1!)
    // Zero keyboard/mouse mirroring conflicts:
    //   B = gp_face1 (Jump / Click icon / Confirm)
    //   A = gp_face2 (Click icon / Confirm)
    //   Y = gp_face3 (Click icon / Confirm)
    //   X = gp_face4 (Click icon / Confirm)
    //   ZR = gp_shoulderrb (gpShoot1: Shoot / Powerup / Next Level shortcut)
    //   Plus = gp_start (gpPause: Pause menu)
    //   Minus = gp_select + 'R' (Quick Restart level)
    //   Left Stick / Right Stick / D-Pad = native objGamepad1 cursor movement
    gp_cur[GML_GP_FACE1]      = (held & HidNpadButton_B) != 0;
    gp_cur[GML_GP_FACE2]      = (held & HidNpadButton_A) != 0;
    gp_cur[GML_GP_FACE3]      = (held & HidNpadButton_Y) != 0;
    gp_cur[GML_GP_FACE4]      = (held & HidNpadButton_X) != 0;
    gp_cur[GML_GP_SHOULDERL]  = (held & HidNpadButton_L) != 0;
    gp_cur[GML_GP_SHOULDERLB] = (held & HidNpadButton_ZL) != 0;
    gp_cur[GML_GP_SHOULDERR]  = (held & HidNpadButton_R) != 0;
    gp_cur[GML_GP_SHOULDERRB] = (held & HidNpadButton_ZR) != 0;
    gp_cur[GML_GP_START]      = (held & HidNpadButton_Plus) != 0;
    gp_cur[GML_GP_SELECT]     = (held & HidNpadButton_Minus) != 0;
    gp_cur[GML_GP_STICKL]     = (held & HidNpadButton_StickL) != 0;
    gp_cur[GML_GP_STICKR]     = (held & HidNpadButton_StickR) != 0;
    gp_cur[GML_GP_PADU]       = (held & HidNpadButton_Up) != 0;
    gp_cur[GML_GP_PADD]       = (held & HidNpadButton_Down) != 0;
    gp_cur[GML_GP_PADL]       = (held & HidNpadButton_Left) != 0;
    gp_cur[GML_GP_PADR]       = (held & HidNpadButton_Right) != 0;

    // Only Minus mirrors 'R' (Quick Restart); avoid mirroring A/B/D-Pad/Plus/ZR to keyboard/mouse
    // so they never double-trigger alongside objGamepad1!
    if ((held & HidNpadButton_Minus) && !(held & HidNpadButton_Plus)) {
        k_cur['R'] = true;
    }

    // Native Switch Touchscreen -> Direct Mouse Input (Handheld!)
    HidTouchScreenState touch{};
    if (hidGetTouchScreenStates(&touch, 1) && touch.count > 0) {
        // Touch coordinates are always in 1280x720
        float tx = (float)touch.touches[0].x * ((float)screen_w / 1280.0f);
        float ty = (float)touch.touches[0].y * ((float)screen_h / 720.0f);
        mouse_win_x = std::clamp(tx, 0.0f, (float)screen_w);
        mouse_win_y = std::clamp(ty, 0.0f, (float)screen_h);
        m_cur[1] = true;
        show_virtual_cursor = false;
        prev_touch = true;
    } else {
        prev_touch = false;
    }

    // Plus + Minus simultaneously exits to hbmenu safely
    if ((held & HidNpadButton_Plus) && (held & HidNpadButton_Minus)) {
        should_exit = true;
    }
#endif

    // Convert window mouse coordinates to room/view coordinates
    if (screen_w > 0 && screen_h > 0 && view_w > 0 && view_h > 0) {
        mouse_room_x = (float)view_x + (mouse_win_x / (float)screen_w) * (float)view_w;
        mouse_room_y = (float)view_y + (mouse_win_y / (float)screen_h) * (float)view_h;
    }
}

bool InputSystem::key_down(int vk) const {
    if (vk == GML_VK_ANYKEY) {
        for (int i = 0; i < 256; i++) if (k_cur[i]) return true;
        return false;
    }
    if (vk < 0 || vk >= 256) return false;
    return k_cur[vk];
}

bool InputSystem::key_pressed(int vk) const {
    if (vk == GML_VK_ANYKEY) {
        for (int i = 0; i < 256; i++) if (k_cur[i] && !k_prev[i]) return true;
        return false;
    }
    if (vk < 0 || vk >= 256) return false;
    return k_cur[vk] && !k_prev[vk];
}

bool InputSystem::key_released(int vk) const {
    if (vk < 0 || vk >= 256) return false;
    return !k_cur[vk] && k_prev[vk];
}

void InputSystem::sim_key_press(int vk) {
    if (vk >= 0 && vk < 256) { k_sim[vk] = true; k_cur[vk] = true; }
}

void InputSystem::sim_key_release(int vk) {
    if (vk >= 0 && vk < 256) { k_sim[vk] = false; k_cur[vk] = false; }
}

bool InputSystem::mouse_down(int btn) const {
    if (btn == 0) return m_cur[1] || m_cur[2] || m_cur[3];
    if (btn < 1 || btn > 3) return false;
    return m_cur[btn];
}

bool InputSystem::mouse_pressed(int btn) const {
    if (btn == 0) return (m_cur[1] && !m_prev[1]) || (m_cur[2] && !m_prev[2]);
    if (btn < 1 || btn > 3) return false;
    return m_cur[btn] && !m_prev[btn];
}

bool InputSystem::mouse_released(int btn) const {
    if (btn < 1 || btn > 3) return false;
    return !m_cur[btn] && m_prev[btn];
}

void InputSystem::mouse_clear(int btn) {
    if (btn >= 1 && btn <= 3) { m_cur[btn] = false; m_prev[btn] = false; }
    else { std::memset(m_cur, 0, sizeof(m_cur)); std::memset(m_prev, 0, sizeof(m_prev)); }
}

void InputSystem::set_mouse_window(float x, float y) {
    mouse_win_x = x;
    mouse_win_y = y;
}

bool InputSystem::gp_connected(int dev) const {
    return dev == 0;
}

bool InputSystem::gp_down(int dev, int btn) const {
    if (dev != 0) return false;
    auto it = gp_cur.find(btn);
    return it != gp_cur.end() && it->second;
}

bool InputSystem::gp_pressed(int dev, int btn) const {
    if (dev != 0) return false;
    auto it = gp_cur.find(btn);
    if (it == gp_cur.end() || !it->second) return false;
    auto pit = gp_prev.find(btn);
    return pit == gp_prev.end() || !pit->second;
}

bool InputSystem::gp_released(int dev, int btn) const {
    if (dev != 0) return false;
    auto it = gp_cur.find(btn);
    bool c = (it != gp_cur.end() && it->second);
    auto pit = gp_prev.find(btn);
    bool p = (pit != gp_prev.end() && pit->second);
    return !c && p;
}

float InputSystem::gp_axis(int dev, int axis) const {
    if (dev != 0) return 0.0f;
    if (axis == GML_GP_AXISLH) return axes[0];
    if (axis == GML_GP_AXISLV) return axes[1];
    if (axis == GML_GP_AXISRH) return axes[2];
    if (axis == GML_GP_AXISRV) return axes[3];
    return 0.0f;
}

void InputSystem::io_clear() {
    std::memset(k_cur, 0, sizeof(k_cur));
    std::memset(k_prev, 0, sizeof(k_prev));
    std::memset(m_cur, 0, sizeof(m_cur));
    std::memset(m_prev, 0, sizeof(m_prev));
    gp_cur.clear();
    gp_prev.clear();
}

std::string InputSystem::prompt_string(const std::string& prompt, const std::string& def_val) {
#ifdef __SWITCH__
    SwkbdConfig kbd;
    if (R_SUCCEEDED(swkbdCreate(&kbd, 0))) {
        swkbdConfigMakePresetDefault(&kbd);
        swkbdConfigSetHeaderText(&kbd, prompt.c_str());
        swkbdConfigSetInitialText(&kbd, def_val.c_str());
        char out[256] = {0};
        Result rc = swkbdShow(&kbd, out, sizeof(out));
        swkbdClose(&kbd);
        if (R_SUCCEEDED(rc)) return std::string(out);
    }
#endif
    return def_val;
}
