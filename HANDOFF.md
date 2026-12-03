# Wo Long VR: handoff

Updated 2026-12-03. Phase 2 (gate passed on build 13).

**Now (2026-12-03, night):** build 67 handed to RigA (xinput1_4.dll sha256 b10efdf1a430bcaabc44d8276ec68674ed606ee24953979efc760a869fec43fc). Fixes, all measured on RigB (RE_NOTES 2026-12-03 night): (1) Rebuilt Stereo head ghosting: the game's motion vectors for the right eye span one tick while its DLSS history is two ticks old, so that eye's DLSS got half the camera motion (head and stick alike). New Test > Rebuilt motion "Matched" (default): camera motion from each eye's own last draw, plus the game's own movement of things, doubled; both eyes now 2.00 of 2.00. Also fixed in the mod's correction: matrices a draw out of step on the command thread (per-draw ring) and a jitter offset added to every vector. Cost about 0.1 ms GPU. (2) Lore cards see-through and menu flicker in Rebuilt: the HUD over white was taken on the wrong draws (the game can run two UI passes in one draw); now right-eye draws, as in Native. The black void holds for the whole card (19 s) and no longer blinks off for one frame. Waiting on Steve's headset test.

## Build 67 presets
Performance > Stereo: Steve's own saved choice (he plays Rebuilt Stereo). Test > Rebuilt motion: Matched (new default, not saved). Rebuilt edge margin: Steve's saved choice. Nothing else changed.

Build 66 handed to RigA: Rebuilt edge margin Small 2 % with as many more pixels (next launch), better edge fill. Build 65: Rebuilt motion default Game's (Steve). Build 64: Test > Rebuilt motion (Game's / Fix / Camera only / Doubled) for Steve to find the steadiest in Rebuilt Stereo; edge streaks fixed. Build 60: Stereo row works again (broken in 54 to 59). Build 59: head-aiming pitch fix (arrows go to the reticle with Decoupled pitch), title bar colour. Build 57: Performance > Stereo row, Native (default) or Rebuilt Stereo (guide steps 5, 6, 8, 9 and 10: own held picture first, moving things from the drawn eye, edges and gaps, DLSS vectors fixed). Not tried in a headset yet. Build 42: menu tabs General, Performance, HUD, Mod Menu (no scrolling). Build 41: mod menu drawn with the game's own row art and title band (read from the install). Rebuilt stereo RESUMED by Steve 2026-11-30 (RESTEREO_PLAN.md): step 1 `alteye` (build 39), step 2 per-eye depth and motion copies `rebuild 1` (build 44) done in the lab; next steps 3 and 4. Next: more menu art (panel, tab icons, font), then the rest of Phase 2 (Steve 2026-11-29: go, from the Rift Apart guide and Enshrouded notes): VR-only hard shadow edge at the fort (RE_NOTES 2026-11-28 and 2026-11-29). Test tab "Shadow reach toward the sun" now holds the whole cascade range (x, y, z). Lab: `eyegap ms`, `tools/shadow_gap.sh`. Next if not fixed: Fable pass on a character-centred shadow source (Steve's capsule observation). Sections below are older.

## Steve's test rule (2026-11-29, standing)
Ship every build with every Test-tab setting preset (ini defaults) the way the test needs it, and in the test instructions name every toggle Steve should flip and when. Steve does not touch any setting the instructions do not name.

## Build 64 presets
Performance > Stereo: Native (ini StereoMode 0; Steve flips it). Test > Rebuilt motion: Game's from build 65 (not saved). Shadow settings baked in.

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
| Game speed at 90 and 120 Hz and with the game's own defaults | Applies | Steve 2026-11-26: up to 120 Hz, no 144. Parry timing |
| OpenXR start failures beyond logging | Applies | 64-bit: retry without add-ons on -32, VR DID NOT START in the menu |
| Picture row (Auto / Steady / Panel) | Applies | |
| DualSense, Controller row (default Xbox) | **Skipped (Steve 2026-11-26)** | README note: with a DualSense, turn Steam Input on |
| Navigation sound, down to Off | Applies | |
| World scale | Applies | Third person |
| Decoupled pitch | Applies, default **On** (Steve 2026-11-26) | |
| HUD per element | **Skipped for now (Steve 2026-11-26)** | HUD fine as is |
| Bow aiming | Fixed HUD: done (build 16, HUD follows aim). Follows head: **head aiming** (Steve 2026-11-26), eleventh Fable pass asked for the camera aim angles and an aiming flag | Steve: Fixed = reticle where the arrow goes; Follows head = head aiming |
| Camera shake off | Applies | Game option, if it has one |
| Video cutscenes on a panel | Applies | |
| Works next to WoLongFix and ReShade | Applies | Proxy chain-loading |
| Load VR baseline settings, Load best VR performance buttons | Applies, last | Touch every setting |

Steve 2026-11-26: no frame-rate fallback ever (full tick rate, dropped frames like any game); he lowers settings and resolution himself to hold 72, and raises resolution again once rebuilt stereo (alternate eye with depth rebuild, Phase 3) is in.

### Performance ledger (RigB, 3628x3154 per eye, DLSS Balanced, 72 Hz null)
| Build | Pair time | GPU per pair | Note |
|---|---|---|---|
| 13 | 13.89 ms (72) | about 13.5 ms | gate build |

## LESSONS_LEARNED check
Read 2026-11-20. HDR: the game has an HDR option (greyed on RigB); the mod should log it and tell the game it is off (not built). Game speed and VSync entries: the game's rate and VSync are fixed by the mod (not built yet). Others: not reached.

## Next
Hand off build 3 when RigA is reachable (`lab.py WoLongVR handoff 3 ...`). Then loading speed, performance (GPU about 16 ms per eye pair), main pause tab bar, DLSS history per eye.
