# Wo Long VR: handoff

Updated 2026-11-20 evening. Phase 1. Build 1 on RigA (deployed 2026-11-20 13:48, xinput1_4.dll sha256 58a9a2401d6c55f806038e292c519693c52b94c68f2406b389d079360f114dbc, commit on main), HUD still in the eyes. Read `HOOK_MAP.md`, then `RE_NOTES.md`.

## Where things stand
- 2026-11-20 evening: render twice (one tick drawn once per eye) runs in VR on RigB at 3432x2984 per eye, 72 Hz, speed 1.000, stereo by script OK, mod menu in the headset. HUD still in the eye pictures (split crashed, back to Fable). Steve's decisions: held pass as fallback only (render twice is better), DOF, lens flare and camera shake off. See RE_NOTES.md.
- Signature check passes (55 of 55 static, all live hooks found once in the running game).
- Feasibility probe (`mod\`, builds to `build\xinput1_4.dll`, last sha256 `ee2b78d6240e6876df0a46d461303d320fa417d862d5fa090554b69229354b54`, lab only, flat, no OpenXR): camera moved per eye (verified by script), game speed holds at 72 (flat), held second pass timing works at 144 frames, spare camera slot does not draw.
- Build 1 handed to RigA 2026-11-20 (files: xinput1_4.dll, openxr_loader.dll, fonts\EBGaramond.ttf). Steve agreed to test it with the HUD in the eyes; the HUD fix stays in the build thread, no more Fable passes on it (Steve, 2026-11-20).
- RigB game settings: Custom, Borderless 1920x1080, VSync off, AO, SSR, motion blur, chromatic aberration, film grain, DOF, lens flare off, DLSS Balanced, the rest Standard, volumetric clouds Low. Saves backed up in `C:\VRLab\backup\WoLongVR_saves_2026-11-20`.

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
Steve's answer on the stereo route, then build 1. Record Camera and Control Settings on the next launch.
