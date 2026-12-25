#pragma once

#include "common.hpp"

struct ProductShareView {
    std::wstring name;
    double percent = 0.0;
};

struct UsageSnapshot {
    bool has_data = false;
    bool loading = false;
    bool need_login = false;
    bool stale = false;

    double weekly_percent = 0.0;       // Weekly included usage (%)
    int64_t period_start_ms = 0;       // Current reset cycle start (epoch ms UTC)
    int64_t period_end_ms = 0;         // Resets time (epoch ms UTC)

    bool has_tokens = false;
    int64_t tokens_total = 0;          // Tokens used in this reset cycle (all)
    int64_t tokens_included = 0;       // Tokens covered by included usage (if provided)
    bool tokens_stale = false;         // Token stats failed to refresh; showing previous value
    int64_t tokens_updated_ms = 0;     // Last successful token stats fetch time

    std::vector<ProductShareView> products;
    std::wstring status_text;          // Status or concise error note
    std::wstring token_status_text;    // Status for token stats when unavailable
    int64_t last_updated_ms = 0;       // Last successful fetch time (epoch ms)
};

struct AppSettings {
    int x = -1;                        // Saved window position (screen px), -1 = auto
    int y = -1;
    bool always_on_top = true;
    int refresh_interval_sec = 60;
    bool auto_start = false;
    bool compact_mode = false;         // true = minimal card, expands on mouse hover
};

inline int64_t CurrentUnixMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
