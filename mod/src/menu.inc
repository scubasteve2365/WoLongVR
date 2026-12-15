// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// Mod menu, Phase 1 rows only. Structure from Steve's Trine 5 VR / Ori WotW VR menu (same author, MIT). Runs once per
// game tick; the XR thread draws the snapshot (menudraw.cpp). Opens with both sticks held 0.5 s on an Xbox pad, or the
// menu key (Insert by default, MenuKey in the ini). While it is open the game gets no pad or keyboard input, and after
// closing nothing reaches the game until every key and button is released.
static void DevSetRbClose(int on);  // ghost 74g6 (main.cpp)

// ---------------------------------------------------------------- settings (WoLongVR.ini [Settings], saved on change)
static int DevRbFilter(); static void DevSetRbFilter(int v); static int DevRbEdgeCol(); static void DevSetRbEdgeCol(int v);  // build 88: Rebuilt sharpness (main.cpp)
struct Settings {
    float resolution = 1.0f;          // eye size = OpenXR's recommended size times this (next launch)
    int hudMode = 0;                  // 0 Fixed in the room, 1 Follows head
    float hudSize = 2.0f, hudAcross = 0.0f, hudHeight = -0.05f, hudDistance = 1.6f;
    float menuSize = 1.0f, menuAcross = 0.0f, menuHeight = -0.15f, menuDistance = 1.4f;
    int menuKey = VK_INSERT;
    int picture = 0;                  // 0 Auto, 1 Steady, 2 Panel (Phase 2, live)
    float worldScale = 1.0f;          // world size: 1 as the game, 2 = the world twice as big around you (live)
    int decoupled = 1;                // decoupled pitch, Steve 2026-11-26: default On (live)
    int hudAim = 1;                   // Fixed HUD tilts with the camera's aim when Decoupled pitch is on (reticle on the aim line)
    int navVolume = 20;               // navigation sound, 0 = Off (Phase 2)
    int shadowDist = 0;
    int rbEdgeMargin = 1;             // Rebuilt Stereo edge margin: 0 Off, 1 Small 2 %, 2 Medium 4 % (next launch)               // 0 game's setting, 1 Low, 2 Normal, 3 High (graphics_option.json, next launch)
    int cinSmooth = 2;                // build 83: cutscene smoothing 0 Off, 1 Blend, 2 Motion (live, saved CutsceneSmoothing)
    int cutScreen = 0;                // build 76: in-engine cutscenes, 0 Screen (in a black void), 1 3D (live)
    int rbClose = 1;                  // ghost 74g6: Rebuilt hair fill, 1 On (closed depth radius 2, min 8), 0 Off (live, saved RbClose)
    int sideView = 0;                 // build 98: 0 Off (default), 1 Wide 90, 2 Wider 120, 3 Widest 140 degrees: the game's own camera angle (test, live, saved SideView)
    int edgeCam = 0;                  // build 97: 0 Off (default), 1 On: the game's own camera keeps the headset's width (test, live, saved EdgeCam)
    int vignette = 0;                 // build 96: 0 Off (default, Steve 2026-12-09), 1 Game's: the game's dark corners (limb darkening) (live, saved Vignette)
    int drawDist = 2;                 // build 95: 0 Game's, 1 1.5x, 2 2x (default), 3 3x, 4 Max 8x on top of Model LOD High (live, saved DrawDistance)
    int restFilter = 0;               // build 74: rest screen filter, 0 Fast (left out), 1 Game's (live)
    int dlss = 2;                     // 0 the game's own, 1 Quality, 2 Balanced, 3 Performance, 4 Ultra Performance (next launch)
};
static const char* kDlssNames[6] = {"Game's setting", "Quality", "Balanced", "Performance", "Ultra Performance", "Off (test)"};
static Settings g_set;
static std::wstring IniPath() { return g_dir + L"\\WoLongVR.ini"; }
static float IniF(const wchar_t* k, float def) {
    wchar_t b[64];
    GetPrivateProfileStringW(L"Settings", k, L"", b, 64, IniPath().c_str());
    return b[0] ? (float)_wtof(b) : def;
}
static void SaveF(const wchar_t* k, float v) { wchar_t b[64]; swprintf_s(b, L"%.3f", v); WritePrivateProfileStringW(L"Settings", k, b, IniPath().c_str()); }
static void LoadSettings() {
    g_set.resolution = IniF(L"Resolution", 1.0f);
    g_set.hudMode = (int)IniF(L"HudMode", 0);
    g_set.hudSize = IniF(L"HudSize", 2.0f); g_set.hudAcross = IniF(L"HudAcross", 0.0f);
    g_set.hudHeight = IniF(L"HudHeight", -0.05f); g_set.hudDistance = IniF(L"HudDistance", 1.6f);
    g_set.menuSize = IniF(L"MenuSize", 1.0f); g_set.menuAcross = IniF(L"MenuAcross", 0.0f);
    g_set.menuHeight = IniF(L"MenuHeight", -0.15f); g_set.menuDistance = IniF(L"MenuDistance", 1.4f);
    g_set.menuKey = (int)IniF(L"MenuKey", (float)VK_INSERT);
    g_set.picture = (int)IniF(L"Picture", (float)GetPrivateProfileIntW(L"Probe", L"Picture", 0, IniPath().c_str())); if (g_set.picture < 0 || g_set.picture > 2) g_set.picture = 0;
    g_set.worldScale = IniF(L"WorldScale", 1.0f); if (g_set.worldScale < 0.25f || g_set.worldScale > 5.f) g_set.worldScale = 1.f;
    g_set.decoupled = (int)IniF(L"DecoupledPitch", 1.0f);
    g_set.hudAim = (int)IniF(L"HudAim", 1.0f);
    g_set.navVolume = (int)IniF(L"NavVolume", 20.0f); if (g_set.navVolume < 0 || g_set.navVolume > 100) g_set.navVolume = 20;
    g_set.shadowDist = (int)IniF(L"ShadowDistance", 0.0f); if (g_set.shadowDist < 0 || g_set.shadowDist > 3) g_set.shadowDist = 0;
    g_set.restFilter = (int)IniF(L"RestFilter", 0.0f) ? 1 : 0;
    g_set.edgeCam = (int)IniF(L"EdgeCam", 0.0f) ? 1 : 0;
    g_set.sideView = (int)IniF(L"SideView", 0.0f); if (g_set.sideView < 0 || g_set.sideView > 3) g_set.sideView = 0;
    g_eyeFinal = (int)IniF(L"GameBrightness", 1.0f) ? 1 : 0; Log("SETTINGS game brightness %s (GameBrightness)", g_eyeFinal.load() ? "on" : "off");
    g_set.vignette = (int)IniF(L"Vignette", 0.0f); if (g_set.vignette < 0 || g_set.vignette > 1) g_set.vignette = 0;
    g_set.drawDist = (int)IniF(L"DrawDistance", 2.0f); if (g_set.drawDist < 0 || g_set.drawDist > 4) g_set.drawDist = 2;
    g_set.cutScreen = (int)IniF(L"CutsceneView", 0.0f) ? 1 : 0;
    { int f = (int)IniF(L"RbFilter", 3.0f); if (f != 0 && f != 1 && f != 3) f = 3;
      if (IniF(L"RbFilterV89", 0.0f) == 0.0f) {  // build 90: Soft (0) was the default until build 88; move it to Sharp once
        if (f == 0) { f = 3; WritePrivateProfileStringW(L"Settings", L"RbFilter", L"3", IniPath().c_str()); Log("SETTINGS Rebuilt sharpness: the old default Soft moved to Sharp (once)"); }
        WritePrivateProfileStringW(L"Settings", L"RbFilterV89", L"1", IniPath().c_str()); }
 DevSetRbFilter(f); Log("SETTINGS Rebuilt sharpness %s (RbFilter %d)", f == 3 ? "Sharp" : f == 1 ? "Sharper" : "Soft", f); }  // build 88; build 89 default Sharp (Steve)
    // build 90: edge colour (lab rbedgecol) failed its lab test (RE_NOTES 2026-12-06 build 90): no menu row, no ini key, always off
    g_set.cinSmooth = (int)IniF(L"CutsceneSmoothing", 2.0f); if (g_set.cinSmooth < 0 || g_set.cinSmooth > 2) g_set.cinSmooth = 2; wxr::SetCinSmooth(g_set.cinSmooth);
    g_set.rbClose = 1; DevSetRbClose(1);  // build 83: hair fill always on (Steve: no row)
    g_set.dlss = (int)IniF(L"Dlss", 2.0f); if (g_set.dlss < 0 || g_set.dlss > 5) g_set.dlss = 2;
    Log("SETTINGS resolution %.2f hud %s size %.2f across %.2f height %.2f distance %.2f menu size %.2f across %.2f height %.2f distance %.2f menu key %d",
        g_set.resolution, g_set.hudMode ? "Follows head" : "Fixed", g_set.hudSize, g_set.hudAcross, g_set.hudHeight, g_set.hudDistance,
        g_set.menuSize, g_set.menuAcross, g_set.menuHeight, g_set.menuDistance, g_set.menuKey);
}
static void SaveSettings() {
    SaveF(L"Resolution", g_set.resolution); SaveF(L"HudMode", (float)g_set.hudMode); SaveF(L"Dlss", (float)g_set.dlss); SaveF(L"ShadowDistance", (float)g_set.shadowDist); SaveF(L"NavVolume", (float)g_set.navVolume); SaveF(L"HudAim", (float)g_set.hudAim); SaveF(L"RestFilter", (float)g_set.restFilter); SaveF(L"DrawDistance", (float)g_set.drawDist); SaveF(L"Vignette", (float)g_set.vignette); SaveF(L"EdgeCam", (float)g_set.edgeCam); SaveF(L"SideView", (float)g_set.sideView); SaveF(L"CutsceneView", (float)g_set.cutScreen); SaveF(L"CutsceneSmoothing", (float)g_set.cinSmooth); SaveF(L"RbClose", (float)g_set.rbClose);
    SaveF(L"Picture", (float)g_set.picture); SaveF(L"WorldScale", g_set.worldScale); SaveF(L"DecoupledPitch", (float)g_set.decoupled);
    SaveF(L"HudSize", g_set.hudSize); SaveF(L"HudAcross", g_set.hudAcross); SaveF(L"HudHeight", g_set.hudHeight); SaveF(L"HudDistance", g_set.hudDistance);
    SaveF(L"MenuSize", g_set.menuSize); SaveF(L"MenuAcross", g_set.menuAcross); SaveF(L"MenuHeight", g_set.menuHeight); SaveF(L"MenuDistance", g_set.menuDistance);
}
static int g_eyeNowW = 0, g_eyeNowH = 0;  // eye image size running now
static bool DevRebuilt();
static void NextEyeSize(int* w, int* h) {
    float sc = g_set.resolution * (1.f + (DevRebuilt() ? g_set.rbEdgeMargin * 0.02f : 0.f));
    *w = ((int)(wxr::RecommendedWidth() * sc * SymGrow()) + 1) & ~1;  // build 94
    *h = ((int)(wxr::RecommendedHeight() * sc) + 1) & ~1;  // square default; Eye169=1 in the ini makes it 16:9
}

// Navigation sound (Phase 2): short soft tones made here (no game audio), a low wooden tap and a higher bell for
// change, styled for a Three Kingdoms setting. PlaySound from memory, asynchronous; volume 0 = Off.
static void NavSound(int kind /*0 move, 1 change, 2 tab, 3 open, 4 close*/) {
    int vol = g_set.navVolume;
    if (vol <= 0) return;
    static std::vector<uint8_t> wav[5]; static int madeVol[5] = {-1, -1, -1, -1, -1};
    if (madeVol[kind] != vol) {
        const int rate = 44100; const float freqs[5][2] = {{660, 990}, {880, 1320}, {520, 780}, {440, 880}, {660, 330}};
        const float lens[5] = {0.045f, 0.06f, 0.07f, 0.11f, 0.11f};
        int n = (int)(rate * lens[kind]);
        std::vector<uint8_t>& w = wav[kind]; w.assign(44 + n * 2, 0);
        auto u32 = [&](int at, uint32_t v) { memcpy(&w[at], &v, 4); }; auto u16 = [&](int at, uint16_t v) { memcpy(&w[at], &v, 2); };
        memcpy(&w[0], "RIFF", 4); u32(4, 36 + n * 2); memcpy(&w[8], "WAVEfmt ", 8); u32(16, 16); u16(20, 1); u16(22, 1);
        u32(24, rate); u32(28, rate * 2); u16(32, 2); u16(34, 16); memcpy(&w[36], "data", 4); u32(40, n * 2);
        float amp = 0.18f * vol / 100.f;
        for (int i = 0; i < n; i++) {
            float t = i / (float)rate, k = i / (float)n;
            float f = freqs[kind][0] + (freqs[kind][1] - freqs[kind][0]) * k;
            float env = (1.f - k) * (1.f - k) * (i < 80 ? i / 80.f : 1.f);
            float v = std::sin(6.2831853f * f * t) * 0.8f + std::sin(6.2831853f * f * 2.01f * t) * 0.2f;
            int16_t sm = (int16_t)(v * env * amp * 32767);
            memcpy(&w[44 + i * 2], &sm, 2);
        }
        madeVol[kind] = vol;
    }
    PlaySoundW((LPCWSTR)wav[kind].data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

static bool DevShadowLock(); static void DevSetShadowLock(bool on);
static bool DevCullFov(); static void DevSetCullFov(bool on);
static bool DevShadowFlat(); static void DevSetShadowFlat(bool on);
static bool DevCastAll(); static void DevSetCastAll(bool on);
static bool DevCacheFix(); static void DevSetCacheFix(bool on);
static bool DevRebuilt(); static void DevSetRebuilt(bool on);

static int DevRbMotion(); static void DevSetRbMotion(int v); static int DevRbEdge(); static void DevSetRbEdge(int v); static void DevSetRbClose(int on);
static bool DevShadowNear(); static void DevSetShadowNear(bool on);

namespace menu {

enum Kind { Button, Value };
struct Row { const char* label; Kind kind; const char* explain; };
struct Tab { const char* name; std::vector<Row> rows; };
static std::vector<Tab> g_tabs;
static std::atomic<bool> g_open{false}, g_block{false};
static int g_tab = 0, g_row = 0;
static double g_bothSticksSince = -1;
static bool g_comboUsed = false;
static volatile uint16_t g_padButtons = 0;
static volatile int16_t g_padLY = 0, g_padLX = 0;
static volatile double g_padSeen = -1;
static bool g_ghostTaken = false;  // ghost 74g7: Ghost capture fired since it was last armed
enum { PadUp = 0x0001, PadDown = 0x0002, PadLeft = 0x0004, PadRight = 0x0008, PadL3 = 0x0040, PadR3 = 0x0080,
       PadLB = 0x0100, PadRB = 0x0200, PadA = 0x1000, PadB = 0x2000 };

static void Build() {
    g_tabs = {
        {"General", {
            {"Snapshot", Button, "Takes a picture of both eyes, side by side, 3 seconds after you press it (time to close this menu and look at the spot). Saved in the game folder, vrlab_snaps, for Claude to fetch."},
            {"Recenter", Button, "Places the view, the HUD and this menu in front of you again, at your current height and facing. The headset's own recenter does the same."},
            {"World scale", Value, "How big the world feels around you. 100% is the game's own size; higher makes the world smaller (a miniature, you bigger), lower makes it bigger around you. Takes effect at once."},
            {"Decoupled pitch", Value, "On: tilting the game camera up or down does not tilt your view, the world stays level and you look up and down with your head. Off: the camera's tilt moves your view as in the flat game."},
            {"Draw distance", Value, "How far away people and objects keep their full detail and stay shown, on top of the game's Model LOD setting (set that to High in Graphics Settings). The headset's wide view shows the edges where things pop in and out; a longer distance moves that further away. Game's is the flat game's distance; Max keeps nearly everything in full detail. 2x costs about 0.1 ms. Takes effect at once. Saved."},
            {"Vignette", Value, "The game darkens the corners of the picture (a camera lens look), most visible in dark places. In the headset it shows as a dark ring around your view. Off removes it; Game's keeps it. Costs nothing. Takes effect at once. Saved."},
            {"Close menu", Button, "Closes the mod menu. The menu key or both sticks held also close it."}}},
        {"Performance", {
            {"Stereo", Value, "Native: both eyes are drawn by the game every frame (best picture, about twice the work of the flat game). Rebuilt Stereo: the game draws one eye per frame, taking turns, and the other eye is rebuilt from the drawn one's depth (close to twice the frame rate; edges and shiny or moving things can be slightly off). Takes effect at once. Saved."},
            {"Resolution", Value, nullptr},
            {"DLSS", Value, "DLSS quality for VR. The value shows the mode running now. This row is applied at every launch; the game's own Graphics Settings (Resolution Scaling, Mode) change it at once while you play. Pick Game's setting to keep whatever you choose in the game. Quality is sharper but slower; Performance and Ultra Performance are faster. Off (test) turns DLSS off (slower): only to compare."},
            {"Picture", Value, "How flat panels (HUD, menus, cards) reach the headset. Auto picks for your headset software: Steady for Virtual Desktop, Panel for SteamVR. Steady draws them into the 3D picture; Panel sends them as a separate sharp layer. Takes effect at once."},
            {"Rest screen filter", Value, "The black and white filter the game puts over the world when you rest at a flag or shrine (level up, spells). At headset resolution it costs about as much as the whole rest of the picture, so the frame rate drops there. Fast leaves it out: the rest screen shows the world in colour at full speed. Game's keeps the filter (slow). Takes effect at once. Saved."},
            {"Load VR baseline settings", Button, "Sets the game's own graphics settings back to what the mod sets on first install: Custom, Window mode, VSync off, frame rate priority, and ambient occlusion, reflections, motion blur, chromatic aberration, film grain, depth of field, lens flare and volumetric clouds off. DLSS follows the row above. Your other settings stay. Applies the next time you start the game. Press again to cancel."},
            {"Load best VR performance", Button, "The VR baseline plus the fastest settings that keep both eyes clean: shadow quality, shadow distance, model detail and volumetric fog Low, subsurface scattering off, render scale 100%, DLSS on. Textures stay as they are (they cost memory, not speed). Applies the next time you start the game. Press again to cancel."}}},
        {"HUD", {
            {"HUD", Value, "Fixed: the game's HUD stays in place in the room, ahead of where you recentered. Follows head: it stays in front of your eyes wherever you look."},
            {"HUD size", Value, "Size of the HUD panel."},
            {"HUD left / right", Value, "Moves the HUD panel left or right, in metres."},
            {"HUD up / down", Value, "Moves the HUD panel up or down from eye height, in metres."},
            {"HUD distance", Value, "How far the HUD panel stands in front of you, in metres."}}},
        {"Experimental", {
            {"Side view fix (test)", Value, "Test for people and some lights vanishing at the sides of your view. The game skips drawing characters that are outside its own flat camera view, about 45 degrees to each side, even when the headset can see them. This widens the game's own camera so they stay drawn: Wide, Wider, Widest. Off is the mod as before. In the lab, Wider brought back the girl in white and the soldier at the camp. Lock-on marks and name labels keep the game's own camera angle, so they stay where they belong. It cannot cover things behind the game's camera, so very big head turns can still lose them. Takes effect at once. Saved."},
            {"Edge pop-in fix (test)", Value, "Test for things popping in and out at the sides of your view (NPCs, torches). On: the game's own camera is given the headset's full width instead of the flat screen's, for any part of the game that hides things from that camera. Off is the mod as before. No change seen in the lab and no cost; please compare Off and On while turning your head. Takes effect at once. Saved."},
            {"Cutscenes", Value, "How the game's in-engine cutscenes (story scenes and Theater scenes drawn by the game, not the videos) are shown. Screen: on a big screen in a black void, where the HUD sits, like the videos. The game plays them at 30 frames a second, which judders less on a screen, and the cutscene camera cannot make you cross-eyed. 3D: all around you in 3D, at the game's 30 frames a second. Screen is the default. Takes effect at once. Saved."},
            {"Cutscene smoothing", Value, "Cutscenes on the Screen only. The game draws them 30 times a second. Motion (default): the frames in between are made by following how things move, so pans look smooth. Blend: two frames mixed (soft on fast movement). Off: each game frame held until the next (choppy). Takes effect at once. Saved."},
            {"Rebuilt sharpness", Value, "Rebuilt Stereo only. How the rebuilt eye reads the picture it is made from. Sharp (default): a 5-tap fetch that keeps the rebuilt frames about as sharp as the drawn ones, at no measurable cost. Soft: one smooth fetch, a little softer, which can look like a faint pulse while you move. Sharper: a 9-tap fetch, no better than Sharp and a little slower. Compare while moving your head and turning: ground texture, branches, your character's edges. Takes effect at once. Saved."}}},
        {"Mod Menu", {
            {"Menu size", Value, "Size of this menu. It has its own place, separate from the HUD."},
            {"Menu left / right", Value, "Moves this menu left or right, in metres."},
            {"Menu up / down", Value, "Moves this menu up or down from eye height, in metres."},
            {"Menu distance", Value, "How far this menu stands in front of you, in metres."},
            {"Navigation sound", Value, "Volume of the soft sound this menu makes when you move, change a value, switch tabs, open or close it. All the way down is Off."}}},
    };
}

static void ValueText(const std::string& l, char* out, size_t n) {
    if (l == "Resolution") {
        int nw, nh; NextEyeSize(&nw, &nh);
        bool pending = g_eyeNowW > 0 && nw > 0 && (nw != g_eyeNowW || nh != g_eyeNowH);
        sprintf_s(out, n, pending ? "%d%% (restart the game to apply)" : "%d%%", (int)lroundf(g_set.resolution * 100));
    }
    else if (l == "DLSS") {  // build 38: say which mode runs now (the game's own menu can change it live)
        static const char* kLive[5] = {"Ultra Quality", "Quality", "Balanced", "Performance", "Ultra Performance"};
        int up = *(int*)(g_base + 0x4141f90), md = *(int*)(g_base + 0x4141fa8);
        const char* live = up != 4 ? "DLSS off" : (md >= 0 && md <= 4 ? kLive[md] : "?");
        const char* want = kDlssNames[g_set.dlss];
        if (g_set.dlss == 0) sprintf_s(out, n, "Game's setting (now %s)", live);
        else if (strcmp(want, live) == 0 || (g_set.dlss == 5 && up != 4)) sprintf_s(out, n, "%s (running now)", want);
        else sprintf_s(out, n, "%s next launch, now %s", want, live);
    }
    else if (l == "World scale") sprintf_s(out, n, "%d%%", (int)lroundf(g_set.worldScale * 100));
    else if (l == "Navigation sound") { if (g_set.navVolume) sprintf_s(out, n, "%d%%", g_set.navVolume); else sprintf_s(out, n, "Off"); }
    else if (l == "Decoupled pitch") sprintf_s(out, n, "%s", g_set.decoupled ? "On" : "Off");
    else if (l == "Rest screen filter") sprintf_s(out, n, "%s", g_set.restFilter ? "Game's" : "Fast");
    else if (l == "Side view fix (test)") { static const char* k[4] = {"Off", "Wide", "Wider", "Widest"}; sprintf_s(out, n, "%s", k[g_set.sideView]); }
    else if (l == "Edge pop-in fix (test)") sprintf_s(out, n, "%s", g_set.edgeCam ? "On" : "Off");
    else if (l == "Vignette") sprintf_s(out, n, "%s", g_set.vignette ? "Game's" : "Off");
    else if (l == "Draw distance") { static const char* k[5] = {"Game's", "1.5x", "2x", "3x", "Max"}; sprintf_s(out, n, "%s", k[g_set.drawDist]); }
    else if (l == "Cutscene smoothing") { static const char* k[3] = {"Off", "Blend", "Motion"}; sprintf_s(out, n, "%s", k[g_set.cinSmooth]); }
    else if (l == "Cutscenes") sprintf_s(out, n, "%s", g_set.cutScreen ? "3D" : "Screen");
    else if (l == "Picture") { static const char* k[3] = {"Auto", "Steady", "Panel"}; sprintf_s(out, n, "%s", k[g_set.picture]); }
    else if (l == "HUD") sprintf_s(out, n, "%s", g_set.hudMode ? "Follows head" : "Fixed");
    else if (l == "Stereo") sprintf_s(out, n, "%s", DevRebuilt() ? "Rebuilt Stereo" : "Native");
    else if (l == "Rebuilt edge margin") { static const char* k[3] = {"Off", "Small", "Medium"}; sprintf_s(out, n, "%s (next launch)", k[g_set.rbEdgeMargin]); }
    else if (l == "Load VR baseline settings" || l == "Load best VR performance") {
        const int now = GetPrivateProfileIntW(L"Settings", L"LoadPreset", 0, (g_dir + L"\\WoLongVR.ini").c_str());
        sprintf_s(out, n, "%s", now == (l == "Load VR baseline settings" ? 1 : 2) ? "Next launch" : ""); }
    else if (l == "Rebuilt hair fill") sprintf_s(out, n, "%s", g_set.rbClose ? "On" : "Off");
    else if (l == "Rebuilt sharpness") sprintf_s(out, n, "%s", DevRbFilter() == 3 ? "Sharp" : DevRbFilter() == 1 ? "Sharper" : "Soft");
    else if (l == "Ghost capture") { int ph = wxr::GhostPhase(); sprintf_s(out, n, "%s", ph == 1 ? "Armed" : ph >= 2 ? "Capturing" : g_ghostTaken ? "Off (capture taken)" : "Off"); }
    else if (l == "Rebuilt outline" && DevRbEdge() == 18) sprintf_s(out, n, "%s", DevRbEdgeCol() ? "Fill gaps + edge colour" : "Fill gaps");
    else if (l == "Rebuilt outline") sprintf_s(out, n, "%s", DevRbEdge() == 18 ? "Fill gaps" : DevRbEdge() == 6 ? "Full" : DevRbEdge() == 2 ? "Character only" : "Off");
    else if (l == "Rebuilt motion") { static const char* k[6] = {"Game's", "Fix", "Camera only", "Doubled", "Matched + DLSS", "Matched"}; int m = DevRbMotion(); sprintf_s(out, n, "%s", k[m >= 0 && m < 6 ? m : 0]); }
    else if (l == "Shadow cache fix") sprintf_s(out, n, "%s", DevCacheFix() ? "On" : "Off");
    else if (l == "Shadow sync") sprintf_s(out, n, "%s", DevShadowLock() ? "On" : "Off");
    else if (l == "Shadows fitted to flat view") sprintf_s(out, n, "%s", DevShadowFlat() ? "On" : "Off");
    else if (l == "Shadow distance") { static const char* k[4] = {"Game's setting", "Low", "Normal", "High"}; sprintf_s(out, n, "%s (next launch)", k[g_set.shadowDist]); }
    else if (l == "Detail by flat view") sprintf_s(out, n, "%s", DevCullFov() ? "On" : "Off");
    else if (l == "HUD follows aim") sprintf_s(out, n, "%s", g_set.hudAim ? "On" : "Off");
    else if (l == "HUD size") sprintf_s(out, n, "%d%%", (int)lroundf(g_set.hudSize * 100));
    else if (l == "HUD left / right") sprintf_s(out, n, "%+.2f m", g_set.hudAcross);
    else if (l == "HUD up / down") sprintf_s(out, n, "%+.2f m", g_set.hudHeight);
    else if (l == "HUD distance") sprintf_s(out, n, "%.2f m", g_set.hudDistance);
    else if (l == "Menu size") sprintf_s(out, n, "%d%%", (int)lroundf(g_set.menuSize * 100));
    else if (l == "Menu left / right") sprintf_s(out, n, "%+.2f m", g_set.menuAcross);
    else if (l == "Menu up / down") sprintf_s(out, n, "%+.2f m", g_set.menuHeight);
    else if (l == "Menu distance") sprintf_s(out, n, "%.2f m", g_set.menuDistance);
    else out[0] = 0;
}

static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float Step(float v, float st, int dir, float lo, float hi) { return Clamp(roundf((v + dir * st) / st) * st, lo, hi); }
static void Change(const std::string& l, int dir) {
    if (l == "Resolution") g_set.resolution = Step(g_set.resolution, 0.05f, dir, 0.5f, 2.0f);
    else if (l == "DLSS") g_set.dlss = (g_set.dlss + dir + 6) % 6;
    else if (l == "World scale") g_set.worldScale = Step(g_set.worldScale, 0.05f, dir, 0.5f, 5.0f);
    else if (l == "Navigation sound") g_set.navVolume = std::max(0, std::min(100, g_set.navVolume + dir * 10));
    else if (l == "Decoupled pitch") g_set.decoupled = g_set.decoupled ? 0 : 1;
    else if (l == "Cutscene smoothing") { g_set.cinSmooth = (g_set.cinSmooth + dir + 3) % 3; wxr::SetCinSmooth(g_set.cinSmooth); }
    else if (l == "Cutscenes") { g_set.cutScreen = g_set.cutScreen ? 0 : 1; Log("MENU cutscenes %s", g_set.cutScreen ? "3D" : "Screen"); }
    else if (l == "Side view fix (test)") { g_set.sideView = (g_set.sideView + dir + 4) % 4; SideViewApplySetting(); Log("MENU side view fix %d", g_set.sideView); }
    else if (l == "Edge pop-in fix (test)") { g_set.edgeCam ^= 1; g_camWide = g_set.edgeCam; Log("MENU edge pop-in fix %s", g_set.edgeCam ? "on" : "off"); }
    else if (l == "Vignette") { g_set.vignette ^= 1; VigApplySetting(); Log("MENU vignette %s", g_set.vignette ? "game's" : "off"); }
    else if (l == "Draw distance") { g_set.drawDist = (g_set.drawDist + dir + 5) % 5; DrawDistApplySetting(); Log("MENU draw distance %d", g_set.drawDist); }
    else if (l == "Rest screen filter") { g_set.restFilter = g_set.restFilter ? 0 : 1; g_restFast = g_set.restFilter == 0; Log("MENU rest screen filter %s", g_set.restFilter ? "Game's" : "Fast"); }
    else if (l == "Picture") { g_set.picture = (g_set.picture + dir + 3) % 3; wxr::SetPicture(g_set.picture); }
    else if (l == "HUD") g_set.hudMode = g_set.hudMode ? 0 : 1;
    else if (l == "Shadows fitted to flat view") { DevSetShadowFlat(!DevShadowFlat()); Log("MENU Shadows fitted to flat view -> %s", DevShadowFlat() ? "On" : "Off"); return; }
    else if (l == "Shadow distance") g_set.shadowDist = (g_set.shadowDist + dir + 4) % 4;
    else if (l == "Stereo") { DevSetRebuilt(!DevRebuilt()); return; }
    else if (l == "Rebuilt edge margin") { g_set.rbEdgeMargin = (g_set.rbEdgeMargin + dir + 3) % 3; wchar_t b[8]; swprintf_s(b, L"%d", g_set.rbEdgeMargin); WritePrivateProfileStringW(L"Settings", L"RbEdgeMargin", b, (g_dir + L"\\WoLongVR.ini").c_str()); Log("MENU Rebuilt edge margin -> %d", g_set.rbEdgeMargin); return; }
    else if (l == "Rebuilt sharpness") { static const int k[3] = {0, 3, 1}; int c = DevRbFilter() == 3 ? 1 : DevRbFilter() == 1 ? 2 : 0; c = (c + dir + 3) % 3; DevSetRbFilter(k[c]);
        WritePrivateProfileStringW(L"Settings", L"RbFilter", k[c] == 3 ? L"3" : k[c] == 1 ? L"1" : L"0", (g_dir + L"\\WoLongVR.ini").c_str()); Log("MENU Rebuilt sharpness %s", c == 1 ? "Sharp" : c == 2 ? "Sharper" : "Soft"); }
    else if (l == "Rebuilt hair fill") { g_set.rbClose = g_set.rbClose ? 0 : 1; DevSetRbClose(g_set.rbClose); Log("MENU Rebuilt hair fill %s", g_set.rbClose ? "On" : "Off"); }
    else if (l == "Ghost capture") {
        if (wxr::GhostPhase() == 1) { wxr::GhostArm(false); Log("MENU Ghost capture -> Off"); }
        else if (wxr::GhostPhase() == 0) { bool ok = wxr::GhostArm(true); if (ok) g_ghostTaken = false; Log("MENU Ghost capture -> %s", ok ? "Armed" : "could not arm (VR not running)"); }
        return; }
    else if (l == "Rebuilt outline") { DevSetRbEdge(18); DevSetRbEdgeCol(!DevRbEdgeCol()); WritePrivateProfileStringW(L"Settings", L"RbEdgeCol", DevRbEdgeCol() ? L"1" : L"0", IniPath().c_str()); Log("MENU Rebuilt outline %s", DevRbEdgeCol() ? "Fill gaps + edge colour" : "Fill gaps"); return; }  // build 90: two choices
    else if (l == "Rebuilt outline old") { { int e = DevRbEdge(), i = e == 18 ? 3 : e == 6 ? 2 : e == 2 ? 1 : 0; static const int v[4] = {0, 2, 6, 18}; DevSetRbEdge(v[(i + dir + 4) % 4]); } Log("MENU Rebuilt outline -> %d", DevRbEdge()); return; }
    else if (l == "Rebuilt motion") { DevSetRbMotion((DevRbMotion() + dir + 6) % 6); Log("MENU Rebuilt motion -> %d", DevRbMotion()); return; }
    else if (l == "Shadow cache fix") { DevSetCacheFix(!DevCacheFix()); Log("MENU Shadow cache fix -> %s", DevCacheFix() ? "On" : "Off"); return; }
    else if (l == "Shadow sync") { DevSetShadowLock(!DevShadowLock()); Log("MENU Shadow sync -> %s", DevShadowLock() ? "On" : "Off"); return; }
    else if (l == "Detail by flat view") { DevSetCullFov(!DevCullFov()); Log("MENU Detail by flat view -> %s", DevCullFov() ? "On" : "Off"); return; }
    else if (l == "HUD follows aim") g_set.hudAim = g_set.hudAim ? 0 : 1;
    else if (l == "HUD size") g_set.hudSize = Step(g_set.hudSize, 0.05f, dir, 0.3f, 3.0f);
    else if (l == "HUD left / right") g_set.hudAcross = Step(g_set.hudAcross, 0.05f, dir, -1.5f, 1.5f);
    else if (l == "HUD up / down") g_set.hudHeight = Step(g_set.hudHeight, 0.05f, dir, -1.5f, 1.5f);
    else if (l == "HUD distance") g_set.hudDistance = Step(g_set.hudDistance, 0.05f, dir, 0.4f, 5.0f);
    else if (l == "Menu size") g_set.menuSize = Step(g_set.menuSize, 0.05f, dir, 0.4f, 2.5f);
    else if (l == "Menu left / right") g_set.menuAcross = Step(g_set.menuAcross, 0.05f, dir, -1.5f, 1.5f);
    else if (l == "Menu up / down") g_set.menuHeight = Step(g_set.menuHeight, 0.05f, dir, -1.0f, 1.0f);
    else if (l == "Menu distance") g_set.menuDistance = Step(g_set.menuDistance, 0.05f, dir, 0.4f, 4.0f);
    else return;
    SaveSettings();
    NavSound(1);
    char v[72]; ValueText(l, v, sizeof v);
    Log("MENU %s -> %s (saved)", l.c_str(), v);
}

static ULONGLONG g_snapAt = 0;
static void SnapTick() {
    if (!g_snapAt || GetTickCount64() < g_snapAt) return;
    g_snapAt = 0;
    std::wstring dir = g_dir + L"\\vrlab_snaps";
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t name[96]; swprintf_s(name, L"WoLongVR_%04d%02d%02d_%02d%02d%02d.jpg", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    wxr::Snapshot((dir + L"\\" + name).c_str());
    Log("MENU snapshot asked: %ls", name);
}
static void Press(const std::string& l) {
    Log("MENU pressed %s", l.c_str());
    if (l == "Snapshot") { g_snapAt = GetTickCount64() + 3000; return; }
    if (l == "Recenter") wxr::Recenter();
    else if (l == "Load VR baseline settings" || l == "Load best VR performance") {  // build 73: applied by VrBaseline at the next launch
        const std::wstring ini = (g_dir + L"\\WoLongVR.ini"); const int want = l == "Load VR baseline settings" ? 1 : 2;
        const int now = GetPrivateProfileIntW(L"Settings", L"LoadPreset", 0, ini.c_str());
        WritePrivateProfileStringW(L"Settings", L"LoadPreset", now == want ? L"0" : want == 1 ? L"1" : L"2", ini.c_str());
        Log("MENU %s %s", l.c_str(), now == want ? "cancelled" : "set for the next launch");
    }
    else if (l == "Close menu") { g_open = false; Log("MENU closed"); }
}

static void Snapshot() {
    SnapTick();
    { static bool po = false; static int pt = 0, pr = 0; bool o = g_open;
      if (o != po) NavSound(o ? 3 : 4); else if (o && g_tab != pt) NavSound(2); else if (o && g_row != pr) NavSound(0);
      po = o; pt = g_tab; pr = g_row; }
    wxr::MenuSnapshot s;
    s.visible = g_open;
    s.tabCount = (int)g_tabs.size(); s.tab = g_tab;
    for (int i = 0; i < s.tabCount; i++) strcpy_s(s.tabs[i], g_tabs[i].name);
    const Tab& t = g_tabs[g_tab];
    s.rowCount = (int)t.rows.size(); s.row = g_row;
    for (int i = 0; i < s.rowCount; i++) {
        strcpy_s(s.rows[i].label, t.rows[i].label);
        ValueText(t.rows[i].label, s.rows[i].value, sizeof s.rows[i].value);
        s.rows[i].button = t.rows[i].kind == Button;
    }
    const Row& r = t.rows[g_row];
    if (r.explain) strncpy_s(s.explain, r.explain, _TRUNCATE);  // build 68: never abort on a long text
    else {
        int nw, nh; NextEyeSize(&nw, &nh);
        sprintf_s(s.explain, "Sharpness of the 3D picture. 100%% is the size your headset asks for (%dx%d per eye). Running now: %dx%d. Next launch: %dx%d. Takes effect the next time you start the game.",
                  wxr::RecommendedWidth(), wxr::RecommendedHeight(), g_eyeNowW, g_eyeNowH, nw, nh);
    }
    if (wxr::GetState() == wxr::Failed)
        strcpy_s(s.explain, "VR DID NOT START. Check that your headset is on and its OpenXR runtime (SteamVR or Virtual Desktop) is running, then restart the game. WoLongVR.log in the game folder says more.");
    strcpy_s(s.footer, "A  Change      B  Close      LB / RB  Tabs      Insert or both sticks  Close");
    sprintf_s(s.version, "%s", kVersion);
    s.size = g_set.menuSize; s.across = g_set.menuAcross; s.height = g_set.menuHeight; s.distance = g_set.menuDistance;
    wxr::SetMenu(s);
}

struct Repeat {
    double since = -1, last = 0;
    bool Step(bool held, double now) {
        if (!held) { since = -1; return false; }
        if (since < 0) { since = now; last = now; return true; }
        if (now - since > 0.4 && now - last > 0.12) { last = now; return true; }
        return false;
    }
};
static Repeat g_rUp, g_rDown, g_rLeft, g_rRight;
static bool g_prevA, g_prevB, g_prevLB, g_prevRB, g_prevKey;

static bool OurWindowFocused() {
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
static bool Key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static double Now() { return GetTickCount64() / 1000.0; }

static void Update() {
    double now = Now();
    if (g_tabs.empty()) Build();
    bool kb = OurWindowFocused();
    bool padFresh = now - g_padSeen < 0.5;
    uint16_t b = padFresh ? g_padButtons : 0;
    int16_t ly = padFresh ? g_padLY : 0, lx = padFresh ? g_padLX : 0;
    bool key = kb && Key(g_set.menuKey);
    bool both = (b & PadL3) && (b & PadR3);
    if (both) {
        if (g_bothSticksSince < 0) g_bothSticksSince = now;
        if (!g_comboUsed && now - g_bothSticksSince > 0.5) { g_comboUsed = true; g_open = !g_open; Log("MENU %s (both sticks)", g_open ? "opened" : "closed"); }
    } else { g_bothSticksSince = -1; g_comboUsed = false; }
    if (key && !g_prevKey) { g_open = !g_open; Log("MENU %s (key %d)", g_open ? "opened" : "closed", g_set.menuKey); }
    g_prevKey = key;
    bool anyHeld = b != 0 || abs(ly) > 8000 || abs(lx) > 8000 ||
                   (kb && (Key(VK_UP) || Key(VK_DOWN) || Key(VK_LEFT) || Key(VK_RIGHT) || Key(VK_RETURN) || Key(VK_ESCAPE) || Key(VK_BACK) || Key(VK_PRIOR) || Key(VK_NEXT) || key));
    if (g_open) g_block = true;
    else if (g_block && !anyHeld) { g_block = false; Log("MENU input back to the game"); }
    if (g_open) {
        const Tab& t = g_tabs[g_tab];
        bool up = (b & PadUp) || ly > 16000 || (kb && Key(VK_UP));
        bool down = (b & PadDown) || ly < -16000 || (kb && Key(VK_DOWN));
        bool left = (b & PadLeft) || lx < -16000 || (kb && Key(VK_LEFT));
        bool right = (b & PadRight) || lx > 16000 || (kb && Key(VK_RIGHT));
        bool a = (b & PadA) || (kb && Key(VK_RETURN));
        bool back = (b & PadB) || (kb && (Key(VK_ESCAPE) || Key(VK_BACK)));
        bool lb = (b & PadLB) || (kb && Key(VK_PRIOR)), rb = (b & PadRB) || (kb && Key(VK_NEXT));
        if (g_rUp.Step(up, now)) g_row = (g_row + (int)t.rows.size() - 1) % (int)t.rows.size();
        if (g_rDown.Step(down, now)) g_row = (g_row + 1) % (int)t.rows.size();
        const Row& r = t.rows[g_row];
        if (r.kind == Value) {
            if (g_rLeft.Step(left, now)) Change(r.label, -1);
            if (g_rRight.Step(right, now)) Change(r.label, +1);
            if (a && !g_prevA) Change(r.label, +1);
        } else { g_rLeft.Step(false, now); g_rRight.Step(false, now); if (a && !g_prevA) Press(r.label); }
        if (back && !g_prevB) { g_open = false; Log("MENU closed (back)"); }
        if (lb && !g_prevLB) { g_tab = (g_tab + (int)g_tabs.size() - 1) % (int)g_tabs.size(); g_row = 0; }
        if (rb && !g_prevRB) { g_tab = (g_tab + 1) % (int)g_tabs.size(); g_row = 0; }
        g_prevA = a; g_prevB = back; g_prevLB = lb; g_prevRB = rb;
    } else {
        g_prevA = (b & PadA) || (kb && Key(VK_RETURN)); g_prevB = (b & PadB) || (kb && (Key(VK_ESCAPE) || Key(VK_BACK)));
        g_prevLB = (b & PadLB) != 0; g_prevRB = (b & PadRB) != 0;
    }
    Snapshot();
}

}  // namespace menu

// The game reads its pad through this DLL's own XInputGetState: note the pad for the menu, and give the game an idle
// pad while the menu blocks.
struct XState { DWORD packet; uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
void ProxyFilterState(DWORD, void* state, DWORD result) {
    if (result != 0 || !state) return;
    XState* st = (XState*)state;
    double now = menu::Now();
    if (st->buttons || st->lx || st->ly || now - menu::g_padSeen > 0.05) {
        menu::g_padButtons = st->buttons; menu::g_padLX = st->lx; menu::g_padLY = st->ly; menu::g_padSeen = now;
    }
    if (wxr::GhostPhase() == 1) {  // ghost 74g7 Ghost capture: right stick held near full deflection for 0.5 s, menu closed
        static double held = 0;
        if (!menu::g_block && (st->rx > 29000 || st->rx < -29000)) {
            if (!held) held = now;
            else if (now - held >= 0.5) {
                held = 0; menu::g_ghostTaken = true;
                std::wstring dir = g_dir + L"\\vrlab_snaps"; CreateDirectoryW(dir.c_str(), nullptr);
                SYSTEMTIME t; GetLocalTime(&t); wchar_t name[96];
                swprintf_s(name, L"\\WoLongVR_ghost_%04d%02d%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
                wxr::GhostTrigger((dir + name).c_str()); Log("GHOSTCAP stick held 0.5 s (rx %d): capture %ls", st->rx, name);
            }
        } else held = 0;
    }
    if (menu::g_block) { DWORD pn = st->packet; memset(st, 0, sizeof *st); st->packet = pn; }
}

// Keyboard: the game imports DINPUT8 and pumps window messages (PeekMessageA). While the menu blocks, key messages
// become WM_NULL and DirectInput keyboard reads come back empty. Raw input reports carry no key. (Trine 5 VR's way.)
using PeekMsgFn = BOOL(WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);
static PeekMsgFn o_peekA, o_peekW;
static void FilterMsg(LPMSG m) {
    if (!menu::g_block || !m) return;
    if ((m->message >= WM_KEYFIRST && m->message <= WM_KEYLAST) || m->message == WM_INPUT) m->message = WM_NULL;
}
static BOOL WINAPI H_peekA(LPMSG m, HWND h, UINT a, UINT b, UINT r) { BOOL ok = o_peekA(m, h, a, b, r); if (ok && (r & PM_REMOVE)) FilterMsg(m); return ok; }
static BOOL WINAPI H_peekW(LPMSG m, HWND h, UINT a, UINT b, UINT r) { BOOL ok = o_peekW(m, h, a, b, r); if (ok && (r & PM_REMOVE)) FilterMsg(m); return ok; }
using RawFn = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
static RawFn o_raw;
static UINT WINAPI H_raw(HRAWINPUT h, UINT cmd, LPVOID data, PUINT size, UINT hs) {
    UINT r = o_raw(h, cmd, data, size, hs);
    if (menu::g_block && cmd == RID_INPUT && data && r != (UINT)-1 && r >= sizeof(RAWINPUTHEADER)) {
        RAWINPUT* ri = (RAWINPUT*)data;
        if (ri->header.dwType == RIM_TYPEKEYBOARD) { ri->data.keyboard.VKey = 0xFF; ri->data.keyboard.MakeCode = 0; ri->data.keyboard.Flags = RI_KEY_BREAK; }
        else if (ri->header.dwType == RIM_TYPEMOUSE) { ri->data.mouse.lLastX = ri->data.mouse.lLastY = 0; ri->data.mouse.usButtonFlags = 0; }
    }
    return r;
}
using DiStateFn = HRESULT(WINAPI*)(void*, DWORD, LPVOID);
using DiDataFn = HRESULT(WINAPI*)(void*, DWORD, void*, LPDWORD, DWORD);
static DiStateFn o_diState; static DiDataFn o_diData;
static HRESULT WINAPI H_diState(void* dev, DWORD n, LPVOID data) {
    HRESULT r = o_diState(dev, n, data);
    if (menu::g_block && SUCCEEDED(r) && data) memset(data, 0, n);
    return r;
}
static HRESULT WINAPI H_diData(void* dev, DWORD sz, void* data, LPDWORD inout, DWORD fl) {
    HRESULT r = o_diData(dev, sz, data, inout, fl);
    if (menu::g_block && SUCCEEDED(r) && inout) *inout = 0;
    return r;
}
static void HookKeyboard() {
    HMODULE u = LoadLibraryW(L"user32.dll");
    void* pa = (void*)GetProcAddress(u, "PeekMessageA"); void* pw = (void*)GetProcAddress(u, "PeekMessageW"); void* raw = (void*)GetProcAddress(u, "GetRawInputData");
    int ok = 0;
    if (pa && MH_CreateHook(pa, (void*)H_peekA, (void**)&o_peekA) == MH_OK && MH_EnableHook(pa) == MH_OK) ok++;
    if (pw && MH_CreateHook(pw, (void*)H_peekW, (void**)&o_peekW) == MH_OK && MH_EnableHook(pw) == MH_OK) ok++;
    if (raw && MH_CreateHook(raw, (void*)H_raw, (void**)&o_raw) == MH_OK && MH_EnableHook(raw) == MH_OK) ok++;
    // DirectInput: the device methods sit in dinput8.dll's vtable, shared by every device; hooked through our own keyboard device.
    using CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    HMODULE di = LoadLibraryW(L"dinput8.dll");
    CreateFn create = di ? (CreateFn)GetProcAddress(di, "DirectInput8Create") : nullptr;
    IDirectInput8W* d = nullptr; IDirectInputDevice8W* k = nullptr;
    if (create && SUCCEEDED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, (void**)&d, nullptr)) && SUCCEEDED(d->CreateDevice(GUID_SysKeyboard, &k, nullptr))) {
        void** vt = *(void***)k;
        if (MH_CreateHook(vt[9], (void*)H_diState, (void**)&o_diState) == MH_OK && MH_EnableHook(vt[9]) == MH_OK) ok++;
        if (MH_CreateHook(vt[10], (void*)H_diData, (void**)&o_diData) == MH_OK && MH_EnableHook(vt[10]) == MH_OK) ok++;
        k->Release();
    }
    if (d) d->Release();
    Log("HOOK keyboard blocking while the menu is open: %d of 5 in place (PeekMessageA/W, GetRawInputData, DirectInput state/data)", ok);
}
