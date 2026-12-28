#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <functional>

#include "app_state.hpp"

enum WidgetMenuCommand : UINT {
    CMD_REFRESH_NOW = 1001,
    CMD_TOGGLE_TOPMOST = 1002,
    CMD_LOGIN_DASHBOARD = 1003,
    CMD_OPEN_WEB_DASHBOARD = 1004,
    CMD_TOGGLE_AUTOSTART = 1005,
    CMD_MODE_FULL = 1006,
    CMD_MODE_COMPACT = 1007,
    CMD_INTERVAL_30 = 1011,
    CMD_INTERVAL_60 = 1012,
    CMD_INTERVAL_300 = 1013,
    CMD_SHOW_HIDE = 1014,
    CMD_QUIT = 1015,
};

struct WidgetCallbacks {
    std::function<void()> on_refresh_now;
    std::function<void(UINT)> on_menu_command;
    std::function<void(int, int)> on_position_changed;
    std::function<LRESULT(UINT, WPARAM, LPARAM)> on_custom_message;
};

class WidgetWindow {
public:
    WidgetWindow() = default;
    ~WidgetWindow();

    bool Create(HINSTANCE hInst, const AppSettings& settings);
    HWND Hwnd() const { return hwnd_; }
    void Show();
    void Hide();
    void ToggleVisible();
    bool IsVisibleWindow() const { return hwnd_ && IsWindowVisible(hwnd_); }

    void SetSnapshot(const UsageSnapshot& snap);
    UsageSnapshot Snapshot() const { return snapshot_; }
    void SetRefreshing(bool refreshing);
    void SetCallbacks(const WidgetCallbacks& cbs) { callbacks_ = cbs; }
    void ShowContextMenu();
    void ApplySettings(const AppSettings& s);
    void SavePositionTo(AppSettings& s) const;

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void Paint();
    void DrawCard(Gdiplus::Graphics& g, float dpi_scale);
    void DrawCompactCard(Gdiplus::Graphics& g, float dpi_scale);
    void LayoutRects(float dpi_scale, RECT& btn_refresh, RECT& btn_menu, RECT& btn_hide, RECT& btn_close) const;
    void BuildContextMenu();
    void ExpandFromCompact();
    void CollapseToCompact();
    void BeginPendingCompactDrag();
    void UpdateCompactHoverState();
    bool IsCompactResting() const { return settings_.compact_mode && !hover_expanded_; }
    void PositionFullWindow(int x, int y);

    HINSTANCE hinst_ = nullptr;
    HWND hwnd_ = nullptr;
    ULONG_PTR gdiplus_token_ = 0;
    int logical_w_ = 380;
    int logical_h_ = 312;
    int compact_w_ = 80;
    int compact_h_ = 40;

    UsageSnapshot snapshot_;
    AppSettings settings_;
    WidgetCallbacks callbacks_;
    bool refreshing_ = false;
    bool hover_expanded_ = false;
    bool suppress_next_click_ = false;
    bool compact_drag_pending_ = false;
    bool menu_open_ = false;
    bool dragging_ = false;
    bool hover_suppressed_ = false;
    ULONGLONG hover_start_tick_ = 0;
    int drag_offset_x_ = 0;
    int drag_offset_y_ = 0;
    POINT compact_press_screen_{};
    int compact_anchor_x_ = 0;
    int compact_anchor_y_ = 0;
    bool tracking_mouse_ = false;
    int hover_button_ = 0;  // 1 refresh, 2 menu, 3 hide, 4 close
    int btn_refresh_px_ = 24;
    int hover_tip_shown_ = 0;

    bool ConstructMenuShown() const { return false; }
};
