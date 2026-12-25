#include "web_session.hpp"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

static const wchar_t* kHostClassName = L"GrokUsageWebSessionHost";
static const wchar_t* kLoginClassName = L"GrokUsageLoginWindow";
static const wchar_t* kDashboardUrl = L"https://grok.com/dashboard/usage?highlight=slack";

WebSession::~WebSession() { Shutdown(); }

static void RegisterWndClasses(HINSTANCE hInst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WebSession::HostWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kHostClassName;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);

    WNDCLASSEXW lc{};
    lc.cbSize = sizeof(lc);
    lc.lpfnWndProc = WebSession::LoginWndProc;
    lc.hInstance = hInst;
    lc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    lc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    lc.lpszClassName = kLoginClassName;
    RegisterClassExW(&lc);
}

LRESULT CALLBACK WebSession::HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK WebSession::LoginWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WebSession* self = reinterpret_cast<WebSession*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<WebSession*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self && msg == WM_SIZE && self->login_controller_) {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        self->login_controller_->put_Bounds(rc);
        return 0;
    }
    if (msg == WM_DESTROY) {
        if (self) {
            self->login_controller_.Reset();
            self->login_webview_.Reset();
            self->login_hwnd_ = nullptr;
            self->login_opening_ = false;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool WebSession::Initialize(HWND owner_hwnd, const std::wstring& user_data_dir) {
    if (ready_) return true;
    if (initializing_) return false;
    owner_hwnd_ = owner_hwnd;
    user_data_dir_ = user_data_dir;
    initializing_ = true;

    HINSTANCE hInst = (HINSTANCE)GetModuleHandleW(nullptr);
    RegisterWndClasses(hInst);

    wchar_t parent[MAX_PATH]{};
    lstrcpynW(parent, user_data_dir.c_str(), _countof(parent));
    wchar_t* last_slash = wcsrchr(parent, L'\\');
    if (last_slash) {
        *last_slash = L'\0';
        CreateDirectoryW(parent, nullptr);
    }
    CreateDirectoryW(user_data_dir.c_str(), nullptr);

    // Off-screen host window marked visible (not minimized/hidden) so WebView2 scripts run unthrottled.
    host_hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kHostClassName,
                                 L"GrokUsageHiddenHost", WS_OVERLAPPED,
                                 -32000, -32000, 1024, 768,
                                 nullptr, nullptr, hInst, nullptr);
    ShowWindow(host_hwnd_, SW_SHOWNA);

    auto options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
    options->put_AdditionalBrowserArguments(
        L"--disable-background-timer-throttling --disable-renderer-backgrounding "
        L"--disable-backgrounding-occluded-windows");

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, user_data_dir.c_str(), options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(result) || !env) {
                    wchar_t msg[180];
                    swprintf_s(msg, L"WebView2 初始化失败 (0x%08X)。请确认已安装 Edge WebView2 Runtime。", (unsigned)result);
                    MessageBoxW(nullptr, msg, L"GrokUsage", MB_ICONERROR);
                    initializing_ = false;
                    return result;
                }
                env_ = env;
                if (CreateBackgroundController() && login_opening_ && login_hwnd_ && !login_controller_) {
                    CreateLoginController(login_hwnd_);
                }
                return S_OK;
            }).Get());
    if (FAILED(hr)) initializing_ = false;
    return SUCCEEDED(hr);
}

bool WebSession::CreateBackgroundController() {
    if (!env_ || !host_hwnd_) return false;
    HRESULT hr = env_->CreateCoreWebView2Controller(
        host_hwnd_,
        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [this](HRESULT r, ICoreWebView2Controller* controller) -> HRESULT {
                if (FAILED(r) || !controller) {
                    initializing_ = false;
                    return r;
                }
                host_controller_ = controller;
                host_controller_->get_CoreWebView2(&webview_);
                RECT rc{0, 0, 1024, 768};
                host_controller_->put_Bounds(rc);
                host_controller_->put_IsVisible(TRUE);

                webview_->add_WebMessageReceived(
                    Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                        [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                            if (!args) return S_OK;
                            LPWSTR json_str = nullptr;
                            if (FAILED(args->get_WebMessageAsJson(&json_str)) || !json_str) return S_OK;
                            std::string utf8 = WideToUtf8(json_str);
                            CoTaskMemFree(json_str);
                            try {
                                auto j = nlohmann::json::parse(utf8);
                                if (j.value("kind", std::string{}) != "grokusage_fetch") return S_OK;
                                long id = j.value("id", 0L);
                                auto it = pending_.find(id);
                                if (it == pending_.end()) return S_OK;
                                PendingRequest pr = std::move(it->second);
                                pending_.erase(it);

                                std::vector<WebFetchItem> items;
                                if (j.contains("results") && j["results"].is_array()) {
                                    for (const auto& r : j["results"]) {
                                        if (!r.is_object()) continue;
                                        WebFetchItem item;
                                        item.url = Utf8ToWide(r.value("url", std::string{}));
                                        item.status = r.value("status", 0);
                                        item.ok = r.value("ok", false);
                                        item.body = r.value("body", std::string{});
                                        items.push_back(std::move(item));
                                    }
                                }
                                UpdateAuthStateFromSource();
                                if (pr.cb) pr.cb(session_likely_authed_, items);
                            } catch (...) {
                            }
                            return S_OK;
                        }).Get(), &msg_token_);

                webview_->add_NavigationCompleted(
                    Callback<ICoreWebView2NavigationCompletedEventHandler>(
                        [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                            UpdateAuthStateFromSource();
                            BOOL success = FALSE;
                            if (args) args->get_IsSuccess(&success);
                            if (success) {
                                // Notify main UI so it can schedule a refresh when auth state becomes valid.
                                PostMessageW(owner_hwnd_, WM_WEBSESSION_EVENT, 2, 0);
                            }
                            return S_OK;
                        }).Get(), &nav_token_);

                ready_ = true;
                initializing_ = false;
                EnsureBackgroundPage();
                return S_OK;
            }).Get());
    return SUCCEEDED(hr);
}

void WebSession::UpdateAuthStateFromSource() {
    if (!webview_) return;
    LPWSTR src = nullptr;
    if (FAILED(webview_->get_Source(&src)) || !src) return;
    std::wstring url(src);
    CoTaskMemFree(src);
    std::wstring lower = url;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
    if (lower.find(L"/sign-in") != std::wstring::npos ||
        lower.find(L"/check-login") != std::wstring::npos ||
        lower.find(L"accounts.google.com") != std::wstring::npos ||
        lower.find(L"x.com/i/") != std::wstring::npos) {
        session_likely_authed_ = false;
    } else if (lower.find(L"https://grok.com/") == 0) {
        session_likely_authed_ = true;
    }
}

void WebSession::EnsureBackgroundPage() {
    if (!webview_) return;
    LPWSTR src = nullptr;
    std::wstring url;
    if (SUCCEEDED(webview_->get_Source(&src)) && src) {
        url = src;
        CoTaskMemFree(src);
    }
    if (url.find(L"https://grok.com/") != 0) {
        webview_->Navigate(kDashboardUrl);
    }
}

void WebSession::FetchUrls(const std::vector<std::wstring>& urls, WebFetchCallback cb) {
    std::vector<WebFetchRequest> requests;
    for (const auto& u : urls) {
        WebFetchRequest r;
        r.url = u;
        requests.push_back(std::move(r));
    }
    FetchRequests(requests, std::move(cb));
}

void WebSession::FetchRequests(const std::vector<WebFetchRequest>& requests, WebFetchCallback cb) {
    if (requests.empty()) {
        if (cb) cb(false, {});
        return;
    }
    if (!webview_) {
        if (cb) cb(false, {});
        return;
    }

    // If we are currently on the sign-in page, still run the fetch so 401/login checks work,
    // because session cookies may exist even if a navigation redirected earlier.
    long id = next_request_id_++;
    pending_[id] = PendingRequest{std::move(cb), GetTickCount64()};

    nlohmann::json arr = nlohmann::json::array();
    for (const auto& req : requests) {
        nlohmann::json h = nlohmann::json::object();
        for (const auto& kv : req.headers) h[WideToUtf8(kv.first)] = WideToUtf8(kv.second);
        nlohmann::json obj;
        obj["url"] = WideToUtf8(req.url);
        obj["method"] = WideToUtf8(req.method);
        obj["headers"] = h;
        obj["body"] = req.body;
        arr.push_back(std::move(obj));
    }
    std::wstring requests_js = Utf8ToWide(arr.dump());

    std::wstring js = L"(async()=>{try{const reqs=" + requests_js +
                      L";const out=[];for(const u of reqs){try{"
                      L"const opt={method:u.method||'GET',credentials:'include',headers:Object.assign({'Accept':'application/json'},u.headers||{})};"
                      L"if(u.body)opt.body=u.body;"
                      L"const r=await fetch(u.url,opt);"
                      L"const t=await r.text();out.push({url:u.url,status:r.status,ok:r.ok,body:t});"
                      L"}catch(e){out.push({url:u.url,status:0,ok:false,body:String(e)});}}"
                      L"window.chrome.webview.postMessage({kind:'grokusage_fetch',id:" +
                      std::to_wstring(id) + L",results:out});}catch(err){"
                      L"window.chrome.webview.postMessage({kind:'grokusage_fetch',id:" +
                      std::to_wstring(id) + L",results:[]});}})();";

    webview_->ExecuteScript(js.c_str(),
                            Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                                [](HRESULT, LPCWSTR) -> HRESULT { return S_OK; }).Get());
}

void WebSession::TickCheckTimeouts() {
    if (pending_.empty()) return;
    ULONGLONG now = GetTickCount64();
    std::vector<long> expired;
    for (const auto& kv : pending_) {
        if (now - kv.second.started_tick > 25000) expired.push_back(kv.first);
    }
    for (long id : expired) {
        auto it = pending_.find(id);
        if (it != pending_.end()) {
            PendingRequest pr = std::move(it->second);
            pending_.erase(it);
            if (pr.cb) pr.cb(false, {});
        }
    }
}

void WebSession::OpenLoginWindow() {
    if (!env_) {
        login_opening_ = true;
        if (!initializing_) {
            // Trigger environment init if it failed before
            initializing_ = false;
            Initialize(owner_hwnd_, user_data_dir_);
        }
        return;
    }
    if (login_hwnd_ && IsWindow(login_hwnd_)) {
        ShowWindow(login_hwnd_, SW_SHOWNORMAL);
        SetForegroundWindow(login_hwnd_);
        return;
    }

    int w = 1080, h = 820;
    int sx = GetSystemMetrics(SM_CXSCREEN), sy = GetSystemMetrics(SM_CYSCREEN);
    login_hwnd_ = CreateWindowExW(0, kLoginClassName,
                                  L"GrokUsage - 登录 grok.com（登录完成后可关闭此窗口）",
                                  WS_OVERLAPPEDWINDOW,
                                  (sx - w) / 2, (sy - h) / 2, w, h,
                                  nullptr, nullptr, (HINSTANCE)GetModuleHandleW(nullptr), this);
    ShowWindow(login_hwnd_, SW_SHOWNORMAL);
    SetForegroundWindow(login_hwnd_);
    UpdateWindow(login_hwnd_);
    login_opening_ = true;
    if (env_ && !login_controller_) {
        CreateLoginController(login_hwnd_);
    }
}

bool WebSession::CreateLoginController(HWND login_hwnd) {
    if (!env_ || !login_hwnd) return false;
    return SUCCEEDED(env_->CreateCoreWebView2Controller(
        login_hwnd,
        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [this](HRESULT r, ICoreWebView2Controller* controller) -> HRESULT {
                if (FAILED(r) || !controller) return r;
                login_controller_ = controller;
                login_controller_->get_CoreWebView2(&login_webview_);
                if (login_hwnd_) {
                    RECT rc{};
                    GetClientRect(login_hwnd_, &rc);
                    login_controller_->put_Bounds(rc);
                }
                login_controller_->put_IsVisible(TRUE);

                login_webview_->add_NavigationCompleted(
                    Callback<ICoreWebView2NavigationCompletedEventHandler>(
                        [this](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                            BOOL success = FALSE;
                            if (args) args->get_IsSuccess(&success);
                            if (!success || !sender) return S_OK;
                            LPWSTR src = nullptr;
                            if (SUCCEEDED(sender->get_Source(&src)) && src) {
                                std::wstring u(src);
                                CoTaskMemFree(src);
                                std::wstring lower = u;
                                std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
                                if (lower.find(L"https://grok.com/dashboard") == 0 ||
                                    (lower.find(L"https://grok.com/") == 0 &&
                                     lower.find(L"/sign-in") == std::wstring::npos)) {
                                    // Session established in shared cookie store.
                                    if (webview_) {
                                        webview_->Navigate(kDashboardUrl);
                                        session_likely_authed_ = true;
                                    }
                                    PostMessageW(owner_hwnd_, WM_WEBSESSION_EVENT, 1, 0);
                                }
                            }
                            return S_OK;
                        }).Get(), &login_nav_token_);

                login_webview_->Navigate(kDashboardUrl);
                login_opening_ = false;
                return S_OK;
            }).Get()));
}

void WebSession::Shutdown() {
    // Stop callbacks from touching torn-down members during destruction.
    if (webview_) {
        webview_->remove_WebMessageReceived(msg_token_);
        webview_->remove_NavigationCompleted(nav_token_);
    }
    if (login_webview_) {
        login_webview_->remove_NavigationCompleted(login_nav_token_);
    }
    pending_.clear();

    login_controller_.Reset();
    login_webview_.Reset();
    host_controller_.Reset();
    webview_.Reset();
    env_.Reset();

    if (login_hwnd_ && IsWindow(login_hwnd_)) DestroyWindow(login_hwnd_);
    login_hwnd_ = nullptr;
    if (host_hwnd_ && IsWindow(host_hwnd_)) DestroyWindow(host_hwnd_);
    host_hwnd_ = nullptr;
    ready_ = false;
}
