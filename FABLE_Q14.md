# Fourteenth pass request (2026-11-29): the ring around the character that erases (or draws) a rock's shadow, VR only

Exe 1.0.26.0, sha256 43600c45ced5ca7e26f717a16dc2643105bb4132d89be2d20eb1205359e16fbb. Static reading of the analysis copy (`re\WoLong_1.0.26.0_decrypted.analysis.bin`). Steve wants passes kept to a minimum: one focused answer plus one hook recipe, please.

## What Steve sees (RigA, headset, builds 29 to 31)
- At the wooden fort on Mt. Dongshan, by the big boulder left of the gate. From far away the boulder's shadow on the ground is right. Walking closer, a capsule or ring shaped area around the character erases that shadow; at other moments the shadow is missing everywhere except inside the ring, which draws it. Steve described it as "a capsule around the character".
- Not in the flat game (mod removed, same spot). VR only.
- Snapshots (left half = left eye, right half = right eye): `C:\VRLab\evidence\WoLongVR\2026-11-29\riga_20261129_100324_vrlab_snaps_WoLongVR_20261129_095041.jpg`, `..._095454.jpg`, `riga_20261129_101714_vrlab_snaps_WoLongVR_20261129_101519.jpg`, `..._101533.jpg`, `..._101549.jpg` (shadow stops short of the character), `riga_20261129_103957_vrlab_snaps_WoLongVR_20261129_103804.jpg`, `..._103827.jpg`. Both eyes show the same thing.

## Ruled out at run time (RigA logs in the same folder)
- Cascade record race (thirteenth pass): build 30 held x, y, z of the casters' range per cascade over 64 draws and never let a reset record through. RigA log `riga_20261129_101717_WoLongVR.log`: caster rect never cuts the box, record never read while reset. No change.
- Caster pick per cascade (twelfth pass): build 31 forced `CASTER_CASCADE.call` to return "in" for every caster and cascade (`riga_20261129_104000_WoLongVR.log`: about 700k tests per 5 s, all forced in). Toggling it live made no visible change.
- Baked shadow: never runs (0 setups, 0 draws per 5 s).
- Shadow fit with the flat lens, holding the fit under the pair lock, the culling camera's LOD/FOV fields: no change (builds 25 to 27).

## How the mod draws (for context)
One game tick is drawn twice (RENDER_EXEC called once per eye on the window thread), with the frame camera record's +0x10..+0x160 set to each eye's camera before each draw and restored after. The update side (fit, model registration) runs for the next tick during the pair about 65 to 96% of the time. The culling camera the update side sees is the head centre with a lens over both eyes.

## Questions
1. What in the shadow path is centred on the character or the camera and limited to a sphere or capsule, other than cascade 0? Candidates: the second mapper of the set (twelfth pass: its caster test is exe+1ccc190, not exe+1ccc3d0), a character or "focus" shadow map, contact or screen-space shadows, a capsule shadow or AO pass. Which one decides the shadow on the ground within a few metres of the player, and how does its receiver region get chosen?
2. What camera, matrix, position or per-tick data does it use, and is any of it shared state written on the update side and read at draw time (like the effect lists, eighth and ninth pass), or taken from the previous frame or from a history target (like the clouds)? With two draws per tick, which value would the second eye, or both, get wrong?
3. One hook to test it: a place where the mod can either switch that pass off for a snapshot, or give it the eye's camera, with a signature that matches once.

## Added 2026-11-29 11:20: reproduced on RigB (runtime evidence, read this first)
Evidence in `C:\VRLab\evidence\WoLongVR\2026-11-29\look\` (left half of each jpg = left eye). Route: start at the save pole, walk forward 7 s, turn left, walk 2 s: the big boulder by the fort gate, character just right of it, head pitched down 25 degrees (`fakepitch -25`).
- Stepping back and forth 0.9 s, about one stop in three the boulder's whole shadow on the ground around the character is gone (only the character's own shadow is drawn): `walk.jpg` (w2b and w3a gone, w1b and w3b right at about the same spot).
- **The gone state is sticky.** Standing still it stays gone (`idle1..4`, 12 s). Live switches that change nothing while it is gone: cascade range hold, every caster in every cascade, GPU culling on, fit under the pair lock, flat-lens fit, culling camera narrowed, and **both eyes drawn with the same camera (the record's own, `eyetest 1`)**.
- **One single draw for a tick heals it for good.** `mono 1` for about 0.3 s (one draw per tick instead of two, record camera, no other change), then back to two draws: the shadow is back and stays back (`z0` gone 134, `z1` and `z2` right 37, brightness of the ground in front of the character). Reproduced twice.
- So it is not the eye camera: it is drawing the same tick twice. Something on the draw side keeps state from draw to draw (a cache, a "changed since last draw" check, a ping-pong or a counter) that two draws per tick put into a wrong state, which a later position change can trigger and a single draw resets. Static casters (the boulder) are what disappears; the character's own shadow is always there. A static or cached shadow layer that is only redrawn when something "moved" is the first suspect.
- Please name the state and how the mod should handle it per draw (for example: let only the first draw of a tick update it, or save and restore it around the second draw), with one signature.
