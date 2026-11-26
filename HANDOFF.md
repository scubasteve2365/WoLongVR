# Wo Long VR: handoff

Updated 2026-11-26. Phase 1. Build 13 on RigA: effects drawn with each eye's camera (ninth pass), HUD at 16:9, eighth pass fixes, tearing window, void behind cards, snapshot button.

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

## Phase 2 table (gate passed on build 13, Steve 2026-11-26)
One feature per build, each behind a setting, measured on and off on RigB at the gate spot (performance ledger below).

| Item | Status | Note |
|---|---|---|
| DLSS in both eyes | Done (build 6) | Viewports 1/2, per-eye camera history; DLSS row in the menu |
| Remaining eye mismatches: shadows, sky/clouds | Applies, first | Steve's build 13 snapshots; tenth Fable pass asked. Then the rest of the hunt (screen-space effects on spirit attacks, DOF in cutscenes) |
| Game speed at 90, 120, 144 Hz and with the game's own defaults | Applies | Parry timing |
| OpenXR start failures beyond logging | Applies | 64-bit: retry without add-ons on -32, VR DID NOT START in the menu |
| Picture row (Auto / Steady / Panel) | Applies | |
| DualSense, Controller row (default Xbox) | Applies | Game's own DualSense support on PC not verified |
| Navigation sound, down to Off | Applies | |
| World scale | Applies | Third person |
| Decoupled pitch | Applies, default **needs Steve** | Recommend On (lock-on swings the camera fast) |
| HUD per element | **Needs Steve** | Recommend world markers (enemy bars, lock-on) stay in the world, gauges and the rest one panel per element |
| Camera shake off | Applies | Game option, if it has one |
| Video cutscenes on a panel | Applies | |
| Works next to WoLongFix and ReShade | Applies | Proxy chain-loading |
| Load VR baseline settings, Load best VR performance buttons | Applies, last | Touch every setting |

### Performance ledger (RigB, 3628x3154 per eye, DLSS Balanced, 72 Hz null)
| Build | Pair time | GPU per pair | Note |
|---|---|---|---|
| 13 | 13.89 ms (72) | about 13.5 ms | gate build |

## LESSONS_LEARNED check
Read 2026-11-20. HDR: the game has an HDR option (greyed on RigB); the mod should log it and tell the game it is off (not built). Game speed and VSync entries: the game's rate and VSync are fixed by the mod (not built yet). Others: not reached.

## Next
Hand off build 3 when RigA is reachable (`lab.py WoLongVR handoff 3 ...`). Then loading speed, performance (GPU about 16 ms per eye pair), main pause tab bar, DLSS history per eye.
