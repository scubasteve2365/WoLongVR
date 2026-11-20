// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
#pragma once
#include <string>
#include <windows.h>
bool ProxyLoad(const std::wstring& gameDir);
const wchar_t* ProxyRealPath();
// main.cpp: sees every pad read the game makes (menu blocking comes later).
void ProxyFilterState(DWORD user, void* state, DWORD result);
