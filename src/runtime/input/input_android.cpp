// Android input: merges multi-touch Xbox controls + physical Android Bluetooth/USB gamepad with full remapping.
#include "core/input.h"

#include <android/keycodes.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>

#include "android_platform.h"

namespace pz_android {

namespace {

// Special synthetic Android input codes for analog triggers & D-Pad hat
constexpr int kAndroidLT = 1001;
constexpr int kAndroidRT = 1002;
constexpr int kAndroidHatUp = 1003;
constexpr int kAndroidHatDown = 1004;
constexpr int kAndroidHatLeft = 1005;
constexpr int kAndroidHatRight = 1006;

std::mutex g_pad_lock;
std::array<bool, 512> g_keys{};
float g_lx = 0, g_ly = 0, g_rx = 0, g_ry = 0;
float g_lt = 0, g_rt = 0, g_hat_x = 0, g_hat_y = 0;
int g_last_pressed_code = -1;

// 16 Xbox controls (excluding Home):
// 0..7 = DPad Up, Down, Left, Right, Start, Back, L3, R3
// 8..15 = A, B, X, Y, Black, White, LT, RT
constexpr int kDefaultMap[16] = {
    AKEYCODE_DPAD_UP,
    AKEYCODE_DPAD_DOWN,
    AKEYCODE_DPAD_LEFT,
    AKEYCODE_DPAD_RIGHT,
    AKEYCODE_BUTTON_START,
    AKEYCODE_BUTTON_SELECT,
    AKEYCODE_BUTTON_THUMBL,
    AKEYCODE_BUTTON_THUMBR,
    AKEYCODE_BUTTON_A,
    AKEYCODE_BUTTON_B,
    AKEYCODE_BUTTON_X,
    AKEYCODE_BUTTON_Y,
    AKEYCODE_BUTTON_R1,
    AKEYCODE_BUTTON_L1,
    kAndroidLT,
    kAndroidRT,
};

int g_map[16] = {
    AKEYCODE_DPAD_UP,     AKEYCODE_DPAD_DOWN,    AKEYCODE_DPAD_LEFT,   AKEYCODE_DPAD_RIGHT,
    AKEYCODE_BUTTON_START, AKEYCODE_BUTTON_SELECT, AKEYCODE_BUTTON_THUMBL, AKEYCODE_BUTTON_THUMBR,
    AKEYCODE_BUTTON_A,    AKEYCODE_BUTTON_B,     AKEYCODE_BUTTON_X,    AKEYCODE_BUTTON_Y,
    AKEYCODE_BUTTON_R1,   AKEYCODE_BUTTON_L1,    kAndroidLT,           kAndroidRT,
};

uint8_t ReadMappedInput(int code) {
    if (code == kAndroidLT) return uint8_t(std::clamp(g_lt * 255.0f, 0.0f, 255.0f));
    if (code == kAndroidRT) return uint8_t(std::clamp(g_rt * 255.0f, 0.0f, 255.0f));
    if (code == kAndroidHatUp) return (g_hat_y < -0.5f) ? 255 : 0;
    if (code == kAndroidHatDown) return (g_hat_y > 0.5f) ? 255 : 0;
    if (code == kAndroidHatLeft) return (g_hat_x < -0.5f) ? 255 : 0;
    if (code == kAndroidHatRight) return (g_hat_x > 0.5f) ? 255 : 0;
    if (code == AKEYCODE_DPAD_UP && g_hat_y < -0.5f) return 255;
    if (code == AKEYCODE_DPAD_DOWN && g_hat_y > 0.5f) return 255;
    if (code == AKEYCODE_DPAD_LEFT && g_hat_x < -0.5f) return 255;
    if (code == AKEYCODE_DPAD_RIGHT && g_hat_x > 0.5f) return 255;
    if (code >= 0 && code < int(g_keys.size()) && g_keys[size_t(code)]) return 255;
    return 0;
}

int16_t AxisToS16(float v) {
    if (std::fabs(v) < 0.12f) return 0;
    float s = std::clamp(v, -1.0f, 1.0f);
    return int16_t(s * 32767.0f);
}

int16_t MergeAxis(int16_t a, int16_t b) {
    return (std::abs(int(a)) >= std::abs(int(b))) ? a : b;
}

}  // namespace

void OnGamepadKeyEvent(int key_code, bool down) {
    if (key_code == AKEYCODE_BUTTON_MODE || key_code == AKEYCODE_HOME) return;
    std::lock_guard<std::mutex> lock(g_pad_lock);
    if (key_code >= 0 && key_code < int(g_keys.size())) {
        g_keys[size_t(key_code)] = down;
        if (down) g_last_pressed_code = key_code;
    }
}

void OnGamepadAxesEvent(float lx, float ly, float rx, float ry, float lt, float rt, float hat_x, float hat_y) {
    std::lock_guard<std::mutex> lock(g_pad_lock);
    g_lx = lx;
    g_ly = ly;
    g_rx = rx;
    g_ry = ry;
    g_lt = lt;
    g_rt = rt;
    g_hat_x = hat_x;
    g_hat_y = hat_y;
    if (lt > 0.5f) g_last_pressed_code = kAndroidLT;
    else if (rt > 0.5f) g_last_pressed_code = kAndroidRT;
}

int GetAndroidGamepadBinding(int idx) {
    if (idx < 0 || idx >= 16) return 0;
    std::lock_guard<std::mutex> lock(g_pad_lock);
    return g_map[idx];
}

void SetAndroidGamepadBinding(int idx, int code) {
    if (idx < 0 || idx >= 16) return;
    if (code == AKEYCODE_BUTTON_MODE || code == AKEYCODE_HOME) return;
    std::lock_guard<std::mutex> lock(g_pad_lock);
    g_map[idx] = code;
}

void ResetAndroidGamepadBindings() {
    std::lock_guard<std::mutex> lock(g_pad_lock);
    std::memcpy(g_map, kDefaultMap, sizeof(g_map));
}

int PollAnyAndroidGamepadInput() {
    std::lock_guard<std::mutex> lock(g_pad_lock);
    int c = g_last_pressed_code;
    g_last_pressed_code = -1;
    return c;
}

const char* AndroidGamepadInputName(int code) {
    switch (code) {
        case AKEYCODE_BUTTON_A: return "A / Cruz";
        case AKEYCODE_BUTTON_B: return "B / Circulo";
        case AKEYCODE_BUTTON_X: return "X / Cuadrado";
        case AKEYCODE_BUTTON_Y: return "Y / Triangulo";
        case AKEYCODE_BUTTON_L1: return "LB / L1";
        case AKEYCODE_BUTTON_R1: return "RB / R1";
        case AKEYCODE_BUTTON_L2: return "LT (Digital)";
        case AKEYCODE_BUTTON_R2: return "RT (Digital)";
        case kAndroidLT: return "LT / L2";
        case kAndroidRT: return "RT / R2";
        case AKEYCODE_BUTTON_START: return "Start / Menu";
        case AKEYCODE_BUTTON_SELECT: return "Back / Select";
        case AKEYCODE_BUTTON_THUMBL: return "L3 (Stick Izq)";
        case AKEYCODE_BUTTON_THUMBR: return "R3 (Stick Der)";
        case AKEYCODE_DPAD_UP:
        case kAndroidHatUp: return "Cruceta Arriba";
        case AKEYCODE_DPAD_DOWN:
        case kAndroidHatDown: return "Cruceta Abajo";
        case AKEYCODE_DPAD_LEFT:
        case kAndroidHatLeft: return "Cruceta Izq";
        case AKEYCODE_DPAD_RIGHT:
        case kAndroidHatRight: return "Cruceta Der";
        default: return "Boton Mando";
    }
}

const char* XboxControlLabel(int idx) {
    static const char* kNames[16] = {
        "Cruceta Arriba", "Cruceta Abajo", "Cruceta Izquierda", "Cruceta Derecha",
        "Start", "Back", "Stick Izq (L3)", "Stick Der (R3)",
        "Boton A", "Boton B", "Boton X", "Boton Y",
        "RB", "LB", "Gatillo LT", "Gatillo RT"
    };
    return (idx >= 0 && idx < 16) ? kNames[idx] : "?";
}

}  // namespace pz_android

namespace input {

void Init() {}

uint16_t HeldOnAnyController() {
    Pad p = Poll(0);
    uint16_t mask = 0;
    if (p.analog[0] > 128) mask |= 0x1000;
    if (p.analog[1] > 128) mask |= 0x2000;
    if (p.analog[2] > 128) mask |= 0x4000;
    if (p.analog[3] > 128) mask |= 0x8000;
    return mask;
}

Pad Poll(int port) {
    Pad out{};
    if (port != 0) return out;
    out.connected = true;

    // 1. Sample physical Android gamepad (remapped)
    {
        std::lock_guard<std::mutex> lock(pz_android::g_pad_lock);
        for (int i = 0; i < 8; i++) {
            if (pz_android::ReadMappedInput(pz_android::g_map[i]) > 127) out.buttons |= uint16_t(1u << i);
        }
        for (int i = 0; i < 8; i++) {
            out.analog[i] = pz_android::ReadMappedInput(pz_android::g_map[8 + i]);
        }
        out.lx = pz_android::AxisToS16(pz_android::g_lx);
        out.ly = pz_android::AxisToS16(-pz_android::g_ly);  // Xbox Y+ is up
        out.rx = pz_android::AxisToS16(pz_android::g_rx);
        out.ry = pz_android::AxisToS16(-pz_android::g_ry);
    }

    // 2. Merge on-screen virtual touch controller
    auto tp = pz_android::SampleTouchPad();
    out.buttons |= tp.buttons;
    out.analog[0] = std::max(out.analog[0], tp.a);
    out.analog[1] = std::max(out.analog[1], tp.b);
    out.analog[2] = std::max(out.analog[2], tp.x);
    out.analog[3] = std::max(out.analog[3], tp.y);
    out.analog[4] = std::max(out.analog[4], tp.black);
    out.analog[5] = std::max(out.analog[5], tp.white);
    out.analog[6] = std::max(out.analog[6], tp.lt);
    out.analog[7] = std::max(out.analog[7], tp.rt);
    out.lx = pz_android::MergeAxis(out.lx, tp.lx);
    out.ly = pz_android::MergeAxis(out.ly, tp.ly);
    out.rx = pz_android::MergeAxis(out.rx, tp.rx);
    out.ry = pz_android::MergeAxis(out.ry, tp.ry);
    return out;
}

void Rumble(int, uint16_t, uint16_t) {}

void SetGamepadMap(const int map[16]) {
    for (int i = 0; i < 16; i++) pz_android::SetAndroidGamepadBinding(i, map[i]);
}
void GetDefaultGamepadMap(int map[16]) {
    std::memcpy(map, pz_android::kDefaultMap, 16 * sizeof(int));
}
int PollAnyPhysicalGamepadInput(int) { return pz_android::PollAnyAndroidGamepadInput(); }
const char* PhysicalGamepadInputName(int code) { return pz_android::AndroidGamepadInputName(code); }

}  // namespace input
