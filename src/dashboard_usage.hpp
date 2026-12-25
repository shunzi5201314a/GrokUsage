#pragma once

#include <functional>
#include <string>

#include "common.hpp"

class WebSession;

struct DashboardUsageResult {
    bool ok = false;
    bool need_login = false;
    int64_t total_tokens = 0;
    int64_t included_tokens = 0;
    std::wstring error;
};

// Fetches the token statistics for the current weekly cycle from the logged-in
// grok.com dashboard session (via the embedded WebView2 cookie context).
void FetchDashboardUsage(WebSession& web,
                         int64_t period_start_ms,
                         int64_t period_end_ms,
                         std::function<void(DashboardUsageResult)> cb);
