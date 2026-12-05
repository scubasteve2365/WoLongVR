// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// OpenXR side, see wlxr.h. Ported from Trine 5 VR's T5XR.cpp (Steve's, MIT): runtime and add-on logging, the -32 retry
// without add-ons, the XR thread. New here: the game side is D3D12, so the ring is shared NT-handle textures with
// two shared fences instead of keyed mutexes, and the world goes out as the eyes' projection layer.
#include "wlxr.h"
#include "menudraw.h"
#include <d3dcompiler.h>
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
#include <wincodec.h>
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
static std::atomic<int> g_pictureWant{-1};
static int g_trueRate = 1;
void SetTrueRate(int on) { g_trueRate = on; }
void SetPicture(int picture) { g_pictureWant = picture; }  // mod menu, applied on the XR thread at the next frame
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
static int64_t g_format = 0, g_eyeFormat = 0;
static std::vector<int64_t> g_formats;
static bool g_bgra = false;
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
static Swap g_proj[2], g_menuSwap;
static ID3D11RenderTargetView* g_projRtv[2][8] = {};

static const int kSlots = 4;
enum SlotState { Free = 0, Writing = 1, Ready = 2, Shown = 3 };
struct Slot {
    ID3D11Texture2D* xrTex[4] = {};   // left eye, right eye, HUD over black, HUD over white
    HANDLE share[4] = {};
    ID3D12Resource* gameTex[4] = {};
    ID3D11ShaderResourceView* hudSrv = nullptr;              // HUD over black, read as sRGB (one-picture fallback)
    ID3D11ShaderResourceView* eyeSrv = nullptr;              // build 76: left eye read as sRGB (cutscene screen)
    ID3D11ShaderResourceView* hudRaw[2] = {};                // HUD over black and over white, raw bytes
    bool hasHud = false, hasHudW = false;
    std::atomic<int> state{Free};
    uint64_t readyValue = 0;     // game fence value when both copies are done
    uint64_t releaseValue = 0;   // XR fence value when the XR side finished reading
    uint64_t seq = 0;
    int rebuilt = -1;            // lab (ghost 74g): the eye that was rebuilt in this set, -1 none
    uint32_t drawNo = 0, lag = 0; int drawn = -1; float camYaw = 0; bool camOk = false;  // ghost 74g7: stamped by MarkDraw
    Views views;
};
static Slot g_slots[kSlots];
static Slot* g_shown = nullptr;  // XR thread: the set on show
static struct { uint32_t drawNo, lag; int drawn; float camYaw; bool camOk; } g_mark = {0, 0, -1, 0, false};  // game thread, next set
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

// Flat panels drawn into the eyes' projection images (Steady). From Trine 5 VR's stage pass (same author, MIT).
static ID3D11VertexShader* g_vs; static ID3D11PixelShader* g_ps; static ID3D11PixelShader* g_psHud; static ID3D11PixelShader* g_psHud2; static ID3D11PixelShader* g_psHud3; static ID3D11Buffer* g_cb;
static ID3D11SamplerState* g_linear; static ID3D11RasterizerState* g_noCull; static ID3D11BlendState* g_alphaBlend; static ID3D11BlendState* g_hudBlend;
static const char* kPanelShader = R"(
Texture2D src : register(t0);
Texture2D srcW : register(t1);
SamplerState linearClamp : register(s0);
cbuffer Panel : register(b0) { float4 corner[4]; };
void vs(uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0) {
    uv = float2(id & 1, id >> 1);
    pos = corner[id];
}
float4 ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    return src.Sample(linearClamp, uv);
}
// The game's UI drawn over a cleared target leaves alpha 0 everywhere (RigB, 2026-11-21): the picture is the UI already
// multiplied by its own coverage over black. Coverage is taken from the brightest channel, as premultiplied alpha.
float4 psHud(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    float3 c = src.Sample(linearClamp, uv).rgb;
    float a = saturate(max(c.r, max(c.g, c.b)) * 4.0);
    return float4(c, a);
}
// Build 4: the left eye's UI is drawn over black, the right eye's over white (the UI is the same in both). The game blends
// in stored (sRGB-encoded) values, so: over black B = a*c, over white W = a*c + (1 - a). Coverage a = 1 - (W - B), the
// colour c = B / a, turned to linear light and premultiplied for the panel blend. Both read as raw bytes.
float3 ToLinear(float3 x) { return x <= 0.04045 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4); }
float4 psHud2(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    float3 b = src.Sample(linearClamp, uv).rgb, w = srcW.Sample(linearClamp, uv).rgb;
    float a = saturate(1.0 - dot(w - b, float3(1, 1, 1)) / 3.0);
    if (a < 1.0 / 255.0) return float4(0, 0, 0, 0);
    float3 c = saturate(b / a);
    return float4(ToLinear(c) * a, a);
}
// Build 86 (Steve, Quest: black blocks beside the cutscene screen): on an eye picture narrower than 16:9 the game's UI puts
// solid black bars at both sides (RigB at Quest size: 98 px each side, 93 % of the height). Over the cutscene screen,
// solid black UI is left out so the scene shows; text and its soft shadow stay.
float4 psHud3(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    float4 o = psHud2(pos, uv);
    if (o.a > 0.97 && max(o.r, max(o.g, o.b)) < 0.004) return float4(0, 0, 0, 0);
    return o;
}
)";
static bool CreatePanelPass() {
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll");
    pD3DCompile compile = dc ? (pD3DCompile)GetProcAddress(dc, "D3DCompile") : nullptr;
    if (!compile) { Log("XR no shader compiler (d3dcompiler_47.dll): panels go on quad layers"); return false; }
    ID3DBlob *vsb = nullptr, *psb = nullptr, *err = nullptr;
    size_t n = strlen(kPanelShader);
    if (FAILED(compile(kPanelShader, n, "panel", nullptr, nullptr, "vs", "vs_5_0", 0, 0, &vsb, &err)) ||
        FAILED(compile(kPanelShader, n, "panel", nullptr, nullptr, "ps", "ps_5_0", 0, 0, &psb, &err))) {
        Log("XR panel shader error %s", err ? (const char*)err->GetBufferPointer() : "?"); return false;
    }
    g_dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &g_vs);
    g_dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &g_ps);
    { ID3DBlob* hb = nullptr; if (SUCCEEDED(compile(kPanelShader, n, "panel", nullptr, nullptr, "psHud", "ps_5_0", 0, 0, &hb, &err))) { g_dev->CreatePixelShader(hb->GetBufferPointer(), hb->GetBufferSize(), nullptr, &g_psHud); hb->Release(); } }
    { ID3DBlob* hb = nullptr; if (SUCCEEDED(compile(kPanelShader, n, "panel", nullptr, nullptr, "psHud3", "ps_5_0", 0, 0, &hb, &err))) { g_dev->CreatePixelShader(hb->GetBufferPointer(), hb->GetBufferSize(), nullptr, &g_psHud3); hb->Release(); } }
    { ID3DBlob* hb = nullptr; if (SUCCEEDED(compile(kPanelShader, n, "panel", nullptr, nullptr, "psHud2", "ps_5_0", 0, 0, &hb, &err))) { g_dev->CreatePixelShader(hb->GetBufferPointer(), hb->GetBufferSize(), nullptr, &g_psHud2); hb->Release(); }
      else Log("XR HUD shader 2 error %s", err ? (const char*)err->GetBufferPointer() : "?"); }
    vsb->Release(); psb->Release();
    D3D11_BUFFER_DESC cb{}; cb.ByteWidth = 64; cb.Usage = D3D11_USAGE_DEFAULT; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    g_dev->CreateBuffer(&cb, nullptr, &g_cb);
    D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX;
    g_dev->CreateSamplerState(&sd, &g_linear);
    D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    g_dev->CreateRasterizerState(&rd, &g_noCull);
    D3D11_BLEND_DESC bd{}; auto& rt = bd.RenderTarget[0];
    rt.BlendEnable = TRUE; rt.SrcBlend = D3D11_BLEND_ONE;  // ImGui leaves the panel premultiplied by alpha
    rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; rt.BlendOp = D3D11_BLEND_OP_ADD;
    rt.SrcBlendAlpha = D3D11_BLEND_ONE; rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; rt.BlendOpAlpha = D3D11_BLEND_OP_ADD; rt.RenderTargetWriteMask = 15;
    g_dev->CreateBlendState(&bd, &g_alphaBlend);
    rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;  // the game's UI image: straight alpha (assumed; checked on RigB)
    g_dev->CreateBlendState(&bd, &g_hudBlend);
    return g_vs && g_ps && g_cb && g_linear && g_noCull && g_alphaBlend;
}

static bool MakeSwap(Swap& s, int w, int h, uint64_t usage, int64_t format = 0) {
    XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    c.usageFlags = usage; c.format = format ? format : g_format; c.sampleCount = 1; c.width = w; c.height = h;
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
    for (auto& s : g_slots) for (int e = 0; e < 4; e++) {
        D3D11_TEXTURE2D_DESC d{}; d.Width = g_ringW; d.Height = g_ringH; d.MipLevels = 1; d.ArraySize = 1;
        d.Format = g_bgra ? DXGI_FORMAT_B8G8R8A8_TYPELESS : DXGI_FORMAT_R8G8B8A8_TYPELESS; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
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
        if (e == 2 || e == 0) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = g_bgra ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
            sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
            g_dev->CreateShaderResourceView(s.xrTex[e], &sv, e == 2 ? &s.hudSrv : &s.eyeSrv);
        }
        if (e >= 2) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = g_bgra ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
            sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
            g_dev->CreateShaderResourceView(s.xrTex[e], &sv, &s.hudRaw[e - 2]);
        }
    }
    // The eye swapchains take the game image's byte order, so the copy is a plain copy. The game's back buffer holds
    // sRGB-encoded values in a UNORM format: the sRGB swapchain format tells the runtime so.
    int64_t want = g_bgra ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, alt = g_bgra ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
    g_eyeFormat = 0;
    for (auto f : g_formats) if (f == want) g_eyeFormat = f;
    if (!g_eyeFormat) for (auto f : g_formats) if (f == alt) g_eyeFormat = f;
    if (!g_eyeFormat) { Log("XR the runtime offers no swapchain format in the game's byte order (%s)", g_bgra ? "BGRA" : "RGBA"); return false; }
    for (int e = 0; e < 2; e++)
        if (!MakeSwap(g_proj[e], g_ringW, g_ringH, XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT, g_eyeFormat)) return false;
    Log("XR eye swapchain format %d", (int)g_eyeFormat);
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
    g_formats = formats;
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
    if (steady && !CreatePanelPass()) steady = false;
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

// A room rectangle's corners in an eye's clip space (Ori VR's StageCorners, same author, MIT).
static void Corners(const float* rect, const float* size, const XrPosef& eye, const XrFovf& fov, float out[16]) {
    float inv[4] = {-eye.orientation.x, -eye.orientation.y, -eye.orientation.z, eye.orientation.w};
    float hw = size[0] * 0.5f, hh = size[1] * 0.5f;
    const V3 local[4] = {{-hw, hh, 0}, {hw, hh, 0}, {-hw, -hh, 0}, {hw, -hh, 0}};
    float l = tanf(fov.angleLeft), r = tanf(fov.angleRight), u = tanf(fov.angleUp), d = tanf(fov.angleDown);
    const float n = 0.05f, f = 100.0f;
    for (int i = 0; i < 4; i++) {
        V3 w = Rotate(rect + 3, local[i]);
        V3 v = Rotate(inv, {rect[0] + w.x - eye.position.x, rect[1] + w.y - eye.position.y, rect[2] + w.z - eye.position.z});
        out[i * 4 + 0] = (2 * v.x + (l + r) * v.z) / (r - l);
        out[i * 4 + 1] = (2 * v.y + (u + d) * v.z) / (u - d);
        out[i * 4 + 2] = (f / (f - n)) * -v.z - f * n / (f - n);
        out[i * 4 + 3] = -v.z;
    }
}
// HUD panel: Fixed in the room ahead of the recenter point, or Follows head (placed from the eye pose each frame).
static std::mutex g_hudMx;
static HudPlacement g_hud;
void SetHud(const HudPlacement& h) { std::lock_guard<std::mutex> lk(g_hudMx); g_hud = h; }
// Fixed HUD tilted by the game camera's pitch when the view is decoupled from it, so the panel centre (the bow
// reticle) stays on the camera's aim line (Steve 2026-11-26: arrows did not follow the reticle).
static std::atomic<float> g_hudPitch{0.f};
void SetHudPitch(float radians) { g_hudPitch = radians; }
// Build 76: in-engine cutscenes on a screen (General > Cutscenes, Screen): the left eye is drawn with the game's own
// camera and lens, and shown on the HUD panel's place in a black void, like the Theater videos. 30 fps then judders
// only inside the screen, and the cutscene cameras' stereo (cross-eyed shots, Steve build 75) no longer matters.
static std::atomic<bool> g_cinema{false};
static std::atomic<bool> g_rateHold{false};
void SetRateHold(bool on) { if (on != g_rateHold.load()) { g_rateHold = on; Log("CUTSCENE video inside a scene: game kept at the scene rate %s", on ? "on" : "off"); } }
void SetCinema(bool on) { if (on != g_cinema.load()) { g_cinema = on; Log("CUTSCENE screen %s", on ? "on: the scene on a screen in a black void" : "off"); } }
static bool g_void = false;
bool VoidNow() { return g_void; }
static bool PanelsStill() { return g_cinema.load() || g_void; }  // void or cutscene screen: the panel does not tilt with the game camera
// The game lays its UI out at 16:9 and stretches it over the eye target (compass 1.58 times taller than wide in the HUD
// picture, RigB 2026-11-26), so the panel is shown at 16:9. Lyall's WoLongFix (its "Fix HUD") already lays the HUD out
// unstretched in a 16:9 band of the target: with it loaded the panel keeps the target's own shape (RigB 2026-11-26).
static float HudAspect() {
    static int fix = -1;
    if (fix < 0) { fix = GetModuleHandleW(L"WoLongFix.asi") ? 1 : 0; Log("XR HUD panel shape: %s", fix ? "WoLongFix found, the eye picture's own shape" : "16:9"); }
    return fix ? g_ringW / (float)g_ringH : 16.f / 9.f;
}
static void HudRect(const float* headPose /*xyz, xyzw*/, float aspect, float out[7], float size[2]) {
    HudPlacement h; { std::lock_guard<std::mutex> lk(g_hudMx); h = g_hud; }
    size[0] = 1.2f * h.size; size[1] = size[0] / (aspect > 0.1f ? aspect : 1.0f);
    if (h.mode == 1 && headPose) {
        V3 at = Rotate(headPose + 3, {h.across, h.height, -h.distance});
        out[0] = headPose[0] + at.x; out[1] = headPose[1] + at.y; out[2] = headPose[2] + at.z;
        memcpy(out + 3, headPose + 3, 16);
    } else {
        float a = PanelsStill() ? 0.f : g_hudPitch.load() * 0.5f, px[4] = {sinf(a), 0, 0, cosf(a)}, q[4];
        QMul(g_viewTurn, px, q);
        V3 at = Rotate(q, {h.across, h.height, -h.distance});
        out[0] = g_viewPoint[0] + at.x; out[1] = g_viewPoint[1] + at.y; out[2] = g_viewPoint[2] + at.z;
        memcpy(out + 3, q, 16);
    }
}

// Mod menu: fixed in the room where it opens, ahead of the head's facing at that moment (yaw only).
static float g_menuPose[7] = {0, 0, -1.4f, 0, 0, 0, 1}, g_menuSize[2] = {1.0f, 0.625f};
static bool g_menuWasShown = false;
static MenuSnapshot g_lastPlace;
static void PlaceMenu(const XrView* v, const MenuSnapshot& m) {
    float p[3] = {(v[0].pose.position.x + v[1].pose.position.x) * 0.5f, (v[0].pose.position.y + v[1].pose.position.y) * 0.5f, (v[0].pose.position.z + v[1].pose.position.z) * 0.5f};
    const XrQuaternionf& q = v[0].pose.orientation;
    float qq[4] = {q.x, q.y, q.z, q.w};
    V3 fwd = Rotate(qq, {0, 0, -1});
    float yaw = atan2f(-fwd.x, -fwd.z);
    float turn[4] = {0, sinf(yaw * 0.5f), 0, cosf(yaw * 0.5f)};
    V3 at = Rotate(turn, {m.across, m.height, -m.distance});
    g_menuPose[0] = p[0] + at.x; g_menuPose[1] = p[1] + at.y; g_menuPose[2] = p[2] + at.z;
    memcpy(g_menuPose + 3, turn, sizeof turn);
    g_menuSize[0] = 1.0f * m.size; g_menuSize[1] = g_menuSize[0] * MenuHeight() / (float)MenuWidth();
}
static void DrawRect(ID3D11ShaderResourceView* srv, const float* corners, ID3D11PixelShader* ps = nullptr, ID3D11ShaderResourceView* srv2 = nullptr) {
    g_ctx->UpdateSubresource(g_cb, 0, nullptr, corners, 0, 0);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    g_ctx->IASetInputLayout(nullptr);
    g_ctx->VSSetShader(g_vs, nullptr, 0); g_ctx->VSSetConstantBuffers(0, 1, &g_cb);
    g_ctx->PSSetShader(ps ? ps : g_ps, nullptr, 0); g_ctx->PSSetSamplers(0, 1, &g_linear); ID3D11ShaderResourceView* two[2] = {srv, srv2}; g_ctx->PSSetShaderResources(0, 2, two);
    g_ctx->Draw(4, 0);
    ID3D11ShaderResourceView* no[2] = {}; g_ctx->PSSetShaderResources(0, 2, no);
}
static ID3D11ShaderResourceView* g_menuSrv;  // this frame's menu, null when hidden
static uint64_t c_hud2 = 0, c_hud1 = 0;
static void HudDraw(const float* corners) {
    if (g_shown->hasHudW && g_psHud2 && g_shown->hudRaw[0] && g_shown->hudRaw[1]) { c_hud2++;
        ID3D11PixelShader* ps = (g_cinema.load() && !g_void && g_psHud3) ? g_psHud3 : g_psHud2;
        DrawRect(g_shown->hudRaw[0], corners, ps, g_shown->hudRaw[1]); }
    else { c_hud1++; DrawRect(g_shown->hudSrv, corners, g_psHud); }
}
void TakeHudCounts(uint64_t* two, uint64_t* one) { *two = c_hud2; *one = c_hud1; c_hud2 = c_hud1 = 0; }
static Swap g_hudSwap;
static bool HudQuad(XrCompositionLayerQuad& q, const XrView* views) {
    if (!g_shown || !g_shown->hasHud || !g_shown->hudSrv || !g_eyeFormat || g_ringW <= 0) return false;
    if (!g_vs || !g_psHud || !g_cb || !g_noCull || !g_linear) {
        static bool tried = false, ok = false;
        if (!tried) { tried = true; ok = CreatePanelPass() && g_psHud; Log("XR HUD quad shader %s", ok ? "ready" : "FAILED: no HUD panel"); }
        if (!ok) return false;
    }
    if (!g_hudSwap.handle && !MakeSwap(g_hudSwap, g_ringW, g_ringH, XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT, g_eyeFormat)) return false;
    uint32_t idx = 0;
    if (XR_FAILED(p_acquire(g_hudSwap.handle, nullptr, &idx))) return false;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 100000000;
    if (XR_FAILED(p_waitImage(g_hudSwap.handle, &wi))) { p_release(g_hudSwap.handle, nullptr); return false; }
    {
        static std::vector<ID3D11RenderTargetView*> rtv;
        if (rtv.size() < g_hudSwap.images.size()) rtv.resize(g_hudSwap.images.size(), nullptr);
        if (idx >= rtv.size()) { p_release(g_hudSwap.handle, nullptr); return false; }
        if (!rtv[idx]) {
            D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = (DXGI_FORMAT)g_eyeFormat; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            HRESULT hr = g_dev->CreateRenderTargetView(g_hudSwap.images[idx].texture, &rv, &rtv[idx]);
            if (FAILED(hr)) { static bool once = false; if (!once) { once = true; Log("XR HUD quad view failed %08x (format %d)", (unsigned)hr, (int)g_eyeFormat); } rtv[idx] = nullptr; }
        }
        if (!rtv[idx]) { p_release(g_hudSwap.handle, nullptr); return false; }
        const float zero[4] = {0, 0, 0, 0};
        g_ctx->ClearRenderTargetView(rtv[idx], zero);
        D3D11_VIEWPORT vp{0, 0, (float)g_ringW, (float)g_ringH, 0, 1};
        g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_noCull); g_ctx->OMSetRenderTargets(1, &rtv[idx], nullptr);
        g_ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff); g_ctx->OMSetDepthStencilState(nullptr, 0);
        const float full[16] = {-1, 1, 0.5f, 1, 1, 1, 0.5f, 1, -1, -1, 0.5f, 1, 1, -1, 0.5f, 1};
        HudDraw(full);
        ID3D11RenderTargetView* none = nullptr; g_ctx->OMSetRenderTargets(1, &none, nullptr);
    }
    p_release(g_hudSwap.handle, nullptr);
    float headPose[7] = {(views[0].pose.position.x + views[1].pose.position.x) * 0.5f, (views[0].pose.position.y + views[1].pose.position.y) * 0.5f,
                         (views[0].pose.position.z + views[1].pose.position.z) * 0.5f, views[0].pose.orientation.x, views[0].pose.orientation.y,
                         views[0].pose.orientation.z, views[0].pose.orientation.w};
    float rect[7], size[2];
    HudRect(headPose, HudAspect(), rect, size);
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;  // premultiplied
    q.space = g_space; q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = g_hudSwap.handle; q.subImage.imageRect.extent = {g_ringW, g_ringH};
    q.pose.position = {rect[0], rect[1], rect[2]};
    q.pose.orientation = {rect[3], rect[4], rect[5], rect[6]};
    q.size = {size[0], size[1]};
    return true;
}

static bool MenuQuad(XrCompositionLayerQuad& q) {
    if (!g_menuSrv) return false;
    if (!g_menuSwap.handle && !MakeSwap(g_menuSwap, MenuWidth(), MenuHeight(), XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT)) return false;
    uint32_t idx = 0;
    if (XR_FAILED(p_acquire(g_menuSwap.handle, nullptr, &idx))) return false;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 100000000;
    if (XR_FAILED(p_waitImage(g_menuSwap.handle, &wi))) { p_release(g_menuSwap.handle, nullptr); return false; }
    g_ctx->CopyResource(g_menuSwap.images[idx].texture, MenuTexture());
    p_release(g_menuSwap.handle, nullptr);
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;  // premultiplied, as ImGui leaves it
    q.space = g_space; q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = g_menuSwap.handle; q.subImage.imageRect.extent = {MenuWidth(), MenuHeight()};
    q.pose.position = {g_menuPose[0], g_menuPose[1], g_menuPose[2]};
    q.pose.orientation = {g_menuPose[3], g_menuPose[4], g_menuPose[5], g_menuPose[6]};
    q.size = {g_menuSize[0], g_menuSize[1]};
    return true;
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
    for (auto& s : g_slots) for (int e = 0; e < 4; e++)
        if (FAILED(g_gameDev->OpenSharedHandle(s.share[e], __uuidof(ID3D12Resource), (void**)&s.gameTex[e]))) { Log("XR game side could not open a slot"); return false; }
    for (int i = 0; i < 8; i++)
        if (FAILED(g_gameDev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&g_alloc[i]))) return false;
    if (FAILED(g_gameDev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_alloc[0], nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&g_list))) return false;
    g_list->Close();
    Log("XR game side opened the shared ring and fences on the game's D3D12 device");
    return true;
}

void SubmitEye(ID3D12CommandQueue* queue, ID3D12Resource* image, int eye, const Views& used, bool first, int imageState) {
    double t0 = Ms();
    { std::lock_guard<std::mutex> sl(g_statMx); g_stats.eyesIn++; }
    if (!image || !queue || g_state != Running) return;
    D3D12_RESOURCE_DESC d = image->GetDesc();
    if (!g_ringReady) {
        bool rgba = d.Format >= DXGI_FORMAT_R8G8B8A8_TYPELESS && d.Format <= DXGI_FORMAT_R8G8B8A8_SINT;
        bool bgra = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        if (!rgba && !bgra) {
            static bool told = false;
            if (!told) { told = true; Log("XR the game's image format %d is not 8-bit RGBA: no copy (a later build converts it)", (int)d.Format); }
            return;
        }
        if (!g_ringWanted) {
            g_ringW = (int)d.Width; g_ringH = (int)d.Height; g_ringFmt = (int)d.Format; g_bgra = bgra;
            std::lock_guard<std::mutex> sl(g_statMx); g_stats.eyeW = g_ringW; g_stats.eyeH = g_ringH; g_stats.format = g_ringFmt;
            g_ringWanted = true;
        }
        return;
    }
    if ((int)d.Width != g_ringW || (int)d.Height != g_ringH) return;  // size changed: a later build remakes the ring
    if (!g_gameOpened) { if (!OpenGameSide(queue)) { g_state = Failed; Log("XR VR DID NOT START: game side could not share images"); return; } g_gameOpened = true; }
    if (first || !g_writing) {
        if (g_writing) { g_writing->state = Free; g_writing = nullptr; }  // an unfinished set: drop it
        if (!first) return;
        for (auto& s : g_slots) {
            int f = Free;
            if (s.state.compare_exchange_strong(f, Writing)) { g_writing = &s; break; }
        }
        if (!g_writing) { std::lock_guard<std::mutex> sl(g_statMx); g_stats.skippedNoRing++; return; }
        g_writing->views = used;
        g_writing->hasHud = false; g_writing->hasHudW = false; g_writing->rebuilt = -1;
        g_writing->drawNo = g_mark.drawNo; g_writing->lag = g_mark.lag; g_writing->drawn = g_mark.drawn; g_writing->camYaw = g_mark.camYaw; g_writing->camOk = g_mark.camOk;
    }
    if (eye < 2) {  // build 39: each eye keeps the pose it was drawn with (alternate eye sends a held eye)
        Views& w = g_writing->views;
        memcpy(w.local[eye], used.local[eye], sizeof w.local[eye]); memcpy(w.rot[eye], used.rot[eye], sizeof w.rot[eye]);
        memcpy(w.pose[eye], used.pose[eye], sizeof w.pose[eye]); memcpy(w.fov[eye], used.fov[eye], sizeof w.fov[eye]);
    }
    if (eye == 2) g_writing->hasHud = true;
    if (eye == 3) g_writing->hasHudW = true;
    int a = g_allocAt;
    if (g_gameFence12->GetCompletedValue() < g_allocDone[a]) { std::lock_guard<std::mutex> sl(g_statMx); g_stats.skippedBusy++; return; }
    g_alloc[a]->Reset();
    g_list->Reset(g_alloc[a], nullptr);
    D3D12_RESOURCE_BARRIER b[2] = {};
    b[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b[0].Transition.pResource = image;
    b[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b[0].Transition.StateBefore = (D3D12_RESOURCE_STATES)imageState; b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    b[1] = b[0]; b[1].Transition.pResource = g_writing->gameTex[eye];
    b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON; b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    bool already = imageState == D3D12_RESOURCE_STATE_COPY_SOURCE;  // build 46: the rebuilt eye waits in COPY_SOURCE; no barrier to itself
    if (already) b[0] = b[1];
    g_list->ResourceBarrier(already ? 1 : 2, b);
    g_list->CopyResource(g_writing->gameTex[eye], image);
    std::swap(b[0].Transition.StateBefore, b[0].Transition.StateAfter);
    std::swap(b[1].Transition.StateBefore, b[1].Transition.StateAfter);
    g_list->ResourceBarrier(already ? 1 : 2, b);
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
static bool HasNewPair() {
    uint64_t shown = g_shown ? g_shown->seq : 0;
    for (auto& s : g_slots) if (s.state == Ready && s.seq > shown) return true;
    return false;
}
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

// Lab: write the shown pair to two BMP files (left, right), as the headset gets them. XR thread.
static std::mutex g_dumpMx;
static std::string g_dumpPath;
void DumpPair(const char* basePath) { std::lock_guard<std::mutex> lk(g_dumpMx); g_dumpPath = basePath; }
#include "cinsmooth.inc"  // build 83: cutscene smoothing
static void DumpNow() {
    std::string base;
    { std::lock_guard<std::mutex> lk(g_dumpMx); base.swap(g_dumpPath); }
    if (base.empty() || !g_shown) return;
    for (int e = 0; e < 5; e++) {
        ID3D11Texture2D* srcTex = e < 2 ? g_shown->xrTex[e] : e == 2 ? (g_shown->hasHud ? g_shown->xrTex[2] : nullptr) : e == 4 ? (g_shown->hasHudW ? g_shown->xrTex[3] : nullptr) : MenuTexture();
        if (!srcTex) continue;
        bool bgr = (e < 3 || e == 4) && g_bgra;
        D3D11_TEXTURE2D_DESC d; srcTex->GetDesc(&d);
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
        ID3D11Texture2D* st = nullptr;
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &st))) return;
        g_ctx->CopyResource(st, srcTex);
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(g_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
            std::string path = base + (e == 0 ? "_L.bmp" : e == 1 ? "_R.bmp" : e == 2 ? "_hud.bmp" : e == 4 ? "_hudw.bmp" : "_menu.bmp");
            FILE* f = nullptr;
            if (fopen_s(&f, path.c_str(), "wb") == 0 && f) {
                int w = (int)d.Width, h = (int)d.Height, row = w * 4;
                BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
                fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + row * h;
                ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 32;
                fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
                std::vector<uint8_t> line(row);
                for (int y = 0; y < h; y++) {
                    const uint8_t* src = (const uint8_t*)m.pData + (size_t)y * m.RowPitch;
                    memcpy(line.data(), src, row);
                    if (!bgr) for (int x = 0; x < w; x++) std::swap(line[x * 4], line[x * 4 + 2]);
                    fwrite(line.data(), row, 1, f);
                }
                fclose(f);
                Log("DUMP %s %dx%d", path.c_str(), w, h);
            }
            g_ctx->Unmap(st, 0);
        }
        st->Release();
    }
}

// Lab: the next N shown pairs, consecutive, copied to staging first and written after (quarter size), to catch pictures
// that alternate frame to frame.
static std::string g_seqPath; static int g_seqWant = 0, g_seqHave = 0;
static float g_seqBox[4] = {0.35f, 0.40f, 0.30f, 0.55f};  // ghost 74g9 lab `eyesbox x y w h` (fractions)
static bool g_seqCrop = false; static int g_seqReb[16];  // ghost 74g: full-size character box crop; which eye was rebuilt
static ID3D11Texture2D* g_seqTex[16][2];
static uint64_t g_seqNo[16];
static float g_seqYaw[16][2];  // build 67: each eye's submitted yaw (radians) per dumped frame
// Snapshot for Steve (mod menu): the shown pair side by side at half size, as a JPEG, written by a worker thread so the
// headset loop never waits on the encoder. The folder's index.txt lists the pictures for lab.py riga_snaps.
static std::wstring g_snapPath;
void Snapshot(const wchar_t* jpgPath) { std::lock_guard<std::mutex> lk(g_dumpMx); g_snapPath = jpgPath; }
static void WriteJpg(std::wstring path, std::vector<uint8_t> bgr, int w, int h) {
    HRESULT ci = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* f = nullptr; IWICStream* st = nullptr; IWICBitmapEncoder* enc = nullptr; IWICBitmapFrameEncode* fr = nullptr; IPropertyBag2* props = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->CreateNewFrame(&fr, &props))) {
        PROPBAG2 opt{}; opt.pstrName = (LPOLESTR)L"ImageQuality"; VARIANT v; VariantInit(&v); v.vt = VT_R4; v.fltVal = 0.92f;
        props->Write(1, &opt, &v);
        WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
        ok = SUCCEEDED(fr->Initialize(props)) && SUCCEEDED(fr->SetSize(w, h)) && SUCCEEDED(fr->SetPixelFormat(&pf)) &&
             SUCCEEDED(fr->WritePixels(h, w * 3, (UINT)bgr.size(), bgr.data())) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
    }
    if (props) props->Release(); if (fr) fr->Release(); if (enc) enc->Release(); if (st) st->Release(); if (f) f->Release();
    if (ok) {
        std::wstring dir = path.substr(0, path.find_last_of(L'\\')), name = path.substr(path.find_last_of(L'\\') + 1);
        static std::mutex ixMx; std::lock_guard<std::mutex> il(ixMx);  // ghost 74g7: several writer threads at once
        FILE* ix = nullptr;
        if (_wfopen_s(&ix, (dir + L"\\index.txt").c_str(), L"a") == 0 && ix) { fprintf(ix, "%ls\n", name.c_str()); fclose(ix); }
    }
    Log("SNAPSHOT %ls %s (%dx%d)", path.c_str(), ok ? "written" : "FAILED", w, h);
    if (SUCCEEDED(ci)) CoUninitialize();
}
static void SnapNow() {
    std::wstring path;
    { std::lock_guard<std::mutex> lk(g_dumpMx); path.swap(g_snapPath); }
    if (path.empty() || !g_shown) return;
    D3D11_TEXTURE2D_DESC d; g_shown->xrTex[0]->GetDesc(&d);
    int ew = (int)d.Width / 2, eh = (int)d.Height / 2, W = ew * 2;
    std::vector<uint8_t> out((size_t)W * eh * 3);
    for (int e = 0; e < 2; e++) {
        D3D11_TEXTURE2D_DESC sd = d; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
        ID3D11Texture2D* st = nullptr;
        if (FAILED(g_dev->CreateTexture2D(&sd, nullptr, &st))) return;
        g_ctx->CopyResource(st, g_shown->xrTex[e]);
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(g_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
            for (int y = 0; y < eh; y++) {
                const uint8_t* src = (const uint8_t*)m.pData + (size_t)(y * 2) * m.RowPitch;
                uint8_t* dst = out.data() + ((size_t)y * W + (size_t)e * ew) * 3;
                for (int x = 0; x < ew; x++) {
                    const uint8_t* px = src + x * 8;
                    if (g_bgra) { dst[x * 3] = px[0]; dst[x * 3 + 1] = px[1]; dst[x * 3 + 2] = px[2]; }
                    else { dst[x * 3] = px[2]; dst[x * 3 + 1] = px[1]; dst[x * 3 + 2] = px[0]; }
                }
            }
            g_ctx->Unmap(st, 0);
        }
        st->Release();
    }
    std::thread(WriteJpg, path, std::move(out), W, eh).detach();
}
void DumpSeq(const char* basePath, int n) { std::lock_guard<std::mutex> lk(g_dumpMx); g_seqPath = basePath; g_seqWant = n > 16 ? 16 : n; g_seqHave = 0; g_seqCrop = false; }
void DumpSeqCrop(const char* basePath, int n) { std::lock_guard<std::mutex> lk(g_dumpMx); g_seqPath = basePath; g_seqWant = n > 16 ? 16 : n; g_seqHave = 0; g_seqCrop = true; }
void SeqBox(float x, float y, float w, float h) { std::lock_guard<std::mutex> lk(g_dumpMx); g_seqBox[0] = x; g_seqBox[1] = y; g_seqBox[2] = w; g_seqBox[3] = h; }
void MarkRebuilt(int eye) { if (g_writing) g_writing->rebuilt = eye; }
static void SeqNow() {
    std::lock_guard<std::mutex> lk(g_dumpMx);
    if (!g_seqWant || !g_shown) return;
    int i = g_seqHave;
    for (int e = 0; e < 2; e++) {
        D3D11_TEXTURE2D_DESC d; g_shown->xrTex[e]->GetDesc(&d);
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
        if (!g_seqTex[i][e] && FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_seqTex[i][e]))) { g_seqWant = 0; return; }
        g_ctx->CopyResource(g_seqTex[i][e], g_shown->xrTex[e]);
    }
    g_seqNo[i] = g_shown->seq; g_seqReb[i] = g_shown->rebuilt;
    for (int e = 0; e < 2; e++) {  // forward = rot * (0,0,-1)
        const float* q = g_shown->views.rot[e]; float x = q[0], y = q[1], z = q[2], w = q[3];
        float fx = -(2 * (x * z + w * y)), fz = -(1 - 2 * (x * x + y * y));
        g_seqYaw[i][e] = std::atan2(fx, -fz);
    }
    if (++g_seqHave < g_seqWant) return;
    for (int k = 0; k < g_seqWant; k++) for (int e = 0; e < 2; e++) {
        D3D11_TEXTURE2D_DESC d; g_seqTex[k][e]->GetDesc(&d);
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(g_ctx->Map(g_seqTex[k][e], 0, D3D11_MAP_READ, 0, &m))) continue;
        char path[400]; sprintf_s(path, "%s_%02d_%c.bmp", g_seqPath.c_str(), k, e ? 'R' : 'L');
        FILE* f = nullptr;
        if (fopen_s(&f, path, "wb") == 0 && f) {
            int st = g_seqCrop ? 1 : 4, x0 = g_seqCrop ? (int)(d.Width * g_seqBox[0]) : 0, y0 = g_seqCrop ? (int)(d.Height * g_seqBox[1]) : 0;
            int w = g_seqCrop ? (int)(d.Width * g_seqBox[2]) : (int)d.Width / 4, h = g_seqCrop ? (int)(d.Height * g_seqBox[3]) : (int)d.Height / 4, row = w * 4;
            BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
            fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + row * h;
            ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 32;
            fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
            std::vector<uint8_t> line(row);
            for (int y = 0; y < h; y++) {
                const uint8_t* src = (const uint8_t*)m.pData + (size_t)(y0 + y * st) * m.RowPitch + (size_t)x0 * 4;
                for (int x = 0; x < w; x++) { memcpy(&line[x * 4], src + x * 4 * st, 4); if (!g_bgra) std::swap(line[x * 4], line[x * 4 + 2]); }
                fwrite(line.data(), row, 1, f);
            }
            fclose(f);
        }
        g_ctx->Unmap(g_seqTex[k][e], 0);
    }
    { FILE* f = nullptr; if (fopen_s(&f, (g_seqPath + "_yaw.txt").c_str(), "w") == 0 && f) { for (int k = 0; k < g_seqWant; k++) fprintf(f, "%llu %.7f %.7f %d\n", (unsigned long long)g_seqNo[k], g_seqYaw[k][0], g_seqYaw[k][1], g_seqReb[k]); fclose(f); } }
    Log("DUMPSEQ %d pairs to %s_NN_L/R.bmp, slot seq %llu..%llu", g_seqWant, g_seqPath.c_str(), (unsigned long long)g_seqNo[0], (unsigned long long)g_seqNo[g_seqWant - 1]);
    g_seqWant = 0;
}

// Ghost capture (ghost 74g7, Test tab row "Ghost capture"): the next 8 shown pairs, a centre crop of both eyes at full
// size, exactly as submitted. In the frame only CopySubresourceRegion into staging textures made when the row was armed;
// from the third frame after the last copy, one texture per frame is mapped without waiting and handed to a worker thread
// that writes the JPEG (same folder and index as Snapshot, so lab.py riga_snaps fetches them). Nothing runs while idle.
static const int kGc = 8;
static ID3D11Texture2D* g_gcTex[kGc][2];
static std::atomic<int> g_gcPhase{0};  // 0 idle, 1 staging made (armed), 2 trigger asked, 3 copying, 4 reading
static int g_gcHave = 0, g_gcRead = 0, g_gcAge = 0; static D3D11_BOX g_gcBox;
static std::wstring g_gcBase; static double g_gcPrevT = 0; static float g_gcPrevYaw = 0; static bool g_gcPrevOk = false;
struct GcInfo { uint64_t seq; uint32_t no, lag; int drawn, reb; float yaw; bool yawOk; double pairMs; };
static GcInfo g_gcInfo[kGc];
void MarkDraw(uint32_t drawNo, uint32_t lag, int drawn, float camYawDeg, bool camOk) { g_mark = {drawNo, lag, drawn, camYawDeg, camOk}; }
static void GcFree() { for (auto& t : g_gcTex) for (auto& x : t) if (x) { x->Release(); x = nullptr; } }
bool GhostArm(bool on) {  // game thread (menu); device creation is free threaded
    std::lock_guard<std::mutex> lk(g_dumpMx);
    if (!on) { if (g_gcPhase == 1) { GcFree(); g_gcPhase = 0; Log("GHOSTCAP disarmed"); } return true; }
    if (g_gcPhase != 0 || !g_ringReady || g_ringW <= 0 || !g_slots[0].xrTex[0]) return false;
    int x0 = (int)(g_ringW * 0.18f), x1 = (int)(g_ringW * 0.72f), y0 = (int)(g_ringH * 0.30f), y1 = (int)(g_ringH * 0.97f);
    g_gcBox = {(UINT)x0, (UINT)y0, 0, (UINT)x1, (UINT)y1, 1};
    D3D11_TEXTURE2D_DESC d; g_slots[0].xrTex[0]->GetDesc(&d);
    d.Width = x1 - x0; d.Height = y1 - y0; d.MipLevels = 1; d.ArraySize = 1;
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    for (int k = 0; k < kGc; k++) for (int e = 0; e < 2; e++)
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_gcTex[k][e]))) { GcFree(); Log("GHOSTCAP could not make the staging textures (%ux%u)", d.Width, d.Height); return false; }
    g_gcPhase = 1;
    Log("GHOSTCAP armed: %d pairs, crop %d,%d to %d,%d of %dx%d", kGc, x0, y0, x1, y1, g_ringW, g_ringH);
    return true;
}
void GhostTrigger(const wchar_t* base) {  // game thread: the right stick was held
    std::lock_guard<std::mutex> lk(g_dumpMx);
    if (g_gcPhase != 1) return;
    g_gcBase = base; g_gcPhase = 2;
}
int GhostPhase() { return g_gcPhase; }
static void GcNow(bool fresh) {  // XR thread, once per XR frame
    int ph = g_gcPhase.load();
    if (ph < 2) return;
    std::lock_guard<std::mutex> lk(g_dumpMx);
    if (ph == 2) { if (!fresh || !g_shown) return; g_gcHave = 0; g_gcRead = 0; g_gcAge = 0; g_gcPrevOk = false; g_gcPhase = ph = 3; Log("GHOSTCAP started"); }
    if (ph == 3) {
        if (!fresh || !g_shown) return;
        double t0 = Ms();
        for (int e = 0; e < 2; e++) g_ctx->CopySubresourceRegion(g_gcTex[g_gcHave][e], 0, 0, 0, 0, g_shown->xrTex[e], 0, &g_gcBox);
        GcInfo& i = g_gcInfo[g_gcHave];
        i.seq = g_shown->seq; i.no = g_shown->drawNo; i.lag = g_shown->lag; i.drawn = g_shown->drawn; i.reb = g_shown->rebuilt;
        i.yaw = g_shown->camYaw; i.yawOk = g_shown->camOk; i.pairMs = g_gcHave ? t0 - g_gcPrevT : 0; g_gcPrevT = t0;
        float step = 0; if (g_gcPrevOk && i.yawOk) { step = i.yaw - g_gcPrevYaw; if (step > 180) step -= 360; if (step < -180) step += 360; }
        Log("GHOSTCAP frame %d draw %u slot %llu lag %u drawn eye %d rebuilt eye %d camera yaw %.2f step %.2f deg pair %.2f ms (copy %.2f ms)",
            g_gcHave, i.no, (unsigned long long)i.seq, i.lag, i.drawn, i.reb, i.yaw, step, i.pairMs, Ms() - t0);
        g_gcPrevYaw = i.yaw; g_gcPrevOk = i.yawOk;
        if (++g_gcHave == kGc) g_gcPhase = 4;
        return;
    }
    if (++g_gcAge < 3) return;
    // a sixth of a picture per frame (about 1 ms): a whole one at once (6 ms) cost 8 pairs on RigB (no slot)
    static std::vector<uint8_t> buf; static int part = 0; const int kParts = 6;
    int k = g_gcRead / 2, e = g_gcRead % 2;
    D3D11_MAPPED_SUBRESOURCE m; double t0 = Ms();
    HRESULT hr = g_ctx->Map(g_gcTex[k][e], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return;
    int w = (int)(g_gcBox.right - g_gcBox.left), h = (int)(g_gcBox.bottom - g_gcBox.top);
    if (SUCCEEDED(hr)) {
        if (part == 0) buf.assign((size_t)w * h * 3, 0);
        int y0 = h * part / kParts, y1 = h * (part + 1) / kParts;
        for (int y = y0; y < y1; y++) {
            const uint8_t* src = (const uint8_t*)m.pData + (size_t)y * m.RowPitch; uint8_t* dst = buf.data() + (size_t)y * w * 3;
            if (g_bgra) for (int x = 0; x < w; x++) { dst[x * 3] = src[x * 4]; dst[x * 3 + 1] = src[x * 4 + 1]; dst[x * 3 + 2] = src[x * 4 + 2]; }
            else for (int x = 0; x < w; x++) { dst[x * 3] = src[x * 4 + 2]; dst[x * 3 + 1] = src[x * 4 + 1]; dst[x * 3 + 2] = src[x * 4]; }
        }
        g_ctx->Unmap(g_gcTex[k][e], 0);
        double ms = Ms() - t0; static double worst = 0; if (ms > worst) worst = ms;
        if (++part < kParts) return;
        part = 0;
        const GcInfo& i = g_gcInfo[k];
        wchar_t name[160]; swprintf_s(name, L"_%d_d%u_%c_%s.jpg", k, i.no, e ? L'R' : L'L', i.reb == e ? L"rebuilt" : (i.drawn == e ? L"drawn" : L"held"));
        std::thread(WriteJpg, g_gcBase + name, std::move(buf), w, h).detach(); buf = std::vector<uint8_t>();
        Log("GHOSTCAP read frame %d eye %d, slowest part so far %.2f ms", k, e, worst);
    } else { part = 0; Log("GHOSTCAP map failed %08x", (unsigned)hr); }
    g_gcTex[k][e]->Release(); g_gcTex[k][e] = nullptr;
    if (++g_gcRead == kGc * 2) { g_gcPhase = 0; Log("GHOSTCAP done: %d pictures to %ls_*", kGc * 2, g_gcBase.c_str()); }
}

// Void behind full-screen cards (build 10, Steve): when the game's UI covers most of the picture (the region and story
// cards after Continue, loading), the eyes show black instead of the frozen or half-loaded world behind the card, which
// flickered in the headset. Coverage is measured from the HUD pictures on a 64x64 copy, read back a frame later.
static int g_voidMode = 1;                 // ini VoidBehindCards
static float g_coverage = 0, g_coverageSoft = 0;
// Build 76: see-through full screens (the rest menu's level up screen, Steve: the character showed through) count with a
// lower alpha too: void when the UI with alpha over 96 covers more than g_voidSoft (0 = off). ini VoidSoft, lab `voidsoft`.
static float g_voidSoft = 0.f;
float HudCoverageSoft() { return g_coverageSoft; }
void SetVoidSoft(float v) { g_voidSoft = v; }
static ID3D11Texture2D* g_covTex = nullptr; static ID3D11RenderTargetView* g_covRtv = nullptr; static ID3D11Texture2D* g_covStage[2] = {};
static int g_covAt = 0, g_covHigh = 0;
float HudCoverage() { return g_coverage; }
void SetVoidMode(int m) { g_voidMode = m; if (!m) g_void = false; }
static void CoverageTick() {
    if (!g_voidMode || !g_shown || !g_shown->hasHud || !g_psHud2 || !g_vs) { if (g_void) { g_void = false; Log("VOID off (no HUD picture)"); } return; }
    if (!g_covTex) {
        D3D11_TEXTURE2D_DESC d{}; d.Width = d.Height = 64; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_covTex)) || FAILED(g_dev->CreateRenderTargetView(g_covTex, nullptr, &g_covRtv))) { g_voidMode = 0; return; }
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        for (auto& t : g_covStage) g_dev->CreateTexture2D(&d, nullptr, &t);
    }
    // read last frame's copy
    D3D11_MAPPED_SUBRESOURCE m;
    ID3D11Texture2D* prev = g_covStage[g_covAt ^ 1];
    if (prev && SUCCEEDED(g_ctx->Map(prev, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m))) {
        int n = 0, ns = 0;
        for (int y = 0; y < 64; y++) { const uint8_t* r = (const uint8_t*)m.pData + (size_t)y * m.RowPitch; for (int x = 0; x < 64; x++) { if (r[x * 4 + 3] > 230) n++; if (r[x * 4 + 3] > 96) ns++; } }
        g_ctx->Unmap(prev, 0);
        g_coverage = n / 4096.f; g_coverageSoft = ns / 4096.f;
        const bool soft = g_voidSoft > 0 && (g_void ? g_coverageSoft > g_voidSoft - 0.1f : g_coverageSoft > g_voidSoft);
        bool want = soft || (g_void ? g_coverage > 0.45f : g_coverage > 0.65f);
        // build 67: off also needs 3 readings in a row (Rebuilt Stereo showed single low readings as the card came in)
        g_covHigh = want != g_void ? g_covHigh + 1 : 0;
        if (want != g_void && g_covHigh >= 3) { g_covHigh = 0; g_void = want; Log("VOID %s (UI covers %.0f%% of the picture, %.0f%% with see-through parts)", g_void ? "on: black behind the card" : "off", g_coverage * 100, g_coverageSoft * 100); }
    }
    // draw this frame's HUD alpha into the small target and copy it out
    const float zero[4] = {0, 0, 0, 0};
    g_ctx->ClearRenderTargetView(g_covRtv, zero);
    D3D11_VIEWPORT vp{0, 0, 64, 64, 0, 1};
    g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_noCull); g_ctx->OMSetRenderTargets(1, &g_covRtv, nullptr);
    g_ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff); g_ctx->OMSetDepthStencilState(nullptr, 0);
    const float full[16] = {-1, 1, 0.5f, 1, 1, 1, 0.5f, 1, -1, -1, 0.5f, 1, 1, -1, 0.5f, 1};
    HudDraw(full);
    ID3D11RenderTargetView* none = nullptr; g_ctx->OMSetRenderTargets(1, &none, nullptr);
    g_ctx->CopyResource(g_covStage[g_covAt], g_covTex);
    g_covAt ^= 1;
}
static bool CopyEye(int e, XrCompositionLayerProjectionView& out) {
    Swap& s = g_proj[e];
    uint32_t idx = 0;
    if (XR_FAILED(p_acquire(s.handle, nullptr, &idx))) return false;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 100000000;
    if (XR_FAILED(p_waitImage(s.handle, &wi))) { p_release(s.handle, nullptr); return false; }
    if (g_void && idx < 8) {
        if (!g_projRtv[e][idx]) {
            D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = (DXGI_FORMAT)g_eyeFormat; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            g_dev->CreateRenderTargetView(s.images[idx].texture, &rv, &g_projRtv[e][idx]);
        }
        const float black[4] = {0, 0, 0, 1};
        if (g_projRtv[e][idx]) g_ctx->ClearRenderTargetView(g_projRtv[e][idx], black);
    } else g_ctx->CopyResource(s.images[idx].texture, g_shown->xrTex[e]);
    const Views& v = g_shown->views;
    static int cinPass = -1; if (g_cinema.load() && cinPass < 0) cinPass = (g_vs && g_ps && g_noCull && g_linear && g_cb) || CreatePanelPass() ? 1 : 0;
    if (g_cinema.load() && !g_void && cinPass == 1 && g_shown->eyeSrv && idx < 8) {  // build 79: not under a video (void up)
        static ID3D11ShaderResourceView* cinSrv = nullptr; if (e == 0 || !cinSrv) cinSrv = CinFrame(g_shown);  // build 83: one in-between picture per headset frame
        if (!g_projRtv[e][idx]) {
            D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = (DXGI_FORMAT)g_eyeFormat; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            g_dev->CreateRenderTargetView(s.images[idx].texture, &rv, &g_projRtv[e][idx]);
        }
        if (g_projRtv[e][idx]) {
            const float black[4] = {0, 0, 0, 1};
            g_ctx->ClearRenderTargetView(g_projRtv[e][idx], black);
            D3D11_VIEWPORT vp{0, 0, (float)s.w, (float)s.h, 0, 1};
            g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_noCull);
            g_ctx->OMSetRenderTargets(1, &g_projRtv[e][idx], nullptr);
            g_ctx->OMSetDepthStencilState(nullptr, 0); g_ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
            XrPosef pose; pose.position = {v.pose[e][0], v.pose[e][1], v.pose[e][2]}; pose.orientation = {v.pose[e][3], v.pose[e][4], v.pose[e][5], v.pose[e][6]};
            XrFovf fov{v.fov[e][0], v.fov[e][1], v.fov[e][2], v.fov[e][3]};
            float headPose[7] = {(v.pose[0][0] + v.pose[1][0]) * 0.5f, (v.pose[0][1] + v.pose[1][1]) * 0.5f, (v.pose[0][2] + v.pose[1][2]) * 0.5f,
                                 v.pose[0][3], v.pose[0][4], v.pose[0][5], v.pose[0][6]};
            float rect[7], size[2], corners[16];
            HudRect(headPose, 16.f / 9.f, rect, size);  // build 79: widescreen, the 16:9 view stretched back
            Corners(rect, size, pose, fov, corners);
            DrawRect(cinSrv ? cinSrv : g_shown->eyeSrv, corners);
            ID3D11RenderTargetView* none = nullptr; g_ctx->OMSetRenderTargets(1, &none, nullptr);
        }
    }
    bool hud = g_shown->hasHud && g_shown->hudSrv;
    if (g_layerInUse == 1 && (g_menuSrv || hud) && idx < 8) {
        if (!g_projRtv[e][idx]) {
            D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = (DXGI_FORMAT)g_eyeFormat; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            g_dev->CreateRenderTargetView(s.images[idx].texture, &rv, &g_projRtv[e][idx]);
        }
        D3D11_VIEWPORT vp{0, 0, (float)s.w, (float)s.h, 0, 1};
        g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_noCull);
        g_ctx->OMSetRenderTargets(1, &g_projRtv[e][idx], nullptr);
        g_ctx->OMSetDepthStencilState(nullptr, 0);
        g_ctx->OMSetBlendState(g_alphaBlend, nullptr, 0xffffffff);
        XrPosef pose; pose.position = {v.pose[e][0], v.pose[e][1], v.pose[e][2]}; pose.orientation = {v.pose[e][3], v.pose[e][4], v.pose[e][5], v.pose[e][6]};
        XrFovf fov{v.fov[e][0], v.fov[e][1], v.fov[e][2], v.fov[e][3]};
        float corners[16];
        if (hud) {
            float headPose[7] = {(v.pose[0][0] + v.pose[1][0]) * 0.5f, (v.pose[0][1] + v.pose[1][1]) * 0.5f, (v.pose[0][2] + v.pose[1][2]) * 0.5f,
                                 v.pose[0][3], v.pose[0][4], v.pose[0][5], v.pose[0][6]};
            float rect[7], size[2];
            HudRect(headPose, HudAspect(), rect, size);
            Corners(rect, size, pose, fov, corners);
            g_ctx->OMSetBlendState(g_alphaBlend, nullptr, 0xffffffff);
            HudDraw(corners);
            g_ctx->OMSetBlendState(g_alphaBlend, nullptr, 0xffffffff);
        }
        if (g_menuSrv) {
        Corners(g_menuPose, g_menuSize, pose, fov, corners);
        static int told = 0;
        if (told++ < 2) Log("MENU drawn into eye %d image %u rtv %p corners (%.3f %.3f %.3f %.3f) (%.3f %.3f %.3f %.3f) menu at (%.2f %.2f %.2f) size %.2f x %.2f", e, idx, (void*)g_projRtv[e][idx],
            corners[0], corners[1], corners[2], corners[3], corners[12], corners[13], corners[14], corners[15], g_menuPose[0], g_menuPose[1], g_menuPose[2], g_menuSize[0], g_menuSize[1]);
        DrawRect(g_menuSrv, corners);
        }
        g_ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
        ID3D11RenderTargetView* none = nullptr; g_ctx->OMSetRenderTargets(1, &none, nullptr);
    }
    p_release(s.handle, nullptr);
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
        // Build 23 (Steve): the runtime must see the game's real frame rate. Once the game is delivering pictures, a frame is
        // only started when a new pair is ready (up to 100 ms), so a slower game shows as missed frames in SteamVR and
        // fpsVR and the runtime's own reprojection or motion smoothing fills in, like any other game. The game itself
        // never waits for this thread. Ini TrueRate.
        // Build 83: not while the cutscene screen is smoothed: the in-between pictures need every headset frame.
        if (g_trueRate && g_ringReady && g_shown && !(g_cinema.load() && !g_void && g_cinSmooth.load() > 0) && !g_rateHold.load()) {
            double tw = Ms();
            while (!HasNewPair() && Ms() - tw < 100.0) Sleep(1);
        }
        if (XR_FAILED(p_waitFrame(g_sess, nullptr, &fs))) { Sleep(1); continue; }
        double t1 = Ms();
        static double lastWait = 0, avgInterval = 0;
        if (lastWait > 0) { double iv = t1 - lastWait; if (iv > 2 && iv < 100) avgInterval = avgInterval > 0 ? avgInterval * 0.95 + iv * 0.05 : iv; }
        lastWait = t1;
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
            o.realPeriodSec = avgInterval / 1000.0;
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
        if (int pw = g_pictureWant.exchange(-1); pw >= 0) {
            g_picture = pw;
            bool vd = strstr(g_runtime, "VirtualDesktop") || strstr(g_runtime, "Virtual Desktop");
            bool steady = pw == 1 || (pw == 0 && vd);
            if (steady && !g_vs && !CreatePanelPass()) steady = false;
            g_layerInUse = steady ? 1 : 0;
            Log("XR PICTURE now %s: flat panels on %s", pw == 1 ? "Steady" : pw == 2 ? "Panel" : "Auto", steady ? "Steady (projection)" : "Panel (quad)");
        }
        bool fresh = g_ringReady && TakeNewest() != nullptr;
        if (fresh) { DumpNow(); SeqNow(); SnapNow(); CoverageTick(); }
        GcNow(fresh);
        MenuSnapshot place;
        g_menuSrv = valid ? DrawMenu(g_dev, g_ctx, g_format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, Log, &place) : nullptr;
        if (g_menuSrv && (!g_menuWasShown || place.size != g_lastPlace.size || place.across != g_lastPlace.across || place.height != g_lastPlace.height || place.distance != g_lastPlace.distance)) {
            PlaceMenu(views, place); g_lastPlace = place;
        }
        g_menuWasShown = g_menuSrv != nullptr;
        XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO};
        fe.displayTime = fs.predictedDisplayTime; fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        XrCompositionLayerProjection proj{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerProjectionView pv[2];
        XrCompositionLayerQuad quads[2];
        const XrCompositionLayerBaseHeader* layers[4]; uint32_t nl = 0;
        if (fs.shouldRender && g_shown && CopyEye(0, pv[0]) && CopyEye(1, pv[1])) {
            proj.space = g_space; proj.viewCount = 2; proj.views = pv; layers[nl++] = (XrCompositionLayerBaseHeader*)&proj;
        }
        if (fs.shouldRender && nl && g_layerInUse == 0 && HudQuad(quads[1], views)) layers[nl++] = (XrCompositionLayerBaseHeader*)&quads[1];
        if (fs.shouldRender && g_layerInUse == 0 && MenuQuad(quads[0])) layers[nl++] = (XrCompositionLayerBaseHeader*)&quads[0];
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
