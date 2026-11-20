"""Save RigB's SteamVR Headset Window (the fake headset's view). Copied from RiftApartVR tools (same lab), game window found by title.  py -3.12 headset_shot.py <out.png>
The game's full-screen window covers it and it cannot be brought over that, so the game window is slid off-screen for
the grab and put back. The mod keeps the game running meanwhile. Lab tool only.
"""
import ctypes, ctypes.wintypes as w, sys, time
import mss
from PIL import Image
u = ctypes.windll.user32
ctypes.windll.shcore.SetProcessDpiAwareness(2)
head, game = [], []
@ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM)
def cb(h, _):
    b = ctypes.create_unicode_buffer(128)
    c = ctypes.create_unicode_buffer(64)
    u.GetWindowTextW(h, b, 128)
    u.GetClassNameW(h, c, 64)
    if u.IsWindowVisible(h):
        if "headset" in b.value.lower():
            head.append(h)
        if b.value.startswith("Wo Long"):
            game.append(h)
    return True
u.EnumWindows(cb, 0)
if not head:
    sys.exit("no Headset Window")
FLAGS = 0x0001 | 0x0004 | 0x0010  # no size, no z-order, no activate
g = game[0] if game else None
rg = w.RECT()
if g:
    u.GetWindowRect(g, ctypes.byref(rg))
    u.SetWindowPos(g, 0, 6000, 0, 0, 0, FLAGS)
    time.sleep(1.0)
r = w.RECT()
u.SetWindowPos(head[0], -1, 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0010)
time.sleep(0.8)
u.GetClientRect(head[0], ctypes.byref(r))
pt = w.POINT(0, 0)
u.ClientToScreen(head[0], ctypes.byref(pt))
with mss.MSS() as m:
    i = m.grab({"left": pt.x, "top": pt.y, "width": r.right, "height": r.bottom})
    Image.frombytes("RGB", i.size, i.rgb).save(sys.argv[1])
if g:
    u.SetWindowPos(g, 0, rg.left, rg.top, 0, 0, FLAGS)
u.SetWindowPos(head[0], -2, 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0010)
print(sys.argv[1], i.size)
