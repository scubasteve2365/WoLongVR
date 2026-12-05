// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// OpenXR side. Threading and the shared ring follow Steve's Trine 5 VR / Ori WotW VR XR code (same author, MIT):
// OpenXR runs on its own thread with its own D3D11 device, so the game never waits for the headset. The game's D3D12
// queue copies each finished eye image into a ring of shared textures; GPU fences order the copies and the XR side's
// reads, the CPU never waits on either side, and a busy slot is skipped and counted.
#pragma once
#include <cstdint>

struct ID3D12CommandQueue;
struct ID3D12Resource;

namespace wxr {

enum State { Off = 0, Starting = 1, Running = 2, Failed = 3, Stopped = 4 };

struct Views {
    bool valid = false;        // eye poses usable
    bool focused = false;      // session state FOCUSED
    int sessionState = 0;
    double periodSec = 0;      // the runtime's display period
    double realPeriodSec = 0;  // measured between xrWaitFrame returns (averaged)
    float local[2][3] = {};    // each eye relative to the recenter point, recenter frame, metres (x right, y up, z back)
    float rot[2][4] = {};      // each eye's orientation relative to the recenter yaw, xyzw
    float pose[2][7] = {};     // each eye as located: position xyz, orientation xyzw
    float fov[2][4] = {};      // angles left, right, up, down (radians)
    int64_t displayTime = 0;
    uint32_t recenters = 0;
};

void SetLogger(void (*log)(const char* fmt, ...));
void Configure(int picture /*0 Auto, 1 Steady, 2 Panel*/);
void SetPicture(int picture);
void SetTrueRate(int on);  // 1: frames reach the runtime only when the game has a new pair  // live, from the mod menu
void Start();
int GetState();
const char* RuntimeName();
const char* HeadsetName();
int RecommendedWidth();
int RecommendedHeight();
int LayerInUse();          // flat panels: 1 projection, 0 quad, -1 not decided
bool GetViews(Views* out);
void Recenter();

// Game side, on the thread that presents, before the game's Present. Copies the image into this eye of the current
// pair; eye 1 completes the pair, which is shown with the views given. Never waits.
void SubmitEye(ID3D12CommandQueue* queue, ID3D12Resource* image, int eye, const Views& used, bool first, int imageState = 0 /*D3D12_RESOURCE_STATE_PRESENT*/);
// eye 2 = the HUD picture (the game's UI drawn on transparent), sent first in a set when the HUD is split off.
struct HudPlacement { int mode = 0; float size = 1, across = 0, height = -0.05f, distance = 1.6f; };  // mode 0 Fixed, 1 Follows head
void SetHud(const HudPlacement& h);
void SetHudPitch(float radians);  // Fixed HUD tilted to the game camera's aim line

struct Stats {
    uint32_t eyesIn, pairs, skippedBusy, skippedNoRing, xrFrames, xrNoNewImage, layersSent;
    double waitMsAvg, waitMsMax, endMsAvg, endMsMax, submitMsMax;
    int eyeW, eyeH, format;
};
void TakeStats(Stats* out);
void TakeHudCounts(uint64_t* two, uint64_t* one);  // lab: HUD drawn with both pictures / with one
void SetVoidMode(int m);
float HudCoverage();  // 1: black eyes while the UI covers most of the picture
float HudCoverageSoft();
void SetVoidSoft(float v);
void SetCinema(bool on);
void SetRateHold(bool on);
bool VoidNow();
void SetCinSmooth(int mode);  // build 83: cutscene smoothing 0 Off, 1 Blend, 2 Motion
int CinSmooth();
void CinDump(const char* basePath);  // lab: previous, newest and in-between cutscene pictures
void Snapshot(const wchar_t* jpgPath);  // the next shown pair, side by side, half size, JPEG
void DumpPair(const char* basePath);
void SeqBox(float x, float y, float w, float h);  // lab ghost 74g9: eyesnc crop box, fractions of the eye
void DumpSeqCrop(const char* basePath, int n);  // lab (ghost 74g): next n shown pairs, character box at full size
void MarkRebuilt(int eye);  // lab: the eye just submitted in this set was rebuilt
void MarkDraw(uint32_t drawNo, uint32_t lag, int drawn, float camYawDeg, bool camOk);  // ghost 74g7: stamps the next set
bool GhostArm(bool on);     // ghost 74g7 "Ghost capture": on makes the staging textures (false if not possible), off frees them
void GhostTrigger(const wchar_t* base);  // start the 8-pair capture with the next shown pair (files base_K_dN_L_drawn.jpg)
int GhostPhase();           // 0 idle, 1 armed, 2-4 capturing or writing
void DumpSeq(const char* basePath, int n);  // lab: next n shown pairs, quarter size  // lab: next shown pair to <base>_L.bmp and <base>_R.bmp

}  // namespace wxr
