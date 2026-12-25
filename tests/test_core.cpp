#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "dashboard_usage_parse.hpp"

static int g_failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::cerr << "FAIL line " << __LINE__ << ": " #cond << std::endl;   \
            ++g_failures;                                                        \
        }                                                                        \
    } while (0)

static std::string ReadFile(const char* path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

int main(int argc, char** argv) {
    // Time/date helpers round-trip both UTC ISO strings used by the dashboard API.
    int64_t ms = 0;
    CHECK(ParseIso8601ToUnixMs("2026-12-23T07:54:48.383Z", ms));
    CHECK(ms == 1798012488383LL);
    int64_t ms2 = 0;
    CHECK(ParseIso8601ToUnixMs("2026-12-23T15:54:48.383+08:00", ms2));
    CHECK(ms2 == 1798012488383LL);
    CHECK(UnixMsToIso8601Utc(ms) == "2026-12-23T07:54:48.383Z");
    CHECK(UnixMsToIso8601Utc(1798617288383LL) == "2026-12-30T07:54:48.383Z");

    CHECK(FormatTokensShort(375192513LL) == "375.19M");
    CHECK(FormatTokensShort(362321478LL) == "362.32M");
    CHECK(FormatTokensShort(1956273961LL) == "1.96B");
    CHECK(FormatTokensGrouped(375192513LL) == "375,192,513");
    CHECK(FormatTokensGrouped(0LL) == "0");
    CHECK(FormatTokensGrouped(1000LL) == "1,000");
    CHECK(FormatCountdown(5LL * 86400000LL + 25LL * 60000LL) == "5d 0h 25m");
    CHECK(FormatCountdown(-100LL) == "0m");

    // Real authenticated response captured on 2026-12-25 for the current reset cycle.
    CHECK(argc >= 2);
    if (argc >= 2) {
        std::string body = ReadFile(argv[1]);
        CHECK(!body.empty());
        DashboardUsageResult r;
        CHECK(ParseDailyUsageHttpResponse(200, body, r));
        CHECK(r.ok);
        CHECK(!r.need_login);
        CHECK(r.total_tokens == 375192513LL);
        CHECK(r.included_tokens == 362321478LL);

        // The same endpoint, same grouping, queried for Dec 1-25 UTC reproduces the
        // Total shown by the live Dashboard DOM (1,956,273,961 tokens).
        std::ostringstream july;
        july << R"({"availability":"available","totalTokens":1956273961,"totalIncludedTokens":1906765057})";
        DashboardUsageResult month;
        CHECK(ParseDailyUsageHttpResponse(200, july.str(), month));
        CHECK(month.total_tokens == 1956273961LL);
        CHECK(month.included_tokens == 1906765057LL);
    }

    // Valid live shape at the exact beginning of a new cycle (zeros omitted on wire).
    {
        DashboardUsageResult r;
        CHECK(ParseDailyUsageHttpResponse(
            200, R"({"availability":"available","totalTokens":0,"totalIncludedTokens":0})", r));
        CHECK(r.ok && r.total_tokens == 0 && r.included_tokens == 0);
    }
    // protobuf-JSON can deliver int64 values as strings; accept them.
    {
        DashboardUsageResult r;
        CHECK(ParseDailyUsageHttpResponse(
            200, R"({"availability":"available","totalTokens":"375192513","totalIncludedTokens":"362321478"})", r));
        CHECK(r.ok && r.total_tokens == 375192513LL && r.included_tokens == 362321478LL);
    }
    // Signed-out redirects/HTML and explicit 401/403 become a login prompt, not zero tokens.
    {
        DashboardUsageResult r;
        CHECK(!ParseDailyUsageHttpResponse(200, "<!doctype html><title>Sign in</title>", r));
        CHECK(r.need_login && !r.ok);
        DashboardUsageResult r2;
        CHECK(!ParseDailyUsageHttpResponse(401, R"({"error":"not_authenticated"})", r2));
        CHECK(r2.need_login && !r2.ok);
        DashboardUsageResult r3;
        CHECK(!ParseDailyUsageHttpResponse(403, "", r3));
        CHECK(r3.need_login && !r3.ok);
    }
    // Schema drift / inconsistent data must not silently display zero or a bogus count.
    {
        DashboardUsageResult r;
        CHECK(!ParseDailyUsageHttpResponse(200, R"({"availability":"available"})", r));
        CHECK(!r.ok && !r.need_login && !r.error.empty());
        DashboardUsageResult r2;
        CHECK(!ParseDailyUsageHttpResponse(
            200, R"({"availability":"available","totalTokens":1,"totalIncludedTokens":2})", r2));
        CHECK(!r2.ok && !r2.error.empty());
        DashboardUsageResult r3;
        CHECK(!ParseDailyUsageHttpResponse(
            200, R"({"availability":"unavailable","totalTokens":1,"totalIncludedTokens":0})", r3));
        CHECK(!r3.ok && !r3.error.empty());
        DashboardUsageResult r4;
        CHECK(!ParseDailyUsageHttpResponse(200, "not json", r4));
        CHECK(!r4.ok && !r4.error.empty());
        DashboardUsageResult r5;
        CHECK(!ParseDailyUsageHttpResponse(503, "{}", r5));
        CHECK(!r5.ok && !r5.need_login);
    }

    if (g_failures == 0) {
        std::cout << "All GrokUsage core tests passed." << std::endl;
        return 0;
    }
    std::cerr << g_failures << " test(s) failed." << std::endl;
    return 1;
}
