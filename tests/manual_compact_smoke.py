"""Manual Windows regression for GrokUsage compact / hover-expanded mode.

Start a test instance with GROKUSAGE_DEBUG=1 in FULL mode, then run:
    python tests/manual_compact_smoke.py <GrokUsage PID>

Moves the real cursor briefly (restored at the end) so the app's 80 ms hover
timer sees an actual mouse-enter/mouse-leave. Leaves the app running in FULL mode.
"""
import ctypes
import ctypes.wintypes as wt
import json
import math
import os
import sys
import time

ctypes.windll.shcore.SetProcessDpiAwareness(2)
u = ctypes.windll.user32
u.SendMessageW.argtypes = [wt.HWND, wt.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
u.SendMessageW.restype = ctypes.c_ssize_t
u.PostMessageW.argtypes = [wt.HWND, wt.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
u.PostMessageW.restype = wt.BOOL
pid = int(sys.argv[1])
WM_COMMAND, WM_NCHITTEST = 0x0111, 0x0084
HTCAPTION, HTCLIENT = 2, 1
CMD_MODE_FULL, CMD_MODE_COMPACT = 1006, 1007

widgets = []
CB = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)


def enum_cb(h, l):
    p = wt.DWORD()
    u.GetWindowThreadProcessId(h, ctypes.byref(p))
    if p.value == pid:
        cls = ctypes.create_unicode_buffer(128)
        u.GetClassNameW(h, cls, 128)
        if cls.value == "GrokUsageFloatingWidget":
            widgets.append(h)
    return True


u.EnumWindows(CB(enum_cb), 0)
assert len(widgets) == 1, widgets
h = widgets[0]
dpi = u.GetDpiForWindow(h)
s = dpi / 96.0


def size():
    r = wt.RECT()
    u.GetWindowRect(h, ctypes.byref(r))
    return (r.right - r.left, r.bottom - r.top)


def rect():
    r = wt.RECT()
    u.GetWindowRect(h, ctypes.byref(r))
    return r


FULL = (int(math.floor(380 * s + 0.5)), int(math.floor(312 * s + 0.5)))
COMPACT = (int(math.floor(80 * s + 0.5)), int(math.floor(40 * s + 0.5)))
print(f"hwnd={h} dpi={dpi} scale={s} full={FULL} compact={COMPACT}")
assert size() == FULL, f"test instance must start in full mode, got {size()}"


def wait_size(expected, timeout=3.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if size() == expected:
            return True
        time.sleep(0.05)
    return False


def read_config():
    p = os.path.expandvars(r"%LOCALAPPDATA%\GrokUsage\config.json")
    with open(p, "r", encoding="utf-8") as f:
        return json.load(f)


# 1) Switch to compact through the actual app menu command.
anchor_before = rect()
u.SendMessageW(h, WM_COMMAND, CMD_MODE_COMPACT, 0)
time.sleep(0.4)
assert size() == COMPACT, f"compact mode size wrong: {size()} expected {COMPACT}"
r = rect()
assert (r.left, r.top) == (anchor_before.left, anchor_before.top), "compact mode jumped position"
cfg = read_config()
assert cfg.get("compact_mode") is True, "compact_mode not persisted"
print(f"compact mode OK: size={size()} at ({r.left},{r.top}), config compact_mode=true")

# After switching from full to compact the app intentionally stays compact
# until the pointer leaves once (so choosing the mode from a menu doesn't
# immediately expand again under the cursor). Move out once to re-arm hover.
pt = wt.POINT()
u.GetCursorPos(ctypes.byref(pt))
saved_cursor = (pt.x, pt.y)
u.SetCursorPos(5, 5)
time.sleep(0.35)
assert size() == COMPACT

# In compact resting state the entire card is draggable, no header buttons exposed.
cx, cy = (r.left + r.right) // 2, (r.top + r.bottom) // 2
hit = u.SendMessageW(h, WM_NCHITTEST, 0, ((cy << 16) | (cx & 0xFFFF)))
assert hit == HTCAPTION, f"compact card should be HTCAPTION for drag, got {hit}"
print("compact card drag hit test: HTCAPTION")

# 2) Real cursor enter => expands to exact full interface.
def move_pointer(x, y, attempts=10):
    for _ in range(attempts):
        if u.SetCursorPos(x, y):
            time.sleep(0.05)
            actual = wt.POINT()
            if u.GetCursorPos(ctypes.byref(actual)) and abs(actual.x - x) <= 2 and abs(actual.y - y) <= 2:
                return True
        time.sleep(0.15)
    return False


started = time.time()
assert move_pointer(cx, cy), "SetCursorPos to compact card failed"


def wait_rect_size(expected, timeout=5.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if size() == expected:
            return rect()
        time.sleep(0.05)
    return None


time.sleep(0.5)
assert size() == COMPACT, f"hover expanded too early, before 0.85s dwell: {size()}"
expanded = wait_rect_size(FULL)
assert expanded is not None, f"hover did not expand to {FULL}, still {size()}"
elapsed = time.time() - started
assert elapsed >= 0.75, f"hover dwell too short: {elapsed:.2f}s"
assert elapsed <= 1.6, f"hover dwell unexpectedly long: {elapsed:.2f}s"
print(f"0.85s hover dwell OK: expanded after {elapsed:.2f}s to full size {FULL} at ({expanded.left},{expanded.top})")

# Expanded view must expose real header buttons again (HTCLIENT).
for name, cx_logical in [("refresh", 272), ("menu", 300), ("hide", 328), ("close", 356)]:
    bx = int(math.floor(cx_logical * s + 0.5))
    by = int(math.floor(24 * s + 0.5))
    hit = u.SendMessageW(h, WM_NCHITTEST, 0, (((expanded.top + by) << 16) | ((expanded.left + bx) & 0xFFFF)))
    assert hit == HTCLIENT, f"expanded {name} not clickable: {hit}"
print("hover-expanded header buttons: HTCLIENT")

# 3) Real cursor leave => collapses back to compact at its anchor.
assert move_pointer(5, 5), "SetCursorPos outside failed"
time.sleep(0.35)
collapsed = rect()
assert size() == COMPACT, f"mouse leave did not collapse: {size()}"
assert (collapsed.left, collapsed.top) == (anchor_before.left, anchor_before.top), "collapse anchor moved"
print("mouse leave collapse OK")

# 4) Switch back to full via menu command; persists and returns to the full interface.
u.SendMessageW(h, WM_COMMAND, CMD_MODE_FULL, 0)
time.sleep(0.4)
assert size() == FULL, f"full mode not restored: {size()}"
assert read_config().get("compact_mode") is False, "full mode not persisted"
print("back to full mode OK: size", size())

# Restore the real cursor so we do not leave the user's pointer moved.
u.SetCursorPos(saved_cursor[0], saved_cursor[1])
print("ALL COMPACT MODE TESTS PASSED")
