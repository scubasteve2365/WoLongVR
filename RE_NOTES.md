# Wo Long VR: reverse engineering notes

Exe for everything below: `WoLong.exe` 1.0.26.0 (in-game "Version 1.305"), sha256 `43600c45ced5ca7e26f717a16dc2643105bb4132d89be2d20eb1205359e16fbb`, Steam build 22723098, RigB. Hooks and their signatures: `HOOK_MAP.md`. Evidence: `C:\VRLab\evidence\WoLongVR\2026-11-20\` on RigB.

## 2026-11-20: signature check and feasibility evening (probe 1, flat window, no OpenXR)

### Signature check
- `tools\sigcheck.py` on the analysis copy: 55 of 55 rows match exactly once (static).
- Live, in the game: the probe found all 13 signatures it uses exactly once, 375 ms after start (it waits until SteamStub has decrypted `.text`), and both signatures of FRAMECAM_CTOR, CAM_UPDATE and PRESENT agree. Log: `probe1_run.log`.

### Proxy
- The mod loads as `xinput1_4.dll` in the game folder: WoLong.exe imports XINPUT1_4 statically (by ordinal 2, 3, 4), it is not a KnownDLL, WoLongFix (dinput8) and ReShade (dxgi) don't use it, and the menu needs XInput anyway. Chain-loads `xinput1_4_chain.dll` if present. Verified live: the game loads it from its folder.

### Crash found and fixed
- FRAMECAM_CTOR (exe+1bc3ca0) takes **28 arguments**: rcx record, rdx allocator, r8 source camera, xmm3 a float, then 24 stack arguments (the callee reads up to its rsp+0x1c8). Probe 1 forwarded 22 and the game quit about 4 s in: access violation at exe+1bdafbb reading record +0x29d8, which the constructor fills from stack argument 24. Found with a vectored exception handler. With 28 the game runs. Hook it at the function start or at its one call site (exe+19fb8ea); both work.

### What the probe counted (title screen and gameplay, 60 fps)
| Counter | Per frame | Note |
|---|---|---|
| FRAMECAM_CTOR | 6.00 | six camera records a frame. Call 0 is the gameplay camera (FOV 50 degrees, aspect 1.78) |
| VIEW_BEGIN | 1.00 | |
| VIEWSETTING_RN | 1.00 | always camera slot 0 |
| Render node exe+198d340 (runs a subtree per slot in the list {0, 6} at exe+2763f70) | 0 | not in the active render graph |
| Render node exe+198d940 (runs a subtree for one slot) | 0 | not in the active render graph |
| Threads | | tick on a worker, constructor on several workers, view setting node and Present on the window thread |
- View data +0xe60 read 0 every frame: the mask is not there at the time read, or the offset is wrong. Not chased.

### Camera record (gameplay, read live)
- Units are centimetres: near 10, far 80000, camera about 485 from its target. A 6.4 cm eye gap is 6.4 units.
- Matrices are row-major for row vectors (translation in the fourth row). The view looks down -Z.
- Projection is reversed Z: m22 0.0001, m32 10.0012, m23 -1. Vertical FOV at +0x148 = 0.87266 rad (50 degrees), aspect +0x14c 1.77955. Flags +0x158 = 2 (near and far swapped).

### Camera moved (verified, flat)
- In the constructor hook, call 0: eye and target moved sideways along forward x up, CAM_UPDATE(cam, 1, 0), original constructor, then the source restored. Culling and drawing both follow (the whole picture moves, no pop-in seen).
- Pairs checked by `tools\eye_check.py` (motion blur off, world step 0):

| Eye gap | Vertical mean | Blocks exactly 0 | Horizontal median | Lower third / upper third |
|---|---|---|---|---|
| 6.4 cm | 0.000 px | 90 % | -7 px | -15.5 / -4.0 px |
| 40 cm | -0.042 px | 78 % | -25 px | -45 / -23.5 px |

  Near things shift left in the right eye, more than far ones: the right way round. Picture: `feasibility_eye_pairs.jpg` (top 6.4 cm, bottom 40 cm, left eye left).
- With the game's motion blur on, moved pictures smeared badly; with it off they are sharp. Motion vectors still come from the unmoved previous camera (VIEW_BEGIN reads it into [rbp+0x26f0] and exe+1a03370 builds the extras from it), so per-eye motion vectors will need the same move before DLSS per eye. Not a problem seen yet with motion blur off.
- Zero-difference control: **not passed to 0 pixels, and can't be on this path yet**: two plain shots 1 s apart already differ (mean 3.34 levels, 8.4 % over 8 levels: the banner and grass keep moving and DLSS jitters). Control on (matrices rebuilt, nothing moved) gave mean 3.49, 8.6 % over 8 levels: within that noise. A strict check needs a world that truly holds still (below).

### Second view in the same frame
- **Spare camera slot: does not draw.** Copying slot 0's record into slot 6 (moved 30 cm, frustum rebuilt) and setting the mask: VIEWSETTING_RN still ran once a frame on slot 0 only. The per-slot render nodes are not in the game's graph. No crash.
- **Held second pass (frame sequential, both eyes from one game tick): timing works.** Even frames left eye with the game step doubled, odd frames right eye with the step 0. At rate 144: 144.00 frames a second, game speed 1.0000 (dt sum), max frame gap 7.8 ms, 1920x1080 DLSS Balanced on RigB's 4090. Not checked: whether anything still moves on the held frame (see next point).
- **Something moves while the game step is 0.** With the app step and the frame context step at 0 every frame ("freeze"), the character and rocks hold still but the battle flag's banner and the grass keep swinging. So cloth or wind runs on another clock (probably the engine's own step, FRAME_LIMITER.dtmode, timer +0x18). On a held second pass this would make the banner differ between eyes. Open.
- Not tried: running the frame kick or the view task twice inside one engine frame. That needs Fable (which thread runs the render nodes, whether FRAME_KICK can run twice, where the render targets come from).

### Game speed at 72 (flat window, mod settings, game VSync off)
- The probe writes app +0x484 and +0x48c = 72: the game's own limiter then holds **72.00 fps** and its step is 1/72 (app +0x490 0.01389). Game seconds per real second from the step: 0.9998 to 1.0001 over 5 windows.
- Cross-check on the world: the character walking 3 s on the stick covered 1363 cm at 60, 1365 and 1349 cm at 72, 1373 cm at 120 (lab pad timing, about 2 % noise). So walking speed does not change with the rate.
- 120 and 144 hold too; 240 gave 239.96 fps (1080p): RigB's flat headroom.
- **Not yet in VR** (state 5, null driver at 72): due in build 1.

### Graphics menu (Settings > Graphics Settings, 4 pages)
| Page | Row | Choices seen | RigB now |
|---|---|---|---|
| 1 | Screen Brightness | sub page | |
| 1 | HDR, Adjust HDR | greyed out on RigB (no HDR display) | Disabled |
| 1 | Settings Type | Standard (preset) or Custom | Custom |
| 1 | Display Mode | Window, Fullscreen, Borderless | Borderless |
| 1 | Screen Resolution | sub page, greyed in Borderless | 1920x1080 |
| 2 | Resolution Scaling | sub page (Bilinear, FSR1, FSR2, XeSS, DLSS per the hook map) | DLSS |
| 2 | Mode | sub page (upscaler mode) | Balanced |
| 2 | Maximum FPS | 30, 60, 120 | 60 (the mod writes its own rate) |
| 3 | Shadow Quality, Shadow Render Distance | | Standard |
| 3 | Ambient Occlusion | Enabled, Disabled | Disabled |
| 3 | Textures Quality | | Standard |
| 3 | VSync | Enabled, Disabled | Disabled |
| 3 | Screen Space Reflection | Enabled, Disabled | Disabled |
| 3 | Subsurface Scattering | Enabled, Disabled | Enabled |
| 3 | Model LOD | | Standard |
| 4 | Volumetric Fog Resolution | | Standard |
| 4 | Volumetric Cloud Quality | only Low and High came up when stepping | Low |
| 4 | Motion Blur, Chromatic Aberration, Film Grain, Depth of Field, Lens Flare | Enabled, Disabled | all Disabled |
- No DLSS frame generation row (matches the hook map). No bloom row.
- **Trap:** with `config_type` MIDDLE (Settings Type Standard) the preset wins over the single effect keys in `graphics_option.json`: my edit to "OFF" was ignored until the rows were changed in the menu, which set `config_type` CUSTOM. The mod must set CUSTOM with the effects. File after the menu: `graphics_option_after_menu.json`.
- The game keeps running behind its pause menu (Settings tab), and has a separate Pause button.
- Not recorded yet: Camera Settings (camera shake?), Control Settings (key bindings, for the menu key).

### Offline
- Title: Press any button, then the menu's first choice continued the lab save straight into Mt. Dongshan ("Two Chivalrous Heroes", at a battle flag with Zhao Yun). No online prompt was seen on this route, and the probe logged **no network attempt** (connect, WSAConnect, getaddrinfo, GetAddrInfoW, gethostbyname all blocked except loopback). Steve, 2026-11-20: no firewall rule needed for this game.
- The game shows PlayStation button names with the lab's virtual Xbox pad. The lab pad disconnects between `lab.py pad` calls and the game often drops the first press: start each pad sequence with `wait:800`.

## 2026-11-20 (later): build 1 work, render twice in VR

Same exe. Steve chose the held second pass (afternoon), then Fable's second pass found the same-frame route; render twice is now the default (`Mode=1`), held pass is `Mode=0`.

### Render twice (Fable's RENDER_EXEC), verified
- Hook at the one call site of `RENDER_EXEC` (exe+18be944 -> exe+18d55b0, through a stub; callee untouched). Per packet: write the left eye into the frame camera record (view data +0x150[0]: eye, target, up, the eye's off-centre lens into +0xc0, `CAM_UPDATE(rec, 1, 0)`), call the executor, the same for the right eye, then restore the record.
- Culling: in `FRAMECAM_CTOR` the source camera gets the head pose between the eyes with a symmetric lens covering both eyes plus 5 percent, so draw lists cover both eyes.
- Flat, mod off-VR (`twice 0`): 144 presents a second, 72 ticks, game speed 0.9997 to 0.9999, no crash. `twice 30` shows the second draw moved, sharp.
- VR, SteamVR null driver (144 Hz display, reported period 6.94 ms, the per-app throttle did not change the rate): session state 5 at 3.4 s, eye pairs every frame (720 pairs and 720 XR frames per 5 s, 0 skipped, no slot never), submit at most 0.21 ms, xrEndFrame 0.16 ms average. Game rate set to the headset's 144, speed 1.0000.
- Stereo by script on the pair the headset gets (`eyes` dump of the shown ring slot, `vr1_L.bmp` / `vr1_R.bmp`, picture `vr1_pair.jpg`): vertical mean -0.009 px, 76 % of blocks exactly 0, horizontal median -9 px, lower third -23 px, upper third -3 px. Right way round.
- The game's back buffer is format 87 (B8G8R8A8_UNORM); the ring and the eye swapchains follow it (swapchain 91, BGRA sRGB).
- Mod menu: drawn into both eyes' projection images (Picture Steady) and seen in SteamVR's Headset Window (`hs_menu3.png`); menu texture dump `menu2_menu.png`. Insert opened it (`MENU opened (key 45)`). Blending fixed to premultiplied after that shot (ImGui output is premultiplied).
- `tools\headset_shot.py`: finds Wo Long's window by title (Rift Apart's version looked for its own window class and grabbed the game instead).

### Open
- **Render size**: images are the 1920x1080 back buffer; the null headset asks 4200x3652. Resolution table entry 3 rewritten to 2100x1826 and marked available about 1 s after start, json WINDOW + 3440x1440: the game loaded resolution index 5 (1920x1080), the back buffer stayed 1920x1080, and Screen Resolution is greyed in Windowed mode. Sent to Fable (third pass).
- **HUD** is in both eye images (at infinity). The game's 2D screens (title, notices) too. Sent to Fable (third pass): the 2D render nodes.
- DLSS history alternates between the eyes (Fable: the wrapper keeps current/previous view and projection in globals and rebuilds a symmetric projection). Not looked at yet.

### Eye size: verified (2026-11-20, after Fable's third pass)
- Entry id 1 of the resolution table gets the eye size; render, output **and window** ids point at it, app +0x928 = 1 asks the game to re-apply, and the swap chain's `ResizeBuffers` (vtable slot 13, hooked once the swap chain exists) is given the eye size. With only render and output ids changed, the renderer resized (renderer +0x5b0 = 1991x1731, 3432x2984 at DLSS Balanced) but the back buffer stayed the window size and the picture sat pillarboxed in a 1920x1080 area of the buffer; with the window id too, the picture fills the buffer. The game window then grows to about 3452x3027 (off the monitor's edge): the flat window is only a mirror, so this is accepted for now (`EyeSizeWindow=1`, lab ini; to become the default).
- A re-apply 0.6 s after VR started (SteamVR already running, during the game's first frames) crashed in ntdll. The mod now waits for 600 presents.
- `ResizeTarget` (slot 14) is ignored while VR runs.
- RigB at Steve's per-eye size, 3432x2984 (null recommends 4200x3652; Resolution 0.817), DLSS Balanced, null driver at 72 Hz (`tools\nullhz.py 72 0`; the per-app throttle had no effect): game 72 ticks and 144 draws a second (72 pairs), game speed 0.9997 to 1.0000, longest frame gap 15.7 ms, 0 skipped pairs, submit at most 0.11 ms. At 144 Hz the same size drew about 99 pairs a second. Stereo by script on the 72 Hz pair (`vr72_pair.jpg`): vertical -0.066 px, 76 % of blocks 0, lower third -8 px, upper -2 px.
- The null driver at 72 Hz runs xrWaitFrame about 100 times a second (it does not pace like a real headset; see TESTING.md).

### HUD split: not working yet
- Node list (top level plus nested, 308 node runs per draw): the output node `CHdrOutputRenderNode` (vtable exe+2935250) runs at position 306, followed by `CClearSceneRenderNode` and `CStaticScreenLayoutRenderNode`; a second layout node runs earlier, after `CCopyColorRenderTargetRenderNode`.
- UI-only draw with a vtable whitelist: `RT_CLEAR` found no bound target (stack index -1), then an access violation at exe+162fd62 (copy colour target).
- UI-only draw keeping positions from the output node (or one before it) on: access violation at exe+198d2d0 (check-skip block end with index -1): the list is nested, so skipping by position breaks open blocks.
- Three launches without progress: back to Fable with this evidence. Build 1 runs with `HudSplit=0` (the game's HUD in both eye pictures, at screen depth).

### HUD split after Fable's fourth pass (2026-11-20, RigB)
- Top-level run trace (RENDER_NODE_RUN, 308 runs per draw) ends: 302 output (exe+2935250), 303 clear scene, 304 layout (exe+29655b0), 305 copy colour target (exe+2955c08), 306 output again, 307 check-skip end. The device target stack index (+0x2034) reads 0 before and after every one of those top-level runs: pushes and pops happen inside containers.
- Keep list (containers, check-skip pairs, the clear and layout at 303/304, and the tail 305 to 307): 64 of 308 runs. The UI-only draw then faulted inside Streamline (`sl.common.dll` +0x455eb, 3.5 s after the list was built) and the game hung (log stopped, process alive).
- A re-apply of the eye size at 8 s (title loading) crashed in ntdll as at 0.6 s; the mod now waits 30 s and 600 presents.
- Three launches on the split without a working HUD picture. Build 1 candidate runs with `HudSplit=0`.

## 2026-11-20: Steve's build 1 run on RigA (14:13 to 14:16, Pimax Dream Air, RTX 5090, SteamVR 72 Hz)
Log `C:\VRLab\evidence\WoLongVR\2026-11-20\riga_20261120_143240_WoLongVR.log`, fpsVR `fpsvr\History_1795184012.json`.
- Steve: loading from black and into the world far too long; HUD in the eyes "frankly terrible", needs a proper fix; about 60 fps.
- Log: headset asks 3628x3156; GAMESET DLSS mode 1 (Quality), resolution option 1 (3440x1440), effects off; game 72 ticks a second at speed 1.000, but 120 draws (60 pairs) a second; GPU per draw left 8.8 to 9.1 ms, right 7.0 to 7.3 ms (max about 10.7): GPU-bound, about 16 ms a pair against 13.9 ms. fpsVR: 11012 frames, 1608 reprojected (15 %), 0 dropped.
- Eye size applied at 30 s (the mod's delay), device reset during loading; loading frames drawn twice at eye size.
- One RATE flip 72 -> 36 -> 72 at 30.4 s (period read during the reset): harmless, worth filtering.

### HUD probes after build 1 (2026-11-20, RigB, 3432x2984 eyes)
- Engine texture object: the D3D12 resource is at [texture +0x30] +0 (found by QueryInterface on pointers inside the object; the back buffer textures, format 87, 3432x2984). Engine texture size at +0x48/+0x4c.
- Two layout nodes run per draw: one with a target provider (node +0x128 set, mode bits 1, stack index 1: inside the scene) and the final one (no provider, mode 0, stack index 0: the back buffer). Renderer +0xd68 reads 3 (bit 6, the HDR UI plane, off).
- Skipping either or both layout nodes, or setting renderer +0xd68 bit 6: no visible change in gameplay, because **the gameplay HUD is not drawn at all at 3432x2984**. The game's pause menu at that size shows only its blurred background and its footer bar; the menu itself is missing. At 1920x1080 the HUD was there. Fits Fable's fourth pass: the UI fit code only handles 16:9 and wider.
- `uipair 3432 1930` (the current size pair exe+4141ec4/ec8 at 16:9) also shrinks the 3D viewport to the top 1930 rows: the pair is the output viewport too, not only the UI's.

### Correction: the HUD hides itself when idle (2026-11-20, later)
- The gameplay HUD fades out a while after loading when the player is idle and comes back on any action: after pressing RB at 16:9 with the window id left at 1920x1080, the morale number and health bar showed at the bottom (`act.jpg`). So "the gameplay HUD is not drawn at 3432x2984" (section above) is **withdrawn**: those shots were idle.
- What does hold: with the window id pointed at the eye entry (`EyeSizeWindow=1`), the game's pause menu shows only its blurred background and footer, at both 3432x2984 and 3432x1930 (16:9) (`w169m.jpg`, `sq.jpg`); with the window id left alone (1920x1080), the final picture fills only a 1920x1080 corner of the eye-size back buffer (`win8.jpg`). Neither setting gives a full eye picture with working menus yet.
- Lab: `mono 1` draws one picture per tick for both eyes (loading screen path) and showed the same.

## 2026-11-20 evening (RigB), window and menus
- Exception handler now logs module+offset return addresses from the stack. The ntdll write-to-0x18 crash during the eye-size re-apply happened once more at 30 s (window id left alone), not on the next launch: intermittent, cause not found.
- With the window id left alone, the back buffer engine texture is 3432x2984 (texture size fields), but the final picture is fitted into a 1920x1080 area. Device +0x27f0 holds 1920x1080 (another 3432x2984 pair at device +0x28b8 and +0x28d8), app +0x1d0 and app +0x920 too. Writing the eye size into device +0x27f0 live made the scene draw at eye size but clipped to 1920x1080; app +0x1d0 and +0x920: no change; a reset (+0x928) after that went back to a pillarboxed 1920x1080 area. Reporting the eye size from GetClientRect for the game's window (new `ClientSize` switch, default on, no visible effect): no change either.
- The pause menu's tabs and text are missing in these runs also with the window id left alone, in both eyes and in the flat window, and with one draw per tick (`mono 1`). They were there in the afternoon runs (`130522_gm1.png`, `130557_gm3.png`). Not explained yet.
- Lab tools: `tools\poke.py <app|ren|dev|exe>+<hex> <int>...` writes ints into the running game (lab only).

## 2026-11-21 (RigB): build 2
- **Pause menu "missing contents" was mostly a false alarm**: the main pause page's tab bar does not show (open), but the Settings pages draw fine with the window id at the eye size (`w1set2.jpg`). The earlier menu checks looked only at the main page.
- **Crash during the eye-size re-apply found to be a race with the game's state**: ntdll write to 0x18, stack exe+18ceec4 <- 162a8d2 <- 162084b <- 16213d1 (device reset path, inside the renderer's begin). It hit at 10 to 14 s on the title every time, and about 1 in 4 at 25 s (save loading). Build 1 had it too (Steve was lucky).
- **Fix: eye size at start.** The mod keeps the last eye size in the ini (`EyeW`, `EyeH`) and writes it into the table entry and ids right after the game's id setter (exe+7e7e30, found by `RES_OPTION_TO_ID`) runs in the option load at about 1.5 s, before the device exists. The device is created at the eye size; no reset. 3 of 3 launches clean, back buffer 4200x3652 at 4.5 s. A re-apply is only needed on a first run (no size saved) or after a size change; that path waits for 25 s, 600 presents and 300 steady 3D draws, and draws once per tick for 60 ticks after asking.
- **With the device created at the eye size, the game's UI lays out correctly in the square eye picture**: full HUD (health, morale, minimap, items) in both eyes (`b2g_pair.jpg`), loading screen text fits. The UI problems seen at 3432x2984 came from changing the size of a running game.
- Rate: the reported period at 72 Hz flips to 36 Hz on late frames; the mod now keeps the highest rate seen (never caps below the full rate).
- The "one draw when no new frame camera" loading heuristic also fired in gameplay and made eyes identical: off by default (`MonoLoading`).
- RigB at 4200x3652 per eye, 72 Hz null, DLSS Balanced: 60 pairs a second, GPU about 9.3 + 7.1 ms. Stereo by script vertical -0.066 px, near -45 px, far -6 px.
- Build 2 handed to RigA 2026-11-21 (xinput1_4.dll sha256 e03c9c97...4c6f, plus WoLongVR.ini with EyeW 3628, EyeH 3156 from Steve's build 1 log and BaselineDone=1).
- Lab probe (`events 1`): hooks on ID3D12GraphicsCommandList::BeginEvent (slot 57) and SetMarker (56), installed from a list made on the game's device: no labels at all in gameplay. The engine does not mark its passes in D3D12; that route to the UI pass is closed.

## 2026-11-21 (RigB): build 3, HUD on its own panel
Exe 1.0.26.0, sha256 43600c45...6fbb. Hook map fifth pass (device command stream, callback opcode 0x71).
- Right before the final layout node of each eye draw (CStaticScreenLayoutRenderNode after CHdrOutputRenderNode), the mod writes 0x5d + 0x71 (fn, arg) into the stream at device +0x25d0 (end +0x25c8, needs 256 bytes free). On the command thread the callback gets {list, ctx}; target = [ctx+0x18] + [ctx+0x24]*0x268, +0x10 tex, tex+0x10 ID3D12Resource, tex+0x18 pointer to its state dword. Verified live: 1440 callbacks per 5 s at 72 Hz, 0 failed.
- Callback 1 copies the 3D picture to the mod's texture and clears the target with the mod's own RTV (the engine RT_CLEAR from the node hook broke DLSS: null call crash). The UI then draws alone. Callback 2 (arg | 0x100, after the node) copies the UI out (left eye only) and puts the 3D picture back, so the rest of the frame is normal.
- The engine's UI leaves alpha 0: HUD coverage is taken from the brightest channel (premultiplied). Verified in dumps `evidence\WoLongVR\2026-11-21\hq1_*.jpg`: eyes clean, HUD alone.
- Eye copies must be made at IDXGISwapChain::Present (vt 8): at the game's present function entry they were one tick late (that function executes the frame's commands itself).
- Split on from the first frames crashed at about 5 s in both picture modes (nvwgf2umx.dll on the XR thread, then WoLong.exe+162fd62). Turned on later it runs fine. Now armed after 600 presents and 120 draws in a row with a 3D camera (about 13 s); before that the HUD is in the eyes. Cause not found; the clear also now skips targets without ALLOW_RENDER_TARGET.
- AFTER_NODE hook installed only for the old UI-only draw (HudSplit), not needed for the panel.
- 4 launches stable (3 Auto = Panel/quad, 1 Steady), stereo vertical 0.017 px. xinput1_4.dll sha256 7e993b5451386ac48cee22cffe1598dcf9c3824c7722d17193d327e24fd14af7, commit bc7ea55.
- Hand-off to RigA failed: `\STEVE-OFFICE\VRDrop` not reachable (RigA off or offline), 2026-11-21.
- Black headset at start (Steve's "long black screen"): the eye target size was only set after the re-apply guard (25 s and 300 steady 3D draws), even when the size had been written at start, so no eye ring and no picture until then. Now set first when the last run's size is known: ring at 4.6 s (was 25 s). First run with no size in the ini keeps the old order (ring at 25 s, once). Loading itself: VR and flat logs show the same timeline to the world on RigB (1 s hitches at the same points); the loading screen still builds a frame camera, so it is not visible as "no 3D". dll sha256 98243b69...feff.

## 2026-11-23 (RigB): build 4, Steve's build 3 report
Exe 1.0.26.0, sha256 43600c45...6fbb. Steve (Pimax, RigA, build 3): HUD panel and no black start good; flicker on the main menu; HUD semi-transparent; per-eye sky and lighting differences; head turns make the camera orbit. His log: `evidence\WoLongVR\2026-11-23\riga_20261123_144956_WoLongVR.log` (about 60 pairs a second at 3628x3156, no crash).
- **Orbit, cause found and fixed.** In render twice the frame camera record holds the culling camera, which already has the head pose applied (FRAMECAM_CTOR). HeadCamera started from that record and applied the head pose again: double turn and double move. Lab `fakeyaw 30` gave a 60 degree view turn (source forward vs left eye forward, CAM dumps). Fix: the game's own eye/target/up (source record +0x10..+0x3c, before the culling camera) is kept per record and the eye cameras start from it; now 30 gives 30. Never seen on RigB before because the null headset never turns or moves. Ini `EyeFromGame` (default 1), lab `fromgame`.
- Record FOV +0x148 and aspect +0x14c kept the game's 50 degrees / 1.15 while +0xc0 held the 90 x 90 eye lens (EYEDUMP). Streamline builds its projection from these fields (HOOK_MAP second pass), and so may other passes. Now they carry the nearest symmetric lens of each eye. Ini `LensFields`.
- HUD coverage: the left eye's UI is drawn over black, the right eye's over white; coverage = 1 - (W - B) in stored values, colour B / coverage, then to linear and premultiplied (psHud2). Intro card and HUD now opaque in the headset window (`hs_b4s.jpg`, `hs_b4w.jpg`). Caveat: UI elements placed per eye in the world (lock-on marks, enemy bars) differ between the eyes and will not be exact. Ini `HudWhite`.
- Sticky HUD: a HUD saved within the last 8 eye draws is sent again rather than none (build 3 dropped it whenever the copy was late: likely the menu flicker). PATHS log: 0 pairs without HUD after the split is armed.
- Views lag: eye copy at Present is 0 draws behind on RigB; each copy is still sent with its own draw's views.
- Per-eye sky and lighting: not reproduced in RigB dumps; likely DLSS history shared by the eyes (later phase) or the FOV fields above.

## 2026-11-23 (RigB): build 5, Steve's build 4 report
Steve (build 4): world steadier; rubber banding when the camera moves with the stick or the character moves; main menu still flickers; can't reach the game's DLSS setting in VR.
- His log `evidence\WoLongVR\2026-11-23\riga_20261123_164107_WoLongVR.log`: game 72 ticks a second, 60 pairs a second (300 per 5 s), 60 of 360 headset frames with no new picture; GPU per pair about 16 ms (left 13.8, right 2.4 as timed) on DLSS Quality at 3628x3156. GPU-bound: one tick in six never reaches the headset, a judder in all motion.
- Desktop Present: the game already asks sync interval 0 (FLIP_DISCARD, 3 buffers, no tearing flag). RigB at 1596x1388 and 90 Hz drew 180 frames a second: no monitor cap.
- Build 5: mod menu DLSS row (Game's setting, Quality, Balanced default, Performance, Ultra Performance), written into graphics_option.json `dlss_parameters_mode` at every launch (tokens from the exe: QUALITY, BALANCED, PERFORMANCE, ULTRA_PERFORMANCE). Verified: GAMESET dlss mode 3 after `Dlss=3`. RigB 3628x3154 Performance: 72 pairs, GPU about 12.4 ms a pair.
- Eye size: a new size (headset or Resolution change) is no longer forced early in a launch: that hung the game at 8 s (RigB, 1600x1392 start, 1596x1388 target). Forcing it later blacked the headset (eye ring kept the old size). It now starts with the next launch.
- Still open, and the likely cause of the menu flicker, per-eye lighting and part of the rubber banding: temporal history shared by the eyes. Render twice draws left then right with the same view object, so DLSS (one viewport), its camera globals (exe+41394b0.., shifted every draw) and the game's own previous-frame data see left, right, left. Needs per-eye DLSS viewports and per-eye previous camera for motion vectors.
- RigB note: today the game uses Steam save folder 242422380 (not 647088516 as before), and the camera at that save is stuck looking straight down, also with VR=0. Not the mod.

## 2026-11-24 (RigB): build 6, history per eye (sixth pass) and the mouse camera
Exe 1.0.26.0, sha256 43600c45...6fbb. Sigcheck 123 of 123.
- Per-eye history as the sixth pass recipe (`mod\src\hist.inc`, ini `Hist`, lab `hist <bits>`): 1 Streamline calls taken over in the wrapper (exe+417c5e0 +0x518/+0x528/+0x530/+0x550/+0x588), constants and evaluate on viewport 1 (left) or 2 (right) by an own 0x71 command at each eye draw's start; tags, options and frees go to 0, 1 and 2; DLSS state set back to 1 once so the eye viewports get tags. 2 DLSS camera globals (exe+41394b0, exe+4139530) saved and put back per eye. 4 view data previous cameras A/B (+0x870, +0x9c0) written per eye, clean. 8 DLSS jitter index (RENDER_EXEC's renderer +0xd98) and draw counter exe+414c2b8 put back before the right draw.
- Verified live: constants and evaluates split evenly, vp1 310 vp2 310 per 5 s, vp0 0; tags 2 at start; no crash in 4 launches; stereo vertical -0.004 and 0.011 px.
- Flicker, static scene, left eye frame to frame (mean abs, 0-255): Hist 0: 4.66, 4.54; Hist 15: 3.33, 3.18. L-R brightness: about -0.25 either way (no exposure difference seen on RigB). Pan with the right stick: Hist 0 smears grass and cloth, Hist 15 sharp (`evidence\WoLongVR\2026-11-24\pan0.jpg`, `pan15.jpg`).
- **Mouse camera:** the game warps the cursor to its window centre and reads the offset. With the window at eye size (4220x3695 on RigB's 1920x1080) the centre is off screen, the cursor is clamped to the corner, and the game reads a constant mouse move: the camera spun and pitched to its limit, in VR and flat (this, not the save, was the RigB "top-down camera"). Fix: SetCursorPos/GetCursorPos hooks report the cursor where the game put it plus the real movement (ini `CursorFix`). Camera steady after. Steve's 3440x1440 monitor with a 3628x3156 window has the same problem (centre below the screen), so it may have fed his camera trouble.

## 2026-11-24 evening (RigB): Steve's build 6 report, build 7 diagnostics
Steve (build 6): no change felt; main menu still flickers; rubber banding still there.
- His log `evidence\WoLongVR\2026-11-24\riga_20261124_151757_WoLongVR.log`: DLSS Balanced active, per-eye history working (vp1 300 vp2 301 per 5 s), but still exactly 60 pairs a second against 72 ticks (60 of 360 headset frames with no new picture), GPU about 8.7 + 7.3 ms a pair. Balanced barely changed the GPU time from Quality (16.0 vs 16.2 ms). Cursor fix active (CURSOR lines). He set DLSS to Performance in the menu at the end (next launch).
- RigB at his eye size (3628x3154), Balanced, 72 Hz: 72 pairs, GPU 7.4 + 6.2 ms, CPU per eye draw 2.5 and 2.1 ms, pair to pair 13.9 ms. So RigB keeps up and RigA does not: his game settings (resolution option 3440x1440, quality rows) are likely heavier than RigB's NORMAL ones. Not verified: his graphics_option.json is not in the logs.
- Flicker hunt on RigB: 12 consecutive shown pairs at the main menu (`eyesn`) are steady (0.1 mean change frame to frame); HUD drawn with both pictures in every XR frame (HUDPATH). The "A/B flicker" first measured was the flat game window (it shows the last eye drawn, left and right in turn), not the headset. Headset flicker not reproduced on RigB.
- Build 7 = build 6 plus CPU timing lines, HUDPATH counts and `eyesn`, to tell whether RigA is CPU- or GPU-bound.

## 2026-11-24 night (RigB): build 9, the rubber band found, GPU culling off
Steve (build 6/7): rubber band is not frame rate; main menu scenery objects blink on and off. Seventh pass (HOOK_MAP "Seventh pass", sigcheck 141/141).
- **Rubber band, cause found and fixed.** Lab `yawlog`: game camera yaw per drawn pair while the right stick is held went -0.27, -0.33, +0.60, -0.27, -0.33, +0.60 (a step back every third pair). The eye draw looked up its record's game camera and head views in a ring of 8 by record pointer, first match in array order; the records are reused, so on some ticks a stale entry was taken. Now newest first: steps -0.03, -0.08, ... -0.73, smooth and one way. The head views came from the same lookup, so head motion was affected too.
- **GPU occlusion culling off in VR** (seventh pass off path: `GPUCULL_UPDATE.call` exe+7e4353 called with r8b = 1; ini `GpuCull` 0, lab `gpucull`). At the main menu the enable byte exe+2f609c0 was 1 with the game's setting (culling live), 0 with the switch. Pair time on RigB unchanged (13.9 ms, GPU 7.5 + 6.1). Blinking itself not reproduced on RigB (static head, GPU keeping up).
- Packet byte +0x256: 0 in every draw seen (720 of 720).
- Stereo vertical -0.003 px. 3 launches, no crash.

## 2026-11-25 (RigB): build 10, black void behind cards, snapshot button
Steve (build 9): main menu flicker and rubber band gone. Next: the world behind the region/story card after Continue flickers (wants a black void); light sources (fires, torches) and some shading differ per eye: wants a snapshot button.
- Behind the card after Continue, RigB dumps show first a near-empty staging scene (a character in a void), then the loaded world, while the card is up (`evidence\WoLongVR\2026-11-25\ld_grid.jpg`).
- Void: the HUD pictures are drawn into a 64x64 target each fresh pair and read back a frame later; coverage = share of texels with alpha over 0.9. Over 65% (three checks in a row) the eye images are cleared to black, back under 45%. Log `VOID on/off`, coverage in the HUDPATH line. RigB: title logos 100% (on), main menu 35-37% (off), card after Continue 100% (on), gameplay 0%. Ini `VoidBehindCards`, lab `void`.
- Snapshot: mod menu General, Snapshot, 3 s delay; the shown pair side by side at half size (3628x1577 from 3628x3154 eyes), JPEG by WIC on a worker thread, `vrlab_snaps\WoLongVR_<date>_<time>.jpg` in the game folder plus `index.txt` for `lab.py WoLongVR riga_snaps`. Verified on RigB. Lab `snap`.

## 2026-11-25 (RigB): build 11, Steve's 60 pairs found (desktop window), snapshots
Steve (build 10): 9 snapshots (`evidence\WoLongVR\2026-11-25\riga_20261125_085537_vrlab_snaps_*.jpg`): fires and torches much smaller and dimmer in the left eye (081816, 081822); whole-picture brightness L vs R differs up to 5 levels (082000: 95.6 vs 91.1, 082046: 87.8 vs 82.2), likely auto exposure. Sent to Fable (eighth pass: particles per draw, eye adaptation history, other per-draw light state).
- **60 pairs a second explained**: his log `riga_20261125_085549_WoLongVR.log`: CPU pair to pair exactly 16.66 ms, DXGI Present 6.7 ms per call, left exec 14.5 ms (waiting). Two Presents per tick on a 120 Hz monitor: the flip-model window without tearing blocks at the monitor rate (2 x 60 = 120). RigB's monitor never blocked (180 presents a second at 90 Hz with or without tearing), so not reproducible here.
- Skipping the left eye's Present (FreePresent 3, lab only) crashed in sl.common.dll 3 s after the HUD split armed: Streamline needs every Present.
- Build 11: the swap chain is made with ALLOW_TEARING (IDXGIFactory CreateSwapChain hook, vtable slot 10; slot 15 also hooked) and ResizeBuffers keeps the flag; Present gets ALLOW_TEARING with sync 0. RigB: swap chain flags 0x802, no errors, 180 frames a second at 90 Hz, stereo vertical 0.066 px. Effect on RigA's block: not verified.

## 2026-11-25 (RigB): build 12, eighth pass fixes
Eighth pass (HOOK_MAP "Eighth pass", commit f9921cf, sigcheck 160/160). Build 12, ini `Fix8` (lab `fix8`), all on by default:
- 1 Effect list lock: begin/end call sites (exe+1bc58c3, exe+1bc5f52, exe+1bc5922, exe+1bc5fba) take a timed mutex; the window thread holds it from before the left RENDER_EXEC to after the right one, letting a waiting build go first. RigB: 720 begins per 5 s, 0 to 158 of them arrive during a pair and now wait, 0 timeouts, pair time unchanged (13.9 ms).
- 2 Exposure: EXPO_WRITEBACK.call (exe+1c7a390) returns 0 in the left eye: history written once per tick, by the right eye.
- 4 Volumetric fog: fog object (+0xaa8 of the node with vtable exe+29353a0) +0x60/+0x68 swapped back after the left eye.
- 8 Hair: HAIR_STEP.call (exe+198f672) gets dt 0 in the right eye.
- RigB A/B (static scene with fire, not GPU-bound): L-R mean brightness -0.2 and bright-pixel share within 0.01% either way: RigB never showed the mismatch, so the effect is not verified here; it needs Steve's snapshots. Stereo vertical 0.052 px, 2 launches, no crash.

## 2026-11-26 (RigB): build 13, effects per eye, HUD at 16:9
Steve (build 12): performance good; fires, torches and the save-pole light still off, "offset in each eye, neither in the right place"; HUD slightly stretched vertically. Snapshots `evidence\WoLongVR\2026-11-25\riga_20261125_193734_*`.
- Fires had zero disparity: in a title-screen pair the flame sat on the same pixels in both eyes while the pole next to it moved 25 px (`evidence\WoLongVR\2026-11-26\fc0.jpg`). Ninth pass (HOOK_MAP "Ninth pass", d26d57d): effect quads are world space and drawn with the camera stored in the display list entry (+0xf0, a 0x150-byte body like record +0x10), made once per tick from the culling camera. Build 13: lists remembered at the begin hook (rcx), and before each eye's draw the eye's record +0x10..+0x160 is copied over [list+0x50] + [list+0x4c]*0x2a0 + 0xf0 (Fix8 bit 16, lock held). After: flame moves with the pole (`fc13.jpg`). 3 to 15 lists, about 2000 writes per 5 s.
- HUD stretch: the game lays its UI out at 16:9 and stretches it over the eye target. In the HUD picture the compass is 300 x 475 px (1.58 tall), round in a flat 16:9 shot (`hw_hudcrop.png`, `flat_hudcrop.png`). The HUD panel is now drawn at 16:9 (quad and Steady) instead of the target's 1.15.
- Not checked: Fable's caveat that one helper (exe+15c3500 via exe+1607530) rebuilds a symmetric projection from FOV and aspect: if flames sit slightly off toward the picture edges, that is it.

## 2026-11-26 (RigB): build 14, shadows and clouds
Steve (build 13): fires and torches good; gate passed. Left: shadows change while walking, sky a little off (`riga_20261125_212251_*`). Sky crop: left eye flat grey, right shows cloud structure (`evidence\WoLongVR\2026-11-26\sky_crop.jpg`).
- Tenth pass (HOOK_MAP "Tenth pass", 50a8a2e): shadow cascades fitted once per tick on the update side (exe+1bbc960 per camera slot) into one shared mapper read at draw time: a refit between the two draws gives the eyes different shadows. Build 14: SHADOW_FIT.call (exe+19fc878) under the pair lock (Fix8 bit 32). RigB (not GPU-bound even at 4200x3652 bilinear): 2160 fits per 5 s, 0 inside a pair, so not reproducible here; no timeouts, pair time 13.89 ms.
- Clouds: one shared VC reprojection history (Bayer + reprojection), stepping not found. Game option volumetric_cloud OFF keeps a painted sky that looks fine (`cl_cmp.jpg`: LOW left, OFF right). Build 14 sets volumetric_cloud OFF in graphics_option.json every launch (ini CloudsOff, default 1).
- Stereo vertical 0.024 px, no crash.

## 2026-11-26 (RigB): Phase 2, game speed at every rate
Steve 2026-11-26: rates up to 120 Hz only. Null driver set with tools\nullhz.py (SteamVR restarted each time), 1596x1388 eyes, in the world, 4 x 5 s windows each:
| Rate | Settings | Game s per real s | Ticks per 5 s |
|---|---|---|---|
| 90 | mod's | 0.9996 to 1.0004 | 450 |
| 120 | mod's | 0.9996 to 1.0005 | 600 |
| 120 | game's VSync on, fps 60 at start (fresh launch) | 0.9999 to 1.0000 | 600 (GAMESET: the game's VSync was on: turned off) |
| 72 | same game defaults | 0.9996 to 1.0004 | 360 |
72 with the mod's settings passed in Phase 1. All within 0.98 to 1.02.

## 2026-11-26 (RigB): build 15, Phase 2 rows: Picture, World scale, Decoupled pitch
- OpenXR start failures: already in from the Trine 5 port (runtime manifest and add-on logging, -32 retry without add-ons, VR DID NOT START in the menu). The -32 and no-runtime paths are not verified live on RigB.
- Picture row (Auto / Steady / Panel), live: applied on the XR thread at the next frame. Ini `Picture` in [Settings] (falls back to [Probe]). RigB: `Picture=1` gave Steady (projection).
- World scale row (50% to 300%, live): eye offsets and head movement are divided by it. RigB: left eye offset 3.08 game units at 100%, 1.58 at 200%.
- Decoupled pitch row (default On per Steve), live: the eye cameras use the game camera's yaw only, world up (y). RigB with the camera pitched up: source target 251 units above the eye, left eye camera level (up 0,1,0); with Off the eye follows the pitch.
- Cost: none of the three adds per-frame work beyond a few multiplies in HeadCamera; pair time unchanged (13.89 ms).
- Open from Steve: in HUD Follows-head mode, bow arrows do not follow the reticle (the reticle sits at the HUD centre, the arrow follows the game camera). Decoupled pitch adds the same mismatch for pitch when aiming up or down.

## 2026-11-26 (RigB): build 16, navigation sound and HUD follows aim
- Navigation sound: generated tones (no game audio) through PlaySound from memory, asynchronous: move, change, tab, open, close; menu row "Navigation sound" 0 (Off) to 100%, default 40%. Menu open, moves, close on RigB: no errors. Not heard (RigB has no listener): not verified by ear.
- HUD follows aim (HUD tab, default On): with Fixed HUD and Decoupled pitch the HUD panel is tilted by the game camera's pitch (asin of its forward y), so the panel centre (bow reticle) stays on the aim line. RigB Steady headset window: HUD moved up with the camera pitched up (`evidence\WoLongVR\2026-11-26\aim_cmp.jpg`). In Follows-head mode the reticle cannot match the aim (explained in the row).
- Effect camera writes now skip entries that are not writable (8 caught access violations at 52 s while a level loaded on RigB with build 15).

## 2026-11-26 (RigB): build 17, head aiming (Follows head HUD)
Steve 2026-11-26: Fixed HUD = reticle where the arrow goes (build 16); Follows head = head aiming. Eleventh pass (HOOK_MAP "Eleventh pass", 0609d14): aim camera mode yaw +0x168, pitch +0x16c (radians), input step AIM_INPUT.call (exe+4b5668 -> exe+4b6860) once per tick while aiming.
- Build 17: with HUD Follows head, before the aim input step the head's yaw and pitch change since the last tick is added to the aim mode's yaw and pitch (not on the first tick of an aim, when the game blends to its own targets). The eye cameras turn the game camera's yaw back by the head yaw used since the aim began (`g_aimComp`), so the world does not turn twice. Log `HEADAIM` (aim ticks, yaw taken back). Signs: ini `HeadAimYawSign`, `HeadAimPitchSign` (+1), lab `aimsign`.
- **Not verified live**: the RigB save could not enter aim mode (LT, LB, RT, RB, LB+RB, Y, LB+Y, LB+X tried: 0 aim ticks), so the yaw and pitch signs and whether the arrow follows the camera are untested. Hook in place, no crash.

## 2026-11-26 (RigB): build 18, slow motion found and fixed; world scale flipped
Steve (build 17): slow-motion feel while fpsVR looked right; World scale backwards. His log `evidence\WoLongVR\2026-11-26\riga_20261126_080022_WoLongVR.log`: ticks per 5 s fell from 360 to 244-322, game speed 0.68 to 0.90, ticks equal to pairs (pair time about 16 ms, GPU-bound); shadow fits "inside a pair" about 300 per 5 s.
- Cause: the eighth/tenth-pass locks (Fix8 bits 1 and 32) make the update side wait for the pair. When the pair is slower than a tick, every shadow fit waits and the game ticks once per pair: slow motion. Reproduced on RigB at 120 Hz null with 4200x3652 eyes (110 pairs a second): Fix8 63 gave 278 ticks per 5 s, speed 0.463; Fix8 30 gave 600 ticks, speed 0.9995.
- Build 18: bits 1 and 32 off by default (Fix8 30). Rule kept for later: never make the game's update wait on the render. Shadows and effect lists may again differ between the eyes on ticks where the update lands inside a pair (only when the pair is slower than a tick); a fix that copies the state for the right eye instead of blocking is the next step if Steve sees it.
- World scale flipped (Steve): a larger value makes the world smaller (eye offsets times the scale).
- "HUD follows aim" row removed (Steve: no setting): Fixed HUD always keeps the reticle on the aim line; Follows head = head aiming.
- Stereo vertical check passed on the 120 Hz run, no crash.
- Steve 2026-11-26 on shadows: not a per-eye mismatch, but a hard shadow cut-off line that moves with his character ("inverse flashlight casting shadows"). RigB A/B at the spawn spot with shadow_distance NORMAL vs HIGH (`evidence\WoLongVR\2026-11-26\sd_cmp.jpg`): no visible line either way. Asked Steve for snapshots of the line. Leads: shadow range or cascade fit sized for the flat 50 degree view (tenth pass: fit source camera not traced).
- Steve (build 18): full speed back, but an "unsettled movement instability". His log `riga_20261126_090531_WoLongVR.log`: the headset now asks 4056x3528 per eye (was 3628x3156), GPU about 18 ms a pair, about 52 pairs a second against 360 ticks per 5 s (speed 1.00). So: below rate, ticks not shown = judder (with the update locks it was smooth but slow). Advised Resolution 90% or SteamVR resolution back. Shadow and effect-list builds now land inside a pair 1674 of 2166 and 568 of 722 times per 5 s.

## 2026-11-26 (RigB): build 19, tick rate follows the GPU
Steve: slowing the game must never be the fallback; when the GPU can't hold the rate, drop frames like any game.
- Build 19 (ini FollowGpu, lab `followgpu`): the game rate (app +0x484/+0x48c, time step 1/rate) follows the pairs per second the GPU can draw, from a smoothed GPU ms per pair (left + right): rate = 1000 / pair ms, held at the headset rate when within one frame of it, down at once when 2 or more below, up after 1 s. Every tick is drawn once, game speed stays 1.0, the headset reprojects in between.
- RigB 120 Hz null, 4200x3652 eyes (GPU about 18.7 ms a pair): rate 45 to 49, ticks equal pairs (235 ticks, 470 frames per 5 s), speed 0.9997 to 1.0010.
- RigB 72 Hz null, 3628x3154 (GPU about 13.6 ms): settles at 72 (360 ticks per 5 s, speed 1.0000), dips to 64-69 in heavier moments; 11 rate changes in 100 s. Stereo vertical 0.015 px, no crash.

## 2026-11-26 (RigB): build 20, even-beat fallback
Steve (build 19): fpsVR showed 72 but the world twitched, a subtle pulsing even sitting still and turning the head. His log `riga_20261126_134941_WoLongVR.log`: eyes 4056x3528, about 50 to 55 pairs a second, XR frames with no new picture about 100 of 360 per 5 s, game rate changed 66 times in 2 minutes (51 to 72), some ticks still not drawn (ticks 283, pairs 255). fpsVR's 72 is the compositor; the game delivered an uneven 50-55.
- Build 20: the rate follows the GPU in steps of the headset rate divided by 1, 2, 3 or 4 only (down after 0.7 s over budget, up after 3 s under 90% of the next step's budget). Each picture is shown the same number of times: an even beat at full game speed.
- RigB 120 Hz null, 4200x3652 (GPU about 18 ms): settled at 1/3 (40), ticks 200 = pairs 200 per 5 s, speed 0.999 to 1.000. Stereo vertical check passed, no crash. For Steve at 72 Hz the same GPU load means 1/2 (36).

## 2026-11-26 (RigB): build 21, where the pair time goes
Steve: no fallback to a lower rate; fpsVR shows 72 for other games; the GPU did not look fully loaded. Build 21: FollowGpu off by default (back to build 18 behaviour: full tick rate, frames the GPU can't draw are dropped).
- Wait probe (ini WaitProbe, lab only): hooks WaitForSingleObject(Ex), WaitForMultipleObjects, SleepEx and SleepConditionVariable on the window thread, per caller. RigB GPU-bound (120 Hz null, 4200x3652, pair 18.4 ms): blocked about 7 ms a pair: the game's present waiting for its frame slot (exe+1629211, a call to exe+1630d50 with the device's fence for slot (current+1) mod 3; 3 frame contexts) about 2.5 ms, a spin wait at exe+16314d0 about 1.7 ms, exe+162a87c 0.4 ms. The mod's own code does not wait (its entry was the hook calling the original).
- Flat comparison at the same size (VR=0, 4200x3652, DLSS Balanced): GPU 9.4 ms a frame. VR: left 9.7 + right 8.4 = 18.1 ms a pair. So each eye costs what a flat frame costs; the mod adds no measurable GPU time. Steve's 4056x3528 at about 17 ms a pair is GPU-bound against 13.9 ms; GPU busy about 86% of his pair time (16.9 of 19.6 ms).

## 2026-11-26 (RigB, flat): the game's own Camera and Game settings pages
Recorded from System on the title (`evidence\WoLongVR\2026-11-26\cam2.jpg`, `cam34.jpg`, `gs123.jpg`, `gs45.jpg`):
- Camera Settings (3 pages): Normal Camera (horizontal/vertical controls, rotation speed 3/3, Automatic Aim Assist, Automatic Obstacle Avoidance, Inertia while Rotating Camera), Aim Mode Camera (speed 2/2), Lock-on Camera (speed 5/5). No shake option there.
- Game Settings page 4: **Camera: Player Action Animation, Camera: Damage Taken Animation, Camera: Divine Beast Animation** (Enabled). These are the game's camera shake and animation options: off for VR.
- Game Settings page 2: Show HUD "Hide when appropriate" (the idle hide; "Always show" for VR, Steve OK'd 2026-11-20).
- Control Settings: Aim Ranged Weapon = L2/LT.
- These live in the game's binary save, not graphics_option.json, so the mod does not write them; they go in the README as settings to change in the game (Phase 2 "Camera shake off: through the game's own option").

## 2026-11-26 (RigB): build 22, next to WoLongFix
Steve OK'd the test. Lyall's WoLongFix 0.0.2 (MIT, Codeberg; dinput8.dll Ultimate ASI Loader + WoLongFix.asi + ini, defaults) installed in RigB's game folder for one test, then removed.
- With WoLongFix: no crash, all hooks found once, eye size as the mod sets (3628x3154), 72 pairs, stereo vertical 0.002 px, eyes clean. WoLongFix's own log: custom resolution and HUD fix active (fHUDHeight 2040.75, fHUDHeightOffset 556.6).
- Its "Fix HUD" lays the HUD out unstretched in a 16:9 band of the eye target (compass round in the HUD picture, `evidence\WoLongVR\2026-11-26\wlf_hud.jpg`), so the mod's 16:9 panel would squash it. Build 22: with WoLongFix.asi loaded the HUD panel keeps the target's own shape (log `XR HUD panel shape`); without it 16:9. Both paths checked.
- ReShade: not tested.
- Steve 2026-11-27 (build 22, "lowered resolution"): still judder and branch blur. Log `riga_20261127_093631_WoLongVR.log`: SteamVR recommended 3428x2980 but the eyes stayed 4056x3528 that launch (new size starts next launch), about 60 pairs against 72 ticks. Menu now marks a pending size ("restart the game to apply").

## 2026-11-27 (RigB): build 23, size from the headset at start, true rate to the runtime
Steve: he lowered SteamVR's resolution and restarted, yet the eyes stayed at the old size (the new size started only on the launch after). And SteamVR/fpsVR showed 72 while the game delivered about 60 pairs: the runtime must see the real rate.
- Eye size: the resolution id setter (game start) now waits up to 6 s for OpenXR's recommended size and uses it with the Resolution setting, writing it to the ini. RigB: "headset asks 4200x3652 now ... eyes 4200x3652 this launch (last run 3628x3154), waited 4328 ms". Falls back to last run's size if OpenXR has not answered.
- True rate (ini TrueRate, lab `truerate`): once the game delivers pictures, the XR thread starts a frame (xrWaitFrame) only when a new pair is ready (up to 100 ms), so frames reach the runtime at the game's real rate and its own reprojection or motion smoothing fills in. The game never waits for this thread. RigB 120 Hz null, 4200x3652 (GPU-bound): 284 XR frames per 5 s = 284 pairs (was 600 XR frames with repeats), ticks 600, speed 1.0. Stereo check passed, no crash.

## 2026-11-27 (RigB): build 24, the mod's own 5.7 ms a pair found
Steve (build 23): fpsVR shows misses but reports CPU and GPU headroom; desktop window not 1920x1080 (resizing crashes); window lost focus at launch.
- fpsVR's GPU and CPU frame times come from the frames the runtime receives, i.e. the mod's own D3D11 XR device and thread, not the game's D3D12 rendering: it cannot see the game's load.
- New lines: THREADS (CPU busy of the game's window and command threads from GetThreadTimes, GPU busy per draw with the idle gaps between draws removed) and the mod's own time per pair. RigB at 72: window thread busy 98-99% (includes the game's spin-wait pacing), command thread 24-31%, GPU busy 6.7 ms a draw.
- **Found**: the effect-camera writes (build 16's writable check) called VirtualQuery for every list and eye: **5.74 ms a pair on the game's window thread**. Cached per entry array: 0.002 ms. In-pair time on RigB 10.4 -> 4.4 ms. In Steve's heavy scenes, where the window thread is the limit, this was a large part of the missing frames since build 16.
- Focus: in the first 40 s after VR starts, if the game window is not in front, SetForegroundWindow (logged, up to 5 tries); never later.
- Desktop window: stays at eye size (the eyes are taken from the game's final picture, which is fitted to the window); resizing during play crashes. Not changed.
- Stereo check passed, no crash.

## 2026-11-28 (RigB): build 25, shadow popping test switches
Steve (build 24): much better; only shadows "jumping in and out", like a shadow draw distance or LOD issue. Not reproduced on RigB (16 consecutive frames while walking, `evidence\WoLongVR\2026-11-28\walk_*`).
- Record fields +0x26b0..+0x26dc (LOD/size culling per the seventh pass) do not change with the culling camera's FOV fields (game 50 degrees vs the widened eye lens): same values both ways.
- An out-of-range read in a lab dump (record copy 0x170 bytes read at +0x26b0) crashed a launch; now reads the live record.
- Build 25: mod menu "Test" tab, live and not saved: "Shadow sync" (Fix8 bit 32, shadow fit waits for the pair) and "Detail by flat view" (culling camera keeps the game's FOV fields). For Steve to A/B in the headset.

## 2026-11-28: build 26, Shadow distance row
Steve (build 25): neither test switch, in any combination, fixed the shadow popping and the hard line. He likes "Detail by flat view" and wants it kept for trial: now saved (ini DetailFlatView).
- Build 26: Test tab row "Shadow distance" (Game's setting / Low / Normal / High), written to graphics_option.json `shadow_distance` at launch like the DLSS row (tokens LOW, NORMAL, HIGH from the exe). Not launched on RigB (busy with another game); the json path is the same as the DLSS row's, proven earlier.

## 2026-11-28 (RigB): build 27, shadow cascades fitted to the flat lens
Steve marked the hard edge in two of his 2026-11-25 snapshots: a straight line across the ground a few metres ahead, shadowed on the near side, lit beyond, where the cliff's shadow should continue. A cascade boundary.
- Build 27: SHADOW_FIT gets the record with the game's own projection and FOV fields (kept per record from the source camera before the culling camera is put in, then CAM_UPDATE), restored right after the fit. Test tab row "Shadows fitted to flat view" (ini ShadowFitFlat, default On).
- RigB at spawn: 4320 shadow fits per 5 s (3 a tick, one is the record's: 720 with the flat lens). With the flat lens the left cliff face and ground show noticeably more shadow (`evidence\WoLongVR\2026-11-28\sf_cmp.jpg`): the wide culling lens was thinning the cascades. Not verified against Steve's spot. No crash.

## 2026-11-28 (RigB): build 28 probe, baked shadow and caster test
Steve (build 27): no setting changes the hard edge. Twelfth pass (HOOK_MAP, c9b388d) proposed baked shadows painted into outer cascades. Build 28 (lab only) hooks BAKED_SETUP.call (stub saves r15 = record), BAKED_DRAW.call, CASTER_CASCADE.call; live `bakedmask N`, `castall 1`.
- RigB, Mt. Dongshan start area and the cliff edge by the wooden fort: baked setups 0 and baked draws 0 per 5 s, with VR on and with VR=0. The baked shadow does not run here at all. Caster cascade tests about 930k per 5 s in VR (43% in), 290k flat.
- `castall 1` (every caster into every cascade): no visible change at the fort cliff (`evidence\WoLongVR\2026-11-28\ca_cmp.jpg`).
- Flat (VR=0, 1920x1080) at the same route (`flat.jpg`): shadows look like the VR ones; no obvious edge in either at this spot. Steve's edge spot not reached. Asked Steve to check his spot with the mod's VR=0.
- Steve 2026-11-28: no hard line in the plain flat game, mod removed (`evidence\WoLongVR\2026-11-28\steve_flat_fort.png`, the cliff by the wooden fort). So VR only.
- RigB at that cliff, VR, Steve's toggles one by one (decoupled, mono, hist, gpucull, fix8, cullnarrow, shadowflat, lensfields, fromgame; `tools\shadow_bisect.sh`, grid `bis\grid.jpg`) and time series (`bis\time.jpg`, `bis\mono.jpg`): the left eye and right eye always match; the near shadow on the left looks the same in every case at full size (thumbnails misled). No clear hard line at RigB's camera position here; flat with the mod (VR=0, `092929_f4.png`) looks alike. Not reproduced on RigB yet: asked Steve for a VR snapshot from the same place as his flat picture.
- Note: SteamVR left by another session stuck the XR session at state 3 (no frames); steamvr_off and a fresh launch fixed it.
- Steve picked his snapshots #6 and #10 (2026-11-27 09:33:25 and 22:27:42) as the fort spot: he is looking steeply down, and the boulder's shadow ends in a straight edge. New lab commands: `fakepitch D` (head tilted up D degrees, both the culling camera and the eyes), `eyetest 1|2` (eyes draw with the record's own camera / with the record's lens), `cullwide F` (culling lens over both eyes times F, default 1.05).
- RigB, fort cliff, VR: the boulder shadow on the left is there or gone depending on where the character stands, steps of 250 ms walking (`pit3\wide.jpg`: st0 there, st1 gone). Not head pitch (`pit2\look.jpg`), not the culling lens (cullwide 4 at st1: still gone), not eyetest 1/2, hist, fix8, lensfields, gpucull (`pit2\grid.jpg`, all with the shadow, at a spot where it shows). Mono looked like a fix once (`pit\pitch.jpg`) but the spot was not held. Flat route ends elsewhere (game camera differs), so no flat match yet (`pit3\flat_steps.jpg`).
- Correction (`pit4\step.jpg`, `pit4\hist8.jpg`): at RigB's fort position the game camera drifts a little while idle, which moves the boulder shadow in and out of the left edge of the frame. The "gone one step later" and per-toggle differences are framing, not the bug. Not reproduced on RigB.
- New lead from Steve's #6: the boulder's shadow ends in a straight edge as if the top of the caster were cut by a plane. Likely the cascade's light-space depth range: fitted to a frustum that (head looking steeply down, wide VR lens) holds only ground, its near side toward the sun lies just above the ground, and taller casters are clipped. Flat cameras rarely look that steeply down. Asked Fable where the cascade depth range is set and how to extend it toward the light.
- Thirteenth pass (HOOK_MAP, 9d0ba75): cascade matrices built per draw at CASCADE_MATRIX.each (exe+1843188 -> exe+183d200, rcx = cascade record); near bound toward the light = record +0x28, the casters' min z the update side gathers while models register (possible race with the draw).
- Build 28 (for Steve): hook there, original gets a copy with +0x28 = lowest of the last 8 draws for that record minus 500 (ini ShadowNear 2 default, ShadowNearExtra 500; Test tab "Shadow reach toward the sun"; lab `shadownear`, `nearextra`, `nearlog`). NEARZ log line per 5 s: casters near z min..max and jumps over 100.
- RigB at the fort and start area: +0x28 identical for all four cascades and both eyes (-50462 at the fort, -79232 at start), no jumps; cascade boxes z 7..797, 482..2276, 1377..6828, 4132..9104. With and without the change: only animation differences. So no clipping at RigB's spots; Steve's log will show whether +0x28 jumps at his.
- Steve (build 28): edge still there. His log `evidence\WoLongVR\2026-11-28\riga_20261128_164611_WoLongVR.log`: the casters' near z (+0x28) jumps a lot on RigA (100 to 200 jumps over 100 units per 5 s; ranges like -112036..-55068, and -322..201 at times), where RigB stays fixed (-79232). So the race the thirteenth pass named is real on RigA (GPU bound, update inside the pair). Build 28 held only +0x28 over 8 draws.
- Build 29: hold per cascade (by order in the draw) the widest casters' depth range over the last 64 draws, both near (+0x28, min) and far (+0x38, max; far = min(box far, +0x38) so a half-filled +0x38 cuts the receivers beyond a line), and widen both by 500. NEARZ logs far too. RigB: casters z -79232..150341, no crash, picture normal.

## 2026-11-29 (RigB): build 30, whole shadow area held steady
Steve (build 29): toggle changes shadows, edge stays. New: sometimes the rock's shadow is missing and a capsule around the character draws it; other times it is drawn and the capsule erases it. Snapshots `evidence\WoLongVR6-11-29
iga_20261129_100324_*` (095041, 095105, 095454), log `riga_20261129_100328_WoLongVR.log` (exe 1.0.26.0, sha256 43600c45...).
- Steve's build 29 log: casters' depth range moves every 5 s on RigA (cascade 0 near jumps 0 to 193 per 5 s, ranges like -97532..-57936, once -66042..-16); RigB stays fixed (-50458..189263) at the fort with fits inside a pair 96% of the time and with a 14 ms gap forced between the eyes (`eyegap`).
- RigB: casters' x, y range is far wider than every cascade box (x -88440..147633 vs box -2194..8113), so no cut here (new counter "caster rect cuts the box" 0). Route ended on the cliff top, not Steve's boulder; shadow look identical across modes 0/2/3 and gap 0/14 (`gap\grid.jpg`). Not reproduced on RigB.
- Build 29 held only z; exe+183d200 also cuts the cascade's x and y to the casters' x, y range (thirteenth pass), and a record read while reset (+0x44 = 0) fell back to the box. A half-filled x or y range would cut a cascade's map short with a straight line, and a cut cascade 0 next to a full cascade 1 (or the reverse) would show as a ring around the character. Build 30 (ShadowNear 3, the same Test switch, ini 2 upgraded to 3): x, y and z of the casters' range held over the last 64 draws per cascade, and a reset record gets the held range. NEARZ log adds "caster rect cuts the box" and "record read while reset" counts for Steve's log.
- If build 30 does not fix it: the capsule points at a second shadow source around the character (a character shadow map or contact shadows) that disagrees with the cascades. Needs a Fable pass.
- Steve (build 30): not fixed. Snapshots `riga_20261129_101714_*` (101519, 101533, 101549), log `riga_20261129_101717_WoLongVR.log`: the boulder's shadow shows from far away; walking closer, a ring around the character erases it (101549: the shadow on the ground stops short of the character). RigA log: caster rect cuts the box 0, record read while reset 0 in every 5 s line. So the cascade record race is not it.
- Reading: the shadow is right where a far cascade covers the ground and wrong inside the near cascade, which covers a ring around the camera (third person: around the character). So the boulder is missing from the near cascade's shadow map. Twelfth pass: casters go into a cascade by a box test on the update side (CASTER_CASCADE), against the cascade boxes of the update side's fit.
- Build 31: Test row "Every rock in every shadow ring" (castall: every caster into every cascade), ini CastAll, default On, saved. If the ring goes away with it On and comes back Off, the near cascade's caster pick is the cause, and a cheaper fix can follow (widen the test box). If not, the near cascade map or its lookup is wrong for the eye, which needs a Fable pass. Not run on RigB: RigB busy (DeathStrandingVR running); castall itself ran in build 28 on RigB without trouble.
- Steve (build 31): "Every rock in every shadow ring" Off/On made no change (`riga_20261129_104000_WoLongVR.log`: castall forced about 700k caster tests a 5 s in). Caster pick ruled out.
- **Reproduced on RigB** (2026-11-29, `look\`): boulder by the fort gate, `fakepitch -25`, stepping back and forth 0.9 s: about one stop in three the boulder's shadow around the character is gone (`walk.jpg`). Sticky while idle. No change from shadownear 0, castall 0, gpucull 1, fix8 62, shadowflat 0, cullnarrow 1, eyetest 1 (same camera for both draws). **One single draw per tick (`mono 1` for 0.3 s) heals it for good** (twice). So the cause is drawing one tick twice, not the eye camera: draw-side state (likely a cached static shadow layer). Tools: `tools/fort_start.sh`, `look.sh`, `br.py` (ground brightness: 37 right, 134 gone). Added to FABLE_Q14.md for the fourteenth pass.

## 2026-11-29 (RigB): builds 32 to 35, the shadow cache
Fourteenth pass (HOOK_MAP, 0c9141b): static casters are drawn only in Freeze passes into a cached picture per cascade; the cache (exe+413e540 + slot x 0x560) is stepped once per draw. Test: fort boulder, `fakepitch -25`, step back/forth 0.9 s, ground brightness in front of the character per eye (`tools/br.py`, about 38 right, 120 to 135 gone), `tools/cache_test3.sh`.
- Build 32 (SHADOW_CACHE.entry flags | 6 on the second draw): gone 8 of 20 (off: 5 of 12). Not enough.
- Build 33 probe: with two draws the second draw freezes cascades every draw (about 1060 freezes a 5 s, nearly all on the second draw), passing by the entry flags.
- Build 34 (mode 2: second draw's freeze mask cleared after SHADOW_CACHE.step, cache slot 0 saved before and restored after the second draw): left eye 0 of 30 gone, but the right eye lost the shadow: its step hands it matrices for a new volume the frozen pictures were not drawn with.
- **Build 35 (mode 3, default):** mode 2 plus the second draw takes the first draw's cascade matrices (mapper +0x5d0..+0x8f0) and Normal mask (+0xd38 | +0xd50), kept per mapper (ring of 8; the game uses several mappers). RigB: 0 of 20 and 0 of 10 gone in both eyes, twice; off: 7 of 12, 7 of 12, 10 of 12 (once 0 of 12). Freezes now about 1 a 5 s standing (first draw only), no crash. Second draw slot changes (CACHEDIFF): entry countdowns +0x140 per entry, entry 3 matrices +0x420..+0x50a, queued +0x554.

## 2026-11-29 (RigB): build 36, menu cleanup and the mod's load
Steve (build 35): shadow ring fixed. Asked: bake the test switches in, drop Shadow distance (game has a live option), check the mod's load, DLSS Ultra Performance crash.
- Build 36: Test tab removed. Baked: shadow cache fix 3, flat-lens fit on, detail by flat view on, shadow sync off. Shadow distance no longer written to graphics_option.json. Shadow probe hooks (CASTER_CASCADE, BAKED_*, CASCADE_MATRIX, FREEZE_DRAW) only with ini ShadowProbes=1.
- Load at the fort boulder (4200x3652, DLSS Balanced, 40 s standing, two runs each, `tools/perf_probes.sh`): probes on 17.27..18.09 ms a pair, GPU 8.46..8.87 ms a draw; probes off 17.40..18.11 ms, GPU 8.52..8.88 ms. No measurable difference. The mod's own work per pair: history 0.000 ms, effect cameras 0.003 ms; outside the two eye draws 0.95 ms. RigB is GPU bound there.
- Shadow cache fix (`tools/perf_cache_dlss.sh`): on 8.46/8.49 ms GPU a draw, off 8.59/8.61 ms. The fix saves about 0.12 ms a draw (0.25 ms a pair): the second draw no longer redraws static casters.
- DLSS Ultra Performance at launch on RigB (4200x3652): runs, 72 pairs, 13.9 ms a pair, no crash. Steve's crash run's log was overwritten (only the newest log is kept on RigA; riga_history finds none). Asked Steve how he set it (mod menu at launch or the game's own menu live).

## 2026-11-29 (RigB): build 37, live DLSS change crash
Steve: DLSS to Ultra Performance in the game's own graphics menu while playing hard-crashed (his log was overwritten). On RigB the game's Resolution Scaling Mode row would not change from the pad (stayed Balanced), so the change was made by the lab: `dlsslive N` writes the live option exe+4141fa8 and sets app +0x928 (the game's re-apply), the same path as a menu change (upscaler setting rebuilt, renderer reset in the next render begin).
- Build 36 behaviour (`gsguard 0`), live 2 -> 4: crash, c0000005 at WoLong.exe+1f5651e from exe+1c2384e, NVIDIA driver on the stack. Same class as the 2026-11-21 reset crash (second draw right after a reset).
- Build 37: each pair start compares the live options (upscaler exe+4141f90, DLSS mode exe+4141fa8, render scale exe+4141f54, resolution exe+4141f4c, display exe+4141ed0) and the app apply flags (+0x928, +0x92a, +0x92b, +0x939, +0x93a, +0x93b); on a change, one draw per tick for 90 ticks (GAMESET log line). RigB: steady play 0 extra single draws; 9 live changes over two launches (4, 2, then 4 1 3 4 2 0 2): no crash, 90 single draws each, stereo back after.
- Note: RigB's null headset ran at 144 Hz this session (set by another session).

## 2026-11-29 (RigB): build 38, menu rows scroll, DLSS row shows the live mode
Steve (build 37): very smooth; the DLSS row was hidden under the explanation box (General has 9 rows, 7 fit). Build 38: rows scroll around the chosen one with gold arrows when more are above or below; long values use the small font and right-align. DLSS value reads the live options (upscaler exe+4141f90 = 4 for DLSS, mode exe+4141fa8): "Balanced (running now)", "Performance next launch, now Balanced", "Game's setting (now X)". Value buffers 48 -> 72 bytes (sprintf_s overflow would have crashed). RigB capture `menu\mm.jpg`.

## 2026-11-29 (RigB): build 39, rebuilt stereo step 1, plain alternate eye (lab)
RESTEREO_PLAN.md. Lab `alteye 1`: one draw per tick, eyes in turn; the other eye sent with its last image and the pose it was drawn with (per-eye poses now kept in the XR set, wlxr SubmitEye). Per-draw fixes key on draw order (first/second of a tick): exposure write-back, hair step, fog swap back, shadow cache, HUD copy (drawn eye carries the HUD).
- Fort boulder, null headset at 144 Hz (set by another session), 4200x3652 Balanced (`tools/alt_test.sh`, `alt\grid.jpg`): native 17.16 / 17.53 ms a pair (58 pairs a second, GPU 8.8 + 8.0 ms); alternate eye 9.10 ms a tick (110 new eye images a second, GPU 8.9 ms a draw); game speed 0.9996 / 0.9999 / 0.9993. Both eyes present, shadows right in both, no crash, switching live both ways.
- Next: step 2, the rebuild inputs (depth, motion vectors, DLSS output per eye at slEvaluateFeature).

## 2026-11-29 (RigB): builds 40 and 41, the mod menu with the game's own art
Steve 2026-11-29: pause rebuilt stereo (re-judge performance with the right DLSS mode first; step 1 stays in the lab as `alteye`); the styled menu may read the game's own UI art (frames, bars, icons, fonts) from his install at runtime.
- Archives: motor_package\*.rdb + .rdb.bin (KTGL). .rdb = IDRK records with "<hex offset>@<hex size>" into the .bin, file id at record +0x24, type hash at +0x28. .bin entry = IDRK header (+8 entry size, +0x10 compressed, +0x18 full size) then chunks [u16 size][8 bytes][zlib]. Type afbec60c = G1T textures (v0600, 0x5b = BC3). ScreenLayout.rdb: 2108 G1T, 2108 f20de437, 282 5599aa51. Lab tools: `tools/rdb.py`, `tools/g1t.py`, `tools/ui_thumbs.py` (thumbnails under C:\VRLab\scratch\wolong_ui).
- Found: the settings row frame, file 026292da (2 dark row, 3 fade, 4 orange fill, 5 scroll pattern, 6/7 bottom/top edges, 8/9 bottom-left/top-left corners, 10/11 bottom-right/top-right), the title band 7fc0b3a6 texture 3. No TrueType font found in system.rdb or ScreenLayout yet (the game's font is likely a glyph texture set): EB Garamond kept.
- Build 40/41 (`uiart.cpp`): reads those 11 textures at menu start (2 files, about 1 MB), BC3 into D3D11 textures; the chosen row is the game's orange bar with its gold corners and edges, other rows the game's fade, the title on the game's red band. Falls back to the old drawing if the files are missing. RigB `menurt2.png`: UIART 11 of 11.

## 2026-11-29 (RigB): build 42, menu tabs; Steve's build 41 slowdown
Steve (build 41): no scrolling, more tabs; performance felt worse than build 37/38. His logs: build 35 run (13:51) eyes 3756x3264, DLSS Performance, GPU 13.8 ms a pair, pair 14.4 ms, 350 XR frames per 5 s; build 41 run (18:41) eyes 3908x3400 (SteamVR asked for more, +8.4 % pixels), DLSS Performance, GPU 14.5 ms, pair 15.0 ms, 333 per 5 s. GPU up about as much as the pixels. Builds 38 to 41 add nothing per frame (menu art only at menu start, alteye off). The live-change guard fired only at start (apply flags while the game sets up, 181 single draws in the first 5 s, then 0).
- Build 42: tabs General (Snapshot, Recenter, World scale, Decoupled pitch, Close menu), Performance (Resolution, DLSS, Picture), HUD, Mod Menu (+ Navigation sound). RigB fort boulder, 144 Hz, 4200x3652 Balanced: pair 17.53 / 17.53 / 18.12 ms (build 36: 17.27..18.09), GPU 8.6 ms a draw. Same.

## 2026-11-30 (RigB): rebuilt stereo resumed, step 2 (builds 43, 44)
Steve 2026-11-30: he raised SteamVR's resolution (so the build 41 slowdown was that); resume rebuilt stereo.
- Probe (build 43, `sllog`, `retag`, `retag0`): DLSS evaluate gets one input (the viewport, guid 171b6435), no tags. Tags come once: Streamline state 1 tags type 3 (input colour R16G16B16A16 typeless, 2436x2118 at Balanced, RENDER_TARGET) and type 4 (output 4200x3652); state 0 (setup) tags type 0 depth (R32G8X24_TYPELESS, DEPTH_WRITE 0x10), type 1 motion (R16G16_TYPELESS, RENDER_TARGET 0x4), type 2 hudless colour, lifecycle 1 for all. One set for both eyes, used in turn. Running state 0 again live (`retag0`) is safe on RigB.
- Build 44 (`rebuild.inc`, lab `rebuild 1`): tags remembered by type in the tag hook (turning it on runs the setup step again if depth and motion were not seen yet); at each eye's DLSS call (viewport 1, 2), before Streamline, depth and motion are copied into per-eye textures (tagged state -> COPY_SOURCE -> back). `rbdump <path>` reads them back. RigB start area: 600 copies per 5 s (two per pair), no crash, pair 16.7..16.95 ms (unchanged). Depth is reverse Z (sky 0, near larger, max about 0.12 in view); left and right differ by the eye offset (`evidence\WoLongVR6-11-30
b\s2_depth_pair.png`). Motion about 0 standing still.
- Next: step 3 (both eye cameras every tick, including the one not drawn) and step 4 (first rebuild from the drawn eye, scored against the real eye in native stereo).

## 2026-11-30 (RigB): rebuilt stereo steps 3 and 4 (build 45)
- Step 3: in the pair loop, before the first draw of a tick, the other eye's camera is made on the record (HeadCamera for that eye) and its world-to-clip (+0x100, row vectors, reversed Z) kept; each drawn eye's own after its HeadCamera. So both eyes' cameras exist every tick, also for an eye not drawn.
- Step 4 (`rebuild_gpu.inc`, lab `rebuild 2`): after the left eye's Present, on the game's queue with the mod's own command list and heap: clear an R32_UINT map at depth size, splat each left depth texel into the right camera (InterlockedMax, reversed Z), resolve at output size (nearest of 3x3 map texels, back to the world from the right camera, fetch the left colour there; no depth = very far). HLSL compiled at start with d3dcompiler_47.
- Score (`rbscore`, `tools/rb_score.py`, start area, standing, 4200x3652 Balanced): rebuilt right against the real right: mean abs 5.90, 6.24 % of pixels off by more than 24, 0.84 % by more than 64, PSNR 27.89 dB; the unmoved left against the real right: 18.61, 28.30 %, 6.08 %, 20.65 dB (`evidence\WoLongVR6-11-30
b_cmp.jpg`: left, rebuilt, real). Rift Apart's first version scored 28 to 32 dB. Pair time 17.1 ms with the rebuild running every pair (no visible cost at this scale; measure in alternate eye).
- Next: alternate eye with the rebuilt eye sent instead of the held one (first usable Rebuilt Stereo), then guide steps 6 to 10.

## 2026-11-30 (RigB): builds 46 and 47, first usable Rebuilt Stereo
- Build 46: in alternate eye with `rebuild 2`, at the drawn eye's Present the other eye is rebuilt for this tick (RbRun) and sent with this tick's poses; the XR copy skips its source barrier when the image already waits in COPY_SOURCE (wlxr SubmitEye). Fort route, 144 Hz null, 4200x3652 Balanced: native 16.86 ms a pair (59 a second), plain alternate eye 9.17 ms a tick, Rebuilt Stereo 9.26 ms standing and 9.53 ms after moving (108 and 105 stereo frames a second), GPU 8.8 to 9.1 ms a draw, game speed 0.9994..1.0003, no crash (`rb
s_still.jpg`, `rs_turn.jpg`). The rebuild costs about 0.1 ms a tick.
- Build 47: Performance tab row "Stereo" (Native / Rebuilt Stereo), saved as [Settings] StereoMode, default Native. Turning it on (or starting with it) runs the DLSS setup step again so its depth and motion tags are seen. RigB: switched on and off from the menu live, and a launch starting in Rebuilt Stereo: 9.26 ms a tick, no crash.
- Still to do (guide steps 6 to 10): each eye from its own held image first (lights and shiny things), moving things, gap fill from the background side, edges, DLSS motion vectors doubled for objects (each eye's DLSS history is two ticks old in this mode).

## 2026-11-30 (RigB): builds 48 to 54, Rebuilt Stereo quality (Steve away, by script)
Score: native stereo, the right eye rebuilt from the left of the same tick (and from its own picture of the tick before), against the real right eye, while turning (right stick) or walking (left stick), `tools/rb_pair.sh` (paired: two rebuild choices of the same frame; the same choice twice scores identically, build 51).
- Build 48, mode 3 (guide step 6): the eye's own held picture and depth first (its last draw, with the camera it was drawn with), drawn eye where it sees something 7 % nearer (reversed Z) or the own picture has nothing. Against mode 2 (drawn eye only), separate frames: 33.0 / 30.4 / 37.4 / 30.7 dB against 28.4 / 27.7 / 29.1 / 27.0; pixels off by more than 64: 0.06 / 0.39 / 0.01 / 0.32 % against 0.79 / 0.99 / 0.74 / 1.29 %. Remaining error: moving characters and their shadows, thin edges, grass.
- Build 49/50, mode 4 (own image clearly nearer means it moved away): paired against 3: mixed, -0.8..+0.1 dB. Not kept.
- Motion vectors (build 52, `tools/mv_probe.py`): game vector = 2 x (now - before) in uv on both axes (fit -2.00 / -1.97 against camera-only motion from depth and the eye's previous camera, correlation 1.000, turning and pitching).
- Build 53, mode 5 (guide step 8): each splat marks a texel that moved by itself more than 0.0015 uv in its draw (game vector minus camera motion); where the held picture has a moving thing, or the drawn eye a moving thing about as near or nearer, the drawn eye is used. Paired against mode 3: turning equal (33.09 = 33.09, 30.66 vs 30.67, 33.11 = 33.11), walking 28.41 vs 28.43, strafing 29.88 vs 28.30 and 31.23 vs 29.85 dB, pixels off by more than 64 0.41 vs 0.77 % and 0.23 vs 0.44 %.
- Build 54: the Stereo row uses mode 5. RigB fort route, 144 Hz null, 4200x3652 Balanced: Rebuilt Stereo 9.40 ms a tick standing, 9.72 after moving (plain alternate eye 9.15, native 17.03 / 17.34), game speed 0.9998..1.0010, no crash.
- Still open: shadows of moving things (no depth change), thin edges, background-side gap fill (guide step 9), DLSS motion vectors in Rebuilt Stereo (guide step 10: each eye's DLSS history is two ticks old there; Wo Long tags its DLSS inputs once, so the fix needs its own tag per eye).

## 2026-11-30 (RigB): builds 55 to 57
- Build 55, mode 6 (guide step 9): the depth for each output pixel is the one of the four map texels around it (or the 3x3 nearest) that the source picture agrees with best where it lands; with nothing near, the farthest depth within 8 texels (background side). Paired against mode 5, all six better or equal: 33.62/33.53, 30.16/29.76, 32.96/32.78, 28.76/28.19, 30.12/30.13, 30.08/30.04 dB. Kept.
- Build 56, mode 7 (moved shadows: drawn eye colour where the same surface's brightness differs by more than 35 %): paired against 6, worse in 4 of 6 (-0.8, +0.0, -1.2, +0.25, -0.7, -0.8 dB): the drawn eye's view-dependent shading costs more than the moved shadows gain. Dropped (lab only).
- Build 57 (guide step 10): right before each eye's DLSS call in Rebuilt Stereo, a compute pass on the game's list splits the game's vectors into camera part (depth, the eye's camera now and at its last draw) and the rest, doubles the rest (the eye's DLSS history is two ticks old, the game's object movement one tick), and copies the result over the game's motion vector texture (its tagged state RENDER_TARGET -> COPY_DEST -> back). Lab `rbmvfix`, `rbobj`. Stereo row now mode 6 with the fix. RigB strafing: 9.45..9.54 ms a tick, 277 fixes per 5 s (one per drawn eye), no crash; the effect on DLSS trailing is not measurable with the native-stereo score (it only exists in Rebuilt Stereo) and the strafing shots were not comparable (the character ran into an enemy). Needs Steve's eyes.

## 2026-11-30 (RigB): builds 58 and 59, title bar colour, bow aiming
- Build 58: Steve (menu style can stop; title bar colour looked off). The game's Graphics Settings header band sampled on RigB: (63, 23, 7) at the left to (39, 4, 1) at the right, warm red-brown; the mod's band texture alone read (44, 11, 14), crimson. Now a gradient in the game's colours with the band texture over it at about a third for its brush grain (`menu	itle58.png`).
- Bow aiming (Steve: with HUD Follows head, arrows go where the character points). RigB's save aims with LT (aim mode ticks counted, `aimlog`). Faked head turn while aiming (`fakeyaw 20`): aim yaw 2.9323 -> -3.0018 (+0.349 rad = 20 degrees), view turned back 20 degrees, the character turns with the head: yaw is right. Pitch: the game sets its aim pitch at the start of an aim (-0.1396 rad, about -8 degrees, on RigB), but with Decoupled pitch the view shows only the head's pitch, so the arrows went about 8 degrees below the head-locked reticle.
- Build 59: with Decoupled pitch and head aiming, once the game's entry blend is over (mode +0x1a0, +0x1a4), the aim pitch is set to the head's pitch each tick (lab `aimpitchabs`). RigB: level head: pitch 0.0000 (was -0.1396); head tilted 15 degrees (`fakepitch 15`): 0.2618 (was 0.1222). Shots `aim\shots.jpg`: the bow arm follows the head up. Not checked: where the arrow lands (not visible in the captures).
- One crash during the save load of a test launch (WoLong.exe+18c7483, null rcx, before any aiming); the rerun had none. Not explained; watch for it.

## 2026-11-30 (RigB): build 60, Stereo row fixed
Steve (build 59): head aiming mostly works (arrows limited, still testing); the Stereo row would not leave Native. His log: every press logged "STEREO Rebuilt Stereo" and the rebuild ran in its native lab path (DLSS vectors fixed 0): a sed in build 54 had put a comment in front of `g_altEye = on ? 1 : 0;`, so one-eye-per-tick never switched on and the row read Native. Builds 54 to 59 shipped with the row broken. Build 60: line restored. RigB (`tools/rb_menu.sh`): menu row on, 9.6 ms a tick, 522 rebuilds and 522 DLSS vector fixes per 5 s; off, 16.7 ms; on again; a launch from the saved StereoMode=1 starts in Rebuilt Stereo. No crash.

## 2026-12-01 (RigB): builds 61 to 64, Rebuilt Stereo jitter (Steve, build 60: the whole picture jitters, even standing still)
Steve's log (build 60): Rebuilt Stereo ran 72 stereo frames a second; native also held 72 at his settings. Snapshots `2026-11-30
iga_20261130_185926_*185020*, *185026*`: streaks down the left edge of the left eye.
- Build 61: DLSS jitter (constants after five 4x4 matrices, per eye) applied to the depth texel positions: frame-to-frame steadiness standing still at DLSS Performance (`tools/rb_wobble.sh`) 4x worse with either sign (0.04..0.12 / 3.3..4.8 against 0.06..0.11 / 0.8..1.6 without): not the cause; off by default (`rbjit`).
- Standing still on RigB Rebuilt Stereo is as steady as native; Steve says it is not in his headset: RigB's null headset never moves. Build 62: `headsway A F` swings the fake head yaw.
- Motion vector probe in Rebuilt Stereo (`tools/mv_alt.sh`): the game's vectors against camera motion over the eye's own last draw (two ticks): factor 1.0 to 2.0 depending on the eye and the step-3 other-eye camera (`rbothercam`): the game's camera part does not always span the eye's two ticks, so build 57's fix (object part = vectors minus two-tick camera, doubled) can be wrong for the whole picture when the head moves. DLSS constants (`slconst`, build 63): depthInverted 1, cameraMotionIncluded 0, mvecScale 1, clipToPrevClip changing 0.0016/0.0024 between pairs (ticks per pair vary at 144 Hz). Each eye's jitter in Rebuilt Stereo: the drawn eye takes the jitter index saved by the other eye's last draw (hist bit 8).
- DLSS steadiness by script (aligned frame-to-frame residual with head sway, `tools/rb_steady.sh`): too noisy (grass, animation) to rank the variants.
- Build 64: Test tab row "Rebuilt motion" (not saved, default Fix): Game's (no fix), Fix (build 57), Camera only (the mod's camera motion, game vectors ignored), Doubled (game vectors x2), for Steve to compare in the headset. Edges: where the drawn eye's picture has nothing (outer edge of the view), the eye's own last picture is used (the left-edge streaks). RigB: no crash cycling all four, 536..551 rebuilds per 5 s.

## 2026-12-01 (RigB): build 65
Steve (build 64): Rebuilt motion "Game's" is by far the steadiest (no vector fix). Still some ghosting and shimmer when moving the head or turning the camera, and a flickering band at the left and right edges of view (snapshots `2026-12-01
iga_20261201_121849_*121609*, *121632*`: the right eye's left edge shows a mismatched band).
- Build 65: Rebuilt motion default Game's (rbmvfix 0; the Test row stays for now). Edge margin (Enshrouded's): in Rebuilt Stereo each eye's lens tangents are widened by 8 % for drawing and for the projection layer (the runtime crops to the lens), so the held picture has content past the edge when the head moves (lab `rbmargin`). RigB with head sway: picture wider as expected (`m65cmp.jpg`), 9.44 ms a tick, no crash. Costs about 8 % pixel density in Rebuilt Stereo only.

## 2026-12-01 (RigB): build 66, edge margin with pixels
Steve: no sharpness cost for the edges (Enshrouded drew its 2 % / 4 % margin with that many more pixels, 1 to 2 % frame rate; Rift Apart had none). Steve chose: small margin with pixels plus a better edge fill.
- Build 66: Performance row "Rebuilt edge margin" Off / Small 2 % / Medium 4 % (ini RbEdgeMargin, default Small), from the next launch, used when the game starts in Rebuilt Stereo: eye size and lens both scaled by 1 + margin (start path in the id setter and the later size path). Build 65's 8 % stretched margin removed. Resolve: past the edge of the eye's own held picture, the drawn eye is used when it has something there.
- RigB, launch in Rebuilt Stereo with Small: "eyes 4284x3726 this launch" (4200x3652 + 2 %), back buffer 4284x3726, 467 rebuilds per 5 s, 10.73 ms a tick at the fort start (one sample; build 65 9.44 at another moment), no crash. Menu `margin66.png`.

## 2026-12-03 (RigB): Steve's build 66 run, head-motion ghosting probes (lab build 67, not handed off)
Exe 1.0.26.0, sha256 43600c45ced5ca7e... (unchanged). sigcheck 200 of 200.
Steve (build 66): standing still everything stable, even spinning the camera with the stick; moving the head gives ghosting around everything (character, branches, bushes). He wants more time with the edge margin rows. His log (`evidence\WoLongVR\2026-12-03\riga_20261203_163030_WoLongVR.log`, last launch only): started Native with margin Off (setting 0), switched to Rebuilt Stereo at 31 s; Rebuilt held 72 stereo frames a second, game speed 1.00, GPU about 5 to 7 ms a draw at DLSS Ultra Performance, eyes 3908x3400, packet +0x256 not 0 on 0 to 6 of 360 pairs. Native in the same run: GPU about 7.8 + 5.5 ms a pair. His 16:12 snapshots are Native.
- `vdlog N` (probe): view data A (velocity pass previous camera) before each draw holds the eye's own last draw (eye position equal), not the other eye; nothing changes it during the draw. RigB at 144 Hz null has packet +0x256 = 1 or 2 on most pairs (RigA almost never).
- `histb 1` (B = own last as well): RigB, head sway, rebuilt right eye flipped to the drawn eye on 6 of 9 frames (28 to 69 % of pixels, source map from `rbpairf -1`) against 0 of 5 with B as before (about 2 %). The game's vectors on those pairs need B = the draw before last. Kept off (default 0).
- `headslide A F` (new): head moves sideways A cm at F Hz. Native-lab rebuild scores (`tools/rb_head.sh`, `rb_filter.sh`; right eye from its own last picture plus the left, against the real right; DLSS Ultra Performance, 4200x3652): still 34.5 to 36.1 dB, head turning 8 degrees at 1 Hz 28.8 to 29.9, head sliding 5 cm 31.5 to 33.9, stick turning 31.6 to 32.8. Own picture used for about 98 % of pixels in all. Error is at edges everywhere (`head_up3\sway2_err.png`).
- Whole-picture position in the real Rebuilt pipeline (`tools/rb_zigzag.sh`, `zigzag.py`: each eye's frame-to-frame image step against the step its submitted yaw predicts, 16-frame runs, head sway 8 degrees at 1 Hz): residual 0.46 px native and 0.46 px Rebuilt Stereo (measurement limit, quarter-size frames). No zigzag between drawn and rebuilt frames: the rebuilt frames land where the head pose says.
- Catmull-Rom colour fetch (`rbfilter 1`, paired against bilinear on the same frames): worse in all 8 pairs by 0.05 to 0.3 dB. Not kept (default 0).
- Open: what Steve sees is not a whole-picture offset. Leads: DLSS Ultra Performance on thin foliage with each eye's DLSS seeing a new frame every other tick (history two ticks old), and edge texels taking a neighbour's depth (depth is a third of the output size at Ultra Performance). Headset test asked: Native against Rebuilt, and DLSS Balanced against Ultra Performance in Rebuilt (Rebuilt has the GPU room: about 6 ms a draw).


## 2026-12-03 night (RigB): build 67, Rebuilt Stereo lore cards and head ghosting

Exe 1.0.26.0, sha256 43600c45...e16fbb. Build 67 xinput1_4.dll sha256 b10efdf1a430bcaabc44d8276ec68674ed606ee24953979efc760a869fec43fc.

- Lore cards and menu in Rebuilt Stereo (Steve, build 66): alternate eye drew the UI over black only, so the HUD panel had no exact coverage and the void never came on. First fix (every other draw over white) failed: `ALTUI` log shows the game can run two UI passes in one draw (two UiCopyRaw per draw number), so draw parity put the card in the black picture and an empty white one (`_hudw.bmp` dumps: white mean 255.0, black 66.0); coverage read 0 %. Fix: white on right-eye draws (lab `altwhite 0..3`, default 2). RigB `tools/rb_card.sh`, `tools/rb_start67.sh`: VOID on 19.2 s to 35.1 s, the whole card (native: about 20 s); menu captures steady (means 62.9..63.0). The void now needs 3 readings in a row to switch off too (two single 5 % readings blinked it off as the card came in). Eye dumps still show the world: they are taken before the swapchain is cleared black.
- DLSS constants (`slconst`, SLC2P lines): the game's clipToPrevClip matches the eye's own two-tick camera (head sway and stick turn). Not the cause; DLSS super resolution uses the vectors.
- Motion vectors in Rebuilt Stereo (`tools/mv67.sh`, `mv_probe.py`, per-draw matrices): the game's vectors = 2.0 x the eye's own two-tick camera motion for the left eye (1.75..2.0) but 1.0 x for the right eye, in every dump, stick turn and head sway alike. The right eye's DLSS history is two ticks old, so it got half the camera motion. This is the head-motion ghosting lead.
- Mod's own correction had two bugs: the DLSS-time passes read g_rbCurVP / g_rbPrevVP live, which the main thread may already have moved to the eye's next draw (fix: ring of each draw's matrices, the draw number rides in the 0x200 eye marker; log `draw matrices from the ring N, live 0`); and the camera motion took "now" without the jitter but "before" with it, adding the jitter to every vector each frame (fix: both at the jittered point). Check: `rbmvfix 2` (camera only) now dumps exactly 2.00 x (was 1.8..3.4).
- New `rbmvfix 4` "Matched" (default, Test row): per 16x16 tile least-squares span of the game's camera part, the most common span across 256 sampled tiles (moving things vote apart), object part = game - span x camera, doubled, plus the mod's two-tick camera motion; sky gets camera motion only. RigB `tools/mv67m4.sh`: 1.996..2.004 both eyes, turn and sway. Cost (`tools/rb_cost67.sh`, Rebuilt, standing): GPU per draw 10.12 ms against 10.01..10.25 ms with the game's vectors (noise).
- Not verified: how it looks in the headset.

## 2026-12-04 (RigB): build 68, Test tab crash and Steve's low resolution

- Steve, build 67: opening the mod menu's Test tab crashed the game (twice). Cause: the Rebuilt motion explanation (526 characters) overflowed MenuSnapshot::explain[480] in strcpy_s, which aborts. Build 68: buffer 1024, truncating copy, shorter text. RigB `tools/rb_res68.sh`: menu opened, six tabs right, no crash. Build 68 (sha256 dbb97484ff0e8b60...) on RigA 2026-12-03 20:18.
- Steve, build 67: in the world the picture looked like Ultra Performance's input size with no upscaling. His world log was overwritten by the crash runs. RigB, same setup (Rebuilt Stereo from the ini, DLSS Ultra Performance, 4284x3726), standing at the fort start: Matched, Game's and Native look the same (sharpness 5.08 / 4.98 / 5.15, `evidence\WoLongVR\2026-12-04\res68\cmp.png`), DLSS evaluates both viewports. Not reproduced; needs his next log.

## 2026-12-04 (RigB, 72 Hz null): build 69, Matched blur and the real head-ghosting cause

- Steve, build 68: Game's sharp, Matched low resolution; both ghost on head motion. His log: Rebuilt, Ultra Performance, 3700x3220, 72 Hz.
- RigB at 72 Hz (`tools/nullhz.py`, `tools/rb_res72.sh`, `rb_blur72.sh`): standing still all modes alike (sharpness 5.18); moving, Matched 3.4..4.0 against Game's 4.4..4.8. Any vectors the mod computes for DLSS (Matched, Camera only) blur it, whether or not the rebuild also gets them. DLSS lines up with the game's own vectors; build 67's two-tick theory was wrong for DLSS. At 144 Hz standing still this did not show (build 68 check).
- Source view (Rift Apart guide "Testing", lab `rbviz 1`, `tools/rb_viz72.sh`): the rebuilt eye takes 98 to 99 % from its own held picture standing, sliding the head and turning with the stick, but only 30 to 77 % on head turns: the rest comes from the drawn eye because the "moves by itself" test (game vector against the held camera's two-tick motion) fires on most pixels when the head turns. That is the head ghosting: the other eye's picture warped across, different on every frame.
- Build 69: Rebuilt motion 5 "Matched" (default): the build 67 per-frame span fit gives the rebuild its corrected vectors, DLSS keeps the game's (`tools/rb_m5.sh`): head turn 97.4..98.1 % own (Game's 30..34 %), stick turn 98.8..99.1 %; sharpness head turn 4.0..4.6 against Game's 4.4..4.5. Old 4 kept as "Matched + DLSS". sha256 a752c031733221003a6bf65aeb051789ad10bcef5f7f42818bffaf00cea9ddb5.

## 2026-12-04 (RigB, 72 Hz null): build 70, focus at boot, character ghosting scores

- Focus (Steve, every boot another window comes in front): RigA logs show SetForegroundWindow refused 5 of 5 (builds 68, 69). Build 70: logs the window and exe in front, joins its input thread to the game window's thread for the switch (AttachThreadInput, BringWindowToTop), and if still refused a zero Alt tap, then SetForegroundWindow again. First 40 s only, 5 tries. Not verified on RigA (RigB's game is in front at launch).
- Character ghosting, Rift Apart method (native lab, right eye rebuilt from left and held, scored against the real right eye, DLSS Performance, 72 Hz, `tools/rb_char.sh`, character box = centre 30 % x lower 55 %): fast stick spins worst, box up to 9.8 % of pixels off by more than 24. The lab path did not run the build 69 vector fix (native has no alternate eye): it does now for mode 5, so the lab matches Rebuilt play: worst box 7.0 %, standing spins 0.5 to 1.5 %.
- Source breakdown (`tools/rb_boxsrc.py`, fast spin): 94.5 % of the box from the own held picture; errors sit on the character's outline against the moving ground and on the glowing horn flames (no depth of their own, so they move with what is behind them).
- Paired A/B on the same frame (`tools/rb_sweep.sh`, lab `rbpairp near move lum`; identical settings score exactly 0): nearer 1.03 / 1.15 / 1.30 and move 0.0008 / 0.003 change the box by under 0.1 %; the brightness rule (lum 0.15..5) changes nothing at all (branch not taken; to check). Thresholds are not the lever. Next: the outline band (depth at half size against full-size colour, Rift Apart step 9) and glows.
- Build 70 sha256 85c27b037c58613bcc8b7c9ece79b6c6142426cc5aff325fd3c56e7a3d9bfe69.

## 2026-12-04 (RigB, 72 Hz null): build 71, outline rule (exe 1.0.26.0)

- Idea: just outside the character, the 3x3 nearest pick in Resolve (own map max, PickDepth) chooses the character's depth, so the held character colour lands where the drawn eye sees background. New Resolve rules on the centre texel only (constant `edge`, lab `rbedge`, paired B as 4th arg of `rbpairp`): bit 1 own centre clearly nearer than drawn centre -> drawn; bit 2 own centre empty and drawn centre not -> drawn.
- Paired sweep (`tools/rb_sweep.sh`, native lab, DLSS Performance, fast spins, character box / whole picture, share off by more than 24): identity exactly 0. Rule 1: box +0.12, whole +0.07 (worse). Rule 2: box -0.81 / whole -0.54, repeat run box -0.62 / whole -0.34 (and -0.53 / -0.33 with a dead bit, same rule). Rules 1+2: box -0.16. So rule 2 alone, about a 10 % cut in the character box. Default now 2.
- Test tab row "Rebuilt outline" On (2, default) / Off (0), live, not saved. Smoke `tools/rb71.sh` (Rebuilt from the ini, 72 Hz): row toggles, 0 exceptions, menu shot `evidence/WoLongVR/2026-12-04/b71/menu_on_menu.png`.
- Still open: the glowing horn flames (no depth) and the remaining outline errors; the lum rule never fires.
- Build 71 sha256 d535ad6f9cf3c0f694af782b76a81a9343f7b5f49a81638bbac14c9cafe4d1b8, on RigA (deployed 11:53).

## 2026-12-04 (RigB, 72 Hz null): build 72, blended edge colours (exe 1.0.26.0)

- Error map (char box, build 71 rule on, fast spin, `evidence/WoLongVR/2026-12-04/b71/err_*.png`, `zoom.png`): most remaining error is thin copies of outlines left on the background (left of the arm, skirt fringes) and doubled tree branches, then grass sway. Cause: held colour next to a depth step is a blend of both sides (antialiasing, DLSS); fetched with the background's depth it travels with the background and leaves a faint outline copy.
- Resolve edge bit 4: after picking the held fetch point, read held depth 3x3 there; if any is nearer than this point by more than nearer^2 (1.07^2), take the drawn eye (when it has something). Bit 8 (clearly farther, the inside of the outline) tested too: no gain.
- Paired, A = build 71 (edge 2): B = 6 box -0.46 / -0.32 / (bit 4 alone) -0.35, whole -0.84 / -0.19 / -0.14; B = 10 box +0.01; B = 14 box -0.16. Zoom `b71/zoom_e6.png`: the doubled branches are gone in B. Default now 6.
- Test row "Rebuilt outline": Full (6, default) / Character only (2) / Off (0). Smoke `tools/rb71.sh` (now writes b72): cycles 0, 2, 6, 0 exceptions, rebuild 360 of 360.
- Not done: glowing flames (no depth of their own), staircase on thin branches (depth at scene size).
- Build 72 sha256 06fdb88420db8815fff759d0c00e9f20ef734724fe8af93c5352de3d9f246a1c, on RigA (deployed).
- Crash during the save load of a native lab launch (sweep, build 72): WoLong.exe+1877bc9 c0000005, stack +187abaf +4137608 +1376c6f, 62 s in, 3 s after "CACHE mapper ... in entry 7", before any lab command. Build 72's change (Resolve shader, only runs in the rebuild) was not active. Second load crash of this kind (build 58: +18c7483). Rerun next; watch for it.
- Brightness rule (own 5, Resolve's lum branch): it never ran because the Stereo row's mode 6 sets own 4; only mode 7 sets 5. Paired A = mode 6, B = mode 7 (`rbpair ... 6 7`), edge 6, lum 0.25 / 0.45 / 0.6 / 0.6 / 0.8 / 1.5: box +0.27 / +0.11 / -0.22 / +0.02 / 0.00 / 0.00. Noise level, no gain: left off. Glowing flames (no depth) not fixable this way; kept as a known limit (as in Rift Apart).

## 2026-12-04 (RigB): video cutscenes already reach the HUD panel

- Title menu > Theater plays the story cutscenes (list: Yellow Heaven Must Rise, A Token of Bonds, ...). "Yellow Heaven Must Rise" is a video: it is drawn into the layout (UI) plane ("video_texture", HOOK_MAP RENDER_END), so the eye pictures are black and the whole video is in the HUD picture (`evidence/WoLongVR/2026-12-04/video/cs.png`: hud left, eye right). UI covers 97 to 100 %, the void is on ("VOID on" at 216 s), so the headset gets the video on the HUD panel (16:9, HudSize 1.5 at 1.6 m) with black around it. Subtitles are in the same picture. Nothing to build for "video cutscenes on a panel"; only Steve's view in the headset (size, distance) is open.
- Boot logos (Team NINJA) and the autosave notice go the same way (void on at 13 s).
- RigB saves backed up to C:\VRLab\backups\WoLongVR_saves_<date> before the menu run (nothing was saved).

## 2026-12-04 (RigB, native): eye-mismatch hunt, spirit attacks and combat

- `tools/spirit.sh` at the fort start: spirit attack (Y held), martial art (RB+Y), light combo (X x3), idle; at each, the right eye rebuilt from the left eye only (`rbpair ... 1 1`) and the real right eye of the same frame. Differences over 40 levels opened by 7 px (`spirit/sheet.png`): only thin edges at occlusions (branches, the banner pole), 0.2 to 0.8 % of pixels, same as idle. The spirit attack's gold effects, the martial art flames and the slash trails match between the eyes. No per-eye screen-space effect found.
- Theater entries "Yellow Heaven Must Rise" and "A Token of Bonds" are videos, so DOF in real-time cutscenes cannot be checked there (DOF is off in the baseline anyway).
- Trap: visiting the Theater makes the title menu remember its cursor there (system save), so `fort_start.sh` then opens the Theater. Restored `SYSTEMSAVEDATA00\SAVEDATA.BIN` from `C:\VRLab\backups\WoLongVR_saves_20261204_1238` (the post-Theater copy is `C:\VRLab\backups\SYSTEMSAVE_after_theater.BIN`). Back up the system save before any title-menu work.

## 2026-12-04 (RigB): build 73, settings buttons

- Performance tab buttons (STANDARDS items 5, 6): "Load VR baseline settings" and "Load best VR performance" set ini [Settings] LoadPreset 1 or 2 (press again cancels, the row shows "Next launch"); VrBaseline applies it before the game reads graphics_option.json and clears it. Baseline = first-install set (Custom, Window, VSync off, AO, SSR, motion blur, CA, film grain, DOF, lens flare off) plus volumetric clouds off and game_mode FPS_PRIORITY. Best performance = baseline plus shadow_quality, shadow_distance, model_lod, volumetric_fog LOW, subsurface_scattering OFF, rendering_resolution 100%, DLSS on (Performance only if it was off). Textures untouched.
- "LOW" is a value name in the exe; the game kept the file as written after a full run (`evidence/WoLongVR/2026-12-04/b73/graphics_option_after.json`). RigB fort start, native, 72 Hz null, DLSS Balanced: GPU busy per draw 8.77 to 8.84 ms before, 8.51 to 8.57 after (about 3 %). RigB's file and ini restored afterwards.
- Menu shot `b73/menu_set.png`; MENU log shows set and cancel.
- Build 73 sha256 aaea84d083e0f636a5864ed7fcb04452543ae628ccaa0fd241a69f99e9642c5f, on RigA.

## 2026-12-04 (RigB, 144 Hz null, native, DLSS Balanced): rest screen slowdown, build 74 (exe 1.0.26.0)
Steve, build 73: performance tanks in the rest screen (flag at the start, RT Rest: black and white, level up). His log: GPU per draw 8.5 to 15.5 ms.
- Lab tools added: `freezevr 1` (game time step 0 in VR too, so the bandit on the lab save cannot close the rest screen), `nodegpu` / `nodegpuread` (GPU timestamp before every render node of one left eye draw, through the engine's 0x71 callback command), `drawgpu <node>` (timestamp before every draw, indexed draw, dispatch and ExecuteIndirect on all command lists during that draw, with pixel shader id and viewport; read sorted by GPU time inside the node's window), `psskip <hash>` (leave out draws whose pipeline has that pixel shader). Scripts `tools/rest3.sh` to `rest6.sh`.
- Same 308 render nodes in both states. Node 290 (vtable exe+2965528, late post processing) goes from about 4 ms to 8.3 to 9.5 ms. Skipping whole node vtables (fog 29353a0 and 15 others) changed nothing.
- Inside node 290's window, the work sits on worker command lists. One extra draw only in the rest screen: DrawIndexedInstanced 6 indices (full screen quad) at 4200x3652, pixel shader id a7684d2416cff1a1 (first 8 bytes of the shader container hash, from a CreateGraphicsPipelineState hook installed at D3D12CreateDevice), 7.1 to 7.3 ms. The pipeline is made the first time the rest screen opens.
- Leaving that draw out (`psskip`): 15.5 to 9.2 ms, same as normal play. Picture: the world in full colour instead of black and white with ink fog (evidence 2026-12-04/rest g_pair.png). Nothing else changes; HUD panel unaffected.
- Build 74: menu Performance > Rest screen filter, Fast (default, ini RestFilter 0) leaves the draw out, Game's keeps it. Live. Log line `REST filter draws left out N`. Verified: rest screen 9.2 to 9.5 ms with Fast (b74.txt), toggled both ways from the menu (b74 smoke).
- Draw hooks (SetPipelineState, DrawInstanced, DrawIndexedInstanced, Dispatch, RSSetViewports, ExecuteIndirect) now always installed at device creation; cost one thread-local compare per pipeline change.

## 2026-12-04 (RigB, 72 Hz null): Rebuilt outline at full stick speed
Steve, build 73: Full shimmers more in branches; ghosting around the character similar in all three; measure with full speed spins. Paired A/B, rs 1.0 both ways (`tools/rb_full.sh`), character box share off by more than 24:
| Outline | Box | Whole |
|---|---|---|
| Off | 7.89 % (control 7.89 %) | 7.78 % |
| Character only | 6.25 % (A 7.17) | 6.27 % |
| Full | 5.60 % (A 7.05) | 5.01 % |
At rs 0.7 (build 72) the box was about 3 to 4 %. The same-frame lab does not see DLSS trailing in the drawn eye, which Steve may be seeing. Default back to Character only in build 74.

## 2026-12-04 (RigB): build 75, in-world labels in Rebuilt Stereo and in-engine cutscene speed (exe 1.0.26.0)
Steve, build 74: NPC names and prompts like RT Rest doubled in Rebuilt Stereo (the screen HUD did not); in-engine Theater scenes at about 2x with flames out of place; the Theater video judders.
- Labels: the HUD panel takes the UI over black (colour) and over white (see-through mask). In Rebuilt Stereo they came from the left-eye draw and the next right-eye draw, a tick and an eye apart. Fixed HUD elements match, world-placed labels do not. Measured at full stick speed (`tools/ui75.sh`, evidence 2026-12-04/ui75b, crops.png): RT Rest prompt shifted 35 to 80 px between the two pictures without the fix, 0 to 5 px with it.
- Build 75 fix (ini UiDual, default 1, lab `uidual`): in Rebuilt Stereo the left-eye draw runs the UI layout node twice, over black then over white (callback flags 0x1000 black, 0x2000 clear white, 0x4000 store as white); right-eye draws keep no HUD picture (0x8000). Running the layout node twice in one draw works (UIDUAL about 80 second passes a second, no faults).
- Theater: entries 1 to 4 are videos (UI plane), 5 to 7 in-engine. On scene start the game writes 30 to its frame rate (app +0x484: "RATE game frame rate 30 -> 144"); the scene steps a fixed 1/30 per tick and ignores the time step. Flat game without the mod (`tools/theater_time.sh 5 flat`): "Awakening by the River" 73 s. With the mod at 144 Hz: about 19 s.
- Build 75 fix (ini CutsceneRate, default 1, lab `cinerate`): when the game asks for 40 ticks a second or fewer, the mod keeps that rate (each tick shown for several headset frames, the runtime reprojects), and Rebuilt Stereo draws both eyes per tick meanwhile. At the end the game writes its earlier rate back (logged "the game asks for 144"), and the mod's normal rate returns. Lab: 150 ticks per 5 s during the scene, scene 75.2 to 148.1 s = 73 s, then 720 ticks per 5 s.
- Theater video judder: not changed. The video is drawn into the UI at its own frame rate and shown on the HUD panel at 72 Hz.
- Smoke test of build 75 in gameplay: lost (the log was overwritten by the ghosting thread's launch); redo before hand-off.

## 2026-12-04 night: build 76 (flames after Theater, cutscene screen, see-through void). Exe 1.0.26.0.

Steve, build 75: Theater speed right; in-engine Theater scenes at 30 fps, some shots cross-eyed, fires and torches wrong after Theater > title > Continue (right after a fresh launch); level up screen tilts with the head and the character shows through it.
- Fires after Theater: the effect display lists were remembered in a fixed set of 32 and never dropped. Steve's 87 s RigA log already had 23; RigB after Theater, title, Continue and the rest screens reached 32 with 2 replaced (`evidence/WoLongVR/2026-12-04/b76b/after.log`). With the old code, lists past 32 got no eye camera, so their fires had no parallax. Build 76 keeps each list's last begin time, writes only lists begun in the last second, and replaces the oldest when full (log: `lists N, active N, replaced N`). Not verified in a headset.
- Cutscene clock: `tools/clockscan.py` (3 reads 6 s apart in Theater entry 5, 1 GB of private memory) found only frame counters since start, no scene clock near 0. Running the scene at 72 with a corrected clock is not possible without it.
- Stereo in Theater entry 5 at RigB's lens (`b76/th5_N` pairs, eye_check at quarter size): far parallax 0 to -10 px, near negative (right way), vertical mean under 3 px. Not cross-eyed on RigB; Steve's lens is off-centre, so a centre-based post effect could still shift the eyes there (Death Stranding's cause, build 71 there). Not found.
- Build 76 answer: General > Cutscenes, Screen (default) or 3D (ini CutsceneView 0/1, lab `cutview`). Screen: while the game asks for 30 ticks (cutscene rate), both eyes draw with the game's own camera and vertical FOV (+0x148), shaped to the eye picture; the XR side clears the eyes to black and draws the left eye picture on the HUD panel's rect (HudRect, eye aspect). Headset window shots `b76b/scr_1..3.png` (screen in black), `3d_1.png` (3D). The rest screen also asks for 30 at one point (`after.log` 380 s), so it gets the screen too.
- Level up / see-through screens: coverage now also counts HUD alpha over 96 (log `see-through N%`). Rest menu: 28 % solid, 100 % see-through; play 4 % / 15 %. Void when see-through > VoidSoft (default 95 %, ini VoidSoft, lab `voidsoft`). Panels (HUD, cutscene screen) do not tilt with the game camera while the void or the screen is up. Default 95 set from these readings, not yet seen live.

## 2026-12-04 (RigB, 72 Hz null, ghost worktree, builds 74g1 to 74g3): character ghost in Rebuilt Stereo
Steve, build 74: no change in the ghost around the character during full speed stick spins and head turns. Worked in C:\VRLab\games\WoLongVR_ghost (branch claude/project-thread-gwd224), lab builds 74g1 to 74g3, exe 1.0.26.0. Scoring: native lab, right eye rebuilt from the left eye and the held picture, paired A/B on the same frame (`rbpair`), rs 1.0 both ways, share of pixels off by more than 24 in the character box (x 35 to 65 %, y 40 to 95 %) and in the whole picture. A = outline 2 (build 74 Character only). Few frames per row (2 to 4, readbacks get lost), so differences under about 0.2 points are noise level.

**H1, Resolve2 (outline bit 16, Fable's two-sided depth check and hole walk): refuted as a fix.** DLSS Performance, evidence ghost_p:
| B | spin | box A | box B | box B-A | whole B-A |
|---|---|---|---|---|---|
| 2 (control) | left | 2.52 | 2.52 | 0.00 | 0.00 |
| 2 (control) | right | 3.77 | 3.77 | 0.00 | 0.00 |
| 18 | left | 3.91 | 3.87 | -0.03 | +0.21 |
| 18 | right | 3.36 | 3.43 | +0.07 | +0.03 |
Source view (`rbpairf -1`): 87.7 % of the box from the held picture, 9.95 % filled (bands beside leg, spear, pole), 0 last resort. Filling the bands differently changes nothing measurable.

**H2, matrices out of step at Present: refuted.** Steve's RigA log riga_20261204_165433: VIEWS lag 0.00, max 0 in all 93 windows. The matrices are written on the window thread that calls Present. 74g1 adds a ring keyed by draw number anyway (`rbring`, log RBRING): 361 uses per 5 s, 0 differ from the live matrices, 0 missing. Kept as a safety net, zero difference.

**End to end (real alternate eye, `eyesnc 16`, evidence ghost_e2e):** the character lands in the right place in both drawn and rebuilt frames (steady 4 to 6 px steps per frame). The visible error is in rebuilt frames only: hair plume, fur and spike tips speckled or broken, thin branches torn into horizontal slivers (ghost_e2e\e2r1_zoom.jpg, e2r1_fur.png; ghost_fringe_up\up_hair_rebuilt_2_66_98.png). Each eye alternates drawn and rebuilt, so this thin detail flickers at 36 Hz per eye: most likely what Steve sees as ghosting. H3 (DLSS trailing only in the drawn eye): no left/right difference seen in drawn frames (by eye, not measured). H4 (jitter sign per axis): not tested.

**Fringe rule (74g3, outline bits 32 and 64; 66 = 2+64 radius 4, 98 = 2+32+64 radius 6):** in the own path, if a nearer depth from the held picture lies within the radius and the drawn depth agrees there, the pixel takes the nearer thing, so thin hair and tips next to the character move with it.
| DLSS | B | spin | box A | box B | box B-A | whole B-A | evidence |
|---|---|---|---|---|---|---|---|
| Performance | 2 (control) | left / right | 5.79 / 6.88 | same | 0.00 / 0.00 | 0.00 / 0.00 | ghost_fringe |
| Performance | 66 | left | 6.38 | 6.21 | -0.17 | -0.10 | ghost_fringe |
| Performance | 66 | right | 7.35 | 7.22 | -0.13 | -0.04 | ghost_fringe |
| Ultra Perf. | 2 (control) | left / right | 6.06 / 6.68 | same | 0.00 / 0.00 | 0.00 / 0.00 | ghost_fringe_up |
| Ultra Perf. | 66 | left | 7.81 | 7.51 | -0.30 | -0.15 | ghost_fringe_up |
| Ultra Perf. | 66 | right | 5.95 | 5.83 | -0.11 | -0.10 | ghost_fringe_up |
| Ultra Perf. | 98 | left | 7.29 | 7.29 | 0.00 | -0.02 | ghost_fringe_up |
| Ultra Perf. | 98 | right | 5.94 | 5.90 | -0.04 | -0.08 | ghost_fringe_up |
66 is better in all four rows, by 2 to 4 % of the error, not a fix. Rebuilt frames show a fuller hair plume with 66, with hard clipped edges; spike tips still break. GPU cost and foliage shimmer: not measured.

**Conclusion:** none of H1, H2 or the fringe rule removes the ghost. The broken thin detail in the rebuilt eye is the depth splat's limit (one depth sample per DLSS input pixel, hair and tips are thinner than that). A real fix needs the thin detail from a drawn picture, for example the character drawn in both eyes each tick or a depth source at output size; that is a design question, not a tuning value.

Lab notes: `lab.py cmd` appends to the game's shared command file, and a game launched later reads whatever is queued. On 2026-12-04 about 23:50Z a ghost run whose game was not running queued its commands and Phase 2's build 75 ran them, and its final stop probably closed that game. The ghost scripts now send nothing unless the lock is ghost's and the game is the pid the run launched (tools/gh_guard.sh), and empty the command file only while no game runs and the lock is held. A full C: (about 23:19Z) cut steamvr.vrsettings to defaults and emptied graphics_option.json (crash at 19 s in sl.common.dll): restored from C:\VRLab\backup\steamvr.vrsettings.ailvr_bak (null 144 Hz, render 3432x2984, recommended 4200x3652; tools/gh_vrsettings_fix.py) and C:\VRLab\backups\WoLongVR_saves_20261204_1655; the cut copies are in C:\VRLab\backup (.cut_20261204).

## 2026-12-05 (RigB, 72 Hz null, ghost lab build 74g4): DLSS in the drawn eye (H3), jitter sign (H4), where the breakup starts
74g4 = 74g3 plus lab `rbjitb sx sy` (the paired B's jitter correction sign per axis, 0 = none, `rbjitb off`). xinput1_4.dll sha256 2207abbc98e4a4aca4dd5de000d63cbe9f790c43f18c3276a507e87bf3ebca70, exe 1.0.26.0. Script tools/gh_checks.sh, scorer tools/gh_chk_score.py (raw dumps deleted after scoring). One launch per DLSS mode: evidence\WoLongVR\2026-12-05\ghost_chk_up (Ultra Performance, scene 1400x1217) and ghost_chk_p (Performance, scene 2100x1826).

**H3, DLSS in the drawn eye of real Rebuilt Stereo: refuted.**
- `slconst` during a full speed spin (alternate eye on, Rebuilt motion Matched): the game's clipToPrevClip against the mod's inverse(current) x previous over the eye's own last draw, ratio of the off-identity parts 0.97 to 0.99 for both eyes (16 calls per launch, both DLSS modes). Each eye's matrix spans that eye's two ticks.
- Motion vectors (mv_probe.py on rbdump): game = -2.00 x the two-tick camera motion, correlation 1.000, both eyes, spin and head sway, both DLSS modes. The 2026-12-03 "left 2.0, right 1.0" no longer holds with this build.
- Drawn frames during full speed spins (eyesnc, 16 frames each way), mean abs Laplacian of luminance (higher = sharper or noisier):

| DLSS | frames | eye | native | Rebuilt mode, drawn | Rebuilt mode, rebuilt |
|---|---|---|---|---|---|
| Ultra Perf. | box | L | 6.06 (1.08) | 6.71 (0.16) | 9.03 (0.75) |
| Ultra Perf. | box | R | 6.07 (1.09) | 6.72 (0.16) | 9.19 (0.75) |
| Ultra Perf. | hair | L / R | 5.72 / 5.71 | 6.63 / 6.62 | 8.91 / 9.02 |
| Performance | box | L | 9.53 (1.45) | 10.81 (0.48) | 12.32 (1.54) |
| Performance | box | R | 9.51 (1.44) | 10.76 (0.55) | 12.31 (1.44) |
| Performance | hair | L / R | 8.82 / 8.81 | 9.86 / 9.77 | 11.26 / 11.46 |

Drawn frames in Rebuilt mode are not softer than native (slightly more edge energy, about 10 %), and left equals right. No trailing in the crops (ghost_chk_up\hair_drawn_native_vs_rebuiltmode.png: native L, native R, drawn L, drawn R, rebuilt L, rebuilt R). The rebuilt frames carry the extra edge energy: speckled hair, torn banner pole and cloth strands. HistBefore's A/B choice not probed (no left/right difference to explain).

**H4, jitter sign: refuted as a cause.** Native lab, paired on the same frame, A = +1 +1. Box share off by more than 24, B-A mean (spread), 2 to 6 frames per row (readbacks lost):

| B | UP still | UP slow spin | Perf still | Perf slow spin |
|---|---|---|---|---|
| +1 +1 control | 0.00 (0.00) | 0.00 (0.00) | 0.00 (0.00) | 0.00 (0.00) |
| none | -0.04 (0.02) | -0.05 (0.04) | -0.03 (0.02) | -0.02 (0.02) |
| x +1, y -1 | -0.00 (0.01) | -0.04 (0.04) | -0.01 (0.01) | -0.03 (0.04) |
| x -1, y +1 | -0.19 (0.03) | -0.10 (0.05) | -0.07 (0.06) | -0.13 (0.04) |
| -1 -1 | -0.17 (0.18) | -0.11 (0.09) | -0.13 (0.12) | -0.13 (0.12) |

Whole picture changes 0.09 or less. Flipping x is a little better in all four columns (about 3 to 5 % of the error) but nowhere near the ghost; no visible difference.

**Where the breakup is.**
- Still vs spin: in the same-frame lab the rebuilt hair matches the real eye both standing with head sway and in a slow spin (ghost_chk_up\hair_still_vs_spin_real_rebuilt.png); in real alternate eye mode it breaks up during full speed spins (ghost_chk_up\hair_drawn_native_vs_rebuiltmode.png, last two tiles). Real alternate eye standing still was not captured, so not verified there.
- Depth, not colour: in the scene size depth the hair plume is already a cloud of separate pixels (dithered hair), while the spikes and horns are solid (ghost_chk_up\mvspin_1_depth0_hair.png at 1400x1217; ghost_chk_p\mvsway_1_depth0_hair.png at 2100x1826, standing still, speckled edge). The splat can only move what the depth holds, so the gaps between hair pixels take the background.

## 2026-12-05 (RigB, 72 Hz null, ghost lab build 74g5): closed depth for dithered hair
74g5 = 74g4 plus a Close pass for the rebuild only (never for the game or DLSS): for each depth texel of the drawn eye and of the held eye, nearest = largest depth (reversed Z) within radius r; if the texel is more than `nearer` (1.07) farther than that, and at least `min` texels of the window are within 7 % of nearest, with such texels on opposite sides (opposite quadrants or both ends of a row or column, which a hole between dots has and a pixel just outside a solid edge does not), it takes nearest and the motion vector of the texel that supplied it. Every later read (both splats, PickDepth, the edge rules) uses the closed depth and vectors. Lab `rbclose r min`, `rbcloseb r min` (paired B), `rbclosetol`; log RBCLOSE. Default off. xinput1_4.dll sha256 1a4a256e97712db113e05dcda51b4414d4cd93cc682d6e9ad671b23299317c17, exe 1.0.26.0. Script tools/gh_close.sh, scorer tools/gh_close_score.py.

**Dot pattern (before choosing r):** in the scene size depth the hair gaps are 3 texels at the median, 80 % at most 4, 90 % at most 6, the same at Ultra Performance (1400x1217) and Performance (2100x1826) (2026-12-05 ghost_chk crops). The motion vectors are dotted the same way: Performance, full speed spin, hair zone: vector length 4.1 texels on the dots (character solid 4.5) and 65 in the gaps (background 74); Ultra Performance 30 on dots, 50 in gaps (solid 4, background 58; the coarser zone mixes in more background). Radius 1, 2 and 3 tested; min 3, 8 and 16 (a third of the window).

**Real Rebuilt Stereo, full speed spins both ways (eyesnc, 32 rebuilt and 32 drawn frames per row), hair band edge energy, rebuilt / drawn:**
| r | Ultra Perf. | Performance |
|---|---|---|
| 0 (off) | 1.33 | 1.21 |
| 1 | 1.34 | 1.10 |
| 2 | 1.23 | 1.14 |
| 3 | 1.20 | 1.12 |
Crops (ghost_close_up\spin_hair_by_r.png, ghost_close_p\spin_hair_by_r.png): the hair plume holds together with r 2 and 3; the glowing fire strands around the head still break into dotted lines (likely not in the depth at all), spike and horn outlines do not grow.

**Standing still with head sway, real Rebuilt Stereo (not captured before):** rebuilt hair 0.90 to 0.92 of drawn (slightly softer, no breakup), r 2 the same (0.89 to 0.90). So the breakup is a fast motion problem.

**Native lab paired on the same frame (A = off), box share off by more than 24, B-A (spread):**
| r | UP spin left | UP spin right | Perf spin left | Perf spin right | whole picture |
|---|---|---|---|---|---|
| 0 control | 0.00 (0.00) | 0.00 (0.00) | 0.00 (0.00) | 0.00 (0.00) | 0.00 |
| 1 | -0.23 (0.08) | -0.19 (0.03) | -0.21 (0.12) | -0.24 (0.08) | -0.07 to -0.13 |
| 2 | -0.27 (0.14) | -0.29 (0.17) | -0.27 (0.20) | -0.22 (0.10) | -0.11 to -0.14 |
| 3 | -0.12 (0.05) | -0.23 (0.18) | -0.07 (0.10) | -0.09 (0.22) | -0.05 to -0.10 |
r 2 standing with head sway: -0.02 box, 0.00 whole. 3 to 6 frames per row. The whole picture improves too, so branches and grass are not hurt (paired_still_tree_real_A_B.png).

**Cost:** GPU per draw (left + right) standing in Rebuilt Stereo, r 2 / off alternating: Ultra Perf. 16.75 to 16.96 / 16.73 to 16.83 ms, Performance 17.13 to 17.22 / 17.15 to 17.19 ms: no difference visible. This counter may not include the rebuild's own command list, so the pass cost itself is not verified (estimate: 25 texel reads per texel per eye at scene size, well under 0.3 ms).

**Recommendation:** r 2, min 8 as the default once Steve has seen it. It removes about a quarter of the hair breakup at Ultra Performance and about a third at Performance (excess edge energy 0.33 to 0.23, 0.21 to 0.14), not all of it. Menu: a Test row "Rebuilt hair fill" Off / On (r 2, min 8), ini RbClose.

## 2026-12-05 (RigB, 72 Hz null, DLSS Balanced, ghost lab build 74g6): Rebuilt hair fill menu row, smoke, pass cost
74g6 = origin/main 07f4bb3 (Phase 2 build 76) merged with the ghost branch, plus Test row "Rebuilt hair fill" (Off / On, live, ini [Settings] RbClose, default On = closed depth r 2 min 8; lab `rbclose r min` kept) and GPU timestamps around each rebuild command list (log RBTIME, per rebuild, without / with the hair fill / paired second). xinput1_4.dll sha256 02ad687c25c7448f1b1ccb1bb7105792def9aa6331b20b85cde5b7e11e734a0d, exe 1.0.26.0, sigcheck 200 of 200. Version string still "build 76" (Phase 2 sets 77 when it merges).
Smoke (tools/gh_smoke.sh, evidence 2026-12-05\ghost_smoke74g6, one launch, ini without RbClose and StereoMode 1):
- `STEREO Rebuilt Stereo (from the ini)`; no RbClose key gave the fill On (RBCLOSE 361 closed rebuilds per 5 s, r 2 min 8); the ini got RbClose=1.000 when the menu saved.
- Menu Test > Rebuilt hair fill toggled Off and On (MENU lines, menu_on.png, menu_off.png); rebuilds 360 to 361 per 5 s throughout, 0 busy.
- Native stereo (rebuild 0, alteye 0) with the row On: no rebuild, no RBCLOSE, no RBTIME lines after the switch (the pass runs only inside the rebuild).
- General > Cutscenes (Phase 2's row) shows and toggles Screen to 3D and back (MENU lines, menu_cut.png, menu_cut3d.png).
- 0 exceptions.
Pass cost by GPU timestamps, per rebuild (one per tick), standing and spinning at the fort, DLSS Balanced 4200x3652 output, 1400x1217 scene (RigB is GPU-bound): without the fill 0.635 to 0.782 ms, with it 0.957 to 1.077 ms, so the fill adds about 0.3 ms per rebuild (0.25 to 0.33 ms across the windows), at the top of the 0.3 ms budget.

## 2026-12-05: build 77 froze on RigA at the first VR frame; build 78

Steve's RigA log (`evidence/WoLongVR/2026-12-04/riga_20261204_231953_WoLongVR.log`, build 77, Rebuilt Stereo from the ini, eyes 4336x3772): normal to "PRESENT desktop window freed" at 15.08 s, then nothing (no "RENDERSIZE back buffer now", no "XR ring ready"); SteamVR ended the session at 28.6 s. The window thread stopped between its first freed Present and the next frame's back buffer read, before any rebuild ran (so the close textures and timestamps the ghosting thread suspected were not yet in use).
- Not reproduced on RigB: build 77 and build 78 both start with Steve's ini (fetched with riga_logs, eyes set to RigB's) in Rebuilt Stereo and run (`evidence/WoLongVR/2026-12-05/hang/rb_ini.log`, `rb_ini_b78.log`); native start smoke `b78/smoke.log` clean.
- Build 78: the ghosting thread's 99098fc (close textures not released on resize, timestamps only with `rbtime 1`) and a watchdog: step numbers at each stage of the frame's end, logged as "WATCHDOG no Present for N s: window thread at step N (...)" after 5 s without a Present. lab.json riga logs now also fetch WoLongVR.ini.

## Build 79 (2026-12-05, exe 1.0.26.0, DLL sha256 939d18122f403e95...)
- Steve's build 78 log: the first Theater video asked for 30 ticks, so the cutscene block turned on (rate 30, CUTSCENE screen) while the video's VOID was up: a 3D screen under the video and the video at 30. Fix: no cutscene rate or screen while the VOID is on (`wxr::VoidNow()`), and the screen is not drawn while the VOID is up. RigB `evidence/WoLongVR/2026-12-05/b79/theater.log`: entry 1 asks for 30 at 127 s, rate stays 72, no CUTSCENE line. Verified by log (RigB's Headset Window does not show the quad the video is on).
- Screen now 16:9: HeadCamera cinema FOV width tan = tan(v/2) x 16/9, HudRect aspect 16/9. RigB headset shot `b79/e5_1.png`: rectangle 1.584 in the window against 1.003 for the old (eye aspect 1.15) one, so 1.82 real, 16:9 within measurement.
- Sky: RigB, same ini as Steve, standing still: sky disparity 0 px and equal fine detail in both eyes, native and Rebuilt (`b79/sky_nat`, `sky_rb`). Steve's snap 072253 shows a fine dither in the left eye and a smoother right eye: a DLSS history difference between the eyes, most likely while turning in Rebuilt Stereo (each eye's history is two ticks old). Not reproduced still. Handed to the ghosting thread (same DLSS history cause).
- Scene step probe (`tools/b79step.sh`, `tools/stepscan.py`, `evidence/WoLongVR/2026-12-05/step`): 7 float 1/30 values before Theater entry 5, 195 new during it (all f32, heap, stride 0x2400: per object). No scene clock found that runs at 1.0/s at 30 ticks and 2.4/s at 72 (clockscan keeps only real-time clocks). Poking the 195 to 1/72 with `cinerate 0`: no crash, effect unmeasured. Not the scene clock; open.

## 2026-12-05 (RigB, 72 Hz null, Steve's RigA ini, ghost lab build 74g7): whole-body ghost found, World scale 3
Steve, build 78: the ghost is the whole body (torso, face, legs), a silhouette during stick spins, standing still too.
exe 1.0.26.0. Evidence C:\VRLab\evidence\WoLongVR\2026-12-05\ghost_ws (raw dumps deleted after scoring).

**Steve's run vs the lab (riga_20261205_073256_WoLongVR.log / .ini, fpsVR History_1796454971):**
| | Steve (RigA) | lab so far (RigB) |
|---|---|---|
| World scale | **3.00** (eyes 3x as far apart in the game) | 1.00 |
| Eye size | 4336x3772 | 4200x3652 (null driver) |
| Edge margin | 0 | 1 (Small) |
| Decoupled pitch | Off | On |
| Picture | Panel | Auto |
| DLSS | Balanced | Balanced / Performance / Ultra Perf. |
| Headset | Pimax Dream Air, SteamVR 2.19.6, views parallel (sun at the same pixel in both eyes) | null driver |
| Pacing | 72 Hz in play (360 pairs per 5 s, VIEWS lag 0), 0 dropped; fpsVR 11080 of 29408 frames reprojected, mostly in cutscenes (game at 30 for about 170 s) | 72 |
His snapshot WoLongVR_20261205_071800 (evidence ghost_round3\steve_071800_L_player.jpg): the left eye shows a dotted copy of the whole body (back, arm, spear) beside the real one, about 150 px at snapshot scale. The other eye is clean.

**Cause (shader reading plus runs):** in the rebuilt eye, the band beside the character that the drawn eye cannot see (as wide as the stereo parallax) must come from the eye's own last picture, which is one tick old (corrected 2026-12-06, see below; only each eye's DLSS history is two ticks old). In a spin, the side the camera reveals was behind the character in that picture too, so neither picture has the spot. Resolve (outline 2, default) then takes a far guess and fetches the drawn eye at about the same place: the character itself. At World scale 1 that band is a thin outline; at 3 it is a full copy of the body. It shows in one eye per spin direction: the left eye in spins to the right, the right eye in spins to the left. Build 75's Resolve2 (outline bit 16) was written for exactly this, but was scored in the native lab pair (held picture one tick old, band 1x), where the case barely exists: "no measurable change" then.

**Runs (real Rebuilt Stereo, standing, full-speed stick spin, eyesnc 16):**
- World scale 1 (flip_w1r.jpg): rebuilt frames close to drawn.
- World scale 3 (flip_w3r1.jpg, flip_w3l1.jpg, zoom_body_w3drawn_w3reb_r2reb_w1reb.jpg): second arm and body edge left of the body in the rebuilt left eye (spin right), doubled spear and staff right of the body in the rebuilt right eye (spin left). This is Steve's silhouette.
- World scale 3 + Resolve2 (outline 18, flip_r2r.jpg, cmp_default_vs_resolve2.jpg): the body copy is gone; the band holds stretched background (some blocky smear).
- World scale 3 + head sway 4 deg 1.5 Hz + slide 3 cm 1.2 Hz (flip_hmr.jpg): same as without.
- Numbers did not separate the cases (side-band edge energy rebuilt/drawn 1.11 / 1.10 / 1.07; neighbour-frame metrics equal for drawn and rebuilt because each eye alternates). Body brightness rebuilt vs drawn: mean 94.4 vs 94.6, histogram distance 0.009 (item d: no brightness difference). The finding rests on the crops.
- Native lab pair (one-tick held, not the real case): box off by 24: 7.26 % (ws 1) vs 7.23 % (ws 3).

**Ghost capture row (74g7, Test tab):** Armed makes 16 staging textures (centre crop x 18-72 %, y 30-97 %); stick |rx| > 29000 held 0.5 s with the menu closed starts it; the next 8 shown pairs are copied in the frame (CopySubresourceRegion, 0.01 ms), read back later and written as JPEG by worker threads to vrlab_snaps (index.txt, so riga_snaps fetches them), named WoLongVR_ghost_<time>_<k>_d<draw>_<L|R>_<drawn|rebuilt>.jpg. Log GHOSTCAP per frame: draw, slot, lag, eye drawn, eye rebuilt, camera yaw and step (2.72 deg per pair at full stick), pair time. First run: works, 16 files 2268x2447, menu shows Armed then "Off (capture taken)", 0 exceptions; but reading a whole picture per frame took 6 ms and cost 8 pairs (XRSTAT no slot 8). 74g7b reads a sixth per frame.

## 2026-12-05 (RigB, 72 Hz null, Steve's RigA ini, ghost lab build 74g8 on build 79): Fill gaps for every World scale, default
Steve asked for a rebuild that is right at any World scale. exe 1.0.26.0. Evidence ghost_scaleUP, ghost_scaleP, ghost_smoke74g8, ghost_text74g8.
- **Reach from geometry.** Resolve2's walk for a spot neither picture saw was a fixed 24 depth texels. Now per rebuild on the CPU (RbGapReach): reach = focal (depth texels, |col0|/|col3| of the eye's VP x width / 2) x distance between the two eyes' cameras (row 2 of the inverse VP) / 100 game units (cm, a near thing), x 1.25 + 4, clamped 8..192; walk steps 1 up to 8 texels, 2 up to 32, then 4. Log RBGAP. Measured: eyes 6.30 / 12.60 / 18.90 units apart at World scale 1 / 2 / 3 (IPD 63 mm x 100 x scale), focal 700 texels at Ultra Performance and 1218 at Balanced: reach 59 / 114 / 169 (UP), 192 (clamped) at Balanced scale 3. Lab `rbgap near max`, `rbgapfix N` (24 = build 75).
- **Results (standing, full-speed stick spins both ways, real Rebuilt Stereo):**
| DLSS | World scale | last resort (magenta) % of box, rebuilt frames | gap walk (blue) % | paired box B-A (spread), B = Fill gaps | GPU per rebuild in spin, Character only / Fill gaps (ms) |
|---|---|---|---|---|---|
| Ultra Perf. | 1 | 0.000 | 0.90 | -0.16 (0.09) | 0.61-0.65 / 0.66-0.82 |
| Ultra Perf. | 2 | 0.000 | 1.67 | -0.16 (0.25) | |
| Ultra Perf. | 3 | 0.000 | 2.29 | -0.26 (0.19) | 0.63-0.67 / 0.64-1.05 |
| Performance | 1 | 0.000 | 1.02 | -0.17 (0.14) | 0.86-0.93 / 1.09-1.27 |
| Performance | 2 | 0.000 | 1.95 | -0.36 (0.22) | |
| Performance | 3 | 0.000 | 2.68 | -0.47 (0.20) | 0.92-1.06 / 0.94-1.59 |
  Flip-book sheets scaleN_default_vs_fill.jpg (both folders): Character only shows a second arm (spin right, left eye) and a doubled staff (spin left, right eye) at scale 2 and 3, a faint staff edge at 1; Fill gaps shows no copy at any scale. The smear at scale 3 (zoom_scale3_charonly_vs_fill.jpg): blocky, stair-stepped streaks of stretched ground beside the body, about the band's width, in the rebuilt frame only. 3 is the largest the menu allows.
- **Foliage shimmer at scale 1, head sway 6 deg 1 Hz:** frame-to-frame change in the upper box, rebuilt / drawn: 0.99 Character only, 1.00 / 0.99 Fill gaps (UP / Perf.). No extra shimmer.
- **Default now Fill gaps (outline 18)**: it removes the copy at every scale, is as good or better in the paired score, adds no shimmer, costs up to about 0.3 to 0.5 ms per rebuild during fast spins at scale 3 (5 s windows that straddle starts; standing: 1.02 vs 1.05 ms, ghost_ws2).
- Smoke ghost_smoke74g8 (Balanced, scale 3): menu shows Fill gaps at start and cycles Off, Character only, Full, Fill gaps (MENU lines); Ghost capture took 16 files; 0 exceptions; native after it ran. Menu text fits (ghost_text74g8\menu_text.png). Capture readback: XRSTAT "no slot" windows line up with the lab's own `eyes` shots, not the capture (capture windows 0).
- A launch at DLSS Ultra Performance on the build 78 base vanished at 11 s with no log line and no dump (ghost_crash1); the same script on build 79 base ran clean. Not reproduced, cause unknown.
- **Lesson for the master reference:** test at the player's settings. The lab ran World scale 1 for days while Steve played at 3; the fault scaled with it. gh_start.sh now writes Steve's newest RigA ini (gh_ini_steve.py) before every lab run and prints each setting a test changes.

## 2026-12-05 (RigB, 72 Hz null, Steve's RigA ini, ghost lab build 74g9 on build 79): Steve's sky, one eye dithered, one smooth
Steve's snapshot 20261205_072253 (Rebuilt Stereo, in play): the sky in the left eye carries the game's fine dither, the right eye is smoother (evidence 2026-12-05\sky_072253.jpg, ghost_round3\steve_sky_072253_LR_zoom3.png). exe 1.0.26.0. Evidence ghost_sky_ground, ghost_sky, ghost_sky3, ghost_sky3_default.
- **Cause: the rebuilt eye's sky is a bilinear fetch of the held picture at a fractional position**, which averages the dither away. Sky has no depth, so Resolve2 takes it from the held picture (own eye, rotated) or the drawn eye through the sky path (viz dark green / dark red), one bilinear tap. Standing still the offset is whole texels and the two match (Phase 2's finding: disparity 0, detail equal). Any head or stick motion gives fractional offsets and the rebuilt frame softens. Each eye alternates drawn / rebuilt, so a snapshot shows one sharp eye and one soft eye.
- **Not DLSS, not per-frame noise:** native (rebuild 0), same frame, left vs right sky detail 1.00 / 1.01 (still / head sway); drawn frames in Rebuilt Stereo are as sharp as each other.
- **Measured (sky crop x 20-80 %, y 3-33 %, camera pitched up; detail = mean abs Laplacian of luminance):**

| run | case | rebuilt / drawn detail, sky fetch as before (bilinear) | nearest texel (rbsky 2) | Catmull-Rom (rbsky 1) | drawn eye first (rbsky 4) |
|---|---|---|---|---|---|
| ghost_sky, eyesnc 16 per case | still | 1.00 | | | |
| | head sway 6 deg 1 Hz | 0.79 / 0.80 (L / R) | 1.01 / 0.98 | 0.92 / 0.90 | 0.62 / 0.63 |
| | slow spin | 0.96 / 0.95 | | | |
| | fast spin | 0.80 / 0.80 | 1.04 / 1.00 | 0.96 / 0.93 | 0.63 / 0.64 |

| paired on the same frame against the real eye (native lab, held one tick old) | frames | error A vs B (0-255) | detail A / real | detail B / real |
|---|---|---|---|---|
| ghost_sky3: A bilinear, B nearest, head sway / fast spin | 1 / 3 | 0.313 / 0.322, 2.047 / 2.048 | 0.78, 0.83 | 0.96, 1.01 |
| ghost_sky3: A bilinear, B Catmull-Rom | 1 / 6 | 0.592 / 0.597, 2.817 / 2.819 | 0.81, 0.82 | 0.93, 0.93 |
| ghost_sky3_default (74g9b): A new default nearest, B bilinear | 3 / 6 | 0.743 / 0.738, 2.747 / 2.746 | 0.99, 1.00 | 0.80, 0.81 |

  Error against the real eye is the same either way (within 0.01 of 255): nearest keeps the dither without moving the sky. Contrast x8 crops: ghost_sky3\sky_paired_zoom.png (real and nearest show the dither, bilinear is smooth).
- **Default now `rbsky 2` (nearest texel for the sky only)**, build 74g9b, lab dll sha256 014fba72157ca4dbb18d668f39f6ac89f40adfc8b79ef39b2103fbaeb69b2962. Lab switch `rbsky N`: 0 bilinear (as before), 1 Catmull-Rom, 2 nearest, +4 sky from the drawn eye first (worse: 0.63). `rbskyb N` for the paired B. No menu row. Not verified in a headset: whether the sky's dither crawls in whole-texel steps while turning is a headset question.
- **Ground and other surfaces** (ghost_sky_ground, camera looking down by mistake): rebuilt frames are also about 20 % softer than drawn frames while moving (0.76 to 0.84), same bilinear cause; rbsky does not touch them. Build 67 scored Catmull-Rom for all fetches 0.1 to 0.3 dB worse than bilinear, so left as is. A possible later item.
- Lab: `eyesbox x y w h` sets the eyesnc crop (fractions). Right stick up looks down in Wo Long (pad rs:0,-1 looks up).

## Build 82 (2026-12-05, exe 1.0.26.0)
- Rate field app+0x484 after Theater: the game writes 30 once at scene start (75.6 s, during the loading card, which clears 0.8 s later) and does not write its rate back at scene end or on leaving Theater; the title reload and Continue leave it alone. Build 81 then saw the stale 30 and ran the world as a cutscene (Steve). Verified RigB b82b: with the arm/disarm rule the world after Theater is at 72 in 3D.
- Steve's boot hang (riga_20261205_110650): first VR Present returns (step 4), then no Present; same as build 77. Stack logging and a minidump added to the watchdog for the next one.

## 2026-12-05 build 85: scenes with a video inside (exe 1.0.26.0, sha256 43600c45...e16fbb)
- Theater entry 2: game asks 30 at 64.9 s, in-engine on the screen from 66.3 s, then a 3.5 s full-screen video (UI covers 100 %) at 72.1 s, then in-engine again with 0 % HUD until 103 s. The game writes 30 only once, at scene start. Verified live, `evidence/WoLongVR/2026-12-05/b84/b84.log` (old rule ended the scene at the video; `e2_10.png` and `e2_15.png` show the escape) and `b85/b85.log` (fixed).
- Rule now: void inside an armed scene pauses the screen; on void clear, HUD soft coverage over 0.30 ends the scene, else it goes on. Gameplay at void clear measured 54 to 64 %, scenes 0 %.

## 2026-12-05 build 86 / 1.0 (exe 1.0.26.0, sha256 43600c45...e16fbb)
- Entry 2's mid-scene full-screen video is tick-driven: 3.5 s at 72 ticks, 8.2 s at 30 (`b84/b84.log`, `b86/b86.log`). Verified live.
- At a Quest-shaped eye picture (2688x2880) the game's UI has solid black side bars, 98 px each, 93 % of the height, in every UI frame (`b86q` hudw dumps). Not seen at 4200x3652. Verified live on RigB with the null driver set to Quest size.
- After entry 2 ended into the Theater list, the rate field read 72 once (RATE the game asks for 72): the scene disarmed.

## 2026-12-06 correction: the held picture is one tick old
- Reference 2.23 (REBUILT_STEREO.md) and this game's own Ghost captures of 2026-12-05 (evidence\WoLongVR\2026-12-05\ghost_ws*, GHOSTCAP lines): every rebuilt eye came from the eye drawn one tick earlier; the draw counter steps by 2 a tick. So the rebuilt eye's held picture is ONE tick old. Only each eye's DLSS history (its own last draw) is two ticks old. Notes above that say "two ticks" about DLSS history or the eye's own camera motion over its last draw stay right; the one that said the held picture is two ticks old (2026-12-05 cause paragraph) is corrected in place.

## 2026-12-06 build 87: DLSS jitter probe (exe 1.0.26.0, sha256 43600c45...e16fbb)
Lab `jitprobe 1` (log only), `tools/jit.sh`, RigB 72 Hz, Steve's RigA ini with World scale 1, fort start; per DLSS mode and stereo mode: 12 s probe off standing, 12 s probe on standing, 12 s full-speed right-stick spin. Log `evidence\WoLongVR\2026-12-06\jit\jit.log` (166 JITPROBE lines, both eyes, both modes). Verified live.
- **The jitter table is not 64 entries.** The index (renderer +0xd98) runs 1..N and wraps to 1: N = 25 at DLSS Balanced, 73 at Ultra Performance (largest index 25 / 73). Index 0 is never used.
- **No split.** Each eye's index steps by 1 per own draw in both modes (Rebuilt, Balanced: R 17 18 19 ... 24, L 18 19 ... 25; the same at Ultra Performance), so each eye walks the whole table over the whole pixel. Hist bit 8 (the drawn eye takes the index saved by the other eye's last draw) makes the eyes share one sequence one step apart, not halve it. With 25 or 73 entries (odd) a parity split could not happen anyway.

| DLSS | mode | eye | mean x px | mean y px | share x>=0 | share y>=0 | distinct indices / 64 draws |
|---|---|---|---|---|---|---|---|
| Balanced | Native | L, R | -0.016 to -0.032 | -0.010 to -0.027 | 52-53 % | 47-50 % | 25 |
| Balanced | Rebuilt | L, R | -0.016 to -0.032 | -0.010 to -0.027 | 52-53 % | 47-50 % | 25 |
| Ultra Perf. | Native | L, R | -0.007 to -0.016 | -0.006 to -0.011 | 50-52 % | 48-50 % | 64 |
| Ultra Perf. | Rebuilt | L, R | -0.007 to -0.012 | -0.006 to -0.011 | 50 % | 48 % | 64 |

- **Projection check:** the small negative means are the Halton points' own bias, not a projection offset: Halton(2,3) points 1..25 minus 0.5 average -0.0225 / -0.0185 px (measured over the full cycle -0.021 / -0.019); points 1..73 about -0.007 / -0.013 (measured -0.007 to -0.016). Each 64-draw window covers a different part of the cycle, hence the spread. So the jitter the game sends matches its own table; no sign that the captured projection differs from the one depth was drawn with.
- **Cost:** GPU busy per draw, probe off vs on standing: Native Balanced 8.40-8.55 / 8.50-8.56 ms, Rebuilt Balanced 10.73-11.11 / 11.08-11.10, Native Ultra Perf. 6.22-6.77 / 6.74-6.88, Rebuilt Ultra Perf. 9.30-9.31 / 9.26-9.30. Same within noise.
- Step 1 of the borrow plan is closed: the alternating-eye jitter split does not happen in Wo Long; no table rewrite needed.


## 2026-12-06 build 88: Rebuilt sharpness (borrow plan step 2), WoLong.exe 1.0.26.0

xinput1_4.dll sha256 83e6b6563039a2e87b22b6c4e4b3d90a9bb56f146ca65ec55d3d8698babc8de3, commit after 2f1641c. One launch (tools/b88.sh), Steve's RigA ini of 2026-12-05 with EyeW/H 4200x3652, 72 Hz null, fort start. Evidence `C:\VRLab\evidence\WoLongVR6-12-0688` (scores.jsonl, b88.log, crops_bal_w3.jpg); the cited crop is kept at `C:VRLabevidenceWoLongVRkeepops_up_w3.jpg`).

- **Filter 3:** 5 taps of the clamped Catmull-Rom (centre, up, down, left, right; weights renormalised), 2x2 clamp after. Sky still nearest (rbsky 2).
- **Method, pulse:** real Rebuilt Stereo, eyesnc 16 full-res crops (box .30 .15 .35 .80), per eye: detail = mean square of luma minus a 5-tap binomial blur. Pulse = rebuilt frames' detail / drawn frames' detail. Steadiness = mean |ln(detail k / detail k-1)|. Motions: head sway 8 deg 1 Hz, head slide 5 cm 1 Hz, full stick spin right and left. 48 captures (DLSS Balanced and Ultra Performance, World scale 1 and 3, filters 0 3 1).
- **Caveat on areas:** this spot looks down on dirt; the box's top band holds the character, the middle grass tufts, the bottom bare ground. No trees or branches in view, so "foliage" below is grass tufts. Branch shimmer is for Steve's headset check.
- **Pulse (both eyes, 4 motions), top band (character) / middle (grass) / bottom (ground), steadiness in brackets:**

| DLSS, scale | Soft (0) | Sharp (3) | Sharper (1) |
|---|---|---|---|
| Balanced, 1 | 0.79 / 0.78 / 0.79 (0.25) | 0.91 / 0.93 / 0.90 (0.09) | 0.90 / 0.92 / 0.90 (0.10) |
| Balanced, 3 | 0.73 / 0.78 / 0.72 (0.30) | 0.91 / 0.95 / 0.90 (0.08) | 0.90 / 0.94 / 0.90 (0.09) |
| Ultra Perf., 1 | 0.75 / 0.78 / 0.73 (0.29) | 0.93 / 0.96 / 0.92 (0.07) | 0.92 / 0.95 / 0.91 (0.08) |
| Ultra Perf., 3 | 0.76 / 0.83 / 0.75 (0.25) | 0.94 / 0.99 / 0.93 (0.05) | 0.93 / 0.99 / 0.92 (0.06) |

  Scorer area names (b88_score.py AREAS): foliage = top band (holds the character here), character = middle box (grass tufts), ground = bottom band.
- **By motion (all settings, ground):** Soft sway 0.74, slide 0.87, spins 0.69; Sharp 0.90 / 0.95 / 0.90; Sharper 0.89 / 0.95 / 0.89.
- **Shimmer (top band, frame-to-frame change entering a rebuilt frame / entering a drawn frame):** 0.90-1.00 for all three filters; no filter adds shimmer.
- **Error guard (native lab pair rbpair 6 6, A Soft vs B filter F, same frame, still / sway / spin, 4 settings):** control F=0 scores exactly +0.000 dB everywhere. Sharp B-A mean +0.013 dB whole eye (ground +0.08, grass +0.02, character +0.02; worst single pair -0.32). Sharper mean -0.036 dB (worst -0.33). Both inside the 0.1 dB allowance on average.
- **Cost (rbtime 1, Balanced scale 3, full stick spin, 5 s windows, ms per rebuild with hair fill):** Soft 1.06, 1.07 then 0.91, 0.92, 0.92 (mean 0.97); Sharp 0.99, 0.99, 0.99; Sharper 1.19, 1.17. Sharp is inside Soft's own spread (+0.01 ms on the mean), Sharper about +0.2 ms. GPU busy per draw 10.6 ms at the end.
- **Crops** (`C:\VRLab\evidence\WoLongVR\keep\crops_up_w3.jpg`, same frame, native pair, still): drawn, rebuilt Soft, rebuilt Sharp. Sharp is visibly closer to drawn on the ground grit and the cloak folds; no ringing seen.
- **Decision:** Sharp passes all three rules (closer to 1, inside the guard, under 0.1 ms). Handed to RigA as build 88 with the row; default stays Soft until Steve picks. Sharper gives nothing over Sharp and costs more.
- **Side note:** C: fell to 2.8 GB mid-run (cause not found); deleted 658 old bmp files in evidence\WoLongVR6-11-29 (CLEANUP_LOG.md), C: back to about 40 GB.
- **Steve's headset check (build 88, RigA, Pimax, DLSS Performance):** could not see a difference between the three. Decision: Sharp becomes the default as a standard (no cost). Build 89 ships it; RigB smoke log `SETTINGS Rebuilt sharpness Sharp (RbFilter 3)` with no RbFilter key.


## 2026-12-06 build 90: edge texels follow their colour (borrow plan step 3), WoLong.exe 1.0.26.0

Build 90 lab dll sha256 8b3b9b1e428d756e95d7e66fc0f8db011ce0f17495299b0adbdae37384c424fb (with the menu row; the committed build 90 without the row is e3f770bd52ceea619fdc46d521336189c7867c2465f08a8f1172860119e30608).

- **Rule (rebuild_gpu.inc kRbCloseHlsl, after the hair fill):** for each depth texel, the nearest neighbour within 2 texels that is clearly nearer (more than closeTol 1.07x, reverse Z); the far texel on the opposite side (2*id - near, must not be nearer); colours read from the eye's saved colour picture (output size) at the depth texels' centres. If this texel's colour is closer to the near one, it takes the near texel's depth and motion vector. Close pass now runs when the hair fill or the edge rule is on. Close shader compiles offline (tools/hlsl_check.py). Lab `rbedgecol 0/1`, `rbedgecolb -1/0/1` (paired B).
- **Spot:** fort start, Steve's RigA ini of 2026-12-06 (EyeW/H 4200x3652, Sharp), camera tilted up one 200 ms stick step: bare trees with thin branches against the sky, character in the middle (tools/scout90.sh). Boxes: character x .42-.62 y .38-.72, branches x .50-.95 y .15-.45.
- **Paired (native lab pair, A Fill gaps, B Fill gaps + edge colour, both Sharp; 24 pairs: still, sway 8 deg 1 Hz, full spins both ways twice; DLSS Balanced and Ultra Perf., World scale 1 and 3; tools/b90.sh, b90_score.py, b90_an.py):** control B = A scored exactly 0 in 3 of 4 settings; the 4th (Ultra Perf., scale 3) had a broken B capture (13 dB, a stale picture), not a rule effect. B minus A, dB (negative = edge colour worse), share of pixels off by more than 24:

| Area | B - A | off > 24, A -> B |
|---|---|---|
| Whole eye | -0.80 | 4.69 % -> 5.57 % |
| Character box | -0.77 | 7.51 % -> 8.35 % |
| Branch box | -0.32 | 3.54 % -> 3.59 % |
| Character edges | -0.48 | 14.6 % -> 15.6 % |
| Branch edges | -0.24 | 21.3 % -> 21.8 % |

  Worse in every setting (Balanced scale 1 -0.55 whole, up to Ultra Perf. scale 3 -1.02) and in every motion (still -1.82, sway -0.80, spin right -0.44, spin left -0.65 whole; branch box +0.02 only in left spins).
- **Why (crops `C:\VRLab\evidence\WoLongVR\keep\p_up_w3_2_still_cmp.jpg`, `C:\VRLab\evidence\WoLongVR\keep\edge_fringe.jpg`):** edge colour adds a fringe of dark dotted texels outside the mace, the character's outline and the second character: background texels next to a dark object whose colour is closer to the object than to the far side get pulled forward and splatted with the object, leaving dots in the background. A likely contributor: the depth is jittered render size and the colour is DLSS output, so colour at a depth texel's centre is off by up to half a render pixel.
- **Branch shimmer (real Rebuilt Stereo, eyesnc 16 of the branch box, rebuilt / drawn frame-to-frame change):** off 0.98-1.05, on 0.98-1.04 per motion; no difference.
- **Cost:** not measured cleanly; the spin windows passed different scenery (off 1.32-1.72 ms, on 1.02-1.50 ms per rebuild), so on/off is inside the scene spread. Not needed: it failed on error.
- **Decision:** fails the pass rule (B must be better or equal on outline and branch error). Step 3 closed without a change. The rule stays in code behind lab `rbedgecol` (off), no menu row.


## 2026-12-06 builds 91 and 92: look match (borrow plan step 4), WoLong.exe 1.0.26.0

Build 91 (probe) and 91b (same-surface gap); build 92 (look match) xinput1_4.dll sha256 69345e69c5751b9a38a49d66aa7fb6be4a1b26a8b729a893163df53771675675. One launch each (tools/b91.sh twice, tools/b92.sh), Steve's RigA ini of 2026-12-06 (Sharp, 4200x3652 on RigB), 72 Hz null, fort start in daylight, camera tilted up (trees, sky, character, camp fire). Not tested: a dark lamp-lit place and the rock face lit in one eye (no save there on RigB).

- **Probe (build 91, lab `lookprobe 1`):** Resolve2 tags each rebuilt pixel (1 held picture, 2 drawn eye for motion, 3 drawn eye because nearer or the held has nothing, 4 gap walk, 5 sky from the drawn eye). The rebuilt frame and its tags are kept; at the eye's next drawn frame a pass compares, per 16x16 cell and per source (cells with 16 or more of its pixels), the mean colour of the rebuilt pixels with the same pixels of the drawn frame. No reprojection: the camera moves one tick between them. LOOKPROBE every 5 s: mean over cells of |luma difference| (0-1), tint, share of pixels.
- **Probe result (luma difference against the next drawn frame):** standing still, held 0.0008-0.0011 (98.6 % of pixels), drawn-near 0.026-0.036 (1.3-1.4 %), drawn-move 0.05-0.09 (under 0.1 %, the character moved), gap walk and sky rare. Head sway: held 0.016-0.030, drawn-near 0.050-0.082. Spins: held 0.020-0.058, drawn-near 0.050-0.089, gap walk 0.09-0.10, sky 0.07-0.09 (up to 3 %). So drawn-eye pixels are further from the next drawn frame, but this includes their being edges and uncovered spots (geometry), not only look.
- **Same-surface look gap (build 91b):** where held and drawn see the same surface (depth within 2 %, 35-49 % of pixels), held minus drawn per cell: luma 0.007-0.010 at World scale 1 standing, 0.017 at scale 3, up to 0.025 in spins; tint 0.003-0.010; signed mean +0.0001 to +0.0011 (no exposure or overall tint offset between the eyes). That is the most a look match can correct: a third or less of the drawn-near error, and local.
- **Look match (build 92, lab `lookmatch 1`):** LookCell pass at 1/16 size, 4 samples a cell, held minus drawn where both see the same surface and neither moves by itself; Resolve2 adds the 3x3-cell tent average (about 32 px), clamped (0.12, up to 0.6 nearer than 1.5 m), to pixels taken from the drawn eye (drawn, drawn sky, gap walk from the drawn eye). Shaders compile offline (tools/hlsl_check.py).
- **Probe with look match off / on (drawn-near luma):** standing still Balanced scale 1 0.027 / 0.027, Ultra Perf. scale 3 0.057 / 0.047; sway 0.046-0.071 / 0.054-0.067; spins 0.072-0.084 / 0.073-0.085. Gap walk and sky often worse with it on (spin right Balanced scale 1 sky 0.059 / 0.083). Not clearly closer.
- **Paired (native lab pair, A off, B look match, both Sharp; 16 pairs; control B = A scored exactly 0 in all 4 settings), B minus A dB:** whole +0.07, character -0.03, branch box +0.34, character edges 0.00, branch edges +0.27. By motion: still whole +0.37 (branch box +1.43, mostly sky), sway +0.06, spin right -0.10 (character -0.15), spin left -0.07. Crop `C:\VRLab\evidence\WoLongVR\keep\b92_still_cmp.jpg` (real, A, B; the scorer's label says "edge colour", it is look match): no visible difference.
- **Cost (Balanced scale 3, head sway, 5 s windows):** off 1.10-1.12 ms, on 1.12-1.18 ms per rebuild, about +0.04 ms.
- **Decision:** fails "drawn-eye pixels move clearly closer to the eye's own look" (the look gap between the eyes is small and has no offset), and the paired error is slightly worse in spins on the character. Step 4 closed with no change; probe and look match stay behind lab switches, off.

## 2026-12-08 (RigB, 72 Hz null, Steve's RigA ini of 2026-12-08, build 93): clouds beyond infinity on off-centre lenses
exe 1.0.26.0 (sha256 43600c45...6fbb). Steve, build 89, Pimax (SteamVR, lighthouse), Rebuilt Stereo, DLSS Performance, World scale 3, CloudsOff default (volumetric clouds off, painted sky): "clouds and sky still kind of eye mismatch". Log `riga_20261208_131926_WoLongVR.log`, snapshots 20261208_130504 and 130518 (rocky canyon, blue sky, big white clouds).
- **His snapshots (4336x1886, each eye half size), left minus right shift by block match:** far hill tree +157 px, far mountain +161, rocks +174 to +178, character +213 to +254, so the world's infinity offset (lens centres) is about +157. Clouds: about 0 (-3 to +6) in both snapshots. Aligned on the world (shift 157) the clouds differ in place and shape between the eyes (mean abs diff 26 and 32 of 255); aligned at shift 0 they match almost exactly. So the clouds sit at the same screen spot in both eyes, ignoring each eye's lens centre: they look beyond infinity (eyes must diverge), about 314 eye pixels at 4336 wide.
- **Cause:** the sky and cloud pass places the sky from the camera record's FOV and aspect (+0x148, +0x14c). Since build 4 those carry the eye's lens as the nearest symmetric one, which cannot hold an off-centre lens. RigB's null driver lens is centred, which is why build 79 measured sky disparity 0 here. Not a DLSS, history or Rebuilt effect: native shows it the same.
- **Fix, build 93, ini [Settings] SymLens (default 1), lab `symlens 0/1/2`:** each eye is drawn and sent with a lens centred on its own axis that covers the real one (1 sideways, 2 also up and down); the runtime crops the extra. Same idea as UEVR's Horizontal/Vertical Projection Override "Symmetric" (praydog UEVR commit 4ee5c6b, src/mods/vr/runtimes/OpenXR.cpp). Lab `fakelens L R U D` puts a headset's lens (left eye tangents, right mirrored) on RigB's null driver.
- **Proof (tools/b93.sh, b93_sky.py; both eyes mapped into one tangent grid, open-sky tiles matched sideways; infinity must be 0):**

| stereo | lens | SymLens 0 | SymLens 1 | SymLens 2 |
|---|---|---|---|---|
| native | Pimax-like -1.25 1.08 1.15 -1.15 | +3.74 deg, sky diff 9.19 | 0.00 deg, 0.33 | 0.00, 0.22 |
| native | Steve's Quest 3 -1.376 0.839 0.966 -1.428 | +3.62 deg (search limit), 19.61 | 0.00, 0.18 | 0.00, 0.18 |
| Rebuilt | Pimax-like | +3.69 deg, 9.62 | 0.00, 0.16 | 0.00, 0.18 |
| Rebuilt | Quest 3 | +2.01 deg (search limit), 24.96 | 0.00, 0.16 | 0.00, 0.19 |
| Rebuilt | null (centred) | | 0.00, 0.16 | |

  Sky diff = mean abs difference of the sky tiles (0-255) between the eyes at shift 0. Crops `C:\VRLab\evidence\WoLongVR\keep\rb_pim_s0_grid.jpg` and `rb_pim_s1_grid.jpg`.
b_pim_s0_grid.jpg` and `rb_pim_s1_grid.jpg`.
- **Cost (Rebuilt, Pimax-like lens, head sway, 11 s each, GPU per draw):** SymLens 0 9.03 ms, SymLens 1 9.08 ms (noise). Same pixel count, so sideways sharpness drops by the lens's asymmetry: about 7 % on Steve's Pimax (from his snapshot offset), about 24 % on a Quest 3. Not compensated yet (a wider eye picture would cost about as much GPU).
- Not verified: in Steve's headset.

## 2026-12-08 (RigB, 72 Hz null, Steve's RigA ini, build 94): wider eye picture for the symmetric lens
Steve: add the 7 % for Pimax and Quest alike. Build 94: while SymLens is on, the eye picture is SymGrow (ini, default 1.07, 1 to 1.25) times wider; height unchanged. Log "LENS ... eye width x1.07 (SymGrow)", RENDERSIZE "eyes 4494x3652" from the headset's 4200x3652. tools/b94.sh, one launch each with SymGrow 1.0 and 1.07, Pimax-like fakelens, head sway, 30 s Rebuilt then 20 s native.

| | SymGrow 1.00 | SymGrow 1.07 | change |
|---|---|---|---|
| Rebuilt, GPU per draw (one draw per frame) | 9.09 ms | 9.53 ms | +0.44 ms (+4.8 %) |
| Native, GPU per draw (two per frame) | 7.50 ms | 7.95 ms | +0.45 ms per eye |
| Rebuilt fps | 72.00 | 72.00 | |
| Sky shift between eyes / sky diff | 0.00 deg / 0.19 | 0.00 deg / 0.17 | |

Not verified: Steve's headset; RigA cost (his build 89 run: Rebuilt 10.3 ms median, so about 10.8 expected).

## 2026-12-09 (RigB): build 95L probe, culling and pop-in (lab only, not handed off)
Steve: objects, NPCs, lights and shadows pop in and out more in VR. Exe 1.0.26.0 sha256 43600c45...e16fbb. Shadow capsule fix (ShadowCacheFix 3) left alone.
- Static (re/wlre.py): the game's culling has three parts. (1) Frustum at record +0x25d0: already the mod's culling camera, head centre, symmetric lens over both eyes x1.05 (build 1). (2) CPU occluders (+0x2970). (3) GPU occlusion: off in VR since build 9. LOD and show distances are pure distance, not view angle: model LOD depth = distance from the culling frustum's plane at +0x40 (exe+16b9d60, from CULL_OBJECT's caller exe+194a720); character LOD (exe+625ae0, 4 squared thresholds at +0x2dc8..) and a per-object show/fade state (exe+e09850, +0x1fc/+0x200, fade +0x1d0, distance to the point at [exe+3118b50]).
- **Model LOD option** = exe+4141f80 (0 HIGH, 1 NORMAL, 2 LOW; json `model_lod`). It scales those squared distances: HIGH x2.25 (1.5x distance), NORMAL x1, LOW x0.5625 (0.75x) at exe+626248, x0.25 (0.5x) at exe+e09dd2. Read live at each use. The mod's "Load best VR performance" button sets it LOW.
- Parameter names in the exe for later: LODDistanceScale (type info exe+393d50), LODDistanceArray / ViewDistance / ModelViewDistanceArray (display set, exe+398ee0), LODFarClipRate, FadeDistance, SetEffectCullingDistance.
- Probe (ini [Probe] CullProbe=1, lab `modellod N`, `lodplane F`, `lodinfo`; CULLSTAT line per 5 s): Steve's RigA ini, native, 72 Hz null, fort start and a view toward the tower. CULL_OBJECT 50k tests a second, about 11 % dropped by the frustum, 0 by occluders, 0 GPU. Counts did not change with Model LOD or lodplane (distance choice is not in that function). `cullwide 1.6` raised tests 20 % and frustum drops 3 %.
- Cost on RigB: GPU per draw 9.2-9.5 / 7.9-8.0 ms in every setting (LOW, NORMAL, HIGH, lodplane 2 and 4, cullwide 1.6): within noise, at most +0.2 ms. 72/72 ticks throughout, no crash.
- Pictures (`evidence\WoLongVR\2026-12-09\c95b`, A/B/A dumps 2 s apart): no object appearing or vanishing that stands out from frame-to-frame noise at this spot. Not verified that the live switch changes what is drawn here: the spot may have nothing near the thresholds. Next: Steve's own spot and his Model LOD setting.

## 2026-12-09 (RigB): build 95, Draw distance (Steve: Model LOD already High, wants more, as a mod-menu row)
- Lab probes that changed nothing visible at the fort view: `lodplane` (model LOD depth plane, 0.1 to 4) and `lodscale` (hook on the LOD pick exe+1bca9c0, distance / K, 140k picks a second, 0.1 and 3): no visible change, GPU the same. Kept as lab commands, not used.
- **Per-object quality step exe+e09850** (sig QUAL_STEP.body): after it, +0x204 = 0 far, 1 middle, 2 near; +0x1fc / +0x200 = its squared distances (max seen 4000 and 6000 units, x1.5 on High). Lyall's WoLongFix "Improve LOD" (MIT, commit e08edb3, read 2026-12-09) patches the compare at exe+e09e66 in the same function to always pick near: same spot, credited.
- Build 95: the two loads of the High factor 2.25 (DRAWDIST_CHAR.site exe+626248 +0x11, DRAWDIST_OBJ.site exe+e09dd2 +0x10) point at a mod float on a page allocated within 2 GB below the exe, 2.25 x K squared. Only with the game's Model LOD on High (RigB's json is NORMAL: lab `modellod 0`).
- Proof (QUALSTEP counter per 5 s, fort tower view): x1 far 14222 / middle 12979 / near 34245; x2 far 1350 / 21258 / 38700; x3 far ~1116; Max (x8) far 54 / 1674 / 59580; x0.1 far ~25000. Pictures at this spot show no clear difference (switches happen in fog far away).
- Cost, Steve's RigA ini, native, 72 Hz null, GPU per draw average of 4 x 5 s (left / right ms): x1 9.15 / 7.76, x2 9.18 / 7.87, Max 9.38 / 8.01. 72 of 72 ticks, no exception.
- Menu: General > Draw distance (Game's / 1.5x / 2x default / 3x / Max), live, saved as ini [Settings] DrawDistance (0..4, default 2). On General because Performance already has more rows than fit. Note: Performance tab already scrolls (7 rows before build 95), against the no-scrolling rule: to fix later.
- Build 95 xinput1_4.dll sha256 71ee87b54060892b7c366b9238f68a81c40b1d93aec6169df8202fc0856b95e9.

## 2026-12-09: lights and shadows popping, static read (no launch)
- Light registration exe+1a00350 (CULL_LIGHT): per light a cone bound, tested against the record's frustum +0x25d0 (exe+1652350, the mod's widened lens) and the CPU occluders +0x2970 (exe+1bd09a0). No distance test there. Lights are written in chunks of 0x30 into a list with a fixed capacity: past it (exe+1a005a9 -> 1a009b0) the light is dropped; 80 % use is recorded at list +0x10.
- Engine caps by name (renderer setup exe+c0b50 and shadow setup exe+2b9f90, exe+2e5170, exe+2e76c0, exe+2ec100): ClusterMaxLightNum, TileMaxLightNum, MaxLightNumPerCluster/PerTile, OnCreateShadowMapperNumPerView (shadowed local lights per view), MaxShadowCasterNum, MaxSubShadowCasterNum, MaxShadowPrimitiveNum, ShadowClipDistance. Values not read yet.
- Lead: the VR culling lens covers both eyes + 5 %, so more lights and shadow casters compete for the same caps than in the flat game; past a cap some drop, which would show as on/off at random spots, not only at the edges. Test plan: count list overflows and caster cap hits at a busy spot, A/B `cullwide 1.05` vs `cullnarrow 1`, then raise the cap if one is hit.

## 2026-12-09 evening (RigB, Steve's save SAVEDATA01 of 2026-12-08, build 95 + light probe, lab only)
- Steve's save: copied by him to `\STEVE-OFFICE\VRDrop\WoLongSave01` (his newest is slot SAVEDATA01, not 00). Kept in `C:\VRLab\backups\WoLongVR_steve_save_20261208`; RigB's own SAVEDATA00 restored from `backups\WoLongVR_saves_20261209_1326`, Steve's stays in RigB slot SAVEDATA01. Loads at night at a flag with a camp, fires and NPCs.
- Light/primitive list on the frame record (+0x26e0 list, +0x26e8 capacity, +0x26ec count; registration exe+1c06570 drops when full): capacity 1024, max used 7 per tick at Steve's spot, full 0, same with `cullwide 1.6` and `cullnarrow 1`. Not the cap. CULL_LIGHT's own chunk list does not drop on overflow either.
- `cullfov 0/1` (culling camera FOV fields, baked to 1 since build 36) with `fakeyaw -30 / -45`: no visible change at the edges (A/B/A diffs 1.2-1.6, same as noise).
- Open: Steve's flicker is sun beams in a cave. Lead: the game's light shafts are scene objects (LightShaftLength, LightShaftLightDistance, LightShaftLightSceneType) drawn as screen-space shafts from the light's on-screen position; those usually fade when the source leaves or is hidden in the view, and VR eyes see more edge. Needs the cave (or any shaft scene) to test.

## 2026-12-09 night (RigB): vignette question (Steve, build 95)
- Steve's save (night camp), fake Pimax lens, native: left eye edge band / centre brightness 0.50 with SymLens 1, 0.53 with SymLens 0, 0.49 back on (`tools/vig.sh`). Builds 93-95 did not add the edge darkening. The game has a lens-simulation vignette (strings LensSimulationVignettingFade, VignettingFade, InfiniteVignettingStartRate), strongest in dark scenes. Offered Steve a separate Vignette row.
- Follow-up same night, exe 1.0.26.0 (sha256 43600c45...e16fbb). Older build check: the 1.0 public DLL (build 86) at the same spot and lens: edge / centre 0.44 (darker), dark corners plainly there. So the vignette predates build 93.
- Dead ends: "VignettingFade" upload sites exe+199ec07 / exe+19a012a and the composite constant store exe+174ac9a never run in play (stub counters stayed at their start value). The parameter lookup exe+1761ea0 (rcx table, rdx name; record value at +0x10) runs only at load: lab probe [Probe] ParamProbe=1 lists 143 names found; no VignettingFade record exists. The candidates: LimbDarkenningInfo (18.58, 0.383, 0.308), LimbDarkenningLinFade 0.9288 (1.0 at the title), VerticalLimbDarkenningTop/BottomInfo.
- Writing the LinFade record from outside was undone every frame. Hardware write watch (lab `hwbp`) on the record: writers exe+1b652a9 and exe+1b65daf, inside two setters of the same post-process object: exe+1b65240 (rcx obj, dl enable: writes obj+0x70 if enabled and > 0, else -1.0) and exe+1b65d60 (rcx obj, xmm1 value: stores obj+0x70 and writes it). Record pointer at obj+0xb00. Each called about 72 times a second.
- Build 96: both setters hooked (LIMB_ENABLE.body `48 83 EC 28 88 91 AC 00 00 00 84 D2 74 0D F3 0F 10 49 70 0F 57 C0 0F 2F C8 77 08`, LIMB_VALUE.body `F3 0F 11 4C 24 10 48 83 EC 28 F3 0F 11 49 70 4C 8B 89 00 0B 00 00`, one match each); after the game's write the record gets -1 while Vignette is Off. Verified live: edge / centre 0.50 -> 1.25 -> 0.50 (Game's again), centre unchanged, no cost (`tools/h96.sh`).

## 2026-12-09 late (RigB): Steve's cave save, sun shafts (lab only, build 96 + probes)
- Save: Steve's slot SAVEDATA01 of 2026-12-09 17:45 (`\STEVE-OFFICE\VRDrop\WoLongSave01\SAVEDATA01`), put in RigB's SAVEDATA01 after a backup of RigB's saves in `C:\VRLab\backups\WoLongVR_saves_20261209_2115`. Loads at a rest flag in a red-lit cave; a white/purple sun beam comes down through an opening behind the flag and lights the floor.
- Reproduced (Steve's ini, Rebuilt Stereo, fake Pimax lens, head yaw by `fakeyaw`): turning so the opening nears the left edge (about -36 to -44 deg from that pose) fades the beam and the same floor patch goes from purple-white to red. Picture crops `evidence\WoLongVR\2026-12-09\cave\neg.jpg`, `repro.jpg`.
- Not the cause: (1) the culling lens: `cullwide 1.6` same picture. (2) Light frustum culling: probe on exe+1652350 called from light culling (return exe+1a0079e, [Probe] LightProbe=1): 2 lights dropped per tick at every yaw, `lightpass 1` (all lights pass) changes nothing. (3) The ktgl light shaft post effect (CPostEffect3FunctorLightShaft, vtable exe+2910640, update slot 5 exe+174ad70, reads LightShaftEnable) and the FX constant setup exe+199afe0 (SunProjPos +0x117c -> vLightShaftLightPos): neither runs in play (PFX_SETUP probe 0 calls; parameter lookups 0 in play).
- `castall` and `shadowflat` are not wired in this build (their counters stay 0), so the sun shadow cascades were not tested. Camera drift between launches made the pose hard to repeat.
- Open leads: the beam and floor tint may be volumetric fog lit by the sun through the opening (VolumetricFogKeyLightScatterScale, VolumetricFogLocalLightScatterScale) or the sun shadow cascade choice. About 5 launches without a cause: parked to work on Steve's NPC pop-in; next time start from a fixed pose (save at the flag, no stick moves, fakeyaw only).
- Same night, NPC pop-in (Steve: whole NPCs and enemies appearing and disappearing, not detail): night camp save (Steve's 2026-12-08 slot put back in RigB SAVEDATA01; cave save kept in `backups\WoLongVR_steve_cave_20261209`). CULLSTAT at the camp: 114k tests per 5 s, 10.6k dropped by the frustum, 0 occluder, 0 GPU, 0 other. So inside the view nothing is hidden by the render culling; whole objects can only go by the edge (frustum, covers both eyes +5 %), by the show/fade distance (exe+e09850, stretched by Draw distance on Model LOD High; RigB's json is NORMAL), or by the game spawning and removing them (AI, not rendering).
- Lab pitfall: `fakeyaw` with head aiming on turns the game camera too over a few seconds, so yaw sweeps do not hold the scene still. Use a fixed head pose and move nothing, or turn head aiming off in the lab before sweeps.
- Steve 2026-12-10 02:40 UTC: pop is mostly at the edge of view, also by distance; NPCs and objects such as standing torches. Lead (static, main.cpp H_ctor): the mod builds the culling record from the game camera, then puts the game camera back (flat lens, about 50 deg vertical, 16:9). Any system that culls from the game camera instead of the record's frustum (effects such as torch flames, NPC visibility) still sees the flat game's width, narrower than the headset. Lab `camwide 1` (after the record) gives the game camera the culling lens, position and facing untouched. A/B pending: RigB held by RaymanRetoldVR at 21:40.
- `camwide` A/B/A at the night camp (Steve's ini, fake Pimax lens), straight ahead and head turned 40 deg: left-edge / centre / right-edge mean picture difference A-A 4.94 / 3.11 / 2.17 vs A-B 3.80 / 2.61 / 2.02 (ahead), A-A 2.27 / 3.34 / 2.96 vs A-B 2.50 / 2.89 / 2.08 (turned): no change beyond noise (fires, grass), nothing new at the edges here. Applied 72 times a second, no exception, GPU per draw 11.0-11.2 / 9.9-10.1 ms either way. Not verified that it fixes Steve's pops: this spot has nothing popping. Build 97 puts it on Experimental > Edge pop-in fix (test), Off default (ini EdgeCam) for a headset A/B.
- Steve 2026-12-10 14:18 UTC (build 97, Draw distance Max, Edge pop-in fix tried): mission companions still vanish at the edge of view; some archers shooting at him were invisible. His ini: StereoMode=1 (Rebuilt), RbEdgeMargin=0, HudMode=0 (Fixed, so head aiming off and the game camera does not turn with the head).
- Lab, exe 1.0.26.0, night camp, Steve's ini, head turned 30 / 50 / 70 deg left (fakeyaw), lab `camwide` 0 (normal), 3 (game camera lens forced to about 150 deg), 2 (game camera left facing the head): the camp NPCs stay drawn in every mode at every yaw, and in both eyes (left and right compared at 30/50/70 in mode 0, same NPCs in each). So the flat game camera's facing and width do not hide these idle NPCs. Lead weakened. Modes 2 and 3 are lab only (not on the menu). Untested: moving NPCs (companions following, archers in combat), and the Rebuilt eye vs Native.
- The hang dump fetched with Steve's 2026-12-10 run is the old 2026-12-05 19:15 UTC dump still in RigA's game folder (same sha256 102e4757..., riga_logs fetches it every time). No new hang: the 2026-12-10 log has no WATCHDOG line and ends with a normal session stop.
- Steve 2026-12-10 14:43 UTC: the edge vanishing happened before Rebuilt Stereo existed (so Native too). He suspects angle plus distance.
- Lab, night camp, Steve's ini: walked the player back in 3 steps (the companion in the straw cape followed, ending about 15-20 m away, camera high and pitched down), head turned 0 / 25 / 45 deg at each step, camwide 0 vs 3 (very wide game camera lens): every character in view stayed drawn, no difference between modes. Not reproduced. Next needs a spot where it happens: Steve's save near the archers or a mission with companions.

## 2026-12-10: characters hidden at the side of the game camera (exe 1.0.26.0, sha256 see top of file)
- Steve: the girl in white at the camp vanishes at the edge of view, near the rest flag; it happened before Rebuilt Stereo existed.
- Lab (RigB, night camp, Steve's ini, fake lens up to -6..6 tangents): characters (girl in white, soldier, others) and the rest flag's ground glow are not drawn once they are about 40-60 deg to the side of the game's own flat camera, even inside the headset's view and the mod's culling record. Static scenery is drawn far beyond that. Lab camwide 1/2/3 (game camera given the culling lens or head facing after the record) did not bring them back, so the decision is made before FRAMECAM_CTOR, from the gameplay camera's own FOV.
- The gameplay cameras' FOV (degrees): CCameraDataManager pointer at exe+31165e8 (WoLongFix pattern "48 8B ?? ?? 48 8B ?? ?? 48 ?? ?? 74 ?? ..." at exe+f32ff, mov rax,[rip+x] at exe+f32f8), free camera [mgr+0x70]+0x38, lock-on camera [mgr+0x80]+0x34, both 50.0. Found by Lyall's WoLongFix (MIT). Verified live: writing 120 brought the soldier, the girl and the flag glow back, A/B/A/B; picture otherwise the same (only animation and grass sway differ), HUD picture identical.
- Build 98: Experimental > Side view fix (test), Off / Wide 90 / Wider 120 / Widest 140 (ini SideView 0-3, lab `sideview <deg>`). Written once a frame from FRAMECAM_CTOR call 0 while VR runs and no cutscene screen; the game's value is put back when Off or in a cutscene screen. The flat lens kept for "Shadows fitted to flat view" is narrowed back to the game's FOV. SIDEVIEW stat line every 5 s.
- Build 98 on RigB: A/B/A at the camp start (camera turned right, soldier about 45 deg left): Off soldier and flag glow missing, 120 both drawn, Off missing again. GPU per draw Off 9.99-10.09 ms, 120 10.09-10.11 ms, 140 10.07-10.17 ms; 72 Hz held (361 submitted per 5 s). Limit: anything behind the game camera (head turned past about 70 deg plus half the lens) is still not covered.

## 2026-12-10 evening (RigB, 72 Hz null, Steve's RigA ini of 2026-12-10, build 99): World scale up to 500 %
Steve: World scale stops at 300 %, raise it to a safe limit. Exe 1.0.26.0 sha256 43600c45...6fbb. Build 99: menu step limit 0.5 to 5.0 (was 3.0), ini WorldScale accepted 0.25 to 5 (was 4; outside falls back to 1), lab `ws` 0.25 to 6. Why 500 %: eyes 6.3 cm x 5 = 31.5 cm apart; the character about 2.5 m away then sits at the convergence of something 0.5 m away, still easy to fuse. Head movement is multiplied too (10 cm lean = 50 cm of camera), so wall clipping near the character gets likelier above that. tools/b99.sh (menu, sweep), tools/b99b.sh + b99_score.py (ini load, spins, A/B/A), night camp save.
- Menu: General > World scale from 300 % with 45 presses right: stops at 500 % ("MENU World scale -> 500% (saved)" repeats), ini saved `WorldScale=5.000`. Next launch with that ini: first RBGAP line "eyes 31.50 units apart" = 5 x 6.3, so 5.00 loads.
- Stereo by script (eye_check.py, both eyes from one frame): vertical mean -0.03 / 0.23 px (Native 3 / 5), 0.04 / 0.00 px (Rebuilt 3 / 5). Near-to-far parallax spread grows with scale as it should (lower-third vs upper-third median: Native 32 -> 45 px, Rebuilt 20 -> 39 px).
- Pictures at 5x (still and spin, both modes): character whole, no clipping into the cliff behind, no magenta fill, no body copy.
- Rebuilt gap reach (RbGapReach) is already at its cap 192 texels at 3x (eyes 18.91 units, focal 1124): 3, 4 and 5 all run at 192. Full right-stick spins, character box, both eyes, 32 rebuilt / 32 drawn frames each:

| World scale | side-band edge rebuilt / drawn | body histogram distance |
|---|---|---|
| 5 (first) | 1.10 | 0.002 |
| 3 | 1.09 | 0.003 |
| 4 | 1.10 | 0.004 |
| 5 (again) | 1.10 | 0.002 |

  No more smear at 5 than at 3, so g_rbGapMax stays 192 (not raised).
- Cost, same view, GPU per draw left/right and xr frames per 5 s: Rebuilt 72/72 at 3, 4 and 5 (about 11.1 / 10.0 ms either way). Native A/B/A 3/5/3/5: 9.45-9.57 / 8.10-8.23 ms, 275-277 frames per 5 s at every step (RigB's native is below 72 at this ini at any scale; scale adds nothing). In run 1 native dropped from 58 to 50 fps after spins: that was the new view, not the scale (run 2 A/B/A at one view: no change).
- Not verified on RigB: comfort, eye strain, how head movement feels at 5x, wall clipping when leaning (the null headset does not move). Steve's headset.
- Build 99 xinput1_4.dll sha256 818f9173456ae2aff70e8116e10b0413450820f3f26b628475aca38aca325f0e.
- Steve, build 99 (2026-12-10 18:25 UTC): lock-on markers feel misplaced. His ini: SideView 3 (140 deg), WorldScale 3-5.
- Lab (RigB, Steve's cave save, his ini, companion Hong Jing's name label on the HUD picture): label x on the 16:9 UI picture 0.97 at Side view Off, 0.56 at 140 deg: the game places in-world labels (lock-on marks the same way) by its own camera FOV, so the Side view fix pulls them toward the HUD centre (tan 25 / tan 70 for the vertical). World scale 1 vs 5 (side view Off): label unchanged. Lab `sidenarrow 1` (game camera given the game's FOV again after FRAMECAM_CTOR) did not move the label: labels and the character hide are both decided before the frame camera record.
- The free camera FOV (+0x38) is read once a tick at exe+4cbf96 (copies a camera data block into the camera controller at +0x1ae..+0x1e6). Next: the consumers of that controller FOV, to give the character visibility test the wide FOV and the UI projection the game's. Lab `hwbprw <hex>` = read or write watch.
- Camera FOV chain (exe 1.0.26.0, live with hardware read watches): free camera data +0x38 (degrees) -> exe+4cbf96 copies it into the camera controller (static, this run exe+5f6bb0 region) at +0x1c6 -> blended into +0x18e (exe+4cbe12..) -> radians into controller +0x40 (exe+4c9de5, with +0x48 near 10, +0x4c far 80000, +0x50 aspect = eye picture 1.2306) -> read by exe+e23102 (block copied to many camera copies) and exe+4b17db (camera object +0x1b08 FOV, +0x1b0c aspect).
- Camera object +0x1b08 is read by exe+e2c0ac (once a tick, copied into another job block) and by exe+15aeed0 (an "is it on screen" test: copies 0x150 bytes of the camera, builds a frustum with exe+1656770, tests with exe+1651fc0; about 2000 calls / 5 s at the camp; callers exe+e29fb7, +15c2b8b, +15c3702). Lab build hooks it (VIS_TEST, lab `viswide <deg>` widens only its copy): no change, the soldier still hidden; only the camera FOV (`sideview 140`) brings him back. So the character hide reads one of the other camera copies. Not found yet.
- Camera copies read live (camcopies.sh): only the block at controller -0x240 (+0x30 FOV) is read each tick, by exe+e22c4e.. (copies), exe+e23102.., and exe+13742b0, which reads it through the global exe+3118b50 and builds a ktgl camera (exe+169b530 / exe+169b680) once or twice a tick. That camera places the in-world labels and lock-on marks.
- Fix (build 100): hook exe+13742b0 (CAMUSE, signature "49 8B F8 48 8B DA 48 8B 05 ?? ?? ?? ?? 0F 10 08 0F 10 50 10", -0x3c; MAINCAM global from the same match +9). While the Side view fix is on, the block's FOV is set to the game's own for that call only and put back after. RigB, Steve's cave save, Side view 140: Hong Jing's label at x 0.972 y 0.409 with the fix Off, 0.581 / 0.480 at 140, 0.972 / 0.409 at 140 with the hook (A/B/A/B). Camp: the soldier stays drawn at 140 with the hook; GPU per draw unchanged (11.4-11.5 ms), 72 Hz.

## 2026-12-12 (RigB): player's Aoye glare report, save check (exe 1.0.26.0, sha256 43600c45...e16fbb, lab build 101 = 1.1 + SpoofAccount probe, dll sha256 73cf410e9f0637493229d5cdf7e015b91bad745b656d61761fb463e30b4863d2)
- Report: a player (Quest 3, Virtual Desktop, his own settings unknown) sent a 31 s video and his save (Wo-long-save2.rar, sha256 912cda31...bda4a, slot SAVEDATA00). Video frames: the screen is fine at a distance from Aoye, then washes out pink-white (mean luma 90-140 -> 215-240 of 255) from about 17.5 s, exactly when the camera is pushed right up against / into the boss's root body, and stays while it is close. Looks tied to camera proximity to the boss, not to a sun direction. Guides (Fextralife, Gamer Guides) mention no fog or glare attack for Aoye (mission In Search of the Immortal Wizard).
- Wo Long saves are per Steam account: header +0x10 = account id (player <player id>, Steve's 242422380), body encrypted (entropy 8.0). Put in Steve's folder as is: Continue/Load ignore it. Header id patched to Steve's: listed (Lv 35), then "Cannot open Character 0 save file. The file is corrupted": the key comes from the live Steam id.
- Lab probe [Probe] SpoofAccount=<id> (never in a release ini): hooks steam_api64 SteamInternal_FindOrCreateUserInterface, then ISteamUser (SteamUser021) vtable slot 2 GetSteamID (hidden return pointer), and reports that account id. With <player id> the game reads Savedata\<player id>\, runs its first-boot setup (brightness, game mode) for that folder, the title shows the player's character, the save opens. Then Continue stops: "The game could not be started with this saved data as you are no longer able to access the add-on content: Battle of Zhongyuan, Conqueror of Jiangdong, Upheaval in Jingxiang (20B:007-975E180)". RigB's Steam account (Steve's) has only the base game (appmanifest depots 1448441/1448442). Not bypassed (DLC ownership): blocked.
- Clean-up: Steve's saves and graphics_option.json identical to the backup `C:\VRLab\backups\WoLongVR_saves_20261212_aoye` (diff -r), the spoof folder moved to evidence, ini key removed. The first try (unpatched save, fort_start presses) started a New Game in a new slot SAVEDATA02 (moved to evidence).
- Not reproduced: no save near Aoye we can load. Leads to test when we have one: (1) the eye inside the boss: head offset and World scale (Steve 500 %) move the eyes away from the game camera, which the game keeps out of the boss's body; from inside a big translucent body or effect volume the picture could wash out; (2) the game's camera-near character fade working from the game camera, not the eyes; (3) bloom or exposure. Flat check at the same spot is the first test.

## 2026-12-12 (RigB): Theater unlock, scene speed counter, flat timings (exe 1.0.26.0, sha256 43600c45...e16fbb)
Steve: unlock every Theater entry on RigB and check each plays at the right speed. Paused by Steve at 18:18 UTC (RigB needed by Rayman), to resume overnight.
- **How the Theater list is built (static, verified live):** TheaterMenu (vtable exe+28e8590) slot 6 = exe+12428e0 holds 126 hard-coded scene ids. For each: seen = exe+1241340(system save, id): looks the id up in the scene table (T = [[exe+4136840]+0xf8], count T+8, stride T+0xc (0x1b6), records from T+0x20, record+0 id) and searches record+4 in an array of 130 dwords at system save+0xb9e8 (system save = [[exe+412c538]+0xfe1df8], exe+f09690; empty slots 0; pointer only valid inside Theater). Shown if seen, record+0xe9 (list order, 0 = not listed) and the add-on check exe+1256290(record+0x1a4) passes (0 base game, 1..3 add-ons: bits 3..5 of [exe+311a058]).
- 76 listed entries: 55 base game, 21 add-on (not testable on RigB's account). RigB had 6 seen.
- **Unlock:** `tools/theater_unlock.py read` / `fill 0` (outside the game, WriteProcessMemory into the system save object while the Theater list is open; B to title and back in shows all 55). No code changed, no other save used. The game then saved it: the unlocked system save is kept in `C:\VRLab\backups\WoLongVR_system_save_theater_unlocked_20261212` (copy it into Savedata\242422380\SYSTEMSAVEDATA00 to test again, or re-run fill). RigB's own system save was restored afterwards from `backups\WoLongVR_saves_20261212_theater` (diff clean).
- **Speed from the game itself:** the Theater playback object CTheaterMode (pointer exe+30b4500, set in its ctor exe+7c4430, cleared in the dtor) holds the entry index at +0xdc (-1 in the list) and the scene's frame counter at +0xe8: one per game tick, so 30 a second in a correctly paced in-engine scene. `tools/theater_all.py <tag> <first> <last> [downs]` plays entries in a row and logs frames against wall time (10 Hz, read only), `tools/theater_table.py` makes the table. Pre-made video entries count ticks too (flat about 6-20 a second) but play by the clock, so for them only the wall length counts.
- Flat (no mod, 60 Hz window) run, 44 of 55 entries (`evidence\WoLongVR\keep\theater_flat_times_20261212.jsonl`): every in-engine entry runs at 30.0 frames a second (speed 0.99-1.00, fastest 2 s stretch 30.5-30.7). Entries 1, 9, 14, 17, 19, 20, 25, 30, 33, 35, 37, 40, 42, 44 are video entries (or mostly video). Flat lengths: 1 203.9 s, 2 49.1, 3 23.2, 4 46.0, 5 77.3, 6 44.5, 7 60.5, 8 32.1, 9 118.8, 10 52.3, 11 54.6, 12 112.8, 13 43.6, 14 144.8, 15 86.8, 16 49.8, 17 138.0, 18 40.8, 19 150.4, 20 155.2, 21 100.6, 22 48.5, 23 127.8, 24 74.2, 25 204.9, 26 52.7, 27 42.7, 28 71.2, 29 68.3, 30 156.1, 31 99.2, 32 75.4, 33 190.0, 34 47.7, 35 242.5, 36 64.1, 37 175.6, 38 118.5, 39 39.4, 40 182.5, 41 93.4, 42 278.0, 43 59.4, 44 152.2 (s, A press to list).
- The flat game closed itself once on starting entry 22 (no mod loaded, no dump, no WER report); entry 22 played fine after a relaunch.
- 1.1 trial (72 Hz null, Steve's ini, Rebuilt): entry 1 (video) 203 s, same as flat: entry 1's video plays by the clock. Its log shows the 1.1 rule's two faults live: the 12 s hold ran out at 166 s with the video still up, and the game wrote 30 again at 218 s and 343 s mid-video ("RATE game frame rate 30 -> 72" with no "asks for" line: silently overwritten). The counter ran at 72 a second after the 12 s (ticks), the picture length did not change.
- Not done yet: 1.1 and build 102 runs of all 55, flat entries 45-55.

## 2026-12-15 night (RigB, 72 Hz null, Steve's RigA ini, Rebuilt): all 55 base-game Theater entries, flat vs 1.1 vs lab 102 (exe 1.0.26.0, sha256 43600c45...e16fbb)
- Runs: flat (no mod, entries 45-55 added to the 2026-12-12 run), 1.1 (dll f3963c5c...), lab 102 (rebuilt in the worktree tonight, branch cutscene-hold, dll sha256 1f74b38ab774cb563b73ef7a880769ea5b68d806f749c5dd100c733437574f75; same source as the ce674593... build of 2026-12-12, other build folder). In-engine entries compared by wall length (first to last counter change), video entries by time on screen. Kept: `evidence\WoLongVR\keep\theater_*_20261215.jsonl`.
- Flat: every in-engine entry runs at 30.0 frames a second. Video entries: 1, 9, 14, 17, 19, 20, 25, 30, 33, 35, 37, 40, 42, 44, 46, 49, 55.
- **1.1 wrong (more than 2 % off flat):** 24 -12.6 %, 26 -33.5 %, 28 -31.0 %, 31 -5.2 %, 47 -43.1 %, 51 -15.1 % (all ran at 72 ticks for part of the scene: 7 to 34 s), 44 +28.9 %, 22 +2.2 %. Every other entry within 1 %. All video entries the same length as flat (they play by the clock); the log shows the 1.1 faults ("30 overwritten", the 12 s hold ending under the video).
- **Lab 102 (CutsceneHold 1):** 26 +0.0 %, 28 +0.2 %, 31 +0.0 %, 51 -0.1 %: fixed (the scene rate is now held through the void and renewed). Entry 2's 72-tick stretch 1.8 s -> 0.5 s. Still wrong: 24 -12.4 % and 47 -3.7 % (log: "RATE cutscene over (the HUD is back, 42 %)" and "40 %" mid-scene: a Theater overlay reaches the 30 % HUD level of the build 85 rule), 44 +29.0 % and 22 +2.2 % (same in 1.1 and 102, see below). No "renewed" or "ran out" lines in the 102 log: the renewal never fired in the Theater; the fixes came from the longer hold.
- Gameplay HUD level for comparison: 54-66 % see-through (build 84 note, and "void cleared onto gameplay (HUD 60/61/66 %)" in tonight's logs). So 50 % separates the two: lab 106 makes it a setting (ini CutsceneHudBack, default 50; lab `hudback <percent>`; 30 = old rule).
- Entry 44 (video then in-engine): two counter runs, 129 s of video then an in-engine part. 1.1 and 102: the in-engine part ran 1898 frames in 67 s (28.3 a second, the game itself asks for 72 for 1.2 s between the parts). Flat: only 628 frames in that part (the flat trace was not kept). More frames is not a faster game: the scene ran longer in game time with the mod. Not explained yet; flat re-run with a trace below.
- **Flat re-run (flat2, with traces):** entry 44 204.3 s on screen, in-engine part 1894 frames in 67 s, the same as 1.1, 102 and 106. The first flat run of 44 was wrong (that part cut off after 628 frames, cause unknown, likely a stray press), so 44 is not a mod fault. Entry 22 flat2 40.2 s wall = lab 106 40.4 s: the +2.2 % was noise in the first flat run.
- **Lab 106 (CutsceneHudBack 50, dll sha256 59c48f7802b5ece3e6e2a6843bb480baece0316c5e2ff33e22671f40e057139e), entries 22-28 and 44-51:** 47 -0.1 % (fixed), 22 +0.2 %, 26 +0.2 %, 28 +0.2 %, 51 -0.1 %, others within 0.4 %. Entry 24 still -6.5 %: "RATE cutscene over (the HUD is back, 54 %)".
- **Lab 107 (106 + probe "RATE probe: HUD above 30 % for N s inside a scene, peak P %", ini [Probe] CutsceneHudMs = how long the HUD must be up, default 1500; lab `hudsecs`; dll sha256 c29ba14c3dbd34780a3cbf2553a8e80d5349c9d22713f60298f87e56aa986f2c):** entry 24 has two such stretches: 5.4 s peaking at 45 %, and its last 8.9 s peaking at 54 %, which runs until the scene ends. A screenshot then (`evidence\WoLongVR\keep\theater_e24_sky_20261215.png`) shows a bright pale sky and no UI at all: HudCoverageSoft reads a bright sky as see-through HUD. Entry 47's stretch: 8.5 s, peak 41 %, also running to the scene's end. With CutsceneHudMs 30000, entry 24 runs 70.8 s and 70.7 s (flat 71.2 s, -0.6 %).
- So no HUD level separates entry 24's sky (54 %) from gameplay (54-66 %). Options: wait longer for the HUD (10 s: a scene that ends with no card keeps 30 ticks for 10 s of gameplay), skip the HUD rule while the Theater is open (CTheaterMode pointer non-null: fixes only the Theater), or make HudCoverageSoft ignore bright scene colour (the real fix, needs a look at how it is measured). Steve's call.
- **Decision (Steve, 2026-12-15 13:43 UTC): leave entry 24, ship the theater lab 106 rules.** Defaults: CutsceneHold 1, CutsceneHudBack 50, CutsceneHudMs 1500 (the 30 s wait was a lab ini test only, not a default). Known limit: Theater entry 24 (and the same story scene) runs at 72 ticks for its last ~5 s, because its bright sky reads as 54 % HUD. Untested: the 21 add-on entries (no DLC on RigB) and whether videos held at 30 ticks look juddery in a headset. Note: "lab 106/107" here are theater lab numbers on branch cutscene-hold; the handed-off build 106 is the 90 Hz move fix on camjump.
## 2026-12-14: player ladder / flag rest jumps at 90 Hz (lab build 103, branch camjump, local only)

Report: a player on Quest 3 / Virtual Desktop at 90 Hz is flung off a ladder (out of the level into the sea) and, after resting at a Battle Flag, ends up at another flag. His log: RATE game frame rate 60 -> 90. Steve plays at 72.

- Lab build 103 = v1.1 (tag v1.1, 990e92b) plus a read-only probe in HeadCamera (mod commits 83bae3a, then CAMPOS): `CAMJUMP` when the left eye's look-at point moves more than 2.5 m between two cameras, `CAMPOS` look-at once a second. xinput1_4.dll sha256 531cc92058c0d074ef83027ed5beaf7d3631daa53b575ce38c49c3a0661be7b4. Exe 1.0.26.0, sha256 43600c45ced5ca7e26f717a16dc2643105bb4132d89be2d20eb1205359e16fbb.
- Player-like ini: StereoMode 1 (Rebuilt), WorldScale 3, SideView 1, DrawDistance 4, HudMode 0. Null headset 90 Hz (tools/nullhz.py). Log: `RATE game frame rate 60 -> 90 (one tick per headset frame ...)`, STAT `rate 90/90`, game s per real s 1.002.
- RigB camp save (Lv 18, night camp start flag): rested at the flag 3 times at 90 Hz. Each time the character came back beside the flag (look-at moved 1-3 m, no CAMJUMP). No jump.
- RigB village save (Lv 6, Mt Dongshan flag): died to bandits 3 times; each death gave one CAMJUMP back to the flag (10-22 m), as the game respawns there. Every other CAMJUMP was a load (title scene to world). No jump outside loads and deaths.
- So CAMJUMP fires only on real position changes (load, death), no false fires at 90 Hz from other cameras.
- fps at 90 Hz (Rebuilt, RigB 4494x3652): 84 frames a second at the camp, 68-81 in the village. The game ticked 90 a second either way.
- Ladder: not tested. No ladder at the camp start; the village route to the wooden fort has bandits and the lab pad could not get past them (3 deaths). 72 and 60 Hz not run, since nothing reproduced at 90 to compare.
- Videos from the player (mp4) not viewed: RigB has no video decoder (no ffmpeg or OpenCV).
- Evidence: evidence\WoLongVR\2026-12-14\tickjump (90_camp.log, 90_village.log).

## 2026-12-15: the 90 Hz fling is CMoveInteract dividing by float dust (lab build 105, branch camjump, local only)

Exe 1.0.26.0, sha256 43600c45ced5ca7e26f717a16dc2643105bb4132d89be2d20eb1205359e16fbb. Pass 15 (HOOK_MAP, re/q15_tickrate/ANSWER.md) named the cause statically; this checks it live. sigcheck 206 of 206 with the six new rows.

- Lab build 105 = lab 103 + call-site hook on MOVEINTERACT_UPDATE.call (exe+726a40 -> exe+6a5140, callee untouched). Logs each CMoveInteract step (rate-limited, plus every step with step/left > 100); [Probe] MoveFix 0/1, lab `movefix N`. MoveFix 1: when 0 < left < 1 % of a step, that call gets step = left. xinput1_4.dll sha256 44bdf75463c355ac8e8c7ef42ce9821210769258c41ab8a8def2f764f37aa900. (Lab 104 is the brightness build on branch bright.)
- Player's ini (Rebuilt, WorldScale 3, SideView 1, DrawDistance 4, HudMode 0), RigB camp save, first rest at the start flag after load. Only the first rest of a session slides the character (later rests, even after walking 2 m away, made no CMoveInteract call).

| Run | step (frames) | duration | calls | last step: time left | multiplier step/left | FIX lines | CAMJUMP after rest |
|---|---|---|---|---|---|---|---|
| 90 Hz, MoveFix 0 | 0.666666687 | 30 | 46 (45 + 1 dust call) | 0.000011444 | 58254 | 0 | none |
| 90 Hz, MoveFix 1 | 0.666666687 | 30 | 46 | 0.000011444, used as the step | 1 | 1 | none |
| 72 Hz, MoveFix 1 | 0.833333313 | 30 | 36 | ends at 0 exactly | none | 0 | none |

- The 90 Hz numbers match the pass 15 float32 simulation exactly (duration 30 at 90 Hz: left 1.1e-05, x58,254). At 72 Hz duration 30 ends cleanly, as the simulation says (72 Hz flings only at 15, 40, 45 ... frames). Cause verified live for the flag rest.
- At this spot the extra call did not fling (leftover distance near 0 after the slide); the character's look-at after the rest was 2.0 m from before with MoveFix 0, 0.7 m with MoveFix 1, 1.1 m at 72 Hz. One run each, not proven to be the fix's effect.
- Ladder: not checked live (no ladder reachable). Pass 15 says the ladder start uses the same type-10 step; not verified.
- fps: 90 Hz about 86 frames a second (Rebuilt, RigB), game ticked 90; 72 Hz 72.00, game speed 1.0000.
- Not done: MoveFix 1 zero-difference at 60 Hz (by the arithmetic the fix can not trigger at 30/60/120 for whole-frame durations).
- Evidence: evidence\WoLongVR\2026-12-15\movefix (90_fix0.log, 90_fix1.log, 72_fix1.log).
- Game folder after the test: lab 104 brightness (xinput1_4.dll 4080aa99...) and its ini put back, as before this test.

## 2026-12-15: build 106 (1.1 test 106), move fix on, to Steve and a player

- Build 106 = 1.1 (tag v1.1) + lab 103/105 hooks with MoveFix on by default ([Probe] MoveFix=1 when the key is missing). Player log keeps: CAMJUMP (look-at > 2.5 m in one camera), MOVEINTERACT at each slide start, MOVEFIX FIX when it steps in, MOVEINTERACT BIG if a dust step is ever not fixed. Per-step and CAMPOS lines are lab only ([Probe] MoveLog=1, CamPos=1). Branch camjump, commit b5ede86, local only. Not in it: lab 101 (SpoofAccount, on main), 102 cutscene-hold, 104 brightness.
- xinput1_4.dll sha256 48354c723062cae789d09e28a0fe9fbe64181062e8d423048efd9d80315a5200. sigcheck 206 of 206. Exe 1.0.26.0 sha256 43600c45ced5ca7e26f717a16dc2643105bb4132d89be2d20eb1205359e16fbb.
- RigB smoke, 90 Hz null, player's ini with no MoveFix key: log "MOVEFIX 1", first flag rest: slide 30 frames, FIX at call 46 (left 0.000011444 used as the step), CAMJUMP only at the 3 load moves, 84.5 frames a second, game speed 0.999, no crash. Evidence: evidence\WoLongVR\2026-12-15\b106\90_smoke.log.
- Handed off to RigA 2026-12-15 07:13 Eastern: deployed.
- Player test zip: dist\WoLongVR_1.1_test106_movefix.zip (1.1 zip layout, xinput1_4.dll replaced, TEST-106-README.txt added), sha256 3b3b5ed6f47ca1e0e64dce0ab6b1cb160d0b05d43245346fcf089cad5d1359eb, 1,779,521 bytes. Not in the public repo, not a GitHub release.
## 2026-12-14 (RigB): game Screen Brightness did nothing in the headset (exe 1.0.26.0, sha256 43600c45...e16fbb)
- Players (Quest 3 / VD): the game's Screen Brightness does nothing in the headset. Reproduced with 1.1 (lab 103, same eye path), Steve's RigA ini (Rebuilt), night camp: eye pictures mean luma 41.9 / 42.1 / 42.1 at brightness 0 / 50 / 100 (p99 84-86). Flat (ini [Probe] VR=0): the brightness page background 56.7 at 0, 103 at 100: works flat. In VR the desktop mirror (back buffer) also changes (non-black mean 21 at 0, 44 at 100).
- Cause: the eye pictures are saved right before the final layout node (UI split callback 1, build 3). The game applies brightness in the last output pass (top-level run 306, the second CHdrOutputRenderNode exe+2935250, after layout 304 and copy colour 305), which writes the back buffer. The UI callback 2 has already put the 3D picture back, so the back buffer at Present = that draw's 3D picture with brightness, without UI.
- Fix, lab build 104 (worktree games\WoLongVR_bright, branch bright, from main c670fed; dll sha256 4080aa991dde395d7f743b6070e735505e43cdb21c7de154c05d89831595d0c7): at IDXGISwapChain::Present, in the saved-picture path, the back buffer is copied over the eye's saved picture (own allocator ring + fence, PRESENT -> COPY_SOURCE -> PRESENT) before it is sent or used by Rebuilt Stereo. Ini [Settings] GameBrightness (1 default, 0 off), lab `eyefinal 0/1`. Log: BRIGHT line once (back buffer 4494x3652 format 87 = saved picture format 87), BRIGHT stat every 5 s (360 per 5 s, skipped 0).
- Proof (Rebuilt, Steve's ini, night camp, on the brightness page with the world behind):

| Brightness | GameBrightness on | off |
|---|---|---|
| 0 | 20.2 (p99 55) | 42.1 (p99 85) |
| 50 (game default) | 42.1 (p99 83) | 42.4 (p99 85) |
| 100 | 59.6 (p99 103) | 42.0 (p99 83) |

  Default 50 is the same picture as before, so players who never touched brightness see no change. No HUD in the eye pictures (looked). Left/right means within 1 of each other.
- Not checked: HDR on (RigB has no HDR display; with HDR the back buffer format would differ from the saved picture and the copy is skipped, logged), cost (one full-size copy per draw, not measured), Native mode (tested in Rebuilt only), headset.
- Aoye glare lead: a player with brightness above 50 saw no change in VR; with this fix the setting will start to work, so warn players to put it back to 50 if they raised it.

## 2026-12-15 afternoon (RigB, 72 Hz null): lab 108 smoke and hand-off (exe 1.0.26.0, dll sha256 a9a752108d4a84a004cbd406614aa364979685a375c9c63a99c24df47035487e, commit 79d913c on main)
- Lab 108 = build 106 move fix (camjump) + Theater cutscene rules (cutscene-hold) + game brightness (bright). Steve said smoke test, then hand off (14:01 UTC).
- Smoke (fort): log "WoLongVR 1.1 (lab 108)", 59 of 59 signature hooks match once, HUD callback usable, RATE headset 72 Hz, STAT game s per real s 0.999-1.002, rate 72/72. MOVEFIX 1 and GameBrightness on (BRIGHT eye pictures taken after the output pass). Stereo by script (Native): vertical mean -0.008 px, horizontal median -28 px, near -8 / far -44. PresentMon wrote nothing (no fps capture).
- Theater (unlocked system save, then RigB's own restored): entry 47 109.1 s (flat 108.8, 29.98 frames a second, the 41 % sky does not end it); entry 26 45.5 s (flat 44.5) at 30.02 frames a second: right speed, the counter just ran 30 frames longer.
- Handed off: `lab.py WoLongVR handoff 108` -> deployed 2026-12-15 09:14 (RigB clock). The 106 dll from games\WoLongVR\build was kept as build\xinput1_4_build106_48354c72.dll there; build\xinput1_4.dll is now 108.
