// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// Rebuilt Stereo (RESTEREO_PLAN.md), after Rift Apart VR's depth based alternate eye (same author, MIT;
// C:\VRLab\games\RiftApartVR\Alternate_Eye_Depth_Rebuild_Guide.md, rebuild.inc).
// Step 2 (build 44): each eye's depth and motion vectors, copied at that eye's DLSS call on the game's command list.
// Wo Long tags its DLSS inputs once, in Streamline's setup step (lab, RigB 2026-11-30): depth R32G8X24_TYPELESS in
// DEPTH_WRITE (0x10), motion vectors R16G16 and the input colour in RENDER_TARGET (0x4), all at the scene size; one set
// the eyes use in turn. Streamline moves them from the tagged state and back, so at the DLSS call they are in that state.
// Included in main.cpp after hist.inc.

static std::atomic<int> g_rbMode{0};          // 0 off; 1 copy depth and motion per eye (lab `rebuild`)
struct RbTagged { ID3D12Resource* res = nullptr; uint32_t state = 0; };
static RbTagged g_rbTag[5];                     // by Streamline buffer type: 0 depth, 1 motion, 2 hudless, 3 input, 4 output
static ID3D12Resource* g_rbDepth[2] = {}, *g_rbMv[2] = {};
static bool g_rbValid[2] = {false, false};
static uint32_t g_rbW = 0, g_rbH = 0;
static std::atomic<uint64_t> c_rbCopies{0}, c_rbNoTag{0};
static std::mutex g_rbMx;
// Each eye's camera at its last draw and the draw before (world-to-clip, record +0x100), for the motion vectors (build 52).
static float g_rbCurVP[2][16], g_rbPrevVP[2][16];
// Build 67: the command thread records an eye's DLSS call after the main thread may have moved on to that eye's next draw,
// so the live g_rbCurVP / g_rbPrevVP can be a draw out of step there. Each draw's pair is kept in a ring, and the draw's
// start marker in the command stream (0x200) carries its number, so the DLSS-time passes take that draw's own matrices.
struct RbVPRec { float cur[16], prev[16]; int eye; uint32_t seq; };
static RbVPRec g_rbVPRing[64];
static uint32_t g_rbVPSeq = 0;               // main thread

static std::atomic<uint64_t> c_rbVPRing{0}, c_rbVPLive{0};
static const float* RbCmdVP(int eye, bool prev) {  // command thread: this draw's matrices if the ring still has them
    uint32_t s = g_cmdVPSeq.load();
    const RbVPRec& r = g_rbVPRing[s & 63];
    if (s && r.seq == s && r.eye == eye) { c_rbVPRing++; return prev ? r.prev : r.cur; }
    c_rbVPLive++; return prev ? g_rbPrevVP[eye] : g_rbCurVP[eye];
}
static float g_rbDumpVP[2][2][16];
// DLSS jitter (scene pixels) of each eye's constants, and the one its depth copy was drawn with (build 61).
static float g_rbJitNow[2][2], g_rbJitDepth[2][2];
static std::atomic<float> g_rbJitSign{1.f};  // lab `rbjit`

static void RbNoteTag(uint32_t type, ID3D12Resource* r, uint32_t state) {
    if (type > 4 || !r) return;
    std::lock_guard<std::mutex> lk(g_rbMx);
    g_rbTag[type].res = r; g_rbTag[type].state = state;
}
static ID3D12Resource* RbTexture(ID3D12Device* dev, UINT w, UINT h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1;
    d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = fl;
    ID3D12Resource* r = nullptr;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, __uuidof(ID3D12Resource), (void**)&r))) return nullptr;
    return r;
}
static void RbBarrier(ID3D12GraphicsCommandList* l, ID3D12Resource* r, uint32_t from, uint32_t to) {
    if (from == to) return;  // a barrier from a state to itself removed the device in Rift Apart
    D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = r;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = (D3D12_RESOURCE_STATES)from; b.Transition.StateAfter = (D3D12_RESOURCE_STATES)to;
    l->ResourceBarrier(1, &b);
}
static void RbDumpAtDlss(int eye, ID3D12GraphicsCommandList* list);
static int RbMvFixMode(); static int RbMvCopyOn();
// At an eye's DLSS call (viewport 1 left, 2 right), before Streamline runs.
static void RbCopyAtDlss(int vp, void* cmd) {
    if (!g_rbMode || vp < 1 || vp > 2 || !cmd) return;
    int eye = vp - 1;
    RbTagged dt, mt;
    { std::lock_guard<std::mutex> lk(g_rbMx); dt = g_rbTag[0]; mt = g_rbTag[1]; }
    if (!dt.res || !mt.res) { c_rbNoTag++; return; }
    D3D12_RESOURCE_DESC dd = dt.res->GetDesc(), md = mt.res->GetDesc();
    if (dd.Format != DXGI_FORMAT_R32G8X24_TYPELESS || md.Width != dd.Width || md.Height != dd.Height) return;
    auto* list = (ID3D12GraphicsCommandList*)cmd;
    if (!g_rbDepth[0] || g_rbW != dd.Width || g_rbH != dd.Height) {
        ID3D12Device* dev = nullptr;
        if (FAILED(dt.res->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return;
        g_rbW = (uint32_t)dd.Width; g_rbH = dd.Height;  // a size change leaves the old ones to the process (may be in flight)
        for (int e = 0; e < 2; e++) {
            g_rbDepth[e] = RbTexture(dev, g_rbW, g_rbH, dd.Format, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            g_rbMv[e] = RbTexture(dev, g_rbW, g_rbH, md.Format, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            g_rbValid[e] = false;
        }
        dev->Release();
        Log("REBUILD per-eye depth and motion %ux%u (depth format %u, motion format %u)", g_rbW, g_rbH, (unsigned)dd.Format, (unsigned)md.Format);
    }
    if (!g_rbDepth[eye] || !g_rbMv[eye]) return;
    D3D12_RESOURCE_BARRIER b[4] = {};
    auto tr = [](D3D12_RESOURCE_BARRIER& x, ID3D12Resource* r, uint32_t a, uint32_t c) {
        x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r; x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        x.Transition.StateBefore = (D3D12_RESOURCE_STATES)a; x.Transition.StateAfter = (D3D12_RESOURCE_STATES)c; };
    int n = 0;
    if (dt.state != D3D12_RESOURCE_STATE_COPY_SOURCE) tr(b[n++], dt.res, dt.state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    if (mt.state != D3D12_RESOURCE_STATE_COPY_SOURCE) tr(b[n++], mt.res, mt.state, D3D12_RESOURCE_STATE_COPY_SOURCE);
    tr(b[n++], g_rbDepth[eye], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    tr(b[n++], g_rbMv[eye], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    list->ResourceBarrier(n, b);
    list->CopyResource(g_rbDepth[eye], dt.res);
    g_rbJitDepth[eye][0] = g_rbJitNow[eye][0]; g_rbJitDepth[eye][1] = g_rbJitNow[eye][1];
    list->CopyResource(g_rbMv[eye], mt.res);
    for (int i = 0; i < n; i++) std::swap(b[i].Transition.StateBefore, b[i].Transition.StateAfter);
    list->ResourceBarrier(n, b);
    g_rbValid[eye] = true;
    c_rbCopies++;
    if (!((g_altEye || RbMvFixMode() == 5) && g_rbMode >= 2 && RbMvFixMode() >= 2 && RbMvCopyOn())) RbDumpAtDlss(eye, list);  // build 67: mode 4 dumps the corrected vectors
}

// Lab `rbdump <path>`: at the next DLSS call of each eye, copy that eye's depth (plane 0, 32-bit float) and motion vectors
// into readback buffers; two seconds later write them as raw files (<path>_d0.raw, _m0.raw, _d1.raw, _m1.raw) with a .txt
// giving the row pitch and size. No fence: lab only, read long after the GPU finished.
static std::string g_rbDumpPath; static int g_rbDumpLeft = 0; static ULONGLONG g_rbDumpAt = 0;
static ID3D12Resource* g_rbRead[2][2] = {};
static D3D12_PLACED_SUBRESOURCE_FOOTPRINT g_rbFp[2][2];
static void RbDumpAtDlss(int eye, ID3D12GraphicsCommandList* list) {
    if (!g_rbDumpLeft || eye < 0 || eye > 1 || !g_rbDepth[eye] || !(g_rbDumpLeft & (1 << eye))) return;
    ID3D12Device* dev = nullptr; if (FAILED(g_rbDepth[eye]->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return;
    for (int k = 0; k < 2; k++) {
        ID3D12Resource* src = k == 0 ? g_rbDepth[eye] : g_rbMv[eye];
        D3D12_RESOURCE_DESC d = src->GetDesc(); UINT64 total = 0;
        dev->GetCopyableFootprints(&d, 0, 1, 0, &g_rbFp[eye][k], nullptr, nullptr, &total);
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = total; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1;
        bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (!g_rbRead[eye][k] && FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&g_rbRead[eye][k]))) continue;
        RbBarrier(list, src, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION a{}, b{};
        a.pResource = g_rbRead[eye][k]; a.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; a.PlacedFootprint = g_rbFp[eye][k];
        b.pResource = src; b.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; b.SubresourceIndex = 0;
        list->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr);
        RbBarrier(list, src, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    }
    dev->Release();
    memcpy(g_rbDumpVP[eye][0], RbCmdVP(eye, false), 64); memcpy(g_rbDumpVP[eye][1], RbCmdVP(eye, true), 64);
    g_rbDumpLeft &= ~(1 << eye);
    if (!g_rbDumpLeft) g_rbDumpAt = GetTickCount64() + 2000;
}
static void RbDumpWrite() {
    if (!g_rbDumpAt || GetTickCount64() < g_rbDumpAt) return;
    g_rbDumpAt = 0;
    for (int e = 0; e < 2; e++) for (int k = 0; k < 2; k++) {
        ID3D12Resource* r = g_rbRead[e][k]; if (!r) continue;
        void* p = nullptr; D3D12_RANGE rg{0, (SIZE_T)r->GetDesc().Width};
        if (FAILED(r->Map(0, &rg, &p))) continue;
        std::string f = g_rbDumpPath + (k == 0 ? "_d" : "_m") + std::to_string(e);
        FILE* o = nullptr;
        if (!fopen_s(&o, (f + ".raw").c_str(), "wb") && o) { fwrite(p, 1, (size_t)r->GetDesc().Width, o); fclose(o); }
        if (!fopen_s(&o, (f + ".txt").c_str(), "w") && o) {
            fprintf(o, "%u %u %u %u\n", g_rbFp[e][k].Footprint.Width, g_rbFp[e][k].Footprint.Height, g_rbFp[e][k].Footprint.RowPitch, (unsigned)g_rbFp[e][k].Footprint.Format);
            for (int m = 0; m < 2; m++) { for (int i = 0; i < 16; i++) fprintf(o, "%.9g ", g_rbDumpVP[e][m][i]); fprintf(o, "\n"); }
            fclose(o);
        }
        D3D12_RANGE none{0, 0}; r->Unmap(0, &none);
    }
    Log("REBUILD dump written: %s_*", g_rbDumpPath.c_str());
}
