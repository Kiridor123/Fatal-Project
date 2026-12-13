// Android custom texture replacement loader (PNG/JPG via stb_image + pure C++ DDS loader)
#include "gpu/texturedumper.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_SIMD
#include "stb_image.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "android_platform.h"
#include "app/app.h"
#include "core/log.h"
#include "gpu/shaders.h"

namespace gpu::texturedumper {

namespace {

namespace fs = std::filesystem;

constexpr size_t kKeyDigits = 16;
constexpr uint32_t kMaxSide = 8192;
constexpr size_t kPaletteBytes = 256 * 4;

struct Latched {
    bool replacing = false;
    bool dumping = false;
    uint32_t format = 0;
    bool operator==(const Latched&) const = default;
};

struct Pack {
    Latched set;
    uint32_t generation = 1;
    fs::path pack_dir;
    std::unordered_map<uint64_t, fs::path> files;
    std::once_flag worker;
    std::mutex lock;
    uint32_t revision = 0;
    std::condition_variable wake;
    std::deque<std::function<void()>> jobs;
    std::unordered_set<uint64_t> asked;
    std::unordered_map<uint64_t, std::optional<Image>> loaded;
    bool listed = false;
    std::atomic<bool> force_reload{false};
};

Pack g;

void Work() {
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock l(g.lock);
            g.wake.wait(l, [] { return !g.jobs.empty(); });
            job = std::move(g.jobs.front());
            g.jobs.pop_front();
        }
        job();
    }
}

void Post(std::function<void()> job) {
    std::call_once(g.worker, [] { std::thread(Work).detach(); });
    {
        std::lock_guard l(g.lock);
        g.jobs.push_back(std::move(job));
    }
    g.wake.notify_one();
}

DXGI_FORMAT UploadFormat(Host h) {
    switch (h) {
        case Host::BGRA8: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case Host::BC1: return DXGI_FORMAT_BC1_UNORM;
        case Host::BC2: return DXGI_FORMAT_BC2_UNORM;
        case Host::BC3: return DXGI_FORMAT_BC3_UNORM;
        default: return DXGI_FORMAT_UNKNOWN;
    }
}

uint64_t KeyInName(const std::string& stem) {
    size_t start = 0;
    while (start < stem.size()) {
        size_t end = std::min(stem.find('_', start), stem.size());
        std::string part = stem.substr(start, end - start);
        if (part.size() == kKeyDigits &&
            part.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
            return std::strtoull(part.c_str(), nullptr, 16);
        }
        start = end + 1;
    }
    return 0;
}

bool HasExt(const fs::path& p, const char* ext) {
    std::string e = p.extension().string();
    for (char& c : e) c = char(std::tolower(uint8_t(c)));
    return e == ext;
}

void ListPack(const fs::path& dir) {
    g.files.clear();
    std::error_code ec;
    fs::create_directories(dir, ec);
    // Recursively scans Fatal-Project/textures/, textures/Media/, and every nested subfolder at any depth
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    fs::recursive_directory_iterator end;
    while (!ec && it != end) {
        std::error_code fec;
        if (it->is_regular_file(fec)) {
            const fs::path& p = it->path();
            if (HasExt(p, ".png") || HasExt(p, ".dds") || HasExt(p, ".jpg")) {
                uint64_t key = KeyInName(p.stem().string());
                if (key) g.files.emplace(key, p);
            }
        }
        it.increment(ec);
        if (ec) ec.clear();
    }
    LOGR("texture pack (Android): %zu replacement images (recursive incl. Media/) in %s", g.files.size(),
         dir.string().c_str());
}

std::optional<Image> LoadImageFile(const fs::path& path) {
    if (HasExt(path, ".png") || HasExt(path, ".jpg")) {
        int w = 0, h = 0, comp = 0;
        stbi_uc* pixels = stbi_load(path.c_str(), &w, &h, &comp, 4);
        if (!pixels || w <= 0 || h <= 0 || uint32_t(w) > kMaxSide || uint32_t(h) > kMaxSide) {
            if (pixels) stbi_image_free(pixels);
            return std::nullopt;
        }
        Image img;
        img.format = DXGI_FORMAT_R8G8B8A8_UNORM;
        img.width = uint32_t(w);
        img.height = uint32_t(h);
        Level lv;
        lv.pitch = img.width * 4;
        lv.px.assign(pixels, pixels + size_t(lv.pitch) * img.height);
        stbi_image_free(pixels);
        img.levels.push_back(std::move(lv));
        return img;
    }
    // Minimal DDS loader (BC1/BC2/BC3/RGBA8)
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 128 || std::memcmp(data.data(), "DDS ", 4) != 0) return std::nullopt;
    uint32_t h = 0, w = 0, pf_flags = 0, fourcc = 0;
    std::memcpy(&h, &data[12], 4);
    std::memcpy(&w, &data[16], 4);
    std::memcpy(&pf_flags, &data[80], 4);
    std::memcpy(&fourcc, &data[84], 4);
    if (!w || !h || w > kMaxSide || h > kMaxSide) return std::nullopt;
    DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN;
    size_t offset = 128;
    if (pf_flags & 4) {
        if (std::memcmp(&fourcc, "DXT1", 4) == 0) fmt = DXGI_FORMAT_BC1_UNORM;
        else if (std::memcmp(&fourcc, "DXT3", 4) == 0) fmt = DXGI_FORMAT_BC2_UNORM;
        else if (std::memcmp(&fourcc, "DXT5", 4) == 0) fmt = DXGI_FORMAT_BC3_UNORM;
        else if (std::memcmp(&fourcc, "DX10", 4) == 0 && data.size() >= 148) {
            uint32_t dxgi = 0;
            std::memcpy(&dxgi, &data[128], 4);
            fmt = DXGI_FORMAT(dxgi);
            offset = 148;
        }
    }
    if (fmt == DXGI_FORMAT_UNKNOWN) return std::nullopt;
    uint32_t bx = std::max(1u, (w + 3) / 4), by = std::max(1u, (h + 3) / 4);
    uint32_t pitch = (fmt == DXGI_FORMAT_BC1_UNORM) ? bx * 8 : bx * 16;
    size_t need = size_t(pitch) * by;
    if (offset + need > data.size()) return std::nullopt;
    Image img;
    img.format = fmt;
    img.width = w;
    img.height = h;
    Level lv;
    lv.pitch = pitch;
    lv.px.assign(data.begin() + offset, data.begin() + offset + need);
    img.levels.push_back(std::move(lv));
    return img;
}

void Load(uint64_t key, fs::path path, uint32_t revision) {
    std::optional<Image> img = LoadImageFile(path);
    std::lock_guard l(g.lock);
    if (revision != g.revision) return;
    g.loaded[key] = std::move(img);
}

}  // namespace

void RequestReload() { g.force_reload.store(true, std::memory_order_release); }
size_t LoadedCount() { return g.files.size(); }

bool Update() {
    const auto& s = app::Get();
    Latched next{s.custom_textures, false, 0};
    bool forced = g.force_reload.exchange(false, std::memory_order_acq_rel);
    bool changed = (next != g.set) || forced;
    if (changed) {
        g.set = next;
        // Direct Fatal-Project/textures/ folder (recursively scans Media/ and all subfolders)
        g.pack_dir = fs::path(pz_android::DataDir()) / "textures";
        {
            std::lock_guard l(g.lock);
            g.revision++;
            g.asked.clear();
            g.loaded.clear();
        }
        g.listed = false;
    }
    if (g.set.replacing && !g.listed) {
        g.listed = true;
        ListPack(g.pack_dir);
        g.generation++;
        return true;
    }
    if (changed) g.generation++;
    return changed;
}

uint32_t Generation() { return g.generation; }
bool Replacing() { return g.set.replacing && !g.files.empty(); }

uint64_t Key(const TextureDesc& d, const FormatInfo& fi, const uint8_t* guest, const uint32_t* palette) {
    if (!Replacing()) return 0;
    if (d.cube || d.depth > 1 || d.linear || UploadFormat(fi.host) == DXGI_FORMAT_UNKNOWN) return 0;
    uint32_t shape[] = {d.format, d.width, d.height};
    uint64_t key = Hash(guest, LevelSize(d, 0), Hash(shape, sizeof(shape)));
    if (palette) key = Hash(palette, kPaletteBytes, key);
    return key ? key : 1;
}

void Dump(uint64_t, const TextureDesc&, const uint8_t*, const uint32_t*) {}

Lookup Take(uint64_t key, Image& out) {
    auto file = g.files.find(key);
    if (!g.set.replacing || file == g.files.end()) return Lookup::None;
    uint32_t revision = 0;
    {
        std::lock_guard l(g.lock);
        auto it = g.loaded.find(key);
        if (it != g.loaded.end()) {
            if (!it->second) return Lookup::None;
            out = std::move(*it->second);
            g.loaded.erase(it);
            g.asked.erase(key);
            return Lookup::Ready;
        }
        if (!g.asked.insert(key).second) return Lookup::Loading;
        revision = g.revision;
    }
    Post([key, path = file->second, revision] { Load(key, path, revision); });
    return Lookup::Loading;
}

}  // namespace gpu::texturedumper
