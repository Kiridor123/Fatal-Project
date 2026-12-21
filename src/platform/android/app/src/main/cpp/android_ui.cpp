// Android lightweight UI + On-screen Xbox controls (all except Home) + Layout Editor + Auto-hiding Gear (2s/5s/10s)
// + Top-right small touch toggle icon + Bottom-left borderless white FPS/Temp HUD + Physical Gamepad Remapper
#include "android_platform.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>

#include "app/app.h"
#include "audio/audio.h"
#include "kernel/kernel.h"

namespace gpu::texturedumper {
void RequestReload();
size_t LoadedCount();
}  // namespace gpu::texturedumper

namespace pz_android {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kCtrlTouchCamera = -2;  // Invisible right-half screen touch area for camera / right stick

struct TouchPoint {
    bool active = false;
    int id = -1;
    float x = 0, y = 0;
    float prev_x = 0, prev_y = 0;
    float start_x = 0, start_y = 0;
    int bound_ctrl = -1;  // >=0 button/left stick, kCtrlTouchCamera for right-half camera drag
};

std::mutex g_touch_lock;
std::array<TouchPoint, 10> g_touches{};
float g_cam_vel_x = 0.0f;
float g_cam_vel_y = 0.0f;
struct UiTouchEvent {
    int type;  // 0=DOWN, 1=UP, 2=MOVE
    float x;
    float y;
};

int g_imgui_pointer = -1;
bool g_imgui_down = false;
float g_imgui_x = 0, g_imgui_y = 0;
std::deque<UiTouchEvent> g_imgui_events;

bool g_menu_open = false;
int g_active_tab = 0;  // 0 = Graficos, 1 = Controles, 2 = Texturas
bool g_edit_mode = false;
int g_edit_selected = kCtrlA;
int g_edit_drag_pointer = -1;
float g_edit_drag_dx = 0, g_edit_drag_dy = 0;
int g_capture_pad_idx = -1;

Clock::time_point g_last_touch_time = Clock::now();
uint32_t g_last_sw = 1280, g_last_sh = 720;

inline const char* T(const char* en, const char* es) { return app::UiSpanish() ? es : en; }

struct ResPreset {
    const char* label_en;
    const char* label_es;
    uint32_t w, h;
};
constexpr ResPreset kResolutions[] = {
    {"Native (Screen)", "Nativa (Pantalla)", 0, 0},
    {"480p (854x480)", "480p (854x480)", 854, 480},
    {"640p (1138x640)", "640p (1138x640)", 1138, 640},
    {"720p (1280x720)", "720p (1280x720)", 1280, 720},
    {"1080p (1920x1080)", "1080p (1920x1080)", 1920, 1080},
    {"1440p (2560x1440)", "1440p (2560x1440)", 2560, 1440},
    {"2160p (3840x2160)", "2160p (3840x2160)", 3840, 2160},
};

struct LangOption {
    uint32_t id;
    const char* label_en;
    const char* label_es;
};
constexpr LangOption kLanguages[] = {
    {1, "English (Subtitles ON)", "English (Subtitulos ON)"},
    {5, "Espanol (Subtitles ON)", "Espanol (Subtitulos ON)"},
    {4, "Francais (Subtitles ON)", "Francais (Subtitulos ON)"},
    {3, "Deutsch (Subtitles ON)", "Deutsch (Subtitulos ON)"},
    {6, "Italiano (Subtitles ON)", "Italiano (Subtitulos ON)"},
};

// Control geometry helpers (in screen pixels)
float BaseRadius(int id, float sh) {
    switch (id) {
        case kCtrlLeftStick:
            return sh * 0.115f;
        case kCtrlLT:
        case kCtrlRT:
            return sh * 0.068f;
        case kCtrlStart:
        case kCtrlBack:
        case kCtrlBlack:
        case kCtrlWhite:
            return sh * 0.048f;
        case kCtrlDpadUp:
        case kCtrlDpadDown:
        case kCtrlDpadLeft:
        case kCtrlDpadRight:
            return sh * 0.052f;
        default:  // A, B, X, Y
            return sh * 0.060f;
    }
}

const char* ControlShortLabel(int id) {
    static const char* kLabels[kCtrlCount] = {
        "L", "^", "v", "<", ">", "A", "B", "X", "Y", "RB", "LB", "LT", "RT", "START", "BACK"
    };
    return (id >= 0 && id < kCtrlCount) ? kLabels[id] : "?";
}

const char* ControlFullName(int id) {
    static const char* kFullEn[kCtrlCount] = {
        "Left Stick", "D-Pad Up", "D-Pad Down",
        "D-Pad Left", "D-Pad Right", "A Button", "B Button",
        "X Button", "Y Button", "RB Button", "LB Button",
        "LT Trigger", "RT Trigger", "Start", "Back"
    };
    static const char* kFullEs[kCtrlCount] = {
        "Stick Izquierdo", "Cruceta Arriba", "Cruceta Abajo",
        "Cruceta Izquierda", "Cruceta Derecha", "Boton A", "Boton B",
        "Boton X", "Boton Y", "Boton RB", "Boton LB",
        "Gatillo LT", "Gatillo RT", "Start", "Back"
    };
    if (id < 0 || id >= kCtrlCount) return "?";
    return app::UiSpanish() ? kFullEs[id] : kFullEn[id];
}

ImU32 ControlAccent(int id, uint8_t alpha) {
    switch (id) {
        case kCtrlA: return IM_COL32(70, 210, 95, alpha);
        case kCtrlB: return IM_COL32(225, 75, 75, alpha);
        case kCtrlX: return IM_COL32(75, 145, 235, alpha);
        case kCtrlY: return IM_COL32(235, 200, 65, alpha);
        default: return IM_COL32(180, 190, 205, alpha);
    }
}

// Top-left gear hit rect & top-right small touch-toggle hit rect
void GetGearButtonRect(float sw, float sh, float& cx, float& cy, float& r) {
    r = std::clamp(sh * 0.045f, 24.0f, 44.0f);
    cx = r + sh * 0.022f;
    cy = r + sh * 0.022f;
    (void)sw;
}

void GetTouchToggleRect(float sw, float sh, float& cx, float& cy, float& r) {
    r = std::clamp(sh * 0.034f, 20.0f, 34.0f);  // compact/small icon in top-right corner
    cx = sw - r - sh * 0.022f;
    cy = r + sh * 0.022f;
}

bool GearVisibleNow() {
    if (g_menu_open || g_edit_mode) return true;
    auto elapsed = std::chrono::duration<float>(Clock::now() - g_last_touch_time).count();
    return elapsed <= float(Config().gear_hide_seconds);
}

void DrawGearIcon(ImDrawList* dl, float cx, float cy, float r, float alpha) {
    uint8_t bg_a = uint8_t(145 * alpha);
    uint8_t fg_a = uint8_t(245 * alpha);
    dl->AddCircleFilled(ImVec2(cx, cy), r, IM_COL32(18, 22, 30, bg_a), 28);
    dl->AddCircle(ImVec2(cx, cy), r, IM_COL32(210, 220, 235, fg_a), 28, 1.8f);
    // Simple crisp 8-tooth vector gear icon
    float r_in = r * 0.34f;
    float r_mid = r * 0.56f;
    float r_out = r * 0.72f;
    dl->AddCircle(ImVec2(cx, cy), r_mid, IM_COL32(245, 245, 250, fg_a), 24, r * 0.16f);
    dl->AddCircle(ImVec2(cx, cy), r_in * 0.7f, IM_COL32(245, 245, 250, fg_a), 16, 1.6f);
    for (int i = 0; i < 8; i++) {
        float ang = i * (3.14159265f / 4.0f);
        float c = std::cos(ang), s = std::sin(ang);
        dl->AddLine(ImVec2(cx + c * (r_mid - 1.0f), cy + s * (r_mid - 1.0f)),
                    ImVec2(cx + c * r_out, cy + s * r_out), IM_COL32(245, 245, 250, fg_a), r * 0.18f);
    }
}

void DrawTouchToggleIcon(ImDrawList* dl, float cx, float cy, float r, bool controls_on) {
    ImU32 bg = controls_on ? IM_COL32(22, 30, 42, 165) : IM_COL32(42, 24, 24, 165);
    ImU32 border = controls_on ? IM_COL32(130, 225, 165, 225) : IM_COL32(215, 130, 130, 225);
    ImU32 fg = controls_on ? IM_COL32(235, 245, 240, 245) : IM_COL32(210, 175, 175, 220);
    dl->AddCircleFilled(ImVec2(cx, cy), r, bg, 24);
    dl->AddCircle(ImVec2(cx, cy), r, border, 24, 1.6f);

    // Compact gamepad silhouette inside the small top-right icon
    float w = r * 0.58f, h = r * 0.34f;
    dl->AddRect(ImVec2(cx - w, cy - h), ImVec2(cx + w, cy + h), fg, h * 0.7f, 0, 1.8f);
    // D-pad mini cross (left)
    float dx = cx - w * 0.45f;
    dl->AddLine(ImVec2(dx - r * 0.15f, cy), ImVec2(dx + r * 0.15f, cy), fg, 1.6f);
    dl->AddLine(ImVec2(dx, cy - r * 0.15f), ImVec2(dx, cy + r * 0.15f), fg, 1.6f);
    // 2 mini face dots (right)
    float bx = cx + w * 0.42f;
    dl->AddCircleFilled(ImVec2(bx - r * 0.10f, cy + r * 0.06f), r * 0.08f, fg);
    dl->AddCircleFilled(ImVec2(bx + r * 0.12f, cy - r * 0.06f), r * 0.08f, fg);
    // Diagonal slash when touch controls are hidden
    if (!controls_on) {
        dl->AddLine(ImVec2(cx - r * 0.65f, cy - r * 0.65f), ImVec2(cx + r * 0.65f, cy + r * 0.65f),
                    IM_COL32(245, 95, 95, 245), 2.2f);
    }
}

int HitTestControl(float x, float y, float sw, float sh) {
    const auto& cfg = Config();
    int best = -1;
    float best_d2 = 1e30f;
    for (int i = 0; i < kCtrlCount; i++) {
        float cx = cfg.controls[i].x * sw;
        float cy = cfg.controls[i].y * sh;
        float r = BaseRadius(i, sh) * cfg.controls[i].scale * 1.15f;
        float dx = x - cx, dy = y - cy;
        float d2 = dx * dx + dy * dy;
        if (d2 <= r * r && d2 < best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

}  // namespace

void NotifyUserTouchActivity() { g_last_touch_time = Clock::now(); }

void InitAndroidUi() {
    std::lock_guard<std::recursive_mutex> lock(app::UiLock());
    if (ImGui::GetCurrentContext()) return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_IsTouchScreen;

    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 10.0f;
    st.FrameRounding = 6.0f;
    st.GrabRounding = 6.0f;
    st.TabRounding = 6.0f;
    st.ScrollbarSize = 22.0f;
    st.TouchExtraPadding = ImVec2(4.0f, 4.0f);
    st.Colors[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.08f, 0.11f, 0.92f);
    st.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.14f, 0.22f, 0.36f, 0.98f);
    st.Colors[ImGuiCol_TabActive] = ImVec4(0.20f, 0.38f, 0.64f, 1.0f);
    st.Colors[ImGuiCol_Button] = ImVec4(0.18f, 0.26f, 0.38f, 0.90f);
    st.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.26f, 0.40f, 0.60f, 1.0f);
    st.Colors[ImGuiCol_ButtonActive] = ImVec4(0.32f, 0.50f, 0.74f, 1.0f);
}

void OnTouchEvent(int pointer_id, int action, float x, float y) {
    std::lock_guard<std::mutex> lock(g_touch_lock);
    g_last_touch_time = Clock::now();

    const float sw = float(std::max(1u, g_last_sw));
    const float sh = float(std::max(1u, g_last_sh));

    if (action == 3) {  // CANCEL
        for (auto& t : g_touches) t = {};
        g_imgui_down = false;
        g_imgui_pointer = -1;
        g_imgui_events.push_back({1, g_imgui_x, g_imgui_y});
        g_edit_drag_pointer = -1;
        return;
    }

    // Check top-left gear button & top-right touch toggle icon on finger DOWN
    if (action == 0) {
        float gx, gy, gr;
        GetGearButtonRect(sw, sh, gx, gy, gr);
        if (!g_edit_mode && (x - gx) * (x - gx) + (y - gy) * (y - gy) <= (gr * 1.25f) * (gr * 1.25f)) {
            g_menu_open = !g_menu_open;
            if (!g_menu_open) {
                g_capture_pad_idx = -1;
                app::Save();
            }
            return;
        }
        float tx, ty, tr;
        GetTouchToggleRect(sw, sh, tx, ty, tr);
        if (!g_menu_open && !g_edit_mode &&
            (x - tx) * (x - tx) + (y - ty) * (y - ty) <= (tr * 1.35f) * (tr * 1.35f)) {
            Config().show_touch_controls = !Config().show_touch_controls;
            app::Save();
            return;
        }
    }

    // In touch-layout edit mode: top bar belongs to ImGui; elsewhere drag/select touch controls
    if (g_edit_mode) {
        bool in_toolbar = (y < sh * 0.22f);
        if (action == 0 && !in_toolbar && g_edit_drag_pointer < 0) {
            int hit = HitTestControl(x, y, sw, sh);
            if (hit >= 0) {
                g_edit_selected = hit;
                g_edit_drag_pointer = pointer_id;
                g_edit_drag_dx = Config().controls[hit].x * sw - x;
                g_edit_drag_dy = Config().controls[hit].y * sh - y;
                return;
            }
        } else if (action == 2 && pointer_id == g_edit_drag_pointer) {
            auto& c = Config().controls[g_edit_selected];
            c.x = std::clamp((x + g_edit_drag_dx) / sw, 0.04f, 0.96f);
            c.y = std::clamp((y + g_edit_drag_dy) / sh, 0.06f, 0.94f);
            return;
        } else if (action == 1 && pointer_id == g_edit_drag_pointer) {
            g_edit_drag_pointer = -1;
            return;
        }
        // Forward toolbar touches to ImGui
        if (action == 0 && g_imgui_pointer < 0) {
            g_imgui_pointer = pointer_id;
            g_imgui_down = true;
            g_imgui_x = x;
            g_imgui_y = y;
            g_imgui_events.push_back({0, x, y});
        } else if (action == 2 && pointer_id == g_imgui_pointer) {
            g_imgui_x = x;
            g_imgui_y = y;
            g_imgui_events.push_back({2, x, y});
        } else if (action == 1 && pointer_id == g_imgui_pointer) {
            g_imgui_x = x;
            g_imgui_y = y;
            g_imgui_down = false;
            g_imgui_pointer = -1;
            g_imgui_events.push_back({1, x, y});
        }
        return;
    }

    // If settings menu is open (or missing assets screen), forward pointer to ImGui
    if (g_menu_open || !AssetsFound()) {
        if (action == 0 && g_imgui_pointer < 0) {
            g_imgui_pointer = pointer_id;
            g_imgui_down = true;
            g_imgui_x = x;
            g_imgui_y = y;
            g_imgui_events.push_back({0, x, y});
        } else if (action == 2 && pointer_id == g_imgui_pointer) {
            g_imgui_x = x;
            g_imgui_y = y;
            g_imgui_events.push_back({2, x, y});
        } else if (action == 1 && pointer_id == g_imgui_pointer) {
            g_imgui_x = x;
            g_imgui_y = y;
            g_imgui_down = false;
            g_imgui_pointer = -1;
            g_imgui_events.push_back({1, x, y});
        }
        return;
    }

    // Multi-touch gameplay controls + invisible right-half screen touch camera
    if (action == 0) {
        int hit = Config().show_touch_controls ? HitTestControl(x, y, sw, sh) : -1;
        // If finger lands on the right half of the screen without hitting a button, bind it to camera look!
        if (hit < 0 && x >= sw * 0.5f) hit = kCtrlTouchCamera;
        for (auto& t : g_touches) {
            if (!t.active) {
                t.active = true;
                t.id = pointer_id;
                t.x = t.prev_x = t.start_x = x;
                t.y = t.prev_y = t.start_y = y;
                t.bound_ctrl = hit;
                break;
            }
        }
    } else if (action == 2) {
        for (auto& t : g_touches) {
            if (t.active && t.id == pointer_id) {
                t.x = x;
                t.y = y;
                if (t.bound_ctrl == kCtrlTouchCamera) {
                    float dx = t.x - t.prev_x;
                    float dy = t.y - t.prev_y;
                    t.prev_x = t.x;
                    t.prev_y = t.y;
                    float norm = std::max(1.0f, sh * 0.045f);
                    float sens = std::clamp(Config().camera_touch_sens, 0.3f, 3.0f);
                    g_cam_vel_x = std::clamp(g_cam_vel_x + (dx / norm) * sens, -1.0f, 1.0f);
                    g_cam_vel_y = std::clamp(g_cam_vel_y + (-dy / norm) * sens, -1.0f, 1.0f);
                } else if (Config().show_touch_controls && t.bound_ctrl != kCtrlLeftStick) {
                    int h = HitTestControl(x, y, sw, sh);
                    if (h >= 0 && h != kCtrlLeftStick) t.bound_ctrl = h;
                }
                break;
            }
        }
    } else if (action == 1) {
        for (auto& t : g_touches) {
            if (t.active && t.id == pointer_id) {
                if (t.bound_ctrl == kCtrlTouchCamera) {
                    g_cam_vel_x = 0.0f;
                    g_cam_vel_y = 0.0f;
                }
                t = {};
                break;
            }
        }
    }
}

VirtualPadState SampleTouchPad() {
    VirtualPadState st{};
    std::lock_guard<std::mutex> lock(g_touch_lock);
    if (g_menu_open || g_edit_mode) return st;

    const float sw = float(std::max(1u, g_last_sw));
    const float sh = float(std::max(1u, g_last_sh));
    const auto& cfg = Config();

    // Right-half touch camera -> Xbox Right Stick (with smooth decay so stopping finger stops camera)
    bool cam_active = false;
    for (const auto& t : g_touches) {
        if (t.active && t.bound_ctrl == kCtrlTouchCamera) {
            cam_active = true;
            break;
        }
    }
    if (cam_active) {
        st.rx = int16_t(std::clamp(g_cam_vel_x, -1.0f, 1.0f) * 32767.0f);
        st.ry = int16_t(std::clamp(g_cam_vel_y, -1.0f, 1.0f) * 32767.0f);
        g_cam_vel_x *= 0.65f;
        g_cam_vel_y *= 0.65f;
        if (std::fabs(g_cam_vel_x) < 0.02f) g_cam_vel_x = 0.0f;
        if (std::fabs(g_cam_vel_y) < 0.02f) g_cam_vel_y = 0.0f;
    } else {
        g_cam_vel_x = 0.0f;
        g_cam_vel_y = 0.0f;
    }

    if (!cfg.show_touch_controls) return st;

    for (const auto& t : g_touches) {
        if (!t.active || t.bound_ctrl < 0) continue;
        int c = t.bound_ctrl;
        if (c == kCtrlLeftStick) {
            float cx = cfg.controls[c].x * sw;
            float cy = cfg.controls[c].y * sh;
            float r = std::max(16.0f, BaseRadius(c, sh) * cfg.controls[c].scale);
            float dx = (t.x - cx) / r;
            float dy = (t.y - cy) / r;
            float mag = std::sqrt(dx * dx + dy * dy);
            if (mag > 1.0f) {
                dx /= mag;
                dy /= mag;
            }
            st.lx = int16_t(std::clamp(dx, -1.0f, 1.0f) * 32767.0f);
            st.ly = int16_t(std::clamp(-dy, -1.0f, 1.0f) * 32767.0f);  // Xbox Y+ is up
        } else {
            switch (c) {
                case kCtrlDpadUp: st.buttons |= 0x0001; break;
                case kCtrlDpadDown: st.buttons |= 0x0002; break;
                case kCtrlDpadLeft: st.buttons |= 0x0004; break;
                case kCtrlDpadRight: st.buttons |= 0x0008; break;
                case kCtrlStart: st.buttons |= 0x0010; break;
                case kCtrlBack: st.buttons |= 0x0020; break;
                case kCtrlA: st.a = 255; break;
                case kCtrlB: st.b = 255; break;
                case kCtrlX: st.x = 255; break;
                case kCtrlY: st.y = 255; break;
                case kCtrlBlack: st.black = 255; break;
                case kCtrlWhite: st.white = 255; break;
                case kCtrlLT: st.lt = 255; break;
                case kCtrlRT: st.rt = 255; break;
                default: break;
            }
        }
    }
    return st;
}

void RenderAndroidUi(uint32_t surface_w, uint32_t surface_h) {
    g_last_sw = std::max(1u, surface_w);
    g_last_sh = std::max(1u, surface_h);
    const float sw = float(g_last_sw);
    const float sh = float(g_last_sh);

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(sw, sh);
    io.FontGlobalScale = std::clamp(sh / 520.0f, 1.15f, 2.4f);

    {
        std::lock_guard<std::mutex> lock(g_touch_lock);
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        // Deliver queued touch transitions at most one press/release per frame so quick taps are never dropped!
        if (!g_imgui_events.empty()) {
            while (g_imgui_events.size() > 1 && g_imgui_events[0].type == 2 && g_imgui_events[1].type == 2) {
                g_imgui_events.pop_front();
            }
            UiTouchEvent ev = g_imgui_events.front();
            g_imgui_events.pop_front();
            io.AddMousePosEvent(ev.x, ev.y);
            if (ev.type == 0) {
                io.AddMouseButtonEvent(0, true);
            } else if (ev.type == 1) {
                io.AddMouseButtonEvent(0, false);
            }
        }
    }

    ImGui::NewFrame();

    auto& cfg = Config();
    auto& set = app::Get();
    ImDrawList* fg = ImGui::GetForegroundDrawList();

    // 1. Borderless, background-free bottom-left FPS + Phone Temp HUD (plain white text ONLY)
    if (cfg.show_fps_temp_hud) {
        int fps_i = int(std::lround(CurrentFps()));
        int temp_i = int(std::lround(PhoneTempC()));
        char hud[48];
        if (temp_i > 0)
            std::snprintf(hud, sizeof(hud), "%d FPS / %d C", fps_i, temp_i);
        else
            std::snprintf(hud, sizeof(hud), "%d FPS / -- C", fps_i);
        ImFont* font = ImGui::GetFont();
        float font_size = std::clamp(sh * 0.036f, 18.0f, 34.0f);
        ImVec2 tsz = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, hud);
        ImVec2 pos(sh * 0.024f, sh - tsz.y - sh * 0.020f);
        // Pure white letters & numbers, ZERO background box, ZERO border!
        fg->AddText(font, font_size, pos, IM_COL32(255, 255, 255, 255), hud);
    }

    // 2. On-screen Xbox Touch Controls (all buttons EXCEPT Home)
    if (cfg.show_touch_controls || g_edit_mode) {
        std::array<TouchPoint, 10> snaps;
        {
            std::lock_guard<std::mutex> lock(g_touch_lock);
            snaps = g_touches;
        }
        uint8_t base_alpha = uint8_t(std::clamp(cfg.touch_opacity, 0.15f, 1.0f) * 255.0f);
        if (g_edit_mode) base_alpha = 220;

        for (int i = 0; i < kCtrlCount; i++) {
            float cx = cfg.controls[i].x * sw;
            float cy = cfg.controls[i].y * sh;
            float r = BaseRadius(i, sh) * cfg.controls[i].scale;

            bool pressed = false;
            float stick_nx = 0, stick_ny = 0;
            for (const auto& t : snaps) {
                if (t.active && t.bound_ctrl == i) {
                    pressed = true;
                    if (i == kCtrlLeftStick) {
                        float dx = (t.x - cx) / r;
                        float dy = (t.y - cy) / r;
                        float m = std::sqrt(dx * dx + dy * dy);
                        if (m > 1.0f) {
                            dx /= m;
                            dy /= m;
                        }
                        stick_nx = dx;
                        stick_ny = dy;
                    }
                    break;
                }
            }

            bool selected = g_edit_mode && (g_edit_selected == i);
            ImU32 accent = ControlAccent(i, base_alpha);
            ImU32 fill = pressed ? IM_COL32(220, 235, 255, std::min(255, base_alpha + 40))
                                 : IM_COL32(18, 22, 30, uint8_t(base_alpha * 0.55f));
            ImU32 ring = selected ? IM_COL32(255, 230, 80, 255) : accent;
            float thick = selected ? 3.5f : 2.2f;

            if (i == kCtrlLeftStick) {
                fg->AddCircleFilled(ImVec2(cx, cy), r, IM_COL32(18, 22, 30, uint8_t(base_alpha * 0.42f)), 32);
                fg->AddCircle(ImVec2(cx, cy), r, ring, 32, thick);
                float nub_x = cx + stick_nx * r * 0.58f;
                float nub_y = cy + stick_ny * r * 0.58f;
                fg->AddCircleFilled(ImVec2(nub_x, nub_y), r * 0.40f,
                                    IM_COL32(215, 225, 240, uint8_t(base_alpha * 0.85f)), 24);
                fg->AddCircle(ImVec2(nub_x, nub_y), r * 0.40f, ring, 24, 1.8f);
            } else if (i == kCtrlLT || i == kCtrlRT || i == kCtrlStart || i == kCtrlBack || i == kCtrlBlack ||
                       i == kCtrlWhite) {
                float rw = r * 1.25f, rh = r * 0.68f;
                fg->AddRectFilled(ImVec2(cx - rw, cy - rh), ImVec2(cx + rw, cy + rh), fill, rh * 0.55f);
                fg->AddRect(ImVec2(cx - rw, cy - rh), ImVec2(cx + rw, cy + rh), ring, rh * 0.55f, 0, thick);
                const char* lbl = ControlShortLabel(i);
                float fsz = std::clamp(rh * 0.85f, 13.0f, 26.0f);
                ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fsz, FLT_MAX, 0, lbl);
                fg->AddText(ImGui::GetFont(), fsz, ImVec2(cx - ts.x * 0.5f, cy - ts.y * 0.5f),
                            IM_COL32(255, 255, 255, base_alpha), lbl);
            } else {
                fg->AddCircleFilled(ImVec2(cx, cy), r, fill, 28);
                fg->AddCircle(ImVec2(cx, cy), r, ring, 28, thick);
                const char* lbl = ControlShortLabel(i);
                float fsz = std::clamp(r * 0.85f, 16.0f, 34.0f);
                ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fsz, FLT_MAX, 0, lbl);
                fg->AddText(ImGui::GetFont(), fsz, ImVec2(cx - ts.x * 0.5f, cy - ts.y * 0.5f),
                            IM_COL32(255, 255, 255, base_alpha), lbl);
            }
        }
    }

    // 3. Top-left auto-hiding Gear icon (2s / 5s / 10s)
    if (!g_edit_mode && GearVisibleNow()) {
        float gx, gy, gr;
        GetGearButtonRect(sw, sh, gx, gy, gr);
        DrawGearIcon(fg, gx, gy, gr, 0.95f);
    }

    // 4. Top-right small Touch Controls Toggle icon (hides AND re-shows touch controls)
    if (!g_menu_open && !g_edit_mode) {
        float tx, ty, tr;
        GetTouchToggleRect(sw, sh, tx, ty, tr);
        DrawTouchToggleIcon(fg, tx, ty, tr, cfg.show_touch_controls);
    }

    // 5. Touch Controls Layout Editor Toolbar (Android-only)
    if (g_edit_mode) {
        ImGui::SetNextWindowPos(ImVec2(sw * 0.5f, sh * 0.02f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(std::min(sw * 0.90f, 820.0f), 0));
        if (ImGui::Begin("Editor Tactil###fp_touch_ed", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoTitleBar)) {
            ImGui::Text(T("Drag any button on screen | Selected: %s", "Arrastra cualquier boton en pantalla | Seleccionado: %s"),
                        ControlFullName(g_edit_selected));
            ImGui::SetNextItemWidth(220.0f);
            ImGui::SliderFloat(T("Size", "Tamano"), &cfg.controls[g_edit_selected].scale, 0.50f, 2.00f, "%.2fx");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(180.0f);
            ImGui::SliderFloat(T("Opacity", "Opacidad"), &cfg.touch_opacity, 0.15f, 1.00f, "%.0f%%");
            ImGui::SameLine();
            if (ImGui::Button(T("Reset", "Restaurar"))) ResetDefaultTouchLayout();
            ImGui::SameLine();
            if (ImGui::Button(T("Save & Exit", "Guardar y Salir"))) {
                app::Save();
                g_edit_mode = false;
                g_menu_open = true;
            }
        }
        ImGui::End();
    }

    // 6. Missing Assets Guidance Banner (if user hasn't copied assets yet)
    if (!AssetsFound() && !g_menu_open && !g_edit_mode) {
        ImGui::SetNextWindowPos(ImVec2(sw * 0.5f, sh * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(sw * 0.84f, 760.0f), 0));
        if (ImGui::Begin(T("Fatal Project - Game Files###fp_assets", "Fatal Project - Archivos del Juego###fp_assets"), nullptr,
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::TextWrapped("%s", T("Welcome to Fatal Project (Android 64-bit).", "Bienvenido a Fatal Project (Android 64-bit)."));
            ImGui::Spacing();
            ImGui::TextWrapped("%s", StatusMessage().c_str());
            ImGui::Spacing();
            ImGui::TextWrapped("%s", T(
                "You can also tap the top-left gear icon to configure graphics, touch controls, gamepad, textures and mods.",
                "Tambien puedes pulsar el icono de engranaje (arriba izquierda) para configurar graficos, controles tactiles, mando, texturas y mods."));
            ImGui::Spacing();
            if (ImGui::Button(T("Open Settings", "Abrir Configuracion"), ImVec2(240, 44))) g_menu_open = true;
        }
        ImGui::End();
    }

    // 7. Lightweight Settings UI (Graphics / Controls / Textures & Mods)
    if (g_menu_open && !g_edit_mode) {
        const bool es = app::UiSpanish();
        ImGui::SetNextWindowPos(ImVec2(sw * 0.5f, sh * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(sw * 0.88f, 820.0f), std::min(sh * 0.84f, 600.0f)),
                                 ImGuiCond_Always);
        if (ImGui::Begin(es ? "Fatal Project - Configuracion (Android 64-bit)###fp_and_cfg"
                            : "Fatal Project - Settings (Android 64-bit)###fp_and_cfg",
                         &g_menu_open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
            std::string gpu_name = app::GpuName();
            if (!gpu_name.empty()) {
                ImGui::TextDisabled("GPU: %s (Vulkan)", gpu_name.c_str());
            }
            // Large touch-friendly tab selector buttons (instant response on first tap)
            float avail_w = ImGui::GetContentRegionAvail().x;
            float tab_w = (avail_w - 16.0f) / 3.0f;
            auto TabBtn = [&](int idx, const char* lbl) {
                bool active = (g_active_tab == idx);
                if (active) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.46f, 0.78f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.52f, 0.85f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.17f, 0.23f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.25f, 0.34f, 1.0f));
                }
                if (ImGui::Button(lbl, ImVec2(tab_w, 42.0f))) {
                    g_active_tab = idx;
                    g_capture_pad_idx = -1;
                }
                ImGui::PopStyleColor(2);
            };
            TabBtn(0, T("Graphics###at0", "Graficos###at0"));
            ImGui::SameLine(0.0f, 8.0f);
            TabBtn(1, T("Controls###at1", "Controles###at1"));
            ImGui::SameLine(0.0f, 8.0f);
            TabBtn(2, T("Textures & Mods###at2", "Texturas y Mods###at2"));
            ImGui::Separator();

            if (ImGui::BeginChild("AndroidTabBody", ImVec2(0.0f, -52.0f), false)) {
                // ---------------- TAB 1: GRAPHICS ----------------
                if (g_active_tab == 0) {
                    ImGui::Spacing();
                    const char* ui_langs_en[] = {"Auto (System)", "English", "Espanol"};
                    const char* ui_langs_es[] = {"Auto (Sistema)", "English", "Espanol"};
                    int cur_uil = int(std::min(set.ui_language, 2u));
                    if (ImGui::Combo(T("Menu Language", "Idioma del Menu"), &cur_uil, es ? ui_langs_es : ui_langs_en, 3)) {
                        set.ui_language = uint32_t(cur_uil);
                        app::Save();
                    }

                    int res_idx = 0;
                    for (int i = 0; i < int(std::size(kResolutions)); i++) {
                        if (kResolutions[i].w == set.width && kResolutions[i].h == set.height) {
                            res_idx = i;
                            break;
                        }
                    }
                    auto res_lbl = [&](int i) { return es ? kResolutions[i].label_es : kResolutions[i].label_en; };
                    if (ImGui::BeginCombo(T("Resolution", "Resolucion"), res_lbl(res_idx))) {
                        for (int i = 0; i < int(std::size(kResolutions)); i++) {
                            if (ImGui::Selectable(res_lbl(i), i == res_idx)) {
                                set.width = kResolutions[i].w;
                                set.height = kResolutions[i].h;
                                app::Save();
                            }
                        }
                        ImGui::EndCombo();
                    }

                    const char* aspects_en[] = {"4:3 (Original)", "16:9 (Widescreen Hor+)", "Fullscreen (Unstretched Hor+)"};
                    const char* aspects_es[] = {"4:3 (Original)", "16:9 (Panoramico Hor+)", "Pantalla Completa (Sin estirar)"};
                    const char** aspects = es ? aspects_es : aspects_en;
                    int ar = int(std::min(set.aspect_ratio, 2u));
                    if (ImGui::BeginCombo(T("Aspect Ratio", "Relacion de Aspecto"), aspects[ar])) {
                        for (int i = 0; i < 3; i++) {
                            if (ImGui::Selectable(aspects[i], i == ar)) {
                                set.aspect_ratio = uint32_t(i);
                                app::Save();
                            }
                        }
                        ImGui::EndCombo();
                    }

                    int rp = int(set.render_percent);
                    if (ImGui::SliderInt(T("Internal Scale", "Escala Interna"), &rp, 50, 200, "%d%%")) {
                        set.render_percent = uint32_t(rp);
                        app::Save();
                    }

                    if (ImGui::Checkbox(T("Vertical Sync (VSync)", "Sincronizacion Vertical (VSync)"), &set.vsync)) app::Save();

                    const char* aniso_en[] = {"Off (Best FPS)", "2x", "4x", "8x", "16x"};
                    const char* aniso_es[] = {"Desactivado (Mas FPS)", "2x", "4x", "8x", "16x"};
                    static const uint32_t kAnisoV[] = {0, 2, 4, 8, 16};
                    int ai = 0;
                    for (int i = 0; i < 5; i++)
                        if (kAnisoV[i] == set.aniso) ai = i;
                    if (ImGui::Combo(T("Anisotropic Filtering", "Filtrado Anisotropico"), &ai, es ? aniso_es : aniso_en, 5)) {
                        set.aniso = kAnisoV[ai];
                        app::Save();
                    }

                    ImGui::Separator();
                    if (ImGui::Checkbox(T("Show borderless FPS & Phone Temperature", "Mostrar FPS y Temperatura en pantalla (sin borde)"),
                                        &cfg.show_fps_temp_hud)) {
                        app::Save();
                    }
                    ImGui::TextDisabled("%s", T("Example: 60 FPS / 40 C in the bottom-left corner",
                                                "Ejemplo: 60 FPS / 40 C en esquina inferior izquierda"));

                    ImGui::Separator();
                    int lang_idx = 0;
                    for (int i = 0; i < int(std::size(kLanguages)); i++) {
                        if (kLanguages[i].id == cfg.xbox_language) lang_idx = i;
                    }
                    auto lang_lbl = [&](int i) { return es ? kLanguages[i].label_es : kLanguages[i].label_en; };
                    if (ImGui::BeginCombo(T("Game Language", "Idioma del Juego"), lang_lbl(lang_idx))) {
                        for (int i = 0; i < int(std::size(kLanguages)); i++) {
                            if (ImGui::Selectable(lang_lbl(i), i == lang_idx)) {
                                cfg.xbox_language = kLanguages[i].id;
                                kernel::SetLanguage(cfg.xbox_language);
                                app::Save();
                            }
                        }
                        ImGui::EndCombo();
                    }

                    if (ImGui::Checkbox(T("English Subtitles (restart)", "Subtitulos en Ingles (reiniciar)"),
                                        &set.english_subtitles)) {
                        app::Save();
                    }

                    const char* miku_en[] = {"Western (Default)", "Japanese (Original)"};
                    const char* miku_es[] = {"Occidental (Por defecto)", "Japones (Original)"};
                    int cur_miku = set.miku_jp_model ? 1 : 0;
                    if (ImGui::Combo(T("Miku 3D Model (restart)", "Modelo 3D de Miku (reiniciar)"), &cur_miku,
                                     es ? miku_es : miku_en, 2)) {
                        set.miku_jp_model = (cur_miku == 1);
                        app::Save();
                    }

                    const char* audio_en[] = {"Stereo (Auto)", "Stereo", "Surround", "Mono"};
                    const char* audio_es[] = {"Estereo (Auto)", "Estereo", "Surround", "Mono"};
                    int au = int(std::min<uint32_t>(set.audio_output, 3));
                    if (ImGui::Combo("Audio (AAudio)", &au, es ? audio_es : audio_en, 4)) {
                        set.audio_output = uint32_t(au);
                        audio::SetOutputMode(set.audio_output);
                        app::Save();
                    }
                }

                // ---------------- TAB 2: CONTROLS ----------------
                if (g_active_tab == 1) {
                    ImGui::Spacing();
                    ImGui::Text("%s", T("Auto-hide gear button after inactivity:", "Ocultar boton de engranaje tras inactividad:"));
                    auto GearBtn = [&](uint32_t sec, const char* lbl) {
                        bool active = (cfg.gear_hide_seconds == sec);
                        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.52f, 0.85f, 1.0f));
                        if (ImGui::Button(lbl, ImVec2(90, 36))) {
                            cfg.gear_hide_seconds = sec;
                            app::Save();
                        }
                        if (active) ImGui::PopStyleColor();
                    };
                    GearBtn(2, "2s");
                    ImGui::SameLine();
                    GearBtn(5, "5s");
                    ImGui::SameLine();
                    GearBtn(10, "10s");

                    ImGui::Separator();
                    if (ImGui::Checkbox(T("Show on-screen Xbox touch controls", "Mostrar controles tactiles Xbox en pantalla"),
                                        &cfg.show_touch_controls)) {
                        app::Save();
                    }
                    int op_pct = int(std::lround(cfg.touch_opacity * 100.0f));
                    if (ImGui::SliderInt(T("Touch button opacity", "Opacidad botones tactiles"), &op_pct, 15, 100, "%d%%")) {
                        cfg.touch_opacity = float(op_pct) / 100.0f;
                        app::Save();
                    }
                    if (ImGui::SliderFloat(T("Touch camera sensitivity (right half)", "Sensibilidad camara tactil (mitad derecha)"),
                                           &cfg.camera_touch_sens, 0.30f, 3.00f, "%.2fx")) {
                        app::Save();
                    }
                    ImGui::TextDisabled("%s", T("Camera / Right Stick: drag anywhere on the right half of the screen.",
                                                "Camara / Stick Derecho: desliza en cualquier zona libre de la mitad derecha."));
                    if (ImGui::Button(T("Edit touch button layout & size", "Editar posicion y tamano de botones tactiles"), ImVec2(0, 40))) {
                        g_menu_open = false;
                        g_edit_mode = true;
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(T("Reset touch layout", "Restaurar tactil"), ImVec2(0, 40))) {
                        ResetDefaultTouchLayout();
                        app::Save();
                    }

                    ImGui::Separator();
                    ImGui::Text("%s", T("Physical Gamepad Mapping (Bluetooth / USB)", "Asignar Controles del Mando Fisico (Bluetooth / USB)"));
                    ImGui::TextDisabled("%s", T("Tap an action, then press a button on your gamepad:",
                                                "Pulsa un control y luego el boton de tu mando (sin boton Home):"));
                    if (g_capture_pad_idx >= 0) {
                        int got = PollAnyAndroidGamepadInput();
                        if (got >= 0) {
                            SetAndroidGamepadBinding(g_capture_pad_idx, got);
                            g_capture_pad_idx = -1;
                            app::Save();
                        }
                    }

                    for (int i = 0; i < 16; i++) {
                        ImGui::PushID(i);
                        ImGui::AlignTextToFramePadding();
                        ImGui::Text("%-20s", XboxControlLabel(i));
                        ImGui::SameLine(250.0f);
                        bool waiting = (g_capture_pad_idx == i);
                        const char* btn_txt = waiting ? T("Press button...", "Pulsa boton...")
                                                      : AndroidGamepadInputName(GetAndroidGamepadBinding(i));
                        if (ImGui::Button(btn_txt, ImVec2(220, 34))) {
                            PollAnyAndroidGamepadInput();  // clear stale press
                            g_capture_pad_idx = waiting ? -1 : i;
                        }
                        ImGui::PopID();
                    }
                    ImGui::Spacing();
                    if (ImGui::Button(T("Reset Gamepad Defaults", "Restaurar Mando por Defecto"), ImVec2(260, 38))) {
                        ResetAndroidGamepadBindings();
                        g_capture_pad_idx = -1;
                        app::Save();
                    }
                }

                // ---------------- TAB 3: TEXTURES & MODS ----------------
                if (g_active_tab == 2) {
                    ImGui::Spacing();
                    if (ImGui::Checkbox(T("Enable Custom Textures (HD / 4K)", "Reemplazar Texturas Personalizadas (HD / 4K)"),
                                        &set.custom_textures)) {
                        app::Save();
                    }
                    ImGui::Spacing();
                    ImGui::TextWrapped("%s", T("Place upscaled PNG/DDS textures (or the full Media/ folder tree) inside:",
                                               "Coloca tus texturas reescaladas (o la carpeta Media/ completa con sus subcarpetas) en:"));
                    std::string tex_path = DataDir() + "/textures/";
                    ImGui::TextColored(ImVec4(0.55f, 0.85f, 1.0f, 1.0f), "%s", tex_path.c_str());
                    ImGui::Spacing();
                    ImGui::Text(T("Detected textures (including Media/ subfolders): %zu",
                                  "Texturas detectadas (incluyendo Media/ y subcarpetas): %zu"),
                                gpu::texturedumper::LoadedCount());
                    if (ImGui::Button(T("Reload textures now", "Recargar texturas ahora"), ImVec2(260, 38))) {
                        gpu::texturedumper::RequestReload();
                    }
                    ImGui::Separator();
                    ImGui::TextWrapped("%s", T(
                        "Mods folder (overrides ISO files cleanly, e.g. mods/Media/msg/ig_msg_e.obj, FMVs, audio, models):",
                        "Carpeta de mods (reemplaza archivos de la ISO sin modificarla, ej. mods/Media/msg/ig_msg_e.obj, videos, audio):"));
                    std::string mod_path = DataDir() + "/mods/";
                    ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.70f, 1.0f), "%s", mod_path.c_str());
                }
            }
            ImGui::EndChild();

            ImGui::Separator();
            if (ImGui::Button(T("Close", "Cerrar"), ImVec2(140, 38))) {
                g_menu_open = false;
                g_capture_pad_idx = -1;
                app::Save();
            }
        }
        ImGui::End();
    }

    ImGui::Render();
}

}  // namespace pz_android
