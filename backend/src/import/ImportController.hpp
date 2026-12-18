#pragma once
#include <drogon/orm/DbClient.h>

#include <memory>

#include "import/ImportService.hpp"

// Registers POST /api/import and GET /api/import/status.
void registerImportRoutes(const drogon::orm::DbClientPtr& db, const std::shared_ptr<ImportService>& service);
