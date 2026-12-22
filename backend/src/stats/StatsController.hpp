#pragma once
#include <drogon/orm/DbClient.h>

// Registers GET /api/stats?last=50|100|250|500 (default 100).
void registerStatsRoutes(const drogon::orm::DbClientPtr& db);
