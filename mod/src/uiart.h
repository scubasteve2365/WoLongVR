// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// The game's own menu art, read at runtime from the player's install (see uiart.cpp).
#pragma once
#include <string>
struct ID3D11Device;
struct ID3D11ShaderResourceView;

namespace uiart {
enum { RowDark, RowFade, RowOrange, RowOrnament, EdgeBottom, EdgeTop, CornerBL, CornerTL, CornerBR, CornerTR, TitleBand, kCount };
bool Load(ID3D11Device* dev, const std::wstring& gameDir, void (*log)(const char*, ...));
bool Ready();
ID3D11ShaderResourceView* Srv(int k);
int Width(int k);
int Height(int k);
}
