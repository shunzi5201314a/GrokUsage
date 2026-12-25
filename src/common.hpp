#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <cmath>

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cctype>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

inline std::string WideToUtf8(const std::wstring& s) {
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::string FormatString(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return std::string(buf);
}

inline std::wstring FormatStringW(const wchar_t* fmt, ...) {
    wchar_t buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(buf, _countof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);
    return std::wstring(buf);
}

// Parse ISO-8601 timestamp like 2026-12-23T07:54:48.383+00:00 or ...Z into Unix epoch milliseconds.
inline bool ParseIso8601ToUnixMs(const std::string& raw, int64_t& out_ms) {
    if (raw.size() < 19) return false;
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, sec = 0;
    if (sscanf_s(raw.c_str(), "%d-%d-%dT%d:%d:%d", &year, &month, &day, &hour, &minute, &sec) != 6) {
        return false;
    }
    SYSTEMTIME st{};
    st.wYear = (WORD)year;
    st.wMonth = (WORD)month;
    st.wDay = (WORD)day;
    st.wHour = (WORD)hour;
    st.wMinute = (WORD)minute;
    st.wSecond = (WORD)sec;
    st.wMilliseconds = 0;

    size_t pos = 19;
    if (pos < raw.size() && raw[pos] == '.') {
        pos++;
        int ms = 0;
        int scale = 100;
        int digits = 0;
        while (pos < raw.size() && raw[pos] >= '0' && raw[pos] <= '9') {
            if (digits < 3) {
                ms += (raw[pos] - '0') * scale;
                scale /= 10;
                digits++;
            }
            pos++;
        }
        st.wMilliseconds = (WORD)ms;
    }

    FILETIME ft{};
    if (!SystemTimeToFileTime(&st, &ft)) return false;
    ULARGE_INTEGER uli{};
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    int64_t ms_utc = (int64_t)((uli.QuadPart - 116444736000000000ULL) / 10000ULL);

    // Timezone offset at raw[pos] (after time/fraction), e.g. Z or +08:00 or -0500.
    if (pos < raw.size()) {
        char c = raw[pos];
        if (c == '+' || c == '-') {
            pos++;
            if (pos + 1 < raw.size()) {
                int oh = (raw[pos] - '0') * 10 + (raw[pos + 1] - '0');
                pos += 2;
                if (pos < raw.size() && raw[pos] == ':') pos++;
                int om = 0;
                if (pos + 1 < raw.size() && raw[pos] >= '0' && raw[pos] <= '9') {
                    om = (raw[pos] - '0') * 10 + (raw[pos + 1] - '0');
                }
                int offset_min = oh * 60 + om;
                if (c == '-') offset_min = -offset_min;
                // UTC = local - offset
                ms_utc -= (int64_t)offset_min * 60LL * 1000LL;
            }
        }
    }
    out_ms = ms_utc;
    return true;
}

inline std::string Base64UrlDecodeToString(const std::string& in) {
    std::string s = in;
    for (char& c : s) {
        if (c == '-') c = '+';
        else if (c == '_') c = '/';
    }
    while (s.size() % 4 != 0) s.push_back('=');
    if (s.size() % 4 != 0) return "";

    std::string out;
    out.resize((s.size() / 4) * 3 + 3);
    DWORD written = 0;
    if (!CryptStringToBinaryA(s.c_str(), (DWORD)s.size(), CRYPT_STRING_BASE64,
                              reinterpret_cast<BYTE*>(out.data()), &written, nullptr, nullptr)) {
        return "";
    }
    out.resize(written);
    return out;
}

inline std::string FormatCountdown(int64_t delta_ms) {
    if (delta_ms < 0) delta_ms = 0;
    int64_t total_sec = delta_ms / 1000;
    int days = (int)(total_sec / 86400);
    int hours = (int)((total_sec % 86400) / 3600);
    int mins = (int)((total_sec % 3600) / 60);
    if (days > 0) {
        return FormatString("%dd %dh %dm", days, hours, mins);
    }
    if (hours > 0) {
        return FormatString("%dh %dm", hours, mins);
    }
    return FormatString("%dm", mins);
}

inline std::string FormatTokensShort(int64_t n) {
    char buf[64];
    double v = (double)n;
    if (v >= 1e12) snprintf(buf, sizeof(buf), "%.2fT", v / 1e12);
    else if (v >= 1e9) snprintf(buf, sizeof(buf), "%.2fB", v / 1e9);
    else if (v >= 1e6) snprintf(buf, sizeof(buf), "%.2fM", v / 1e6);
    else if (v >= 1e3) snprintf(buf, sizeof(buf), "%.1fK", v / 1e3);
    else snprintf(buf, sizeof(buf), "%lld", (long long)n);
    return std::string(buf);
}

inline std::string FormatTokensGrouped(int64_t n) {
    std::string digits = std::to_string(n < 0 ? 0 : n);
    std::string out;
    int cnt = 0;
    for (int i = (int)digits.size() - 1; i >= 0; --i) {
        if (cnt > 0 && cnt % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
        cnt++;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

inline std::string UnixMsToIso8601Utc(int64_t epoch_ms) {
    ULARGE_INTEGER uli{};
    uli.QuadPart = (ULONGLONG)(epoch_ms * 10000LL + 116444736000000000LL);
    FILETIME ft{};
    ft.dwLowDateTime = uli.LowPart;
    ft.dwHighDateTime = uli.HighPart;
    SYSTEMTIME st{};
    if (!FileTimeToSystemTime(&ft, &st)) {
        return "1970-01-01T00:00:00.000Z";
    }
    return FormatString("%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
                        st.wYear, st.wMonth, st.wDay,
                        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
}
