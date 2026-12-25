#include "http_client.hpp"

HttpClient::HttpClient() {
    session_ = WinHttpOpen(L"GrokUsage/1.0 (Windows)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                           WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session_) {
        // Fallback to default proxy settings if automatic proxy fails to initialize.
        session_ = WinHttpOpen(L"GrokUsage/1.0 (Windows)", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
}

HttpClient::~HttpClient() {
    if (session_) WinHttpCloseHandle(session_);
}

HttpResponse HttpClient::Request(const std::wstring& method,
                                 const std::wstring& url,
                                 const std::wstring& headers,
                                 const std::string& body,
                                 int timeout_ms) const {
    HttpResponse resp;
    if (!session_) {
        resp.error = L"HTTP session unavailable";
        return resp;
    }

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{}, path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = _countof(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = _countof(path);
    if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &uc)) {
        resp.error = L"Invalid URL";
        return resp;
    }
    std::wstring full_path = path;
    if (uc.lpszExtraInfo && uc.dwExtraInfoLength > 0) {
        full_path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    }

    HINTERNET hConnect = WinHttpConnect(session_, host, uc.nPort, 0);
    if (!hConnect) {
        resp.error = FormatStringW(L"WinHttpConnect failed (%lu)", GetLastError());
        return resp;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, method.c_str(), full_path.c_str(),
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        resp.error = FormatStringW(L"WinHttpOpenRequest failed (%lu)", GetLastError());
        WinHttpCloseHandle(hConnect);
        return resp;
    }

    WinHttpSetTimeouts(hRequest, timeout_ms / 2, timeout_ms / 2, timeout_ms, timeout_ms);

    // Do not auto-follow cross-host auth redirects; report real status codes to callers.
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));

    BOOL ok = WinHttpSendRequest(hRequest, headers.c_str(),
                                 headers.empty() ? 0 : (DWORD)headers.size(),
                                 body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(),
                                 (DWORD)body.size(), (DWORD)body.size(), 0);
    if (!ok) {
        resp.error = FormatStringW(L"WinHttpSendRequest failed (%lu)", GetLastError());
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        return resp;
    }

    ok = WinHttpReceiveResponse(hRequest, nullptr);
    if (!ok) {
        resp.error = FormatStringW(L"WinHttpReceiveResponse failed (%lu)", GetLastError());
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        return resp;
    }

    DWORD status_code = 0;
    DWORD len = sizeof(status_code);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &len, WINHTTP_NO_HEADER_INDEX);
    resp.status = (int)status_code;

    DWORD raw_len = 0;
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                            nullptr, &raw_len, WINHTTP_NO_HEADER_INDEX) && raw_len > 0) {
        std::wstring raw_headers(raw_len / sizeof(wchar_t), L'\0');
        if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                                raw_headers.data(), &raw_len, WINHTTP_NO_HEADER_INDEX)) {
            resp.headers = WideToUtf8(raw_headers.c_str());
        }
    }

    std::string data;
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) break;
        if (avail == 0) break;
        size_t old_size = data.size();
        data.resize(old_size + avail);
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, data.data() + old_size, avail, &read)) {
            data.resize(old_size);
            break;
        }
        if (read == 0) {
            data.resize(old_size);
            break;
        }
        data.resize(old_size + read);
        if (data.size() > 32 * 1024 * 1024) break;  // cap response size at 32 MiB
    }
    resp.body = std::move(data);

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    return resp;
}
