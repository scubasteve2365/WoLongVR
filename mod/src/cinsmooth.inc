// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// Build 83: cutscene smoothing (Steve, build 81: the 30 fps cutscenes look choppy on the screen). Included by wlxr.cpp.
// The game draws an in-engine cutscene 30 times a second; the headset shows 72. The screen shows the scene one game frame
// late, and each headset frame gets a picture between the last two game frames: block matching on quarter-size brightness
// finds how each 16x16 block moved, and both frames are pushed along that motion to the in-between moment and mixed.
// Where they disagree (something appeared or vanished), the nearer frame in time is used. Mode 0 Off (as before),
// 1 Blend (mix only), 2 Motion (default). Lab `cinsmooth`, ini CutsceneSmoothing, menu row in Experimental.
static std::atomic<int> g_cinSmooth{2};
void SetCinSmooth(int m) { g_cinSmooth = m < 0 ? 0 : m > 2 ? 2 : m; }
int CinSmooth() { return g_cinSmooth.load(); }
static std::atomic<bool> g_cinDumpWant{false}; static std::string g_cinDumpPath;
void CinDump(const char* base) { std::lock_guard<std::mutex> lk(g_dumpMx); g_cinDumpPath = base; g_cinDumpWant = true; }

static ID3D11Texture2D* g_cinTex[3] = {};               // the two last game frames, in-between
static ID3D11ShaderResourceView* g_cinSrv[3] = {};      // sRGB views
static ID3D11RenderTargetView* g_cinRtv = nullptr;       // in-between, sRGB
static ID3D11Texture2D* g_cinLum[2] = {}; static ID3D11ShaderResourceView* g_cinLumSrv[2] = {}; static ID3D11UnorderedAccessView* g_cinLumUav[2] = {};
static ID3D11Texture2D* g_cinFlow = nullptr; static ID3D11ShaderResourceView* g_cinFlowSrv = nullptr; static ID3D11UnorderedAccessView* g_cinFlowUav = nullptr;
static ID3D11Texture2D* g_cinFlowM = nullptr; static ID3D11ShaderResourceView* g_cinFlowMSrv = nullptr; static ID3D11UnorderedAccessView* g_cinFlowMUav = nullptr; static ID3D11ComputeShader* g_csMed = nullptr;
static ID3D11ComputeShader *g_csLum = nullptr, *g_csFlow = nullptr; static ID3D11PixelShader* g_psInterp = nullptr; static ID3D11Buffer* g_cinCb = nullptr;
static int g_cinW = 0, g_cinH = 0, g_cinLw = 0, g_cinLh = 0, g_cinFw = 0, g_cinFh = 0, g_cinCur = 0;  // g_cinCur: which of 0/1 is the newest
static int g_cinHave = 0; static double g_cinArrive = 0, g_cinPeriod = 33.3; static const Slot* g_cinSlot = nullptr; static uint64_t g_cinSeq = 0;
static uint64_t c_cinFrames = 0, c_cinShown = 0;

static const char* kCinShader = R"(
cbuffer C : register(b0) { uint2 lsz; uint2 fsz; float t; float mode; float lam; float pad; };
Texture2D<float4> src : register(t0);
RWTexture2D<float> lumOut : register(u0);
[numthreads(8, 8, 1)] void lum(uint2 id : SV_DispatchThreadID) {
    if (any(id >= lsz)) return;
    float s = 0; uint2 b = id * 4;
    [unroll] for (uint y = 0; y < 4; y++) [unroll] for (uint x = 0; x < 4; x++) s += dot(src.Load(int3(b + uint2(x, y), 0)).rgb, float3(0.299, 0.587, 0.114));
    lumOut[id] = s / 16;
}
Texture2D<float> lPrev : register(t0);
Texture2D<float> lCur : register(t1);
RWTexture2D<float2> flowOut : register(u0);
float Sad(int2 c, int2 d) {
    float s = 0;
    [unroll] for (int y = -3; y <= 4; y++) [unroll] for (int x = -3; x <= 4; x++) {
        int2 p = clamp(c + int2(x, y), int2(0, 0), int2(lsz) - 1), q = clamp(p + d, int2(0, 0), int2(lsz) - 1);
        s += abs(lCur.Load(int3(p, 0)) - lPrev.Load(int3(q, 0)));
    }
    return s;
}
// One thread per 4x4 quarter-size block: where in the previous frame this block of the newest frame came from.
[numthreads(8, 8, 1)] void flow(uint2 id : SV_DispatchThreadID) {
    if (any(id >= fsz)) return;
    int2 c = int2(id * 4) + 1;
    float s0 = Sad(c, int2(0, 0)), best = s0; int2 bd = int2(0, 0);
    for (int y = -12; y <= 12; y += 2) for (int x = -12; x <= 12; x += 2) {
        float s = Sad(c, int2(x, y)) + lam * (abs(x) + abs(y));
        if (s < best) { best = s; bd = int2(x, y); }
    }
    int2 cd = bd;
    for (int y2 = -1; y2 <= 1; y2++) for (int x2 = -1; x2 <= 1; x2++) {
        int2 d = cd + int2(x2, y2); float s = Sad(c, d) + lam * (abs(d.x) + abs(d.y));
        if (s < best) { best = s; bd = d; }
    }
    if (s0 <= best * 1.10 + 0.3) { bd = int2(0, 0); best = s0; }
    float2 sub = 0;
    if (any(bd != 0)) {  // parabola through the three costs on each axis
        float xm = Sad(c, bd - int2(1, 0)), xp = Sad(c, bd + int2(1, 0)), ym = Sad(c, bd - int2(0, 1)), yp = Sad(c, bd + int2(0, 1));
        float dx = xm + xp - 2 * best, dy = ym + yp - 2 * best;
        sub.x = dx > 1e-4 ? clamp(0.5 * (xm - xp) / dx, -0.5, 0.5) : 0; sub.y = dy > 1e-4 ? clamp(0.5 * (ym - yp) / dy, -0.5, 0.5) : 0;
    }
    flowOut[id] = (float2(bd) + sub) / float2(lsz);  // in uv: newest -> previous
}
// 3x3 vector median: one wrong block (flat rock, sparks) takes its neighbours' motion.
Texture2D<float2> flowIn : register(t0);
[numthreads(8, 8, 1)] void med(uint2 id : SV_DispatchThreadID) {
    if (any(id >= fsz)) return;
    float2 v[9]; int k = 0;
    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) v[k++] = flowIn.Load(int3(clamp(int2(id) + int2(x, y), int2(0, 0), int2(fsz) - 1), 0));
    float bs = 1e9; float2 bv = v[4];
    [unroll] for (int i = 0; i < 9; i++) { float s = 0; [unroll] for (int j = 0; j < 9; j++) s += length(v[i] - v[j]); if (s < bs) { bs = s; bv = v[i]; } }
    flowOut[id] = bv;
}
Texture2D prevT : register(t0);
Texture2D curT : register(t1);
Texture2D<float2> flowT : register(t2);
SamplerState lin : register(s0);
float4 interp(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    float2 f = mode > 1.5 ? flowT.SampleLevel(lin, uv, 0) : float2(0, 0);
    float4 a = prevT.SampleLevel(lin, uv + f * t, 0), b = curT.SampleLevel(lin, uv - f * (1 - t), 0);
    float d = length(a.rgb - b.rgb);
    float w = lerp(t, t < 0.5 ? 0.0 : 1.0, mode > 1.5 ? saturate((d - 0.06) / 0.12) : 0.0);
    return float4(lerp(a.rgb, b.rgb, w), 1);
}
)";
static bool CinCreate(int w, int h) {
    static bool failed = false; if (failed) return false;
    if (g_cinW == w && g_cinH == h && g_cinRtv) return true;
    for (auto*& x : g_cinTex) if (x) { x->Release(); x = nullptr; }
    for (auto*& x : g_cinSrv) if (x) { x->Release(); x = nullptr; }
    if (g_cinRtv) { g_cinRtv->Release(); g_cinRtv = nullptr; }
    for (int i = 0; i < 2; i++) {
        if (g_cinLum[i]) g_cinLum[i]->Release(); if (g_cinLumSrv[i]) g_cinLumSrv[i]->Release(); if (g_cinLumUav[i]) g_cinLumUav[i]->Release();
        g_cinLum[i] = nullptr; g_cinLumSrv[i] = nullptr; g_cinLumUav[i] = nullptr;
    }
    if (g_cinFlow) { g_cinFlow->Release(); g_cinFlowSrv->Release(); g_cinFlowUav->Release(); g_cinFlow = nullptr; g_cinFlowSrv = nullptr; g_cinFlowUav = nullptr; }
    if (!g_csLum) {
        HMODULE dc = LoadLibraryA("d3dcompiler_47.dll");
        pD3DCompile compile = dc ? (pD3DCompile)GetProcAddress(dc, "D3DCompile") : nullptr;
        if (!compile) { failed = true; return false; }
        ID3DBlob *b1 = nullptr, *b2 = nullptr, *b3 = nullptr, *err = nullptr; size_t n = strlen(kCinShader);
        if (FAILED(compile(kCinShader, n, "cin", nullptr, nullptr, "lum", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b1, &err)) ||
            FAILED(compile(kCinShader, n, "cin", nullptr, nullptr, "flow", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b2, &err)) ||
            FAILED(compile(kCinShader, n, "cin", nullptr, nullptr, "interp", "ps_5_0", 0, 0, &b3, &err))) {
            Log("CUTSCENE smoothing shader error %s", err ? (const char*)err->GetBufferPointer() : "?"); failed = true; return false;
        }
        g_dev->CreateComputeShader(b1->GetBufferPointer(), b1->GetBufferSize(), nullptr, &g_csLum);
        g_dev->CreateComputeShader(b2->GetBufferPointer(), b2->GetBufferSize(), nullptr, &g_csFlow);
        g_dev->CreatePixelShader(b3->GetBufferPointer(), b3->GetBufferSize(), nullptr, &g_psInterp);
        b1->Release(); b2->Release(); b3->Release();
        { ID3DBlob* b4 = nullptr; if (SUCCEEDED(compile(kCinShader, n, "cin", nullptr, nullptr, "med", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b4, &err))) { g_dev->CreateComputeShader(b4->GetBufferPointer(), b4->GetBufferSize(), nullptr, &g_csMed); b4->Release(); }
          else Log("CUTSCENE smoothing median shader error %s", err ? (const char*)err->GetBufferPointer() : "?"); }
        D3D11_BUFFER_DESC cb{}; cb.ByteWidth = 32; cb.Usage = D3D11_USAGE_DEFAULT; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        g_dev->CreateBuffer(&cb, nullptr, &g_cinCb);
    }
    for (int i = 0; i < 3; i++) {
        D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
        d.Format = g_bgra ? DXGI_FORMAT_B8G8R8A8_TYPELESS : DXGI_FORMAT_R8G8B8A8_TYPELESS;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | (i == 2 ? D3D11_BIND_RENDER_TARGET : 0);
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_cinTex[i]))) { failed = true; return false; }
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = g_bgra ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1; g_dev->CreateShaderResourceView(g_cinTex[i], &sv, &g_cinSrv[i]);
    }
    {
        D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = g_bgra ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        g_dev->CreateRenderTargetView(g_cinTex[2], &rv, &g_cinRtv);
    }
    g_cinLw = w / 4; g_cinLh = h / 4; g_cinFw = (g_cinLw + 3) / 4; g_cinFh = (g_cinLh + 3) / 4;
    for (int i = 0; i < 2; i++) {
        D3D11_TEXTURE2D_DESC d{}; d.Width = g_cinLw; d.Height = g_cinLh; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
        d.Format = DXGI_FORMAT_R16_FLOAT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_cinLum[i]))) { failed = true; return false; }
        g_dev->CreateShaderResourceView(g_cinLum[i], nullptr, &g_cinLumSrv[i]); g_dev->CreateUnorderedAccessView(g_cinLum[i], nullptr, &g_cinLumUav[i]);
    }
    {
        D3D11_TEXTURE2D_DESC d{}; d.Width = g_cinFw; d.Height = g_cinFh; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
        d.Format = DXGI_FORMAT_R16G16_FLOAT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &g_cinFlow))) { failed = true; return false; }
        g_dev->CreateShaderResourceView(g_cinFlow, nullptr, &g_cinFlowSrv); g_dev->CreateUnorderedAccessView(g_cinFlow, nullptr, &g_cinFlowUav);
        if (g_cinFlowM) { g_cinFlowM->Release(); g_cinFlowMSrv->Release(); g_cinFlowMUav->Release(); g_cinFlowM = nullptr; }
        if (SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &g_cinFlowM))) { g_dev->CreateShaderResourceView(g_cinFlowM, nullptr, &g_cinFlowMSrv); g_dev->CreateUnorderedAccessView(g_cinFlowM, nullptr, &g_cinFlowMUav); }
    }
    g_cinW = w; g_cinH = h; g_cinHave = 0;
    Log("CUTSCENE smoothing ready: %dx%d, motion grid %dx%d", w, h, g_cinFw, g_cinFh);
    return g_cinRtv && g_cinFlowUav && g_psInterp && g_csFlow;
}
struct CinConst { uint32_t lw, lh, fw, fh; float t, mode, lam, pad; };
static void CinSetConst(float t, float mode) {
    CinConst k{(uint32_t)g_cinLw, (uint32_t)g_cinLh, (uint32_t)g_cinFw, (uint32_t)g_cinFh, t, mode, 0.02f, 0};
    g_ctx->UpdateSubresource(g_cinCb, 0, nullptr, &k, 0, 0);
}
static void CinDumpTex(ID3D11Texture2D* tex, const std::string& path) {  // lab: half size, 24 bit
    D3D11_TEXTURE2D_DESC d; tex->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    ID3D11Texture2D* st = nullptr; if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &st))) return;
    g_ctx->CopyResource(st, tex); D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(g_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
        FILE* f = nullptr; int w = (int)d.Width / 2, h = (int)d.Height / 2, row = w * 3, pad = (4 - row % 4) % 4;
        if (fopen_s(&f, path.c_str(), "wb") == 0 && f) {
            BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{}; fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (row + pad) * h;
            ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 24;
            fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); std::vector<uint8_t> line(row + pad);
            for (int y = 0; y < h; y++) {
                const uint8_t* s = (const uint8_t*)m.pData + (size_t)(y * 2) * m.RowPitch;
                for (int x = 0; x < w; x++) { const uint8_t* p = s + x * 8; line[x * 3] = g_bgra ? p[0] : p[2]; line[x * 3 + 1] = p[1]; line[x * 3 + 2] = g_bgra ? p[2] : p[0]; }
                fwrite(line.data(), row + pad, 1, f);
            }
            fclose(f); Log("DUMP %s", path.c_str());
        }
        g_ctx->Unmap(st, 0);
    }
    st->Release();
}
// XR thread, once per headset frame while the cutscene screen is up: returns the picture to put on the screen.
static ID3D11ShaderResourceView* CinFrame(const Slot* shown) {
    const int mode = g_cinSmooth.load();
    if (!mode || !shown || !shown->xrTex[0]) { g_cinHave = 0; return shown ? shown->eyeSrv : nullptr; }
    if (!CinCreate(g_ringW, g_ringH)) return shown->eyeSrv;
    const double now = Ms();
    ID3D11UnorderedAccessView* nu = nullptr; ID3D11ShaderResourceView* ns[3] = {};
    if (shown != g_cinSlot || shown->seq != g_cinSeq) {  // a new game frame
        g_cinSlot = shown; g_cinSeq = shown->seq; c_cinFrames++;
        if (g_cinHave) { double p = now - g_cinArrive; if (p > 15 && p < 80) g_cinPeriod = g_cinPeriod * 0.8 + p * 0.2; }
        g_cinArrive = now;
        g_cinCur ^= 1;
        g_ctx->CopyResource(g_cinTex[g_cinCur], shown->xrTex[0]);
        CinSetConst(0, (float)mode);
        g_ctx->CSSetConstantBuffers(0, 1, &g_cinCb);
        g_ctx->CSSetShader(g_csLum, nullptr, 0); g_ctx->CSSetShaderResources(0, 1, &g_cinSrv[g_cinCur]); g_ctx->CSSetUnorderedAccessViews(0, 1, &g_cinLumUav[g_cinCur], nullptr);
        g_ctx->Dispatch((g_cinLw + 7) / 8, (g_cinLh + 7) / 8, 1);
        g_ctx->CSSetUnorderedAccessViews(0, 1, &nu, nullptr); g_ctx->CSSetShaderResources(0, 3, ns);
        if (g_cinHave < 2) g_cinHave++;
        if (g_cinHave == 2 && mode == 2) {
            ID3D11ShaderResourceView* two[2] = {g_cinLumSrv[g_cinCur ^ 1], g_cinLumSrv[g_cinCur]};
            g_ctx->CSSetShader(g_csFlow, nullptr, 0); g_ctx->CSSetShaderResources(0, 2, two); g_ctx->CSSetUnorderedAccessViews(0, 1, &g_cinFlowUav, nullptr);
            g_ctx->Dispatch((g_cinFw + 7) / 8, (g_cinFh + 7) / 8, 1);
            g_ctx->CSSetUnorderedAccessViews(0, 1, &nu, nullptr); g_ctx->CSSetShaderResources(0, 3, ns);
            if (g_csMed && g_cinFlowMUav) {
                g_ctx->CSSetShader(g_csMed, nullptr, 0); g_ctx->CSSetShaderResources(0, 1, &g_cinFlowSrv); g_ctx->CSSetUnorderedAccessViews(0, 1, &g_cinFlowMUav, nullptr);
                g_ctx->Dispatch((g_cinFw + 7) / 8, (g_cinFh + 7) / 8, 1);
                g_ctx->CSSetUnorderedAccessViews(0, 1, &nu, nullptr); g_ctx->CSSetShaderResources(0, 3, ns);
            }
        }
        g_ctx->CSSetShader(nullptr, nullptr, 0);
    }
    if (g_cinHave < 2) return g_cinSrv[g_cinCur];
    float t = (float)((now - g_cinArrive) / g_cinPeriod); t = t < 0 ? 0 : t > 1 ? 1 : t;
    CinSetConst(t, (float)mode);
    D3D11_VIEWPORT vp{0, 0, (float)g_cinW, (float)g_cinH, 0, 1};
    g_ctx->RSSetViewports(1, &vp); g_ctx->RSSetState(g_noCull);
    g_ctx->OMSetRenderTargets(1, &g_cinRtv, nullptr); g_ctx->OMSetDepthStencilState(nullptr, 0); g_ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    const float full[16] = {-1, 1, 0, 1, 1, 1, 0, 1, -1, -1, 0, 1, 1, -1, 0, 1};
    g_ctx->UpdateSubresource(g_cb, 0, nullptr, full, 0, 0);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); g_ctx->IASetInputLayout(nullptr);
    g_ctx->VSSetShader(g_vs, nullptr, 0); g_ctx->VSSetConstantBuffers(0, 1, &g_cb);
    g_ctx->PSSetShader(g_psInterp, nullptr, 0); g_ctx->PSSetConstantBuffers(0, 1, &g_cinCb); g_ctx->PSSetSamplers(0, 1, &g_linear);
    ID3D11ShaderResourceView* three[3] = {g_cinSrv[g_cinCur ^ 1], g_cinSrv[g_cinCur], g_cinFlowMSrv ? g_cinFlowMSrv : g_cinFlowSrv};
    g_ctx->PSSetShaderResources(0, 3, three);
    g_ctx->Draw(4, 0);
    g_ctx->PSSetShaderResources(0, 3, ns);
    ID3D11RenderTargetView* none = nullptr; g_ctx->OMSetRenderTargets(1, &none, nullptr);
    c_cinShown++;
    { static double last = 0; if (now - last > 5000) { if (last) Log("CUTSCENE smoothing %s: game frames %llu, in-between pictures %llu in 5 s, game frame every %.1f ms", mode == 2 ? "Motion" : "Blend", (unsigned long long)c_cinFrames, (unsigned long long)c_cinShown, g_cinPeriod); last = now; c_cinFrames = c_cinShown = 0; } }
    if (g_cinDumpWant.load() && t > 0.3f && t < 0.7f) {
        std::string base; { std::lock_guard<std::mutex> lk(g_dumpMx); base = g_cinDumpPath; } g_cinDumpWant = false;
        CinDumpTex(g_cinTex[g_cinCur ^ 1], base + "_prev.bmp"); CinDumpTex(g_cinTex[g_cinCur], base + "_cur.bmp"); CinDumpTex(g_cinTex[2], base + "_mid.bmp");
        Log("CUTSCENE smoothing dump at t %.2f (period %.1f ms)", t, g_cinPeriod);
    }
    return g_cinSrv[2];
}
void TakeCinStats(uint64_t* frames, uint64_t* shown, double* period) { *frames = c_cinFrames; *shown = c_cinShown; *period = g_cinPeriod; c_cinFrames = c_cinShown = 0; }
