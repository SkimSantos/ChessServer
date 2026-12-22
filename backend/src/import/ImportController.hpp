#pragma once
#include <drogon/orm/DbClient.h>

#include <chrono>
#include <memory>

#include "import/ImportService.hpp"

// Minimum time between automatic syncs (site open and the background timer).
inline constexpr std::chrono::minutes kSyncCooldown{15};

// Registers POST /api/import, POST /api/import/sync and GET /api/import/status.
void registerImportRoutes(const drogon::orm::DbClientPtr& db, const std::shared_ptr<ImportService>& service);

// Background sync for the saved username: once shortly after start, then every 6 hours,
// subject to kSyncCooldown. Call before drogon::app().run().
void scheduleAutoSync(const drogon::orm::DbClientPtr& db, const std::shared_ptr<ImportService>& service);
