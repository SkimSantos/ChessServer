#pragma once

#include <drogon/orm/DbClient.h>

// Registers GET/PUT /api/settings.
void registerSettingsRoutes(const drogon::orm::DbClientPtr& db);
