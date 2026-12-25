#include "settings.hpp"

#include <fstream>
#include <shlwapi.h>

#pragma comment(lib, "shlwapi.lib")

std::wstring GetAppDataDir() {
    wchar_t path[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, _countof(path));
    std::wstring base = (n > 0) ? std::wstring(path, n) : L"C:\\Temp";
    std::wstring dir = base + L"\\GrokUsage";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

static std::wstring SettingsPath() {
    return GetAppDataDir() + L"\\config.json";
}

bool ReadAutoStartRegistry() {
    HKEY hKey = nullptr;
    bool enabled = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t value[MAX_PATH * 2]{};
        DWORD cb = sizeof(value);
        DWORD type = 0;
        if (RegQueryValueExW(hKey, L"GrokUsage", nullptr, &type, (LPBYTE)value, &cb) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ)) {
            enabled = value[0] != L'\0';
        }
        RegCloseKey(hKey);
    }
    return enabled;
}

bool SetAutoStartRegistry(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    LSTATUS res;
    if (enable) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, _countof(exe));
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\"";
        res = RegSetValueExW(hKey, L"GrokUsage", 0, REG_SZ,
                             reinterpret_cast<const BYTE*>(cmd.c_str()),
                             (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        res = RegDeleteValueW(hKey, L"GrokUsage");
        if (res == ERROR_FILE_NOT_FOUND) res = ERROR_SUCCESS;
    }
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

AppSettings LoadSettings() {
    AppSettings s;
    std::ifstream f(SettingsPath(), std::ios::binary);
    if (f) {
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        try {
            auto j = nlohmann::json::parse(text);
            s.x = j.value("x", -1);
            s.y = j.value("y", -1);
            s.always_on_top = j.value("always_on_top", true);
            s.refresh_interval_sec = j.value("refresh_interval_sec", 60);
            if (s.refresh_interval_sec < 15) s.refresh_interval_sec = 15;
            if (s.refresh_interval_sec > 3600) s.refresh_interval_sec = 3600;
            s.auto_start = j.value("auto_start", false);
            s.compact_mode = j.value("compact_mode", false);
        } catch (...) {
        }
    }
    s.auto_start = ReadAutoStartRegistry();
    return s;
}

void SaveSettings(const AppSettings& s) {
    nlohmann::json j;
    j["x"] = s.x;
    j["y"] = s.y;
    j["always_on_top"] = s.always_on_top;
    j["refresh_interval_sec"] = s.refresh_interval_sec;
    j["auto_start"] = s.auto_start;
    j["compact_mode"] = s.compact_mode;
    std::ofstream f(SettingsPath(), std::ios::binary | std::ios::trunc);
    if (f) f << j.dump(2);
}
