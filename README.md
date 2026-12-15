# Wo Long VR: Wo Long: Fallen Dynasty in VR

![Wo Long VR](docs/cover.jpg)

True stereo VR for Wo Long: Fallen Dynasty. Both eyes are drawn by the game from the same moment, so the world is solid 3D around you. You play in third person with a gamepad, seated, and the world stays level around you. There are no motion controls. DLSS works in both eyes. For more speed, Rebuilt Stereo draws one eye each frame and rebuilds the other from its depth: about 45 % less work per frame, close to twice the frame rate headroom.

**Download:** see [Releases](../../releases).

**Support:** Wo Long VR is free. If you enjoy it, you can [buy me a coffee](https://buymeacoffee.com/scubasteve2365).

## What you need

- The Steam version of Wo Long: Fallen Dynasty (game version 1.305, WoLong.exe 1.0.26.0)
- A PC VR headset with a 64-bit OpenXR runtime. Two have been tested:
  - SteamVR, set as your OpenXR runtime (SteamVR settings, OpenXR). Tested on a Pimax.
  - Virtual Desktop's VDXR, for headsets like the Meta Quest 3
- An Xbox style gamepad
- For DLSS in both eyes, an NVIDIA RTX card

The mod is for offline single player only. It blocks the game's online features while VR runs.

## Install

1. Unzip the release anywhere. Keep `Install Wo Long VR.bat` and the `files` folder together.
2. Double click `Install Wo Long VR.bat` and type 1. It finds the game through Steam and checks every file it copies.
3. Start SteamVR or connect Virtual Desktop, then start the game from Steam. VR starts by itself.

To uninstall, run the same bat file and type 2. If the bat cannot find the game, run it from a command prompt with the game folder in double quotes after its name.

The mod loads as `xinput1_4.dll` in the game folder. If another mod already uses that name, the installer keeps it as `xinput1_4_chain.dll` and Wo Long VR loads it in turn. Uninstall puts it back.

The mod is not signed, so Windows may warn you about the bat file. It is plain text, so you can read it first. Windows Smart App Control can block unsigned mod files. If it is on and the game stays flat, that is the likely cause; the installer tells you if it is on.

## Settings

Hold both thumbsticks in for half a second to open the menu in the headset, or press **Insert** on the keyboard (`MenuKey` in `WoLongVR.ini` picks another key, as a Windows virtual key code). The game does not see your gamepad or keyboard while the menu is open. The bottom of the menu explains the setting you are on. Changes take effect at once unless they say next launch.

| Control | In the menu |
|---|---|
| LB / RB, or Page Up / Page Down | Change tab |
| D-pad up / down, or the arrow keys | Choose a setting |
| D-pad left / right, A, or Enter | Change it |
| B, both thumbsticks, Esc or Insert | Close |

Settings are saved in `WoLongVR.ini` in the game folder.

### General

![General tab](docs/menu_general.png)

| Setting | What it does |
|---|---|
| Snapshot | Saves a picture of both eyes side by side, 3 seconds after you press it, in the game folder's `vrlab_snaps`. Handy for bug reports. |
| Recenter | Puts the view, the HUD and the menu in front of you again. The headset's own recenter does the same. |
| World scale | How big the world feels. 100% is the game's own size, up to 500%. Higher makes the world smaller around you (you feel bigger), lower makes it bigger. |
| Decoupled pitch | On (default): the camera tilting up or down does not tilt your view; you look up and down with your head. Off: the view tilts with the camera, as in the flat game. |
| Draw distance | Game's / 1.5x / 2x (default) / 3x / Max. How far away people and objects keep their full detail and stay shown. The headset's wide view shows the edges where things pop in and out; a longer distance moves that further away. Needs the game's Model LOD on High (Graphics Settings). 2x costs about 0.1 ms a frame, Max about 0.25 ms. |
| Vignette | Off (default) removes the dark ring the game puts around the picture (a camera lens look, worst in dark places). Game's keeps it. Costs nothing. |

### Performance

![Performance tab](docs/menu_performance.png)

| Setting | What it does |
|---|---|
| Stereo | Native (default): both eyes drawn every frame, the best picture. Rebuilt Stereo: one eye drawn per frame, taking turns, the other rebuilt from depth. On our test PC (4200x3652 per eye, DLSS Balanced) a frame took 9.4 ms instead of 17.0 ms, about 45 % less, so close to twice the frame rate. Glows, thin branches and hair can be slightly off in fast turns. |
| Resolution | Sharpness of the 3D picture. 100% is the size your headset asks for. Next launch. |
| DLSS | DLSS mode for VR, applied at every launch. Performance or Ultra Performance for speed, Quality for sharpness. Game's setting keeps what you choose in the game's own menu. |
| Picture | How flat panels (HUD, menus, loading cards, videos) reach the headset. Auto picks for your headset software. |
| Rest screen filter | Fast (default) leaves out the black and white filter of the rest screen (flags and shrines), which costs about as much as the rest of the picture at headset resolution. The rest screen then shows the world in colour at full speed. Game's keeps the filter. |
| Load VR baseline settings | Puts the game's graphics settings back to what the mod sets on first install (see Game settings). Next launch; press again to cancel. |
| Load best VR performance | The baseline plus the fastest settings that keep both eyes clean: shadows, model detail and fog Low, subsurface scattering off, DLSS on. Next launch; press again to cancel. |

### HUD

![HUD tab](docs/menu_hud.png)

The game's HUD sits on its own panel. Fixed (default) keeps it in place in the room, ahead of where you recentered. Follows head keeps it in front of your eyes. Size (default 200 %), left / right, up / down and distance move it. Videos, loading cards and the cutscene screen use the same size and place.

### Experimental

![Experimental tab](docs/menu_experimental.png)

| Setting | What it does |
|---|---|
| Cutscenes | Screen (default): in-engine cutscenes play on a big 16:9 screen in a black void, like the videos. The game runs them at 30 frames a second, and some cutscene cameras would make you cross-eyed in 3D. 3D: all around you, at the game's 30 frames a second. |
| Cutscene smoothing | Motion (default): on the Screen, the frames between the game's 30 are made by following how things move, so pans look smooth at the headset's rate. Blend mixes two frames. Off holds each frame. |
| Side view fix (test) | Off (default) / Wide / Wider / Widest. The game skips drawing characters that are outside its own flat camera view, about 45 degrees to each side, even when the headset can see them, so companions and enemies can vanish at the edges of your view. This widens the game's camera so they stay drawn. Lock-on marks and name labels keep the game's own view, so they stay on target. Things behind the game's camera are still not covered, so very big head turns can lose them. |
| Edge pop-in fix (test) | Off (default). An earlier try at the same problem; it made no difference in our tests. Use Side view fix instead. |
| Rebuilt sharpness | Rebuilt Stereo only. Sharp (default) keeps the rebuilt eye about as sharp as the drawn one, at no measurable cost. Soft is a little softer. Sharper is no better than Sharp and a little slower. |

### Mod Menu

![Mod Menu tab](docs/menu_modmenu.png)

Size and place of this menu, and the volume of its navigation sound (all the way down is Off).

## Game settings

On first start the mod sets the game's graphics settings for VR, once: Settings Type Custom, Display Mode Window, VSync off, and Ambient Occlusion, Screen Space Reflection, Motion Blur, Chromatic Aberration, Film Grain, Depth of Field and Lens Flare off. Some of these look different in each eye, and the others are uncomfortable in VR. Volumetric clouds are turned off at every launch because they differ between the eyes; the painted sky stays. A copy of your settings from before is kept as `graphics_option.json.wolongvr_backup` in `Documents\KoeiTecmo\Wolong\Savedata`.

You can change any of them in the game afterwards. To get back to the VR settings, use **Load VR baseline settings** in the Performance tab.

## Performance tips

- **SteamVR first:** in SteamVR settings, Video, Per-application video settings, pick Wo Long and set Throttling so SteamVR does not hold the game at half rate. Set the refresh rate you want to hold (72 Hz is tested).
- Lower the DLSS mode first (Performance, then Ultra Performance), then Resolution.
- **Load best VR performance** lowers shadows, model detail and fog.
- Rebuilt Stereo gives close to twice the frame rate, at some cost to edges.
- The game never speeds up or slows down with the frame rate. If the PC can't hold the headset's rate, frames are dropped, as in any game.

## Good to know

- Video cutscenes and loading cards show on the HUD panel, with black around them.
- In-engine cutscenes run at the game's own 30 frames a second, as in the flat game, so they play at the right speed, on a screen with motion smoothing. Turning your head stays smooth at the headset's rate.
- Cutscenes with a video or a loading card in the middle now play at normal speed all the way through (1.2). All 55 base-game cutscenes in the Theater were timed against the flat game on our lab PC; they match within 1 %, except one scene whose last 5 seconds (a bright sky) run a little fast. Cutscenes from the add-ons were not tested. If a cutscene plays too fast or stays on the screen after it ends, open and close the pause menu, and please report it with the log (`WoLongVR.log` in the game folder).
- The game's own **Screen Brightness** (game options) now changes the picture in the headset (1.2). Before, it only changed the flat window.
- At headset rates other than 60 or 72 Hz (for example 90 Hz), climbing a ladder or resting at a flag could throw you across the map. Fixed in 1.2.
- These three 1.2 fixes are on by default. To turn one off, add a line to `WoLongVR.ini` under `[Probe]` (make the section if it is missing): `CutsceneHold=0` (the 1.1 cutscene rule), `MoveFix=0` (ladders and flags), or under `[Settings]`: `GameBrightness=0`. `CutsceneHudBack` (default 50) is how much of the screen the game's HUD must cover for a cutscene to count as over.
- In Rebuilt Stereo, glowing flames and some thin branches can look slightly doubled while you turn quickly. Native has none of this.
- With a PS5 DualSense, turn Steam Input on for the game. The mod is tested with Xbox style pads.
- Online play is blocked by the mod and was never tested.
- Clouds and sky now line up between the eyes on headsets with off-centre lenses (Pimax, Quest). To do this each eye's picture is drawn 7 % wider, which costs a little speed.

## Building from source

You need Visual Studio 2022 (or its Build Tools) with the C++ workload and CMake, plus three downloads:
- the Khronos OpenXR loader 1.1.65 (`include` and `x64\bin`)
- Dear ImGui 1.93.0
- EB Garamond (`EBGaramond.ttf`)

From the repo folder, in a Developer Command Prompt for x64, with your own paths:

```
cmake -S mod -B build\cmake -A x64 -DOPENXR_DIR=C:/sdk/openxr_loader_1.1.65 -DIMGUI_DIR=C:/sdk/imgui-1.93.0 -DFONT_FILE=C:/sdk/EBGaramond.ttf
cmake --build build\cmake --config Release
```

The build puts `xinput1_4.dll`, `openxr_loader.dll` and `fonts\EBGaramond.ttf` in the `build` folder. Copy them into the game folder, laid out the same way.

## Credits

- Mod by scubasteve2365, made with Claude. MIT licence.
- MinHook by Tsuda Kageyu (BSD 2-clause).
- Dear ImGui by Omar Cornut (MIT).
- OpenXR loader by the Khronos Group (Apache 2.0).
- EB Garamond font by Georg Duffner and Octavio Pardo (SIL Open Font License).
- stb_image by Sean Barrett (public domain).
- Lyall's [WoLongFix](https://github.com/Lyall/WoLongFix) (MIT): where the game keeps its camera field of view (Side view fix) and the level of detail distance it stretches (Draw distance). Its byte pattern for the camera data is used under its MIT licence; the rest is Wo Long VR's own code.

Wo Long VR is a fan mod. It is not made or approved by Koei Tecmo or Team Ninja.
