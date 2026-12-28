#include "dashboard_usage_parse.hpp"

namespace {

bool TryReadTokenCount(const nlohmann::json& j, const char* key, int64_t& out) {
    if (!j.is_object() || !j.contains(key)) return false;
    const auto& v = j[key];
    try {
        if (v.is_number_unsigned()) {
            int64_t n = (int64_t)v.get<uint64_t>();
            if (n < 0) return false;
            out = n;
            return true;
        }
        if (v.is_number_integer()) {
            int64_t n = v.get<int64_t>();
            if (n < 0) return false;
            out = n;
            return true;
        }
        if (v.is_number_float()) {
            double d = v.get<double>();
            if (d < 0 || !std::isfinite(d)) return false;
            out = (int64_t)std::llround(d);
            return true;
        }
        if (v.is_string()) {
            const std::string s = v.get<std::string>();
            size_t pos = 0;
            long long n = std::stoll(s, &pos);
            if (pos != s.size() || n < 0) return false;
            out = (int64_t)n;
            return true;
        }
    } catch (...) {
    }
    return false;
}

bool LooksLikeLoginHtml(const std::string& body) {
    return body.find("<!doctype") != std::string::npos ||
           body.find("<!DOCTYPE") != std::string::npos ||
           body.find("<html") != std::string::npos ||
           body.find("/sign-in") != std::string::npos;
}

}  // namespace

bool ParseDailyUsageHttpResponse(int status,
                                 const std::string& body,
                                 DashboardUsageResult& out) {
    out = DashboardUsageResult{};
    const bool looks_like_login = LooksLikeLoginHtml(body);
    if (status == 401 || status == 403 || (status == 200 && looks_like_login)) {
        out.need_login = true;
        out.error = L"仪表盘会话已过期，请重新登录";
        return false;
    }
    if (status == 0) {
        out.error = L"无法连接 Tokens 接口";
        return false;
    }
    if (status != 200 || body.empty()) {
        out.error = FormatStringW(L"Tokens 接口 HTTP %d", status);
        return false;
    }

    try {
        auto j = nlohmann::json::parse(body);
        if (!j.is_object()) {
            out.error = L"Tokens 响应格式异常";
            return false;
        }
        if (j.contains("availability") && j["availability"].is_string() &&
            j["availability"].get<std::string>() != "available") {
            out.error = L"用量统计暂不可用";
            return false;
        }
        int64_t total = 0, included = 0;
        if (!TryReadTokenCount(j, "totalTokens", total) ||
            !TryReadTokenCount(j, "totalIncludedTokens", included)) {
            out.error = L"Tokens 响应缺少统计字段";
            return false;
        }
        if (included > total) {
            out.error = L"Tokens 统计异常";
            return false;
        }
        out.total_tokens = total;
        out.included_tokens = included;
        out.ok = true;
        return true;
    } catch (...) {
        out.error = L"Tokens 响应解析失败";
        return false;
    }
}

WeeklyQuotaResult ParseWeeklyQuotaHttpResponse(int status, const std::string& body) {
    WeeklyQuotaResult out;
    if (status == 401 || status == 403 || (status == 200 && LooksLikeLoginHtml(body))) {
        out.need_login = true;
        out.error = L"仪表盘会话已过期，请重新登录";
        return out;
    }
    if (status == 0) {
        out.error = L"无法连接周额度接口";
        return out;
    }
    if (status != 200 || body.empty()) {
        out.error = FormatStringW(L"周额度接口 HTTP %d", status);
        return out;
    }

    try {
        auto j = nlohmann::json::parse(body);
        if (!j.is_object()) {
            out.error = L"周额度响应格式异常";
            return out;
        }
        if (j.contains("availability") && j["availability"].is_string() &&
            j["availability"].get<std::string>() != "available") {
            out.error = L"用量统计暂不可用";
            return out;
        }
        if (!j.contains("weeklyIncludedUsage") || !j["weeklyIncludedUsage"].is_object()) {
            out.error = L"周额度响应缺少 weeklyIncludedUsage";
            return out;
        }
        const auto& weekly = j["weeklyIncludedUsage"];
        int64_t used_cents = 0;
        int64_t budget_cents = 0;
        if (!TryReadTokenCount(weekly, "usedCents", used_cents) ||
            !TryReadTokenCount(weekly, "budgetCents", budget_cents)) {
            out.error = L"周额度响应缺少有效金额";
            return out;
        }
        if (budget_cents == 0 && used_cents != 0) {
            out.error = L"周额度统计异常";
            return out;
        }
        out.credit_usage_percent = budget_cents > 0
                                       ? (double)used_cents * 100.0 / (double)budget_cents
                                       : 0.0;

        std::string start_s = weekly.value("periodStart", std::string{});
        std::string end_s = weekly.value("resetsAt", std::string{});
        int64_t start_ms = 0;
        int64_t end_ms = 0;
        if (!ParseIso8601ToUnixMs(start_s, start_ms) ||
            !ParseIso8601ToUnixMs(end_s, end_ms) || end_ms <= start_ms) {
            out.error = L"周额度响应缺少有效周期起止时间";
            return out;
        }
        out.period_start_ms = start_ms;
        out.period_end_ms = end_ms;

        if (j.contains("weeklyIncludedUsageByProduct") &&
            j["weeklyIncludedUsageByProduct"].is_array()) {
            for (const auto& p : j["weeklyIncludedUsageByProduct"]) {
                if (!p.is_object()) continue;
                ProductShare ps;
                ps.product = p.value("product", std::string{});
                int64_t cents = 0;
                if (ps.product.empty() || !TryReadTokenCount(p, "cents", cents)) continue;
                ps.percent = budget_cents > 0 ? (double)cents * 100.0 / (double)budget_cents : 0.0;
                out.products.push_back(std::move(ps));
            }
        }
        out.ok = true;
        return out;
    } catch (...) {
        out.error = L"周额度响应解析失败";
        return out;
    }
}
