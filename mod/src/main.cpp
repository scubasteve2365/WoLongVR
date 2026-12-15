// WoLongVR feasibility probe. Copyright (c) 2026 scubasteve2365. MIT licence.
// Lab build only: no OpenXR yet. Finds the hooks from HOOK_MAP.md by signature once SteamStub has decrypted
// the code, logs each one and a call counter, and offers live switches through vrlab_command.txt:
//   camdump            log the next source camera handed to the frame camera constructor
//   eye <m>            move the camera sideways by m world units (left eye negative) before culling and drawing
//   ctl <0|1>          zero-difference control: rebuild the camera matrices without changing anything
//   freeze <0|1>       game time step 0 every frame (world held still, picture still drawn)
//   rate <hz>          write the game's frame rate (time step 1/hz and the game's limiter)
//   vsync <0|1>        game VSync option (1 on, 0 off)
//   slot <n> <m>       copy frame camera slot 0 into slot n, moved m sideways (0 m turns it off), before the render
//   seq <m>            held second pass: even frames left eye (time step doubled), odd frames right eye (step 0)
//   stats <s>          seconds between STAT lines
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <intrin.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <share.h>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#include <map>
#include <unordered_map>
#include "MinHook.h"
#include "proxy.h"
#include "wlxr.h"
#include "menudraw.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <mmsystem.h>

static const char* kVersion = "1.2";  // 1.2 = lab 108: move fix (106, camjump) + Theater cutscene rules (cutscene-hold) + game brightness (104, bright)
static int g_moveLog = 0, g_camPosLog = 0;  // build 106: lab-only extra logging ([Probe] MoveLog, CamPos)
#include <atomic>
static std::atomic<int> g_moveFix{0};
static std::atomic<int> g_miCalls{0}, g_miFixes{0}, g_miBig{0};
static FILE* g_log = nullptr;
static std::mutex g_logLock;
static ULONGLONG g_t0 = 0;
static std::wstring g_dir;
static float SymGrow();  // build 94, defined beside EyeScale
static uint8_t* g_base = nullptr;
static size_t g_imageSize = 0;

static void Log(const char* fmt, ...) {
    std::lock_guard<std::mutex> lk(g_logLock);
    if (!g_log) return;
    double t = (GetTickCount64() - g_t0) / 1000.0;
    fprintf(g_log, "%9.3f ", t);
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fputc('\n', g_log);
    fflush(g_log);
}

// ---------------------------------------------------------------- signatures
struct Sec { uint8_t* p; size_t n; };
static std::vector<Sec> ExecSections() {
    std::vector<Sec> out;
    auto dos = (IMAGE_DOS_HEADER*)g_base;
    auto nt = (IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    auto s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
        if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) out.push_back({g_base + s->VirtualAddress, s->Misc.VirtualSize});
    return out;
}
static bool ParsePat(const char* pat, std::vector<int>& out) {
    out.clear();
    for (const char* p = pat; *p;) {
        if (*p == ' ') { p++; continue; }
        if (p[0] == '?') { out.push_back(-1); p += (p[1] == '?') ? 2 : 1; continue; }
        int v = 0;
        if (sscanf_s(p, "%2x", &v) != 1) return false;
        out.push_back(v);
        p += 2;
    }
    return !out.empty();
}
// Matches in one section, at most 4. No C++ objects here, so a fault while SteamStub is busy is caught.
static int ScanRaw(const uint8_t* p, size_t n, const int* b, size_t bn, uint8_t** first, int count) {
    __try {
        if (n < bn) return count;
        size_t last = n - bn;
        for (size_t i = 0; i <= last; i++) {
            if (b[0] >= 0 && p[i] != b[0]) continue;
            size_t k = 1;
            for (; k < bn; k++) if (b[k] >= 0 && p[i + k] != (uint8_t)b[k]) break;
            if (k == bn) {
                if (!count) *first = (uint8_t*)p + i;
                if (++count > 3) return count;
            }
        }
        return count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// Every match in the executable sections (found by their flags, not their names), at most 4. -1 if the code could not be read.
static int Scan(const char* pat, uint8_t** first) {
    std::vector<int> b;
    if (!ParsePat(pat, b)) return 0;
    int count = 0;
    *first = nullptr;
    for (auto& s : ExecSections()) {
        count = ScanRaw(s.p, s.n, b.data(), b.size(), first, count);
        if (count < 0 || count > 3) return count;
    }
    return count;
}
static uint8_t* Rel32(uint8_t* at) { return at + 4 + *(int32_t*)at; }  // at = the 4-byte displacement, last in its instruction
static size_t Rva(const void* p) { return (const uint8_t*)p - g_base; }

struct Found { const char* name; uint8_t* addr; int count; };
static std::vector<Found> g_found;
static uint8_t* Need(const char* name, const char* pat, int kind, int off) {
    // kind 0: match + off is the point. 1: call at match+off, return its target. 2: disp32 at match+off.
    uint8_t* m = nullptr;
    int c = Scan(pat, &m);
    uint8_t* r = nullptr;
    if (c == 1) {
        if (kind == 0) r = m + off;
        else if (kind == 1) r = (m[off] == 0xE8) ? Rel32(m + off + 1) : nullptr;
        else r = Rel32(m + off);
    }
    Log("HOOK %-22s matches %d  %s exe+%zx", name, c, r ? "found" : "NOT FOUND", r ? Rva(r) : 0);
    g_found.push_back({name, r, c});
    return r;
}

// ---------------------------------------------------------------- game pointers and switches
static uint8_t** g_appGlobal = nullptr;     // CDX12Application*
static int32_t* g_optVsync = nullptr;       // 0 ON, 1 OFF
static uint8_t* g_optFps = nullptr;         // 0 = 60, 1 = 120, 2 = 30
using CamUpdateFn = void(__fastcall*)(void*, bool, bool);
using FrustumFn = void(__fastcall*)(void*, const void*, uint8_t);
static CamUpdateFn g_camUpdate = nullptr;
static FrustumFn g_frustum = nullptr;

static std::atomic<bool> g_camDump{false}, g_ctl{false}, g_freeze{false};
static std::atomic<bool> g_freezeLab{false};
static std::atomic<int> g_hudBack{50};  // lab 106: HUD see-through percent that means gameplay is back (1.1 and 102: 30; a Theater scene overlay reached 41-42 %, gameplay 54-66 %)
static std::atomic<int> g_hudSecsMs{1500};  // lab 107: how long the HUD must stay up to end a cutscene (1.1: 1.5 s)
static std::atomic<int> g_cineHold{1};  // build 102: 0 = 1.1 rule (12 s cap under a void, renewals while armed ignored), 1 = hold for the whole void, renewals count
static std::atomic<int> g_cineRate{1}; static std::atomic<bool> g_cineNow{false}; static int g_gameRateWant = 0;  // build 75 cutscene rate
static std::atomic<float> g_eye{0.f}, g_seq{0.f}, g_slotOff{0.f};
static std::atomic<int> g_slot{0};
static std::atomic<int> g_statsMs{5000};

// counters (per stats window)
static std::atomic<uint64_t> g_ctorTotal{0};
static std::atomic<uint64_t> c_ctor{0}, c_viewBegin{0}, c_vsrn{0}, c_nodeA{0}, c_nodeB{0}, c_tick{0}, c_present{0}, c_slotDone{0};
static std::atomic<uint64_t> c_vsrnSlot[40];
static std::atomic<uint32_t> g_maskSeen{0}, g_maskOr{0};
static std::atomic<uint64_t> g_frame{0};          // counted at the game tick
static std::atomic<int> g_parity{0};              // eye this frame in seq mode: 0 left, 1 right
static std::atomic<uint32_t> g_ctorThisFrame{0};
static double g_dtSum = 0;                        // game seconds stepped in the window
static std::mutex g_dtLock;
static std::atomic<DWORD> g_tidTick{0}, g_tidCtor{0}, g_tidVsrn{0}, g_tidPresent{0};

// ---------------------------------------------------------------- VR: held second pass
// Each game tick is drawn twice: an engine frame for the left eye with the game step doubled, then one for the right eye
// with the step 0, so both eyes show the same tick. The views are taken once per pair, at the left frame's tick.
static int Ini(const wchar_t* key, int def);
static void LogGameSet();
static std::atomic<bool> g_vrOn{false};          // XR running and eyes being drawn
static bool g_stereoIni = true;
static wxr::Views g_pairViews;                   // tick thread
static std::atomic<int> g_hz{0};
struct EyeTag { float pos[3]; int eye; uint64_t frame; wxr::Views views; };
static EyeTag g_tags[8];
static int g_tagAt = 0;
static std::mutex g_tagMx;
static int g_renderEye = -1;                     // window thread: the eye this frame draws, found from its camera
static wxr::Views g_renderViews;
static std::atomic<uint64_t> c_eyeMatched{0}, c_eyeUnmatched{0}, c_submits{0};
// Render twice (Fable's second pass, RENDER_EXEC): the game ticks and culls once per headset frame; the render executor
// is called once per eye with the same packet and the frame camera record changed to that eye. Mode 1 (default) this,
// mode 0 the held second pass.
static int g_mode = 1;
static int g_drawEye = -1;                        // window thread: the eye RENDER_EXEC is drawing now
static wxr::Views g_drawViews;
static int g_lensFields = 1;                 // ini LensFields
static std::atomic<int> g_cullLodFov{0};
static std::atomic<int> g_cullNarrow{0};     // lab `cullnarrow`     // ini CullLodFov (lab `cullfov`): culling camera keeps the game's FOV fields
static std::atomic<int> g_followGpu{0};       // ini FollowGpu: tick rate follows the pair rate the GPU reaches
static std::atomic<bool> g_decoupled{true};  // menu: Decoupled pitch (Steve 2026-11-26: default On)
static std::atomic<float> g_worldScale{1.f}; // menu: World scale
static std::atomic<float> g_camPitch{0.f};
// Head aiming (Steve 2026-11-26: HUD Follows head = head aiming). Eleventh pass: the aim camera mode keeps yaw at +0x168
// and pitch at +0x16c (radians); its input step (AIM_INPUT.call) runs once per tick while aiming. Before it, the mod adds
// the head's yaw and pitch change since the last tick, so the camera (and the arrow) follows the head. The view takes
// the same yaw back out (g_aimComp), so the world does not turn twice.
static std::atomic<bool> g_headAimOn{false};      // HUD Follows head
static std::atomic<int> g_aimTick{-1000};         // last tick the aim input ran
static std::atomic<float> g_aimComp{0.f}, g_aimCompPitch{0.f};
static float g_aimYawSign = 1.f, g_aimPitchSign = 1.f;
static std::atomic<uint64_t> c_aimTicks{0};   // game camera pitch, radians (up positive), from the last eye camera
static std::atomic<int> g_fromGame{1};       // ini EyeFromGame (lab `fromgame`): eye cameras start from the game's camera
static std::atomic<float> g_cullWide{1.05f};  // lab `cullwide`: culling lens over both eyes, times this
static std::atomic<int> g_eyeTest{0};  // lab `eyetest`: 1 eyes use the record camera, 2 record lens
static std::atomic<float> g_fakePitch{0.f};  // lab: head tilted up by this many degrees (negative: looking down)
static std::atomic<float> g_swayAmp{0.f}, g_swayHz{0.5f};  // lab `headsway`
static std::atomic<float> g_slideAmp{0.f}, g_slideHz{0.5f};  // lab `headslide`
static std::atomic<float> g_fakeYaw{0.f};    // lab: head turned by this many degrees (camera only)
static std::atomic<bool> g_eyeDump{false}, g_effDump{false};
// game[]: the game's own eye, target and up (record +0x10..+0x3c) before the culling camera was put in. The eye cameras
// start from these: starting from the record (which holds the culling camera, already turned and moved by the head)
// applied the head pose twice: double turn, double move (Steve's "orbit" in build 3; RigB 2026-11-23: 30 degree head
// turn gave a 60 degree view turn).
struct RecViews { void* rec; wxr::Views views; float game[12]; float gproj[16]; float gfov, gasp; };
static RecViews g_recViews[8];
static int g_recAt = 0;
static std::atomic<uint64_t> c_exec{0}, c_execNoRec{0};
static std::atomic<float> g_twiceFlat{-2.f};
static int g_monoLoading = 1;              // ini MonoLoading
static std::atomic<int> g_forceMono{0};    // lab: one draw per tick, both eyes from it
static std::atomic<uint64_t> c_monoDraws{0};

static uint8_t* App() { return g_appGlobal ? *g_appGlobal : nullptr; }

static bool Readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof mbi)) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (uint8_t*)p + n <= (uint8_t*)mbi.BaseAddress + mbi.RegionSize;
}

static void LogMat(const char* what, const float* m) {
    Log("  %s [%9.4f %9.4f %9.4f %9.4f] [%9.4f %9.4f %9.4f %9.4f] [%9.4f %9.4f %9.4f %9.4f] [%9.4f %9.4f %9.4f %9.4f]", what,
        m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
}
static void DumpCamera(const char* tag, const uint8_t* c) {
    const float* f = (const float*)c;
    Log("CAM %s vt exe+%zx eye (%.4f %.4f %.4f) target (%.4f %.4f %.4f) up (%.4f %.4f %.4f)", tag, Rva(*(void**)c),
        f[4], f[5], f[6], f[8], f[9], f[10], f[12], f[13], f[14]);
    LogMat("view built +40", (const float*)(c + 0x40));
    LogMat("view used +80", (const float*)(c + 0x80));
    LogMat("proj +c0", (const float*)(c + 0xc0));
    LogMat("w2clip +100", (const float*)(c + 0x100));
    const float* n = (const float*)(c + 0x140);
    Log("  near %.4f far %.4f fov %.5f aspect %.5f roll %.4f ortho %.4f flags %08x dirty %d %d scale %.3f %.3f", n[0], n[1], n[2], n[3], n[4], n[5],
        *(uint32_t*)(c + 0x158), c[0x160], c[0x161], *(float*)(c + 0x1d40), *(float*)(c + 0x1d44));
}

// Sideways move of a camera record: eye and target along right = forward x up, then the view rebuilt.
static void MoveSideways(uint8_t* c, float m, bool rebuild) {
    float* f = (float*)c;
    float fx = f[8] - f[4], fy = f[9] - f[5], fz = f[10] - f[6];
    float ux = f[12], uy = f[13], uz = f[14];
    float rx = fy * uz - fz * uy, ry = fz * ux - fx * uz, rz = fx * uy - fy * ux;
    float l = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (l > 1e-6f && m != 0.f) {
        rx /= l; ry /= l; rz /= l;
        f[4] += rx * m; f[5] += ry * m; f[6] += rz * m;
        f[8] += rx * m; f[9] += ry * m; f[10] += rz * m;
    }
    if (rebuild && g_camUpdate) g_camUpdate(c, true, false);
}

// Eye camera: the game camera's pose times the head pose relative to the recenter point, with the eye's own lens.
// The game camera's axes: right = forward x up (proven by the stereo check), up, back. Units: centimetres.
static std::atomic<bool> g_cinemaNow{false};  // build 76: cutscene on a screen right now (General > Cutscenes, Screen)
static void HeadCamera(uint8_t* c, int e, const wxr::Views& vIn) {
    float* f = (float*)c;
    // Cutscene screen: both eyes (and culling) get the game's own camera and lens (vertical FOV at +0x148), shaped to the
    // eye picture, so the picture is the flat game's view; the XR side shows it on a screen.
    const bool cinema = g_cinemaNow.load();
    wxr::Views cv;
    if (cinema) {
        cv = vIn;
        float th = std::tan(*(float*)(c + 0x148) * 0.5f);
        if (!(th > 0.05f && th < 5.f)) th = std::tan(0.4363f);
        // Build 79: 16:9 like the flat game (Steve: the square screen should be widescreen). The eye picture keeps its own
        // size, so the 16:9 view is squeezed into it and the XR side stretches it back on a 16:9 screen.
        float tw = th * (16.f / 9.f);
        for (int k = 0; k < 2; k++) {
            cv.local[k][0] = cv.local[k][1] = cv.local[k][2] = 0;
            cv.rot[k][0] = cv.rot[k][1] = cv.rot[k][2] = 0; cv.rot[k][3] = 1;
            cv.fov[k][0] = -std::atan(tw); cv.fov[k][1] = std::atan(tw); cv.fov[k][2] = std::atan(th); cv.fov[k][3] = -std::atan(th);
        }
    }
    const wxr::Views& v = cinema ? cv : vIn;
    float E[3] = {f[4], f[5], f[6]}, T[3] = {f[8], f[9], f[10]}, U[3] = {f[12], f[13], f[14]};
    float F[3] = {T[0] - E[0], T[1] - E[1], T[2] - E[2]};
    float dist = std::sqrt(F[0] * F[0] + F[1] * F[1] + F[2] * F[2]);
    if (dist < 1e-3f) return;
    for (auto& x : F) x /= dist;
    if (e == 0) g_camPitch = std::asin(std::fmax(-1.f, std::fmin(1.f, F[1])));
    if (e == 0) {  // lab probe (ladder / flag rest jumps): read only. Look-at point moving > 2.5 m between two left-eye cameras.
        static float lastT[3] = {0, 0, 0}; static bool have = false; static ULONGLONG lastLog = 0;
        const float dx = T[0] - lastT[0], dy = T[1] - lastT[1], dz = T[2] - lastT[2];
        const float step = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (have && step > 250.f && GetTickCount64() - lastLog > 200) {
            lastLog = GetTickCount64();
            uint8_t* app = App();
            Log("CAMJUMP look-at moved %.0f cm in one camera (%.0f, %.0f, %.0f) -> (%.0f, %.0f, %.0f), eye %.0f cm from it, rate %d%s",
                step, lastT[0], lastT[1], lastT[2], T[0], T[1], T[2], dist, app ? *(int*)(app + 0x484) : -1, cinema ? ", cutscene screen" : "");
        }
        static ULONGLONG lastPos = 0;  // lab: where the look-at point is, once a second (route and rest checks)
        if (g_camPosLog && GetTickCount64() - lastPos > 1000) { lastPos = GetTickCount64(); Log("CAMPOS look-at (%.0f, %.0f, %.0f) eye %.0f cm", T[0], T[1], T[2], dist); }
        lastT[0] = T[0]; lastT[1] = T[1]; lastT[2] = T[2]; have = true;
    }
    if (float a = cinema ? 0.f : g_aimComp.load()) {  // head aiming: the camera turned with the head; take that turn back out of the view
        float ca = std::cos(-a), sa = std::sin(-a), nx = F[0] * ca + F[2] * sa, nz = -F[0] * sa + F[2] * ca;
        F[0] = nx; F[2] = nz;
    }
    if (g_decoupled && !cinema) {  // decoupled pitch (Phase 2): the game camera's tilt is dropped, the world stays level (y is up)
        float h = std::sqrt(F[0] * F[0] + F[2] * F[2]);
        if (h > 1e-3f) { F[0] /= h; F[1] = 0; F[2] /= h; U[0] = 0; U[1] = 1; U[2] = 0; }
    }
    float R[3] = {F[1] * U[2] - F[2] * U[1], F[2] * U[0] - F[0] * U[2], F[0] * U[1] - F[1] * U[0]};
    float rl = std::sqrt(R[0] * R[0] + R[1] * R[1] + R[2] * R[2]);
    if (rl < 1e-6f) return;
    for (auto& x : R) x /= rl;
    float Up[3] = {R[1] * F[2] - R[2] * F[1], R[2] * F[0] - R[0] * F[2], R[0] * F[1] - R[1] * F[0]};
    auto W = [&](float x, float y, float z, float* o) { for (int i = 0; i < 3; i++) o[i] = R[i] * x + Up[i] * y - F[i] * z; };
    auto Rot = [](const float* q, float x, float y, float z, float* o) {
        float tx = 2 * (q[1] * z - q[2] * y), ty = 2 * (q[2] * x - q[0] * z), tz = 2 * (q[0] * y - q[1] * x);
        o[0] = x + q[3] * tx + (q[1] * tz - q[2] * ty); o[1] = y + q[3] * ty + (q[2] * tx - q[0] * tz); o[2] = z + q[3] * tz + (q[0] * ty - q[1] * tx);
    };
    float off[3], fl[3], ul[3], nf[3], nu[3];
    float ws = 100.f * g_worldScale;  // metres to the game's centimetres; a larger world scale makes the world smaller (Steve 2026-11-26)
    W(v.local[e][0] * ws, v.local[e][1] * ws, v.local[e][2] * ws, off);
    Rot(v.rot[e], 0, 0, -1, fl); Rot(v.rot[e], 0, 1, 0, ul);
    W(fl[0], fl[1], fl[2], nf); W(ul[0], ul[1], ul[2], nu);
    for (int i = 0; i < 3; i++) { f[4 + i] = E[i] + off[i]; f[8 + i] = f[4 + i] + nf[i] * dist; f[12 + i] = nu[i]; }
    float l = std::tan(v.fov[e][0]), r = std::tan(v.fov[e][1]), u = std::tan(v.fov[e][2]), d = std::tan(v.fov[e][3]);
    float* P = (float*)(c + 0xc0);  // row vectors, reversed Z: keep the game's depth terms, replace the lens
    P[0] = 2.f / (r - l); P[1] = 0; P[4] = 0; P[5] = 2.f / (u - d); P[8] = (r + l) / (r - l); P[9] = (u + d) / (u - d);
    if (g_lensFields) {
        // Build 4: the record's FOV (+0x148, vertical, radians) and aspect (+0x14c) kept the game's 50 degrees and 16:9-ish
        // shape while +0xc0 held the eye's lens. Streamline (DLSS) and every pass that rebuilds a projection from these
        // fields saw a much narrower lens than the picture (RigB 2026-11-23: 0.873 rad, 1.150 against a 90 x 90 lens).
        // They now carry the eye's lens as the nearest symmetric one.
        float th = (u - d) * 0.5f, tw = (r - l) * 0.5f;
        *(float*)(c + 0x148) = 2.f * std::atan(th);
        *(float*)(c + 0x14c) = tw / th;
    }
    c[0x160] = 1; c[0x161] = 0;
    if (g_camUpdate) g_camUpdate(c, true, false);
}

// Culling camera for render-twice mode: the head between the eyes, with a symmetric lens covering both eyes' lenses.
static void CullCamera(uint8_t* c, const wxr::Views& v) {
    wxr::Views m = v;
    for (int i = 0; i < 3; i++) m.local[0][i] = (v.local[0][i] + v.local[1][i]) * 0.5f;
    float l = std::fmin(std::tan(v.fov[0][0]), std::tan(v.fov[1][0])), r = std::fmax(std::tan(v.fov[0][1]), std::tan(v.fov[1][1]));
    float u = std::fmax(std::tan(v.fov[0][2]), std::tan(v.fov[1][2])), d = std::fmin(std::tan(v.fov[0][3]), std::tan(v.fov[1][3]));
    float cw = g_cullWide.load(), h = std::fmax(-l, r) * cw, vv = std::fmax(u, -d) * cw;
    m.fov[0][0] = -std::atan(h); m.fov[0][1] = std::atan(h); m.fov[0][2] = std::atan(vv); m.fov[0][3] = -std::atan(vv);
    float fov0 = *(float*)(c + 0x148), asp0 = *(float*)(c + 0x14c);
    alignas(16) float proj0[16]; memcpy(proj0, c + 0xc0, 64);
    HeadCamera(c, 0, m);
    if (g_cullNarrow) {  // lab: culling camera keeps the game's own lens (shadow range test)
        memcpy(c + 0xc0, proj0, 64); *(float*)(c + 0x148) = fov0; *(float*)(c + 0x14c) = asp0;
        if (g_camUpdate) g_camUpdate(c, true, false);
    }
    if (g_cullLodFov) { *(float*)(c + 0x148) = fov0; *(float*)(c + 0x14c) = asp0; }  // lab: the game's own FOV for LOD and size culling
}

static std::atomic<bool> g_restFast{true};  // build 74, Performance > Rest screen filter: Fast leaves the filter draw out
static void DrawDistApplySetting();
static void VigApplySetting();
static void SideViewApplySetting();
static void SideViewTick();
// Build 98, Experimental > Side view fix (Steve 2026-12-10: the girl in white at the camp vanishes at the edge of view).
// The game skips drawing characters (and the rest flag's light) once they are about 45 degrees to the side of its own
// flat camera, whatever the culling record holds (RigB 2026-12-10: camwide 1/2/3 no help; the game camera's FOV raised
// 50 -> 120 brought them back, A/B/A/B). The gameplay cameras' FOV in degrees lives in CCameraDataManager: free camera
// +0x70 -> +0x38, lock-on camera +0x80 -> +0x34 (found by Lyall's WoLongFix, MIT, github.com/Lyall/WoLongFix).
static uint8_t** g_camMgr = nullptr;             // exe global holding the CCameraDataManager pointer
static std::atomic<float> g_sideDeg{0.f};        // wanted vertical FOV in degrees, 0 = leave the game's
static std::atomic<uint64_t> c_sideWrites{0}, c_sideFrames{0}, c_sideNarrow{0};
static std::atomic<int> g_sideNarrow{0};
static std::atomic<uint8_t*> g_lastSrc{nullptr};  // lab `sidenarrow`: after the record, the game camera gets the game's own FOV back (lock-on marks)
struct FovSlot { uint8_t* obj = nullptr; float orig = 0.f, wrote = 0.f; };
static FovSlot g_fovSlot[2];
static std::atomic<int> g_camWide{0};  // build 97 Experimental > Edge pop-in fix (lab `camwide`)
static std::atomic<int> g_eyeFinal{1};  // build 104, game brightness (see EyeFinalCopy)
#include "menu.inc"
#include "gpu.inc"
static uint8_t* g_presentDev = nullptr;  // CDX12GraphicsDevice seen at Present (+0x28f0 queue)
static ID3D12CommandQueue* GameQueue() { return g_presentDev ? *(ID3D12CommandQueue**)(g_presentDev + 0x28f0) : nullptr; }

// ---------------------------------------------------------------- eye size (Fable's third pass)
// Every size in the game is a resolution table entry looked up by an id byte: render size (exe+4141ecc), output and back
// buffer (exe+4141ecd), window (exe+4141ece, left alone). The mod writes the eye size into entry id 1 (one the menu does
// not offer), points the render and output ids at it and asks the game to re-apply (app +0x928). The window stays.
static uint8_t* g_resTable = nullptr;   // exe+2f6f7a0
static uint8_t* g_resIdRender = nullptr; // exe+4141ecc; output id is the next byte
static int g_eyeTargetW = 0, g_eyeTargetH = 0;
// Build 66 (Steve: no sharpness cost for the edges): Rebuilt Stereo edge margin as Enshrouded did it, the eye drawn wider
// AND with that many more pixels, so sharpness stays. Chosen at launch (the eye size is set then): ini [Settings]
// RbEdgeMargin 0 Off, 1 Small 2 %, 2 Medium 4 %, used when the game starts in Rebuilt Stereo.
static float g_rbMarginLaunch = 0.f;
static float EyeScale();
// Build 94 (Steve 2026-12-08): the symmetric lens (SymLens) makes each eye's picture cover a wider lens with the same
// pixels; the eye picture gets this much more width to keep the sharpness (ini SymGrow, default 1.07 = 7 %, Steve's
// choice for Pimax and Quest alike). Read from the ini directly: the eye size is chosen at the game's start.
static float SymGrow() {
    std::wstring ini = g_dir + L"\\WoLongVR.ini";
    if (!GetPrivateProfileIntW(L"Settings", L"SymLens", 1, ini.c_str())) return 1.f;
    wchar_t b[32]; GetPrivateProfileStringW(L"Settings", L"SymGrow", L"1.07", b, 32, ini.c_str());
    float g = (float)_wtof(b); return g >= 1.f && g <= 1.25f ? g : 1.07f;
}
static bool g_eyeSizeAsked = false;
static int g_eyeSizeMode = 1;           // ini EyeSize: 1 on, 0 the game's own size
static int g_eyeSizeWindowId = 0;
static int g_eye169 = 1;               // ini Eye169       // lab: also point the window id at the eye entry
// The game's renderer follows the output id (runtime: renderer +0x5b0 became 1991x1731 = 3432x2984 at DLSS Balanced),
// but its swap chain kept the window size. So the swap chain's ResizeBuffers is given the eye size while VR runs
// (flip model stretches a buffer of another size into the window), and a reset is asked again once it is hooked.
using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
static ResizeBuffersFn o_resizeBuffers;
static std::atomic<bool> g_resizeHooked{false};
static std::atomic<bool> g_tearing{false};  // the game's swap chain was made with tearing allowed (build 11)
// Build 78: startup freeze watch (build 77 froze on RigA right after the first VR Present, not seen on RigB). The window
// thread leaves a step number at each stage of the frame's end; a watchdog thread logs where it is when no Present has
// returned for 5 s, so a freeze in Steve's log names its place.
static std::atomic<int> g_crumb{0};
static std::atomic<int64_t> g_lastPresentQpc{0};
static const char* CrumbName(int c) {
    switch (c) {
    case 1: return "Present hook: before the eye copies"; case 2: return "Present hook: after the eye copies";
    case 3: return "Present hook: in DXGI Present"; case 4: return "Present hook: DXGI Present returned";
    case 10: return "eye copies: GPU timer end"; case 11: return "eye copies: getting the back buffer"; case 12: return "eye copies: sending pictures";
    case 13: return "eye copies: done"; case 20: return "in DXGI ResizeBuffers"; case 21: return "ResizeBuffers returned";
    case 30: return "game present function: entry"; case 31: return "game present function: returned";
    default: return "unknown";
    }
}
// Build 82: on a freeze, log the stuck threads' call stacks (module+offset) and write a minidump next to the log.
static std::atomic<DWORD> g_tidTickW{0}, g_tidPresentW{0};
static void LogStack(DWORD tid, const char* name) {
    if (!tid || tid == GetCurrentThreadId()) return;
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
    if (!t) { Log("WATCHDOG %s thread %lu: cannot open", name, tid); return; }
    char line[1600]; int n = snprintf(line, sizeof line, "WATCHDOG %s thread %lu stack:", name, tid);
    if (SuspendThread(t) != (DWORD)-1) {
        CONTEXT c{}; c.ContextFlags = CONTEXT_FULL;
        if (GetThreadContext(t, &c)) {
            for (int i = 0; i < 28 && c.Rip && n < (int)sizeof line - 80; i++) {
                HMODULE m = nullptr; char mn[64] = "?";
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)c.Rip, &m) && m) {
                    char full[MAX_PATH]; GetModuleFileNameA(m, full, MAX_PATH); const char* b = strrchr(full, 92);snprintf(mn, sizeof mn, "%s", b ? b + 1 : full);
                }
                n += snprintf(line + n, sizeof line - n, " %s+%llx", mn, (unsigned long long)(c.Rip - (DWORD64)m));
                DWORD64 base = 0; PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
                if (!f) { if (!c.Rsp) break; c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; continue; }
                void* hd = nullptr; DWORD64 ef = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &hd, &ef, nullptr);
            }
        }
        ResumeThread(t);
    }
    CloseHandle(t); Log("%s", line);
}
static void WriteHangDump() {
    typedef BOOL(WINAPI * MDW)(HANDLE, DWORD, HANDLE, int, void*, void*, void*);
    HMODULE d = LoadLibraryW(L"dbghelp.dll"); if (!d) return;
    auto w = (MDW)GetProcAddress(d, "MiniDumpWriteDump"); if (!w) return;
    std::wstring path = g_dir + L"\\WoLongVR_hang.dmp";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    BOOL ok = w(GetCurrentProcess(), GetCurrentProcessId(), f, 0x4 | 0x1000 /* handle data, thread info */, nullptr, nullptr, nullptr);
    CloseHandle(f); Log("WATCHDOG minidump %s (WoLongVR_hang.dmp)", ok ? "written" : "failed");
}
static void WatchdogThread() {
    LARGE_INTEGER f; QueryPerformanceFrequency(&f);
    bool told = false;
    for (;;) {
        Sleep(1000);
        int64_t last = g_lastPresentQpc.load();
        if (!last) continue;
        LARGE_INTEGER n; QueryPerformanceCounter(&n);
        double s = double(n.QuadPart - last) / f.QuadPart;
        if (s > 5.0 && !told) { told = true; int c = g_crumb.load(); Log("WATCHDOG no Present for %.1f s: window thread at step %d (%s)", s, c, CrumbName(c));
            LogStack(g_tidPresentW.load(), "present"); if (g_tidTickW.load() != g_tidPresentW.load()) LogStack(g_tidTickW.load(), "tick");
            static bool dumped = false; if (!dumped) { dumped = true; WriteHangDump(); } }
        else if (s < 1.0 && told) { told = false; Log("WATCHDOG Presents again"); }
    }
}
static HRESULT STDMETHODCALLTYPE H_resizeBuffers(IDXGISwapChain* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) {
    if (g_tearing) fl |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;  // must match the creation flags
    if (g_vrOn && g_eyeSizeMode && g_eyeTargetW > 0 && (w != (UINT)g_eyeTargetW || h != (UINT)g_eyeTargetH)) {
        Log("RENDERSIZE swap chain ResizeBuffers %ux%u -> %dx%d (eye size)", w, h, g_eyeTargetW, g_eyeTargetH);
        w = g_eyeTargetW; h = g_eyeTargetH;
    }
    g_crumb = 20;
    HRESULT r = o_resizeBuffers(sc, n, w, h, f, fl);
    g_crumb = 21;
    if (FAILED(r)) Log("RENDERSIZE ResizeBuffers failed %08lx", (unsigned long)r);
    return r;
}
using ResizeTargetFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, const DXGI_MODE_DESC*);
static ResizeTargetFn o_resizeTarget;
static HRESULT STDMETHODCALLTYPE H_resizeTarget(IDXGISwapChain* sc, const DXGI_MODE_DESC* d) {
    if (g_vrOn && g_eyeSizeMode) { static int n = 0; if (n++ < 5) Log("RENDERSIZE ResizeTarget %ux%u ignored (the window stays)", d ? d->Width : 0, d ? d->Height : 0); return S_OK; }
    return o_resizeTarget(sc, d);
}
// Lab probe: does the engine mark its passes in the D3D12 command lists (BeginEvent / SetMarker)? If the UI pass is
// marked, the mod can put its own commands there (copy the 3D picture, clear for the UI). `events 1` logs new labels.
using BeginEventFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, const void*, UINT);
static BeginEventFn o_beginEvent, o_setMarker;
static std::atomic<int> g_eventsProbe{0};
static std::mutex g_evMx;
static std::vector<std::string> g_evSeen;
static void NoteEvent(const char* kind, UINT meta, const void* data, UINT size) {
    if (!g_eventsProbe || !data || !size) return;
    char txt[160] = {};
    if (meta == 1) WideCharToMultiByte(CP_UTF8, 0, (const wchar_t*)data, (int)(size / 2), txt, sizeof txt - 1, nullptr, nullptr);
    else { size_t n = size < sizeof txt - 1 ? size : sizeof txt - 1; for (size_t i = 0; i < n; i++) { char c = ((const char*)data)[i]; txt[i] = (c >= 32 && c < 127) ? c : '.'; } }
    std::lock_guard<std::mutex> lk(g_evMx);
    std::string k = std::string(kind) + " " + txt;
    for (auto& e : g_evSeen) if (e == k) return;
    if (g_evSeen.size() < 300) { g_evSeen.push_back(k); Log("EVENT %s meta %u size %u: %s", kind, meta, size, txt); }
}
static void STDMETHODCALLTYPE H_beginEvent(ID3D12GraphicsCommandList* l, UINT m, const void* d, UINT s2) { NoteEvent("begin", m, d, s2); o_beginEvent(l, m, d, s2); }
static void STDMETHODCALLTYPE H_setMarker(ID3D12GraphicsCommandList* l, UINT m, const void* d, UINT s2) { NoteEvent("marker", m, d, s2); o_setMarker(l, m, d, s2); }
namespace dg { static void HookAll(ID3D12GraphicsCommandList* l); }
static void HookEvents(ID3D12CommandQueue* q) {
    static bool done = false;
    if (done || !q) return;
    done = true;
    ID3D12Device* dev = nullptr; ID3D12CommandAllocator* a = nullptr; ID3D12GraphicsCommandList* l = nullptr;
    if (FAILED(q->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return;
    if (SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&a)) &&
        SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a, nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&l))) {
        void** vt = *(void***)l;
        MH_STATUS x = MH_CreateHook(vt[57], (void*)H_beginEvent, (void**)&o_beginEvent); if (x == MH_OK) x = MH_EnableHook(vt[57]);
        MH_STATUS y = MH_CreateHook(vt[56], (void*)H_setMarker, (void**)&o_setMarker); if (y == MH_OK) y = MH_EnableHook(vt[56]);
        Log("HOOKED command list BeginEvent %s, SetMarker %s (lab probe)", MH_StatusToString(x), MH_StatusToString(y));
        dg::HookAll(l);  // build 74: draw hooks for the rest screen filter (Performance > Rest screen filter)
        l->Release(); a->Release();
    }
    dev->Release();
}

static void HookResize(IDXGISwapChain* sc) {
    if (g_resizeHooked.exchange(true) || !sc) return;
    void** vt = *(void***)sc;
    MH_STATUS a = MH_CreateHook(vt[13], (void*)H_resizeBuffers, (void**)&o_resizeBuffers);
    if (a == MH_OK) a = MH_EnableHook(vt[13]);
    Log("HOOKED IDXGISwapChain::ResizeBuffers %s", MH_StatusToString(a));
    MH_STATUS t = MH_CreateHook(vt[14], (void*)H_resizeTarget, (void**)&o_resizeTarget);
    if (t == MH_OK) t = MH_EnableHook(vt[14]);
    Log("HOOKED IDXGISwapChain::ResizeTarget %s (ignored while VR runs)", MH_StatusToString(t));
}
// Build 11: Steve's 60 pairs a second were the desktop window: two Presents a tick on a 120 Hz monitor, and DXGI Present
// blocked about 6.7 ms each time (RigA log 2026-11-25, pair to pair exactly 16.67 ms). Skipping the left eye's Present
// crashed in Streamline (RigB). Instead the swap chain is made with tearing allowed and Present gets ALLOW_TEARING with
// sync 0, so the desktop window never waits for the monitor. Ini TearingWindow.
using CreateSCHwndFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
static CreateSCHwndFn o_createSCHwnd;
static HRESULT STDMETHODCALLTYPE H_createSCHwnd(IDXGIFactory2* f, IUnknown* dev, HWND w, const DXGI_SWAP_CHAIN_DESC1* d, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fs, IDXGIOutput* o, IDXGISwapChain1** out) {
    if (d && (d->SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD || d->SwapEffect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL)) {
        DXGI_SWAP_CHAIN_DESC1 t = *d; t.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
        HRESULT r = o_createSCHwnd(f, dev, w, &t, fs, o, out);
        if (SUCCEEDED(r)) {
            g_tearing = true;
            Log("PRESENT swap chain made with tearing allowed (%ux%u, flags %x -> %x)", t.Width, t.Height, d->Flags, t.Flags);
            if (out && *out) HookResize(*out);
            return r;
        }
        Log("PRESENT swap chain with tearing refused (%08lx): made as the game asked", (unsigned long)r);
    }
    return o_createSCHwnd(f, dev, w, d, fs, o, out);
}
using CreateSCFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
static CreateSCFn o_createSC;
static HRESULT STDMETHODCALLTYPE H_createSC(IDXGIFactory* f, IUnknown* dev, DXGI_SWAP_CHAIN_DESC* d, IDXGISwapChain** out) {
    if (d && (d->SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD || d->SwapEffect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL)) {
        DXGI_SWAP_CHAIN_DESC t = *d; t.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
        HRESULT r = o_createSC(f, dev, &t, out);
        if (SUCCEEDED(r)) {
            g_tearing = true;
            Log("PRESENT swap chain made with tearing allowed (CreateSwapChain, %ux%u, flags %x -> %x)", t.BufferDesc.Width, t.BufferDesc.Height, d->Flags, t.Flags);
            if (out && *out) HookResize(*out);
            return r;
        }
        Log("PRESENT swap chain with tearing refused (%08lx): made as the game asked", (unsigned long)r);
    }
    Log("PRESENT CreateSwapChain called (swap effect %d)", d ? (int)d->SwapEffect : -1);
    return o_createSC(f, dev, d, out);
}
static void HookTearing() {
    IDXGIFactory5* f5 = nullptr;
    if (FAILED(CreateDXGIFactory2(0, __uuidof(IDXGIFactory5), (void**)&f5)) || !f5) { Log("PRESENT no DXGI 1.5 factory: no tearing"); return; }
    BOOL ok = FALSE; f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &ok, sizeof ok);
    if (ok) {
        void** vt = *(void***)f5;
        MH_STATUS st = MH_CreateHook(vt[15], (void*)H_createSCHwnd, (void**)&o_createSCHwnd);
        if (st == MH_OK) st = MH_EnableHook(vt[15]);
        Log("HOOKED IDXGIFactory2::CreateSwapChainForHwnd %s (tearing supported)", MH_StatusToString(st));
        MH_STATUS s2 = MH_CreateHook(vt[10], (void*)H_createSC, (void**)&o_createSC);
        if (s2 == MH_OK) s2 = MH_EnableHook(vt[10]);
        Log("HOOKED IDXGIFactory::CreateSwapChain %s", MH_StatusToString(s2));
    } else Log("PRESENT tearing not supported here");
    f5->Release();
}
static std::atomic<bool> g_askReset{false};
// The game fits its final picture into the window's client area (app +0x920, from GetClientRect): with the window left
// at its own size the 3D filled only a 1920x1080 corner of the eye-size back buffer, and sizing the real window to the
// eye broke the game's menus (RigB, 2026-11-20). So the game's own window reports the eye size as its client area while
// VR runs, and the real window stays as it is. ini ClientSize=0 turns this off.
// Mouse camera (build 6): the game puts the cursor at its window's centre and reads how far it moved. With the window at
// eye size it is larger than the monitor, the centre is off the screen, Windows clamps the cursor to the screen edge, and
// the game reads that as a constant mouse move: the camera spun and pitched to its limit on RigB (cursor held at
// 1919,1079 with the window 4220x3695). The game is now told the cursor sits where it asked, plus the real mouse movement.
using SetCursorPosFn = BOOL(WINAPI*)(int, int);
using GetCursorPosFn = BOOL(WINAPI*)(LPPOINT);
static SetCursorPosFn o_setCursorPos; static GetCursorPosFn o_getCursorPos;
static std::atomic<bool> g_cursorSet{false};
static LONG g_cursorWantX, g_cursorWantY, g_cursorGotX, g_cursorGotY;
static std::atomic<uint64_t> c_cursorFix{0};
static BOOL WINAPI H_setCursorPos(int x, int y) {
    BOOL r = o_setCursorPos(x, y);
    POINT p; if (o_getCursorPos(&p)) { g_cursorWantX = x; g_cursorWantY = y; g_cursorGotX = p.x; g_cursorGotY = p.y; g_cursorSet = true; }
    return r;
}
static BOOL WINAPI H_getCursorPos(LPPOINT pt) {
    BOOL r = o_getCursorPos(pt);
    if (r && pt && g_cursorSet && (g_cursorWantX != g_cursorGotX || g_cursorWantY != g_cursorGotY)) {
        pt->x = g_cursorWantX + (pt->x - g_cursorGotX); pt->y = g_cursorWantY + (pt->y - g_cursorGotY);
        c_cursorFix++;
    }
    return r;
}
using GetClientRectFn = BOOL(WINAPI*)(HWND, LPRECT);
static GetClientRectFn o_getClientRect;
static int g_clientSize = 1;
static BOOL WINAPI H_getClientRect(HWND h, LPRECT r) {
    BOOL ok = o_getClientRect(h, r);
    uint8_t* app = App();
    {   // lab: which game functions ask (first 40 distinct callers)
        static void* seen[40]; static int ns = 0;
        void* ra = _ReturnAddress();
        bool known = false; for (int i = 0; i < ns; i++) if (seen[i] == ra) known = true;
        if (!known && ns < 40) { seen[ns++] = ra; HMODULE mm = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)ra, &mm);
            Log("CLIENTRECT caller %s+%zx for %s window", mm == (HMODULE)g_base ? "exe" : "other", (size_t)((uint8_t*)ra - (uint8_t*)mm), app && h == *(HWND*)(app + 0x918) ? "the game" : "another"); }
    }
    if (ok && r && g_clientSize == 1 && g_vrOn && g_eyeTargetW > 0 && app && h == *(HWND*)(app + 0x918)) {
        static int told = 0;
        if (told++ < 3) Log("RENDERSIZE game window client %ldx%ld reported as %dx%d", r->right - r->left, r->bottom - r->top, g_eyeTargetW, g_eyeTargetH);
        r->left = r->top = 0; r->right = g_eyeTargetW; r->bottom = g_eyeTargetH;
    }
    return ok;
}

static std::atomic<uint64_t> g_presentsTotal{0};
static std::atomic<int> g_steady3d{0};  // draws in a row with a 3D camera (0 on loading screens)
// The device reset runs inside the renderer's begin, i.e. inside RENDER_EXEC: a second draw of the same packet right
// after a reset crashed in the reset path (ntdll, exe+18ceec4 <- 162a8d2 <- 162084b, RigB 2026-11-21). Around a reset
// the mod draws once per tick.
static std::atomic<int> g_singleDraws{0};
static std::atomic<int> g_gsGuard{1};  // build 37, lab `gsguard`
// Build 39 (RESTEREO_PLAN step 1, lab): plain alternate eye, one draw per tick, eyes in turn. g_drawOrder: 0 the tick's
// first draw, 1 its second (native stereo's right eye); per-draw fixes key on it, not on left or right.
static std::atomic<int> g_altEye{0};
static std::atomic<int> g_rbOtherCam{1};
static std::atomic<int> g_vdLog{0};  // lab `vdlog N`
static std::atomic<float> g_rbMargin{0.0f};  // Rebuilt Stereo edge margin (tangent scale - 1); lab `rbmargin`  // lab `rbothercam`
// Build 93 (Steve 2026-12-08, clouds not matching between the eyes on the Pimax): the game's sky and cloud pass places the
// sky from the camera record's FOV and aspect (+0x148, +0x14c), which can only describe a lens centred on the view axis.
// Headset lenses are off centre (Pimax, Quest), so the clouds were drawn at the same screen spot in both eyes while the
// world carried the lens offset: clouds beyond infinity. Symmetric lens: each eye is drawn and sent with a lens centred on
// its axis that covers the real one (SymLens 1 sideways only, 2 also up and down, 0 off); the runtime crops the extra.
static std::atomic<int> g_symLens{1};
static std::atomic<int> g_fakeLensOn{0}; static float g_fakeLens[4] = {};  // lab `fakelens L R U D` (left eye tangents, right mirrored)
static int g_drawOrder = -1, g_altNext = 0;
static wxr::Views g_altViews[2]; static bool g_altHave[2] = {false, false};
static std::atomic<uint64_t> c_altDraws{0}, c_altHeldSent{0};
// Eye size at start, no reset: the eye size of the last run is kept in the ini ([Settings] EyeW, EyeH). When the game
// turns its resolution option into ids at start (the id setter exe+7e7e30, from the option load), the mod writes that
// size into entry id 1 and points the ids at it, so the game creates its device at the eye size. A re-apply (device
// reset) is then only needed on the first run or when the size changed; resets in a running game crashed now and then.
using IdSetterFn = uint64_t(__fastcall*)(uint64_t);
static IdSetterFn o_idSetter;
static int g_startW = 0, g_startH = 0;
static bool WriteEyeEntry(int w, int h) {
    if (!g_resTable || !g_resIdRender || w <= 0 || h <= 0) return false;
    uint8_t* e = nullptr;
    for (int i = 0; i < 15; i++) if (g_resTable[i * 0x1c + 4] == 1) { e = g_resTable + i * 0x1c; break; }
    if (!e) return false;
    DWORD old; VirtualProtect(e, 0x1c, PAGE_READWRITE, &old);
    *(int*)(e + 8) = w; *(int*)(e + 0xc) = h; e[0x10] = 1;
    uint8_t* ids = g_resIdRender;
    ids[0] = 1; ids[1] = 1; if (g_eyeSizeWindowId) ids[2] = 1;
    *(int*)(ids - 8) = w; *(int*)(ids - 4) = h;
    return true;
}
static uint64_t __fastcall H_idSetter(uint64_t flag) {
    uint64_t r = o_idSetter(flag);
    // Build 23: the size the headset asks for NOW, not only last run's (Steve lowered SteamVR's resolution, restarted, and
    // still got the old size for that launch). OpenXR starts on the mod's own thread at about the same time; the game's
    // start waits here up to 6 s for its answer, then falls back to last run's size.
    if (g_eyeSizeMode && GetPrivateProfileIntW(L"Probe", L"VR", 1, (g_dir + L"\\WoLongVR.ini").c_str())) {
        ULONGLONG t0 = GetTickCount64();
        while (wxr::RecommendedWidth() <= 0 && wxr::GetState() != wxr::Failed && GetTickCount64() - t0 < 6000) Sleep(20);
        int rw = wxr::RecommendedWidth(), rh = wxr::RecommendedHeight();
        if (rw > 0) {
            float res = IniF(L"Resolution", 1.0f);
            {   // build 66: Rebuilt Stereo edge margin, with as many more pixels (read here too: this runs at the game's start)
                std::wstring ini = g_dir + L"\\WoLongVR.ini";
                if (GetPrivateProfileIntW(L"Settings", L"StereoMode", 0, ini.c_str())) {
                    int em = 0;  // build 84: edge margin retired, always Off (Steve)
                    if (em < 0 || em > 2) em = 1;
                    g_rbMarginLaunch = em * 0.02f; res *= 1.f + g_rbMarginLaunch;
                }
            }
            int w = (((int)(rw * res)) + 1) & ~1, h = g_eye169 ? (((w * 9 / 16) + 1) & ~1) : ((((int)(rh * res)) + 1) & ~1);
            w = (((int)(w * SymGrow())) + 1) & ~1;  // build 94
            if (w > 8192) w = 8192; if (h > 8192) h = 8192;
            if (w != g_startW || h != g_startH) Log("RENDERSIZE headset asks %dx%d now (Resolution %d%%): eyes %dx%d this launch (last run %dx%d), waited %llu ms", rw, rh, (int)lroundf(res * 100), w, h, g_startW, g_startH, (unsigned long long)(GetTickCount64() - t0));
            g_startW = w; g_startH = h;
            wchar_t b[32]; std::wstring ini = g_dir + L"\\WoLongVR.ini";
            swprintf_s(b, L"%d", w); WritePrivateProfileStringW(L"Settings", L"EyeW", b, ini.c_str());
            swprintf_s(b, L"%d", h); WritePrivateProfileStringW(L"Settings", L"EyeH", b, ini.c_str());
        } else Log("RENDERSIZE headset size not known after %llu ms: last run's size", (unsigned long long)(GetTickCount64() - t0));
    }
    if (g_eyeSizeMode && g_startW > 0 && WriteEyeEntry(g_startW, g_startH))
        Log("RENDERSIZE the game set its resolution ids: eye size of the last run %dx%d written before the device is made", g_startW, g_startH);
    return r;
}

static void ApplyEyeSize(uint8_t* app) {
    if (!g_eyeSizeMode || !g_resTable || !g_resIdRender || !app) return;
    // Not while the game is still starting: a re-apply 0.6 s into the first frames crashed in ntdll (RigB, 2026-11-20).
    // Only while a 3D scene has been drawn steadily for a while (300 draws): re-applies during loading (0.6 s, 8 s and
    // 30 s into a launch, while a save or the title was loading) crashed in ntdll (RigB, 2026-11-20).
    // Successful re-applies (RigB, 2026-11-21) all came at about 23 s or later with a steady 3D scene; at 10 to 14 s on
    // the title it crashed every time, so both conditions are required.
    // The target size comes first: with the size already written at start, the check below finds it at once and the eye
    // ring is made right away. Before (build 1 to 3), the target was only set after the 25 s and steady-3D guard, so the
    // headset stayed black through the title and the first load (RigB, 2026-11-21: ring made at 25 s).
    // First run (no size from the last run): keep the old order, the target waits for the guard too.
    if (!g_eyeTargetW && g_startW <= 0 && (g_presentsTotal < 600 || g_steady3d < 300 || GetTickCount64() - g_t0 < 25000)) return;
    if (!g_eyeTargetW) {
        int rw = wxr::RecommendedWidth(), rh = wxr::RecommendedHeight();
        if (rw <= 0) return;
        g_eyeTargetW = (((int)(rw * EyeScale())) + 1) & ~1;
        // 16:9 eye pictures (Steve, 2026-11-20): the game's UI only lays out at 16:9 and wider, so each eye is rendered
        // 16:9 at the headset's width and stretched over the eye's view by the projection layer (fewer rows than asked).
        g_eyeTargetH = g_eye169 ? (((g_eyeTargetW * 9 / 16) + 1) & ~1) : ((((int)(rh * EyeScale())) + 1) & ~1);
        g_eyeTargetW = (((int)(g_eyeTargetW * SymGrow())) + 1) & ~1;  // build 94: wider for the symmetric lens
        if (g_eyeTargetW > 8192) g_eyeTargetW = 8192;
        if (g_eyeTargetH > 8192) g_eyeTargetH = 8192;
        { wchar_t b[32]; std::wstring ini = g_dir + L"\\WoLongVR.ini";
          swprintf_s(b, L"%d", g_eyeTargetW); WritePrivateProfileStringW(L"Settings", L"EyeW", b, ini.c_str());
          swprintf_s(b, L"%d", g_eyeTargetH); WritePrivateProfileStringW(L"Settings", L"EyeH", b, ini.c_str()); }
        Log("RENDERSIZE headset recommends %dx%d, Resolution %d%%: eyes %dx%d%s", rw, rh, (int)lroundf(g_set.resolution * 100), g_eyeTargetW, g_eyeTargetH, g_eye169 ? " (16:9, stretched over the eye)" : "");
        // A new size while the game is still starting: forcing it early hung the game at 8 s (RigB 2026-11-23, start
        // size 1600x1392, new target 1596x1388).
        bool early = g_presentsTotal < 600 || g_steady3d < 300 || GetTickCount64() - g_t0 < 25000;
        if (early && g_startW > 0 && (g_eyeTargetW != g_startW || g_eyeTargetH != g_startH)) {
            // A switch later in the session would need the eye ring remade (RigB: the headset went black after it), so the
            // new size starts with the next launch (already saved in the ini above), like the Resolution setting.
            Log("RENDERSIZE new size %dx%d starts next launch; %dx%d from the last run this time", g_eyeTargetW, g_eyeTargetH, g_startW, g_startH);
            g_eyeTargetW = g_startW; g_eyeTargetH = g_startH;
        }
    }
    bool alreadyThere = false;
    if (g_resIdRender && g_resIdRender[0] == 1 && g_resIdRender[1] == 1 && g_eyeTargetW > 0) {
        for (int i = 0; i < 15; i++) if (g_resTable[i * 0x1c + 4] == 1 && *(int*)(g_resTable + i * 0x1c + 8) == g_eyeTargetW && *(int*)(g_resTable + i * 0x1c + 0xc) == g_eyeTargetH) alreadyThere = true;
    }
    if (!alreadyThere && (g_presentsTotal < 600 || g_steady3d < 300 || GetTickCount64() - g_t0 < 25000)) return;
    uint8_t* e = nullptr;
    for (int i = 0; i < 15; i++) if (g_resTable[i * 0x1c + 4] == 1) { e = g_resTable + i * 0x1c; break; }
    if (!e) { static bool told = false; if (!told) { told = true; Log("RENDERSIZE no table entry with id 1: game size kept"); } return; }
    bool changed = false;
    if (*(int*)(e + 8) != g_eyeTargetW || *(int*)(e + 0xc) != g_eyeTargetH || e[0x10] != 1) {
        DWORD old; VirtualProtect(e, 0x1c, PAGE_READWRITE, &old);
        *(int*)(e + 8) = g_eyeTargetW; *(int*)(e + 0xc) = g_eyeTargetH; e[0x10] = 1; changed = true;
    }
    uint8_t* ids = g_resIdRender;  // [0] render, [1] output
    bool winToo = g_eyeSizeWindowId != 0;
    if (winToo && ids[2] != 1) { Log("RENDERSIZE window id %u -> 1 (lab: EyeSizeWindow=1)", ids[2]); ids[2] = 1; changed = true; }
    if (ids[0] != 1 || ids[1] != 1) {
        Log("RENDERSIZE ids render %u output %u window %u -> render 1 output 1 (%dx%d)", ids[0], ids[1], ids[2], g_eyeTargetW, g_eyeTargetH);
        ids[0] = 1; ids[1] = 1;
        *(int*)(ids - 8) = g_eyeTargetW; *(int*)(ids - 4) = g_eyeTargetH;
        changed = true;
    }
    if (g_askReset.exchange(false)) changed = true;
    if (changed) { app[0x928] = 1; g_eyeSizeAsked = true; g_singleDraws = 60; Log("RENDERSIZE re-apply asked (app +0x928): one draw per tick for the next 60 ticks"); }
}

// ---------------------------------------------------------------- hooks
// FRAMECAM_CTOR takes 28 arguments: 3 pointers, a float, then 24 on the stack (the callee reads up to its rsp+0x1c8; probe 1 forwarded only 18 and crashed).
using CtorFn = void*(__fastcall*)(void*, void*, uint8_t*, float, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                  uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                  uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static CtorFn o_ctor;
static std::atomic<uint64_t> c_camWide{0};
static void LodPlaneApply(uint8_t* rec);
static void PrimListSample();
static void PrimListNote(void* rec);
static void* __fastcall H_ctor(void* rec, void* alloc, uint8_t* src, float a4, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9,
                               uint64_t a10, uint64_t a11, uint64_t a12, uint64_t a13, uint64_t a14, uint64_t a15, uint64_t a16, uint64_t a17,
                               uint64_t a18, uint64_t a19, uint64_t a20, uint64_t a21, uint64_t a22, uint64_t a23, uint64_t a24,
                               uint64_t a25, uint64_t a26, uint64_t a27, uint64_t a28) {
    c_ctor++;
    g_ctorTotal++;
    g_tidCtor = GetCurrentThreadId();
    uint32_t idx = g_ctorThisFrame++;
    if (idx == 0) { PrimListSample(); SideViewTick(); g_lastSrc = src; }
    if (g_camDump.exchange(false)) {
        Log("CAMDUMP ctor call %u this frame, a4 %.4f a5 %llx", idx, a4, (unsigned long long)a5);
        DumpCamera("source", src);
    }
    float seq = g_seq.load();
    float m = seq != 0.f ? (g_parity ? seq * 0.5f : -seq * 0.5f) : g_eye.load();
    bool vr = idx == 0 && g_vrOn.load();
    bool touch = idx == 0 && (vr || m != 0.f || g_ctl.load());
    alignas(16) uint8_t save[0x170];
    if (touch) {
        memcpy(save, src, sizeof save);
        if (vr && g_mode == 1) {
            CullCamera(src, g_pairViews);
        } else if (vr) {
            int eye = g_parity.load();
            HeadCamera(src, eye, g_pairViews);
            std::lock_guard<std::mutex> lk(g_tagMx);
            EyeTag& t = g_tags[g_tagAt++ & 7];
            memcpy(t.pos, src + 0x10, 12); t.eye = eye; t.frame = g_frame; t.views = g_pairViews;
        } else MoveSideways(src, m, true);
    }
    void* r = o_ctor(rec, alloc, src, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17, a18, a19, a20, a21, a22, a23, a24, a25, a26, a27, a28);
    if (idx == 0) LodPlaneApply((uint8_t*)r);
    if (idx == 0) PrimListNote(r);
    if (vr && g_mode == 1) {
        std::lock_guard<std::mutex> lk(g_tagMx);
        RecViews& t = g_recViews[g_recAt++ & 7];
        t.rec = r; t.views = g_pairViews; memcpy(t.game, save + 0x10, sizeof t.game);
        memcpy(t.gproj, save + 0xc0, 64); t.gfov = *(float*)(save + 0x148); t.gasp = *(float*)(save + 0x14c);
        // Side view fix: the flat lens kept for "Shadows fitted to flat view" stays the game's own, not the widened one.
        const float o = g_fovSlot[0].wrote > 0.f ? g_fovSlot[0].orig : 0.f;
        if (o > 10.f && o < 170.f && t.gfov > o * 0.01745329f + 0.01f && t.gfov < 3.1f) {
            const float k = std::tan(t.gfov * 0.5f) / std::tan(o * 0.00872665f);
            t.gproj[0] *= k; t.gproj[5] *= k; t.gfov = o * 0.01745329f;
        }
    }
    const int cw = (touch && vr && g_mode == 1) ? g_camWide.load() : 0;
    if (touch && cw != 2) memcpy(src, save, sizeof save);  // lab camwide 2: the game camera stays the culling camera (head facing)
    if (idx == 0 && g_sideNarrow.load() && g_fovSlot[0].wrote > 0.f) {
        const float o = g_fovSlot[0].orig, cur = *(float*)(src + 0x148);
        if (o > 10.f && o < 170.f && cur > o * 0.01745329f + 0.01f && cur < 3.1f) {
            const float k = std::tan(cur * 0.5f) / std::tan(o * 0.00872665f);
            float* P = (float*)(src + 0xc0); P[0] *= k; P[5] *= k; *(float*)(src + 0x148) = o * 0.01745329f;
            if (g_camUpdate) g_camUpdate(src, true, false);
            c_sideNarrow++;
        }
    }
    if (cw == 2) c_camWide++;
    if (cw == 3) {  // lab camwide 3: game camera facing kept, lens about 152 x 152 degrees
        float* P = (float*)(src + 0xc0); P[0] = 0.25f; P[1] = 0; P[4] = 0; P[5] = 0.25f; P[8] = 0; P[9] = 0;
        *(float*)(src + 0x148) = 2.f * std::atan(4.f); *(float*)(src + 0x14c) = 1.f;
        if (g_camUpdate) g_camUpdate(src, true, false);
        c_camWide++;
    }
    // Lab (2026-12-09, Steve: whole NPCs and torches pop at the edge of view): `camwide 1` leaves the game's own camera
    // with the culling camera's lens (+0xc0 projection, +0x148 FOV, +0x14c aspect) after the record is built, position
    // and facing untouched, so systems that cull from the game camera (not the record's frustum) see the headset's width.
    if (cw == 1) {
        uint8_t* rr = (uint8_t*)r;
        memcpy(src + 0xc0, rr + 0xc0, 64); *(float*)(src + 0x148) = *(float*)(rr + 0x148); *(float*)(src + 0x14c) = *(float*)(rr + 0x14c);
        if (g_camUpdate) g_camUpdate(src, true, false);
        c_camWide++;
    }
    return r;
}

// HUD split (Fable's third pass): the eye draws skip the UI layout node; a third, UI-only draw of the same packet runs
// first, with only the nodes the UI needs, onto the target cleared to transparent, and its picture becomes the HUD panel.
static int g_hudSplit = 1;                 // ini HudSplit
static std::atomic<int> g_uiPhase{0};      // 0 normal, 1 eye draw (UI skipped), 2 UI-only draw
using NodeExecFn = uint64_t(__fastcall*)(uint8_t*, uint8_t*, uint32_t, uint8_t*);
static NodeExecFn o_uiLayout, o_nodeRun;
using RtClearFn = void(__fastcall*)(void*, uint8_t, uint32_t, uint32_t, float);
static RtClearFn g_rtClear = nullptr;
static std::atomic<uint64_t> c_uiSkipped{0}, c_uiDrawn{0}, c_nodesSkipped{0};
static size_t g_keepVt[16]; static int g_keepCount = 0;
static bool g_nodeListLogged = false;
// Lab probe for the HDR UI plane (third pass: with renderer +0xd68 bit 6 set and a target provider at node +0x128,
// the layout node draws the UI onto its own texture). `hudplane 1` sets the bit; `hudprobe` logs what the nodes hold.
static std::atomic<int> g_hudPlane{0}, g_hudProbe{0}, g_uiSkipMask{0};
static bool SafeRead(const void* p, void* out, size_t n) { __try { memcpy(out, p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
// A pointer is taken as an ID3D12Resource only if it answers QueryInterface for one (inside a fault guard).
static bool ResDescRaw(void* p, D3D12_RESOURCE_DESC* d) {
    __try {
        ID3D12Resource* res = nullptr;
        if (FAILED(((IUnknown*)p)->QueryInterface(__uuidof(ID3D12Resource), (void**)&res)) || !res) return false;
        *d = res->GetDesc();
        res->Release();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool ResDesc(void* p, D3D12_RESOURCE_DESC* d) { return ResDescRaw(p, d); }
static void ProbeTexture(const char* tag, uint8_t* tex) {
    HMODULE d12 = GetModuleHandleW(L"D3D12Core.dll"); HMODULE d12b = GetModuleHandleW(L"d3d12.dll");
    MODULEINFO mi{}, mb{};
    if (d12) GetModuleInformation(GetCurrentProcess(), d12, &mi, sizeof mi);
    if (d12b) GetModuleInformation(GetCurrentProcess(), d12b, &mb, sizeof mb);
    uint64_t w[0x40] = {};
    if (!tex || !SafeRead(tex, w, sizeof w)) { Log("HUDPROBE %s texture %p unreadable", tag, tex); return; }
    Log("HUDPROBE %s texture %p vt exe+%zx size %d x %d format %d", tag, tex, Rva((void*)w[0]), *(int*)(tex + 0x48), *(int*)(tex + 0x4c), *(int*)(tex + 0x58));
    for (int i = 0; i < 0x40; i++) {
        uint8_t* q = (uint8_t*)w[i];
        uint64_t inner[8] = {};
        if ((uintptr_t)q < 0x10000 || !SafeRead(q, inner, sizeof inner)) continue;
        for (int k = 0; k < 8; k++) {
            uint64_t vt = 0;
            uint8_t* r = (uint8_t*)inner[k];
            if ((uintptr_t)r < 0x10000 || !SafeRead(r, &vt, 8)) continue;
            bool inCore = (mi.lpBaseOfDll && vt >= (uint64_t)mi.lpBaseOfDll && vt < (uint64_t)mi.lpBaseOfDll + mi.SizeOfImage) ||
                          (mb.lpBaseOfDll && vt >= (uint64_t)mb.lpBaseOfDll && vt < (uint64_t)mb.lpBaseOfDll + mb.SizeOfImage);
            if (inCore) {
                D3D12_RESOURCE_DESC d{};
                if (ResDesc(r, &d))
                    Log("HUDPROBE %s  +0x%x -> +0x%x : ID3D12Resource %p %llux%u format %d, word after = %llx", tag, i * 8, k * 8, r, (unsigned long long)d.Width, d.Height, (int)d.Format, k < 7 ? (unsigned long long)inner[k + 1] : 0ull);
                else Log("HUDPROBE %s  +0x%x -> +0x%x : D3D12 object %p (not a resource)", tag, i * 8, k * 8, r);
            }
        }
    }
}
static uint64_t __fastcall H_uiLayout(uint8_t* node, uint8_t* engine, uint32_t frameId, uint8_t* vd) {
    int ph = g_uiPhase;
    uint8_t* rr = engine ? *(uint8_t**)(engine + 0xe0) : nullptr;
    if (rr && g_hudPlane) *(uint32_t*)(rr + 0xd68) |= 0x40;
    { int m = g_uiSkipMask; bool prov = *(void**)(node + 0x128) != nullptr; if ((prov && (m & 1)) || (!prov && (m & 2))) return 0; }
    if (rr && g_hudProbe > 0) {
        g_hudProbe--;
        uint8_t* prov = *(uint8_t**)(node + 0x128);
        Log("HUDPROBE layout node %p mode %x list %p provider %p renderer +0xd68 %08x stack %d", node, *(uint32_t*)(node + 0x168), *(void**)(node + 0x110), prov,
            *(uint32_t*)(rr + 0xd68), *(uint8_t**)(rr + 0x18) ? *(int*)(*(uint8_t**)(rr + 0x18) + 0x2034) : -9);
        uint8_t* dev = *(uint8_t**)(rr + 0x18);
        int si = dev ? *(int*)(dev + 0x2034) : -1;
        if (si >= 0) ProbeTexture("top colour", *(uint8_t**)(*(uint8_t**)(dev + 0x2028) + si * 0x268 + 0x10));
    }
    if (ph == 2 && g_rtClear && engine) {
        uint8_t* renderer = *(uint8_t**)(engine + 0xe0);
        void* device = renderer ? *(void**)(renderer + 0x18) : nullptr;
        int si = device ? *(int*)((uint8_t*)device + 0x2034) : -1;
        uint8_t* top = si >= 0 ? *(uint8_t**)((uint8_t*)device + 0x2028) + si * 0x268 : nullptr;
        if (top && *(int*)top > 0) { g_rtClear(device, 1, 0xf, 0x00000000, 1.0f); c_uiDrawn++; }
        else { static int told = 0; if (told++ < 3) Log("HUD no colour target at the UI node (stack index %d): layout skipped", si); return 0; }
    }
    return o_uiLayout(node, engine, frameId, vd);
}
// HUD panel (Fable's fifth pass): right before the final layout node of each eye draw, the mod writes an engine
// "call this function" command (opcode 0x71, the one DLSS and XeSS use) into the engine's command stream, then a clear
// of the target to transparent. On the engine's command thread, in stream order, the function copies the finished 3D
// picture into the mod's own texture. The layout node then draws the UI alone onto the cleared target. At Present the
// eye picture comes from the mod's texture and the HUD picture from the back buffer.
// HudPanel: 0 off, 1 copy only (zero-difference control: eyes from the saved texture, UI still in them), 2 HUD panel.
static int g_hudPanel = 0;
static ID3D12Resource* g_saveTex[2] = {};
static ID3D12Resource* g_hudTex = nullptr;     // the UI on transparent, from the left eye draw
static std::atomic<int> g_hudSaved{0};
// Views travel with the copy (build 4): each eye draw gets a number; its views go in a ring under that number and the
// number rides in the callback's argument (bits 16+). The callback, in stream order, marks which draw the saved texture
// now holds, and Present submits it with that draw's views, not with whatever draw the window thread did last.
static wxr::Views g_viewRing[16];
static std::atomic<int> g_viewsTravel{1};  // ini ViewsTravel, lab `travel`
static std::atomic<uint32_t> g_drawNo{0};
static std::atomic<uint32_t> g_savedNo[2];
static std::atomic<uint64_t> c_lagSum{0}, c_lagN{0}, c_lagMax{0};
static std::atomic<uint64_t> c_pSaved{0}, c_pMono{0}, c_pDirect{0}, c_pHud{0}, c_pNoHud{0};
static ID3D12Resource* g_hudTexW = nullptr;    // build 4: the UI over white, from the right eye draw
static std::atomic<int> g_hudSavedW{0};
static int g_altWhiteMode = 2;      // lab command altwhite; 2 = right-eye draws (build 67: the game can run two UI passes in one draw, so draw parity mixed them)
static int g_cbFlags = 0;  // command thread: flags of the callback running now (build 75 UI over black and white in one draw)
// Build 75, Rebuilt Stereo (Steve, build 74: NPC names and prompts like RT Rest doubled): the HUD panel took the UI over
// black from left-eye draws and over white from right-eye draws, one tick and one eye apart, so labels placed in the world
// sat in two places. With g_uiDual the left-eye draw runs the UI layout twice, over black then over white; right-eye draws
// keep no HUD picture. Lab `uidual`, ini UiDual (default 1).
static std::atomic<int> g_uiDual{1};
static bool g_altWhiteNow = false;  // command thread: this alternate-eye draw's UI goes over white (build 67)
static int g_hudWhite = 1;                     // ini HudWhite: right eye's UI drawn over white for exact HUD coverage
static std::atomic<int> g_saved[2] = {};      // set when the callback copied this eye's picture in the current draw
static std::atomic<uint64_t> c_uiCallbacks{0}, c_uiCallbackFail{0};
static bool g_cbTableOk = false;
static bool EnsureTex(ID3D12Resource* like, ID3D12Resource*& t) {
    D3D12_RESOURCE_DESC d = like->GetDesc();
    if (t) { D3D12_RESOURCE_DESC dd = t->GetDesc(); if (dd.Width == d.Width && dd.Height == d.Height && dd.Format == d.Format) return true; t->Release(); t = nullptr; }
    ID3D12Device* dev = nullptr;
    if (FAILED(like->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return false;
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC nd = d; nd.Flags = D3D12_RESOURCE_FLAG_NONE; nd.MipLevels = 1; nd.DepthOrArraySize = 1;
    HRESULT hr = dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &nd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&t);
    dev->Release();
    if (FAILED(hr)) { t = nullptr; return false; }
    return true;
}
static void UiAfterRaw(void** pair, uint64_t eye) {
    auto* list = (ID3D12GraphicsCommandList*)pair[0];
    uint8_t* ctx = (uint8_t*)pair[1];
    int si = *(int*)(ctx + 0x24);
    if (si < 0 || eye > 1 || !g_saveTex[eye]) { c_uiCallbackFail++; return; }
    uint8_t* tex = *(uint8_t**)(*(uint8_t**)(ctx + 0x18) + si * 0x268 + 0x10);
    if (!tex) { c_uiCallbackFail++; return; }
    auto* res = *(ID3D12Resource**)(tex + 0x10);
    auto* statePtr = *(uint32_t**)(tex + 0x18);
    if (!res || !statePtr) { c_uiCallbackFail++; return; }
    bool hud0 = g_altEye ? !g_altWhiteNow : eye == 0;  // build 67: in alternate eye, every other draw's UI goes over white
    if (g_cbFlags & 0x4000) hud0 = false; else if (g_cbFlags & 0x1000) hud0 = true;  // build 75 dual pass
    ID3D12Resource*& hudDst = hud0 ? g_hudTex : g_hudTexW;
    bool takeHud = !(g_cbFlags & 0x8000) && (hud0 || g_hudWhite) && EnsureTex(res, hudDst);
    D3D12_RESOURCE_STATES st = (D3D12_RESOURCE_STATES)*statePtr;
    D3D12_RESOURCE_BARRIER b[2] = {};
    for (auto& x : b) { x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; }
    // 1. the UI picture out (left eye only)
    if (takeHud) {
        b[0].Transition.pResource = res; b[0].Transition.StateBefore = st; b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        if (st != D3D12_RESOURCE_STATE_COPY_SOURCE) list->ResourceBarrier(1, b);
        list->CopyResource(hudDst, res);
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    } else {
        b[0].Transition.pResource = res; b[0].Transition.StateBefore = st; b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    }
    if (b[0].Transition.StateBefore != b[0].Transition.StateAfter) list->ResourceBarrier(1, b);
    // 2. the 3D picture back into the target, so the rest of the frame sees a normal frame
    b[1].Transition.pResource = g_saveTex[eye]; b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &b[1]);
    list->CopyResource(res, g_saveTex[eye]);
    std::swap(b[1].Transition.StateBefore, b[1].Transition.StateAfter);
    list->ResourceBarrier(1, &b[1]);
    b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b[0].Transition.StateAfter = st;
    if (st != D3D12_RESOURCE_STATE_COPY_DEST) list->ResourceBarrier(1, b);
    if (takeHud) (hud0 ? g_hudSaved : g_hudSavedW) = (int)(g_drawNo.load() | 1);
}
static std::atomic<DWORD> g_cmdTid{0};
static void UiCopyRaw(void** pair, uint64_t eye) {
    g_cmdTid = GetCurrentThreadId();
    auto* list = (ID3D12GraphicsCommandList*)pair[0];
    uint8_t* ctx = (uint8_t*)pair[1];
    int si = *(int*)(ctx + 0x24);
    if (si < 0 || eye > 1) { c_uiCallbackFail++; return; }
    uint8_t* entry = *(uint8_t**)(ctx + 0x18) + si * 0x268;
    uint8_t* tex = *(uint8_t**)(entry + 0x10);
    if (!tex) { c_uiCallbackFail++; return; }
    auto* res = *(ID3D12Resource**)(tex + 0x10);
    auto* statePtr = *(uint32_t**)(tex + 0x18);
    if (!res || !statePtr) { c_uiCallbackFail++; return; }
    D3D12_RESOURCE_DESC d = res->GetDesc();
    ID3D12Resource*& dst = g_saveTex[eye];
    if (dst) { D3D12_RESOURCE_DESC dd = dst->GetDesc(); if (dd.Width != d.Width || dd.Height != d.Height || dd.Format != d.Format) { dst->Release(); dst = nullptr; } }
    if (!dst) {
        ID3D12Device* dev = nullptr;
        if (FAILED(res->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) { c_uiCallbackFail++; return; }
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC nd = d; nd.Flags = D3D12_RESOURCE_FLAG_NONE; nd.MipLevels = 1; nd.DepthOrArraySize = 1;
        HRESULT hr = dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &nd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&dst);
        dev->Release();
        if (FAILED(hr)) { dst = nullptr; c_uiCallbackFail++; return; }
    }
    // Build 67 (Steve, build 66: in Rebuilt Stereo the lore cards after Continue were see-through and the menu flickered):
    // alternate eye drew the UI over black only, so the HUD panel had no exact coverage (one-picture fallback) and the void
    // behind full-screen cards never switched on. Now every other draw clears to white, as the right eye does in native.
    if (g_altEye) {
        static uint32_t altN = 0; ++altN;
        int m = g_altWhiteMode;  // lab: 0 odd draws, 1 even draws, 2 right-eye draws, 3 left-eye draws
        g_altWhiteNow = g_hudWhite && (m == 0 ? (altN & 1) : m == 1 ? !(altN & 1) : m == 2 ? eye == 1 : eye == 0);
        static uint32_t told = 0; if (told < 12) { told++; Log("ALTUI draw %u eye %llu white %d drawNo %u", altN, (unsigned long long)eye, (int)g_altWhiteNow, g_drawNo.load()); }
    }
    D3D12_RESOURCE_STATES st = (D3D12_RESOURCE_STATES)*statePtr;
    D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    if (st != D3D12_RESOURCE_STATE_COPY_SOURCE) { b.Transition.StateBefore = st; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; list->ResourceBarrier(1, &b); }
    list->CopyResource(dst, res);
    if (st != D3D12_RESOURCE_STATE_COPY_SOURCE) { std::swap(b.Transition.StateBefore, b.Transition.StateAfter); list->ResourceBarrier(1, &b); }
    if (g_hudPanel == 2 && (d.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) {  // clear the target to transparent for the UI, with the mod's own render target view
        static ID3D12DescriptorHeap* heap = nullptr;
        if (!heap) {
            ID3D12Device* dev = nullptr;
            if (SUCCEEDED(res->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) {
                D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 1;
                dev->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void**)&heap);
                dev->Release();
            }
        }
        if (heap) {
            ID3D12Device* dev = nullptr; res->GetDevice(__uuidof(ID3D12Device), (void**)&dev);
            D3D12_CPU_DESCRIPTOR_HANDLE h = heap->GetCPUDescriptorHandleForHeapStart();
            dev->CreateRenderTargetView(res, nullptr, h);
            dev->Release();
            D3D12_RESOURCE_BARRIER c{}; c.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; c.Transition.pResource = res;
            c.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            c.Transition.StateBefore = st; c.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
            if (st != D3D12_RESOURCE_STATE_RENDER_TARGET) list->ResourceBarrier(1, &c);
            const float zero[4] = {0, 0, 0, 0}, white[4] = {1, 1, 1, 1};
            list->ClearRenderTargetView(h, !(g_cbFlags & 0x1000) && (g_altEye ? g_altWhiteNow : (eye == 1 && g_hudWhite)) ? white : zero, 0, nullptr);
            if (st != D3D12_RESOURCE_STATE_RENDER_TARGET) { std::swap(c.Transition.StateBefore, c.Transition.StateAfter); list->ResourceBarrier(1, &c); }
        }
    }
    g_saved[eye] = 1;
    c_uiCallbacks++;
}
static std::atomic<uint32_t> g_cmdVPSeq{0};  // build 67, command thread: draw number from the last eye marker (0: none; rebuild.inc)
static std::atomic<int> g_cmdEye{-1};  // eye being drawn, in command stream order (own 0x71 command at each draw's start; hist.inc)
// Lab `nodegpu`: GPU timestamp before each render node of one left eye draw (callback commands in the engine's stream),
// read with `nodegpuread`: GPU ms per node, to find a costly pass (rest screen, 2026-12-04).
namespace ng { static ID3D12QueryHeap* heap; static ID3D12Resource* rb; static const int kN = 640; static size_t vt[kN];
  static void* listAt[kN]; static std::atomic<int> state{0}; static int count = 0; static uint64_t freq = 0; }
// Pixel shader id per graphics pipeline (2026-12-04, rest screen filter): the game's device is hooked at creation, and each
// CreateGraphicsPipelineState records the first 8 bytes of its pixel shader's container hash. Draws can then be found by shader.
namespace pso {
  static std::mutex mx; static std::unordered_map<void*, uint64_t> ps; static std::atomic<uint64_t> made{0};
  // Build 74: the rest screen's black and white filter, one full screen draw costing about 7 ms per eye at headset size
  // (RigB 2026-12-04, exe 1.0.26.0: GPU per draw 15.5 ms with it, 9.2 without, same as normal play). Its pipelines are kept here.
  static const uint64_t kRestFilterPs = 0xa7684d2416cff1a1ull;
  static std::atomic<void*> restPso[4] = {}; static std::atomic<int> restN{0};
  using CgpFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, const D3D12_GRAPHICS_PIPELINE_STATE_DESC*, REFIID, void**);
  static CgpFn oCgp;
  static uint64_t HashOf(const void* code, size_t n) {
    if (!code || n < 20) return 0; uint64_t h; memcpy(&h, (const uint8_t*)code + 4, 8);
    if (h) return h; h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) { h ^= ((const uint8_t*)code)[i]; h *= 1099511628211ull; } return h; }
  static HRESULT STDMETHODCALLTYPE HCgp(ID3D12Device* d, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* desc, REFIID riid, void** out) {
    HRESULT hr = oCgp(d, desc, riid, out);
    if (SUCCEEDED(hr) && out && *out && desc) { uint64_t h = HashOf(desc->PS.pShaderBytecode, desc->PS.BytecodeLength); std::lock_guard<std::mutex> lk(mx); ps[*out] = h; made++;
      if (h == kRestFilterPs && restN < 4) { restPso[restN++] = *out; Log("REST filter pipeline made (%d)", restN.load()); } }
    return hr; }
  static uint64_t Of(void* p) { if (!p) return 0; std::lock_guard<std::mutex> lk(mx); auto it = ps.find(p); return it == ps.end() ? 0 : it->second; }
  using CreateDevFn = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
  static CreateDevFn oCreateDev;
  static HRESULT WINAPI HCreateDev(IUnknown* a, D3D_FEATURE_LEVEL f, REFIID r, void** out) {
    HRESULT hr = oCreateDev(a, f, r, out);
    static bool done = false;
    if (SUCCEEDED(hr) && out && *out && !done) { done = true; ID3D12Device* dev = nullptr;
      if (SUCCEEDED(((IUnknown*)*out)->QueryInterface(__uuidof(ID3D12Device), (void**)&dev))) { void** vt = *(void***)dev;
        MH_STATUS st = MH_CreateHook(vt[10], (void*)HCgp, (void**)&oCgp); if (st == MH_OK) st = MH_EnableHook(vt[10]);
        Log("HOOKED device CreateGraphicsPipelineState %s (pixel shader ids)", MH_StatusToString(st));
        ID3D12CommandAllocator* al = nullptr; ID3D12GraphicsCommandList* cl = nullptr;  // draw hooks (rest screen filter)
        if (SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&al)) &&
            SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&cl))) dg::HookAll(cl);
        if (cl) cl->Release(); if (al) al->Release();
        dev->Release(); } }
    return hr; }
  static void HookCreate() {
    HMODULE m = LoadLibraryW(L"d3d12.dll"); void* t = m ? (void*)GetProcAddress(m, "D3D12CreateDevice") : nullptr;
    MH_STATUS st = t ? MH_CreateHook(t, (void*)HCreateDev, (void**)&oCreateDev) : MH_ERROR_FUNCTION_NOT_FOUND; if (st == MH_OK) st = MH_EnableHook(t);
    Log("HOOKED D3D12CreateDevice %s", MH_StatusToString(st)); }
}
// Lab `drawgpu <node>`: inside that node of the `nodegpu` capture, a timestamp before every draw and dispatch, with its
// arguments, pipeline and viewport, to see what inside a costly pass costs (rest screen, 2026-12-04).
namespace dg { static ID3D12QueryHeap* heap; static ID3D12Resource* rb; static const int kN = 16384; static std::atomic<int> node{-1};
  static std::atomic<ID3D12GraphicsCommandList*> list{nullptr}; static int n = 0; static bool hooked = false;
  struct Rec { char kind; uint32_t a, b, c; void* pso; float vw, vh; }; static Rec rec[kN]; static void* pso = nullptr; static float vw = 0, vh = 0;
  using DrawFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, UINT, UINT, UINT);
  using DrawIdxFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, UINT, UINT, INT, UINT);
  using DispFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, UINT, UINT);
  using PsoFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, ID3D12PipelineState*);
  using VpFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, const D3D12_VIEWPORT*);
  using EiFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, ID3D12CommandSignature*, UINT, ID3D12Resource*, UINT64, ID3D12Resource*, UINT64);
  static DrawFn oDraw; static DrawIdxFn oDrawIdx; static DispFn oDisp; static PsoFn oPso; static VpFn oVp; static EiFn oEi;
  static std::atomic<bool> on{false}; static std::atomic<int> an{0}; static thread_local void* tpso = nullptr; static thread_local float tvw = 0, tvh = 0;
  static void* recList[kN]; static uint32_t recTid[kN];
  static void Mark(ID3D12GraphicsCommandList* l, char k, uint32_t a, uint32_t b, uint32_t c) {
    if (!on.load()) return; int i = an.fetch_add(1); if (i >= kN) return;
    l->EndQuery(heap, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)i); rec[i] = {k, a, b, c, tpso, tvw, tvh}; recList[i] = l; recTid[i] = GetCurrentThreadId(); }
  static void STDMETHODCALLTYPE HDraw(ID3D12GraphicsCommandList* l, UINT a, UINT b, UINT c, UINT d) { Mark(l, 'D', a, b, c); oDraw(l, a, b, c, d); }
  static std::atomic<uint64_t> skipPs{0}; static thread_local bool tskip = false; static std::atomic<uint64_t> skipped{0};
  static void STDMETHODCALLTYPE HDrawIdx(ID3D12GraphicsCommandList* l, UINT a, UINT b, UINT c, INT d, UINT e) { if (tskip) { skipped++; return; } Mark(l, 'I', a, b, c); oDrawIdx(l, a, b, c, d, e); }
  static void STDMETHODCALLTYPE HDisp(ID3D12GraphicsCommandList* l, UINT a, UINT b, UINT c) { Mark(l, 'C', a, b, c); oDisp(l, a, b, c); }
  static void STDMETHODCALLTYPE HEi(ID3D12GraphicsCommandList* l, ID3D12CommandSignature* s, UINT m, ID3D12Resource* r, UINT64 o, ID3D12Resource* cr, UINT64 co) { Mark(l, 'X', m, 0, 0); oEi(l, s, m, r, o, cr, co); }
  static void STDMETHODCALLTYPE HPso(ID3D12GraphicsCommandList* l, ID3D12PipelineState* p) { tpso = p;
    tskip = (g_restFast.load() && p && (p == pso::restPso[0].load() || p == pso::restPso[1].load() || p == pso::restPso[2].load() || p == pso::restPso[3].load())) ||
            (skipPs.load() && pso::Of(p) == skipPs.load());
    oPso(l, p); }
  static void STDMETHODCALLTYPE HVp(ID3D12GraphicsCommandList* l, UINT k, const D3D12_VIEWPORT* v) { if (k && v) { tvw = v->Width; tvh = v->Height; } oVp(l, k, v); }
  static void HookAll(ID3D12GraphicsCommandList* l) {
    if (hooked) return; hooked = true; void** vt = *(void***)l; int ok = 0;
    struct { int i; void* d; void** o; } hs[] = {{12, (void*)HDraw, (void**)&oDraw}, {13, (void*)HDrawIdx, (void**)&oDrawIdx}, {14, (void*)HDisp, (void**)&oDisp},
      {25, (void*)HPso, (void**)&oPso}, {21, (void*)HVp, (void**)&oVp}, {59, (void*)HEi, (void**)&oEi}};
    for (auto& h : hs) if (MH_CreateHook(vt[h.i], h.d, h.o) == MH_OK && MH_EnableHook(vt[h.i]) == MH_OK) ok++;
    Log("LAB drawgpu hooked %d of 6 command list calls", ok); }
}
static void NodeGpuStamp(ID3D12GraphicsCommandList* list, uint64_t arg) {
    int i = (int)((arg >> 16) & 0xffff);
    if (!ng::heap) {
        ID3D12Device* dev = nullptr; if (FAILED(list->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return;
        D3D12_QUERY_HEAP_DESC hd{}; hd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; hd.Count = ng::kN;
        dev->CreateQueryHeap(&hd, __uuidof(ID3D12QueryHeap), (void**)&ng::heap);
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = ng::kN * 8; rd.Height = 1; rd.DepthOrArraySize = 1;
        rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&ng::rb);
        dev->Release(); if (!ng::heap || !ng::rb) return;
    }
    if (!dg::heap) {
        ID3D12Device* dev = nullptr; if (SUCCEEDED(list->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) {
        D3D12_QUERY_HEAP_DESC hd{}; hd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; hd.Count = dg::kN; dev->CreateQueryHeap(&hd, __uuidof(ID3D12QueryHeap), (void**)&dg::heap);
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = dg::kN * 8; rd.Height = 1; rd.DepthOrArraySize = 1;
        rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&dg::rb); dev->Release(); } }
    if (dg::node.load() >= 0 && dg::heap && dg::rb) {
        const int i0 = (int)((arg >> 16) & 0xffff);
        if (!(arg & 0x800) && i0 == 0) { dg::HookAll(list); dg::an = 0; dg::on = true; }
        if (arg & 0x800) dg::on = false; }
    if (arg & 0x800) { list->ResolveQueryData(ng::heap, D3D12_QUERY_TYPE_TIMESTAMP, 0, (UINT)i, ng::rb, 0); ng::state = 3; return; }
    if (i < ng::kN) { list->EndQuery(ng::heap, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)i); ng::listAt[i] = list; }
}
static void UiClearWhiteRaw(void** pair) {  // build 75: the target cleared to white for the second UI pass (3D picture already saved)
    auto* list = (ID3D12GraphicsCommandList*)pair[0];
    uint8_t* ctx = (uint8_t*)pair[1];
    int si = *(int*)(ctx + 0x24); if (si < 0) { c_uiCallbackFail++; return; }
    uint8_t* tex = *(uint8_t**)(*(uint8_t**)(ctx + 0x18) + si * 0x268 + 0x10); if (!tex) { c_uiCallbackFail++; return; }
    auto* res = *(ID3D12Resource**)(tex + 0x10); auto* statePtr = *(uint32_t**)(tex + 0x18);
    if (!res || !statePtr) { c_uiCallbackFail++; return; }
    static ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Device* dev = nullptr; if (FAILED(res->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return;
    if (!heap) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 1; dev->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void**)&heap); }
    if (heap) {
        D3D12_CPU_DESCRIPTOR_HANDLE h = heap->GetCPUDescriptorHandleForHeapStart(); dev->CreateRenderTargetView(res, nullptr, h);
        D3D12_RESOURCE_STATES st = (D3D12_RESOURCE_STATES)*statePtr;
        D3D12_RESOURCE_BARRIER c{}; c.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; c.Transition.pResource = res; c.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        c.Transition.StateBefore = st; c.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        if (st != D3D12_RESOURCE_STATE_RENDER_TARGET) list->ResourceBarrier(1, &c);
        const float white[4] = {1, 1, 1, 1}; list->ClearRenderTargetView(h, white, 0, nullptr);
        if (st != D3D12_RESOURCE_STATE_RENDER_TARGET) { std::swap(c.Transition.StateBefore, c.Transition.StateAfter); list->ResourceBarrier(1, &c); }
    }
    dev->Release();
}
static std::atomic<uint64_t> c_uiDualPasses{0};
static void __fastcall UiCopyCallback(void** pair, uint64_t arg) {
    __try { if (arg & 0xc00) { NodeGpuStamp((ID3D12GraphicsCommandList*)pair[0], arg); return; }
            if (arg & 0x200) { g_cmdEye = (arg & 0xff) == 0xff ? -1 : (int)(arg & 1); g_cmdVPSeq = (uint32_t)(arg >> 16); return; }
            g_cbFlags = (int)(arg & 0xf000);
            if (arg & 0x2000) { UiClearWhiteRaw(pair); return; }
            if (arg & 0x100) UiAfterRaw(pair, arg & 0xff); else { UiCopyRaw(pair, arg & 0xff); g_savedNo[arg & 1] = (uint32_t)(arg >> 16); } } __except (EXCEPTION_EXECUTE_HANDLER) { c_uiCallbackFail++; }
}
static bool WriteCallback(uint8_t* device, uint64_t arg) {
    uint32_t* w = *(uint32_t**)(device + 0x25d0);
    uint8_t* end = *(uint8_t**)(device + 0x25c8);
    if (!end || end - (uint8_t*)w < 256) { c_uiCallbackFail++; return false; }
    uint64_t fn = (uint64_t)&UiCopyCallback;
    w[0] = 0x5d;
    w[1] = 0x71; w[2] = (uint32_t)fn; w[3] = (uint32_t)(fn >> 32); w[4] = (uint32_t)arg; w[5] = (uint32_t)(arg >> 32);
    *(uint32_t**)(device + 0x25d0) = w + 6;
    return true;
}
#include "rebuild.inc"
#include "rebuild_gpu.inc"
#include "hist.inc"
// Menu row Performance > Stereo (build 47): Native (both eyes drawn every tick) or Rebuilt Stereo (one eye drawn per tick
// in turn, the other rebuilt from its depth). Saved (ini StereoMode), default Native.
// Test row "Rebuilt motion" (build 64): 0 the game's vectors, 1 object part doubled, 2 camera motion only, 3 the game's x2.
static int DevRbMotion() { return g_rbMvFixOn.load(); }
static void DevSetRbMotion(int v) { g_rbMvFixOn = v; g_rbObjScale = 2.0f; }
// Test row "Rebuilt outline" (build 71): 2 = own picture empty at this texel -> drawn eye (paired: box -0.6 to -0.8 points)
static int DevRbEdge() { return g_rbEdge.load(); }
static int DevRbEdgeCol() { return g_rbEdgeCol.load(); }
static void DevSetRbEdgeCol(int v) { g_rbEdgeCol = v; }
static void DevSetRbEdge(int v) { g_rbEdge = v; }
static void DevSetRbClose(int on) { g_rbCloseR = on ? 2 : 0; g_rbCloseMin = 8; }  // ghost 74g6: Test > Rebuilt hair fill (lab `rbclose r min` for other radii)
static float EyeScale() { return g_set.resolution * (1.f + g_rbMarginLaunch); }
static bool DevRebuilt() { return g_altEye && g_rbMode >= 2; }
static int DevRbFilter() { return g_rbFilter.load(); }
static void DevSetRbFilter(int v) { g_rbFilter = v; }
static void DevSetRebuilt(bool on) {
    bool have; { std::lock_guard<std::mutex> lk(g_rbMx); have = g_rbTag[0].res && g_rbTag[1].res; }
    if (on && !have && g_slState) *g_slState = 0;  // DLSS setup again, so its depth and motion tags are seen
    // Build 60: build 54's edit put its comment in front of the g_altEye line, so the row turned on the rebuild but not the
    // one-eye-per-tick drawing: the value stayed "Native" and nothing changed (Steve, build 59).
    g_rbMode = on ? 6 : 0;  // own held image first, moving things from the drawn eye, edges and gaps
    g_altEye = on ? 1 : 0; g_altHave[0] = g_altHave[1] = false;
    WritePrivateProfileStringW(L"Settings", L"StereoMode", on ? L"1" : L"0", (g_dir + L"\\WoLongVR.ini").c_str());
    Log("STEREO %s", on ? "Rebuilt Stereo" : "Native");
}
// Record side, window thread: callback words, then (HUD panel mode) the clear.
static bool InsertUiCopy(uint8_t* device, int eye, uint64_t flags = 0) {
    if (!device || !g_cbTableOk) return false;
    // Mode 2 from the very first frames crashed the game and the D3D11 driver at about 5 s (RigB, 2026-11-21, build 3,
    // both picture modes); switched on later by command it ran fine. So the split starts once the game has shown a steady
    // 3D scene, and stays on after that. Until then the eyes carry the UI as before.
    static bool armed = false;
    if (!armed) {
        if (g_presentsTotal < 600 || g_steady3d < 120) return false;
        armed = true;
        Log("HUD panel split armed at present %llu", (unsigned long long)g_presentsTotal.load());
    }
    int si = *(int*)(device + 0x2034);
    if (si < 0) return false;
    uint8_t* top = *(uint8_t**)(device + 0x2028) + si * 0x268;
    if (*(int*)top <= 0) return false;
    uint32_t no = ++g_drawNo;
    g_viewRing[no & 15] = g_drawViews;
    if (g_rbMode >= 2) RbNoteDraw(no);  // build 74g: this draw's rebuild matrices under its number
    if (!WriteCallback(device, (uint64_t)eye | flags | ((uint64_t)no << 16))) return false;
    return true;
}

// The UI-only draw keeps a list built from a trace of a normal eye draw (Fable's fourth pass): every run's effect on the
// device's target stack (device +0x2034) is recorded; at the final layout node (the layout run after the HDR output
// run) the pushers still open bind its target. Kept: containers, check-skip begin/end (always paired), those pushers
// and the runs after the layout node that pop them, the clear right before it, and the layout node. The scene target's
// pusher and the output node are a closed pair and are dropped together. Rebuilt whenever the run sequence changes.
static uint8_t* g_fogNode = nullptr;
static const size_t kVtFog = 0x29353a0;
static const size_t kVtLayout = 0x29655b0, kVtHdrOut = 0x2935250, kVtGraph = 0x2935650, kVtCompound = 0x29356f8,
                    kVtSkipBegin = 0x2935618, kVtSkipEnd = 0x2935688, kVtClear = 0x2955cb0;
struct RunRec { size_t vt; int before, after; };
static RunRec g_trace[1024]; static int g_traceN = 0; static bool g_tracing = false;
static std::vector<uint8_t> g_keep;     // per run index: 1 keep in the UI-only draw
static std::vector<size_t> g_keepShape; // vtable sequence the keep list was built for
static int g_finalLayout = -1;          // run index of the final layout node, -1 none
static int g_keepTail = 1;              // ini UiKeepTail
static int g_nodeIdx = 0;
// Lab (rest screen slowdown, Steve build 73): `nodelog` logs the left eye draw's node list (index:vtable rva) once;
// `nodeskip <rva hex> ...` skips nodes with those vtables in both eye draws (0 clears), to find a costly pass by GPU time.
static std::atomic<int> g_nodeLogReq{0};
static std::string g_nodeLogBuf;
static size_t g_skipVt[8] = {}; static std::atomic<int> g_skipN{0};
static uint64_t c_nodeSkipLab = 0;
static uint8_t* g_device = nullptr;
static int StackIdx() { return g_device ? *(int*)(g_device + 0x2034) : -2; }
static void BuildKeep() {
    int n = g_traceN, hdr = -1, lay = -1;
    // The last layout run that comes after an output run (runtime: ... 302 output, 303 clear, 304 layout, 305 copy colour,
    // 306 output, 307 check-skip end).
    for (int i = 0; i < n; i++) {
        if (g_trace[i].vt == kVtHdrOut) hdr = i;
        else if (g_trace[i].vt == kVtLayout && hdr >= 0) lay = i;
    }
    for (int i = lay - 1; i >= 0 && lay >= 0; i--) if (g_trace[i].vt == kVtHdrOut) { hdr = i; break; }
    g_keepShape.assign(n, 0);
    for (int i = 0; i < n; i++) g_keepShape[i] = g_trace[i].vt;
    g_keep.assign(n, 0);
    g_finalLayout = -1;
    if (lay < 0) {
        char tail[256] = {}; int at = 0;
        for (int i = n > 6 ? n - 6 : 0; i < n; i++) at += snprintf(tail + at, sizeof tail - at, " %d:exe+%zx(%d>%d)", i, g_trace[i].vt, g_trace[i].before, g_trace[i].after);
        Log("HUD no final layout node in this draw (%d runs, output node at %d), last runs%s: HUD stays in the eyes", n, hdr, tail);
        return;
    }
    std::vector<int> open;
    for (int i = 0; i < lay; i++) {
        int d = g_trace[i].after - g_trace[i].before;
        for (int k = 0; k < d; k++) open.push_back(i);
        for (int k = 0; k < -d && !open.empty(); k++) open.pop_back();
    }
    for (int i = 0; i < n; i++) {
        size_t vt = g_trace[i].vt;
        if (vt == kVtGraph || vt == kVtCompound || vt == kVtSkipBegin || vt == kVtSkipEnd) g_keep[i] = 1;
    }
    for (int o : open) g_keep[o] = 1;
    int toPop = (int)open.size();
    for (int i = lay + 1; i < n && toPop > 0; i++) { int d = g_trace[i].after - g_trace[i].before; if (d < 0) { g_keep[i] = 1; toPop += d; } }
    if (g_keepTail) for (int i = lay + 1; i < n; i++) g_keep[i] = 1;  // lab: the runs after the layout node (copy colour, second output)
    g_keep[lay] = 1;
    if (lay > 0 && g_trace[lay - 1].vt == kVtClear) g_keep[lay - 1] = 1;
    int kept = 0; for (auto k : g_keep) kept += k;
    char pushers[128] = {}; int at = 0;
    for (int o : open) at += snprintf(pushers + at, sizeof pushers - at, " %d(exe+%zx)", o, g_trace[o].vt);
    Log("HUD keep list: %d of %d runs, output node %d, final layout %d, open pushers%s, stack at layout %d", kept, n, hdr, lay, pushers, g_trace[lay].before);
    g_finalLayout = lay;
}
static uint64_t __fastcall H_nodeRun(uint8_t* entry, uint8_t* engine, uint32_t frameId, uint8_t* vd) {
    uint8_t* node = entry ? *(uint8_t**)(entry + 0x30) : nullptr;
    size_t vt = node ? Rva(*(void**)node) : 0;
    int idx = g_nodeIdx++;
    if (vt == kVtFog && node) g_fogNode = node;
    if (g_uiPhase != 2 && g_drawEye == 0 && g_nodeLogReq.load()) {
        if (idx == 0 && !g_nodeLogBuf.empty()) { Log("NODES left eye draw: %s", g_nodeLogBuf.c_str()); g_nodeLogBuf.clear(); g_nodeLogReq--; }
        if (g_nodeLogReq.load()) { char t[32]; snprintf(t, sizeof t, "%d:%zx ", idx, vt); g_nodeLogBuf += t; }
    }
    if (g_uiPhase != 2 && engine && ng::state.load() >= 1 && ng::state.load() <= 2) {
        uint8_t* rr = *(uint8_t**)(engine + 0xe0); uint8_t* device = rr ? *(uint8_t**)(rr + 0x18) : nullptr;
        if (device) {
            if (ng::state == 1 && g_drawEye == 0 && idx == 0) { ng::state = 2; ng::count = 0; }
            if (ng::state == 2 && g_drawEye == 0 && idx < ng::kN - 1) { ng::vt[idx] = vt; ng::count = idx + 1; WriteCallback(device, 0x400 | ((uint64_t)idx << 16)); }
            else if (ng::state == 2 && (g_drawEye != 0 || idx == 0)) {  // the left eye draw ended: last stamp, then resolve
                WriteCallback(device, 0x400 | ((uint64_t)ng::count << 16)); WriteCallback(device, 0x800 | ((uint64_t)(ng::count + 1) << 16)); ng::state = 4; }
        }
    }
    if (g_uiPhase != 2 && (g_drawEye == 0 || g_drawEye == 1)) { const int sn = g_skipN.load(); for (int i = 0; i < sn; i++) if (vt == g_skipVt[i]) { c_nodeSkipLab++; return 0; } }
    static bool sawOutput = false;
    if (idx == 0) sawOutput = false;
    if (vt == kVtHdrOut) sawOutput = true;
    if (g_hudPanel && vt == kVtLayout && sawOutput && g_vrOn && (g_drawEye == 0 || g_drawEye == 1) && engine) {
        uint8_t* rr = *(uint8_t**)(engine + 0xe0);
        uint8_t* device = rr ? *(uint8_t**)(rr + 0x18) : nullptr;
        const bool dual = g_uiDual.load() && g_altEye && g_hudPanel >= 2 && g_hudWhite;
        const uint64_t fl = !dual ? 0 : g_drawEye == 0 ? 0x1000 : 0x9000;  // left: black then white; right: black, no HUD picture
        if (InsertUiCopy(device, g_drawEye, fl)) {
            sawOutput = false;  // once per draw
            uint64_t r = o_nodeRun(entry, engine, frameId, vd);
            if (g_hudPanel >= 2) WriteCallback(device, (uint64_t)g_drawEye | 0x100 | fl);
            if (dual && g_drawEye == 0) {  // build 75: the same UI again over white, from the same draw
                WriteCallback(device, (uint64_t)g_drawEye | 0x2000);
                o_nodeRun(entry, engine, frameId, vd);
                WriteCallback(device, (uint64_t)g_drawEye | 0x100 | 0x4000);
                c_uiDualPasses++;
            }
            return r;
        }
    }
    if (g_uiPhase == 2) {
        if (idx >= (int)g_keep.size() || !g_keep[idx] || (idx < (int)g_keepShape.size() && g_keepShape[idx] != vt)) { c_nodesSkipped++; return 0; }
        return o_nodeRun(entry, engine, frameId, vd);
    }
    if (g_uiPhase == 1 && idx == g_finalLayout && vt == kVtLayout) {  // eyes: no HUD
        c_uiSkipped++;
        if (g_tracing && g_traceN < 1024) { int b = StackIdx(); g_trace[g_traceN++] = {vt, b, b}; }
        return 0;
    }
    if (!g_tracing) return o_nodeRun(entry, engine, frameId, vd);
    int before = StackIdx();
    uint64_t r = o_nodeRun(entry, engine, frameId, vd);
    if (g_traceN < 1024) g_trace[g_traceN++] = {vt, before, StackIdx()};
    return r;
}
// The app's draw-after-node function (exe+e8960) copies the current target after the "PE" node; with no target bound
// in the UI-only draw it faulted (exe+162fd62). It is not called during that draw.
using AfterFn = uint64_t(__fastcall*)(void*, void*, void*, void*);
static AfterFn o_after;
static uint64_t __fastcall H_after(void* a, void* b, void* c, void* d) {
    if (g_uiPhase == 2) return 0;
    return o_after(a, b, c, d);
}

using ExecFn = uint64_t(__fastcall*)(void*, void*, void*, uint32_t, uint8_t*);
static ExecFn o_exec;
// GPU occlusion culling (seventh pass): its result comes from one eye's draw and culls both eyes on the next tick, so
// scenery blinks (Steve, build 6, main menu). The game's own off path: GpuCulling update called with r8b = 1.
// Ini GpuCull (0 off while VR runs, the default; 1 the game's own), lab `gpucull`.
static std::atomic<int> g_gpuCull{0};
static uint8_t* g_gpuCullEnable = nullptr;   // exe+2f609c0, 1 = live this tick
using GpuCullUpdFn = void(__fastcall*)(void*, void*, uint8_t);
static GpuCullUpdFn o_gpuCullUpd;
static std::atomic<uint64_t> c_gpuCullOff{0};
// Build 95 probe (lab only, 2026-12-09, culling thread): what drops objects, and the distance lever.
// CULL_OBJECT exe+194c400 (seventh pass): 1 = dropped, out reason 0 frustum, 1 CPU occluder, 2 GPU result.
// Model LOD option (exe+4141f80: 0 HIGH, 1 NORMAL, 2 LOW) scales squared LOD distances by 2.25 / 1 / 0.5625 (or 0.25),
// read live at each use (exe+626248 character LOD, exe+e09dd2 per-object show/fade distance).
// lodplane F: the culling frustum's plane at +0x40 (the one exe+16b9d60 measures model LOD depth from) scaled by 1/F,
// so model LOD depth reads F times nearer; inside/outside tests keep their sign.
using CullObjFn = uint8_t(__fastcall*)(uint8_t*, void*, int, void*, int*);
static CullObjFn o_cullObj = nullptr;
static std::atomic<uint64_t> c_cullCalls{0}, c_cullDrop[4]{};
static std::atomic<float> g_lodPlane{1.f};
static uint8_t __fastcall H_cullObj(uint8_t* rec, void* bounds, int type, void* h, int* why) {
    int w = 3; uint8_t r = o_cullObj(rec, bounds, type, h, &w);
    if (why) *why = w;
    c_cullCalls++; if (r) c_cullDrop[w & 3]++;
    return r;
}
// Build 95 (Steve 2026-12-09: Model LOD was already High, wants more): the Model LOD High factor (2.25 on squared
// distances = 1.5x distance) is a shared constant read rip-relative at two places: character LOD (exe+626259, xmm3) and
// the per-object show/fade distance (exe+e09de2, xmm4). Those two loads are pointed at the mod's own float, a page
// allocated within 2 GB of the exe, holding 2.25 x K squared (K = extra draw distance on top of High).
static float* g_drawDistF = nullptr;
static std::atomic<float> g_drawDistK{1.f};
static void DrawDistSet(float k) {
    if (k < 0.05f || k > 8.f) k = 1.f;
    g_drawDistK = k; if (g_drawDistF) *(volatile float*)g_drawDistF = 2.25f * k * k;
}
static int DrawDistPatch(uint8_t* load) {  // load = F3 0F 10 xx disp32 (movss xmmN, [rip+disp32])
    if (!load || load[0] != 0xF3 || load[1] != 0x0F || load[2] != 0x10) return 0;
    int32_t* d = (int32_t*)(load + 4); const float* cur = (const float*)(load + 8 + *d);
    if (*cur != 2.25f) return 0;
    intptr_t rel = (intptr_t)((uint8_t*)g_drawDistF - (load + 8));
    if (rel > INT32_MAX || rel < INT32_MIN) return 0;
    DWORD op; if (!VirtualProtect(d, 4, PAGE_EXECUTE_READWRITE, &op)) return 0;
    *d = (int32_t)rel; VirtualProtect(d, 4, op, &op); FlushInstructionCache(GetCurrentProcess(), d, 4);
    return 1;
}
static void DrawDistInstall(uint8_t* charSite, uint8_t* objSite) {
    for (uintptr_t a = ((uintptr_t)g_base & ~0xffffull) - 0x10000; a > (uintptr_t)g_base - 0x70000000ull && !g_drawDistF; a -= 0x10000)
        g_drawDistF = (float*)VirtualAlloc((void*)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!g_drawDistF) { Log("DRAWDIST no page near the exe"); return; }
    DrawDistSet(g_drawDistK.load());
    int a = DrawDistPatch(charSite ? charSite + 0x11 : nullptr), b = DrawDistPatch(objSite ? objSite + 0x10 : nullptr);
    Log("DRAWDIST page %p, character LOD %s, object show distance %s, x%.2f on High", (void*)g_drawDistF, a ? "patched" : "NOT patched", b ? "patched" : "NOT patched", g_drawDistK.load());
}
// Build 96 (Steve 2026-12-09: wants the game's dark-corner vignette off). The game calls it limb darkening: the
// composite shader parameter "LimbDarkenningLinFade" (-1 = off) is written every frame by two setters on the same
// post-process object: exe+1b65240 (obj, enable: writes obj+0x70 when enabled and above 0, else -1) and exe+1b65d60
// (obj, value: keeps it in obj+0x70 and writes it). Both write the parameter record at [obj+0xb00]+0x10. Hooked:
// after the game's write, with the Vignette setting off, the record gets -1. Live; the game's own value is untouched.
// Found 2026-12-09 with the PARAM_FIND probe (names) and a hardware write watch on the record (both lab only).
using LimbEnFn = void(__fastcall*)(uint8_t*, bool);
using LimbValFn = void(__fastcall*)(uint8_t*, float);
static LimbEnFn o_limbEn = nullptr; static LimbValFn o_limbVal = nullptr;
static std::atomic<bool> g_vigOff{false};
static std::atomic<float> g_vigGame{-2.f};
static std::atomic<uint64_t> c_vigCalls{0}, c_vigOver{0};
static void VigOver(uint8_t* o, float wrote) {
    g_vigGame = wrote; c_vigCalls++;
    if (!g_vigOff.load() || !o) return;
    uint8_t* rec = *(uint8_t**)(o + 0xb00);
    if (rec && *(volatile float*)(rec + 0x10) == wrote) { *(volatile float*)(rec + 0x10) = -1.f; c_vigOver++; }
}
static void __fastcall H_limbEn(uint8_t* o, bool en) {
    o_limbEn(o, en);
    float v = *(float*)(o + 0x70); VigOver(o, (en && v > 0.f) ? v : -1.f);
}
static void __fastcall H_limbVal(uint8_t* o, float v) { o_limbVal(o, v); VigOver(o, v); }
static void VigInstall(uint8_t* en, uint8_t* val) {
    int ok = 0;
    if (en && val && MH_CreateHook(en, (void*)H_limbEn, (void**)&o_limbEn) == MH_OK && MH_CreateHook(val, (void*)H_limbVal, (void**)&o_limbVal) == MH_OK
        && MH_EnableHook(en) == MH_OK && MH_EnableHook(val) == MH_OK) ok = 1;
    Log("VIGNETTE limb darkening setters %s", ok ? "hooked" : "NOT hooked (Vignette row does nothing)");
}
// Lab probe (ShaftProbe=1): the post-effect constant setup exe+199afe0 (5th argument = post-effect state; +0x117c
// SunProjPos vec4 that becomes vLightShaftLightPos). Logs the state pointer and the last SunProjPos per 5 s.
using PfxFn = uint64_t(__fastcall*)(void*, void*, void*, void*, uint8_t*, void*, void*, void*);
static PfxFn o_pfx = nullptr; static std::atomic<uint8_t*> g_pfxState{nullptr}; static std::atomic<uint64_t> c_pfx{0};
static uint64_t __fastcall H_pfx(void* a, void* b, void* c, void* d, uint8_t* st, void* f, void* g, void* h) {
    c_pfx++; if (st) g_pfxState = st;
    return o_pfx(a, b, c, d, st, f, g, h);
}
// Lab probe (LightProbe=1): the frustum test exe+1652350 as called by light culling (return to exe+1a0079e). Counts
// light tests and drops per 5 s; lab `lightpass 1` makes every light pass the frustum test (A/B for edge pop).
using FrustTestFn = bool(__fastcall*)(void*, void*);
static FrustTestFn o_frustTest = nullptr;
static std::atomic<int> g_lightPass{0}; static std::atomic<uint64_t> c_lightTest{0}, c_lightDrop{0};
static bool __fastcall H_frustTest(void* shape, void* fr) {
    bool r = o_frustTest(shape, fr);
    if ((uint8_t*)_ReturnAddress() == g_base + 0x1a0079e) {
        c_lightTest++; if (!r) { c_lightDrop++; if (g_lightPass.load()) return true; }
    }
    return r;
}
// Lab probe (ParamProbe=1): the shader parameter lookup by name exe+1761ea0 (rcx table, rdx name). Logs each caller
// that asks for a name with "ignet" in it, with the value the record holds (+0x10).
using ParamFindFn = uint8_t*(__fastcall*)(void*, const char*);
static ParamFindFn o_paramFind = nullptr;
static std::atomic<uint64_t> c_paramFind{0}, c_paramVig{0};
static std::mutex g_paramMx; static std::map<uintptr_t, int> g_paramSeen;
static uint8_t* __fastcall H_paramFind(void* t, const char* name) {
    uint8_t* r = o_paramFind(t, name); c_paramFind++;
    if (name && r) {
        if (strstr(name, "ignet")) c_paramVig++;
        uintptr_t ra = (uintptr_t)name;
        std::lock_guard<std::mutex> g(g_paramMx);
        if (g_paramSeen.size() < 600 && g_paramSeen.emplace(ra, 1).second)
            Log("PARAMFIND %s from exe+%zx table %p record %p value %.4f", name, Rva((uint8_t*)ra), t, r, r ? *(float*)(r + 0x10) : -9.f);
    }
    return r;
}
// LOD pick exe+1bca9c0 (rcx set, edx 0/1, r8 model, xmm3 distance, two out pointers on the stack): every model LOD choice
// seen from CULL_OBJECT's caller and 4 other systems. Lab `lodscale K`: the distance handed in is divided by K.
using LodSelFn = uint64_t(__fastcall*)(void*, int, void*, float, void*, void*);
static LodSelFn o_lodSel = nullptr;
static std::atomic<float> g_lodScale{1.f};
static std::atomic<uint64_t> c_lodSel{0};
static uint64_t __fastcall H_lodSel(void* a, int b, void* m, float dist, void* o1, void* o2) {
    c_lodSel++; float k = g_lodScale.load();
    return o_lodSel(a, b, m, k != 1.f ? dist / k : dist, o1, o2);
}
// Lab probe: the per-object quality step exe+e09850 (rcx = object): after it, +0x204 = 0 far, 1 middle, 2 near
// (WoLongFix's "Improve LOD" forces near here); +0x1fc / +0x200 = its two distances. Counted per 5 s.
using QualStepFn = void(__fastcall*)(uint8_t*, void*);
static QualStepFn o_qualStep = nullptr;
static std::atomic<uint64_t> c_qual[4]{}; static std::atomic<float> g_qualNearMax{0}, g_qualFarMax{0};
static void __fastcall H_qualStep(uint8_t* o, void* ctx) {
    o_qualStep(o, ctx);
    uint8_t st = o[0x204]; c_qual[st < 3 ? st : 3]++;
    float a = *(float*)(o + 0x1fc), b = *(float*)(o + 0x200);
    if (a > g_qualNearMax.load()) g_qualNearMax = a; if (b > g_qualFarMax.load()) g_qualFarMax = b;
}
// Lab probe (lights and shadows, 2026-12-09): the frame camera record's primitive list (+0x26e0 pointers, +0x26e8 capacity,
// +0x26ec count, filled lock-free by model and light registration exe+1c06570; full = the entry is dropped). Sampled
// from the previous tick's slot-0 record at the next constructor call.
static std::atomic<void*> g_primRec{nullptr};
static std::atomic<uint32_t> g_primMax{0}, g_primCap{0}; static std::atomic<uint64_t> c_primFull{0}, c_primTicks{0};
static void PrimListNote(void* rec) { g_primRec = rec; }
static void PrimListSample() {
    uint8_t* r = (uint8_t*)g_primRec.exchange(nullptr); if (!r) return;
    uint32_t v[2]; if (!SafeRead(r + 0x26e8, v, 8)) return;
    uint32_t cap = v[0], n = v[1]; if (cap == 0 || cap > 10000000) return;
    c_primTicks++; g_primCap = cap; if (n > g_primMax.load()) g_primMax = n; if (n >= cap) c_primFull++;
}
static void VigApplySetting() { g_vigOff = g_set.vignette == 0; }
static void SideViewApplySetting() { static const float k[4] = {0.f, 90.f, 120.f, 140.f}; g_sideDeg = k[g_set.sideView & 3]; }
// One camera's FOV field: remember the game's value, write ours while wanted, put the game's back when not.
static void FovSlotApply(FovSlot& s, uint8_t* obj, int off, float want) {
    if (obj != s.obj) { s.obj = obj; s.wrote = 0.f; }  // a new camera object holds the game's value
    if (!obj) return;
    float* f = (float*)(obj + off);
    if (want > 0.f) {
        if (*f != s.wrote) s.orig = *f;
        if (*f != want) { *f = want; c_sideWrites++; }
        s.wrote = want;
    } else if (s.wrote != 0.f) {
        if (*f == s.wrote) { *f = s.orig; c_sideWrites++; }
        s.wrote = 0.f;
    }
}
// Build 100: the game's own "is this thing on screen" test (exe+15aeed0, rcx object, rdx camera, r8; returns al) copies
// the gameplay camera (0x150 bytes: +0x28 near, +0x2c far, +0x30 vertical FOV radians, +0x34 aspect), builds a frustum
// and tests the bounds. Called about 10 times a tick at the camp, from exe+e29fb7, +15c2b8b, +15c3702. The lock-on and
// name labels use the camera elsewhere, so widening only this test's copy keeps characters drawn without moving them.
using VisFn = uint64_t(__fastcall*)(void*, uint8_t*, void*);
static VisFn o_vis = nullptr;
static std::atomic<float> g_visRad{0.f};   // wanted vertical FOV for the test, radians, 0 = the game's
static std::atomic<uint64_t> c_vis{0}, c_visWide{0};
static uint64_t __fastcall H_vis(void* a, uint8_t* cam, void* c) {
    c_vis++;
    const float w = g_visRad.load();
    if (w > 0.f && cam) {
        alignas(16) uint8_t cp[0x200];
        memcpy(cp, cam, sizeof cp);
        const float f = *(float*)(cp + 0x30);
        if (f > 0.1f && f < w) { *(float*)(cp + 0x30) = w; c_visWide++; return o_vis(a, cp, c); }
    }
    return o_vis(a, cam, c);
}
// Lab (2026-12-10): exe+13742b0 builds a camera from the main camera block (global exe+3118b50 -> block, +0x30 FOV in
// radians) about 3 times a tick. Lab `uinarrow 1`: while the Side view fix is on, this function sees the game's own FOV.
using CamUseFn = uint64_t(__fastcall*)(void*, void*, void*, void*);
static CamUseFn o_camUse = nullptr;
static uint8_t** g_mainCamPtr = nullptr;
static std::atomic<int> g_uiNarrow{1};  // build 100: on (labels and lock-on marks keep the game's FOV)
static std::atomic<uint64_t> c_camUse{0}, c_camUseNarrow{0};
static uint64_t __fastcall H_camUse(void* a, void* b, void* c, void* d) {
    c_camUse++;
    uint8_t* blk = (g_uiNarrow.load() && g_mainCamPtr && g_fovSlot[0].wrote > 0.f) ? *g_mainCamPtr : nullptr;
    if (!blk) return o_camUse(a, b, c, d);
    float* f = (float*)(blk + 0x30); const float keep = *f, o = g_fovSlot[0].orig * 0.01745329f;
    if (!(o > 0.1f && keep > o)) return o_camUse(a, b, c, d);
    *f = o; c_camUseNarrow++;
    uint64_t r = o_camUse(a, b, c, d);
    *f = keep;
    return r;
}
static void SideViewTick() {  // FRAMECAM_CTOR call 0, once a frame
    if (!g_camMgr) return;
    const float want = (g_vrOn.load() && !g_cinemaNow.load()) ? g_sideDeg.load() : 0.f;
    if (want == 0.f && g_fovSlot[0].wrote == 0.f && g_fovSlot[1].wrote == 0.f) return;
    __try {
        uint8_t* mgr = *g_camMgr;
        uint8_t* fc = mgr ? *(uint8_t**)(mgr + 0x70) : nullptr;
        uint8_t* lc = mgr ? *(uint8_t**)(mgr + 0x80) : nullptr;
        FovSlotApply(g_fovSlot[0], fc, 0x38, want);
        FovSlotApply(g_fovSlot[1], lc, 0x34, want);
        if (want > 0.f) c_sideFrames++;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_fovSlot[0] = FovSlot{}; g_fovSlot[1] = FovSlot{}; }
}
static void DrawDistApplySetting() { static const float k[5] = {1.f, 1.5f, 2.f, 3.f, 8.f}; DrawDistSet(k[g_set.drawDist < 5 ? g_set.drawDist : 2]); }
static void LodPlaneApply(uint8_t* rec) {
    float f = g_lodPlane.load(); if (!rec || f == 1.f || f <= 0.f) return;
    float* pl = (float*)(rec + 0x25d0 + 0x40); for (int i = 0; i < 4; i++) pl[i] /= f;
}
static void __fastcall H_gpuCullUpd(void* obj, void* ctx, uint8_t off) {
    if (!g_gpuCull && g_vrOn) { if (!off) c_gpuCullOff++; off = 1; }
    o_gpuCullUpd(obj, ctx, off);
}
// Rubber band check (seventh pass): yaw of the game's camera per pair, and the packet byte that picks the velocity pass's
// previous camera (+0x256: 0 = last tick, else two ticks ago). Lab `yawlog <n>` logs the next n pairs.
static std::atomic<int> g_yawLog{0};
static std::atomic<uint64_t> c_pkt256[2];
// Eighth pass fixes (build 12), ini Fix8 / lab `fix8` bits: 1 effect list lock (fires from the same tick in both eyes),
// 2 exposure written back once per tick (right eye only), 4 volumetric fog history swapped back after the left eye,
// 8 hair stepped once per tick (left eye only).
// Bits 1 and 32 (locks that make the update side wait for the pair) are off by default since build 18: when the pair
// took longer than a tick (RigA, about 60 pairs a second) every shadow fit waited, the game ticked only once per pair
// and ran at 0.68 to 0.83 speed (Steve's build 17 log, "slow motion"). Never block the game's update on the render.
static int g_fix8 = 30;
static std::timed_mutex g_effLock;
static std::atomic<int> g_effWaiting{0};
static std::atomic<bool> g_inPair{false};
static std::atomic<uint64_t> c_effBeginInPair{0}, c_effBegin{0}, c_effLockTimeout{0}, c_expoSkipped{0}, c_fogSwapped{0}, c_hairZeroed{0};
static thread_local bool t_effHeld = false;
using Gen6Fn = uint64_t(__fastcall*)(void*, void*, void*, void*, void*, void*);
static Gen6Fn o_effBegin, o_effEnd;
// Ninth pass: effects are drawn with the camera stored in their display list entry (+0xf0, a 0x150-byte camera body like
// record +0x10), made once per tick from the culling camera: no parallax, fires in the wrong place in both eyes (RigB
// 2026-11-26: flame fixed on screen while the pole beside it moved 25 px). The lists are remembered at begin and each
// eye's camera is written into the entry before that eye's draw (Fix8 bit 16).
static uint8_t* g_effLists[32]; static std::atomic<int> g_effListN{0};
static uint8_t* g_effArrSeen[32]; static bool g_effArrOk[32];
static std::atomic<uint64_t> c_effCamWrites{0};
// Build 76: lists are kept with the time they last began, and only lists seen in the last second get the eye camera.
// Before, the first 32 lists were kept for good: after Theater, title and Continue the new level's lists did not fit,
// so its fires and torches lost their parallax again (Steve, build 75), and stale lists were still written.
static std::atomic<uint64_t> g_effSeenMs[32];
static std::atomic<uint64_t> c_effReplaced{0};
static void EffRemember(uint8_t* list) {
    const uint64_t now = GetTickCount64();
    int n = g_effListN.load();
    for (int i = 0; i < n; i++) if (g_effLists[i] == list) { g_effSeenMs[i] = now; return; }
    int slot = n;
    if (n >= 32) {
        slot = 0;
        for (int i = 1; i < 32; i++) if (g_effSeenMs[i].load() < g_effSeenMs[slot].load()) slot = i;
        if (now - g_effSeenMs[slot].load() < 1000) return;  // all 32 in use this second: keep them
        c_effReplaced++;
    }
    g_effSeenMs[slot] = 0;
    g_effArrSeen[slot] = nullptr;
    g_effLists[slot] = list;
    g_effSeenMs[slot] = now;
    if (slot == n) g_effListN = n + 1;
}
static int EffActive() {
    const uint64_t now = GetTickCount64(); int n = g_effListN.load(), a = 0;
    for (int i = 0; i < n; i++) if (now - g_effSeenMs[i].load() < 1000) a++;
    return a;
}
static void EffEyeCamera(const uint8_t* rec) {
    int n = g_effListN.load();
    const uint64_t now = GetTickCount64();
    for (int i = 0; i < n; i++) {
        if (now - g_effSeenMs[i].load() >= 1000) continue;  // not begun in the last second: stale (old level, title, Theater)
        uint8_t* list = g_effLists[i];
        __try {
            uint8_t* arr = *(uint8_t**)(list + 0x50);
            int idx = *(int*)(list + 0x4c), ring = *(int*)(list + 0x40);
            if (!arr || idx < 0 || idx >= ring || ring > 64) continue;
            uint8_t* dst = arr + (size_t)idx * 0x2a0 + 0xf0;
            // A list can point at read-only defaults while a level loads (RigB 2026-11-26). The check is cached per entry
            // array: VirtualQuery for every list and eye cost 5.7 ms a pair on the game's window thread (RigB build 24).
            if (g_effArrSeen[i] != arr) {
                MEMORY_BASIC_INFORMATION mbi;
                g_effArrOk[i] = VirtualQuery(arr, &mbi, sizeof mbi) && mbi.State == MEM_COMMIT && (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) &&
                                (uint8_t*)mbi.BaseAddress + mbi.RegionSize >= arr + (size_t)ring * 0x2a0;
                g_effArrSeen[i] = arr;
            }
            if (!g_effArrOk[i]) continue;
            memcpy(dst, rec + 0x10, 0x150);
            c_effCamWrites++;
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
}
static uint64_t __fastcall H_effBegin(void* a, void* b, void* c, void* d, void* e, void* f) {
    c_effBegin++;
    if (a) EffRemember((uint8_t*)a);
    if (g_inPair) c_effBeginInPair++;
    if (g_fix8 & 1) {
        g_effWaiting++;
        bool got = g_effLock.try_lock_for(std::chrono::milliseconds(60));
        g_effWaiting--;
        if (!got) c_effLockTimeout++;
        t_effHeld = got;
    }
    uint64_t r = o_effBegin(a, b, c, d, e, f);
    if (t_effHeld && !(r & 0xff)) { t_effHeld = false; g_effLock.unlock(); }
    return r;
}
static uint64_t __fastcall H_effEnd(void* a, void* b, void* c, void* d, void* e, void* f) {
    uint64_t r = o_effEnd(a, b, c, d, e, f);
    if (t_effHeld) { t_effHeld = false; g_effLock.unlock(); }
    return r;
}
// Tenth pass: the shadow cascades are fitted once per tick on the update side (exe+1bbc960 per camera slot) into one
// shared shadow mapper that the draw reads at draw time, so a refit for the next tick between the left and the right
// draw gives the eyes different shadows. The fit goes under the same pair lock as the effect lists (Fix8 bit 32).
static Gen6Fn o_shadowFit;
static std::atomic<int> g_shadowFlat{0};
static std::atomic<uint64_t> c_shadowFlat{0};
static std::atomic<uint64_t> c_shadowFit{0}, c_shadowFitInPair{0};
static uint64_t __fastcall H_shadowFit(void* a, void* b, void* c, void* d, void* e, void* f) {
    c_shadowFit++;
    if (g_inPair) c_shadowFitInPair++;
    bool held = false;
    if ((g_fix8 & 32) && !t_effHeld) {
        g_effWaiting++;
        held = g_effLock.try_lock_for(std::chrono::milliseconds(60));
        g_effWaiting--;
        if (!held) c_effLockTimeout++;
    }
    // Test (build 27): fit the shadow cascades with the game's own flat lens instead of the wide culling lens. Steve's
    // snapshots show a straight hard edge a few metres ahead where the cliff shadow ends: a cascade boundary.
    alignas(16) uint8_t keep[0x150]; bool swapped = false;
    if (g_shadowFlat && a) {
        uint8_t* rec = (uint8_t*)a;
        std::lock_guard<std::mutex> lk(g_tagMx);
        for (int k = 1; k <= 8; k++) {
            RecViews& t = g_recViews[(g_recAt - k) & 7];
            if (t.rec == rec && t.gfov > 0.1f) {
                memcpy(keep, rec + 0x10, sizeof keep);
                memcpy(rec + 0xc0, t.gproj, 64); *(float*)(rec + 0x148) = t.gfov; *(float*)(rec + 0x14c) = t.gasp;
                if (g_camUpdate) g_camUpdate(rec, true, false);
                swapped = true; c_shadowFlat++;
                break;
            }
        }
    }
    uint64_t r = o_shadowFit(a, b, c, d, e, f);
    if (swapped) { memcpy((uint8_t*)a + 0x10, keep, sizeof keep); }
    if (held) g_effLock.unlock();
    return r;
}
using GetterFn = void*(__fastcall*)(void*);
static GetterFn o_expoGet;
static void* __fastcall H_expoWriteback(void* ctx) {
    if ((g_fix8 & 2) && g_vrOn && g_drawOrder == 0 && !g_altEye) { c_expoSkipped++; return nullptr; }
    return o_expoGet(ctx);
}
using HairFn = uint64_t(__fastcall*)(void*, void*, float, void*);
static HairFn o_hair;
static uint64_t __fastcall H_hair(void* vd, void* engine, float dt, void* d) {
    if ((g_fix8 & 8) && g_vrOn && g_drawOrder == 1) { c_hairZeroed++; dt = 0.f; }
    return o_hair(vd, engine, dt, d);
}
static void FogSwapBack() {
    if (!(g_fix8 & 4) || !g_fogNode) return;
    uint8_t* obj = *(uint8_t**)(g_fogNode + 0xaa8);
    if (!obj) return;
    std::swap(*(void**)(obj + 0x60), *(void**)(obj + 0x68));
    c_fogSwapped++;
}
static void HeadYawPitch(const wxr::Views& v, float* yaw, float* pitch) {
    const float* q = v.rot[0];  // recentered head orientation (left eye; both turn together)
    float x = 0, y = 0, z = -1, tx = 2 * (q[1] * z - q[2] * y), ty = 2 * (q[2] * x - q[0] * z), tz = 2 * (q[0] * y - q[1] * x);
    float fx = x + q[3] * tx + (q[1] * tz - q[2] * ty), fy = y + q[3] * ty + (q[2] * tx - q[0] * tz), fz = z + q[3] * tz + (q[0] * ty - q[1] * tx);
    *yaw = std::atan2(-fx, -fz);  // left positive
    *pitch = std::asin(std::fmax(-1.f, std::fmin(1.f, fy)));
}

// Build 28 probe (HOOK_MAP twelfth pass): the baked shadow. BAKED_SETUP.call has the frame camera record in r15, which a
// call-site stub does not pass: this stub stores r15 in a slot first. Live: `bakedmask N` (-1 leaves the record alone,
// else writes record +0xe08), `castall 1` (every caster into every cascade, test only).
static Gen6Fn o_bakedSetup, o_bakedDraw, o_casterCascade;
static uint8_t** g_bakedR15 = nullptr;
static std::atomic<int> g_bakedMask{-1}, g_castAll{0};
static std::atomic<uint64_t> c_bakedSetup{0}, c_bakedDraw{0}, c_casterTests{0}, c_casterIn{0};
static std::atomic<uint32_t> g_bakedLastMask{0xffffffff}; static std::atomic<uint64_t> g_bakedLastData{0}, g_bakedLastRec{0};
static uint64_t __fastcall H_bakedSetup(void* a, void* b, void* c, void* d, void* e, void* f) {
    c_bakedSetup++;
    uint8_t* rec = g_bakedR15 ? *g_bakedR15 : nullptr;
    if (rec) {
        int m = g_bakedMask;
        if (m >= 0) *(uint32_t*)(rec + 0xe08) = (uint32_t)m;
        g_bakedLastMask = *(uint32_t*)(rec + 0xe08); g_bakedLastData = *(uint64_t*)(rec + 0x25c8); g_bakedLastRec = (uint64_t)rec;
    }
    return o_bakedSetup(a, b, c, d, e, f);
}
static uint64_t __fastcall H_bakedDraw(void* a, void* b, void* c, void* d, void* e, void* f) { c_bakedDraw++; return o_bakedDraw(a, b, c, d, e, f); }
static uint64_t __fastcall H_casterCascade(void* a, void* b, void* c, void* d, void* e, void* f) {
    c_casterTests++;
    uint64_t r = o_casterCascade(a, b, c, d, e, f);
    if ((uint32_t)r) c_casterIn++;
    if (g_castAll) return 1;
    return r;
}

// Build 28: cascade depth range (HOOK_MAP thirteenth pass). CASCADE_MATRIX.each builds each cascade's matrix per draw from
// the shared cascade record; its near bound toward the light (+0x28) is the casters' min z the update side gathers while
// models register, so a draw can read it half filled. The mod hands the original a copy with a lower near bound.
// Ini [Settings] ShadowNear (lab `shadownear`): 0 game's, 1 lower +0x28 by ShadowNearExtra, 2 also keep the lowest
// near bound seen for that cascade over the last 8 draws. Lab `nearlog N` logs the next N calls.
static Gen6Fn o_cascadeMtx;
static std::atomic<int> g_shadowNear{0}, g_nearLog{0};
static std::atomic<float> g_nearExtra{500.f};
static std::atomic<uint64_t> c_nearCalls{0}, c_nearLowered{0};
static float g_nearMin = 1e30f, g_nearMax = -1e30f; static uint64_t c_nearJumps = 0; static float g_nearLast = 0;
struct NearHold { float lo[64][3], hi[64][3]; int at; bool init; };
static NearHold g_nearHold[8]; static std::mutex g_nearMx;
static float g_farMin = 1e30f, g_farMax = -1e30f;
static std::atomic<uint64_t> c_rectCut{0}, c_anyZero{0};
static std::atomic<int> g_eyeGap{0};  // lab: ms the window thread waits between the left and right eye draw (RigA-like race)
static uint64_t __fastcall H_cascadeMtx(void* a, void* b, void* c, void* d, void* e, void* f) {
    c_nearCalls++;
    uint8_t* rec = (uint8_t*)a;
    if (!rec) return o_cascadeMtx(a, b, c, d, e, f);
    static uint8_t* prev = nullptr; static int idx = 0;  // cascades come in order, records 0xb0 apart
    idx = (prev && rec == prev + 0xb0) ? std::min(idx + 1, 7) : 0; prev = rec;
    const float* r = (const float*)rec;  // box min +0x00, max +0x10, casters min +0x20, max +0x30
    if (g_nearLog > 0) { g_nearLog--; Log("NEAR eye %d cascade %d box x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f | casters x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f any %u", g_drawEye, idx,
        r[0], r[4], r[1], r[5], r[2], r[6], r[8], r[12], r[9], r[13], r[10], r[14], *(uint32_t*)(rec + 0x44)); }
    bool any = *(uint32_t*)(rec + 0x44) != 0;
    if (!any) c_anyZero++;
    float zn = r[10], zf = r[14];
    if (any) {
        g_nearMin = std::fmin(g_nearMin, zn); g_nearMax = std::fmax(g_nearMax, zn); g_farMin = std::fmin(g_farMin, zf); g_farMax = std::fmax(g_farMax, zf);
        if (idx == 0) { if (g_nearLast != 0 && std::fabs(zn - g_nearLast) > 100.f) c_nearJumps++; g_nearLast = zn; }
        // the casters' x, y range cuts the cascade box: count draws where it cuts more than a tenth of the box
        float bw = r[4] - r[0], bh = r[5] - r[1];
        if (bw > 0 && bh > 0 && (r[8] - r[0] > 0.1f * bw || r[4] - r[12] > 0.1f * bw || r[9] - r[1] > 0.1f * bh || r[5] - r[13] > 0.1f * bh)) c_rectCut++;
    }
    int mode = g_shadowNear;
    if (!mode) return o_cascadeMtx(a, b, c, d, e, f);
    alignas(16) uint8_t copy[0xb0]; memcpy(copy, rec, sizeof copy);
    float* q = (float*)copy;
    if (mode >= 2) {  // the casters' range is filled while the draw reads it: hold the widest of the last 64 draws
        std::lock_guard<std::mutex> lk(g_nearMx);
        NearHold& h = g_nearHold[idx];
        if (any) {
            if (!h.init) { for (int i = 0; i < 64; i++) for (int k = 0; k < 3; k++) { h.lo[i][k] = r[8 + k]; h.hi[i][k] = r[12 + k]; } h.init = true; }
            for (int k = 0; k < 3; k++) { h.lo[h.at & 63][k] = r[8 + k]; h.hi[h.at & 63][k] = r[12 + k]; }
            h.at++;
        }
        if (!h.init) return o_cascadeMtx(a, b, c, d, e, f);
        int kn = mode >= 3 ? 3 : 1, k0 = 3 - kn;  // mode 2: z only (build 29); mode 3: x, y and z (build 30)
        for (int k = k0; k < 3; k++) {
            float lo = any ? r[8 + k] : 1e30f, hi = any ? r[12 + k] : -1e30f;
            for (int i = 0; i < 64; i++) { lo = std::fmin(lo, h.lo[i][k]); hi = std::fmax(hi, h.hi[i][k]); }
            q[8 + k] = lo; q[12 + k] = hi;
        }
        if (mode >= 3) *(uint32_t*)(copy + 0x44) = 1;  // a draw that reads the record just reset still gets the held range
        else if (!any) return o_cascadeMtx(a, b, c, d, e, f);
    } else if (!any) return o_cascadeMtx(a, b, c, d, e, f);
    q[10] -= g_nearExtra.load();
    q[14] += g_nearExtra.load();
    c_nearLowered++;
    return o_cascadeMtx(copy, b, c, d, e, f);
}
// Build 32 (HOOK_MAP fourteenth pass): the shadow cache. Static casters are drawn into a cascade only in a "Freeze" pass,
// and the cache is stepped once per draw, assuming one draw per tick: with two, every queued freeze lands on the second
// draw of a tick, and the boulder went missing from a frozen cascade (RigB 2026-11-29). SHADOW_CACHE.entry is called per
// cascade per draw; on the second draw the mod passes flags | 6 (4 = the engine's "not this draw", 2 = leave an invalid
// entry for the next first draw), so every freeze happens on a first draw, as with one draw per tick.
// Ini [Settings] ShadowCacheFix (default 1), Test row "Shadow cache fix", lab `cachefix`. Lab `freezepulse`: set the
// game's "redraw every cascade" byte ([FREEZE_OBJ.glob] + 0x20) before the next pair's first draw.
static Gen6Fn o_cacheEntry;
static std::atomic<int> g_cacheFix{3}, g_freezePulse{0};
static uint8_t** g_freezeObj = nullptr;
static std::atomic<uint64_t> c_cacheEntries{0}, c_cacheHeld{0}, c_freezePulses{0};
static uint64_t __fastcall H_cacheEntry(void* a, void* b, void* c, void* d, void* e, void* f) {
    c_cacheEntries++;
    if (g_cacheFix && g_vrOn && g_drawOrder == 1) { f = (void*)((uintptr_t)f | 6); c_cacheHeld++; }
    return o_cacheEntry(a, b, c, d, e, f);
}
static void FreezePulseBeforeFirstDraw() {
    if (!g_freezePulse || !g_freezeObj) return;
    g_freezePulse = 0;
    __try { uint8_t* o = *g_freezeObj; if (o) { o[0x20] = 1; c_freezePulses++; } } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static bool DevCacheFix() { return g_cacheFix != 0; }
static void DevSetCacheFix(bool on) { g_cacheFix = on ? 3 : 0; WritePrivateProfileStringW(L"Settings", L"ShadowCacheFix", on ? L"3" : L"0", (g_dir + L"\\WoLongVR.ini").c_str()); }
// Build 33 probe (fourteenth pass, "read-only probe"): after SHADOW_CACHE.step, the cache's masks; per FREEZE_DRAW, the
// items drawn and the cascade. Lab `cachelog N` logs the next N draws that freeze something.
using Gen10Fn = uint64_t(__fastcall*)(void*, void*, void*, void*, void*, void*, void*, void*, void*, void*);
static Gen6Fn o_cacheStep; static Gen10Fn o_freezeDraw;
static uint8_t* g_cacheSlot = nullptr;
static std::atomic<int> g_cacheLog{0};
static std::atomic<uint64_t> c_cacheCleared{0}, c_cacheRestored{0}, c_cacheCopied{0};
static std::atomic<int> g_cacheSlots{1}, g_cacheDiff{0};
static std::atomic<uint64_t> c_freezeDraws{0}, c_freezeItems{0}, c_freezeEmpty{0}, c_freezeSecond{0};
static char g_freezeLine[512]; static int g_freezeLen = 0;
static uint64_t __fastcall H_cacheStep(void* a, void* b, void* c, void* d, void* e, void* f) {
    uint64_t r = o_cacheStep(a, b, c, d, e, f);
    uint8_t* m = (uint8_t*)a;
    // build 34, mode 2: the second draw of a tick freezes nothing (it uses the pictures the first draw froze).
    // build 35, mode 3: and it takes the first draw's cascade matrices (+0x5d0..+0x8f0) and Normal-pass mask, because its
    // own step wants to freeze again every draw (RigB: about 275 a 5 s) and so hands it matrices of a new volume that the
    // frozen pictures were not drawn with: the right eye lost the boulder's shadow in mode 2.
    // one entry per mapper (a draw can step more than one: RigB showed two freeze sets per draw)
    struct FirstStep { uint8_t* mapper; uint8_t mtx[0x320]; uint32_t d38; };
    static FirstStep first[8]; static int firstNext = 0; static uint64_t c_newMapper = 0;
    if (m && g_vrOn && (g_drawOrder == 0 || g_drawOrder == 1)) {
        int k = 0; while (k < 8 && first[k].mapper != m) k++;
        if (k == 8 && g_drawOrder == 0) { k = firstNext; firstNext = (firstNext + 1) & 7; first[k].mapper = m; if (c_newMapper++ < 16) Log("CACHE mapper %p in entry %d", m, k); }
        if (k < 8) {
            FirstStep& f0 = first[k];
            if (g_drawOrder == 0) { memcpy(f0.mtx, m + 0x5d0, sizeof f0.mtx); f0.d38 = *(uint32_t*)(m + 0xd38) | *(uint32_t*)(m + 0xd50); }
            else if (g_cacheFix >= 2) {
                if (*(uint32_t*)(m + 0xd50)) { *(uint32_t*)(m + 0xd50) = 0; c_cacheCleared++; }
                if (g_cacheFix >= 3) { memcpy(m + 0x5d0, f0.mtx, sizeof f0.mtx); *(uint32_t*)(m + 0xd38) = f0.d38; c_cacheCopied++; }
            }
        }
    }
    if (m && g_cacheLog > 0) {
        uint32_t d50 = *(uint32_t*)(m + 0xd50), d38 = *(uint32_t*)(m + 0xd38);
        if (d50) {
            g_cacheLog--;
            char b2[256] = "";
            if (g_cacheSlot) { int n = 0; for (int k = 0; k < 4; k++) n += sprintf_s(b2 + n, sizeof b2 - n, " e%d %d/%d", k, *(int*)(g_cacheSlot + k * 0x150 + 0x140), *(int*)(g_cacheSlot + k * 0x150 + 0x144)); }
            Log("CACHESTEP eye %d tick %llu freeze %x normal %x | slot 550 %x 554 %d | count/invalid%s | inpair update fits so far %llu", g_drawEye, (unsigned long long)g_frame.load(), d50, d38,
                g_cacheSlot ? *(uint32_t*)(g_cacheSlot + 0x550) : 0, g_cacheSlot ? *(int*)(g_cacheSlot + 0x554) : 0, b2, (unsigned long long)c_shadowFitInPair.load());
        }
    }
    return r;
}
static uint64_t __fastcall H_freezeDraw(void* a, void* b, void* c, void* d, void* e, void* f, void* g, void* h, void* i, void* j) {
    uint64_t r = o_freezeDraw(a, b, c, d, e, f, g, h, i, j);
    c_freezeDraws++; c_freezeItems += (uint32_t)r; if (!(uint32_t)r) c_freezeEmpty++; if (g_drawOrder == 1) c_freezeSecond++;
    if (g_cacheLog > 0 || g_cacheLog == -1) Log("FREEZE eye %d cascade %d items %u", g_drawEye, (int)(intptr_t)f, (uint32_t)r);
    return r;
}
static std::atomic<uint64_t> c_aimCalls{0}; static std::atomic<int> g_aimLog{0};
static std::atomic<int> g_aimPitchAbs{1}; static std::atomic<uint64_t> c_aimPitchSet{0};  // lab `aimpitchabs`  // build 58: aim mode seen at all, lab `aimlog N`
static Gen6Fn o_aimInput;
static uint64_t __fastcall H_aimInput(void* mode, void* b, void* c, void* d, void* e, void* f) {
    static float lastYaw = 0, lastPitch = 0, comp = 0;
    int tick = (int)g_frame.load();
    bool fresh = tick - g_aimTick.load() > 3;  // first tick of an aim: the game blends to its own targets, no offset
    g_aimTick = tick;
    c_aimCalls++;
    if (g_aimLog > 0 && mode) { g_aimLog--; uint8_t* m = (uint8_t*)mode; Log("AIM tick %d mode yaw %.4f pitch %.4f aim point %.1f %.1f %.1f cam %.1f %.1f %.1f comp %.4f", tick, *(float*)(m + 0x168), *(float*)(m + 0x16c), *(float*)(m + 0x1c0), *(float*)(m + 0x1c4), *(float*)(m + 0x1c8), *(float*)(m + 0x20), *(float*)(m + 0x24), *(float*)(m + 0x28), g_aimComp.load()); }
    if (g_headAimOn && g_vrOn && mode) {
        float yaw, pitch; HeadYawPitch(g_pairViews, &yaw, &pitch);
        if (fresh) comp = 0;
        else {
            float dy = yaw - lastYaw, dp = pitch - lastPitch;
            if (dy > 3.14159f) dy -= 6.28318f; if (dy < -3.14159f) dy += 6.28318f;
            *(float*)((uint8_t*)mode + 0x168) += g_aimYawSign * dy;
            // Build 59: with Decoupled pitch the view shows the head's own pitch, not the game camera's. The game sets its aim
            // pitch when the aim starts (about -8 degrees on RigB), so the arrow went that much below the reticle (Steve:
            // arrows go where the character points). Once the game's entry blend is over, the aim pitch is the head's.
            uint8_t* m = (uint8_t*)mode;
            bool blending = m[0x1a0] && *(int*)(m + 0x1a4) > 0;
            if (g_decoupled && g_aimPitchAbs && !blending) { *(float*)(m + 0x16c) = g_aimPitchSign * pitch; c_aimPitchSet++; }
            else *(float*)(m + 0x16c) += g_aimPitchSign * dp;
            comp += dy;
        }
        lastYaw = yaw; lastPitch = pitch;
        g_aimComp = comp;
        c_aimTicks++;
    } else g_aimComp = 0;
    return o_aimInput(mode, b, c, d, e, f);
}
// Wait probe (build 21): time the window thread spends blocked in WaitForSingleObject(Ex) / SleepConditionVariable /
// Sleep, per pair, with the caller's return address of the longest waits, to find what holds a pair at about 19.6 ms
// when the two eye draws take about 7.6 ms (Steve's RigA log, build 19).
using WaitSOFn = DWORD(WINAPI*)(HANDLE, DWORD); using WaitSOExFn = DWORD(WINAPI*)(HANDLE, DWORD, BOOL);
using WaitMOFn = DWORD(WINAPI*)(DWORD, const HANDLE*, BOOL, DWORD); using SleepExFn = DWORD(WINAPI*)(DWORD, BOOL);
using SleepCSFn = BOOL(WINAPI*)(PCONDITION_VARIABLE, PCRITICAL_SECTION, DWORD); using SleepSRWFn = BOOL(WINAPI*)(PCONDITION_VARIABLE, PSRWLOCK, DWORD, ULONG);
static WaitSOFn o_waitSO; static WaitSOExFn o_waitSOEx; static WaitMOFn o_waitMO; static SleepExFn o_sleepEx; static SleepCSFn o_sleepCS; static SleepSRWFn o_sleepSRW;
static std::atomic<DWORD> g_winTid{0};
static std::atomic<uint64_t> t_wait{0}, n_wait{0};
struct WaitSite { std::atomic<uint64_t> ret{0}, t{0}, n{0}; };
static WaitSite g_waitSites[16];
static int64_t QpcNow() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static double QpcMs(int64_t d);
static void WaitAdd(void* ret, int64_t d) {
    t_wait += (uint64_t)d; n_wait++;
    uint64_t r = (uint64_t)ret;
    for (auto& w : g_waitSites) { uint64_t cur = w.ret.load(); if (cur == r || (cur == 0 && w.ret.compare_exchange_strong(cur, r))) { w.t += (uint64_t)d; w.n++; return; } }
}
#define WAITWRAP(call) do { if (GetCurrentThreadId() != g_winTid.load()) return call; int64_t q0 = QpcNow(); auto r = call; WaitAdd(_ReturnAddress(), QpcNow() - q0); return r; } while (0)
static DWORD WINAPI H_waitSO(HANDLE h, DWORD ms) { WAITWRAP(o_waitSO(h, ms)); }
static DWORD WINAPI H_waitSOEx(HANDLE h, DWORD ms, BOOL a) { WAITWRAP(o_waitSOEx(h, ms, a)); }
static DWORD WINAPI H_waitMO(DWORD n, const HANDLE* h, BOOL all, DWORD ms) { WAITWRAP(o_waitMO(n, h, all, ms)); }
static DWORD WINAPI H_sleepEx(DWORD ms, BOOL a) { WAITWRAP(o_sleepEx(ms, a)); }
static BOOL WINAPI H_sleepCS(PCONDITION_VARIABLE c, PCRITICAL_SECTION cs, DWORD ms) { WAITWRAP(o_sleepCS(c, cs, ms)); }
static BOOL WINAPI H_sleepSRW(PCONDITION_VARIABLE c, PSRWLOCK l, DWORD ms, ULONG f) { WAITWRAP(o_sleepSRW(c, l, ms, f)); }
static void HookWaits() {
    HMODULE k = GetModuleHandleW(L"kernelbase.dll");
    struct { const char* n; void* d; void** o; } hs[] = {{"WaitForSingleObject", (void*)H_waitSO, (void**)&o_waitSO}, {"WaitForSingleObjectEx", (void*)H_waitSOEx, (void**)&o_waitSOEx},
        {"WaitForMultipleObjects", (void*)H_waitMO, (void**)&o_waitMO}, {"SleepEx", (void*)H_sleepEx, (void**)&o_sleepEx},
        {"SleepConditionVariableCS", (void*)H_sleepCS, (void**)&o_sleepCS}, {"SleepConditionVariableSRW", (void*)H_sleepSRW, (void**)&o_sleepSRW}};
    for (auto& h : hs) { void* t = (void*)GetProcAddress(k, h.n); MH_STATUS st = t ? MH_CreateHook(t, h.d, h.o) : MH_ERROR_FUNCTION_NOT_FOUND; if (st == MH_OK) st = MH_EnableHook(t); Log("HOOKED %s %s (wait probe)", h.n, MH_StatusToString(st)); }
}
static void WaitLog(double pairs) {
    uint64_t n = n_wait.exchange(0), t = t_wait.exchange(0);
    if (!pairs) return;
    char b[700]; int at = snprintf(b, sizeof b, "WAITS window thread blocked %.2f ms a pair in %.1f waits | by caller:", QpcMs((int64_t)(t / pairs)), n / pairs);
    for (auto& w : g_waitSites) {
        uint64_t r = w.ret.exchange(0), tt = w.t.exchange(0), nn = w.n.exchange(0);
        if (!r || !tt) continue;
        HMODULE m = nullptr; char name[64] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)r, &m) && m) {
            char full[MAX_PATH]; GetModuleFileNameA(m, full, MAX_PATH); const char* sl = strrchr(full, '\\'); strncpy_s(name, sl ? sl + 1 : full, _TRUNCATE);
        }
        at += snprintf(b + at, sizeof b - at, " %s+%llx %.2f ms x%.1f", name, (unsigned long long)(r - (uint64_t)m), QpcMs((int64_t)(tt / pairs)), nn / pairs);
        if (at > 600) break;
    }
    if (g_presentDev) at += snprintf(b + at, sizeof b - at, " | device frame contexts %u, current %u", *(uint32_t*)(g_presentDev + 0x28c0), *(uint32_t*)(g_presentDev + 0x2c28));
    Log("%s", b);
}
static bool DevShadowLock() { return (g_fix8 & 32) != 0; }
static bool DevShadowNear() { return g_shadowNear != 0; }
static void DevSetShadowNear(bool on) { g_shadowNear = on ? 3 : 0; WritePrivateProfileStringW(L"Settings", L"ShadowNear", on ? L"3" : L"0", (g_dir + L"\\WoLongVR.ini").c_str()); }
static bool DevCastAll() { return g_castAll != 0; }
static void DevSetCastAll(bool on) { g_castAll = on ? 1 : 0; WritePrivateProfileStringW(L"Settings", L"CastAll", on ? L"1" : L"0", (g_dir + L"\\WoLongVR.ini").c_str()); }
static bool DevShadowFlat() { return g_shadowFlat != 0; }
static void DevSetShadowFlat(bool on) { g_shadowFlat = on ? 1 : 0; WritePrivateProfileStringW(L"Settings", L"ShadowFitFlat", on ? L"1" : L"0", (g_dir + L"\\WoLongVR.ini").c_str()); }
static void DevSetShadowLock(bool on) { if (on) g_fix8 |= 32; else g_fix8 &= ~32; }
static bool DevCullFov() { return g_cullLodFov != 0; }
static void DevSetCullFov(bool on) { g_cullLodFov = on ? 1 : 0; WritePrivateProfileStringW(L"Settings", L"DetailFlatView", on ? L"1" : L"0", (g_dir + L"\\WoLongVR.ini").c_str()); }  // kept: Steve likes it, still on trial
// CPU timing (build 7 probe): wall time of each eye's RENDER_EXEC on the window thread, of the game's present function
// and of IDXGISwapChain::Present, to tell a CPU-bound pair from a GPU-bound one (Steve's 60 pairs did not move with DLSS).
static std::atomic<uint64_t> t_hist{0}, t_eff{0};
static std::atomic<uint64_t> t_pairGap{0}, n_pairGap{0}, t_outside{0};
static int64_t g_pairStart = 0, g_pairEnd = 0;
static std::atomic<uint64_t> t_exec[2], t_present{0}, t_dxgi{0}, n_exec[2], n_present{0}, n_dxgi{0}, t_execMax[2];
static double QpcMs(int64_t d) { static LARGE_INTEGER f{}; if (!f.QuadPart) QueryPerformanceFrequency(&f); return d * 1000.0 / f.QuadPart; }
static int64_t Qpc() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static uint64_t __fastcall H_exec(void* renderer, void* engine, void* list, uint32_t frameId, uint8_t* vd) {
    c_exec++;
    uint8_t* rec = (g_vrOn && g_mode == 1 && vd) ? *(uint8_t**)(vd + 0x150) : nullptr;
    wxr::Views v;
    float gameCam[12];
    bool have = false;
    if (rec) {
        std::lock_guard<std::mutex> lk(g_tagMx);
        // Newest first (build 9): the records are reused in a ring, so the ring of 8 holds older entries for the same record.
        // Taking the first match in array order picked a stale one on some ticks: the camera stepped back every third pair
        // while turning (YAW log, RigB 2026-11-24: -0.27, -0.33, +0.60 ...), Steve's rubber band.
        for (int k = 1; k <= 8 && !have; k++) {
            RecViews& t = g_recViews[(g_recAt - k) & 7];
            if (t.rec == rec) { v = t.views; memcpy(gameCam, t.game, sizeof gameCam); have = true; }
        }
    }
    float tw = g_twiceFlat.load();
    if (!have && tw > -1.f && vd && *(uint8_t**)(vd + 0x150)) {  // lab, flat: draw the packet twice, the second moved sideways by tw (0 = control)
        uint8_t* r0 = *(uint8_t**)(vd + 0x150);
        alignas(16) uint8_t keep[0x170];
        memcpy(keep, r0, sizeof keep);
        (gpu::Begin(GameQueue()), o_exec(renderer, engine, list, frameId, vd));
        MoveSideways(r0, tw, true);
        uint64_t rr = (gpu::Begin(GameQueue()), o_exec(renderer, engine, list, frameId, vd));
        memcpy(r0, keep, sizeof keep);
        return rr;
    }
    static uint64_t lastCtor = 0;
    uint64_t ctorNow = g_ctorTotal;
    bool no3d = ctorNow == lastCtor;  // no frame camera built since the last draw: a loading screen or a held frame
    lastCtor = ctorNow;
    g_steady3d = no3d ? 0 : g_steady3d + 1;
    {   // loading timeline: log each stretch of draws without a 3D camera that lasted over half a second
        static uint64_t since = 0; static bool in2d = false;
        uint64_t now = GetTickCount64();
        if (no3d && !in2d) { in2d = true; since = now; }
        else if (!no3d && in2d) { in2d = false; if (now - since > 500) Log("SCENE %.1f s without a 3D camera (loading or a 2D screen) ended", (now - since) / 1000.0); }
    }
    // Build 37: a graphics change in the game's own menu (DLSS mode, upscaler, render scale, resolution, display mode)
    // makes the game rebuild its renderer inside the next render begin, like the mod's own size re-apply; a second draw
    // of the same packet right after such a reset crashed (Steve 2026-11-29: DLSS to Ultra Performance in the game's
    // menu). Watch the live options and the app's apply flags; on a change, one draw per tick for 90 ticks.
    {
        static uint64_t lastSig = 0; static bool haveSig = false;
        auto opt = [](size_t rva) { return (uint64_t)(uint32_t)*(int*)(g_base + rva); };
        uint64_t sig = opt(0x4141f90) * 1000003ull ^ opt(0x4141fa8) * 10007ull ^ opt(0x4141f54) * 101ull ^ opt(0x4141f4c) * 7ull ^ opt(0x4141ed0);
        uint8_t* ap = App();
        bool flags = ap && (ap[0x928] | ap[0x92a] | ap[0x92b] | ap[0x939] | ap[0x93a] | ap[0x93b]);
        if (g_gsGuard && haveSig && (sig != lastSig || flags)) {
            if (g_singleDraws < 90) { Log("GAMESET graphics changed in the game (%s): one draw per tick for 90 ticks", sig != lastSig ? "option" : "apply flag"); LogGameSet(); }
            g_singleDraws = 90;
        }
        lastSig = sig; haveSig = true;
    }
    bool single = g_singleDraws > 0; if (single) g_singleDraws--;
    if (have && ((no3d && g_monoLoading) || g_forceMono || single)) {
        g_drawEye = 4; g_drawViews = v; g_uiPhase = 0; c_monoDraws++;
        uint64_t r1 = (gpu::Begin(GameQueue()), o_exec(renderer, engine, list, frameId, vd));
        g_drawEye = -1;
        return r1;
    }
    if (!have) { if (rec) c_execNoRec++; g_drawEye = -1; return (gpu::Begin(GameQueue()), o_exec(renderer, engine, list, frameId, vd)); }
    alignas(16) uint8_t save[0x170];
    memcpy(save, rec, sizeof save);
    uint64_t ret = 0;
    bool split = g_hudSplit && o_uiLayout && o_nodeRun;
    { uint8_t* rr = *(uint8_t**)((uint8_t*)engine + 0xe0); g_device = rr ? *(uint8_t**)(rr + 0x18) : nullptr; }
    bool uiDraw = split && g_finalLayout >= 0;
    if (uiDraw) {  // UI first, on the game's own camera
        g_uiPhase = 2; g_drawEye = 2; g_drawViews = v; g_nodeIdx = 0;
        (gpu::Begin(GameQueue()), o_exec(renderer, engine, list, frameId, vd));
    }
    HistHookStreamline();
    c_histPairs++;
    g_winTid = GetCurrentThreadId();
    bool effHeld = false;
    if (g_fix8 & 1) {
        for (int k = 0; k < 20 && g_effWaiting > 0; k++) Sleep(0);  // let a waiting list build go first
        effHeld = g_effLock.try_lock_for(std::chrono::milliseconds(30));
        if (!effHeld) c_effLockTimeout++;
    }
    g_inPair = true;
    c_pkt256[vd[0x256] ? 1 : 0]++; g_pktPrev = g_pktNow; g_pktNow = vd[0x256];
    if (g_yawLog > 0) {
        static float lastYaw = 0; static uint32_t lastFrame = 0;
        float fx = gameCam[4] - gameCam[0], fz = gameCam[6] - gameCam[2];  // target - eye (record +0x20 - +0x10)
        float yaw = std::atan2(fx, fz) * 57.2958f, d = yaw - lastYaw;
        if (d > 180) d -= 360; if (d < -180) d += 360;
        Log("YAW pair frame %u (+%u) game camera yaw %.2f step %+.3f packet+0x256 %d", frameId, frameId - lastFrame, yaw, d, vd[0x256]);
        lastYaw = yaw; lastFrame = frameId; g_yawLog--;
    }
    { int64_t now = Qpc(); if (g_pairStart) { t_pairGap += (uint64_t)(now - g_pairStart); n_pairGap++; t_outside += (uint64_t)(now - g_pairEnd); } g_pairStart = now; }
    FreezePulseBeforeFirstDraw();
    int altEye = g_altEye ? (g_altNext ^= 1) ^ 1 : -1;
    for (int eye = 0; eye < 2; eye++) {
        if (altEye >= 0 && eye != altEye) continue;
        g_drawOrder = altEye >= 0 ? 0 : eye;
        if (altEye >= 0) c_altDraws++;
        if (g_rbMode >= 2 && g_drawOrder == 0 && g_rbOtherCam) {  // rebuilt stereo step 3: the other eye's camera for this tick too
            int other = eye ^ 1;
            memcpy(rec, save, sizeof save);
            if (g_fromGame) memcpy(rec + 0x10, gameCam, sizeof gameCam);
            HeadCamera(rec, other, v);
            memcpy(g_rbVP[other], rec + 0x100, 64);
        }
        memcpy(rec, save, sizeof save);
        if (g_eyeTest == 1) { /* lab: both eyes draw with the record's own camera (the one the shadows were fitted with) */ }
        else {
            if (g_fromGame) memcpy(rec + 0x10, gameCam, sizeof gameCam);
            HeadCamera(rec, eye, v);
            if (g_eyeTest == 2) {  // lab: eye pose, but the record's lens and lens fields
                memcpy(rec + 0xc0, save + 0xc0, 64); memcpy(rec + 0x148, save + 0x148, 8);
                if (g_camUpdate) g_camUpdate(rec, true, false);
            }
        }
        if (g_rbMode >= 1) {
            memcpy(g_rbPrevVP[eye], g_rbCurVP[eye], 64); memcpy(g_rbCurVP[eye], rec + 0x100, 64);
            RbVPRec& r = g_rbVPRing[++g_rbVPSeq & 63]; if (!g_rbVPSeq) ++g_rbVPSeq;
            r.seq = 0; memcpy(r.cur, g_rbCurVP[eye], 64); memcpy(r.prev, g_rbPrevVP[eye], 64); r.eye = eye; r.seq = g_rbVPSeq;
        }
        if (g_rbMode >= 2) { memcpy(g_rbVP[eye], rec + 0x100, 64); g_rbHaveVP = true; memcpy(g_rbHeldVP[eye], rec + 0x100, 64); g_rbHeldOk[eye] = true; }
        alignas(16) uint8_t clean[0x148]; memcpy(clean, rec + 0x10, sizeof clean);
        int64_t qh = Qpc();
        HistBefore(eye, (uint8_t*)renderer, vd, rec, g_device);
        int64_t qe = Qpc();
        if (g_fix8 & 16) EffEyeCamera(rec);
        t_hist += (uint64_t)(qe - qh); t_eff += (uint64_t)(Qpc() - qe);
        if (g_effDump && eye == 0) {  // lab: the effect display lists' entry camera next to the record's camera
            g_effDump = false;
            for (int k = 0; k < 4; k++) {
                uint8_t* list = *(uint8_t**)(rec + 0x26f8 + k * 0x30);
                if (!list || !Readable(list, 0x60)) { Log("EFFDUMP list %d at rec+%x: none", k, 0x26f8 + k * 0x30); continue; }
                int n = *(int*)(list + 0x40), idx = *(int*)(list + 0x4c), last = *(int*)(list + 0x44);
                Log("EFFDUMP list %d %p ring %d draw idx %d last begin %d", k, list, n, idx, last);
                if (idx < 0 || idx >= n || n > 16) continue;
                uint8_t* en = list + 0x50 + idx * 0x2a0;
                float* f = (float*)(en + 0xf0);
                for (int r = 0; r < 27; r++) Log("  entry+%03x %9.3f %9.3f %9.3f %9.3f", 0xf0 + r * 16, f[r * 4], f[r * 4 + 1], f[r * 4 + 2], f[r * 4 + 3]);
            }
            float* c = (float*)save;
            { const float* z = (const float*)(rec + 0x26b0); Log("EFFDUMP record +26b0.. %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", z[0], z[1], z[2], z[3], z[4], z[5], z[6], z[7], z[8], z[9], z[10], z[11]); }
            Log("EFFDUMP record before the eye (culling camera) eye %.3f %.3f %.3f target %.3f %.3f %.3f", c[4], c[5], c[6], c[8], c[9], c[10]);
            LogMat("record view +80", (const float*)(save + 0x80)); LogMat("record proj +c0", (const float*)(save + 0xc0)); LogMat("record w2c +100", (const float*)(save + 0x100));
            DumpCamera("left eye", rec);
        }
        if (g_eyeDump && eye == 0) {
            g_eyeDump = false;
            Log("EYEDUMP left eye lens: tan left %.4f right %.4f up %.4f down %.4f (fov %.1f x %.1f deg)", std::tan(v.fov[0][0]), std::tan(v.fov[0][1]),
                std::tan(v.fov[0][2]), std::tan(v.fov[0][3]), (v.fov[0][1] - v.fov[0][0]) * 57.2958f, (v.fov[0][2] - v.fov[0][3]) * 57.2958f);
            DumpCamera("left eye after HeadCamera", rec);
        }
        g_drawEye = eye; g_drawViews = v; g_uiPhase = uiDraw ? 1 : 0;
        g_nodeIdx = 0;
        g_tracing = split && g_drawOrder == 1; g_traceN = 0;  // the right eye draw is traced (its layout run is skipped once a list exists)
        int64_t q0 = Qpc();
        static uint8_t cacheKeep[4 * 0x560]; bool cacheSaved = false; int cacheN = std::min(4, std::max(1, g_cacheSlots.load()));
        if (g_drawOrder == 1 && g_cacheSlot && (g_cacheFix >= 2 || g_cacheDiff)) { memcpy(cacheKeep, g_cacheSlot, (g_cacheDiff ? 4 : cacheN) * 0x560); cacheSaved = true; }
        static float vdLastE[2][3] = {}; float vdA0[3] = {}, vdB0[3] = {};
        if (g_vdLog > 0) { memcpy(vdA0, vd + 0x870, 12); memcpy(vdB0, vd + 0x9c0, 12); }
        ret = (gpu::Begin(GameQueue()), o_exec(renderer, engine, list, frameId, vd));
        if (g_vdLog > 0) {  // lab `vdlog N` (build 67): which camera the velocity pass's previous camera (view data A/B) holds per draw
            g_vdLog--;
            auto d = [](const float* a, const float* b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return std::sqrt(x * x + y * y + z * z); };
            const float* cur = (const float*)clean; const float* A1 = (const float*)(vd + 0x870);
            Log("VDLOG eye %d frame %u pkt256 %d | A before: to own last %.3f, to other last %.3f, to now %.3f | B before to own last %.3f | A after exec moved %.3f | own last to now %.3f",
                eye, frameId, vd[0x256], d(vdA0, vdLastE[eye]), d(vdA0, vdLastE[eye ^ 1]), d(vdA0, cur), d(vdB0, vdLastE[eye]), d(A1, vdA0), d(vdLastE[eye], cur));
        }
        memcpy(vdLastE[eye], clean, 12);
        if (cacheSaved) {
            if (g_cacheDiff) {  // lab: which bytes of the first four view slots the second draw changed
                g_cacheDiff = 0; char b[600]; int n = 0, run = -1;
                for (int k = 0; k <= 4 * 0x560 && n < 560; k++) {
                    bool ch = k < 4 * 0x560 && cacheKeep[k] != g_cacheSlot[k];
                    if (ch && run < 0) run = k;
                    if (!ch && run >= 0) { n += sprintf_s(b + n, sizeof b - n, " %x..%x", run, k - 1); run = -1; }
                }
                Log("CACHEDIFF second draw changed slot bytes:%s", n ? b : " none");
            }
            if (g_cacheFix >= 2) { memcpy(g_cacheSlot, cacheKeep, cacheN * 0x560); c_cacheRestored++; }
        }
        { uint64_t d = (uint64_t)(Qpc() - q0); t_exec[eye] += d; n_exec[eye]++; if (d > t_execMax[eye]) t_execMax[eye] = d; }
        HistAfter(eye, clean);
        if (g_drawOrder == 0 && altEye < 0 && g_eyeGap > 0) Sleep(g_eyeGap);  // lab: stretch the pair like a GPU-bound RigA
        if (g_drawOrder == 0 && altEye < 0) FogSwapBack();
        if (g_tracing) {
            g_tracing = false;
            bool same = (int)g_keepShape.size() == g_traceN;
            for (int i = 0; same && i < g_traceN; i++) if (g_keepShape[i] != g_trace[i].vt) same = false;
            if (!same) BuildKeep();
        }
    }
    memcpy(rec, save, sizeof save);
    g_pairEnd = Qpc();
    g_inPair = false;
    if (effHeld) g_effLock.unlock();
    if (g_device && g_cbTableOk) WriteCallback(g_device, 0x2ff);  // after the pair: draws that follow are not an eye's
    g_drawEye = -1; g_uiPhase = 0; g_drawOrder = -1;
    return ret;
}

// Our own frame camera records for the slot test: a small ring so the render side never sees one rewritten mid-use.
static uint8_t* g_slotRing[4] = {};
static int g_slotAt = 0;
using ViewBeginFn = uint64_t(__fastcall*)(uint8_t*, void*, void*, void*, void*, void*);
static ViewBeginFn o_viewBegin;
static uint64_t __fastcall H_viewBegin(uint8_t* view, void* a2, void* a3, void* a4, void* a5, void* a6) {
    c_viewBegin++;
    uint64_t ret = o_viewBegin(view, a2, a3, a4, a5, a6);
    uint8_t* vd = *(uint8_t**)(view + 0x3ca0);
    if (!vd) return ret;
    uint32_t mask = *(uint32_t*)(vd + 0xe60);
    g_maskSeen = mask;
    g_maskOr |= mask;
    int slot = g_slot.load();
    if (slot > 0 && slot < 32) {
        uint8_t* rec0 = *(uint8_t**)(vd + 0x150);
        if (rec0) {
            if (!g_slotRing[0])
                for (auto& p : g_slotRing) p = (uint8_t*)VirtualAlloc(nullptr, 0x3000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            uint8_t* copy = g_slotRing[g_slotAt++ & 3];
            memcpy(copy, rec0, 0x2a20);
            MoveSideways(copy, g_slotOff.load(), true);
            if (g_frustum) g_frustum(copy + 0x25d0, copy + 0x100, (uint8_t)((*(uint32_t*)(copy + 0x158) >> 1) & 1));
            *(uint8_t**)(vd + 0x150 + slot * 8) = copy;
            *(uint32_t*)(vd + 0xe60) = mask | (1u << slot);
            c_slotDone++;
        }
    }
    return ret;
}

using NodeFn = uint64_t(__fastcall*)(uint8_t*, uint8_t*, uint32_t, uint8_t*);
static NodeFn o_vsrn, o_nodeA, o_nodeB;
static uint64_t __fastcall H_vsrn(uint8_t* node, uint8_t* engine, uint32_t vi, uint8_t* vd) {
    c_vsrn++;
    g_tidVsrn = GetCurrentThreadId();
    if (vd) {
        uint8_t* r = *(uint8_t**)(engine + 0xe0);
        uint32_t base = r ? (*(uint32_t*)(r + 0x5c4) & 0x7fffffff) : 0;
        uint32_t s = ((*(uint32_t*)(node + 0x58c) >> 24) & 0x7f) + base;
        c_vsrnSlot[s < 39 ? s : 39]++;
        uint8_t* rec = s == 0 ? *(uint8_t**)(vd + 0x150) : nullptr;
        if (rec && g_vrOn) {
            const float* p = (const float*)(rec + 0x10);
            std::lock_guard<std::mutex> lk(g_tagMx);
            int found = -1;
            for (int i = 0; i < 8; i++) if (!memcmp(g_tags[i].pos, p, 12)) { found = i; break; }
            if (found >= 0) { g_renderEye = g_tags[found].eye; g_renderViews = g_tags[found].views; c_eyeMatched++; }
            else { g_renderEye = -1; c_eyeUnmatched++; }
        }
    }
    return o_vsrn(node, engine, vi, vd);
}
static uint64_t __fastcall H_nodeA(uint8_t* n, uint8_t* e, uint32_t vi, uint8_t* vd) { c_nodeA++; return o_nodeA(n, e, vi, vd); }
static uint64_t __fastcall H_nodeB(uint8_t* n, uint8_t* e, uint32_t vi, uint8_t* vd) { c_nodeB++; return o_nodeB(n, e, vi, vd); }

using TickFn = uint64_t(__fastcall*)(uint8_t*, void*, void*, void*);
static TickFn o_tick;
static uint64_t __fastcall H_tick(uint8_t* worker, void* a2, void* a3, void* a4) {
    uint64_t ret = o_tick(worker, a2, a3, a4);
    c_tick++;
    menu::Update();
    g_tidTick = GetCurrentThreadId(); g_tidTickW = g_tidTick.load();
    uint64_t f = g_frame++;
    g_ctorThisFrame = 0;
    uint8_t* app = App();
    if (!app) return ret;
    uint8_t* ctx = *(uint8_t**)(app + 0x2f8);
    float mul = 1.f;
    wxr::Views v;
    bool vr = wxr::GetState() == wxr::Running && wxr::GetViews(&v) && g_stereoIni;
    if (vr && !g_vrOn) LogGameSet();
    if (vr && !g_vrOn) Log("VR eyes on: %s, headset period %.2f ms", g_mode == 1 ? "render twice" : "held second pass", v.periodSec * 1000);
    if (!vr && g_vrOn) Log("VR eyes off");
    g_vrOn = vr;
    if (vr) {
        // The headset's real rate: the reported period, unless frames steadily arrive slower (RigB's null driver with
        // per-app throttling reports 144 and paces 72). Never below the full rate otherwise (TECHNIQUES "The mod's frame cap").
        double per = v.periodSec;
        // The reported period only: a steadily doubled real interval is what smoothing or a slow game looks like, and the
        // standard says never to follow it down (TECHNIQUES "The mod's frame cap and the refresh rate"). RigB tests at 72
        // use the null driver at 72 Hz (tools\nullhz.py 72 0).
        int hz = per > 0 ? (int)std::lround(1.0 / per) : 72;
        static int maxHz = 0;
        if (hz >= 30 && hz <= 250 && hz > maxHz) { maxHz = hz; Log("RATE headset full rate %d Hz (lower reports are smoothing or a late frame and are ignored)", hz); }
        if (maxHz) hz = maxHz;
        if (hz < 30 || hz > 250) hz = 72;
        int want = g_mode == 1 ? hz : hz * 2;
        // Build 19 (Steve 2026-11-26): when the GPU can't draw a pair every headset frame, the game ticks at the rate the
        // pairs are actually drawn, with a matching time step, like any game that drops frames: full speed, one tick per
        // shown pair, no skipped ticks (build 18 kept 72 ticks for 52 pairs: unsettled motion) and no waiting (builds 12
        // to 17: slow motion). The headset still runs at its rate and reprojects. Ini FollowGpu, lab `followgpu`.
        if (g_followGpu && g_mode == 1) {
            // Build 20: two steps only, the headset rate or half of it, so frames reach the headset on an even beat (each
            // shown twice at half rate). Build 19 followed the GPU to any rate: 66 changes in 2 minutes on RigA at about
            // 51 pairs on 72 Hz, an uneven beat Steve saw as pulsing. Half rate keeps full game speed (time step 2/hz).
            static int div = 1; static ULONGLONG overSince = 0, underSince = 0;
            float pm = gpu::PairMs(), period = 1000.f / want;
            ULONGLONG now = GetTickCount64();
            if (pm > 1.f) {
                if (div < 4 && pm > period * div * 1.03f) { if (!overSince) overSince = now; if (now - overSince > 700) { div++; overSince = 0; Log("RATE the GPU needs %.1f ms a pair against %.1f: 1/%d rate, each picture shown %d times", pm, period, div, div); } } else overSince = 0;
                if (div > 1 && pm < period * (div - 1) * 0.90f) { if (!underSince) underSince = now; if (now - underSince > 3000) { div--; underSince = 0; Log("RATE the GPU needs %.1f ms a pair: 1/%d rate", pm, div); } } else underSince = 0;
            }
            want = (want + div - 1) / div;
        }
        {   // Build 75 (Steve, build 74: in-engine Theater scenes ran at about 2x, flames out of place): the game asks for 30
            // ticks a second in in-engine cutscenes and steps the scene a fixed 1/30 per tick, whatever the time step. The mod
            // used to put the headset rate back (72: 2.4x, RigB 144: 4.8x; flat run 73 s, with the mod about 19 s). Now the
            // game's own lower rate is kept while it asks for it; each tick is shown for several headset frames (the runtime
            // reprojects head turns), and Rebuilt Stereo draws both eyes per tick meanwhile. Ini CutsceneRate, lab `cinerate`.
            static int lastWritten = 0; static bool altSaved = false;
            const int cur = *(int*)(app + 0x484);
            // Build 82 (Steve, build 81: after Theater the world stayed on the screen at 30): the game writes 30 once when a
            // scene starts and does not write its rate back when Theater ends, so the stale 30 turned the world into a cutscene.
            // A cutscene is now armed only by a fresh write from the game, and ends for good at the next void (title, menu,
            // loading card, video) or when the game asks for a higher rate; the stale value is then ignored.
            static bool armed = false, sawOff = false; static ULONGLONG armedAt = 0;
            auto arm = [&]() { armed = true; sawOff = false; armedAt = GetTickCount64(); };
            const int holdRule = g_cineHold.load();
            if (cur > 0 && cur != lastWritten && cur != g_gameRateWant) { Log("RATE the game asks for %d ticks a second", cur); g_gameRateWant = cur; if (cur <= 40) arm(); else armed = false; }
            else if (cur > 0 && cur != lastWritten && cur <= 40 && !armed) { Log("RATE the game asks for %d ticks a second again", cur); arm(); }
            // Build 102 (a player's 1.1 log: "RATE game frame rate 30 -> 72" with no "asks for" line): a fresh write of a scene
            // rate while a scene is already armed was overwritten silently. Now it renews the scene (new start time) and is logged.
            else if (cur > 0 && cur != lastWritten && cur <= 40 && armed && holdRule) { Log("RATE the game asks for %d ticks a second again while a scene is armed: renewed", cur); arm(); }
            // Build 79: a pre-made video (drawn into the UI, so the void is up) keeps the headset rate: it plays by the clock,
            // and at 30 ticks it showed fewer frames (Steve, build 77: the first Theater video not at full speed).
            const bool video = wxr::VoidNow();
            // Build 84 (Steve, build 83: Theater entry 2 and the same story scene start as a video and turn in-engine about 5 s
            // in; build 83 took the 30 asked at the video's start as "a video, no cutscene" and the in-engine part ran in 3D at
            // 72, too fast). Now the request stays armed through a video. When the void clears, the HUD decides: an in-engine
            // scene has no HUD (RigB: 0 % UI, 0 % see-through), gameplay has it (minimap, bars: 54 to 65 % see-through).
            static bool prevVideo = false, prevVideoHold = false;
            const float hudSoft = wxr::HudCoverageSoft();
            const float hudBack = g_hudBack.load() / 100.0f;
            // build 85: a void (video, card, menu) inside a scene no longer ends it; when the void clears, the HUD decides:
            // HUD up = gameplay (scene over), no HUD = the scene goes on (Theater entry 2: in-engine, a full-screen video, in-engine again)
            if (armed && !video && prevVideo && hudSoft > hudBack) { armed = false; Log("RATE the void cleared onto gameplay (HUD %.0f%%): %s", hudSoft * 100, sawOff ? "cutscene over" : "no cutscene"); }
            else if (armed && !video && prevVideo && sawOff) Log("RATE the void cleared with no HUD (%.0f%%): the cutscene goes on", hudSoft * 100);
            if (armed && video && !prevVideo && sawOff) Log("RATE a video or card inside the cutscene: screen off until it clears");
            if (armed && !video) sawOff = true;
            { static ULONGLONG hudSince = 0;  // the HUD back for 1.5 s during a cutscene: gameplay again (a scene that ends without a card)
              { static ULONGLONG stretchAt = 0; static float peak = 0;  // lab 107 probe: every stretch of HUD above 30 % inside a scene, with its length and peak
                if (armed && !video && sawOff && hudSoft > 0.30f) { if (!stretchAt) { stretchAt = GetTickCount64(); peak = 0; } if (hudSoft > peak) peak = hudSoft; }
                else if (stretchAt) { Log("RATE probe: HUD above 30%% for %.1f s inside a scene, peak %.0f%%", (GetTickCount64() - stretchAt) / 1000.0, peak * 100); stretchAt = 0; } }
              if (armed && !video && sawOff && hudSoft > hudBack) { if (!hudSince) hudSince = GetTickCount64(); else if (GetTickCount64() - hudSince > (ULONGLONG)g_hudSecsMs.load()) { armed = false; Log("RATE cutscene over (the HUD is back, %.0f%%)", hudSoft * 100); } }
              else hudSince = 0; }
            prevVideo = video;
            const bool cine = armed && g_cineRate.load() && g_mode == 1 && g_gameRateWant > 0 && g_gameRateWant <= 40 && g_gameRateWant < want && !video;
            if (cine != g_cineNow.load()) {
                g_cineNow = cine;
                if (cine && g_altEye) { altSaved = true; g_altEye = 0; g_altHave[0] = g_altHave[1] = false; }
                if (!cine && altSaved) { altSaved = false; g_altEye = 1; g_altHave[0] = g_altHave[1] = false; }
                Log("RATE cutscene rate %s (game %d, headset %d)%s", cine ? "on" : "off", g_gameRateWant, want, altSaved ? ", Rebuilt Stereo paused" : "");
            }
            // Build 86 (Steve, build 85: entry 2 still fast at the start): the video or card parts inside a scene can be stepped
            // by the game's ticks too, so while a scene is armed the game keeps its asked rate under a void for up to 12 s from
            // the void (or the request), then the headset rate again (a menu after the scene, a long pre-made video by the clock).
            static ULONGLONG voidSince = 0; if (video && !prevVideoHold) voidSince = GetTickCount64(); prevVideoHold = video;
            const ULONGLONG holdFrom = voidSince > armedAt ? voidSince : armedAt;
            // Build 102 (a player's 1.1 log: the 12 s ran out under a void at 665.7 s and 742.1 s, the rest of a tick-driven part
            // then ran at 72, 2.4x, audio ahead): CutsceneHold 1 keeps the scene rate for the whole void. Safety cap 300 s for a
            // menu left open after a scene (Theater writes its menu rate itself; gameplay ends the scene when the HUD is back).
            const ULONGLONG capMs = holdRule ? 300000 : 12000;
            const bool holdBase = armed && video && g_cineRate.load() && g_mode == 1 && g_gameRateWant > 0 && g_gameRateWant <= 40 && g_gameRateWant < want;
            const bool hold = holdBase && GetTickCount64() - holdFrom < capMs;
            { static bool capLogged = false; if (holdBase && !hold && !capLogged) { capLogged = true; Log("RATE the scene rate hold under a void ran out after %llu s (rule %d)", (unsigned long long)(capMs / 1000), holdRule); } if (!holdBase) capLogged = false; }
            wxr::SetRateHold(hold);
            if (cine || hold) want = g_gameRateWant;
            { const bool scr = cine && g_set.cutScreen == 0; if (scr != g_cinemaNow.load()) { g_cinemaNow = scr; wxr::SetCinema(scr); } }
            lastWritten = want;
        }
        if (*(int*)(app + 0x484) != want) {
            Log("RATE game frame rate %d -> %d (%s at %d Hz)", *(int*)(app + 0x484), want, g_mode == 1 ? "one tick per headset frame, drawn once per eye" : "two engine frames per headset frame", hz);
            *(int*)(app + 0x484) = want; *(int*)(app + 0x48c) = want;
        }
        g_hz = hz;
        if (g_optVsync && *g_optVsync != 1) { *g_optVsync = 1; Log("GAMESET the game's VSync was on: turned off, the headset paces the game"); }
        ApplyEyeSize(app);
        {   // Build 24: Steve's game window lost focus at launch (input then goes nowhere). Once VR runs, give it focus once.
            static int tries = 0; static ULONGLONG vrSince = 0;
            if (!vrSince) vrSince = GetTickCount64();
            HWND gw = *(HWND*)(app + 0x918);
            if (gw && tries < 5 && GetTickCount64() - vrSince > 3000 && GetTickCount64() - vrSince < 40000 && GetForegroundWindow() != gw) {  // build 84: from 3 s after VR starts  // only in the first 40 s: never steal focus later
                static ULONGLONG next = 0; ULONGLONG now = GetTickCount64();
                if (now > next) { next = now + 2000; tries++;
                    // Build 70 (Steve, build 69: another window comes to the front at every boot; SetForegroundWindow alone was
                    // refused 5 of 5 on RigA): say who holds the front, then join that window's input thread to the game
                    // window's for the switch, and if Windows still refuses, a zero Alt tap (lets a process take the front).
                    HWND fg = GetForegroundWindow(); char title[96] = "", exe[MAX_PATH] = "?"; DWORD fpid = 0;
                    DWORD ftid = fg ? GetWindowThreadProcessId(fg, &fpid) : 0, gtid = GetWindowThreadProcessId(gw, nullptr);
                    if (fg) GetWindowTextA(fg, title, sizeof title);
                    if (HANDLE ph = fpid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, fpid) : nullptr) { DWORD n = MAX_PATH; QueryFullProcessImageNameA(ph, 0, exe, &n); CloseHandle(ph); }
                    // Build 84: no AttachThreadInput any more. Steve's boot hangs (builds 77, 81, dump riga_20261205_143000) stop
                    // on the first VR tick, when this runs, with the window thread inside the Steam overlay and Streamline; joining
                    // the input of another process's thread (Steam's window was in front) can block. Logged before the calls.
                    Log("FOCUS trying: in front is \"%s\" (%s), try %d", title, exe, tries);
                    (void)ftid; (void)gtid; const bool att = false;
                    BOOL ok = SetForegroundWindow(gw);
                    bool alt = false;
                    if (!ok) { INPUT in[2] = {}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = VK_MENU; in[1].ki.dwFlags = KEYEVENTF_KEYUP;
                               SendInput(2, in, sizeof(INPUT)); alt = true; ok = SetForegroundWindow(gw); }
                    Log("FOCUS in front was \"%s\" (%s): game window %s (try %d, joined input %d, alt tap %d)", title, exe, ok && GetForegroundWindow() == gw ? "now in front" : "still refused", tries, (int)att, (int)alt);
                }
            }
        }
        g_decoupled = g_set.decoupled != 0; g_worldScale = g_set.worldScale;
        g_headAimOn = g_set.hudMode == 1;
        if ((int)g_frame.load() - g_aimTick.load() > 3) g_aimComp = 0;
        wxr::SetHudPitch(g_decoupled ? g_camPitch.load() : 0.f);  // Fixed HUD: reticle on the aim line (no setting, Steve 2026-11-26)
        { wxr::HudPlacement hp; hp.mode = g_set.hudMode; hp.size = g_set.hudSize; hp.across = g_set.hudAcross; hp.height = g_set.hudHeight; hp.distance = g_set.hudDistance; wxr::SetHud(hp); }
        // Lab `headsway A F` (build 62): the head yaw swings A degrees at F Hz, like a real head that never stands quite still
        // (Steve: Rebuilt Stereo jitters even standing still; RigB's null headset never moves).
        float sway = g_swayAmp.load() ? g_swayAmp.load() * std::sin(6.28318f * g_swayHz.load() * (float)std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), 1000.0)) : 0.f;
        if (float fy = g_fakeYaw.load() + sway) {  // lab: as if the head turned left by fy degrees about the point between the eyes
            float h = fy * 0.0087266f, q[4] = {0, std::sin(h), 0, std::cos(h)};
            float mid[3]; for (int i = 0; i < 3; i++) mid[i] = (v.local[0][i] + v.local[1][i]) * 0.5f;
            for (int e = 0; e < 2; e++) {
                float o[4], *r = v.rot[e];
                o[0] = q[3] * r[0] + q[0] * r[3] + q[1] * r[2] - q[2] * r[1]; o[1] = q[3] * r[1] - q[0] * r[2] + q[1] * r[3] + q[2] * r[0];
                o[2] = q[3] * r[2] + q[0] * r[1] - q[1] * r[0] + q[2] * r[3]; o[3] = q[3] * r[3] - q[0] * r[0] - q[1] * r[1] - q[2] * r[2];
                memcpy(r, o, sizeof o);
                float x = v.local[e][0] - mid[0], z = v.local[e][2] - mid[2], c = std::cos(2 * h), sn = std::sin(2 * h);
                v.local[e][0] = mid[0] + c * x + sn * z; v.local[e][2] = mid[2] - sn * x + c * z;
            }
        }
        if (float sa = g_slideAmp.load()) {  // lab `headslide A F` (build 67): the head moves sideways A cm at F Hz (parallax, unlike headsway)
            float t = (float)std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), 1000.0);
            float dx = sa * 0.01f * std::sin(6.28318f * g_slideHz.load() * t);
            for (int e = 0; e < 2; e++) v.local[e][0] += dx;
        }
        if (float fp = g_fakePitch.load()) {  // lab: as if the head tilted up by fp degrees (stage x axis; eyes lie on it)
            float h = fp * 0.0087266f, q[4] = {std::sin(h), 0, 0, std::cos(h)};
            for (int e = 0; e < 2; e++) {
                float o[4], *r = v.rot[e];
                o[0] = q[3] * r[0] + q[0] * r[3] + q[1] * r[2] - q[2] * r[1]; o[1] = q[3] * r[1] - q[0] * r[2] + q[1] * r[3] + q[2] * r[0];
                o[2] = q[3] * r[2] + q[0] * r[1] - q[1] * r[0] + q[2] * r[3]; o[3] = q[3] * r[3] - q[0] * r[0] - q[1] * r[1] - q[2] * r[2];
                memcpy(r, o, sizeof o);
            }
        }
        if (g_fakeLensOn.load()) {  // lab: a headset's lens on RigB's even null driver lens
            for (int e = 0; e < 2; e++) {
                float L = g_fakeLens[0], R = g_fakeLens[1];
                if (e == 1) { float t = L; L = -R; R = -t; }
                v.fov[e][0] = std::atan(L); v.fov[e][1] = std::atan(R); v.fov[e][2] = std::atan(g_fakeLens[2]); v.fov[e][3] = std::atan(g_fakeLens[3]);
            }
        }
        if (int sl = g_symLens.load()) {
            for (int e = 0; e < 2; e++) {
                float h = std::fmax(-v.fov[e][0], v.fov[e][1]); v.fov[e][0] = -h; v.fov[e][1] = h;
                if (sl >= 2) { float u = std::fmax(v.fov[e][2], -v.fov[e][3]); v.fov[e][2] = u; v.fov[e][3] = -u; }
            }
        }
        // Build 65 (Rebuilt Stereo, Enshrouded's "edge margin"): each eye is drawn and sent a little wider than the lens, so
        // when the head moves the held picture still has something past the edge (Steve: a flickering band at the left and
        // right edges of view). The headset shows only its lens, so the extra is cropped by the runtime.
        if (g_altEye && g_rbMode >= 2) {
            float mg = 1.f + g_rbMargin.load();
            for (int e = 0; e < 2; e++) for (int k = 0; k < 4; k++) v.fov[e][k] = std::atan(std::tan(v.fov[e][k]) * mg);
        }
        if (g_mode == 1) { g_pairViews = v; g_parity = 0; }
        else {
            g_parity = (int)(f & 1);
            if (!(f & 1)) g_pairViews = v;
            mul = (f & 1) ? 0.f : 2.f;
        }
    } else if (g_freeze) mul = 0.f;
    else if (g_seq.load() != 0.f) {
        g_parity = (int)(f & 1);
        mul = (f & 1) ? 0.f : 2.f;
    }
    if (g_freezeLab.load()) mul = 0.f;  // lab `freezevr 1`: game time stopped in VR too (rest screen tests: the bandit stays put)
    if (mul != 1.f) {
        *(float*)(app + 0x490) *= mul;
        *(float*)(app + 0x494) *= mul;
        if (ctx) for (int i = 0; i < 4; i++) *(float*)(ctx + 0x10 + 4 * i) *= mul;
    }
    if (ctx) {
        std::lock_guard<std::mutex> lk(g_dtLock);
        g_dtSum += *(float*)(ctx + 0x10);
    }
    return ret;
}

using PresentFn = void*(__fastcall*)(uint8_t*, void*, void*, void*);
static PresentFn o_present;
static LARGE_INTEGER g_qpf, g_winStart;
static uint64_t g_winFrames = 0;
static double g_maxGap = 0;
static LARGE_INTEGER g_lastPresent{};
static void __fastcall StatsMaybe();
// The eye copies go out at IDXGISwapChain::Present: the game's present function (hooked below) closes and executes the
// frame's command list itself, so a copy queued at its entry ran before the frame's own commands and took the picture
// of two draws earlier (one tick late; HOOK_MAP fifth pass). At the swap chain's Present every command of the draw is
// on the queue ahead of the mod's copy.
// Build 104 (2026-12-14): the game's Screen Brightness. The game applies it in its last output pass (run 306, the second
// CHdrOutputRenderNode, after the final layout node), which writes the back buffer. The eye pictures were saved before the
// final layout node (UI split), so brightness never reached the headset. With GameBrightness on, at Present the back
// buffer (that same draw's 3D picture, the UI already taken out and the picture put back by the UI callback, then the
// game's output pass) is copied over the eye's saved picture before it is sent or used for Rebuilt Stereo.
// Ini [Settings] GameBrightness (1 on, default; 0 off), lab `eyefinal 0/1`.
static std::atomic<uint64_t> c_eyeFinal{0}, c_eyeFinalSkip{0};
static ID3D12CommandAllocator* g_efAlloc[8] = {}; static ID3D12GraphicsCommandList* g_efList = nullptr;
static ID3D12Fence* g_efFence = nullptr; static uint64_t g_efVal = 0, g_efDone[8] = {}; static int g_efAt = 0;
static bool EyeFinalCopy(ID3D12CommandQueue* q, ID3D12Resource* bb, ID3D12Resource* dst) {
    if (!q || !bb || !dst) return false;
    D3D12_RESOURCE_DESC a = bb->GetDesc(), b = dst->GetDesc();
    static bool logged = false;
    if (!logged) { logged = true; Log("BRIGHT back buffer %llux%u format %d, saved eye picture %llux%u format %d: %s", a.Width, a.Height, (int)a.Format, b.Width, b.Height, (int)b.Format,
        (a.Width == b.Width && a.Height == b.Height && a.Format == b.Format) ? "eye pictures taken after the game's output pass" : "they differ, game brightness not applied"); }
    if (a.Width != b.Width || a.Height != b.Height || a.Format != b.Format) { c_eyeFinalSkip++; return false; }
    if (!g_efList) {
        ID3D12Device* dev = nullptr; if (FAILED(bb->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return false;
        bool ok = SUCCEEDED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void**)&g_efFence));
        for (int i = 0; ok && i < 8; i++) ok = SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&g_efAlloc[i]));
        if (ok) ok = SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_efAlloc[0], nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&g_efList));
        if (ok) g_efList->Close();
        dev->Release();
        if (!ok) { Log("BRIGHT copy list could not be made"); g_eyeFinal = 0; return false; }
    }
    int s = g_efAt;
    if (g_efFence->GetCompletedValue() < g_efDone[s]) { c_eyeFinalSkip++; return false; }
    g_efAt = (s + 1) % 8;
    g_efAlloc[s]->Reset(); g_efList->Reset(g_efAlloc[s], nullptr);
    D3D12_RESOURCE_BARRIER br{}; br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.pResource = bb; br.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT; br.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    g_efList->ResourceBarrier(1, &br);
    g_efList->CopyResource(dst, bb);  // dst stays in COPY_DEST, as the saved pictures are kept
    std::swap(br.Transition.StateBefore, br.Transition.StateAfter);
    g_efList->ResourceBarrier(1, &br);
    g_efList->Close(); ID3D12CommandList* ls[] = {g_efList}; q->ExecuteCommandLists(1, ls);
    q->Signal(g_efFence, ++g_efVal); g_efDone[s] = g_efVal;
    c_eyeFinal++;
    return true;
}
static void SubmitDraw(uint8_t* dev) {
    g_crumb = 10;
    if (dev) gpu::End(*(ID3D12CommandQueue**)(dev + 0x28f0), g_drawEye >= 0 && g_drawEye <= 2 ? g_drawEye : 3);
    int eyeNow = g_mode == 1 ? g_drawEye : g_renderEye;
    const wxr::Views& viewsNow = g_mode == 1 ? g_drawViews : g_renderViews;
    if (g_vrOn && eyeNow >= 0 && dev) {
        auto* sc = *(IDXGISwapChain3**)(dev + 0x28f8);
        auto* q = *(ID3D12CommandQueue**)(dev + 0x28f0);
        if (sc && !g_resizeHooked && g_eyeSizeMode) { HookResize(sc); }
        if (g_eventsProbe) HookEvents(q);
        ID3D12Resource* bb = nullptr;
        g_crumb = 11;
        if (sc && q && SUCCEEDED(sc->GetBuffer(sc->GetCurrentBackBufferIndex(), __uuidof(ID3D12Resource), (void**)&bb)) && bb) {
            D3D12_RESOURCE_DESC bd = bb->GetDesc();
            static int lastW = 0, lastH = 0;
            if ((int)bd.Width != lastW || (int)bd.Height != lastH) { lastW = (int)bd.Width; lastH = (int)bd.Height; Log("RENDERSIZE back buffer now %dx%d", lastW, lastH); }
            g_eyeNowW = lastW; g_eyeNowH = lastH; g_crumb = 12;
            bool sizeOk = !g_eyeSizeMode || (lastW == g_eyeTargetW && lastH == g_eyeTargetH);
            static bool hudLastSet = false;
            if (eyeNow == 2) hudLastSet = true; else if (eyeNow == 1) {} else if (eyeNow == 0 && g_finalLayout < 0) hudLastSet = false;
            bool first = eyeNow == 2 || (eyeNow == 0 && g_finalLayout < 0);
            if (sizeOk && g_hudPanel && (eyeNow == 0 || eyeNow == 1) && g_saved[eyeNow].exchange(0) && g_saveTex[eyeNow]) {
                // Sticky (build 4): a HUD saved in the last few draws is sent again rather than none, so a late copy
                // does not blink the HUD off for a frame (Steve saw flicker on the main menu with build 3).
                bool hud = g_hudPanel >= 2 && eyeNow == 0 && g_hudSaved && (int)(g_drawNo.load() - (uint32_t)g_hudSaved.load()) < 8 && g_hudTex;
                uint32_t no = g_savedNo[eyeNow], lag = g_drawNo - no;
                c_lagSum += lag; c_lagN++; if (lag > c_lagMax) c_lagMax = lag;
                const wxr::Views& vEye = (g_viewsTravel && lag < 12) ? g_viewRing[no & 15] : viewsNow;
                if (eyeNow == 0) (hud ? c_pHud : c_pNoHud)++;
                c_pSaved++;
                if (g_eyeFinal.load()) EyeFinalCopy(q, bb, g_saveTex[eyeNow]);
                if (wxr::GhostPhase() >= 1) {  // ghost 74g7: Ghost capture labels (draw, lag, eye drawn, camera yaw); nothing while idle
                    const RbDrawMats& r = g_rbDrawRing[no & 15]; const float* m = r.no == no ? r.vp[eyeNow] : g_rbVP[eyeNow];
                    bool ok = g_rbHaveVP; float yaw = ok ? atan2f(m[3], m[11]) * 57.29578f : 0.f;  // forward ~ the clip w column
                    wxr::MarkDraw(no, lag, eyeNow, yaw, ok);
                }
                if (g_altEye) {
                    bool hudA = g_hudPanel >= 2 && g_hudSaved && (int)(g_drawNo.load() - (uint32_t)g_hudSaved.load()) < 8 && g_hudTex;
                    g_altViews[eyeNow] = vEye; g_altHave[eyeNow] = true;
                    // Rebuilt Stereo (build 46): the eye not drawn is rebuilt for this tick from the drawn one, at its own camera.
                    g_rbRunNo = no; bool rebuilt = g_rbMode >= 2 && RbRun(q, eyeNow, eyeNow ^ 1); g_rbRunNo = 0;
                    if (hudA) wxr::SubmitEye(q, g_hudTex, 2, vEye, true, D3D12_RESOURCE_STATE_COPY_DEST);
                    if (hudA && g_hudWhite && g_hudSavedW && (int)(g_drawNo.load() - (uint32_t)g_hudSavedW.load()) < 8 && g_hudTexW)
                        wxr::SubmitEye(q, g_hudTexW, 3, vEye, false, D3D12_RESOURCE_STATE_COPY_DEST);  // build 67: the UI over white too
                    for (int e = 0; e < 2; e++) {
                        if (e != eyeNow && rebuilt) { if (e == 1) wxr::MarkRebuilt(e); wxr::SubmitEye(q, g_rbOut, e, vEye, e == 0 && !hudA, D3D12_RESOURCE_STATE_COPY_SOURCE); if (e == 0) wxr::MarkRebuilt(e); continue; }
                        if (!g_altHave[e] || !g_saveTex[e]) continue;
                        if (e != eyeNow) c_altHeldSent++;
                        wxr::SubmitEye(q, g_saveTex[e], e, g_altViews[e], e == 0 && !hudA, D3D12_RESOURCE_STATE_COPY_DEST);
                    }
                    goto submitted;
                }
                if (hud) wxr::SubmitEye(q, g_hudTex, 2, vEye, true, D3D12_RESOURCE_STATE_COPY_DEST);  // HUD first
                if (g_hudPanel >= 2 && eyeNow == 1 && g_hudWhite && g_hudSavedW && (int)(g_drawNo.load() - (uint32_t)g_hudSavedW.load()) < 8 && g_hudTexW)
                    wxr::SubmitEye(q, g_hudTexW, 3, vEye, false, D3D12_RESOURCE_STATE_COPY_DEST);  // the UI over white, before the pair closes
                wxr::SubmitEye(q, g_saveTex[eyeNow], eyeNow, vEye, eyeNow == 0 && !hud, D3D12_RESOURCE_STATE_COPY_DEST);
                submitted:;
                g_rbRunNo = no; RbAfterEye(q, eyeNow); g_rbRunNo = 0;
            } else if (sizeOk && eyeNow == 4) { c_pMono++; wxr::SubmitEye(q, bb, 0, viewsNow, true); wxr::SubmitEye(q, bb, 1, viewsNow, false); }
            else if (sizeOk) { c_pDirect++; wxr::SubmitEye(q, bb, eyeNow, viewsNow, first); }
            bb->Release();
            c_submits++;
        }
    }
}
using DxgiPresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
static DxgiPresentFn o_dxgiPresent;
static std::atomic<bool> g_dxgiPresentHooked{false};
// Build 5: Steve's build 4 ran at exactly 60 eye pairs a second on a 72 Hz headset (RigA log: 300 pairs per 5 s, 60 of
// 360 headset frames with no new picture), and RigB's flat monitor capped it at 144 presents a second. Render twice makes
// two Presents per tick, and the desktop window's Present waits for the monitor. The headset is the only clock that
// matters: the desktop window is shown with sync interval 0 (and tearing allowed when the swap chain supports it).
static std::atomic<uint64_t> c_presentSkipped{0};
static int g_freePresent = 1;  // ini FreePresent, lab `freepresent`
static HRESULT STDMETHODCALLTYPE H_dxgiPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    uint8_t* dev = g_presentDev;
    bool ours = dev && *(IDXGISwapChain**)(dev + 0x28f8) == sc;
    if (ours) { g_crumb = 1; SubmitDraw(dev); g_crumb = 2; }
    static bool told = false; static UINT tearing = 2;
    if (ours && tearing == 2) {
        DXGI_SWAP_CHAIN_DESC d{}; sc->GetDesc(&d);
        tearing = (d.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) ? 1 : 0;
        Log("PRESENT desktop window: game asks sync interval %u flags %x; swap effect %d, buffers %u, swap chain flags %x (tearing %s), windowed %d",
            sync, flags, (int)d.SwapEffect, d.BufferCount, d.Flags, tearing ? "allowed" : "not allowed", (int)d.Windowed);
    }
    if (ours && g_freePresent && g_vrOn) {
        if (!told) { told = true; Log("PRESENT desktop window freed from the monitor: sync interval %u -> 0%s", sync, tearing == 1 ? ", tearing allowed" : ""); }
        sync = 0;
        if (tearing == 1) flags |= DXGI_PRESENT_ALLOW_TEARING;
    }
    // Build 11: Steve's 60 pairs a second were the desktop window. Two Presents per tick on his 120 Hz monitor: DXGI Present
    // blocked 6.7 ms waiting for the monitor and the pair took exactly 16.67 ms (RigA log 2026-11-25). RigB's 144 Hz
    // monitor never showed it. The left eye's Present is not shown on the desktop (the eye pictures are already copied
    // above); only the right eye's goes to the window, one Present per tick. FreePresent 2 (default), 1 sync 0 only.
    if (ours && g_freePresent >= 3 && g_vrOn && g_drawEye == 0 && g_hudPanel >= 2 && g_saveTex[0]) { c_presentSkipped++; return S_OK; }  // lab only: crashed in Streamline
    int64_t q0 = Qpc();
    if (ours) g_crumb = 3;
    HRESULT hr = o_dxgiPresent(sc, sync, flags);
    if (ours) { g_crumb = 4; g_lastPresentQpc = Qpc(); t_dxgi += (uint64_t)(Qpc() - q0); n_dxgi++; }
    return hr;
}
static void HookDxgiPresent(IDXGISwapChain* sc) {
    if (!sc || g_dxgiPresentHooked.exchange(true)) return;
    void** vt = *(void***)sc;
    MH_STATUS st = MH_CreateHook(vt[8], (void*)H_dxgiPresent, (void**)&o_dxgiPresent);
    if (st == MH_OK) st = MH_EnableHook(vt[8]);
    Log("HOOKED IDXGISwapChain::Present %s (eye copies after the frame's commands)", MH_StatusToString(st));
}

static void* __fastcall H_present(uint8_t* dev, void* a2, void* a3, void* a4) {
    g_presentDev = dev;
    if (dev && !g_dxgiPresentHooked) {
        auto* sc0 = *(IDXGISwapChain3**)(dev + 0x28f8);
        if (sc0) HookDxgiPresent(sc0);
    }
    int64_t q0 = Qpc();
    void* r = o_present(dev, a2, a3, a4);
    t_present += (uint64_t)(Qpc() - q0); n_present++;
    c_present++;
    g_presentsTotal++;
    g_tidPresent = GetCurrentThreadId(); g_tidPresentW = g_tidPresent.load();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_lastPresent.QuadPart) {
        double gap = double(now.QuadPart - g_lastPresent.QuadPart) / g_qpf.QuadPart;
        if (gap > g_maxGap) g_maxGap = gap;
    }
    g_lastPresent = now;
    g_winFrames++;
    StatsMaybe();
    return r;
}

static void __fastcall StatsMaybe() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!g_winStart.QuadPart) { g_winStart = now; return; }
    double secs = double(now.QuadPart - g_winStart.QuadPart) / g_qpf.QuadPart;
    if (secs * 1000 < g_statsMs) return;
    double dt;
    {
        std::lock_guard<std::mutex> lk(g_dtLock);
        dt = g_dtSum;
        g_dtSum = 0;
    }
    uint64_t fr = g_winFrames, ticks = c_tick.exchange(0);
    uint8_t* app = App();
    int rate = app ? *(int*)(app + 0x484) : -1, rate2 = app ? *(int*)(app + 0x48c) : -1;
    float appDt = app ? *(float*)(app + 0x490) : 0.f;
    uint32_t paused = app ? *(uint32_t*)(app + 0x378) : 0;
    double f = fr ? double(fr) : 1.0;
    char slots[256] = {};
    int at = 0;
    for (int s = 0; s < 40; s++) {
        uint64_t v = c_vsrnSlot[s].exchange(0);
        if (v) at += snprintf(slots + at, sizeof slots - at, " s%d:%.2f", s, v / f);
    }
    Log("STAT %.1fs frames %llu (%.2f fps) ticks %llu max gap %.1f ms | game s per real s %.4f (dt sum %.3f) rate %d/%d appdt %.5f flags378 %x vsync opt %d fps opt %d"
        " | per frame: ctor %.2f viewbegin %.2f vsrn %.2f nodeA %.2f nodeB %.2f slotcopies %.2f | mask now %x ever %x | vsrn slots%s | tids tick %lu ctor %lu vsrn %lu present %lu",
        secs, (unsigned long long)fr, fr / secs, (unsigned long long)ticks, g_maxGap * 1000, dt / secs, dt, rate, rate2, appDt, paused,
        g_optVsync ? *g_optVsync : -1, g_optFps ? *g_optFps : -1, c_ctor.exchange(0) / f, c_viewBegin.exchange(0) / f, c_vsrn.exchange(0) / f,
        c_nodeA.exchange(0) / f, c_nodeB.exchange(0) / f, c_slotDone.exchange(0) / f, g_maskSeen.load(), g_maskOr.exchange(0), slots,
        g_tidTick.load(), g_tidCtor.load(), g_tidVsrn.load(), g_tidPresent.load());
    { uint64_t n = c_cullCalls.exchange(0); if (n) Log("CULLSTAT tests %llu dropped frustum %llu occluder %llu gpu %llu other %llu | model_lod %d lodplane %.2f",
        (unsigned long long)n, (unsigned long long)c_cullDrop[0].exchange(0), (unsigned long long)c_cullDrop[1].exchange(0),
        (unsigned long long)c_cullDrop[2].exchange(0), (unsigned long long)c_cullDrop[3].exchange(0), *(int32_t*)(g_base + 0x4141f80), g_lodPlane.load()); }
    { uint64_t q0 = c_qual[0].exchange(0), q1 = c_qual[1].exchange(0), q2 = c_qual[2].exchange(0), q3 = c_qual[3].exchange(0);
      if (q0 + q1 + q2 + q3) Log("QUALSTEP far %llu middle %llu near %llu other %llu | max distances %.0f %.0f (squared) | drawdist x%.2f",
        (unsigned long long)q0, (unsigned long long)q1, (unsigned long long)q2, (unsigned long long)q3, g_qualNearMax.exchange(0), g_qualFarMax.exchange(0), g_drawDistK.load()); }
    { uint64_t f = c_sideFrames.exchange(0); if (f || g_fovSlot[0].wrote != 0.f || g_visRad.load() > 0.f) Log("SIDEVIEW camuse %llu narrowed %llu, vis tests %llu widened %llu (%.0f deg), src %p narrowed %llu, want %.0f deg, frames %llu, writes %llu, free cam %p game %.1f ours %.1f, lock-on cam %p game %.1f", (unsigned long long)c_camUse.exchange(0), (unsigned long long)c_camUseNarrow.exchange(0), (unsigned long long)c_vis.exchange(0), (unsigned long long)c_visWide.exchange(0), g_visRad.load() * 57.29578f, (void*)g_lastSrc.load(), (unsigned long long)c_sideNarrow.exchange(0), g_sideDeg.load(), (unsigned long long)f, (unsigned long long)c_sideWrites.exchange(0), g_fovSlot[0].obj, g_fovSlot[0].orig, g_fovSlot[0].wrote, g_fovSlot[1].obj, g_fovSlot[1].orig); }
    if (o_limbEn) { uint64_t n = c_vigCalls.exchange(0); if (n) Log("VIGSTAT limb fade writes %llu, set to off %llu, game value %.4f", (unsigned long long)n, (unsigned long long)c_vigOver.exchange(0), g_vigGame.load()); }
    if (o_pfx) { uint8_t* st = g_pfxState.load(); float v[4] = {}; if (st) SafeRead(st + 0x117c, v, 16); Log("SHAFTSTAT setups %llu state %p SunProjPos %.3f %.3f %.3f %.3f", (unsigned long long)c_pfx.exchange(0), (void*)st, v[0], v[1], v[2], v[3]); }
    if (o_frustTest) Log("LIGHTSTAT frustum tests %llu dropped %llu pass-all %d", (unsigned long long)c_lightTest.exchange(0), (unsigned long long)c_lightDrop.exchange(0), g_lightPass.load());
    if (o_paramFind) Log("PARAMSTAT finds %llu vignette names %llu", (unsigned long long)c_paramFind.exchange(0), (unsigned long long)c_paramVig.exchange(0));
    { uint64_t t = c_primTicks.exchange(0); if (t) Log("PRIMLIST ticks %llu capacity %u max used %u full %llu", (unsigned long long)t, g_primCap.load(), g_primMax.exchange(0), (unsigned long long)c_primFull.exchange(0)); }
    wxr::Stats xs;
    wxr::TakeStats(&xs);
    { char gl[200]; gpu::TakeLine(gl, sizeof gl); if (gl[0]) Log("GPU per draw, average/max:%s", gl); }
    Log("EXEC mono draws (no 3D camera) %llu | HUD callbacks %llu failed %llu", (unsigned long long)c_monoDraws.exchange(0),
        (unsigned long long)c_uiCallbacks.exchange(0), (unsigned long long)c_uiCallbackFail.exchange(0));
    { uint64_t n = c_lagN.exchange(0), sum = c_lagSum.exchange(0), mx = c_lagMax.exchange(0);
      HistLog();
      Log("HEADAIM %s | aim ticks %llu (aim mode ticks %llu, pitch set to the head's %llu) | view turned back %.1f deg", g_headAimOn ? "on (HUD Follows head)" : "off", (unsigned long long)c_aimTicks.exchange(0), (unsigned long long)c_aimCalls.exchange(0), (unsigned long long)c_aimPitchSet.exchange(0), g_aimComp.load() * 57.2958f);
      {   // Build 24: CPU busy of the game's window and command threads (per 5 s) and GPU busy per draw with idle gaps
          // removed, to find what holds a pair when fpsVR (which only sees the mod's own XR device) shows headroom.
          static uint64_t lastWin = 0, lastCmd = 0; static ULONGLONG lastT = 0;
          auto cpu = [](DWORD tid) -> uint64_t { HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid); if (!h) return 0; FILETIME a, b, k, u; uint64_t r = 0;
              if (GetThreadTimes(h, &a, &b, &k, &u)) r = ((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime); CloseHandle(h); return r; };
          ULONGLONG now = GetTickCount64(); uint64_t w = g_tidPresent ? cpu(g_tidPresent) : 0, c = g_cmdTid ? cpu(g_cmdTid) : 0;
          { static uint64_t lastDual = 0; uint64_t d = c_uiDualPasses.load(); if (d != lastDual) { Log("UIDUAL second UI passes %llu", (unsigned long long)(d - lastDual)); lastDual = d; } }
          { static uint64_t lastSk = 0; uint64_t sk = dg::skipped.load(); if (sk != lastSk) { Log("REST filter draws left out %llu (Fast %d)", (unsigned long long)(sk - lastSk), (int)g_restFast.load()); lastSk = sk; } }
          if (lastT) { double span = (now - lastT) * 10000.0; Log("THREADS window thread busy %.0f%%, command thread busy %.0f%% | GPU busy per draw %.2f ms (gaps removed)", span > 0 ? 100.0 * (w - lastWin) / span : 0, span > 0 ? 100.0 * (c - lastCmd) / span : 0, gpu::TakeBusy()); }
          lastWin = w; lastCmd = c; lastT = now;
      }
      Log("FIX8 bits %d | shadow fits %llu, inside a pair %llu, with the flat lens %llu | effect camera writes %llu (lists %d, active %d, replaced %llu) | effect list begins %llu, inside a pair %llu, lock timeouts %llu | exposure write-backs skipped (left eye) %llu | fog swapped back %llu | hair steps zeroed (right eye) %llu",
          g_fix8, (unsigned long long)c_shadowFit.exchange(0), (unsigned long long)c_shadowFitInPair.exchange(0), (unsigned long long)c_shadowFlat.exchange(0), (unsigned long long)c_effCamWrites.exchange(0), g_effListN.load(), EffActive(), (unsigned long long)c_effReplaced.load(), (unsigned long long)c_effBegin.exchange(0), (unsigned long long)c_effBeginInPair.exchange(0), (unsigned long long)c_effLockTimeout.exchange(0),
          (unsigned long long)c_expoSkipped.exchange(0), (unsigned long long)c_fogSwapped.exchange(0), (unsigned long long)c_hairZeroed.exchange(0));
      Log("NEARZ cascade matrices %llu, near bound lowered %llu | mode %d extra %.0f | casters near z %.0f..%.0f, far z %.0f..%.0f, near jumps over 100 %llu | caster rect cuts the box %llu, record read while reset %llu", (unsigned long long)c_nearCalls.exchange(0), (unsigned long long)c_nearLowered.exchange(0), g_shadowNear.load(), g_nearExtra.load(), g_nearMin, g_nearMax, g_farMin, g_farMax, (unsigned long long)c_nearJumps, (unsigned long long)c_rectCut.exchange(0), (unsigned long long)c_anyZero.exchange(0));
      Log("CACHE shadow cache fix %d | cascade entries %llu, held on the second draw %llu | freeze pulses %llu | freeze object %p | freeze draws %llu, items %llu, empty %llu, on second draw %llu | second draw freezes cleared %llu, cache restored %llu, first draw matrices used %llu", g_cacheFix.load(), (unsigned long long)c_cacheEntries.exchange(0), (unsigned long long)c_cacheHeld.exchange(0), (unsigned long long)c_freezePulses.exchange(0), g_freezeObj ? (void*)*g_freezeObj : nullptr, (unsigned long long)c_freezeDraws.exchange(0), (unsigned long long)c_freezeItems.exchange(0), (unsigned long long)c_freezeEmpty.exchange(0), (unsigned long long)c_freezeSecond.exchange(0), (unsigned long long)c_cacheCleared.exchange(0), (unsigned long long)c_cacheRestored.exchange(0), (unsigned long long)c_cacheCopied.exchange(0));
      g_nearMin = 1e30f; g_nearMax = -1e30f; g_farMin = 1e30f; g_farMax = -1e30f; c_nearJumps = 0;
      Log("BAKED shadow setups %llu, baked draws %llu | record %llx mask +0xe08 %x, baked data +0x25c8 %llx | caster cascade tests %llu, in %llu | bakedmask %d castall %d",
          (unsigned long long)c_bakedSetup.exchange(0), (unsigned long long)c_bakedDraw.exchange(0), (unsigned long long)g_bakedLastRec.load(), g_bakedLastMask.load(), (unsigned long long)g_bakedLastData.load(),
          (unsigned long long)c_casterTests.exchange(0), (unsigned long long)c_casterIn.exchange(0), g_bakedMask.load(), g_castAll.load());
      Log("GPUCULL game's GPU occlusion culling %s (enable byte %d), ticks switched off by the mod %llu | packet +0x256: 0 x%llu, not 0 x%llu",
          g_gpuCull ? "left to the game" : "off while VR runs", g_gpuCullEnable ? *g_gpuCullEnable : -1, (unsigned long long)c_gpuCullOff.exchange(0),
          (unsigned long long)c_pkt256[0].exchange(0), (unsigned long long)c_pkt256[1].exchange(0));
      { uint64_t two, one; wxr::TakeHudCounts(&two, &one); Log("HUDPATH XR frames with the HUD from both pictures %llu, from one (fallback) %llu | UI covers %.0f%% (see-through %.0f%%)", (unsigned long long)two, (unsigned long long)one, wxr::HudCoverage() * 100, wxr::HudCoverageSoft() * 100); }
      { auto avg = [](std::atomic<uint64_t>& t, std::atomic<uint64_t>& n) { uint64_t nn = n.exchange(0), tt = t.exchange(0); return nn ? QpcMs((int64_t)(tt / nn)) : 0.0; };
        double mx0 = QpcMs((int64_t)t_execMax[0].exchange(0)), mx1 = QpcMs((int64_t)t_execMax[1].exchange(0));
        double e0 = avg(t_exec[0], n_exec[0]), e1 = avg(t_exec[1], n_exec[1]), pr = avg(t_present, n_present), dx = avg(t_dxgi, n_dxgi);
        { uint64_t n = n_pairGap.load(); WaitLog((double)n); }
        { uint64_t n = n_pairGap.exchange(0), g = t_pairGap.exchange(0), o = t_outside.exchange(0);
          if (n) Log("CPU pair to pair %.2f ms, of it outside the two eye draws %.2f ms | mod per pair: history %.3f ms, effect cameras %.3f ms", QpcMs((int64_t)(g / n)), QpcMs((int64_t)(o / n)),
                     QpcMs((int64_t)(t_hist.exchange(0) / n)), QpcMs((int64_t)(t_eff.exchange(0) / n))); }
        Log("CPU window thread per draw: left exec %.2f ms (max %.2f), right exec %.2f ms (max %.2f) | game present %.2f ms, of it DXGI Present %.2f ms | left eye Presents kept off the desktop %llu", e0, mx0, e1, mx1, pr, dx, (unsigned long long)c_presentSkipped.exchange(0)); }
      { uint64_t cf = c_cursorFix.exchange(0); if (cf) Log("CURSOR %llu reads corrected (cursor held at the screen edge)", (unsigned long long)cf); }
      Log("BRIGHT game brightness %s: eye pictures taken after the output pass %llu, skipped %llu", g_eyeFinal.load() ? "on" : "off", (unsigned long long)c_eyeFinal.exchange(0), (unsigned long long)c_eyeFinalSkip.exchange(0));
      Log("PATHS eye pictures from the saved copy %llu, one picture for both eyes %llu, straight from the back buffer %llu | pairs with HUD %llu without %llu",
          (unsigned long long)c_pSaved.exchange(0), (unsigned long long)c_pMono.exchange(0), (unsigned long long)c_pDirect.exchange(0),
          (unsigned long long)c_pHud.exchange(0), (unsigned long long)c_pNoHud.exchange(0));
      if (n) Log("VIEWS eye copy at Present is %.2f eye draws behind the window thread (max %llu); submitted with the %s views", sum / (double)n, (unsigned long long)mx, g_viewsTravel ? "copy's own" : "latest"); }
    Log("EXEC calls %llu without views %llu | UI skipped %llu drawn %llu nodes skipped %llu", (unsigned long long)c_exec.exchange(0), (unsigned long long)c_execNoRec.exchange(0),
        (unsigned long long)c_uiSkipped.exchange(0), (unsigned long long)c_uiDrawn.exchange(0), (unsigned long long)c_nodesSkipped.exchange(0));
    Log("XRSTAT state %d hz %d eyes matched %llu unmatched %llu submitted %llu | eyes in %u pairs %u skipped busy %u no slot %u | xr frames %u no new %u layers %u | wait %.2f/%.2f ms end %.2f/%.2f ms submit max %.2f ms | image %dx%d format %d",
        wxr::GetState(), g_hz.load(), (unsigned long long)c_eyeMatched.exchange(0), (unsigned long long)c_eyeUnmatched.exchange(0), (unsigned long long)c_submits.exchange(0),
        xs.eyesIn, xs.pairs, xs.skippedBusy, xs.skippedNoRing, xs.xrFrames, xs.xrNoNewImage, xs.layersSent, xs.waitMsAvg, xs.waitMsMax, xs.endMsAvg, xs.endMsMax, xs.submitMsMax, xs.eyeW, xs.eyeH, xs.format);
    g_winStart = now;
    g_winFrames = 0;
    g_maxGap = 0;
}


// ---------------------------------------------------------------- offline: the game's own network calls fail
static std::atomic<int> g_netLogged{0};
static void NetNote(const char* what, const char* host) {
    if (g_netLogged++ < 40) Log("NET blocked %s %s", what, host ? host : "");
}
using ConnectFn = int(WSAAPI*)(SOCKET, const sockaddr*, int);
using WsaConnectFn = int(WSAAPI*)(SOCKET, const sockaddr*, int, LPWSABUF, LPWSABUF, LPQOS, LPQOS);
using GaiFn = INT(WSAAPI*)(PCSTR, PCSTR, const ADDRINFOA*, PADDRINFOA*);
using GaiWFn = INT(WSAAPI*)(PCWSTR, PCWSTR, const ADDRINFOW*, PADDRINFOW*);
using GhbnFn = hostent*(WSAAPI*)(const char*);
static ConnectFn o_connect; static WsaConnectFn o_wsaConnect; static GaiFn o_gai; static GaiWFn o_gaiW; static GhbnFn o_ghbn;
static bool Loopback(const sockaddr* a) {
    if (a && a->sa_family == AF_INET) return (ntohl(((const sockaddr_in*)a)->sin_addr.s_addr) >> 24) == 127;
    if (a && a->sa_family == AF_INET6) return IN6_IS_ADDR_LOOPBACK(&((const sockaddr_in6*)a)->sin6_addr);
    return false;
}
static int WSAAPI H_connect(SOCKET s, const sockaddr* a, int n) {
    if (Loopback(a)) return o_connect(s, a, n);
    char buf[64] = {};
    if (a && a->sa_family == AF_INET) inet_ntop(AF_INET, &((const sockaddr_in*)a)->sin_addr, buf, sizeof buf);
    NetNote("connect", buf);
    WSASetLastError(WSAENETUNREACH);
    return SOCKET_ERROR;
}
static int WSAAPI H_wsaConnect(SOCKET s, const sockaddr* a, int n, LPWSABUF b, LPWSABUF c, LPQOS d, LPQOS e) {
    if (Loopback(a)) return o_wsaConnect(s, a, n, b, c, d, e);
    NetNote("WSAConnect", nullptr);
    WSASetLastError(WSAENETUNREACH);
    return SOCKET_ERROR;
}
static INT WSAAPI H_gai(PCSTR host, PCSTR port, const ADDRINFOA* h, PADDRINFOA* out) {
    if (host && (!_stricmp(host, "localhost") || !strncmp(host, "127.", 4))) return o_gai(host, port, h, out);
    NetNote("getaddrinfo", host);
    if (out) *out = nullptr;
    return WSAHOST_NOT_FOUND;
}
static INT WSAAPI H_gaiW(PCWSTR host, PCWSTR port, const ADDRINFOW* h, PADDRINFOW* out) {
    if (host && (!_wcsicmp(host, L"localhost") || !wcsncmp(host, L"127.", 4))) return o_gaiW(host, port, h, out);
    char b[256] = {};
    if (host) WideCharToMultiByte(CP_UTF8, 0, host, -1, b, sizeof b - 1, nullptr, nullptr);
    NetNote("GetAddrInfoW", b);
    if (out) *out = nullptr;
    return WSAHOST_NOT_FOUND;
}
static hostent* WSAAPI H_ghbn(const char* host) {
    NetNote("gethostbyname", host);
    WSASetLastError(WSAHOST_NOT_FOUND);
    return nullptr;
}
#ifdef WOLONGVR_LAB  // lab builds only (define WOLONGVR_LAB); release builds leave the save-account probe out
// Lab probe (2026-12-12, Aoye glare): [Probe] SpoofAccount=<Steam account id>. A player's save is encrypted for his own
// Steam account (header +0x10 = account id) and the game reads saves from Savedata\<account id>. With this set, ISteamUser
// GetSteamID (vtable slot 2, hidden return pointer) reports that account id, so the game opens that player's save folder.
// Lab only, never in a release ini; changes nothing outside this process.
namespace spoof {
  static uint32_t g_id = 0; static std::atomic<int> calls{0};
  using GetId = uint64_t* (__fastcall*)(void*, uint64_t*); static GetId oGetId = nullptr;
  static uint64_t* __fastcall HGetId(void* self, uint64_t* out) {
    uint64_t* r = oGetId(self, out); int n = ++calls;
    if (out && g_id) { uint64_t was = *out; *out = (was & 0xFFFFFFFF00000000ull) | g_id;
      if (n <= 8) Log("SPOOF GetSteamID call %d from %p: account %u -> %u", n, _ReturnAddress(), (uint32_t)was, g_id); }
    return r; }
  using FindUser = void* (__cdecl*)(int, const char*); static FindUser oFind = nullptr;
  static void* __cdecl HFind(int h, const char* ver) {
    void* p = oFind(h, ver);
    if (p && ver && !strncmp(ver, "SteamUser0", 10) && !oGetId) { void* f = (*(void***)p)[2];
      MH_STATUS st = MH_CreateHook(f, (void*)HGetId, (void**)&oGetId); if (st == MH_OK) st = MH_EnableHook(f);
      Log("SPOOF hooked %s GetSteamID %p %s", ver, f, MH_StatusToString(st)); }
    return p; }
  static void Install(uint32_t id) {
    g_id = id; HMODULE m = GetModuleHandleW(L"steam_api64.dll"); if (!m) m = LoadLibraryW(L"steam_api64.dll");
    void* t = m ? (void*)GetProcAddress(m, "SteamInternal_FindOrCreateUserInterface") : nullptr;
    MH_STATUS st = t ? MH_CreateHook(t, (void*)HFind, (void**)&oFind) : MH_ERROR_FUNCTION_NOT_FOUND; if (st == MH_OK) st = MH_EnableHook(t);
    Log("SPOOF account %u (lab probe) FindOrCreateUserInterface hook %s", id, MH_StatusToString(st)); }
}
#endif  // WOLONGVR_LAB
static void BlockNetwork() {
    HMODULE ws = LoadLibraryW(L"ws2_32.dll");
    struct { const char* n; void* d; void** o; } h[] = {{"connect", (void*)H_connect, (void**)&o_connect},
        {"WSAConnect", (void*)H_wsaConnect, (void**)&o_wsaConnect}, {"getaddrinfo", (void*)H_gai, (void**)&o_gai},
        {"GetAddrInfoW", (void*)H_gaiW, (void**)&o_gaiW}, {"gethostbyname", (void*)H_ghbn, (void**)&o_ghbn}};
    int ok = 0;
    for (auto& x : h) {
        void* t = ws ? (void*)GetProcAddress(ws, x.n) : nullptr;
        if (t && MH_CreateHook(t, x.d, x.o) == MH_OK && MH_EnableHook(t) == MH_OK) ok++;
    }
    Log("NET offline: %d of 5 ws2_32 calls blocked for the game process (loopback allowed)", ok);
}

// Lab probe: a hardware write watch on one address (Dr0, all game threads). `hwbp <hex>` arms it, `hwbpoff` disarms
// and logs each writing instruction seen (exe RVA) and how often.
static std::atomic<uintptr_t> g_hwRip[16]{}; static std::atomic<uint32_t> g_hwHits[16]{}; static PVOID g_hwVeh = nullptr; static std::atomic<uint64_t> g_hwRax{0}, g_hwRbx{0}, g_hwRcx{0};
static LONG CALLBACK HwVeh(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(e->ContextRecord->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
    uintptr_t rip = (uintptr_t)e->ContextRecord->Rip;
    if (!g_hwRax.load()) { g_hwRbx = e->ContextRecord->Rbx; g_hwRcx = e->ContextRecord->Rcx; g_hwRax = e->ContextRecord->Rax; }
    for (int i = 0; i < 16; i++) {
        uintptr_t v = g_hwRip[i].load();
        if (v == rip) { g_hwHits[i]++; break; }
        if (!v) { uintptr_t z = 0; if (g_hwRip[i].compare_exchange_strong(z, rip) || z == rip) { g_hwHits[i]++; break; } }
    }
    e->ContextRecord->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION;
}
static int g_hwRw = 1;  // 1 write watch, 3 read or write (lab `hwbprw`)
static void HwArm(uintptr_t addr) {
    if (!g_hwVeh) g_hwVeh = AddVectoredExceptionHandler(1, HwVeh);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 te{sizeof te}; int n = 0;
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!t) continue;
        SuspendThread(t); CONTEXT c{}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(t, &c)) {
            c.Dr0 = addr; c.Dr6 = 0;
            c.Dr7 = addr ? ((c.Dr7 & ~0xF0003ull) | 1ull | ((uint64_t)g_hwRw << 16) | (3ull << 18)) : (c.Dr7 & ~0xF0003ull);
            if (SetThreadContext(t, &c)) n++;
        }
        ResumeThread(t); CloseHandle(t);
    }
    CloseHandle(snap);
    Log("HWBP %s %p on %d threads (first hit rax %llx rbx %llx rcx %llx)", addr ? "armed" : "off", (void*)addr, n, (unsigned long long)g_hwRax.load(), (unsigned long long)g_hwRbx.load(), (unsigned long long)g_hwRcx.load());
    if (addr) { g_hwRax = 0; g_hwRbx = 0; g_hwRcx = 0; }
    if (!addr) for (int i = 0; i < 16; i++) if (uintptr_t r = g_hwRip[i].exchange(0))
        Log("HWBP writer exe+%zx (after the write) hits %u", Rva((uint8_t*)r), g_hwHits[i].exchange(0));
}

// ---------------------------------------------------------------- commands
static void Command(const std::string& line) {
    char w[64] = {};
    float a = 0, b = 0;
    int n = sscanf_s(line.c_str(), "%63s %f %f", w, (unsigned)sizeof w, &a, &b);
    if (n < 1) return;
    std::string c = w;
    uint8_t* app = App();
    if (c == "hudsecs") { g_hudSecsMs = (int)a; Log("LAB hudsecs %d ms", (int)a); }
    if (c == "hudback") { g_hudBack = (int)a; Log("LAB hudback %d %% (the HUD level that ends a cutscene; 1.1 used 30)", (int)a); }
    if (c == "cinehold") { g_cineHold = (int)a; Log("LAB cinehold %d (0 = 1.1 rule, 1 = hold for the whole void)", (int)a); }
    if (c == "lookmatch") { g_lookMatch = (int)a; Log("LAB lookmatch %d", (int)a); }
    if (c == "lookmatchb") { g_lookMatchB = (int)a; Log("LAB paired B look match %d", (int)a); }
    if (c == "modellod") { int32_t* m = (int32_t*)(g_base + 0x4141f80); int o = *m; *m = (int)a; Log("LAB modellod %d -> %d (0 HIGH 1 NORMAL 2 LOW)", o, (int)a); }
    if (c == "hwbp") { char hx[64] = {}; unsigned long long ad = 0; if (sscanf_s(line.c_str(), "%*s %llx", &ad) == 1) HwArm((uintptr_t)ad); }
    if (c == "hwbpoff") HwArm(0);
    if (c == "hwbprw") { unsigned long long ad = 0; if (sscanf_s(line.c_str(), "%*s %llx", &ad) == 1) { g_hwRw = 3; HwArm((uintptr_t)ad); g_hwRw = 1; } }
    if (c == "camwide") { g_camWide = (int)a; Log("LAB camwide %d (applied %llu)", (int)a, (unsigned long long)c_camWide.load()); }
    if (c == "lightpass") { g_lightPass = (int)a; Log("LAB lightpass %d", (int)a); }
    if (c == "shaftnow") { uint8_t* st = g_pfxState.load(); float v[4] = {}; if (st) SafeRead(st + 0x117c, v, 16); Log("LAB shaft state %p SunProjPos %.3f %.3f %.3f %.3f", (void*)st, v[0], v[1], v[2], v[3]); }
    if (c == "vigoff") { g_vigOff = a != 0.f; Log("LAB vignette %s (game's limb fade %.4f)", a != 0.f ? "off" : "game's", g_vigGame.load()); }
    else if (c == "uinarrow") { g_uiNarrow = (int)a; Log("LAB ui narrow %d", (int)a); }
    else if (c == "viswide") { g_visRad = a * 0.01745329f; Log("LAB visibility test FOV %.0f deg (0 = game's)", a); }
    else if (c == "sidenarrow") { g_sideNarrow = (int)a; Log("LAB side narrow %d", (int)a); }
    else if (c == "sideview") { g_sideDeg = a; Log("LAB side view %.0f deg (0 = game's)", a); }
    if (c == "drawdist") { DrawDistSet(a); Log("LAB drawdist x%.2f (High factor %.3f)", g_drawDistK.load(), g_drawDistF ? *g_drawDistF : 0.f); }
    if (c == "lodscale") { g_lodScale = a > 0 ? a : 1.f; Log("LAB lodscale %.2f (LOD picks last 5 s %llu)", g_lodScale.load(), (unsigned long long)c_lodSel.exchange(0)); }
    if (c == "lodplane") { g_lodPlane = a > 0 ? a : 1.f; Log("LAB lodplane %.2f", g_lodPlane.load()); }
    if (c == "lodinfo") { const float* cp = *(const float**)(g_base + 0x3118b50);
        Log("LODINFO model_lod %d shadow_q %d shadow_dist %d | pos@3118b50 %.1f %.1f %.1f", *(int32_t*)(g_base + 0x4141f80),
            *(int32_t*)(g_base + 0x4141f58), *(int32_t*)(g_base + 0x4141f5c), cp ? cp[0] : 0.f, cp ? cp[1] : 0.f, cp ? cp[2] : 0.f); }
    if (c == "movefix") { g_moveFix = (int)a; Log("LAB movefix %d (calls %d, fixes %d, big %d)", (int)a, g_miCalls.load(), g_miFixes.load(), g_miBig.load()); }
    if (c == "eyefinal") { g_eyeFinal = (int)a; Log("LAB eyefinal %d", (int)a); }  // build 104 (own if)
    if (c == "symlens") { g_symLens = (int)a; Log("LAB symlens %d", (int)a); }
    if (c == "fakelens") { float t[4] = {}; int k = sscanf_s(line.c_str(), "%*s %f %f %f %f", &t[0], &t[1], &t[2], &t[3]);
        if (k == 4) { memcpy(g_fakeLens, t, sizeof t); g_fakeLensOn = 1; } else g_fakeLensOn = 0;
        Log("LAB fakelens %s %.3f %.3f %.3f %.3f", g_fakeLensOn.load() ? "on" : "off", t[0], t[1], t[2], t[3]); }  // build 93 (own ifs)
    if (c == "lookprobe") { g_lookProbe = (int)a; Log("LAB lookprobe %d", (int)a); }  // build 91 (own if: the else-if chain is at the compiler limit)
    if (c == "camdump") g_camDump = true;
    else if (c == "eye") g_eye = a;
    else if (c == "ctl") g_ctl = a != 0;
    else if (c == "freeze") g_freeze = a != 0;
    else if (c == "cutview") { g_set.cutScreen = (int)a; Log("LAB cutscenes %s", a ? "3D" : "Screen"); }
    else if (c == "voidsoft") { wxr::SetVoidSoft(a / 100.f); Log("LAB voidsoft %d%%", (int)a); }
    else if (c == "freezevr") { g_freezeLab = a != 0; Log("LAB freezevr %d", (int)a); }
    else if (c == "seq") g_seq = a;
    else if (c == "recenter") wxr::Recenter();
    else if (c == "hudplane") g_hudPlane = (int)a;
    else if (c == "hudprobe") g_hudProbe = 4;
    else if (c == "uiskip") g_uiSkipMask = (int)a;
    else if (c == "psskip") { uint64_t h = 0; sscanf_s(line.c_str(), "%*s %llx", &h); dg::skipPs = h;
        if (!dg::hooked && GameQueue()) { ID3D12Device* dev = nullptr; GameQueue()->GetDevice(__uuidof(ID3D12Device), (void**)&dev);
            ID3D12CommandAllocator* al = nullptr; ID3D12GraphicsCommandList* cl = nullptr;
            if (dev && SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&al)) &&
                SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&cl))) { dg::HookAll(cl); cl->Release(); al->Release(); }
            if (dev) dev->Release(); }
        Log("LAB psskip %016llx (skipped so far %llu)", (unsigned long long)h, (unsigned long long)dg::skipped.load()); }
    else if (c == "drawgpu") { dg::node = (int)a; Log("LAB drawgpu node %d", (int)a); }
    else if (c == "nodegpu") { ng::state = 1; Log("LAB nodegpu armed"); }
    else if (c == "nodegpuread") {
        if (ng::state != 3 || !ng::rb) Log("LAB nodegpuread not ready (state %d)", ng::state.load());
        else { if (!ng::freq && GameQueue()) GameQueue()->GetTimestampFrequency(&ng::freq);
            void* p = nullptr; D3D12_RANGE r{0, (SIZE_T)ng::kN * 8};
            if (ng::freq && SUCCEEDED(ng::rb->Map(0, &r, &p))) { const uint64_t* t = (const uint64_t*)p; int n = ng::count;
                std::vector<std::pair<double, int>> v; double tot = (t[n] > t[0]) ? double(t[n] - t[0]) * 1000.0 / ng::freq : 0; int lists = 0;
                for (int i = 0; i < n; i++) { if (i && ng::listAt[i] != ng::listAt[i - 1]) lists++; double ms = t[i + 1] > t[i] ? double(t[i + 1] - t[i]) * 1000.0 / ng::freq : 0; v.push_back({ms, i}); }
                std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
                std::string o; char b[48]; for (int k = 0; k < 25 && k < (int)v.size(); k++) { snprintf(b, sizeof b, " %d:%zx=%.2f", v[k].second, ng::vt[v[k].second], v[k].first); o += b; }
                Log("LAB nodegpuread %d nodes, %.2f ms first to last, list changes %d | top:%s", n, tot, lists, o.c_str());
                std::string all; for (int i = 0; i < n; i++) { snprintf(b, sizeof b, " %d=%.2f", i, t[i + 1] > t[i] ? double(t[i + 1] - t[i]) * 1000.0 / ng::freq : 0.0); all += b; }
                Log("LAB nodegpu all:%s", all.c_str());
                const int dn = dg::an.load() < dg::kN ? dg::an.load() : dg::kN; ID3D12CommandQueue* gq = GameQueue();
                if (dg::node.load() >= 0 && dn > 1 && gq) {
                    ID3D12Device* dev = nullptr; gq->GetDevice(__uuidof(ID3D12Device), (void**)&dev);
                    ID3D12CommandAllocator* al = nullptr; ID3D12GraphicsCommandList* cl = nullptr; ID3D12Fence* fe = nullptr;
                    dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&al);
                    dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&cl);
                    dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void**)&fe);
                    cl->ResolveQueryData(dg::heap, D3D12_QUERY_TYPE_TIMESTAMP, 0, (UINT)dn, dg::rb, 0); cl->Close();
                    ID3D12CommandList* ls2[] = {cl}; gq->ExecuteCommandLists(1, ls2); gq->Signal(fe, 1);
                    for (int w = 0; w < 200 && fe->GetCompletedValue() < 1; w++) Sleep(5);
                    void* q = nullptr; D3D12_RANGE r2{0, (SIZE_T)dg::kN * 8};
                    if (fe->GetCompletedValue() >= 1 && SUCCEEDED(dg::rb->Map(0, &r2, &q))) { const uint64_t* u = (const uint64_t*)q;
                        const int nd = dg::node.load(); const uint64_t w0 = t[nd], w1 = t[nd + 1];
                        std::vector<int> ord; for (int i = 0; i < dn; i++) if (u[i]) ord.push_back(i);
                        std::sort(ord.begin(), ord.end(), [&](int x, int y) { return u[x] < u[y]; });
                        std::vector<std::pair<double, int>> in; double sum = 0; int cnt = 0; std::map<uint32_t, int> tids;
                        for (size_t k = 0; k + 1 < ord.size(); k++) { int i = ord[k]; if (u[i] < w0 || u[i] >= w1) continue;
                            double ms = double(u[ord[k + 1]] - u[i]) * 1000.0 / ng::freq; in.push_back({ms, i}); sum += ms; cnt++; tids[dg::recTid[i]]++; }
                        std::sort(in.begin(), in.end(), [](auto& x, auto& y) { return x.first > y.first; });
                        std::string th; char b3[40]; for (auto& kv : tids) { snprintf(b3, sizeof b3, " %u:%d", kv.first, kv.second); th += b3; }
                        Log("LAB drawgpu pipelines seen %llu", (unsigned long long)pso::made.load());
                        Log("LAB drawgpu node %d window %.2f ms: %d of %d captured calls inside, their gaps sum %.2f ms | threads%s", nd,
                            double(w1 - w0) * 1000.0 / ng::freq, cnt, dn, sum, th.c_str());
                        std::string o2; char b2[128]; for (int k = 0; k < 40 && k < (int)in.size(); k++) { const auto& R = dg::rec[in[k].second];
                            snprintf(b2, sizeof b2, " [%d %c %u,%u,%u ps %016llx vp %.0fx%.0f %.3f]", in[k].second, R.kind, R.a, R.b, R.c, (unsigned long long)pso::Of(R.pso), R.vw, R.vh, in[k].first); o2 += b2;
                            if (o2.size() > 1500) { Log("LAB drawgpu%s", o2.c_str()); o2.clear(); } }
                        if (!o2.empty()) Log("LAB drawgpu%s", o2.c_str());
                        D3D12_RANGE none2{0, 0}; dg::rb->Unmap(0, &none2); } else Log("LAB drawgpu resolve did not finish");
                    fe->Release(); cl->Release(); al->Release(); dev->Release(); }
                D3D12_RANGE none{0, 0}; ng::rb->Unmap(0, &none); } ng::state = 0; } }
    else if (c == "gpunow") Log("LAB gpunow %.2f ms busy per draw since last read", gpu::TakeBusy());
    else if (c == "nodelog") { g_nodeLogBuf.clear(); g_nodeLogReq = 2; }
    else if (c == "nodeskip") { size_t v[8] = {}; int k = sscanf_s(line.c_str(), "%*s %zx %zx %zx %zx %zx %zx %zx %zx", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
        int m = 0; for (int i = 0; i < k && i < 8; i++) if (v[i]) g_skipVt[m++] = v[i]; g_skipN = m; Log("LAB nodeskip %d vtables (skipped so far %llu)", m, (unsigned long long)c_nodeSkipLab); }
    else if (c == "mono") g_forceMono = (int)a;
    else if (c == "events") g_eventsProbe = (int)a;
    else if (c == "travel") g_viewsTravel = (int)a;
    else if (c == "eyedump") g_eyeDump = true;
    else if (c == "effdump") g_effDump = true;
    else if (c == "cullfov") g_cullLodFov = (int)a;
    else if (c == "cullnarrow") g_cullNarrow = (int)a;
    else if (c == "shadowflat") g_shadowFlat = (int)a;
    else if (c == "bakedmask") g_bakedMask = (int)a;
    else if (c == "castall") g_castAll = (int)a;
    else if (c == "decoupled") g_set.decoupled = (int)a;
    else if (c == "fakeyaw") g_fakeYaw = a;
    else if (c == "headsway") { g_swayAmp = a; g_swayHz = b > 0 ? b : 0.5f; }
    else if (c == "headslide") { g_slideAmp = a; g_slideHz = b > 0 ? b : 0.5f; }
    else if (c == "fakepitch") g_fakePitch = a;
    else if (c == "eyetest") g_eyeTest = (int)a;
    else if (c == "cullwide") g_cullWide = a;
    else if (c == "shadownear") g_shadowNear = (int)a;
    else if (c == "nearextra") g_nearExtra = a;
    else if (c == "nearlog") g_nearLog = (int)a;
    else if (c == "eyegap") g_eyeGap = (int)a;
    else if (c == "cachefix") g_cacheFix = (int)a;
    else if (c == "cachelog") g_cacheLog = (int)a;
    else if (c == "cacheslots") g_cacheSlots = (int)a;
    else if (c == "cachediff") g_cacheDiff = 1;
    else if (c == "gsguard") g_gsGuard = (int)a;
    else if (c == "sllog") g_slLog = (int)a;
    else if (c == "rebuild") { g_rbMode = (int)a; bool have; { std::lock_guard<std::mutex> lk(g_rbMx); have = g_rbTag[0].res && g_rbTag[1].res; } if (a && !have && g_slState) *g_slState = 0; Log("LAB rebuild mode %d%s", (int)a, a && !have ? " (DLSS setup run again to see its tags)" : ""); }
    else if (c == "rbnear") g_rbNearer = a;
    else if (c == "rbmove") g_rbMoveThr = a;
    else if (c == "rblum") g_rbLumThr = a;
    else if (c == "rbobj") g_rbObjScale = a;
    else if (c == "aimlog") g_aimLog = (int)a;
    else if (c == "rbjit") g_rbJitSign = a;
    else if (c == "rbclose") { g_rbCloseR = (int)a; if (b > 0) g_rbCloseMin = (int)b; Log("LAB close depth r %d min %d", g_rbCloseR.load(), g_rbCloseMin.load()); }
    else if (c == "rbedgecol") { g_rbEdgeCol = (int)a; Log("LAB rbedgecol %d", (int)a); }
    else if (c == "rbedgecolb") { g_rbEdgeColB = (int)a; Log("LAB paired B edge colour %d", (int)a); }
    else if (c == "rbcloseb") { g_rbCloseRB = (int)a; if (b > 0) g_rbCloseMinB = (int)b; Log("LAB paired B close depth r %d min %d", g_rbCloseRB.load(), g_rbCloseMinB.load()); }
    else if (c == "rbclosetol") { g_rbCloseTol = a; Log("LAB close tolerance %.3f", a); }
    else if (c == "rbjitb") { if (line.find("off") != std::string::npos) g_rbJitBOn = 0; else { g_rbJitBx = a; g_rbJitBy = b; g_rbJitBOn = 1; } Log("LAB paired B jitter sign %s x %.0f y %.0f", g_rbJitBOn ? "on" : "off", g_rbJitBx.load(), g_rbJitBy.load()); }
    else if (c == "rbothercam") g_rbOtherCam = (int)a;
    else if (c == "vdlog") g_vdLog = (int)a;
    else if (c == "histb") g_histB = (int)a;
    else if (c == "rbfilter") { g_rbFilter = (int)a; Log("LAB rbfilter %d", (int)a); }
    else if (c == "rbpairf") { g_rbFiltB = (int)a; g_rbVizB = a < 0; }
    else if (c == "rbmargin") g_rbMargin = a;
    else if (c == "slconst") g_slConstLog = (int)a;
    else if (c == "stereo") { DevSetRebuilt(a != 0); Log("LAB stereo %s", a ? "Rebuilt" : "Native"); }
    else if (c == "jitprobe") { g_jitProbe = (int)a; for (auto& x : g_jp) x = JitAcc{}; Log("LAB jitprobe %d", (int)a); }
    else if (c == "jitlog") Log("JIT left %.3f %.3f right %.3f %.3f (depth copies: left %.3f %.3f right %.3f %.3f)", g_rbJitNow[0][0], g_rbJitNow[0][1], g_rbJitNow[1][0], g_rbJitNow[1][1], g_rbJitDepth[0][0], g_rbJitDepth[0][1], g_rbJitDepth[1][0], g_rbJitDepth[1][1]);
    else if (c == "aimpitchabs") g_aimPitchAbs = (int)a;
    else if (c == "rbmvfix") g_rbMvFixOn = (int)a;
    else if (c == "rbmvcopy") g_rbMvCopyFlag = (int)a;
    else if (c == "rbviz") g_rbVizAll = a != 0;
    else if (c == "rbpairp") { float nb = 0, mb = 0, lb = 0; int eb = -1; sscanf_s(line.c_str(), "%*s %f %f %f %d", &nb, &mb, &lb, &eb); g_rbNearB = nb; g_rbMoveB = mb; g_rbLumB = lb; g_rbEdgeB = eb; Log("LAB paired B: nearer %.3f move %.4f lum %.3f edge %d", nb, mb, lb, eb); }
    else if (c == "rbring") { g_rbRingOn = (int)a; Log("LAB rbring %d", (int)a); }
    else if (c == "rbtime") { g_rbTimeOn = (int)a; Log("LAB rbtime %d", (int)a); }
    else if (c == "rbedge") { g_rbEdge = (int)a; Log("LAB rbedge %d", (int)a); }
    else if (c == "rbpair") { char b[300] = {}; int ma = 3, mb = 4; sscanf_s(line.c_str(), "%*s %299s %d %d", b, (unsigned)sizeof b, &ma, &mb); g_rbScorePath = b; g_rbPairA = ma; g_rbPairB = mb; g_rbScoreStep = 1; }
    else if (c == "rbscore1") g_rbPairA = -1;
    else if (c == "rbscore") { char b[300] = {}; sscanf_s(line.c_str(), "%*s %299s", b, (unsigned)sizeof b); g_rbScorePath = b; g_rbScoreStep = 1; g_rbPairA = -1; }
    else if (c == "rbdump") { char b[300] = {}; sscanf_s(line.c_str(), "%*s %299s", b, (unsigned)sizeof b); g_rbDumpPath = b; g_rbDumpLeft = 3; }
    else if (c == "retag0") { if (g_slState) *g_slState = 0; Log("LAB DLSS state back to 0 (setup)"); }
    else if (c == "retag") { if (g_slState) *g_slState = 1; Log("LAB DLSS state back to 1: the game tags its resources again"); }
    else if (c == "alteye") { g_altEye = (int)a; g_altHave[0] = g_altHave[1] = false; Log("LAB alternate eye %s", a ? "on" : "off"); }
    else if (c == "dlsslive") { *(int*)(g_base + 0x4141fa8) = (int)a; if (uint8_t* ap = App()) ap[0x928] = 1; Log("LAB dlss mode option -> %d, re-apply asked", (int)a); }
    else if (c == "freezepulse") g_freezePulse = 1;
    else if (c == "fromgame") g_fromGame = (int)a;
    else if (c == "freepresent") g_freePresent = (int)a;
    else if (c == "gpucull") g_gpuCull = (int)a;
    else if (c == "fix8") g_fix8 = (int)a;
    else if (c == "followgpu") g_followGpu = (int)a;
    else if (c == "truerate") wxr::SetTrueRate((int)a);
    else if (c == "aimsign") { g_aimYawSign = a; g_aimPitchSign = b; }
    else if (c == "snap") menu::g_snapAt = GetTickCount64();
    else if (c == "void") wxr::SetVoidMode((int)a);
    else if (c == "yawlog") g_yawLog = (int)a;
    else if (c == "hist") { g_hist = (int)a; HistReset(); if (g_slReset) *g_slReset = 1; }
    else if (c == "lensfields") g_lensFields = (int)a;
    else if (c == "hudwhite") g_hudWhite = (int)a;
    else if (c == "cinerate") { g_cineRate = (int)a; Log("LAB cinerate %d", (int)a); }
    else if (c == "cinsmooth") { wxr::SetCinSmooth((int)a); Log("LAB cutscene smoothing %d", (int)a); }
    else if (c == "cindump") { char b[300]; sscanf_s(line.c_str(), "%*s %299s", b, (unsigned)sizeof b); wxr::CinDump(b); }
    else if (c == "ghostarm") { bool ok = wxr::GhostArm(a != 0); Log("LAB ghost capture %s%s", a ? "armed" : "off", ok ? "" : " (failed)"); }  // build 83: the menu row is gone
    else if (c == "uidual") { g_uiDual = (int)a; Log("LAB uidual %d", (int)a); }
    else if (c == "altwhite") { g_altWhiteMode = (int)a; Log("ALTUI white on mode %d", g_altWhiteMode); }
    else if (c == "hudpanel" && g_cbTableOk) g_hudPanel = (int)a;
    else if (c == "uipair" && g_resIdRender && n >= 3) { *(int*)(g_resIdRender - 8) = (int)a; *(int*)(g_resIdRender - 4) = (int)b; }
    else if (c == "rbgap") { float nr = 100; int mx = 192; sscanf_s(line.c_str(), "%*s %f %d", &nr, &mx); g_rbGapNear = nr; g_rbGapMax = mx; c_rbGapLast = 0; Log("LAB rbgap near %.0f max %d", nr, mx); }
    else if (c == "rbsky") { g_rbSky = (int)a; Log("LAB rbsky %d", (int)a); }
    else if (c == "rbskyb") { g_rbSkyB = (int)a; Log("LAB rbskyb %d", (int)a); }
    else if (c == "rbgapfix") { g_rbGapFixed = (int)a; c_rbGapLast = 0; Log("LAB rbgapfix %d", (int)a); }
    else if (c == "ws") { float f = 1; sscanf_s(line.c_str(), "%*s %f", &f); if (f >= 0.25f && f <= 6.f) g_set.worldScale = f; Log("CMD world scale %.2f (not saved)", g_set.worldScale); }  // ghost 74g7 lab
    else if (c == "eyesbox") { float x = .35f, y = .4f, w = .3f, h = .55f; sscanf_s(line.c_str(), "%*s %f %f %f %f", &x, &y, &w, &h); wxr::SeqBox(x, y, w, h); Log("LAB eyesbox %.2f %.2f %.2f %.2f", x, y, w, h); }
    else if (c == "eyesnc") { char b[300]; int nn = 8; sscanf_s(line.c_str(), "%*s %d %299s", &nn, b, (unsigned)sizeof b); wxr::DumpSeqCrop(b, nn); }
    else if (c == "eyesn") { char b[300]; int nn = 8; sscanf_s(line.c_str(), "%*s %d %299s", &nn, b, (unsigned)sizeof b); wxr::DumpSeq(b, nn); }
    else if (c == "eyes") { char b[300]; sscanf_s(line.c_str(), "%*s %299s", b, (unsigned)sizeof b); wxr::DumpPair(b); }
    else if (c == "twice") g_twiceFlat = n >= 2 ? a : -2.f;
    else if (c == "restable") {  // lab: the resolution table (exe 1.0.26.0, address from the hook map) and the per-id availability bytes
        for (int i = 0; i < 15; i++) {
            const uint8_t* e = g_base + 0x2f6f7a0 + i * 0x1c;
            char hx[3 * 0x1c + 1] = {};
            for (int k = 0; k < 0x1c; k++) sprintf_s(hx + 3 * k, 4, "%02x ", e[k]);
            Log("RESTABLE %2d %s avail[id %u]=%u", i, hx, e[4], g_base[0x30b46b8 + e[4]]);
        }
    }
    else if (c == "stats") g_statsMs = (int)(a * 1000);
    else if (c == "slot") { g_slotOff = b; g_slot = (int)a; }
    else if (c == "rate" && app) { *(int*)(app + 0x484) = (int)a; *(int*)(app + 0x48c) = (int)a; }
    else if (c == "vsync" && g_optVsync) *g_optVsync = a != 0 ? 0 : 1;
    else { Log("CMD unknown: %s", line.c_str()); return; }
    Log("CMD %s", line.c_str());
}
static void CommandThread() {
    std::wstring path = g_dir + L"\\vrlab_command.txt";
    DeleteFileW(path.c_str());
    long long pos = 0;
    for (;;) {
        Sleep(100);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        LARGE_INTEGER size;
        GetFileSizeEx(h, &size);
        if (size.QuadPart > pos) {
            std::string buf((size_t)(size.QuadPart - pos), '\0');
            LARGE_INTEGER p;
            p.QuadPart = pos;
            SetFilePointerEx(h, p, nullptr, FILE_BEGIN);
            DWORD got = 0;
            ReadFile(h, buf.data(), (DWORD)buf.size(), &got, nullptr);
            size_t end = buf.rfind('\n');
            if (end != std::string::npos) {
                pos += end + 1;
                size_t s = 0;
                while (s <= end) {
                    size_t e = buf.find('\n', s);
                    std::string l = buf.substr(s, e - s);
                    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
                    if (!l.empty()) Command(l);
                    s = e + 1;
                }
            }
        }
        CloseHandle(h);
    }
}

// Lab 104 (pass 15): CMoveInteract update (exe+6a5140) through its one call site exe+726a40. The game slides the character to an
// interaction spot by (target - pos) / (duration - elapsed) * step each tick; at 72/90 Hz the float step sum can stop ~1e-6
// short of duration and the next tick divides by that dust (fling). MoveFix 1: when 0 < left < 1 % of a step, step = left.
struct MoveStep { void* ctx; float step; float step2; };
using MoveInteractFn = void(__fastcall*)(void*, MoveStep*, uint8_t*);
static MoveInteractFn o_moveInteract = nullptr;
static bool MiRead(uint8_t* ch, float* dur, float* el, uint8_t* act, uint8_t** dataOut) {
    __try {
        if (!ch) return false;
        uint8_t* data = *(uint8_t**)(ch + (ch[0x5a9] ? 0x1a0 : 0x460));
        if (!data) return false;
        *act = data[0x28] | (data[0x29] << 1); *dur = *(float*)(data + 0x40); *el = *(float*)(data + 0x44); *dataOut = data;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void __fastcall H_moveInteract(void* self, MoveStep* ts, uint8_t* ch) {
    MoveStep local = *ts;
    float dur = 0, el = 0; uint8_t act = 0; uint8_t* data = nullptr;
    const bool ok = MiRead(ch, &dur, &el, &act, &data);
    const float rem = dur - el;
    const int n = ++g_miCalls;
    bool fixed = false;
    if (ok && act && rem > 0.f && rem < local.step * 0.01f && g_moveFix.load()) { local.step = rem; local.step2 = rem; fixed = true; ++g_miFixes; }
    static ULONGLONG last = 0; static int perWin = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - last > 1000) { last = now; perWin = 0; }
    const float mult = rem > 0.f ? ts->step / rem : 0.f;
    if (mult > 100.f) ++g_miBig;
    if (fixed || mult > 100.f || (ok && act && el == 0.f && perWin < 4) || (g_moveLog && perWin < 12)) { ++perWin;
        Log("%s char %p data %p ok %d act %d dur %.7f elapsed %.7f left %.9f step %.9f (step2 %.9f) mult %.1f used %.9f call %d",
            fixed ? "MOVEFIX FIX" : (mult > 100.f ? "MOVEINTERACT BIG" : "MOVEINTERACT"), ch, data, ok, act, dur, el, rem, ts->step, ts->step2, mult, local.step, n); }
    o_moveInteract(self, &local, ch);
}

// ---------------------------------------------------------------- start
// Call-site hook: point one call's rel32 at a jump stub placed within 2 GB of it. The callee itself stays untouched.
static uint8_t* NearAlloc(uint8_t* near_) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t gran = si.dwAllocationGranularity;
    for (uintptr_t d = 0x10000000; d < 0x70000000; d += gran * 16) {
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            uintptr_t a = ((uintptr_t)near_ + sgn * (intptr_t)d) & ~(gran - 1);
            void* p = VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p) return (uint8_t*)p;
        }
    }
    return nullptr;
}
static bool HookCall(const char* name, uint8_t* callAt, void* detour, void** orig) {
    if (!callAt || callAt[0] != 0xE8) { Log("HOOKED %-20s call site missing", name); return false; }
    uint8_t* target = Rel32(callAt + 1);
    uint8_t* stub = NearAlloc(callAt);
    if (!stub) { Log("HOOKED %-20s no stub memory", name); return false; }
    stub[0] = 0xFF; stub[1] = 0x25; *(int32_t*)(stub + 2) = 0; *(void**)(stub + 6) = detour;  // jmp [rip+0]
    *orig = target;
    DWORD old;
    VirtualProtect(callAt + 1, 4, PAGE_EXECUTE_READWRITE, &old);
    *(int32_t*)(callAt + 1) = (int32_t)(stub - (callAt + 5));
    VirtualProtect(callAt + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), callAt, 5);
    Log("HOOKED %-20s call site exe+%zx -> exe+%zx through stub, callee untouched", name, Rva(callAt), Rva(target));
    return true;
}
static bool Hook(const char* name, void* target, void* detour, void** orig) {
    if (!target) return false;
    MH_STATUS s = MH_CreateHook(target, detour, orig);
    if (s == MH_OK) s = MH_EnableHook(target);
    Log("HOOKED %-20s exe+%zx %s", name, Rva(target), s == MH_OK ? "in place" : MH_StatusToString(s));
    return s == MH_OK;
}
static bool BytesAre(size_t rva, const char* hex) {
    std::vector<int> b;
    ParsePat(hex, b);
    for (size_t i = 0; i < b.size(); i++) if (b[i] >= 0 && g_base[rva + i] != (uint8_t)b[i]) return false;
    return true;
}

static int Ini(const wchar_t* key, int def) {
    return GetPrivateProfileIntW(L"Probe", key, def, (g_dir + L"\\WoLongVR.ini").c_str());
}
static uint8_t* g_ctorCallSite = nullptr;
static void InitThread() {
    // SteamStub decrypts .text after the loader has run us: wait until the code is readable.
    const char* probe = "0F 28 44 24 20 4C 8D B3 ?? ?? ?? ?? 0F 28 4C 24 30";  // FRAMECAM_CTOR.body
    MH_Initialize();
    pso::HookCreate();
    if (Ini(L"BlockNetwork", 1)) BlockNetwork();
    else Log("NET not blocked (ini)");
#ifdef WOLONGVR_LAB
    if (int sp = Ini(L"SpoofAccount", 0)) spoof::Install((uint32_t)sp);
#endif
    ULONGLONG start = GetTickCount64();
    uint8_t* m = nullptr;
    while (Scan(probe, &m) != 1) {
        if (GetTickCount64() - start > 120000) { Log("START code never became readable in 120 s, nothing hooked"); return; }
        Sleep(50);
    }
    Log("START code readable after %llu ms", GetTickCount64() - start);
    {   // as early as possible: the option load runs at the game's window init
        uint8_t* m2 = nullptr;
        if (Scan("48 8D 0D ?? ?? ?? ?? 44 0F B6 04 08 48 8D 05 ?? ?? ?? ?? 48 8B D0", &m2) == 1) {
            uint8_t* setter = m2 - 0xb;
            uint8_t* t1 = nullptr; uint8_t* t2 = nullptr;
            if (Scan("48 8D 1D ?? ?? ?? ?? 48 8B C3 4C 8D 3D ?? ?? ?? ?? 0F B6 0D", &t1) == 1) g_resTable = Rel32(t1 + 3);
            if (Scan("0F B6 0D ?? ?? ?? ?? 66 90 4C 8D 35 ?? ?? ?? ?? 38 48 04 74 1E", &t2) == 1) g_resIdRender = Rel32(t2 + 3);
            g_eyeSizeMode = Ini(L"EyeSize", 1); g_eyeSizeWindowId = Ini(L"EyeSizeWindow", 1);
            wchar_t b[32]; std::wstring ini = g_dir + L"\\WoLongVR.ini";
            GetPrivateProfileStringW(L"Settings", L"EyeW", L"0", b, 32, ini.c_str()); g_startW = _wtoi(b);
            GetPrivateProfileStringW(L"Settings", L"EyeH", L"0", b, 32, ini.c_str()); g_startH = _wtoi(b);
            MH_STATUS st = MH_CreateHook(setter, (void*)H_idSetter, (void**)&o_idSetter);
            if (st == MH_OK) st = MH_EnableHook(setter);
            Log("HOOKED resolution id setter exe+%zx %s, last eye size %dx%d", Rva(setter), MH_StatusToString(st), g_startW, g_startH);
        } else Log("HOOK resolution id setter not found");
    }
    Sleep(200);

    uint8_t* ctorA = Need("FRAMECAM_CTOR.call", "4C 8D 85 ?? ?? ?? ?? 48 8D 57 18 48 8B C8 E8 ?? ?? ?? ?? 4C 8B E0", 1, 0xe);
    g_ctorCallSite = Need("FRAMECAM_CTOR.site", "4C 8D 85 ?? ?? ?? ?? 48 8D 57 18 48 8B C8 E8 ?? ?? ?? ?? 4C 8B E0", 0, 0xe);
    g_camMgr = (uint8_t**)Need("CAMDATA_MGR.global", "48 8B ?? ?? 48 8B ?? ?? 48 ?? ?? 74 ?? 0F ?? ?? 00 48 8B ?? 80 ?? ?? 00 74 ?? 48 83 ?? ?? 48 ?? ?? 75 ?? 48 8B ?? ?? ?? ?? ??", 2, -4);  // WoLongFix (Lyall, MIT) pattern; mov rax,[rip+x] just before it
    {   const char* cp = "49 8B F8 48 8B DA 48 8B 05 ?? ?? ?? ?? 0F 10 08 0F 10 50 10";
        g_mainCamPtr = (uint8_t**)Need("MAINCAM.global", cp, 2, 9);
        if (uint8_t* cu = Need("CAMUSE.body", cp, 0, -0x3c)) Hook("CAMUSE", cu, (void*)H_camUse, (void**)&o_camUse); }
    if (uint8_t* vis = Need("VIS_TEST.body", "48 8B DA 48 8D BC 24 80 01 00 00 48 8B E9 BE 03 00 00 00", 0, -0x35)) Hook("VIS_TEST", vis, (void*)H_vis, (void**)&o_vis);
    uint8_t* ctorB = Need("FRAMECAM_CTOR.body", "0F 28 44 24 20 4C 8D B3 ?? ?? ?? ?? 0F 28 4C 24 30", 0, -0x36);
    uint8_t* viewBegin = Need("VIEW_BEGIN.call", "48 8D 44 24 40 48 89 44 24 28 8B 87 ?? ?? ?? ?? 89 44 24 20 E8", 1, 0x14);
    uint8_t* vsrn = Need("VIEWSETTING_RN.body", "48 8B 82 ?? ?? ?? ?? 33 DB 48 85 C0 74 0C 8B 80", 0, -0x54);
    uint8_t* camUpA = Need("CAM_UPDATE.call", "41 B0 01 33 D2 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? F3 0F 10 85", 1, 0xc);
    uint8_t* camUpB = Need("CAM_UPDATE.body", "0F 10 41 10 0F 10 51 30 0F 28 C8 0F 5C 49 20", 0, -0x32);
    uint8_t* frus = Need("FRUSTUM_BUILD.call", "44 8B 82 ?? ?? ?? ?? 48 81 C2 ?? ?? ?? ?? 41 D1 E8 41 80 E0 01 E8 ?? ?? ?? ?? 44 8B 9C 24", 1, 0x15);
    uint8_t* tick = Need("TICK_FIXED_DT.body", "8B 86 ?? ?? ?? ?? 0F 57 C0 8B 8E ?? ?? ?? ?? F3 0F 10 0D ?? ?? ?? ?? 48 8B 7C 24 78", 0, -0xf7);
    uint8_t* pres = Need("PRESENT.call", "48 8B 5E 18 48 8D 8E ?? ?? ?? ?? 4C 8B C6 E8 ?? ?? ?? ?? 48 8B CB E8", 1, 0x16);
    uint8_t* presB = Need("PRESENT.body", "8B 97 ?? ?? ?? ?? 48 85 ED 0F B6 C3 8B CE 0F 45 C8", 0, -0x29e);
    uint8_t* app = Need("G_APP.glob", "48 8B 05 ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? EB 46", 2, 3);
    uint8_t* vs = Need("OPT_VSYNC.load", "4C 8D 05 ?? ?? ?? ?? 48 8B CD 48 8D 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 48 8D 15", 2, 0xd);
    uint8_t* fps = Need("TICK_FPS_APPLY.glob", "0F B6 05 ?? ?? ?? ?? 3A 05 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 0F B6 C8 84 C0", 2, 3);
    Log("AGREE ctor %s, cam update %s, present %s", ctorA && ctorA == ctorB ? "yes" : "NO", camUpA && camUpA == camUpB ? "yes" : "NO",
        pres && pres == presB ? "yes" : "NO");
    g_appGlobal = (uint8_t**)app;
    g_optVsync = (int32_t*)vs;
    g_optFps = fps;
    g_camUpdate = (CamUpdateFn)camUpA;
    g_frustum = (FrustumFn)frus;

    int hooks = Ini(L"Hooks", 0xff);
    Log("INI Hooks %x", hooks);
    if (!(hooks & 1)) ctorA = nullptr;
    if (!(hooks & 2)) viewBegin = nullptr;
    if (!(hooks & 4)) vsrn = nullptr;
    if (!(hooks & 8)) tick = nullptr;
    if (!(hooks & 16)) pres = nullptr;
    if (ctorA && ctorA == ctorB) {
        if (Ini(L"CtorAtCall", 1)) HookCall("FRAMECAM_CTOR", g_ctorCallSite, (void*)H_ctor, (void**)&o_ctor);
        else Hook("FRAMECAM_CTOR", ctorA, (void*)H_ctor, (void**)&o_ctor);
    }
    Hook("VIEW_BEGIN", viewBegin, (void*)H_viewBegin, (void**)&o_viewBegin);
    Hook("VIEWSETTING_RN", vsrn, (void*)H_vsrn, (void**)&o_vsrn);
    Hook("TICK_FIXED_DT", tick, (void*)H_tick, (void**)&o_tick);
    Hook("PRESENT", pres && pres == presB ? pres : nullptr, (void*)H_present, (void**)&o_present);
    // Probe only, not in the hook map yet: render nodes that run a subtree per camera slot (exe 1.0.26.0 addresses, bytes checked).
    uint8_t* execSite = Need("RENDER_EXEC.site", "45 8B CD 4C 89 7C 24 20 4D 8B C4 48 8B D3 48 8B CF E8", 0, 0x11);
    uint8_t* execB = Need("RENDER_EXEC.body", "41 0F B7 86 ?? ?? ?? ?? 48 89 AC 24 ?? ?? ?? ?? 4C 89 BC 24", 0, -0xb7);
    g_mode = Ini(L"Mode", 1);
    g_resTable = Need("RES_TABLE.glob", "48 8D 1D ?? ?? ?? ?? 48 8B C3 4C 8D 3D ?? ?? ?? ?? 0F B6 0D", 2, 3);
    g_resIdRender = Need("RES_ID_RENDER.glob", "0F B6 0D ?? ?? ?? ?? 66 90 4C 8D 35 ?? ?? ?? ?? 38 48 04 74 1E", 2, 3);
    uint8_t* resOut = Need("RES_ID_OUTPUT.glob", "0F B6 0D ?? ?? ?? ?? 0F 1F 40 00 38 48 04 74 21", 2, 3);
    if (!g_resIdRender || resOut != g_resIdRender + 1) { Log("RENDERSIZE id bytes not where expected: game size kept"); g_resIdRender = nullptr; }
    g_eyeSizeMode = Ini(L"EyeSize", 1);
    g_eyeSizeWindowId = Ini(L"EyeSizeWindow", 1);
    g_eye169 = Ini(L"Eye169", 0);
    g_clientSize = Ini(L"ClientSize", 0);  // lab only: GetClientRect is read by input code, not by the picture fit
    if (g_clientSize) {
        void* gcr = (void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetClientRect");
        MH_STATUS st = gcr ? MH_CreateHook(gcr, (void*)H_getClientRect, (void**)&o_getClientRect) : MH_ERROR_FUNCTION_NOT_FOUND;
        if (st == MH_OK) st = MH_EnableHook(gcr);
        Log("HOOKED GetClientRect %s", MH_StatusToString(st));
    }  // square by default (Steve, 2026-11-20); 16:9 kept as a switch
    if (Ini(L"CursorFix", 1)) {
        HMODULE u = GetModuleHandleW(L"user32.dll");
        void* sc = (void*)GetProcAddress(u, "SetCursorPos"); void* gc = (void*)GetProcAddress(u, "GetCursorPos");
        MH_STATUS a = MH_CreateHook(sc, (void*)H_setCursorPos, (void**)&o_setCursorPos);
        MH_STATUS b = MH_CreateHook(gc, (void*)H_getCursorPos, (void**)&o_getCursorPos);
        if (a == MH_OK) a = MH_EnableHook(sc);
        if (b == MH_OK) b = MH_EnableHook(gc);
        Log("HOOKED SetCursorPos %s, GetCursorPos %s (mouse camera with a window larger than the screen)", MH_StatusToString(a), MH_StatusToString(b));
    }
    g_monoLoading = Ini(L"MonoLoading", 0);  // off: "no new frame camera" also happens in gameplay (eyes went flat), RigB 2026-11-21
    g_hudSplit = Ini(L"HudSplit", 0);  // build 1: off (the UI-only draw faulted in Streamline)
    g_keepTail = Ini(L"UiKeepTail", 1);
    uint8_t* uiBody = Need("UI_LAYOUT_RN.body", "44 0F B6 A1 ?? ?? ?? ?? 41 8B 86 ?? ?? ?? ?? 41 83 E4 7F 0F BA F0 1F", 0, -0x4b);
    uint8_t* nodeRun = Need("RENDER_NODE_RUN.call", "4D 8B CD 45 8B C4 49 8B D6 48 8B CB E8", 1, 0xc);
    g_rtClear = (RtClearFn)Need("RT_CLEAR.body", "F3 0F 10 84 24 ?? ?? ?? ?? 48 8D 81 ?? ?? ?? ?? F3 0F 11 44 24 38", 0, -0x29);
    // Nodes the UI-only draw keeps (vtables from HOOK_MAP third pass; more are added from the logged node list as needed).
    {
        const size_t keep[] = {0x29655b0 /*StaticScreenLayout*/, 0x2964ad8 /*Begin2D*/, 0x2964aa0 /*End2D*/, 0x2955c40 /*BeginScene*/,
                               0x2955c78 /*EndScene*/, 0x2159290 /*KatanaViewSetting*/, 0x29356f8 /*Compound*/, 0x2935650 /*RenderGraph*/};
        for (size_t k : keep) g_keepVt[g_keepCount++] = k;
        wchar_t extra[256];
        GetPrivateProfileStringW(L"Probe", L"UiKeep", L"", extra, 256, (g_dir + L"\\WoLongVR.ini").c_str());
        for (wchar_t* t = extra; *t && g_keepCount < 16;) { size_t v = wcstoull(t, &t, 16); if (v) g_keepVt[g_keepCount++] = v; while (*t == L',' || *t == L' ') t++; if (!v) break; }
    }
    uint8_t* afterSite = Need("AFTER_NODE.site", "48 8B 89 ?? ?? ?? ?? E8 ?? ?? ?? ?? 80 BB ?? ?? ?? ?? 00 74 6C 44 8B 8B", 0, 7);
    g_hudPanel = Ini(L"HudPanel", 2);  // HUD on its own panel (build 3)
    g_viewsTravel = Ini(L"ViewsTravel", 1);
    g_hudWhite = Ini(L"HudWhite", 1);
    g_lensFields = Ini(L"LensFields", 1);
    g_symLens = Ini(L"SymLens", 1);
    Log("LENS symmetric lens %d (SymLens: 0 off, 1 sideways, 2 sideways and up/down), eye width x%.2f (SymGrow)", g_symLens.load(), SymGrow());
    g_fromGame = Ini(L"EyeFromGame", 1);
    g_freePresent = Ini(L"FreePresent", 1);
    g_hist = Ini(L"Hist", 15);
    g_gpuCull = Ini(L"GpuCull", 0);
    g_fix8 = Ini(L"Fix8", 30) & ~32;
    g_slLog = Ini(L"SlLog", 0);  // lab: log Streamline tags and evaluate inputs  // build 36: shadow sync off for good (Test tab removed)
    g_castAll = 0;  // build 32: test switch retired (lab `castall` only)
    g_cacheFix = 3;  // build 36: baked in (Test tab removed); lab `cachefix`
    if (GetPrivateProfileIntW(L"Settings", L"StereoMode", 0, (g_dir + L"\\WoLongVR.ini").c_str())) { g_rbMode = 6; g_altEye = 1; Log("STEREO Rebuilt Stereo (from the ini)"); }
    { int em = 0;  // build 84: edge margin retired, always Off (Steve)
      g_set.rbEdgeMargin = em < 0 || em > 2 ? 1 : em;
      if (g_altEye) { g_rbMarginLaunch = g_set.rbEdgeMargin * 0.02f; g_rbMargin = g_rbMarginLaunch; }
      Log("STEREO edge margin %d%% this launch (setting %d)", (int)lroundf(g_rbMarginLaunch * 100), g_set.rbEdgeMargin); }
    g_shadowFlat = 1;  // build 36: baked in; lab `shadowflat`
    g_shadowNear = 0;  // build 32: retired (it feeds the shadow cache's still-inside test); lab `shadownear` only
    g_nearExtra = (float)GetPrivateProfileIntW(L"Settings", L"ShadowNearExtra", 500, (g_dir + L"\\WoLongVR.ini").c_str());
    g_cullLodFov = 1;  // build 36: baked in (Steve kept it on); lab `cullfov`
    if (Ini(L"WaitProbe", 0)) HookWaits();  // lab probe, off for players
    g_followGpu = Ini(L"FollowGpu", 0);
    wxr::SetTrueRate(Ini(L"TrueRate", 1));  // Steve 2026-11-26: never drop the game's rate; off
    g_aimYawSign = Ini(L"HeadAimYawSign", 1) >= 0 ? 1.f : -1.f; g_aimPitchSign = Ini(L"HeadAimPitchSign", 1) >= 0 ? 1.f : -1.f;
    { uint8_t* ai = Need("AIM_INPUT.call", "48 8B D7 48 8B CB E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 4C 8D 43 10", 0, 6);
      if (ai) HookCall("AIM_INPUT", ai, (void*)H_aimInput, (void**)&o_aimInput); }
    { uint8_t* sf = Need("SHADOW_FIT.call", "48 8B 8C C1 ?? ?? ?? ?? 89 54 24 20 48 8B D6 E8", 0, 15);
      if (sf) HookCall("SHADOW_FIT", sf, (void*)H_shadowFit, (void**)&o_shadowFit); else g_fix8 &= ~32; }
    { g_moveFix = Ini(L"MoveFix", 1);  // build 106: on by default (90 Hz fling fix)
      g_moveLog = Ini(L"MoveLog", 0); g_camPosLog = Ini(L"CamPos", 0);
      uint8_t* mi = Need("MOVEINTERACT_UPDATE.call", "48 83 F9 0A 75 ?? 48 8D 1D ?? ?? ?? ?? 48 89 5D 10 48 8D 05 ?? ?? ?? ?? 48 89 45 10 48 8D 4D 10 E8 ?? ?? ?? ??", 0, 32);
      if (mi) HookCall("MOVEINTERACT_UPDATE", mi, (void*)H_moveInteract, (void**)&o_moveInteract);
      Log("MOVEFIX %d (finishes an interaction slide left a hair short at 72/90 Hz)", g_moveFix.load()); }

    if (Ini(L"ShadowProbes", 0)) { uint8_t* bs = Need("BAKED_SETUP.call", "48 8B 52 08 48 8B CB E8 ?? ?? ?? ?? 48 8B 83 ?? ?? ?? ?? 48 85 C0", 0, 7);
      uint8_t* bd = Need("BAKED_DRAW.call", "48 8D 95 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 90", 0, 10);
      uint8_t* cc = Need("CASTER_CASCADE.call", "F3 0F 11 44 24 20 49 8B D5 E8 ?? ?? ?? ?? 85 C0", 0, 9);
      if (bs) {
          uint8_t* st = NearAlloc(bs);
          if (st && HookCall("BAKED_SETUP", bs, (void*)H_bakedSetup, (void**)&o_bakedSetup)) {
              // HookCall built its own stub: point the call at this one instead, which saves r15 then jumps to the detour.
              g_bakedR15 = (uint8_t**)(st + 0x40);
              st[0] = 0x4C; st[1] = 0x89; st[2] = 0x3D; *(int32_t*)(st + 3) = (int32_t)((st + 0x40) - (st + 7));  // mov [rip+x], r15
              st[7] = 0xFF; st[8] = 0x25; *(int32_t*)(st + 9) = 0; *(void**)(st + 13) = (void*)H_bakedSetup;         // jmp [rip+0]
              DWORD old; VirtualProtect(bs + 1, 4, PAGE_EXECUTE_READWRITE, &old);
              *(int32_t*)(bs + 1) = (int32_t)(st - (bs + 5));
              VirtualProtect(bs + 1, 4, old, &old); FlushInstructionCache(GetCurrentProcess(), bs, 5);
          } } 
      if (bd) HookCall("BAKED_DRAW", bd, (void*)H_bakedDraw, (void**)&o_bakedDraw);
      if (cc) HookCall("CASTER_CASCADE", cc, (void*)H_casterCascade, (void**)&o_casterCascade); }
    { uint8_t* cs = Need("SHADOW_CACHE.step", "48 8B CF FF D0 48 8B CF E8 ?? ?? ?? ?? 8B 87 ?? ?? ?? ?? 89 83", 0, 8);
      if (cs) HookCall("SHADOW_CACHE_STEP", cs, (void*)H_cacheStep, (void**)&o_cacheStep);
      g_cacheSlot = Need("SHADOW_CACHE.slot", "48 69 D8 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 03 D8 48 89 9D", 2, 10);
      uint8_t* fd = Ini(L"ShadowProbes", 0) ? Need("FREEZE_DRAW.call", "48 8B 95 ?? ?? ?? ?? 48 8B CE E8 ?? ?? ?? ?? 8B D8 44 89 B7 ?? ?? ?? ?? 85 C0", 0, 10) : nullptr;
      if (fd) HookCall("FREEZE_DRAW", fd, (void*)H_freezeDraw, (void**)&o_freezeDraw); }
    { uint8_t* ce = Need("SHADOW_CACHE.entry", "89 5C 24 28 4D 8B C4 48 89 44 24 20 E8", 0, 12);
      if (ce) HookCall("SHADOW_CACHE_ENTRY", ce, (void*)H_cacheEntry, (void**)&o_cacheEntry);
      g_freezeObj = (uint8_t**)Need("FREEZE_OBJ.glob", "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 13 44 38 60 20", 2, 3); }
    if (Ini(L"ShadowProbes", 0)) { uint8_t* cm = Need("CASCADE_MATRIX.each", "48 8D 14 31 49 69 CA ?? ?? ?? ?? 48 03 CB E8 ?? ?? ?? ?? FF C7", 0, 14);
      if (cm) HookCall("CASCADE_MATRIX", cm, (void*)H_cascadeMtx, (void**)&o_cascadeMtx); }
    { uint8_t* b1 = Need("EFFLIST_BEGIN.call1", "48 8B 4D 80 4C 8B C6 48 8B 44 24 60 48 05 ?? ?? ?? ?? 4C 89 6C 24 20 48 85 C9 4C 8D 89 ?? ?? ?? ?? 48 8B CF 4C 0F 44 C8 E8", 0, 40);
      uint8_t* b2 = Need("EFFLIST_BEGIN.call2", "4D 8D 8D ?? ?? ?? ?? 49 8B CE 4C 0F 44 C8 48 8B 45 80 48 89 44 24 20 E8", 0, 23);
      uint8_t* e1 = Need("EFFLIST_END.call1", "49 8B 4D 18 48 85 C9 74 21 49 8D 55 40 E8 ?? ?? ?? ?? 49 8B 4D 18 83 41 08 FF 75 06 48 8B 01 FF 50 18 49 C7 45 18 ?? ?? ?? ?? 8B 47 44", 0, 13);
      uint8_t* e2 = Need("EFFLIST_END.call2", "49 8B 4D 18 48 85 C9 74 21 49 8D 55 40 E8 ?? ?? ?? ?? 49 8B 4D 18 83 41 08 FF 75 06 48 8B 01 FF 50 18 49 C7 45 18 ?? ?? ?? ?? 41 8B 46 44", 0, 13);
      if (b1 && b2 && e1 && e2) {
          HookCall("EFFLIST_BEGIN1", b1, (void*)H_effBegin, (void**)&o_effBegin); HookCall("EFFLIST_BEGIN2", b2, (void*)H_effBegin, (void**)&o_effBegin);
          HookCall("EFFLIST_END1", e1, (void*)H_effEnd, (void**)&o_effEnd); HookCall("EFFLIST_END2", e2, (void*)H_effEnd, (void**)&o_effEnd);
      } else g_fix8 &= ~1;
      uint8_t* wb = Need("EXPO_WRITEBACK.call", "48 8B 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 48 3B F0", 0, 7);
      if (wb) HookCall("EXPO_WRITEBACK", wb, (void*)H_expoWriteback, (void**)&o_expoGet); else g_fix8 &= ~2;
      uint8_t* hs = Need("HAIR_STEP.call", "4C 8D 8D ?? ?? ?? ?? F3 41 0F 10 94 24 ?? ?? ?? ?? 49 8B D7 49 8B CC E8", 0, 23);
      if (hs) HookCall("HAIR_STEP", hs, (void*)H_hair, (void**)&o_hair); else g_fix8 &= ~8; }
    wxr::SetVoidMode(Ini(L"VoidBehindCards", 1));
    wxr::SetVoidSoft(Ini(L"VoidSoft", 95) / 100.f);  // build 76: see-through full screens (level up) get the void too
    g_gpuCullEnable = Need("GPUCULL_ENABLE.glob", "41 0F B6 C2 45 84 C0 0F 45 C8 84 C9 0F 95 05", 2, 15);
    { uint8_t* site = Need("GPUCULL_UPDATE.call", "44 0F B6 C3 48 8B D6 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9", 0, 7);
      if (site) HookCall("GPUCULL_UPDATE", site, (void*)H_gpuCullUpd, (void**)&o_gpuCullUpd); }
    { uint8_t* co = Need("CULL_OBJECT.body", "48 89 AC 24 ?? ?? ?? ?? 48 81 C1 ?? ?? ?? ?? 48 89 74 24 70", 0, -0x2d);
      if (co && Ini(L"CullProbe", 0)) { MH_STATUS x = MH_CreateHook(co, (void*)H_cullObj, (void**)&o_cullObj); if (x == MH_OK) x = MH_EnableHook(co);
          Log("HOOKED CULL_OBJECT exe+%zx %s (lab probe)", Rva(co), MH_StatusToString(x)); } }
    { uint8_t* ls = Need("LOD_SELECT.body", "48 89 5C 24 20 55 56 41 56 48 83 EC 40 49 8B 00", 0, 0);
      if (ls) { MH_STATUS x = MH_CreateHook(ls, (void*)H_lodSel, (void**)&o_lodSel); if (x == MH_OK) x = MH_EnableHook(ls); Log("HOOKED LOD_SELECT exe+%zx %s", Rva(ls), MH_StatusToString(x)); } }
    { uint8_t* qs = Need("QUAL_STEP.body", "48 8B C4 56 57 41 54 41 56 41 57 48 81 EC ?? ?? ?? ?? 48 C7 40 88 ?? ?? ?? ?? 48 89 58 18", 0, 0);
      if (qs && Ini(L"CullProbe", 0)) { MH_STATUS x = MH_CreateHook(qs, (void*)H_qualStep, (void**)&o_qualStep); if (x == MH_OK) x = MH_EnableHook(qs); Log("HOOKED QUAL_STEP exe+%zx %s (lab probe)", Rva(qs), MH_StatusToString(x)); } }
    DrawDistInstall(Need("DRAWDIST_CHAR.site", "8B 0D ?? ?? ?? ?? 44 8B C1 F3 0F 10 25 ?? ?? ?? ?? F3 0F 10 1D", 0, 0),
                    Need("DRAWDIST_OBJ.site", "8B 0D ?? ?? ?? ?? 8B D1 F3 0F 10 05 ?? ?? ?? ?? F3 0F 10 25", 0, 0));
    if (Ini(L"LightProbe", 0)) { uint8_t* ft = g_base + 0x1652350;
      if (BytesAre(0x1652350, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 48 8B EC 48 83 EC 60")) { MH_STATUS x = MH_CreateHook(ft, (void*)H_frustTest, (void**)&o_frustTest); if (x == MH_OK) x = MH_EnableHook(ft); Log("HOOKED LIGHT_FRUSTUM exe+1652350 %s (lab probe)", MH_StatusToString(x)); }
      else Log("LIGHT_FRUSTUM bytes differ"); }
    { uint8_t* px = Need("PFX_SETUP.body", "40 55 53 57 41 54 41 55 41 56 41 57 48 8D AC 24 A0 FE FF FF 48 81 EC 60 02 00 00", 0, 0);
      if (px && Ini(L"ShaftProbe", 0)) { MH_STATUS x = MH_CreateHook(px, (void*)H_pfx, (void**)&o_pfx); if (x == MH_OK) x = MH_EnableHook(px); Log("HOOKED PFX_SETUP exe+%zx %s (lab probe)", Rva(px), MH_StatusToString(x)); } }
    { uint8_t* pf = Need("PARAM_FIND.body", "48 89 5C 24 10 57 48 83 EC 20 8B 79 20 4C 8B 59 18 48 8B CA E8", 0, 0);
      if (pf && Ini(L"ParamProbe", 0)) { MH_STATUS x = MH_CreateHook(pf, (void*)H_paramFind, (void**)&o_paramFind); if (x == MH_OK) x = MH_EnableHook(pf); Log("HOOKED PARAM_FIND exe+%zx %s (lab probe)", Rva(pf), MH_StatusToString(x)); } }
    VigInstall(Need("LIMB_ENABLE.body", "48 83 EC 28 88 91 AC 00 00 00 84 D2 74 0D F3 0F 10 49 70 0F 57 C0 0F 2F C8 77 08", 0, 0),
               Need("LIMB_VALUE.body", "F3 0F 11 4C 24 10 48 83 EC 28 F3 0F 11 49 70 4C 8B 89 00 0B 00 00", 0, 0));
    g_slWrapper = Need("SL_WRAPPER.glob", "48 8D 05 ?? ?? ?? ?? 48 83 C4 30 5B C3 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 3D ?? ?? ?? ?? FF 75 DE 33 D2 41 B8 ?? ?? ?? ?? 48 8D 1D ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? E8", 2, 3);
    g_slState = (int32_t*)Need("SL_DLSS_STATE.glob", "8B 0D ?? ?? ?? ?? 85 C9 74 17 83 F9 01 74 09 48 8D 0D", 2, 2);
    g_drawCounter = (int32_t*)Need("VIEW_SETUP.counter", "8B 15 ?? ?? ?? ?? 83 E2 07 48 8B C8 E8 ?? ?? ?? ?? FF 05 ?? ?? ?? ?? 49 8B CC", 2, 2);
    g_slCurView = Need("SL_CAMERA.view", "0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 85", 2, 3);
    g_slCurProj = Need("SL_CAMERA.proj", "0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? F3 0F 10 85", 2, 3);
    { uint8_t* m = Need("SL_RESET.glob", "80 3D ?? ?? ?? ?? 00 74 11 C6 05 ?? ?? ?? ?? 00 C7 05 ?? ?? ?? ?? ?? ?? ?? ?? C6 05 ?? ?? ?? ?? 00", 0, 0);
      if (m) g_slReset = m + 7 + *(int32_t*)(m + 2); }
    if (!g_slWrapper || !g_slCurView || !g_slCurProj || !g_drawCounter) { Log("HIST some signatures missing: per-eye history off"); g_hist = 0; }
    {
        uint8_t* tbl = Need("CMD_TABLE.glob", "4C 8D 2D ?? ?? ?? ?? 48 89 74 24 78 4C 89 64 24 70", 2, 3);
        uint8_t* cb = Need("CMD_CALLBACK.body", "48 8B 81 ?? ?? ?? ?? 49 C1 E1 20 4D 0B C8 48 89 4C 24 28", 0, -0x2e);
        g_cbTableOk = tbl && cb && *(uint8_t**)(tbl + 0x71 * 8) == cb;
        Log("HUD engine callback command 0x71 %s", g_cbTableOk ? "matches the handler: usable" : "NOT as expected: HUD panel off");
        if (!g_cbTableOk) g_hudPanel = 0;
    }
    if (uiBody && nodeRun && g_rtClear && afterSite && (g_hudSplit || g_hudPanel || Ini(L"UiHooks", 0))) {  // only when the HUD split or a UI probe is wanted (they cost the pause menu its contents, RigB 2026-11-21: under test)
        if (g_hudSplit) HookCall("AFTER_NODE", afterSite, (void*)H_after, (void**)&o_after);  // only for the old UI-only draw; it crashed at the title with the HUD panel (RigB 2026-11-21)
        Hook("UI_LAYOUT_RN", uiBody, (void*)H_uiLayout, (void**)&o_uiLayout);
        Hook("RENDER_NODE_RUN", nodeRun, (void*)H_nodeRun, (void**)&o_nodeRun);
    } else Log("HUD split off (ini or signatures)");
    if (execSite && execB && Rel32(execSite + 1) == execB) HookCall("RENDER_EXEC", execSite, (void*)H_exec, (void**)&o_exec);
    else { Log("HOOK RENDER_EXEC signatures disagree: render-twice mode off, held second pass used"); g_mode = 0; }
    Log("STEREO mode %s", g_mode == 1 ? "render twice (one tick, the packet drawn once per eye)" : "held second pass");
    if (!(hooks & 32)) Log("HOOK node probes off (ini)");
    else if (BytesAre(0x198d340, "44 89 44 24 18 55 41 54 41 55 48 83 EC 60")) Hook("NODE_SLOTLIST", g_base + 0x198d340, (void*)H_nodeA, (void**)&o_nodeA);
    else Log("HOOK NODE_SLOTLIST bytes differ, not hooked");
    if (hooks & 32) if (BytesAre(0x198d940, "48 89 5C 24 08 57 48 83 EC 30 48 8B 9A E0 00 00")) Hook("NODE_SLOTONE", g_base + 0x198d940, (void*)H_nodeB, (void**)&o_nodeB);
    else Log("HOOK NODE_SLOTONE bytes differ, not hooked");
    Log("SLOTLIST table exe+2763f70: %u %u", *(uint32_t*)(g_base + 0x2763f70), *(uint32_t*)(g_base + 0x2763f74));
    std::thread(CommandThread).detach();
    g_stereoIni = Ini(L"Stereo", 1) != 0;

    LoadSettings();
    g_restFast = g_set.restFilter == 0;
    DrawDistApplySetting();
    VigApplySetting();
    g_camWide = g_set.edgeCam;
    SideViewApplySetting();
    g_cineRate = Ini(L"CutsceneRate", 1);
    g_cineHold = Ini(L"CutsceneHold", 1);
    g_hudBack = Ini(L"CutsceneHudBack", 50);
    g_hudSecsMs = Ini(L"CutsceneHudMs", 1500);
    g_uiDual = Ini(L"UiDual", 1); Log("UIDUAL %d (Rebuilt Stereo: HUD over black and white from the same draw)", g_uiDual.load());
    HookKeyboard();
    if (Ini(L"VR", 1)) {
        wxr::SetLogger(Log);
        wxr::Configure(g_set.picture);
        wxr::Start();
        Log("VR starting (ini VR=1)");
        std::thread(WatchdogThread).detach();
        if (Ini(L"TearingWindow", 1)) HookTearing();
    } else Log("VR off (ini VR=0)");
}

static bool SafeRead(const void* p, void* out, size_t n);
static std::atomic<int> g_exLogged{0};
static LONG CALLBACK ExHandler(EXCEPTION_POINTERS* e) {
    DWORD code = e->ExceptionRecord->ExceptionCode;
    if (code == 0x406D1388 || code == 0x40010006 || code == 0x4001000A || code == 0xE06D7363 || code < 0x80000000) return EXCEPTION_CONTINUE_SEARCH;
    if (g_exLogged++ < 8) {
        uint8_t* ip = (uint8_t*)e->ExceptionRecord->ExceptionAddress;
        HMODULE m = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)ip, &m);
        wchar_t name[MAX_PATH] = L"?";
        if (m) GetModuleFileNameW(m, name, MAX_PATH);
        auto* c = e->ContextRecord;
        Log("EXCEPTION %08lx at %p (%ls +%zx) info %llx %llx tid %lu rax %llx rcx %llx rdx %llx r8 %llx rsp %llx", code, ip, name,
            m ? (size_t)(ip - (uint8_t*)m) : 0, (unsigned long long)e->ExceptionRecord->ExceptionInformation[0],
            (unsigned long long)e->ExceptionRecord->ExceptionInformation[1], GetCurrentThreadId(), c->Rax, c->Rcx, c->Rdx, c->R8, c->Rsp);
        // Return addresses on the stack that point into a loaded module, for finding the caller.
        const uint64_t* sp = (const uint64_t*)c->Rsp;
        char trail[600] = {}; int at = 0;
        for (int i = 0; i < 64 && at < 560; i++) {
            uint64_t v = 0;
            if (!SafeRead(sp + i, &v, 8)) break;
            HMODULE mm = nullptr;
            if (v > 0x10000 && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)v, &mm) && mm) {
                wchar_t nm[MAX_PATH]; GetModuleFileNameW(mm, nm, MAX_PATH);
                const wchar_t* base = wcsrchr(nm, L'\\'); base = base ? base + 1 : nm;
                at += snprintf(trail + at, sizeof trail - at, " %ls+%llx", base, (unsigned long long)(v - (uint64_t)mm));
            }
        }
        Log("EXCEPTION stack:%s", trail);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// VR baseline on first run (STANDARDS "Phase 1": VSync off, the VR-unfriendly effects off, set by the mod itself):
// before the game reads Documents\KoeiTecmo\Wolong\Savedata\graphics_option.json, the mod writes Custom (the Standard
// preset overrides single effect keys), VSync off and AO, SSR, motion blur, chromatic aberration, film grain, depth of
// field and lens flare off (Steve, 2026-11-20). Once only (ini [Settings] BaselineDone); players may turn them back on.
// A copy of the file as it was is kept next to it. Bloom has no option (not handled yet).
static void VrBaseline() {
    // Build 73: the Performance tab buttons ask for the baseline (1) or the baseline plus best VR performance (2) at the next launch.
    const int preset = GetPrivateProfileIntW(L"Settings", L"LoadPreset", 0, (g_dir + L"\\WoLongVR.ini").c_str());
    if (preset) WritePrivateProfileStringW(L"Settings", L"LoadPreset", L"0", (g_dir + L"\\WoLongVR.ini").c_str());
    bool baseline = preset >= 1 || !GetPrivateProfileIntW(L"Settings", L"BaselineDone", 0, (g_dir + L"\\WoLongVR.ini").c_str());
    wchar_t db[16]; GetPrivateProfileStringW(L"Settings", L"Dlss", L"2", db, 16, (g_dir + L"\\WoLongVR.ini").c_str());
    int dlss = _wtoi(db);
    wchar_t docs[MAX_PATH];
    if (!GetEnvironmentVariableW(L"USERPROFILE", docs, MAX_PATH)) return;
    std::wstring path = std::wstring(docs) + L"\\Documents\\KoeiTecmo\\Wolong\\Savedata\\graphics_option.json";
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") || !f) { Log("BASELINE no graphics_option.json yet (first start of the game): next launch"); return; }
    std::string t; char b[4096]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n);
    fclose(f);
    std::string orig = t;
    auto set = [&](const char* key, const char* val) {
        std::string k = std::string("\"") + key + "\":\"";
        size_t a = t.find(k);
        if (a == std::string::npos) return;
        size_t e = t.find('"', a + k.size());
        if (e == std::string::npos) return;
        t.replace(a + k.size(), e - (a + k.size()), val);
    };
    if (baseline) {
    set("config_type", "CUSTOM"); set("vsync", "OFF");
    set("display_mode", "WINDOW");  // Fullscreen minimises on focus loss (hook map); the eye size was proven in Window mode
    for (const char* k : {"ambient_occlusion", "screen_space_reflection", "motion_blur", "chromatic_aberration", "film_grain", "dof", "lens_flare"}) set(k, "OFF");
    set("volumetric_cloud", "OFF"); set("game_mode", "FPS_PRIORITY");
    }
    if (preset == 2) {  // build 73, Load best VR performance (STANDARDS item 6): fastest settings that keep both eyes clean
        for (const char* k : {"shadow_quality", "shadow_distance", "model_lod", "volumetric_fog"}) set(k, "LOW");
        set("subsurface_scattering", "OFF"); set("rendering_resolution", "100%");
        if (dlss < 1 || dlss > 4) { dlss = 3; WritePrivateProfileStringW(L"Settings", L"Dlss", L"3.000", (g_dir + L"\\WoLongVR.ini").c_str()); }  // DLSS on (Performance) if it was off
    }
    if (preset) Log("BASELINE button asked for %s", preset == 2 ? "best VR performance" : "the VR baseline");
    // Every launch (build 5): the mod menu's DLSS row. Steve can't reach the game's graphics page in VR, and his build 4
    // ran GPU-bound at 60 pairs a second on DLSS Quality (16 ms a pair against 13.9).
    static const char* kModes[5] = {nullptr, "QUALITY", "BALANCED", "PERFORMANCE", "ULTRA_PERFORMANCE"};
    if (dlss >= 1 && dlss <= 4) { set("dlss_parameters_mode", kModes[dlss]); set("resolution_scaling_type", "DLSS"); }
    if (dlss == 5) set("resolution_scaling_type", "BILINEAR");  // test: no DLSS, to tell DLSS effects from others
    // Build 14: volumetric clouds keep one reprojection history for both eyes (tenth pass): Steve's left eye had a flat
    // sky where the right had clouds. Off by default in VR (the painted sky stays, RigB 2026-11-26 cl_cmp.jpg). Ini CloudsOff.
    { wchar_t sb[8]; GetPrivateProfileStringW(L"Settings", L"ShadowDistance", L"0", sb, 8, (g_dir + L"\\WoLongVR.ini").c_str()); int sd = _wtoi(sb);
      static const char* kSd[4] = {nullptr, "LOW", "NORMAL", "HIGH"}; (void)kSd; (void)sd; }  // build 36: Shadow distance row removed (Steve: the game has its own live setting)
    { wchar_t cb[8]; GetPrivateProfileStringW(L"Settings", L"CloudsOff", L"1", cb, 8, (g_dir + L"\\WoLongVR.ini").c_str()); if (_wtoi(cb)) set("volumetric_cloud", "OFF"); }
    if (t == orig) { if (baseline) WritePrivateProfileStringW(L"Settings", L"BaselineDone", L"1", (g_dir + L"\\WoLongVR.ini").c_str()); Log("BASELINE graphics_option.json already as wanted (DLSS %s)", dlss >= 1 && dlss <= 4 ? kModes[dlss] : dlss == 5 ? "off" : "game's own"); return; }
    std::wstring bak = path + L".wolongvr_backup";
    if (GetFileAttributesW(bak.c_str()) == INVALID_FILE_ATTRIBUTES) CopyFileW(path.c_str(), bak.c_str(), TRUE);
    if (_wfopen_s(&f, path.c_str(), L"wb") || !f) { Log("BASELINE could not write graphics_option.json"); return; }
    fwrite(t.data(), 1, t.size(), f);
    fclose(f);
    if (!baseline) { Log("BASELINE DLSS mode %s written to graphics_option.json", dlss >= 1 && dlss <= 4 ? kModes[dlss] : dlss == 5 ? "off (BILINEAR)" : "?"); return; }
    WritePrivateProfileStringW(L"Settings", L"BaselineDone", L"1", (g_dir + L"\\WoLongVR.ini").c_str());
    Log("BASELINE (DLSS mode from the mod menu) VR settings written to graphics_option.json (Custom, Window mode, VSync off, AO, SSR, motion blur, chromatic aberration, film grain, DOF, lens flare off); old file kept as .wolongvr_backup");
}
static void LogGameSet() {
    auto opt = [](size_t rva) { return *(int*)(g_base + rva); };
    Log("GAMESET display %d resolution %d vsync %d(0 on) fps %u upscaler %d dlss mode %d AO %d SSR %d MB %d CA %d FG %d DOF %d LF %d (effects: 0 on, 1 off)",
        opt(0x4141ed0), opt(0x4141f4c), opt(0x4141f50), (unsigned)g_base[0x4141ed8], opt(0x4141f90), opt(0x4141fa8), opt(0x4141f68), opt(0x4141f64), opt(0x4141f6c),
        opt(0x4141f70), opt(0x4141f74), opt(0x4141f78), opt(0x4141f7c));
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(mod);
    g_t0 = GetTickCount64();
    QueryPerformanceFrequency(&g_qpf);
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    g_dir = exe;
    g_dir = g_dir.substr(0, g_dir.find_last_of(L"\\/"));
    g_base = (uint8_t*)GetModuleHandleW(nullptr);
    g_log = _wfsopen((g_dir + L"\\WoLongVR.log").c_str(), L"w", _SH_DENYWR);  // others may read it while the game runs
    AddVectoredExceptionHandler(1, ExHandler);
    if (GetPrivateProfileIntW(L"Probe", L"VR", 1, (g_dir + L"\\WoLongVR.ini").c_str())) VrBaseline();
    bool ok = ProxyLoad(g_dir);
    Log("WoLongVR %s, exe %ls, real xinput %ls (%s)", kVersion, exe, ProxyRealPath(), ok ? "loaded" : "FAILED");
    CreateThread(nullptr, 0, [](void*) -> DWORD { InitThread(); return 0; }, nullptr, 0, nullptr);
    return TRUE;
}
