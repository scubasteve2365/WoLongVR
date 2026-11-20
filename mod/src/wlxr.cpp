// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// OpenXR side, see wlxr.h. Ported from Trine 5 VR's T5XR.cpp (Steve's, MIT): runtime and add-on logging, the -32 retry
// without add-ons, the XR thread. New here: the game side is D3D12, so the ring is shared NT-handle textures with
// two shared fences instead of keyed mutexes, and the world goes out as the eyes' projection layer.
#include "wlxr.h"
#include <windows.h>
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_2.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#define XR_NO_PROTOTYPES
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

namespace wxr {

static void NoLog(const char*, ...) {}
static void (*Log)(const char*, ...) = NoLog;
void SetLogger(void (*log)(const char*, ...)) { Log = log ? log : NoLog; }

static std::atomic<int> g_state{Off};
static std::atomic<int> g_layerInUse{-1};
static int g_picture = 0;
static char g_runtime[XR_MAX_RUNTIME_NAME_SIZE] = "", g_headset[XR_MAX_SYSTEM_NAME_SIZE] = "";
static std::atomic<int> g_recW{0}, g_recH{0};
static std::atomic<bool> g_quit{false}, g_wantRecenter{true};
static LARGE_INTEGER g_qpf;
static double Ms() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / g_qpf.QuadPart; }

void Configure(int picture) { g_picture = picture; }
int GetState() { return g_state; }
const char* RuntimeName() { return g_runtime; }
const char* HeadsetName() { return g_headset; }
int RecommendedWidth() { return g_recW; }
int RecommendedHeight() { return g_recH; }
int LayerInUse() { return g_layerInUse; }
void Recenter() { g_wantRecenter = true; }

static std::mutex g_viewsMx;
static Views g_views;
bool GetViews(Views* out) { std::lock_guard<std::mutex> lk(g_viewsMx); *out = g_views; return out->valid; }

static std::mutex g_statMx;
static Stats g_stats{};
static double g_waitSum = 0, g_endSum = 0;
static uint32_t g_timed = 0;
void TakeStats(Stats* out) {
    std::lock_guard<std::mutex> lk(g_statMx);
    *out = g_stats;
    out->waitMsAvg = g_timed ? g_waitSum / g_timed : 0;
    out->endMsAvg = g_timed ? g_endSum / g_timed : 0;
    int w = g_stats.eyeW, h = g_stats.eyeH, f = g_stats.format;
    g_stats = Stats{};
    g_stats.eyeW = w; g_stats.eyeH = h; g_stats.format = f;
    g_waitSum = g_endSum = 0; g_timed = 0;
}

// ------------------------------------------------------------------------------------------------ OpenXR functions
static HMODULE g_loader;
static PFN_xrGetInstanceProcAddr g_gipa;
static XrInstance g_inst = XR_NULL_HANDLE;
static XrSystemId g_sys = 0;
static XrSession g_sess = XR_NULL_HANDLE;
static XrSpace g_space = XR_NULL_HANDLE;
static int64_t g_format = 0;
template <class T> static bool GetFn(const char* name, T& fn) {
    fn = nullptr;
    if (XR_FAILED(g_gipa(g_inst, name, (PFN_xrVoidFunction*)&fn)) || !fn) { Log("XR missing function %s", name); return false; }
    return true;
}
static std::atomic<int> g_lastError{0};
#define XRCHECK(x) do { XrResult r_ = (x); if (XR_FAILED(r_)) { Log("XR %s failed: %d", #x, (int)r_); g_lastError = (int)r_; return false; } } while (0)
static PFN_xrPollEvent p_poll; static PFN_xrBeginSession p_beginSession; static PFN_xrEndSession p_endSession;
static PFN_xrWaitFrame p_waitFrame; static PFN_xrBeginFrame p_beginFrame; static PFN_xrEndFrame p_endFrame;
static PFN_xrLocateViews p_locate; static PFN_xrCreateReferenceSpace p_createSpace;
static PFN_xrCreateSwapchain p_createSwap; static PFN_xrEnumerateSwapchainImages p_enumImages;
static PFN_xrAcquireSwapchainImage p_acquire; static PFN_xrWaitSwapchainImage p_waitImage; static PFN_xrReleaseSwapchainImage p_release;

// ------------------------------------------------------------------------------------------------ D3D11 (XR side) and the ring
static ID3D11Device5* g_dev; static ID3D11DeviceContext4* g_ctx;
struct Swap { XrSwapchain handle = XR_NULL_HANDLE; std::vector<XrSwapchainImageD3D11KHR> images; int w = 0, h = 0; };
static Swap g_proj[2];

static const int kSlots = 4;
enum SlotState { Free = 0, Writing = 1, Ready = 2, Shown = 3 };
struct Slot {
    ID3D11Texture2D* xrTex[2] = {};
    HANDLE share[2] = {};
    ID3D12Resource* gameTex[2] = {};
    std::atomic<int> state{Free};
    uint64_t readyValue = 0;     // game fence value when both copies are done
    uint64_t releaseValue = 0;   // XR fence value when the XR side finished reading
    uint64_t seq = 0;
    Views views;
};
static Slot g_slots[kSlots];
static std::atomic<bool> g_ringReady{false}, g_ringWanted{false};
static int g_ringW = 0, g_ringH = 0, g_ringFmt = 0;
static ID3D11Fence* g_xrFence11 = nullptr; static HANDLE g_xrFenceShare = nullptr; static uint64_t g_xrFenceValue = 0;
static ID3D11Fence* g_gameFence11 = nullptr;  // opened from the game side's fence

static bool CreateDeviceForRuntime(const LUID& want) {
    IDXGIFactory1* f = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f))) return false;
    IDXGIAdapter1* chosen = nullptr; IDXGIAdapter1* a = nullptr;
    bool zero = want.HighPart == 0 && want.LowPart == 0;  // RigB's null driver reports zero
    for (UINT i = 0; f->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; i++) {
        DXGI_ADAPTER_DESC1 d; a->GetDesc1(&d);
        bool match = !zero && d.AdapterLuid.HighPart == want.HighPart && d.AdapterLuid.LowPart == want.LowPart;
        if (!chosen && (match || (zero && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)))) { chosen = a; Log("XR device on %ls (%s)", d.Description, match ? "runtime's adapter" : "first adapter, runtime gave no adapter"); continue; }
        a->Release();
    }
    f->Release();
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_1;
    ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr;
    HRESULT hr = D3D11CreateDevice(chosen, chosen ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    if (chosen) chosen->Release();
    if (FAILED(hr)) { Log("XR device creation failed %08lx", (unsigned long)hr); return false; }
    dev->QueryInterface(__uuidof(ID3D11Device5), (void**)&g_dev);
    ctx->QueryInterface(__uuidof(ID3D11DeviceContext4), (void**)&g_ctx);
    dev->Release(); ctx->Release();
    if (!g_dev || !g_ctx) { Log("XR device has no D3D11.4 fences"); return false; }
    if (FAILED(g_dev->CreateFence(0, D3D11_FENCE_FLAG_SHARED, __uuidof(ID3D11Fence), (void**)&g_xrFence11)) ||
        FAILED(g_xrFence11->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &g_xrFenceShare))) { Log("XR shared fence failed"); return false; }
    return true;
}

static bool MakeSwap(Swap& s, int w, int h, uint64_t usage) {
    XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    c.usageFlags = usage; c.format = g_format; c.sampleCount = 1; c.width = w; c.height = h;
    c.faceCount = c.arraySize = c.mipCount = 1;
    XRCHECK(p_createSwap(g_sess, &c, &s.handle));
    uint32_t ic = 0;
    XRCHECK(p_enumImages(s.handle, 0, &ic, nullptr));
    s.images.assign(ic, XrSwapchainImageD3D11KHR{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
    XRCHECK(p_enumImages(s.handle, ic, &ic, (XrSwapchainImageBaseHeader*)s.images.data()));
    s.w = w; s.h = h;
    return true;
}

// XR thread: the ring at the game image's size, plus the projection swapchains at the same size.
static bool CreateRing() {
    for (auto& s : g_slots) for (int e = 0; e < 2; e++) {
        D3D11_TEXTURE2D_DESC d{}; d.Width = g_ringW; d.Height = g_ringH; d.MipLevels = 1; d.ArraySize = 1;
        d.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        d.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &s.xrTex[e]))) { Log("XR slot texture failed"); return false; }
        IDXGIResource1* r = nullptr;
        s.xrTex[e]->QueryInterface(__uuidof(IDXGIResource1), (void**)&r);
        if (!r || FAILED(r->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &s.share[e]))) {
            if (r) r->Release();
            Log("XR slot share failed");
            return false;
        }
        r->Release();
    }
    for (int e = 0; e < 2; e++)
        if (!MakeSwap(g_proj[e], g_ringW, g_ringH, XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT)) return false;
    Log("XR ring of %d shared eye pairs %dx%d ready (game format %d), projection swapchains %dx%d", kSlots, g_ringW, g_ringH, g_ringFmt, g_ringW, g_ringH);
    g_ringReady = true;
    return true;
}

// ------------------------------------------------------------------------------------------------ start
static std::string ReadText(const char* path) {
    std::string t; FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") == 0 && f) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n); fclose(f); }
    return t;
}
static std::string JsonString(const std::string& text, const char* key) {
    std::string k = std::string("\"") + key + "\"";
    size_t at = text.find(k); if (at == std::string::npos) return "";
    at = text.find(':', at + k.size()); if (at == std::string::npos) return "";
    at = text.find('"', at); if (at == std::string::npos) return "";
    std::string out;
    for (size_t i = at + 1; i < text.size(); i++) { char c = text[i]; if (c == '\\' && i + 1 < text.size()) { out += text[++i]; continue; } if (c == '"') return out; out += c; }
    return "";
}
static std::vector<std::string> g_offSwitches; static std::string g_offNames;
static void ListLayers(HKEY root, const char* rootName) {
    HKEY key;
    if (RegOpenKeyExA(root, "SOFTWARE\\Khronos\\OpenXR\\1\\ApiLayers\\Implicit", 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) return;
    for (DWORD i = 0;; i++) {
        char manifest[1024]; DWORD nl = sizeof manifest, type = 0, data = 0, dl = sizeof data;
        LONG r = RegEnumValueA(key, i, manifest, &nl, nullptr, &type, (BYTE*)&data, &dl);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS) continue;
        if (type == REG_DWORD && data != 0) { Log("XR add-on %s (%s): switched off in Windows", manifest, rootName); continue; }
        std::string text = ReadText(manifest);
        std::string name = JsonString(text, "name"), lib = JsonString(text, "library_path"), off = JsonString(text, "disable_environment");
        Log("XR add-on %s (%s): %s, off switch %s", name.c_str(), rootName, lib.c_str(), off.empty() ? "none" : off.c_str());
        if (!off.empty()) { g_offSwitches.push_back(off); g_offNames += (g_offNames.empty() ? "" : ", ") + name; }
    }
    RegCloseKey(key);
}

static bool StartXr() {
    ListLayers(HKEY_LOCAL_MACHINE, "HKLM"); ListLayers(HKEY_CURRENT_USER, "HKCU");
    char rt[1024]; DWORD rs = sizeof rt;
    if (GetEnvironmentVariableA("XR_RUNTIME_JSON", rt, sizeof rt) > 0) Log("XR runtime manifest (XR_RUNTIME_JSON) %s", rt);
    else if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\OpenXR\\1", "ActiveRuntime", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, rt, &rs) == ERROR_SUCCESS) Log("XR runtime manifest %s", rt);
    else Log("XR no active OpenXR runtime set in Windows");

    char path[MAX_PATH]; HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&StartXr, &self);
    GetModuleFileNameA(self, path, MAX_PATH);
    *(strrchr(path, '\\') + 1) = 0; strcat_s(path, "openxr_loader.dll");
    g_loader = LoadLibraryA(path);
    if (!g_loader) { Log("XR could not load %s, error %lu", path, GetLastError()); return false; }
    g_gipa = (PFN_xrGetInstanceProcAddr)GetProcAddress(g_loader, "xrGetInstanceProcAddr");
    if (!g_gipa) return false;

    PFN_xrCreateInstance createInstance; if (!GetFn("xrCreateInstance", createInstance)) return false;
    const char* exts[] = {XR_KHR_D3D11_ENABLE_EXTENSION_NAME};
    XrInstanceCreateInfo ici{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(ici.applicationInfo.applicationName, "WoLongVR");
    ici.applicationInfo.applicationVersion = 1;
    strcpy_s(ici.applicationInfo.engineName, "Katana");
    ici.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    ici.enabledExtensionCount = 1; ici.enabledExtensionNames = exts;
    XrResult created = createInstance(&ici, &g_inst);
    if (created == XR_ERROR_FILE_ACCESS_ERROR && !g_offSwitches.empty()) {
        Log("XR could not load an add-on (-32). Trying again with these switched off for this game only: %s", g_offNames.c_str());
        for (auto& v : g_offSwitches) SetEnvironmentVariableA(v.c_str(), "1");
        created = createInstance(&ici, &g_inst);
        Log(XR_SUCCEEDED(created) ? "XR started with those add-ons switched off" : "XR still failing with those add-ons off: %d", (int)created);
    }
    XRCHECK(created);
    PFN_xrGetInstanceProperties props;
    if (GetFn("xrGetInstanceProperties", props)) {
        XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES};
        if (XR_SUCCEEDED(props(g_inst, &ip))) { strcpy_s(g_runtime, ip.runtimeName); Log("XR runtime %s %u.%u.%u", ip.runtimeName, XR_VERSION_MAJOR(ip.runtimeVersion), XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion)); }
    }
    PFN_xrGetSystem getSystem; if (!GetFn("xrGetSystem", getSystem)) return false;
    XrSystemGetInfo sgi{XR_TYPE_SYSTEM_GET_INFO}; sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XRCHECK(getSystem(g_inst, &sgi, &g_sys));
    PFN_xrGetSystemProperties sysProps;
    if (GetFn("xrGetSystemProperties", sysProps)) {
        XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES};
        if (XR_SUCCEEDED(sysProps(g_inst, g_sys, &sp))) { strcpy_s(g_headset, sp.systemName); Log("XR headset %s, vendor %u", sp.systemName, sp.vendorId); }
    }
    PFN_xrEnumerateViewConfigurationViews enumViews;
    if (GetFn("xrEnumerateViewConfigurationViews", enumViews)) {
        XrViewConfigurationView v[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        uint32_t vc = 0;
        if (XR_SUCCEEDED(enumViews(g_inst, g_sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &vc, v))) {
            g_recW = (int)v[0].recommendedImageRectWidth; g_recH = (int)v[0].recommendedImageRectHeight;
            Log("XR headset recommends %dx%d per eye (largest %ux%u)", (int)g_recW, (int)g_recH, v[0].maxImageRectWidth, v[0].maxImageRectHeight);
        }
    }
    PFN_xrGetD3D11GraphicsRequirementsKHR req11; if (!GetFn("xrGetD3D11GraphicsRequirementsKHR", req11)) return false;
    XrGraphicsRequirementsD3D11KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    XRCHECK(req11(g_inst, g_sys, &req));
    if (!CreateDeviceForRuntime(req.adapterLuid)) return false;
    PFN_xrCreateSession createSession; if (!GetFn("xrCreateSession", createSession)) return false;
    XrGraphicsBindingD3D11KHR bind{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR}; bind.device = g_dev;
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO}; sci.next = &bind; sci.systemId = g_sys;
    XRCHECK(createSession(g_inst, &sci, &g_sess));
    if (!GetFn("xrCreateReferenceSpace", p_createSpace)) return false;
    XrReferenceSpaceCreateInfo rsci{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    rsci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; rsci.poseInReferenceSpace.orientation.w = 1;
    XRCHECK(p_createSpace(g_sess, &rsci, &g_space));
    PFN_xrEnumerateSwapchainFormats enumFormats; if (!GetFn("xrEnumerateSwapchainFormats", enumFormats)) return false;
    uint32_t n = 0; XRCHECK(enumFormats(g_sess, 0, &n, nullptr));
    std::vector<int64_t> formats(n); XRCHECK(enumFormats(g_sess, n, &n, formats.data()));
    for (auto f : formats) if (f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) g_format = f;
    if (!g_format) for (auto f : formats) if (f == DXGI_FORMAT_R8G8B8A8_UNORM) g_format = f;
    if (!g_format) { Log("XR the runtime offers no RGBA8 swapchain format"); return false; }
    if (!GetFn("xrCreateSwapchain", p_createSwap) || !GetFn("xrEnumerateSwapchainImages", p_enumImages) ||
        !GetFn("xrPollEvent", p_poll) || !GetFn("xrBeginSession", p_beginSession) || !GetFn("xrEndSession", p_endSession) ||
        !GetFn("xrWaitFrame", p_waitFrame) || !GetFn("xrBeginFrame", p_beginFrame) || !GetFn("xrEndFrame", p_endFrame) ||
        !GetFn("xrLocateViews", p_locate) || !GetFn("xrAcquireSwapchainImage", p_acquire) ||
        !GetFn("xrWaitSwapchainImage", p_waitImage) || !GetFn("xrReleaseSwapchainImage", p_release)) return false;
    bool vd = strstr(g_runtime, "VirtualDesktop") || strstr(g_runtime, "Virtual Desktop");
    bool steady = g_picture == 1 || (g_picture == 0 && vd);
    g_layerInUse = steady ? 1 : 0;
    Log("XR PICTURE setting %s, runtime \"%s\", headset \"%s\", flat panels on %s; world on the projection layer; swapchain format %d",
        g_picture == 1 ? "Steady" : g_picture == 2 ? "Panel" : "Auto", g_runtime, g_headset, steady ? "Steady (projection)" : "Panel (quad)", (int)g_format);
    return true;
}

// ------------------------------------------------------------------------------------------------ maths
struct V3 { float x, y, z; };
static V3 Rotate(const float q[4], V3 v) {
    V3 t{2 * (q[1] * v.z - q[2] * v.y), 2 * (q[2] * v.x - q[0] * v.z), 2 * (q[0] * v.y - q[1] * v.x)};
    return {v.x + q[3] * t.x + (q[1] * t.z - q[2] * t.y), v.y + q[3] * t.y + (q[2] * t.x - q[0] * t.z), v.z + q[3] * t.z + (q[0] * t.y - q[1] * t.x)};
}
static void QMul(const float a[4], const float b[4], float o[4]) {
    o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}
static float g_viewPoint[3] = {0, 0, 0}, g_viewTurn[4] = {0, 0, 0, 1};
static uint32_t g_recenters = 0;
static void PlaceCentre(const XrView* v) {
    float p[3] = {(v[0].pose.position.x + v[1].pose.position.x) * 0.5f, (v[0].pose.position.y + v[1].pose.position.y) * 0.5f, (v[0].pose.position.z + v[1].pose.position.z) * 0.5f};
    const XrQuaternionf& q = v[0].pose.orientation;
    float qq[4] = {q.x, q.y, q.z, q.w};
    V3 fwd = Rotate(qq, {0, 0, -1});
    float yaw = atan2f(-fwd.x, -fwd.z);
    g_viewTurn[0] = 0; g_viewTurn[1] = sinf(yaw * 0.5f); g_viewTurn[2] = 0; g_viewTurn[3] = cosf(yaw * 0.5f);
    memcpy(g_viewPoint, p, sizeof p);
    g_recenters++;
    Log("RECENTER view (%.3f, %.3f, %.3f) facing %.1f deg", p[0], p[1], p[2], yaw * 57.2958f);
}

// ------------------------------------------------------------------------------------------------ game side
static ID3D12Device* g_gameDev;
static ID3D12Fence* g_gameFence12; static uint64_t g_gameFenceValue = 0;
static ID3D12Fence* g_xrFence12;
static ID3D12CommandAllocator* g_alloc[8]; static uint64_t g_allocDone[8]; static int g_allocAt = 0;
static ID3D12GraphicsCommandList* g_list;
static bool g_gameOpened = false;
static Slot* g_writing = nullptr;
static uint64_t g_seq = 0;

static bool OpenGameSide(ID3D12CommandQueue* q) {
    if (FAILED(q->GetDevice(__uuidof(ID3D12Device), (void**)&g_gameDev))) return false;
    if (FAILED(g_gameDev->CreateFence(0, D3D12_FENCE_FLAG_SHARED, __uuidof(ID3D12Fence), (void**)&g_gameFence12))) return false;
    HANDLE h = nullptr;
    if (FAILED(g_gameDev->CreateSharedHandle(g_gameFence12, nullptr, GENERIC_ALL, nullptr, &h))) return false;
    if (FAILED(g_dev->OpenSharedFence(h, __uuidof(ID3D11Fence), (void**)&g_gameFence11))) { CloseHandle(h); return false; }
    CloseHandle(h);
    if (FAILED(g_gameDev->OpenSharedHandle(g_xrFenceShare, __uuidof(ID3D12Fence), (void**)&g_xrFence12))) return false;
    for (auto& s : g_slots) for (int e = 0; e < 2; e++)
        if (FAILED(g_gameDev->OpenSharedHandle(s.share[e], __uuidof(ID3D12Resource), (void**)&s.gameTex[e]))) { Log("XR game side could not open a slot"); return false; }
    for (int i = 0; i < 8; i++)
        if (FAILED(g_gameDev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&g_alloc[i]))) return false;
    if (FAILED(g_gameDev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_alloc[0], nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&g_list))) return false;
    g_list->Close();
    Log("XR game side opened the shared ring and fences on the game's D3D12 device");
    return true;
}

void SubmitEye(ID3D12CommandQueue* queue, ID3D12Resource* image, int eye, const Views& used) {
    double t0 = Ms();
    { std::lock_guard<std::mutex> sl(g_statMx); g_stats.eyesIn++; }
    if (!image || !queue || g_state != Running) return;
    D3D12_RESOURCE_DESC d = image->GetDesc();
    if (!g_ringReady) {
        if (d.Format < DXGI_FORMAT_R8G8B8A8_TYPELESS || d.Format > DXGI_FORMAT_R8G8B8A8_SINT) {
            static bool told = false;
            if (!told) { told = true; Log("XR the game's image format %d is not 8-bit RGBA: no copy (a later build converts it)", (int)d.Format); }
            return;
        }
        if (!g_ringWanted) {
            g_ringW = (int)d.Width; g_ringH = (int)d.Height; g_ringFmt = (int)d.Format;
            std::lock_guard<std::mutex> sl(g_statMx); g_stats.eyeW = g_ringW; g_stats.eyeH = g_ringH; g_stats.format = g_ringFmt;
            g_ringWanted = true;
        }
        return;
    }
    if ((int)d.Width != g_ringW || (int)d.Height != g_ringH) return;  // size changed: a later build remakes the ring
    if (!g_gameOpened) { if (!OpenGameSide(queue)) { g_state = Failed; Log("XR VR DID NOT START: game side could not share images"); return; } g_gameOpened = true; }
    if (eye == 0 || !g_writing) {
        if (g_writing) { g_writing->state = Free; g_writing = nullptr; }  // a left eye without its right: drop it
        if (eye != 0) return;
        for (auto& s : g_slots) {
            int f = Free;
            if (s.state.compare_exchange_strong(f, Writing)) { g_writing = &s; break; }
        }
        if (!g_writing) { std::lock_guard<std::mutex> sl(g_statMx); g_stats.skippedNoRing++; return; }
        g_writing->views = used;
    }
    int a = g_allocAt;
    if (g_gameFence12->GetCompletedValue() < g_allocDone[a]) { std::lock_guard<std::mutex> sl(g_statMx); g_stats.skippedBusy++; return; }
    g_alloc[a]->Reset();
    g_list->Reset(g_alloc[a], nullptr);
    D3D12_RESOURCE_BARRIER b[2] = {};
    b[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b[0].Transition.pResource = image;
    b[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT; b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    b[1] = b[0]; b[1].Transition.pResource = g_writing->gameTex[eye];
    b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON; b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    g_list->ResourceBarrier(2, b);
    g_list->CopyResource(g_writing->gameTex[eye], image);
    std::swap(b[0].Transition.StateBefore, b[0].Transition.StateAfter);
    std::swap(b[1].Transition.StateBefore, b[1].Transition.StateAfter);
    g_list->ResourceBarrier(2, b);
    g_list->Close();
    queue->Wait(g_xrFence12, g_writing->releaseValue);  // GPU waits for the XR side to finish reading this slot
    ID3D12CommandList* lists[] = {g_list};
    queue->ExecuteCommandLists(1, lists);
    queue->Signal(g_gameFence12, ++g_gameFenceValue);
    g_allocDone[a] = g_gameFenceValue;
    g_allocAt = (a + 1) & 7;
    if (eye == 1) {
        g_writing->readyValue = g_gameFenceValue;
        g_writing->seq = ++g_seq;
        g_writing->state = Ready;
        g_writing = nullptr;
        std::lock_guard<std::mutex> sl(g_statMx); g_stats.pairs++;
    }
    double ms = Ms() - t0;
    std::lock_guard<std::mutex> sl(g_statMx); if (ms > g_stats.submitMsMax) g_stats.submitMsMax = ms;
}

// ------------------------------------------------------------------------------------------------ XR thread
static Slot* g_shown = nullptr;
static Slot* TakeNewest() {
    Slot* newest = nullptr;
    for (auto& s : g_slots) if (s.state == Ready && (!newest || s.seq > newest->seq)) newest = &s;
    if (!newest) return nullptr;
    for (auto& s : g_slots) if (&s != newest && s.state == Ready && s.seq < newest->seq) { s.releaseValue = g_xrFenceValue; s.state = Free; }
    g_ctx->Wait(g_gameFence11, newest->readyValue);  // GPU wait for the game's copies
    newest->state = Shown;
    if (g_shown) {
        g_ctx->Signal(g_xrFence11, ++g_xrFenceValue);
        g_shown->releaseValue = g_xrFenceValue;
        g_shown->state = Free;
    }
    g_shown = newest;
    return newest;
}

static bool CopyEye(int e, XrCompositionLayerProjectionView& out) {
    Swap& s = g_proj[e];
    uint32_t idx = 0;
    if (XR_FAILED(p_acquire(s.handle, nullptr, &idx))) return false;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 100000000;
    if (XR_FAILED(p_waitImage(s.handle, &wi))) { p_release(s.handle, nullptr); return false; }
    g_ctx->CopyResource(s.images[idx].texture, g_shown->xrTex[e]);
    p_release(s.handle, nullptr);
    const Views& v = g_shown->views;
    out = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
    out.pose.position = {v.pose[e][0], v.pose[e][1], v.pose[e][2]};
    out.pose.orientation = {v.pose[e][3], v.pose[e][4], v.pose[e][5], v.pose[e][6]};
    out.fov = {v.fov[e][0], v.fov[e][1], v.fov[e][2], v.fov[e][3]};
    out.subImage.swapchain = s.handle; out.subImage.imageRect.extent = {s.w, s.h};
    return true;
}

static void XrThread() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    if (!StartXr()) { g_state = Failed; Log("XR VR DID NOT START, error %d. The game runs flat.", (int)g_lastError); return; }
    bool running = false;
    XrSessionState sstate = XR_SESSION_STATE_UNKNOWN;
    double focusedAt = -1, startedAt = Ms();
    while (!g_quit) {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (p_poll(g_inst, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                sstate = ((XrEventDataSessionStateChanged&)ev).state;
                Log("XR session state %d", (int)sstate);
                if (sstate == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    XrResult r = p_beginSession(g_sess, &bi); running = XR_SUCCEEDED(r); if (running) g_state = Running;
                    Log("XR session begun: %d", (int)r);
                } else if (sstate == XR_SESSION_STATE_STOPPING) { p_endSession(g_sess); running = false; g_state = Stopped; }
                else if (sstate == XR_SESSION_STATE_EXITING || sstate == XR_SESSION_STATE_LOSS_PENDING) { running = false; g_state = Stopped; g_quit = true; }
                else if (sstate == XR_SESSION_STATE_FOCUSED && focusedAt < 0) { focusedAt = Ms(); }
            } else if (ev.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
                Log("XR the runtime recentred (reference space change)"); g_wantRecenter = true;
            } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) { g_quit = true; }
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (!running) { Sleep(10); continue; }
        if (g_ringWanted && !g_ringReady && !CreateRing()) { g_state = Failed; Log("XR VR DID NOT START: eye ring could not be made"); break; }
        double t0 = Ms();
        XrFrameState fs{XR_TYPE_FRAME_STATE};
        if (XR_FAILED(p_waitFrame(g_sess, nullptr, &fs))) { Sleep(1); continue; }
        double t1 = Ms();
        p_beginFrame(g_sess, nullptr);
        XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
        XrViewState vs{XR_TYPE_VIEW_STATE};
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO}; li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        li.displayTime = fs.predictedDisplayTime; li.space = g_space;
        uint32_t vc = 0;
        bool valid = XR_SUCCEEDED(p_locate(g_sess, &li, &vs, 2, &vc, views)) &&
                     (vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) && (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT);
        bool focused = sstate == XR_SESSION_STATE_FOCUSED;
        // Automatic recenter once focused for a moment (Virtual Desktop reports a stand-in pose before focus); 20 s fallback.
        if (valid && g_wantRecenter && ((focused && Ms() - focusedAt > 500) || Ms() - startedAt > 20000)) { g_wantRecenter = false; PlaceCentre(views); }
        {
            std::lock_guard<std::mutex> lk(g_viewsMx);
            Views& o = g_views;
            o.valid = valid && g_recenters; o.focused = focused; o.sessionState = (int)sstate; o.periodSec = fs.predictedDisplayPeriod / 1e9;
            o.displayTime = fs.predictedDisplayTime; o.recenters = g_recenters;
            float inv[4] = {-g_viewTurn[0], -g_viewTurn[1], -g_viewTurn[2], g_viewTurn[3]};
            for (int e = 0; e < 2; e++) {
                const XrPosef& p = views[e].pose;
                float pp[7] = {p.position.x, p.position.y, p.position.z, p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w};
                memcpy(o.pose[e], pp, sizeof pp);
                V3 l = Rotate(inv, {p.position.x - g_viewPoint[0], p.position.y - g_viewPoint[1], p.position.z - g_viewPoint[2]});
                o.local[e][0] = l.x; o.local[e][1] = l.y; o.local[e][2] = l.z;
                QMul(inv, pp + 3, o.rot[e]);
                o.fov[e][0] = views[e].fov.angleLeft; o.fov[e][1] = views[e].fov.angleRight; o.fov[e][2] = views[e].fov.angleUp; o.fov[e][3] = views[e].fov.angleDown;
            }
        }
        bool fresh = g_ringReady && TakeNewest() != nullptr;
        XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO};
        fe.displayTime = fs.predictedDisplayTime; fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        XrCompositionLayerProjection proj{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerProjectionView pv[2];
        const XrCompositionLayerBaseHeader* layers[2]; uint32_t nl = 0;
        if (fs.shouldRender && g_shown && CopyEye(0, pv[0]) && CopyEye(1, pv[1])) {
            proj.space = g_space; proj.viewCount = 2; proj.views = pv; layers[nl++] = (XrCompositionLayerBaseHeader*)&proj;
        }
        fe.layerCount = nl; fe.layers = layers;
        double t2 = Ms();
        p_endFrame(g_sess, &fe);
        double t3 = Ms();
        std::lock_guard<std::mutex> sl(g_statMx);
        g_stats.xrFrames++; if (!fresh) g_stats.xrNoNewImage++; if (nl) g_stats.layersSent++;
        double w = t1 - t0, en = t3 - t2;
        g_waitSum += w; g_endSum += en; g_timed++;
        if (w > g_stats.waitMsMax) g_stats.waitMsMax = w;
        if (en > g_stats.endMsMax) g_stats.endMsMax = en;
    }
    if (g_sess) p_endSession(g_sess);
    g_state = Stopped;
    Log("XR thread ended");
}

void Start() {
    QueryPerformanceFrequency(&g_qpf);
    int expected = Off;
    if (!g_state.compare_exchange_strong(expected, Starting)) return;
    std::thread(XrThread).detach();
}

}  // namespace wxr
