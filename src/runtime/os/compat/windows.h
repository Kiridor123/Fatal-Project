#pragma once
// Minimal Win32 type stubs so shared XboxXBERecomp headers compile cleanly on Android ARM64.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <android/log.h>

using BOOL = int;
using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using LONG = long;
using ULONG = unsigned long;
using UINT = uint32_t;
using UINT32 = uint32_t;
using HRESULT = int32_t;
using HANDLE = void*;
using HWND = void*;
using HMONITOR = void*;
using HMODULE = void*;

inline FILE* _wfopen(const char* path, const wchar_t* wmode) {
    char mode[8] = {};
    for (int i = 0; i < 7 && wmode[i]; i++) mode[i] = char(wmode[i]);
    return std::fopen(path, mode);
}

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef S_OK
#define S_OK 0
#endif
#ifndef E_FAIL
#define E_FAIL ((HRESULT)0x80004005)
#endif
#ifndef SUCCEEDED
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#endif
#ifndef FAILED
#define FAILED(hr) (((HRESULT)(hr)) < 0)
#endif
#ifndef MB_ICONERROR
#define MB_ICONERROR 0x10
#define MB_TOPMOST 0x40000
#endif

struct RECT {
    LONG left;
    LONG top;
    LONG right;
    LONG bottom;
};

struct POINT {
    LONG x;
    LONG y;
};

struct SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
};

inline void GetLocalTime(SYSTEMTIME* st) {
    if (!st) return;
    std::memset(st, 0, sizeof(*st));
    std::time_t t = std::time(nullptr);
    struct tm lt{};
    localtime_r(&t, &lt);
    st->wYear = WORD(lt.tm_year + 1900);
    st->wMonth = WORD(lt.tm_mon + 1);
    st->wDay = WORD(lt.tm_mday);
    st->wHour = WORD(lt.tm_hour);
    st->wMinute = WORD(lt.tm_min);
    st->wSecond = WORD(lt.tm_sec);
}

inline int MessageBoxW(HWND, const wchar_t*, const wchar_t*, UINT) {
    __android_log_print(ANDROID_LOG_ERROR, "FatalProject", "Fatal runtime alert (MessageBoxW suppressed on Android)");
    return 0;
}

inline void __debugbreak() {}
