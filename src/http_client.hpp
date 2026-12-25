#pragma once

#include "common.hpp"

struct HttpResponse {
    int status = 0;
    std::string body;
    std::wstring error;
    std::string headers;
    bool ok() const { return status >= 200 && status < 300; }
};

class HttpClient {
public:
    HttpClient();
    ~HttpClient();

    HttpResponse Request(const std::wstring& method,
                         const std::wstring& url,
                         const std::wstring& headers,
                         const std::string& body = "",
                         int timeout_ms = 15000) const;

    HttpResponse Get(const std::wstring& url, const std::wstring& headers, int timeout_ms = 15000) const {
        return Request(L"GET", url, headers, "", timeout_ms);
    }

    HttpResponse Post(const std::wstring& url, const std::wstring& headers,
                      const std::string& body, int timeout_ms = 15000) const {
        return Request(L"POST", url, headers, body, timeout_ms);
    }

private:
    HINTERNET session_ = nullptr;
};
