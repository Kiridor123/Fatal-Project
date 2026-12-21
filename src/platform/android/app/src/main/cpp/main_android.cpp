// Android main entry, JNI lifecycle, settings persistence (toml++), thermal sensor, and game boot
#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <sys/system_properties.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <toml++/toml.hpp>

#include "android_platform.h"
#include "app/app.h"
#include "audio/audio.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "kernel/disc.h"
#include "kernel/kernel.h"

namespace fs = std::filesystem;

namespace pz_android {

namespace {

MobileConfig g_cfg;
std::string g_data_dir;
std::string g_status_msg;
std::atomic<bool> g_assets_found{false};
std::atomic<bool> g_booted{false};
std::atomic<bool> g_paused{false};

std::mutex g_win_lock;
ANativeWindow* g_window = nullptr;
std::atomic<uint32_t> g_surf_w{1280};
std::atomic<uint32_t> g_surf_h{720};
std::atomic<bool> g_surf_changed{false};

std::atomic<float> g_battery_temp_c{0.0f};
std::atomic<float> g_current_fps{0.0f};
std::atomic<float> g_cached_temp_c{0.0f};
std::once_flag g_temp_thread_once;

// Discovers the single best readable CPU/SoC thermal zone path once (never rescanned per frame).
std::string DiscoverThermalZonePath() {
    std::string fallback_path;
    for (int i = 0; i < 40; i++) {
        char type_path[96], temp_path[96];
        std::snprintf(type_path, sizeof(type_path), "/sys/class/thermal/thermal_zone%d/type", i);
        std::ifstream tf(type_path);
        if (!tf) continue;
        std::string type;
        std::getline(tf, type);
        for (char& c : type) c = char(std::tolower(uint8_t(c)));
        bool is_cpu = (type.find("cpu") != std::string::npos || type.find("soc") != std::string::npos);
        bool is_other = (type.find("tsens") != std::string::npos || type.find("skin") != std::string::npos ||
                         type.find("battery") != std::string::npos);
        if (!is_cpu && !is_other) continue;
        std::snprintf(temp_path, sizeof(temp_path), "/sys/class/thermal/thermal_zone%d/temp", i);
        std::ifstream vf(temp_path);
        double raw = 0;
        if (!vf || !(vf >> raw)) continue;
        float c = (raw > 1000.0) ? float(raw / 1000.0) : (raw > 150.0 ? float(raw / 10.0) : float(raw));
        if (c < 15.0f || c > 110.0f) continue;
        if (is_cpu) return temp_path;
        if (fallback_path.empty()) fallback_path = temp_path;
    }
    return fallback_path;
}

void StartTempMonitor() {
    std::call_once(g_temp_thread_once, [] {
        std::thread([] {
            std::string zone_path = DiscoverThermalZonePath();
            for (;;) {
                float temp = g_battery_temp_c.load(std::memory_order_relaxed);
                if (!zone_path.empty() && !g_paused.load(std::memory_order_relaxed)) {
                    std::ifstream vf(zone_path);
                    double raw = 0;
                    if (vf && (vf >> raw)) {
                        float c = (raw > 1000.0) ? float(raw / 1000.0) : (raw > 150.0 ? float(raw / 10.0) : float(raw));
                        if (c >= 15.0f && c <= 110.0f) temp = c;
                    }
                }
                g_cached_temp_c.store(temp, std::memory_order_relaxed);
                std::this_thread::sleep_for(std::chrono::seconds(2));
            }
        }).detach();
    });
}

bool TryFindGameFiles(app::GameFiles& out) {
    fs::path base(g_data_dir);
    fs::path assets = base / "assets";
    std::error_code ec;
    // Search directly in Fatal-Project/ first, then Fatal-Project/assets/
    for (const fs::path& dir : {base, assets}) {
        for (const char* name : {"default.xbe", "DEFAULT.XBE", "Default.xbe"}) {
            fs::path p = dir / name;
            if (fs::is_regular_file(p, ec)) {
                std::ifstream f(p, std::ios::binary);
                if (f) {
                    out.dir = dir;
                    out.xbe.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
                    if (!out.xbe.empty()) return true;
                }
            }
        }
        // Xbox ISO / XISO inside Fatal-Project/
        for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            for (char& c : ext) c = char(std::tolower(uint8_t(c)));
            if (ext != ".iso" && ext != ".xiso") continue;
            auto disc = std::make_unique<kernel::Disc>();
            std::string err;
            if (disc->Open(it->path(), err) && disc->Load("default.xbe", out.xbe)) {
                out.dir = dir;
                kernel::MountDisc(std::move(disc));
                return true;
            }
        }
    }
    return false;
}

void BootGameIfReady() {
    if (g_booted.load()) return;
    if (!GetNativeWindow() || g_data_dir.empty()) return;

    app::GameFiles gf;
    if (!TryFindGameFiles(gf)) {
        g_assets_found = false;
        g_status_msg = "Selecciona tu ROM (.iso / .xiso) de Fatal Project o copiala en:\n" + g_data_dir + "/";
        return;
    }

    if (g_booted.exchange(true)) return;
    g_assets_found = true;
    g_status_msg = "Iniciando Fatal Project...";

    std::thread([gf = std::move(gf)]() mutable {
        kernel::SetLanguage(g_cfg.xbox_language);
        fs::path saves = fs::path(g_data_dir) / "saves";
        std::error_code ec;
        fs::create_directories(saves, ec);
        if (!kernel::Boot(std::move(gf.xbe), "default.xbe", gf.dir.string(), saves.string())) {
            g_status_msg = "Error al iniciar la ROM (verifica que sea una ROM PAL Xbox valida).";
            g_booted = false;
        }
    }).detach();
}

}  // namespace

void ResetDefaultTouchLayout() {
    auto& c = g_cfg.controls;
    // Ergonomic landscape layout (normalized 0..1) — NO visible right joystick (right half of screen controls camera!)
    c[kCtrlLeftStick]  = {0.14f, 0.72f, 1.0f};
    c[kCtrlDpadUp]     = {0.14f, 0.34f, 0.90f};
    c[kCtrlDpadDown]   = {0.14f, 0.50f, 0.90f};
    c[kCtrlDpadLeft]   = {0.07f, 0.42f, 0.90f};
    c[kCtrlDpadRight]  = {0.21f, 0.42f, 0.90f};
    c[kCtrlA]          = {0.86f, 0.76f, 1.0f};
    c[kCtrlB]          = {0.93f, 0.62f, 1.0f};
    c[kCtrlX]          = {0.79f, 0.62f, 1.0f};
    c[kCtrlY]          = {0.86f, 0.48f, 1.0f};
    c[kCtrlBlack]      = {0.84f, 0.28f, 0.85f};
    c[kCtrlWhite]      = {0.74f, 0.28f, 0.85f};
    c[kCtrlLT]         = {0.10f, 0.14f, 1.0f};
    c[kCtrlRT]         = {0.90f, 0.14f, 1.0f};
    c[kCtrlStart]      = {0.57f, 0.90f, 0.85f};
    c[kCtrlBack]       = {0.43f, 0.90f, 0.85f};
}

MobileConfig& Config() { return g_cfg; }
const std::string& DataDir() { return g_data_dir; }
bool AssetsFound() { return g_assets_found.load(std::memory_order_relaxed); }
const std::string& StatusMessage() { return g_status_msg; }
bool IsPaused() { return g_paused.load(std::memory_order_relaxed); }

ANativeWindow* GetNativeWindow() {
    std::lock_guard<std::mutex> l(g_win_lock);
    return g_window;
}
uint32_t SurfaceWidth() { return g_surf_w.load(std::memory_order_relaxed); }
uint32_t SurfaceHeight() { return g_surf_h.load(std::memory_order_relaxed); }
bool SurfaceChangedAndClear() { return g_surf_changed.exchange(false, std::memory_order_acq_rel); }

void SetBatteryTempC(float c) { g_battery_temp_c.store(c, std::memory_order_relaxed); }
void ReportFps(float fps) { g_current_fps.store(fps, std::memory_order_relaxed); }
float CurrentFps() { return g_current_fps.load(std::memory_order_relaxed); }

float PhoneTempC() {
    StartTempMonitor();
    return g_cached_temp_c.load(std::memory_order_relaxed);
}

}  // namespace pz_android

// ============================================================================
// app::* implementation for Android
// ============================================================================
namespace app {

namespace {
Settings g_settings;
std::recursive_mutex g_ui_lock;
std::mutex g_gpu_name_lock;
std::string g_gpu_name;
std::atomic<uint32_t> g_bb_w{1280};
std::atomic<uint32_t> g_bb_h{720};
std::atomic<int> g_force43_frames{0};
}  // namespace

bool UiSpanish() {
    uint32_t pref = g_settings.ui_language;
    if (pref == 1) return false;
    if (pref == 2) return true;
    static const bool s_os_es = [] {
        char prop[PROP_VALUE_MAX] = {};
        if (__system_property_get("persist.sys.locale", prop) <= 0) {
            __system_property_get("ro.product.locale", prop);
        }
        return prop[0] == 'e' && prop[1] == 's';
    }();
    return s_os_es;
}

void SetGpuName(const char* name) {
    std::lock_guard<std::mutex> lock(g_gpu_name_lock);
    g_gpu_name = name ? name : "";
}

std::string GpuName() {
    std::lock_guard<std::mutex> lock(g_gpu_name_lock);
    return g_gpu_name;
}

void SetBackbufferSize(uint32_t w, uint32_t h) {
    if (w > 0 && h > 0) {
        g_bb_w.store(w, std::memory_order_relaxed);
        g_bb_h.store(h, std::memory_order_relaxed);
    }
}

float CurrentTargetAspect() {
    uint32_t ar = g_settings.aspect_ratio;
    if (ar == 0) return 4.0f / 3.0f;
    if (ar == 1) return 16.0f / 9.0f;
    uint32_t w = g_bb_w.load(std::memory_order_relaxed);
    uint32_t h = g_bb_h.load(std::memory_order_relaxed);
    if (w > 0 && h > 0) return std::clamp(float(w) / float(h), 4.0f / 3.0f, 3.6f);
    return 16.0f / 9.0f;
}

void NotifyForce43Overlay() {
    g_force43_frames.store(3, std::memory_order_relaxed);
}

bool IsForce43Overlay() {
    return g_force43_frames.load(std::memory_order_relaxed) > 0;
}

void TickForce43Overlay() {
    int cur = g_force43_frames.load(std::memory_order_relaxed);
    while (cur > 0 && !g_force43_frames.compare_exchange_weak(cur, cur - 1, std::memory_order_relaxed)) {}
}

Renderer DefaultRenderer() { return Renderer::Vulkan; }
Settings& Get() { return g_settings; }
std::recursive_mutex& UiLock() { return g_ui_lock; }
int Instance() { return 0; }
void* Window() { return pz_android::GetNativeWindow(); }
std::filesystem::path ExeDir() { return std::filesystem::path(pz_android::DataDir()); }

Mode Desktop() { return {pz_android::SurfaceWidth(), pz_android::SurfaceHeight()}; }
Mode Output() {
    if (g_settings.width && g_settings.height) return {g_settings.width, g_settings.height};
    return Desktop();
}

float RenderScale(uint32_t guest_height) {
    Mode out = Output();
    uint32_t h = out.height ? out.height : 720;
    uint32_t gh = guest_height ? guest_height : 480;
    float s = (float(h) * (float(g_settings.render_percent) / 100.0f)) / float(gh);
    return std::clamp(s, 0.5f, 4.5f);
}

bool Widescreen() {
    return g_settings.aspect_ratio != 0;  // 0 = 4:3, 1 = 16:9, 2 = Fullscreen
}

void ApplyDisplay() {}
void Pace() {
    // Lock Xbox fixed-timestep Swap cadence to 60 Hz without double-stalling against VSync FIFO
    static auto next = std::chrono::steady_clock::now();
    constexpr auto kFrame = std::chrono::microseconds(16667);
    auto now = std::chrono::steady_clock::now();
    if (now < next) {
        std::this_thread::sleep_until(next);
        next += kFrame;
    } else if (now - next > std::chrono::milliseconds(34)) {
        next = now + kFrame;
    } else {
        next = now + kFrame;
    }
}
void LogSettings() {}
void LogSystem() { LOGR("Platform: Android 64-bit (arm64-v8a), API 29+, Vulkan + AAudio"); }
bool OpenSplash() { return false; }
void SplashFirstFrame() {}
void CloseSplash() {}
void OpenGameWindow(bool) {}
bool StartHandover() { return false; }
bool HandingOver() { return false; }
void FinishHandover() {}
bool FindGame(GameFiles& gf) { return pz_android::TryFindGameFiles(gf); }
bool PrepareGameCode(const GameFiles&) { return true; }
std::string Sha1(const std::vector<uint8_t>&) { return {}; }

void Load() {
    pz_android::ResetDefaultTouchLayout();
    pz_android::ResetAndroidGamepadBindings();
    g_settings = Settings{};
    g_settings.renderer = Renderer::Vulkan;
    g_settings.width = 1138;
    g_settings.height = 640;      // 640p (1.333x) default: locked 60 FPS on Mali-G52 MC2 (TECNO KJ5)
    g_settings.aspect_ratio = 1;  // 16:9 default (0=4:3, 1=16:9, 2=Fullscreen)
    g_settings.fps_cap = 60;
    g_settings.vsync = true;
    g_settings.aniso = 0;  // Bilinear/trilinear default for 60 FPS on Mali-G52 mobile GPUs
    g_settings.custom_textures = true;

    fs::path path = ExeDir() / "config" / "settings.toml";
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return;
    try {
        toml::table tbl = toml::parse_file(path.string());
        if (auto v = tbl["width"].value<int64_t>()) g_settings.width = uint32_t(*v);
        if (auto v = tbl["height"].value<int64_t>()) g_settings.height = uint32_t(*v);
        if (auto v = tbl["render_percent"].value<int64_t>()) g_settings.render_percent = uint32_t(*v);
        if (auto v = tbl["aspect_ratio"].value<int64_t>()) g_settings.aspect_ratio = std::min<uint32_t>(uint32_t(*v), 2u);
        if (auto v = tbl["vsync"].value<bool>()) g_settings.vsync = *v;
        if (auto v = tbl["aniso"].value<int64_t>()) g_settings.aniso = uint32_t(*v);
        if (auto v = tbl["custom_textures"].value<bool>()) g_settings.custom_textures = *v;
        if (auto v = tbl["audio_output"].value<int64_t>()) g_settings.audio_output = uint32_t(*v);
        if (auto v = tbl["ui_language"].value<int64_t>()) g_settings.ui_language = std::min<uint32_t>(uint32_t(*v), 2u);
        if (auto v = tbl["miku_jp_model"].value<bool>()) g_settings.miku_jp_model = *v;
        if (auto v = tbl["english_subtitles"].value<bool>()) g_settings.english_subtitles = *v;

        auto& mc = pz_android::Config();
        if (auto v = tbl["xbox_language"].value<int64_t>()) mc.xbox_language = uint32_t(*v);
        if (auto v = tbl["show_touch_controls"].value<bool>()) mc.show_touch_controls = *v;
        if (auto v = tbl["touch_opacity"].value<double>()) mc.touch_opacity = float(*v);
        if (auto v = tbl["camera_touch_sens"].value<double>()) mc.camera_touch_sens = float(*v);
        if (auto v = tbl["gear_hide_seconds"].value<int64_t>()) {
            uint32_t sec = uint32_t(*v);
            if (sec == 2 || sec == 5 || sec == 10) mc.gear_hide_seconds = sec;
        }
        if (auto v = tbl["show_fps_temp_hud"].value<bool>()) mc.show_fps_temp_hud = *v;

        if (auto* gm = tbl["android_gamepad_map"].as_table()) {
            for (int i = 0; i < 16; i++) {
                std::string k = "b" + std::to_string(i);
                if (auto v = (*gm)[k].value<int64_t>()) pz_android::SetAndroidGamepadBinding(i, int(*v));
            }
        }
        if (auto* tl = tbl["touch_layout"].as_table()) {
            for (int i = 0; i < pz_android::kCtrlCount; i++) {
                std::string pfx = "c" + std::to_string(i);
                if (auto vx = (*tl)[pfx + "_x"].value<double>()) mc.controls[i].x = float(*vx);
                if (auto vy = (*tl)[pfx + "_y"].value<double>()) mc.controls[i].y = float(*vy);
                if (auto vs = (*tl)[pfx + "_s"].value<double>()) mc.controls[i].scale = float(*vs);
            }
        }
    } catch (...) {
    }
    kernel::SetLanguage(pz_android::Config().xbox_language);
    audio::SetOutputMode(g_settings.audio_output);
}

void Save() {
    toml::table tbl;
    tbl.insert_or_assign("width", int64_t(g_settings.width));
    tbl.insert_or_assign("height", int64_t(g_settings.height));
    tbl.insert_or_assign("render_percent", int64_t(g_settings.render_percent));
    tbl.insert_or_assign("aspect_ratio", int64_t(g_settings.aspect_ratio));
    tbl.insert_or_assign("vsync", g_settings.vsync);
    tbl.insert_or_assign("aniso", int64_t(g_settings.aniso));
    tbl.insert_or_assign("custom_textures", g_settings.custom_textures);
    tbl.insert_or_assign("audio_output", int64_t(g_settings.audio_output));
    tbl.insert_or_assign("ui_language", int64_t(g_settings.ui_language));
    tbl.insert_or_assign("miku_jp_model", g_settings.miku_jp_model);
    tbl.insert_or_assign("english_subtitles", g_settings.english_subtitles);

    const auto& mc = pz_android::Config();
    tbl.insert_or_assign("xbox_language", int64_t(mc.xbox_language));
    tbl.insert_or_assign("show_touch_controls", mc.show_touch_controls);
    tbl.insert_or_assign("touch_opacity", double(mc.touch_opacity));
    tbl.insert_or_assign("camera_touch_sens", double(mc.camera_touch_sens));
    tbl.insert_or_assign("gear_hide_seconds", int64_t(mc.gear_hide_seconds));
    tbl.insert_or_assign("show_fps_temp_hud", mc.show_fps_temp_hud);

    toml::table gm;
    for (int i = 0; i < 16; i++) gm.insert_or_assign("b" + std::to_string(i), int64_t(pz_android::GetAndroidGamepadBinding(i)));
    tbl.insert_or_assign("android_gamepad_map", std::move(gm));

    toml::table tl;
    for (int i = 0; i < pz_android::kCtrlCount; i++) {
        std::string pfx = "c" + std::to_string(i);
        tl.insert_or_assign(pfx + "_x", double(mc.controls[i].x));
        tl.insert_or_assign(pfx + "_y", double(mc.controls[i].y));
        tl.insert_or_assign(pfx + "_s", double(mc.controls[i].scale));
    }
    tbl.insert_or_assign("touch_layout", std::move(tl));

    std::error_code ec;
    fs::create_directories(ExeDir() / "config", ec);
    std::ofstream out(ExeDir() / "config" / "settings.toml");
    if (out) out << tbl << "\n";
}

const GameInfo kGame = {
    L"Fatal Project (Android)",
    L"Fatal Project",
    L"FatalProject",
    "fatalproject",
    "settings.toml",
    nullptr,
    L"Copia los archivos del juego en Fatal-Project/",
    {{"default.xbe", "FatalProject"}},
    {},
    nullptr,
    nullptr,
    nullptr,
    ApplyGameImagePatches,
    nullptr,
    nullptr,
};

}  // namespace app

// ============================================================================
// JNI Entry Points for com.fatalproject.recomp.MainActivity
// ============================================================================
extern "C" {

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeInit(JNIEnv* env, jclass, jstring data_dir) {
    const char* s = env->GetStringUTFChars(data_dir, nullptr);
    pz_android::g_data_dir = s ? s : "";
    if (s) env->ReleaseStringUTFChars(data_dir, s);

    std::error_code ec;
    fs::create_directories(fs::path(pz_android::g_data_dir) / "config", ec);
    fs::create_directories(fs::path(pz_android::g_data_dir) / "saves", ec);
    fs::create_directories(fs::path(pz_android::g_data_dir) / "textures", ec);
    fs::create_directories(fs::path(pz_android::g_data_dir) / "textures extracted", ec);
    fs::create_directories(fs::path(pz_android::g_data_dir) / "mods", ec);

    logx::Init((fs::path(pz_android::g_data_dir) / "config").string(), "fatalproject");
    app::Load();
    pz_android::InitAndroidUi();
    __android_log_print(ANDROID_LOG_INFO, "FatalProject", "Initialized Fatal-Project dir=%s",
                        pz_android::g_data_dir.c_str());
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnRomReady(JNIEnv*, jclass) {
    pz_android::BootGameIfReady();
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnSurfaceCreated(JNIEnv* env, jclass,
                                                                                       jobject surface) {
    {
        std::lock_guard<std::mutex> l(pz_android::g_win_lock);
        if (pz_android::g_window) ANativeWindow_release(pz_android::g_window);
        pz_android::g_window = ANativeWindow_fromSurface(env, surface);
        if (pz_android::g_window) {
            pz_android::g_surf_w = uint32_t(std::max(1, ANativeWindow_getWidth(pz_android::g_window)));
            pz_android::g_surf_h = uint32_t(std::max(1, ANativeWindow_getHeight(pz_android::g_window)));
        }
        pz_android::g_surf_changed = true;
    }
    pz_android::BootGameIfReady();
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnSurfaceChanged(JNIEnv* env, jclass,
                                                                                       jobject surface, jint width,
                                                                                       jint height) {
    {
        std::lock_guard<std::mutex> l(pz_android::g_win_lock);
        if (pz_android::g_window) ANativeWindow_release(pz_android::g_window);
        pz_android::g_window = ANativeWindow_fromSurface(env, surface);
        pz_android::g_surf_w = uint32_t(std::max(1, width));
        pz_android::g_surf_h = uint32_t(std::max(1, height));
        pz_android::g_surf_changed = true;
    }
    pz_android::BootGameIfReady();
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnSurfaceDestroyed(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> l(pz_android::g_win_lock);
    if (pz_android::g_window) {
        ANativeWindow_release(pz_android::g_window);
        pz_android::g_window = nullptr;
    }
    pz_android::g_surf_changed = true;
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnTouch(JNIEnv*, jclass, jint pointer_id,
                                                                              jint action, jfloat x, jfloat y) {
    pz_android::OnTouchEvent(pointer_id, action, x, y);
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnGamepadKey(JNIEnv*, jclass, jint key_code,
                                                                                   jboolean down) {
    pz_android::OnGamepadKeyEvent(key_code, down == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnGamepadAxes(JNIEnv*, jclass, jfloat lx,
                                                                                    jfloat ly, jfloat rx, jfloat ry,
                                                                                    jfloat lt, jfloat rt, jfloat hat_x,
                                                                                    jfloat hat_y) {
    pz_android::OnGamepadAxesEvent(lx, ly, rx, ry, lt, rt, hat_x, hat_y);
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeSetBatteryTemp(JNIEnv*, jclass, jfloat temp_c) {
    pz_android::SetBatteryTempC(temp_c);
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnResume(JNIEnv*, jclass) {
    pz_android::g_paused = false;
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnPause(JNIEnv*, jclass) {
    pz_android::g_paused = true;
}

JNIEXPORT void JNICALL Java_com_fatalproject_recomp_MainActivity_nativeOnDestroy(JNIEnv*, jclass) {
    app::Save();
    logx::Flush();
}

}  // extern "C"
