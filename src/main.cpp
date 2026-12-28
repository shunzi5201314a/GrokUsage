#include <windows.h>
#include <shellapi.h>
#include <objbase.h>

#include <fstream>
#include <memory>

#include "app_state.hpp"
#include "app_resource.h"
#include "dashboard_usage.hpp"
#include "settings.hpp"
#include "web_session.hpp"
#include "widget_window.hpp"

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace {
constexpr UINT WM_APP_WEEKLY_DONE = WM_APP + 0x60;
constexpr UINT WM_APP_TRAY = WM_APP + 0x61;
constexpr UINT WM_APP_TOKENS_DONE = WM_APP + 0x62;
constexpr UINT TRAY_ICON_ID = 1;
constexpr UINT_PTR TIMER_PERIODIC = 100;
constexpr UINT_PTR TIMER_WEB_POLL = 101;
constexpr UINT_PTR TIMER_LOGIN_REFRESH = 102;
constexpr wchar_t APP_WINDOW_CLASS[] = L"GrokUsageAppMessageWindow";

std::wstring GetExecutableDir() {
    wchar_t path[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, path, _countof(path));
    std::wstring s(path, n);
    size_t pos = s.find_last_of(L"\\/");
    if (pos != std::wstring::npos) s.resize(pos);
    return s;
}

std::wstring EnvOverride(const wchar_t* name) {
    wchar_t buf[1024]{};
    DWORD n = GetEnvironmentVariableW(name, buf, _countof(buf));
    if (n > 0 && n < _countof(buf)) return std::wstring(buf, n);
    return L"";
}
}  // namespace

class GrokUsageApp {
public:
    ~GrokUsageApp() {
        Shutdown();
    }

    int Run(HINSTANCE hInst) {
        hinst_ = hInst;
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

        settings_ = LoadSettings();

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = AppWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = APP_WINDOW_CLASS;
        RegisterClassExW(&wc);
        app_hwnd_ = CreateWindowExW(0, APP_WINDOW_CLASS, L"GrokUsageApp", 0, 0, 0, 0, 0,
                                    HWND_MESSAGE, nullptr, hInst, this);
        if (!app_hwnd_) return 1;

        WidgetCallbacks cbs;
        cbs.on_refresh_now = [this]() { RequestRefresh(true); };
        cbs.on_menu_command = [this](UINT cmd) { HandleMenuCommand(cmd); };
        cbs.on_position_changed = [this](int x, int y) {
            settings_.x = x;
            settings_.y = y;
            SaveSettings(settings_);
        };
        widget_.SetCallbacks(cbs);
        if (!widget_.Create(hInst, settings_)) return 1;

        AddTrayIcon();
        ResetPeriodicTimer();

        std::wstring webview_dir = GetExecutableDir() + L"\\userdata\\webview";
        std::wstring override_dir = EnvOverride(L"GROKUSAGE_WEBVIEW_DIR");
        if (!override_dir.empty()) webview_dir = override_dir;
        web_.Initialize(app_hwnd_, webview_dir);
        SetTimer(app_hwnd_, TIMER_WEB_POLL, 1000, nullptr);

        widget_.Show();
        RequestRefresh(false);

        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Shutdown();
        CoUninitialize();
        return 0;
    }

private:
    static LRESULT CALLBACK AppWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        GrokUsageApp* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<GrokUsageApp*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->app_hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<GrokUsageApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self) return self->OnMessage(msg, wParam, lParam);
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT OnMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
        case WM_APP_WEEKLY_DONE: {
            std::unique_ptr<WeeklyQuotaResult> w(reinterpret_cast<WeeklyQuotaResult*>(lParam));
            OnWeeklyDone(std::move(w));
            return 0;
        }
        case WM_APP_TOKENS_DONE: {
            std::unique_ptr<DashboardUsageResult> t(reinterpret_cast<DashboardUsageResult*>(lParam));
            OnTokensDone(std::move(t));
            return 0;
        }
        case WM_APP_TRAY: {
            if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
                widget_.ToggleVisible();
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                widget_.ShowContextMenu();
            }
            return 0;
        }
        case WebSession::WM_WEBSESSION_EVENT: {
            if (wParam == 1) {
                // Login flow navigated back to grok.com dashboard; refresh shortly after.
                SetTimer(app_hwnd_, TIMER_LOGIN_REFRESH, 1200, nullptr);
            } else if (wParam == 2) {
                if (web_.SessionLikelyAuthed()) {
                    if (!quota_inflight_ &&
                        (!snapshot_.has_data || snapshot_.need_login || snapshot_.stale)) {
                        RequestRefresh(false);
                    } else if (snapshot_.has_data && !token_inflight_) {
                        RequestTokens();
                    }
                } else if (!snapshot_.has_data && !quota_inflight_) {
                    // The hidden page is on a sign-in/redirect page. Prompt for the
                    // dashboard login instead of leaving the widget on "正在获取数据…".
                    snapshot_.loading = false;
                    snapshot_.need_login = true;
                    snapshot_.status_text = L"需要登录 Grok 仪表盘";
                    widget_.SetRefreshing(false);
                    widget_.SetSnapshot(snapshot_);
                }
            } else if (wParam == 3) {
                if (snapshot_.has_data && !token_inflight_) RequestTokens();
            }
            return 0;
        }
        case WM_TIMER: {
            if (wParam == TIMER_PERIODIC) {
                if (!quota_inflight_) RequestRefresh(false);
            } else if (wParam == TIMER_WEB_POLL) {
                web_.TickCheckTimeouts();
            } else if (wParam == TIMER_LOGIN_REFRESH) {
                KillTimer(app_hwnd_, TIMER_LOGIN_REFRESH);
                RequestRefresh(true);
            }
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(app_hwnd_, msg, wParam, lParam);
        }
    }

    void RequestRefresh(bool manual) {
        if (quota_inflight_) return;
        if (!web_.IsReady()) {
            if (!snapshot_.has_data) {
                snapshot_.loading = true;
                widget_.SetRefreshing(true);
                widget_.SetSnapshot(snapshot_);
            }
            return;
        }

        quota_inflight_ = true;
        snapshot_.loading = true;
        widget_.SetRefreshing(true);
        widget_.SetSnapshot(snapshot_);

        FetchWeeklyQuota(web_, [this](WeeklyQuotaResult result) {
            auto ptr = std::make_unique<WeeklyQuotaResult>(std::move(result));
            if (!PostMessageW(app_hwnd_, WM_APP_WEEKLY_DONE, 0,
                              reinterpret_cast<LPARAM>(ptr.get()))) {
                // Window already gone; object is leaked but process is exiting.
                return;
            }
            ptr.release();
        });
        (void)manual;
    }

    void OnWeeklyDone(std::unique_ptr<WeeklyQuotaResult> weekly) {
        quota_inflight_ = false;
        snapshot_.loading = false;
        widget_.SetRefreshing(false);

        if (!weekly) return;
        if (weekly->ok) {
            snapshot_.has_data = true;
            snapshot_.stale = false;
            snapshot_.need_login = false;
            snapshot_.weekly_percent = weekly->credit_usage_percent;
            snapshot_.period_start_ms = weekly->period_start_ms;
            snapshot_.period_end_ms = weekly->period_end_ms;
            snapshot_.products.clear();
            for (const auto& p : weekly->products) {
                ProductShareView view;
                view.name = Utf8ToWide(p.product);
                view.percent = p.percent;
                snapshot_.products.push_back(view);
            }
            snapshot_.status_text.clear();
            snapshot_.last_updated_ms = CurrentUnixMs();

            // Keep existing tokens only if the reset cycle is unchanged; otherwise clear them.
            if (last_tokens_period_start_ms_ != 0 &&
                last_tokens_period_start_ms_ != snapshot_.period_start_ms) {
                snapshot_.has_tokens = false;
                snapshot_.tokens_total = 0;
                snapshot_.tokens_included = 0;
                snapshot_.tokens_stale = false;
                snapshot_.tokens_updated_ms = 0;
                snapshot_.token_status_text.clear();
            }
            widget_.SetSnapshot(snapshot_);
            DumpDebugState("refresh_ok");
            RequestTokens();
        } else {
            if (!snapshot_.has_data) {
                snapshot_.need_login = weekly->need_login;
                snapshot_.status_text = snapshot_.need_login ? L"需要登录 Grok 仪表盘" : L"周额度暂不可用";
            } else {
                snapshot_.stale = true;
                snapshot_.status_text = L"刷新失败 · 显示旧数据";
            }
            widget_.SetSnapshot(snapshot_);
            DumpDebugState("refresh_error");
        }
    }

    void RequestTokens() {
        if (token_inflight_) return;
        if (!snapshot_.has_data) return;
        if (!web_.IsReady()) {
            // Wait for WebSession initialized notification.
            return;
        }
        token_inflight_ = true;
        FetchDashboardUsage(web_, snapshot_.period_start_ms, snapshot_.period_end_ms,
                            [this](DashboardUsageResult result) {
                                auto ptr = std::make_unique<DashboardUsageResult>(std::move(result));
                                if (!PostMessageW(app_hwnd_, WM_APP_TOKENS_DONE, 0,
                                                  reinterpret_cast<LPARAM>(ptr.get()))) {
                                    return;
                                }
                                ptr.release();
                            });
    }

    void OnTokensDone(std::unique_ptr<DashboardUsageResult> result) {
        token_inflight_ = false;
        if (!result) return;
        if (result->ok) {
            snapshot_.has_tokens = true;
            snapshot_.tokens_total = result->total_tokens;
            snapshot_.tokens_included = result->included_tokens;
            snapshot_.tokens_stale = false;
            snapshot_.tokens_updated_ms = CurrentUnixMs();
            snapshot_.token_status_text.clear();
            snapshot_.last_updated_ms = CurrentUnixMs();
            last_tokens_period_start_ms_ = snapshot_.period_start_ms;
        } else if (result->need_login) {
            snapshot_.need_login = true;
            if (snapshot_.has_tokens) {
                snapshot_.tokens_stale = true;
                snapshot_.token_status_text = L"需重新登录";
            } else {
                snapshot_.token_status_text = L"请在菜单登录仪表盘";
            }
        } else {
            if (snapshot_.has_tokens) snapshot_.tokens_stale = true;
            snapshot_.token_status_text = result->error.empty() ? L"Tokens 暂不可用" : result->error;
        }
        widget_.SetSnapshot(snapshot_);
        DumpDebugState("tokens_done");
    }

    void DumpDebugState(const char* reason) {
        wchar_t flag[8]{};
        if (GetEnvironmentVariableW(L"GROKUSAGE_DEBUG", flag, _countof(flag)) == 0) return;
        wchar_t tmp[MAX_PATH]{};
        DWORD n = GetTempPathW(_countof(tmp), tmp);
        if (n == 0 || n >= _countof(tmp)) return;
        std::wstring path = std::wstring(tmp, n) + L"grokusage-state-debug.json";
        nlohmann::json j;
        j["reason"] = reason;
        j["has_data"] = snapshot_.has_data;
        j["loading"] = snapshot_.loading;
        j["need_login"] = snapshot_.need_login;
        j["stale"] = snapshot_.stale;
        j["weekly_percent"] = snapshot_.weekly_percent;
        j["period_start_ms"] = snapshot_.period_start_ms;
        j["period_end_ms"] = snapshot_.period_end_ms;
        j["has_tokens"] = snapshot_.has_tokens;
        j["tokens_total"] = snapshot_.tokens_total;
        j["tokens_included"] = snapshot_.tokens_included;
        j["tokens_stale"] = snapshot_.tokens_stale;
        j["tokens_updated_ms"] = snapshot_.tokens_updated_ms;
        j["status_text"] = WideToUtf8(snapshot_.status_text);
        j["token_status_text"] = WideToUtf8(snapshot_.token_status_text);
        j["last_updated_ms"] = snapshot_.last_updated_ms;
        j["web_ready"] = web_.IsReady();
        j["web_likely_authed"] = web_.SessionLikelyAuthed();
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (f) f << j.dump(2);
    }

    void ResetPeriodicTimer() {
        if (app_hwnd_) {
            KillTimer(app_hwnd_, TIMER_PERIODIC);
            SetTimer(app_hwnd_, TIMER_PERIODIC,
                     (UINT)settings_.refresh_interval_sec * 1000U, nullptr);
        }
    }

    void AddTrayIcon() {
        tray_.cbSize = sizeof(tray_);
        tray_.hWnd = app_hwnd_;
        tray_.uID = TRAY_ICON_ID;
        tray_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        tray_.uCallbackMessage = WM_APP_TRAY;
        HICON app_icon = (HICON)LoadImageW(
            hinst_, MAKEINTRESOURCEW(IDI_WATCHER_ICON), IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
            LR_DEFAULTCOLOR | LR_SHARED);
        tray_.hIcon = app_icon ? app_icon : LoadIconW(nullptr, IDI_APPLICATION);
        wcscpy_s(tray_.szTip, L"GrokUsage");
        tray_added_ = Shell_NotifyIconW(NIM_ADD, &tray_) != FALSE;
    }

    void RemoveTrayIcon() {
        if (tray_added_) {
            Shell_NotifyIconW(NIM_DELETE, &tray_);
            tray_added_ = false;
        }
    }

    void HandleMenuCommand(UINT cmd) {
        switch (cmd) {
        case CMD_REFRESH_NOW:
            RequestRefresh(true);
            break;
        case CMD_TOGGLE_TOPMOST:
            settings_.always_on_top = !settings_.always_on_top;
            widget_.ApplySettings(settings_);
            SaveSettings(settings_);
            break;
        case CMD_TOGGLE_AUTOSTART:
            settings_.auto_start = !settings_.auto_start;
            if (SetAutoStartRegistry(settings_.auto_start)) {
                SaveSettings(settings_);
            } else {
                settings_.auto_start = !settings_.auto_start;
                MessageBoxW(nullptr, L"设置开机启动失败（无法写入 HKCU Run 注册表项）。", L"GrokUsage",
                            MB_ICONWARNING);
            }
            break;
        case CMD_MODE_FULL:
            if (settings_.compact_mode) {
                settings_.compact_mode = false;
                widget_.ApplySettings(settings_);
                SaveSettings(settings_);
            }
            break;
        case CMD_MODE_COMPACT:
            if (!settings_.compact_mode) {
                settings_.compact_mode = true;
                widget_.ApplySettings(settings_);
                SaveSettings(settings_);
            }
            break;
        case CMD_INTERVAL_30:
            settings_.refresh_interval_sec = 30;
            SaveSettings(settings_);
            ResetPeriodicTimer();
            break;
        case CMD_INTERVAL_60:
            settings_.refresh_interval_sec = 60;
            SaveSettings(settings_);
            ResetPeriodicTimer();
            break;
        case CMD_INTERVAL_300:
            settings_.refresh_interval_sec = 300;
            SaveSettings(settings_);
            ResetPeriodicTimer();
            break;
        case CMD_LOGIN_DASHBOARD:
            web_.OpenLoginWindow();
            break;
        case CMD_OPEN_WEB_DASHBOARD:
            ShellExecuteW(nullptr, L"open", L"https://grok.com/dashboard/usage?highlight=slack",
                          nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case CMD_SHOW_HIDE:
            widget_.ToggleVisible();
            break;
        case CMD_QUIT:
            quit_ = true;
            PostQuitMessage(0);
            break;
        default:
            break;
        }
    }

    void Shutdown() {
        RemoveTrayIcon();
        if (app_hwnd_) {
            KillTimer(app_hwnd_, TIMER_PERIODIC);
            KillTimer(app_hwnd_, TIMER_WEB_POLL);
            KillTimer(app_hwnd_, TIMER_LOGIN_REFRESH);
        }
        web_.Shutdown();
    }

    HINSTANCE hinst_ = nullptr;
    HWND app_hwnd_ = nullptr;
    WidgetWindow widget_;
    WebSession web_;
    AppSettings settings_;
    UsageSnapshot snapshot_;
    bool quota_inflight_ = false;
    bool quit_ = false;
    bool token_inflight_ = false;
    int64_t last_tokens_period_start_ms_ = 0;
    NOTIFYICONDATAW tray_{};
    bool tray_added_ = false;
};

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    GrokUsageApp app;
    return app.Run(hInst);
}
