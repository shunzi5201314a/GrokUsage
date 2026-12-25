#pragma once

#include "common.hpp"
#include "http_client.hpp"

struct ProductShare {
    std::string product;
    double percent = 0.0;
};

struct WeeklyBilling {
    bool ok = false;
    double credit_usage_percent = 0.0;
    int64_t period_start_ms = 0;
    int64_t period_end_ms = 0;
    std::string period_type;
    std::vector<ProductShare> products;
    double prepaid_balance_usd = 0.0;
    std::wstring error;
    bool from_cache_stale = false;
};

// Reads the official Grok CLI login (~/.grok/auth.json), refreshes the OAuth access token
// in memory only (never rewrites auth.json so Grok CLI keeps ownership), and queries
// cli-chat-proxy.grok.com/v1/billing?format=credits for the shared weekly pool.
class GrokBillingClient {
public:
    WeeklyBilling Fetch();

private:
    struct Credentials {
        std::string access_token;
        std::string refresh_token;
        std::string client_id;
        int64_t expires_at_ms = 0;
        std::wstring email;
    };

    bool LoadFromDisk(Credentials& out, std::wstring& err);
    bool RefreshToken(Credentials& cred, std::wstring& err);
    HttpClient http_;
};
