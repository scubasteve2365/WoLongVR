# Wo Long VR: handoff

Updated 2026-12-03. Phase 2 (gate passed on build 13).

**Now (2026-12-15, evening):** 1.2 released (Steve: booted in his headset, 3D fine, "create a release and publish it"). xinput1_4.dll sha256 339ec4e7238594bc9ee8b6febd03c25db6a2a04a1faf0d8861c34ebfbf929f82, zip WoLongVR-1.2.zip sha256 1f666a7804c3d5409132a5ab387ad3f70cf58a56906a75b7e5923bfaaea161c1. 1.2 = lab 108 + version text, save-account probe compiled only with WOLONGVR_LAB. Pushed to GitHub main as one release commit on top of 1.1 (lab history stays local). Notes build/release/notes-1.2.md. Smoke on RigB (smoke108.sh, fort, Native, 72 Hz null): log "WoLongVR 1.2", 59 hooks once, 360 ticks per 5 s, game speed 1.00, eye check vertical mean 0.012 px, near -8 / far -43 px. Installer unchanged from 1.1 (identical bat). Not yet checked in a headset: cutscene, brightness and 90 Hz fixes.

**Now (2026-12-15, afternoon):** lab 108 on RigA (deployed 09:14 RigB clock, dll sha256 a9a75210..., commit 79d913c on main, local only; smoke on RigB clean, RE_NOTES). Steve tests: story cutscene with a video in the middle at normal speed with audio in sync, game Screen Brightness changes the headset picture, 90 Hz ladders and flag rests do not teleport, judder on videos inside scenes. Lab 108 = build 106 move fix (camjump) + Theater cutscene rules (cutscene-hold: CutsceneHold 1, CutsceneHudBack 50) + game brightness (bright, lab 104). Next numbered build for RigA carries all three.

**Now (2026-12-15):** build 106 (1.1 test 106) on RigA, deployed 07:13 Eastern. xinput1_4.dll sha256 48354c723062cae7... (branch camjump, local only). 1.1 plus the 90 Hz move fix (on by default): the game's interaction slide (flag rest, likely ladders, CMoveInteract) divided by a time left of about 0.00001 at 90 Hz and flung the character; the fix finishes that last step. Steve: set Virtual Desktop to 90 Hz, climb ladders and rest at Battle Flags; nobody should be flung; the log shows MOVEFIX lines. Player test zip dist\WoLongVR_1.1_test106_movefix.zip (sha256 3b3b5ed6...). Ladder not verified on RigB. RE_NOTES 2026-12-14/15.

**Now (2026-12-05, morning):** build 78 on RigA (xinput1_4.dll sha256 0eb8434930f3cbaf..., commit 52d5e40). Build 77 froze on RigA at the first VR frame (Rebuilt Stereo from the ini); not reproduced on RigB with Steve's ini. Build 78 = 77 + ghost 99098fc + a freeze watchdog ("WATCHDOG ... step N" in the log). If it freezes again: riga_logs, read the WATCHDOG line. Presets as build 77.

**Now (2026-12-05, early):** build 77 on RigA (xinput1_4.dll sha256 aac77cc32d10cb5d..., commit f003e7d): build 76 plus the ghosting thread's Test > Rebuilt hair fill (ini RbClose, default On, commit 2c67fc4). Smoke clean at 72 Hz (`evidence/WoLongVR/2026-12-04/b77/smoke.log`): native 3 to 8 ms per draw, Rebuilt 8.3 to 10 ms.

## Theater timing, night of 2026-12-15 (lab only, nothing handed off)
- **Steve decided (2026-12-15 13:43 UTC): leave entry 24, ship the theater lab 106 rules** (CutsceneHold 1, CutsceneHudBack 50, CutsceneHudMs 1500 as defaults). Known limit: entry 24 at 72 ticks for its last ~5 s. Untested: DLC entries, video judder at 30 ticks. Theater lab 106/107 are not the handed-off build 106 (move fix, camjump).
- All 55 base-game Theater entries timed flat, on 1.1 and on lab 102; the ones that were off re-timed on labs 106 and 107. Full table and causes in RE_NOTES 2026-12-15. Kept: `evidence\WoLongVR\keep\theater_*_20261215.*`.
- 1.1 wrong: 24, 26, 28, 31, 47, 51 (5 to 43 % short, the scene ran at 72 ticks part of the time). Videos fine on every build. 22 and 44 looked off but a flat re-run matched the mod.
- Lab 102 (CutsceneHold 1) fixes 26, 28, 31, 51. Lab 106 (CutsceneHudBack 50) also fixes 47. Entry 24 stays 6.5 % short: its last 9 s are a bright sky the HUD measure reads as 54 % HUD. Lab 107 adds CutsceneHudMs (how long the HUD must stay up); at 30 s entry 24 is right, but that is too long for gameplay. Open decision for Steve, options in RE_NOTES.
- Builds (branch cutscene-hold in worktree `C:\VRLab\games\WoLongVR_theater`, local commits, not pushed): 102 1f74b38a..., 106 59c48f78..., 107 c29ba14c....
- RigB restored: game folder has the other thread's lab dll 4080aa99... and its ini, RigB's own system save is back (the unlocked one is in `C:\VRLab\backups\WoLongVR_system_save_theater_unlocked_20261212`).
- Not testable here: the 21 add-on entries (RigB's account has no DLC); whether videos held at 30 ticks look juddery in a headset.

## Theater speed check (2026-12-12, lab only, paused by Steve, nothing handed off)
- Steve: unlock every Theater entry on RigB, time each for speed. Paused 18:18 UTC (Rayman needs RigB); Steve will queue it, likely overnight.
- Unlock works: 55 base-game entries (21 add-on ones need DLC). `tools/theater_unlock.py fill 0` in the Theater list, or copy `C:\VRLab\backups\WoLongVR_system_save_theater_unlocked_20261212\SYSTEMSAVEDATA00` into RigB's Savedata\242422380. RigB's own system save is restored now.
- Speed measure: game scene frame counter (CTheaterMode +0xe8, 30 a second when right), `tools/theater_all.py`, `theater_table.py`. Flat done for entries 1-44 (RE_NOTES 2026-12-12).
- Lab build 102 (branch cutscene-hold, xinput1_4.dll sha256 ce6745936dd13c93f6abb7a8ac40363414ca5eae787cff261b9f56e2eddf39c1, not run yet): ini CutsceneHold 1 (default) keeps the scene rate under a void for the whole void (300 s safety cap) and treats a fresh 30 from the game while armed as a renewed scene (logged "renewed"); CutsceneHold 0 / lab `cinehold 0` = the 1.1 rule.
- RigB game folder has the 1.1 dll (f3963c5c...). Null driver left at 72 Hz.
- Next (overnight): theater_start.sh, then theater_all.py flat 45 55 44; 1.1 all 55; build 102 all 55 (copy WoLongVR.log into each run folder as mod.log); table; then decide CutsceneHold default.

## Game brightness fix (2026-12-14, lab build 104, branch bright, lab only, nothing handed off)
- Players: the game's Screen Brightness does nothing in the headset. Confirmed: the game applies it in its last output pass (second CHdrOutputRenderNode), after the mod saves the eye pictures.
- Fix: after the saved eye picture is used, copy the final back buffer (brightness applied, HUD still out) into the eye texture. Ini GameBrightness (default 1), lab `eyefinal 0/1`. dll sha256 4080aa991dde395d7f743b6070e735505e43cdb21c7de154c05d89831595d0c7, commit 43ab655, worktree C:\VRLab\games\WoLongVR_bright.
- RigB, Rebuilt Stereo, night camp, eye mean: brightness 0 / 50 / 100 = 20 / 42 / 60 with fix, 42 / 42 / 42 without. Default 50 unchanged.
- Not checked: Native mode, HDR (copy skipped when formats differ), cost of the extra copy, headset. Waiting on Steve for a hand-off yes/no.

## Aoye glare report (2026-12-12, lab only, nothing handed off)
- A player's video: picture washes out pink-white when the camera is pressed against Aoye's body. Not reproduced: his save opens on RigB only with the lab probe [Probe] SpoofAccount=<player id> (saves are keyed to the Steam account), then the game refuses it because it needs three DLCs RigB's account does not have. RE_NOTES 2026-12-12.
- Lab build 101 (1.1 + SpoofAccount probe, off unless in the ini) is in RigB's game folder; RigA unchanged (1.1). Steve's RigB saves restored from `C:\VRLab\backups\WoLongVR_saves_20261212_aoye`.
- Needs: a base-game save near Aoye, or the DLCs on RigB's account. Then flat vs VR at the same spot.

## 1.1 (2026-12-10, released, xinput1_4.dll sha256 f3963c5c104e624cbe1580b09d16a52c9547d7b4c6ce3d1e852333dc8dcffbdf, zip WoLongVR-1.1.zip sha256 c77345fc95159053e723c606141888a73782461219ed56fb85131ec8938aa8ed)
- Build 100 plus version text "1.1" (only source change, kVersion in main.cpp). Steve said publish after build 100 kept the lock-on marks right. Build 100 source rebuilt first: identical to the handed-off dll except the two link timestamps (4 bytes).
- README: Draw distance, Vignette, Side view fix, Edge pop-in fix, Rebuilt sharpness, World scale to 500 %, sky fix note; Lyall's WoLongFix credited (README, THIRD-PARTY-NOTICES, licences\WoLongFix-LICENSE.txt in the zip; its camera data byte pattern is in the dll). Menu pictures in docs\ not refreshed (General and Experimental pictures show the 1.0 rows).
- Smoke on RigB (tools/smoke11.sh, fort, Native, 72 Hz null): log "WoLongVR 1.1", 58 hooks matched once, 360 ticks per 5 s, eye_check vertical mean 0.16 px, near/far parallax spread the right way. Installer install and uninstall tested on a clean folder.
- Release notes: build/release/notes-1.1.md. Stage build/release/WoLongVR (git-ignored).

## Build 100 (2026-12-10, xinput1_4.dll sha256 014cd7e19ce51d917df57d9e24957f4c61bf0f9ab3743db9274578e83adb3412)
- Build 99 plus: with Side view fix on, lock-on marks and name labels keep the game's own camera angle (hook exe+13742b0, the camera the game builds for them). Steve, build 99: markers felt off with Widest.
- RigB: label back to its Off position with Widest on (A/B/A/B, cave save); camp soldier still drawn; no cost, 72 Hz.
- Steve to test: Side view fix Widest in a fight: lock-on marks on the enemy, companions at the edge.

## Build 99 (2026-12-10 evening, xinput1_4.dll sha256 818f9173456ae2aff70e8116e10b0413450820f3f26b628475aca38aca325f0e)
- Build 98 plus General > World scale now goes up to 500 % (was 300 %). Ini WorldScale accepted up to 5. Nothing else changed.
- RigB: menu stops at 500 %, ini saves and loads 5.00, stereo clean at 5x (vertical offset about 0), Rebuilt ghost score the same at 3, 4 and 5 (rebuilt gap reach was already at its cap at 3), no extra GPU cost, Rebuilt 72/72. RE_NOTES 2026-12-10 evening.
- Steve to test: World scale 300, 400, 500 in Native and Rebuilt: comfort, scale feel, clipping when leaning near walls, ghosting near the character. If 500 strains the eyes, say where it stops being comfortable and the cap comes down.

## Build 98 (2026-12-10, xinput1_4.dll sha256 67af8e69b0512c4de1653e8a08480ce4ee4d5f5416f2aa967e3b81f12e158d46, commit 778b5d2, on RigA 12:34 Eastern)
- Build 97 plus Experimental > Side view fix (test): Off (default) / Wide 90 / Wider 120 / Widest 140, ini SideView, live, saved. Widens the game's own gameplay camera FOV (CCameraDataManager free and lock-on cameras, Lyall's WoLongFix finding) so characters more than about 45 deg to the side of the game camera are still drawn. Game's value put back when Off or during the cutscene screen.
- RigB: soldier and rest flag glow back with Wider, gone with Off (A/B/A); GPU +0.05 ms or less, 72 Hz held. Behind the game camera is still not covered.
- Steve to test: Wider at the camp near the rest flag, turn the head so the girl in white sits at the edge of view; Off vs Wider. Then companions in a mission.
- Credit Lyall's WoLongFix (MIT) in the README at release (camera FOV location, Improve LOD).

## Build 97 (2026-12-09 late, xinput1_4.dll sha256 4891c54ce69baf530686472eec4d583abdf64f3f8fb8ed34708e8e6bbf482313)
- Build 96 plus Experimental > Edge pop-in fix (test), Off default, live, ini EdgeCam. On: after the mod builds the culling record, the game's own camera keeps the culling lens (headset width) instead of the flat game's, position and facing unchanged. For anything the game hides from its own camera (Steve: NPCs and torches popping at the sides of view).
- RigB: no visible change at the night camp (nothing popping there), no cost, no errors. Not verified as a fix.
- Lab probes inside, all off: ParamProbe, LightProbe/lightpass, ShaftProbe/shaftnow, hwbp.
- Steve to test: where things pop at the edges, turn your head with the row Off and On.
- Steve 2026-12-10: Vignette fixed. Edge row did nothing: companions still vanish at the edge, some archers invisible, Draw distance Max. RigB: camp NPCs stay drawn with the game camera facing the head or given a 150 deg lens, 30 to 70 deg head turn, both eyes (lab camwide 2/3, not on the menu). Cause not found. Asked Steve: Native vs Rebuilt where it happens, plus a Snapshot. The 2026-12-10 hang dump is the old 12-05 one, no new hang.

## Build 96 (2026-12-09, xinput1_4.dll sha256 f68545de5fcc935ab7e67b6986003b848af12b9b614fd0ffcde3ce80d6f22876)
- Build 95 plus General > Vignette (Off default / Game's), live, ini Vignette (0 Off, 1 Game's). Steve: wants the game's dark corners gone.
- The vignette is the game's own "limb darkening" (composite parameter LimbDarkenningLinFade, -1 = off), not the mod: the 1.0 public build (86) shows the same dark corners at Steve's night save. Hooks on its two per-frame setters (exe+1b65240 enable, exe+1b65d60 value) write -1 after the game's write while Off. Draw distance row untouched.
- Proven on RigB at Steve's night camp save, fake Pimax lens: edge / centre brightness 0.50 (Game's) -> 1.25 (Off), centre unchanged, back to 0.50 on Game's. Top-right sky 4 -> 75 of 255. Cost: none (GPU per draw 10.2-10.4 / 9.2-9.3 ms either way, 72 of 72 ticks).
- Menu rows 58 px apart (was 60): General and Performance now show all 7 rows without scrolling.
- Lab only: [Probe] ParamProbe=1 (logs shader parameter names found), lab `hwbp <hex>` / `hwbpoff` (hardware write watch, logs the writing code), `vigoff 0/1`.
- Steve to test: a dark area; General > Vignette Off vs Game's.

## Build 95 (2026-12-09, xinput1_4.dll sha256 71ee87b54060892b7c366b9238f68a81c40b1d93aec6169df8202fc0856b95e9, commit 6a55a76, on RigA 12:47 Eastern)
- Build 94 plus General > Draw distance (Game's / 1.5x / 2x default / 3x / Max), live, ini DrawDistance. Stretches the game's Model LOD High distances (character LOD and the per-object quality step exe+e09850, the spot Lyall's WoLongFix "Improve LOD" patches). Needs the game's Model LOD on High (Steve has High).
- Proven by counter: objects in the far step 14222 -> 1350 per 5 s at 2x, 54 at Max. Cost at 72 Hz +0.1 ms (2x), +0.25 ms (Max) per eye. No visible change at RigB's fort view (switches happen far away in fog): Steve checks in the headset.
- Not covered: frustum culling (already covers VR), lights and shadow distances (shadow capsule fix untouched). Lab probes lodplane / lodscale / CULLSTAT / QUALSTEP stay as lab commands ([Probe] CullProbe=1).
- Steve to test: in an open area with NPCs or enemies at a distance, General > Draw distance Game's vs 2x vs Max: less popping? any frame drops?

## Build 94 (2026-12-08, xinput1_4.dll sha256 31622922ec89810cd126959151fba0fd1e9ae47b64bd96d4a5e36705bc7c73c9)
- Steve: add 7 % more width to win back the sharpness the symmetric lens costs, on Pimax and Quest alike. Eye picture x1.07 wide while SymLens is on (ini SymGrow, default 1.07). Height unchanged. The new width starts with the launch (eye size from the headset at start).
- RigB (fake Pimax lens): Rebuilt GPU per draw 9.09 -> 9.53 ms (+0.44), native +0.45 ms per eye, 72.00 fps, sky still 0.00 deg between the eyes. RE_NOTES 2026-12-08 build 94.
- Preset: Steve's ini as it is (no SymLens or SymGrow keys = on, 1.07).

## Build 93 (2026-12-08, xinput1_4.dll sha256 49c10ff8857d470e73c1ce613a71159945aacdf671b14eb0ab4b2af887ac5af3, commit see git log)
- Steve, build 89 (Pimax): clouds and sky mismatched between the eyes. His snapshots: clouds drawn at the same screen spot in both eyes while the world carries the lens offset (about 314 eye pixels), so clouds sit beyond infinity. Cause: the game's sky pass uses the record's centred FOV, the Pimax and Quest lenses are off centre. RigB's centred null lens hid it.
- Fix: symmetric lens per eye (ini SymLens, default 1, lab `symlens`), like UEVR's projection override. Proven on RigB with fake Pimax and Quest 3 lenses (lab `fakelens`): sky shift between eyes 3.7 deg -> 0.00, sky difference 9-25 -> 0.2 of 255, native and Rebuilt. Cost +0.05 ms (noise). Sideways sharpness about 7 % lower on the Pimax (same pixel count). RE_NOTES 2026-12-08.
- Preset: Steve's ini as it is (SymLens not in it = On). No menu row.
- Builds 91 and 92 (lab only) are inside, both off. Mod repo commits not pushed (public repo, Steve's OK needed).

## Builds 91 and 92 (2026-12-06, lab only, not handed off; build 92 xinput1_4.dll sha256 69345e69c5751b9a...)
- Borrow plan step 4 (look match). Build 91: lab `lookprobe 0/1` (log LOOKPROBE). Build 92: lab `lookmatch 0/1`, paired B `lookmatchb`. Both off by default, no menu row.
- Result: the probe found drawn-eye pixels further from the eye's next drawn frame than held pixels, but the look part of it is small (no exposure offset between the eyes), and the look match did not move drawn-eye pixels clearly closer. Paired error mixed (+0.07 dB overall, better on still sky and branches, slightly worse on the character in spins). Step 4 closed with no change. RE_NOTES 2026-12-06 builds 91 and 92.
- RigA still has build 89. Evidence: evidence\WoLongVR about 0.2 GB after purge.
- Lab note: main.cpp's lab command else-if chain hit the compiler's nesting limit (C1061) in build 91; new lab commands go in their own `if` above it.

## Build 90 (2026-12-06, lab only, not handed off; xinput1_4.dll sha256 e3f770bd52ceea61...)
- Part A (Steve, borrow plan step 3): an ini with RbFilter=0 (the old Soft default) moves to Sharp once (ini key RbFilterV89=1 marks it done, log "SETTINGS Rebuilt sharpness: the old default Soft moved to Sharp (once)"). Proven on RigB: first launch migrated, second did not. Builds 88 to 90 pushed.
- Part B, edge texels follow their colour (closed depth pass, lab `rbedgecol 0/1`, paired B `rbedgecolb`): FAILED the lab test, step 3 closed with no change. No menu row, no ini key, always off. Numbers in RE_NOTES 2026-12-06 build 90.
- RigA still has build 89 (same behaviour for Steve).
- Evidence: evidence\WoLongVR 0.2 GB after purge; keep\ holds crops_up_w3.jpg (b88), p_up_w3_2_still_cmp.jpg and edge_fringe.jpg (b90).

## Build 89 (2026-12-06, on RigA, xinput1_4.dll sha256 0cf55d633924e625...)
- Evidence (2026-12-06 13:45, after purge 0): evidence\WoLongVR 0.2 GB, keep\ holds crops_up_w3.jpg. Rule: RULES.md "Cleaning up evidence" (purge when used).
- Steve on build 88 (RigA log 2026-12-06 13:31): no visible difference between Soft, Sharp and Sharper, but take Sharp as the standard since it costs nothing. His log shows build 88, the row switching (MENU Rebuilt sharpness lines at 74-81 s with Rebuilt Stereo on, 355 rebuilds per 5 s) and RbFilter=3 saved; DLSS Performance.
- Build 89: Rebuilt sharpness default Sharp (no RbFilter key = 3), help text updated, log line "SETTINGS Rebuilt sharpness ..." at load. Smoke on RigB with Steve's ini minus RbFilter: "SETTINGS Rebuilt sharpness Sharp (RbFilter 3)".

## Build 88 (2026-12-06, on RigA, xinput1_4.dll sha256 83e6b6563039a2e8...)
- Rebuilt Stereo borrow plan step 2: rebuild shader filter 3 (5-tap Catmull-Rom, the 9-tap without its corners, weights renormalised, clamped to the 2x2 texels; sky keeps nearest). Menu Experimental > Rebuilt sharpness: Soft (filter 0, bilinear, default) / Sharp (filter 3) / Sharper (filter 1, 9-tap). Live, ini [Settings] RbFilter (0, 3, 1), default Soft.
- Lab result (RE_NOTES 2026-12-06 build 88): Sharp lifts rebuilt detail from 0.72-0.83 of the drawn frames to 0.90-0.99, frame to frame wobble about 3x lower, error vs the real eye +0.01 dB on average, cost +0.01 ms (within noise). Sharper is no better than Sharp and costs about +0.2 ms.
- Ask Steve: compare Soft against Sharp while moving his head and turning (ground texture, branches, the character's edges). The default stays Soft until he picks.
- Lab scripts: tools/b88.sh (one launch), b88_score.py, b88_an.py, b88_crop.py.

## Build 87 (2026-12-06, lab only, not handed off)
- Rebuilt Stereo borrow plan step 1: log-only DLSS jitter probe (lab `jitprobe 0/1`, default 0) and lab `stereo 0/1`. Result: no split. The jitter index runs 1..25 (Balanced) or 1..73 (Ultra Performance), each eye steps through every entry in both modes, shares 50-53 % on both axes, means equal the Halton table's own bias. Probe costs nothing measurable. RE_NOTES 2026-12-06.
- Correction: the rebuilt eye's held picture is one tick old (only each eye's DLSS history is two ticks old). RE_NOTES fixed.
- RigA still has 1.0 (build 86).

## 1.0 (2026-12-05, released, xinput1_4.dll sha256 32660b96a2efea59..., zip WoLongVR-1.0.zip sha256 eb8e09acacfb8d3c...)
- Build 86 plus version "1.0" and a shorter Cutscene smoothing text. Steve said ship after build 85's two fixes.
- Steve, build 85 (Pimax then Quest 3): entry 2 still fast at the start; black blocks beside the cutscene screen on Quest.
- Fast start: the video parts inside entry 2 are stepped by the game's ticks (RigB: the mid video took 3.5 s at 72 ticks, 8.2 s at 30). While a scene is armed, a void keeps the scene's rate for up to 12 s from the void or the request; the XR loop then skips the TrueRate wait (CUTSCENE video inside a scene ... on/off). `evidence/WoLongVR/2026-12-05/b86/b86.log`.
- Black blocks: at an eye picture narrower than 16:9 (Quest 2688x2880) the game's UI draws solid black bars, 98 px each side, 93 % of the height; they sat over the cutscene screen. psHud3 drops solid black UI while the cutscene screen is up. RigB at Quest size (null driver render 2196x2353): `b86q/e2b.png` with bars, `b86r/e2b.png` without.
- HUD size default 200 % (Steve's Quest run). README: cover art, new menu pictures (`tools/docs_shots.sh`), Experimental tab, Rebuilt numbers (9.4 vs 17.0 ms a frame, build 54 measurement).
- Release stage `build/release/WoLongVR` (git-ignored); installer tested install and uninstall on a clean folder.

## Build 85 (2026-12-05, on RigA, sha256 1825ec7fe1ef15e7...)
- Steve, build 83: Theater entry 2 (second from top) starts on the screen, then escapes to 3D at full speed about 5 s in. Same in the campaign.
- Cause (RigB build 84 log): a 3.5 s full-screen video inside that scene made a void, and the void ended cutscene mode. The game does not write 30 again, so the in-engine part after it ran in 3D at 72.
- Fix: a void inside a scene only pauses the screen. When the void clears, the HUD decides: HUD over 30 % = gameplay, scene over; no HUD = the scene goes on. The HUD back for 1.5 s also ends it. RigB `evidence/WoLongVR/2026-12-05/b85/b85.log`: entry 2 on the screen 66 s to 103 s with the video break at 72 s ("the void cleared with no HUD: the cutscene goes on"), Theater list, then title, Continue, world at 72 in 3D ("void cleared onto gameplay (HUD 60%): cutscene over").
- Rebuilt edge margin retired: always Off, ini key ignored, menu row gone. Experimental is Cutscenes and Cutscene smoothing only.
- Boot hang mitigation: the focus code no longer uses AttachThreadInput and starts 3 s after VR starts ("FOCUS trying" logged before the call). The build 82 hang dump showed the main thread in the Steam overlay and Streamline with another thread waiting on their lock. Untested on RigA. If it hangs again, test with the Steam overlay off for Wo Long.
- Preset: Steve's ini as it is.

## Build 83 (2026-12-05, on RigA, sha256 f32d5d944856d164...)
- Cutscene smoothing (Experimental > Cutscene smoothing, default Motion, saved CutsceneSmoothing): on the cutscene screen the XR side keeps the last two game frames, block-matches quarter-size brightness (16 px blocks, +-48 px, 3x3 vector median), and draws an in-between picture every headset frame, one game frame late. Where the two frames disagree the nearer one in time is used. The XR loop no longer waits for a new pair while the smoothed screen is up (TrueRate kept everywhere else). RigB: 150 game frames and about 500 in-between pictures per 5 s (null driver runs about 100 Hz there). Dumps evidence/WoLongVR/2026-12-05/b83/trios.jpg (prev, mid, newest).
- Menu: Test tab retired. Experimental: Cutscenes (Screen default), Cutscene smoothing (Motion), Rebuilt edge margin. Fixed in code: Rebuilt motion Matched, outline Fill gaps, hair fill On. Ghost capture via lab `ghostarm 1` only. Navigation sound default 20 % (new installs).
- Lab: `cinsmooth 0/1/2`, `cindump <base>`, `ghostarm 0/1`.
- Preset: Steve's ini as it is (Native or Rebuilt as he likes, RbEdgeMargin 0, Cutscenes Screen).

## Build 82 (2026-12-05, on RigA)
- Steve, build 81: after Theater the world stayed on the cutscene screen at 30 fps; then a boot hang (black, not responding).
- Cause found on RigB: the game writes 30 to its rate once when a scene starts and never writes it back when Theater ends. Fix: a cutscene is armed only by a fresh write from the game, ends at the next void (menu, loading card, title, pause), and 30 asked during a video (void stays more than 3 s) is not a cutscene. RigB `evidence/WoLongVR/2026-12-05/b82b/b82b.log`: Theater entry 5 at 30 on the screen, scene end -> "RATE cutscene over", title, Continue, world at 72 in 3D (`s5.jpg`).
- Boot hang: Steve's log stops at "WATCHDOG no Present for 5.3 s: window thread at step 4" (same as build 77). Not reproduced on RigB. The watchdog now logs the window and tick threads' call stacks and writes WoLongVR_hang.dmp next to the log; riga_logs fetches it.
- Preset: same as build 81 (Rebuilt, outline Fill gaps, hair fill On, Ghost capture Off, Cutscenes Screen).

## Build 81 (2026-12-05, on RigA, sha256 ca9e9344fb555417...)
- Build 80 plus the ghosting thread's 74g9b (5cb23ab): the rebuilt eye reads the sky at the nearest texel (lab `rbsky`, default 2, no menu row); rebuilt sky detail 0.80 -> 1.00 of the real eye.
- RigB smoke with Steve's ini (Rebuilt): 72.00 fps, 360 ticks per 5 s, no watchdog line.
- Preset: same as build 80. Ask Steve: same sky detail in both eyes? Does the sky crawl when turning?

## Build 80 (2026-12-05, on RigA, sha256 7b7ec7f8fb155f20...)
- Build 79 plus the ghosting thread's 74g8 (a4b9f5d): Test > Rebuilt outline "Fill gaps" (new default), Test > "Ghost capture" (Off; Armed saves 8 frames of both eyes to vrlab_snaps after the right stick is held full for 0.5 s).
- RigB smoke with Steve's ini (Rebuilt): fort start, spins, 71.97 fps, 360 ticks per 5 s, no watchdog line.
- Preset: Rebuilt Stereo, outline Fill gaps, hair fill On, Ghost capture Off, World scale as Steve has it, General > Cutscenes Screen.

## Build 79 (2026-12-05, on RigA, sha256 939d18122f403e95...)
- Theater videos: full 72 Hz, no 3D screen under them (they no longer trigger cutscene mode).
- In-engine cutscenes: 16:9 screen in a black void.
- Preset: Rebuilt Stereo on, Rebuilt hair fill On, outline Character only, General > Cutscenes Screen.
- Open: sky mismatch between eyes (not reproduced standing still on RigB; likely DLSS history in Rebuilt while turning, with the ghosting thread); smooth 30 fps cutscenes (scene step not found yet).

## Build 77 presets
Test > Rebuilt hair fill: On. Test > Rebuilt outline: Character only. General > Cutscenes: Screen. Performance: Steve's saved choices.

**Now (2026-12-04, night):** build 76 on RigA (xinput1_4.dll sha256 e2a85416cba88178...). Fires and torches after Theater fixed (effect lists age out instead of a fixed 32). New General > Cutscenes: Screen (default) puts in-engine cutscenes on a screen in a black void at the HUD's place, 3D is build 75's way. See-through full screens (rest menu, level up) get the black void (VoidSoft 95 %), and the HUD panel stops tilting while the void or the cutscene screen is up. 72 fps 3D cutscenes need the scene clock, not found (RE_NOTES build 76). Cross-eyed shots not reproduced at RigB's lens.

## Build 76 presets
Performance tab: Steve's saved choices. General > Cutscenes: Screen (new default). Test > Rebuilt outline: Character only.

**Now (2026-12-04, late evening):** build 75 on RigA (xinput1_4.dll sha256 5a0396c6ed2adb68..., handed off 18:55 Eastern). Rebuilt Stereo draws the in-world HUD (NPC names, Rest prompt) once over black and once over white from the same draw (ini UiDual 1, lab `uidual`): prompt mismatch between eyes 0 to 5 px, was 35 to 80. In-engine cutscenes (game asks for 30 ticks) now run at the game's rate with alternate eye paused (ini CutsceneRate 1, lab `cinerate`): theater cutscene 73 s, same as flat. Theater videos (pre-rendered) still judder: they play at their own frame rate on the 72 Hz panel, no interpolation tried. Smoke 2026-12-04 at 72 Hz (evidence/WoLongVR/2026-12-04/b75/smoke.log): native 5 to 6 ms GPU per draw, Rebuilt 11 ms, no crash. Ghosting itself is in the separate ghosting thread (lock owner "ghost" in session_lock.json; this thread uses owner "phase2" via tools/lock.sh).

## Build 75 presets
Performance > Stereo, Rebuilt edge margin, DLSS, Rest screen filter: Steve's saved choices. Test > Rebuilt outline: Character only. UiDual and CutsceneRate on (ini, no menu row).

**Hair fill ready to merge (2026-12-05, lab build 74g6, sha256 02ad687c...):** branch claude/project-thread-gwd224 has origin/main 07f4bb3 merged plus Test > Rebuilt hair fill (On default, ini RbClose). Smoke clean (RE_NOTES 2026-12-05 74g6). Cost about 0.3 ms GPU per rebuild. Phase 2 merges it into build 77.

**Closed depth (2026-12-05, lab build 74g5, sha256 1a4a256e...):** Close pass for the rebuild only, lab `rbclose 2 8`, default off. Real Rebuilt spins: hair excess edge energy 0.33 to 0.23 (Ultra Perf.), 0.21 to 0.14 (Perf.); paired box -0.22 to -0.29 points; no outline growth, whole picture better, no GPU change seen (pass cost not verified). Fire strands still break up. Needs a Test row "Rebuilt hair fill" (ini RbClose) before Steve can try it. RE_NOTES 2026-12-05 closed depth.

**Ghost checks (2026-12-05, lab build 74g4, sha256 2207abbc...):** H3 refuted (each eye's DLSS matrix and vectors span its two ticks, drawn frames not softer than native, left equals right). H4 refuted (jitter sign changes at most 0.19 points). The hair breakup starts in the scene size depth (dithered hair), not in the colour fetch. RE_NOTES 2026-12-05.

**Ghost branch, 2026-12-05 late afternoon (74g9b, on build 79):** Steve's sky (one eye dithered, one smooth) is the rebuilt eye's bilinear sky fetch smoothing the dither while moving (rebuilt / drawn detail 0.80). Sky now fetched at the nearest texel (`rbsky 2`, default): detail 0.99 to 1.00 of the real eye, error unchanged (RE_NOTES "Steve's sky"). Lab only, no menu row. Lab build xinput1_4.dll sha256 014fba72157ca4dbb18d668f39f6ac89f40adfc8b79ef39b2103fbaeb69b2962 (tested); merged onto build 80 (only the version text differs) as "build 80 + ghost 74g9b", sha256 2bd060f778b990701f892e123b80c4c999bcaec0de26051bafe0f3e403786b69, not launched. For Phase 2 to merge and number. Headset question: does the sky's dither crawl while turning.

**Ghost branch, 2026-12-05 afternoon (74g8, on build 79):** Rebuilt outline default is now Fill gaps (outline 18) with its reach from the eye geometry, so no copy of the character at World scale 1, 2 or 3 (RE_NOTES "Fill gaps for every World scale"). Ghost capture row in the Test tab. Lab build xinput1_4.dll sha256 b4834d2c2777c1974e0156a2353a8642cd91bf6d4061ea8c2153eee724d9d84e. For Phase 2 to merge and number.

**Ghost branch, 2026-12-05 midday (74g7b):** Steve's whole-body silhouette is his World scale 3: the band beside the character that neither picture sees is three times wider, and the default fill (outline 2) copies the character into it. Reproduced on RigB with his ini (evidence ghost_ws). Test > Rebuilt outline gets "Fill gaps" (outline 18, Resolve2), which removes the copy (smear left). New Test row "Ghost capture" (Off / Armed, not saved): 8 shown pairs, both eyes, centre crop, JPEG to vrlab_snaps for riga_snaps. RE_NOTES 2026-12-05 "whole-body ghost found".

**Ghost branch (claude/project-thread-gwd224, 2026-12-04 late):** lab builds 74g1 to 74g3 for the character ghost in Rebuilt Stereo, not handed to RigA. Best lab build 74g3, xinput1_4.dll sha256 6477f60b192d554c6f056f2a21a5d465ab6e326e727715ec2c7a44db9efbea7c. Resolve2 (outline 18) and the matrix ring: no measurable change. Fringe rule (outline 66): 2 to 4 % less error in the character box at DLSS Performance and Ultra Performance, not a fix. The visible ghost is thin detail (hair, fur, spike tips, branches) breaking in the rebuilt frames. RE_NOTES 2026-12-04 ghost section. To adopt 66 the Test > Rebuilt outline row needs a new entry (merge with Phase 2's main.cpp: InsertUiCopy and the command parser overlap).

**Now (2026-12-04, evening):** build 74 on RigA. New Performance row "Rest screen filter" (Fast default, Game's): the rest screen's black and white filter is one full screen draw (pixel shader a7684d2416cff1a1) costing about 7 ms per eye at headset size; Fast leaves it out (RigB: rest screen 15.5 ms GPU per draw with it, 9.2 to 9.5 without, normal play 9.1). Test > Rebuilt outline default back to Character only (Steve, build 73: Full shimmers on branches). Full-speed spin scoring (rs 1.0): outline rules cut the off share in the character box from 7.9 % to 6.3 % (Character only) and 5.6 % (Full), ghost stays visible; Steve's call on what next (RE_NOTES). Release files from build 73 still drafted, not shipped.

## Build 74 presets
Performance > Stereo, Rebuilt edge margin, DLSS: Steve's saved choices. Performance > Rest screen filter: Fast (new, saved). Test > Rebuilt motion: Matched, Test > Rebuilt outline: Character only (not saved).


## Build 69 presets
Performance > Stereo and edge margin: Steve's saved choices. Test > Rebuilt motion: Matched (mode 5, not saved). Nothing else changed.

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
| Video cutscenes on a panel | Works (RigB 2026-12-04) | Videos are drawn in the UI plane, so they show on the HUD panel with the void around it (Theater, RE_NOTES). Steve to judge size in the headset |
| Works next to WoLongFix and ReShade | Applies | Proxy chain-loading |
| Load VR baseline settings, Load best VR performance buttons | Built (build 73) | Next launch; best performance about 3 % GPU at the fort |
| Rest screen speed | Built (build 74) | Performance > Rest screen filter, Fast leaves the game's B&W filter draw out: 15.5 to 9.3 ms GPU per draw in the rest screen |

Steve 2026-11-26: no frame-rate fallback ever (full tick rate, dropped frames like any game); he lowers settings and resolution himself to hold 72, and raises resolution again once rebuilt stereo (alternate eye with depth rebuild, Phase 3) is in.

### Performance ledger (RigB, 3628x3154 per eye, DLSS Balanced, 72 Hz null)
| Build | Pair time | GPU per pair | Note |
|---|---|---|---|
| 13 | 13.89 ms (72) | about 13.5 ms | gate build |

## LESSONS_LEARNED check
Read 2026-11-20. HDR: the game has an HDR option (greyed on RigB); the mod should log it and tell the game it is off (not built). Game speed and VSync entries: the game's rate and VSync are fixed by the mod (not built yet). Others: not reached.

## Next
Hand off build 3 when RigA is reachable (`lab.py WoLongVR handoff 3 ...`). Then loading speed, performance (GPU about 16 ms per eye pair), main pause tab bar, DLSS history per eye.
