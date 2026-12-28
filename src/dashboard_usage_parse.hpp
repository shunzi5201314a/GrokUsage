#pragma once

#include <string>

#include "dashboard_usage.hpp"

// Parses the HTTP response body of
// POST https://grok.com/dashboard/api/dashboard/v2/query-daily-usage.
// Returns true only for a complete, self-consistent "available" response.
bool ParseDailyUsageHttpResponse(int status,
                                 const std::string& body,
                                 DashboardUsageResult& out);

// Parses the HTTP response body of
// GET https://grok.com/dashboard/api/dashboard/v2/usage-status?scope=user.
WeeklyQuotaResult ParseWeeklyQuotaHttpResponse(int status, const std::string& body);
