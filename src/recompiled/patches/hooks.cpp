// Game-specific hooks & patches for Fatal Project (Xbox PAL/EU, TitleID 0x4D530059, XDK 4928)
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "english_subtitles.h"
#include "xdk/hle.h"

namespace fs = std::filesystem;

X86_EXTERN_FUNC(__imp__sub_000A53E0);
X86_EXTERN_FUNC(__imp__sub_00052760);
X86_EXTERN_FUNC(__imp__sub_000527BD);
X86_EXTERN_FUNC(__imp__sub_0005289D);
X86_EXTERN_FUNC(__imp__sub_00092EA0);
X86_EXTERN_FUNC(__imp__sub_00092F40);
X86_EXTERN_FUNC(__imp__sub_000D92C0);
X86_EXTERN_FUNC(__imp__sub_000D9330);

namespace {

std::string UpperStr(std::string s) {
    for (char& c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}

// Case-insensitive lookup inside mods/ for a relative Xbox path like "Media\\msg\\ig_msg_e.obj"
bool FindModFile(const fs::path& mods_root, const std::string& rel_xbox, fs::path& out_path) {
    std::string rel = rel_xbox;
    std::replace(rel.begin(), rel.end(), '/', '\\');
    // Strip leading "d:\" or "D:\"
    if (rel.size() >= 2 && rel[1] == ':') rel = rel.substr(2);
    while (!rel.empty() && rel.front() == '\\') rel.erase(rel.begin());
    if (rel.empty()) return false;

    fs::path cur = mods_root;
    size_t pos = 0;
    std::error_code ec;
    while (pos < rel.size()) {
        size_t sep = rel.find('\\', pos);
        if (sep == std::string::npos) sep = rel.size();
        std::string part = rel.substr(pos, sep - pos);
        pos = sep + 1;
        if (part.empty() || part == ".") continue;
        if (part == "..") return false;
        fs::path direct = cur / part;
        if (fs::exists(direct, ec)) {
            cur = direct;
            continue;
        }
        bool matched = false;
        std::string want = UpperStr(part);
        for (auto it = fs::directory_iterator(cur, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (UpperStr(it->path().filename().string()) == want) {
                cur = it->path();
                matched = true;
                break;
            }
        }
        if (!matched) return false;
    }
    if (fs::is_regular_file(cur, ec)) {
        out_path = cur;
        return true;
    }
    return false;
}

}  // namespace

namespace app {

// Runs right after default.xbe sections are loaded into guest RAM, BEFORE entry runs (PC & Android).
void ApplyGameImagePatches() {
    // 1. Optional built-in Japanese Miku 3D model swap (m000_mikuj.xpr / m000_mikuj.mpx already exist inside PAL ISO!)
    // Guest file table (0x15ABB0, 12 bytes/entry: {uint32 dir_id, uint32 name_ptr, uint32 size}):
    //   idx 1214 (0x15E498): m000_miku.xpr  -> name_ptr=0x1669A4, size=0x5C000
    //   idx 1215 (0x15E4A4): m000_miku.mpx  -> name_ptr=0x166994, size=0x5CCE0
    //   idx 1226 (0x15E528): m000_mikuj.xpr -> name_ptr=0x1668E4, size=0x66800
    //   idx 1227 (0x15E534): m000_mikuj.mpx -> name_ptr=0x1668D4, size=0x60650
    if (Get().miku_jp_model) {
        if (kernel::R32(0x15E49Cu) == 0x1669A4u && kernel::R32(0x15E4A8u) == 0x166994u &&
            kernel::R32(0x15E52Cu) == 0x1668E4u && kernel::R32(0x15E538u) == 0x1668D4u) {
            kernel::W32(0x15E49Cu, kernel::R32(0x15E52Cu));
            kernel::W32(0x15E4A0u, kernel::R32(0x15E530u));
            kernel::W32(0x15E4A8u, kernel::R32(0x15E538u));
            kernel::W32(0x15E4ACu, kernel::R32(0x15E53Cu));
            LOGR("patches: enabled built-in Japanese Miku 3D model (m000_mikuj.mpx / m000_mikuj.xpr)");
        }
    }

    // 2. Built-in English subtitles (karas84/ProjectZeroUndub MIT):
    // Builds config/ig_msg_e_subs.obj from the player's own PAL Media\msg\ig_msg_e.obj and
    // registers it as a runtime override (unless the user already placed a custom ig_msg_e.obj in mods/).
    fs::path mods_dir = ExeDir() / "mods";
    std::error_code ec;
    bool has_mods = fs::is_directory(mods_dir, ec) && !fs::is_empty(mods_dir, ec);

    bool use_builtin_en_subs = false;
    uint32_t en_subs_size = 0;
    if (Get().english_subtitles) {
        fs::path user_msg_mod;
        if (!has_mods || !FindModFile(mods_dir, "Media\\msg\\ig_msg_e.obj", user_msg_mod)) {
            fs::path subs_path;
            if (patches::EnsureEnglishSubtitlesFile(subs_path, en_subs_size)) {
                kernel::SetGeneratedOverride("Media\\msg\\ig_msg_e.obj", subs_path.string());
                use_builtin_en_subs = true;
            }
        }
    }

    // 3. Sync guest file table sizes for built-in patches and any loose file overrides in mods/.
    // Without updating the hardcoded table size (0x15ABB0[i].size), patched/modded files larger than
    // the original ISO file (e.g. patched ig_msg_e.obj, custom models, or undub audio) would be truncated!
    if (!has_mods && !use_builtin_en_subs) return;

    constexpr uint32_t kTableVa = 0x15ABB0u;
    constexpr uint32_t kDirTableVa = 0x1709C0u;
    constexpr uint32_t kEntryCount = 0x922u;
    constexpr uint32_t kDirCount = 0x21u;

    uint32_t patched = 0;
    for (uint32_t i = 0; i < kEntryCount; i++) {
        uint32_t entry_va = kTableVa + i * 12u;
        uint8_t dir_id = kernel::G<uint8_t>(entry_va);
        if (dir_id >= kDirCount) continue;
        uint32_t dir_ptr = kernel::R32(kDirTableVa + uint32_t(dir_id) * 4u);
        uint32_t name_ptr = kernel::R32(entry_va + 4u);
        if (!dir_ptr || !name_ptr) continue;

        std::string dir_s = kernel::ReadCString(dir_ptr, 128);
        std::string name_s = kernel::ReadCString(name_ptr, 128);
        if (name_s.empty()) continue;

        std::string full_rel = dir_s + name_s;
        fs::path mod_path;
        if (has_mods && FindModFile(mods_dir, full_rel, mod_path)) {
            uint64_t new_sz = fs::file_size(mod_path, ec);
            if (!ec && new_sz > 0 && new_sz <= 0x7FFFFFFFu) {
                uint32_t old_sz = kernel::R32(entry_va + 8u);
                kernel::W32(entry_va + 8u, uint32_t(new_sz));
                LOGR("mods: %s (size %u -> %u bytes)", full_rel.c_str(), old_sz, uint32_t(new_sz));
                patched++;
            }
        } else if (use_builtin_en_subs) {
            std::string up = UpperStr(full_rel);
            std::replace(up.begin(), up.end(), '/', '\\');
            if (up == "D:\\MEDIA\\MSG\\IG_MSG_E.OBJ" || up == "MEDIA\\MSG\\IG_MSG_E.OBJ" ||
                up == "\\MEDIA\\MSG\\IG_MSG_E.OBJ") {
                uint32_t old_sz = kernel::R32(entry_va + 8u);
                kernel::W32(entry_va + 8u, en_subs_size);
                LOGR("subtitles: synced %s guest file size (%u -> %u bytes)", full_rel.c_str(), old_sz, en_subs_size);
            }
        }
    }
    if (patched > 0) {
        LOGR("mods: synced %u modded file table entries from %s", patched, mods_dir.string().c_str());
    }
}

}  // namespace app

// IDirectSoundBuffer_SetRolloffFactor (0x105A79): XDK 4928 buffer 3D rolloff setter.
// The host software mixer uses the default rolloff factor of 1.0 (matching CDirectSoundStream_SetRolloffFactor),
// so stubbing this avoids dereferencing uninitialized CMcpxBuffer fields on HLE buffer handles.
X86_FUNC(sub_00105A79) {
    kernel::Return(ctx, 0, 3);  // S_OK, stdcall(this, flRolloffFactor, dwApply)
}

// IDirectSound_AddRef (0x104293): called by WMV movie player init (0x09C897) on Game Start.
// Our HLE IDirectSound object has no guest COM vtable, so stub AddRef directly.
X86_FUNC(sub_00104293) {
    kernel::Return(ctx, 2, 1);  // refcount, stdcall(this)
}

// Master 3D camera projection & ViewProj setup (0x000A53E0, cdecl(Camera* cam)).
// Computes D3DXMatrixPerspectiveFovLH(fov, cam->w / cam->h, znear, zfar), sets D3DTS_PROJECTION,
// and writes the global ViewProj matrix at 0x28F838 used by ALL 3D shaders AND BOTH CPU AABB
// frustum cullers (sub_000A4CB0 for room/door geometry, sub_000A5650 for models/props).
// Setting cam->w = cam->h * target_aspect natively gives true Hor+ widescreen/ultrawide with
// matching CPU frustum culling so doors/objects at screen edges never disappear!
X86_FUNC(sub_000A53E0) {
    uint32_t cam = kernel::R32(ctx.esp + 4u);
    bool override_w = false;
    float orig_w = 0.0f;
    if (cam && app::Get().aspect_ratio != 0) {
        float w = kernel::G<float>(cam + 0x30u);
        float h = kernel::G<float>(cam + 0x34u);
        if (h > 1.0f && w >= 600.0f && h >= 400.0f) {
            float src_ar = w / h;
            if (src_ar > 1.20f && src_ar < 1.45f) {
                float target = app::CurrentTargetAspect();
                orig_w = w;
                kernel::G<float>(cam + 0x30u) = h * target;
                override_w = true;
                LOG_FIRST(1, "hooks: native Hor+ 3D projection & CPU culling active (%.0fx%.0f -> aspect %.3f)", w, h,
                          target);
            }
        }
    }
    __imp__sub_000A53E0(ctx, base);
    if (override_w) {
        kernel::G<float>(cam + 0x30u) = orig_w;
    }
}

namespace {

// Temporarily masks PAL language 0 (English) as 1 inside subtitle-only routines so the engine
// does not skip displaying subtitles from ig_msg_e.obj table 53 (and Kagome doll spoken lines).
// Mirrors the 4 branch patches in karas84/ProjectZeroUndub without altering menus/items/voices.
struct ScopedEnglishSubLang {
    bool active = false;
    ScopedEnglishSubLang() {
        if (app::Get().english_subtitles && kernel::G<uint8_t>(0x1E1C3Cu) == 0u) {
            kernel::G<uint8_t>(0x1E1C3Cu) = 1u;
            active = true;
            LOG_FIRST(1, "subtitles: English subtitles active (bypassing lang==0 subtitle skip)");
        }
    }
    ~ScopedEnglishSubLang() {
        if (active) kernel::G<uint8_t>(0x1E1C3Cu) = 0u;
    }
};

}  // namespace

// Universal subtitle renderer (FMVs + in-game cutscenes + voice events, table 0x35 = 53).
X86_FUNC(sub_000D9330) {
    ScopedEnglishSubLang guard;
    __imp__sub_000D9330(ctx, base);
}

// Subtitle render-queue flush after FMV subtitles.
X86_FUNC(sub_000D92C0) {
    ScopedEnglishSubLang guard;
    __imp__sub_000D92C0(ctx, base);
}

// Movie subtitle dispatcher (called by sub_0009FF40).
X86_FUNC(sub_00092EA0) {
    ScopedEnglishSubLang guard;
    __imp__sub_00092EA0(ctx, base);
}

// Primary XMV FMV playback loop (checks lang==0 at 0x000931B8 before calling sub_000D9330/000D92C0).
X86_FUNC(sub_00092F40) {
    ScopedEnglishSubLang guard;
    __imp__sub_00092F40(ctx, base);
}

// Kagome doll spoken lines (ig_msg_e.obj table 7 entries 0x15 & 0x16, skipped when lang==0).
X86_FUNC(sub_00052760) {
    ScopedEnglishSubLang guard;
    __imp__sub_00052760(ctx, base);
}
X86_FUNC(sub_000527BD) {
    ScopedEnglishSubLang guard;
    __imp__sub_000527BD(ctx, base);
}
X86_FUNC(sub_0005289D) {
    ScopedEnglishSubLang guard;
    __imp__sub_0005289D(ctx, base);
}
