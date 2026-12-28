"""Manual regression: compact mode must be dragged at compact size.

Start a test GrokUsage instance in COMPACT resting mode (cursor outside), with
GROKUSAGE_DEBUG=1, then:
    python tests/manual_drag_smoke.py <GrokUsage PID>

The script uses the real pointer plus posted mouse messages on the real widget:
hover-expand -> plain click on background -> verify the card stays expanded,
at the same position and never shrinks/moves -> press background and move
beyond the drag threshold -> verify shrink to compact dimensions -> release ->
verify the final compact drop rectangle and that the card stays visible at that
spot (does not re-expand or jump).
Leaves the app running in FULL mode for manual_ui_smoke.py / manual_compact_smoke.py.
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
u.SetCursorPos.argtypes = [ctypes.c_int, ctypes.c_int]
u.SetCursorPos.restype = wt.BOOL
pid = int(sys.argv[1])
WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP = 0x0200, 0x0201, 0x0202
WM_NCHITTEST, WM_COMMAND = 0x0084, 0x0111
WM_KEYDOWN, WM_KEYUP = 0x0100, 0x0101
MK_LBUTTON = 1
HTCAPTION = 2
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


def px(v):
    return int(math.floor(v * s + 0.5))


FULL = (px(380), px(312))
COMPACT = (px(80), px(40))
FULL_LOGICAL = (380, 312)
COMPACT_LOGICAL = (80, 40)


def lp(x, y):
    return ((y & 0xFFFF) << 16) | (x & 0xFFFF)


def rect():
    r = wt.RECT()
    u.GetWindowRect(h, ctypes.byref(r))
    return r


def size():
    r = rect()
    return (r.right - r.left, r.bottom - r.top)


def wait_size(expected, timeout=5.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if size() == expected:
            return True
        time.sleep(0.05)
    return False


def cursor():
    p = wt.POINT()
    u.GetCursorPos(ctypes.byref(p))
    return p.x, p.y


def move_pointer(x, y, attempts=15):
    for _ in range(attempts):
        if u.SetCursorPos(x, y):
            time.sleep(0.05)
            ax, ay = cursor()
            if abs(ax - x) <= 2 and abs(ay - y) <= 2:
                return True
        time.sleep(0.12)
    return False


def read_config():
    p = os.path.expandvars(r"%LOCALAPPDATA%\GrokUsage\config.json")
    with open(p, "r", encoding="utf-8") as f:
        return json.load(f)


saved_cursor = cursor()
try:
    print(f"hwnd={h} dpi={dpi} full={FULL} compact={COMPACT}")
    assert size() == COMPACT, f"test instance must start compact resting, got {size()}"

    # Move away first, then enter to get the real hover-expanded state.
    move_pointer(5, 5)
    time.sleep(0.3)
    assert size() == COMPACT
    r = rect()
    cx, cy = (r.left + r.right) // 2, (r.top + r.bottom) // 2
    assert move_pointer(cx, cy), "could not move pointer onto compact card"
    assert wait_size(FULL), f"hover did not expand: {size()}"
    expanded = rect()
    print(f"hover expanded at ({expanded.left},{expanded.top}) size={size()}")

    # Pick a background point below the header buttons of the full interface.
    # Its physical client coordinate becomes the drag offset within the compact card
    # (the y offset is clamped to the compact card height by the app).
    client_x, client_y = px(150), px(220)
    press_x, press_y = expanded.left + client_x, expanded.top + client_y
    assert move_pointer(press_x, press_y), "could not move pointer to drag background"
    time.sleep(0.15)
    assert size() == FULL, "pointer left the expanded area unexpectedly"
    press_cursor = cursor()
    print(f"pressing background: screen={press_cursor} client=({client_x},{client_y})")

    # 0) Regression: a plain click (press + release without moving) must NOT be
    # treated as a drag: the hover-expanded panel must keep its size, position
    # and expanded state.
    before_click = rect()
    u.PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, lp(client_x, client_y))
    time.sleep(0.2)
    assert size() == FULL, f"plain press shrank the widget: {size()}"
    held = rect()
    assert (held.left, held.top) == (before_click.left, before_click.top), "plain press moved the widget"
    u.PostMessageW(h, WM_LBUTTONUP, 0, lp(client_x, client_y))
    time.sleep(0.25)
    assert size() == FULL, f"plain click collapsed the widget: {size()}"
    after_click = rect()
    assert (after_click.left, after_click.top) == (before_click.left, before_click.top), "plain click moved the widget"
    print(f"plain click: widget stayed at ({after_click.left},{after_click.top}) size={size()} (expanded)")

    # 1) Press and actually move beyond the drag threshold. Only now may the
    # widget shrink to the compact drag outline under the pointer.
    off_x = min(client_x, COMPACT[0] - 1)
    off_y = min(client_y, COMPACT[1] - 1)
    u.PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, lp(client_x, client_y))
    time.sleep(0.15)
    assert size() == FULL, f"drag shrank before pointer moved: {size()}"

    # Move the real pointer well past drag threshold, then notify the window.
    target_x, target_y = press_cursor[0] - px(120), press_cursor[1] + px(70)
    assert move_pointer(target_x, target_y), "could not move pointer during drag"
    moved_cursor = cursor()
    u.PostMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, 0)
    assert wait_size(COMPACT), f"drag did not shrink to compact outline after moving: {size()}"
    shrunk = rect()
    expected_left = moved_cursor[0] - off_x
    expected_top = moved_cursor[1] - off_y
    deadline = time.time() + 2
    moved = rect()
    while time.time() < deadline:
        moved = rect()
        if abs(moved.left - expected_left) <= 4 and abs(moved.top - expected_top) <= 4:
            break
        time.sleep(0.05)
    assert size() == COMPACT, f"size changed during compact drag: {size()}"
    assert abs(moved.left - expected_left) <= 4 and abs(moved.top - expected_top) <= 4, (
        (moved.left, moved.top), (expected_left, expected_top)
    )
    assert (moved.left, moved.top) != (expanded.left, expanded.top), "window did not follow drag"
    print(f"dragging: compact rect moved to ({moved.left},{moved.top}) at compact size {size()}")

    # 3) Release: final drop rectangle is exactly this compact rectangle.
    u.PostMessageW(h, WM_LBUTTONUP, 0, lp(0, 0))
    time.sleep(0.35)
    final = rect()
    assert size() == COMPACT
    assert (final.left, final.top) == (moved.left, moved.top), "compact card jumped after mouse-up"
    print(f"released: final compact drop rect=({final.left},{final.top},{final.right},{final.bottom})")

    cfg = read_config()
    assert cfg.get("compact_mode") is True
    assert (cfg.get("x"), cfg.get("y")) == (final.left, final.top), (
        (cfg.get("x"), cfg.get("y")), (final.left, final.top)
    )
    print(f"config saved final drop position: x={cfg['x']} y={cfg['y']}")

    # Pointer is still inside the compact card after release. It must stay at the
    # final drop area instead of instantly expanding or jumping to another anchor.
    time.sleep(0.6)
    assert size() == COMPACT, "card re-expanded immediately after drop"
    assert (rect().left, rect().top) == (final.left, final.top), "card jumped after drop"
    print("after drop: pointer still inside but compact card remains parked in place")

    # 4) Leaving and re-entering restores normal hover behavior at the new position.
    assert move_pointer(5, 5)
    time.sleep(0.3)
    assert size() == COMPACT
    ncx, ncy = (final.left + final.right) // 2, (final.top + final.bottom) // 2
    assert move_pointer(ncx, ncy), "could not re-enter compact card"
    assert wait_size(FULL), "hover did not re-expand after a drag"
    print("hover after drag OK: re-expanded at new position")
    assert move_pointer(5, 5)
    assert wait_size(COMPACT), "hover-leave did not collapse again"
    print("hover leave after drag OK: compact again")

    # 5) Full mode still uses full dimensions for background drag (HTCAPTION native
    # move loop). Compact expansion uses our custom drag path; full mode is unchanged.
    u.SendMessageW(h, WM_COMMAND, CMD_MODE_FULL, 0)
    time.sleep(0.4)
    assert size() == FULL
    fr = rect()
    bg_x, bg_y = px(150), px(220)
    hit = u.SendMessageW(h, WM_NCHITTEST, 0, lp(fr.left + bg_x, fr.top + bg_y))
    assert hit == HTCAPTION, f"full-mode background should use native full-size drag, got {hit}"
    print("full mode background drag hit-test: HTCAPTION (full size)")
    print("ALL COMPACT DRAG TESTS PASSED")
finally:
    u.SetCursorPos(saved_cursor[0], saved_cursor[1])
