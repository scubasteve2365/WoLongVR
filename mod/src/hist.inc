// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// Temporal history per eye (build 6), from HOOK_MAP.md "Sixth pass" (static) and Rift Apart VR's "DLSS for each eye"
// (same author, MIT). Render twice draws the same packet for the left eye, then the right: without this, DLSS, its
// camera history, the engine's previous cameras and the jitter all see left, right, left.
// Hist bits (ini Hist, lab `hist`): 1 DLSS viewport per eye (left 1, right 2), 2 DLSS camera history per eye,
// 4 the engine's previous cameras per eye (view data A and B), 8 jitter and draw counter once per pair.

static int g_hist = 15;
static std::atomic<int> g_histB{0};  // lab `histb` (1 made it worse: RigB 2026-12-03)
static uint8_t* g_slWrapper = nullptr;     // exe+417c5e0
static uint8_t* g_slReset = nullptr;       // exe+2f7ba1c: reset history at the next evaluate
static int32_t* g_drawCounter = nullptr;   // exe+414c2b8
static uint8_t* g_slCurView = nullptr;     // exe+41394b0 (previous view +0x40)
static uint8_t* g_slCurProj = nullptr;     // exe+4139530 (previous projection +0x40)
static int32_t* g_slState = nullptr;       // exe+4148c3c: 0 setup, 1 tag, 2..5 evaluate
static std::atomic<uint64_t> c_slConst[3], c_slEval[3], c_slTag{0}, c_slOpt{0}, c_slFree{0}, c_eyeMarks{0};
static bool g_slHooked = false;

using SlConstFn = int(__cdecl*)(const void*, const void*, const void*);
using SlEvalFn = int(__cdecl*)(uint32_t, const void*, const void**, uint32_t, void*);
using SlTagFn = int(__cdecl*)(const void*, const void*, uint32_t, void*);
using SlOptFn = int(__cdecl*)(const void*, const void*);
using SlFreeFn = int(__cdecl*)(uint32_t, const void*);
static SlConstFn o_slConst; static SlEvalFn o_slEval; static SlTagFn o_slTag; static SlOptFn o_slOpt; static SlFreeFn o_slFree;

static void VpCopy(const void* vp, uint8_t* out, uint32_t n) { memcpy(out, vp, 0x28); *(uint32_t*)(out + 0x20) = n; }
static int EyeViewport() { int e = g_cmdEye.load(); return ((g_hist & 1) && (e == 0 || e == 1)) ? e + 1 : 0; }
static bool g_resetPending[3];


// Build 87 (Steve 2026-12-06, Rebuilt Stereo borrow plan step 1): log-only DLSS jitter probe, lab `jitprobe 0/1`.
// Per eye over 64 DLSS constant calls: mean jitter (px, as sent to Streamline), share >= 0 on each axis, the jitter index
// (renderer +0xd98, read at HistBefore) and the draw counter. Another modder found that with alternating eyes a 64-entry
// Halton table indexed by frame & 63 gives each eye only one half of the pixel in x.
static std::atomic<int> g_jitProbe{0};
static std::atomic<uint8_t*> g_jpRenderer{nullptr};
struct JitAcc { int n = 0; double sx = 0, sy = 0; int px = 0, py = 0; int maxIdx = -1; uint64_t seen[4] = {}; int seq[8]; int nseq = 0; int lastDraw = 0; int idxNow = -1; };
static JitAcc g_jp[2];
static int g_jpMaxIdx = -1;
static void JitProbeAdd(int eye, float jx, float jy) {
    JitAcc& a = g_jp[eye];
    int idx = a.idxNow;
    a.n++; a.sx += jx; a.sy += jy; if (jx >= 0) a.px++; if (jy >= 0) a.py++;
    if (idx >= 0 && idx < 256) a.seen[idx >> 6] |= 1ull << (idx & 63);
    if (idx > a.maxIdx) a.maxIdx = idx; if (idx > g_jpMaxIdx) g_jpMaxIdx = idx;
    if (a.nseq < 8) a.seq[a.nseq++] = idx;
    if (a.n >= 64) {
        int distinct = 0; for (auto w : a.seen) distinct += (int)__popcnt64(w);
        char sq[96] = {}; int o = 0; for (int i = 0; i < a.nseq; i++) o += sprintf_s(sq + o, sizeof(sq) - o, "%s%d", i ? " " : "", a.seq[i]);
        Log("JITPROBE eye %s mode %s: mean x %+.3f y %+.3f px, share x>=0 %.0f%%, share y>=0 %.0f%%, distinct indices %d, index seq (first 8) %s | largest index %d (table %d?), draw %d",
            eye ? "R" : "L", g_altEye ? "Rebuilt" : "Native", a.sx / a.n, a.sy / a.n, 100.0 * a.px / a.n, 100.0 * a.py / a.n, distinct, sq, a.maxIdx, g_jpMaxIdx + 1, a.lastDraw);
        a = JitAcc{};
    }
}
static std::atomic<int> g_slConstLog{0};
static int __cdecl H_slConst(const void* values, const void* frame, const void* vp) {
    int n = EyeViewport();
    c_slConst[n]++;
    if (!n) return o_slConst(values, frame, vp);
    uint8_t* blk = (uint8_t*)values;  // a reset reaches only the eye drawn next: carry it to the other eye too
    if (blk[0x1bf]) { g_resetPending[n == 1 ? 2 : 1] = true; g_resetPending[n] = false; }
    else if (g_resetPending[n]) { blk[0x1bf] = 1; g_resetPending[n] = false; }
    { const float* j = (const float*)(blk + 32 + 5 * 64); g_rbJitNow[n - 1][0] = j[0]; g_rbJitNow[n - 1][1] = j[1]; if (g_jitProbe.load()) JitProbeAdd(n - 1, j[0], j[1]); }  // after five 4x4 matrices
    if (g_slConstLog > 0) {  // lab `slconst N`: the DLSS constants of the next N eye calls (build 63)
        g_slConstLog--;
        const float* f = (const float*)(blk + 32);
        Log("SLCONST vp %d jitter %.3f %.3f mvscale %.4f %.4f | flags depthInv %u camMotionIncl %u mv3D %u reset %u | clipToPrevClip row0 %.4f %.4f %.4f %.4f row3 %.4f %.4f %.4f %.4f",
            n, f[80], f[81], f[82], f[83], blk[0x1bc], blk[0x1bd], blk[0x1be], blk[0x1bf], f[48], f[49], f[50], f[51], f[60], f[61], f[62], f[63]);
        // build 67: the whole matrix, next to the mod's own clip-to-previous-clip of this eye (inverse current x previous)
        float inv[16], ex[16] = {};
        if (RbInv(g_rbCurVP[n - 1], inv)) for (int r = 0; r < 4; r++) for (int cc = 0; cc < 4; cc++) for (int k = 0; k < 4; k++) ex[r * 4 + cc] += inv[r * 4 + k] * g_rbPrevVP[n - 1][k * 4 + cc];
        Log("SLC2P vp %d game  %.5f %.5f %.5f %.5f | %.5f %.5f %.5f %.5f | %.5f %.5f %.5f %.5f | %.5f %.5f %.5f %.5f", n,
            f[48], f[49], f[50], f[51], f[52], f[53], f[54], f[55], f[56], f[57], f[58], f[59], f[60], f[61], f[62], f[63]);
        Log("SLC2P vp %d mod   %.5f %.5f %.5f %.5f | %.5f %.5f %.5f %.5f | %.5f %.5f %.5f %.5f | %.5f %.5f %.5f %.5f", n,
            ex[0], ex[1], ex[2], ex[3], ex[4], ex[5], ex[6], ex[7], ex[8], ex[9], ex[10], ex[11], ex[12], ex[13], ex[14], ex[15]);
    }
    alignas(8) uint8_t c[0x28]; VpCopy(vp, c, (uint32_t)n);
    return o_slConst(values, frame, c);
}
// Build 43 (RESTEREO_PLAN step 2, probe): Streamline structures from sl_core_types.h (layout as Rift Apart VR read them).
struct SlBase { void* next; uint8_t type[16]; size_t version; };
struct SlResource : SlBase { uint32_t kind; void* native; void* memory; void* view; uint32_t state, width, height, nativeFormat; };
struct SlExtent { uint32_t top, left, width, height; };
struct SlTag : SlBase { SlResource* resource; uint32_t bufferType; uint32_t lifecycle; SlExtent extent; };
static std::atomic<int> g_slLog{0};
static void LogTag(const char* where, int vp, const SlTag& t) {
    D3D12_RESOURCE_DESC d{};
    if (t.resource && t.resource->native) d = ((ID3D12Resource*)t.resource->native)->GetDesc();
    Log("%s vp %d type %u native %p state %#x lifecycle %u extent %u %u %ux%u | resource %llux%u format %u flags %#x", where, vp, t.bufferType,
        t.resource ? t.resource->native : nullptr, t.resource ? t.resource->state : 0, t.lifecycle, t.extent.left, t.extent.top, t.extent.width, t.extent.height,
        (unsigned long long)d.Width, d.Height, (unsigned)d.Format, (unsigned)d.Flags);
}
static int __cdecl H_slEval(uint32_t feature, const void* frame, const void** inputs, uint32_t count, void* cmd) {
    if (g_slLog > 0 && inputs && count <= 16) {
        g_slLog--;
        int vpn = EyeViewport();
        Log("SLEVAL vp %d feature %u inputs %u cmd %p", vpn, feature, count, cmd);
        for (uint32_t i = 0; i < count; i++) {
            const SlBase* b = (const SlBase*)inputs[i]; if (!b) continue;
            uint32_t g; memcpy(&g, b->type, 4);
            if (g == 0x4c6a5aad) LogTag("SLEVAL  tag", vpn, *(const SlTag*)b); else Log("SLEVAL  input %u guid %08x version %zu", i, g, b->version);
        }
    }
    int n = EyeViewport();
    c_slEval[n]++;
    if (feature == 0) RbCopyAtDlss(n, cmd);
    if (feature == 0) RbMvFixAtDlss(n, cmd);
    if (!n || !inputs || count == 0 || count > 8) return o_slEval(feature, frame, inputs, count, cmd);
    const void* in[8]; alignas(8) uint8_t c[0x28];
    for (uint32_t i = 0; i < count; i++) {
        in[i] = inputs[i];
        if (inputs[i] && memcmp(inputs[i], g_slWrapper + 0x4c8, 16) == 0) { VpCopy(inputs[i], c, (uint32_t)n); in[i] = c; }  // same struct type
    }
    return o_slEval(feature, frame, in, count, cmd);
}
// Tags, options and freeing go to the game's viewport and both eye viewports: the eyes use the same engine textures in turn.
static int __cdecl H_slTag(const void* vp, const void* tags, uint32_t n, void* cmd) {
    c_slTag++;
    if (g_slLog > 0 && tags) for (uint32_t i = 0; i < n && i < 16; i++) LogTag("SLTAG", EyeViewport(), ((const SlTag*)tags)[i]);
    if (tags) for (uint32_t i = 0; i < n && i < 16; i++) { const SlTag& t = ((const SlTag*)tags)[i]; if (t.resource) RbNoteTag(t.bufferType, (ID3D12Resource*)t.resource->native, t.resource->state); }
    int r = o_slTag(vp, tags, n, cmd);
    alignas(8) uint8_t c[0x28];
    for (uint32_t e = 1; e <= 2; e++) { VpCopy(vp, c, e); o_slTag(c, tags, n, cmd); }
    return r;
}
static int __cdecl H_slOpt(const void* vp, const void* opt) {
    c_slOpt++;
    int r = o_slOpt(vp, opt);
    alignas(8) uint8_t c[0x28];
    for (uint32_t e = 1; e <= 2; e++) { VpCopy(vp, c, e); o_slOpt(c, opt); }
    return r;
}
static int __cdecl H_slFree(uint32_t feature, const void* vp) {
    c_slFree++;
    int r = o_slFree(feature, vp);
    alignas(8) uint8_t c[0x28];
    for (uint32_t e = 1; e <= 2; e++) { VpCopy(vp, c, e); o_slFree(feature, c); }
    return r;
}
// The wrapper's function pointers are plain data written once by SL_LOAD: swapped once they are filled.
static void HistHookStreamline() {
    if (g_slHooked || !g_slWrapper) return;
    void** f = (void**)g_slWrapper;
    void *cst = f[0x550 / 8], *ev = f[0x518 / 8], *tg = f[0x530 / 8], *op = f[0x588 / 8], *fr = f[0x528 / 8];
    if (!cst || !ev || !tg || !op || !fr) return;
    g_slHooked = true;
    o_slConst = (SlConstFn)cst; o_slEval = (SlEvalFn)ev; o_slTag = (SlTagFn)tg; o_slOpt = (SlOptFn)op; o_slFree = (SlFreeFn)fr;
    DWORD old; VirtualProtect(g_slWrapper + 0x500, 0x100, PAGE_READWRITE, &old);
    f[0x550 / 8] = (void*)H_slConst; f[0x518 / 8] = (void*)H_slEval; f[0x530 / 8] = (void*)H_slTag; f[0x588 / 8] = (void*)H_slOpt; f[0x528 / 8] = (void*)H_slFree;
    uint32_t vpNow = *(uint32_t*)(g_slWrapper + 0x4e8);
    // Tags are sent once, in DLSS state 1, maybe before this point: the state goes back to 1 so the next draw tags again,
    // now for all three viewports, then moves on to evaluating as usual.
    int st = g_slState ? *g_slState : -1;
    if (g_slState && *g_slState >= 2) *g_slState = g_rbMode ? 0 : 1;  // Rebuilt Stereo needs the setup step's depth and motion tags
    Log("HIST Streamline calls taken over in the wrapper (game viewport %u, DLSS state %d -> %d): eyes get viewports 1 and 2", vpNow, st, g_slState ? *g_slState : -1);
}

// Per-eye stores.
struct EyeHist {
    alignas(16) uint8_t slView[0x40], slProj[0x40];
    bool slHave = false;
    alignas(16) uint8_t body[2][0x148];   // [0] last tick, [1] the tick before
    int bodies = 0;
};
static EyeHist g_eh[2];
static int32_t g_jitterIdx = 0, g_drawCount = 0;
static uint64_t c_histPairs = 0;
static void HistReset() { for (auto& e : g_eh) { e.slHave = false; e.bodies = 0; } }

// Before an eye's draw. rec holds that eye's clean camera (no jitter yet).
static void HistBefore(int eye, uint8_t* renderer, uint8_t* vd, uint8_t* rec, uint8_t* device) {
    EyeHist& h = g_eh[eye];
    if ((g_hist & 2) && g_slCurView && h.slHave) { memcpy(g_slCurView, h.slView, 0x40); memcpy(g_slCurProj, h.slProj, 0x40); }
    if ((g_hist & 4) && vd) {
        const uint8_t* now = rec + 0x10;
        memcpy(vd + 0x870, h.bodies >= 1 ? h.body[0] : now, 0x148);
        // Build 67: the velocity pass reads B instead of A when packet +0x256 is not 0 (a tick was skipped; RigB 144 Hz often,
        // RigA rarely). Each eye's DLSS history is its own last draw either way, so B holds that too (lab `histb 0`: old way).
        bool bOwn = g_histB.load() != 0;
        memcpy(vd + 0x9c0, bOwn ? (h.bodies >= 1 ? h.body[0] : now) : (h.bodies >= 2 ? h.body[1] : (h.bodies >= 1 ? h.body[0] : now)), 0x148);
    }
    if (g_jitProbe.load() && renderer) { g_jp[eye].idxNow = -2; }  // index read after the hist-8 handling below
    if (g_hist & 8) {
        if (eye == 0) { g_jitterIdx = *(int32_t*)(renderer + 0xd98); if (g_drawCounter) g_drawCount = *g_drawCounter; }
        else { *(int32_t*)(renderer + 0xd98) = g_jitterIdx; if (g_drawCounter) *g_drawCounter = g_drawCount; }
    }
    if (g_jitProbe.load() && renderer) { g_jp[eye].idxNow = *(int32_t*)(renderer + 0xd98); g_jp[eye].lastDraw = g_drawCounter ? *g_drawCounter : 0; }
    if (device && g_cbTableOk && WriteCallback(device, 0x200 | (uint64_t)eye | ((uint64_t)(g_rbMode >= 1 ? g_rbVPSeq : 0) << 16))) c_eyeMarks++;
}
static void HistAfter(int eye, uint8_t* rec_clean) {
    EyeHist& h = g_eh[eye];
    if (g_slCurView) { memcpy(h.slView, g_slCurView, 0x40); memcpy(h.slProj, g_slCurProj, 0x40); h.slHave = true; }
    memcpy(h.body[1], h.body[0], 0x148);
    memcpy(h.body[0], rec_clean, 0x148);
    if (h.bodies < 2) h.bodies++;
}
static void HistLog() {
    Log("HIST bits %d | constants vp0 %llu vp1 %llu vp2 %llu | evaluates vp0 %llu vp1 %llu vp2 %llu | tags %llu options %llu frees %llu | eye marks %llu | jitter index %d counter %d",
        g_hist, (unsigned long long)c_slConst[0].exchange(0), (unsigned long long)c_slConst[1].exchange(0), (unsigned long long)c_slConst[2].exchange(0),
        (unsigned long long)c_slEval[0].exchange(0), (unsigned long long)c_slEval[1].exchange(0), (unsigned long long)c_slEval[2].exchange(0),
        (unsigned long long)c_slTag.exchange(0), (unsigned long long)c_slOpt.exchange(0), (unsigned long long)c_slFree.exchange(0),
        (unsigned long long)c_eyeMarks.exchange(0), g_jitterIdx, g_drawCount);
    RbDumpWrite();
    RbScoreWrite();
    if (g_rbMode >= 2) Log("REBUILD rebuilt %llu (own held image first %llu), ring busy %llu, DLSS vectors fixed %llu (draw matrices from the ring %llu, live %llu)", (unsigned long long)c_rbRebuilds.exchange(0), (unsigned long long)c_rbOwn.exchange(0), (unsigned long long)c_rbBusy.exchange(0), (unsigned long long)c_rbMvFix.exchange(0), (unsigned long long)c_rbVPRing.exchange(0), (unsigned long long)c_rbVPLive.exchange(0));
    if (g_rbMode >= 2) {  // ghost 74g6
        Log("RBTIME GPU per rebuild: without hair fill %u x %.3f ms, with it %u x %.3f ms, paired second %u x %.3f ms", g_rbQN[0], g_rbQN[0] ? g_rbQSum[0] / g_rbQN[0] : 0.0,
            g_rbQN[1], g_rbQN[1] ? g_rbQSum[1] / g_rbQN[1] : 0.0, g_rbQN[2], g_rbQN[2] ? g_rbQSum[2] / g_rbQN[2] : 0.0);
        for (int k = 0; k < 3; k++) { g_rbQSum[k] = 0; g_rbQN[k] = 0; }
    }
    if (g_lookProbe && g_lkProbes) {  // build 91: per source, mean over cells of |luma diff| and |tint diff| against the next drawn frame
        double px = 0; for (int i = 0; i < 5; i++) px += g_lkAcc[i * 5 + 3];
        double L[5], T[5], P[5], D[5];
        for (int i = 0; i < 5; i++) { double c = g_lkAcc[i * 5 + 2]; L[i] = c ? g_lkAcc[i * 5] / 1024.0 / c : 0; T[i] = c ? g_lkAcc[i * 5 + 1] / 1024.0 / c : 0; D[i] = c ? g_lkAcc[i * 5 + 4] / 1024.0 / c : 0; P[i] = px ? 100.0 * g_lkAcc[i * 5 + 3] / px : 0; }
        Log("LOOKPROBE held %.4f (%.1f%%) drawn-move %.4f (%.1f%%) drawn-near %.4f (%.1f%%) gapwalk %.4f (%.1f%%) sky %.4f (%.1f%%) | tint held %.4f move %.4f near %.4f gap %.4f sky %.4f | drawn luma %.3f %.3f %.3f %.3f %.3f | cells %.0f %.0f %.0f %.0f %.0f | probes %u",
            L[0], P[0], L[1], P[1], L[2], P[2], L[3], P[3], L[4], P[4], T[0], T[1], T[2], T[3], T[4], D[0], D[1], D[2], D[3], D[4],
            g_lkAcc[2], g_lkAcc[7], g_lkAcc[12], g_lkAcc[17], g_lkAcc[22], g_lkProbes);
        { double c = g_lkAcc[27]; Log("LOOKPROBE same surface held-drawn: luma %.4f tint %.4f signed luma %+.4f, cells %.0f, %.1f%% of pixels", c ? g_lkAcc[25] / 1024.0 / c : 0, c ? g_lkAcc[26] / 1024.0 / c : 0, c ? g_lkAcc[29] / 1024.0 / c - 1 : 0, c, px ? 100.0 * g_lkAcc[28] / px : 0); }
        for (double& v : g_lkAcc) v = 0; g_lkProbes = 0;
    }
    if (g_rbMode >= 2 && (g_rbCloseR || g_rbCloseRB >= 0)) Log("RBCLOSE closed rebuilds %llu (r %d min %d, B r %d min %d)", (unsigned long long)c_rbClose.exchange(0), g_rbCloseR.load(), g_rbCloseMin.load(), g_rbCloseRB.load(), g_rbCloseMinB.load());
    if (g_rbMode >= 2) Log("RBRING %s: rebuilds with their draw's matrices %llu, of them different from the live ones %llu, draw not in the ring %llu", g_rbRingOn ? "on" : "off (lab)", (unsigned long long)c_rbRingUse.exchange(0), (unsigned long long)c_rbRingDiff.exchange(0), (unsigned long long)c_rbRingMiss.exchange(0));
    if (g_rbMode) Log("REBUILD mode %d | per-eye copies %llu, without tags %llu | tags seen: depth %p motion %p", g_rbMode.load(), (unsigned long long)c_rbCopies.exchange(0), (unsigned long long)c_rbNoTag.exchange(0), (void*)g_rbTag[0].res, (void*)g_rbTag[1].res);
}
