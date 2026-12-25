#pragma once

#include "app_state.hpp"

std::wstring GetAppDataDir();
AppSettings LoadSettings();
void SaveSettings(const AppSettings& s);
bool SetAutoStartRegistry(bool enable);
bool ReadAutoStartRegistry();
