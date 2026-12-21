// the settings file beside the exe
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <mutex>
#include <sstream>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "audio/audio.h"
#include "core/log.h"
#include "gpu/backend.h"

namespace app {

namespace {

const char* kModes[] = {"fullscreen", "borderless", "windowed"};
// by Renderer
const char* kRenderers[] = {"d3d11", "d3d12", "vulkan"};

// settings files before the renderer key had direct3d = 11 or 12
Renderer ParseRenderer(const toml::table& t, Renderer fallback) {
    std::string name = t["renderer"].value_or(std::string());
    for (uint32_t i = 0; i < std::size(kRenderers); i++) {
        if (name == kRenderers[i]) return Renderer(i);
    }
    if (auto old = t["direct3d"].value<int64_t>()) return *old == 11 ? Renderer::D3D11 : Renderer::D3D12;
    return fallback;
}

std::filesystem::path File() {
    std::filesystem::path dir = ExeDir() / "config";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::filesystem::path dst = dir / kGame.settings;
    // Migrate legacy settings.toml beside exe into config/
    std::filesystem::path legacy = ExeDir() / kGame.settings;
    if (!std::filesystem::exists(dst, ec) && std::filesystem::is_regular_file(legacy, ec)) {
        MoveFileExW(legacy.c_str(), dst.c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING);
    }
    return dst;
}

}  // namespace

// Wine and Proton run Vulkan natively and Direct3D through a translation layer
Renderer DefaultRenderer() {
    if (GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) return Renderer::Vulkan;
    return gpu::D3D12Supported() ? Renderer::D3D12 : Renderer::D3D11;
}

Settings& Get() {
    static Settings s;
    return s;
}

void Load() {
    Settings& s = Get();
    toml::table t;
    try {
        t = toml::parse_file(File().string());
    } catch (...) {
        return;
    }
    std::string mode = t["display_mode"].value_or(std::string(kModes[uint32_t(s.display_mode)]));
    for (uint32_t i = 0; i < 3; i++)
        if (mode == kModes[i]) s.display_mode = DisplayMode(i);
    s.width = t["width"].value_or(s.width);
    s.height = t["height"].value_or(s.height);
    s.render_percent = t["render_percent"].value_or(s.render_percent);
    s.aspect_ratio = std::min(t["aspect_ratio"].value_or(s.aspect_ratio), 2u);
    s.fps_cap = t["fps_cap"].value_or(s.fps_cap);
    s.vsync = t["vsync"].value_or(s.vsync);
    s.aniso = t["anisotropic_filtering"].value_or(s.aniso);
    s.renderer = ParseRenderer(t, s.renderer);
    s.custom_textures = t["custom_textures"].value_or(s.custom_textures);
    s.dump_textures = t["dump_textures"].value_or(s.dump_textures);
    s.texture_dump_format = std::min(t["texture_dump_format"].value_or(s.texture_dump_format), 1u);
    s.join_ip = t["join_ip"].value_or(s.join_ip);
    s.audio_output = std::min(t["audio_output"].value_or(s.audio_output), audio::kOutputMono);
    s.ui_language = std::min(t["ui_language"].value_or(s.ui_language), 2u);
    s.miku_jp_model = t["miku_jp_model"].value_or(s.miku_jp_model);
    s.english_subtitles = t["english_subtitles"].value_or(s.english_subtitles);
    for (const Option& o : kGame.options) {
        if (o.flag) *o.flag = t[o.key].value_or(*o.flag);
        else *o.value = t[o.key].value_or(*o.value);
    }
    if (kGame.load) kGame.load(&t);
    audio::SetOutputMode(s.audio_output);
}

namespace {

toml::table Table() {
    const Settings& s = Get();
    toml::table t{{"display_mode", kModes[uint32_t(s.display_mode)]},
                  {"width", int64_t(s.width)},
                  {"height", int64_t(s.height)},
                  {"render_percent", int64_t(s.render_percent)},
                  {"aspect_ratio", int64_t(s.aspect_ratio)},
                  {"fps_cap", int64_t(s.fps_cap)},
                  {"vsync", s.vsync},
                  {"anisotropic_filtering", int64_t(s.aniso)},
                  {"renderer", kRenderers[uint32_t(s.renderer)]},
                  {"custom_textures", s.custom_textures},
                  {"dump_textures", s.dump_textures},
                  {"texture_dump_format", int64_t(s.texture_dump_format)},
                  {"join_ip", s.join_ip},
                  {"audio_output", int64_t(s.audio_output)},
                  {"ui_language", int64_t(s.ui_language)},
                  {"miku_jp_model", s.miku_jp_model},
                  {"english_subtitles", s.english_subtitles}};
    for (const Option& o : kGame.options) {
        if (o.flag) t.insert(o.key, *o.flag);
        else t.insert(o.key, int64_t(*o.value));
    }
    if (kGame.save) kGame.save(&t);
    return t;
}

}  // namespace

// written beside the real file and renamed over it, so a crash mid save keeps the old settings
void Save() {
    std::filesystem::path tmp = File();
    tmp += ".tmp";
    std::ofstream f(tmp);
    f << Table() << "\n";
    f.close();
    if (f) MoveFileExW(tmp.c_str(), File().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void LogSettings() {
    std::ostringstream text;
    text << Table();
    std::istringstream lines(text.str());
    LOGR("Settings:");
    for (std::string line; std::getline(lines, line);)
        if (!line.empty()) LOGR("  %s", line.c_str());
}

Mode Desktop() {
    HMONITOR mon = MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (GetMonitorInfoW(mon, &mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_REGISTRY_SETTINGS, &dm))
        return {dm.dmPelsWidth, dm.dmPelsHeight};
    return {uint32_t(GetSystemMetrics(SM_CXSCREEN)), uint32_t(GetSystemMetrics(SM_CYSCREEN))};
}

Mode Output() {
    const Settings& s = Get();
    if (s.width && s.height) return {s.width, s.height};
    return Desktop();
}

// Output for every frame: the desktop mode lookup reads the registry, so it runs again only when the resolution
// setting or the window's monitor changes
Mode CachedOutput() {
    struct Key {
        uint32_t width;
        uint32_t height;
        HMONITOR monitor;
        bool operator==(const Key&) const = default;
    };
    static std::mutex lock;
    static Key key{};
    static Mode mode{};
    const Settings& s = Get();
    Key now{s.width, s.height, MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY)};
    std::lock_guard<std::mutex> guard(lock);
    if (!(now == key) || !mode.height) {
        key = now;
        mode = Output();
    }
    return mode;
}

// asked per frame and per HUD quad: CachedOutput costs a monitor lookup, the registry only on a change
bool Widescreen() {
    return Get().aspect_ratio != 0;  // 0 = 4:3, 1 = 16:9, 2 = Fullscreen
}

float RenderScale(uint32_t guest_height) {
    float h = CachedOutput().height * (Get().render_percent / 100.0f);
    return guest_height ? std::max(h / guest_height, 0.1f) : 1.0f;
}

namespace {
std::mutex g_gpu_name_lock;
std::string g_gpu_name;
std::atomic<uint32_t> g_bb_w{1280};
std::atomic<uint32_t> g_bb_h{720};
std::atomic<int> g_force43_frames{0};
}  // namespace

bool UiSpanish() {
    uint32_t pref = Get().ui_language;
    if (pref == 1) return false;
    if (pref == 2) return true;
    static const bool s_os_es = ((GetUserDefaultUILanguage() & 0x3FFu) == LANG_SPANISH);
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
    uint32_t ar = Get().aspect_ratio;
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

}  // namespace app
