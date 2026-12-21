#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

#include <imgui.h>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "audio/audio.h"
#include "core/diag.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/backend_common.h"
#include "kernel/kernel.h"

namespace {

bool g_show_menu = false;
bool g_show_fps_hud = true;
bool g_mouse_look = true;
bool g_kb_enabled = true;
uint32_t g_mouse_sens = 100;   // 25..300 percent
uint32_t g_xbox_language = 0;  // 0=Auto (OS), XC_LANGUAGE: 1=English, 3=Deutsch, 4=Francais, 5=Espanol, 6=Italiano
bool g_lang_restart_notice = false;
bool g_miku_restart_notice = false;

inline const char* T(const char* en, const char* es) { return app::UiSpanish() ? es : en; }

// 16 Xbox gamepad inputs (same order as input.h: 0..7 digital, 8..15 analog)
constexpr int kPadCount = 16;
const char* kPadLabelsEn[kPadCount] = {
    "D-Pad Up",        "D-Pad Down",        "D-Pad Left",      "D-Pad Right",
    "Start (Pause)",   "Back (Map)",        "Left Stick (L3)", "Right Stick (R3)",
    "A (Examine)",     "B (Cancel)",        "X (Run)",         "Y (Camera)",
    "RB (Lens +)",     "LB (Lens -)",       "LT (Run / Turn)", "RT (Shutter)",
};
const char* kPadLabelsEs[kPadCount] = {
    "D-Pad Arriba",    "D-Pad Abajo",       "D-Pad Izquierda", "D-Pad Derecha",
    "Start (Pausa)",   "Back (Mapa)",       "Stick Izq (L3)",  "Stick Der (R3)",
    "A (Examinar)",    "B (Cancelar)",      "X (Correr)",      "Y (Camara)",
    "RB (Lente +)",    "LB (Lente -)",      "LT (Correr/Giro)","RT (Disparar)",
};
const char* kPadKeys[kPadCount] = {
    "dpad_up", "dpad_down", "dpad_left", "dpad_right", "start", "back",  "l3", "r3",
    "a",       "b",         "x",         "y",          "black", "white", "lt", "rt",
};
int g_pad_map[kPadCount] = {};
int g_listening_pad = -1;

// 24 keyboard actions (0..7 sticks, 8..15 digital, 16..23 analog)
enum KbAction : int {
    kKbMoveUp = 0, kKbMoveDown, kKbMoveLeft, kKbMoveRight,
    kKbCamUp, kKbCamDown, kKbCamLeft, kKbCamRight,
    kKbDpadUp, kKbDpadDown, kKbDpadLeft, kKbDpadRight,
    kKbStart, kKbBack, kKbL3, kKbR3,
    kKbA, kKbB, kKbX, kKbY, kKbBlack, kKbWhite, kKbLT, kKbRT,
    kKbCount
};
const char* kKbLabelsEn[kKbCount] = {
    "Move Up (Left Stick)",     "Move Down (Left Stick)",   "Move Left",       "Move Right",
    "Camera Up (Right Stick)",  "Camera Down (Right Stick)","Camera Left",     "Camera Right",
    "D-Pad Up",                 "D-Pad Down",               "D-Pad Left",      "D-Pad Right",
    "Start (Pause)",            "Back (Map)",               "Left Stick (L3)", "Right Stick (R3)",
    "A (Examine / Confirm)",    "B (Cancel / Back)",        "X (Run)",         "Y (Camera Obscura)",
    "RB (Lens +)",              "LB (Lens -)",              "LT (Run / Turn)", "RT (Shutter)",
};
const char* kKbLabelsEs[kKbCount] = {
    "Mover Arriba (Stick Izq)", "Mover Abajo (Stick Izq)",  "Mover Izquierda", "Mover Derecha",
    "Camara Arriba (Stick Der)","Camara Abajo (Stick Der)", "Camara Izquierda","Camara Derecha",
    "D-Pad Arriba",             "D-Pad Abajo",              "D-Pad Izquierda", "D-Pad Derecha",
    "Start (Pausa)",            "Back (Mapa)",              "Stick Izq (L3)",  "Stick Der (R3)",
    "A (Examinar / Aceptar)",   "B (Cancelar / Atras)",     "X (Correr)",      "Y (Camara Obscura)",
    "RB (Lente +)",             "LB (Lente -)",             "LT (Correr/Giro)","RT (Disparar)",
};
const char* kKbKeys[kKbCount] = {
    "move_up", "move_down", "move_left", "move_right", "cam_up", "cam_down", "cam_left", "cam_right",
    "dpad_up", "dpad_down", "dpad_left", "dpad_right", "start",  "back",     "l3",       "r3",
    "a",       "b",         "x",         "y",          "black",  "white",    "lt",       "rt",
};
int g_kb_map[kKbCount] = {};
int g_listening_kb = -1;

void ResetKbDefaults() {
    g_kb_map[kKbMoveUp] = 'W';
    g_kb_map[kKbMoveDown] = 'S';
    g_kb_map[kKbMoveLeft] = 'A';
    g_kb_map[kKbMoveRight] = 'D';
    g_kb_map[kKbCamUp] = 'I';
    g_kb_map[kKbCamDown] = 'K';
    g_kb_map[kKbCamLeft] = 'J';
    g_kb_map[kKbCamRight] = 'L';
    g_kb_map[kKbDpadUp] = VK_UP;
    g_kb_map[kKbDpadDown] = VK_DOWN;
    g_kb_map[kKbDpadLeft] = VK_LEFT;
    g_kb_map[kKbDpadRight] = VK_RIGHT;
    g_kb_map[kKbStart] = VK_TAB;
    g_kb_map[kKbBack] = 'M';
    g_kb_map[kKbL3] = 'V';
    g_kb_map[kKbR3] = 'B';
    g_kb_map[kKbA] = 'E';
    g_kb_map[kKbB] = 'C';
    g_kb_map[kKbX] = VK_LSHIFT;
    g_kb_map[kKbY] = 'F';
    g_kb_map[kKbBlack] = '2';
    g_kb_map[kKbWhite] = '1';
    g_kb_map[kKbLT] = VK_LCONTROL;
    g_kb_map[kKbRT] = VK_SPACE;
}

std::string VkName(int vk) {
    if (vk <= 0) return T("Unbound", "Sin asignar");
    switch (vk) {
        case VK_LBUTTON: return T("Left Click", "Clic Izq");
        case VK_RBUTTON: return T("Right Click", "Clic Der");
        case VK_MBUTTON: return T("Middle Click", "Clic Medio");
        case VK_RETURN: return "Enter";
        case VK_SPACE: return T("Space", "Espacio");
        case VK_TAB: return "Tab";
        case VK_BACK: return T("Backspace", "Retroceso");
        case VK_ESCAPE: return "Esc";
        case VK_LSHIFT: case VK_SHIFT: return T("Left Shift", "Shift Izq");
        case VK_RSHIFT: return T("Right Shift", "Shift Der");
        case VK_LCONTROL: case VK_CONTROL: return T("Left Ctrl", "Ctrl Izq");
        case VK_RCONTROL: return T("Right Ctrl", "Ctrl Der");
        case VK_LMENU: case VK_MENU: return T("Left Alt", "Alt Izq");
        case VK_RMENU: return T("Right Alt", "Alt Der");
        case VK_UP: return T("Up Arrow", "Flecha Arriba");
        case VK_DOWN: return T("Down Arrow", "Flecha Abajo");
        case VK_LEFT: return T("Left Arrow", "Flecha Izq");
        case VK_RIGHT: return T("Right Arrow", "Flecha Der");
        default: break;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, char(vk));
    UINT sc = MapVirtualKeyA(UINT(vk), MAPVK_VK_TO_VSC);
    char buf[64] = {};
    if (sc && GetKeyNameTextA(LONG(sc << 16), buf, sizeof(buf)) > 0) return buf;
    char hex[16];
    std::snprintf(hex, sizeof(hex), "VK_%02X", vk);
    return hex;
}

std::atomic<int> g_mouse_dx{0};
std::atomic<int> g_mouse_dy{0};
POINT g_last_mouse{0, 0};
bool g_have_mouse = false;

bool KeyDown(int vk) { return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0; }

bool WindowActive() {
    HWND w = static_cast<HWND>(app::Window());
    return w && GetForegroundWindow() == w;
}

void OpenFolder(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void ApplyPreset(int preset) {
    app::Settings& s = app::Get();
    s.vsync = true;
    s.fps_cap = 60;
    if (preset == 0) {
        s.width = 1280;
        s.height = 720;
        s.render_percent = 75;
        s.aniso = 2;
    } else if (preset == 1) {
        s.width = 1280;
        s.height = 720;
        s.render_percent = 100;
        s.aniso = 4;
    } else {
        s.width = 1920;
        s.height = 1080;
        s.render_percent = 100;
        s.aniso = 8;
    }
    app::Save();
    app::ApplyDisplay();
}

void OnLoadSettings(const void* table_ptr) {
    input::GetDefaultGamepadMap(g_pad_map);
    ResetKbDefaults();
    const auto& t = *static_cast<const toml::table*>(table_ptr);
    if (const auto* pm = t["gamepad_map"].as_table()) {
        for (int i = 0; i < kPadCount; i++) {
            g_pad_map[i] = int((*pm)[kPadKeys[i]].value_or(int64_t(g_pad_map[i])));
        }
    }
    if (const auto* km = t["keyboard_map"].as_table()) {
        for (int i = 0; i < kKbCount; i++) {
            g_kb_map[i] = int((*km)[kKbKeys[i]].value_or(int64_t(g_kb_map[i])));
        }
    }
    input::SetGamepadMap(g_pad_map);
}

void OnSaveSettings(void* table_ptr) {
    auto& t = *static_cast<toml::table*>(table_ptr);
    toml::table pm;
    for (int i = 0; i < kPadCount; i++) pm.insert(kPadKeys[i], int64_t(g_pad_map[i]));
    t.insert("gamepad_map", std::move(pm));
    toml::table km;
    for (int i = 0; i < kKbCount; i++) km.insert(kKbKeys[i], int64_t(g_kb_map[i]));
    t.insert("keyboard_map", std::move(km));
}

void OnInit() {
    // Fatal Project pre-opens all ~1,932 game files simultaneously at boot into its file handle table.
    // Windows UCRT caps fopen() at 512 open streams by default; raise it to the maximum (8192).
    int max_fd = _setmaxstdio(8192);
    LOGR("FatalProject: raised UCRT max open stdio files to %d", max_fd);

    // Ensure key/gamepad defaults are populated even when settings.toml didn't exist yet
    if (g_kb_map[kKbMoveUp] == 0) ResetKbDefaults();
    if (g_pad_map[0] == 0 && g_pad_map[1] == 0) {
        input::GetDefaultGamepadMap(g_pad_map);
        input::SetGamepadMap(g_pad_map);
    }

    // Apply Xbox Dashboard language (controls in-game text & cutscene subtitles in PAL build)
    if (g_xbox_language == 0) {
        g_xbox_language = app::UiSpanish() ? 5u : 1u;
    }
    kernel::SetLanguage(g_xbox_language);

    // First launch without config/settings.toml: apply balanced portable defaults
    std::filesystem::path cfg = app::ExeDir() / "config" / app::kGame.settings;
    if (!std::filesystem::exists(cfg)) {
        app::Settings& s = app::Get();
        s.renderer = app::Renderer::D3D11;
        s.display_mode = app::DisplayMode::Windowed;
        s.width = 1280;
        s.height = 720;
        s.render_percent = 100;
        s.fps_cap = 60;
        s.vsync = true;
        s.aniso = 4;
        s.custom_textures = true;
        s.audio_output = audio::kOutputStereo;
        audio::SetOutputMode(s.audio_output);
        app::Save();
        LOGI("FatalProject: applied first-run portable defaults");
    }
}

bool OnMessage(void* hwnd_ptr, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    HWND hwnd = static_cast<HWND>(hwnd_ptr);
    if (msg == WM_KEYDOWN) {
        // Capture key when user is rebinding a keyboard action
        if (g_listening_kb >= 0 && !(lp & (1 << 30))) {
            if (wp == VK_ESCAPE) {
                g_listening_kb = -1;
            } else if (wp != VK_F1 && wp != VK_F2) {
                int vk = int(wp);
                if (vk == VK_SHIFT) vk = (MapVirtualKeyA((lp >> 16) & 0xFF, MAPVK_VSC_TO_VK_EX) == VK_RSHIFT) ? VK_RSHIFT : VK_LSHIFT;
                if (vk == VK_CONTROL) vk = (lp & (1 << 24)) ? VK_RCONTROL : VK_LCONTROL;
                if (vk == VK_MENU) vk = (lp & (1 << 24)) ? VK_RMENU : VK_LMENU;
                g_kb_map[g_listening_kb] = vk;
                g_listening_kb = -1;
                app::Save();
            }
            *result = 0;
            return true;
        }
        if (wp == VK_F1 && !(lp & (1 << 30))) {
            g_show_menu = !g_show_menu;
            g_listening_kb = -1;
            g_listening_pad = -1;
            *result = 0;
            return true;
        }
        if (wp == VK_F2 && !(lp & (1 << 30))) {
            g_show_fps_hud = !g_show_fps_hud;
            *result = 0;
            return true;
        }
    }
    if (msg == WM_SYSKEYDOWN && wp == VK_RETURN && (lp & (1 << 29)) && !(lp & (1 << 30))) {
        app::Settings& s = app::Get();
        s.display_mode = (s.display_mode == app::DisplayMode::Windowed) ? app::DisplayMode::Borderless
                                                                        : app::DisplayMode::Windowed;
        app::Save();
        app::ApplyDisplay();
        *result = 0;
        return true;
    }
    if (msg == WM_MOUSEMOVE && g_mouse_look && !g_show_menu && GetForegroundWindow() == hwnd) {
        POINT pt{int16_t(lp & 0xFFFF), int16_t((lp >> 16) & 0xFFFF)};
        if (g_have_mouse) {
            g_mouse_dx.fetch_add(pt.x - g_last_mouse.x, std::memory_order_relaxed);
            g_mouse_dy.fetch_add(pt.y - g_last_mouse.y, std::memory_order_relaxed);
        }
        g_last_mouse = pt;
        g_have_mouse = true;
    }
    if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) {
        g_have_mouse = false;
    }
    return false;
}

void OnPad(int port, input::Pad& p) {
    if (port != 0 || !g_kb_enabled) return;
    p.connected = true;
    if (g_show_menu || !WindowActive()) return;

    int lx = p.lx, ly = p.ly;
    if (KeyDown(g_kb_map[kKbMoveLeft])) lx -= 32767;
    if (KeyDown(g_kb_map[kKbMoveRight])) lx += 32767;
    if (KeyDown(g_kb_map[kKbMoveUp])) ly += 32767;
    if (KeyDown(g_kb_map[kKbMoveDown])) ly -= 32767;
    p.lx = int16_t(std::clamp(lx, -32768, 32767));
    p.ly = int16_t(std::clamp(ly, -32768, 32767));

    int rx = p.rx, ry = p.ry;
    if (KeyDown(g_kb_map[kKbCamLeft])) rx -= 32767;
    if (KeyDown(g_kb_map[kKbCamRight])) rx += 32767;
    if (KeyDown(g_kb_map[kKbCamUp])) ry += 32767;
    if (KeyDown(g_kb_map[kKbCamDown])) ry -= 32767;
    if (g_mouse_look && (KeyDown(VK_RBUTTON) || KeyDown(VK_MBUTTON))) {
        int dx = g_mouse_dx.exchange(0, std::memory_order_relaxed);
        int dy = g_mouse_dy.exchange(0, std::memory_order_relaxed);
        float scale = 1200.0f * (float(g_mouse_sens) / 100.0f);
        rx += int(std::lround(dx * scale));
        ry -= int(std::lround(dy * scale));
    } else {
        g_mouse_dx.store(0, std::memory_order_relaxed);
        g_mouse_dy.store(0, std::memory_order_relaxed);
    }
    p.rx = int16_t(std::clamp(rx, -32768, 32767));
    p.ry = int16_t(std::clamp(ry, -32768, 32767));

    // Digital buttons: D-Pad, Start, Back, L3, R3
    for (int i = 0; i < 8; i++) {
        if (KeyDown(g_kb_map[kKbDpadUp + i])) p.buttons |= uint16_t(1u << i);
    }
    // Convenience secondary keys (Enter=A, Backspace=B, Esc=Start, LMB=RT)
    if (KeyDown(VK_ESCAPE)) p.buttons |= 0x0010;
    if (KeyDown(VK_RETURN)) p.analog[0] = 255;
    if (KeyDown(VK_BACK)) p.analog[1] = 255;
    if (g_mouse_look && KeyDown(VK_LBUTTON)) p.analog[7] = 255;

    // Analog buttons: A, B, X, Y, Black, White, LT, RT
    for (int i = 0; i < 8; i++) {
        if (KeyDown(g_kb_map[kKbA + i])) p.analog[i] = 255;
    }
}

void OnUi(double fps) {
    // Only allow ImGui keyboard/gamepad navigation while the F1 menu is open.
    // Otherwise holding Xbox X opens ImGui's NavWindowing switcher box in the middle of the screen!
    ImGuiIO& io = ImGui::GetIO();
    if (g_show_menu) {
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    } else {
        io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
    }

    static uint32_t s_frame = 0;
    s_frame++;
    if (diag::Perf() && (s_frame == 1 || (s_frame % 60) == 0)) {
        const auto& gp = gpu::g_perf;
        LOGR("perf: frame %u, %.1f FPS (%.2f ms) | draws=%llu verts=%llu texups=%llu shaders=%llu | st=%u/%u title=%u",
             s_frame, fps, fps > 0.1 ? (1000.0 / fps) : 0.0, (unsigned long long)gp.draws, (unsigned long long)gp.verts,
             (unsigned long long)gp.texups, (unsigned long long)gp.shaders, uint32_t(kernel::G<uint8_t>(0x1E1C37)),
             uint32_t(kernel::G<uint8_t>(0x1E1C3B)), uint32_t(kernel::G<uint8_t>(0x1E7BF4)));
        logx::Flush();
    }

    if (g_show_fps_hud && !g_show_menu) {
        ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.45f);
        constexpr ImGuiWindowFlags kHudFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                               ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                                               ImGuiWindowFlags_NoInputs;
        if (ImGui::Begin("##fp_fps", nullptr, kHudFlags)) {
            double ms = fps > 0.1 ? (1000.0 / fps) : 0.0;
            ImGui::Text("Fatal Project PC | %.1f FPS (%.1f ms) | %s | F1: Menu", fps, ms,
                        app::RendererName(app::Get().renderer));
        }
        ImGui::End();
    }

    if (!g_show_menu) return;

    // Poll physical gamepad while waiting for a gamepad rebind
    if (g_listening_pad >= 0) {
        int code = input::PollAnyPhysicalGamepadInput(0);
        if (code >= 0) {
            g_pad_map[g_listening_pad] = code;
            input::SetGamepadMap(g_pad_map);
            g_listening_pad = -1;
            app::Save();
        }
    }

    const bool es = app::UiSpanish();
    ImGui::SetNextWindowSize(ImVec2(560.0f, 600.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(es ? "Fatal Project - Configuracion PC###fp_cfg" : "Fatal Project - PC Settings###fp_cfg",
                      &g_show_menu)) {
        ImGui::End();
        return;
    }

    app::Settings& s = app::Get();
    bool changed = false;
    bool display_changed = false;

    double ms = fps > 0.1 ? (1000.0 / fps) : 0.0;
    std::string gpu_name = app::GpuName();
    ImGui::Text("%s: %.1f FPS (%.2f ms) | %s", T("Performance", "Rendimiento"), fps, ms, app::RendererName(s.renderer));
    if (!gpu_name.empty()) {
        ImGui::TextDisabled("GPU: %s", gpu_name.c_str());
    }
    ImGui::Separator();

    if (ImGui::BeginTabBar("pz_tabs")) {
        // --- TAB 1: GRAPHICS & SYSTEM ---
        if (ImGui::BeginTabItem(T("Graphics###tab_gfx", "Graficos###tab_gfx"))) {
            ImGui::Text("%s", T("Quick Presets:", "Perfiles rapidos:"));
            if (ImGui::Button(T("Performance (720p 75%)", "Ligero (720p 75%)"))) ApplyPreset(0);
            ImGui::SameLine();
            if (ImGui::Button(T("Balanced (720p)", "Balanceado (720p)"))) ApplyPreset(1);
            ImGui::SameLine();
            if (ImGui::Button(T("High (1080p)", "Calidad (1080p)"))) ApplyPreset(2);
            ImGui::Separator();

            const char* ui_langs_en[] = {"Auto (System)", "English", "Espanol"};
            const char* ui_langs_es[] = {"Auto (Sistema)", "English", "Espanol"};
            int cur_uil = int(std::min(s.ui_language, 2u));
            if (ImGui::Combo(T("Menu Language", "Idioma del Menu"), &cur_uil, es ? ui_langs_es : ui_langs_en, 3)) {
                s.ui_language = uint32_t(cur_uil);
                changed = true;
            }

            const char* renderers[] = {"Direct3D 11", "Direct3D 12", "Vulkan"};
            int cur_r = int(s.renderer);
            if (ImGui::Combo(T("Graphics API", "API Grafica"), &cur_r, renderers, 3)) {
                s.renderer = app::Renderer(cur_r);
                changed = true;
            }

            const char* modes_en[] = {"Fullscreen", "Borderless", "Windowed"};
            const char* modes_es[] = {"Pantalla Completa", "Sin Bordes (Borderless)", "Ventana"};
            int cur_m = int(s.display_mode);
            if (ImGui::Combo(T("Display Mode", "Modo de Pantalla"), &cur_m, es ? modes_es : modes_en, 3)) {
                s.display_mode = app::DisplayMode(cur_m);
                changed = display_changed = true;
            }

            const char* res_labels_en[] = {
                "480p (854x480)",    "640p (1138x640)", "720p (1280x720)",
                "1080p (1920x1080)", "1440p (2560x1440)","2160p / 4K (3840x2160)",
                "Desktop Native",
            };
            const char* res_labels_es[] = {
                "480p (854x480)",    "640p (1138x640)", "720p (1280x720)",
                "1080p (1920x1080)", "1440p (2560x1440)","2160p / 4K (3840x2160)",
                "Nativa del Escritorio",
            };
            const uint32_t res_w[] = {854, 1138, 1280, 1920, 2560, 3840, 0};
            const uint32_t res_h[] = {480, 640, 720, 1080, 1440, 2160, 0};
            int cur_res = 6;
            for (int i = 0; i < 7; i++) {
                if (s.width == res_w[i] && s.height == res_h[i]) {
                    cur_res = i;
                    break;
                }
            }
            if (ImGui::Combo(T("Resolution", "Resolucion"), &cur_res, es ? res_labels_es : res_labels_en, 7)) {
                s.width = res_w[cur_res];
                s.height = res_h[cur_res];
                changed = display_changed = true;
            }

            const char* aspects_en[] = {"4:3 (Original)", "16:9 (Widescreen Hor+)", "Fullscreen (Unstretched Hor+)"};
            const char* aspects_es[] = {"4:3 (Original)", "16:9 (Panoramico Hor+)", "Pantalla Completa (Sin estirar)"};
            int cur_ar = int(std::min(s.aspect_ratio, 2u));
            if (ImGui::Combo(T("Aspect Ratio", "Relacion de Aspecto"), &cur_ar, es ? aspects_es : aspects_en, 3)) {
                s.aspect_ratio = uint32_t(cur_ar);
                changed = true;
            }

            int rp = int(s.render_percent);
            if (ImGui::SliderInt(T("Internal Scale (%)", "Escala Interna (%)"), &rp, 50, 200, "%d%%")) {
                s.render_percent = uint32_t(rp);
                changed = true;
            }

            const char* caps_en[] = {"60 FPS (Native Speed)", "Monitor Refresh Rate", "Unlimited"};
            const char* caps_es[] = {"60 FPS (Velocidad Nativa)", "Frecuencia Monitor", "Ilimitado"};
            const uint32_t cap_vals[] = {60, app::kFpsCapRefresh, 0};
            int cur_cap = 0;
            for (int i = 0; i < 3; i++) {
                if (s.fps_cap == cap_vals[i]) {
                    cur_cap = i;
                    break;
                }
            }
            if (ImGui::Combo(T("FPS Limit", "Limite FPS"), &cur_cap, es ? caps_es : caps_en, 3)) {
                s.fps_cap = cap_vals[cur_cap];
                changed = true;
            }

            if (ImGui::Checkbox(T("VSync (Recommended)", "VSync (Recomendado)"), &s.vsync)) changed = true;

            const char* anisos_en[] = {"Default", "2x", "4x", "8x", "16x"};
            const char* anisos_es[] = {"Por defecto", "2x", "4x", "8x", "16x"};
            const uint32_t aniso_vals[] = {0, 2, 4, 8, 16};
            int cur_a = 2;
            for (int i = 0; i < 5; i++) {
                if (s.aniso == aniso_vals[i]) {
                    cur_a = i;
                    break;
                }
            }
            if (ImGui::Combo(T("Anisotropic Filtering", "Filtro Anisotropico"), &cur_a, es ? anisos_es : anisos_en, 5)) {
                s.aniso = aniso_vals[cur_a];
                changed = true;
            }

            const char* audio_modes_en[] = {"Auto", "Stereo", "5.1 Surround", "Mono"};
            const char* audio_modes_es[] = {"Auto", "Estereo", "5.1 Surround", "Mono"};
            int cur_au = int(s.audio_output);
            if (ImGui::Combo(T("Audio Output", "Salida de Audio"), &cur_au, es ? audio_modes_es : audio_modes_en, 4)) {
                s.audio_output = uint32_t(cur_au);
                audio::SetOutputMode(s.audio_output);
                changed = true;
            }

            const char* langs_en[] = {"English (subtitles)", "Espanol (subtitles)",
                                      "Francais (subtitles)", "Deutsch (subtitles)",
                                      "Italiano (subtitles)"};
            const char* langs_es[] = {"English (con subtitulos)", "Espanol (con subtitulos)",
                                      "Francais (con subtitulos)", "Deutsch (con subtitulos)",
                                      "Italiano (con subtitulos)"};
            const uint32_t lang_vals[] = {1, 5, 4, 3, 6};
            int cur_lang = 0;
            for (int i = 0; i < 5; i++) {
                if (g_xbox_language == lang_vals[i]) {
                    cur_lang = i;
                    break;
                }
            }
            if (ImGui::Combo(T("Game Language", "Idioma del Juego"), &cur_lang, es ? langs_es : langs_en, 5)) {
                g_xbox_language = lang_vals[cur_lang];
                kernel::SetLanguage(g_xbox_language);
                g_lang_restart_notice = true;
                changed = true;
            }
            if (ImGui::Checkbox(T("English Subtitles (FMV & Cutscenes)", "Subtitulos en Ingles (FMV y Escenas)"),
                                &s.english_subtitles)) {
                g_lang_restart_notice = true;
                changed = true;
            }
            if (g_lang_restart_notice) {
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s",
                                   T("Restart the game to apply language/subtitle changes.",
                                     "Reinicia el juego para aplicar cambios de idioma/subtitulos."));
            }

            const char* miku_models_en[] = {"Western (Default)", "Japanese (Original)"};
            const char* miku_models_es[] = {"Occidental (Por defecto)", "Japones (Original)"};
            int cur_miku = s.miku_jp_model ? 1 : 0;
            if (ImGui::Combo(T("Miku 3D Model", "Modelo 3D de Miku"), &cur_miku,
                             es ? miku_models_es : miku_models_en, 2)) {
                s.miku_jp_model = (cur_miku == 1);
                g_miku_restart_notice = true;
                changed = true;
            }
            if (g_miku_restart_notice) {
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s",
                                   T("Restart the game to switch Miku's 3D model.",
                                     "Reinicia el juego para cambiar el modelo 3D de Miku."));
            }

            if (ImGui::Checkbox(T("Show FPS HUD (F2)", "Mostrar HUD de FPS (F2)"), &g_show_fps_hud)) changed = true;
            ImGui::EndTabItem();
        }

        // --- TAB 2: CONTROLS (GAMEPAD + KEYBOARD) ---
        if (ImGui::BeginTabItem(T("Controls###tab_ctrl", "Controles###tab_ctrl"))) {
            if (ImGui::Checkbox(T("Enable Keyboard + Mouse", "Activar Teclado + Raton"), &g_kb_enabled)) changed = true;
            if (ImGui::Checkbox(T("Mouse Look (hold Right Click)", "Raton para apuntar (mantener Clic Derecho)"), &g_mouse_look)) changed = true;
            int sens = int(g_mouse_sens);
            if (ImGui::SliderInt(T("Mouse Sensitivity (%)", "Sensibilidad Raton (%)"), &sens, 25, 300)) {
                g_mouse_sens = uint32_t(sens);
                changed = true;
            }
            ImGui::Separator();

            const char** pad_labels = es ? kPadLabelsEs : kPadLabelsEn;
            const char** kb_labels = es ? kKbLabelsEs : kKbLabelsEn;

            if (ImGui::CollapsingHeader(T("Gamepad Button Mapping###hdr_pad", "Asignar Botones del Mando (Gamepad)###hdr_pad"),
                                        ImGuiTreeNodeFlags_DefaultOpen)) {
                if (ImGui::Button(T("Reset Gamepad Defaults", "Restaurar Mando por Defecto"))) {
                    input::GetDefaultGamepadMap(g_pad_map);
                    input::SetGamepadMap(g_pad_map);
                    g_listening_pad = -1;
                    changed = true;
                }
                if (g_listening_pad >= 0) {
                    ImGui::SameLine();
                    if (ImGui::Button(T("Cancel", "Cancelar"))) g_listening_pad = -1;
                }
                for (int i = 0; i < kPadCount; i++) {
                    ImGui::PushID(1000 + i);
                    ImGui::AlignTextToFramePadding();
                    ImGui::Text("%-20s", pad_labels[i]);
                    ImGui::SameLine(200.0f);
                    const char* lbl = (g_listening_pad == i)
                                          ? T("[Press gamepad button...]", "[Pulsa boton del mando...]")
                                          : input::PhysicalGamepadInputName(g_pad_map[i]);
                    if (ImGui::Button(lbl, ImVec2(220.0f, 0.0f))) {
                        g_listening_kb = -1;
                        g_listening_pad = (g_listening_pad == i) ? -1 : i;
                    }
                    ImGui::PopID();
                }
            }

            if (ImGui::CollapsingHeader(T("Keyboard Key Mapping###hdr_kb", "Asignar Teclas del Teclado###hdr_kb"))) {
                if (ImGui::Button(T("Reset Keyboard Defaults", "Restaurar Teclado por Defecto"))) {
                    ResetKbDefaults();
                    g_listening_kb = -1;
                    changed = true;
                }
                if (g_listening_kb >= 0) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s",
                                       T("Press a key (Esc cancels)...", "Pulsa una tecla (Esc cancela)..."));
                }
                for (int i = 0; i < kKbCount; i++) {
                    ImGui::PushID(2000 + i);
                    ImGui::AlignTextToFramePadding();
                    ImGui::Text("%-26s", kb_labels[i]);
                    ImGui::SameLine(230.0f);
                    std::string lbl = (g_listening_kb == i) ? T("[Press key...]", "[Pulsa tecla...]") : VkName(g_kb_map[i]);
                    if (ImGui::Button(lbl.c_str(), ImVec2(190.0f, 0.0f))) {
                        g_listening_pad = -1;
                        g_listening_kb = (g_listening_kb == i) ? -1 : i;
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndTabItem();
        }

        // --- TAB 3: TEXTURES & MODS ---
        if (ImGui::BeginTabItem(T("Textures & Mods###tab_tex", "Texturas y Mods###tab_tex"))) {
            ImGui::TextWrapped("%s", T(
                "Place upscaled PNG/DDS textures (or the full Media/ subfolder tree) inside textures/ next to FatalProject.exe. Scanned recursively.",
                "Coloca tus texturas reescaladas (o la carpeta Media/ completa con todas sus subcarpetas) en textures/ junto a FatalProject.exe. Se escanea recursivamente."));
            ImGui::Spacing();
            if (ImGui::Checkbox(T("Enable Custom Texture Replacement", "Reemplazar Texturas Personalizadas"), &s.custom_textures)) changed = true;
            if (ImGui::Checkbox(T("Dump Textures While Playing (into 'textures extracted')", "Volcar Texturas al Jugar (en 'textures extracted')"), &s.dump_textures)) changed = true;
            const char* dump_fmts_en[] = {"PNG (Recommended for ChaiNNer / AI)", "DDS (Native BC1/BC3)"};
            const char* dump_fmts_es[] = {"PNG (Recomendado para ChaiNNer / IA)", "DDS (BC1/BC3 nativo)"};
            int cur_df = int(s.texture_dump_format);
            if (ImGui::Combo(T("Dump Format", "Formato de Volcado"), &cur_df, es ? dump_fmts_es : dump_fmts_en, 2)) {
                s.texture_dump_format = uint32_t(cur_df);
                changed = true;
            }
            ImGui::Separator();
            ImGui::TextWrapped("%s", T(
                "Mods Folder (mods/): place loose game files matching the disc layout (e.g. mods/Media/msg/ig_msg_e.obj, FMVs, audio, models) to override the ISO cleanly without modifying it.",
                "Carpeta de Mods (mods/): coloca archivos sueltos con la misma ruta del disco (ej. mods/Media/msg/ig_msg_e.obj, videos, audio, modelos) para reemplazar los de la ISO sin modificarla."));
            ImGui::Spacing();
            if (ImGui::Button(T("Open textures/", "Abrir carpeta textures"))) {
                OpenFolder(app::ExeDir() / "textures");
            }
            ImGui::SameLine();
            if (ImGui::Button(T("Open textures extracted/", "Abrir textures extracted"))) {
                OpenFolder(app::ExeDir() / "textures extracted");
            }
            ImGui::SameLine();
            if (ImGui::Button(T("Open mods/", "Abrir carpeta mods"))) {
                OpenFolder(app::ExeDir() / "mods");
            }
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    if (changed) app::Save();
    if (display_changed) app::ApplyDisplay();

    ImGui::End();
}

}  // namespace

const app::GameInfo app::kGame = {
    .title = L"Fatal Project",
    .short_title = L"Fatal Project",
    .name = L"FatalProject",
    .log = "fatalproject",
    .settings = "settings.toml",
    .splash = L"splash",
    .missing = L"Place the Project Zero Europe Xbox ROM (.iso / .xiso or default.xbe) next to FatalProject.exe.",
    .images = {{"default.xbe", "FatalProject"}},
    .options = {
        {"show_fps_hud", &g_show_fps_hud, nullptr},
        {"kb_enabled", &g_kb_enabled, nullptr},
        {"mouse_look", &g_mouse_look, nullptr},
        {"mouse_sensitivity", nullptr, &g_mouse_sens},
        {"xbox_language", nullptr, &g_xbox_language},
    },
    .load = OnLoadSettings,
    .save = OnSaveSettings,
    .init = OnInit,
    .loaded = app::ApplyGameImagePatches,
    .window = nullptr,
    .message = OnMessage,
    .ui = OnUi,
    .pad = OnPad,
    .rumble = nullptr,
};
