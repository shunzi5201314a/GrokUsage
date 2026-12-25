"""Manual Windows UI regression for GrokUsage button hit testing / clicks.

Run GrokUsage with GROKUSAGE_DEBUG=1, then:
    python tests/manual_ui_smoke.py <GrokUsage PID>

The script exercises the real Win32 window at its current monitor DPI, including
125% scaling (where a double-DPI hit-test bug used to make the header buttons dead).
It ends by clicking the real close button, so run it only on a test instance.
"""
import ctypes
import ctypes.wintypes as wt
import json
import math
import os
import sys
import tempfile
import time

ctypes.windll.shcore.SetProcessDpiAwareness(2)  # physical pixels, like the per-monitor-aware app
u = ctypes.windll.user32
u.SendMessageW.argtypes = [wt.HWND, wt.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
u.SendMessageW.restype = ctypes.c_ssize_t
u.PostMessageW.argtypes = [wt.HWND, wt.UINT, ctypes.c_size_t, ctypes.c_ssize_t]
u.PostMessageW.restype = wt.BOOL
pid = int(sys.argv[1])
WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP = 0x0200, 0x0201, 0x0202
WM_NCHITTEST, WM_CANCELMODE, WM_TIMER = 0x0084, 0x001F, 0x0113
WM_APP_TRAY = 0x8000 + 0x61
HTCAPTION, HTCLIENT = 2, 1
MK_LBUTTON = 1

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
assert len(widgets) == 1, f"expected one GrokUsage widget, found {widgets}"
h = widgets[0]
app_h = u.FindWindowW("GrokUsageAppMessageWindow", "GrokUsageApp")
assert app_h, "message window not found"
r = wt.RECT()
u.GetWindowRect(h, ctypes.byref(r))
dpi = u.GetDpiForWindow(h)
s = dpi / 96.0


def px(v):
    return int(math.floor(v * s + 0.5))


w, hh = px(380), px(312)
actual_w, actual_h = r.right - r.left, r.bottom - r.top
print(f"hwnd={h} dpi={dpi} rect=({r.left},{r.top},{r.right},{r.bottom}) size={actual_w}x{actual_h}")
assert (actual_w, actual_h) == (w, hh), f"window not scaled to DPI: {(actual_w, actual_h)} vs {(w, hh)}"


def get_rects():
    # Mirrors WidgetWindow::LayoutRects exactly (physical pixels).
    width = px(380)
    margin, size, gap = px(12), px(24), px(4)
    close = (width - margin - size, margin, width - margin, margin + size)
    hide = (close[0] - gap - size, margin, close[0] - gap, margin + size)
    menu = (hide[0] - gap - size, margin, hide[0] - gap, margin + size)
    refresh = (menu[0] - gap - size, margin, menu[0] - gap, margin + size)
    return {"refresh": refresh, "menu": menu, "hide": hide, "close": close}


rects = get_rects()


def center(rect):
    return (rect[0] + rect[2]) // 2, (rect[1] + rect[3]) // 2


def lp(x, y):
    return ((y & 0xFFFF) << 16) | (x & 0xFFFF)


def hit_client(name):
    x, y = center(rects[name])
    # WM_NCHITTEST takes SCREEN coordinates (the previous hit-test fix is about
    # the client-side rectangles already being physical pixels).
    return u.SendMessageW(h, WM_NCHITTEST, 0, lp(r.left + x, r.top + y))


def post_click(name):
    x, y = center(rects[name])
    u.PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, lp(x, y))
    u.PostMessageW(h, WM_LBUTTONUP, 0, lp(x, y))
    print(f"post_click {name} at client {(x, y)}")


for name in rects:
    res = hit_client(name)
    print(f"hit {name}: {res}")
    assert res == HTCLIENT, f"{name} returned {res}, expected HTCLIENT"
# The card background (outside header buttons) must remain HTCAPTION so drag works.
x, y = px(100), px(60)
assert u.SendMessageW(h, WM_NCHITTEST, 0, lp(r.left + x, r.top + y)) == HTCAPTION
print("card drag hit test: HTCAPTION")

# Also exercise the hover path in the header (should not crash and should return).
for name in rects:
    x, y = center(rects[name])
    u.SendMessageW(h, WM_MOUSEMOVE, 0, lp(x, y))
print("hover path OK")


def read_state():
    p = os.path.join(tempfile.gettempdir(), "grokusage-state-debug.json")
    with open(p, "r", encoding="utf-8") as f:
        return json.load(f)


# 1) Refresh button must actually trigger a refresh (debug state timestamp advances).
before = read_state()
before_ts = before["tokens_updated_ms"]
post_click("refresh")
deadline = time.time() + 12
after = before
while time.time() < deadline:
    time.sleep(0.3)
    try:
        after = read_state()
    except Exception:
        continue
    if after.get("reason") == "tokens_done" and after.get("tokens_updated_ms", 0) > before_ts:
        break
assert after["tokens_updated_ms"] > before_ts, "refresh button did not refresh data"
assert after["has_tokens"] and after["weekly_percent"] > 0
print(f"refresh button OK: updated_ms {before_ts} -> {after['tokens_updated_ms']}, total={after['tokens_total']}")

# 2) Hide button + tray icon left click restores the widget.
post_click("hide")
time.sleep(0.7)
assert not u.IsWindowVisible(h), "hide button did not hide widget"
print("hide button OK: widget hidden")
u.PostMessageW(app_h, WM_APP_TRAY, 0, WM_LBUTTONUP)
time.sleep(0.7)
assert u.IsWindowVisible(h), "tray single-click did not restore widget"
print("tray left-click OK: widget visible again")


def visible_menus():
    menus = []

    def cb(m, l):
        p = wt.DWORD()
        u.GetWindowThreadProcessId(m, ctypes.byref(p))
        if p.value == pid and u.IsWindowVisible(m):
            cls = ctypes.create_unicode_buffer(128)
            u.GetClassNameW(m, cls, 128)
            if cls.value == "#32768":
                menus.append(m)
        return True

    u.EnumWindows(CB(cb), 0)
    return menus


# 3) Menu button opens the real popup menu; cancel via owner WM_CANCELMODE.
post_click("menu")
menus = []
deadline = time.time() + 3
while time.time() < deadline:
    time.sleep(0.15)
    menus = visible_menus()
    if menus:
        break
assert menus, "menu button did not show popup menu #32768"
print(f"menu button OK: popup menu hwnd={menus[0]}")
u.PostMessageW(h, WM_CANCELMODE, 0, 0)
time.sleep(0.6)
if visible_menus():
    for m in visible_menus():
        u.PostMessageW(m, 0x0100, 0x1B, 0)  # WM_KEYDOWN VK_ESCAPE
        u.PostMessageW(m, 0x0101, 0x1B, 0)
    time.sleep(0.5)
assert not visible_menus(), "popup menu did not dismiss"
assert u.IsWindowVisible(h)
print("menu dismiss OK")

# 4) Close button must actually quit the process.
k32 = ctypes.windll.kernel32
k32.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
k32.OpenProcess.restype = wt.HANDLE
k32.GetExitCodeProcess.argtypes = [wt.HANDLE, ctypes.POINTER(wt.DWORD)]
k32.GetExitCodeProcess.restype = wt.BOOL


def process_alive():
    hp = k32.OpenProcess(0x1000, False, pid)
    if not hp:
        return False
    try:
        code = wt.DWORD()
        if not k32.GetExitCodeProcess(hp, ctypes.byref(code)):
            return False
        return code.value == 259  # STILL_ACTIVE
    finally:
        k32.CloseHandle(hp)


post_click("close")
deadline = time.time() + 5
while time.time() < deadline and process_alive():
    time.sleep(0.2)
assert not process_alive(), "close button did not quit the process"
print("close button OK: process exited")
print("ALL BUTTON SMOKE TESTS PASSED")
