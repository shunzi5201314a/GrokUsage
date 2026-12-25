#pragma once

#include <wrl.h>
#include <wrl/client.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <functional>
#include <map>
#include <vector>

#include "common.hpp"

struct WebFetchItem {
    std::wstring url;
    int status = 0;
    bool ok = false;
    std::string body;
};

struct WebFetchRequest {
    std::wstring url;
    std::wstring method = L"GET";
    std::string body;
    std::map<std::wstring, std::wstring> headers;
};

using WebFetchCallback = std::function<void(bool session_ok, const std::vector<WebFetchItem>& items)>;

// Manages an embedded WebView2 environment with a persistent profile.
// A hidden off-screen controller runs same-origin fetch() calls on grok.com so
// cookies, Cloudflare clearance and browser TLS fingerprints all match a real browser.
// A visible login window is only shown on demand (login, re-auth, manual login button).
class WebSession {
public:
    ~WebSession();

    bool Initialize(HWND owner_hwnd, const std::wstring& user_data_dir);
    void Shutdown();

    bool IsReady() const { return webview_ != nullptr; }
    bool SessionLikelyAuthed() const { return session_likely_authed_; }

    // Navigate the background page to the dashboard (or trigger initial navigation).
    void EnsureBackgroundPage();

    // Run fetch() inside the background grok.com page and deliver JSON results asynchronously.
    void FetchUrls(const std::vector<std::wstring>& urls, WebFetchCallback cb);
    void FetchRequests(const std::vector<WebFetchRequest>& requests, WebFetchCallback cb);

    // Open (or focus) the dedicated visible login window.
    void OpenLoginWindow();

    // Called by main window proc on any custom messages we post to notify UI.
    static constexpr UINT WM_WEBSESSION_EVENT = WM_APP + 0x51;

    void TickCheckTimeouts();

    static LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK LoginWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    struct PendingRequest {
        WebFetchCallback cb;
        ULONGLONG started_tick = 0;
    };

    bool CreateEnvironment(const std::wstring& user_data_dir);
    bool CreateBackgroundController();
    bool CreateLoginController(HWND login_hwnd);
    void UpdateAuthStateFromSource();

    HWND owner_hwnd_ = nullptr;
    HWND host_hwnd_ = nullptr;
    HWND login_hwnd_ = nullptr;
    std::wstring user_data_dir_;

    Microsoft::WRL::ComPtr<ICoreWebView2Environment> env_;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> host_controller_;
    Microsoft::WRL::ComPtr<ICoreWebView2> webview_;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> login_controller_;
    Microsoft::WRL::ComPtr<ICoreWebView2> login_webview_;

    EventRegistrationToken msg_token_{};
    EventRegistrationToken nav_token_{};
    EventRegistrationToken login_nav_token_{};

    bool initializing_ = false;
    bool ready_ = false;
    bool session_likely_authed_ = false;
    bool login_opening_ = false;
    bool pending_dashboard_nav_ = false;

    long next_request_id_ = 1;
    std::map<long, PendingRequest> pending_;
};
