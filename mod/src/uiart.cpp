// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// The game's own menu art for the mod menu (Steve 2026-11-29: the mod may read the game's UI art from his install).
// Read only, at runtime, from motor_package\ScreenLayout.rdb(.bin) next to WoLong.exe; nothing is copied or shipped.
// KTGL archive: the .rdb lists entries ("IDRK0000" records) with "<offset>@<size>" in the .bin; a .bin entry is an IDRK
// header, then chunks of [u16 size][8 bytes][zlib stream]. Textures are G1T ("GT1G", v0600): a table of offsets, each
// texture a small header (mips<<4, format, log2 height<<4 | log2 width, ...) then BC data (0x5b = BC3).
// zlib: stb_image's decoder (Sean Barrett, public domain).
#include "uiart.h"
#include <windows.h>
#include <d3d11.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"

namespace uiart {

static ID3D11ShaderResourceView* g_srv[kCount] = {};
static int g_w[kCount] = {}, g_h[kCount] = {};
static bool g_tried = false, g_ok = false;

static bool ReadAt(HANDLE f, uint64_t off, void* dst, DWORD n) {
    LARGE_INTEGER li; li.QuadPart = (LONGLONG)off;
    DWORD got = 0;
    return SetFilePointerEx(f, li, nullptr, FILE_BEGIN) && ReadFile(f, dst, n, &got, nullptr) && got == n;
}
static std::vector<uint8_t> ReadAll(const std::wstring& p) {
    std::vector<uint8_t> v;
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return v;
    LARGE_INTEGER sz; GetFileSizeEx(f, &sz);
    if (sz.QuadPart > 0 && sz.QuadPart < (64ll << 20)) { v.resize((size_t)sz.QuadPart); if (!ReadAt(f, 0, v.data(), (DWORD)v.size())) v.clear(); }
    CloseHandle(f);
    return v;
}
// One entry of the .bin, unpacked.
static bool Unpack(HANDLE bin, uint64_t off, uint32_t size, std::vector<uint8_t>& out) {
    if (size < 0x40 || size > (32u << 20)) return false;
    std::vector<uint8_t> d(size);
    if (!ReadAt(bin, off, d.data(), size) || memcmp(d.data(), "IDRK0000", 8)) return false;
    uint64_t esz, csz, dsz; memcpy(&esz, &d[8], 8); memcpy(&csz, &d[16], 8); memcpy(&dsz, &d[24], 8);
    if (esz > size || csz > esz || dsz > (64u << 20)) return false;
    const uint8_t* b = d.data() + (esz - csz);
    out.clear(); out.reserve((size_t)dsz);
    if (csz == dsz) { out.assign(b, b + csz); return true; }
    size_t i = 0;
    while (i + 10 <= csz && out.size() < dsz) {
        uint16_t n; memcpy(&n, b + i, 2);
        if (i + 10 + n > csz) return false;
        const uint8_t* c = b + i + 10;
        if (c[0] == 0x78) {
            int len = 0;
            char* p = stbi_zlib_decode_malloc((const char*)c, n, &len);
            if (!p) return false;
            out.insert(out.end(), (uint8_t*)p, (uint8_t*)p + len); STBI_FREE(p);
        } else out.insert(out.end(), c, c + n);
        i += 10 + (size_t)n;
    }
    return out.size() == dsz;
}

// The textures the menu uses: file id in ScreenLayout and the index inside its G1T.
struct Want { uint32_t file; int index; };
static const Want kWant[kCount] = {
    {0x026292da, 2},  // RowDark: an unselected row, dark ember
    {0x026292da, 3},  // RowFade: a soft fade
    {0x026292da, 4},  // RowOrange: the chosen row's orange
    {0x026292da, 5},  // RowOrnament: the scroll pattern at the chosen row's left end
    {0x026292da, 6},  // EdgeBottom
    {0x026292da, 7},  // EdgeTop
    {0x026292da, 8},  // CornerBL
    {0x026292da, 9},  // CornerTL
    {0x026292da, 10}, // CornerBR
    {0x026292da, 11}, // CornerTR
    {0x7fc0b3a6, 3},  // TitleBand: the dark red band behind a screen's title ("Graphics Settings")
};

static void MakeTextures(ID3D11Device* dev, const std::vector<uint8_t>& g, uint32_t file, void (*log)(const char*, ...)) {
    if (g.size() < 0x20 || memcmp(g.data(), "GT1G", 4)) return;
    uint32_t tbl, n; memcpy(&tbl, &g[0x0c], 4); memcpy(&n, &g[0x10], 4);
    for (int k = 0; k < kCount; k++) {
        if (kWant[k].file != file || kWant[k].index >= (int)n || g_srv[k]) continue;
        uint32_t o; memcpy(&o, &g[tbl + 4 * kWant[k].index], 4); o += tbl;
        if (o + 16 > g.size()) continue;
        uint8_t fmt = g[o + 1], dims = g[o + 2];
        int w = 1 << (dims & 15), h = 1 << (dims >> 4);
        uint32_t ext; memcpy(&ext, &g[o + 8], 4);
        uint32_t hs = 8 + (ext == 0x0c ? ext : 0);
        if (fmt != 0x5b) { log("UIART file %08x texture %d format %02x not BC3: skipped", file, kWant[k].index, fmt); continue; }
        size_t bytes = (size_t)((w + 3) / 4) * ((h + 3) / 4) * 16;
        if (o + hs + bytes > g.size()) continue;
        D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_BC3_UNORM;
        d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA s{}; s.pSysMem = &g[o + hs]; s.SysMemPitch = (UINT)(((w + 3) / 4) * 16);
        ID3D11Texture2D* t = nullptr;
        if (SUCCEEDED(dev->CreateTexture2D(&d, &s, &t)) && t) {
            dev->CreateShaderResourceView(t, nullptr, &g_srv[k]); t->Release();
            g_w[k] = w; g_h[k] = h;
        }
    }
}

bool Load(ID3D11Device* dev, const std::wstring& gameDir, void (*log)(const char*, ...)) {
    if (g_tried) return g_ok;
    g_tried = true;
    std::wstring rdbPath = gameDir + L"motor_package\\ScreenLayout.rdb";
    std::vector<uint8_t> rdb = ReadAll(rdbPath);
    if (rdb.empty()) { log("UIART ScreenLayout.rdb not found: the menu keeps its own drawing"); return false; }
    HANDLE bin = CreateFileW((rdbPath + L".bin").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (bin == INVALID_HANDLE_VALUE) { log("UIART ScreenLayout.rdb.bin not found"); return false; }
    int found = 0;
    for (size_t p = 0; p + 0x40 < rdb.size(); p++) {
        if (rdb[p] != 'I' || memcmp(&rdb[p], "IDRK0000", 8)) continue;
        uint64_t esz; memcpy(&esz, &rdb[p + 8], 8);
        uint32_t file, type; memcpy(&file, &rdb[p + 0x24], 4); memcpy(&type, &rdb[p + 0x28], 4);
        bool wanted = false;
        for (auto& w : kWant) if (w.file == file) wanted = true;
        if (!wanted || type != 0xafbec60c || esz > 0x1000 || p + esz > rdb.size()) continue;
        // "<hex offset>@<hex size>" inside the record
        std::string rec((const char*)&rdb[p], (size_t)esz);
        size_t at = rec.find('@');
        if (at == std::string::npos) continue;
        size_t a = at; while (a > 0 && isxdigit((unsigned char)rec[a - 1])) a--;
        uint64_t off = strtoull(rec.substr(a, at - a).c_str(), nullptr, 16);
        uint32_t size = (uint32_t)strtoul(rec.c_str() + at + 1, nullptr, 16);
        std::vector<uint8_t> g;
        if (Unpack(bin, off, size, g)) { MakeTextures(dev, g, file, log); found++; }
        p += (size_t)esz - 1;
    }
    CloseHandle(bin);
    int have = 0; for (auto* s : g_srv) if (s) have++;
    g_ok = have == kCount;
    log("UIART %d of %d menu textures from the game's ScreenLayout (%d files read)%s", have, kCount, found, g_ok ? "" : ": the menu keeps its own drawing");
    return g_ok;
}
bool Ready() { return g_ok; }
ID3D11ShaderResourceView* Srv(int k) { return k >= 0 && k < kCount ? g_srv[k] : nullptr; }
int Width(int k) { return g_w[k]; }
int Height(int k) { return g_h[k]; }

}  // namespace uiart
