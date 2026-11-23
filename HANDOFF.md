# Wo Long VR: handoff

Updated 2026-11-23. Phase 1. Build 5 on RigA (xinput1_4.dll sha256 8a44e31018f8c47e8a6b91ada93af11836e9cc41d21960e54bcfeccdd7634a5f): DLSS row (Balanced default), eye size changes wait a launch. Open: temporal history per eye (DLSS, motion vectors).

## Where things stand
- Render twice (one tick drawn once per eye) runs at the headset rate, speed 1.000, stereo by script OK. Eye size written at start from WoLongVR.ini (EyeW/EyeH).
- Build 3: HUD on its own panel (quad on SteamVR, projection on Virtual Desktop), fixed in the room or following the head per menu. Split starts about 13 s after launch (earlier crashed); before that the HUD is in the eyes. 4 launches stable on RigB.
- Black headset for the first 25 s (builds 1 and 2) fixed in build 3: picture from about 5 s. Steve on build 1/2: loading too slow (black screen and into the world), HUD in eyes bad (now fixed by build 3), about 60 fps at 3628x3156 DLSS Quality.
- Steve's decisions: render twice, DOF, lens flare, camera shake off, no firewall rule, square eyes (16:9 only as a switch), HUD idle-hide may be disabled.

## Open questions
1. Stereo route for build 1 (waiting on Steve): held second pass now, or a same-frame second render (needs a Fable pass on the frame kick and the render thread).
2. Banner and grass keep moving with the game step at 0: find the second clock before a held pass can give matching eyes.
3. Motion vectors come from the unmoved previous camera: needed for DLSS per eye.
4. HUD drawn separately or not: not checked.
5. Camera Settings and Control Settings pages not recorded (camera shake option, key bindings for the menu key).

## Phase 1 table
| Item | Status | Why / evidence |
|---|---|---|
| Native stereo | Applies, route open | Camera move per eye works (RE_NOTES 2026-11-20). Same-frame second view not found; held pass works for timing |
| DLSS in both eyes (only if the gate needs it) | Applies, conditional | Motion vectors need the per-eye move first |
| DLSS frame generation off | Applies, nothing to do | Not in the exe, no menu row |
| VSync and frame limits off, mod's own cap | Applies | VSync option and rate fields mapped; the game's limiter follows app +0x484 |
| Six effects off | Applies | AO, SSR, motion blur, CA, film grain: game options, off on RigB (menu). Bloom: no option, not mapped yet |
| RigB starting settings | Done on RigB | Listed above |
| Game speed at 72 | Flat pass, VR not yet | 72.00 fps, speed 1.000, walking distance equal at 60/72/120 |
| Panel layer by runtime (Auto) | Applies | Not built |
| Logging, render size check, non-blocking submit, CPU hygiene | Applies | Not built |
| Menu (open/close, recenter, explanation, resolution, HUD mode and placement, menu placement) | Applies | Not built; menu key not checked against bindings yet |
| Xbox pad plus keyboard key | Applies | Proxy is the XInput DLL |
| Offline only | Applies | Mod blocks the game's network calls; no attempt seen. No firewall rule (Steve) |
| Camera shake | Needs Steve | Option not checked yet |
| DOF and lens flare | Needs Steve | Not in the six; off on RigB for clean stereo checks |

## LESSONS_LEARNED check
Read 2026-11-20. HDR: the game has an HDR option (greyed on RigB); the mod should log it and tell the game it is off (not built). Game speed and VSync entries: the game's rate and VSync are fixed by the mod (not built yet). Others: not reached.

## Next
Hand off build 3 when RigA is reachable (`lab.py WoLongVR handoff 3 ...`). Then loading speed, performance (GPU about 16 ms per eye pair), main pause tab bar, DLSS history per eye.
