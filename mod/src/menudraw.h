// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
#pragma once
#include <d3d11.h>
namespace wxr {
struct MenuRow { char label[48]; char value[72]; bool button; bool greyed; };
struct MenuSnapshot {
    bool visible = false;
    int tabCount = 0, tab = 0;
    char tabs[6][24] = {};
    int rowCount = 0, row = 0;
    MenuRow rows[9] = {};
    char explain[1024] = "";  // build 68: was 480; build 67's longer Rebuilt motion text overflowed strcpy_s and crashed the game (Steve)
    char footer[140] = "";
    char version[48] = "";
    float size = 1.0f, across = 0.0f, height = -0.15f, distance = 1.4f;  // placement: scale, metres right, metres up from eye height, metres away
};
void SetMenu(const MenuSnapshot& m);
bool MenuVisible();
ID3D11ShaderResourceView* DrawMenu(ID3D11Device* dev, ID3D11DeviceContext* ctx, bool srgb, void (*log)(const char*, ...), MenuSnapshot* outPlacement);
ID3D11Texture2D* MenuTexture();
int MenuWidth();
int MenuHeight();
}  // namespace wxr
