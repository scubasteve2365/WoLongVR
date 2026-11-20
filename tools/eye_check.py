"""Stereo check of a left/right picture pair, by script (WoLongVR, MIT).

    py -3.12 -I C:\\VRLab\\games\\WoLongVR\\tools\\eye_check.py <left.png> <right.png> [crop_top_px]

Prints how many pixels differ, then block-matches 32x32 blocks of the left picture inside the right one
(search +-64 px across, +-8 px down) and reports the offsets (right position minus left):
vertical should sit near 0; horizontal is the parallax. Near things should shift further than far ones.
"""
import sys
import numpy as np
from PIL import Image

L = np.asarray(Image.open(sys.argv[1]).convert("L")).astype(np.float32)
R = np.asarray(Image.open(sys.argv[2]).convert("L")).astype(np.float32)
top = int(sys.argv[3]) if len(sys.argv) > 3 else 0
L, R = L[top:], R[top:]
d = np.abs(L - R)
print(f"size {L.shape[1]}x{L.shape[0]}  differing pixels {(d > 0).sum()} of {d.size} ({100 * (d > 0).mean():.2f}%), over 8 levels {(d > 8).sum()} ({100 * (d > 8).mean():.2f}%), mean {d.mean():.3f}")
B, SX, SY = 32, 64, 8
rows = []
for y in range(SY + B, L.shape[0] - 2 * B - SY, 48):
    for x in range(SX + B, L.shape[1] - 2 * B - SX, 48):
        blk = L[y:y + B, x:x + B]
        if blk.std() < 6:  # flat blocks give no answer
            continue
        best, bx, by = 1e18, 0, 0
        for dy in range(-SY, SY + 1):
            strip = R[y + dy:y + dy + B, x - SX:x + SX + B]
            for dx in range(-SX, SX + 1):
                c = strip[:, dx + SX:dx + SX + B]
                e = float(((c - blk) ** 2).sum())
                if e < best:
                    best, bx, by = e, dx, dy
        rows.append((x, y, bx, by, best / (B * B)))
a = np.array(rows) if rows else np.zeros((0, 5))
if len(a):
    good = a[a[:, 4] < 200]
    print(f"blocks {len(a)} matched well {len(good)}")
    if len(good):
        print(f"vertical: mean {good[:, 3].mean():.3f} px, exactly 0 in {100 * (good[:, 3] == 0).mean():.0f}% of blocks, largest {np.abs(good[:, 3]).max():.0f}")
        h = good[:, 2]
        print(f"horizontal: median {np.median(h):.1f} px, p5 {np.percentile(h, 5):.1f}, p95 {np.percentile(h, 95):.1f}, at search limit {(np.abs(h) >= SX).sum()}")
        lower = good[good[:, 1] > L.shape[0] * 0.6]
        upper = good[good[:, 1] < L.shape[0] * 0.4]
        if len(lower) and len(upper):
            print(f"horizontal median lower third (usually nearer) {np.median(lower[:, 2]):.1f} px, upper third (usually farther) {np.median(upper[:, 2]):.1f} px")
