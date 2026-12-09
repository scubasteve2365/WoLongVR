// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// Draws the mod menu snapshot into a texture on the XR thread with Dear ImGui (ocornut/imgui, MIT). Structure from
// Steve's Trine 5 VR / Ori WotW VR menu (same author, MIT), restyled after Wo Long's own settings screens (no game art
// copied): a dark ink panel, cream serif text, the chosen row on a burnt orange bar with a thin gold rim, a dark red
// title band, tabs along the top, the explanation in a box at the bottom, key hints along the foot.
// Font: EB Garamond (SIL OFL 1.1), from fonts\ next to the mod.
#include "menudraw.h"
#include <windows.h>
#include <mutex>
#include <string>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "uiart.h"

namespace wxr {

static std::mutex g_menuMx;
static MenuSnapshot g_menu;
void SetMenu(const MenuSnapshot& m) { std::lock_guard<std::mutex> lk(g_menuMx); g_menu = m; }
bool MenuVisible() { std::lock_guard<std::mutex> lk(g_menuMx); return g_menu.visible; }

static const int kW = 1280, kH = 800;
static bool g_init = false, g_failed = false;
static ID3D11Texture2D* g_tex; static ID3D11RenderTargetView* g_rtv; static ID3D11ShaderResourceView* g_srv;
static ImFont *g_fTitle, *g_fText, *g_fSmall;

static std::string FontDir() {
    char p[MAX_PATH]; HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&FontDir, &self);
    GetModuleFileNameA(self, p, MAX_PATH); *(strrchr(p, '\\') + 1) = 0;
    return std::string(p) + "fonts\\";
}

static bool Init(ID3D11Device* dev, ID3D11DeviceContext* ctx, bool srgb, void (*log)(const char*, ...)) {
    D3D11_TEXTURE2D_DESC d{}; d.Width = kW; d.Height = kH; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(dev->CreateTexture2D(&d, nullptr, &g_tex))) return false;
    D3D11_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = DXGI_FORMAT_R8G8B8A8_UNORM; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    dev->CreateRenderTargetView(g_tex, &rv, &g_rtv);
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
    dev->CreateShaderResourceView(g_tex, &sv, &g_srv);
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.LogFilename = nullptr;
    io.DisplaySize = ImVec2((float)kW, (float)kH);
    std::string font = FontDir() + "EBGaramond.ttf";
    g_fTitle = io.Fonts->AddFontFromFileTTF(font.c_str(), 50.0f);
    g_fText = io.Fonts->AddFontFromFileTTF(font.c_str(), 40.0f);
    g_fSmall = io.Fonts->AddFontFromFileTTF(font.c_str(), 31.0f);
    if (!g_fTitle || !g_fText || !g_fSmall) { log("MENU font missing (%s), using the built-in font", font.c_str()); io.Fonts->Clear(); g_fTitle = g_fText = g_fSmall = io.Fonts->AddFontDefault(); }
    if (!ImGui_ImplDX11_Init(dev, ctx)) return false;
    log("MENU panel ready %dx%d", kW, kH);
    { std::string fd = FontDir(); std::wstring gd(fd.begin(), fd.end() - 6);  // the game folder (mod sits next to WoLong.exe)
      uiart::Load(dev, gd, log); }
    return g_tex && g_rtv && g_srv;
}

// Build 40: the game's own row art (uiart), drawn as a frame: fill, a scroll pattern at both ends, corners and edges.
static void Img(ImDrawList* dl, int k, ImVec2 a, ImVec2 b, ImU32 tint = IM_COL32_WHITE, ImVec2 uv0 = ImVec2(0, 0), ImVec2 uv1 = ImVec2(1, 1)) {
    if (auto* srv = uiart::Srv(k)) dl->AddImage((ImTextureID)(intptr_t)srv, a, b, uv0, uv1, tint);
}
static void ArtRow(ImDrawList* dl, ImVec2 a, ImVec2 b, bool on) {
    if (!on) { Img(dl, uiart::RowFade, a, b, IM_COL32(255, 255, 255, 150)); return; }
    Img(dl, uiart::RowOrange, a, b, IM_COL32(235, 190, 160, 255));
    float h = b.y - a.y, ow = h * 2.0f;
    Img(dl, uiart::RowOrnament, a, ImVec2(a.x + ow, b.y), IM_COL32(255, 205, 140, 70));
    Img(dl, uiart::RowOrnament, ImVec2(b.x - ow, a.y), b, IM_COL32(255, 205, 140, 70), ImVec2(1, 0), ImVec2(0, 1));
    const float eh = 24.0f, cw = 96.0f;  // pieces are 128x32 at 3/4 size
    float ty = a.y - 3, by = b.y - eh + 3;
    Img(dl, uiart::CornerTL, ImVec2(a.x - 4, ty), ImVec2(a.x - 4 + cw, ty + eh));
    Img(dl, uiart::CornerTR, ImVec2(b.x + 4 - cw, ty), ImVec2(b.x + 4, ty + eh));
    Img(dl, uiart::CornerBL, ImVec2(a.x - 4, by), ImVec2(a.x - 4 + cw, by + eh));
    Img(dl, uiart::CornerBR, ImVec2(b.x + 4 - cw, by), ImVec2(b.x + 4, by + eh));
    Img(dl, uiart::EdgeTop, ImVec2(a.x - 4 + cw, ty), ImVec2(b.x + 4 - cw, ty + eh));
    Img(dl, uiart::EdgeBottom, ImVec2(a.x - 4 + cw, by), ImVec2(b.x + 4 - cw, by + eh));
}

static ImU32 Col(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }
static void Text(ImDrawList* dl, ImFont* f, float x, float y, ImU32 c, const char* s) { dl->AddText(f, f->LegacySize, ImVec2(x, y), c, s); }

ID3D11ShaderResourceView* DrawMenu(ID3D11Device* dev, ID3D11DeviceContext* ctx, bool srgb, void (*log)(const char*, ...), MenuSnapshot* outPlacement) {
    MenuSnapshot m;
    { std::lock_guard<std::mutex> lk(g_menuMx); m = g_menu; }
    *outPlacement = m;
    if (!m.visible || g_failed) return nullptr;
    if (!g_init) { g_init = true; if (!Init(dev, ctx, srgb, log)) { g_failed = true; log("MENU panel could not be made"); return nullptr; } }
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImU32 cream = Col(0.93f, 0.90f, 0.82f, 1.0f), dim = Col(0.70f, 0.66f, 0.58f, 1.0f), gold = Col(0.85f, 0.66f, 0.35f, 1.0f);
    const ImU32 ink = Col(0.055f, 0.050f, 0.045f, 0.96f), panel = Col(0.10f, 0.09f, 0.08f, 0.92f), rowBg = Col(0.0f, 0.0f, 0.0f, 0.55f);
    const ImU32 orange = Col(0.62f, 0.30f, 0.10f, 1.0f), orangeDark = Col(0.36f, 0.16f, 0.06f, 1.0f);
    // Panel: dark ink, a thin gold rim, a dark red title band.
    dl->AddRectFilled(ImVec2(0, 0), ImVec2((float)kW, (float)kH), ink, 6.0f);
    dl->AddRect(ImVec2(3, 3), ImVec2((float)kW - 3, (float)kH - 3), Col(0.55f, 0.42f, 0.24f, 0.9f), 6.0f, 0, 3.0f);
    if (uiart::Ready()) {
        // Build 58 (Steve: the title bar's colour looked off): the game's own header band is a warm red-brown, brighter at
        // the left (about 63, 23, 7 there, 39, 4, 1 at the right end, sampled from its Graphics Settings screen on RigB).
        // That gradient first, the game's brush band over it, faint, for its grain.
        dl->AddRectFilledMultiColor(ImVec2(6, 6), ImVec2(760, 90), Col(0.27f, 0.10f, 0.035f, 1.0f), Col(0.15f, 0.02f, 0.005f, 1.0f),
                                    Col(0.15f, 0.02f, 0.005f, 1.0f), Col(0.27f, 0.10f, 0.035f, 1.0f));
        Img(dl, uiart::TitleBand, ImVec2(6, 6), ImVec2(760, 90), IM_COL32(255, 190, 150, 90));
    }
    else dl->AddRectFilledMultiColor(ImVec2(6, 6), ImVec2(700, 86), Col(0.42f, 0.08f, 0.06f, 0.95f), Col(0.42f, 0.08f, 0.06f, 0.0f), Col(0.42f, 0.08f, 0.06f, 0.0f), Col(0.42f, 0.08f, 0.06f, 0.95f));
    Text(dl, g_fTitle, 40, 18, cream, "Wo Long VR");
    ImVec2 vs = g_fSmall->CalcTextSizeA(g_fSmall->LegacySize, FLT_MAX, 0, m.version);
    Text(dl, g_fSmall, kW - 36 - vs.x, 30, dim, m.version);
    // Tabs: plain names, the chosen one in cream with a gold underline.
    float tx = 40;
    for (int i = 0; i < m.tabCount; i++) {
        bool on = i == m.tab;
        ImVec2 s = g_fText->CalcTextSizeA(g_fText->LegacySize, FLT_MAX, 0, m.tabs[i]);
        Text(dl, g_fText, tx, 100, on ? cream : dim, m.tabs[i]);
        if (on) dl->AddRectFilled(ImVec2(tx, 148), ImVec2(tx + s.x, 151), gold);
        tx += s.x + 56;
    }
    dl->AddRectFilled(ImVec2(30, 160), ImVec2((float)kW - 30, 162), Col(0.55f, 0.42f, 0.24f, 0.6f));
    // Rows: label left, value right with arrows; the chosen row on a burnt orange bar with a gold rim.
    // Build 38: the rows scroll so the chosen one is never under the explanation box (it hid the DLSS row).
    float x0 = 50, x1 = (float)kW - 50, ry = 178;
    const float ey = (float)kH - 200;
    int fit = (int)((ey - 8 - ry) / 58.0f); if (fit < 1) fit = 1;
    int first = 0;
    if (m.rowCount > fit) { first = m.row - fit / 2; if (first < 0) first = 0; if (first > m.rowCount - fit) first = m.rowCount - fit; }
    int last = m.rowCount < first + fit ? m.rowCount : first + fit;
    if (first > 0) dl->AddTriangleFilled(ImVec2(kW * 0.5f - 14, 172), ImVec2(kW * 0.5f + 14, 172), ImVec2(kW * 0.5f, 163), gold);
    if (last < m.rowCount) dl->AddTriangleFilled(ImVec2(kW * 0.5f - 14, ey - 8), ImVec2(kW * 0.5f + 14, ey - 8), ImVec2(kW * 0.5f, ey + 1), gold);
    for (int i = first; i < last; i++) {
        bool on = i == m.row;
        ImVec2 a(x0 - 12, ry - 4), b(x1 + 12, ry + 50);
        if (uiart::Ready()) ArtRow(dl, a, b, on);
        else if (on) {
            dl->AddRectFilledMultiColor(a, b, orange, orangeDark, orangeDark, orange);
            dl->AddRect(a, b, gold, 2.0f, 0, 2.0f);
        } else dl->AddRectFilled(a, b, rowBg);
        Text(dl, g_fText, x0, ry, m.rows[i].greyed ? dim : cream, m.rows[i].label);
        if (m.rows[i].value[0]) {
            ImFont* vf = g_fText;
            ImVec2 s = vf->CalcTextSizeA(vf->LegacySize, FLT_MAX, 0, m.rows[i].value);
            if (s.x > 380) { vf = g_fSmall; s = vf->CalcTextSizeA(vf->LegacySize, FLT_MAX, 0, m.rows[i].value); }  // long values: smaller
            bool wide = s.x > 380;  // still too long: right-aligned before ">", no "<"
            float vx = wide ? x1 - 80 - s.x : x1 - 260 - s.x * 0.5f;
            Text(dl, vf, vx, ry + (vf == g_fText ? 0 : 6), m.rows[i].greyed ? dim : cream, m.rows[i].value);
            if (!m.rows[i].button) {
                if (!wide) Text(dl, g_fText, x1 - 470, ry, on ? cream : dim, "<");
                Text(dl, g_fText, x1 - 60, ry, on ? cream : dim, ">");
            }
        }
        ry += 58;  // build 96: 58 (was 60) so 7 rows fit without scrolling (General, Performance)
    }
    // Explanation box at the bottom.
    dl->AddRectFilled(ImVec2(30, ey), ImVec2((float)kW - 30, (float)kH - 70), panel, 4.0f);
    dl->AddText(g_fSmall, g_fSmall->LegacySize, ImVec2(50, ey + 12), cream, m.explain, nullptr, (float)(kW - 100));
    ImVec2 fs = g_fSmall->CalcTextSizeA(g_fSmall->LegacySize, FLT_MAX, 0, m.footer);
    Text(dl, g_fSmall, (kW - fs.x) * 0.5f, kH - 56, dim, m.footer);
    ImGui::Render();
    float clear[4] = {0, 0, 0, 0};
    ctx->ClearRenderTargetView(g_rtv, clear);
    ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
    D3D11_VIEWPORT vp{0, 0, (float)kW, (float)kH, 0, 1}; ctx->RSSetViewports(1, &vp);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    ID3D11RenderTargetView* none = nullptr; ctx->OMSetRenderTargets(1, &none, nullptr);
    return g_srv;
}
ID3D11Texture2D* MenuTexture() { return g_tex; }
int MenuWidth() { return kW; }
int MenuHeight() { return kH; }

}  // namespace wxr
