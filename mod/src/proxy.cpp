// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// XINPUT1_4.dll proxy: every export forwards to the real DLL. If xinput1_4_chain.dll sits next to the game
// (another mod that also wanted this name), that one is loaded instead of the system copy.
#include <windows.h>
#include <cstdint>
#include <string>
#include "proxy.h"

static HMODULE g_real = nullptr;
static FARPROC g_fn[16] = {};
static wchar_t g_realPath[MAX_PATH] = {};

const wchar_t* ProxyRealPath() { return g_realPath; }

bool ProxyLoad(const std::wstring& gameDir) {
    std::wstring chain = gameDir + L"\\xinput1_4_chain.dll";
    if (GetFileAttributesW(chain.c_str()) != INVALID_FILE_ATTRIBUTES) {
        g_real = LoadLibraryW(chain.c_str());
        if (g_real) wcsncpy_s(g_realPath, chain.c_str(), _TRUNCATE);
    }
    if (!g_real) {
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        std::wstring p = std::wstring(sys) + L"\\xinput1_4.dll";
        g_real = LoadLibraryW(p.c_str());
        if (g_real) wcsncpy_s(g_realPath, p.c_str(), _TRUNCATE);
    }
    if (!g_real) return false;
    const int ords[] = {2, 3, 4, 5, 7, 8, 10, 100, 101, 102, 103, 104, 108, 109};
    for (int i = 0; i < 14; i++) g_fn[i] = GetProcAddress(g_real, MAKEINTRESOURCEA(ords[i]));
    return true;
}

using F4 = uintptr_t(WINAPI*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t);
static uintptr_t Call(int i, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d) {
    if (!g_fn[i]) return ERROR_DEVICE_NOT_CONNECTED;
    return reinterpret_cast<F4>(g_fn[i])(a, b, c, d);
}

extern "C" {
DWORD WINAPI XInputGetState(DWORD user, void* state) {
    DWORD r = (DWORD)Call(0, user, (uintptr_t)state, 0, 0);
    ProxyFilterState(user, state, r);
    return r;
}
DWORD WINAPI XInputSetState(DWORD user, void* vib) { return (DWORD)Call(1, user, (uintptr_t)vib, 0, 0); }
DWORD WINAPI XInputGetCapabilities(DWORD user, DWORD flags, void* caps) { return (DWORD)Call(2, user, flags, (uintptr_t)caps, 0); }
void WINAPI XInputEnable(BOOL on) { Call(3, on, 0, 0, 0); }
DWORD WINAPI XInputGetBatteryInformation(DWORD user, BYTE type, void* info) { return (DWORD)Call(4, user, type, (uintptr_t)info, 0); }
DWORD WINAPI XInputGetKeystroke(DWORD user, DWORD res, void* ks) { return (DWORD)Call(5, user, res, (uintptr_t)ks, 0); }
DWORD WINAPI XInputGetAudioDeviceIds(DWORD user, void* a, void* b, void* c, void* d) {
    // Five arguments: forward through the real pointer with the full list.
    using F5 = DWORD(WINAPI*)(DWORD, void*, void*, void*, void*);
    return g_fn[6] ? reinterpret_cast<F5>(g_fn[6])(user, a, b, c, d) : ERROR_DEVICE_NOT_CONNECTED;
}
DWORD WINAPI XInputGetStateEx(DWORD user, void* state) {
    DWORD r = (DWORD)Call(7, user, (uintptr_t)state, 0, 0);
    ProxyFilterState(user, state, r);
    return r;
}
DWORD WINAPI XInputWaitForGuideButton(DWORD a, DWORD b, void* c) { return (DWORD)Call(8, a, b, (uintptr_t)c, 0); }
DWORD WINAPI XInputCancelGuideButtonWait(DWORD a) { return (DWORD)Call(9, a, 0, 0, 0); }
DWORD WINAPI XInputPowerOffController(DWORD a) { return (DWORD)Call(10, a, 0, 0, 0); }
DWORD WINAPI XInputGetBaseBusInformation(DWORD a, void* b) { return (DWORD)Call(11, a, (uintptr_t)b, 0, 0); }
DWORD WINAPI XInputGetCapabilitiesEx(DWORD a, DWORD b, DWORD c, void* d) { return (DWORD)Call(12, a, b, c, (uintptr_t)d); }
uintptr_t WINAPI XInputOrdinal109(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d) { return Call(13, a, b, c, d); }
}
