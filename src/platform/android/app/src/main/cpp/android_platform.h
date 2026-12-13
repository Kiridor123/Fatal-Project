#pragma once
#include <android/native_window.h>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace pz_android {

// All visible on-screen Xbox controls EXCEPT Home and Right Stick
// (Right stick / camera is controlled by touching & dragging the right half of the screen!)
enum TouchControlId : int {
    kCtrlLeftStick = 0,
    kCtrlDpadUp,
    kCtrlDpadDown,
    kCtrlDpadLeft,
    kCtrlDpadRight,
    kCtrlA,
    kCtrlB,
    kCtrlX,
    kCtrlY,
    kCtrlBlack,
    kCtrlWhite,
    kCtrlLT,
    kCtrlRT,
    kCtrlStart,
    kCtrlBack,
    kCtrlCount
};

struct TouchControlLayout {
    float x = 0.5f;      // normalized [0..1] screen X
    float y = 0.5f;      // normalized [0..1] screen Y
    float scale = 1.0f;  // size multiplier [0.5..2.0]
};

struct MobileConfig {
    bool show_touch_controls = true;       // toggled via top-right small icon
    float touch_opacity = 0.65f;           // 0.15 .. 1.0
    float camera_touch_sens = 1.0f;        // 0.3 .. 3.0 sensitivity for right-half touch camera
    uint32_t gear_hide_seconds = 5;        // 2, 5, or 10 seconds
    bool show_fps_temp_hud = true;         // bottom-left plain white "60 FPS / 40 C" (no border/bg)
    uint32_t xbox_language = 5;            // 5 = Spanish default
    TouchControlLayout controls[kCtrlCount];
};

MobileConfig& Config();
void ResetDefaultTouchLayout();

// Surface & window management
ANativeWindow* GetNativeWindow();
uint32_t SurfaceWidth();
uint32_t SurfaceHeight();
bool SurfaceChangedAndClear();
bool IsPaused();

// Paths
const std::string& DataDir();
bool AssetsFound();
const std::string& StatusMessage();

// Temperature & FPS
float PhoneTempC();
void SetBatteryTempC(float c);
void ReportFps(float fps);
float CurrentFps();

// Touch & Gamepad bridge
void OnTouchEvent(int pointer_id, int action, float x, float y);
void OnGamepadKeyEvent(int key_code, bool down);
void OnGamepadAxesEvent(float lx, float ly, float rx, float ry, float lt, float rt, float hat_x, float hat_y);

// ImGui Android UI entry (called inside VulkanBackend::RenderUi)
void InitAndroidUi();
void RenderAndroidUi(uint32_t surface_w, uint32_t surface_h);
void NotifyUserTouchActivity();

// Gamepad remapping for Android physical controllers
int GetAndroidGamepadBinding(int xbox_btn_index);
void SetAndroidGamepadBinding(int xbox_btn_index, int android_code);
void ResetAndroidGamepadBindings();
int PollAnyAndroidGamepadInput();
const char* AndroidGamepadInputName(int code);
const char* XboxControlLabel(int xbox_btn_index);

// Touch pad virtual output merged into input::Poll()
struct VirtualPadState {
    uint16_t buttons = 0;  // Xbox digital mask
    uint8_t a = 0, b = 0, x = 0, y = 0, black = 0, white = 0, lt = 0, rt = 0;
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};
VirtualPadState SampleTouchPad();

}  // namespace pz_android
