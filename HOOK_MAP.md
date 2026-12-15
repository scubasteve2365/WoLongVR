# Wo Long VR: hook map (Phase 1)

**The mod must scan these signatures only after SteamStub has decrypted `.text` (for example on the first D3D12 device or first Present), never in `DllMain`.**

Written by the one-time reversing pass, 2026-11-20. Static reading only: the game was not launched, nothing in the game folder was changed, no mod code was written. Phase 1 hooks only.

## The exe this map was written against

| Item | Value |
|---|---|
| File | `D:\SteamLibrary\steamapps\common\WoLongFallenDynasty\WoLong.exe` on RigB |
| FileVersion | 1.0.26.0 (matches the brief) |
| sha256, original | `43600c45ced5ca7e26f717a16dc2643105bb4132d89be2d20eb1205359e16fbb` (matches the brief) |
| Size, PE timestamp | 56,524,256 bytes, 1775749265 (2026-04-09) |
| Steam build | 22723098 (from the brief, not re-read) |
| DRM | SteamStub variant 3.1 x64 (`.bind` section, `.text` encrypted on disk) |
| Analysis copy | `C:\VRLab\games\WoLongVR\re\WoLong_1.0.26.0_decrypted.analysis.bin` on RigB, made with Steamless 3.1.0.5 (`Steamless.CLI.exe --keepbind`) from a copy of the exe |
| sha256, analysis copy | `0cf28212c2fbd8fbf645eec3cb6162cd3684bb15c9d065c84ce58423a62981a2` |
| Image base | 0x140000000. Addresses below are `exe+offset` (RVA) |

The analysis copy is for reading only: never run it, never ship it, never put it in the game folder or the repo (`re/` is in `.gitignore`).

**Further protection: none found.** With the code readable: `.text` entropy is 6.3, 97 percent of it is covered by normal function records, there are 9,206 RTTI class names, and there are no Denuvo, VMProtect, Themida, Arxan, EasyAntiCheat or BattlEye strings or sections. The only executable sections are `.text` and `.bind` (the stub).

## How to read the signatures

- Every pattern matches exactly once in the executable sections of the analysis copy (`tools\sigcheck.py`, 200 of 200 rows after the fourteenth pass). `??` is a wildcard: every 4-byte displacement, 4-byte immediate and call or jump distance is wildcarded.
- No pattern starts on a function's first bytes. A function is found either from a **call site** (take the call's target and check it) or from a pattern **inside the body** (function start = match minus the delta given). Where both exist they must agree.
- "disp32 resolves to" means: read the 4-byte displacement at that offset; the address is the end of that instruction plus the displacement.
- Classes named with RTTI can also be found by their type name (`.?AV...@@`): sigcheck prints 7 vtable slots found that way. The engine's own objects (camera object, 3D view, post effect parameters) have **no RTTI**.
- Signatures were only checked on the Steam build 1.0.26.0. Other stores are untested.

## The frame, in order

1. `FRAME_SYNC`: app frame setup (rate, dt, pause), then the engine sync: the frame limiter loop and the engine dt.
2. `TICK_FIXED_DT` (PreUpdate worker): game dt = 1 / target rate. Game update tasks run.
3. `VIEW_BEGIN`: for each camera slot, read the game camera (`CAMOBJ_FILL`), build the frame camera record (`FRAMECAM_CTOR`, with the culling frustum from `FRUSTUM_BUILD`) and store it (`FRAMECAM_SLOT_STORE`).
4. 3D view task nodes register lights and scene objects against the frame camera's frustum (`CULL_LIGHT`, `CULL_VIEWTASK`).
5. `FRAME_KICK`: the view is committed and the render job starts. Render nodes copy the frame camera (`CAM_COPY`, `VIEWSETTING_RN`) and draw. DLSS is evaluated through Streamline (`SL_EVALUATE_DLSS`).
6. `RENDER_END` (message pump), then `PRESENT`.

## The camera record

`CKIDSCamera` (derived from `ktgl::CCamera`), used for the game camera's copy and, grown to 0x2a20 bytes, for the frame camera record.

| Offset | What |
|---|---|
| +0x00 | vtable (exe+2159258 `CKIDSCamera`, base exe+2906c40 `ktgl::CCamera`) |
| +0x10, +0x20, +0x30 | eye position, target position, up (4 floats each) |
| +0x40 | view matrix as built (look-at) |
| +0x80 | view matrix used (rolled by +0x150), world to view |
| +0xc0 | projection matrix, view to clip |
| +0x100 | world to clip (view times projection) |
| +0x140, +0x144 | near, far |
| +0x148, +0x14c | FOV in radians, aspect |
| +0x150, +0x154 | roll, orthographic size |
| +0x158 | flags: bit 0 orthographic, bit 1 near and far swapped |
| +0x160, +0x161 | view needs rebuild, projection needs rebuild |
| +0x170 and up | engine extras: post effect parameters copied in from a second record by exe+1a03370 (not a previous-frame camera, see the second pass) |
| +0x1d40, +0x1d44 | render scale x, y |
| +0x25d0 | frame record only: culling frustum (6 planes, then sign bytes at +0x60) |

Matrix layout (row or column major, handedness) was **not verified**: log one frame before changing anything.

View data (3D view object +0x3ca0): +0x18 frame allocator, +0x150 array of 32 frame camera pointers, +0x280 view settings, +0xe60 mask of active cameras.

## 1 and 2. Camera and projection

| Name | What it does | Address | Signature | Found by | Proven or assumed |
|---|---|---|---|---|---|
| `FRAMECAM_CTOR.call` | **Main camera hook (the mod can't work without it).** Constructor of the frame camera record. Once per active camera slot per frame, the 3D view's begin step (`VIEW_BEGIN`) calls it with `rcx` = new 0x2a20 byte record, `rdx` = frame allocator, `r8` = source camera (a `CKIDSCamera` on the caller's stack, just filled from the game's camera object). It copies the source camera into the record and builds the culling frustum from the source's world-to-clip matrix. Changing the source camera (`r8`) before the call changes what this frame culls and draws. | match exe+19fb8dc; call at match+0xe goes to exe+1bc3ca0 | `4C 8D 85 ?? ?? ?? ?? 48 8D 57 18 48 8B C8 E8 ?? ?? ?? ?? 4C 8B E0` | Data flow: `CKatanaViewSettingRenderNode` copies its camera from view data +0x150[slot]; the only writer of that slot is `FRAMECAM_SLOT_STORE`, which stores this constructor's result | Proven statically: single caller, argument order, copy of the source (leaf copy at exe+1bbe4b0), frustum built from source +0x100. **Assumed:** that no later step overwrites the record's matrices before the render nodes read them (a jitter step at exe+1bbbc40 calls `CAM_UPDATE` on a frame camera and rebuilds the frustum). Check with a zero-difference control first. |
| `FRAMECAM_CTOR.body` | Second signature for the same hook, inside the constructor right after the base copy (where it starts filling record +0x25d0). | match exe+1bc3cd6; function start exe+1bc3ca0 (match minus 0x36) | `0F 28 44 24 20 4C 8D B3 ?? ?? ?? ?? 0F 28 4C 24 30` | Same function, different bytes | Proven: same function (sigcheck resolves the same start) |
| `FRAMECAM_SLOT_STORE` | Where the finished frame camera record is stored: `mov [viewdata + slot*8 + 0x150], r12` at match+8. Slot 0 is the first camera; view data +0xe60 is the bit mask of active slots (up to 32). | match exe+19fb97f | `09 5D A0 8B 45 80 8B D0 4C 89 A4 C7` | Follows `FRAMECAM_CTOR.call` in the same function | Proven statically. That slot 0 is the gameplay camera is **assumed** |
| `VIEW_BEGIN.call` | The 3D view's begin-of-frame step (exe+19f8f60), called from a 3D view task node (exe+19272d0). For each camera slot it asks the camera object for its camera, builds the frame camera record and stores it. | match exe+19273d6; call at match+0x14 goes to exe+19f8f60 | `48 8D 44 24 40 48 89 44 24 28 8B 87 ?? ?? ?? ?? 89 44 24 20 E8` | Caller of `FRAMECAM_CTOR` | Proven statically: one caller. Which task node class owns exe+19272d0 is not known (the engine's own objects carry no RTTI) |
| `CAMOBJ_FILL.site` | The call that reads the game's camera: `call [rax+0x420]` at match+0x16 on the camera object (`r12`), filling the source `CKIDSCamera` at `[rbp+0x120]`. This is the record the game camera lives in, as the renderer sees it. | match exe+19f91b7 | `4D 8B 60 20 4C 89 65 C0 49 8B 04 24 48 8D 95` | First virtual call on each camera slot inside `VIEW_BEGIN` | Proven: call shape. **Not found:** the function behind vtable +0x420 (no RTTI on engine objects), so hook the call site or `FRAMECAM_CTOR`, not the callee |
| `CAM_UPDATE.call` | `ktgl::CCamera::Update(cam, bool forceView, bool forceProj)` (exe+169b530). Builds the view matrix from eye, target and up (+0x10, +0x20, +0x30) when the view flag (+0x160) or forceView is set, the projection when the projection flag (+0x161) or forceProj is set, then world-to-clip (+0x100) = view times projection. 39 call sites in 34 functions. | match exe+19f9848; call at match+0xc goes to exe+169b530 | `41 B0 01 33 D2 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? F3 0F 10 85` | WoLongFix's FOV pattern sits in the projection step this calls; RTTI vtables `ktgl::CCamera` (exe+2906c40) and `kids::impl_ktgl::CKIDSCamera` (exe+2159258) | Proven statically (read in full) |
| `CAM_UPDATE.body` | Second signature inside `CAM_UPDATE` (the eye, target, up load). | match exe+169b562; function start exe+169b530 (match minus 0x32) | `0F 10 41 10 0F 10 51 30 0F 28 C8 0F 5C 49 20` | Same function | Proven |
| `VIEW_LOOKAT.call` | The look-at view builder (exe+169bd50) as called from `CAM_UPDATE`: view matrix goes to camera +0x40, then to +0x80 (rolled by +0x150 when it is not 0). | match exe+169b562; call at match+0x16 goes to exe+169bd50 | `0F 10 41 10 0F 10 51 30 0F 28 C8 0F 5C 49 20 C6 81 ?? ?? ?? ?? 00 E8` | Inside `CAM_UPDATE` | Proven statically. 21 call sites in 19 functions use the same builder |
| `PROJ_UPDATE.call` | **Projection builder.** exe+169b680 `(cam)`: writes the projection matrix at camera +0xc0 from near +0x140, far +0x144, vertical FOV in radians +0x148, aspect +0x14c and flags +0x158 (bit 0 = orthographic branch, bit 1 = near and far swapped). 15 call sites in 13 functions. | match exe+169b5e8; call at match+0xa goes to exe+169b680 | `48 8B CF C6 87 ?? ?? ?? ?? 00 E8 ?? ?? ?? ?? 48 8B DE 0F 10 03` | WoLongFix "FOV: Global" pattern matches inside it at exe+169b809 (xmm1 = FOV, xmm2 = aspect there) | Proven statically (read in full). That +0x148 is the vertical FOV is taken from WoLongFix's maths, **assumed** |
| `PROJ_UPDATE.body` | Second signature inside the projection builder (start of the perspective branch; WoLongFix's hook point is match+0x25). | match exe+169b7e4; function start exe+169b680 (match minus 0x164) | `8B 83 ?? ?? ?? ?? 48 81 C1 ?? ?? ?? ?? F3 0F 10 05 ?? ?? ?? ?? F3 0F 10 93` | Same function | Proven |
| `PROJ_PERSP.call` | The perspective matrix maker (exe+169ba00): `rcx` = out matrix (camera +0xc0), xmm1 = FOV, xmm2 = aspect, xmm3 and `[rsp+0x20]` = near and far (order by flag bit 1), `[rsp+0x28]` = 2, `[rsp+0x30]` = 1.0. Symmetric only: an off-centre eye projection must be written over its output. | match exe+169b81d; call at match+0x16 goes to exe+169ba00 | `F3 0F 10 83 ?? ?? ?? ?? F3 0F 10 9B ?? ?? ?? ?? F3 0F 11 44 24 20 E8 ?? ?? ?? ?? 48 83 C4 50 5B C3 F3 0F 10 83` | Called from both ends of `PROJ_UPDATE` | Proven: 4 call sites (2 here, exe+1772fed, exe+18f121f). Depth convention (reversed Z or not) **not verified** |
| `FRUSTUM_BUILD.call` | **Culling.** Frustum builder exe+1656770 `(rcx = frustum out, rdx = world-to-clip matrix, r8b = flag bit 1)`. This call is inside `FRAMECAM_CTOR` and fills frame camera +0x25d0 (6 planes, 0x60 bytes, then sign bytes) from the source camera +0x100. For stereo the culling frustum must cover both eyes: pass a widened matrix here. | match exe+1bc4198; call at match+0x15 goes to exe+1656770 | `44 8B 82 ?? ?? ?? ?? 48 81 C2 ?? ?? ?? ?? 41 D1 E8 41 80 E0 01 E8 ?? ?? ?? ?? 44 8B 9C 24` | Last call in `FRAMECAM_CTOR`; `rdx` = source +0x100, `r8d` = source +0x158 shifted | Proven statically. 20 call sites in 19 functions build other frustums (list below) |
| `FRUSTUM_BUILD.body` | Second signature inside the frustum builder. | match exe+165677e; function start exe+1656770 (match minus 0xe) | `0F 57 C0 0F 2F 03 0F 97 C0 88 43 60 0F 2F 43 04` | Same function | Proven |
| `CULL_VIEWTASK.read` | Reader, **culling**: a 3D view task (exe+1927870) copies frame camera +0x25d0..+0x264f and tests scene objects against it. | match exe+1927956; function start exe+1927870 (match minus 0xe6) | `0F 28 80 ?? ?? ?? ?? 0F 29 45 D0 0F 28 88 ?? ?? ?? ?? 0F 29 4D E0` | Reads view data +0x150[0] then +0x25d0 | Proven statically (read in full) |
| `CULL_LIGHT.read` | Reader, **culling**: light registration (exe+1a00350) tests each light cone against frame camera +0x25d0 for every active camera slot. | match exe+1a00783; function start exe+1a00350 (match minus 0x433) | `48 8D 97 ?? ?? ?? ?? 8B 45 90 85 C0 74 05 83 F8 03` | `lea rdx, [framecam+0x25d0]` then the cone test exe+1652350 | Proven statically |
| `CAM_COPY.call` | Reader, **drawing**: the camera record copy (exe+d3130, `rcx` = dest, `rdx` = source). Render nodes copy the frame camera to their stack with it before drawing: 128 call sites in 117 functions. This match is the copy inside `CKatanaViewSettingRenderNode::Execute`. | match exe+b49f4; call at match+0x8 goes to exe+d3130 | `48 8B D3 48 8D 4C 24 30 E8 ?? ?? ?? ?? F3 0F 10 1D` | Copies the whole record field by field | Proven for the two readers opened (`VIEWSETTING_RN`, its base exe+198e740). The other 115 are **assumed** to be drawing passes from their place in the render node code (exe+1990d70 to exe+1d0e540) |
| `VIEWSETTING_RN.body` | Reader, **drawing**: `CKatanaViewSettingRenderNode::Execute(node, engine, frameId, viewData)` (exe+b48e0). Picks the camera slot (`((node+0x58c) >> 24 & 0x7f)` plus engine object +0x5c4), copies it, passes the copy to a game callback (exe+dea8e0) and runs the engine's view setup (exe+198e740). Camera +0x1d40 and +0x1d44 are render scale factors. | match exe+b4934; function start exe+b48e0 (match minus 0x54) | `48 8B 82 ?? ?? ?? ?? 33 DB 48 85 C0 74 0C 8B 80` | RTTI class name; vtable exe+2159290 slot 1 (sigcheck row `RTTI.ViewSettingRN.slot1`) | Proven statically |
| `CAMDATA_MGR.site` | Game side camera data: global pointer to `CCameraDataManager` (exe+31165e8). From WoLongFix: `[mgr+0x70]` = free camera data with FOV in degrees at +0x38 (default 50), `[mgr+0x80]` = lock-on camera data with FOV at +0x34. | match exe+f32f8; disp32 at match+0x3 resolves to exe+31165e8 | `48 8B 05 ?? ?? ?? ?? 48 8B 48 20 48 8B 40 18 48 3B C1 74 16 0F 1F 40 00 48 8B 10 80 7A 2C 00 74 71` | WoLongFix "CameraDataManager" pattern matches at match+7; RTTI name `CCameraDataManager` | Pattern confirmed (1 match). Offsets +0x70, +0x38, +0x80, +0x34 are WoLongFix's, **not checked by me** |

**Stereo notes for the build agent (leads, not proven):** the source camera at `FRAMECAM_CTOR` is the one place where a changed view and projection reach both culling and every drawing pass. A projection written straight into +0xc0 is lost if anything calls `CAM_UPDATE` with the projection flag on that record afterwards, so count calls to `PROJ_UPDATE` per frame for the frame camera before relying on it. The view data holds up to 32 camera slots per view and a mask, and the view setting render node picks its slot by index: whether a second slot can carry the second eye in the same tick is not known. **Corrected in the second pass:** the second `call [..+0x420]` in `VIEW_BEGIN` (exe+19f9816, into `[rbp+0x26f0]`) is a post effect parameter record, not the previous frame's camera. A same-frame second view is done by calling `RENDER_EXEC` twice (second pass, question 1).

### Other readers of the projection and camera, by kind

| Group | Kind | Functions (exe+) |
|---|---|---|
| Callers of `PROJ_UPDATE` (13 functions, 15 call sites) | Rebuild a projection. `169b530` is `CAM_UPDATE`. The rest are other cameras or passes: **not classified** | exe+e22be0, exe+13742b0, exe+169b530, exe+16ed5d0, exe+1a291c0, exe+1bf1880, exe+1c7da20, exe+1cdf460, exe+1d75180, exe+1d77200, exe+1d7e7e0, exe+1d7ec10, exe+1d80ae0 |
| Callers of `PROJ_PERSP` | Build a perspective matrix directly: **not classified** | exe+169b680, exe+1772d70, exe+18f1020 |
| Callers of `FRUSTUM_BUILD` (19 functions) | **Culling** (they build planes from a world-to-clip matrix). `1bc3ca0` is the frame camera. `1bbbc40` rebuilds the frame camera's frustum after a jitter update. Others are shadow, reflection or probe views: not opened | exe+e7060, exe+f39f0, exe+e22be0, exe+e2bf90, exe+15aeed0, exe+16b8300, exe+16d6210, exe+16fe390, exe+1a10d00, exe+1abfa20, exe+1b6d060, exe+1bbbc40, exe+1bc3ca0, exe+1be4520, exe+1c30b80, exe+1c6c5d0, exe+1d75180, exe+1d77200, exe+1d7b200 |
| Callers of `CAM_UPDATE` (34 functions) | Rebuild a camera copy's matrices. Mostly render nodes working on their own copy (**drawing**, assumed) | exe+6da4e0, exe+13742b0, exe+15aa690, exe+1607530, exe+16d6210, exe+16fc090, exe+16fc7e0, exe+16fd7b0, exe+1869160, exe+1869520, exe+18827e0, exe+1883170, exe+1952510, exe+19f8f60, exe+1a832e0, exe+1ac74c0, exe+1bbbc40, exe+1bbc960, exe+1bc9350, exe+1bd1bd0, exe+1be54a0, exe+1be65b0, exe+1bec850, exe+1bed900, exe+1bee390, exe+1bf0c00, exe+1bf91b0, exe+1c04ed0, exe+1c05370, exe+1c0e9a0, exe+1c0f1a0, exe+1c1af00, exe+1c36740, exe+1d7b200 |
| Callers of `CAM_COPY` (117 functions) | **Drawing** (assumed for all but the two opened): each takes its own copy of the frame camera | first exe+b48e0, last exe+1d0e540; full list from the call scan of exe+d3130 |
| Readers of frame camera +0x25d0 planes | **Culling** | 1927870, 1a00350, 1a0fae0, 1a10360, 1b6bae0, 1b6c280, 1b7a730, 1b7af30, 1b7d6d0, 1ba1c70, 1ba2470, 1c2d690, 1c2fd10, 1c36e60, 1c38bf0, 1c80470, 1c85af0 to 1c97250 (14 functions) |

Direct readers of camera +0xc0 or +0x100 through a plain pointer can't be listed by static search (the offsets are too common). The counters in the first build are the check.

## 3. Render path

| Name | What it does | Address | Signature | Found by | Proven or assumed |
|---|---|---|---|---|---|
| `PRESENT.call` | **Present (the mod can't work without it).** Renderer vtable slot 30 (exe+19ed8e0, profiler label "Present") calls the device's present function exe+16287c0 `(rcx = CDX12GraphicsDevice)`. Once per frame. | match exe+19ed933; call at match+0x16 goes to exe+16287c0 | `48 8B 5E 18 48 8D 8E ?? ?? ?? ?? 4C 8B C6 E8 ?? ?? ?? ?? 48 8B CB E8` | String "Present"; RTTI `CDX12KatanaRenderer` slot 30 (sigcheck row `RTTI.Renderer.slot30`); vsync field reader | Proven statically |
| `PRESENT.body` | Second signature, inside the device present function: `mov edx, [device+0x28cc]` (sync interval). At match+0x36 is `call [rax+0x40]` = `IDXGISwapChain::Present(rcx = [device+0x28f8], edx = sync interval, r8d = flags from device+0x28a0)`. | match exe+1628a5e; function start exe+16287c0 (match minus 0x29e) | `8B 97 ?? ?? ?? ?? 48 85 ED 0F B6 C3 8B CE 0F 45 C8` | The option code writes device +0x28cc from the vsync option (`OPT_VSYNC.present`) | Proven statically. If device +0x28a8 is not null, that swap chain is presented instead: purpose **not known** |
| `SWAPCHAIN_CREATE.call` | **Swap chain creation.** Device function exe+161ed20 `(device, modeDesc, windowDesc)`, called from the device reset exe+161d5b0 (which the app's reset exe+f33a0 calls on start and on every resolution or display mode change). | match exe+161d991; call at match+0xc goes to exe+161ed20 | `4C 8D 45 90 49 8B CF 48 8D 54 24 60 E8` | Writer of device +0x28f8 | Proven statically: one caller |
| `SWAPCHAIN_CREATE.body` | Second signature inside it: at match+0xa `call [rax+0x50]` = `IDXGIFactory::CreateSwapChain(factory, [device+0x28f0] command queue, desc on stack, out device+0x28f8)`. The factory comes from the exe's own import `dxgi!CreateDXGIFactory1`. A retry with another format follows on failure, then `MakeWindowAssociation(hwnd, 3)`. | match exe+161ee82; function start exe+161ed20 (match minus 0x162) | `8B 47 3C 89 44 24 70 48 8B 01 FF 50 50 85 C0` | Imports: `CreateDXGIFactory1` (IAT exe+20c89a8), `DwmGetCompositionTimingInfo` | Proven statically. Swap chain is later used as `IDXGISwapChain3` (vtable +0x130) |
| `FRAME_KICK.body` | Where the frame's render is kicked: `CKatanaEndRegisterPrimitive3DViewTaskNode::Execute` (exe+b4040). Waits while a device reset is running (app +0x470), then runs the view's commit to the renderer (exe+19fc910) and starts the render job (`[x+0x20]->vtable+8`, handle kept at engine +0x118). Once per frame, after culling. | match exe+b4160; function start exe+b4040 (match minus 0x120) | `49 8B 46 08 33 D2 48 8B 58 10 49 8B 47 18` | RTTI class name; vtable slot 1 (sigcheck row `RTTI.FrameKickNode.slot1`) | Proven: what it calls. **Assumed:** that this is the only kick per frame and which thread runs the render nodes |
| `FRAME_SYNC.call` | Start of frame: `CKatanaFrameSyncTaskNode::Execute` (exe+b4490) calls the app's frame setup (`FRAME_SETUP`, exe+e6170) and then the engine frame sync (exe+1956a70), which holds the frame limiter and the time step. | match exe+b44db; call at match+0x15 goes to exe+e6170 | `48 8B 8D ?? ?? ?? ?? 4C 8B 70 20 4D 8B CE 48 8B 89 ?? ?? ?? ?? E8` | RTTI class name; vtable slot 1 (sigcheck row `RTTI.FrameSyncNode.slot1`); profiler label "Sync" | Proven statically |
| `RENDER_END.body` | End of render, renderer vtable slot 29 (exe+dbd90, label "EndRenderNode"): pumps Windows messages (`PeekMessageA`, `TranslateMessage`, `DispatchMessageA`), then finishes the render (exe+19ed6f0). Slot 30 (Present) follows. | match exe+dbe2b; function start exe+dbd90 (match minus 0x9b) | `FF 15 ?? ?? ?? ?? 85 C0 75 BB 48 8B CF E8 ?? ?? ?? ?? 80 BB ?? ?? ?? ?? 00` | String "EndRenderNode"; RTTI `CDX12KatanaRenderer` slot 29 | Proven statically. So the window thread is the thread that ends the frame |
| `SL_LOAD` | **Streamline.** The exe does not import `sl.interposer.dll`: it loads it here with `LoadLibraryW` (exe+1410ed0) and looks up 17 functions by name into a wrapper object (+0x4f0 `slInit` ... +0x570 `slSetD3DDevice`). | match exe+1410fac; disp32 at match+0x3 resolves to exe+28f99a8 | `48 8D 0D ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 48 8B D8 48 85 C0 0F 84` | Wide string "sl.interposer.dll"; ANSI names "slInit" etc. | Proven statically |
| `SL_SET_D3D_DEVICE.site` | The game hands its own D3D12 device to Streamline (`slSetD3DDevice`, call at match+0x10). `slUpgradeInterface` is looked up but never called from the wrapper (exe+140b000 to exe+1413000): the device and the swap chain the game uses are the real ones, not Streamline proxies. | match exe+140d15f | `80 78 01 01 75 1A 48 8B 80 ?? ?? ?? ?? 48 8B CF` | Search of every use of wrapper +0x548 and +0x570 | Proven for the wrapper code. A call from elsewhere through a copied pointer is not ruled out: **assumed** none |
| `SL_EVALUATE_DLSS.site` | DLSS runs here: exe+140ed60 sets the constants (`SL_SET_CONSTANTS`) and calls `slEvaluateFeature` (through `r10`, call at exe+140ef9e) under a lock. | match exe+140ef4b; function start exe+140ed60 (match minus 0x1eb) | `0F 10 80 ?? ?? ?? ?? 4C 8B 90 ?? ?? ?? ?? 48 8D 54 24 30 0F 10 88` | String "slEvaluateFeature_DLSS" | Proven statically |
| `SL_SET_CONSTANTS.site` | Reader, **drawing**: exe+1411680 calls `slSetConstants` (camera matrices, jitter and motion vector scale for DLSS). The wrapper keeps its own camera copy (made at exe+140d2f0). | match exe+1411733; function start exe+1411680 (match minus 0xb3) | `48 8B 86 ?? ?? ?? ?? 4C 8D 86 ?? ?? ?? ?? 48 8B 96 ?? ?? ?? ?? 48 8B CB` | String "slSetConstants" | Call proven. Which camera fields go into the constants was **not read** |
| `SL_SET_TAG.site` | Resource tagging for DLSS and NIS (`slSetTag`, exe+140e9c0). | match exe+140ec7c; function start exe+140e9c0 (match minus 0x2bc) | `0F 28 45 D0 48 8D 8A ?? ?? ?? ?? 48 8B 82 ?? ?? ?? ?? 45 8D 42 02` | String "slSetTag_dlss_nis" | Proven: call shape only |

**How Streamline sits in the path:** it is loaded by name at run time and used only through explicit calls (`slSetD3DDevice`, `slSetTag`, `slSetConstants`, `slEvaluateFeature`, Reflex markers). The game creates its factory with the real `dxgi.dll` import and presents on the real swap chain, so a hook on the DXGI swap chain's Present sees the game's own call. Features asked for: DLSS, NIS and Reflex (`slIsFeatureSupported_DLSS`, `_NIS`, `_REFLEX`). **No DLSS frame generation code was found in the exe**: no `slDLSSG*` name, no frame generation option, and no proxy swap chain. The `sl.dlss_g.dll` and `nvngx_dlssg.dll` files in the game folder look unused (assumed from the exe, not verified at run time).

Device object (`ktgl::CDX12GraphicsDevice`, reached as `[[[app+0x10]+0xe0]+0x18]`): +0x560 command list, +0x28a0 present flags, +0x28cc sync interval, +0x28f0 command queue, +0x28f8 swap chain, +0x2900 monitor refresh rate (float, from DWM).

## 4. Game tick

| Name | What it does | Address | Signature | Found by | Proven or assumed |
|---|---|---|---|---|---|
| `TICK_FIXED_DT.body` | **Game time step (the mod can't work without it).** `PreUpdateTaskWorker` (exe+e9040), once per frame: copies target rate app +0x484 to +0x480 (and +0x48c to +0x488), then **dt = 1.0 / rate** into app +0x490 and into the frame context (`[app+0x2f8]` +0x10 and +0x18 = dt in seconds, +0x14 and +0x1c = dt times 60). The step is fixed, not measured: the game runs at the right speed only when the real frame rate equals app +0x484. It also measures the real frame time (app +0x498, microseconds) but only for statistics. | match exe+e9137; function start exe+e9040 (match minus 0xf7) | `8B 86 ?? ?? ?? ?? 0F 57 C0 8B 8E ?? ?? ?? ?? F3 0F 10 0D ?? ?? ?? ?? 48 8B 7C 24 78` | Readers of the fps option; RTTI `PreUpdateTaskWorker@CApplication` slot 2 (sigcheck row) | Proven statically. **Assumed (decides the design):** that writing 72 to app +0x484 and +0x48c gives correct speed at 72 Hz. Game code reads the rate as a whole number (for example `imul ecx, [app+0x484], 0x3c` at exe+e6a8a) and at least one place compares a +0x484 field with 30 (exe+4fdf14, object not confirmed), so values other than 30, 60, 120 must be tested on the game's own clock |
| `TICK_FPS_APPLY.call` | The per-frame option step exe+7e45c0 (called from the app update exe+e7060): when the fps option byte differs from its cache (exe+4141fd8) it writes 30, 60 or 120 to app +0x484 and +0x48c. It does not rewrite them otherwise, so a value the mod writes stays until the player changes the option. | match exe+e7985; call at match+0x7 goes to exe+7e45c0 | `48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 49 8B 55 00 0F 10 4A 40` | Reader of the fps option | Proven statically |
| `TICK_FPS_APPLY.glob` | Second signature for the same data: the fps option byte (exe+4141ed8: 0 = 60, 1 = 120, 2 = 30). | match exe+7e47f6; disp32 at match+0x3 resolves to exe+4141ed8 | `0F B6 05 ?? ?? ?? ?? 3A 05 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 0F B6 C8 84 C0` | Option name table exe+2f5ed30 | Proven statically |
| `G_APP.glob` | Global pointer to the application object (`CDX12Application`, exe+413a280). Fields used in this map: +0x10 engine, +0x2f8 frame context, +0x378 state flags (bit 2 = paused: dt becomes 0), +0x37c flags asked for next frame, +0x470 and +0x471 reset handshake, +0x480 to +0x494 rates and dt, +0x918 HWND, +0x929 windowed flag, +0x93d active flag. | match exe+7e481a; disp32 at match+0x3 resolves to exe+413a280 | `48 8B 05 ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? EB 46` | Used by the option step | Proven statically for the fields named |
| `FRAME_LIMITER.loop` | **Frame rate limit.** Inside the engine frame sync (exe+1956a70): `while (now - lastFrame < QPCfrequency / rate) { run jobs; Sleep(0); }`. The `jae` at match+9 leaves the loop. `rate` is the value the app passed in (`FRAME_SETUP`, from app +0x480). There is no "unlimited" option: 30, 60 or 120. | match exe+1956e10 | `48 8B C3 48 2B C7 49 3B C7 0F 83 ?? ?? ?? ?? 49 8B 7E 08` | Profiler label "Sync"; clock reads around a Sleep(0) loop | Proven statically |
| `FRAME_LIMITER.dtmode` | Right after the limiter: the engine's own dt. If the fixed-step flag (bit 0 of sync object +0xe4) is set, dt = 1.0 / rate, else dt = measured time. Stored at timer +0x18. | match exe+1956fa0 | `F6 84 24 ?? ?? ?? ?? 01 0F 57 C0 74 1C 8B 9C 24` | Same function | Proven statically. Which mode the game runs in is **not verified** (the app side dt in `TICK_FIXED_DT` is fixed either way) |
| `FRAME_SETUP.body` | The app's frame setup (exe+e6170): passes {rate = app +0x480, flags, dt = app +0x490} to the engine. **Pause:** when bit 2 of app +0x378 is set it sends dt = 0 and zeroes frame context +0x10. | match exe+e6257; function start exe+e6170 (match minus 0xe7) | `F3 41 0F 10 84 24 ?? ?? ?? ?? F3 0F 11 45 E3 41 8B 84 24` | Called first in `FRAME_SYNC` | Proven statically |

**Time scale: not found as one global.** The game dt is `1 / app+0x484` with no multiplier at the point it is made. Pause is the app flag (dt = 0). Hit stop is per character (`CActionHitStopManager`), not a world clock. If a world time scale exists it is applied further down and was not mapped.

**What this means for 72 Hz:** with the game's own options the step is 1/60 or 1/120 while the headset shows 72 frames, so the game would run 20 percent fast or 40 percent slow. The mod has to make the rate 72 (app +0x484 and +0x48c, which also sets the limiter to 72) or replace dt, and then measure game speed on the game's clock. A dynamic quality step (exe+7f2640) also compares frame time with 1 / rate.

## 5. Settings the game's own menu reads

| Name | What it does | Address | Signature | Found by | Proven or assumed |
|---|---|---|---|---|---|
| `OPT_VSYNC.load` | **The option block.** The settings loader (exe+7e5d10) reads `graphics_option.json` into globals; this match resolves the VSync field (exe+4141f50). The other fields sit at fixed offsets from it (table below). The game's menu page writes the same globals (exe+12200c0), then `OPT_APPLY` runs and the saver (exe+7e61e0) writes the file. | match exe+7e5d77; disp32 at match+0xd resolves to exe+4141f50 | `4C 8D 05 ?? ?? ?? ?? 48 8B CD 48 8D 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 48 8D 15` | Strings "vsync", "./graphics_option.json" and the other key names | Proven statically: loader, saver, defaults (exe+7e6c70) and menu write all use the same addresses |
| `OPT_VSYNC.present` | Second reader of the VSync field: the app's per-frame window step (exe+1402c20, `CDX12Application` slot 6) turns it into the sync interval at device +0x28cc (option 0 = ON gives 1, option 1 = OFF gives 0). | match exe+1402d3e; disp32 at match+0xb resolves to exe+4141f50 | `40 38 BE ?? ?? ?? ?? 75 45 39 3D ?? ?? ?? ?? 40 0F 94 C7 39 3D` | Reader of exe+4141f50 next to the device pointer chain app +0x10, +0xe0, +0x18 | Proven statically |
| `OPT_DISPLAY_MODE.glob` | Display mode field (exe+4141ed0: 0 = WINDOW, 1 = FULLSCREEN, 2 = BORDERLESS), read in the display apply step. | match exe+1404fa0; disp32 at match+0x2 resolves to exe+4141ed0 | `83 3D ?? ?? ?? ?? 01 0F B6 87 ?? ?? ?? ?? 75 0D 84 C0 74 14` | Option name table exe+2f5ee08 | Proven statically |
| `OPT_SCALING.glob` | Upscaler choice (exe+4141f90: 0 = BILINEAR, 1 = FSR1, 2 = FSR2, 3 = XESS, 4 = DLSS), read by the app's device reset (exe+f33a0), which builds the matching setting object (`DLSSSetting`, `XessSetting` ...). | match exe+f33e9; disp32 at match+0x2 resolves to exe+4141f90 | `8B 15 ?? ?? ?? ?? 48 8D 4D 28 E8 ?? ?? ?? ?? 90 48 8B 55 28` | Option name table exe+2f5e598; RTTI `resolution_scaling::*Setting` | Proven statically |
| `OPT_EFFECTS.frame` | Per-frame effect switches (exe+7e4ee0, `rcx` = post effect parameters): when an option is 1 (OFF) it zeroes the matching field: ambient occlusion +0x1118, chromatic aberration +0x156c, screen space reflection +0xf0c, depth of field +0x14c4, lens flare +0x38, film grain +0x1650 and +0x165c. | match exe+7e51d5; disp32 at match+0x2 resolves to exe+4141f68 | `83 3D ?? ?? ?? ?? 01 75 06 89 BB ?? ?? ?? ?? 83 3D ?? ?? ?? ?? 01 75 06 89 BB ?? ?? ?? ?? 83 3D ?? ?? ?? ?? 01 75 06 89 BB ?? ?? ?? ?? 83 3D ?? ?? ?? ?? 01 75 06` | Readers of the option fields | Proven statically. Meaning of each zeroed field is taken from the option that guards it |
| `OPT_EFFECTS.call` | Second signature: the call to the effect switch function from the app update (exe+e7060). | match exe+e7b50; call at match+0x5 goes to exe+7e4ee0 | `33 D2 48 8B CB E8 ?? ?? ?? ?? 48 8D 7D D8 49 8B F6` | Caller | Proven |
| `OPT_APPLY.call` | Apply after a menu change (exe+7e7a10, called from exe+7bba40): pushes the option block into the engine and the system save data. Motion blur is applied here only (`[[exe+412c538]+0xfe1df8]+0xb7c`), not in the per-frame switches. | match exe+7bba63; call at match+0x12 goes to exe+7e7a10 | `33 FF 48 8B 98 ?? ?? ?? ?? 48 85 DB 0F 84 ?? ?? ?? ?? E8 ?? ?? ?? ?? 39 BB` | Readers of the option fields | Proven: call and the motion blur write. The rest of the function was not read |

File: `Documents\KoeiTecmo\Wolong\Savedata\graphics_option.json` (read at start, written on apply). Option block, all 4-byte fields unless noted. ON/OFF fields: **0 = ON, 1 = OFF**.

| Setting | JSON key | Address | Values |
|---|---|---|---|
| VSync | `vsync` | exe+4141f50 | 0 ON, 1 OFF |
| Frame rate limit | `fps` | exe+4141ed8 (1 byte) | 0 = 60, 1 = 120, 2 = 30. No unlimited choice |
| Upscaler | `resolution_scaling_type` | exe+4141f90 | 0 BILINEAR, 1 FSR1, 2 FSR2, 3 XESS, 4 DLSS |
| DLSS mode | `dlss_parameters_mode` | exe+4141fa8 | 0 ULTRA_QUALITY, 1 QUALITY, 2 BALANCED, 3 PERFORMANCE, 4 ULTRA_PERFORMANCE |
| XeSS mode | `xess_parameters_mode` | exe+4141fa4 | same list |
| FSR1 and FSR2 mode, sharpness | `fsr1_parameters_mode` ... | exe+4141f94, f98 (float), f9c, fa0 (float) | same list |
| DLSS frame generation | none | none | **Not in the exe** (see section 3) |
| Ambient occlusion | `ambient_occlusion` | exe+4141f68 | 0 ON, 1 OFF |
| Screen space reflections | `screen_space_reflection` | exe+4141f64 | 0 ON, 1 OFF |
| Motion blur | `motion_blur` | exe+4141f6c | 0 ON, 1 OFF |
| Chromatic aberration | `chromatic_aberration` | exe+4141f70 | 0 ON, 1 OFF |
| Film grain | `film_grain` | exe+4141f74 | 0 ON, 1 OFF |
| Bloom | none | none | **No menu option.** Shader parameter "BloomScale" is looked up by name at exe+1743692 (lookup exe+1761ea0, value at result +0x10); kids parameter names "BloomWeight", "LensSimulationBloomScale". Turning it off needs another way, **not mapped** |
| Depth of field, lens flare | `dof`, `lens_flare` | exe+4141f78, exe+4141f7c | 0 ON, 1 OFF |
| Display mode | `display_mode` | exe+4141ed0 | 0 WINDOW, 1 FULLSCREEN, 2 BORDERLESS |
| Resolution | `resolution` | exe+4141f4c | index: 0 = 3840x2160, 1 = 3440x1440, 2 = 2560x1440, 3 = 2560x1080, 4 = 2048x1152, 5 = 1920x1080, 6 = 1600x900, 7 = 1366x768, 8 = 1280x720 |
| Render scale | `rendering_resolution` | exe+4141f54 | 0 = 100%, 1 = 90% ... 5 = 50% |
| Others | `config_type`, `game_mode`, `texture_detail`, `model_lod`, `volumetric_fog`, `volumetric_cloud`, `subsurface_scattering` | exe+4141f48, edc, f60, f80, f84, f88, f8c | `game_mode`: 0 RESOLUTION_PRIORITY, 1 FPS_PRIORITY. Shadow quality and distance are assumed at exe+4141f58 and f5c |

Resolution table: exe+2f6f7a0, 15 entries of 0x1c bytes (id byte at +4, width at +8, height at +0xc), filled by code at start (only the first entry is in the file). WoLongFix's custom resolution rewrites the 3440x1440 entry in memory; its pattern is run-time data and can't be checked statically.

## 6. Focus loss and window checks

| Name | What it does | Address | Signature | Found by | Proven or assumed |
|---|---|---|---|---|---|
| `WNDPROC.activateapp` | **Focus loss.** Main window procedure (exe+1401a90), `WM_ACTIVATEAPP`: when app +0x929 is 0 (display mode FULLSCREEN) and the app loses focus, the game **minimises its window** (`ShowWindow(SW_MINIMIZE)`), and restores it on return. In WINDOW and BORDERLESS (app +0x929 = 1) it does nothing. | match exe+1401b01; function start exe+1401a90 (match minus 0x71) | `80 B8 ?? ?? ?? ?? 00 0F 85 ?? ?? ?? ?? 80 B8 ?? ?? ?? ?? 00 74 41 85 ED` | `RegisterClassExA` caller exe+1401f30; `DefWindowProcA` tail call | Proven statically. No pause is set in the window procedure |
| `WNDPROC.size` | Window size check, `WM_SIZE` in WINDOW mode: if the chosen resolution is taller than the desktop work area (exe+7e7650, exe+7e7140) the game switches the option to FULLSCREEN. | match exe+1401c84; function start exe+1401a90 (match minus 0x1f4) | `83 3D ?? ?? ?? ?? 00 75 A8 E8 ?? ?? ?? ?? 48 8D 4C 24 68 E8` | Reader of the display mode option | Proven statically (branch read; the comparison's exact units **assumed**) |
| `INPUT_FOCUS.site` | Input focus: the input update (exe+141de70) sets input object +0x110 = (`GetForegroundWindow()` == own HWND at +0x48) every frame. | match exe+141def0; function start exe+141de70 (match minus 0x80) | `FF 15 ?? ?? ?? ?? 48 39 43 48 0F 94 C0 88 83 ?? ?? ?? ?? 48 8B 7B 18` | Only caller of `GetForegroundWindow` | Proven statically. That the game drops pad input when this is 0 is **assumed** |
| `DISPLAY_APPLY.call` | Display mode apply (exe+1404ef0), from the per-frame window step: sets app +0x929 (0 only for FULLSCREEN), places the window (exe+1402db0: `GetSystemMetrics`, `GetMonitorInfoA`, `AdjustWindowRectEx`). | match exe+1402d36; call at match+0x3 goes to exe+1404ef0 | `48 8B CE E8 ?? ?? ?? ?? 40 38 BE ?? ?? ?? ?? 75 45 39 3D ?? ?? ?? ?? 40 0F 94 C7` | Readers of the display mode option | Proven statically |

**Pause on focus loss: none found.** The window procedure does not pause, and no code was found that sets the pause flag from the focus state. What focus loss does do: FULLSCREEN minimises the window (which will stop or starve rendering), and the input focus flag goes to 0. For VR use WINDOW or BORDERLESS and make the focus flag stay 1. Not verified at run time.

Desktop and monitor size readers: exe+7e71e0 (resolution list: `GetSystemMetrics`, `EnumDisplaySettingsA`, `GetMonitorInfoA`, `DwmGetCompositionTimingInfo`), exe+7e7650 (desktop size), exe+1402db0 (window rectangle), exe+161d5b0 and exe+162a000 (device reset: `EnumDisplaySettingsA`), `SWAPCHAIN_CREATE` (refresh rate from DWM).

Input imports, for blocking game input while the menu is open: `XINPUT1_4` by ordinal, IAT slots exe+20c87a8 (ordinal 2, `XInputGetState`), exe+20c87a0 (ordinal 3), exe+20c8798 (ordinal 4); `DINPUT8` is also imported. Not mapped further.

## WoLongFix patterns confirmed

Lyall's WoLongFix (MIT, commit e08edb3, 2025-07-18, read from codeberg.org/Lyall/WoLongFix) was used as a lead. On this build:

| WoLongFix pattern | Matches | Where it lands |
|---|---|---|
| FOV: Global | 1 | exe+169b809, inside `PROJ_UPDATE` (led to the whole camera class) |
| FOV: CameraDataManager | 1 | exe+f32ff, `CAMDATA_MGR.site` |
| Current Resolution | 1 | exe+140f3b6, inside the Streamline options function exe+140f040 |
| Resolution String | 2 | exe+1212f56 and exe+1213145 (not used here) |
| HUD: Size, HUD: Objects, HUD: Gameplay, Model Quality Distance | 1 each | later phases, not mapped |
| Custom Resolution | 0 in the file | run-time data (the resolution table) |

If any of its findings are used in the mod, credit Lyall.

## Not found, or left open

Second pass additions: the function that steps the banner cloth, the source of the previous view-projection for the game's own velocity pass, which render nodes read the packet's time step, and per-eye DLSS history. The sixth pass answers the previous camera and per-eye DLSS, and corrects the jitter step. The seventh pass covers the GPU occlusion culling and confirms the velocity pass reads the view data cameras. The eighth pass covers the effect display list, the exposure history, the fog history and the hair step, and corrects the sixth pass on where the exposure history is.

1. The function behind the camera object's vtable +0x420, and the game-side class that owns the gameplay camera (hook the call site instead).
2. A global time scale.
3. A pause on focus loss.
4. A bloom switch.
5. DLSS frame generation (looks absent).
6. Answered in the second pass: the window thread runs the render nodes, and the render executor can be called twice (`RENDER_EXEC`).
7. Matrix conventions and depth direction.
8. The purpose of the second swap chain pointer at device +0x28a8.
9. Each of the 117 camera copy users and 13 projection rebuild users one by one.

## Second pass (2026-11-20): render twice, the engine clock, previous camera

Static reading only, same analysis copy, game not launched. Answers to three questions from the feasibility evening. "Proven" below means read in the code; nothing here has run yet.

### How a frame really flows (corrects "The frame, in order")

The game update and the render are two loops that meet at a packet queue.

| Step | Where | Thread |
|---|---|---|
| Update task graph for frame N: `FRAME_SYNC`, game tasks, `VIEW_BEGIN`, culling, `FRAME_KICK` | task nodes | workers |
| `FRAME_KICK` calls the view commit (exe+19fc910: sorts and builds the draw lists per frame camera), then 3D view slot 1 (`VIEW_DETACH`, exe+19ff490) takes the frame's **view data** off the view and stores it at engine +0x118 | exe+b4040 | worker |
| `FRAME_KICK` also starts the **next frame's** `PreUpdateTaskWorker` as a job (`PREUPDATE_KICK`, exe+e8ce0). So `TICK_FIXED_DT` for frame N+1 runs on a worker at the end of frame N, not inside frame N+1's graph | exe+b415b | worker |
| Commit to next render (`COMMIT_NEXT`, exe+18c0770, from `CKatanaCommitToNextRenderTaskNode`): moves engine +0x118 to +0x120 (queued). It waits while the render side still holds an older queued packet | exe+ae350 | worker |
| Engine main loop (exe+18bec30) calls the engine render (exe+18be7b0) in a loop while the update graph runs | `ENGINE_RENDER.call` | window thread |
| Engine render: takes the queued packet (+0x120) as current (+0x128), then calls the render executor | exe+18be7b0 | window thread |
| Render executor (`RENDER_EXEC`, exe+18d55b0): renderer slot 28 (begin, exe+dbb30), every render node in the list, slot 29 (`RENDER_END`), slot 30 (`PRESENT`) | exe+18d55b0 | window thread |

Engine object (`[app+0x10]`, also `[[ctx+8]+0x10]` in task nodes): +0xe0 renderer, +0x110 render graph (node list at graph +0x20), +0x118 view data being filled, +0x120 view data queued, +0x128 view data being drawn, +0x198 and +0x199 frame id counters, +0x19e update frames per render (set by `FRAME_SETUP` to app +0x480 / app +0x488, at least 1).

View data (the packet, one of 4 at 3D view +0x210, 0xe70 bytes each): +0x150 frame camera pointers, +0x254 frame id byte, +0x280 view settings, **+0x29c shader time, +0x2a0 time step**, +0xe60 mask.

Render node entry (list at graph +0x20): +0x30 node object, +0x38 next entry. A node's Execute is vtable slot 1: `Execute(node, engine, frameId, viewData)`. The third argument is the frame id byte (engine +0x199), not a view index: `VIEWSETTING_RN` takes its camera slot from node +0x58c and renderer +0x5c4.

### Question 1: draw the 3D view twice in one engine frame

**Answer: call the render executor twice with the same view data.** `RENDER_EXEC` (exe+18d55b0) is a plain function: `(rcx = renderer, rdx = engine, r8 = node list, r9d = frame id, [rsp+0x20] = view data)`. Each call is one whole render frame (begin, all nodes, end, present) and nothing in it advances the game. Hook it (function start or its one call site), call the original, change the frame camera record at view data +0x150[0] to the other eye, call the original again. The packet stays alive until the next engine render call, so both calls see the same lists.

Why this is expected to work:
- The engine has this path itself. When no new packet is queued, the engine render keeps the current packet (same frame id) and would draw it again. It only skips because renderer slot 3 (exe+14273a0, `mov al,1; ret`) says "skip repeated frames" (`RENDER_SKIP.site`). So drawing one packet twice is something the engine was built to do.
- Begin, end and present are exactly what a normal frame does, so command lists, descriptor heaps and the back buffer are handled as usual. The mod sees two presents per game tick and decides in its Present hook what reaches the window.
- Culling and the draw lists are built once on the update side (with the widened frustum from `FRUSTUM_BUILD.call`), so both eyes draw the same objects. Render nodes copy the camera from view data +0x150[slot] every time they run (`CAM_COPY`), so a changed record is picked up by the second call.
- The jitter step (exe+1bbbc40) is called from a culling function (exe+1b7d6d0), on the update side, once per packet. Both eyes get the same jitter.
- The game update is not touched: one tick per two draws. Nothing can move between the eyes on the CPU side, and the frame limiter and `TICK_FIXED_DT` stay as they are: set the rate to the headset rate.

What to check first (not proven, needs the game):
1. **Zero-difference control:** call `RENDER_EXEC` twice with no camera change, with a non-temporal upscaler (Bilinear or FSR1), and compare the two pictures. Differences point at render nodes that keep state between draws.
2. **Render nodes that step a simulation on the GPU** would step twice per tick: `CGrassVertexDisplacementRenderNode`, `CTree2WindRenderNode`, `CSimulationMeshUpdateRenderNode`, `CComputeSkinningRenderNode`, `CFluidRenderNode`, `CSnowDeformRenderNode`, `COldEffectRenderNode`. The time and step they get are in the packet (view data +0x29c, +0x2a0), so both draws see the same time. If something still runs at double speed or differs between eyes, set view data +0x2a0 to 0 before the second call. Which nodes read +0x2a0 was not traced.
3. **History buffers:** anything temporal (DLSS, FSR2, XeSS, the engine's own reprojection, auto exposure) now sees left, right, left, right. A held second pass has the same problem. For DLSS see question 3.
4. Renderer +0x680 is a render frame counter (plus 1 per draw) and the engine view setup (exe+198e740) increments a global counter at exe+414c2b8 per draw. If a pattern depends on them (dither, noise), the eyes get different patterns.
5. The update side can run one frame ahead while the window thread draws. With two draws per packet the commit simply waits longer (`COMMIT_NEXT`), so the rate is set by the render side. Check game speed on the game's clock again.
6. How the record must be changed for the second eye: the feasibility run moved the eye through the source camera before `FRAMECAM_CTOR`. Here the record already exists, so write eye and target (+0x10, +0x20), run `CAM_UPDATE(record, 1, 0)` on it (or write +0x40, +0x80, +0x100 directly), and leave the frustum at +0x25d0 alone. The view commit (exe+19fc910) has already used the record to build draw lists, so changes after it reach drawing only, which is what is wanted.

Other ways, not recommended: making renderer slot 3 return 0 and calling the engine render (exe+18be7b0) a second time works only if no new packet arrived in between, otherwise the second eye is a newer tick. Running `FRAME_KICK` or the view commit twice is not needed and would rebuild the draw lists. The slot-list nodes (exe+198d340, exe+198d940) are engine node types the game's graph does not use; the graph is data (render graph at engine +0x110), not code, so adding them would mean editing the loaded graph.

### Question 2: the second clock (cloth, wind, grass)

**Answer: the engine has its own step, and the probe's freeze did not reach it.** Chain, all proven statically:

1. `FRAME_SETUP` (exe+e6170, from `FRAME_SYNC`) reads app +0x490 (or 0 when the app pause bit is set) and stores it in a frame parameter block inside the 3D view: **3D view +0x51ec** (block at view +0x51b0, step at block +0x3c; the block is valid when bit 2 of view +0x4ed4 is set). The rate goes to view +0x5208.
2. The engine frame sync (exe+1956a70), called right after it on the same thread, takes that value as the engine step (`ENGINE_DT.params`), stores it at timer +0x18, and zeroes it if bit 3 of the view settings object (3D view +0x3fc0) +0x18 is set.
3. `VIEW_CLOCK.store`: 3D view +0x4f00 = old time, **+0x4efc = time + step** (wraps), **+0x4f04 = step**, +0x4f08 = 1.0. The engine's own names for these look like "NextBeginRegisterLightShaderTime" and "OneCycleDeltaTime" (strings in the 3D view type info function exe+c0610; which name belongs to which field is assumed).
4. `VIEW_BEGIN` copies time and step into the packet (`VIEWDATA_CLOCK`, view data +0x29c and +0x2a0) and passes the step to the camera object's updates. The renderer reads the packet's time at the end of each draw (renderer +0x684). This is the time the shaders and the render-side simulations see.

Why the freeze missed it: the probe zeroed app +0x490 after `PreUpdateTaskWorker`. But that worker is started as a job by the previous frame's `FRAME_KICK` (`PREUPDATE_KICK`) and rewrites app +0x490 = 1 / rate every frame, while `FRAME_SETUP` reads app +0x490 on another worker at the start of the frame. Which one comes first is a race, so the engine step can stay 1 / rate (assumed from the order of the code, not measured: log 3D view +0x4f04 to confirm).

**To hold the engine clock on a frame:** hook `FRAME_SYNC.call` (the call to exe+e6170, `r9` = 3D view), and after it returns write 0.0 to 3D view +0x51ec. The engine sync that follows on the same thread reads it. For a zero-difference control this gives a world that truly stands still.

Not traced: the exact function that steps the banner cloth (`ktgl::CCloth2Object` and friends) and which value it takes. It is expected to be on the engine step because it kept moving with the game step at 0. If the banner still moves with 3D view +0x4f04 reading 0, the next candidates are the readers of the engine timer +0x18 (exe+19b63f0, called from the sync with the step) and the rate passed to exe+1961cd0. Send that back with the log.

With the render-twice route (question 1) this clock needs no handling for stereo: one tick, one packet, one time value for both eyes.

### Question 3: the previous-frame camera

**The lead in the first map was wrong.** The second `call [..+0x420]` in `VIEW_BEGIN` (exe+19f9816, into `[rbp+0x26f0]`) is not the previous frame's camera. It fills a camera-shaped record from a second object (the post effect side), and exe+1a03370 copies only that record's fields from +0x170 up into the frame's source camera: post effect parameters (the block `OPT_EFFECTS.frame` zeroes fields in, for example +0x1118 and +0x156c). It reads no view or projection matrix from it. `FRAMECAM_CTOR` also stores no previous matrix in the frame camera record. So **the record carries no previous view-projection**, and there is nothing to move there.

Where the previous camera is kept, proven for DLSS: the Streamline wrapper keeps it itself. Renderer slot 66 (exe+dc0e0, calls exe+140d2f0):
- copies the frame camera in slot `[exe+4146330]` (`SL_CAMERA.slot`) from the packet,
- **shifts the current view matrix exe+41394b0 to the previous view exe+41394f0, then stores the record's view (+0x80) as current** (`SL_CAMERA.view`),
- **shifts the current projection exe+4139530 to the previous projection exe+4139570, then builds a new current projection itself** from the record's FOV (+0x148), aspect (+0x14c) and near (+0x140) (`SL_CAMERA.proj`). It does not read the record's projection matrix (+0xc0),
- builds the constants for `slSetConstants` from these (the block is kept at wrapper +0xb8, 0x1c8 bytes, and sent in `SL_SET_CONSTANTS`).

For DLSS in both eyes this means:
- "Previous" is simply the last draw. With two draws per tick the right eye's previous would be the left eye. Keep a copy of exe+41394b0 and exe+4139530 per eye after each draw, and write that eye's copy back before its next draw (before slot 66 shifts them).
- An off-centre (asymmetric) eye projection never reaches DLSS this way, because the wrapper rebuilds a symmetric one. Either keep the eyes symmetric and parallel (shift only), or rewrite the constants at `slSetConstants` (function pointer at wrapper +0x550).
- Each eye needs its own DLSS history. Not mapped.

**Not found:** where the game's own velocity pass (the motion vectors it draws, used by motion blur and as DLSS input) gets its previous view-projection. It is not in the frame camera record, so it is kept on the render side like the wrapper's copy, which again would mean "previous = last draw" (assumed). With motion blur off (Phase 1) only temporal upscalers read it. Find it at run time when DLSS per eye is built: after a draw, search the renderer object (`[engine+0xe0]`) and the shader constant blocks for the 16 floats of that draw's world-to-clip (+0x100).

### New signatures

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `RENDER_EXEC.call` | **The hook for a same-frame second view.** Call of the render executor from the engine render. Arguments above | match exe+18be933; call at match+0x11 goes to exe+18d55b0 | `45 8B CD 4C 89 7C 24 20 4D 8B C4 48 8B D3 48 8B CF E8` | Proven statically: one caller. That a second call draws cleanly is **assumed** |
| `RENDER_EXEC.body` | Second signature inside the executor | match exe+18d5667; function start exe+18d55b0 (match minus 0xb7) | `41 0F B7 86 ?? ?? ?? ?? 48 89 AC 24 ?? ?? ?? ?? 4C 89 BC 24` | Proven: same function |
| `RENDER_NODE_RUN.call` | Inside the executor: runs one render node entry (exe+18d5ae0, `rcx` = entry, then the same three arguments as Execute). A hook here can skip or repeat single nodes | match exe+18d57b0; call at match+0xc goes to exe+18d5ae0 | `4D 8B CD 45 8B C4 49 8B D6 48 8B CB E8` | Proven statically |
| `ENGINE_RENDER.call` | Engine main loop calls the engine render (exe+18be7b0, `rcx` = engine) | match exe+18bf02d; call at match+0x3 goes to exe+18be7b0 | `49 8B CE E8 ?? ?? ?? ?? 84 C0 49 8B CF 49 8B 07` | Proven statically. Thread taken from the probe's run (view setting node and Present on the window thread) |
| `RENDER_SKIP.site` | In the engine render: with no new packet, `call [renderer vtable+0x18]` (slot 3) and return without drawing when it says 1 | match exe+18be8ce | `48 8B 17 48 8B CF FF 52 18 84 C0 74 1D 32 C0` | Proven statically |
| `VIEW_DETACH.body` | 3D view vtable slot 1 (vtable exe+293d898, no RTTI): returns the frame's view data and clears 3D view +0x3ca0 | match exe+19ff4b7; function start exe+19ff490 (match minus 0x27) | `45 88 8E ?? ?? ?? ?? 48 8B A9 ?? ?? ?? ?? 48 85 ED 0F 84 ?? ?? ?? ?? 48 8B 6D 20` | Proven statically |
| `COMMIT_NEXT.body` | Commit to next render: the packet queue hand-over | match exe+18c0901; function start exe+18c0770 (match minus 0x191) | `48 8D 9F ?? ?? ?? ?? BA ?? ?? ?? ?? 48 8B CB 4D 8B E6 E8 ?? ?? ?? ?? 44 0F B6 97` | Queue fields proven statically. The wait conditions were read only in outline |
| `PREUPDATE_KICK.call` | `FRAME_KICK` starts the next frame's `PreUpdateTaskWorker` job (exe+e8ce0) | match exe+b414d; call at match+0xe goes to exe+e8ce0 | `33 C0 49 8B D6 86 85 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 49 8B 46 08` | Proven: the job is queued here. That it races `FRAME_SETUP` is **assumed** |
| `ENGINE_DT.params` | Engine frame sync: `movss xmm1, [params+0x3c]`, the engine step taken from the frame parameter block | match exe+1956fe1 | `F3 0F 10 48 3C 8B 9C 24 ?? ?? ?? ?? F3 41 0F 11 4C 24 18` | Proven statically |
| `VIEW_CLOCK.store` | Engine frame sync: writes 3D view +0x4f00, +0x4efc, +0x4f04, +0x4f08 | match exe+1957069 | `8B 81 ?? ?? ?? ?? 4C 8B C5 89 81 ?? ?? ?? ?? 33 D2 F3 0F 11 81` | Proven statically |
| `VIEWDATA_CLOCK.body` | Start of `VIEW_BEGIN` (exe+19f8aa0): picks a free view data block and writes its time (+0x29c) and step (+0x2a0) | match exe+19f8c7a; function start exe+19f8aa0 (match minus 0x1da) | `F3 0F 10 84 24 ?? ?? ?? ?? 33 C0 F3 0F 10 8C 24` | Proven statically |
| `SL_CAMERA.slot` | DLSS wrapper camera step (exe+140d2f0): the camera slot it reads | match exe+140d495; disp32 at match+0x2 resolves to exe+4146330 | `8B 05 ?? ?? ?? ?? 83 F8 20 73 16 49 8B 94 C0 ?? ?? ?? ?? 48 85 D2` | Proven statically |
| `SL_CAMERA.view` | Same function: current view matrix global. The previous view is this address +0x40 | match exe+140d4b6; disp32 at match+0x3 resolves to exe+41394b0 | `0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 85` | Proven statically |
| `SL_CAMERA.proj` | Same function: current projection global. The previous projection is this address +0x40 | match exe+140d53e; disp32 at match+0x3 resolves to exe+4139530 | `0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? F3 0F 10 85` | Proven statically. Which sl::Constants field each product lands in was **not read** |

New RTTI rows in sigcheck: `CDX12KatanaRenderer` slot 3 (exe+14273a0, skip repeated frames), slot 28 (exe+dbb30, begin), slot 66 (exe+dc0e0, DLSS camera step).

## Third pass (2026-11-20): render size and the UI

Static reading only, same analysis copy, game not launched. "Proven" means read in the code. Nothing in this section has run.

### Question 1: render size and back buffer size, independent of the window

**Every size in the game is a resolution table entry looked up by an id byte.** The option index (exe+4141f4c, `resolution` in the json) is only turned into ids in one small function. After that nobody reads the option for sizes. So the mod should leave the option and the menu alone and set the ids.

Resolution table: exe+2f6f7a0, 15 entries of 0x1c bytes. Entry: +4 id byte, +8 width, +0xc height, +0x10 "valid" byte (1). Every lookup walks the table for the id, falls back to the entry with id 8 (1920x1080), then to the last entry.

| What | Address | Used for |
|---|---|---|
| Option index to id table | exe+21d97d0 (bytes: index 0 to 8 give id 0, 3, 4, 7, 6, 8, 9, 10, 11) | `RES_OPTION_TO_ID` |
| Id: render base size | exe+4141ecc (`RES_ID_RENDER`) | app reset: goes through the upscaler setting to renderer +0x5b0 (width) and +0x5b4 (height), the internal 3D size |
| Id: output size | exe+4141ecd (`RES_ID_OUTPUT`) | **back buffer size** (all three reset callers), the renderer's output target size, UI and about 30 other readers |
| Id: window size | exe+4141ece (`RES_ID_WINDOW`) | window placement only (exe+1402db0) |
| Current size pair | exe+4141ec4 (width), exe+4141ec8 (height) | copy of the output entry's size, read by a few game functions |
| Availability bytes by id | exe+30b46b8 (`RES_AVAIL`) | load check and menu only |

How the pieces run:
- **Id setter** exe+7e7e30 `(cl = flag)`: option index to id, writes that id to all three id bytes and exe+4141ec0, the size pair to exe+4141ec4, and with flag 0 sets app +0x93a (ask for a display apply). Called from the option load and from the menu's resolution page (exe+1221b40).
- **Option load** exe+7e5830 (from the window init exe+1401f30, at start): defaults (exe+7e6c70, which already runs the availability refresh), reads the json, then checks the loaded index: its entry must have valid = 1 and availability[id] != 0, else it replaces the index with the best fit (exe+7e7140). Then the id setter. **This is why the lab test fell back to 1920x1080: the check runs once at start, before the table was changed, and the availability is rebuilt from the desktop size.**
- **Availability refresh** exe+7e71e0 (through exe+7e7650): from the desktop and monitor size. Called by the defaults, the option load, the menu page (exe+121fd50) and `WM_SIZE`.
- **`WM_SIZE`, display mode WINDOW only** (`WNDPROC.size`): refreshes availability, takes the best fitting option index, and if that index is larger than the option's index (the chosen option is bigger than what fits) it sets display mode FULLSCREEN (exe+4141ed0 = 1, app +0x92b = 1). It compares the **option index**, not the ids. With the option left at a size that fits, this never fires.
- **Display apply** exe+1404ef0 (`DISPLAY_APPLY`, every frame): runs when one of app +0x928, +0x92a, +0x92b, +0x939, +0x93a, +0x93b is set. Places the window from the window id, and queues a device reset on the renderer (renderer +0x4880 mode code or +0x489c = 1, rectangles at +0x4884, +0x488c, +0x4894). With app +0x93a set it also copies the output id into the window id afterwards.
- **Pending reset**: the renderer's begin (slot 28, exe+dbb30) sees the queued request and calls exe+e8f20, which calls the **app reset** exe+f33a0 (`APP_RESET.call`) with a small block {width, height, ...} taken from the output id's entry. The other two callers (app slots 21 and 24, exe+14035d0 and exe+1402aa0) do the same.
- **App reset** exe+f33a0 `(rcx = app, rdx = block)`: device reset exe+161d5b0 with width and height from the block (this is the back buffer: `SWAPCHAIN_CREATE` at first, later `ResizeTarget` and `ResizeBuffers`, `SWAP_RESIZE.site`), then render size from the render id's entry through the upscaler setting object (app +0x738, vtable slot 3) into renderer +0x5b0, +0x5b4 (`RENDER_SIZE.store`), then the renderer's targets are rebuilt (exe+19edcb0) with the output id's entry as output size.

**Recipe (one place, any aspect, larger than the desktop, window left alone):**
1. Pick one table entry the menu does not offer (an id that is not in the index table, for example 1, 2, 5, 12, 13 or 14, if the table as filled at run time has such an entry: the entries are filled by code at start and their ids were not read statically, so dump the table first), or reuse id 3. Write the eye width and height to its +8 and +0xc.
2. Write that id to exe+4141ecc (render) and exe+4141ecd (output). Write the size to exe+4141ec4 and +4141ec8. Leave exe+4141ece (window) and the option index alone.
3. Ask for a re-apply: set **app +0x928 = 1**. The game's own path then queues the reset and the next render begin runs the app reset with the new output size. Do not set app +0x93a (it would make the window follow).
4. Re-assert the two ids whenever the id setter runs (hook exe+7e7e30, it has two callers, or simply check the bytes every frame): the menu's resolution page and nothing else calls it after start.

Things to watch (not proven, need the game):
- `SWAP_RESIZE.site`: when the window block's flag bit 0 is set and the size changed, the device reset calls `IDXGISwapChain::ResizeTarget` before `ResizeBuffers`. In a window that asks Windows to resize the window to the eye size (Windows will clamp it to about the desktop). If the window jumps, make `ResizeTarget` (swap chain vtable slot 14) return 0 without doing anything while VR is on. `ResizeBuffers` with a size other than the window is fine for DXGI (it stretches on present).
- A `WM_SIZE` from such a jump is harmless as long as the option index still fits the desktop.
- Borderless (RigB's setting) never enters the `WM_SIZE` check.
- Two different ids (render smaller than output) only make sense with an upscaler. Use the same id for both in Phase 1.

**How the render scale feeds in:** the upscaler setting object (built by exe+806550 from `resolution_scaling_type`, classes `graphics::resolution_scaling::BilinearSetting`, `Fsr1Setting`, `Fsr2Setting`, `XessSetting`, `DLSSSetting`) has two size functions. Slot 3 `(setting, out, width, height, id)` gives the internal render size written to renderer +0x5b0, +0x5b4: Bilinear and FSR1 return the size unchanged (exe+806200), FSR2, XeSS and DLSS return it scaled by their mode (exe+806480, exe+8067a0, exe+806960, not read in detail). Slot 4 gives a scale factor: for Bilinear it is `x * table[rendering_resolution]` (exe+806210, float table exe+21d96c8, option exe+4141f54). So with Bilinear the `rendering_resolution` percentage is not in renderer +0x5b0: it is applied as a scale on top (the frame camera's render scale +0x1d40, +0x1d44 is the likely carrier, assumed). For a known size in Phase 1: Bilinear, `rendering_resolution` 100 %.

Not traced: what greys the "Screen Resolution" row (the menu page class is `ui::menu::SettingPageGraphicResolution`, vtable exe+28e15d0). It does not matter for the recipe.

### Question 2: the UI out of the eyes

**The game's UI is the engine's screen layout system, drawn by one render node: `CStaticScreenLayoutRenderNode::Execute` (exe+1c81930, `UI_LAYOUT_RN`).** The `Layout...` classes in `ui::menu` are screen layout objects (script names `kids::placeable::screenlayout::*`). The 2D sprite nodes are thin: `CBegin2DRenderNode` (exe+1c39bd0) and `CEnd2DRenderNode` (exe+1c39c20) only switch the device into and out of 2D state (exe+162fac0, exe+162fbf0). That the whole HUD goes through the layout node is **assumed** from this: confirm by skipping it.

What the layout node does `(rcx = node, rdx = engine, r8d = frame id, r9 = view data)`:
- Returns at once when renderer +0x5b8 is negative or the camera slot (node +0x16b plus renderer +0x5c4) has no record.
- **Mode bits = node +0x168, low 4 bits.** With mode 0 it first runs an off-screen pass ("OffScreenRendering": layouts drawn into their own textures, list at frame camera +0x2978, exe+1c81e20 and exe+1c82cb0).
- Then, if the node has a layout list (node +0x110), it draws it with exe+1bf8d40 `(view data, engine, slot, list, flag)` (`UI_LAYOUT_DRAW.call`, and a second call site at exe+1c81dbc for mode 0).
- **Target:** it draws into whatever is the device's current render target. That is the top of the device's target stack: device +0x2028 = array of 0x268 byte entries, device +0x2034 = current index, entry +0x10 = colour target 0 (an engine texture object: +0x48 width, +0x4c height, +0x58 format), entry +8 = depth.
- One exception: when the mode is not 0, renderer +0xd68 bit 6 is set and the node has a target provider (node +0x128), it takes a target from the provider, pushes it on the stack, clears it to 0xff000000, draws the layout there and pops it. That looks like the HDR path (the UI on its own plane, merged later by `CHdrOutputRenderNode`, exe+1997260). Not used on RigB (no HDR). A lead only.
- The node runs in every `RENDER_EXEC` call, so **the UI is drawn in both eye draws today.** Nothing ties it to the packet: skipping it in one or both calls is safe from the engine's side (assumed, it only draws).

**Important for the design: the engine does not record D3D12 commands directly in the nodes.** Nodes write into the device's own command stream (write pointer at device +0x25d0, for example the clear exe+1630b90). So raw D3D12 calls made by the mod inside a node hook are not guaranteed to land between the engine's draws. Use the engine's own calls for anything that must be in order, or work at `PRESENT` as the mod does now. When the stream is turned into D3D12 commands was not traced.

**Recommended way: a third, UI-only draw of the same packet.** (The node choice in step 2 below crashed in the game: use the keep list from the fourth pass instead.)
1. Eye draws (the two `RENDER_EXEC` calls): in the `UI_LAYOUT_RN` hook return 0 without calling the original. The back buffer copies at `PRESENT` are then clean 3D pictures.
2. Third `RENDER_EXEC` call for the same packet, with a `RENDER_NODE_RUN.call` hook that skips every node except the ones the UI needs. Start by keeping only the layout node(s) and the nodes that open and close the frame's targets, and add nodes back until the picture is right. This costs one begin, end and present plus the UI draw, not a 3D draw.
3. In that third call, right before the layout node's original runs, clear the current target to transparent with the engine's own clear: `RT_CLEAR` exe+1630b90 `(rcx = device, dl = 1, r8d = 0xf, r9d = colour, [rsp+0x20] = float 1.0)`, colour 0 instead of the 0xff000000 the engine uses. It goes into the same command stream, so it is in order. The device is `[renderer+0x18]`.
4. Copy the back buffer at that third `PRESENT` as the UI panel.

Not proven, test in this order: (a) skipping the layout node removes the whole HUD and the menus; (b) the alpha that reaches the back buffer after UI blending is usable (if not, draw the UI over two different clear colours on alternate frames, or key on colour); (c) which nodes the UI-only draw needs: log the list once (`RENDER_NODE_RUN.call`: `rcx` = entry, node object at entry +0x30, its vtable tells the class, table below).

Other 2D that is not the layout node:
- `AFTER_NODE.call`: after every node the renderer's slot 32 (exe+dbf60) calls an app function (exe+e8960). After the node named "PE" (post effect) it draws photo mode, "TargetLine" (exe+c8f410) and video frames with its own D3D event labels. If a lock-on line or similar shows up in the wrong picture, this is where it comes from.
- The end of render (`RENDER_END`, exe+e8370 before the engine's end) handles a "ktglkids_scl_capture_plane_1920x1080_rgba8" texture and "video_texture": movie playback into a layout plane. Not read further.

Render node classes, for reading the node list at run time (vtable, Execute = slot 1; these classes have no RTTI on the node itself, the addresses come from their type info creators):

| Class | Node vtable | Execute |
|---|---|---|
| `CStaticScreenLayoutRenderNode` | exe+29655b0 | exe+1c81930 |
| `CBegin2DRenderNode` | exe+2964ad8 | exe+1c39bd0 |
| `CEnd2DRenderNode` | exe+2964aa0 | exe+1c39c20 |
| `CHdrOutputRenderNode` | exe+2935250 | exe+1997260 |
| `CFadeRenderNode` | exe+29654f0 | exe+1c7b020 |
| `CBeginSceneRenderNode` | exe+2955c40 | exe+1ac7c60 |
| `CEndSceneRenderNode` | exe+2955c78 | exe+1ac8650 |
| `CClearSceneRenderNode` | exe+2955cb0 | exe+1ac87a0 |
| `CCopyColorRenderTargetRenderNode` | exe+2955c08 | exe+1ac8f10 |
| `CCombineHDRPassRenderNode` | exe+2935410 | exe+1991390 |
| `CScriptRenderNode` | exe+29353d8 | exe+1994040 |
| `CBeginCheckSkipRenderBlockRenderNode` | exe+2935618 | exe+198cc10 |
| `CEndCheckSkipRenderBlockRenderNode` | exe+2935688 | exe+198d2c0 |
| `CRenderGraphRenderNode` | exe+2935650 | exe+198d340 |
| `CCompoundRenderNode` | exe+29356f8 | exe+198d940 |
| `CKatanaViewSettingRenderNode` | exe+2159290 | exe+b48e0 |

Not found: the Execute of `CDraw2DSpriteRenderNode`, `CPostEffectApplyRenderNode`, `CViewRenderNode` and `COldEffectRenderNode` (their creators build the node in a way the scan did not follow), and where the D3D12 resource sits inside an engine texture object.

The engine also has a ready call to copy the current colour target into an engine texture (`RT_COPY.call`, exe+162fd10 `(device, 0, 0, texture, 0)`, used by `CCopyColorRenderTargetRenderNode`). It needs an engine texture object as the destination, which the mod does not have, so it is listed as a lead only.

### New signatures (third pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `APP_RESET.call` | Pending reset (exe+e8f20) calls the app device reset exe+f33a0 `(app, size block)` | match exe+e8fd5; call at match+0xc goes to exe+f33a0 | `48 8D 54 24 20 88 44 24 28 48 8B CB E8` | Proven statically. Three callers in all |
| `RES_TABLE.glob` | Resolution table, as read in the app reset | match exe+f3606; disp32 at match+0x3 resolves to exe+2f6f7a0 | `48 8D 1D ?? ?? ?? ?? 48 8B C3 4C 8D 3D ?? ?? ?? ?? 0F B6 0D` | Proven statically |
| `RES_ID_RENDER.glob` | Id byte for the render base size | match exe+f3617; disp32 at match+0x3 resolves to exe+4141ecc | `0F B6 0D ?? ?? ?? ?? 66 90 4C 8D 35 ?? ?? ?? ?? 38 48 04 74 1E` | Proven statically |
| `RES_ID_OUTPUT.glob` | Id byte for the output and back buffer size | match exe+f36b5; disp32 at match+0x3 resolves to exe+4141ecd | `0F B6 0D ?? ?? ?? ?? 0F 1F 40 00 38 48 04 74 21` | Proven statically. That a size larger than the desktop is accepted by DXGI here is **assumed** |
| `RES_ID_WINDOW.glob` | Id byte for the window size | match exe+1402aee; disp32 at match+0x3 resolves to exe+4141ece | `0F B6 0D ?? ?? ?? ?? 48 8D 1D ?? ?? ?? ?? 48 8B C3 48 8D 2D` | Proven statically |
| `RES_OPTION_TO_ID.glob` | Inside the id setter exe+7e7e30 (function start = match minus 0xb): option index to id table | match exe+7e7e3b; disp32 at match+0x3 resolves to exe+21d97d0 | `48 8D 0D ?? ?? ?? ?? 44 0F B6 04 08 48 8D 05 ?? ?? ?? ?? 48 8B D0` | Proven statically |
| `RES_AVAIL.glob` | Inside the availability refresh exe+7e71e0: availability bytes by id | match exe+7e73a7; disp32 at match+0x2 resolves to exe+30b46b8 | `80 3D ?? ?? ?? ?? 01 48 8D 3D ?? ?? ?? ?? 75 69 66 0F 6F 05 01 5E 1A 02` | Proven statically. The pattern ends inside a displacement, so it may need redoing after a patch |
| `RENDER_SIZE.store` | App reset: `mov [renderer+0x5b0], width; mov [renderer+0x5b4], height` | match exe+f367c | `45 89 85 ?? ?? ?? ?? 41 89 95 ?? ?? ?? ?? 33 D2 41 B8 ?? ?? ?? ?? 48 8D 4D 50` | Proven statically |
| `SWAP_RESIZE.site` | Device reset: `IDXGISwapChain::ResizeTarget` (`call [rax+0x70]` at match+0x14), then `ResizeBuffers` (`call [r10+0x68]` at exe+161da96) | match exe+161da47 | `89 75 B0 48 8D 55 B0 44 89 75 B4 48 8B CB` | Proven statically. When the flag that guards `ResizeTarget` is set was not traced |
| `UI_LAYOUT_RN.body` | **The UI hook.** `CStaticScreenLayoutRenderNode::Execute` | match exe+1c8197b; function start exe+1c81930 (match minus 0x4b) | `44 0F B6 A1 ?? ?? ?? ?? 41 8B 86 ?? ?? ?? ?? 41 83 E4 7F 0F BA F0 1F` | Function proven statically. That it carries the whole HUD is **assumed** |
| `UI_LAYOUT_DRAW.call` | Inside it: the layout draw exe+1bf8d40 | match exe+1c81d1a; call at match+0xb goes to exe+1bf8d40 | `48 8B D5 48 89 5C 24 58 48 8B CE E8` | Proven statically |
| `UI_BEGIN2D.body` | `CBegin2DRenderNode::Execute` | match exe+1c39be4; function start exe+1c39bd0 (match minus 0x14) | `48 B8 13 00 00 00 00 00 00 10 48 89 5C 24 20` | Proven statically |
| `RT_CLEAR.body` | Engine call: clear the current render target | match exe+1630bb9; function start exe+1630b90 (match minus 0x29) | `F3 0F 10 84 24 ?? ?? ?? ?? 48 8D 81 ?? ?? ?? ?? F3 0F 11 44 24 38` | Call shape proven from the layout node's own use. Colour byte order **not verified** |
| `RT_COPY.call` | Engine call: copy the current colour target into an engine texture (exe+162fd10) | match exe+1ac90ef; call at match+0x15 goes to exe+162fd10 | `49 8B 4F 18 4C 8B C8 45 33 C0 48 C7 44 24 20 ?? ?? ?? ?? 33 D2 E8` | Call shape only |
| `AFTER_NODE.call` | Renderer slot 32 calls the app's draw-after-node function (exe+e8960) | match exe+dbf70; call at match+0x7 goes to exe+e8960 | `48 8B 89 ?? ?? ?? ?? E8 ?? ?? ?? ?? 80 BB ?? ?? ?? ?? 00 74 6C 44 8B 8B` | Proven statically |

## Fourth pass (2026-11-20): node blocks, the target stack, a safe UI-only draw

Static reading only, same analysis copy, game not launched. "Proven" means read in the code. The recipes here have not run.

### How the node list is built up (what must stay paired)

The render graph is data, so the order of the game's nodes can't be read statically. What can be read is how the node classes work, and that explains both crashes.

**1. The skip flag and its stack (check-skip blocks).** "Skip this block" is one bit: **renderer +0x5b8, bit 31**. Drawing nodes start with `cmp dword [renderer+0x5b8], 0; jl return`.
- `CBeginCheckSkipRenderBlockRenderNode::Execute` (exe+198cc10): pushes the current bit onto a small stack (`renderer +0x670[renderer +0x65c]`, then +0x65c plus 1), then tests its condition (type in node +0x18, low 7 bits, 30 cases on the frame camera and renderer flags) and may set the bit.
- `CEndCheckSkipRenderBlockRenderNode::Execute` (exe+198d2c0): +0x65c minus 1, reads the saved bit back and restores it. It does not check for an empty stack.
- **Crash (b), exe+198d2d0:** an End ran without its Begin, +0x65c went to -1 and the read used index 0xffffffff. Begin and End must always run in pairs. They draw nothing and cost nothing: never skip either of them.
- The renderer's begin and end both zero +0x5b8 (exe+19ed3b2, exe+19ed703), so the bit never leaks between draws.

**2. The target stack.** Device +0x2028 = array of 0x268 byte entries, device +0x2034 = current index (-1 = nothing bound). Entry: +0 colour count, +4 dirty flag, +8 depth texture, +0x10 colour textures, +0x50 the texture the size is taken from, +0x58 scissor, +0x60 viewport.
- Push: exe+164a9f0 `(stack, colour list, count, out block)` prepares, exe+164aa60 (`RT_PUSH`) `(stack, colour list, depth texture, count, [rsp+0x20] = byte reset viewport)` pushes and returns the entry (0 when full or invalid).
- Pop, written inline wherever it happens: index minus 1, set the dirty flag of the entry now on top, then two ints into the device's command stream: 3, then a flags value.
- **`CBeginSceneRenderNode::Execute` (exe+1ac7c60) pushes** the targets its node names (node +0x38: low byte = colour count, bit 30 = take colour from a provider, bit 31 = clear) and clears them. **`CEndSceneRenderNode::Execute` (exe+1ac8650) pops.** Both honour the skip bit.
- **`CHdrOutputRenderNode::Execute` (exe+1997260), type 3 (node +0x90 low byte): takes the scene colour texture from the renderer (vtable +0x1d0), pops the scene target (`HDR_OUTPUT.pop`), and draws the scene into the target that is now on top.** So at the output node the stack is: final target below, scene target on top. After it the final target is on top, and the nodes behind it (the clear and the final layout node in the run log) draw onto that. Type 1 is another path (draws to the current top without popping), type 2 calls renderer vtable +0x208.
- `CKatanaViewSettingRenderNode` (through exe+198e740) pushes one target (exe+164a930), draws into it and pops it again inside the same call. Net effect on the stack: none.
- **Crash (a):** with only whitelisted nodes run, no `CBeginSceneRenderNode` had pushed anything, so the stack index was -1 at the layout node. The access violation at exe+162fd62 is the engine's copy-colour-target call (exe+162fd10) reading the top entry's colour texture when there is none. It is called by `CCopyColorRenderTargetRenderNode` and also by the app's own draw-after-node function (exe+e8960, through exe+7ee760 and exe+7ea480). **The executor calls that app function after every top-level node whether or not the mod skipped the node** (`AFTER_NODE.call`), so in a UI-only draw it fires after the node named "PE" with nothing bound.

**3. Containers.** `CRenderGraphRenderNode` (exe+198d340) and `CCompoundRenderNode` (exe+198d940) run child lists (exe+18d53c0, exe+18d4e80, exe+18d4c80). The top-level list in the executor is flat: one `RENDER_NODE_RUN` per entry. Whatever the mod's hook sees as "nested" runs comes through those child runners. Containers must always run, or whole blocks (with their Begin and End nodes) vanish unevenly.

### A UI-only draw that keeps the structure: build the keep list from a trace

Do not pick nodes by class or by position. Record one normal eye draw and derive the keep list from what each node did to the two stacks:

1. In a normal draw, for every node run (the same hook that counts 308 runs), record: its index in the run order, the node object and vtable, device +0x2034 before and after, renderer +0x65c before and after.
2. Find the **final layout node**: the `CStaticScreenLayoutRenderNode` run that comes after the `CHdrOutputRenderNode` run.
3. Replay the trace as a stack machine. A run that raised +0x2034 is a pusher; a run that lowered it pops the most recent open pusher. At the final layout node, the pushers still open are the ones that bind its target. In the run log that should be exactly one: the node that pushed the final target (stack index 0), with the scene target's pusher already closed by the output node's pop.
4. Keep list for the UI-only draw:
   - every container (`CRenderGraphRenderNode`, `CCompoundRenderNode`);
   - every check-skip Begin and End;
   - the pushers still open at the final layout node, and the runs after it that pop them;
   - the final layout node (and the `CClearSceneRenderNode` right before it, optional: it most likely clears depth);
   - **not** the scene target's pusher and **not** the output node: they are a closed pair (push by a begin-scene node, pop by the output node). Skipping both keeps the stack balanced and saves the scene copy, so the final target holds only the clear and the UI;
   - nothing else.
5. In the UI-only draw also **skip the app's draw-after-node function**: hook `AFTER_NODE.call` and do not call exe+e8960 during that draw.
6. Right before the final layout node's original runs, check device +0x2034 >= 0 and that the top entry's colour count is not 0, then clear with `RT_CLEAR` to 0. If the check fails, skip the layout node for that draw and log it: no crash.
7. Rebuild the keep list whenever the trace changes shape (number of runs or the vtable sequence differs: loading screens, cut scenes, the title screen and photo mode will have other lists). Until a list for the current shape exists, do not do the UI-only draw.

Why this should hold: the two stacks are the only cross-node structure found in these classes; every node the keep list drops left both stacks as it found them, or belongs to a pair dropped together. Not proven: that no kept node reads state a dropped node sets (for example renderer +0x5b8 low bits set during view setup, which the check-skip conditions test). If a check-skip Begin then decides differently in the UI-only draw, a kept begin-scene node could be skipped by the bit. The guard in step 6 catches that case. If it happens, also keep `CKatanaViewSettingRenderNode`.

The UI display lists are built once per render begin, at the first layout draw of that draw (flag at layout context +0x4a0, set by the renderer's begin at exe+19ed3c9), so a UI-only draw builds and draws them itself. Nothing from the eye draws is needed.

**Which layout node to drop from the eyes:** only the final one (after the output node). The earlier layout node (after `CCopyColorRenderTargetRenderNode`) draws before the output step, into the scene: leave it in the eye draws. What it shows was not identified (candidates: in-world markers, or the off-screen layout pass of mode 0).

### The other two options asked about

- **Drawing the final layout node onto a target of the mod's choice:** the calls are known (`RT_PUSH` and the inline pop above), and the node itself has this path for HDR (third pass). What is missing is a target: no way was found to create an engine texture object from the mod, and the offset of the D3D12 resource inside one is still unknown, so the mod could not read the result anyway. The only pictures the mod can read today are back buffers at `PRESENT`. Not recommended until one of those two is found. One lead: the scene colour texture (renderer vtable +0x1d0) is free once the output node has consumed it.
- **Skipping the output node's scene copy so the back buffer holds only UI:** this is what the keep list above does, with the important detail that the output node also pops the scene target. Skipping it alone, while its begin-scene node still ran, leaves the scene target on top and the UI goes into the wrong texture.

### Why the HUD is missing at 3432x2984

Not settled statically. What the UI code does with sizes:
- The UI fit function (exe+13722b0, `UI_FIT`) takes the aspect from the **current size pair exe+4141ec4 / exe+4141ec8**, not from the table. Each layout keeps the aspect it was last fitted to at layout +0x110.
- Aspect equal to the layout's: nothing to do (exe+137c280 returns early).
- Aspect above 2.0 (ultrawide): pane offsets are applied, with fixed numbers for output id 3 (3440x1440: 2624 and 3444) and id 7 (2560x1080: 1920 and 2560), otherwise 3840.
- **Aspect at or below 2.0 and different from the layout's: the function does nothing.** The layouts are authored for 16:9 and there is no code path for a narrower picture.
- When a layout is refitted (exe+137c280), its root is scaled sideways by old aspect / new aspect and pane fields +0x140 and +0x14c are scaled by that and by a height ratio from the output id's entry.
- Other UI functions (exe+13745a0 and about ten more around exe+1370000) turn positions into pixels with the output id's entry width and height.

So at 1.15:1 the UI is being fitted by code that only knows 16:9 and wider. Two readings, both **assumed**: the UI is scaled to the picture's height and centred, which puts the HUD's corner elements outside a narrow picture; or the size pair was not updated together with the entry and the fit uses stale numbers. To tell them apart at run time: log exe+4141ec4, exe+4141ec8 and a layout's +0x110, and look at one eye picture with a full-screen menu open (if the menu's middle is there and its sides are cut, it is the first).

A fix that follows from this: the UI-only draw does not have to be the eye size. Nothing was found that would let one draw use another size than the rest without a device reset, so the practical route is to give the UI what it expects: if the first reading is right, the UI wants a 16:9 area. Options to try, in order: (1) set the size pair to a 16:9 size that fits inside the eye size (for example 3432x1930) while the table entry keeps the eye size, and see whether the HUD lands in a centred 16:9 band; (2) hook `UI_FIT` and exe+137c280 to feed 16:9. Neither is proven.

### New signatures (fourth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `CHECKSKIP_BEGIN.body` | `CBeginCheckSkipRenderBlockRenderNode::Execute`: pushes the skip bit, tests its condition | match exe+198cc2a; function start exe+198cc10 (match minus 0x1a) | `41 8B 90 ?? ?? ?? ?? 45 8B 98 ?? ?? ?? ?? 41 C1 EB 1F 45 89 9C 90` | Proven statically. The 30 conditions were not read one by one |
| `CHECKSKIP_END.body` | `CEndCheckSkipRenderBlockRenderNode::Execute`: restores the skip bit | match exe+198d2c7; function start exe+198d2c0 (match minus 0x7) | `41 8B 88 ?? ?? ?? ?? FF C9 41 8B 94 88 ?? ?? ?? ?? 41 89 88` | Proven statically |
| `BEGIN_SCENE.body` | `CBeginSceneRenderNode::Execute`: pushes and clears targets | match exe+1ac7c9a; function start exe+1ac7c60 (match minus 0x3a) | `83 BF ?? ?? ?? ?? 00 0F 8C ?? ?? ?? ?? 80 79 38 06 72 50 48 8B 4F 18` | Proven statically |
| `END_SCENE.body` | `CEndSceneRenderNode::Execute`: pops | match exe+1ac86b3; function start exe+1ac8650 (match minus 0x63) | `44 39 99 ?? ?? ?? ?? 0F 8C ?? ?? ?? ?? 4D 85 C9 0F 84 ?? ?? ?? ?? 44 8B 47 18` | Proven statically |
| `CLEAR_SCENE.body` | `CClearSceneRenderNode::Execute` | match exe+1ac87ee; function start exe+1ac87a0 (match minus 0x4e) | `41 8B 4E 28 F6 C1 01 74 07 B0 01 E9` | Function found. What it clears depends on node +0x18, not read in full |
| `HDR_OUTPUT.body` | `CHdrOutputRenderNode::Execute` | match exe+1997292; function start exe+1997260 (match minus 0x32) | `44 8B 93 ?? ?? ?? ?? 0F B6 81 ?? ?? ?? ?? 41 0F BA F2 1F 44 03 D0` | Proven statically |
| `HDR_OUTPUT.pop` | Inside its type 3 path (exe+1997f90): the pop of the scene target | match exe+19980da | `49 63 8E ?? ?? ?? ?? 8D 41 FF 41 89 86 ?? ?? ?? ?? 85 C9 7E 22` | Proven statically. That the game's node is type 3 is **assumed** from the run log (a clear and a layout draw follow it) |
| `RT_PUSH.body` | Push a target set on the device's target stack | match exe+164aa7a; function start exe+164aa60 (match minus 0x1a) | `8B 41 08 49 8B D8 4C 63 71 0C FF C8 49 63 E9` | Proven statically |
| `UI_FIT.body` | UI fit: aspect from the size pair, ultrawide cases | match exe+1372300; function start exe+13722b0 (match minus 0x50) | `66 44 0F 6E 05 BB FB DC 02 45 0F 5B C0 66 0F 6E 05 B3 FB DC 02` | Proven statically. The pattern holds two raw displacements, so it will need redoing after a patch |

## Fifth pass (2026-11-21): the UI on its own picture inside the eye draw

Static reading only, same analysis copy, game not launched. "Proven" means read in the code. Nothing in this section has run.

**Short answer: the mod does not need an engine texture.** The engine has a ready command that calls a function of the caller's choice on the command thread, in stream order, with the live D3D12 command list: **opcode 0x71**. DLSS (`SL_EVALUATE_DLSS`, exe+140ed60) and XeSS (exe+1cd5460) are run through it. The mod writes that command into the stream right before the final layout node, and in its function copies the current target into a texture of its own with plain D3D12 calls. `RT_COPY` into an engine texture also works and its rules are below, but it is the second choice.

### When and where the command stream becomes D3D12

The device has two halves that mirror each other:

| Half | Where | Thread | Target stack |
|---|---|---|---|
| Record side | device +0x2010 | window thread (the render nodes) | array device +0x2028, index device +0x2034 |
| Execute side ("ctx") | device +0x10 | the device's own command thread | array ctx +0x18, index ctx +0x24 (same 0x268 byte entries) |

- The record side writes 4-byte words at the write pointer device +0x25d0 (base +0x25c0, end +0x25c8, last handed over +0x25d8). `CMD_KICK` (exe+1630df0, `rcx` = device, `dl` = wait) queues the range from +0x25d8 to +0x25d0 for the command thread (queue at device +0x2560, entries of 0x20 bytes, a semaphore). When less than device +0x25bc bytes are left it waits for the thread and rewinds to the base. It has 101 call sites, so the stream is handed over many times a frame.
- The command thread is created in the device init (exe+1630840, thread function exe+16311c0, loop exe+16311f0). For every word it reads the opcode (low 16 bits) and calls **`handler(rcx = ctx, rdx = &cursor)` from the table at exe+2907750** (`CMD_TABLE.glob`, 126 entries, `CMD_DISPATCH.loop`). Handlers make the D3D12 calls on the command list at **ctx +0x550 (= device +0x560)**.
- End of frame: the renderer's end (exe+19ed6f0) calls exe+1628d30, which queues the rest of the stream and waits (exe+1631080, exe+1631480). The present function (exe+16287c0) then puts the back buffer in the present state, closes and executes the list on the window thread and calls `IDXGISwapChain::Present`. So by the time the mod's swap chain Present hook runs, every command of that draw has been executed on the queue. That the wait is complete is **assumed** from this shape (the window thread could not close the list otherwise).

Commands that matter here (first word = opcode, plus bits above 16 where noted):

| Opcode | Words after the first | Handler | What it does |
|---|---|---|---|
| 0x03 | 1 (flags) | exe+164c9c0 | pop the target stack on the execute side (exe+16350e0) |
| 0x04 | 2 (colour, depth float); the first word also holds the flags (bits 16 to 23) and stencil (bits 24 to 31) | exe+164c9e0 | clear the current target. This is what `RT_CLEAR` writes |
| 0x5d | 0 | exe+164e2b0 | draw the pending batched vertices now (`CMD_FLUSH_BATCH`, when ctx +0x1f78 is not 0) |
| 0x65 | 10: source rect (4), destination rect (4), destination texture pointer (2); the first word holds the colour index in bits 16 and up | exe+164eaa0 | `RT_COPY`: runs `RT_COPY_IMPL` (exe+163a480) |
| **0x71** | **4: function pointer (2 words, low first), argument (2 words, low first)** | exe+164f0c0 (`CMD_CALLBACK`) | **calls `fn(rcx = pointer to {ID3D12GraphicsCommandList* list, ctx}, rdx = argument)`** |
| 0x75 | 0 | exe+164f420 | end of a debug event (only when ctx +0x522 is set) |
| 0x76 | 1 | exe+164f430 | sync marker |
| 0x77, 0x78 | 2 | exe+164f480, exe+164f5c0 | close and execute the command list mid-frame, open the next one |

### Recipe: save the 3D picture and clear, inside the eye draw (recommended)

In the `RENDER_NODE_RUN.call` hook, right before the final layout node (run 304) runs, on the window thread:

1. `device = [renderer+0x18]` (also the global at exe+30b9800, `G_DEVICE.glob`). Check device +0x2034 >= 0 and that the top entry has a colour target, as before.
2. Write five words at `[device+0x25d0]` and add 20 to device +0x25d0: `0x5d`, then `0x71`, function low, function high, argument low, argument high. The 0x5d first makes sure anything batched before this point is drawn before the copy. The engine's own writers do exactly this inline (for example exe+1cd51db for XeSS, exe+140e689 for DLSS), with no space check.
3. Call `RT_CLEAR` with colour 0 as planned (it writes opcode 4 behind the callback, so it runs after the copy).
4. Let the layout node run.

The mod's function runs later, on the command thread, at that exact place in the stream:

- `list = [rcx]`, `ctx = [rcx+8]`.
- Current target: `entry = [ctx+0x18] + [ctx+0x24] * 0x268`, colour texture `tex = [entry+0x10]`. (Or pass the texture pointer the mod read on the record side as the argument. They are the same object.)
- **`[tex+0x10]` is the `ID3D12Resource`** (for the back buffer texture: the buffer being drawn this frame). **`[tex+0x18]` points to a dword holding the state the engine believes the resource is in** (D3D12_RESOURCE_STATES; a render target reads 4). Read it there, do not assume it.
- `ResourceBarrier` from that state to COPY_SOURCE (0x800), `CopyResource` into the mod's own texture (same size and format as the back buffer, kept in COPY_DEST), `ResourceBarrier` back to the state read. Leave the engine's state dword alone. Barriers and copies do not change anything the engine has bound, so nothing needs restoring afterwards (the engine's own copy path does the same three calls).
- Do not call anything that takes time or waits for the window thread: this is the engine's command thread.

At Present the back buffer then holds the UI over a cleared picture and the mod's texture holds the finished 3D picture of that eye. The mod's texture is only touched by the mod, so its states are the mod's own business.

Check at run time, in this order (not proven):
1. Zero-difference control: a callback that copies and nothing else (no clear). The picture must be unchanged and the saved texture must equal the back buffer of a draw with the layout node skipped.
2. Runs 305 to 307 (`CCopyColorRenderTargetRenderNode`, `CHdrOutputRenderNode`, check-skip end) come after the final layout node and see the cleared picture. If the output node at 306 does anything to the back buffer (a type 1 output draws onto the current target), the UI picture changes there. If that hurts, add a second callback after run 304 that copies the UI picture out and copies the saved 3D picture back into the target, so the rest of the frame and the flat window see a normal frame.
3. The alpha the UI leaves on a cleared target (third pass, point b) is still open.
4. The table entry for 0x71 must equal the handler found by `CMD_CALLBACK.body` (exe+164f0c0): `[exe+2907750 + 0x71*8]`. Check it at start and do not use the callback when it differs.

### If an engine texture is wanted after all: what RT_COPY does with it

`RT_COPY` (exe+162fd10, record side) only writes opcode 0x65. The work is in `RT_COPY_IMPL` (exe+163a480, command thread). Source = colour target of the top entry, destination = the texture passed.

- **Same rectangle size, same engine format (texture +0x40), same sRGB flag (+0x5c) and same +0x44:** a plain `CopyTextureRegion`. The destination goes to COPY_DEST (0x400) and **stays there**; the source goes to COPY_SOURCE (0x800) and back to RENDER_TARGET (4). States are tracked in the dword at `[tex+0x18]` (`RES_TRANSITION`, exe+1637ee0).
- **Anything differs: a shader copy.** The destination is pushed as a render target on the execute side and the source is drawn into it with a full-screen draw (linear filter when the sizes differ). **So RT_COPY converts formats and sizes itself; no match is needed**, but the destination must be a texture that can be a render target. Its end state after that path was not read to the end (the engine sets target states lazily at the next draw): read `[tex+0x18]`.
- Either way the mod should read the state dword at `[tex+0x18]` at Present, transition from that for its own copy, and put it back.

Engine texture object, fields used: +0x10 resource, +0x18 pointer to state, +0x20 and +0x28 a second resource and its state (used by the pop with flag bit 30), +0x40 engine format, +0x44 not identified (compared for the plain copy; sample count assumed), +0x48 width, +0x4c height, +0x50 mip, +0x54 slice, +0x5c sRGB flag. Engine formats (table exe+273df50, 7 dwords a row: typeless, UNORM, sRGB, target UNORM, target sRGB, 0, bits): 0 = RGBA8 (28), **1 = BGRA8 (87, the back buffer)**, 2 = R32F (41), 3 = RGBA16F (10), 4 = RGBA32F (2).

Textures the mod could pass, both **not checked for size or format** (read +0x40, +0x48, +0x4c at run time):
- **Scene colour:** renderer vtable +0x1d0 is slot 58, exe+18a9fb0: `return [renderer+0xb0]`. No arguments (`RTTI.Renderer.slot58`). It is the texture the output node draws from, most likely a 16 bit float format, so `RT_COPY` into it would take the shader path. Whether it is free after run 302 is not known: runs 305 and 306 (a copy node and a second output node) come later and may read it.
- **The provider's texture:** in the layout node, `prov = [[node+0x128]+0x20]`, then `tex = [[prov]+0x38](rcx = prov, rdx = engine, r8 = renderer, r9d = 0, [rsp+0x20] = float)` where the float is exe+c91450 `(view data, camera slot)`: frame camera +0x1d1c when it is above 0 and at most the constant at exe+2982178, else 1.0 (`UI_PROVIDER.call`, the call is at match+0x24). Only the earlier layout node has a provider. The provider's class and whether a call hands out a new texture each time were not read.

### Leads, not followed

- Device +0x2532 switches the engine's own D3D12 event names on (exe+1630000 writes a begin-event command with the pass name when it is 1; names such as "xessD3D12Execute" exist in the exe). It reads 0 in the game, which is why the probe saw no markers. Setting it may give named passes for debugging. Not read further.
- A node hook could also write a 0x71 callback after any other node, which gives the mod an ordered D3D12 hook anywhere in the frame (for example for a later depth copy).

### New signatures (fifth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `CMD_TABLE.glob` | Command thread loop (exe+16311f0): the handler table | match exe+163122a; disp32 at match+0x3 resolves to exe+2907750 | `4C 8D 2D ?? ?? ?? ?? 48 89 74 24 78 4C 89 64 24 70` | Proven statically |
| `CMD_DISPATCH.loop` | Same loop: `movzx eax, word [cursor]`, then `call [table+rax*8]` at match+0xa with `rcx` = ctx, `rdx` = &cursor | match exe+16312a0 | `0F B7 01 48 8D 55 E7 48 8B CB 41 FF 54 C5 00` | Proven statically |
| `CMD_CALLBACK.body` | **Opcode 0x71 handler**: reads the function and the argument, calls the function | match exe+164f0ee; function start exe+164f0c0 (match minus 0x2e) | `48 8B 81 ?? ?? ?? ?? 49 C1 E1 20 4D 0B C8 48 89 4C 24 28` | Proven statically. That a mod function called this way is safe is **assumed** from DLSS and XeSS using it |
| `CMD_FLUSH_BATCH.body` | Draws the pending batched vertices (exe+1639740, `rcx` = ctx). Opcode 0x5d runs it | match exe+1639763; function start exe+1639740 (match minus 0x23) | `8B B1 ?? ?? ?? ?? 48 8B D9 33 ED C7 44 24 3C ?? ?? ?? ?? 48 8B 83` | Proven statically |
| `CMD_KICK.body` | Hands the recorded stream to the command thread (exe+1630df0, `rcx` = device, `dl` = wait) | match exe+1630e17; function start exe+1630df0 (match minus 0x27) | `44 8B B1 ?? ?? ?? ?? 49 3B F6 0F 83 ?? ?? ?? ?? 48 8D 54 24 50` | Proven statically |
| `RT_COPY_IMPL.body` | Opcode 0x65 on the command thread (exe+163a480): the format and size test that picks the plain copy | match exe+163a584; function start exe+163a480 (match minus 0x104) | `3B 53 40 0F 85 ?? ?? ?? ?? 8B 43 5C 41 39 46 5C` | Plain copy path proven. Shader path read in outline |
| `RES_TRANSITION.body` | State change helper (exe+1637ee0): `(ctx, resource, state pointer, new state)` | match exe+1637eea; function start exe+1637ee0 (match minus 0xa) | `41 8B 00 41 8B D9 49 8B F8 44 3B C8 74 39` | Proven statically |
| `G_DEVICE.glob` | Global pointer to the device, read in the present function | match exe+16287f1; disp32 at match+0x3 resolves to exe+30b9800 | `48 8B 1D ?? ?? ?? ?? 48 8D 50 10 48 8B CB E8 ?? ?? ?? ?? 48 8B CB` | Proven statically |
| `UI_PROVIDER.call` | Layout node: takes the provider and calls its vtable +0x38 (at match+0x24) | match exe+1c81b41 | `4D 8B 52 20 41 8B D4 48 8B CE 4D 8B 1A E8` | Call shape proven. The provider's class was not read |

New RTTI row in sigcheck: `CDX12KatanaRenderer` slot 58 (exe+18a9fb0, scene colour texture getter).

## Sixth pass (2026-11-23): temporal history per eye

Static reading only, same analysis copy, game not launched (written 2026-11-24). "Proven" means read in the code. Nothing in this section has run.

**Short answer.** Three things mix the eyes today, and all three can be fixed from the mod without touching engine code:

1. **DLSS sees one camera history and one viewport.** The Streamline wrapper keeps "current" and "previous" view and projection in four globals that are shifted on every draw, and it always uses Streamline viewport 0. The game also tells DLSS that its motion vectors do **not** include camera motion (`cameraMotionIncluded` = false), so DLSS works out all camera motion itself from `clipToPrevClip`. With left, right, left that matrix says "the camera jumped one eye distance" on every draw. This alone explains the rubber banding and most of the flicker.
2. **The engine's own previous cameras travel in the packet.** `VIEW_BEGIN` puts the cameras of the last two ticks into the view data (two camera blocks at view data +0x860 and +0x9b0). They are made once per tick from the game's one camera, so both eyes get the same mono "previous camera".
3. **The jitter is advanced per draw, not per tick**, and it is added in place to the frame camera record and to the two view data cameras. Two draws of one packet give the eyes different jitter, each eye sees only every second sample, and the second draw's view data cameras carry both jitters.

The second pass said the jitter step is exe+1bbbc40 on the update side, once per packet. **That was wrong.** exe+1bbbc40 walks a list of sub cameras at frame camera +0x29e8. The jitter of the main view is made in the engine view setup (exe+198e740) on every draw.

### Question 1: where the previous camera comes from

**The 3D view keeps the last two cameras and hands them to every packet.** In `VIEW_BEGIN` (exe+19f8f60, update side, once per packet), right after the game camera is read (`CAMOBJ_FILL.site`, source camera on the stack at `[rbp+0x120]`):

| Step (code order) | What | Address |
|---|---|---|
| 1 | If bit 1 of 3D view +0x4ed4 is set (history valid): view data camera B body (+0x9c0, 0x148 bytes) = 3D view +0x5060 | exe+19fa6ca (`PREVCAM_SHIFT.site`) |
| 2 | 3D view +0x5060 = 3D view +0x4f10 | exe+19fa768 |
| 3 | view data camera A body (+0x870, 0x148 bytes) = 3D view +0x4f10 | exe+19fa7f8 |
| 4 | If the bit is clear (first frame): B, +0x5060 and A are all set to this tick's camera and the bit is set | exe+19fa88d to exe+19faa38 |
| 5 | 3D view +0x4f10 = this tick's source camera body (`[rbp+0x130]`, 0x148 bytes) | exe+19faa3f (`PREVCAM_STORE.site`) |

So, proven statically:
- **3D view +0x4f10** (0x148 bytes) = camera of the last tick. **3D view +0x5060** = camera of the tick before. Bit 1 of 3D view +0x4ed4 = history valid. Only `VIEW_BEGIN` and the 3D view's constructor (exe+19f70e0) write them.
- **View data camera A at +0x860, camera B at +0x9b0.** Each is a `ktgl::CCamera` (0x150 bytes, same layout as "The camera record": +0x10 eye, +0x20 target, +0x30 up, +0x80 view, +0xc0 projection, +0x100 world to clip, +0x140 near, far, FOV, aspect). The "body" that is copied is +0x10 to +0x158 of the camera. So view data +0x8e0 and +0xa30 are the view matrices, +0x920 and +0xa70 the projections, +0x960 and +0xab0 world to clip.
- As read, A holds tick N-1 and B holds tick N-2 (A is filled from +0x4f10 before +0x4f10 gets this tick's camera). The current camera is the frame camera record, as before.
- The shift is on the **update side, once per packet**. A second `RENDER_EXEC` of the same packet does not shift anything. So the engine's previous camera does not flip between the eyes. Its fault is another one: it is the game's one camera, not the eye's.
- The cameras stored are the **source** camera at this point of `VIEW_BEGIN`, before `FRAMECAM_CTOR.call` (code order; that the per-slot loop keeps this order is assumed). Whatever the mod has done to the source by then is in the history, whatever it does later is not.

Not proven (the consumer side was not traced): that these two cameras are what the velocity pass and the engine's reprojection read. The shader constant names exist (`mPrevW2P`, `mPrevW2V`, `mCurW2V`, `mPrevL2W` in one table at exe+2762610, `vmPrevW2P` and `vmVelocityParams` for `ktgl::CVelocityAccessory`, vtable exe+2916798, `g_mtPrevW2P`), and no other previous camera was found in the frame camera record, the renderer or the 3D view. Run-time check: log view data +0x960 and +0xab0 next to the record's +0x100 for a few ticks with a moving camera.

**Per-object previous world matrices** (`mPrevL2W`, `mL2WPrev`): not traced. `CVelocityAccessory` keeps one 4x4 at accessory +0x30 that its begin function (exe+178de70) resets to identity; who fills it was not found. If objects shift their own "previous" when they are drawn, the second eye would see zero object motion. Run-time check: with DLSS off, compare the velocity target of a moving character in the left and right draw of one tick.

**What the mod must do (question 1):** the packet is new every tick and nobody reads A and B back, so nothing needs saving from them. Before each eye's `RENDER_EXEC`, overwrite view data +0x870 (A body) with that eye's camera body from the previous tick and view data +0x9c0 (B body) with that eye's body from the tick before, 0x148 bytes each, **without jitter** (the view setup adds this draw's jitter to both, see question 2c). The body is the eye record's +0x10 to +0x158 as the mod wrote it for that eye before the draw. On the first tick, after a camera cut or a recenter, write the current eye body into both (that is what the engine does when its valid bit is clear).

### Question 2: DLSS through Streamline

**The wrapper is one static object at exe+417c5e0** (`SL_WRAPPER.glob`, getter exe+1410e50). All "wrapper +x" below are that address plus x.

| Wrapper field | What |
|---|---|
| +0x00, +0x10 | bytes: wrapper ready, DLSS supported |
| +0x18 | DLSS options block passed to `slDLSSSetOptions` (+0x38 = mode, 0 = off) |
| +0xb8 | sl::Constants, 0x1c8 bytes (the working copy) |
| +0x280 | sl::Constants as last sent |
| +0x4c0 | frame token pointer |
| **+0x4c8** | **sl::ViewportHandle, 0x28 bytes. The viewport number is the dword at +0x4e8 (exe+417cac8). Set to 0 by the static constructor (exe+140cad0) and never written again** |
| +0x4f0 to +0x570 | function pointers, in `SL_LOAD` order: +0x4f0 slInit, +0x4f8 slShutdown, +0x500 slIsFeatureSupported, +0x508 slIsFeatureLoaded, +0x510 slSetFeatureLoaded, **+0x518 slEvaluateFeature**, +0x520 slAllocateResources (never called), **+0x528 slFreeResources**, **+0x530 slSetTag**, +0x538 slGetFeatureRequirements, +0x540 slGetFeatureVersion, +0x548 slUpgradeInterface, **+0x550 slSetConstants**, +0x558 slGetNativeInterface, +0x560 slGetFeatureFunction, +0x568 slGetNewFrameToken, +0x570 slSetD3DDevice |
| **+0x588** | **slDLSSSetOptions** (from slGetFeatureFunction). +0x5b8 = Reflex set options |

The offsets are read from the store order in `SL_LOAD` and agree with the first pass (+0x548 slUpgradeInterface, +0x570 slSetD3DDevice).

**(a) When the constants block is read.** Per draw, on the window thread (record side), two renderer slots run from the engine's upscale node:
- Slot 66 (exe+dc0e0 to `SL_CAMERA`, exe+140d2f0): shifts the four camera globals and writes the matrix part of wrapper +0xb8.
- Slot 67 (exe+dc150, a jump to exe+140e2d0, `SL_DLSS_STEP`): writes jitter, motion vector scale and flags into wrapper +0xb8, then writes **one** opcode 0x71 command (`SL_DLSS_STEP.queue`). The function pointer depends on a state counter at exe+4148c3c (`SL_DLSS_STATE.glob`): 0 = setup (exe+140e7b0), 1 = **tag the resources** (`SL_SET_TAG`, exe+140e9c0), 2 and up = **evaluate** (`SL_EVALUATE_DLSS`, exe+140ed60). The counter goes up by one per draw and stops at 5. The command's argument is a pointer to a global snapshot of the step's arguments at exe+4146370 (0x48 bytes, copied from exe+4146320).
- So **nothing of the constants is copied into the command stream.** `SL_EVALUATE_DLSS` runs later on the command thread, copies wrapper +0xb8 to its stack, sets the reset byte, and calls `SL_SET_CONSTANTS` (which copies the block back to +0xb8, calls `slSetConstants(block, [wrapper+0x4c0], wrapper+0x4c8)` and keeps a copy at +0x280), then `slEvaluateFeature(0, [wrapper+0x4c0], {copy of wrapper+0x4c8}, 1, command list)`.
- Can the second eye overwrite the first eye's block before the first evaluate runs? Only if the first draw's command stream is not finished when the second `RENDER_EXEC` reaches slot 66. Each `RENDER_EXEC` ends with the renderer's end and present, which wait for the command thread (fifth pass, assumed from the shape). So: **no, as long as that wait is real.** Check once at run time: count evaluates per eye in the hooks below. The functions also take a lock (critical section at `[exe+30ea928]+0x108`) when device +0x2899 is set.
- **Tags are set once, not per frame** (state 1), and again after every reset of the state counter (render size or DLSS mode change). A second viewport that was never tagged has no inputs.

**(b) The viewport handle and the frame token.**
- Every Streamline call takes the same handle, wrapper +0x4c8: `slSetConstants` (exe+141173a), `slEvaluateFeature` (a stack copy made at exe+140ef4b and exe+140ef8b), `slSetTag` (exe+140ec80), `slDLSSSetOptions` (exe+140f6d7, called from the options function exe+140f040 on the **update side**, from the app update exe+e7060), `slFreeResources` (exe+14118e3, on size or mode change). `slAllocateResources` is never called. All proven statically.
- **Do not flip the number at wrapper +0x4e8 per eye.** The options and free calls come from another thread at other times and would land on whichever eye is current. Do what Rift Apart VR does (`mod\src\main.cpp`, "DLSS for each eye"): replace the function pointers in the wrapper (plain data, written once by `SL_LOAD`; replace them after they are filled) with the mod's own functions that pass a copy of the handle with the number changed (the number is at handle +0x20):
  - `slSetConstants` (+0x550) and `slEvaluateFeature` (+0x518): viewport of the eye being drawn (1 left, 2 right).
  - `slSetTag` (+0x530), `slDLSSSetOptions` (+0x588), `slFreeResources` (+0x528): call the original **twice**, once for viewport 1 and once for 2. Both eyes use the same engine textures in turn, so the same tags are right for both.
  - "Eye being drawn" must be known on the command thread. Safest: at the start of each eye's `RENDER_EXEC` the mod writes its own opcode 0x71 command (fifth pass) whose function sets the eye number, so it changes in stream order.
- **Frame token:** taken **once**, in the wrapper's init (exe+140ce00, `SL_FRAME_TOKEN.site`: `slGetNewFrameToken(&wrapper+0x4c0, 0)`), and used for every frame after that. It does not advance per draw or per tick. Proven for the wrapper code (one reader of wrapper +0x568). Nothing to do for the mod.
- **Reset:** exe+2f7ba1c (`SL_RESET.glob`) = "reset history at the next evaluate". Set by size and mode changes, cleared by the first evaluate that sent it. With two viewports only the first eye would get the reset: in the `slSetConstants` hook, when the reset byte (block +0x1bf) is 1, remember it and set it for the other eye's next call too.
- **Countdown:** exe+41462b4 (`SL_COUNTDOWN.glob`) = draws left before DLSS runs again. Size and mode changes set it to 1000, exe+140fa00 cuts it to 1, slot 67 counts it down once per draw (and resets the state counter to 0 while it runs). While it is above 0 no evaluate happens and a plain scaler (exe+140dee0) is used. With two draws per tick it runs out twice as fast. No action needed, but it explains a few frames without DLSS after a size change.

**(c) Jitter.** Made in the engine view setup, exe+198e740 `(node, engine, frame id, view data)`, called from `VIEWSETTING_RN` (`VIEW_SETUP.call`). Record side, **once per draw**. `cam` below is the function's own copy of the frame camera record.

| Upscaler case | Index, advanced once per draw | Jitter kept at |
|---|---|---|
| cam +0x1f64 not 0 | none: no jitter, no counters | |
| cam +0x1ee4 = 4 (FSR2) | renderer +0xd78 (and +0xd74) | renderer +0xd7c, +0xd80 |
| cam +0x1f50 not 0 (XeSS) | renderer +0xd88 | renderer +0xd8c, +0xd90 |
| **cam +0x1f58 not 0 (DLSS)** | **renderer +0xd98**, back to 0 when above the phase count (exe+1c7bce0: 8 x (output width / render width) squared) | **renderer +0xd9c (x), +0xda0 (y)** = (Halton(index + 1, base 2 or 3) - 0.5) x cam +0x1f60 |
| else, cam +0x17e4 not 0 (engine TAA) | global exe+414c2b8 | not kept |

- All cases then call `JITTER_RECORD` (exe+19a1e60) on the **frame camera record itself** (view data +0x150[slot]): record +0x17ec, +0x17f0 = jitter in clip units, **record +0xc0 gets the jitter added in place** (exe+e20800: column 0 += column 3 x jx, column 1 += column 3 x jy) and record +0x100 is rebuilt as view x projection. Then `JITTER_VIEWDATA` (exe+19a1da0) does the same to **view data camera A and B** (+0x920 and +0xa70, world to clip at +0x960 and +0xab0).
- Then, in every case but the first: `[[renderer+0x20]+0x88]+0x9d8` = float(exe+414c2b8 and 7) (a noise or dither index for shaders), and **exe+414c2b8 += 1** (0 to 15, `VIEW_SETUP.counter`).
- **sl::Constants jitterOffset = renderer +0xd9c, +0xda0** (`SL_DLSS_STEP.jitter`), so it always matches the draw it was made in.

What this means for two draws of one packet:
- The eyes get different jitter, and each eye only ever sees every second sample of the sequence (with an even phase count: half of the pattern, for ever). Fix: before the right eye's draw write renderer +0xd98 back to the value it had before the left eye's draw. Both eyes then use the same sample and the sequence advances once per tick. Same for exe+414c2b8 (and renderer +0xd78 or +0xd88 if FSR2 or XeSS is ever used).
- The jitter is **added**, never replaced. The mod must write a clean projection into record +0xc0 before each draw and never reuse one read back after a draw. The view data cameras A and B would carry left jitter plus right jitter in the second draw; the question 1 rewrite before each draw cures that too.

**What fills sl::Constants** (block offsets; layout is Streamline's: header 0x20, then the fields). All proven statically unless noted.

| Field | Offset | Filled from | Where |
|---|---|---|---|
| cameraViewToClip | +0x20 | the record's projection +0xc0 (with this draw's jitter in it), through exe+140c9a0 (a matrix conversion, not read) | `SL_CAMERA` |
| clipToCameraView | +0x60 | inverse of the same (exe+1412e90) | `SL_CAMERA` |
| clipToLensClip | +0xa0 | not written here | |
| clipToPrevClip | +0xe0 | inverse(current projection global) x inverse(current view global) x previous view global x previous projection global | `SL_CAMERA` |
| prevClipToClip | +0x120 | inverse of clipToPrevClip | `SL_CAMERA` |
| jitterOffset | +0x160 | renderer +0xd9c, +0xda0 | slot 67 |
| mvecScale | +0x168 | 1.0, 1.0 | slot 67 |
| cameraPinholeOffset | +0x170 | 0, 0 | `SL_CAMERA` |
| cameraPos, Up, Right, Fwd | +0x178, +0x184, +0x190, +0x19c | record +0x10, +0x30, cross product, normalised (target - eye) | `SL_CAMERA` |
| near, far, FOV, aspect | +0x1a8 to +0x1b4 | record +0x140 to +0x14c | `SL_CAMERA` |
| motionVectorsInvalidValue | +0x1b8 | constant exe+29816a8 (FLT_MIN) | slot 67 |
| depthInverted | +0x1bc | 1 (true) | slot 67 |
| **cameraMotionIncluded** | +0x1bd | **0 (false)** | `SL_CAMERA` |
| motionVectors3D | +0x1be | 0 | slot 67 |
| reset | +0x1bf | slot 67: 1 when exe+2f7ba1c is set and the countdown is at most 1; `SL_EVALUATE_DLSS` sets it again from exe+2f7ba1c | both |

- The four camera globals (unchanged from the second pass): current view exe+41394b0, previous view exe+41394f0, current projection exe+4139530, previous projection exe+4139570, 0x40 bytes each, **shifted on every draw** by `SL_CAMERA` on the record side. The current projection is rebuilt symmetric from the record's FOV, aspect and near, so `cameraViewToClip` carries the real (off-centre) eye lens while `clipToPrevClip` is made with a symmetric one. The same symmetric lens is used for "current" and "previous", so a still camera gives identity; the error only shows with camera turns, towards the edges.
- `SL_CAMERA` also sets exe+4139498, +413949c = size of the input texture and raises the reset when it changes.

### Question 3: other temporal state

Only the per-draw counters and the camera histories could be pinned down statically at a fair cost. The post effect history (exposure and the rest) lives in engine textures picked by name at run time, and was not traced to an address. Honest table:

| State | Where | What moves it, when | Per eye by the mod | Proven or assumed |
|---|---|---|---|---|
| DLSS history | inside Streamline, per viewport | every evaluate | two viewports (question 2b) | Proven that the game uses one viewport |
| DLSS camera history | exe+41394b0, +41394f0, +4139530, +4139570 | `SL_CAMERA`, every draw | save and restore, or overwrite `clipToPrevClip` in the `slSetConstants` hook | Proven |
| Engine previous cameras | 3D view +0x4f10, +0x5060; view data +0x860, +0x9b0 | `VIEW_BEGIN`, once per tick | overwrite view data A and B before each draw | Shift proven. Readers assumed |
| DLSS jitter index | renderer +0xd98 | view setup, every draw | counter rewrite | Proven |
| Draw counter (TAA jitter, noise index) | exe+414c2b8 | view setup, every draw | counter rewrite | Proven. Which shaders use the noise index: not traced |
| Render frame counter | renderer +0x680 | every draw (second pass) | counter rewrite if needed | Users not found: a search for parity tests on it found none in the render code. Assumed harmless |
| Jitter inside the record and view data cameras | record +0xc0, +0x100, +0x17ec; view data +0x920, +0xa70 | view setup, every draw, added in place | write clean values before each draw | Proven |
| Auto exposure (eye adaptation). **Corrected in the eighth pass: the history is the 1 x 1 texture at `[exe+30ea6f8]`+0x50, and this class holds none** | `ktgl::CPostEffect3FunctorEyeAdaptation2` (vtable exe+29115c0; setup slot 8 exe+1752500, draw slots 9 and 10 exe+1751ce0, exe+17520e0). It works on luminance textures it looks up by name each draw (exe+17426f0) and keeps pointers at work block +0x10, +0x18, +0x20. Parameter names: `AdaptedTime`, `AdaptedRate`, `AdaptedScaleLight`, `AdaptedScaleDark` | adapts once per draw, so twice per tick, with one history for both eyes | **Not solved statically.** No CPU-side "previous luminance" was found: the history is a texture. Per eye needs either the texture swapped by name between draws or a copy out and back with opcode 0x71 callbacks. Find the texture at run time first | Class and functions proven. Where the history sits: assumed |
| Engine TAA | `CPostEffect3FunctorTemporalAA`, `TemporalAA2`, `TemporalAA3` (vtables exe+2910170, exe+2912618, exe+29136f8). Inputs by name: `TAAInputVelocity`, `TAAInputPrevVelocity`, `InputPrevDepth` | once per draw | with DLSS on, the view setup takes the DLSS jitter branch, so the engine TAA is expected to be off. If it runs: same texture problem as exposure | Assumed off with DLSS. Check that exe+414c2b8 branch is not taken (cam +0x17e4) |
| Volumetric cloud reprojection | named targets `VCReprojection...`, parameter `VolumetricCloudReprojectionBlendWeightCurrentFrame` | once per draw | not traced. Likely the visible "sky differs per eye": the cloud history of one eye is blended into the other | Assumed |
| Volumetric fog | `ktgl::CVolumetricFogScatterShader` | not traced | not traced | Assumed to keep a history |
| SSR (RLR) | named targets `PrevRLRTexture`, `FullSizePrevRLRTexture`; nodes `CMergeRLRPassRenderNode`, `CMergeRLR2PassRenderNode` | once per draw | not traced. Phase 1 can switch SSR off (`screen_space_reflection`) | Assumed |
| Previous depth | named target `PrevDepthTexture` (used by TAA and reprojection) | once per draw | not traced | Assumed |
| AO | `CHorizonBasedAmbientOcclusionShader`, node `CApplySSAOPassRenderNode` | no history buffer name found | none needed if it has no history. Uses the noise index if any | Assumed |
| Depth of field | named targets `DOF2CocHistory0`, `DOF2CocHistory1` (a ping-pong pair) | once per draw | Phase 1 has DOF off | Assumed |
| Shadow or GI accumulation | nothing temporal found by name | | | Not found |

**Why lighting differs between the eyes (best reading, assumed):** not the jitter or the counters, but (1) auto exposure adapting twice per tick on a history shared by both eyes: each eye's exposure is pulled toward the other eye's picture, and the left draw always starts from the right eye's result, and (2) cloud and fog reprojection blending the other eye's history. Cheap test before any work: freeze adaptation (set the adaptation rate parameters so exposure does not move, or skip the eye adaptation functor's draw in one launch) and see whether the difference goes away.

**How to find the history textures at run time (for the build thread):** hook exe+17426f0 (texture lookup by name hash, used by the functors' setup) or log the target stack pushes (`RT_PUSH`) during the post effect node for one draw, note which textures are written in draw N and read in draw N+1 without being cleared. Those are the histories. Each can then be saved and restored per eye with two 0x71 callbacks around the post effect node (copy out after the eye's draw, copy in before that eye's next draw), using the texture fields from the fifth pass (+0x10 resource, +0x18 state pointer).

### Recipe for the mod

Per tick, in order. L and R are the mod's own per-eye stores.

1. **Once at start** (after `SL_LOAD` has run): replace wrapper +0x518, +0x528, +0x530, +0x550, +0x588 with the mod's functions (question 2b). Check each pointer is not null first.
2. **Before the left `RENDER_EXEC`:**
   - write the left eye into the frame camera record as today, with a clean projection (no jitter);
   - view data +0x870 = L.body[N-1], view data +0x9c0 = L.body[N-2] (0x148 bytes each; current body on the first tick or after a cut);
   - exe+41394b0 = L.view, exe+4139530 = L.proj (the left eye's "current" from its last draw: `SL_CAMERA` shifts them to "previous");
   - remember J = renderer +0xd98 and C = exe+414c2b8;
   - set the eye number for the command thread to 1 (own 0x71 command at the start of the draw).
3. **After the left `RENDER_EXEC`:** L.view = exe+41394b0, L.proj = exe+4139530 (0x40 bytes each). Shift L.body[N-1] to L.body[N-2] and store the left body the mod wrote in step 2 as L.body[N-1].
4. **Before the right `RENDER_EXEC`:** the same with R, eye number 2, and **renderer +0xd98 = J, exe+414c2b8 = C** so the right eye gets the left eye's jitter and noise index.
5. **After the right `RENDER_EXEC`:** the same saves into R. Leave the counters as they are (advanced once for the tick).
6. In the `slSetConstants` hook: pass the eye's viewport, and carry a reset to both eyes. Optional and better than step 2's globals once it works: overwrite `clipToPrevClip` and `prevClipToClip` there with matrices the mod builds from that eye's true current and previous view and projection (this also removes the symmetric lens error). The matrix convention of exe+140c9a0 must be read or measured first.
7. On a camera cut, recenter, pause menu or any tick the mod draws only one eye: reset both eyes' stores to "no history" and let DLSS reset (set exe+2f7ba1c = 1).

Order of proof at run time: zero-difference control first (hooks in, viewport left at 0, nothing rewritten: picture identical), then viewports, then the camera globals, then the view data cameras, then the counters. Measure each on and off.

### Still open, needs the game

- Whether the velocity pass reads view data A or B (or something else), and per-object previous matrices.
- Where the exposure, cloud, fog and SSR histories sit (textures by name).
- That the command thread is idle between the two `RENDER_EXEC` calls.
- The conversion in exe+140c9a0 (needed only for step 6's optional part).
- Whether the engine TAA branch (exe+414c2b8 jitter) is ever taken with DLSS on.

### New signatures (sixth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `SL_WRAPPER.glob` | The static Streamline wrapper object, in its getter exe+1410e50 | match exe+1410e7b; disp32 at match+0x3 resolves to exe+417c5e0 | `48 8D 05 ?? ?? ?? ?? 48 83 C4 30 5B C3 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 3D ?? ?? ?? ?? FF 75 DE 33 D2 41 B8 ?? ?? ?? ?? 48 8D 1D ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? E8` | Proven statically |
| `SL_DLSS_STEP.jitter` | Renderer slot 67 (exe+140e2d0): `movss xmm0, [renderer+0xd9c]`, the jitter that goes into sl::Constants | match exe+140e3f3; function start exe+140e2d0 (match minus 0x123) | `F3 0F 10 86 ?? ?? ?? ?? 0F 11 49 30 48 8B 40 40` | Proven statically |
| `SL_DLSS_STEP.queue` | Same function: writes opcode 0x71 with the setup, tag or evaluate function | match exe+140e689 | `48 8B 83 ?? ?? ?? ?? 49 C1 E8 20 C7 00 ?? ?? ?? ?? 48 8B 93` | Proven statically |
| `SL_DLSS_STATE.glob` | State counter: 0 setup, 1 tag, 2 to 5 evaluate | match exe+140e6ac; disp32 at match+0x2 resolves to exe+4148c3c | `8B 0D ?? ?? ?? ?? 85 C9 74 17 83 F9 01 74 09 48 8D 0D` | Proven statically |
| `SL_COUNTDOWN.glob` | Draws left before DLSS runs again, as tested in `SL_EVALUATE_DLSS` | match exe+140ee09; disp32 at match+0x2 resolves to exe+41462b4 | `83 3D ?? ?? ?? ?? 00 0F 8F ?? ?? ?? ?? 48 89 B4 24 ?? ?? ?? ?? E8 ?? ?? ?? ?? 0F B6 58 10` | Proven statically |
| `SL_RESET.glob` | "Reset history at the next evaluate" byte, where the evaluate clears it | match exe+140efaf; disp32 at match+0x2 resolves to exe+2f7ba1c | `80 3D ?? ?? ?? ?? 00 74 11 C6 05 ?? ?? ?? ?? 00 C7 05 ?? ?? ?? ?? ?? ?? ?? ?? C6 05 ?? ?? ?? ?? 00` | Proven statically |
| `SL_SET_OPTIONS.site` | Options function exe+140f040: `mov r8, [wrapper+0x588]` then `slDLSSSetOptions(&wrapper+0x4c8, wrapper+0x18)` | match exe+140f6c5; function start exe+140f040 (match minus 0x685) | `4C 8B 80 ?? ?? ?? ?? 48 8D 58 18 48 8B D3 44 89 78 38` | Proven statically. Update side |
| `SL_FREE_RESOURCES.site` | exe+14118b0: `slFreeResources(feature, &wrapper+0x4c8)` | match exe+14118dc; function start exe+14118b0 (match minus 0x2c) | `48 8B 83 ?? ?? ?? ?? 48 8D 93 ?? ?? ?? ?? 33 C9 FF D0 8B C8` | Proven statically |
| `SL_FRAME_TOKEN.site` | Wrapper init exe+140ce00: the only `slGetNewFrameToken` call | match exe+140cfd7; function start exe+140ce00 (match minus 0x1d7) | `48 8B 98 ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 D2 48 8D 88 ?? ?? ?? ?? FF D3 8B C8 48 8D 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8` | Proven for the wrapper code |
| `VIEW_SETUP.call` | `VIEWSETTING_RN` calls the engine view setup exe+198e740 `(node, engine, frame id, view data)` | match exe+b4b68; call at match+0xc goes to exe+198e740 | `4C 8B CD 45 8B C4 49 8B D6 49 8B CF E8` | Proven statically: one caller |
| `VIEW_SETUP.dlss_jitter` | View setup, DLSS branch: `mov ecx, [renderer+0xd98]`, the jitter index | match exe+19901e9; function start exe+198e740 (match minus 0x1aa9) | `8B 8E ?? ?? ?? ?? 3B C8 76 08 89 9E ?? ?? ?? ?? 8B CB FF C1` | Proven statically. That cam +0x1f58 means DLSS is taken from the phase count function and the reader in slot 67 |
| `VIEW_SETUP.counter` | View setup: the per-draw counter, read for the noise index and then increased | match exe+19903df; disp32 at match+0x2 resolves to exe+414c2b8 | `8B 15 ?? ?? ?? ?? 83 E2 07 48 8B C8 E8 ?? ?? ?? ?? FF 05 ?? ?? ?? ?? 49 8B CC` | Proven statically |
| `JITTER_RECORD.body` | exe+19a1e60 `(frame camera record, jitter)`: adds the jitter to record +0xc0 in place | match exe+19a1e66; function start exe+19a1e60 (match minus 0x6) | `8B 02 4C 8B C2 89 81 ?? ?? ?? ?? 48 8B D9 8B 42 04` | Proven statically |
| `JITTER_VIEWDATA.body` | exe+19a1da0 `(view data, jitter)`: adds the jitter to view data +0x920 and +0xa70 in place | match exe+19a1daa; function start exe+19a1da0 (match minus 0xa) | `4C 8B C2 48 8B F9 48 81 C1 ?? ?? ?? ?? 48 8B DA` | Proven statically |
| `PREVCAM_SHIFT.site` | `VIEW_BEGIN`: `lea rax, [viewdata+0x9c0]`, test of the valid bit, then the history copies | match exe+19fa6ca; function start exe+19f8f60 (match minus 0x176a) | `48 8D 87 ?? ?? ?? ?? F6 86 ?? ?? ?? ?? 02 0F 84 ?? ?? ?? ?? 48 8D 8E ?? ?? ?? ?? 48 8B D1` | Shift proven statically. Readers assumed |
| `PREVCAM_STORE.site` | `VIEW_BEGIN`: sets the valid bit, then 3D view +0x4f10 = this tick's camera body (at match+0x7) | match exe+19faa38; function start exe+19f8f60 (match minus 0x1ad8) | `83 8E ?? ?? ?? ?? 02 48 8D 86 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? BA ?? ?? ?? ?? 0F 10 01` | Proven statically |

New RTTI row in sigcheck: `CDX12KatanaRenderer` slot 67 (exe+dc150, a jump to the DLSS step exe+140e2d0).

## Seventh pass (2026-11-24): GPU occlusion culling, and what else looks back a frame

Static reading only, same analysis copy, game not launched. "Proven" means read in the code. Nothing in this section has run.

**Short answer.** The game has a GPU occlusion and frustum test that runs **in every draw, with that draw's camera and that draw's depth**, and whose results are read back two draws later and used by the **next tick's culling for both eyes**. With two draws per tick the result the update side picks up is from the left eye on some ticks and from the right eye on others. Whatever one eye can't see (behind something from its position, or outside its own frustum) is then dropped from both eyes for that tick. That fits scenery blinking on and off. It can be switched off with one call-site hook, using the game's own off path. It does not explain the rubber band feel by itself: nothing found here moves the camera.

Correction to earlier passes: `OOccOccluderBuffer%d`, `CObjectOcclusionSystem` and `CObjectOcclusionShader` are a lighting effect (object occlusion, like capsule shadows: parameters `OOCCDiffuseMaxRayLength`, `OOCCSpecularOccScale`), not visibility culling. `MeshletGenerateHiZMap` is only the name of the shader the Hi-Z build uses.

### Question 1: how an object is culled

One function decides for every scene object, on the update side, once per tick: **`CULL_OBJECT` exe+194c400** `(rcx = frame camera record, rdx = bounds, r8d = test type, r9 = pointer to the object's GPU culling handle, [rsp+0x20] = out reason)`. It returns 1 when the object is dropped. Callers: exe+194a720 (model registration, the main one), exe+1a00c10, exe+1a00e90, exe+1a02840.

| Step | Test | Camera it uses | Out reason |
|---|---|---|---|
| 1 | Frustum: bounds against the 6 planes at **frame camera +0x25d0** (exe+1651fc0 for type 0, exe+1650940 for types 1 and 2, skipped for type 3) | The record's culling frustum, built once per tick by `FRUSTUM_BUILD.call` from the source camera's world to clip (+0x100). Not the FOV fields. The mod already widens this one | 0 |
| 2 | CPU occluders: the occluder set at **frame camera +0x2970** (set by `FRAMECAM_CTOR`; the level's `OcclusionCullingManager` and `OccluderUnit` objects), each occluder as 5 planes tested with exe+1683f60 | Built once per tick from the game's one camera | 1 |
| 3 | **GPU result**: only when the enable byte exe+2f609c0 is not 0 and the object has a handle. `GPUCULL_TEST.call` looks the handle up in the update side's copy of the last results (exe+194c6d0): culled when the result byte is not 0 | **The camera of whichever draw produced that result** (see below) | 2 |

After the test, exe+194a720 adds the object to this tick's GPU test list (`GPUCULL_REGISTER` exe+1cd10b0 with its box when it passed or was only GPU-culled, exe+1cd1170 with a flag when the frustum or an occluder dropped it), so a GPU-culled object is tested again every tick and can come back.

LOD and small-object culling in the same function use frame camera +0x26b0, +0x26d4, +0x26d8 (distance scale), once per tick: the same for both eyes, no history.

**The GPU culling object.** Game class `graphics::gpu_culling::GpuCulling`, one instance: pointer at **exe+30f00d0** (`GPUCULL_INST.glob`), storage exe+30ef7d0. The engine reaches the same object through exe+30ea9e0 and exe+30eab38. Fields:

| Offset | What |
|---|---|
| +0x08, +0x0c | capacities (0x4000 objects) |
| +0x130 | **ring of 3 result entries, 0x230 bytes each** |
| +0x7c0 | pointer to the entry being filled by the current draw |
| +0x7c8 | pointer to the entry last read back (what the update side copies). Guarded by the critical section at `[inst+0x18]+0x10` |
| +0x7d0 | ring index (0 to 2), plus 1 at every renderer begin |
| +0x7e0 | this tick's test list being built (vector: count +0x7e8, data +0x7f8, 0x30 bytes an entry: handle, flag at +0xc, box min, box max). Next free index is the counter exe+413e534 |
| +0x800 | mutex for the lists |
| +0x850 | the committed test list the render side reads (count +0x858, data +0x868) |
| +0x870, +0x878 | Hi-Z texture, 512 x 512 with mips (also exe+30eab28), and its 9 mip views (also exe+30eaae0) |
| **+0x8fa** | **the game's own on/off byte** (1 at start; game code clears it at exe+78fd96 and sets it at exe+786cf1) |

Ring entry: +0x10 camera body of the draw (0x148 bytes, same layout as the record's +0x10 to +0x158), +0x160 that draw's frustum (6 planes), **+0x1e0 draw number** (from the counter exe+41814a8), +0x1e8 flags (bit 0 dispatched, bit 1 invalid), +0x1ec size of the handle table, +0x1f0 number of boxes sent, +0x200 handle table (0x18 bytes a handle: generation, flags, result slot, draw number), **+0x208 result bytes** (one per box, not 0 = culled), +0x218 box upload buffer, +0x220 result read-back buffer.

**What runs when.** All proven statically.

| When | Where | What |
|---|---|---|
| Start of tick, update side | frame sync exe+1956a70 | empties the test list at +0x7e0 |
| Once per tick, update side | `GPUCULL_UPDATE.call` (app update exe+e64e0 through exe+7e42d0 calls exe+7e1ee0) | works out the **enable byte exe+2f609c0** = (off request in `r8b` is 0) and inst +0x8fa and the level's flag (level +0x63899); copies the entry at +0x7c8 into the update side's snapshot at **exe+41415f0** (camera +0x10, draw number +0x1e0, flags +0x1e8, counts, handle table at exe+41417f0, result bytes at exe+41417f8) |
| Culling tasks, update side | `CULL_OBJECT`, `GPUCULL_REGISTER` | read the snapshot, add boxes to the test list |
| Commit to next render | exe+ae350 (the node that calls `COMMIT_NEXT`; exe+1928f40 is an identical engine copy) | copies the test list to the committed list at +0x850 |
| **Every draw**, renderer begin | `GPUCULL_BEGIN.call` to exe+1cd0af0 | ring index plus 1; the new current entry is cleared; the entry filled **two draws ago** is read back (a plain `Map` of +0x220 and a copy to +0x208, no wait for the GPU) and becomes +0x7c8 |
| **Every draw**, render side | **`CSSAORenderNode::Execute`** exe+1c6c5d0 (node vtable exe+29652c0, `SSAO_RN.body`) | copies the frame camera record of its slot, builds a frustum from that copy's world to clip (`GPUCULL_FRUSTUM.call`), writes camera, frustum and draw number into the current entry, uploads the boxes of the committed list, then `GPUCULL_DISPATCH.call` (exe+1c6bd90): builds the Hi-Z mips **from the scene depth texture the SSAO node was given** and dispatches the culling shader (exe+1cd1370) with the camera matrices, near and far, the 6 planes, the Hi-Z and the boxes. Sets flag bit 0. Then the draw counter exe+41814a8 plus 1 |

So the test itself is consistent inside one draw: this eye's depth, this eye's camera, this eye's frustum. Nothing in it reads the other eye's depth. The fault is one step later: **one result set per tick is applied to both eyes, and it comes from one eye's draw.** Which eye depends on when the update thread takes its copy relative to the two renderer begins of the tick before, so it can flip from tick to tick, most of all when the render side is not keeping a steady rhythm (RigA at 60 pairs against 72 ticks).

What that does to the picture (assumed from the code, the shader was not read):
- The 6 planes sent to the shader are **the eye's own frustum**, not the widened one. If the shader culls against them (that is what they are sent for), everything in the outer part of the other eye's view is marked culled, and disappears from both eyes on the ticks that use this eye's result.
- Objects hidden from one eye and visible to the other (edges of near things) blink the same way.
- Not checked: when the GPU is more than two draws behind the window thread, the read back at the renderer begin copies a buffer the GPU has not written yet, so the bytes are from that entry's use three draws earlier (the other eye, an older test list, other slots). The draw number check does not catch it, because the number is written by the CPU. Nothing was found that waits for the GPU here. This would give much heavier blinking only when the GPU can't keep up, which is RigA's case and not RigB's.

### Question 2: switch it off, or keep it per eye

**Off (recommended first, one launch to prove the cause).** Hook `GPUCULL_UPDATE.call` (the call at match+7, exe+7e4353, to exe+7e1ee0 `(rcx = GpuCulling, rdx = app context, r8b = off request)`) and call the original with **`r8b = 1`** while VR is on. This is the game's own path (the game passes 1 itself in some states), and it does everything needed each tick: the enable byte exe+2f609c0 goes to 0, the snapshot is marked stale, `CULL_OBJECT` skips step 3, new objects get no handle, the renderer begin skips the read back, and the SSAO node skips the Hi-Z build and the dispatch and marks the ring entries invalid (exe+1c6cd5b). SSAO itself is not touched.
- Do not just write inst +0x8fa = 0 once: game code sets it back to 1 (exe+786cf1). Do not write exe+2f609c0: it is rewritten every tick.
- Check at run time before and after: byte exe+2f609c0 (1 = the GPU culling is live in this scene, 0 = the game already has it off here; if it reads 0 at the main menu while the scenery blinks, this is not the cause, send that back).
- Cost: more objects drawn. Measure the pair time on and off.
- The frustum test and the CPU occluders stay. The occluder set is built from the game's one camera, so a small error at occluder edges remains (half the eye distance). If something still pops at edges after the switch: `CULL_OBJECT` skips step 2 when frame camera +0x2970 is 0. Other readers of +0x2970 (exe+1a00350, exe+19f84c0, exe+1a07be0, exe+1a2cfe0, exe+1c10fe0, exe+1c1b380) were not checked for a null test, so that is a lead, not a recipe.

**Keeping it, right for stereo (only if the cost of off is too high; not proven).** There is no single buffer to swap: each draw already has its own entry, and the mixing happens when the update side uses one entry for both eyes. The rule that is right for stereo is "drop an object only when **both** eyes' results say culled":
1. Hook `GPUCULL_BEGIN.call` (call at match+0x19, exe+dbc06). After the original returns, on the window thread, copy the entry at inst +0x7c8 into the mod's own store for the eye that entry belongs to: draw number (+0x1e0), flags (+0x1e8), table size (+0x1ec), box count (+0x1f0), the handle table (+0x200, size x 0x18 bytes) and the result bytes (+0x208, box count bytes). The entry read back at the begin of draw k is the one filled in draw k-2, so at a left eye's begin it is the left eye's result of the tick before. The engine clears the entry at the next begin, so it has to be copied here.
2. Hook `GPUCULL_TEST.call` (call at match+0xa, exe+194c666, to exe+194c6d0 `(rcx = snapshot, rdx = pointer to handle)`, returns the result byte in `al`). Do the same lookup in both of the mod's stores and return "culled" only when both say so: handle = index (low 32 bits) and generation (high 32 bits); culled when the store's flags have bit 1 clear, index is below the table size, table[index] generation matches, table[index] draw number equals the store's draw number, table[index] slot is below the box count, and result[slot] is not 0. If either store is missing or stale, return 0.
3. The lookups run on update worker threads while the window thread copies: swap whole stores under a lock or by pointer.
4. Also give the shader the widened frustum, or it will cull each eye's outer strip for nothing: at `GPUCULL_FRUSTUM.call` (call at match+0x20, exe+1c6c8a9) pass the same widened world to clip matrix the mod passes at `FRUSTUM_BUILD.call`. That the shader uses only the planes for its frustum test, and not the camera matrix as well, is not known.

Skipping the SSAO node in one eye is not a way out: it would also remove SSAO from that eye.

### Question 3: other state keyed off the last draw or the last tick

| State | Where | Moves | Stereo risk | Proven or assumed |
|---|---|---|---|---|
| GPU culling results | above | per draw, used per tick | objects blink | Proven statically |
| GPU culling handle clean-up | exe+1cd0840, from the SSAO node: freed handles are held back for two calls (two lists at inst +0xd8, index at inst +0x128) | per draw, so freed after one tick instead of two | none expected: results carry a generation number | Proven |
| Draw counter for results | exe+41814a8 | per draw | none: only an id | Proven |
| **Camera velocity pass** (the full-screen "velocity_matrix" pass, exe+1be3700): previous world to clip = **view data +0x960 (camera A) when packet byte +0x256 is 0, view data +0xab0 (camera B) when it is not** (packet vtable exe+293d7e0, slot 9 exe+1bd2be0 returns the byte, slot 8 exe+1bd2bd0 sets it) | `VELOCITY_CAM.prev` | reads the packet per draw | This settles the sixth pass's open point: the velocity pass does read view data A and B, which the mod already writes per eye. **Not traced: who sets packet +0x256.** If it is ever 1, the pass uses the camera of two ticks ago and the camera's motion vectors double for that draw. Log the byte for a few hundred draws while turning the camera | Reader proven. Meaning of the byte assumed ("the tick before was not drawn") |
| `CVelocityAccessory` +0x30 (`vmPrevW2P`) | slot 3 exe+178dce0 uploads the 4x4 at accessory +0x30 as the shader constant at index accessory +0x20; slot 9 exe+178de70 sets it to identity when the shader starts | per shader use | It is a previous **world to clip** (a camera matrix), not a per-object matrix. Who writes a real matrix into +0x30 was not found (no direct writer through the class; most likely written through the generic constant setter). Other render-side users of view data A and B: exe+1994120, exe+1be65b0, exe+1c4f340, exe+1c52f70, exe+1c53cd0 (not read) | Upload proven, writer not found |
| Per-object previous transforms (`mPrevL2W`, an array constant in one group with `mPrevW2P`, `mCurW2V`, `mPrevW2V`, table exe+2762610) | not traced to the function that fills it | | If objects keep their own previous matrix and shift it when drawn, the right eye would see no object motion. Run-time check from the sixth pass still stands: compare the velocity target of a moving character in the two draws of one tick | Not found |
| LOD choice, distance fade | `CULL_OBJECT`'s caller exe+194a720, from frame camera fields | per tick | none: both eyes get the same list | Proven for the model path |
| Meshlet LOD (`MeshletResolveLOD`, `MeshletInstanceCulling` shaders) | names only; no node of the game's graph was found using them | | not traced | Not found |

**About the rubber band feel.** Nothing in this pass moves the camera between the two draws or between ticks. The only camera-related find is packet byte +0x256 above. Two cheap run-time checks split the remaining causes: (1) Bilinear or FSR1 instead of DLSS for one run: if the feel stays, it is not temporal history at all; (2) log, per shown pair, the yaw of the game camera in the record and the tick number: a real rubber band shows as yaw steps that are not even (0, 2, 0, 2 or back steps) while the stick is held.

### New signatures (seventh pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `GPUCULL_UPDATE.call` | **The off switch.** App update calls the GpuCulling update exe+7e1ee0 `(rcx = object, rdx = app context, r8b = off request)`. Pass `r8b` = 1 to turn the GPU culling off for the tick | match exe+7e434c; call at match+0x7 goes to exe+7e1ee0 | `44 0F B6 C3 48 8B D6 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9` | Proven statically: one caller. That off costs little enough is not known |
| `GPUCULL_INST.glob` | Pointer to the game's GpuCulling object | match exe+7e4340; disp32 at match+0x3 resolves to exe+30f00d0 | `48 8B 0D ?? ?? ?? ?? 48 85 C9 74 0C 44 0F B6 C3` | Proven statically |
| `GPUCULL_ENABLE.glob` | The enable byte, where the update writes it (`setne` at match+0xc) | match exe+7e1f70; disp32 at match+0xf resolves to exe+2f609c0 | `41 0F B6 C2 45 84 C0 0F 45 C8 84 C9 0F 95 05` | Proven statically. Read it, don't write it |
| `GPUCULL_SNAPSHOT.glob` | The update side's copy of the last results (init function exe+7e19c0) | match exe+7e1c33; disp32 at match+0x3 resolves to exe+41415f0 | `48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? 48 89 15 ?? ?? ?? ?? 48 85 D2` | Proven statically |
| `GPUCULL_BEGIN.call` | Renderer begin (slot 28) calls the ring advance and read back exe+1cd0af0 `(rcx = object)` | match exe+dbbed; call at match+0x19 goes to exe+1cd0af0 | `4C 39 3D ?? ?? ?? ?? 74 15 44 38 3D ?? ?? ?? ?? 74 0C 48 8B 0D ?? ?? ?? ?? E8` | Proven statically |
| `GPUCULL_READBACK.body` | Second signature inside exe+1cd0af0 | match exe+1cd0b15; function start exe+1cd0af0 (match minus 0x25) | `44 8B 81 ?? ?? ?? ?? 49 BA AB AA AA AA AA AA AA AA` | Proven |
| `CULL_OBJECT.body` | The per-object culling function exe+194c400 | match exe+194c42d; function start exe+194c400 (match minus 0x2d) | `48 89 AC 24 ?? ?? ?? ?? 48 81 C1 ?? ?? ?? ?? 48 89 74 24 70` | Proven statically (read in full) |
| `GPUCULL_TEST.call` | Inside it: the result lookup exe+194c6d0 `(rcx = snapshot, rdx = pointer to handle)`, `al` = culled | match exe+194c65c; call at match+0xa goes to exe+194c6d0 | `48 8B D7 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 33 4D 85 E4` | Proven statically: one caller |
| `GPUCULL_REGISTER.body` | Update side: add an object's box to the tick's test list (exe+1cd10b0) | match exe+1cd10d5; function start exe+1cd10b0 (match minus 0x25) | `48 8D 54 24 20 C7 44 24 2C ?? ?? ?? ?? 48 8B C8` | Proven statically |
| `GPUCULL_CTX.glob` | SSAO node: the engine's pointer to the same object | match exe+1c6c7a4; disp32 at match+0x3 resolves to exe+30ea9e0 | `48 8B 35 ?? ?? ?? ?? F3 44 0F 10 1D ?? ?? ?? ?? F3 44 0F 10 15` | Proven statically |
| `SSAO_RN.body` | `CSSAORenderNode::Execute` exe+1c6c5d0 (node vtable exe+29652c0, slot 1), which carries the GPU culling pass | match exe+1c6c693; function start exe+1c6c5d0 (match minus 0xc3) | `48 89 BD ?? ?? ?? ?? C6 44 24 20 01 44 8B CB 4D 8B C7` | Class from its type info creator (exe+382ea0, `CTemplateSSAORenderNodeTypeInfo` slot 19) |
| `GPUCULL_FRUSTUM.call` | SSAO node: frustum for the GPU test, built from this draw's camera copy | match exe+1c6c889; call at match+0x20 goes to exe+1656770 | `44 8B 85 ?? ?? ?? ?? 41 D1 E8 41 80 E0 01 44 8D 4A 02 48 8D 95 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B BE` | Proven statically. That the shader culls against these planes is assumed |
| `GPUCULL_DISPATCH.call` | SSAO node calls the Hi-Z build and culling dispatch exe+1c6bd90 `(rcx = engine, rdx = scene depth texture)` | match exe+1c6cc83; call at match+0x6 goes to exe+1c6bd90 | `48 8B D0 49 8B CD E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 85 C0` | Proven statically: one caller |
| `GPUCULL_DRAWCOUNT.glob` | The per-draw counter stamped on results (`inc` here) | match exe+1c6cca5; disp32 at match+0x3 resolves to exe+41814a8 | `48 FF 05 ?? ?? ?? ?? 49 8B 04 24 B2 01 49 8B CC` | Proven statically |
| `VELOCITY_CAM.prev` | Camera velocity pass exe+1be3700: `mov edx, 0xab0; mov ecx, 0x960`, then picks by the packet's slot 9 | match exe+1be3940; function start exe+1be3700 (match minus 0x240) | `BA ?? ?? ?? ?? B9 ?? ?? ?? ?? 85 C0 41 0F 28 D9 0F 45 CA 48 8D 54 24 60` | Proven statically |
| `VELOCITY_ACC.upload` | `CVelocityAccessory` slot 3: uploads accessory +0x30 | match exe+178dcf4; function start exe+178dce0 (match minus 0x14) | `48 8B 7A 30 4C 8D 41 30 8B 59 70 48 8B F2` | Proven statically |

New RTTI rows in sigcheck: `ktgl::CVelocityAccessory` slot 3 (exe+178dce0) and slot 9 (exe+178de70).

### Still open, needs the game

- Whether exe+2f609c0 reads 1 at the main menu and in the first level, and whether the blinking stops with the switch.
- The cost of the switch in pair time.
- Who sets packet byte +0x256, and whether it is ever 1.
- Who fills `CVelocityAccessory` +0x30 and `mPrevL2W`.
- Whether the read back can run ahead of the GPU.

## Eighth pass (2026-11-25): fires, exposure and other state that moves between the two eye draws

Static reading only, same analysis copy, game not launched. "Proven" means read in the code. Nothing in this section has run. Steve's build 10 snapshots were looked at (`C:\VRLab\evidence\WoLongVR\2026-11-25\riga_20261125_085537_vrlab_snaps_*.jpg` on RigB).

**Short answer.**

1. **Fires and embers are simulated on the CPU, once per tick, on the update side. The draw does not step them.** What goes wrong is one step later: the picture of all effects (the "effect display list") is not tied to the packet. Each eye draw takes **the newest list there is at that moment**, and the update side is free to build the next tick's list between the left and the right draw. So one eye can show the fires of a newer tick than the other. On a PC where the GPU sets the pace (RigA) the update side's list build lands inside the pair almost every time. On RigB it mostly does not, which fits "not reproduced on RigB". Fix: a lock around the list build, held by the mod for the length of a pair.
2. **Auto exposure keeps one 1 x 1 history texture and steps it once per draw.** Each draw reads it at the start of the post effects and writes its own result back at the end. So the right eye starts from the left eye's result, the next left eye from the right eye's, and adaptation runs at twice the speed. Fix: one call-site hook that skips the write-back in the left eye. Both eyes then start from the same history and it steps once per tick.
3. Two more things step once per draw: **the volumetric fog history** (a pair of volumes swapped at the end of every draw) and **the hair simulation** (stepped from the view setup with the packet's time step). Both have a one-line fix.

About the snapshots: the eye with the bigger fire is not always the same one (081816: right eye bigger; 082145: left eye bigger; 082046: mixed). That fits "the two eyes show different ticks", not "one eye is drawn wrong". Whole-picture brightness differs by up to 9 of 255 in the centre (082000: left 103.3, right 93.6), which fits item 2.

Correction to the sixth pass: `CPostEffect3FunctorEyeAdaptation2` (vtable exe+29115c0) is the bloom chain plus exposure parameters (`BL2Bloom` textures). It holds no adaptation history. The history is the texture below.

### Question 1: particles and flames

**Where the simulation runs (proven).**
- `EffectUpdateWorker@CApplication` (vtable exe+27e3a88) runs the effect system on the update side, once per tick.
- The view commit (exe+19fc910, called from `FRAME_KICK`) calls exe+1bc5330 once per camera slot (`EFFLIST_BUILD.call`). It builds two `ktgl::CDX12EffectDisplayList` objects: begin (exe+15c2830), register every effect (exe+1cde350), end (exe+15c2ef0). The vertices are made here, with the game's one camera (begin copies it into the entry at +0xf0), so billboards face the game camera in both eyes. That is harmless.
- The draw is `COldEffectRenderNode::Execute` (exe+1c4c390, node vtable exe+2964df8, no RTTI on the node). It calls the effect draw exe+1bf5b00 for the full-size effects and, for the three low-resolution levels (`EffReduction`, half size and smaller), exe+1ba7200, exe+1ba3850 and exe+1ba7380, which call exe+1bf5b00 again. The effect draw ends in the list draw exe+15c31b0 (`EFFLIST_DRAW.call`).
- No time step is read on the draw side for effects. The only clock is the packet's shader time (view data +0x29c), the same for both draws. No per-draw random seed was found. So **a second draw of the same list does not advance anything.**

**The display list (proven).** One object per camera slot and kind, reused every tick, with a ring of entries.

| List offset | What |
|---|---|
| +0x40 | number of entries in the ring (from data, not read statically) |
| +0x44 | entry index of the last begin |
| +0x4c | entry index the draw uses. Written at begin when list +0x2dc is 0 (the game creates it with 0), else at end |
| +0x50 | entry array, 0x2a0 bytes an entry |
| +0x2f0, +0x2f8, +0x310 | per entry: container count, container pointers, flags |

| Entry offset | What |
|---|---|
| +0x00 | GPU vertex buffer |
| +0x08, +0x44 | CPU vertex data and count |
| **+0x18** | **state: 0 free, 1 being built, 2 built, 3 being drawn** |
| +0x1c bit 0 | vertex data not yet uploaded |
| +0xf0 | camera the list was built with |

| Step | Where | What |
|---|---|---|
| Begin, update side | exe+15c2830 | waits while the current entry is 1; next = (list +0x44 + 1) mod list +0x40; waits until that entry is **0 or 2** (so a built list that was never drawn is simply overwritten); state 1; list +0x44 = list +0x4c = next |
| End, update side | exe+15c2ef0 | state 2 |
| Draw, window thread | exe+15c31b0 | **entry = list +0x4c, read at draw time**; spins (yield loop) while it is 1; uploads the vertices once (bit 0); state 3 while drawing; **state 0 when done** |

Other draw-side readers use list +0x44 the same way (exe+1c4c390, exe+1bf5b00, exe+15c3500). The frame camera record only carries a pointer to the list (record +0x26f8, +0x2728 and up), not an entry number.

**What that does with two draws per packet.** The first draw leaves the entry free (0). The update side, which runs one to two ticks ahead of the render (second pass), can begin the next list at any time except while a list is in state 3, and state 3 only lasts for the list draw itself. If that begin falls between the left eye's effect draw and the right eye's, the right eye waits for the build and then draws the newer tick's effects. Assumed, not measured: that this is what Steve sees. It fits the snapshots (either eye can be "ahead") and it fits RigA only: there the update side starts its next tick the moment the render takes a packet, so its view commit lands a few milliseconds into the pair, every pair.

Also consumed by the first draw only, harmless as read: the vertex upload flag, and a lighting parameter block on each effect container (container +0xa0, applied with parameter id 0xffff9113 and then released at exe+1bf6dbc). The second draw keeps what the first applied.

**Check first (one launch, no change to the picture).** Hook the two begin call sites and count, per 5 seconds, how many begins happen between the start of the left `RENDER_EXEC` and the end of the right one. On RigB at Steve's settings this may be near 0. To make RigB behave like RigA, make it GPU bound (his eye size, DLSS off or a higher resolution). If the count is 0 on a GPU bound run and the fires still differ, this is not the cause: send it back.

**Fix (recommended): one lock around the list build.**
1. Hook `EFFLIST_BEGIN.call1` and `.call2` (both call exe+15c2830, `al` = 1 when the list was begun) and `EFFLIST_END.call1` and `.call2` (both call exe+15c2ef0). In the begin hook take the lock, call the original, and release it at once if it returned 0. In the end hook call the original, then release. Begin and end of one list are on the same thread, one after the other, in exe+1bc5330.
2. The window thread takes the same lock before the left `RENDER_EXEC` and releases it when the right eye's nodes are done (at the right eye's `RENDER_END`, before the end and present waits, or simply after the right `RENDER_EXEC` if that is easier to prove first).
3. Be fair to the update side: if a build is waiting for the lock when a pair is about to start, let it go first (a "waiting" counter the window thread checks before it takes the lock). Otherwise the build can starve, the update side stops, and the render runs out of packets.
4. The begin hook must block **before** it calls the original. Once the original has set state 1, the draw spins on it.

Both eyes then draw the same list. It may be one tick newer than the rest of the packet, which is what the game does anyway. Cost: the update side waits at the begin for the rest of the pair. When the GPU sets the pace it would wait at the packet queue anyway. At the start of a pair the window thread may wait for one list build. Measure the pair time on and off.

Not needed: zeroing a time step, skipping a node or swapping a buffer. Nothing in the effect draw steps the simulation.

### Question 2: eye adaptation

**The history (proven).** One texture, 1 x 1:
- The tone map context is the object at `[exe+30ea6f8]` (`TONEMAP_CTX.glob`). **Context +0x50 is the adapted luminance texture.** Getter exe+1592450, setter exe+19a1fc0 (reference counted).
- The app makes the texture at device reset (exe+19edcb0: a 1 x 1 texture, kept at view settings +0x440; the view settings object is `[view data +0x280]`). The view setup puts it into the context on every draw (`EXPO_SET.call`). For camera slots other than 0 it uses its own 1 x 1 textures at node +0x438 and up.
- `CPostEffectApplyRenderNode` (Execute exe+1c73dc0, worker exe+1c74ff0, node vtable exe+2965528) does three things with it on every draw, on the window thread:

| Step | Address | What |
|---|---|---|
| Read | exe+1c78a4c (`EXPO_INPUT.call`) and exe+1c79d3a | the history is given to the post effect as its adaptation input (texture name `texAdaptedLumKIDS`) |
| Reset | exe+1c78a66 | when bit 22 of node +0x2fc is set, the history is cleared first (camera cut) |
| **Write** | **exe+1c7a389 (`EXPO_WRITEBACK.call`)** | after the post effect has run: the post effect's `texAdaptedLumCur` is copied into the history with a full-screen draw. Skipped when the getter returns 0 or the same texture |

- The effect draw (exe+1bf5b00) also samples the same texture, so the brightness of fires follows it too.
- That the shader treats the input as "last frame's value" is taken from the names. The adaptation maths is in the shader and was not read. The parameters are `AdaptedRate`, `AdaptedTime`, `LightAdaptedScale`, `DarkAdaptedScale`, `MiddleGray`.

So today: left reads what the last right eye wrote, right reads what this left eye wrote. The two eyes are always one adaptation step apart, the step goes toward a different picture each time, and the history moves twice per tick.

**Fix (recommended): skip the write-back in the left eye.** Hook the call at `EXPO_WRITEBACK.call` (match +7, exe+1c7a390, a call to the getter exe+1592450 with `rcx` = context). While the left eye is being drawn return 0. Otherwise call the original. The code that follows tests for 0 and skips the copy.
- Left: reads history H, shows adapt(H, left picture), writes nothing.
- Right: reads the same H, shows adapt(H, right picture), writes it back.
- The eyes then differ only by one step's share of the difference between the two pictures, which is far below 1 of 255. Adaptation runs once per tick, at the game's own speed.
- It runs on the window thread while the node is recorded, so the mod's "which eye" flag can be read directly. If only one eye is drawn in a tick, let that draw write.
- If the tone still differs after this, the left eye can be made to use the right eye's exact value by drawing right first. Not needed as read.

**Per eye history, if ever wanted (not recommended).** The texture is 1 x 1, so a copy out and back with two 0x71 callbacks per eye is cheap (the D3D12 texture is behind `exe+d1f10(history, 0)`, then the fifth pass fields). But each eye would then settle on its own exposure, and a lasting brightness difference between the eyes is worse than what the hook above leaves.

### Question 3: other per-draw temporal state

| State | Where | Moves | Effect with two draws | Fix | Proven or assumed |
|---|---|---|---|---|---|
| **Volumetric fog history** | `CVolumetricFogScatterRenderNode::Execute` exe+19953f0 (node vtable exe+29353a0). Fog object at node +0xaa8 with three volume textures at +0x60, +0x68, +0x70. Blend amount: parameter `VolumetricFogTemporalFactor` | **+0x60 and +0x68 are swapped at the end of every draw** (`FOG_SWAP.site`, exe+1996dfd) | each eye blends with the other eye's fog of the same tick, and the fog settles twice as fast | After the left `RENDER_EXEC`, swap object +0x60 and +0x68 back on the window thread (find the node in `RENDER_NODE_RUN` by its vtable; node +0xaa8 is null until the first draw). The right eye then reads the same history as the left and writes the same target. One step per tick | Swap proven. Which of the two is read and which is written was not read; the swap back is right either way |
| **Hair simulation** (`ktgl::CHairManager` code, exe+16a6910) | view setup calls exe+1bd5220 `(view data, engine, xmm2 = view data +0x2a0)` (`HAIR_STEP.call`, exe+198f672) | **every draw**: steps = floor(dt x 60 + 0.5), each 1/60 s | hair and fur are simulated twice per tick (about 2.4 times too fast at 72 Hz) and the right eye is always one step ahead of the left | Hook the call. In the right eye pass `xmm2` = 0: floor(0.5) = 0 steps. Do not skip the call: it does other list work after the steps | Proven (the rounding helper exe+1fc8128 is floor). Which characters use it: not known |
| Packet time step, other draw-side readers | exe+1c3fec0, exe+1c40dd0 (previous shader time = time minus step, for a shader that wants last frame's animation), exe+1c55620 (light pass, compares the step with 0) | read only | none: same value in both draws | none. This is why the hair fix is at the call site and not "view data +0x2a0 = 0 for the whole right draw": that would also zero these | Proven |
| Sky ambient cube | `CSkyAmbientRenderNode::Execute` exe+19a4ca0 | renders a few cube faces per draw, counter kept between draws | refreshes twice as fast. Harmless | none | Proven for the counter |
| Volumetric cloud reprojection | targets named by `VCReprojection...RenderTargetObjectNameHash` (parameters of the sky ambient node's type, exe+381640), blend `VolumetricCloudReprojectionBlendWeightCurrentFrame` | not traced | likely the same kind of fault as the fog | First test: game option `volumetric_cloud` off (exe+4141f88) and compare the sky in a snapshot. If it matters, send it back | Not traced |
| SSR history, DOF history | sixth pass table | | Phase 1 has both off (Steve's log: SSR 1, DOF 1 = off) | none | |
| Light flicker | on the update side with the lights (not traced further) | per tick | none found on the draw side | | Not found |

### Recipe for the mod, in order of proof

1. Counter for begins inside a pair (question 1 check). Then the lock. Compare a snapshot of a fire, both eyes.
2. Exposure hook. Compare the centre brightness of both eyes in a few snapshots (today up to 9 of 255).
3. Fog swap back, hair step, each behind a switch, each measured.

### Still open, needs the game

- The ring size of the effect list (list +0x40) and how often a begin really falls inside a pair on RigA.
- The cost of the lock in pair time.
- Whether the fires match after the lock. If they still differ by more than a tick's worth, the next lead is the low-resolution effect path (exe+1ba7380, exe+1ba3850).
- Volumetric cloud history.

### New signatures (eighth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `EFFLIST_BUILD.call` | View commit calls the effect list build exe+1bc5330 `(rcx = frame camera record)`, once per camera slot per tick | match exe+19fe8bd; call at match+0x10 goes to exe+1bc5330 | `4D 8B CD 4D 8B C6 33 D2 49 8B 8C CD ?? ?? ?? ?? E8` | Proven statically. Callers: exe+19fc910 and exe+19f6d20 |
| `EFFLIST_BEGIN.call1` | **Lock here.** First list: call of begin exe+15c2830 `(rcx = list)`, `al` = 1 when begun | match exe+1bc589b; call at match+0x28 goes to exe+15c2830 | `48 8B 4D 80 4C 8B C6 48 8B 44 24 60 48 05 ?? ?? ?? ?? 4C 89 6C 24 20 48 85 C9 4C 8D 89 ?? ?? ?? ?? 48 8B CF 4C 0F 44 C8 E8` | Proven statically: begin has these two callers only |
| `EFFLIST_BEGIN.call2` | Second list: the same call | match exe+1bc5f3b; call at match+0x17 goes to exe+15c2830 | `4D 8D 8D ?? ?? ?? ?? 49 8B CE 4C 0F 44 C8 48 8B 45 80 48 89 44 24 20 E8` | Proven statically |
| `EFFLIST_END.call1` | **Unlock here.** First list: call of end exe+15c2ef0 | match exe+1bc5915; call at match+0xd goes to exe+15c2ef0 | `49 8B 4D 18 48 85 C9 74 21 49 8D 55 40 E8 ?? ?? ?? ?? 49 8B 4D 18 83 41 08 FF 75 06 48 8B 01 FF 50 18 49 C7 45 18 ?? ?? ?? ?? 8B 47 44` | Proven statically: end has these two callers only |
| `EFFLIST_END.call2` | Second list: the same call | match exe+1bc5fad; call at match+0xd goes to exe+15c2ef0 | `49 8B 4D 18 48 85 C9 74 21 49 8D 55 40 E8 ?? ?? ?? ?? 49 8B 4D 18 83 41 08 FF 75 06 48 8B 01 FF 50 18 49 C7 45 18 ?? ?? ?? ?? 41 8B 46 44` | Proven statically |
| `EFFLIST_BEGIN.body` | Inside begin: next entry = (list +0x44 + 1) mod list +0x40 | match exe+15c2895; function start exe+15c2830 (match minus 0x65) | `8B 47 44 33 D2 FF C0 F7 77 40 8B EA 48 69 DD` | Proven (read in full) |
| `EFFLIST_END.body` | Inside end: list +0x4c and state 2 | match exe+15c3183; function start exe+15c2ef0 (match minus 0x293) | `83 BE ?? ?? ?? ?? 01 C6 86 ?? ?? ?? ?? 01 44 89 7E 48 75 04` | Proven |
| `EFFLIST_DRAW.body` | The list draw exe+15c31b0: `mov r12d, [list+0x4c]`, the entry picked at draw time | match exe+15c31c7; function start exe+15c31b0 (match minus 0x17) | `44 8B 61 4C 4D 8B E9 48 8B F9 44 3B 61 40` | Proven (read in full) |
| `EFFLIST_DRAW.call` | Effect draw exe+1bf5b00 calls the list draw | match exe+1bf6e8e; call at match+0xa goes to exe+15c31b0 | `4C 89 74 24 28 48 89 44 24 20 E8 ?? ?? ?? ?? 48 8B 05` | Proven statically |
| `OLDEFFECT_RN.body` | `COldEffectRenderNode::Execute` exe+1c4c390 (node vtable exe+2964df8, slot 1) | match exe+1c4c3d6; function start exe+1c4c390 (match minus 0x46) | `4C 8B BA ?? ?? ?? ?? 0F B6 B9 ?? ?? ?? ?? 83 E7 7F 4C 89 7D 88` | Class from its type info creator (exe+371330) |
| `TONEMAP_CTX.glob` | Pointer to the tone map context. +0x50 = adapted luminance history texture | match exe+1c751e5; disp32 at match+0x3 resolves to exe+30ea6f8 | `48 8B 05 ?? ?? ?? ?? 48 89 85 ?? ?? ?? ?? F3 44 0F 10 48 18` | Proven statically |
| `EXPO_SET.call` | View setup sets context +0x50 for this draw (setter exe+19a1fc0, `rdx` = texture) | match exe+198f3eb; call at match+0xd goes to exe+19a1fc0 | `48 8B 4C 24 78 48 85 C9 74 08 48 8B D0 E8` | Proven statically |
| `EXPO_INPUT.call` | Post effect apply: the history read as the adaptation input | match exe+1c78a4c; call at match+0x7 goes to exe+1592450 | `48 8B 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B C0 41 8B D6 49 8B CC` | Proven statically |
| `EXPO_WRITEBACK.call` | **The exposure hook.** Post effect apply: getter call before `texAdaptedLumCur` is copied into the history. Return 0 to skip the copy | match exe+1c7a389; call at match+0x7 goes to exe+1592450 | `48 8B 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 48 3B F0` | Proven statically. That it cures the brightness difference is assumed |
| `POSTAPPLY.body` | Worker of `CPostEffectApplyRenderNode` (exe+1c74ff0), at the search for `texAdaptedLumCur` | match exe+1c7a24b; function start exe+1c74ff0 (match minus 0x525b) | `85 F6 74 2D 90 8B D3 49 8B CE E8 ?? ?? ?? ?? 48 85 C0` | Proven statically |
| `FOG_RN.body` | `CVolumetricFogScatterRenderNode::Execute` exe+19953f0: `mov r13, [node+0xaa8]`, the fog object | match exe+19960db; function start exe+19953f0 (match minus 0xceb) | `4C 8B AF ?? ?? ?? ?? 4D 85 ED 75 22 48 8B 97 ?? ?? ?? ?? 48 8B CE` | Class from its type info creator (exe+364c90) |
| `FOG_SWAP.site` | Same function: fog object +0x60 and +0x68 swapped | match exe+1996dfd | `49 8B 4E 60 49 8B 46 68 49 89 46 60 49 89 4E 68` | Proven statically. Do not patch it: swap back from outside |
| `HAIR_STEP.call` | View setup calls the hair step exe+1bd5220, `xmm2` = packet time step | match exe+198f65b; call at match+0x17 goes to exe+1bd5220 | `4C 8D 8D ?? ?? ?? ?? F3 41 0F 10 94 24 ?? ?? ?? ?? 49 8B D7 49 8B CC E8` | Proven statically: one caller |
| `HAIR_STEP.body` | Inside it: dt x 60 | match exe+1bd526f; function start exe+1bd5220 (match minus 0x4f) | `F3 44 0F 59 0D ?? ?? ?? ?? 0F 29 74 24 70 0F 29 7C 24 60` | Proven |

Render node Execute functions found on the way (node classes have no RTTI; each was found from its type info's creator, slot 19): old effect exe+1c4c390, post effect apply exe+1c73dc0, volumetric fog exe+19953f0, sky ambient exe+19a4ca0, light pass exe+1c55620, view exe+1c4f340, reflection (RLR) exe+1c63c50, merge RLR exe+1c66020 and exe+1c67740, fluid exe+19a5a90, grass displacement exe+1990d70, tree wind exe+1991140, compute skinning exe+1996fd0, simulation mesh update exe+1997030.

## Ninth pass (2026-11-26): which camera the effect draw uses

Static reading only, same analysis copy. Asked by the build thread after build 12: flames show no left/right shift (`evidence\WoLongVR\2026-11-26\fc0.jpg`).

**Answer: the effect draw uses the camera stored in the display list entry at build time (entry +0xf0), not the frame camera record.** Proven statically for the path `COldEffectRenderNode` exe+1c4c390 to exe+1bf5b00 to exe+15c31b0, and so also for the low-resolution paths, which call exe+1bf5b00 too.

- The list draw exe+15c31b0 and its two helpers (exe+15bc6f0, exe+15c3500) take an optional camera argument and fall back to entry +0xf0 when it is null. The call from exe+1bf5b00 (`EFFLIST_DRAW.call`) passes null. The other callers of exe+15c31b0 (exe+1bf7510, exe+15ab200) were not checked.
- Begin (exe+15c2830) fills entry +0xf0 with 0x150 bytes from the camera it is given by the build (exe+1bc5330). With the mod that is the head centre camera, so both eyes get it.
- The vertices are world space quads made on the update side. Only the camera in the entry places them on screen.

**Layout of entry +0xf0: a camera body, 0x150 bytes, the same as frame camera record +0x10 to +0x160.**

| Entry offset | Record offset | What |
|---|---|---|
| +0xf0, +0x100, +0x110 | +0x10, +0x20, +0x30 | eye, target, up |
| +0x120 | +0x40 | view as built |
| +0x160 | +0x80 | view used |
| +0x1a0 | +0xc0 | projection |
| +0x1e0 | +0x100 | world to clip |
| +0x220, +0x224, +0x228, +0x22c | +0x140 to +0x14c | near, far, FOV, aspect |
| +0x230 and up | +0x150 and up | roll, orthographic size, flags |

Entry +0x240 (0x60 bytes) is a second block copied at begin (from record +0x150 or +0x2650). Not read. Leave it.

**Two users of that block in the draw, and they read different fields:**
1. exe+15c3500 copies it into a local camera with exe+1607530, which then runs `CAM_UPDATE(local, 1, 1)`: view rebuilt from **eye, target, up** and a **symmetric** projection rebuilt from **near, far, FOV, aspect**. It also derives depth constants from near, far, FOV, aspect.
2. The shader setup calls (exe+15bc7e7, exe+15c392b) get the pointer to the raw block. Which fields they read was not traced. If they read the matrices, an off-centre eye lens works. If everything goes through the rebuilt local camera, effects can only have a symmetric lens.

**What to write per eye.** Before each eye's `RENDER_EXEC`, copy that eye's record +0x10 to +0x160 (0x150 bytes, as the mod wrote it for the eye, clean projection) over entry +0xf0, for every effect list of the tick. That sets eye, target, up, the matrices and the lens fields together, so both users agree. Do it while the eighth pass lock is held, so the entry can't be rebuilt in between. No restore is needed: begin rewrites it every tick.

Check after: the flame must shift between the eyes like the pole next to it. If it shifts but sits a little off toward the edge of the picture, the symmetric lens (user 1) is what places it: send that back.

**Path from the record to the list (why the probe read garbage).** The record does not hold the list. It holds a pointer to a small holder, and the holder's first field is the list:

- holder = `[record + 0x2728 + pass x 8]` for pass 0 to 3 (other kinds: +0x2788, +0x27e8, +0x2848; pass 4 and up: +0x26f8, +0x2758, +0x27b8, +0x2818). Getter exe+1bf5a60 `(view data, slot, pass, kind)`.
- **list = `[holder]`**. `[holder + 0x10]` is another object passed along to the draw.
- entry = `[list + 0x50] + [list + 0x4c] x 0x2a0`. Ring size `[list + 0x40]`.

Easier for the mod than walking the holders: it already hooks the two begin call sites (`EFFLIST_BEGIN.call1`, `.call2`), where `rcx` is the list. Keep the lists seen since the last pair (two per camera slot per tick) and patch entry `[list + 0x4c]` of each.

No new signatures.

## Tenth pass (2026-11-26): shadows and clouds per eye

Static reading only, same analysis copy. Asked by the build thread after build 13 (`evidence\WoLongVR\2026-11-26\shadow_crop.jpg`, `sky_crop.jpg`). Kept short. The shadow answer is a strong lead, not a proof. The cloud answer is partial.

### Question 1: shadows

**The cascades are not fitted per draw.** They are fitted on the update side, once per tick, from one camera. But the object that holds the result is shared and read at draw time, the same fault as the effect list (eighth pass).

- The game's shadow mapper is a game class on top of `ktgl::CCascadeShadowMapper` (plain cascades, not the light-space kind; vtable exe+29741d0, made in exe+1c1c580, one per view).
- Fit: task node `CKatanaEndRegisterLightAndBeginRegisterPrimitive3DViewTaskNode` (Execute exe+b3f70, a jump to exe+19fc470) calls exe+1bbc960 once per camera slot (`SHADOW_FIT.call`, `rcx` = frame camera record). That function builds the shadow cameras, copies a camera body into the mapper (mapper +0x240, exe+1c29a70) and calls the mapper's fit, vtable +0x48 = exe+1813d40 (`SHADOW_FIT.vcall`). The fit splits by near and far of that camera (mapper +0x370, +0x374) and writes the cascade results into the mapper (from mapper +0x8f0 on; the matrices at +0x5d0, +0x6d0 and up are made from them by exe+1814d90).
- Draw: the mapper's receive constants are set per draw by vtable slot 21, exe+1815750 (`SHADOW_RECV.body`). It reads the mapper's matrices and sizes (+0x6d0, +0x730, +0x770) as they are at that moment and multiplies them with the inverse of the view of the draw in progress (exe+1812530), so the lookup itself is right for each eye.
- So the fit uses the camera as the update side sees it (with the mod: the culling camera, head centre). The record's per-eye +0xc0 and +0x100 are not used for the fit. Nothing was found that fits or snaps per draw.

**What goes wrong (assumed):** the update side runs one to two ticks ahead and refits the mapper for a newer tick while the render is between the left and the right eye. The two eyes then use two different fits. No texel snapping was found in the fit, so every refit moves the shadow texels a little: the edges differ between the eyes and crawl with every head or camera move. That is also why they "change as I walk".

**Fix (recommended): put this step under the same lock as the effect lists.** Hook the node's Execute (sigcheck row `RTTI.ShadowFitNode.slot1`, exe+b3f70) or the call `SHADOW_FIT.call`: take the pair lock, call the original, release. The window thread already holds that lock for a pair, and lets a waiting update go first at pair start. Both eyes then see one fit. Check first, as with the effects: count how many of these calls fall inside a pair on a GPU bound run. If none do and the shadows still differ, send it back.

Not found, so not offered: a way to draw the shadow maps once per tick and reuse them. With one fit for both eyes the second draw of the maps gives the same picture, so it only costs time. That is a performance item for later.

If shadows still crawl with head motion after the lock (in both eyes together): that is the fit following the head centre camera without texel snapping. The cure would be to give exe+1bbc960 a steadier camera (for example the game's own camera instead of the head camera). The camera it builds the fit from was not traced to a field, so that needs another look.

### Question 2: clouds (partial)

- The pass: `CNatureSkyRenderNode` (Execute exe+19aa1d0, node vtable exe+2935d98). It calls exe+19a8550 (`CLOUD_TARGETS.call`), which looks up the cloud targets by name every draw (the `VCBayer...` and `VCReprojection...` names are this node's parameters) and clears them when clouds have just been switched on (node +0x200 bit 4), then the cloud draw exe+1bee390 (`CLOUD_DRAW.call`).
- **Camera (proven):** the cloud draw copies the frame camera record of its slot, then builds a second camera from that copy's body and runs `CAM_UPDATE(local, 1, 1)` (`CLOUD_CAM.call`). So it uses **eye, target, up** for the view and a **symmetric** lens rebuilt from **near, far, FOV, aspect**. The record's +0xc0 and +0x100 matrices are not what places the clouds. It also reads a block of 0xbb8 bytes made per tick on the update side (record +0x28f8).
- **History (proven as far as read):** there is one set of named targets, shared by both eyes. The shader has a previous world-to-clip (`g_mtPrevW2P`), a clip-to-world (`g_mtP2W`) and a Bayer position (`g_iBayerPosNum`): each draw renders part of the pixels and takes the rest from the history. **Not found:** where the Bayer position is stepped, where `g_mtPrevW2P` comes from, and any swap. So there is no "swap back" recipe like the fog.
- What that means with two draws: each eye re-projects a history the other eye wrote, with a previous camera that is not the camera that history was drawn from. The cloud detail gets smeared, in one eye more than the other.

**What to try, cheapest first:**
1. Game option `volumetric_cloud` off (exe+4141f88) for one snapshot, to confirm the sky difference is this pass.
2. Per eye history with the 0x71 callbacks around this node: hook `CLOUD_TARGETS.call` to learn the target pointers it returns (it fills the pointers passed in `r8`, `r9` and on the stack), copy the reprojection targets out after each eye and back before that eye's next draw. This is only right if each eye also sees every Bayer position, which needs the position counter. Find it at run time (log the cloud shader's constants), or send it back with the target list.
3. If the lens is the problem (clouds sit shifted against the scenery near the edges), that is the symmetric rebuild above and needs the FOV fields, not the matrices.

### New signatures (tenth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `SHADOW_FIT.call` | **Lock here.** Update side, once per camera slot per tick: call of exe+1bbc960 `(rcx = frame camera record)`, which builds the shadow cameras and fits the cascades | match exe+19fc869; call at match+0xf goes to exe+1bbc960 | `48 8B 8C C1 ?? ?? ?? ?? 89 54 24 20 48 8B D6 E8` | Proven statically: one caller (exe+19fc470). That the refit between the eyes is what Steve sees is assumed |
| `SHADOW_FIT.vcall` | Inside exe+1bbc960: `call [mapper vtable+0x48]` at match+6, the cascade fit exe+1813d40 | match exe+1bbe2df | `48 8B 0B 48 8B 01 FF 50 48 48 8D 7B 18 48 8B 47 08` | Proven statically |
| `SHADOW_RECV.body` | Mapper slot 21, exe+1815750: receive constants from the shared mapper, per draw | match exe+18164dc; function start exe+1815750 (match minus 0xd8c) | `45 8B C3 48 8D 55 B0 48 8B CE E8 ?? ?? ?? ?? 45 84 BE` | Proven statically |
| `CLOUD_TARGETS.call` | Nature sky node: call of exe+19a8550, which returns the cloud targets | match exe+19aa449; call at match+0xe goes to exe+19a8550 | `4C 8D 4D F0 4C 8D 45 F8 49 8B D5 49 8B CF E8` | Proven statically |
| `CLOUD_DRAW.call` | Nature sky node: call of the cloud draw exe+1bee390 `(view data, engine, slot)` | match exe+19aa524; call at match+0xe goes to exe+1bee390 | `48 89 44 24 20 44 8B C6 49 8B D5 49 8B CE E8` | Proven statically |
| `CLOUD_CAM.call` | Cloud draw: `CAM_UPDATE(local, 1, 1)`, the rebuilt cloud camera | match exe+1bee72e; call at match+0xe goes to exe+169b530 | `41 B0 01 41 0F B6 D0 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 41 0F 28 45 00` | Proven statically |

New RTTI row in sigcheck: `CKatanaEndRegisterLightAndBeginRegisterPrimitive3DViewTaskNode` slot 1 (exe+b3f70). Sigcheck: 167 of 167.

## Eleventh pass (2026-11-26): camera yaw and pitch, aiming

Static reading only, same analysis copy. For head aiming. Kept short. Questions 1 and 2 are answered. Question 3 (where the shot direction comes from) is only a lead.

Two different things carry "camera" in their name. `CCameraDataManager` (exe+31165e8, from WoLongFix, credit Lyall) holds parameter data such as the FOV. The live camera state is in the **game camera manager** below. No WoLongFix finding is used in this pass.

### Question 1: where yaw and pitch live

**The game camera manager** is the object at `[exe+3118b50]` (`CAM_MGR.glob`). It keeps a stack of camera modes: entries of 0x18 bytes, begin at manager +0xf0, end at manager +0xf8. **The current mode object is `[[manager+0xf8] - 8]`** (nothing is active when +0xf0 equals +0xf8). The camera update exe+e22be0 calls the current mode's update, vtable slot 3, once per tick (`CAM_MODE_UPDATE.site`, `rcx` = mode, `rdx` = update context).

Each mode is a class with RTTI. Vtable slot 7 returns the mode id:

| Mode | Class | Vtable | Id (slot 7) | Update (slot 3) |
|---|---|---|---|---|
| Lock-on | `CCameraModeLockOn` | exe+2800e50 | 1 | exe+4beae0 |
| Free (normal play) | `CCameraModeFree` | exe+2800d00 | 2 | exe+4c8980 |
| **Aim (ranged weapon)** | `CCameraModeAim` | exe+2825e70 | **5** | exe+4b5560 |
| Action | `CCameraModeAction` | exe+2825f00 | 7 | exe+4b4210 |
| (others: photo, menu, title, event) | | | 8 seen for one of them | |

All modes share: +0x10 and +0x20, two position vectors of the camera the mode outputs (eye and look-at; which is which was not checked).

**Angles, in radians, kept as state in the mode object (not rebuilt from a matrix each tick):**

| Mode | Yaw | Pitch | Where the stick and mouse are added |
|---|---|---|---|
| Free | **mode +0x164** | **mode +0x160** (clamped right after to limits kept in degrees at mode +0x17e and +0x182) | in the update exe+4c8980 at exe+4c94be (`FREE_INPUT.add`): `pitch += delta`, `yaw += delta`. Two more deltas are added to +0x168 and +0x16c (not identified, likely the auto-follow) |
| Aim | **mode +0x168** | **mode +0x16c** | exe+4b6860 (`AIM_INPUT.call`, called from the aim update). Pitch: `+0x16c += delta` at exe+4b72e6 (`AIM_INPUT.pitch`) |

How the delta is made (both modes, read in the aim one): the right stick through the game's input layer, plus the mouse (two integer counts at input device +0x450 and +0x454, from `exe+141e230([exe+413ab90])`), times the sensitivity settings (settings object `[[exe+412c538]+0xfe1df8]`: +0xe84 speed, +0xd60 and +0xd64 camera sensitivity X and Y, +0xe8c and +0xe90 invert X and Y). The deltas are added straight to the angles. No smoothing of the input was seen in these two functions.

**Two things that do override the angles, in the aim mode:**
- On entering aim (mode +0x1a0 set, counter +0x1a4 above 0), yaw and pitch are blended toward targets at mode +0x1b0 and +0x1b4 over +0x1a4 ticks (exe+4b55a6).
- When the aim mode has a target object (a local at `[rbp+0xd0]` in exe+4b6860, likely aim assist or a locked target), the stick does not turn the angles directly. It moves a **world aim point at mode +0x1c0** (x, y, z), and yaw and pitch are then rebuilt from the direction from mode +0x20 to that point (atan2 and asin at exe+4b707a). An offset written into the angles is lost on those ticks.

**Safe place to add a per-tick offset.** Hook the current mode's update (`CAM_MODE_UPDATE.site`, or the two RTTI slots `RTTI.CameraModeAim.slot3` and `RTTI.CameraModeFree.slot3`). **Before** calling the original, add the head's yaw and pitch change since the last tick to the mode's two angle fields (pick the fields by the mode's vtable). The game then treats it exactly like stick input of that tick: it clamps the pitch, moves the camera and keeps the result as its own state, so nothing fights back the next tick. Add changes, not absolute angles, so the stick still works on top.
- Sign and zero direction of yaw are not verified: add a small constant per tick once and watch which way the camera turns.
- For the aim mode's target case, the same change has to be applied to the aim point instead: rotate (mode +0x1c0 minus mode +0x20) by the yaw and pitch change and write it back. Check at run time whether that case happens at all with the bow and no lock-on (log whether +0x1c0 changes while the stick moves).
- On the tick the mode changes (free to aim), skip the offset for that tick: the entry blend above sets the angles.

### Question 2: is the player aiming a ranged weapon

**Current mode is `CCameraModeAim`.** Read `[[ [exe+3118b50] + 0xf8 ] - 8]` and compare its vtable pointer with exe+2825e70 (sigcheck prints it through the RTTI rows), or call slot 7 and test for 5. The game's own reticle code does exactly this test (`LayoutReticlePart` update exe+fad430 at exe+fad5fd: mode id 5). That one mode covers bow, crossbow and thrown items was not checked: there is one aim camera class and one `EcbAimCameraParam`, so it is assumed.

### Question 3: shot direction and the reticle (lead only)

- **Reticle:** the reticle layout (`ui::menu::LayoutReticlePart`, update exe+fad430) switches animations by state (fade, `status_hit`, `status_deadly`) and measures a distance to a target. No code was found in it that moves the reticle on screen. Assumed fixed at the screen centre.
- **Shot direction:** not traced to the projectile (`magic::CMagicObjectBullet`, vtable exe+2818f80). The aim mode keeps a world aim point (mode +0x1c0) and the camera angles, so the expected source is "from the camera through the screen centre", but that is not proven. Run-time check: with the offset from question 1 in place, turn only the head and shoot at a wall. If the arrow lands on the head-locked reticle, the shot follows the camera. If it lands where the camera pointed before the offset, send it back with that result.

### New signatures (eleventh pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `CAM_MGR.glob` | Pointer to the game camera manager. Mode stack at +0xf0 (begin) and +0xf8 (end), current mode = `[[+0xf8]-8]` | match exe+e23d5a; disp32 at match+0x3 resolves to exe+3118b50 | `48 8B 1D ?? ?? ?? ?? 0F B6 F9 48 8B 83 ?? ?? ?? ?? 48 39 83 ?? ?? ?? ?? 74 21` | Proven statically |
| `CAM_MODE_UPDATE.site` | Camera update exe+e22be0: `call [mode vtable+0x18]` at match+9, `rcx` = current mode, `rdx` = context | match exe+e2309b | `48 8B 03 49 8B D6 48 8B CB FF 50 18 84 C0` | Proven statically |
| `AIM_INPUT.call` | Aim mode update calls exe+4b6860 `(rcx = mode, rdx = context)`: stick and mouse into yaw +0x168 and pitch +0x16c | match exe+4b5662; call at match+0x6 goes to exe+4b6860 | `48 8B D7 48 8B CB E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 4C 8D 43 10` | Proven statically. Which is yaw and which is pitch is from the maths (atan2 of x and z, asin of y) |
| `AIM_INPUT.pitch` | Inside it: `addss xmm1, [mode+0x16c]`, the pitch add | match exe+4b72e6; function start exe+4b6860 (match minus 0xa86) | `F3 0F 58 8F ?? ?? ?? ?? F3 0F 11 8F ?? ?? ?? ?? EB 09 F3 44 0F 10 05` | Proven statically |
| `FREE_INPUT.add` | Free mode update exe+4c8980: `pitch (+0x160) += delta`, then yaw (+0x164) | match exe+4c94be; function start exe+4c8980 (match minus 0xb3e) | `F3 44 0F 58 8F ?? ?? ?? ?? F3 44 0F 11 8F ?? ?? ?? ?? F3 44 0F 58 87` | Proven statically. Pitch is the one that is clamped |

New RTTI rows in sigcheck: `CCameraModeAim` slot 3 (exe+4b5560) and slot 7 (exe+1752e0, returns 5), `CCameraModeFree` slot 3 (exe+4c8980) and slot 7 (exe+c38c0, returns 2), `menu::ui::LayoutReticlePart` slot 4 (exe+fad430). Sigcheck: 177 of 177.

## Twelfth pass (2026-11-28): shadow casters per cascade, and the baked shadow

Asked for as "eleventh pass", but that name is taken (camera yaw and pitch), so this is the twelfth. Static reading only, same analysis copy, nothing run. "Proven" means read in the code. Kept short.

**Short answer.** The casters of a cascade are not chosen with a frustum, and the main view's culling does not limit them. Each caster's box is tested against each cascade's light-space box. The straight line Steve sees is most likely not a caster problem at all: **the game has baked shadows for static scenery.** For the cascades named in a mask (frame camera record +0xe08) the view draw paints a baked "shadow tree" into the cascade's shadow map instead of drawing the static casters. A cliff shadow that is there in the first cascade and gone from the next one on is what a missing baked pass looks like. Why it would be missing in VR was not found statically: it needs the three-line probe at the end.

### 1. Who builds the caster volumes

- No `FRUSTUM_BUILD` caller builds cascade caster frustums. The fit (tenth pass, exe+1bbc960, mapper slot 9 exe+1813d40) leaves one record per cascade in the mapper: mapper +0x8f0 + cascade x 0xb0. Record +0x00 and +0x10 are the cascade's box in light space (min x, y, z and max x, y, z). The game class then overwrites these two with its own values kept at mapper +0x12b0 + cascade x 0x20 (mapper slot 10, exe+1ccbf20). Who fills +0x12b0 was not found (the `ShadowCascadeRect...` parameters are the likely source).
- After the fit, exe+1c1c510 (`CASTER_PICK.body`) asks the mapper (slot 14, exe+1ccc150) for a caster test function and stores it at **mapper +0x128**. For the game's mapper that is exe+1ccc3d0 (`CASTER_TEST.body`); the second mapper of the set gets exe+1ccc190. If no cascade was fitted (mapper +0xbc4 is 0) the pointer is null and nothing casts.
- exe+1bbbc40 (the "sub cameras at record +0x29e8" function of the first map) belongs to another system (exe+1ce5b90 and up) and is not the cascades. Not traced.

### 2. How a caster gets into a cascade

All on the update side, once per tick, in the model registration exe+194a720 (called per camera slot from exe+19491a0, with three per-object flags: main view, a second view flag, shadow).

| Step | Where | Uses | Limits shadows? |
|---|---|---|---|
| Main view verdict | `MODEL_REG.cull` (exe+194a7c6, `CULL_OBJECT` with the slot's record: frustum +0x25d0, occluders +0x2970, GPU result) | the record of the slot | **No.** When the object's shadow flag is set the function goes on even if this says "not visible" (exe+194a7ec to exe+194a7f4). Proven |
| Distance and LOD | exe+194a870 to exe+194aa40: distance from the record's frustum (exe+16b9d60 with record +0x25d0), LOD scale record +0x26d4 and +0x26d8, LOD pick exe+1bca9c0 (called once for the main parts and once with `edx` = 1 for the shadow parts) | main camera | **Yes, by distance.** If the shadow LOD pick returns no parts the object casts nothing. This follows the main camera, in a circle around it, not along a straight line |
| Cast or not | exe+194acb7: object flag (object +0x1d0 bit 0) or a distance test against a value at +0x204 | main camera | by distance, same remark |
| **Cascade test** | `CASTER_TEST.site` (exe+194adfc): `call [mapper+0x128]` with the caster's box. exe+1ccc3d0 loops over the cascades (count mapper +0x1330, only those with their bit in mapper +0xbc4) and calls exe+18138e0 for each (`CASTER_CASCADE.call`) | the cascade's light-space box and matrix (mapper +0xbe0 + cascade x 0x40) | The caster is taken when its box overlaps the cascade's box in x and y and starts before the cascade's far depth. Nothing on the light's side is cut off. Returns a bit mask of cascades |

So for a sun-like light a caster whose shadow falls into a cascade always overlaps that cascade in x and y. This test should not drop the cliff. No "visible last tick" flag was found.

### 3. The baked shadow (the likely cause)

In the view draw exe+1bf91b0 (called from `CViewRenderNode`, exe+1c4f340), shadow branch, per draw:

- `BAKED_SETUP.call` (exe+1bfac92): when the view settings allow it (bit 15 of settings +0x1c), a shadow tree shader exists (`ktgl::CShadowTreeShader`, vtable exe+216ade8) and the **record has baked data (record +0x25c8)**, the baked shadow is set up (exe+1ca19f0). It counts as on only when the shader's resource is loaded (shader +0x15a0, its +0x18 and +0x20 not null).
- Per cascade, `BAKED_CASCADE.site` (exe+1bfae74): `test [record+0xe08], cascade bit`. **Record +0xe08 is the mask of cascades that take the baked shadow.** It is copied into the record by exe+1a03370 with the other parameters (the parameter is `BakedShadowEnableCascadeNum`).
- For those cascades `BAKED_DRAW.call` (exe+1bfaf3d, exe+1ca1c60) builds the baked-to-cascade matrix from the cascade's matrix (mapper +0x5d0 + cascade x 0x40) and the baked data's own matrix (shader +0x15b0), and a full-screen draw writes the baked shadow into that cascade's map. No eye camera is used here.

Not proven: that static scenery is left out of those cascades' caster lists when the baked shadow is on. The registration keeps only bit 0 of the cascade mask in one place (exe+194ae03), which fits "static things go into the first cascade only", but that was not read to the end.

### Test hooks, one per step

| Test | How | What it tells |
|---|---|---|
| **Probe first** | Count hits per `RENDER_EXEC` of `BAKED_SETUP.call` and `BAKED_DRAW.call`, and log record +0xe08 and record +0x25c8 at `BAKED_SETUP.call` (`r15` = record there). Do it with VR off and VR on at the same spot | If the draw count is 0 in VR but not flat, a gate is closed in VR: the record has no baked data, or the shader resource is missing, or the settings bit is off. That names the cause |
| Baked off | Write record +0xe08 = 0 before the draw | If the line stays exactly as it is, the baked pass was already not running. If more shadow goes missing, it was running and the fault is elsewhere |
| Every caster into every cascade | Hook `CASTER_CASCADE.call` and return 1 | If the cliff's shadow comes back beyond the line, the cascade box (mapper +0x12b0) is wrong. Costly, test only |
| Main verdict off for shadows | Not needed: it does not gate them | |
| Distance and LOD | Already tried by the build thread (LOD from the flat lens). The shadow LOD pick is exe+1bca9c0 with `edx` = 1 | |

### New signatures (twelfth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `MODEL_REG.cull` | Model registration exe+194a720: the main view `CULL_OBJECT` call | match exe+194a7b7; call at match+0xf goes to exe+194c400 | `48 8D 45 C0 4C 8B CB 48 89 44 24 20 49 8B D4 E8` | Proven statically |
| `CASTER_TEST.site` | Model registration: `call [mapper+0x128]` at match+0xe, `rcx` = mapper, `rdx` = caster box, `r8` = out; returns the cascade mask | match exe+194adee | `4C 8D 45 C4 49 8B C9 48 8D 95 ?? ?? ?? ?? 41 FF 91 ?? ?? ?? ?? 44 8B F0 41 83 E6 01 49 83 7F 38 00` | Proven statically |
| `CASTER_PICK.body` | exe+1c1c510: stores the caster test in mapper +0x128 after the fit | match exe+1c1c522; function start exe+1c1c510 (match minus 0x12) | `8B 91 ?? ?? ?? ?? FF 50 70 8B 93 ?? ?? ?? ?? 48 8B CB 48 89 83` | Proven statically |
| `CASTER_TEST.body` | exe+1ccc3d0: the game's caster test, loop over the cascades | match exe+1ccc451; function start exe+1ccc3d0 (match minus 0x81) | `85 B7 ?? ?? ?? ?? 76 5C 8B CB 8B C3 48 C1 E0 06` | Proven (read in full) |
| `CASTER_CASCADE.call` | Inside it: call of exe+18138e0 `(rcx = cascade record, rdx = caster box, r8 = out, r9 = cascade matrix)`, `eax` = 1 when the caster is in the cascade | match exe+1ccc479; call at match+0x9 goes to exe+18138e0 | `F3 0F 11 44 24 20 49 8B D5 E8 ?? ?? ?? ?? 85 C0` | Proven (read in full) |
| `BAKED_SETUP.call` | View draw exe+1bf91b0: baked shadow set up (exe+1ca19f0), `r15` = frame camera record | match exe+1bfac8b; call at match+0x7 goes to exe+1ca19f0 | `48 8B 52 08 48 8B CB E8 ?? ?? ?? ?? 48 8B 83 ?? ?? ?? ?? 48 85 C0` | Proven statically |
| `BAKED_CASCADE.site` | Same function: `test [record+0xe08], cascade bit` | match exe+1bfae74 | `8B 95 ?? ?? ?? ?? 41 85 97 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 8B 85 ?? ?? ?? ?? 85 C0 74 17` | Proven statically |
| `BAKED_DRAW.call` | Same function: call of exe+1ca1c60, then the baked shadow is drawn into the cascade | match exe+1bfaf33; call at match+0xa goes to exe+1ca1c60 | `48 8D 95 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 90` | Proven statically. That this is what is missing in VR is assumed |

Sigcheck: 185 of 185.

## Thirteenth pass (2026-11-28): the cascade's depth range toward the light

Static reading only, same analysis copy, nothing run. "Proven" means read in the code. Kept short.

**Short answer.** The near bound toward the light is not set by the fit and not by the frustum. It is **the lowest depth of the caster boxes that were accepted for that cascade this tick**, collected into the cascade record while models are registered. And the cascade matrices are **not** made in the fit: they are made **at draw time**, in every `RENDER_EXEC`, from that shared record. So the plane that cuts the boulder is most likely a near bound that was read while the update side was still collecting casters for a newer tick (assumed, see below). Either way the fix asked for is simple: lower the near bound in a copy of the record at the one call that builds a cascade's matrix.

Correction to the tenth and twelfth pass: exe+1814d90 does not make the matrices. It lays out the cascade rectangles in the shadow map (exe+1814f20). The matrices at mapper +0x5d0, +0x6d0 and +0x870 are written by exe+1843120.

### Where z lives

Cascade record C = mapper +0x8f0 + cascade x 0xb0 (the "calc" object is mapper +0x8f0; cascade count calc +0x2d0 = mapper +0xbc0; camera pointer calc +0x2e0).

| Record offset | What | Written by |
|---|---|---|
| +0x00, +0x04, +0x08 | cascade box min x, y, z in light space | the fit (exe+183ce60), then overwritten for x, y, z, w by the game's copy from mapper +0x12b0 (slot 10, exe+1ccbf20) |
| +0x10, +0x14, +0x18 | cascade box max x, y, z. **+0x18 is the far depth** | same |
| **+0x20, +0x24, +0x28** | **min x, y, z of the accepted caster boxes. +0x28 is the near bound toward the light** | exe+1813760 (`CASTER_BOUNDS.body`), from the caster test exe+18138e0, one atomic "keep the smaller" per caster, on the update side while models are registered |
| +0x30, +0x34, +0x38 | max x, y, z of the accepted caster boxes | same |
| +0x40 | set by the fit (meaning not read) | exe+183ce60 |
| **+0x44** | **1 once any caster was accepted** | exe+18138e0 (`xchg`) |
| +0x48 | a mode switch for the matrix builder | |
| +0x60 | passed to the caster box transform | |

The caster test takes a lower limit for a caster's min z as an argument, and the game passes minus FLT_MAX, so nothing is cut there (twelfth pass stands).

### Where the matrices are made

Per draw, on the window thread: view draw exe+1bf91b0, shadow branch, calls exe+1ccbfd0 (`CASCADE_MTX_STEP.body`), which calls exe+1cce940, which calls **exe+1843120** `(rcx = calc, rdx = mapper +0x5d0, r8 = mapper +0x6d0, r9 = mapper +0x870)` (`CASCADE_MATRIX.call`). That loops over the cascades and calls **exe+183d200** for each (`CASCADE_MATRIX.each`): `rcx` = cascade record, `rdx` = this cascade's output at +0x5d0, `r8` = the cascade's light matrix (calc +0x2f0 + cascade x 0x40), `r9` = its entry at +0x870, stack = camera.

What exe+183d200 takes from the record when +0x44 is not 0 (exe+183d301):
- **near = record +0x28** (the casters' min z, used as it is)
- far = the smaller of record +0x18 and +0x38, but not less than near
- x from max(+0x00, +0x20) to min(+0x10, +0x30), y the same way: the cascade box cut down to the casters

When +0x44 is 0 it falls back to the box itself or to the camera.

The receive constants (`SHADOW_RECV.body`) and the baked shadow pass read the matrices this step wrote, so whatever is changed here is used the same way by the map and by the lookup.

### Why a plane can cut a caster (assumed)

The record is shared between the two threads. The update side refits it and then fills +0x20 to +0x38 caster by caster, over the whole registration of a tick. The window thread reads it whenever a draw reaches the shadow branch. If that read falls into a tick whose registration is not finished, +0x28 only covers the casters seen so far and everything nearer to the light is clipped by the near plane. The pair lock of the tenth pass covers the fit call only, not the registration after it. With two draws per tick the second eye reads later, so this would show in VR and not flat. Not proven: where +0x20 to +0x44 are reset each tick was not found, and the look-down case may add to it. A cheap check: log record +0x28 of each cascade at `CASCADE_MATRIX.each` for both eyes while standing still. If it differs between the eyes or jumps from pair to pair, this is it.

### Hook to lower the near bound

Hook `CASCADE_MATRIX.each` (the call at match +0xe, exe+1843188). In the hook copy the 0xb0 bytes of the record to a local, then in the copy:
- `+0x28 = +0x28 minus an extra depth` (start with something large, such as 100 world units, as a test),
- if +0x44 is 0, leave it alone (the fallback path has no caster bounds to extend),

and call the original with `rcx` = the copy. Nothing shared is written, the map and the lookup stay in step because both use the matrix this call produces, and the next draw starts from the game's record again. The cost is depth precision in the shadow map: if shadow acne or peter-panning shows, lower the extra depth.

Calling exe+1843120 again is safe in the same sense (it only reads the records and writes the three outputs), but it is not needed.

A fix at the cause instead of the symptom would be to hold the casters' bounds steady for a pair (keep the lowest +0x28 seen for each cascade over the last tick or two and use that in the copy). Same hook.

### Depth clamp

Not traced. The shadow map's raster state is set in the mapper's begin (game slot 16, exe+1ccc820 into exe+1ccc9c0) and was not decoded. The test above answers it in practice: if lowering +0x28 removes the cut, the clip is the near plane and there is no depth clamp. If it does not, send it back.

### New signatures (thirteenth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `CASCADE_MTX_STEP.body` | Game mapper step exe+1ccbfd0, called from the view draw: builds the cascade matrices per draw | match exe+1ccc017; function start exe+1ccbfd0 (match minus 0x47) | `48 8D 83 ?? ?? ?? ?? 48 8D 93 ?? ?? ?? ?? 48 89 44 24 28 48 89 54 24 20` | Proven statically: one caller (exe+1bf91b0) |
| `CASCADE_MATRIX.call` | exe+1cce940 calls exe+1843120 `(calc, +0x5d0, +0x6d0, +0x870)` | match exe+1cce979; call at match+0xb goes to exe+1843120 | `48 8B D3 48 89 5C 24 70 49 8B CD E8` | Proven statically |
| `CASCADE_MATRIX.each` | **The hook.** exe+1843120 calls exe+183d200 once per cascade, `rcx` = cascade record | match exe+184317a; call at match+0xe goes to exe+183d200 | `48 8D 14 31 49 69 CA ?? ?? ?? ?? 48 03 CB E8 ?? ?? ?? ?? FF C7` | Proven statically. That lowering +0x28 removes the cut is assumed |
| `CASTER_BOUNDS.body` | exe+1813760: keeps the smallest caster min in record +0x20, +0x24, +0x28 | match exe+181376c; function start exe+1813760 (match minus 0xc) | `F0 44 0F B1 09 89 44 24 08 F3 0F 10 44 24 08` | Proven statically |

Sigcheck: 189 of 189.

## Fourteenth pass (2026-11-29): the shadow cache, static casters and two draws per tick

Static reading only, same analysis copy, nothing run. "Proven" means read in the code. Asked in `FABLE_Q14.md`, including the RigB evidence added at 11:20 (the gone state is sticky, one single draw per tick heals it, static casters are what disappears).

**Short answer.** The state exists and it is on the draw side. The game keeps a **shadow cache**: static scenery is drawn into a cascade's shadow map only in a "Freeze" pass, and that pass runs only when the cascade has moved out of the volume it was frozen for. Moving things (the character) are drawn every draw in a "Normal" pass on top of the frozen picture. The cache's bookkeeping is one global block per view slot, **stepped once per draw, with at most one cascade frozen again per draw and one more queued for "the next draw"**. So the engine assumes one draw per tick. The boulder is a static caster and the character is a moving one, which is exactly what RigB shows. Which single step goes wrong on the second draw of a tick was **not** proven statically. The fix asked for does not need it: let only the first draw of a tick freeze, with the engine's own "not this draw" flag (`SHADOW_CACHE.entry`, below).

Correction to the twelfth pass: mapper slot 14 (exe+1ccc150) returns exe+1ccc3d0 for every mapper. And `CASCADE_MTX_STEP.body` (exe+1ccbfd0, thirteenth pass) is more than the matrices: it is the cache step described here.

### Question 1: what decides the ground shadow near the player

Not a second mapper, not a character map, not contact or capsule shadows. It is the same cascades, drawn in two layers. All in the view draw exe+1bf91b0, in the branch taken when record +0xd88 is 0 or 9 to 11 (the branch `CASCADE_MATRIX.each` sits in, so it is the live one).

| Step, per draw | Where | What it does |
|---|---|---|
| Load | exe+1bfb88f | `slot = exe+413e540 + view slot x 0x560` (`SHADOW_CACHE.slot`). The cached matrices are copied into the mapper (exe+1ccdfd0), mapper +0x129c = slot +0x554, mapper +0xd54 = slot +0x550 (or all cascades when four values at mapper +0xd88 changed, exe+1c1d500) |
| Game callback | exe+1bfb912, calls exe+7e1240 (`FREEZE_CB.body`) | If the game's "redraw everything" byte is set (`FREEZE_OBJ.glob`, object +0x20) every cache entry is marked invalid and the byte is cleared |
| **Cache step** | `SHADOW_CACHE.step`, exe+1ccbfd0, into exe+1cce940 (`SHADOW_CACHE.decide`) | Builds this draw's cascade matrices (exe+1843120), then for each cascade, last to first, calls exe+1ccec70 (`SHADOW_CACHE.entry`): is this draw's cascade still inside the frozen volume (exe+1ccf0e0)? If yes, the **frozen matrices replace this draw's**. If no, a new larger volume is made and the cascade is frozen again. **Only one cascade is frozen again per draw**: the others are put off, and the nearest one put off is remembered in mapper +0x129c for the next draw. Result: mapper +0xd50 = cascades to freeze now, +0xd38 = cascades that get a Normal pass now |
| Freeze passes | `FREEZE_DRAW.call`, debug name "Freeze [n]" | For each cascade in +0xd50: draws **record list 0xf + cascade** (static casters), then saves the result in the frozen texture (exe+1ccd9f0, texture pointer at exe+30eaab0). After it, bit n of mapper +0xd54 = "something was drawn" (exe+1c1d4a0) |
| Normal passes | `NORMAL_DRAW.call`, debug name "Normal [n]" | For each cascade in +0xd38: draws **record list 2 + cascade** (moving casters) on top of the frozen picture |
| Store | exe+1bfb932, exe+1bfbf29 | slot +0x554 = mapper +0x129c, slot +0x550 = mapper +0xd54 |

Who is static: the model register exe+192dcf0 sets a flag (context +0x1854) from the model's own bit (model +0x40 bit 0) and two game flags (`STATIC_CASTER.flagA`, `.flagB`). In the registration exe+194a720 (`STATIC_CASTER.list`) a caster with that flag goes to list 0xf + cascade, without it to list 2 + cascade. **A static caster is never in a Normal pass.** If a cascade's frozen picture is wrong, its static shadows stay wrong until that cascade is frozen again, which only happens when the camera has moved far enough, on a full reset, or when the game sets its byte. That is "sticky", and "a later position change can trigger it".

The ring: each cascade has its own frozen picture, so one cascade can have the boulder while its neighbour has not. The edge Steve sees is the edge between two cascades (assumed, fits both "the ring erases" and "only the ring draws").

### Question 2: what state, and what two draws do to it

Cache state, all read and written on the window thread during the draw. Nothing on the update side reads it (the only code that touches exe+413e540 is the view draw).

| Where | What |
|---|---|
| slot +0x000 + cascade x 0x150 | one cache entry per cascade: +0x00 frozen cascade matrix, +0x40 its light matrix, +0x80 and +0x90 its rectangle values, +0xa0 the frozen volume used for the "still inside" test, **+0x140 countdown in draws** (far cascades skip their Normal pass while it runs), **+0x144 invalid, freeze again** |
| slot +0x540 | four values compared with mapper +0xd88 each draw |
| **slot +0x550** | mask: this cascade's frozen picture has something in it |
| **slot +0x554** | **the cascade queued for the next draw**, or -1 |
| mapper +0x22c, +0x230 | cascade masks of the record being drawn and of the newest fit. If they differ the whole cache is reset and frozen again (exe+1ccbfd0) |
| frozen texture, exe+30eaab0 | the pictures themselves, one texture, made by the game's `FreezeShadowMap` object (4096 square at start, resized from record +0xe04 in `RTTI.ViewSettingRN.slot1`) |
| `FREEZE_OBJ.glob` +0x20 | the game's "redraw everything" byte. Set by game events (time of day, weather, level events, resize). Cleared by the callback in the next draw |

With two draws per tick the block is stepped twice per tick: the countdowns run twice as fast, and a cascade put off in the left eye's draw is frozen in the right eye's draw of the same tick instead of in the next tick's draw. Every freeze that the flat game does in "the next frame" lands on a second draw. That matches RigB: about one stop in three goes wrong, and one draw per tick never does. **Not proven:** why a freeze done in a second draw comes out without the boulder. Read and ruled out: the list draw exe+1bd2450 does not use up or mark the list, and the update side does not read the cache state. Not read: the copy into the frozen texture (exe+1ccd9f0) and the mapper's begin (exe+1ccc9c0), where a "once per frame" guard could sit.

Why one single draw heals, without anyone moving (assumed): any draw that freezes the bad cascade again from a first draw repairs it. Switching the camera or the draw count changes the matrices or the masks for one draw, which forces that.

### Question 3: the hook

**Fix to try first: no freeze in the second draw of a tick.** Hook the call `SHADOW_CACHE.entry` (exe+1cceaa2, target exe+1ccec70). Its arguments: `rcx` this draw's cascade matrix, `rdx` light matrix, `r8` rectangle values, `r9` cache entry, fifth (stack) the cache settings, **sixth (stack, int) flags**. In the mod's wrapper: on the first draw of a tick pass everything through. On the second draw call the original with `flags | 6`. Bit 2 (value 4) is the engine's own "another cascade has the turn, do not freeze this one now": the cascade keeps its frozen picture and matrices for this draw. Bit 1 (value 2) skips the "invalid" test, so an invalid entry is left for the next first draw instead of being frozen here. Nothing else is written, so the state stays the engine's own. Every freeze then happens on a first draw, as with one draw per tick. Cost: a cascade that needs a new volume waits at most one more draw, which the engine does anyway.

**Heal and cross-check, no code hook:** write 1 to the byte at `[FREEZE_OBJ.glob] + 0x20` before the first draw of a tick (the pointer is null until the game has made the object). The next draw freezes every cascade again. With the fix on, one pulse must bring the boulder's shadow back and it must stay back over 20 stops. Writing it before every pair is "cache off" (every static caster redrawn in every cascade each tick): right picture if first-draw freezes are good, but a GPU cost, so a test, not the fix.

**Read-only probe if the fix does not hold** (one launch): per draw, with the eye, log slot +0x550, slot +0x554, each entry's +0x140 and +0x144, mapper +0xd50 and +0xd38 after `SHADOW_CACHE.step` returns (`rcx` there is the mapper; for view slot 0 the slot is at `SHADOW_CACHE.slot`), and the value `FREEZE_DRAW.call` returns (items drawn; the cascade number is the sixth argument). Gone against right tells which it is: a freeze that drew few or no items (list), a +0x550 bit that is 0 while the picture is fine (flag), or a freeze that drew everything and still shows nothing (the copy, send that back).

Keep the build 28 to 31 switches off while testing (near bound lowered, range hold, every caster in every cascade): `CASCADE_MATRIX.each` feeds the "still inside" test, so changing its input changes when cascades are frozen again.

For later, performance: with the fix the second draw's Freeze passes are gone. The Normal passes of the second draw repeat the first draw's work for the same tick and could be skipped the same way (clear mapper +0xd38 after the step). Not for build 1.

### New signatures (fourteenth pass)

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `SHADOW_CACHE.entry` | **The hook.** exe+1cce940 calls exe+1ccec70 once per cascade; sixth argument = flags, `| 6` = do not freeze now | match exe+1ccea96; call at match+0xc goes to exe+1ccec70 | `89 5C 24 28 4D 8B C4 48 89 44 24 20 E8` | Proven (both functions read in full). That it removes the fault is assumed |
| `SHADOW_CACHE.decide` | exe+1cce940: loop over the cascades, one freeze per draw, queued cascade | match exe+1cce9c2; function start exe+1cce940 (match minus 0x82) | `41 38 B7 ?? ?? ?? ?? 75 07 45 89 87 ?? ?? ?? ?? 41 8B BD ?? ?? ?? ?? 33 DB` | Proven |
| `SHADOW_CACHE.step` | View draw: call of exe+1ccbfd0 `(rcx = mapper)`, the cache step | match exe+1bfb925; call at match+0x8 goes to exe+1ccbfd0 | `48 8B CF FF D0 48 8B CF E8 ?? ?? ?? ?? 8B 87 ?? ?? ?? ?? 89 83` | Proven |
| `SHADOW_CACHE.slot` | View draw: `lea rax, [exe+413e540]`, the cache state, 0x560 bytes per view slot | match exe+1bfb897; disp32 at match+0xa, instruction ends at match+0xe, resolves to exe+413e540 | `48 69 D8 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 03 D8 48 89 9D` | Proven. Field meanings as in the table |
| `FREEZE_DRAW.call` | View draw: draws the static caster list of one cascade into its frozen picture; `eax` = items drawn | match exe+1bfbc73; call at match+0xa goes to exe+1bd2450 | `48 8B 95 ?? ?? ?? ?? 48 8B CE E8 ?? ?? ?? ?? 8B D8 44 89 B7 ?? ?? ?? ?? 85 C0` | Proven |
| `NORMAL_DRAW.call` | View draw: draws the moving caster list of one cascade | match exe+1bfbebf; call at match+0xa goes to exe+1bd2450 | `48 8B 95 ?? ?? ?? ?? 48 8B CE E8 ?? ?? ?? ?? 8B D8 44 89 B7 ?? ?? ?? ?? 48 8B 8D` | Proven |
| `FREEZE_OBJ.glob` | Pointer to the game's `FreezeShadowMap` object (exe+30ef7b8). Object +0x20 = redraw everything, +0x00 = frozen texture | match exe+7e45ee; disp32 at match+0x3, instruction ends at match+0x7, resolves to exe+30ef7b8 | `48 8B 05 ?? ?? ?? ?? 48 85 C0 74 13 44 38 60 20` | Proven |
| `FREEZE_CB.body` | exe+7e1240: game callback before the cache step `(rcx = mapper, rdx = FreezeShadowMap)` | match exe+7e1244; function start exe+7e1240 (match minus 0x4) | `80 7A 20 00 4C 8B CA 4C 8B C1 74 2C 48 81 C1` | Proven |
| `STATIC_CASTER.flagA` | Model register exe+192dcf0: `cmp byte [exe+2f60991], 0`, part of the static or moving choice | match exe+192ec2f; disp32 at match+0x2, instruction ends at match+0x7, resolves to exe+2f60991 | `80 3D ?? ?? ?? ?? 00 74 0C 41 80 BD ?? ?? ?? ?? 00 40 0F 94 C7` | Proven. What model +0x244 and the model's virtual +0x1a0 mean was not read |
| `STATIC_CASTER.flagB` | Same function: `cmp byte [exe+30ea633], 0` | match exe+192ec59; disp32 at match+0x2, instruction ends at match+0x7, resolves to exe+30ea633 | `80 3D ?? ?? ?? ?? 00 B9 ?? ?? ?? ?? 0F 45 F9 EB 02 33 C9 40 88 BD` | Proven |
| `STATIC_CASTER.list` | Registration exe+194a720: `cmp byte [ctx+0x1854], 0`. Set: list 0xf + cascade (frozen). Clear: list 2 + cascade | match exe+194b4b7 | `80 B8 ?? ?? ?? ?? 00 74 40 48 8B 07 F3 0F 10 80` | Proven |

Still open: who fills the caster pick boxes at mapper +0x12b0 (not found again, written through a pointer), and the frozen texture copy (exe+1ccd9f0).

Sigcheck: 200 of 200.

## Fifteenth pass (2026-12-14): 90 Hz flings the character (CMoveInteract)

Full answer: `re/q15_tickrate/ANSWER.md`. The interaction slide divides by the time left with only a `<= 0` stop; at 72/90 Hz the
frame step (60/rate) is not exact in binary and the sum can stop a hair short. Run-time check: lab build 105 (RE_NOTES 2026-12-15).

| Name | What it is | Address | Signature | Proven or assumed |
|---|---|---|---|---|
| `MOVEINTERACT_UPDATE.body` | `character::CMoveInteract` update: per tick `(target - pos) / (duration - elapsed) * step`, then `elapsed += step` | match exe+6a5227, function exe+6a5140 | `F3 41 0F 10 71 40 F3 41 0F 5C 71 44 0F 2F FE 0F 83 ?? ?? ?? ??` | Verified live (lab 105): flag rest uses it, duration 30 frames, step 0.666666687 at 90 Hz |
| `MOVEINTERACT_UPDATE.elapsed` | `elapsed += step` in the same function | match exe+6a546f | `F3 0F 10 6E 08 48 8B 44 24 60 F3 0F 58 68 44 F3 0F 11 68 44` | Static |
| `MOVEINTERACT_UPDATE.call` | The one call site (move type 10); hooked at match+0x20 (exe+726a40), rcx object, rdx timestep {ctx, step, step2}, r8 character | match exe+726a20 | `48 83 F9 0A 75 ?? 48 8D 1D ?? ?? ?? ?? 48 89 5D 10 48 8D 05 ?? ?? ?? ?? 48 89 45 10 48 8D 4D 10 E8 ?? ?? ?? ??` | Verified live (lab 105 call-site hook) |
| `MOVEINTERACT_DATA.call` | Getter exe+55ad90 for the interaction data (character +0x1a0 / pending +0x460, flag +0x5a9); data +0x28/+0x29 active, +0x2c yaw, +0x30 target, +0x40 duration, +0x44 elapsed | match exe+6a5197 | `33 C0 48 89 44 24 60 48 89 44 24 68 48 8D 54 24 60 48 8B CF E8 ?? ?? ?? ?? 90 33 C0 48 89 45 90 48 89 45 98 48 8D 55 90 48 8B CF E8` | Offsets verified live (+0x28/+0x29 = 1/1, +0x40 = 30, +0x44 counts up) |
| `MOVE_TIMESTEP.build` | Builds the move timestep (frame context +0x14 = dt*60) | match exe+6dd050, function exe+6dcff0 | `48 8B 12 48 8B 02 49 8B 0E F3 0F 10 81 ?? ?? ?? ?? F3 0F 58 40 14 48 89 55 C0` | Unit verified live: step 0.666666687 at 90, 0.833333313 at 72 (frames) |
| `LADDER_UPDATE.rung` | `CMoveInteractLadder` update (rung snap), not rate sensitive | match exe+6a5ac3, function exe+6a5550 | `0F 28 F7 F3 41 0F 5C B6 ?? ?? ?? ?? 0F 28 C6 F3 0F 10 15 ?? ?? ?? ?? F3 0F 5E C2 F3 0F 2C C0` | Static |

## Checking the signatures

On RigB:

```powershell
py -3.12 C:\VRLab\games\WoLongVR\tools\sigcheck.py
```

It scans the analysis copy in `re\` by default (pass another path as the first argument), every executable section by its flags, and prints the match count per signature. Expected last line: `RESULT: 200 of 200 rows pass (every signature matches exactly once)`. Pointing it at the Steam exe gives 0 matches, because `.text` is encrypted there. After a game patch: make a new analysis copy with Steamless, run the check, and send any row that is not 1 back to Fable.
