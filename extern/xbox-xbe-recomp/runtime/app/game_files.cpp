// Game ROM discovery & first-run ROM selector for PC Windows.
// Searches beside the executable first; if no ROM is present, shows a lightweight Win32 dialog
// that lets the user pick a .iso/.xiso (or default.xbe) and moves it automatically beside the .exe.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/crypto.h"
#include "kernel/disc.h"

extern const char kImageSha1[];

namespace app {

namespace {

namespace fs = std::filesystem;

bool Runs(const std::string& sha) {
    if (sha == kImageSha1) return true;
    for (auto& [xbe, release] : kGame.releases)
        if (std::string_view(xbe) == IMAGE_XBE && sha == release) return true;
    return false;
}

bool ReadHostFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

std::wstring LowerExt(const fs::path& p) {
    std::wstring ext = p.extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
    return ext;
}

bool MoveCrossVolume(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (fs::equivalent(src, dst, ec)) return true;
    if (MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING)) return true;
    // Fallback for directories across volumes: copy recursively then remove source
    if (fs::is_directory(src, ec)) {
        fs::copy(src, dst, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) return false;
        fs::remove_all(src, ec);
        return true;
    }
    return false;
}

struct RomPickerState {
    bool done = false;
    bool picked = false;
    fs::path chosen;
    HWND status = nullptr;
    HFONT font = nullptr;
};

constexpr int kBtnBrowse = 101;
constexpr int kBtnCancel = 102;

LRESULT CALLBACK RomPickerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<RomPickerState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = static_cast<RomPickerState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            auto make = [&](const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, int id) {
                HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, h, hwnd,
                                         reinterpret_cast<HMENU>(intptr_t(id)), cs->hInstance, nullptr);
                SendMessageW(c, WM_SETFONT, WPARAM(st->font), TRUE);
                return c;
            };
            make(L"STATIC",
                 L"Fatal Project — Seleccionar ROM de Xbox\r\n\r\n"
                 L"No se encontro ninguna ROM (.iso / .xiso / default.xbe) junto a FatalProject.exe.\r\n"
                 L"Selecciona la ubicacion de tu ROM; se movera automaticamente junto al ejecutable.\r\n\r\n"
                 L"Carpetas junto al .exe: config/ (ajustes y logs), saves/ (partidas), textures/ (HD).",
                 SS_LEFT, 22, 18, 456, 118, 0);
            st->status = make(L"STATIC", L"Esperando seleccion...", SS_LEFT, 22, 142, 456, 24, 0);
            make(L"BUTTON", L"Seleccionar ROM...", BS_DEFPUSHBUTTON, 22, 178, 220, 36, kBtnBrowse);
            make(L"BUTTON", L"Salir", BS_PUSHBUTTON, 358, 178, 120, 36, kBtnCancel);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == kBtnBrowse && st) {
                wchar_t file[MAX_PATH * 4] = {};
                OPENFILENAMEW ofn{};
                ofn.lStructSize = sizeof(ofn);
                ofn.hwndOwner = hwnd;
                ofn.lpstrFilter = L"ROM de Xbox (*.iso;*.xiso;default.xbe)\0*.iso;*.xiso;default.xbe\0Todos los archivos (*.*)\0*.*\0";
                ofn.lpstrFile = file;
                ofn.nMaxFile = DWORD(std::size(file));
                ofn.lpstrTitle = L"Selecciona la ROM de Fatal Project (Xbox)";
                ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
                if (GetOpenFileNameW(&ofn)) {
                    SetWindowTextW(st->status, L"Moviendo ROM junto a FatalProject.exe, espera un momento...");
                    UpdateWindow(hwnd);
                    st->chosen = fs::path(file);
                    st->picked = true;
                    st->done = true;
                    DestroyWindow(hwnd);
                }
                return 0;
            }
            if (LOWORD(wp) == kBtnCancel && st) {
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            if (st) st->done = true;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (st && st->font) DeleteObject(st->font);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool PromptAndMoveRomToExeDir() {
    HINSTANCE hinst = GetModuleHandleW(nullptr);
    const wchar_t* cls = L"FatalProjectRomPicker";
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = RomPickerProc;
    wc.hInstance = hinst;
    wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    RomPickerState st;
    int ww = 516, wh = 264;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, cls, L"Fatal Project — Ubicacion de la ROM",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, sx, sy, ww, wh, nullptr, nullptr, hinst, &st);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnregisterClassW(cls, hinst);
    if (!st.picked || st.chosen.empty()) return false;

    fs::path exe_dir = ExeDir();
    std::wstring ext = LowerExt(st.chosen);
    if (ext == L".iso" || ext == L".xiso") {
        fs::path dst = exe_dir / st.chosen.filename();
        if (!MoveCrossVolume(st.chosen, dst)) {
            MessageBoxW(nullptr, L"No se pudo mover el archivo ROM junto al ejecutable.", kGame.short_title, MB_ICONERROR);
            return false;
        }
        LOGR("ROM movida junto al exe: %s", dst.string().c_str());
        return true;
    }
    if (ext == L".xbe") {
        // Move default.xbe and sibling data (e.g. Media/) into exe_dir
        fs::path src_dir = st.chosen.parent_path();
        std::error_code ec;
        if (!fs::equivalent(src_dir, exe_dir, ec)) {
            for (auto& entry : fs::directory_iterator(src_dir, ec)) {
                fs::path dst = exe_dir / entry.path().filename();
                if (!MoveCrossVolume(entry.path(), dst)) {
                    LOGW("rom move: could not move %s", entry.path().string().c_str());
                }
            }
        }
        return true;
    }
    MessageBoxW(nullptr, L"Archivo no reconocido. Selecciona un .iso, .xiso o default.xbe de Xbox.", kGame.short_title,
                MB_ICONERROR);
    return false;
}

bool TryScanDir(const fs::path& dir, GameFiles& game, GameFiles& other, std::unique_ptr<kernel::Disc>& other_disc,
                fs::path& other_name) {
    if (dir.empty()) return false;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;

    auto consider = [&](const fs::path& name, std::vector<uint8_t> xbe, std::unique_ptr<kernel::Disc> disc) {
        std::string sha = Sha1(xbe);
        bool match = Runs(sha);
        LOGR("Game: %s in %s, sha1 %s%s", IMAGE_XBE, name.string().c_str(), sha.c_str(),
             match ? "" : ", another release");
        if (match) {
            game = {dir, std::move(xbe)};
            kernel::MountDisc(std::move(disc));
            return true;
        }
        if (other_name.empty()) {
            other = {dir, std::move(xbe)};
            other_disc = std::move(disc);
            other_name = name;
        }
        return false;
    };

    std::vector<uint8_t> xbe;
    if (ReadHostFile(dir / IMAGE_XBE, xbe) && consider(dir / IMAGE_XBE, std::move(xbe), nullptr)) return true;

    std::vector<fs::path> isos;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::wstring ext = LowerExt(e.path());
        if (ext == L".iso" || ext == L".xiso") isos.push_back(e.path());
    }
    std::sort(isos.begin(), isos.end());
    for (const fs::path& iso : isos) {
        auto disc = std::make_unique<kernel::Disc>();
        std::string error;
        if (!disc->Open(iso, error)) {
            LOGW("game: %s: %s", iso.string().c_str(), error.c_str());
            continue;
        }
        if (!disc->Load(IMAGE_XBE, xbe)) {
            LOGW("game: %s has no %s", iso.string().c_str(), IMAGE_XBE);
            continue;
        }
        if (consider(iso, std::move(xbe), std::move(disc))) return true;
    }
    return false;
}

}  // namespace

std::string Sha1(const std::vector<uint8_t>& data) {
    alignas(8) uint8_t ctx[128];
    uint8_t digest[20];
    crypto::ShaInit(ctx);
    crypto::ShaUpdate(ctx, data.data(), data.size());
    crypto::ShaFinal(ctx, digest);
    std::string hex;
    for (uint8_t b : digest) {
        hex += "0123456789abcdef"[b >> 4];
        hex += "0123456789abcdef"[b & 15];
    }
    return hex;
}

bool FindGame(GameFiles& game) {
    for (int attempt = 0; attempt < 2; attempt++) {
        GameFiles other;
        std::unique_ptr<kernel::Disc> other_disc;
        fs::path other_name;

        // 1. Default: look directly beside FatalProject.exe (and ExeDir()/assets if present)
        if (TryScanDir(ExeDir(), game, other, other_disc, other_name)) return true;
        if (TryScanDir(ExeDir() / "assets", game, other, other_disc, other_name)) return true;

        if (!other_name.empty()) {
            std::wstring text = other_name.filename().wstring() +
                                L" parece ser otra version del juego y podria fallar.\n\nIniciar de todas formas?";
            if (MessageBoxW(nullptr, text.c_str(), kGame.short_title, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) ==
                IDYES) {
                game = std::move(other);
                kernel::MountDisc(std::move(other_disc));
                return true;
            }
            return false;
        }

        // 2. No ROM found beside .exe -> show lightweight ROM selector and move it beside .exe
        if (attempt == 0) {
            if (!PromptAndMoveRomToExeDir()) return false;
            continue;
        }
        MessageBoxW(nullptr, L"No se encontro una ROM valida de Fatal Project (Xbox) en el archivo seleccionado.",
                    kGame.short_title, MB_ICONERROR);
        return false;
    }
    return false;
}

}  // namespace app
