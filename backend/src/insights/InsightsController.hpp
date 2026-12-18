#pragma once
#include <drogon/drogon.h>

#include <optional>
#include <string>

#include "insights/InsightsRepo.hpp"

// Parses color / timeClass / from / to query params. On invalid input returns nullopt and sets `error`.
std::optional<InsightFilter> parseInsightFilter(const drogon::HttpRequestPtr& req, const std::string& username,
                                                std::string& error);

// Registers GET /api/insights/{openings,blunder-timing,tactics,summary}.
void registerInsightsRoutes(const drogon::orm::DbClientPtr& db);
