#include "widget_window.hpp"
#include "app_resource.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "user32.lib")

namespace {
const UINT_PTR kTimerCountdown = 1;
const UINT_PTR kTimerHover = 2;
constexpr int kBtnRefresh = 1;
constexpr int kBtnMenu = 2;
constexpr int kBtnHide = 3;
constexpr int kBtnClose = 4;

std::wstring FormatLocalDateTime(int64_t epoch_ms) {
    ULARGE_INTEGER uli{};
    uli.QuadPart = (ULONGLONG)(epoch_ms * 10000LL + 116444736000000000LL);
    FILETIME ft{};
    ft.dwLowDateTime = uli.LowPart;
    ft.dwHighDateTime = uli.HighPart;
    FILETIME local_ft{};
    SYSTEMTIME st{};
    if (FileTimeToLocalFileTime(&ft, &local_ft) && FileTimeToSystemTime(&local_ft, &st)) {
        return FormatStringW(L"%04d-%02d-%02d %02d:%02d",
                             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    }
    return L"--";
}

std::wstring FormatClock(int64_t epoch_ms) {
    ULARGE_INTEGER uli{};
    uli.QuadPart = (ULONGLONG)(epoch_ms * 10000LL + 116444736000000000LL);
    FILETIME ft{}, local_ft{};
    ft.dwLowDateTime = uli.LowPart;
    ft.dwHighDateTime = uli.HighPart;
    SYSTEMTIME st{};
    if (FileTimeToLocalFileTime(&ft, &local_ft) && FileTimeToSystemTime(&local_ft, &st)) {
        return FormatStringW(L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
    }
    return L"--:--:--";
}

std::wstring FormatProductName(const std::wstring& s) {
    // grok.com usage-status product ids
    if (s == L"cursor") return L"Build";
    if (s == L"grok-bot") return L"Bot";
    if (s == L"grok-app-builder") return L"App Builder";
    // Grok CLI billing product names (legacy)
    if (s == L"GrokBuild") return L"Build";
    if (s == L"GrokChat") return L"Chat";
    if (s == L"GrokBot") return L"Bot";
    if (s == L"GrokImagine") return L"Imagine";
    return s;
}

void FillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& rect, float radius, const Gdiplus::Color& color) {
    Gdiplus::SolidBrush brush(color);
    Gdiplus::GraphicsPath path;
    float d = radius * 2.0f;
    if (d > rect.Width) d = rect.Width;
    if (d > rect.Height) d = rect.Height;
    path.AddArc(rect.X, rect.Y, d, d, 180, 90);
    path.AddArc(rect.GetRight() - d, rect.Y, d, d, 270, 90);
    path.AddArc(rect.GetRight() - d, rect.GetBottom() - d, d, d, 0, 90);
    path.AddArc(rect.X, rect.GetBottom() - d, d, d, 90, 90);
    path.CloseFigure();
    g.FillPath(&brush, &path);
}

void DrawRoundRectStroke(Gdiplus::Graphics& g, const Gdiplus::RectF& rect, float radius,
                         const Gdiplus::Color& color, float width) {
    Gdiplus::Pen pen(color, width);
    Gdiplus::GraphicsPath path;
    float d = radius * 2.0f;
    path.AddArc(rect.X, rect.Y, d, d, 180, 90);
    path.AddArc(rect.GetRight() - d, rect.Y, d, d, 270, 90);
    path.AddArc(rect.GetRight() - d, rect.GetBottom() - d, d, d, 0, 90);
    path.AddArc(rect.X, rect.GetBottom() - d, d, d, 90, 90);
    path.CloseFigure();
    g.DrawPath(&pen, &path);
}

// LayoutRects() already applies the per-window DPI scale, so both mouse lParam
// coordinates and these rectangles are in the same physical client pixels.
// Do NOT scale again here: doing so breaks hit testing whenever DPI != 96.
bool PointInRectPhysical(POINT pt, const RECT& r) {
    return pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom;
}
}  // namespace

WidgetWindow::~WidgetWindow() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (gdiplus_token_) {
        Gdiplus::GdiplusShutdown(gdiplus_token_);
        gdiplus_token_ = 0;
    }
}

bool WidgetWindow::Create(HINSTANCE hInst, const AppSettings& settings) {
    hinst_ = hInst;
    settings_ = settings;
    Gdiplus::GdiplusStartupInput gsi;
    Gdiplus::GdiplusStartup(&gdiplus_token_, &gsi, nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_WATCHER_ICON), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                 LR_DEFAULTCOLOR | LR_SHARED);
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_WATCHER_ICON), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                   LR_DEFAULTCOLOR | LR_SHARED);
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!wc.hIconSm) wc.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"GrokUsageFloatingWidget";
    RegisterClassExW(&wc);

    DWORD style = WS_POPUP;
    DWORD ex_style = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (settings_.always_on_top) ex_style |= WS_EX_TOPMOST;

    UINT sys_dpi = GetDpiForSystem();
    float init_scale = sys_dpi / 96.0f;
    const int rest_w = settings_.compact_mode ? compact_w_ : logical_w_;
    const int rest_h = settings_.compact_mode ? compact_h_ : logical_h_;
    int wpx = (int)std::round(rest_w * init_scale);
    int hpx = (int)std::round(rest_h * init_scale);
    int x = settings_.x;
    int y = settings_.y;
    if (x < 0 || y < 0) {
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        x = sw - wpx - (int)std::round(28 * init_scale);
        y = sh - hpx - (int)std::round(90 * init_scale);
    }

    hwnd_ = CreateWindowExW(ex_style, wc.lpszClassName, L"GrokUsage", style,
                            x, y, wpx, hpx,
                            nullptr, nullptr, hInst, this);
    if (!hwnd_) return false;
    settings_.x = x;
    settings_.y = y;
    compact_anchor_x_ = x;
    compact_anchor_y_ = y;
    hover_expanded_ = false;

    // A saved position may be on a secondary monitor with a different scale factor.
    // CreateWindowExW sizes using the system DPI; immediately reconcile with the
    // window's actual monitor DPI so the first paint isn't clipped on e.g. a 125%
    // secondary display.
    UINT actual_dpi = GetDpiForWindow(hwnd_);
    if (actual_dpi != 0 && actual_dpi != sys_dpi) {
        float actual_scale = actual_dpi / 96.0f;
        int aw = (int)std::round(rest_w * actual_scale);
        int ah = (int)std::round(rest_h * actual_scale);
        if (aw != wpx || ah != hpx) {
            SetWindowPos(hwnd_, nullptr, x, y, aw, ah, SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    int corner_pref = 2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner_pref, sizeof(corner_pref));
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

    SetTimer(hwnd_, kTimerCountdown, 1000, nullptr);
    SetTimer(hwnd_, kTimerHover, 80, nullptr);
    return true;
}

void WidgetWindow::Show() {
    if (hwnd_) {
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd_);
    }
}

void WidgetWindow::Hide() {
    if (hwnd_) {
        if (settings_.compact_mode && hover_expanded_) CollapseToCompact();
        hover_start_tick_ = 0;
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void WidgetWindow::ToggleVisible() {
    if (IsVisibleWindow()) Hide();
    else Show();
}

void WidgetWindow::SetSnapshot(const UsageSnapshot& snap) {
    snapshot_ = snap;
    if (hwnd_) {
        std::wstring tip = FormatStringW(L"Grok Weekly %.0f%% | %s",
                                         snapshot_.weekly_percent,
                                         FormatStringW(L"周期用量").c_str());
        (void)tip;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void WidgetWindow::SetRefreshing(bool refreshing) {
    refreshing_ = refreshing;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void WidgetWindow::ShowContextMenu() {
    BuildContextMenu();
}

void WidgetWindow::ApplySettings(const AppSettings& s) {
    const bool mode_changed = settings_.compact_mode != s.compact_mode;
    const bool was_hover_expanded = hover_expanded_;
    settings_ = s;
    if (hwnd_) {
        SetWindowPos(hwnd_, settings_.always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (mode_changed) {
            RECT rc{};
            GetWindowRect(hwnd_, &rc);
            const float dpi_scale = GetDpiForWindow(hwnd_) / 96.0f;
            hover_button_ = 0;
            tracking_mouse_ = false;
            suppress_next_click_ = false;
            compact_drag_pending_ = false;
            dragging_ = false;
            hover_start_tick_ = 0;
            if (settings_.compact_mode) {
                // Enter minimal mode at the current top-left position.
                hover_expanded_ = false;
                hover_suppressed_ = true;  // let the user see the compact drop area first
                compact_anchor_x_ = rc.left;
                compact_anchor_y_ = rc.top;
                settings_.x = compact_anchor_x_;
                settings_.y = compact_anchor_y_;
                int cw = (int)std::round(compact_w_ * dpi_scale);
                int ch = (int)std::round(compact_h_ * dpi_scale);
                SetWindowPos(hwnd_, nullptr, compact_anchor_x_, compact_anchor_y_, cw, ch,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            } else {
                // Enter full mode: if switching from a hover-expanded card, keep
                // where the expanded card is; otherwise expand from the compact anchor.
                int fx = was_hover_expanded ? rc.left : compact_anchor_x_;
                int fy = was_hover_expanded ? rc.top : compact_anchor_y_;
                hover_expanded_ = false;
                hover_suppressed_ = false;
                PositionFullWindow(fx, fy);
                RECT full_rc{};
                GetWindowRect(hwnd_, &full_rc);
                settings_.x = full_rc.left;
                settings_.y = full_rc.top;
            }
            if (callbacks_.on_position_changed) {
                callbacks_.on_position_changed(settings_.x, settings_.y);
            }
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void WidgetWindow::SavePositionTo(AppSettings& s) const {
    if (!hwnd_) return;
    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    if (settings_.compact_mode && hover_expanded_) {
        // The user dragged the hover-expanded view. Keep the compact card aligned
        // to the top-right part of where the full view ended up.
        const float s_dpi = GetDpiForWindow(hwnd_) / 96.0f;
        const int cw = (int)std::round(compact_w_ * s_dpi);
        s.x = rc.right - cw;
        s.y = rc.top;
    } else {
        s.x = rc.left;
        s.y = rc.top;
    }
}

void WidgetWindow::PositionFullWindow(int x, int y) {
    if (!hwnd_) return;
    const float dpi_scale = GetDpiForWindow(hwnd_) / 96.0f;
    const int fw = (int)std::round(logical_w_ * dpi_scale);
    const int fh = (int)std::round(logical_h_ * dpi_scale);

    POINT anchor{x, y};
    HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        if (x + fw > mi.rcWork.right) x = mi.rcWork.right - fw;
        if (y + fh > mi.rcWork.bottom) y = mi.rcWork.bottom - fh;
        if (x < mi.rcWork.left) x = mi.rcWork.left;
        if (y < mi.rcWork.top) y = mi.rcWork.top;
    }
    SetWindowPos(hwnd_, nullptr, x, y, fw, fh, SWP_NOZORDER | SWP_NOACTIVATE);
}

void WidgetWindow::ExpandFromCompact() {
    if (!hwnd_ || !settings_.compact_mode || hover_expanded_) return;
    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    compact_anchor_x_ = rc.left;
    compact_anchor_y_ = rc.top;
    hover_expanded_ = true;
    hover_button_ = 0;
    tracking_mouse_ = false;
    compact_drag_pending_ = false;
    hover_suppressed_ = false;
    hover_start_tick_ = 0;
    // If the user pressed the mouse in compact mode and dragged/hover-expanded,
    // do not interpret the corresponding button-up as a header button click.
    suppress_next_click_ = (GetKeyState(VK_LBUTTON) & 0x8000) != 0;
    PositionFullWindow(compact_anchor_x_, compact_anchor_y_);

    TRACKMOUSEEVENT tme{};
    tme.cbSize = sizeof(tme);
    tme.dwFlags = TME_LEAVE;
    tme.hwndTrack = hwnd_;
    TrackMouseEvent(&tme);
    tracking_mouse_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void WidgetWindow::CollapseToCompact() {
    if (!hwnd_ || !settings_.compact_mode || !hover_expanded_) return;
    const float dpi_scale = GetDpiForWindow(hwnd_) / 96.0f;
    const int cw = (int)std::round(compact_w_ * dpi_scale);
    const int ch = (int)std::round(compact_h_ * dpi_scale);
    hover_expanded_ = false;
    hover_button_ = 0;
    tracking_mouse_ = false;
    compact_drag_pending_ = false;
    suppress_next_click_ = false;
    hover_start_tick_ = 0;
    if (GetCapture() == hwnd_) ReleaseCapture();
    SetWindowPos(hwnd_, nullptr, compact_anchor_x_, compact_anchor_y_, cw, ch,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void WidgetWindow::BeginPendingCompactDrag() {
    if (!hwnd_ || !settings_.compact_mode || !hover_expanded_ || !compact_drag_pending_) return;
    POINT screen_pt{};
    if (!GetCursorPos(&screen_pt)) return;
    const float dpi_scale = GetDpiForWindow(hwnd_) / 96.0f;
    const int cw = (int)std::round(compact_w_ * dpi_scale);
    const int ch = (int)std::round(compact_h_ * dpi_scale);
    int nx = screen_pt.x - drag_offset_x_;
    int ny = screen_pt.y - drag_offset_y_;
    HMONITOR mon = MonitorFromPoint(screen_pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        const int max_x = std::max((int)mi.rcWork.left, (int)mi.rcWork.right - cw);
        const int max_y = std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - ch);
        nx = std::max((int)mi.rcWork.left, std::min(nx, max_x));
        ny = std::max((int)mi.rcWork.top, std::min(ny, max_y));
    }
    compact_drag_pending_ = false;
    hover_expanded_ = false;
    hover_button_ = 0;
    tracking_mouse_ = false;
    suppress_next_click_ = false;
    hover_suppressed_ = true;
    dragging_ = true;
    hover_start_tick_ = 0;
    compact_anchor_x_ = nx;
    compact_anchor_y_ = ny;
    if (GetCapture() != hwnd_) SetCapture(hwnd_);
    SetWindowPos(hwnd_, nullptr, nx, ny, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE);
    SetCursor(LoadCursor(nullptr, IDC_SIZEALL));
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void WidgetWindow::UpdateCompactHoverState() {
    if (!hwnd_ || !IsWindowVisible(hwnd_) || !settings_.compact_mode || menu_open_ ||
        dragging_ || compact_drag_pending_) {
        return;
    }
    POINT pt{};
    if (!GetCursorPos(&pt)) return;
    RECT rc{};
    if (!GetWindowRect(hwnd_, &rc)) return;
    const bool inside = PtInRect(&rc, pt) != FALSE;
    if (!inside) {
        hover_suppressed_ = false;
        hover_start_tick_ = 0;
        if (hover_expanded_) CollapseToCompact();
    } else if (hover_suppressed_) {
        // After a drag/mode switch, keep showing the compact drop area until the
        // pointer actually leaves it. Re-entering later expands on hover again.
        hover_start_tick_ = 0;
        return;
    } else if (!hover_expanded_) {
        // Require 0.85 seconds of continuous dwell before expanding. Brushing past
        // the mini card or crossing it while aiming elsewhere must not pop open
        // the full panel. Moving inside the card does not reset the timer; only
        // actually leaving the card does (handled above).
        const ULONGLONG now = GetTickCount64();
        if (hover_start_tick_ == 0) {
            hover_start_tick_ = now;
        } else if (now - hover_start_tick_ >= 850ULL) {
            ExpandFromCompact();
        }
    }
}

void WidgetWindow::LayoutRects(float dpi_scale, RECT& btn_refresh, RECT& btn_menu,
                               RECT& btn_hide, RECT& btn_close) const {
    int w = (int)std::round(logical_w_ * dpi_scale);
    int margin = (int)std::round(12 * dpi_scale);
    int size = (int)std::round(24 * dpi_scale);
    int gap = (int)std::round(4 * dpi_scale);

    btn_close = {w - margin - size, margin, w - margin, margin + size};
    btn_hide = {btn_close.left - gap - size, margin, btn_close.left - gap, margin + size};
    btn_menu = {btn_hide.left - gap - size, margin, btn_hide.left - gap, margin + size};
    btn_refresh = {btn_menu.left - gap - size, margin, btn_menu.left - gap, margin + size};
}

LRESULT CALLBACK WidgetWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WidgetWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<WidgetWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<WidgetWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT WidgetWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_TIMER:
        if (wParam == kTimerCountdown) {
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (wParam == kTimerHover) {
            UpdateCompactHoverState();
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd_, &ps);
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        int w = rc.right, h = rc.bottom;
        HDC mem_dc = CreateCompatibleDC(hdc);
        HBITMAP mem_bmp = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP old_bmp = (HBITMAP)SelectObject(mem_dc, mem_bmp);
        FillRect(mem_dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));

        float dpi_scale = GetDpiForWindow(hwnd_) / 96.0f;
        {
            Gdiplus::Graphics g(mem_dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
            DrawCard(g, dpi_scale);
        }

        BitBlt(hdc, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
        SelectObject(mem_dc, old_bmp);
        DeleteObject(mem_bmp);
        DeleteDC(mem_dc);
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (compact_drag_pending_) {
            // A press on the hover-expanded background is only a potential drag.
            // Until the pointer actually travels beyond the system drag threshold it
            // must behave as a plain click: no shrink, no reposition, no capture leak.
            POINT screen_pt{};
            if (!GetCursorPos(&screen_pt)) return 0;
            const int dx = std::abs(screen_pt.x - compact_press_screen_.x);
            const int dy = std::abs(screen_pt.y - compact_press_screen_.y);
            const int cx_drag = std::max(4, GetSystemMetrics(SM_CXDRAG));
            const int cy_drag = std::max(4, GetSystemMetrics(SM_CYDRAG));
            if (dx >= cx_drag || dy >= cy_drag) {
                BeginPendingCompactDrag();
            }
            return 0;
        }
        if (dragging_ && settings_.compact_mode) {
            POINT screen_pt{};
            if (!GetCursorPos(&screen_pt)) return 0;
            const float dpi_scale = GetDpiForWindow(hwnd_) / 96.0f;
            const int cw = (int)std::round(compact_w_ * dpi_scale);
            const int ch = (int)std::round(compact_h_ * dpi_scale);
            int nx = screen_pt.x - drag_offset_x_;
            int ny = screen_pt.y - drag_offset_y_;
            HMONITOR mon = MonitorFromPoint(screen_pt, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (mon && GetMonitorInfoW(mon, &mi)) {
                const int max_x = std::max((int)mi.rcWork.left, (int)mi.rcWork.right - cw);
                const int max_y = std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - ch);
                nx = std::max((int)mi.rcWork.left, std::min(nx, max_x));
                ny = std::max((int)mi.rcWork.top, std::min(ny, max_y));
            }
            SetWindowPos(hwnd_, nullptr, nx, ny, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        if (settings_.compact_mode && !hover_expanded_) {
            if (!hover_suppressed_ && hover_start_tick_ == 0) {
                hover_start_tick_ = GetTickCount64();
            }
            return 0;
        }
        if (!tracking_mouse_) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
            TrackMouseEvent(&tme);
            tracking_mouse_ = true;
        }
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        RECT r1, r2, r3, r4;
        float s = GetDpiForWindow(hwnd_) / 96.0f;
        LayoutRects(s, r1, r2, r3, r4);
        int h = 0;
        if (PointInRectPhysical(pt, r1)) h = kBtnRefresh;
        else if (PointInRectPhysical(pt, r2)) h = kBtnMenu;
        else if (PointInRectPhysical(pt, r3)) h = kBtnHide;
        else if (PointInRectPhysical(pt, r4)) h = kBtnClose;
        if (h != hover_button_) {
            hover_button_ = h;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        const bool compact_drag_ready = settings_.compact_mode && hover_expanded_ && h == 0;
        SetCursor(LoadCursor(nullptr, h ? IDC_HAND : (compact_drag_ready ? IDC_SIZEALL : IDC_ARROW)));
        return 0;
    }

    case WM_LBUTTONDOWN: {
        if (settings_.compact_mode && hover_expanded_) {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            RECT r1, r2, r3, r4;
            LayoutRects(GetDpiForWindow(hwnd_) / 96.0f, r1, r2, r3, r4);
            const bool on_button =
                PointInRectPhysical(pt, r1) || PointInRectPhysical(pt, r2) ||
                PointInRectPhysical(pt, r3) || PointInRectPhysical(pt, r4);
            if (!on_button) {
                // Remember the press as a potential compact drag. Do not shrink or
                // move anything yet: a click without pointer movement must leave the
                // expanded panel exactly where it is. BeginPendingCompactDrag()
                // takes over once the pointer crosses the drag threshold.
                POINT screen_pt{};
                if (!GetCursorPos(&screen_pt)) return 0;
                const float dpi_scale = GetDpiForWindow(hwnd_) / 96.0f;
                const int cw = (int)std::round(compact_w_ * dpi_scale);
                const int ch = (int)std::round(compact_h_ * dpi_scale);
                drag_offset_x_ = std::max(0, std::min((int)pt.x, cw - 1));
                drag_offset_y_ = std::max(0, std::min((int)pt.y, ch - 1));
                compact_press_screen_ = screen_pt;
                compact_drag_pending_ = true;
                SetCapture(hwnd_);
                return 0;
            }
        }
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }

    case WM_NCLBUTTONDOWN:
        // DefWindowProc starts the native move loop for HTCAPTION. In compact
        // resting mode this is already a compact-size drag; keep hover from
        // expanding the card while the move loop is active.
        if (settings_.compact_mode && (UINT)wParam == HTCAPTION) {
            dragging_ = true;
            hover_suppressed_ = true;
            hover_start_tick_ = 0;
        }
        return DefWindowProcW(hwnd_, msg, wParam, lParam);

    case WM_ENTERSIZEMOVE:
        if (settings_.compact_mode) dragging_ = true;
        return 0;

    case WM_MOUSELEAVE:
        tracking_mouse_ = false;
        hover_button_ = 0;
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;

    case WM_LBUTTONUP: {
        if (compact_drag_pending_) {
            // Plain click on the expanded background: keep the panel expanded and
            // in place; dropping capture restores normal hover handling.
            compact_drag_pending_ = false;
            ReleaseCapture();
            return 0;
        }
        if (dragging_) {
            dragging_ = false;
            ReleaseCapture();
            SavePositionTo(settings_);
            compact_anchor_x_ = settings_.x;
            compact_anchor_y_ = settings_.y;
            hover_suppressed_ = true;
            hover_button_ = 0;
            tracking_mouse_ = false;
            hover_start_tick_ = 0;
            if (callbacks_.on_position_changed) {
                callbacks_.on_position_changed(settings_.x, settings_.y);
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        if (suppress_next_click_) {
            suppress_next_click_ = false;
            return 0;
        }
        if (IsCompactResting()) return 0;
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        RECT r1, r2, r3, r4;
        float s = GetDpiForWindow(hwnd_) / 96.0f;
        LayoutRects(s, r1, r2, r3, r4);
        if (PointInRectPhysical(pt, r1)) {
            if (callbacks_.on_refresh_now) callbacks_.on_refresh_now();
        } else if (PointInRectPhysical(pt, r2)) {
            BuildContextMenu();
        } else if (PointInRectPhysical(pt, r3)) {
            Hide();
        } else if (PointInRectPhysical(pt, r4)) {
            if (callbacks_.on_menu_command) callbacks_.on_menu_command(CMD_QUIT);
        }
        return 0;
    }

    case WM_NCHITTEST: {
        // Allow dragging by the card background (everything except buttons).
        if (IsCompactResting()) return HTCAPTION;
        POINT screen_pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        POINT client_pt = screen_pt;
        ScreenToClient(hwnd_, &client_pt);
        RECT r1, r2, r3, r4;
        float s = GetDpiForWindow(hwnd_) / 96.0f;
        LayoutRects(s, r1, r2, r3, r4);
        if (PointInRectPhysical(client_pt, r1) || PointInRectPhysical(client_pt, r2) ||
            PointInRectPhysical(client_pt, r3) || PointInRectPhysical(client_pt, r4)) {
            return HTCLIENT;
        }
        // In hover-expanded compact mode the background is handled by our own
        // drag code so it can shrink to compact dimensions before moving.
        if (settings_.compact_mode) return HTCLIENT;
        return HTCAPTION;
    }

    case WM_CAPTURECHANGED:
        compact_drag_pending_ = false;
        if (dragging_) {
            dragging_ = false;
            SavePositionTo(settings_);
            if (settings_.compact_mode) {
                compact_anchor_x_ = settings_.x;
                compact_anchor_y_ = settings_.y;
                hover_suppressed_ = true;
                hover_start_tick_ = 0;
            }
            if (callbacks_.on_position_changed) {
                callbacks_.on_position_changed(settings_.x, settings_.y);
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;

    case WM_EXITSIZEMOVE:
        dragging_ = false;
        SavePositionTo(settings_);
        if (settings_.compact_mode) {
            compact_anchor_x_ = settings_.x;
            compact_anchor_y_ = settings_.y;
            hover_suppressed_ = true;
            hover_start_tick_ = 0;
        }
        if (callbacks_.on_position_changed) {
            callbacks_.on_position_changed(settings_.x, settings_.y);
        }
        return 0;

    case WM_DPICHANGED: {
        auto* suggested = reinterpret_cast<RECT*>(lParam);
        if (suggested) {
            SetWindowPos(hwnd_, nullptr,
                         suggested->left, suggested->top,
                         suggested->right - suggested->left,
                         suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            if (settings_.compact_mode && hover_expanded_) {
                UINT new_dpi = HIWORD((UINT)wParam);
                if (new_dpi == 0) new_dpi = GetDpiForWindow(hwnd_);
                const int cw = (int)std::round(compact_w_ * (new_dpi / 96.0f));
                settings_.x = suggested->right - cw;
                settings_.y = suggested->top;
                compact_anchor_x_ = settings_.x;
                compact_anchor_y_ = settings_.y;
            } else {
                settings_.x = suggested->left;
                settings_.y = suggested->top;
                if (settings_.compact_mode) {
                    compact_anchor_x_ = settings_.x;
                    compact_anchor_y_ = settings_.y;
                }
            }
            if (callbacks_.on_position_changed) {
                callbacks_.on_position_changed(settings_.x, settings_.y);
            }
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    }

    case WM_CONTEXTMENU:
        BuildContextMenu();
        return 0;

    case WM_COMMAND:
        if (callbacks_.on_menu_command) {
            callbacks_.on_menu_command((UINT)LOWORD(wParam));
        }
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd_, kTimerCountdown);
        KillTimer(hwnd_, kTimerHover);
        return 0;

    default:
        if (msg >= WM_APP && callbacks_.on_custom_message) {
            return callbacks_.on_custom_message(msg, wParam, lParam);
        }
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

void WidgetWindow::BuildContextMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, CMD_REFRESH_NOW, L"立即刷新");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU mode_menu = CreatePopupMenu();
    AppendMenuW(mode_menu, MF_STRING | (!settings_.compact_mode ? MF_CHECKED : MF_UNCHECKED),
                CMD_MODE_FULL, L"完整模式");
    AppendMenuW(mode_menu, MF_STRING | (settings_.compact_mode ? MF_CHECKED : MF_UNCHECKED),
                CMD_MODE_COMPACT, L"极简模式（悬停 0.85 秒展开）");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)mode_menu, L"显示模式");

    AppendMenuW(menu, MF_STRING | (settings_.always_on_top ? MF_CHECKED : MF_UNCHECKED),
                CMD_TOGGLE_TOPMOST, L"窗口置顶");
    AppendMenuW(menu, MF_STRING | (settings_.auto_start ? MF_CHECKED : MF_UNCHECKED),
                CMD_TOGGLE_AUTOSTART, L"开机自动启动");

    HMENU sub = CreatePopupMenu();
    AppendMenuW(sub, MF_STRING | (settings_.refresh_interval_sec == 30 ? MF_CHECKED : MF_UNCHECKED),
                CMD_INTERVAL_30, L"30 秒");
    AppendMenuW(sub, MF_STRING | (settings_.refresh_interval_sec == 60 ? MF_CHECKED : MF_UNCHECKED),
                CMD_INTERVAL_60, L"60 秒");
    AppendMenuW(sub, MF_STRING | (settings_.refresh_interval_sec == 300 ? MF_CHECKED : MF_UNCHECKED),
                CMD_INTERVAL_300, L"5 分钟");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, L"自动刷新间隔");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_LOGIN_DASHBOARD, L"登录 / 重新登录 Grok 仪表盘");
    AppendMenuW(menu, MF_STRING, CMD_OPEN_WEB_DASHBOARD, L"在浏览器中打开 Usage 页面");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_SHOW_HIDE, IsVisibleWindow() ? L"隐藏悬浮窗" : L"显示悬浮窗");
    AppendMenuW(menu, MF_STRING, CMD_QUIT, L"退出");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    hover_start_tick_ = 0;
    menu_open_ = true;
    int cmd = (int)TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_RETURNCMD,
                                  pt.x, pt.y, 0, hwnd_, nullptr);
    menu_open_ = false;
    hover_start_tick_ = 0;
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    if (cmd != 0 && callbacks_.on_menu_command) {
        callbacks_.on_menu_command((UINT)cmd);
    }
    DestroyMenu(mode_menu);
    DestroyMenu(sub);
    DestroyMenu(menu);
}

void WidgetWindow::DrawCompactCard(Gdiplus::Graphics& g, float s) {
    using namespace Gdiplus;

    const int w = (int)std::round(compact_w_ * s);
    const int h = (int)std::round(compact_h_ * s);

    FillRoundRect(g, RectF(0, 0, (REAL)w, (REAL)h), 8.0f * s, Color(255, 24, 26, 32));
    DrawRoundRectStroke(g, RectF(0.5f, 0.5f, (REAL)w - 1, (REAL)h - 1), 8.0f * s,
                        Color(255, 52, 56, 68), 1.0f);

    FontFamily family_cn(L"Microsoft YaHei UI");
    FontFamily family_num(L"Segoe UI");

    auto DrawCentered = [&](const std::wstring& text, float x, float y, float width,
                            float height, float size_px, const Color& color,
                            FontStyle style = FontStyleRegular,
                            FontFamily* fam = nullptr) {
        Font font(fam ? fam : &family_cn, size_px * s, style, UnitPixel);
        SolidBrush brush(color);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        sf.SetLineAlignment(StringAlignmentCenter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(text.c_str(), -1, &font,
                     RectF(x * s, y * s, width * s, height * s), &sf, &brush);
    };

    const Color muted(255, 161, 161, 170);
    const Color white(255, 244, 244, 245);
    const Color divider_color(255, 44, 48, 58);

    // Two exactly 40px-wide halves at 96 DPI: a circular progress ring with the
    // percentage centred inside it on the left, reset time on the right (date on
    // line 1, HH:MM on line 2). No title, buttons, countdown or tokens.
    Pen divider(divider_color, 1.0f);
    g.DrawLine(&divider, 40 * s, 7 * s, 40 * s, 33 * s);

    // GDI+ arc uses a 32px circle centred at (20,20); a 3.2px round-capped stroke
    // gives an outer diameter of ~35px, leaving a 2.5px margin inside the 40px half.
    const float ring_x = 4.0f;
    const float ring_y = 4.0f;
    const float ring_d = 32.0f;
    Pen track_pen(Color(255, 49, 53, 67), 3.2f * s);
    g.DrawEllipse(&track_pen, ring_x * s, ring_y * s, ring_d * s, ring_d * s);

    if (snapshot_.has_data) {
        std::wstring pct_str = FormatStringW(L"%.0f%%", snapshot_.weekly_percent);
        Color ring_color(255, 56, 189, 248);
        if (snapshot_.weekly_percent >= 85.0) ring_color = Color(255, 248, 113, 113);
        else if (snapshot_.weekly_percent >= 60.0) ring_color = Color(255, 251, 191, 36);
        const double clamped = std::max(0.0, std::min(100.0, snapshot_.weekly_percent));
        if (clamped > 0.01) {
            REAL sweep = (REAL)(clamped * 3.6);
            if (sweep > 359.5f) sweep = 359.5f;
            Pen progress_pen(ring_color, 3.2f * s);
            progress_pen.SetStartCap(LineCapRound);
            progress_pen.SetEndCap(LineCapRound);
            g.DrawArc(&progress_pen, ring_x * s, ring_y * s, ring_d * s, ring_d * s,
                      -90.0f, sweep);
        }
        // Keep the number inside the ring; shrink slightly only for 100%.
        const float pct_size = (snapshot_.weekly_percent >= 99.5) ? 10.0f : 12.0f;
        DrawCentered(pct_str, 0, 0, 40, 40, pct_size, white, FontStyleBold, &family_num);

        std::wstring full_time = FormatLocalDateTime(snapshot_.period_end_ms);
        std::wstring md = full_time.size() >= 16 ? full_time.substr(5, 5) : L"--:--";
        std::wstring hm = full_time.size() >= 16 ? full_time.substr(11, 5) : L"--:--";
        DrawCentered(md, 40, 1, 40, 19, 10.5f, Color(255, 183, 185, 198), FontStyleBold, &family_num);
        DrawCentered(hm, 40, 19, 40, 20, 12.0f, Color(255, 235, 235, 239),
                     FontStyleBold, &family_num);
    } else {
        DrawCentered(L"--", 0, 0, 40, 40, 12.0f,
                     Color(255, 125, 132, 152), FontStyleBold, &family_num);
        DrawCentered(L"Resets", 40, 3, 40, 17, 9.0f, muted, FontStyleBold, &family_num);
        std::wstring pending = snapshot_.need_login ? L"登录" : (refreshing_ ? L"…" : L"--");
        DrawCentered(pending, 40, 19, 40, 18, 11.0f, white, FontStyleBold);
    }
}

void WidgetWindow::DrawCard(Gdiplus::Graphics& g, float s) {
    using namespace Gdiplus;

    if (settings_.compact_mode && !hover_expanded_) {
        DrawCompactCard(g, s);
        return;
    }

    int w = (int)std::round(logical_w_ * s);
    int h = (int)std::round(logical_h_ * s);

    // Background card
    FillRoundRect(g, RectF(0, 0, (REAL)w, (REAL)h), 12.0f * s, Color(255, 24, 26, 32));
    DrawRoundRectStroke(g, RectF(0.5f, 0.5f, (REAL)w - 1, (REAL)h - 1), 12.0f * s,
                        Color(255, 52, 56, 68), 1.0f);

    FontFamily family_cn(L"Microsoft YaHei UI");
    FontFamily family_num(L"Segoe UI");
    FontFamily family_mono(L"Consolas");

    auto DrawText = [&](const std::wstring& text, float x, float y, float size_px,
                        const Color& color, FontStyle style = FontStyleRegular,
                        FontFamily* fam = nullptr) {
        Font font(fam ? fam : &family_cn, size_px * s, style, UnitPixel);
        SolidBrush brush(color);
        StringFormat sf;
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(text.c_str(), -1, &font, PointF(x * s, y * s), &sf, &brush);
    };

    auto DrawTextRight = [&](const std::wstring& text, float right_x, float y, float size_px,
                             const Color& color, FontStyle style = FontStyleRegular,
                             FontFamily* fam = nullptr) {
        Font font(fam ? fam : &family_cn, size_px * s, style, UnitPixel);
        SolidBrush brush(color);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentFar);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(text.c_str(), -1, &font, PointF(right_x * s, y * s), &sf, &brush);
    };

    // Status dot color
    Color dot_color(255, 34, 197, 94);
    if (snapshot_.need_login) dot_color = Color(255, 245, 158, 11);
    else if (refreshing_ || snapshot_.loading) dot_color = Color(255, 56, 189, 248);
    else if (snapshot_.stale || !snapshot_.has_data) dot_color = Color(255, 239, 68, 68);
    else if (snapshot_.weekly_percent >= 85.0) dot_color = Color(255, 239, 68, 68);
    else if (snapshot_.weekly_percent >= 60.0) dot_color = Color(255, 245, 158, 11);

    SolidBrush dot_brush(dot_color);
    g.FillEllipse(&dot_brush, 18 * s, 25 * s, 8 * s, 8 * s);

    DrawText(L"GrokUsage", 33, 18, 15, Color(255, 244, 244, 245), FontStyleBold);

    // Header buttons
    RECT r1, r2, r3, r4;
    LayoutRects(s, r1, r2, r3, r4);
    int hover_btns[4] = {kBtnRefresh, kBtnMenu, kBtnHide, kBtnClose};
    RECT rects[4] = {r1, r2, r3, r4};
    for (int i = 0; i < 4; ++i) {
        if (hover_button_ == hover_btns[i]) {
            FillRoundRect(g, RectF((REAL)rects[i].left, (REAL)rects[i].top,
                                  (REAL)(rects[i].right - rects[i].left),
                                  (REAL)(rects[i].bottom - rects[i].top)),
                          5 * s, Color(35, 255, 255, 255));
        }
    }

    // Draw simple vector icons for refresh, menu, hide, close
    Pen icon_pen(Color(255, 161, 161, 170), 1.6f * s);
    icon_pen.SetStartCap(LineCapRound);
    icon_pen.SetEndCap(LineCapRound);
    if (refreshing_) {
        icon_pen.SetColor(Color(255, 56, 189, 248));
        // spinning-ish arc based on current time
        int angle = (int)((GetTickCount64() / 5) % 360);
        g.DrawArc(&icon_pen, r1.left + 6 * s, r1.top + 6 * s, 12 * s, 12 * s, (REAL)angle, 260.0f);
    } else {
        g.DrawArc(&icon_pen, r1.left + 5.5f * s, r1.top + 5.5f * s, 13 * s, 13 * s, 35.0f, 295.0f);
        // arrowhead at top-right of arc
        int cx = (r1.left + r1.right) / 2, cy = (r1.top + r1.bottom) / 2;
        (void)cx; (void)cy;
        g.DrawLine(&icon_pen, (REAL)(r1.right - 9 * s), (REAL)(r1.top + 5.5f * s),
                   (REAL)(r1.right - 5.5f * s), (REAL)(r1.top + 5.5f * s));
        g.DrawLine(&icon_pen, (REAL)(r1.right - 5.5f * s), (REAL)(r1.top + 5.5f * s),
                   (REAL)(r1.right - 5.5f * s), (REAL)(r1.top + 9.5f * s));
    }
    // Menu: 3 dots horizontal
    int my = (r2.top + r2.bottom) / 2;
    SolidBrush muted_brush(Color(255, 161, 161, 170));
    for (int k = 0; k < 3; ++k) {
        g.FillEllipse(&muted_brush, (REAL)(r2.left + (7 + k * 5) * s), (REAL)my - 1 * s, 2.2f * s, 2.2f * s);
    }
    // Hide (minimize dash)
    g.DrawLine(&icon_pen, (REAL)(r3.left + 7 * s), (REAL)my, (REAL)(r3.right - 7 * s), (REAL)my);
    // Close X
    Pen close_pen(Color(255, hover_button_ == kBtnClose ? 239 : 161,
                       hover_button_ == kBtnClose ? 68 : 161,
                       hover_button_ == kBtnClose ? 68 : 170), 1.6f * s);
    g.DrawLine(&close_pen, (REAL)(r4.left + 8 * s), (REAL)(r4.top + 8 * s),
               (REAL)(r4.right - 8 * s), (REAL)(r4.bottom - 8 * s));
    g.DrawLine(&close_pen, (REAL)(r4.left + 8 * s), (REAL)(r4.bottom - 8 * s),
               (REAL)(r4.right - 8 * s), (REAL)(r4.top + 8 * s));

    // Weekly included usage section
    DrawText(L"Weekly included usage", 20, 50, 13, Color(255, 161, 161, 170));

    if (snapshot_.has_data) {
        std::wstring pct_str = FormatStringW(L"%.0f%%", snapshot_.weekly_percent);
        Color pct_color(255, 244, 244, 245);
        if (snapshot_.weekly_percent >= 85.0) pct_color = Color(255, 248, 113, 113);
        else if (snapshot_.weekly_percent >= 60.0) pct_color = Color(255, 251, 191, 36);
        DrawText(pct_str, 20, 68, 34, pct_color, FontStyleBold, &family_num);

        std::wstring remain_str = FormatStringW(L"剩余可用约 %.0f%%",
                                                std::max(0.0, 100.0 - snapshot_.weekly_percent));
        DrawTextRight(remain_str, logical_w_ - 20, 84, 12, Color(255, 161, 161, 170));

        // Progress bar
        RectF track(20 * s, 114 * s, (logical_w_ - 40) * s, 8 * s);
        FillRoundRect(g, track, 4 * s, Color(255, 44, 48, 58));
        double clamped = std::max(0.0, std::min(100.0, snapshot_.weekly_percent));
        if (clamped > 0.0) {
            float fw = std::max(8.0f * s, (REAL)(track.Width * clamped / 100.0));
            Color c1(255, 56, 189, 248), c2(255, 99, 102, 241);
            if (snapshot_.weekly_percent >= 85.0) { c1 = Color(255, 239, 68, 68); c2 = Color(255, 248, 113, 113); }
            else if (snapshot_.weekly_percent >= 60.0) { c1 = Color(255, 245, 158, 11); c2 = Color(255, 251, 191, 36); }
            LinearGradientBrush brush(RectF(20 * s, 114 * s, fw, 8 * s), c1, c2, LinearGradientModeHorizontal);
            GraphicsPath p;
            float rr = 4 * s, d = 2 * rr;
            p.AddArc(20 * s, 114 * s, d, d, 180, 90);
            p.AddArc(20 * s + fw - d, 114 * s, d, d, 270, 90);
            p.AddArc(20 * s + fw - d, 114 * s + 8 * s - d, d, d, 0, 90);
            p.AddArc(20 * s, 114 * s + 8 * s - d, d, d, 90, 90);
            p.CloseFigure();
            g.FillPath(&brush, &p);
        }

        // Resets
        DrawText(L"Resets", 20, 136, 13, Color(255, 161, 161, 170));
        DrawTextRight(FormatLocalDateTime(snapshot_.period_end_ms), logical_w_ - 20, 135, 13,
                      Color(255, 228, 228, 231), FontStyleBold, &family_num);

        int64_t now = CurrentUnixMs();
        std::wstring cd = Utf8ToWide(FormatCountdown(snapshot_.period_end_ms - now));
        DrawText(L"重置倒计时", 20, 158, 12, Color(255, 113, 113, 128));
        DrawTextRight(L"剩余 " + cd, logical_w_ - 20, 157, 12,
                      Color(255, 161, 161, 170), FontStyleRegular, &family_num);
    } else {
        std::wstring msg = snapshot_.need_login ? L"需要登录 Grok 仪表盘"
                                               : (refreshing_ ? L"正在获取数据…" : L"暂无数据");
        DrawText(msg, 20, 76, 20, Color(255, 228, 228, 231), FontStyleBold);
        DrawText(snapshot_.need_login ? L"右键菜单可登录或立即刷新"
                                      : L"右键菜单可立即刷新",
                 20, 114, 12, Color(255, 113, 113, 128));
    }

    // Tokens section divider
    Pen div_pen(Color(255, 44, 48, 58), 1.0f);
    g.DrawLine(&div_pen, 20 * s, 186 * s, (logical_w_ - 20) * s, 186 * s);

    DrawText(L"本周期已用 Tokens", 20, 196, 13, Color(255, 161, 161, 170));

    if (snapshot_.has_data && snapshot_.has_tokens) {
        std::string short_str = FormatTokensShort(snapshot_.tokens_total);
        DrawText(Utf8ToWide(short_str), 20, 216, 28, Color(255, 56, 189, 248), FontStyleBold, &family_num);
        DrawText(Utf8ToWide(FormatTokensGrouped(snapshot_.tokens_total)) + L" tokens",
                 20, 248, 12, Color(255, 148, 155, 174), FontStyleRegular, &family_mono);

        // Right side shows Included share if distinct, else exact grouped count
        if (!snapshot_.token_status_text.empty()) {
            DrawTextRight(snapshot_.token_status_text, logical_w_ - 20, 232, 12,
                          Color(255, 245, 158, 11), FontStyleBold);
        } else if (snapshot_.tokens_included > 0 && snapshot_.tokens_included != snapshot_.tokens_total) {
            std::wstring inc = L"Included " + Utf8ToWide(FormatTokensShort(snapshot_.tokens_included));
            DrawTextRight(inc, logical_w_ - 20, 232, 13, Color(255, 161, 161, 170), FontStyleRegular, &family_num);
        } else if (snapshot_.tokens_included > 0) {
            DrawTextRight(L"全部为 Included", logical_w_ - 20, 232, 12,
                          Color(255, 161, 161, 170));
        } else {
            DrawTextRight(L"全部为 Total", logical_w_ - 20, 232, 12,
                          Color(255, 161, 161, 170));
        }
    } else {
        std::wstring tval = L"--";
        DrawText(tval, 20, 218, 26, Color(255, 113, 113, 128), FontStyleBold, &family_num);
        std::wstring hint = snapshot_.token_status_text.empty() ? L"登录后显示周期内 token 统计"
                                                                : snapshot_.token_status_text;
        DrawTextRight(hint, logical_w_ - 20, 232, 11, Color(255, 113, 113, 128));
    }

    // Footer
    g.DrawLine(&div_pen, 20 * s, 278 * s, (logical_w_ - 20) * s, 278 * s);

    std::wstring footer_l;
    int64_t footer_time = snapshot_.has_tokens && snapshot_.tokens_updated_ms > 0
                              ? snapshot_.tokens_updated_ms
                              : snapshot_.last_updated_ms;
    bool footer_stale = snapshot_.stale || (snapshot_.has_tokens && snapshot_.tokens_stale);
    if (footer_time > 0) {
        footer_l = L"更新于 " + FormatClock(footer_time) + (footer_stale ? L" (旧数据)" : L"");
    } else {
        footer_l = L"尚未更新";
    }
    DrawText(footer_l, 20, 287, 11, Color(255, 130, 130, 145));

    if (!snapshot_.status_text.empty()) {
        DrawTextRight(snapshot_.status_text, logical_w_ - 20, 287, 11,
                      snapshot_.need_login || snapshot_.stale ? Color(255, 245, 158, 11) : Color(255, 161, 161, 170));
    } else if (!snapshot_.products.empty() && snapshot_.has_data) {
        std::wstring prod_summary;
        for (size_t i = 0; i < snapshot_.products.size() && i < 3; ++i) {
            if (i > 0) prod_summary += L" · ";
            prod_summary += FormatProductName(snapshot_.products[i].name);
            prod_summary += FormatStringW(L" %.0f%%", snapshot_.products[i].percent);
        }
        DrawTextRight(prod_summary, logical_w_ - 20, 287, 11, Color(255, 161, 161, 170));
    }
}
