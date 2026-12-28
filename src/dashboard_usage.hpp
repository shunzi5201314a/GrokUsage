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

struct ProductShare {
    std::string product;
    double percent = 0.0;
};

struct WeeklyQuotaResult {
    bool ok = false;
    bool need_login = false;
    double credit_usage_percent = 0.0;
    int64_t period_start_ms = 0;
    int64_t period_end_ms = 0;
    std::vector<ProductShare> products;
    std::wstring error;
};

// Fetches the weekly included usage (percentage, reset period, product split)
// from the same signed-in grok.com dashboard session used for token stats.
void FetchWeeklyQuota(WebSession& web, std::function<void(WeeklyQuotaResult)> cb);

// Fetches the token statistics for the current weekly cycle from the logged-in
// grok.com dashboard session (via the embedded WebView2 cookie context).
void FetchDashboardUsage(WebSession& web,
                         int64_t period_start_ms,
                         int64_t period_end_ms,
                         std::function<void(DashboardUsageResult)> cb);
