# Wo Long VR: Rebuilt Stereo plan (2026-11-29)

Steve 2026-11-29: go for rebuilt stereo (depth based alternate eye), from the Rift Apart guide
(`C:\VRLab\games\RiftApartVR\Alternate_Eye_Depth_Rebuild_Guide.md`, code `RiftApartVR\mod\src\rebuild.inc`, `mvfix.cpp`, MIT,
same author) and the Enshrouded notes (`C:\VRLab\games\EnshroudedVR\HANDOFF.md`, `docs\ALT_EYE_REVIEW.md`). Native stereo stays the
default and is never removed. Menu name "Rebuilt Stereo" (as Enshrouded). One step per build, each measured on RigB against
native at the fort boulder and the start area (GPU per draw, pair time, game speed), and scored against the real eye.

## What Wo Long already gives us
- One tick drawn twice in `RENDER_EXEC` (window thread), per-eye camera put into the frame camera record before each draw.
- DLSS per eye: Streamline viewports 1 and 2 (`hist.inc`), so each eye has its own DLSS history. Depth, motion vectors and
  colour reach DLSS through `slSetTag` / `slEvaluateFeature`: the rebuild's inputs, as in Rift Apart.
- Per-draw state the mod already keeps per eye or "first draw only": effect cameras, exposure write-back, hair step, fog,
  shadow cache (build 35). With one draw per tick all of these must act as a first draw.

## Steps
1. **Plain alternate eye (lab, build 39).** One draw per tick, eyes in turn; the other eye is sent with its last image and
   the pose it was drawn with. Per-draw fixes keyed on "first/second draw of the tick", not on left/right. Measure: GPU per
   tick, game speed 1.00, no crash, the shadow cache and effects right in the drawn eye. Expect the doubling and swimming
   Steve dislikes: this step is a bench, not for players.
2. **Inputs.** Copy each eye's depth, motion vectors and DLSS output colour at its `slEvaluateFeature` (types 0, 1, 4), with
   the eye's camera and `slSetConstants` matrices. Check formats and depth convention (reverse Z or not) on RigB.
3. **Both cameras every tick**, including the eye not drawn (head pose of this tick).
4. **Rebuild from the drawn eye** (guide step 5): forward splat with atomic max, crack fill, colour fetch where depth agrees.
   Score against the real eye in a lab mode that draws native stereo and rebuilds the right eye from the left.
5. **Rebuild each eye from its own held image first** (guide step 6), drawn eye where nearer or missing.
6. **Moving things**: held image moved by the object part of the motion vectors (step 7), drawn eye for fast movers (step 8).
7. **Gaps and edges** (step 9), **DLSS motion vectors doubled for objects** (step 10, `mvfix`).
8. **Menu row** "Stereo: Native / Rebuilt Stereo" (default Native), measured on and off; then Steve's headset.

## Known risks for Wo Long
- The game's own temporal effects (clouds already off, exposure, hair, effect lists) were tuned for two draws per tick; with
  one draw per tick they go back to the flat game's behaviour, which should be simpler, but every fix needs a re-check.
- The shadow cache fix assumes a second draw; in alternate eye every draw is a first draw.
- The UI: the HUD panel is copied from the eye draws; with one draw per tick it is copied every tick from whichever eye draws.
