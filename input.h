#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>

// GML Virtual Key constants
constexpr int GML_VK_NOKEY     = 0;
constexpr int GML_VK_ANYKEY    = 1;
constexpr int GML_VK_BACKSPACE = 8;
constexpr int GML_VK_ENTER     = 13;
constexpr int GML_VK_SHIFT     = 16;
constexpr int GML_VK_CONTROL   = 17;
constexpr int GML_VK_ALT       = 18;
constexpr int GML_VK_ESCAPE    = 27;
constexpr int GML_VK_SPACE     = 32;
constexpr int GML_VK_LEFT      = 37;
constexpr int GML_VK_UP        = 38;
constexpr int GML_VK_RIGHT     = 39;
constexpr int GML_VK_DOWN      = 40;

// GML Gamepad button constants (GMS 1.x)
constexpr int GML_GP_FACE1  = 32769; // A / Cross
constexpr int GML_GP_FACE2  = 32770; // B / Circle
constexpr int GML_GP_FACE3  = 32771; // X / Square
constexpr int GML_GP_FACE4  = 32772; // Y / Triangle
constexpr int GML_GP_SHOULDERL  = 32773;
constexpr int GML_GP_SHOULDERLB = 32774;
constexpr int GML_GP_SHOULDERR  = 32775;
constexpr int GML_GP_SHOULDERRB = 32776;
constexpr int GML_GP_SELECT = 32777;
constexpr int GML_GP_START  = 32778;
constexpr int GML_GP_STICKL = 32779;
constexpr int GML_GP_STICKR = 32780;
constexpr int GML_GP_PADU   = 32781;
constexpr int GML_GP_PADD   = 32782;
constexpr int GML_GP_PADL   = 32783;
constexpr int GML_GP_PADR   = 32784;
constexpr int GML_GP_AXISLH = 32785;
constexpr int GML_GP_AXISLV = 32786;
constexpr int GML_GP_AXISRH = 32787;
constexpr int GML_GP_AXISRV = 32788;

class InputSystem {
public:
    void init();
    void poll(int view_x, int view_y, int view_w, int view_h, int screen_w, int screen_h);

    // Keyboard
    bool key_down(int vk) const;
    bool key_pressed(int vk) const;
    bool key_released(int vk) const;
    void sim_key_press(int vk);
    void sim_key_release(int vk);

    // Mouse (in current room/view coordinates + window coordinates)
    float mouse_win_x = 512.0f;
    float mouse_win_y = 384.0f;
    float mouse_room_x = 512.0f;
    float mouse_room_y = 384.0f;
    bool show_virtual_cursor = false;

    bool mouse_down(int btn) const;     // 1=left, 2=right, 3=middle
    bool mouse_pressed(int btn) const;
    bool mouse_released(int btn) const;
    void mouse_clear(int btn);
    void set_mouse_window(float x, float y);

    // Gamepad (device 0 = Switch controller)
    bool gp_connected(int dev) const;
    bool gp_down(int dev, int btn) const;
    bool gp_pressed(int dev, int btn) const;
    bool gp_released(int dev, int btn) const;
    float gp_axis(int dev, int axis) const;

    void io_clear();
    bool should_exit = false;

    // On-screen keyboard (Switch Swkbd)
    std::string prompt_string(const std::string& prompt, const std::string& def_val);

private:
    bool k_cur[256] = {};
    bool k_prev[256] = {};
    bool k_sim[256] = {};

    bool m_cur[4] = {};
    bool m_prev[4] = {};

    std::unordered_map<int, bool> gp_cur;
    std::unordered_map<int, bool> gp_prev;
    float axes[4] = {0, 0, 0, 0};

    bool prev_touch = false;
    int cursor_hide_timer = 0;
};
