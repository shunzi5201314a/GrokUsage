#include "dashboard_usage.hpp"
#include "dashboard_usage_parse.hpp"
#include "web_session.hpp"

#include <fstream>

namespace {
constexpr const wchar_t* kDailyUsageUrl =
    L"https://grok.com/dashboard/api/dashboard/v2/query-daily-usage";
constexpr const wchar_t* kWeeklyUsageUrl =
    L"https://grok.com/dashboard/api/dashboard/v2/usage-status?scope=user";

void WriteDebugCapture(const std::vector<WebFetchItem>& items) {
    wchar_t flag[8]{};
    if (GetEnvironmentVariableW(L"GROKUSAGE_DEBUG", flag, _countof(flag)) == 0) return;
    wchar_t tmp[MAX_PATH]{};
    DWORD n = GetTempPathW(_countof(tmp), tmp);
    if (n == 0 || n >= _countof(tmp)) return;
    std::wstring path = std::wstring(tmp, n) + L"grokusage-token-debug.json";
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& it : items) {
        nlohmann::json o;
        o["url"] = WideToUtf8(it.url);
        o["status"] = it.status;
        o["ok"] = it.ok;
        o["body_len"] = it.body.size();
        o["body"] = it.body.size() > 500000 ? it.body.substr(0, 500000) : it.body;
        arr.push_back(std::move(o));
    }
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (f) f << arr.dump(2);
}

}  // namespace

void FetchWeeklyQuota(WebSession& web, std::function<void(WeeklyQuotaResult)> cb) {
    if (!web.IsReady()) {
        WeeklyQuotaResult result;
        result.error = L"WebView2 正在初始化";
        cb(std::move(result));
        return;
    }

    // The dashboard's "Usage & Billing" page itself calls this endpoint. It returns
    // weeklyIncludedUsage.{usedCents,budgetCents,periodStart,resetsAt} and the
    // per-product split for the same reset cycle, authenticated by the grok.com
    // session cookie instead of a separate Grok CLI OAuth token.
    WebFetchRequest weekly;
    weekly.url = kWeeklyUsageUrl;
    weekly.method = L"GET";
    weekly.headers[L"Accept"] = L"application/json";

    web.FetchRequests({weekly}, [cb](bool session_ok, const std::vector<WebFetchItem>& items) {
        WeeklyQuotaResult result;
        if (items.empty()) {
            result.need_login = !session_ok;
            result.error = result.need_login ? L"仪表盘需要登录" : L"周额度暂不可用";
            cb(std::move(result));
            return;
        }
        const auto& item = items.front();
        result = ParseWeeklyQuotaHttpResponse(item.status, item.body);
        if (!result.ok && !session_ok) {
            // The hidden page itself is on a sign-in/redirect page (fetch may have
            // failed with status 0 there); report a login prompt rather than a
            // generic network error.
            result.need_login = true;
            result.error = L"仪表盘会话已过期，请重新登录";
        }
        cb(std::move(result));
    });
}

void FetchDashboardUsage(WebSession& web,
                         int64_t period_start_ms,
                         int64_t period_end_ms,
                         std::function<void(DashboardUsageResult)> cb) {
    DashboardUsageResult result;

    if (!web.IsReady()) {
        result.error = L"WebView2 正在初始化";
        cb(std::move(result));
        return;
    }

    // The dashboard's own "Usage & Billing" page uses this same-origin endpoint.
    // It honours exact RFC3339 boundaries, so the weekly reset instant is used
    // instead of a calendar-day-rounded range (which would include tokens from
    // before the reset).
    nlohmann::json payload;
    payload["scope"] = "user";
    payload["startTime"] = UnixMsToIso8601Utc(period_start_ms);
    payload["endTime"] = UnixMsToIso8601Utc(period_end_ms);
    payload["groupBy"] = nlohmann::json::array({"usageType"});
    payload["filters"] = nlohmann::json::object();
    payload["topN"] = 20;

    std::vector<WebFetchRequest> reqs;
    WebFetchRequest daily;
    daily.url = kDailyUsageUrl;
    daily.method = L"POST";
    daily.body = payload.dump();
    daily.headers[L"Content-Type"] = L"application/json";
    daily.headers[L"Accept"] = L"application/json";
    reqs.push_back(std::move(daily));

    web.FetchRequests(reqs, [cb](bool session_ok, const std::vector<WebFetchItem>& items) {
        WriteDebugCapture(items);
        DashboardUsageResult result;
        if (items.empty()) {
            result.need_login = !session_ok;
            result.error = result.need_login ? L"仪表盘需要登录" : L"Tokens 暂不可用";
            cb(std::move(result));
            return;
        }

        const auto& item = items.front();
        ParseDailyUsageHttpResponse(item.status, item.body, result);
        cb(std::move(result));
    });
}
