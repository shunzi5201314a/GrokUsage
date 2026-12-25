#include "grok_billing.hpp"

#include <fstream>
#include <sstream>

static std::wstring GrokAuthPath() {
    wchar_t env_buf[1024]{};
    DWORD n = GetEnvironmentVariableW(L"GROK_HOME", env_buf, _countof(env_buf));
    if (n > 0 && n < _countof(env_buf)) {
        return std::wstring(env_buf) + L"\\auth.json";
    }
    n = GetEnvironmentVariableW(L"USERPROFILE", env_buf, _countof(env_buf));
    if (n > 0 && n < _countof(env_buf)) {
        return std::wstring(env_buf) + L"\\.grok\\auth.json";
    }
    return L"";
}

static int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

static int64_t JwtExpiryMs(const std::string& jwt) {
    size_t p1 = jwt.find('.');
    if (p1 == std::string::npos) return 0;
    size_t p2 = jwt.find('.', p1 + 1);
    if (p2 == std::string::npos) return 0;
    std::string payload = Base64UrlDecodeToString(jwt.substr(p1 + 1, p2 - p1 - 1));
    if (payload.empty()) return 0;
    try {
        auto j = nlohmann::json::parse(payload);
        if (j.contains("exp") && j["exp"].is_number()) {
            return (int64_t)j["exp"].get<double>() * 1000;
        }
    } catch (...) {
    }
    return 0;
}

bool GrokBillingClient::LoadFromDisk(Credentials& out, std::wstring& err) {
    std::wstring path = GrokAuthPath();
    if (path.empty()) {
        err = L"找不到用户目录中的 Grok 登录信息";
        return false;
    }
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        err = L"未找到 Grok 登录文件 (~/.grok/auth.json)，请先运行 grok login 或在悬浮窗内登录";
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(ss.str());
    } catch (...) {
        err = L"auth.json 格式损坏";
        return false;
    }
    if (!j.is_object() || j.empty()) {
        err = L"auth.json 为空";
        return false;
    }

    nlohmann::json best;
    int best_score = -1;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!it.value().is_object()) continue;
        const auto& e = it.value();
        std::string token = e.value("key", std::string{});
        if (token.empty()) token = e.value("access_token", std::string{});
        if (token.empty()) continue;
        int score = 0;
        std::string mode = e.value("auth_mode", std::string{});
        if (mode == "oidc" || mode == "oauth" || mode == "browser") score += 4;
        if (e.contains("refresh_token") && e["refresh_token"].is_string()) score += 2;
        if (it.key().find("auth.x.ai") != std::string::npos) score += 2;
        if (score > best_score) {
            best_score = score;
            best = e;
        }
    }

    if (best.is_null()) {
        err = L"auth.json 中无可用登录凭证";
        return false;
    }
    out.access_token = best.value("key", best.value("access_token", std::string{}));
    out.refresh_token = best.value("refresh_token", std::string{});
    out.client_id = best.value("oidc_client_id", std::string{});
    if (out.client_id.empty()) {
        // Sometimes auth.json top-level key is https://auth.x.ai::<client-id>
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (it.value().is_object()) {
                auto pos = it.key().rfind("::");
                if (pos != std::string::npos) {
                    out.client_id = it.key().substr(pos + 2);
                    break;
                }
            }
        }
    }
    out.expires_at_ms = JwtExpiryMs(out.access_token);
    if (out.expires_at_ms == 0 && best.contains("expires_at") && best["expires_at"].is_string()) {
        ParseIso8601ToUnixMs(best["expires_at"].get<std::string>(), out.expires_at_ms);
    }
    out.email = Utf8ToWide(best.value("email", std::string{}));
    return true;
}

bool GrokBillingClient::RefreshToken(Credentials& cred, std::wstring& err) {
    if (cred.refresh_token.empty()) {
        err = L"登录令牌已过期且没有 refresh_token，请运行 grok login 或点击悬浮窗登录";
        return false;
    }
    std::string form = "grant_type=refresh_token&refresh_token=";
    auto urlEncode = [](const std::string& s) {
        std::string out;
        const char* hex = "0123456789ABCDEF";
        for (unsigned char c : s) {
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                out.push_back((char)c);
            } else {
                out.push_back('%');
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 0xF]);
            }
        }
        return out;
    };
    form += urlEncode(cred.refresh_token);
    if (!cred.client_id.empty()) {
        form += "&client_id=" + urlEncode(cred.client_id);
    }

    auto resp = http_.Post(L"https://auth.x.ai/oauth2/token",
                          L"Content-Type: application/x-www-form-urlencoded\r\nAccept: application/json\r\n",
                          form, 20000);
    if (!resp.ok()) {
        err = FormatStringW(L"刷新登录令牌失败 (HTTP %d)，请重新登录 Grok", resp.status);
        return false;
    }
    try {
        auto j = nlohmann::json::parse(resp.body);
        std::string at = j.value("access_token", std::string{});
        if (at.empty()) {
            err = L"刷新令牌响应缺少 access_token";
            return false;
        }
        cred.access_token = at;
        std::string new_rt = j.value("refresh_token", std::string{});
        if (!new_rt.empty()) cred.refresh_token = new_rt;
        if (j.contains("expires_in") && j["expires_in"].is_number()) {
            cred.expires_at_ms = NowMs() + (int64_t)j["expires_in"].get<double>() * 1000;
        } else {
            cred.expires_at_ms = JwtExpiryMs(cred.access_token);
        }
        return true;
    } catch (...) {
        err = L"刷新令牌响应解析失败";
        return false;
    }
}

static double ReadCentObject(const nlohmann::json& obj, double fallback = 0.0) {
    try {
        if (obj.is_object()) {
            if (obj.contains("val")) {
                if (obj["val"].is_number()) return obj["val"].get<double>() / 100.0;
                if (obj["val"].is_string()) return std::stod(obj["val"].get<std::string>()) / 100.0;
            }
            return fallback;  // proto-JSON omits val when zero
        }
    } catch (...) {
    }
    return fallback;
}

WeeklyBilling GrokBillingClient::Fetch() {
    WeeklyBilling out;
    Credentials cred;
    if (!LoadFromDisk(cred, out.error)) return out;

    int64_t now = NowMs();
    if (cred.expires_at_ms > 0 && cred.expires_at_ms - 60000 < now) {
        std::wstring refresh_err;
        if (!RefreshToken(cred, refresh_err)) {
            out.error = refresh_err;
            return out;
        }
    }

    auto do_request = [&](const std::string& token) {
        std::wstring hdrs = L"Authorization: Bearer " + Utf8ToWide(token) +
                            L"\r\nAccept: application/json\r\n"
                            L"X-XAI-Token-Auth: xai-grok-cli\r\n"
                            L"x-grok-client-mode: cli\r\n";
        return http_.Get(L"https://cli-chat-proxy.grok.com/v1/billing?format=credits", hdrs, 20000);
    };

    auto resp = do_request(cred.access_token);
    if (resp.status == 401 || resp.status == 403) {
        std::wstring refresh_err;
        if (RefreshToken(cred, refresh_err)) {
            resp = do_request(cred.access_token);
        }
    }

    if (!resp.ok()) {
        out.error = FormatStringW(L"周额度接口请求失败 (HTTP %d)", resp.status);
        return out;
    }

    try {
        auto root = nlohmann::json::parse(resp.body);
        auto config = root.value("config", root);
        auto period = config.value("currentPeriod", nlohmann::json::object());
        out.period_type = period.value("type", std::string{});
        std::string start_s = period.value("start", config.value("billingPeriodStart", std::string{}));
        std::string end_s = period.value("end", config.value("billingPeriodEnd", std::string{}));
        if (!ParseIso8601ToUnixMs(start_s, out.period_start_ms) ||
            !ParseIso8601ToUnixMs(end_s, out.period_end_ms) || out.period_end_ms <= out.period_start_ms) {
            out.error = L"周额度响应缺少有效周期起止时间";
            return out;
        }
        out.credit_usage_percent = config.value("creditUsagePercent", 0.0);
        if (config.contains("productUsage") && config["productUsage"].is_array()) {
            for (const auto& p : config["productUsage"]) {
                if (p.is_object()) {
                    ProductShare ps;
                    ps.product = p.value("product", std::string{});
                    ps.percent = p.value("usagePercent", 0.0);
                    if (!ps.product.empty()) out.products.push_back(ps);
                }
            }
        }
        if (config.contains("prepaidBalance")) {
            out.prepaid_balance_usd = ReadCentObject(config["prepaidBalance"], 0.0);
        }
        out.ok = true;
    } catch (const std::exception& e) {
        out.error = L"周额度数据解析异常: " + Utf8ToWide(e.what());
    }
    return out;
}
